// Procedural audio synthesis for Terra Primordia (see audio.h).
// Everything here is generated in code: filtered noise beds (wind, insects, water),
// oscillator / FM voices (birds, frogs, owls, bubbles) and noise-burst voices
// (footsteps, splashes, rustles). Levels are kept low and timings randomized so the
// soundscape stays calm and never repetitive.
//
// Audio randomness uses a private xorshift generator: it never influences the
// simulation, so it does not need to be deterministic across machines.
#include "audio.h"

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <new>

#if defined(__SSE__) || defined(__x86_64__) || defined(_M_X64)
#include <xmmintrin.h>
#define TERRA_HAS_SSE 1
#endif

// ---- miniaudio: low-level device API only -------------------------------------
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#define MA_NO_GENERATION
#define MA_NO_WAV
#define MA_NO_FLAC
#define MA_NO_MP3
#define MA_NO_NULL  // no silent fake device: init() reports failure instead
#define MINIAUDIO_IMPLEMENTATION
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wcast-function-type"
#pragma GCC diagnostic ignored "-Wtype-limits"
#pragma GCC diagnostic ignored "-Wclass-memaccess"
#pragma GCC diagnostic ignored "-Wstringop-overflow"
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#endif
#include "thirdparty/miniaudio.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace {

constexpr int SR = audio::SAMPLE_RATE;
constexpr float INV_SR = 1.0f / SR;
constexpr float PI_F = 3.14159265358979f;
constexpr float TAU = 6.28318530717959f;
constexpr int BLK = 64;                       // control-rate sub-block
constexpr float BLK_DT = (float)BLK / SR;     // seconds per sub-block
constexpr int MAX_VOICES = 72;

