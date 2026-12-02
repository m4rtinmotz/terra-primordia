// Terra Primordia - an infinite, procedurally generated prehistoric world.
// C++17 / OpenGL 3.3 core / GLFW. No external assets: everything is generated in code.

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <cmath>
#include <string>
#include <vector>
#include <unordered_set>
#include <algorithm>
#include <chrono>
#include <thread>
#include <memory>
#include <cctype>

#include "gl.h"
#include "mathx.h"
#include "worldgen.h"
#include "chunks.h"
#include "species.h"
#include "fauna.h"
#include "render.h"
#include "shaders.h"
#include "settings.h"
#include "ui.h"
#include "audio.h"
#include "structures.h"
#include "storm.h"
#include "weather.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
extern "C" {
__declspec(dllexport) DWORD NvOptimusEnablement = 0x00000001;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

extern FILE* gLogFile;
static const char* SETTINGS_PATH = "terra_primordia_settings.ini";
static const double REBASE_STEP = 4096.0;  // floating origin moves by multiples of this

// ============================================================== atmosphere / time of day
struct Atmos {
  vec3 sunDir, moonDir, lightDir, lightCol, skyAmb, groundAmb, fogCol, zenith, sunGlow;
  float fogDensity, fogHeight, fogEnd, mist, exposure, night, shadowStrength;
  float haze = 0.0f;  // extra near haze (jungle interior): see applyFog
};
static vec3 srgbToLin(vec3 c) { return vec3(std::pow(c.x, 2.2f), std::pow(c.y, 2.2f), std::pow(c.z, 2.2f)); }

// worldEnd: horizontal distance where the drawn world ends (the haze hides it completely there)
static Atmos computeAtmos(float hours, const float* bw, float worldEnd) {
  Atmos a;
  float ang = (hours - 6.0f) / 12.0f * PI;
  a.sunDir = normalize(vec3(std::cos(ang) * 0.92f, std::sin(ang), 0.38f));
  a.moonDir = normalize(vec3(-std::cos(ang) * 0.85f, -std::sin(ang) * 0.95f + 0.15f, -0.45f));
  float e = a.sunDir.y;
  struct Key { float e; vec3 zen, hor, sun, glow; };
  static const Key K[] = {
      {-1.00f, {0.018f, 0.024f, 0.060f}, {0.050f, 0.065f, 0.110f}, {0, 0, 0}, {0, 0, 0}},
      {-0.25f, {0.020f, 0.028f, 0.070f}, {0.060f, 0.075f, 0.125f}, {0, 0, 0}, {0, 0, 0}},
      {-0.08f, {0.070f, 0.090f, 0.220f}, {0.360f, 0.260f, 0.320f}, {0, 0, 0}, {0.40f, 0.14f, 0.06f}},
      {0.00f, {0.180f, 0.290f, 0.540f}, {0.900f, 0.560f, 0.350f}, {1.0f, 0.45f, 0.20f}, {0.95f, 0.45f, 0.18f}},
      {0.12f, {0.260f, 0.440f, 0.760f}, {0.860f, 0.740f, 0.620f}, {1.0f, 0.78f, 0.55f}, {0.70f, 0.45f, 0.22f}},
      {0.35f, {0.240f, 0.460f, 0.840f}, {0.690f, 0.790f, 0.900f}, {1.0f, 0.95f, 0.86f}, {0.40f, 0.34f, 0.24f}},
      {1.00f, {0.200f, 0.420f, 0.820f}, {0.630f, 0.770f, 0.920f}, {1.0f, 0.97f, 0.90f}, {0.32f, 0.30f, 0.22f}},
  };
  int n = sizeof(K) / sizeof(K[0]);
  int k = 0;
  while (k < n - 2 && e > K[k + 1].e) k++;
  float t = clampf((e - K[k].e) / (K[k + 1].e - K[k].e), 0, 1);
  t = t * t * (3 - 2 * t);
  vec3 zen = lerp(K[k].zen, K[k + 1].zen, t), hor = lerp(K[k].hor, K[k + 1].hor, t);
  vec3 sun = lerp(K[k].sun, K[k + 1].sun, t), glow = lerp(K[k].glow, K[k + 1].glow, t);
  // biome ambience: warm dusty haze in dry lands, pale cold air in the tundra, humid green-grey in wetlands
  float dry = bw[BI_DESERT] + bw[BI_SAVANNA] * 0.6f, cold = bw[BI_TUNDRA] + bw[BI_MOUNTAIN] * 0.7f + bw[BI_CONIFER] * 0.3f;
  float wet = bw[BI_MARSH] + bw[BI_JUNGLE] * 0.6f;
  hor = lerp(hor, hor * vec3(1.08f, 0.98f, 0.86f), dry * 0.6f);
  hor = lerp(hor, hor * vec3(0.95f, 1.0f, 1.07f) + vec3(0.03f), cold * 0.5f);
  hor = lerp(hor, hor * vec3(0.94f, 1.0f, 0.95f), wet * 0.4f);
  a.zenith = srgbToLin(zen);
  a.fogCol = srgbToLin(hor);
  a.sunGlow = srgbToLin(glow) * 1.4f;
  a.night = 1.0f - smoothstepf(-0.22f, 0.02f, e);
  float sunI = smoothstepf(-0.04f, 0.10f, e);
  float moonI = smoothstepf(-0.04f, 0.12f, a.moonDir.y) * a.night;
  if (e > -0.03f) {
    a.lightDir = a.sunDir;
    a.lightCol = srgbToLin(sun) * 3.0f * sunI;
  } else {
    a.lightDir = a.moonDir;
    a.lightCol = srgbToLin(vec3(0.62f, 0.72f, 1.0f)) * 0.42f * moonI;
  }
  a.shadowStrength = e > -0.03f ? sunI : moonI * smoothstepf(-0.03f, -0.12f, e);
  a.skyAmb = a.zenith * 0.9f + a.fogCol * 0.45f + vec3(0.020f, 0.026f, 0.050f) * a.night;
  a.groundAmb = a.skyAmb * vec3(0.30f, 0.33f, 0.22f) + a.lightCol * 0.03f;
  float dawn = std::exp(-std::pow((hours - 6.6f) / 1.4f, 2.0f)) + std::exp(-std::pow((hours - 18.6f) / 1.2f, 2.0f)) * 0.5f;
  a.mist = 0.10f + 0.55f * dawn + 0.18f * a.night + wet * 0.30f + cold * 0.08f;
  // aerial perspective: exponential haze thinning with altitude (scale height 1.5 km). Half the contrast is
  // gone after ~9 km at sea level; from a summit, or looking up at one, the air is much clearer.
  a.fogDensity = 7.5e-5f * (1.0f + 0.35f * a.night) * (1.0f + 0.3f * dry + 0.15f * wet) + a.mist * 3.0e-5f;
  a.fogHeight = 1500.0f;
  a.fogEnd = worldEnd;
  a.exposure = lerpf(1.0f, 2.1f, a.night);
  return a;
}

// ============================================================== weather
// Clouds, rain and wet air on top of the time of day (before the biome air): an overcast sky hides the sun
// (flat, shadowless, greyer light and a grey horizon), rain shortens the sight and wets the air.
static void applyWeather(Atmos& a, const Weather& w) {
  float o = smoothstepf(0.45f, 1.0f, w.cloud);
  auto grey = [](vec3 c) { float l = c.x * 0.3f + c.y * 0.6f + c.z * 0.1f; return vec3(l * 0.96f, l * 0.99f, l * 1.04f); };
  float dim = 1.0f - 0.18f * o - 0.15f * w.rain;
  a.fogCol = lerp(a.fogCol, grey(a.fogCol), 0.65f * o) * dim;
  a.zenith = lerp(a.zenith, a.fogCol * 0.95f, 0.75f * o);
  a.lightCol = a.lightCol * (1.0f - 0.8f * o);
  a.shadowStrength *= 1.0f - 0.85f * o;
  a.skyAmb = lerp(a.skyAmb, grey(a.skyAmb) * 1.2f, 0.6f * o) * dim;
  a.groundAmb = lerp(a.groundAmb, grey(a.groundAmb) * 1.2f, 0.6f * o) * dim;
  a.sunGlow = a.sunGlow * (1.0f - 0.8f * o);
  a.fogDensity *= 1.0f + 1.5f * o + 5.0f * w.rain;
  a.mist += 0.25f * w.wet + 0.15f * w.rain;
}

// ============================================================== biome ambience
// Each biome has its own air, applied on top of the time of day (not under water):
//  - jungle: a humid green-grey haze under the canopy, soft green light (fades above the canopy);
//  - mountains: a blizzard that never stops, a volume in the world (storm.h): ~40-90 m of sight inside breathing
//    with the gusts, a white wall seen from outside, a layer ~150 m thick seen from the air; inside: flat
//    shadowless light, driven snow;
//  - every other biome a haze of its own colour and depth: crisp blue plains air, green-gold forest, golden
//    savanna, ochre desert dust, pale lavender tundra, blue-grey taiga (misty mornings), grey-green marsh mist
//    (with low mist lying on the water);
//  - tundra: pale, cold and flat light; desert: harsh, warm light;
//  - savanna: golden light and a warm hazy horizon; forest: a slightly mellow, green-gold light.
struct Ambience {
  float storm = 0;  // 0..1 blizzard around the eye (light, particles, wind, sound)
  float gust = 0;   // 0..1 current storm gust
  float sigma = 0;  // extinction inside the storm volume (1/m)
  vec3 stormCol;    // colour of the driven snow
};
static Ambience biomeAmbience(Atmos& a, const Weather& w, const float* sb, float aboveGround, float stormHere, float hours,
                               float t) {
  Ambience am;
  auto lumOf = [](vec3 c) { return c.x * 0.3f + c.y * 0.6f + c.z * 0.1f; };
  const float lum = lumOf(a.fogCol);
  am.gust = clampf(0.5f + 0.32f * std::sin(t * 0.29f) + 0.18f * std::sin(t * 0.71f + 2.0f) + 0.1f * std::sin(t * 1.9f), 0.0f, 1.0f);
  // ~95 % white at this sight distance: ~150-250 m on an average day, ~60-110 m when the weather is at its worst
  am.sigma = 3.0f / lerpf(lerpf(320.0f, 110.0f, w.storm), lerpf(200.0f, 60.0f, w.storm), am.gust);
  am.stormCol = lerp(vec3(0.84f, 0.88f, 0.97f) * 1.2f * lum, a.fogCol, 0.25f);
  const float morning = std::exp(-std::pow((hours - 7.0f) / 1.8f, 2.0f));
  float haze = 0.0f;
  vec3 hazeCol = a.fogCol;
  float hazeW = 0.0f;  // weight of the haze colour over the plain sky colour
  auto addHaze = [&](float amount, float density, vec3 col, float colW = 1.0f) {
    if (amount <= 0.001f) return;
    haze = std::max(haze, density * amount);
    float cw = amount * colW;
    hazeCol = lerp(hazeCol, col * lum, cw / std::max(hazeW + cw, 1e-3f));
    hazeW += cw;
  };
  // each biome's own air (hundreds of metres to a few km of sight, no two alike), thinner from the air
  float low = 1.0f - smoothstepf(30.0f, 160.0f, aboveGround);
  addHaze(sb[BI_PLAINS] * low, 0.00035f, vec3(0.74f, 0.90f, 1.18f));                          // crisp blue air
  addHaze(sb[BI_FOREST] * low, 0.0013f, vec3(0.92f, 1.06f, 0.70f));                           // green-gold
  addHaze(sb[BI_SAVANNA] * low, 0.0011f, vec3(1.00f, 1.00f, 0.70f));                          // golden
  addHaze(sb[BI_DESERT] * low, 0.0019f, vec3(1.03f, 1.00f, 0.80f));                           // beige dust
  addHaze(sb[BI_TUNDRA] * low, 0.0016f, vec3(1.00f, 0.95f, 1.14f));                           // pale lavender
  addHaze(sb[BI_CONIFER] * low, 0.0022f * (1.0f + 1.0f * morning), vec3(0.78f, 0.90f, 1.06f));  // blue-grey
  addHaze(sb[BI_MARSH] * low, 0.0042f * (1.0f + 0.6f * morning), vec3(0.84f, 0.96f, 0.76f));  // grey-green
  // low mist lying on the wetlands (height mist near the water level: also seen from the air)
  a.mist += (sb[BI_MARSH] * (0.5f + 0.4f * morning) + sb[BI_CONIFER] * 0.2f * morning) *
            (1.0f - 0.5f * smoothstepf(60.0f, 500.0f, aboveGround));
  // rain: grey veils a few hundred metres deep
  addHaze(w.rain * (1.0f - smoothstepf(200.0f, 600.0f, aboveGround)), 0.0026f, vec3(0.86f, 0.90f, 0.96f), 0.6f);
  // jungle interior
  float jung = smoothstepf(0.25f, 0.85f, sb[BI_JUNGLE]) * (1.0f - smoothstepf(25.0f, 70.0f, aboveGround));
  addHaze(jung, 0.0075f, vec3(0.70f, 0.92f, 0.64f) * 0.8f, 0.75f);
  if (jung > 0.001f) {
    a.lightCol = a.lightCol * lerp(vec3(1.0f), vec3(0.90f, 1.0f, 0.78f), jung);
    a.skyAmb = a.skyAmb * lerp(vec3(1.0f), vec3(0.66f, 0.82f, 0.58f), jung);
    a.groundAmb = a.groundAmb * lerp(vec3(1.0f), vec3(0.80f, 0.92f, 0.70f), jung);
    a.sunGlow = a.sunGlow * (1.0f - 0.6f * jung);
  }
  // dry lands: harsh warm sun and a dusty ochre distance; golden savanna light; mellow forest light
  float desert = sb[BI_DESERT], savanna = sb[BI_SAVANNA];
  a.lightCol = a.lightCol * lerp(vec3(1.0f), vec3(1.12f, 1.0f, 0.80f), desert * 0.8f + savanna * 0.7f);
  a.fogDensity *= (1.0f + 3.0f * desert + 1.0f * savanna) * (1.0f - 0.35f * sb[BI_PLAINS]);  // dust; crisp plains air
  a.lightCol = a.lightCol * lerp(vec3(1.0f), vec3(1.02f, 1.0f, 0.90f), sb[BI_FOREST] * 0.6f);
  a.lightCol = a.lightCol * lerp(vec3(1.0f), vec3(0.92f, 0.96f, 1.06f), sb[BI_TUNDRA] * 0.6f);
  a.shadowStrength *= 1.0f - 0.25f * sb[BI_TUNDRA];
  // inside the blizzard: the sun is a pale disc somewhere, flat diffuse light
  float bl = stormHere * (0.45f + 0.55f * w.storm);
  am.storm = bl;
  if (bl > 0.001f) {
    vec3 white = am.stormCol;
    a.lightCol = a.lightCol * (1.0f - 0.75f * bl);  // the sun is a pale disc somewhere: flat, diffuse light
    a.skyAmb = lerp(a.skyAmb, white * 0.95f, bl * 0.8f);
    a.groundAmb = lerp(a.groundAmb, white * 0.55f, bl * 0.8f);
    a.sunGlow = a.sunGlow * (1.0f - bl);
    a.shadowStrength *= 1.0f - 0.85f * bl;
  }
  a.haze = haze;
  // the horizon takes the colour of the air (warm hues keep green >= red: blended into the blue zenith, a red
  // cast turns lilac); dawn and dusk keep most of their own colours
  float day = smoothstepf(0.04f, 0.3f, a.sunDir.y);
  if (hazeW > 0.0f) a.fogCol = lerp(a.fogCol, hazeCol, std::min(1.0f, hazeW) * lerpf(0.3f, 0.9f, day));
  return am;
}

// How much of the sun the eye sees past the terrain (0: behind a ridge .. 1). The sunlit glow of the haze is
// light scattered towards the eye by sunlit air: in the shade of a mountain at sunrise there is none.
static float sunVisibility(const ChunkManager& cm, double x, double z, float eyeY, vec3 sun) {
  float hl = std::sqrt(sun.x * sun.x + sun.z * sun.z);
  if (sun.y < -0.1f || hl < 1e-3f) return 1.0f;
  float dx = sun.x / hl, dz = sun.z / hl, slope = sun.y / hl, vis = 1.0f;
  for (float t = 30.0f; t < 9000.0f && vis > 0.0f; t *= 1.18f) {
    float clear = eyeY + t * slope - cm.height(x + dx * t, z + dz * t);  // air between the sun ray and the ground
    vis = std::min(vis, smoothstepf(-0.01f * t, 0.03f * t, clear));
  }
  return vis;
}

// ============================================================== app state
struct Options {
  uint32_t seed = 0;
  bool seedSet = false;
  float startHour = 8.5f;
  const char* screenshot = nullptr;
  int frames = 0;
  bool posSet = false;
  double px = 0, pz = 0;
  bool lookSet = false;
  float yaw = 0, pitch = 0;
  int width = 0, height = 0;
  int msaa = -1;
  bool fullscreen = false;
  bool flyStart = false;
  float flyHeight = 0;
  int biome = -1;
  bool site = false, dive = false, menu = false;
  float diveDepth = 2.8f;  // --dive [DEPTH]: depth of the feet under the surface (m)
  bool frozen = false;  // --frozen: start on the nearest frozen lake
  int siteType = -1;  // --sitetype N: like --site but only that structure type (searches farther)
  int siteNth = 0;    // --siten K: pick the K-th nearest matching site instead of the nearest
  float walk = 0;          // --walk S J: test mode walks forward for S seconds (J=1: jumping; S>=100: stands
                           // for S-100 s; with --fly: dropped from there), logging the body
  bool walkJump = false;
  float siteView = 0;  // --siteview D: viewing distance from the site centre (m)
  int preset = -1;
  float weather = -1;  // --weather S: fixed storminess 0 (clear) .. 1 (rain, the mountain storm at its worst)
  int peek = -1;
  float fov = 0;
  bool audio = false;
  // --model plant|species|creature ID: renders one mesh on a neutral stage (asset preview)
  int modelKind = -1, modelId = 0, modelDetail = 0;
  bool mapHypso = false;            // --maph: same, coloured by height
  const char* mapPath = nullptr;  // --map file.bmp SIZE_M: top-down overview of the world, then exit
  float mapSize = 16000;
  bool worldHash = false;         // --worldhash: hash of the static content around the start, then exit
  bool colCheck = false;          // --colcheck: what of each species collides (solid wood, trunk at body height), then exit
  int siteStats = 0;              // --sitestats R: site counts / spacing / mesh cost over (2R+1)^2 regions, then exit
  float modelYaw = 35;
};

struct Player {
  vec3 pos;  // feet, render-local frame
  vec3 vel;
  float yaw = 0, pitch = 0;
  bool onGround = false, fly = false, swimming = false;
  float bob = 0, bobAmt = 0, fovBoost = 0;
};

static GLFWwindow* gWin = nullptr;
static bool gCaptured = false, gFirstMouse = true;
static double gLastX = 0, gLastY = 0;
static float gDX = 0, gDY = 0, gWheel = 0;
static bool gClicked = false, gFocusLost = false, gFocusGained = false;
static double gIgnoreClicksUntil = 0;  // swallow the click that re-focuses the window (Alt-Tab back)
static bool gKeyPrev[GLFW_KEY_LAST + 1] = {};
static bool gFullscreen = false;
static int gWinX = 100, gWinY = 100, gWinW = 1280, gWinH = 720;

// ------------------------------------------------------------------ ambient particles: falling leaves
// Which species shed leaves (palette, rate). Tree species not listed here shed green leaves when they mostly grow
// in the jungle and autumn-coloured ones otherwise, so new trees get falling leaves for free.
struct LeafStyle { int pal = -1; float rate = 0; };
static const std::vector<LeafStyle>& leafStyles() {
  static const std::vector<LeafStyle> st = [] {
    std::vector<LeafStyle> v(NSPECIES);
    int n = 0;
    const PlaceRule* rules = placeRules(n);
    for (int i = 0; i < n; i++) {
      const PlaceRule& r = rules[i];
      if (!(r.flags & PF_TREE) || speciesDef(r.species).boundHeight < 4.0f) continue;
      float other = 0;
      for (int b = 0; b < BI_COUNT; b++) if (b != BI_JUNGLE) other = std::max(other, r.dens[b]);
      v[r.species] = {r.dens[BI_JUNGLE] > other ? LP_JUNGLE : LP_AUTUMN, 0.7f};
    }
    auto set = [&](int sp, int pal, float rate) { v[sp] = {pal, rate}; };
    set(SP_BROADLEAF_A, LP_AUTUMN, 1.0f);
    set(SP_BROADLEAF_B, LP_AUTUMN, 1.0f);
    set(plantSpecies(PL_GINKGO), LP_GOLDEN, 0.9f);
    set(plantSpecies(PL_JUNGLE_GIANT), LP_JUNGLE, 1.0f);
    set(plantSpecies(PL_ACACIA), LP_DRY, 0.5f);
    set(plantSpecies(PL_BAOBAB), LP_DRY, 0.4f);
    set(plantSpecies(PL_CYPRESS), LP_RUST, 0.6f);
    set(plantSpecies(PL_BIRCH), LP_GOLDEN, 0.7f);
    set(plantSpecies(PL_LARCH), LP_GOLDEN, 0.4f);
    set(plantSpecies(PL_PALM), LP_JUNGLE, 0.3f);
    set(SP_TREEFERN_A, LP_JUNGLE, 0.25f);
    set(SP_TREEFERN_B, LP_JUNGLE, 0.25f);
    for (int sp : {(int)SP_CONIFER_A, (int)SP_CONIFER_B, (int)SP_ARAUCARIA, (int)SP_CYCAD, plantSpecies(PL_SNOW_PINE), plantSpecies(PL_STONE_PINE), plantSpecies(PL_SCALE_TREE),
                   plantSpecies(PL_DRAGON_TREE)})
      v[sp] = {};
    return v;
  }();
  return st;
}

// Collects the leaf-shedding crowns within 'radius' of the eye (local frame, at most MAXSRC kept by reservoir
// sampling) and returns the summed shedding weight of all of them.
static float gatherLeafSources(const ChunkManager& cm, double ox, double oz, vec3 eye, float radius,
                               std::vector<LeafSource>& out, Rng& rng) {
  const size_t MAXSRC = 160;
  out.clear();
  const auto& st = leafStyles();
  double ax = ox + eye.x, az = oz + eye.z;
  float total = 0;
  uint32_t seen = 0;
  for (int64_t cz = (int64_t)std::floor((az - radius) / CHUNK_SIZE); cz <= (int64_t)std::floor((az + radius) / CHUNK_SIZE); cz++)
    for (int64_t cx = (int64_t)std::floor((ax - radius) / CHUNK_SIZE); cx <= (int64_t)std::floor((ax + radius) / CHUNK_SIZE); cx++) {
      const Chunk* c = cm.find(cx, cz);
      if (!c || !c->cpu) continue;
      const ChunkCPU& d = *c->cpu;
      float lx = (float)(ax - d.ox), lz = (float)(az - d.oz);
      for (int sp = 0; sp < NSPECIES; sp++) {
        if (st[sp].rate <= 0) continue;
        const SpeciesDef& def = speciesDef(sp);
        for (int b = 0; b < NSUBC; b++) {
          const SubRange& R = d.ranges[sp][b];
          if (!R.count || lx < R.mn[0] - radius || lx > R.mx[0] + radius || lz < R.mn[2] - radius || lz > R.mx[2] + radius) continue;
          for (int k = 0; k < R.count; k++) {
            const VegInstance& in = d.veg[R.start + k];
            float dx = in.x - lx, dz = in.z - lz;
            if (dx * dx + dz * dz > radius * radius) continue;
            LeafSource s;
            s.c = vec3((float)(d.ox + in.x - ox), in.y + def.boundHeight * in.scale * 0.72f, (float)(d.oz + in.z - oz));
            s.r = std::max(def.boundRadius * in.scale * 0.6f, 1.0f);
            s.pal = st[sp].pal;
            s.rate = clampf(st[sp].rate * s.r / 4.0f, 0.1f, 1.0f);  // big crowns shed more
            total += s.rate;
            seen++;
            if (out.size() < MAXSRC) out.push_back(s);
            else { uint32_t j = rng.next() % seen; if (j < MAXSRC) out[j] = s; }
          }
        }
      }
    }
  return total;
}

// Mouse capture (hidden, locked cursor for mouse look). Never captured while the window has no focus:
// the OS owns the cursor then, and a capture requested in the background makes it vanish on return.
static void setCapture(bool c) {
  if (c && !glfwGetWindowAttrib(gWin, GLFW_FOCUSED)) c = false;
  if (c == gCaptured && glfwGetInputMode(gWin, GLFW_CURSOR) == (c ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL)) return;
  gCaptured = c;
  glfwSetInputMode(gWin, GLFW_CURSOR, c ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
  if (glfwRawMouseMotionSupported()) glfwSetInputMode(gWin, GLFW_RAW_MOUSE_MOTION, c ? GLFW_TRUE : GLFW_FALSE);
  gFirstMouse = true;
}
static void cursorCb(GLFWwindow*, double x, double y) {
  if (!gCaptured) return;
  if (gFirstMouse) { gLastX = x; gLastY = y; gFirstMouse = false; return; }
  gDX += (float)(x - gLastX);
  gDY += (float)(y - gLastY);
  gLastX = x; gLastY = y;
}
static void mouseBtnCb(GLFWwindow*, int button, int action, int) {
  if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS && glfwGetTime() >= gIgnoreClicksUntil) gClicked = true;
}
static void scrollCb(GLFWwindow*, double, double dy) { gWheel += (float)dy; }
// Focus loss releases the cursor right away (the pause menu opens on the next frame); focus gain never
// re-captures by itself: the player resumes from the menu, and the click that brought the window back is ignored.
static void focusCb(GLFWwindow* w, int focused) {
  if (!focused) {
    gFocusLost = true;
    if (gCaptured) {
      gCaptured = false;
      glfwSetInputMode(w, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
      if (glfwRawMouseMotionSupported()) glfwSetInputMode(w, GLFW_RAW_MOUSE_MOTION, GLFW_FALSE);
    }
  } else {
    gIgnoreClicksUntil = glfwGetTime() + 0.3;
    gClicked = false;
    gFocusGained = true;
  }
  gDX = gDY = 0;
  gFirstMouse = true;
}
static bool pressed(int key) {
  bool now = glfwGetKey(gWin, key) == GLFW_PRESS;
  bool was = gKeyPrev[key];
  gKeyPrev[key] = now;
  return now && !was;
}
static bool down(int key) { return glfwGetKey(gWin, key) == GLFW_PRESS; }

static void setFullscreen(bool on) {
  if (on == gFullscreen) return;
  GLFWmonitor* mon = glfwGetPrimaryMonitor();
  if (on) {
    glfwGetWindowPos(gWin, &gWinX, &gWinY);
    glfwGetWindowSize(gWin, &gWinW, &gWinH);
    const GLFWvidmode* vm = glfwGetVideoMode(mon);
    glfwSetWindowMonitor(gWin, mon, 0, 0, vm->width, vm->height, vm->refreshRate);
  } else {
    glfwSetWindowMonitor(gWin, nullptr, gWinX, gWinY, gWinW, gWinH, 0);
  }
  gFullscreen = on;
}

// Deterministic start position: first comfortable dry spot on a spiral around the world origin.
static void findStart(const WorldGen& g, double& sx, double& sz) {
  for (int i = 0; i < 4000; i++) {
    float a = i * 0.75f, r = 40.0f + i * 6.0f;
    double x = std::cos(a) * r, z = std::sin(a) * r;
    Macro m = g.macro(x, z);
    if (m.cont < 0.12f) continue;  // inland, away from the sea
    float w[BI_COUNT];
    g.biomeWeightsFrom(m, w);
    if (w[BI_PLAINS] + w[BI_FOREST] < 0.6f) continue;  // a mild, open start (plains or temperate forest)
    float h = g.heightSlow(x, z);
    if (h < WATER_LEVEL + 1.5f || h > WATER_LEVEL + 120.0f) continue;
    float hx = g.heightSlow(x + 4, z), hz = g.heightSlow(x, z + 4);
    if (std::fabs(hx - h) > 1.2f || std::fabs(hz - h) > 1.2f) continue;
    sx = x; sz = z;
    return;
  }
  sx = 0; sz = 0;
}

static Options parseArgs(int argc, char** argv) {
  Options o;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    auto next = [&](double def) { return i + 1 < argc ? std::atof(argv[++i]) : def; };
    if (a == "--seed" && i + 1 < argc) { o.seed = (uint32_t)std::strtoul(argv[++i], nullptr, 10); o.seedSet = true; }
    else if (a == "--time") o.startHour = (float)next(8.5);
    else if (a == "--screenshot" && i + 1 < argc) o.screenshot = argv[++i];
    else if (a == "--frames") o.frames = (int)next(60);
    else if (a == "--pos") { o.px = next(0); o.pz = next(0); o.posSet = true; }
    else if (a == "--look") { o.yaw = (float)next(0); o.pitch = (float)next(0); o.lookSet = true; }
    else if (a == "--size") { o.width = (int)next(1280); o.height = (int)next(720); }
    else if (a == "--nomsaa") o.msaa = 0;
    else if (a == "--fullscreen") o.fullscreen = true;
    else if (a == "--fly") { o.flyStart = true; o.flyHeight = (float)next(60); }
    else if (a == "--biome") o.biome = (int)next(0);
    else if (a == "--frozen") o.frozen = true;
    else if (a == "--weather") o.weather = (float)next(0);
    else if (a == "--site") o.site = true;
    else if (a == "--sitetype") { o.site = true; o.siteType = (int)next(0); }
    else if (a == "--siten") o.siteNth = (int)next(0);
    else if (a == "--siteview") o.siteView = (float)next(0);
    else if (a == "--walk") { o.walk = (float)next(5); o.walkJump = next(0) > 0.5; }
    else if (a == "--dive") { o.dive = true; if (i + 1 < argc && std::isdigit((unsigned char)argv[i + 1][0])) o.diveDepth = (float)next(2.8); }
    else if (a == "--menu") o.menu = true;
    else if (a == "--preset") o.preset = (int)next(2);
    else if (a == "--peek") o.peek = (int)next(0);
    else if (a == "--fov") o.fov = (float)next(75);
    else if (a == "--audio") o.audio = true;
    else if (a == "--model" && i + 2 < argc) {
      std::string k = argv[++i];
      o.modelKind = k == "species" ? 0 : (k == "plant" ? 1 : (k == "creature" ? 2 : -1));
      o.modelId = std::atoi(argv[++i]);
    }
    else if (a == "--detail") o.modelDetail = (int)next(0);
    else if ((a == "--map" || a == "--maph") && i + 1 < argc) { o.mapHypso = a == "--maph"; o.mapPath = argv[++i]; o.mapSize = (float)next(16000); }
    else if (a == "--worldhash") o.worldHash = true;
    else if (a == "--colcheck") o.colCheck = true;
    else if (a == "--sitestats") o.siteStats = (int)next(40);
    else if (a == "--yaw") o.modelYaw = (float)next(35);
  }
  return o;
}

static TpGLProc getProc(const char* name) { return glfwGetProcAddress(name); }
static void glfwErr(int code, const char* desc) { logf("GLFW error %d: %s\n", code, desc); }

// ============================================================== rendering of the streamed world
struct VisChunk { Chunk* c; vec3 off; float dist; };

struct WorldRenderer {
  GLuint terrainIbo[4] = {0, 0, 0, 0};
  int terrainCount[4] = {0, 0, 0, 0};
  GLuint speciesVao[NSPECIES][3];
  GpuMesh speciesMesh[NSPECIES][3];
  GLuint grassVao = 0;
  GpuMesh grassMesh;
  float fogCull = 1e9f;  // vegetation beyond this is fully hidden by the near haze (dense jungle air)

  void init(uint32_t seed) {
    auto gidx = [](int i, int j) { return (uint32_t)(j * CV + i); };
    auto sidx = [](int side, int t) { return (uint32_t)(CV * CV + side * CV + t); };
    for (int l = 0; l < 4; l++) {
      int s = 1 << l;
      std::vector<uint32_t> idx;
      for (int j = 0; j < CHUNK_CELLS; j += s)
        for (int i = 0; i < CHUNK_CELLS; i += s) {
          uint32_t a = gidx(i, j), b = gidx(i + s, j), c = gidx(i, j + s), d = gidx(i + s, j + s);
          idx.insert(idx.end(), {a, c, d, a, d, b});
        }
      for (int t = 0; t < CHUNK_CELLS; t += s) {
        uint32_t e[4][2] = {{gidx(t, 0), gidx(t + s, 0)}, {gidx(t, CHUNK_CELLS), gidx(t + s, CHUNK_CELLS)},
                            {gidx(0, t), gidx(0, t + s)}, {gidx(CHUNK_CELLS, t), gidx(CHUNK_CELLS, t + s)}};
        for (int side = 0; side < 4; side++) {
          uint32_t s0 = sidx(side, t), s1 = sidx(side, t + s);
          idx.insert(idx.end(), {e[side][0], e[side][1], s1, e[side][0], s1, s0});
        }
      }
      glGenBuffers(1, &terrainIbo[l]);
      glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, terrainIbo[l]);
      glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(idx.size() * 4), idx.data(), GL_STATIC_DRAW);
      terrainCount[l] = (int)idx.size();
    }
    for (int s = 0; s < NSPECIES; s++)
      for (int l = 0; l < 3; l++) {
        speciesMesh[s][l] = uploadMesh(buildSpeciesMesh(s, l, seed));
        speciesVao[s][l] = makeVegVao(speciesMesh[s][l]);
      }
    grassMesh = uploadMesh(buildSpecies(SP_GRASS, 0, seed));
    grassVao = makeVegVao(grassMesh);
  }

  static float aabbDist(const float* mn, const float* mx, vec3 off, vec3 from) {
    float dx = std::max(std::max(mn[0] + off.x - from.x, from.x - (mx[0] + off.x)), 0.0f);
    float dz = std::max(std::max(mn[2] + off.z - from.z, from.z - (mx[2] + off.z)), 0.0f);
    return std::sqrt(dx * dx + dz * dz);
  }

  void drawTerrain(Program& p, const std::vector<VisChunk>& vis, const Frustum& f, vec3 from, float maxDist, int minLod) {
    for (const VisChunk& v : vis) {
      const ChunkCPU& d = *v.c->cpu;
      vec3 mn = v.off + vec3(0, d.minH - 6.0f, 0), mx = v.off + vec3(CHUNK_SIZE, d.maxH, CHUNK_SIZE);
      float dx = std::max(std::max(mn.x - from.x, from.x - mx.x), 0.0f), dz = std::max(std::max(mn.z - from.z, from.z - mx.z), 0.0f);
      float dd = std::sqrt(dx * dx + dz * dz);
      if (dd > maxDist || !f.aabbVisible(mn, mx)) continue;
      int l = dd < 180.f ? 0 : (dd < 420.f ? 1 : (dd < 800.f ? 2 : 3));
      l = std::max(l, minLod);
      p.v3("uOffset", v.off);
      glBindVertexArray(v.c->tvao);
      glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, terrainIbo[l]);
      glDrawElements(GL_TRIANGLES, terrainCount[l], GL_UNSIGNED_INT, (void*)0);
    }
  }

  // shadow: shadowLod is the minimum LOD used for the cascade
  // cascade: -1 for the main pass, else the shadow cascade index
  void drawVegetation(Program& p, const std::vector<VisChunk>& vis, const Frustum& f, vec3 from, float viewDist, int cascade,
                      int shadowLod, float shadowMax) {
    bool shadow = cascade >= 0;
    float viewScale = viewDist / 1100.0f;
    for (int s = 0; s < NSPECIES; s++) {
      const SpeciesDef& def = speciesDef(s);
      if (s == SP_GRASS) continue;
      if (shadow && !def.castShadow) continue;
      if (shadow && cascade > 0 && def.small) continue;  // small casters only matter in the nearest cascade
      float maxD = shadow ? std::min(shadowMax, fogCull + 60.0f)
                 : def.small ? def.drawDist * std::min(1.0f, 0.6f + 0.4f * viewScale)
                             : std::min(def.drawDist * std::max(viewScale, 0.6f), viewDist);
      if (!shadow) maxD = std::min(maxD, fogCull);
      p.f1("uFadeFar", (!shadow && def.small) ? maxD : 0.0f);
      p.f1("uSway", def.sway);
      p.f1("uSSS", def.sss);
      int bound = -1;
      for (const VisChunk& v : vis) {
        const ChunkCPU& cpu = *v.c->cpu;
        const SubRange* R = cpu.ranges[s];
        int total = v.c->spTotal[s];
        if (!total) continue;
        if (v.dist > maxD + 100.0f) continue;
        bool perSub = def.small || (shadow ? cascade == 0 : v.dist < 140.0f);
        auto draw = [&](int start, int count, float d) {
          int lod = d > def.lodDist * 2.0f ? 2 : (d > def.lodDist ? 1 : 0);
          if (shadow) lod = std::max(lod, shadowLod);
          if (lod != bound) {
            glBindVertexArray(speciesVao[s][lod]);
            bound = lod;
          }
          glBindBuffer(GL_ARRAY_BUFFER, v.c->vegVbo);
          size_t off = (size_t)start * sizeof(VegInstance);
          glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(VegInstance), (void*)off);
          glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, sizeof(VegInstance), (void*)(off + 16));
          glDrawElementsInstanced(GL_TRIANGLES, speciesMesh[s][lod].count, GL_UNSIGNED_INT, (void*)0, count);
        };
        p.v3("uOffset", v.off);
        if (perSub) {
          for (int b = 0; b < NSUBC; b++) {
            int cnt = v.c->drawCount[s][b];
            if (!cnt) continue;
            float d = aabbDist(R[b].mn, R[b].mx, v.off, from);
            if (d > maxD) continue;
            vec3 mn = v.off + vec3(R[b].mn[0], R[b].mn[1], R[b].mn[2]), mx = v.off + vec3(R[b].mx[0], R[b].mx[1], R[b].mx[2]);
            if (!f.aabbVisible(mn, mx)) continue;
            draw(R[b].start, cnt, d);
          }
        } else {
          // whole chunk in one draw (all sub-cells are contiguous for non-thinned species)
          const float* mnA = v.c->spMn[s];
          const float* mxA = v.c->spMx[s];
          float d = aabbDist(mnA, mxA, v.off, from);
          if (d > maxD) continue;
          if (!f.aabbVisible(v.off + vec3(mnA[0], mnA[1], mnA[2]), v.off + vec3(mxA[0], mxA[1], mxA[2]))) continue;
          draw(R[0].start, total, d);
        }
      }
    }
  }

  void drawStructures(Program& p, const std::vector<VisChunk>& vis, const Frustum& f, vec3 from, float maxDist) {
    p.f1("uFadeFar", 0.0f);
    p.f1("uSway", 0.12f);
    p.f1("uSSS", 0.25f);
    for (const VisChunk& v : vis)
      for (const GpuStruct& g : v.c->structs) {
        if (aabbDist(g.mn, g.mx, v.off, from) > maxDist) continue;
        if (!f.aabbVisible(v.off + vec3(g.mn[0], g.mn[1], g.mn[2]), v.off + vec3(g.mx[0], g.mx[1], g.mx[2]))) continue;
        p.v3("uOffset", v.off);
        glBindVertexArray(g.vao);
        glDrawElementsInstanced(GL_TRIANGLES, g.count, GL_UNSIGNED_INT, (void*)0, 1);
      }
  }

  void drawGrass(Program& p, const std::vector<VisChunk>& vis, const Frustum& f, vec3 eye, float radius) {
    if (radius <= 0) return;
    p.f1("uFadeFar", radius);
    p.f1("uSway", 0.25f);
    p.f1("uSSS", 0.6f);
    glBindVertexArray(grassVao);
    for (const VisChunk& v : vis) {
      if (v.c->grassState != 3 || !v.c->grassVbo || v.dist > radius) continue;
      p.v3("uOffset", v.off);
      glBindBuffer(GL_ARRAY_BUFFER, v.c->grassVbo);
      for (int b = 0; b < NSUBC; b++) {
        const SubRange& R = v.c->grass->ranges[b];
        if (!R.count) continue;
        if (aabbDist(R.mn, R.mx, v.off, eye) > radius) continue;
        if (!f.aabbVisible(v.off + vec3(R.mn[0], R.mn[1], R.mn[2]), v.off + vec3(R.mx[0], R.mx[1], R.mx[2]))) continue;
        size_t off = (size_t)R.start * sizeof(VegInstance);
        glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(VegInstance), (void*)off);
        glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, sizeof(VegInstance), (void*)(off + 16));
        glDrawElementsInstanced(GL_TRIANGLES, grassMesh.count, GL_UNSIGNED_INT, (void*)0, R.count);
      }
    }
  }

  // distant terrain tiles (and their sea) of one level, drawn between 'cut' and 'outer' metres (horizontally)
  void drawFar(Program& p, ChunkManager& cm, int level, const Frustum& f, vec3 eye, double ox, double oz, float cut,
               float outer, bool water, bool fill = false) {
    const float T = farTileSize(level);
    p.f1("uFarCut", cut);
    p.f1("uFarOuter", outer);
    p.f1("uFarFill", fill ? 1.0f : 0.0f);
    for (auto& kv : cm.farTiles[level]) {
      const FarTile& t = kv.second;
      if (t.state != 2) continue;
      if (water && !t.wcount) continue;
      vec3 off((float)(t.ox - ox), 0, (float)(t.oz - oz));
      float dx = std::max(std::max(off.x - eye.x, eye.x - (off.x + T)), 0.0f);
      float dz = std::max(std::max(off.z - eye.z, eye.z - (off.z + T)), 0.0f);
      if (outer > 0 && std::sqrt(dx * dx + dz * dz) > outer) continue;
      // tiles completely inside the cut circle are hidden anyway (unless they fill missing chunks);
      // in the fill pass, tiles completely outside it have nothing to fill
      float fx = std::max(std::fabs(off.x - eye.x), std::fabs(off.x + T - eye.x));
      float fz = std::max(std::fabs(off.z - eye.z), std::fabs(off.z + T - eye.z));
      if (!fill && std::sqrt(fx * fx + fz * fz) < cut) continue;
      if (fill && std::sqrt(dx * dx + dz * dz) >= cut) continue;
      float skirt = 42.0f * (float)(1 << (2 * level));
      vec3 mn = off + vec3(0, std::min(t.minH, WATER_LEVEL) - skirt, 0), mx = off + vec3(T, std::max(t.maxH, WATER_LEVEL) + 2.0f, T);
      if (!f.aabbVisible(mn, mx)) continue;
      p.v3("uOffset", off);
      if (water) {
        glBindVertexArray(t.wvao);
        glDrawArrays(GL_TRIANGLES, 0, t.wcount);
      } else {
        glBindVertexArray(t.vao);
        glDrawElements(GL_TRIANGLES, cm.farIdxCount, GL_UNSIGNED_INT, (void*)0);
      }
    }
    p.f1("uFarCut", 0.0f);
    p.f1("uFarOuter", 0.0f);
    p.f1("uFarFill", 0.0f);
  }

  // Chunk mask for the far shaders: one texel per chunk around the player, 1 where the near pass draws a chunk.
  GLuint maskTex = 0;
  int maskN = 0;
  bool holes = false;  // some chunk inside the view distance is not drawn yet
  void updateMask(const std::vector<VisChunk>& vis, double ox, double oz, double px, double pz, float viewDist,
                  float out[3]) {
    int R = (int)std::ceil(viewDist / CHUNK_SIZE) + 2;
    int n = 2 * R + 1;
    int64_t cx0 = (int64_t)std::floor(px / CHUNK_SIZE) - R, cz0 = (int64_t)std::floor(pz / CHUNK_SIZE) - R;
    std::vector<uint8_t> m((size_t)n * n, 0);
    int drawn = 0;
    for (const VisChunk& v : vis) {
      int64_t i = v.c->cx - cx0, j = v.c->cz - cz0;
      if (i < 0 || j < 0 || i >= n || j >= n) continue;
      m[(size_t)j * n + i] = 255;
      if (v.dist < viewDist) drawn++;
    }
    // chunks whose nearest point is inside the view distance (the ones the far cut hides)
    int want = 0;
    for (int j = 0; j < n; j++)
      for (int i = 0; i < n; i++) {
        double x0 = (double)(cx0 + i) * CHUNK_SIZE, z0 = (double)(cz0 + j) * CHUNK_SIZE;
        double dx = std::max(std::max(x0 - px, px - (x0 + CHUNK_SIZE)), 0.0);
        double dz = std::max(std::max(z0 - pz, pz - (z0 + CHUNK_SIZE)), 0.0);
        if (dx * dx + dz * dz < (double)viewDist * viewDist) want++;
      }
    holes = drawn < want;
    if (!maskTex) {
      glGenTextures(1, &maskTex);
      glBindTexture(GL_TEXTURE_2D, maskTex);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, maskTex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    if (n != maskN) glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, n, n, 0, GL_RED, GL_UNSIGNED_BYTE, m.data());
    else glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, n, n, GL_RED, GL_UNSIGNED_BYTE, m.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glActiveTexture(GL_TEXTURE0);
    maskN = n;
    out[0] = (float)((double)cx0 * CHUNK_SIZE - ox);
    out[1] = (float)((double)cz0 * CHUNK_SIZE - oz);
    out[2] = (float)n;
  }

  // level-0 tiles drawn with the near projection where chunks are still missing inside the view distance
  void drawFarFill(Program& p, ChunkManager& cm, const Frustum& f, vec3 eye, double ox, double oz, float cut, bool water) {
    if (!holes || cm.farRadius[0] <= 0) return;
    drawFar(p, cm, 0, f, eye, ox, oz, cut, 0.0f, water, true);
  }

  // all far levels: each one starts where the finer level ends once that one is complete
  void drawFarAll(Program& p, ChunkManager& cm, const Frustum& f, vec3 eye, double ox, double oz, float cut0, bool water) {
    float cut = cut0;
    for (int L = 0; L < FAR_LEVELS; L++) {
      if (cm.farRadius[L] <= 0) continue;
      bool nextReady = L + 1 < FAR_LEVELS && cm.farLevelReady(L + 1);
      float outer = nextReady && cm.farLevelReady(L) ? cm.farRadius[L] : 0.0f;
      drawFar(p, cm, L, f, eye, ox, oz, cut, outer, water);
      if (cm.farLevelReady(L)) cut = cm.farRadius[L];
    }
  }

  void drawWater(Program& p, const std::vector<VisChunk>& vis, const Frustum& f, float maxDist) {
    for (const VisChunk& v : vis) {
      if (!v.c->wcount || v.dist > maxDist) continue;
      const ChunkCPU& d = *v.c->cpu;
      // the box must hold the water surface itself: deep-sea chunks have their whole terrain far below it
      // (site lakes such as tarns are discs that may overhang their chunk by up to ~60 m)
      vec3 mn = v.off + vec3(-70, std::min(d.minH, WATER_LEVEL) - 1.0f, -70),
           mx = v.off + vec3(CHUNK_SIZE + 70, std::max(d.maxH, WATER_LEVEL) + 2.0f, CHUNK_SIZE + 70);
      if (!f.aabbVisible(mn, mx)) continue;
      p.v3("uOffset", v.off);
      glBindVertexArray(v.c->wvao);
      glDrawArrays(GL_TRIANGLES, 0, v.c->wcount);
    }
  }
};

// ============================================================== world tools (--map, --worldhash)
// Top-down map centred on (cx, cz): ground colour with hill shading, water in blue tones.
// heights as a hypsometric tint (sea blue, lowland green, uplands tan, high mountains grey-white)
static vec3 hypsoColor(float h) {
  static const float H[] = {10, 60, 200, 500, 900, 1400, 2000, 2700};
  static const vec3 C[] = {{0.30f, 0.52f, 0.30f}, {0.45f, 0.62f, 0.35f}, {0.75f, 0.74f, 0.45f}, {0.70f, 0.55f, 0.35f},
                           {0.55f, 0.40f, 0.30f}, {0.55f, 0.50f, 0.48f}, {0.80f, 0.80f, 0.80f}, {1.0f, 1.0f, 1.0f}};
  if (h <= H[0]) return C[0];
  for (int i = 0; i < 7; i++)
    if (h < H[i + 1]) return lerp(C[i], C[i + 1], (h - H[i]) / (H[i + 1] - H[i]));
  return C[7];
}

static void renderMap(const WorldGen& g, double cx, double cz, float size, const char* path, bool hypso) {
  const int N = 1024;
  float step = size / N;
  std::vector<float> hm((size_t)N * N);
  std::vector<uint8_t> rgb((size_t)N * N * 3);
  std::vector<std::thread> th;
  unsigned nt = std::max(1u, std::thread::hardware_concurrency());
  for (unsigned t = 0; t < nt; t++)
    th.emplace_back([&, t]() {
      for (int y = (int)t; y < N; y += (int)nt)
        for (int x = 0; x < N; x++) hm[(size_t)y * N + x] = g.baseHeight(cx + (x - N / 2) * step, cz + (y - N / 2) * step, nullptr, nullptr);
    });
  for (auto& t : th) t.join();
  th.clear();
  for (unsigned t = 0; t < nt; t++)
    th.emplace_back([&, t]() {
      for (int y = (int)t; y < N; y += (int)nt)
        for (int x = 0; x < N; x++) {
          double ax = cx + (x - N / 2) * step, az = cz + (y - N / 2) * step;
          float h = hm[(size_t)y * N + x];
          float hx = hm[(size_t)y * N + std::min(x + 1, N - 1)], hz = hm[(size_t)std::min(y + 1, N - 1) * N + x];
          vec3 n = normalize(vec3(h - hx, step, h - hz));
          float w[BI_COUNT];
          g.biomeWeights(ax, az, w);
          vec3 nn = normalize(vec3((h - hx) / step, 1.0f, (h - hz) / step));
          vec3 c = hypso ? hypsoColor(h) : g.surface(ax, az, nn, h, w, 0).col;
          if (h < WATER_LEVEL) c = lerp(vec3(0.25f, 0.55f, 0.60f), vec3(0.05f, 0.15f, 0.35f), std::sqrt(clampf((WATER_LEVEL - h) / 220.0f, 0, 1)));
          float shade = clampf(0.55f + 0.9f * dot(n, normalize(vec3(-0.6f, 0.8f, -0.4f))) - 0.35f, 0.35f, 1.25f);
          if (h >= WATER_LEVEL) c = c * shade;
          uint8_t* p = &rgb[((size_t)y * N + x) * 3];
          p[0] = (uint8_t)(clampf(c.x, 0, 1) * 255); p[1] = (uint8_t)(clampf(c.y, 0, 1) * 255); p[2] = (uint8_t)(clampf(c.z, 0, 1) * 255);
        }
    });
  for (auto& t : th) t.join();
  // red cross at the centre
  for (int k = -6; k <= 6; k++) {
    uint8_t* a = &rgb[((size_t)(N / 2) * N + N / 2 + k) * 3];
    uint8_t* b = &rgb[((size_t)(N / 2 + k) * N + N / 2) * 3];
    a[0] = b[0] = 255; a[1] = b[1] = a[2] = b[2] = 0;
  }
  float mn = 1e9f, mx = -1e9f;
  int water = 0;
  for (float h : hm) { mn = std::min(mn, h); mx = std::max(mx, h); water += h < WATER_LEVEL; }
  logf("map %s: %.0f m wide, height %.1f .. %.1f m, water %.0f%%\n", path, size, mn, mx, 100.0 * water / hm.size());
  writeBMP(path, N, N, rgb, true);
}