inline float clampf(float x, float a, float b) { return x < a ? a : (x > b ? b : x); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float sat01(float x) { return clampf(x, 0.f, 1.f); }
// Exponential smoothing coefficient for a time constant `tau` over `dt`.
inline float smoothK(float tau, float dt) { return 1.0f - std::exp(-dt / tau); }

// ---- random ---------------------------------------------------------------------
struct Rand {
  uint32_t s;
  explicit Rand(uint32_t seed = 1) : s(seed * 2654435761u + 0x9E3779B9u) { if (!s) s = 1; }
  inline uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
  inline float white() { return (float)(int32_t)next() * (1.0f / 2147483648.0f); }  // -1..1
  inline float uni() { return (next() >> 8) * (1.0f / 16777216.0f); }               // 0..1
  inline float range(float a, float b) { return a + (b - a) * uni(); }
  inline int irange(int a, int b) { return a + (int)(next() % (uint32_t)(b - a + 1)); }
  inline bool chance(float p) { return uni() < p; }
};

// ---- filters -------------------------------------------------------------------------
// Topology-preserving state-variable filter (Zavalishin); stable under modulation.
struct SVF {
  float ic1 = 0, ic2 = 0, k = 1.4f, a1 = 1, a2 = 0, a3 = 0;
  void set(float fc, float q) {
    fc = clampf(fc, 10.f, 0.45f * SR);
    float g = std::tan(PI_F * fc * INV_SR);
    k = 1.0f / (q < 0.05f ? 0.05f : q);
    a1 = 1.0f / (1.0f + g * (g + k));
    a2 = g * a1;
    a3 = g * a2;
  }
  inline void tick(float v0, float& lp, float& bp) {
    float v3 = v0 - ic2;
    float v1 = a1 * ic1 + a2 * v3;
    float v2 = ic2 + a2 * ic1 + a3 * v3;
    ic1 = 2.f * v1 - ic1;
    ic2 = 2.f * v2 - ic2;
    lp = v2; bp = v1;
  }
  inline float lp(float x) { float l, b; tick(x, l, b); return l; }
  inline float bp(float x) { float l, b; tick(x, l, b); return b; }
  inline float hp(float x) { float l, b; tick(x, l, b); return x - k * b - l; }
};

// Gain that roughly normalizes white noise (rms 0.577) through a filter of a given
// bandwidth to rms ~0.577, so layer levels can be reasoned about directly.
inline float bwComp(float bandwidthHz) { return std::sqrt((0.5f * SR) / clampf(bandwidthHz, 5.f, 0.5f * SR)); }

inline void panGains(float pan, float amp, float& gl, float& gr) {
  float a = (clampf(pan, -1.f, 1.f) + 1.f) * (PI_F * 0.25f);
  gl = std::cos(a) * amp;
  gr = std::sin(a) * amp;
}

// ---- voices -------------------------------------------------------------------------
enum Bus : uint8_t { BUS_WORLD = 0, BUS_DIRECT = 1 };  // world bus is muffled underwater
enum NoiseMode : uint8_t { NM_LP, NM_BP, NM_HP };
enum FreqShape : uint8_t { FS_LIN, FS_EASEOUT, FS_EASEIN, FS_ARCH };

// A generic one-shot: sine/FM oscillator with pitch sweep + filtered noise burst,
// sharing one attack/decay envelope and an optional amplitude modulation.
struct Voice {
  bool on = false;
  uint8_t bus = BUS_WORLD;
  int delay = 0, t = 0, len = 1;
  float gl = 0, gr = 0;
  float att = 0.02f;       // attack as fraction of len
  int curve = 2;           // decay exponent (1..4)
  // tone
  float tAmp = 0, f0 = 1000, f1 = 1000, ph = 0, harm = 0;
  uint8_t fShape = FS_LIN;
  float fmR = 0, fmI = 0, fmPh = 0;
  float vibF = 0, vibD = 0, vibPh = 0;
  float amF = 0, amD = 0, amPh = 0;
  // noise
  float nAmp = 0, nf0 = 1000, nf1 = 1000, nQ = 0.7f, crackle = 0, crGate = 0, nComp = 1;
  uint8_t nMode = NM_LP;
  SVF flt;
};

inline float shapeU(uint8_t s, float u) {
  switch (s) {
    case FS_EASEOUT: return 1.f - (1.f - u) * (1.f - u);
    case FS_EASEIN: return u * u;
    case FS_ARCH: return 4.f * u * (1.f - u);
    default: return u;
  }
}

void renderVoice(Voice& v, float* L, float* R, int n, Rand& rng) {
  int i = 0;
  if (v.delay > 0) {
    int d = v.delay < n ? v.delay : n;
    v.delay -= d;
    i = d;
    if (i >= n) return;
  }
  const float invLen = 1.0f / (float)v.len;
  if (v.nAmp > 0.f) {
    float um = clampf((v.t + 0.5f * (n - i)) * invLen, 0.f, 1.f);
    float fc = lerpf(v.nf0, v.nf1, um);
    v.flt.set(fc, v.nQ);
    v.nComp = v.nMode == NM_LP ? bwComp(fc) : (v.nMode == NM_BP ? bwComp(fc / v.nQ) : 1.0f);
    if (v.nComp > 12.f) v.nComp = 12.f;
  }
  const float att = v.att < 1e-4f ? 1e-4f : v.att;
  const float vibInc = TAU * v.vibF * INV_SR, amInc = TAU * v.amF * INV_SR;
  for (; i < n; ++i) {
    if (v.t >= v.len) { v.on = false; return; }
    float u = v.t * invLen;
    float env;
    if (u < att) env = u / att;
    else {
      float q = 1.f - (u - att) / (1.f - att);
      env = q;
      for (int c = 1; c < v.curve; ++c) env *= q;
    }
    float am = 1.f;
    if (v.amD > 0.f) {
      float p = 0.5f + 0.5f * std::sin(v.amPh);
      am = 1.f - v.amD + v.amD * p * p;
      v.amPh += amInc;
      if (v.amPh > TAU) v.amPh -= TAU;
    }
    float s = 0.f;
    if (v.tAmp > 0.f) {
      float f = v.f0 + (v.f1 - v.f0) * shapeU(v.fShape, u);
      if (v.vibD > 0.f) {
        f *= 1.f + v.vibD * std::sin(v.vibPh);
        v.vibPh += vibInc;
        if (v.vibPh > TAU) v.vibPh -= TAU;
      }
      float mod = 0.f;
      if (v.fmI > 0.f) {
        mod = v.fmI * std::sin(v.fmPh);
        v.fmPh += TAU * f * v.fmR * INV_SR;
        if (v.fmPh > TAU) v.fmPh -= TAU;
      }
      float o = std::sin(v.ph + mod);
      if (v.harm > 0.f) o += v.harm * std::sin(2.f * v.ph);
      s += v.tAmp * o;
      v.ph += TAU * f * INV_SR;
      if (v.ph > TAU) v.ph -= TAU;
    }
    if (v.nAmp > 0.f) {
      float x = rng.white();
      if (v.crackle > 0.f) {
        if (rng.uni() < 0.004f) v.crGate = 1.f;
        v.crGate *= 0.985f;
        x *= lerpf(1.f, 0.15f + 3.0f * v.crGate, v.crackle);
      }
      float lo, b;
      v.flt.tick(x, lo, b);
      float y = v.nMode == NM_LP ? lo : (v.nMode == NM_BP ? b : x - v.flt.k * b - lo);
      s += v.nAmp * v.nComp * y;
    }
    s *= env * am;
    L[i] += s * v.gl;
    R[i] += s * v.gr;
    ++v.t;
  }
}

// ---- lock-free parameter hand-off ----------------------------------------------------------
// Triple buffer: the writer always owns `back`, the reader owns `front`, `mid` is
// exchanged atomically with a dirty bit.
struct ParamBox {
  AudioState buf[3];
  std::atomic<int> mid{1};
  int back = 0, front = 2;
  ParamBox() { std::memset(buf, 0, sizeof(buf)); }
  void write(const AudioState& s) {
    buf[back] = s;
    back = mid.exchange(back | 4, std::memory_order_acq_rel) & 3;
  }
  bool read(AudioState& out) {
    bool fresh = false;
    if (mid.load(std::memory_order_acquire) & 4) {
      front = mid.exchange(front, std::memory_order_acq_rel) & 3;
      fresh = true;
    }
    out = buf[front];
    return fresh;
  }
};

std::atomic<uint32_t> g_evCount[AE_COUNT];
std::atomic<float> g_master{0.8f};

// ---- continuous generators -------------------------------------------------------------------
struct Cricket {
  float freq = 4500, pan = 0, gl = 0, gr = 0, ph = 0, gate = 0, amp = 1;
  int t = 0, period = 30000, pulses = 3, pulseLen = 1600, onLen = 900;
};
struct Buzzer {  // jungle insect: AM'd sine with slow swell
  float freq = 5000, amF = 60, ph = 0, amPh = 0, swPh = 0, swRate = 0.1f, gl = 0, gr = 0;
};
struct Cicada {
  int stage = 0;  // 0 silent, 1 rise, 2 hold, 3 fall
  float timer = 3, env = 0, amF = 140, amPh = 0, fc = 5000, gl = 0, gr = 0;
  SVF f;
};

struct Synth {
  Rand rng;
  AudioState tgt{};
  bool snapped = false;
  // smoothed controls
  float bw[BI_COUNT] = {};
  float night = 0, under = 0, waterNear = 0, surf = 0, wind = 0, storm = 0, rain = 0, alt = 0, high = 0, depth = 0, master = 0;
  uint32_t seen[AE_COUNT] = {};
  Voice voices[MAX_VOICES];

  // wind
  // Wind "breathes": a slow sequence of lulls and gusts (gustT = segment target), smoothed
  // twice so swells rise and fade along soft S-curves. `exposure` (0 sheltered .. 1 open
  // summit / high flight) scales level, brightness and how often the air goes still.
  float gust = 0.f, gustS = 0.f, gustT = 0.f, gustTimer = 4, gustTau = 4, flutter = 0.5f, flutterT = 0.5f, flutterTimer = 1;
  float exposure = 0.3f;
  float howlF = 400, howlFT = 400, howlTimer = 2, howlPan = 0, howlPanPh = 0;
  SVF wL, wR, wL2, wR2, howlL, howlR, pineL, pineR, dryL, dryR, snowL, snowR;
  // insects / creatures
  Buzzer buzz[3];
  SVF jungleHiss, marshHissL, marshHissR;
  float marshSwPh = 0;
  Cicada cic[2];
  Cricket crickets[4];
  // water
  float lapPh[2] = {0, 0.5f}, lapRate[2] = {0.5f, 0.6f}, lapAmp[2] = {0.8f, 0.6f};
  SVF lapL, lapR, lapFizzL, lapFizzR;
  // sea surf: slow sets of waves, each a soft roar as it breaks, then the hiss of the wash running back
  float surfPh[2] = {0.1f, 0.6f}, surfRate[2] = {0.11f, 0.095f}, surfAmp[2] = {0.9f, 0.7f};
  SVF surfL, surfR, surfL2, surfR2, washL, washR;
  // rain: a soft wash of drops on everything, the nearest ones heard one by one
  SVF rainL, rainR, rainLoL, rainLoR, dropL, dropR;
  // underwater
  SVF rumble, rumble2;
  float rumblePh = 0;
  SVF muffL, muffR;
  // schedulers (seconds until next, scaled by layer weight)
  float tBird = 2, tJungle = 3, tWood = 10, tFrog = 2, tOwl = 12, tHawk = 25, tPlip = 2, tBubble = 1, tRustle = 20, tGull = 6;
  // footsteps / swimming
  float stepDist = 0, swimDist = 0, stepSide = 1;
  bool wasSwimming = false;
  // limiter
  float limEnv = 0;
  float wbL[BLK], wbR[BLK], dbL[BLK], dbR[BLK];

  explicit Synth(uint32_t seed) : rng(seed) {
    for (int i = 0; i < 3; ++i) {
      Buzzer& b = buzz[i];
      b.freq = rng.range(3800.f, 6800.f);
      b.amF = rng.range(35.f, 90.f);
      b.swRate = rng.range(0.05f, 0.16f);
      b.swPh = rng.range(0.f, TAU);
      panGains(rng.range(-0.8f, 0.8f), 1.f, b.gl, b.gr);
    }
    for (int i = 0; i < 2; ++i) {
      cic[i].timer = rng.range(0.5f, 6.f);
      newCicada(cic[i]);
    }
    for (int i = 0; i < 4; ++i) newCricket(crickets[i], true);
    for (int i = 0; i < AE_COUNT; ++i) seen[i] = g_evCount[i].load(std::memory_order_relaxed);
    muffL.set(20000, 0.707f);
    muffR.set(20000, 0.707f);
    rumble.set(45, 0.6f);
    rumble2.set(120, 0.7f);
    lapL.set(420, 0.6f); lapR.set(460, 0.6f);
    lapFizzL.set(1300, 1.5f); lapFizzR.set(1500, 1.5f);
    surfL.set(520, 0.6f); surfR.set(560, 0.6f); surfL2.set(900, 0.6f); surfR2.set(950, 0.6f);
    washL.set(2600, 0.8f); washR.set(2900, 0.8f);
    jungleHiss.set(7200, 2.5f);
    marshHissL.set(5200, 2.f); marshHissR.set(5900, 2.f);
  }

  void newCicada(Cicada& c) {
    c.amF = rng.range(110.f, 190.f);
    c.fc = rng.range(4200.f, 6200.f);
    c.f.set(c.fc, 5.f);
    panGains(rng.range(-0.85f, 0.85f), 1.f, c.gl, c.gr);
  }
  void newCricket(Cricket& c, bool first) {
    c.freq = rng.range(3900.f, 5200.f);
    c.amp = rng.range(0.35f, 1.f);
    panGains(rng.range(-0.9f, 0.9f), 1.f, c.gl, c.gr);
    c.period = (int)(rng.range(0.55f, 1.3f) * SR);
    c.pulses = rng.irange(2, 4);
    c.pulseLen = (int)(rng.range(0.028f, 0.04f) * SR);
    c.onLen = (int)(c.pulseLen * rng.range(0.45f, 0.65f));
    c.t = first ? rng.irange(0, c.period) : 0;
  }

  Voice* spawn(uint8_t bus = BUS_WORLD) {
    for (Voice& v : voices)
      if (!v.on) {
        v = Voice();  // fresh state, including the filter
        v.on = true;
        v.bus = bus;
        v.ph = rng.range(0.f, TAU);
        return &v;
      }
    return nullptr;
  }
  static int secs(float s) { return s < 0.002f ? 96 : (int)(s * SR); }
  // Ensures a click-free attack of at least ~1.5 ms.
  static void fixAtt(Voice* v) { float minA = 72.f / v->len; if (v->att < minA) v->att = minA > 0.9f ? 0.9f : minA; }

  // Pure tone note.
  Voice* note(float delay, float len, float f0, float f1, float amp, float pan, uint8_t shape = FS_LIN,
              float att = 0.08f, int curve = 2, uint8_t bus = BUS_WORLD) {
    Voice* v = spawn(bus);
    if (!v) return nullptr;
    v->delay = secs(delay); v->len = secs(len);
    v->f0 = f0; v->f1 = f1; v->fShape = shape; v->tAmp = 1.f;
    v->att = att; v->curve = curve;
    panGains(pan, amp, v->gl, v->gr);
    fixAtt(v);
    return v;
  }
  // Pure noise burst.
  Voice* burst(float delay, float len, uint8_t mode, float fc0, float fc1, float q, float amp, float pan,
               float att = 0.05f, int curve = 2, uint8_t bus = BUS_WORLD) {
    Voice* v = spawn(bus);
    if (!v) return nullptr;
    v->delay = secs(delay); v->len = secs(len);
    v->nAmp = 1.f; v->nMode = mode; v->nf0 = fc0; v->nf1 = fc1; v->nQ = q;
    v->att = att; v->curve = curve;
    panGains(pan, amp, v->gl, v->gr);
    fixAtt(v);
    return v;
  }

  // ------------------------------------------------------------------ creature calls
  void birdWarbler(float pan, float g) {  // forest: varied melodic phrase
    int n = rng.irange(4, 9);
    float base = rng.range(2600.f, 4200.f), t = 0;
    for (int i = 0; i < n; ++i) {
      float len = rng.range(0.05f, 0.13f);
      float f0 = base * rng.range(0.8f, 1.25f);
      Voice* v = note(t, len, f0, f0 * rng.range(0.7f, 1.4f), g * rng.range(0.55f, 1.f), pan,
                      (uint8_t)rng.irange(0, 3), 0.12f, 2);
      if (v && rng.chance(0.3f)) { v->vibF = rng.range(25.f, 60.f); v->vibD = 0.03f; }
      t += len + rng.range(0.02f, 0.08f);
    }
  }
  void birdWhistle(float pan, float g) {  // two/three soft slurred notes
    int n = rng.irange(2, 3);
    float base = rng.range(1800.f, 3000.f), t = 0;
    bool down = rng.chance(0.6f);
    for (int i = 0; i < n; ++i) {
      float len = rng.range(0.18f, 0.32f);
      float f0 = base * rng.range(0.95f, 1.08f);
      Voice* v = note(t, len, f0, down ? f0 * 0.78f : f0 * 1.2f, g * 0.8f, pan, FS_EASEOUT, 0.2f, 1);
      if (v) { v->harm = 0.08f; v->vibF = 6.f; v->vibD = 0.012f; }
      t += len + rng.range(0.08f, 0.2f);
    }
  }
  void birdTrill(float pan, float g) {  // plains lark: fast trill
    int n = rng.irange(10, 22);
    float a = rng.range(3400.f, 4600.f), b = a * rng.range(1.1f, 1.3f), t = 0;
    for (int i = 0; i < n; ++i) {
      float len = rng.range(0.022f, 0.035f);
      float f = (i & 1) ? b : a;
      if (rng.chance(0.12f)) f *= rng.range(0.85f, 1.2f);
      note(t, len, f, f * 0.92f, g * 0.6f * (0.6f + 0.4f * (float)i / n), pan, FS_LIN, 0.15f, 2);
      t += len + rng.range(0.008f, 0.02f);
    }
  }
  void birdTsee(float pan, float g) {  // conifer: thin high notes + chips
    int n = rng.irange(1, 3);
    float t = 0;
    for (int i = 0; i < n; ++i) {
      float len = rng.range(0.14f, 0.28f), f = rng.range(6000.f, 7600.f);
      note(t, len, f, f * rng.range(0.94f, 1.0f), g * 0.35f, pan, FS_LIN, 0.25f, 1);
      t += len + rng.range(0.15f, 0.35f);
    }
    int c = rng.irange(0, 3);
    for (int i = 0; i < c; ++i) {
      float f = rng.range(3800.f, 4800.f);
      note(t, 0.03f, f, f * 0.8f, g * 0.45f, pan, FS_LIN, 0.1f, 3);
      t += rng.range(0.08f, 0.14f);
    }
  }
  void birdDove(float pan, float g) {  // savanna: soft low coo
    int n = rng.irange(3, 5);
    float base = rng.range(480.f, 640.f), t = 0;
    for (int i = 0; i < n; ++i) {
      float len = i == 1 ? rng.range(0.35f, 0.45f) : rng.range(0.22f, 0.3f);
      Voice* v = note(t, len, base * 1.04f, base * 0.95f, g * 1.4f, pan, FS_ARCH, 0.3f, 1);
      if (v) { v->harm = 0.15f; v->fmR = 0.5f; v->fmI = 0.2f; }
      t += len + rng.range(0.08f, 0.18f);
    }
  }
  void birdReed(float pan, float g) {  // marsh: chattering reed warbler
    int n = rng.irange(6, 14);
    float lo = rng.range(1800.f, 2400.f), hi = rng.range(3000.f, 4000.f), t = 0;
    for (int i = 0; i < n; ++i) {
      float len = rng.range(0.04f, 0.08f);
      float f = rng.chance(0.5f) ? lo : hi;
      Voice* v = note(t, len, f, f * rng.range(0.85f, 1.15f), g * 0.55f, pan, FS_LIN, 0.12f, 2);
      if (v) { v->fmR = 0.5f; v->fmI = 0.8f; }
      t += len + rng.range(0.02f, 0.05f);
    }
  }
  void jungleCall(float pan, float g) {
    int kind = rng.irange(0, 2);
    if (kind == 0) {  // rising whoops
      int n = rng.irange(1, 3);
      float t = 0, f = rng.range(550.f, 800.f);
      for (int i = 0; i < n; ++i) {
        float len = rng.range(0.3f, 0.5f);
        Voice* v = note(t, len, f, f * rng.range(1.9f, 2.5f), g * 0.9f, pan, FS_EASEIN, 0.25f, 1);
        if (v) v->harm = 0.25f;
        t += len + rng.range(0.12f, 0.3f);
        f *= rng.range(1.0f, 1.1f);
      }
    } else if (kind == 1) {  // bubbling descending cascade
      int n = rng.irange(8, 14);
      float t = 0, f = rng.range(1600.f, 2000.f), gap = 0.16f;
      for (int i = 0; i < n; ++i) {
        note(t, 0.06f, f, f * 0.9f, g * 0.6f, pan, FS_EASEOUT, 0.12f, 2);
        t += gap;
        gap *= 0.9f;
        f *= 0.95f;
      }
    } else {  // low knocking croak (toucan-like)
      int n = rng.irange(3, 7);
      float t = 0, f = rng.range(380.f, 560.f);
      for (int i = 0; i < n; ++i) {
        Voice* v = note(t, 0.09f, f, f * 0.9f, g * 0.8f, pan, FS_LIN, 0.1f, 2);
        if (v) { v->harm = 0.4f; v->amF = 45.f; v->amD = 0.6f; }
        t += rng.range(0.14f, 0.2f);
      }
    }
  }
  void woodpecker(float pan, float g) {
    int n = rng.irange(9, 18);
    float t = 0, iv = rng.range(0.05f, 0.07f);
    for (int i = 0; i < n; ++i) {
      float a = g * (1.f - 0.4f * (float)i / n);
      burst(t, 0.03f, NM_BP, 1500, 1300, 5.f, a, pan, 0.05f, 4);
      note(t, 0.025f, 1100, 850, a * 0.4f, pan, FS_LIN, 0.05f, 4);
      t += iv * rng.range(0.95f, 1.05f);
    }
  }
  void frog(float pan, float g) {
    if (rng.chance(0.7f)) {  // croak
      int n = rng.irange(1, 4);
      float f = rng.range(140.f, 300.f), t = 0, amf = rng.range(20.f, 38.f);
      for (int i = 0; i < n; ++i) {
        float len = rng.range(0.18f, 0.42f);
        Voice* v = note(t, len, f * 1.05f, f * 0.95f, g, pan, FS_ARCH, 0.12f, 1);
        if (v) {
          v->fmR = 1.f; v->fmI = 1.3f; v->harm = 0.3f; v->amF = amf; v->amD = 0.85f;
          v->nAmp = 0.15f; v->nMode = NM_LP; v->nf0 = v->nf1 = 900; v->nQ = 0.7f;
        }
        t += len + rng.range(0.2f, 0.55f);
      }
    } else {  // peeper
      int n = rng.irange(2, 6);
      float f = rng.range(2300.f, 3100.f), t = 0;
      for (int i = 0; i < n; ++i) {
        note(t, 0.07f, f * 0.85f, f, g * 0.45f, pan, FS_EASEOUT, 0.2f, 2);
        t += rng.range(0.25f, 0.4f);
      }
    }
  }
  void owl(float pan, float g) {
    int n = rng.irange(2, 4);
    float f = rng.range(330.f, 410.f), t = 0;
    for (int i = 0; i < n; ++i) {
      float len = (i == 0 && n > 2) ? rng.range(0.2f, 0.28f) : rng.range(0.38f, 0.6f);
      Voice* v = note(t, len, f, f * 0.92f, g, pan, FS_EASEOUT, 0.35f, 2);
      if (v) { v->harm = 0.08f; v->nAmp = 0.12f; v->nMode = NM_LP; v->nf0 = v->nf1 = 700; }
      t += len + rng.range(0.2f, 0.6f);
    }
  }
  void hawk(float pan, float g) {
    float len = rng.range(0.9f, 1.4f), f = rng.range(2300.f, 2800.f);
    Voice* v = note(0, len, f, f * 0.66f, g, pan, FS_EASEOUT, 0.1f, 2);
    if (v) {
      v->vibF = 24.f; v->vibD = 0.02f;
      v->nAmp = 0.25f; v->nMode = NM_BP; v->nf0 = f; v->nf1 = f * 0.7f; v->nQ = 3.f;
    }
  }
  void gull(float pan, float g) {  // seabird: a few falling "kyow" cries, the last ones shorter
    int n = rng.irange(1, 4);
    float f = rng.range(1300.f, 1650.f), t = 0;
    for (int i = 0; i < n; ++i) {
      float len = i == 0 ? rng.range(0.35f, 0.5f) : rng.range(0.16f, 0.26f);
      Voice* v = note(t, len, f * 1.12f, f * 0.72f, g * (i == 0 ? 1.f : 0.7f), pan, FS_EASEOUT, 0.15f, 2);
      if (v) {
        v->harm = 0.35f; v->vibF = 11.f; v->vibD = 0.015f;
        v->nAmp = 0.18f; v->nMode = NM_BP; v->nf0 = f * 1.5f; v->nf1 = f; v->nQ = 2.f;
      }
      t += len + rng.range(0.06f, 0.16f);
    }
  }
  void plip(float pan, float g) {  // small water drop near the shore
    float f = rng.range(700.f, 1500.f);
    note(0, rng.range(0.04f, 0.07f), f, f * 1.6f, g, pan, FS_EASEIN, 0.05f, 3);
  }
  void bubbles(int n, float g, uint8_t bus, float spread = 0.6f, float tmax = 0.4f) {
    for (int i = 0; i < n; ++i) {
      float f = rng.range(300.f, 950.f);
      note(rng.range(0.f, tmax), rng.range(0.025f, 0.07f), f, f * 2.2f, g * rng.range(0.5f, 1.f),
           rng.range(-spread, spread), FS_EASEIN, 0.1f, 2, bus);
    }
  }
  void rustle(float pan, float g) {
    Voice* v = burst(0, rng.range(0.35f, 0.6f), NM_BP, 2800, 3800, 1.2f, g, pan, 0.15f, 2);
    if (v) v->crackle = 0.8f;
    for (int i = 0; i < 3; ++i) {
      Voice* w = burst(rng.range(0.05f, 0.4f), 0.08f, NM_BP, 2000, 2500, 1.5f, g * 0.6f, pan + rng.range(-0.1f, 0.1f), 0.1f, 3);
      if (w) w->crackle = 0.6f;
    }
  }

  // ------------------------------------------------------------------ player sounds
  // Surface mix from biome weights: center frequency / crackle / wetness.
  void surface(float& fc, float& crk, float& wet) const {
    static const float F[BI_COUNT] = {1700, 1400, 1100, 1300, 1900, 600, 2300, 2700, 2500};
    static const float C[BI_COUNT] = {0.5f, 0.45f, 0.3f, 0.4f, 0.6f, 0.05f, 0.9f, 0.8f, 0.85f};
    static const float W[BI_COUNT] = {0.0f, 0.1f, 0.3f, 0.1f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f};
    float s = 1e-4f; fc = 0; crk = 0; wet = 0;
    for (int i = 0; i < BI_COUNT; ++i) { s += bw[i]; fc += bw[i] * F[i]; crk += bw[i] * C[i]; wet += bw[i] * W[i]; }
    if (s < 0.01f) { fc = 1500; crk = 0.4f; wet = 0; return; }
    fc /= s; crk /= s; wet /= s;
  }
  void footstep(float amp) {
    float fc, crk, wet;
    surface(fc, crk, wet);
    stepSide = -stepSide;
    float pan = 0.12f * stepSide;
    fc *= rng.range(0.85f, 1.15f);
    Voice* v = burst(0, rng.range(0.09f, 0.14f), NM_BP, fc * 1.1f, fc * 0.8f, 0.9f, amp * (1.f - 0.5f * wet), pan, 0.06f, 2);
    if (v) v->crackle = crk;
    Voice* th = note(0, 0.07f, rng.range(85.f, 100.f), 55.f, amp * 0.5f, pan, FS_EASEOUT, 0.05f, 3);
    if (th) { th->nAmp = 0.4f; th->nMode = NM_LP; th->nf0 = th->nf1 = 260; }
    if (wet > 0.05f) burst(0.01f, rng.range(0.13f, 0.18f), NM_BP, 300, 900, 2.f, amp * 0.6f * wet, pan, 0.25f, 2);
  }
  void swimStroke(float amp) {
    float pan = rng.range(-0.3f, 0.3f);
    burst(0, rng.range(0.4f, 0.55f), NM_LP, 300, 1300, 0.9f, amp, pan, 0.4f, 2);
    int n = rng.irange(2, 4);
    for (int i = 0; i < n; ++i)
      burst(rng.range(0.1f, 0.35f), rng.range(0.04f, 0.08f), NM_BP, rng.range(1800.f, 3200.f), 2000, 1.5f,
            amp * 0.35f, pan + rng.range(-0.3f, 0.3f), 0.1f, 3);
  }
  void playEvent(int e) {
    float uw = under;
    switch (e) {
      case AE_JUMP:
        burst(0, 0.18f, NM_BP, 900, 500, 0.8f, 0.03f, 0, 0.3f, 2);
        footstep(0.02f);
        break;
      case AE_LAND: {
        Voice* v = note(0, 0.16f, 75, 42, 0.06f, 0, FS_EASEOUT, 0.03f, 3);
        if (v) { v->nAmp = 0.5f; v->nMode = NM_LP; v->nf0 = 400; v->nf1 = 150; }
        footstep(0.03f);
        break;
      }
      case AE_SPLASH: {
        Voice* v = burst(0, 0.45f, NM_BP, 700, 2800, 0.8f, 0.045f, 0, 0.06f, 2);
        if (v) v->crackle = 0.5f;
        note(0, 0.12f, 160, 75, 0.06f, 0, FS_EASEOUT, 0.05f, 2);
        for (int i = 0; i < 6; ++i)
          burst(rng.range(0.05f, 0.5f), rng.range(0.03f, 0.07f), NM_BP, rng.range(2000.f, 4000.f), 2500, 2.f, 0.02f,
                rng.range(-0.7f, 0.7f), 0.1f, 3);
        break;
      }
      case AE_DIVE:
        burst(0, 0.7f, NM_LP, 1800, 250, 0.8f, 0.06f, 0, 0.08f, 2, BUS_DIRECT);
        bubbles(rng.irange(7, 12), 0.04f, BUS_DIRECT, 0.5f, 0.6f);
        break;
      case AE_SURFACE:
        burst(0, 0.35f, NM_BP, 2500, 900, 0.8f, 0.04f, 0, 0.1f, 2, BUS_DIRECT);
        for (int i = 0; i < 6; ++i) {
          float f = rng.range(1100.f, 2400.f);
          note(rng.range(0.15f, 1.2f), 0.04f, f, f * 1.4f, 0.015f, rng.range(-0.6f, 0.6f), FS_EASEIN, 0.05f, 3, BUS_DIRECT);
        }
        break;
      case AE_MENU_MOVE:
        note(0, 0.035f, 1500, 1450, 0.035f, 0, FS_LIN, 0.08f, 3, BUS_DIRECT);
        break;
      case AE_MENU_SELECT:
        note(0, 0.07f, 1100, 1150, 0.035f, 0, FS_LIN, 0.08f, 3, BUS_DIRECT);
        note(0.06f, 0.11f, 1650, 1700, 0.03f, 0, FS_LIN, 0.08f, 3, BUS_DIRECT);
        break;
      case AE_ANIMAL_FLEE:
        rustle(rng.range(-0.7f, 0.7f), 0.011f * (1.f - 0.6f * uw));
        break;
      default: break;
    }
  }

  // 1 on the ground .. 0 high in the air (smoothed height above the ground)
  float groundLife() const { return 1.f - smoothstepA(25.f, 220.f, high); }
  static float smoothstepA(float a, float b, float x) { float t = sat01((x - a) / (b - a)); return t * t * (3.f - 2.f * t); }

  // ------------------------------------------------------------------ control rate
  // Picks a biome index proportionally to `w` (sum must be > 0).
  int pickWeighted(const float* w, int n) {
    float s = 0;
    for (int i = 0; i < n; ++i) s += w[i];
    float r = rng.uni() * s;
    for (int i = 0; i < n; ++i) { r -= w[i]; if (r <= 0) return i; }
    return n - 1;
  }
  // Advances a scheduler; returns true when it fires (timer is then reloaded).
  bool sched(float& timer, float rate, float lo, float hi) {
    if (rate <= 0.005f) return false;
    timer -= BLK_DT * rate;
    if (timer > 0) return false;
    timer = rng.range(lo, hi);
    return true;
  }

  void controlBlock(float masterTarget) {
    // -- parameter smoothing
    const AudioState& s = tgt;
    float kSlow = smoothK(1.2f, BLK_DT), kMed = smoothK(0.35f, BLK_DT), kFast = smoothK(0.06f, BLK_DT);
    if (!snapped) {
      for (int i = 0; i < BI_COUNT; ++i) bw[i] = s.biome[i];
      night = s.night; under = s.underwater; waterNear = s.waterNear; surf = s.surf; wind = s.wind; storm = s.storm; rain = s.rain;
      alt = s.altitude; high = s.aboveGround; depth = s.depth;
      snapped = true;
    }
    for (int i = 0; i < BI_COUNT; ++i) bw[i] += (sat01(s.biome[i]) - bw[i]) * kSlow;
    night += (sat01(s.night) - night) * kSlow;
    under += (sat01(s.underwater) - under) * kFast;
    waterNear += (sat01(s.waterNear) - waterNear) * kMed;
    surf += (sat01(s.surf) - surf) * kSlow;
    wind += (sat01(s.wind) - wind) * kSlow;
    storm += (sat01(s.storm) - storm) * kSlow;
    rain += (sat01(s.rain) - rain) * kSlow;
    alt += (clampf(s.altitude, 0.f, 3000.f) - alt) * kSlow;
    high += (clampf(s.aboveGround, 0.f, 2000.f) - high) * kSlow;
    depth += (clampf(s.depth, 0.f, 100.f) - depth) * kMed;
    master += (clampf(masterTarget, 0.f, 1.f) - master) * smoothK(0.06f, BLK_DT);

    // -- events
    for (int e = 0; e < AE_COUNT; ++e) {
      uint32_t c = g_evCount[e].load(std::memory_order_acquire);
      uint32_t pending = c - seen[e];
      if (pending > 3) pending = 3;  // never stack a burst of identical one-shots
      for (uint32_t k = 0; k < pending; ++k) playEvent(e);
      seen[e] = c;
    }

    const float day = 1.f - night;
    const float above = 1.f - under;
    const float life = groundLife();  // birds, insects, frogs: fade away when flying high above them
    const float* b = bw;

    // -- wind exposure: sheltered under canopies, open on plains, exposed on summits and in high flight
    {
      float e = 0.03f * b[BI_JUNGLE] + 0.07f * b[BI_FOREST] + 0.12f * b[BI_CONIFER] + 0.22f * b[BI_MARSH] +
                0.26f * b[BI_PLAINS] + 0.36f * b[BI_SAVANNA] + 0.42f * b[BI_DESERT] + 0.85f * b[BI_TUNDRA] +
                0.55f * b[BI_MOUNTAIN];
      // high ground is exposed (ridges and summits of the ranges); the camera's own height above the ground
      // adds nothing: flying is calm, no rushing air in the ears
      float altE = sat01((alt - 400.f) / 1600.f);
      altE = altE * (2.f - altE);
      e += (1.f - e) * 0.8f * altE;
      exposure += (e + (1.f - e) * storm - exposure) * smoothK(1.5f, BLK_DT);  // a blizzard is fully exposed
    }
    // -- wind gusts: alternating lulls (often near silence when sheltered) and slow swells
    if ((gustTimer -= BLK_DT) <= 0) {
      float pLull = (0.3f + 0.4f * (1.f - exposure)) * (1.f - storm);  // the blizzard never goes still
      if (rng.chance(pLull)) {
        gustT = rng.range(0.f, 0.08f);
        gustTimer = rng.range(8.f, 22.f) * (1.3f - 0.5f * exposure);
      } else {
        float u = rng.uni();
        gustT = 0.25f + 0.75f * u * u * (0.6f + 0.4f * exposure);  // strong gusts are rare
        gustT += (0.55f + 0.45f * u - gustT) * storm;                 // ... except in a blizzard
        gustTimer = rng.range(5.f, 14.f) * (1.f - 0.5f * storm);
      }
      gustTau = rng.range(2.5f, 5.5f);
    }
    if ((flutterTimer -= BLK_DT) <= 0) { flutterT = rng.range(0.6f, 1.f); flutterTimer = rng.range(1.f, 3.f); }
    gustS += (gustT - gustS) * smoothK(gustTau, BLK_DT);
    gust += (gustS - gust) * smoothK(gustTau * 0.6f, BLK_DT);
    flutter += (flutterT - flutter) * smoothK(0.9f, BLK_DT);
    if ((howlTimer -= BLK_DT) <= 0) { howlFT = rng.range(260.f, 560.f); howlTimer = rng.range(3.f, 7.f); }
    howlF += (howlFT - howlF) * smoothK(2.5f, BLK_DT);
    // soft, dark rush: two cascaded low-passes, brighter only in strong gusts on exposed ground
    float wc = 110.f + 520.f * gust * (0.45f + 0.55f * exposure) * (0.85f + 0.15f * flutter);
    wL.set(wc, 0.55f); wR.set(wc * 1.07f, 0.55f);
    wL2.set(wc * 1.3f, 0.6f); wR2.set(wc * 1.36f, 0.6f);
    howlL.set(howlF, 6.f); howlR.set(howlF * 1.03f, 6.f);
    pineL.set(1500.f + 500.f * gust, 0.7f); pineR.set(1650.f + 500.f * gust, 0.7f);
    dryL.set(900.f + 400.f * gust, 0.9f); dryR.set(1000.f + 400.f * gust, 0.9f);
    snowL.set(3200.f + 1400.f * gust, 0.6f); snowR.set(3500.f + 1400.f * gust, 0.6f);
    rainL.set(2400.f, 0.5f); rainR.set(2650.f, 0.5f);
    rainLoL.set(520.f, 0.6f); rainLoR.set(560.f, 0.6f);
    howlPanPh += BLK_DT * 0.07f * TAU;
    if (howlPanPh > TAU) howlPanPh -= TAU;
    howlPan = 0.6f * std::sin(howlPanPh);

    // -- underwater muffle
    float mc = 18000.f * std::pow(380.f / 18000.f, under);
    muffL.set(mc, 0.75f); muffR.set(mc, 0.75f);

    // -- crossfaded one-shot layers (all muffled when under water via the world bus)
    float birdRate = life * day * (b[BI_FOREST] * 1.0f + b[BI_PLAINS] * 0.8f + b[BI_CONIFER] * 0.45f + b[BI_SAVANNA] * 0.28f +
                            b[BI_MARSH] * 0.45f + b[BI_JUNGLE] * 0.3f + b[BI_MOUNTAIN] * 0.3f);
    if (sched(tBird, birdRate, 2.5f, 7.5f)) {
      float w[6] = {b[BI_FOREST], b[BI_PLAINS], b[BI_CONIFER] * 0.5f + b[BI_MOUNTAIN] * 0.6f, b[BI_SAVANNA] * 0.4f, b[BI_MARSH] * 0.5f,
                    b[BI_JUNGLE] * 0.3f};
      int k = pickWeighted(w, 6);
      float pan = rng.range(-0.9f, 0.9f), g = 0.045f * rng.range(0.35f, 1.f);
      switch (k) {
        case 0: if (rng.chance(0.65f)) birdWarbler(pan, g); else birdWhistle(pan, g); break;
        case 1: if (rng.chance(0.55f)) birdTrill(pan, g); else birdWhistle(pan, g); break;
        case 2: birdTsee(pan, g); break;
        case 3: birdDove(pan, g * 0.6f); break;
        case 4: birdReed(pan, g); break;
        default: birdWarbler(pan, g); break;
      }
    }
    if (sched(tJungle, life * b[BI_JUNGLE] * (0.4f + 0.6f * day), 3.f, 8.f))
      jungleCall(rng.range(-0.9f, 0.9f), 0.04f * rng.range(0.4f, 1.f));
    if (sched(tWood, life * day * (b[BI_CONIFER] + 0.35f * b[BI_FOREST]), 14.f, 40.f))
      woodpecker(rng.range(-0.9f, 0.9f), 0.011f * rng.range(0.4f, 1.f));
    if (sched(tFrog, life * (b[BI_MARSH] * (0.35f + 0.65f * night) + 0.3f * b[BI_JUNGLE] * night + 0.5f * waterNear * night), 1.2f, 4.f))
      frog(rng.range(-0.9f, 0.9f), 0.05f * rng.range(0.35f, 1.f));
    if (sched(tOwl, life * night * (b[BI_FOREST] + b[BI_CONIFER] + 0.3f * b[BI_PLAINS] + 0.2f * b[BI_JUNGLE] + 0.2f * b[BI_TUNDRA]),
              15.f, 40.f))
      owl(rng.range(-0.9f, 0.9f), 0.05f * rng.range(0.4f, 1.f));
    // distant cries of the soaring birds of prey: deserts, and the mountains where they circle on thermals
    if (sched(tHawk, day * (b[BI_DESERT] + 0.3f * b[BI_SAVANNA] + 0.2f * b[BI_TUNDRA] + 0.9f * b[BI_MOUNTAIN]), 30.f, 70.f))
      hawk(rng.range(-0.8f, 0.8f), 0.018f * rng.range(0.5f, 1.f));
    if (sched(tRustle, life * (b[BI_FOREST] + b[BI_JUNGLE] + 0.5f * b[BI_PLAINS] + 0.5f * b[BI_CONIFER]), 20.f, 50.f))
      rustle(rng.range(-0.9f, 0.9f), 0.005f * rng.range(0.4f, 1.f));
    if (sched(tGull, surf * day * above * (0.3f + 0.7f * life), 7.f, 22.f))
      gull(rng.range(-0.9f, 0.9f), 0.014f * rng.range(0.4f, 1.f));
    if (sched(tPlip, waterNear * above, 1.f, 4.f)) plip(rng.range(-0.8f, 0.8f), 0.02f * waterNear * rng.range(0.4f, 1.f));
    if (sched(tBubble, under, 0.7f, 2.5f)) bubbles(rng.irange(1, 4), 0.03f * under, BUS_DIRECT);

    // -- footsteps / swimming (distance-synced)
    float spd = clampf(s.speed, 0.f, 30.f);
    if (s.swimming) {
      float strokeLen = 2.2f;
      swimDist += (spd > 0.5f ? spd : 0.5f) * BLK_DT;  // slow treading strokes when idle
      if (!wasSwimming) swimDist = 0;
      if (swimDist > strokeLen) { swimDist = 0; swimStroke(0.025f * rng.range(0.8f, 1.1f)); }
      stepDist = 0;
    } else if (s.onGround && spd > 0.3f && under < 0.5f) {
      // Game speeds are brisk (walk 4.3 m/s, run 9 m/s): long strides keep a natural cadence
      // (~2.2 steps/s walking, ~2.9 steps/s running).
      float stride = clampf(0.9f + 0.25f * spd, 0.9f, 3.2f);
      stepDist += spd * BLK_DT;
      if (stepDist > stride) { stepDist -= stride; footstep((s.running ? 0.03f : 0.022f) * rng.range(0.85f, 1.1f)); }
    } else {
      stepDist = 0.6f;  // first step comes quickly after starting to walk
    }
    wasSwimming = s.swimming;
  }

  // ------------------------------------------------------------------ audio rate
  void renderBlock(float* out, int n) {
    std::memset(wbL, 0, sizeof(float) * n); std::memset(wbR, 0, sizeof(float) * n);
    std::memset(dbL, 0, sizeof(float) * n); std::memset(dbR, 0, sizeof(float) * n);
    const float* b = bw;
    const float day = 1.f - night, above = 1.f - under;
    // ---- levels for the beds (linear amplitudes, pre-master)
    // Wind stays a quiet background: barely there under canopies, soft on open ground,
    // fuller only on summits, tundra and in high flight, and always breathing with lulls.
    const float life = groundLife();
    const float windAmt = (0.6f + 0.6f * wind) * (1.f - 0.35f * night * (1.f - storm));  // the air calms at night
    const float gEnv = 0.015f + 0.985f * gust * (0.85f + 0.15f * flutter);
    float lWind = 0.03f * (0.05f + exposure) * windAmt * gEnv;
    float lHowl = 0.0016f * sat01((exposure - 0.45f) * 1.8f) * gust * gust * windAmt * (1.f + 1.5f * storm);
    // blizzard: the gale (full exposure, no lulls) and the fine hiss of driven snow (fades with the storm in flight)
    lWind *= 1.f - 0.3f * storm;
    float lSnow = 0.0035f * storm * (0.35f + 0.65f * gust) * windAmt;
    // in flight the wind bed is that of the ground below, softer the higher (no rush of air in the ears)
    lWind *= 0.5f + 0.5f * life;
    float lPine = (0.005f * b[BI_CONIFER] * windAmt + 0.0012f * b[BI_FOREST]) * gEnv * life;
    float lDry = (0.003f * b[BI_DESERT] + 0.002f * b[BI_SAVANNA]) * gEnv * windAmt * life;
    float lBuzz = 0.0028f * b[BI_JUNGLE] * (0.6f + 0.3f * night) * life;
    float lJHiss = 0.002f * b[BI_JUNGLE] * (0.5f + 0.35f * night) * life;
    float lMarsh = 0.0015f * b[BI_MARSH] * (0.4f + 0.6f * night) * life;
    float lCic = (0.0018f * b[BI_SAVANNA] * day * day + 0.0008f * b[BI_DESERT] * day) * life;
    float lCrk = life * 0.004f * (night * (b[BI_PLAINS] + b[BI_FOREST] + b[BI_SAVANNA] + 0.6f * b[BI_MARSH] + 0.3f * b[BI_JUNGLE] +
                                   0.3f * b[BI_CONIFER] + 0.2f * b[BI_DESERT]) +
                          0.3f * day * b[BI_SAVANNA]);
    float lLap = 0.016f * waterNear * above * (1.f - 0.7f * surf);  // on a sea beach the surf takes over
    float lSurf = 0.022f * surf * above;
    // under water: no rushing noise, only a very soft, deep hum (the muffled world and bubbles do the rest)
    float lRumble = 0.0025f * under * (0.6f + 0.4f * sat01(depth / 8.f));
    // rain: a gentle hiss with a soft low patter, and single drops close by (fewer heard from the air)
    float lRain = 0.0045f * rain * (0.4f + 0.6f * life), lRainLo = 0.003f * rain * life;
    const float pDrop = rain * life * 70.f * INV_SR;

    const float cW = bwComp(130.f + 450.f * gust) * 0.6f;
    const float cHowl = bwComp(howlF / 6.f) * 0.5f;
    const float cPine = bwComp(1600.f / 0.7f), cDry = bwComp(1000.f / 0.9f), cSnow = bwComp(3800.f / 0.6f);
    const float cJ = bwComp(7200.f / 2.5f), cM = bwComp(5500.f / 2.f), cLap = bwComp(440.f) * 0.7f, cFz = bwComp(1400.f / 1.5f);
    const float cSurf = bwComp(540.f) * 0.7f, cWash = bwComp(2700.f / 0.8f);
    const float cRum = bwComp(45.f) * 0.5f, cRum2 = bwComp(120.f / 0.7f) * 0.5f;
    const float cRain = bwComp(2400.f / 0.5f), cRainLo = bwComp(520.f / 0.6f);
    float hpl, hpr;
    panGains(howlPan, 1.f, hpl, hpr);

    // slow swells advance per block
    for (Buzzer& z : buzz) { z.swPh += BLK_DT * z.swRate * TAU; if (z.swPh > TAU) z.swPh -= TAU; }
    marshSwPh += BLK_DT * 0.09f * TAU;
    if (marshSwPh > TAU) marshSwPh -= TAU;
    float marshSw = 0.55f + 0.45f * std::sin(marshSwPh);
    float buzzLvl[3];
    for (int k = 0; k < 3; ++k) { float sw = 0.5f + 0.5f * std::sin(buzz[k].swPh); buzzLvl[k] = lBuzz * sw * sw; }
    for (Cicada& c : cic) {
      c.timer -= BLK_DT;
      float target = (c.stage == 1 || c.stage == 2) ? 1.f : 0.f;
      c.env += (target - c.env) * smoothK(c.stage == 1 ? 1.5f : 1.0f, BLK_DT);
      if (c.timer <= 0) {
        c.stage = (c.stage + 1) & 3;
        c.timer = c.stage == 0 ? rng.range(4.f, 12.f) : (c.stage == 2 ? rng.range(3.f, 7.f) : 2.f);
        if (c.stage == 1) newCicada(c);
      }
    }

    const bool doBuzz = lBuzz > 1e-5f, doCic = lCic > 1e-5f, doCrk = lCrk > 1e-5f, doLap = lLap > 1e-5f;
    const bool doRum = lRumble > 1e-5f, doHowl = lHowl > 1e-5f, doPine = lPine > 1e-5f, doDry = lDry > 1e-5f;
    const bool doJ = lJHiss > 1e-5f, doM = lMarsh > 1e-5f, doSurf = lSurf > 1e-5f, doSnow = lSnow > 1e-5f;
    const bool doRain = lRain > 1e-5f;

    for (int i = 0; i < n; ++i) {
      float nl = rng.white(), nr = rng.white();
      float L = wL2.lp(wL.lp(nl)) * cW * lWind, R = wR2.lp(wR.lp(nr)) * cW * lWind;
      if (doHowl) {
        float h = howlL.bp(nl) * cHowl * lHowl, h2 = howlR.bp(nr) * cHowl * lHowl;
        L += h * hpl * 1.2f + h2 * 0.2f; R += h2 * hpr * 1.2f + h * 0.2f;
      }
      if (doPine) { L += pineL.bp(nr) * cPine * lPine; R += pineR.bp(nl) * cPine * lPine; }
      if (doDry) { L += dryL.bp(nl) * cDry * lDry; R += dryR.bp(nr) * cDry * lDry; }
      if (doSnow) { L += snowL.bp(nr) * cSnow * lSnow; R += snowR.bp(nl) * cSnow * lSnow; }
      if (doJ) { float j = jungleHiss.bp(rng.white()) * cJ * lJHiss; L += j * 0.8f; R += j * 0.8f; }
      if (doM) { float m = marshSw * lMarsh; L += marshHissL.bp(nr) * cM * m; R += marshHissR.bp(nl) * cM * m; }
      if (doBuzz) {
        for (int k = 0; k < 3; ++k) {
          Buzzer& z = buzz[k];
          z.ph += TAU * z.freq * INV_SR; if (z.ph > TAU) z.ph -= TAU;
          z.amPh += TAU * z.amF * INV_SR; if (z.amPh > TAU) z.amPh -= TAU;
          float a = 0.5f + 0.5f * std::sin(z.amPh); a *= a; a *= a;
          float v = std::sin(z.ph) * a * buzzLvl[k];
          L += v * z.gl; R += v * z.gr;
        }
      }
      if (doCic) {
        for (Cicada& c : cic) {
          if (c.env < 1e-3f) continue;
          c.amPh += TAU * c.amF * INV_SR; if (c.amPh > TAU) c.amPh -= TAU;
          float a = 0.5f + 0.5f * std::sin(c.amPh); a *= a;
          float v = c.f.bp(rng.white()) * bwComp(c.fc / 5.f) * a * c.env * lCic;
          L += v * c.gl; R += v * c.gr;
        }
      }
      if (doCrk) {
        for (Cricket& c : crickets) {
          int pi = c.t / c.pulseLen;
          bool onP = pi < c.pulses && (c.t % c.pulseLen) < c.onLen;
          c.gate += ((onP ? 1.f : 0.f) - c.gate) * 0.03f;
          c.ph += TAU * c.freq * INV_SR; if (c.ph > TAU) c.ph -= TAU;
          if (c.gate > 1e-4f) {
            float v = std::sin(c.ph) * c.gate * c.amp * lCrk;
            L += v * c.gl; R += v * c.gr;
          }
          if (++c.t >= c.period) {
            c.t = 0;
            if (rng.chance(0.08f)) newCricket(c, false);                     // another cricket takes over
            else c.period = (int)(c.period * rng.range(0.97f, 1.03f));      // natural jitter
            if (c.period < SR / 3) c.period = SR / 3;
            if (c.period > 2 * SR) c.period = 2 * SR;
          }
        }
      }
      if (doLap) {
        for (int c = 0; c < 2; ++c) {
          lapPh[c] += lapRate[c] * INV_SR;
          if (lapPh[c] >= 1.f) { lapPh[c] -= 1.f; lapRate[c] = 1.f / rng.range(1.2f, 3.0f); lapAmp[c] = rng.range(0.35f, 1.f); }
        }
        float e0 = std::sin(PI_F * lapPh[0]), e1 = std::sin(PI_F * lapPh[1]);
        e0 *= e0 * lapAmp[0]; e1 *= e1 * lapAmp[1];
        L += (lapL.lp(nl) * cLap * e0 + lapFizzL.bp(nr) * cFz * e0 * e0 * 0.35f) * lLap;
        R += (lapR.lp(nr) * cLap * e1 + lapFizzR.bp(nl) * cFz * e1 * e1 * 0.35f) * lLap;
      }
      if (doSurf) {
        float e[2], w[2];
        for (int c = 0; c < 2; ++c) {
          surfPh[c] += surfRate[c] * INV_SR;
          if (surfPh[c] >= 1.f) { surfPh[c] -= 1.f; surfRate[c] = 1.f / rng.range(6.5f, 11.f); surfAmp[c] = rng.range(0.45f, 1.f); }
          float u = surfPh[c];
          // the breaker builds up, crashes at u = 0.35 and fades; then the wash runs back up and hisses away
          float roar = u < 0.35f ? (u / 0.35f) * (u / 0.35f) * (u / 0.35f) : std::exp(-(u - 0.35f) * 6.f);
          float wash = u < 0.4f ? 0.f : sat01((u - 0.4f) * 10.f) * (1.f - (u - 0.4f) / 0.6f) * (1.f - (u - 0.4f) / 0.6f);
          e[c] = (0.12f + roar) * surfAmp[c];
          w[c] = wash * surfAmp[c];
        }
        L += (surfL2.lp(surfL.lp(nl)) * cSurf * (e[0] + 0.3f * e[1]) + washL.bp(nr) * cWash * w[0] * 0.25f) * lSurf;
        R += (surfR2.lp(surfR.lp(nr)) * cSurf * (e[1] + 0.3f * e[0]) + washR.bp(nl) * cWash * w[1] * 0.25f) * lSurf;
      }
      if (doRain) {
        L += rainL.bp(nr) * cRain * lRain + rainLoL.lp(nl) * cRainLo * lRainLo;
        R += rainR.bp(nl) * cRain * lRain + rainLoR.lp(nr) * cRainLo * lRainLo;
        float dl = 0, dr = 0;
        if (rng.chance(pDrop)) {  // a drop: a short tick ringing at its own pitch, somewhere around
          float a = rng.range(0.004f, 0.02f), pan = rng.uni();
          dl = a * (1.f - pan); dr = a * pan;
          float fc = rng.range(1800.f, 5200.f);
          dropL.set(fc, 4.f); dropR.set(fc * 1.02f, 4.f);
        }
        L += dropL.bp(dl) * 6.f; R += dropR.bp(dr) * 6.f;
      }
      wbL[i] += L; wbR[i] += R;
      if (doRum) {
        float r = rumble.lp(rng.white()) * cRum + 0.4f * rumble2.bp(nl) * cRum2;
        dbL[i] += r * lRumble; dbR[i] += r * lRumble * 0.95f;
      }
    }

    for (Voice& v : voices)
      if (v.on) {
        if (v.bus == BUS_WORLD) renderVoice(v, wbL, wbR, n, rng);
        else renderVoice(v, dbL, dbR, n, rng);
      }

    // ---- mix: muffled world bus + direct bus, master, soft limiter
    const float worldGain = 1.f - 0.8f * under;  // the world above is far away under water
    const float preGain = 12.0f * master;  // overall loudness trim (ambience around -30 dBFS, soft limiter above 0.75)
    const float relK = 1.f - std::exp(-1.f / (0.25f * SR));
    for (int i = 0; i < n; ++i) {
      float L = muffL.lp(wbL[i]) * worldGain + dbL[i];
      float R = muffR.lp(wbR[i]) * worldGain + dbR[i];
      L *= preGain; R *= preGain;
      float pk = std::fabs(L) > std::fabs(R) ? std::fabs(L) : std::fabs(R);
      if (pk > limEnv) limEnv = pk; else limEnv += (pk - limEnv) * relK;
      float g = limEnv > 0.7f ? 0.7f / limEnv : 1.f;
      L *= g; R *= g;
      // safety soft clip (transparent below 0.75)
      if (std::fabs(L) > 0.75f) L = (L > 0 ? 1.f : -1.f) * (0.75f + 0.24f * std::tanh((std::fabs(L) - 0.75f) / 0.24f));
      if (std::fabs(R) > 0.75f) R = (R > 0 ? 1.f : -1.f) * (0.75f + 0.24f * std::tanh((std::fabs(R) - 0.75f) / 0.24f));
      if (!(L == L)) L = 0;  // NaN guard
      if (!(R == R)) R = 0;
      out[2 * i] = L;
      out[2 * i + 1] = R;
    }
  }

  void render(float* out, int frames, float masterTarget) {
    while (frames > 0) {
      int n = frames < BLK ? frames : BLK;
      controlBlock(masterTarget);
      renderBlock(out, n);
      out += 2 * n;
      frames -= n;
    }
  }
};

// ---- device ------------------------------------------------------------------------------
ParamBox g_params;
ma_device g_device;
bool g_deviceOk = false;
Synth* g_synth = nullptr;
Synth* g_offline = nullptr;
unsigned g_offlineSeed = 1;

void dataCallback(ma_device* dev, void* pOut, const void* pIn, ma_uint32 frameCount) {
  (void)pIn;
#ifdef TERRA_HAS_SSE
  _mm_setcsr(_mm_getcsr() | 0x8040);  // flush-to-zero + denormals-are-zero
#endif
  Synth* syn = (Synth*)dev->pUserData;
  float* out = (float*)pOut;
  if (!syn) { std::memset(out, 0, sizeof(float) * 2 * frameCount); return; }
  g_params.read(syn->tgt);
  syn->render(out, (int)frameCount, g_master.load(std::memory_order_relaxed));
}

}  // namespace