// Hash of everything static that the chunks around a point contain (terrain, colours, vegetation, structures).
static uint64_t worldHash(const WorldGen& g, double x, double z) {
  uint64_t hsh = 1469598103934665603ull;
  auto mix = [&](const void* p, size_t n) {
    const uint8_t* b = (const uint8_t*)p;
    for (size_t i = 0; i < n; i++) { hsh ^= b[i]; hsh *= 1099511628211ull; }
  };
  int64_t c0x = (int64_t)std::floor(x / CHUNK_SIZE), c0z = (int64_t)std::floor(z / CHUNK_SIZE);
  for (int64_t dz = -2; dz <= 2; dz++)
    for (int64_t dx = -2; dx <= 2; dx++) {
      auto c = generateChunk(g, c0x + dx, c0z + dz);
      mix(c->h.data(), c->h.size() * 4);
      mix(c->col.data(), c->col.size());
      mix(c->mat.data(), c->mat.size());
      mix(c->veg.data(), c->veg.size() * sizeof(VegInstance));
      mix(c->water.data(), c->water.size() * sizeof(WaterVtx));
      for (const StructPiece& p : c->structs) mix(p.mesh.v.data(), p.mesh.v.size() * sizeof(Vtx));
      for (int b = 0; b < NSUBC; b++) {
        mix(c->props[b].data(), c->props[b].size() * sizeof(PropCollider));
      }
      for (const auto& m : c->siteCol) mix(m->v.data(), m->v.size() * sizeof(vec3));
    }
  return hsh;
}

// Structure statistics around a point: how often each type appears, how far apart sites are, mesh cost.
static void siteStats(const WorldGen& g, double x, double z, int R) {
  int64_t rx0 = structRegionOf(x), rz0 = structRegionOf(z);
  std::vector<StructureSite> all;
  int cnt[ST_COUNT] = {}, land = 0;
  for (int64_t rz = rz0 - R; rz <= rz0 + R; rz++)
    for (int64_t rx = rx0 - R; rx <= rx0 + R; rx++) {
      double cx = ((double)rx + 0.5) * STRUCT_REGION, cz = ((double)rz + 0.5) * STRUCT_REGION;
      if (g.baseHeight(cx, cz, nullptr, nullptr) > WATER_LEVEL) land++;
      StructureSite s;
      if (!g.siteForRegion(rx, rz, s)) continue;
      cnt[s.type]++;
      all.push_back(s);
    }
  int n = (2 * R + 1) * (2 * R + 1);
  logf("sitestats: %d regions (%d with land centre), %zu sites = 1 per %.1f km2 of land\n", n, land, all.size(),
       all.empty() ? 0.0 : land * STRUCT_REGION * STRUCT_REGION * 1e-6 / all.size());
  double sumNN = 0, minNN = 1e30;
  for (size_t i = 0; i < all.size(); i++) {
    double best = 1e30;
    for (size_t j = 0; j < all.size(); j++) {
      if (i == j) continue;
      double d = std::hypot(all[i].x - all[j].x, all[i].z - all[j].z);
      best = std::min(best, d);
    }
    sumNN += best;
    minNN = std::min(minNN, best);
  }
  if (all.size() > 1) logf("  nearest-neighbour distance: mean %.0f m, min %.0f m\n", sumNN / all.size(), minNN);
  TerrainQuery q = g.query();
  for (int t = 0; t < ST_COUNT; t++) {
    if (!cnt[t]) { logf("  %-22s %4d\n", STRUCTURE_NAMES[t], 0); continue; }
    size_t tris = 0, verts = 0, k = 0;
    double ms = 0;
    const StructureSite* ex = nullptr;
    for (const StructureSite& s : all) {
      if (s.type != t) continue;
      if (!ex) ex = &s;
      if (k++ >= 8) continue;
      MeshData m;
      std::vector<StructSpawn> sp;
      auto t0 = std::chrono::steady_clock::now();
      buildStructure(s, q, m, sp);
      ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
      tris += m.idx.size() / 3;
      verts += m.v.size();
    }
    size_t nb = std::min<size_t>(k, 8);
    logf("  %-22s %4d  avg %5zu tris %5zu verts %5.2f ms   e.g. --pos %.0f %.0f\n", STRUCTURE_NAMES[t], cnt[t], tris / nb,
         verts / nb, ms / nb, ex->x, ex->z);
  }
}

// ============================================================== asset preview (--model)
// Renders a single plant / prop / creature mesh twice (3/4 view and side-top view) on a flat stage
// with a 1.8 m reference pole, then saves a screenshot. Used to check new meshes quickly.
static void runModelPreview(const Options& opt, Program& pVeg, Program& pCre) {
  MeshData stage, mesh;
  CMesh cmesh;
  bool creature = opt.modelKind == 2;
  float unit = 1.0f;
  vec3 mn(1e9f), mx(-1e9f);
  if (creature) {
    int t = std::max(0, std::min(opt.modelId, CR_COUNT - 1));
    cmesh = buildCreature(t, opt.seed);
    unit = creatureParams(t).scaleMin < 0.3f ? 0.1f : 1.0f;
    for (const CVtx& v : cmesh.v) {
      vec3 p(v.px * unit, v.py * unit, v.pz * unit);
      mn = vec3(std::min(mn.x, p.x), std::min(mn.y, p.y), std::min(mn.z, p.z));
      mx = vec3(std::max(mx.x, p.x), std::max(mx.y, p.y), std::max(mx.z, p.z));
    }
  } else {
    int sp = opt.modelKind == 1 ? plantSpecies(opt.modelId) : opt.modelId;
    sp = std::max(0, std::min(sp, NSPECIES - 1));
    mesh = buildSpeciesMesh(sp, opt.modelDetail, opt.seed);
    for (const Vtx& v : mesh.v) {
      mn = vec3(std::min(mn.x, v.px), std::min(mn.y, v.py), std::min(mn.z, v.pz));
      mx = vec3(std::max(mx.x, v.px), std::max(mx.y, v.py), std::max(mx.z, v.pz));
    }
    logf("model species %d (%s) detail %d: %zu vertices, %zu triangles\n", sp, speciesDef(sp).name, opt.modelDetail,
         mesh.v.size(), mesh.idx.size() / 3);
  }
  if (creature) logf("model creature %d: %zu vertices, %zu triangles\n", opt.modelId, cmesh.v.size(), cmesh.idx.size() / 3);
  if (mn.x > mx.x) { mn = vec3(-1); mx = vec3(1); }
  logf("model bounds: min %.2f %.2f %.2f  max %.2f %.2f %.2f (m)\n", mn.x, mn.y, mn.z, mx.x, mx.y, mx.z);
  vec3 ctr = (mn + mx) * 0.5f;
  float rad = std::max(0.5f, length(mx - mn) * 0.5f);
  float gy = std::min(0.0f, mn.y) - 0.01f;
  // stage disc + reference pole (1.8 m, red) beside the model
  float sr = rad * 3.0f;
  for (int k = 0; k < 48; k++) {
    float a0 = k * 2 * PI / 48, a1 = (k + 1) * 2 * PI / 48;
    vec3 c = (k & 1) ? vec3(0.42f, 0.45f, 0.36f) : vec3(0.40f, 0.43f, 0.34f);
    stage.flatTri(vec3(ctr.x, gy, ctr.z), vec3(ctr.x + std::cos(a1) * sr, gy, ctr.z + std::sin(a1) * sr),
                  vec3(ctr.x + std::cos(a0) * sr, gy, ctr.z + std::sin(a0) * sr), c, 0, 0, 0);
  }
  {
    float px = mx.x + std::max(0.6f, rad * 0.25f), pz = ctr.z, w = 0.08f;
    vec3 red(0.75f, 0.12f, 0.10f);
    vec3 q[4] = {{px - w, 0, pz - w}, {px + w, 0, pz - w}, {px + w, 0, pz + w}, {px - w, 0, pz + w}};
    for (int k = 0; k < 4; k++) {
      vec3 a = q[k], b = q[(k + 1) % 4];
      stage.flatTri(vec3(a.x, gy, a.z), vec3(b.x, gy, b.z), vec3(b.x, gy + 1.8f, b.z), red, 0, 0, 0);
      stage.flatTri(vec3(a.x, gy, a.z), vec3(b.x, gy + 1.8f, b.z), vec3(a.x, gy + 1.8f, a.z), red, 0, 0, 0);
    }
  }
  GpuMesh gStage = uploadMesh(stage);
  GLuint vStage = makeVegVao(gStage);
  GpuMesh gMesh;
  GLuint vMesh = 0;
  if (!creature) { gMesh = uploadMesh(mesh); vMesh = makeVegVao(gMesh); }
  CreatureGpu cg;
  if (creature) {
    cg.init(cmesh);
    CreatureInstance ci{0, 0, 0, PI * 0.5f, unit, 0.9f, 0.6f, 0.0f, 0, 0, 0, 0.5f};
    cg.upload(std::vector<CreatureInstance>{ci});
  }
  VegInstance one{0, 0, 0, 1, 0, 1, 1, 1};
  GLuint instVbo;
  glGenBuffers(1, &instVbo);
  glBindBuffer(GL_ARRAY_BUFFER, instVbo);
  glBufferData(GL_ARRAY_BUFFER, sizeof(one), &one, GL_STATIC_DRAW);

  float bwNeutral[BI_COUNT] = {};
  bwNeutral[0] = 1;
  Atmos at = computeAtmos(opt.startHour, bwNeutral, 4000.0f);
  int fbw, fbh;
  glfwGetFramebufferSize(gWin, &fbw, &fbh);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glViewport(0, 0, fbw, fbh);
  vec3 sky = vec3(0.55f, 0.68f, 0.82f);
  glClearColor(sky.x, sky.y, sky.z, 1);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  glEnable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  for (int view = 0; view < 2; view++) {
    int vw = fbw / 2;
    glViewport(view * vw, 0, vw, fbh);
    float yaw = (opt.modelYaw + view * 100.0f) * PI / 180.0f, pitch = (view ? 32.0f : 12.0f) * PI / 180.0f;
    vec3 dir(std::cos(yaw) * std::cos(pitch), std::sin(pitch), std::sin(yaw) * std::cos(pitch));
    vec3 eye = ctr + dir * (rad * 3.0f);
    mat4 vp = perspective(40.0f * PI / 180.0f, (float)vw / fbh, 0.05f, rad * 20.0f) * lookAt(eye, ctr, vec3(0, 1, 0));
    Program* ps[2] = {&pVeg, &pCre};
    for (Program* p : ps) {
      p->use();
      p->m4("uViewProj", vp);
      p->v3("uCamPos", eye);
      p->f1("uTime", 1.0f);
      p->v3("uLightDir", at.lightDir);
      p->v3("uLightCol", at.lightCol);
      p->v3("uSkyAmb", at.skyAmb);
      p->v3("uGroundAmb", at.groundAmb);
      p->v3("uFogCol", srgbToLin(sky));
      p->v3("uZenith", at.zenith);
      p->v3("uSunDir", at.sunDir);
      p->v3("uSunGlow", vec3(0));
      p->f1("uFogDensity", 0.0f);
      p->f1("uMist", 0.0f);
      p->f1("uExposure", 1.0f);
      p->f1("uNight", 0.0f);
      p->v3("uOffset", vec3(0));
      p->v2("uNoiseOffset", 0, 0);
      p->i1("uCascadeCount", 0);
      p->f1("uShadowOn", 0.0f);
      p->f1("uUnderwater", 0.0f);
      p->f1("uWaterY", -1000.0f);
    }
    pVeg.use();
    pVeg.f1("uWind", 0.0f);
    pVeg.f1("uFadeFar", 0.0f);
    pVeg.f1("uSway", 0.0f);
    pVeg.f1("uSSS", 0.3f);
    auto drawVeg = [&](GLuint vao, const GpuMesh& g) {
      glBindVertexArray(vao);
      glBindBuffer(GL_ARRAY_BUFFER, instVbo);
      glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(VegInstance), (void*)0);
      glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, sizeof(VegInstance), (void*)16);
      glDrawElementsInstanced(GL_TRIANGLES, g.count, GL_UNSIGNED_INT, (void*)0, 1);
    };
    drawVeg(vStage, gStage);
    if (!creature) drawVeg(vMesh, gMesh);
    else { pCre.use(); cg.draw(); }
  }
  glFinish();
  if (opt.screenshot) logf("model screenshot %s: %s\n", opt.screenshot, saveScreenshot(opt.screenshot, fbw, fbh) ? "ok" : "FAILED");
}