namespace audio {

bool init() {
  if (g_deviceOk) return true;
  g_synth = new (std::nothrow) Synth(0xC0FFEEu);
  if (!g_synth) return false;
  ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
  cfg.playback.format = ma_format_f32;
  cfg.playback.channels = 2;
  cfg.sampleRate = SAMPLE_RATE;
  cfg.dataCallback = dataCallback;
  cfg.pUserData = g_synth;
  cfg.periodSizeInMilliseconds = 20;
  if (ma_device_init(nullptr, &cfg, &g_device) != MA_SUCCESS) {
    delete g_synth; g_synth = nullptr;
    return false;
  }
  if (ma_device_start(&g_device) != MA_SUCCESS) {
    ma_device_uninit(&g_device);
    delete g_synth; g_synth = nullptr;
    return false;
  }
  g_deviceOk = true;
  return true;
}

void shutdown() {
  if (g_deviceOk) {
    ma_device_uninit(&g_device);  // stops the device and joins the audio thread
    g_deviceOk = false;
  }
  delete g_synth; g_synth = nullptr;
  delete g_offline; g_offline = nullptr;
}

void setMasterVolume(float v01) { g_master.store(clampf(v01, 0.f, 1.f), std::memory_order_relaxed); }

void update(const AudioState& s, float dt) {
  (void)dt;
  g_params.write(s);
}

void event(AudioEvent e) {
  if ((int)e < 0 || (int)e >= AE_COUNT) return;
  g_evCount[e].fetch_add(1, std::memory_order_acq_rel);
}

void resetOffline(unsigned seed) {
  delete g_offline;
  g_offlineSeed = seed;
  g_offline = new Synth(seed);  // created now so events posted afterwards are heard
  g_offline->master = g_master.load();
}

void renderOffline(float* stereoOut, int frames, const AudioState& s) {
  if (!g_offline) {
    g_offline = new Synth(g_offlineSeed);
    g_offline->master = g_master.load();
  }
#ifdef TERRA_HAS_SSE
  unsigned csr = _mm_getcsr();
  _mm_setcsr(csr | 0x8040);
#endif
  g_offline->tgt = s;
  g_offline->render(stereoOut, frames, g_master.load(std::memory_order_relaxed));
#ifdef TERRA_HAS_SSE
  _mm_setcsr(csr);
#endif
}

}  // namespace audio