// ============================================================== main
int main(int argc, char** argv) {
  gLogFile = fopen("terra_primordia_log.txt", "w");
  Options opt = parseArgs(argc, argv);
  bool testMode = opt.screenshot != nullptr;
  if (!opt.seedSet) opt.seed = (uint32_t)(std::chrono::high_resolution_clock::now().time_since_epoch().count() % 1000000u);
  logf("Terra Primordia v%s - seed %u\n", TERRA_VERSION, opt.seed);

  if (opt.colCheck) {  // offline: the collision mesh of every species
    const auto& cms = speciesCollision(opt.seed);
    printf("%-16s %6s %6s %7s %7s %6s %6s  %s\n", "species", "trunkR", "sway", "verts", "colTris", "reach", "top", "body-height solid near the axis");
    for (int sp = 0; sp < NSPECIES; sp++) {
      const SpeciesDef& d = speciesDef(sp);
      MeshData m = buildSpeciesMesh(sp, 0, opt.seed);
      const CollisionMesh* cm = cms[sp].get();
      // a trunk: solid triangles between 0.3 and 1.5 m within 1.5 x the trunk radius (+0.3 m) of the axis
      int trunk = 0;
      if (cm)
        for (size_t t = 0; t < cm->n.size(); t++) {
          const vec3* q = &cm->v[t * 3];
          float y0 = std::min(q[0].y, std::min(q[1].y, q[2].y)), y1 = std::max(q[0].y, std::max(q[1].y, q[2].y));
          float rr = 1e9f;
          for (int k = 0; k < 3; k++) rr = std::min(rr, std::sqrt(q[k].x * q[k].x + q[k].z * q[k].z));
          if (y1 > 0.3f && y0 < 1.5f && rr < d.trunkRadius * 1.5f + 0.3f) trunk++;
        }
      printf("%-16s %6.2f %6.2f %7zu %7zu %6.1f %6.1f  %s\n", d.name, d.trunkRadius, d.sway, m.v.size(), cm ? cm->n.size() : (size_t)0,
             cm ? cm->reach : 0.0f, cm ? cm->mx.y : 0.0f, trunk ? "yes" : (d.trunkRadius > 0 ? "NO TRUNK" : "-"));
    }
    return 0;
  }
  if (opt.mapPath || opt.worldHash || opt.siteStats) {  // offline world tools: no window needed
    WorldGen g;
    g.init(opt.seed);
    double sx = opt.px, sz = opt.pz;
    if (!opt.posSet) findStart(g, sx, sz);
    if (opt.mapPath) renderMap(g, sx, sz, opt.mapSize, opt.mapPath, opt.mapHypso);
    if (opt.siteStats) siteStats(g, sx, sz, opt.siteStats);
    if (opt.worldHash) {
      auto t0 = std::chrono::steady_clock::now();
      uint64_t h = worldHash(g, sx, sz);
      double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
      logf("worldhash seed %u at %.0f %.0f: %016llx (25 chunks in %.0f ms)\n", opt.seed, sx, sz, (unsigned long long)h, ms);
      printf("%016llx\n", (unsigned long long)h);
    }
    if (gLogFile) fclose(gLogFile);
    return 0;
  }

  Settings S;
  bool settingsLoaded = !testMode && loadSettings(S, SETTINGS_PATH);
  if (opt.preset >= 0) applyPreset(S, opt.preset);
  if (opt.msaa >= 0) S.msaa = opt.msaa;
  if (opt.fullscreen) S.fullscreen = true;
  if (opt.fov > 0) S.fov = opt.fov;
  clampSettings(S);

  glfwSetErrorCallback(glfwErr);
#ifdef __linux__
  // Headless checks render under Xvfb (DISPLAY=:99). GLFW prefers Wayland and falls back to the default
  // "wayland-0" socket even without WAYLAND_DISPLAY, so it would open a visible window on a desktop
  // compositor (e.g. WSLg). Screenshot runs, or TERRA_X11=1, force X11 to honour DISPLAY.
  if ((testMode || getenv("TERRA_X11")) && getenv("DISPLAY") && glfwPlatformSupported(GLFW_PLATFORM_X11))
    glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_X11);
#endif
  if (!glfwInit()) fatal("Could not initialise GLFW.");
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
  glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
  glfwWindowHint(GLFW_SAMPLES, 0);  // anti-aliasing happens in an off-screen MSAA target
  glfwWindowHint(GLFW_DEPTH_BITS, 24);
  int ww = opt.width, wh = opt.height;
  GLFWmonitor* mon = glfwGetPrimaryMonitor();
  const GLFWvidmode* vm = mon ? glfwGetVideoMode(mon) : nullptr;
  if (!ww || !wh) {
    ww = vm ? (int)(vm->width * 0.8f) : 1280;
    wh = vm ? (int)(vm->height * 0.8f) : 720;
    if (!testMode) glfwWindowHint(GLFW_MAXIMIZED, GLFW_TRUE);
  }
  if (testMode) glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
  gWin = glfwCreateWindow(ww, wh, "Terra Primordia", nullptr, nullptr);
  if (!gWin) fatal("Could not create an OpenGL 3.3 window.\nPlease make sure your graphics drivers are up to date.");
  glfwMakeContextCurrent(gWin);
  const char* missing = tpLoadGL(getProc);
  if (missing[0]) fatal(std::string("Missing OpenGL function: ") + missing);
  logf("GL_VENDOR: %s\nGL_RENDERER: %s\nGL_VERSION: %s\n", (const char*)glGetString(GL_VENDOR),
       (const char*)glGetString(GL_RENDERER), (const char*)glGetString(GL_VERSION));
  if (!settingsLoaded && !testMode && opt.preset < 0) {
    // first launch: pick a preset that suits the GPU (integrated / software -> Medium or Low)
    std::string r = (const char*)glGetString(GL_RENDERER);
    std::string v = (const char*)glGetString(GL_VENDOR);
    for (auto& ch : r) ch = (char)std::tolower((unsigned char)ch);
    for (auto& ch : v) ch = (char)std::tolower((unsigned char)ch);
    int preset = PRESET_HIGH;
    if (r.find("llvmpipe") != std::string::npos || r.find("basic render") != std::string::npos ||
        r.find("software") != std::string::npos)
      preset = PRESET_LOW;
    else if (v.find("intel") != std::string::npos || r.find("intel") != std::string::npos ||
             r.find("radeon(tm) graphics") != std::string::npos || r.find("vega") != std::string::npos ||
             r.find("uhd") != std::string::npos || r.find("iris") != std::string::npos)
      preset = PRESET_MEDIUM;
    applyPreset(S, preset);
    if (opt.msaa >= 0) S.msaa = opt.msaa;
    clampSettings(S);
    if (!testMode) saveSettings(S, SETTINGS_PATH);
    logf("first launch: preset %d for '%s'\n", preset, r.c_str());
  }
  glfwSetCursorPosCallback(gWin, cursorCb);
  glfwSetMouseButtonCallback(gWin, mouseBtnCb);
  glfwSetScrollCallback(gWin, scrollCb);
  glfwSetWindowFocusCallback(gWin, focusCb);
  glfwSwapInterval(testMode ? 0 : (S.vsync ? 1 : 0));
  if (S.fullscreen) setFullscreen(true);

  Ui ui;
  if (!ui.init()) fatal("Impossible d'initialiser l'interface.");
  SettingsMenu menu;

  // audio is optional: the game runs silently without a device
  bool audioOk = (!testMode || opt.audio) && audio::init();
  if (audioOk) audio::setMasterVolume(S.volume);
  logf("audio: %s\n", audioOk ? "ok" : "off");

  // ---------------------------------------------------- world
  WorldGen gen;
  gen.init(opt.seed);
  double startX = opt.px, startZ = opt.pz;
  if (!opt.posSet) findStart(gen, startX, startZ);
  if (opt.biome >= 0 && opt.biome < BI_COUNT) {  // test helper: go to a spot dominated by that biome
    for (int i = 0; i < 40000; i++) {
      float a = i * 0.61f, r = 100.0f + i * 9.0f;
      double x = startX + std::cos(a) * r, z = startZ + std::sin(a) * r;
      float w[BI_COUNT];
      gen.biomeWeights(x, z, w);
      if (w[opt.biome] < 0.85f || gen.continent(x, z) < 0.3f) continue;
      if (gen.heightSlow(x, z) < WATER_LEVEL + 1.0f) continue;
      startX = x; startZ = z;
      break;
    }
  }
  if (opt.frozen) {  // test helper: nearest frozen lake of the mountains
    for (int i = 0; i < 60000; i++) {
      float a = i * 0.61f, r = 50.0f + i * 4.0f;
      double x = startX + std::cos(a) * r, z = startZ + std::sin(a) * r;
      if (gen.macro(x, z).snow < 0.9f) continue;
      float ice = 0;
      gen.baseHeight(x, z, nullptr, nullptr, &ice);
      if (ice < 0.9f) continue;
      startX = x; startZ = z;
      break;
    }
  }
  bool hasSite = false;
  StructureSite site{};
  if (opt.site) {  // test helper: nearest structure (--siten K: K-th nearest of that type)
    std::vector<std::pair<double, StructureSite>> found;
    int64_t rx0 = structRegionOf(startX), rz0 = structRegionOf(startZ);
    int RR = opt.siteType >= 0 ? 30 : 6;
    for (int64_t rz = rz0 - RR; rz <= rz0 + RR; rz++)
      for (int64_t rx = rx0 - RR; rx <= rx0 + RR; rx++) {
        StructureSite s;
        if (!gen.siteForRegion(rx, rz, s)) continue;
        if (opt.siteType >= 0 && s.type != opt.siteType) continue;
        double d = (s.x - startX) * (s.x - startX) + (s.z - startZ) * (s.z - startZ);
        found.push_back({d, s});
      }
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    if (!found.empty()) {
      site = found[std::min<size_t>((size_t)std::max(0, opt.siteNth), found.size() - 1)].second;
      hasSite = true;
      // viewpoint: dry ground about level with the site, from its front (local +Z) three-quarter side first
      float a0 = std::atan2(std::cos(site.rot), -std::sin(site.rot)) + 0.5f;
      float back = opt.siteView > 0 ? opt.siteView : site.radius * 0.8f + 10.0f;
      double bx = site.x - back * 0.7071, bz = site.z - back * 0.7071;
      float bestCost = 1e30f;
      for (int k = 0; k < 16; k++) {
        float a = a0 + ((k & 1) ? -1.0f : 1.0f) * (float)((k + 1) / 2) * 0.3926991f;
        double x = site.x + std::cos(a) * back, z = site.z + std::sin(a) * back;
        float h = gen.baseHeight(x, z, nullptr, nullptr);
        float cost = std::fabs(h - site.y) + (h < WATER_LEVEL + 0.5f ? 100.0f : 0.0f) + k * 0.05f;
        if (cost < bestCost) { bestCost = cost; bx = x; bz = z; }
      }
      startX = bx;
      startZ = bz;
      logf("site: %s at %.0f %.0f rot %.3f\n", STRUCTURE_NAMES[site.type], site.x, site.z, site.rot);
    }
  }
  double originX = std::floor(startX / REBASE_STEP) * REBASE_STEP, originZ = std::floor(startZ / REBASE_STEP) * REBASE_STEP;

  ChunkManager cm;
  unsigned hw = std::thread::hardware_concurrency();
  int nThreads = (int)std::max(1u, std::min(6u, hw > 2 ? hw - 2 : 1u));
  cm.init(&gen, nThreads);
  cm.vegDensity = S.vegDensity;

  WorldRenderer wr;
  wr.init(opt.seed);
  CreatureGpu creGpu[CR_COUNT];
  for (int t = 0; t < CR_COUNT; t++) creGpu[t].init(buildCreature(t, opt.seed));
  Particles particles;
  particles.init();
  Shadows shadows;
  shadows.create(S.shadowQuality);
  SceneTargets scene, sceneOther;  // sceneOther: the other side of the water surface while the eye crosses it
  GLuint emptyVao;
  glGenVertexArrays(1, &emptyVao);

  Program pTerrain = makeProgram(SH_TERRAIN_VS, SH_TERRAIN_FS, false, "terrain");
  Program pTerrainS = makeProgram(SH_TERRAIN_VS, SH_TERRAIN_FS, true, "terrain_shadow");
  Program pVeg = makeProgram(SH_VEG_VS, SH_VEG_FS, false, "vegetation");
  Program pVegS = makeProgram(SH_VEG_VS, SH_VEG_FS, true, "vegetation_shadow");
  Program pCre = makeProgram(SH_CREATURE_VS, SH_CREATURE_FS, false, "creature");
  Program pCreS = makeProgram(SH_CREATURE_VS, SH_CREATURE_FS, true, "creature_shadow");
  Program pWater = makeProgram(SH_WATER_VS, SH_WATER_FS, false, "water");
  Program pSky = makeProgram(SH_SKY_VS, SH_SKY_FS, false, "sky");
  Program pPart = makeProgram(SH_PART_VS, SH_PART_FS, false, "particles");
  Program pPost = makeProgram(SH_POST_VS, SH_POST_FS, false, "post", false);
  Program* allProgs[] = {&pTerrain, &pTerrainS, &pVeg, &pVegS, &pCre, &pCreS, &pWater, &pSky, &pPart};
  for (Program* p : allProgs) { p->use(); p->i1("uShadowMap", 0); p->i1("uChunkMask", 3); p->i1("uStormMap", 4); }
  pPost.use();
  pPost.i1("uScene", 2);
  pPost.i1("uSceneUnder", 3);
  if (opt.modelKind >= 0) {
    runModelPreview(opt, pVeg, pCre);
    // one-shot tool: skip the GL teardown (it can stall on some software drivers)
    if (gLogFile) fclose(gLogFile);
    std::fflush(stdout);
    std::_Exit(0);
  }

  // ---------------------------------------------------- loading screen until the surroundings exist
  auto frameSize = [&](int& w, int& h) { glfwGetFramebufferSize(gWin, &w, &h); };
  {
    auto t0 = std::chrono::steady_clock::now();
    int lf = 0;
    while (!glfwWindowShouldClose(gWin)) {
      cm.update(startX, startZ, S.viewDistance + 64.0f, S.grassDistance, 24);
      if (cm.ready(startX, startZ, 300.0f) && lf > 2) break;
      int fw, fh;
      frameSize(fw, fh);
      if (fw > 0 && fh > 0) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, fw, fh);
        glClearColor(0.42f, 0.50f, 0.52f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        float sc = fh / 900.0f;
        ui.begin(fw, fh, sc);
        const char* title = "Terra Primordia";
        float ts = 64 * sc;
        ui.text((fw - ui.textWidth(title, ts)) * 0.5f, fh * 0.40f, title, ts, 0.95f, 0.93f, 0.85f, 1);
        char buf[160];
        int dots = (lf / 10) % 4;
        snprintf(buf, sizeof buf, "A world is being born%s", dots == 0 ? "" : dots == 1 ? "." : dots == 2 ? ".." : "...");
        float bs = 24 * sc;
        ui.text((fw - ui.textWidth("A world is being born...", bs)) * 0.5f, fh * 0.52f, buf, bs, 0.85f, 0.88f, 0.80f, 0.9f);
        snprintf(buf, sizeof buf, "v%s  -  seed %u", TERRA_VERSION, opt.seed);
        ui.text((fw - ui.textWidth(buf, 16 * sc)) * 0.5f, fh * 0.58f, buf, 16 * sc, 0.8f, 0.8f, 0.75f, 0.6f);
        ui.end();
        glfwSwapBuffers(gWin);
      }
      glfwPollEvents();
      lf++;
      if (!testMode) std::this_thread::sleep_for(std::chrono::milliseconds(5));
      else std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    logf("world ready in %.2fs (%zu chunks)\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(), cm.chunks.size());
  }

  // ---------------------------------------------------- player
  Player pl;
  auto groundL = [&](float x, float z) { return cm.height(originX + x, originZ + z); };
  auto waterL = [&](float x, float z) { return cm.waterLevelAt(originX + x, originZ + z); };
  pl.pos = vec3((float)(startX - originX), 0, (float)(startZ - originZ));
  pl.pos.y = groundL(pl.pos.x, pl.pos.z);
  if (opt.lookSet) { pl.yaw = opt.yaw * PI / 180.0f; pl.pitch = opt.pitch * PI / 180.0f; }
  else {
    float bestH = 1e9f;  // face the most open view
    for (int k = 0; k < 16; k++) {
      float a = k * PI / 8, hs = 0;
      for (int d = 1; d <= 6; d++) hs += groundL(pl.pos.x + std::cos(a) * d * 40, pl.pos.z + std::sin(a) * d * 40);
      if (hs < bestH) { bestH = hs; pl.yaw = a; }
    }
    pl.pitch = -0.05f;
  }
  if (hasSite) {
    vec3 to((float)(site.x - originX) - pl.pos.x, 0, (float)(site.z - originZ) - pl.pos.z);
    pl.yaw = std::atan2(to.z, to.x);
    pl.pitch = -0.12f - (opt.flyStart ? std::atan2(opt.flyHeight, length(to) + 1.0f) : 0.0f);
  }
  if (opt.dive) {  // test helper: nearest deep water, 2.5 m under the surface
    for (int i = 0; i < 6000; i++) {
      float a = i * 0.61f, r = 10.0f + i * 2.0f;
      float x = pl.pos.x + std::cos(a) * r, z = pl.pos.z + std::sin(a) * r;
      float wl = waterL(x, z), g = groundL(x, z);
      if (wl - g < std::max(2.3f, opt.diveDepth - 0.5f)) continue;
      pl.pos = vec3(x, std::max(g + 0.1f, wl - 1.1f - opt.diveDepth + 1.1f), z);
      pl.swimming = true;
      break;
    }
  }
  if (opt.flyStart) { pl.fly = true; pl.pos.y = std::max(pl.pos.y, WATER_LEVEL) + opt.flyHeight; }  // above the sea too

  Fauna fauna;
  fauna.originX = originX;
  fauna.originZ = originZ;
  fauna.init(&cm, opt.seed);
  fauna.playerPos = pl.pos;
  if (opt.peek >= 0 && opt.peek < CR_COUNT) {
    // a few seconds of simulation (a spawn every half second), until one of that type shows up
    for (int i = 0; i < 900 && fauna.inst[opt.peek].empty(); i++) fauna.update(1.0f / 30.0f, pl.pos, vec3(1, 0, 0), 0.0f);
    for (int i = 0; i < 30; i++) fauna.update(1.0f / 30.0f, pl.pos, vec3(1, 0, 0), 0.0f);
    float best = 1e9f;
    vec3 tgt = pl.pos;
    for (const auto& c : fauna.inst[opt.peek]) {
      float d = length(vec3(c.x, 0, c.z) - vec3(pl.pos.x, 0, pl.pos.z));
      if (d < best) { best = d; tgt = vec3(c.x, c.y, c.z); }
    }
    if (best < 1e8f) {
      const CreatureParams& P = creatureParams(opt.peek);
      float dist = P.flying ? 4.0f : std::max(5.0f, P.flee + 3.0f);
      if (opt.peek == CR_SAUROPOD || opt.peek == CR_MAMMOTH || opt.peek == CR_ICHTHYO) dist = opt.peek == CR_ICHTHYO ? 25.0f : 40.0f;
      if (opt.peek == CR_BIRD || opt.peek == CR_PTERO) dist = 0;
      vec3 dir = normalize(vec3(pl.pos.x - tgt.x, 0, pl.pos.z - tgt.z));
      if (opt.peek == CR_RAPTOR) { pl.pos = tgt + dir * 9.0f - vec3(0, 1.7f, 0); pl.fly = true; }  // meet it in the air
      else if (dist > 0) {
        pl.pos = tgt + dir * dist;
        pl.pos.y = groundL(pl.pos.x, pl.pos.z);
        if (tgt.y < waterL(tgt.x, tgt.z) - 0.5f) pl.pos.y = std::max(pl.pos.y, tgt.y - 1.5f);  // swim at its level
        if (pl.fly) pl.pos.y = std::max(groundL(pl.pos.x, pl.pos.z), WATER_LEVEL) + opt.flyHeight;  // --fly H: from above
      }
      vec3 to = tgt + vec3(0, 0.4f, 0) - (pl.pos + vec3(0, 1.7f, 0));
      pl.yaw = std::atan2(to.z, to.x);
      pl.pitch = std::atan2(to.y, std::sqrt(to.x * to.x + to.z * to.z));
      logf("peek: type %d at %.1f m\n", opt.peek, length(to));
    } else logf("peek: no creature of type %d nearby\n", opt.peek);
  }

  float hours = opt.startHour;
  const float timeRate = 24.0f / (20.0f * 60.0f);  // a full day lasts 20 minutes
  bool timePaused = false;
  double simTime = 0, lastT = glfwGetTime();
  int frame = 0;
  double fpsAccum = 0;
  int fpsFrames = 0;
  float fps = 0;
  if (!testMode) setCapture(true);
  if (opt.menu) { menu.open(); setCapture(false); }
  float smoothBiome[BI_COUNT];
  cm.biome(originX + pl.pos.x, originZ + pl.pos.z, smoothBiome);
  StormMap storm;
  WeatherSystem weather;
  weather.seed(opt.seed);
  weather.force = opt.weather;
  double weatherClock = opt.startHour / timeRate;  // world seconds (follows the day clock, also when skipping)
  float sunVis = -1.0f, sunVisTimer = 0.0f;
  storm.update(gen, originX + pl.pos.x, originZ + pl.pos.z, true);
  std::string noteText;
  float noteTime = -100;
  int shownBiome = -1, candBiome = -1;
  float snowNear = 0;
  float leafTimer = 0, leafWeight = 0;
  bool nearSea = false;
  Rng particleRng(4242);
  float candTime = 0;
  std::unordered_set<uint64_t> seenSites;
  float helpTimer = testMode ? 0.0f : 14.0f;
  bool wasUnder = false, wasOnGround = true;
  float lastVelY = 0;
  int lastFlee = 0;
  float fleeCooldown = 0;

  while (!glfwWindowShouldClose(gWin)) {
    double now = glfwGetTime();
    float dt = (float)(now - lastT);
    lastT = now;
    if (testMode) dt = 1.0f / 30.0f;
    dt = std::min(dt, 0.1f);
    fpsAccum += dt; fpsFrames++;
    if (fpsAccum > 0.5) { fps = (float)(fpsFrames / fpsAccum); fpsAccum = 0; fpsFrames = 0; }
    gDX = gDY = 0;
    gWheel = 0;
    gClicked = false;
    glfwPollEvents();
    int fbw, fbh;
    frameSize(fbw, fbh);
    if (fbw <= 0 || fbh <= 0) { glfwWaitEvents(); continue; }

    // ---------------------------------------------------- menu & input
    bool escP = pressed(GLFW_KEY_ESCAPE);
    if (gFocusLost) {
      gFocusLost = false;
      gFocusGained = false;
      if (!menu.isOpen() && !testMode) { menu.open(); setCapture(false); }
    } else if (gFocusGained) {  // only matters at startup (late focus); after Alt-Tab the pause menu is open
      gFocusGained = false;
      if (!menu.isOpen() && !testMode) setCapture(true);
    }
    if (menu.isOpen()) {
      UiInput in;
      double mx, my;
      glfwGetCursorPos(gWin, &mx, &my);
      int winW, winH;
      glfwGetWindowSize(gWin, &winW, &winH);
      in.mx = mx * fbw / std::max(1, winW);
      in.my = my * fbh / std::max(1, winH);
      in.mouseDown = glfwGetMouseButton(gWin, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
      in.clicked = gClicked;
      in.wheel = gWheel;
      in.up = pressed(GLFW_KEY_UP) | pressed(GLFW_KEY_W);
      in.down = pressed(GLFW_KEY_DOWN) | pressed(GLFW_KEY_S);
      in.left = pressed(GLFW_KEY_LEFT) | pressed(GLFW_KEY_A);
      in.right = pressed(GLFW_KEY_RIGHT) | pressed(GLFW_KEY_D);
      in.enter = pressed(GLFW_KEY_ENTER) | pressed(GLFW_KEY_KP_ENTER) | pressed(GLFW_KEY_SPACE);
      in.back = escP;
      in.fbw = fbw; in.fbh = fbh;
      unsigned changed = 0;
      int prevSel = menu.selection();
      MenuAction act = menu.update(in, S, changed);
      if (audioOk && menu.selection() != prevSel) audio::event(AE_MENU_MOVE);
      if (audioOk && (changed || in.clicked || in.enter)) audio::event(AE_MENU_SELECT);
      if (changed) {
        if (changed & CH_SHADOWS) shadows.create(S.shadowQuality);
        if (changed & CH_VEG) cm.vegDensity = S.vegDensity;
        if (changed & CH_MSAA) { scene.destroy(); sceneOther.destroy(); }
        if (changed & CH_VSYNC) glfwSwapInterval(S.vsync ? 1 : 0);
        if ((changed & CH_VOLUME) && audioOk) audio::setMasterVolume(S.volume);
        if (changed & CH_FULLSCREEN) setFullscreen(S.fullscreen);
        if (!testMode) saveSettings(S, SETTINGS_PATH);
      }
      if (act == MA_RESUME) { menu.close(); setCapture(true); }
      if (act == MA_QUIT) glfwSetWindowShouldClose(gWin, 1);
    } else {
      if (escP && !testMode) { menu.open(); setCapture(false); }
      if (gClicked && !gCaptured && !testMode) setCapture(true);
    }
    bool paused = menu.isOpen();
    if (!paused) {
      if (pressed(GLFW_KEY_F11)) { S.fullscreen = !S.fullscreen; setFullscreen(S.fullscreen); if (!testMode) saveSettings(S, SETTINGS_PATH); }
      if (pressed(GLFW_KEY_F)) { pl.fly = !pl.fly; pl.vel = vec3(0); }
      if (pressed(GLFW_KEY_P)) timePaused = !timePaused;
    }
    bool shotKey = pressed(GLFW_KEY_F12);
    if (!paused) {
      simTime += dt;
      float timeMul = down(GLFW_KEY_T) ? 60.0f : (down(GLFW_KEY_R) ? -60.0f : 0.0f);
      hours += dt * timeRate * ((timePaused ? 0.0f : 1.0f) + timeMul);
      weatherClock += dt * ((timePaused ? 0.0f : 1.0f) + timeMul);
      hours = std::fmod(hours + 24.0f, 24.0f);
      if (gCaptured) {
        float sens = 0.0022f * S.mouseSens;
        pl.yaw += gDX * sens;
        pl.pitch -= gDY * sens * (S.invertY ? -1.0f : 1.0f);
        pl.pitch = clampf(pl.pitch, -1.53f, 1.53f);
      }
    }
    if (helpTimer > 0 && !paused) helpTimer -= dt;

    // ---------------------------------------------------- player physics
    bool ctl = (gCaptured || testMode) && !paused;
    float ground = groundL(pl.pos.x, pl.pos.z);
    float wl = waterL(pl.pos.x, pl.pos.z);
    bool runKey = ctl && (down(GLFW_KEY_LEFT_SHIFT) || down(GLFW_KEY_RIGHT_SHIFT));
    if (!paused) {
      vec3 fwd(std::cos(pl.yaw), 0, std::sin(pl.yaw));
      vec3 right(-fwd.z, 0, fwd.x);
      vec3 look(std::cos(pl.yaw) * std::cos(pl.pitch), std::sin(pl.pitch), std::sin(pl.yaw) * std::cos(pl.pitch));
      bool kF = ctl && (down(GLFW_KEY_W) || down(GLFW_KEY_UP)), kB = ctl && (down(GLFW_KEY_S) || down(GLFW_KEY_DOWN));
      bool kR = ctl && (down(GLFW_KEY_D) || down(GLFW_KEY_RIGHT)), kL = ctl && (down(GLFW_KEY_A) || down(GLFW_KEY_LEFT));
      bool kUp = ctl && down(GLFW_KEY_SPACE), kDown = ctl && (down(GLFW_KEY_C) || down(GLFW_KEY_LEFT_CONTROL));
      if (testMode && opt.walk > 0 && frame >= 20 && frame < 20 + (int)(std::fmod(opt.walk, 100.0f) * 30.0f)) {  // scripted walk (collision tests)
        kF = opt.walk < 100.0f;  // S >= 100: stand still (drop tests from --fly)
        kUp = opt.walkJump;
        pl.fly = false;          // from --fly: drop onto what is below
        if (frame % 6 == 0)
          logf("walk %.1fs: %.2f %.2f %.2f ground %.2f%s\n", (frame - 20) / 30.0f, originX + pl.pos.x, (double)pl.pos.y,
               originZ + pl.pos.z, (double)groundL(pl.pos.x, pl.pos.z), pl.onGround ? " on" : "");
      }
      bool run = runKey;
      if (pl.fly) {
        vec3 w3 = look * ((kF ? 1.f : 0.f) - (kB ? 1.f : 0.f)) + right * ((kR ? 1.f : 0.f) - (kL ? 1.f : 0.f));
        if (kUp) w3.y += 1;
        if (kDown) w3.y -= 1;
        float sp = run ? 110.0f : 22.0f;  // the world is vast: fast flight crosses a range in minutes
        vec3 target = (length(w3) > 0 ? normalize(w3) : vec3(0)) * sp;
        pl.vel = lerp(pl.vel, target, std::min(1.0f, dt * 5.0f));
        pl.pos += pl.vel * dt;
        pl.pos.y = std::max(pl.pos.y, std::max(groundL(pl.pos.x, pl.pos.z), WATER_LEVEL - 1.0f) + 0.3f);
        pl.pos.y = std::min(pl.pos.y, WORLD_MAX_H + 1500.0f);
        pl.onGround = false;
        pl.swimming = false;
      } else {
        bool deep = wl > ground + 1.3f;
        bool wasSwim = pl.swimming;
        pl.swimming = deep && pl.pos.y < wl - 1.15f;
        if (pl.swimming) {
          // swim in 3D: forward follows the gaze (look down to dive), Space rises, C/Ctrl sinks
          if (!wasSwim) {
            if (pl.vel.y < -3.0f && audioOk) audio::event(AE_SPLASH);
            pl.vel.y = std::max(pl.vel.y * 0.3f, -1.5f);
          }
          vec3 w3 = look * ((kF ? 1.f : 0.f) - (kB ? 1.f : 0.f)) + right * ((kR ? 1.f : 0.f) - (kL ? 1.f : 0.f));
          if (kUp) w3.y += 1;
          if (kDown) w3.y -= 1;
          float sp = run ? 3.4f : 2.1f;
          vec3 target = (length(w3) > 0 ? normalize(w3) : vec3(0)) * sp;
          pl.vel = lerp(pl.vel, target, std::min(1.0f, dt * 2.5f));
          if (!kDown && w3.y <= 0.01f && !(kF && look.y < -0.2f)) pl.vel.y += 1.6f * dt;  // gentle buoyancy
          pl.pos += pl.vel * dt;
          float maxFeet = wl - 1.45f;  // head just above the surface
          if (pl.pos.y > maxFeet) { pl.pos.y = maxFeet; pl.vel.y = std::min(pl.vel.y, 0.0f); }
          double ax = originX + pl.pos.x, az = originZ + pl.pos.z;
          Contact ct = cm.resolveCollision(ax, az, pl.pos.y, 1.2f, 0.35f);
          pl.pos.x = (float)(ax - originX); pl.pos.z = (float)(az - originZ);
          ground = std::max(groundL(pl.pos.x, pl.pos.z), ct.support);
          if (pl.pos.y < ground) { pl.pos.y = ground; pl.vel.y = std::max(pl.vel.y, 0.0f); }
          pl.onGround = false;
        } else {
          vec3 wish = fwd * ((kF ? 1.f : 0.f) - (kB ? 1.f : 0.f)) + right * ((kR ? 1.f : 0.f) - (kL ? 1.f : 0.f));
          if (length(wish) > 0) wish = normalize(wish);
          float speed = run ? 9.0f : 4.3f;
          if (wl > pl.pos.y + 0.3f) speed *= 0.6f;  // wading
          vec3 target = wish * speed;
          float accel = pl.onGround ? 10.0f : 2.0f;
          pl.vel.x += (target.x - pl.vel.x) * std::min(1.0f, dt * accel);
          pl.vel.z += (target.z - pl.vel.z) * std::min(1.0f, dt * accel);
          vec3 np = pl.pos + vec3(pl.vel.x, 0, pl.vel.z) * dt;
          float nh = groundL(np.x, np.z);
          float step = length(vec3(pl.vel.x, 0, pl.vel.z)) * dt;
          if (pl.onGround && step > 1e-4f && (nh - ground) / step > 1.6f) {
            pl.vel.x *= 0.2f; pl.vel.z *= 0.2f;
            np = pl.pos + vec3(pl.vel.x, 0, pl.vel.z) * dt;
          }
          pl.pos.x = np.x; pl.pos.z = np.z;
          if (pl.onGround && kUp) {
            pl.vel.y = 6.5f;
            pl.onGround = false;
            if (audioOk) audio::event(AE_JUMP);
          }
          pl.vel.y -= 20.0f * dt;
          pl.pos.y += pl.vel.y * dt;
          double ax = originX + pl.pos.x, az = originZ + pl.pos.z;
          Contact ct = cm.resolveCollision(ax, az, pl.pos.y, 1.75f, 0.35f, pl.pos.y - pl.vel.y * dt);
          pl.pos.x = (float)(ax - originX); pl.pos.z = (float)(az - originZ);
          ground = std::max(groundL(pl.pos.x, pl.pos.z), ct.support);
          if (pl.pos.y + 1.75f > ct.ceiling && ct.ceiling - 1.75f >= ground) {  // head against a ceiling or overhang
            pl.pos.y = ct.ceiling - 1.75f;
            pl.vel.y = std::min(pl.vel.y, 0.0f);
          }
          if (pl.pos.y <= ground) {
            if (!wasOnGround && lastVelY < -7.0f && audioOk) audio::event(wl > ground + 0.3f ? AE_SPLASH : AE_LAND);
            pl.pos.y = ground;
            if (pl.vel.y < 0) pl.vel.y = 0;
            pl.onGround = true;
          } else if (pl.pos.y > ground + 0.25f || pl.vel.y > 0) {
            pl.onGround = false;
          } else if (pl.onGround) {
            pl.pos.y = ground;
          }
        }
      }
      wasOnGround = pl.onGround;
      lastVelY = pl.vel.y;
      float hs = length(vec3(pl.vel.x, 0, pl.vel.z));
      if (pl.onGround && hs > 0.5f) pl.bob += dt * hs * 1.9f;
      pl.bobAmt += ((pl.onGround && hs > 0.5f ? 1.0f : 0.0f) - pl.bobAmt) * std::min(1.0f, dt * 6.0f);
      pl.fovBoost += ((run && hs > 6.0f && !pl.swimming ? 1.0f : 0.0f) - pl.fovBoost) * std::min(1.0f, dt * 4.0f);
    }

    // ---------------------------------------------------- floating origin
    if (std::fabs(pl.pos.x) > REBASE_STEP * 0.75 || std::fabs(pl.pos.z) > REBASE_STEP * 0.75) {
      float sx = (float)(std::round(pl.pos.x / REBASE_STEP) * REBASE_STEP), sz = (float)(std::round(pl.pos.z / REBASE_STEP) * REBASE_STEP);
      originX += sx; originZ += sz;
      pl.pos.x -= sx; pl.pos.z -= sz;
      fauna.rebase(sx, sz);
      particles.shift(sx, sz);
      logf("origin rebased to %.0f %.0f\n", originX, originZ);
    }
    double absX = originX + pl.pos.x, absZ = originZ + pl.pos.z;

    // ---------------------------------------------------- streaming & simulation
    cm.vegDensity = S.vegDensity;
    cm.update(absX, absZ, S.viewDistance + 64.0f, S.grassDistance, 6);
    // distant terrain: 1 km tiles out to the Horizon setting, 4 km tiles to 12-24 km, 16 km tiles to 48 km
    float farR[FAR_LEVELS] = {0.0f, 0.0f, 0.0f};
    if (S.horizonDistance > 0) {
      farR[0] = std::max(S.horizonDistance, S.viewDistance + 1100.0f);
      farR[1] = clampf(farR[0] * 3.0f, 12000.0f, 24000.0f);
      farR[2] = 48000.0f;
    }
    cm.updateFar(absX, absZ, farR, 2);
    const float worldEnd = S.horizonDistance > 0 ? farR[2] : S.viewDistance;
    float bw[BI_COUNT];
    cm.biome(absX, absZ, bw);
    for (int b = 0; b < BI_COUNT; b++) smoothBiome[b] += (bw[b] - smoothBiome[b]) * std::min(1.0f, dt * 0.5f);
    const float contHere = gen.continent(absX, absZ);
    if (!paused) weather.update(dt, weatherClock, absX, absZ, smoothBiome);
    const Weather& wx = weather.now;
    Atmos at = computeAtmos(hours, smoothBiome, worldEnd);
    applyWeather(at, wx);
    if ((sunVisTimer -= dt) <= 0.0f) {
      float v = sunVisibility(cm, absX, absZ, pl.pos.y + 1.7f, at.sunDir);
      sunVis = sunVis < 0 ? v : sunVis + (v - sunVis) * 0.25f;
      sunVisTimer = 0.1f;
    }
    const float glowVis = lerpf(0.12f, 1.0f, sunVis);  // haze glow in the shade of a ridge (the sky keeps it)
    vec3 fwdV(std::cos(pl.yaw), 0, std::sin(pl.yaw));
    if (!paused) fauna.update(dt, pl.pos, fwdV, at.night);
    for (const vec3& sp : fauna.splashes)
      if (length(sp - pl.pos) < 26.0f) particles.burstSpray(sp, 28);
    fauna.splashes.clear();

    vec3 eye = pl.pos + vec3(0, 1.7f + std::sin(pl.bob * 2.0f) * 0.045f * pl.bobAmt, 0);
    if (pl.swimming && pl.pos.y > wl - 1.6f) eye.y += std::sin((float)simTime * 1.6f) * 0.05f;
    float eyeWater = waterL(eye.x, eye.z);
    // The eye moves freely through the water surface. Close to it the camera's near plane cuts the surface, so
    // the scene is drawn twice (in the air and under water) and joined along the waterline on screen.
    bool underwater = eye.y < eyeWater;
    float depthBelow = underwater ? eyeWater - eye.y : 0.0f;
    if (underwater != wasUnder && !paused) {
      if (audioOk) audio::event(underwater ? AE_DIVE : AE_SURFACE);
      if (underwater) particles.burstBubbles(eye + vec3(0, -0.3f, 0), 24);
      wasUnder = underwater;
    }
    storm.update(gen, absX, absZ, false);
    Ambience amb = biomeAmbience(at, wx, smoothBiome, eye.y - std::max(groundL(pl.pos.x, pl.pos.z), WATER_LEVEL),
                                 storm.at(originX + eye.x, originZ + eye.z, eye.y), hours, (float)simTime);
    float stormInfo[4];
    storm.info(originX, originZ, stormInfo);
    float stormBox[4];
    storm.box(originX, originZ, stormBox);
    const float stormOff[4] = {0, 0, 0, 0};
    Atmos atUnder = at;  // murky water: short teal fog, no sky glow
    {
      float bright = clampf(at.lightCol.y * 0.6f + at.skyAmb.y * 2.0f, 0.05f, 1.0f);
      // darker and bluer with depth, never fully black (the abyss stays readable)
      vec3 murk = lerp(vec3(0.025f, 0.10f, 0.11f), vec3(0.012f, 0.05f, 0.11f), smoothstepf(6.0f, 60.0f, depthBelow));
      atUnder.fogCol = murk * bright * (0.12f + 0.88f * std::exp(-depthBelow * 0.05f));
      atUnder.fogDensity = 1.0f / lerpf(32.0f, 24.0f, smoothstepf(4.0f, 40.0f, depthBelow));  // clearer near the surface
      atUnder.fogHeight = 0.0f;  // plain distance murk (no height falloff)
      atUnder.mist = 0;
      atUnder.haze = 0;
      atUnder.sunGlow = vec3(0);
    }
    // what the scene pass being drawn sees (setCommon)
    const Atmos* curAt = underwater ? &atUnder : &at;
    bool curUnder = underwater;

    vec3 look(std::cos(pl.yaw) * std::cos(pl.pitch), std::sin(pl.pitch), std::sin(pl.yaw) * std::cos(pl.pitch));
    float fov = (S.fov + 6.0f * pl.fovBoost) * PI / 180.0f;
    float aspect = (float)fbw / (float)fbh;
    // Two projections (see the main pass): near for the loaded world, far for the distant tiles and the sky.
    float nearFar = std::sqrt((S.viewDistance + 260.0f) * (S.viewDistance + 260.0f) +
                              std::max(3000.0f, eye.y + 400.0f) * std::max(3000.0f, eye.y + 400.0f));
    const float nearZ = 0.1f;
    mat4 proj = perspective(fov, aspect, nearZ, nearFar);
    // the near plane (a small rectangle in front of the eye) straddles the water surface: draw both sides
    vec3 rightV = normalize(cross(look, vec3(0, 1, 0))), upV = cross(rightV, look);
    const float nearH = nearZ * std::tan(fov * 0.5f);
    const float lineC = eye.y + look.y * nearZ - eyeWater, lineX = rightV.y * nearH * aspect, lineY = upV.y * nearH;
    const bool crossing = std::fabs(lineC) < std::fabs(lineX) + std::fabs(lineY) + 0.002f;
    mat4 view = lookAt(eye, eye + look, vec3(0, 1, 0));
    mat4 vp = proj * view;
    Frustum fr;
    fr.fromMatrix(vp);
    // The far near plane must stay in front of every far fragment: those lie beyond viewDistance horizontally,
    // but their view depth is only distance * cos(angle off the view axis), smallest in the screen corners.
    // A plane at 0.7 * viewDistance clipped the far tiles next to the loaded chunks (holes seen from the air).
    float tanY = std::tan(fov * 0.5f), cornerCos = 1.0f / std::sqrt(1.0f + tanY * tanY * (1.0f + aspect * aspect));
    mat4 projFar = perspective(fov, aspect, std::max(S.viewDistance * cornerCos * 0.9f, 10.0f), worldEnd * 1.15f + 6000.0f);
    mat4 vpFar = projFar * view;
    Frustum frFar;
    frFar.fromMatrix(vpFar);

    // shadows: the light direction moves in tiny discrete steps so shadow edges do not crawl
    float hq = std::floor(hours / 0.002f) * 0.002f;
    Atmos atQ = computeAtmos(hq, smoothBiome, worldEnd);
    float shadowW = at.shadowStrength * smoothstepf(-0.03f, 0.08f, at.lightDir.y);
    bool shadowOn = shadows.n > 0 && shadowW > 0.01f;
    float shadowReachExtra = 60.0f;
    if (shadowOn) {
      vec3 L = atQ.lightDir;
      if (L.y < 0.06f) L = normalize(vec3(L.x, 0, L.z) * std::sqrt(1.0f - 0.06f * 0.06f) / std::max(1e-4f, std::sqrt(L.x * L.x + L.z * L.z)) + vec3(0, 0.06f, 0));
      // fit cascades with a constant FOV (the sprint FOV animation must not resize them)
      shadows.compute(eye, look, rightV, upV, (S.fov + 6.0f) * PI / 180.0f, aspect, L, S.shadowDistance);
      shadowReachExtra = std::min(300.0f, 40.0f / std::max(L.y, 0.06f));  // long shadows at low sun
    }
    float wind = 0.35f + 0.9f * wx.wind + smoothBiome[BI_TUNDRA] * 0.3f + smoothBiome[BI_MOUNTAIN] * 0.35f +
                 amb.storm * (0.5f + 0.8f * amb.gust);
    float noiseOffX = (float)std::fmod(originX, 65536.0), noiseOffZ = (float)std::fmod(originZ, 65536.0);

    std::vector<VisChunk> vis;
    for (auto& kv : cm.chunks) {
      Chunk& c = kv.second;
      if (c.state != Chunk::UPLOADED) continue;
      vec3 off((float)(c.cpu->ox - originX), 0, (float)(c.cpu->oz - originZ));
      float dx = std::max(std::max(off.x - eye.x, eye.x - (off.x + CHUNK_SIZE)), 0.0f);
      float dz = std::max(std::max(off.z - eye.z, eye.z - (off.z + CHUNK_SIZE)), 0.0f);
      float dd = std::sqrt(dx * dx + dz * dz);
      if (dd > S.viewDistance + 64.0f) continue;  // eviction ring: loaded but not shown
      vis.push_back({&c, off, dd});
    }
    // nearest first: what is drawn first hides what lies behind it from the costly shading (early depth test)
    std::sort(vis.begin(), vis.end(), [](const VisChunk& a, const VisChunk& b) { return a.dist < b.dist; });
    float maskInfo[3];
    wr.updateMask(vis, originX, originZ, absX, absZ, S.viewDistance, maskInfo);

    // light snowfall in the tundra, over snowy ground and in the mountains (fading in high flight)
    snowNear += (cm.material(absX, absZ, 1) - snowNear) * std::min(1.0f, dt * 0.3f);
    float snowAir = smoothstepf(0.3f, 0.8f, smoothBiome[BI_MOUNTAIN]) * (1.0f - smoothstepf(500.0f, 900.0f, eye.y));
    float cold = std::max(std::max(smoothstepf(0.4f, 0.8f, smoothBiome[BI_TUNDRA]), smoothstepf(0.3f, 0.8f, snowNear)), snowAir);
    // light snowfall where it is cold (more under a grey sky), and the weather's rain falling as snow there
    float snowFall = std::max(cold * (0.35f + 0.55f * wx.cloud), wx.rain * cold);
    float rainFall = wx.rain * (1.0f - cold) * (1.0f - smoothstepf(400.0f, 800.0f, eye.y - WATER_LEVEL));
    auto setCommon = [&](Program& p, const mat4& viewProj) {
      p.use();
      const Atmos& cur = *curAt;
      p.m4("uViewProj", viewProj);
      p.v3("uCamPos", eye);
      p.f1("uTime", (float)simTime);
      p.v3("uLightDir", cur.lightDir);
      p.v3("uLightCol", cur.lightCol);
      p.v3("uSkyAmb", cur.skyAmb);
      p.v3("uGroundAmb", cur.groundAmb);
      p.v3("uFogCol", cur.fogCol);
      p.v3("uZenith", cur.zenith);
      p.v3("uSunDir", cur.sunDir);
      p.v3("uSunGlow", cur.sunGlow * glowVis);
      p.f1("uFogDensity", cur.fogDensity);
      p.f1("uFogHeight", cur.fogHeight);
      p.f1("uFogEnd", cur.fogEnd);
      p.f1("uMist", cur.mist);
      p.f1("uHaze", cur.haze);
      p.f1("uExposure", cur.exposure);
      p.f1("uNight", cur.night);
      p.v3("uOffset", vec3(0));
      p.v2("uNoiseOffset", noiseOffX, noiseOffZ);
      p.i1("uCascadeCount", shadowOn ? shadows.n : 0);
      p.i1("uPcf", shadows.pcf);
      p.f1("uShadowOn", shadowOn ? shadowW * (curUnder ? 0.6f : 1.0f) : 0.0f);
      p.f1("uShadowFar", S.shadowDistance);
      if (shadows.n) {
        glUniformMatrix4fv(p.loc("uShadowMats[0]"), shadows.n, GL_FALSE, shadows.mats[0].m);
        p.v4("uCascadeEnds", shadows.ends);
        p.v4("uCascadeTexel", shadows.texelW);
        p.v4("uCascadeBias", shadows.bias);
      }
      p.f1("uUnderwater", curUnder ? 1.0f : 0.0f);
      p.f1("uWaterY", eyeWater);
      p.f1("uWet", wx.wet * (1.0f - cold));
      p.f1("uFarCut", 0.0f);
      p.f1("uFarOuter", 0.0f);
      p.f1("uFarFill", 0.0f);
      p.v3("uMaskInfo", vec3(maskInfo[0], maskInfo[1], maskInfo[2]));
      p.v4("uStormInfo", curUnder ? stormOff : stormInfo);
      p.v3("uStormCol", amb.stormCol);
      p.f1("uStormSigma", amb.sigma);
      p.f1("uStormTop", storm.top);
      p.v4("uStormBox", stormBox);
    };

    for (int t = 0; t < CR_COUNT; t++) creGpu[t].upload(fauna.inst[t]);
    if (!paused) {
      // every half second: tree crowns that shed leaves, and whether the surf line is near
      leafTimer -= dt;
      if (leafTimer <= 0) {
        leafTimer = 0.5f;
        leafWeight = gatherLeafSources(cm, originX, originZ, eye, 36.0f, particles.leafSources, particleRng);
        nearSea = false;
        for (int k = 0; k < 9 && !nearSea; k++) {
          float an = k * (2 * PI / 8), rr = k == 8 ? 0.0f : 22.0f;
          float x = eye.x + std::cos(an) * rr, z = eye.z + std::sin(an) * rr;
          float w = waterL(x, z);
          nearSea = std::fabs(w - WATER_LEVEL) < 0.3f && w > groundL(x, z) && w - groundL(x, z) < 3.0f;
        }
      }
      const float* sb = smoothBiome;
      float day = 1.0f - at.night, sun = clampf(at.lightCol.x * 0.5f, 0.0f, 1.0f) * day;
      ParticleEnv pe;
      pe.time = (float)simTime;
      pe.night = at.night;
      pe.underwater = underwater;
      pe.waterY = eyeWater;
      pe.seaLevel = WATER_LEVEL;
      pe.lightCol = at.lightCol;
      pe.skyAmb = at.skyAmb;
      pe.wind = vec3(0.8f, 0, 0.55f) * lerpf(wind * 1.4f, 4.0f + 4.0f * wx.storm + 7.0f * wx.storm * amb.gust, amb.storm);  // a gale in the storm
      float warm = (1.0f - cold) * (1.0f - 0.8f * wx.rain);
      pe.amount[PR_FIREFLY] = clampf(0.3f + sb[BI_FOREST] * 0.55f + sb[BI_JUNGLE] * 0.7f + sb[BI_MARSH] * 0.7f + sb[BI_PLAINS] * 0.15f -
                                     sb[BI_DESERT] * 0.25f - sb[BI_TUNDRA] * 0.3f - sb[BI_MOUNTAIN] * 0.2f, 0.0f, 1.0f) * warm;
      pe.amount[PR_POLLEN] = clampf(0.3f + sb[BI_PLAINS] * 0.6f + sb[BI_FOREST] * 0.25f + sb[BI_JUNGLE] * 0.35f + sb[BI_MARSH] * 0.3f +
                                    sb[BI_MOUNTAIN] * 0.3f - sb[BI_DESERT] * 0.25f - sb[BI_TUNDRA] * 0.15f, 0.0f, 1.0f) * day * 0.85f * warm;
      pe.seeds = clampf(0.08f + sb[BI_PLAINS] * 0.4f + sb[BI_SAVANNA] * 0.25f + sb[BI_MOUNTAIN] * 0.25f, 0.0f, 0.6f);
      pe.amount[PR_SNOW] = snowFall;
      pe.amount[PR_LEAF] = clampf(leafWeight * 8.0f / 300.0f, 0.0f, 0.9f) * (0.6f + 0.4f * clampf(wind, 0.0f, 1.0f)) * (0.4f + 0.6f * warm);
      pe.amount[PR_DUST] = clampf(sb[BI_SAVANNA] * 0.9f + sb[BI_DESERT] * 0.9f + sb[BI_JUNGLE] * 0.5f + sb[BI_FOREST] * 0.3f +
                                  sb[BI_PLAINS] * 0.15f, 0.0f, 1.0f) * sun;
      pe.amount[PR_MIDGE] = clampf(sb[BI_MARSH] * 0.95f + sb[BI_JUNGLE] * 0.5f + sb[BI_FOREST] * 0.15f, 0.0f, 1.0f) * (1.0f - at.night * 0.6f) * warm;
      pe.amount[PR_DRIFT] = amb.storm;
      pe.amount[PR_RAIN] = rainFall;
      pe.amount[PR_SPRAY] = nearSea ? 0.6f + 0.4f * clampf(wind - 0.5f, 0.0f, 1.0f) : 0.0f;
      particles.update(dt, eye, pe, groundL, waterL);
    }

    // ---------------------------------------------------- shadow cascades
    if (shadowOn) {
      glBindFramebuffer(GL_FRAMEBUFFER, shadows.fbo);
      glViewport(0, 0, shadows.res, shadows.res);
      glEnable(GL_DEPTH_TEST);
      glDepthFunc(GL_LESS);
      glDepthMask(GL_TRUE);
      glDisable(GL_CULL_FACE);
      glEnable(GL_POLYGON_OFFSET_FILL);
      glPolygonOffset(1.6f, 2.0f);
      for (int i = 0; i < shadows.n; i++) {
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, shadows.tex, 0, i);
        glClear(GL_DEPTH_BUFFER_BIT);
        const Frustum& lf = shadows.fr[i];
        float reach = shadows.ends[i] + shadowReachExtra;
        setCommon(pTerrainS, shadows.mats[i]);
        // same LODs as the main pass: a coarser caster mesh casts sawtooth shadows on steep slopes
        wr.drawTerrain(pTerrainS, vis, lf, eye, reach, 0);
        setCommon(pVegS, shadows.mats[i]);
        pVegS.f1("uWind", wind);
        wr.drawVegetation(pVegS, vis, lf, eye, S.viewDistance, i, (i == 0 && shadows.n > 1) ? 0 : 1, reach);
        wr.drawStructures(pVegS, vis, lf, eye, reach);
        if (i < 3) {
          setCommon(pCreS, shadows.mats[i]);
          for (int t = 0; t < CR_COUNT; t++) creGpu[t].draw();
        }
      }
      glDisable(GL_POLYGON_OFFSET_FILL);
      glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    // ---------------------------------------------------- main pass into a scene target
    auto drawScene = [&](SceneTargets& tgt, bool under) {
      curAt = under ? &atUnder : &at;
      curUnder = under;
      if (tgt.w != fbw || tgt.h != fbh || tgt.fbo == 0) tgt.create(fbw, fbh, S.msaa);
      glBindFramebuffer(GL_FRAMEBUFFER, tgt.drawFbo());
      // vegetation hidden by the near haze is skipped (inside the jungle this is most of it: short sight lines)
      wr.fogCull = curAt->haze > 1e-4f ? 3.2f / curAt->haze : 1e9f;
      glViewport(0, 0, fbw, fbh);
      glEnable(GL_DEPTH_TEST);
      glDepthFunc(GL_LESS);
      glDepthMask(GL_TRUE);
      glClearColor(0, 0, 0, 1);
      glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
      glDisable(GL_CULL_FACE);
      shadows.bindForSampling(0);

      // Two depth ranges: the loaded world is drawn first with a near projection into [0, 0.5], then the far tiles
      // and the sky with their own projection into [0.5, 1]. Far fragments always lie beyond the loaded chunks
      // horizontally, so they can never hide them; this keeps depth precision for both.
      glDepthRange(0.0, 0.5);
      // near pass: the loaded world
      setCommon(pTerrain, vp);
      wr.drawTerrain(pTerrain, vis, fr, eye, S.viewDistance + 64.0f, 0);
      if (S.horizonDistance > 0) wr.drawFarFill(pTerrain, cm, fr, eye, originX, originZ, S.viewDistance, false);
      setCommon(pVeg, vp);
      pVeg.f1("uWind", wind);
      wr.drawVegetation(pVeg, vis, fr, eye, S.viewDistance, -1, 0, 0);
      wr.drawStructures(pVeg, vis, fr, eye, S.viewDistance);
      wr.drawGrass(pVeg, vis, fr, eye, S.grassDistance);
      setCommon(pCre, vp);
      for (int t = 0; t < CR_COUNT; t++) creGpu[t].draw();

      // far pass: distant terrain, sky, distant sea, behind everything already drawn (early depth test: the far
      // world hidden by the near one costs nothing)
      glDepthRange(0.5, 1.0);
      if (S.horizonDistance > 0) {
        setCommon(pTerrain, vpFar);
        wr.drawFarAll(pTerrain, cm, frFar, eye, originX, originZ, S.viewDistance, false);
      }
      {  // sky
        mat4 viewRot = view;
        viewRot.at(0, 3) = viewRot.at(1, 3) = viewRot.at(2, 3) = 0;
        setCommon(pSky, vpFar);
        pSky.m4("uInvViewRot", inverse(proj * viewRot));  // only the direction matters (better conditioned)
        pSky.v3("uMoonDir", at.moonDir);
        pSky.v3("uSunGlow", at.sunGlow);  // the air beyond a ridge is sunlit
        pSky.f1("uCloudCover", 0.12f + 0.9f * wx.cloud + 0.3f * wx.rain);  // rain: a closed grey sky
        pSky.f1("uRain", wx.rain);
        glDepthFunc(GL_LEQUAL);
        glDepthMask(GL_FALSE);
        glBindVertexArray(emptyVao);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_TRUE);
      }
      if (S.horizonDistance > 0) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        setCommon(pWater, vpFar);
        wr.drawFarAll(pWater, cm, frFar, eye, originX, originZ, S.viewDistance, true);
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
      }
      glDepthRange(0.0, 0.5);

      glEnable(GL_BLEND);
      glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
      glDepthMask(GL_FALSE);  // water and particles do not write depth
      setCommon(pWater, vp);
      wr.drawWater(pWater, vis, fr, S.viewDistance + 64.0f);
      if (S.horizonDistance > 0) wr.drawFarFill(pWater, cm, fr, eye, originX, originZ, S.viewDistance, true);
      if (particles.active) {
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);  // premultiplied: glows add, leaves and specks cover
        glEnable(GL_PROGRAM_POINT_SIZE);
        setCommon(pPart, vp);
        pPart.f1("uViewportH", (float)fbh);
        glBindVertexArray(particles.vao);
        glDrawArrays(GL_POINTS, 0, particles.active);
        glDisable(GL_PROGRAM_POINT_SIZE);
      }
      glDisable(GL_BLEND);
      glDepthMask(GL_TRUE);
      glDepthRange(0.0, 1.0);
      tgt.resolve();
    };
    drawScene(scene, underwater);
    if (crossing) drawScene(sceneOther, !underwater);  // the other side of the waterline

    // ---------------------------------------------------- post-process to the window, then UI
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, fbw, fbh);
    glDisable(GL_DEPTH_TEST);
    pPost.use();
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, (crossing && underwater ? sceneOther : scene).colorTex);
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, (crossing && !underwater ? sceneOther : scene).colorTex);
    glActiveTexture(GL_TEXTURE0);
    // where the water plane crosses the screen: height of the near-plane point above the water, linear in NDC
    pPost.v3("uWaterLine", crossing ? vec3(lineC, lineX, lineY) : vec3(underwater ? -1.0f : 1.0f, 0.0f, 0.0f));
    pPost.f1("uDepthBelow", depthBelow);
    pPost.f1("uTime", (float)simTime);
    pPost.f1("uMenuDim", paused ? 1.0f : 0.0f);
    glBindVertexArray(emptyVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glEnable(GL_DEPTH_TEST);

    // notes: biome names and discoveries
    if (!paused) {
      int dom = 0;
      for (int b = 1; b < BI_COUNT; b++)
        if (bw[b] > bw[dom]) dom = b;
      // out at sea the land biome does not matter: "Open sea" (index BI_COUNT)
      bool atSea = wl > ground + 6.0f && contHere < -0.03f;
      if (atSea) dom = BI_COUNT;
      if (atSea || bw[dom] > 0.6f) {
        if (dom != candBiome) { candBiome = dom; candTime = 0; }
        candTime += dt;
        if (dom != shownBiome && (candTime > 3.0f || shownBiome < 0)) {
          shownBiome = dom;
          noteText = dom == BI_COUNT ? "Open sea" : BIOME_NAMES[dom];
          noteTime = (float)simTime;
        }
      }
      const StructureSite* ns = cm.nearestSite(absX, absZ, 120.0f);
      if (ns) {
        double dd = std::sqrt((ns->x - absX) * (ns->x - absX) + (ns->z - absZ) * (ns->z - absZ));
        uint64_t sid = chunkKey((int64_t)std::floor(ns->x), (int64_t)std::floor(ns->z));
        if (dd < ns->radius * 0.8 + 10.0 && !seenSites.count(sid)) {
          seenSites.insert(sid);
          noteText = STRUCTURE_NAMES[ns->type];
          noteTime = (float)simTime;
        }
      }
      if (fauna.fleeEvents != lastFlee) {
        if (audioOk && fleeCooldown <= 0) { audio::event(AE_ANIMAL_FLEE); fleeCooldown = 1.0f; }
        lastFlee = fauna.fleeEvents;
      }
      fleeCooldown -= dt;
    }
    {
      float sc = fbh / 900.0f;
      ui.begin(fbw, fbh, sc);
      float age = (float)simTime - noteTime;
      if (!noteText.empty() && age < 6.0f && !paused) {
        float a = smoothstepf(0.0f, 1.0f, age) * (1.0f - smoothstepf(4.5f, 6.0f, age));
        ui.text(40 * sc, fbh - 90 * sc, noteText.c_str(), 30 * sc, 0.96f, 0.94f, 0.86f, a * 0.9f);
      }
      if (helpTimer > 0 && !paused) {
        float a = std::min(1.0f, helpTimer / 2.0f) * 0.8f;
        const char* h1 = "Esc: pause and settings   \xC2\xB7   WASD + mouse: walk   \xC2\xB7   Shift: run";
        const char* h2 = "Space: jump / swim up   \xC2\xB7   C: dive   \xC2\xB7   F: free flight   \xC2\xB7   T: speed up time";
        float ts = 17 * sc;
        ui.text((fbw - ui.textWidth(h1, ts)) * 0.5f, 30 * sc, h1, ts, 0.95f, 0.95f, 0.9f, a);
        ui.text((fbw - ui.textWidth(h2, ts)) * 0.5f, 56 * sc, h2, ts, 0.95f, 0.95f, 0.9f, a);
      }
      if (S.showFps && !paused) {
        char buf[64];
        snprintf(buf, sizeof buf, "%.0f FPS", fps);
        ui.text(fbw - 110 * sc, 20 * sc, buf, 16 * sc, 0.9f, 0.95f, 0.85f, 0.85f);
      }
      if (paused) {
        char footer[200];
        int hh = (int)hours, mm = (int)((hours - hh) * 60);
        int domNow = 0;
        for (int b = 1; b < BI_COUNT; b++)
          if (bw[b] > bw[domNow]) domNow = b;
        snprintf(footer, sizeof footer, "Seed %u   \xC2\xB7   %02d:%02d   \xC2\xB7   %s", opt.seed, hh, mm, BIOME_NAMES[domNow]);
        menu.draw(ui, S, fbw, fbh, footer);
      }
      ui.end();
    }

    // ---------------------------------------------------- audio
    if (audioOk) {
      AudioState as;
      for (int b = 0; b < BI_COUNT; b++) as.biome[b] = smoothBiome[b];
      as.night = at.night;
      as.underwater = underwater ? 1.0f : 0.0f;
      float nearW = (wl > ground) ? 1.0f : 0.0f;
      for (int k = 0; k < 8 && nearW < 1; k++) {
        float a = k * PI / 4;
        float x = pl.pos.x + std::cos(a) * 7, z = pl.pos.z + std::sin(a) * 7;
        if (waterL(x, z) > groundL(x, z)) nearW = 1;
      }
      as.waterNear = nearW;
      // the sea coast: from the beach a little way inland and out over the shallows, close to the sea level
      as.surf = (1.0f - smoothstepf(0.03f, 0.09f, contHere)) * smoothstepf(-0.12f, -0.05f, contHere) *
                (1.0f - smoothstepf(15.0f, 45.0f, eye.y - WATER_LEVEL)) * (1.0f - 0.8f * smoothBiome[BI_MARSH]);
      as.wind = clampf(wind - 0.4f, 0, 1);
      as.storm = amb.storm;
      as.rain = rainFall;
      as.altitude = std::max(groundL(eye.x, eye.z), WATER_LEVEL) - WATER_LEVEL;
      as.aboveGround = eye.y - std::max(groundL(eye.x, eye.z), WATER_LEVEL);
      as.speed = paused ? 0 : length(vec3(pl.vel.x, 0, pl.vel.z));
      as.onGround = pl.onGround;
      as.swimming = pl.swimming;
      as.running = runKey;
      as.depth = depthBelow;
      audio::setMasterVolume(paused ? S.volume * 0.5f : S.volume);
      audio::update(as, dt);
    }

    // ---------------------------------------------------- screenshots / test mode
    frame++;
    if (shotKey) {
      char name[128];
      time_t tt = time(nullptr);
      struct tm* lt = localtime(&tt);
      strftime(name, sizeof name, "capture_%Y%m%d_%H%M%S.bmp", lt);
      if (saveScreenshot(name, fbw, fbh)) logf("screenshot saved: %s\n", name);
    }
    bool farReady = true;  // test shots also wait (bounded) for the horizon tiles, or they show half-loaded far terrain
    if (testMode && S.horizonDistance > 0 && frame < std::max(opt.frames, 1) + 600)
      for (auto& tiles : cm.farTiles)
        for (auto& kv : tiles) farReady = farReady && kv.second.state == 2;
    static double benchT0 = 0;
    if (testMode && frame == 30) { glFinish(); benchT0 = glfwGetTime(); }
    if (testMode && frame >= std::max(opt.frames, 20 + (int)(std::fmod(opt.walk, 100.0f) * 30.0f)) && farReady) {
      glFinish();
      if (frame > 30) logf("frame time: %.2f ms (frames 30..%d)\n", (glfwGetTime() - benchT0) * 1000.0 / (frame - 30), frame);
      bool ok = saveScreenshot(opt.screenshot, fbw, fbh);
      logf("particles drawn: fireflies %d pollen %d snow %d bubbles %d leaves %d (%zu crowns) dust %d midges %d spray %d drift %d rain %d\n",
           particles.drawn[PR_FIREFLY], particles.drawn[PR_POLLEN], particles.drawn[PR_SNOW], particles.drawn[PR_BUBBLE],
           particles.drawn[PR_LEAF], particles.leafSources.size(), particles.drawn[PR_DUST], particles.drawn[PR_MIDGE],
           particles.drawn[PR_SPRAY], particles.drawn[PR_DRIFT], particles.drawn[PR_RAIN]);
      logf("weather: cloud %.2f rain %.2f wind %.2f storm %.2f wet %.2f\n", wx.cloud, wx.rain, wx.wind, wx.storm, wx.wet);
      logf("test screenshot %s: %s (frames %d, abs pos %.1f %.1f %.1f, hour %.2f, biome %s, chunks %zu, animals %zu, birds %zu, underwater %d)\n",
           opt.screenshot, ok ? "ok" : "FAILED", frame, absX, (double)pl.pos.y, absZ, hours,
           (shownBiome < 0 || shownBiome >= BI_COUNT) ? "Open sea" : BIOME_NAMES[shownBiome], cm.chunks.size(), fauna.animals.size(), fauna.birds.size(),
           underwater ? 1 : 0);
      int farUp = 0;
      size_t farAll = 0;
      for (auto& tiles : cm.farTiles) {
        farAll += tiles.size();
        for (auto& kv : tiles) farUp += kv.second.state == 2;
      }
      logf("far tiles: %d / %zu uploaded\n", farUp, farAll);
      logf("glGetError: 0x%x\n", glGetError());
      break;
    }
    glfwSwapBuffers(gWin);
  }

  if (!testMode) saveSettings(S, SETTINGS_PATH);
  if (audioOk) audio::shutdown();
  cm.shutdown();
  ui.shutdown();
  glfwDestroyWindow(gWin);
  glfwTerminate();
  if (gLogFile) fclose(gLogFile);
  return 0;
}
