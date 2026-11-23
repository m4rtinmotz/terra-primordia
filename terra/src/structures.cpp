// Rare discoverable structures: deterministic placement + procedural low-poly geometry.
#include "structures.h"
#include <cmath>
#include <map>

const char* const STRUCTURE_NAMES[ST_COUNT] = {
  "Ruins", "Stone circle", "Giant carcass", "Abandoned camp", "Giant tree", "Cave", "Watering hole",
  "Stone arch", "Oasis", "Overgrown temple", "Cairns", "Sunken ruins", "Dolmen", "Fishing camp", "Bone huts",
  "Painted rock shelter", "Stilt huts", "Jungle shrine", "Stone corral", "Fallen watchtower", "Highland tarn", "Igloo camp", "Frozen mammoth",
  "Nesting ground", "Tar pit", "Hot springs", "Beached skeleton", "Petrified forest", "Barrow", "Old hut",
  "Abandoned house", "Ruined manor"};

namespace {

// ============================================================== placement (decision path)
// NOTE: everything in this section only uses + - * / sqrt, comparisons and the engine height/biome
// callbacks, so it is bit-identical across compilers/platforms (no libm transcendental functions).

const float TWO_PI_F = 6.28318530718f;

// 16 compass directions (sin, cos of k*22.5 deg), literal constants.
const float DIR16_S[16] = {0.0f, 0.38268343f, 0.70710678f, 0.92387953f, 1.0f, 0.92387953f, 0.70710678f, 0.38268343f,
                           0.0f, -0.38268343f, -0.70710678f, -0.92387953f, -1.0f, -0.92387953f, -0.70710678f, -0.38268343f};
const float DIR16_C[16] = {1.0f, 0.92387953f, 0.70710678f, 0.38268343f, 0.0f, -0.38268343f, -0.70710678f, -0.92387953f,
                           -1.0f, -0.92387953f, -0.70710678f, -0.38268343f, 0.0f, 0.38268343f, 0.70710678f, 0.92387953f};
// 8 ring directions
const float RING8_X[8] = {1.0f, 0.70710678f, 0.0f, -0.70710678f, -1.0f, -0.70710678f, 0.0f, 0.70710678f};
const float RING8_Z[8] = {0.0f, 0.70710678f, 1.0f, 0.70710678f, 0.0f, -0.70710678f, -1.0f, -0.70710678f};

// Biome preference per structure type (0 = never). Each biome keeps a few characteristic landmarks, so a site
// says where one is (see docs/BIOMES.md).
//                               PLAINS FOREST JUNGLE TAIGA SAVANNA MARSH DESERT TUNDRA SNOW
const float PREF[ST_COUNT][BI_COUNT] = {
  {0.55f, 0.75f, 0.00f, 0.00f, 0.00f, 0.00f, 0.45f, 0.00f, 0.00f},  // ruins
  {0.90f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 1.00f, 0.00f},  // stone circle
  {0.00f, 0.00f, 0.00f, 0.00f, 0.90f, 0.00f, 1.00f, 0.80f, 0.00f},  // carcass
  {0.40f, 0.60f, 0.00f, 1.00f, 0.00f, 0.00f, 0.00f, 0.70f, 0.00f},  // camp
  {0.00f, 1.00f, 1.10f, 0.00f, 0.00f, 0.55f, 0.00f, 0.00f, 0.00f},  // giant tree
  {0.00f, 0.45f, 0.75f, 0.70f, 0.45f, 0.00f, 0.60f, 0.00f, 0.80f},  // cave (needs a slope)
  {0.70f, 0.70f, 0.45f, 0.60f, 0.00f, 0.80f, 0.00f, 0.60f, 0.00f},  // pond / watering hole
  {0.00f, 0.00f, 0.00f, 0.00f, 0.80f, 0.00f, 1.20f, 0.00f, 0.30f},  // rock arch (+ rocky coasts)
  {0.00f, 0.00f, 0.00f, 0.00f, 0.55f, 0.00f, 1.50f, 0.00f, 0.00f},  // oasis
  {0.00f, 0.00f, 1.60f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f},  // temple
  {0.00f, 0.00f, 0.00f, 0.90f, 0.00f, 0.00f, 0.00f, 0.90f, 1.30f},  // cairns
  {0.00f, 0.00f, 0.30f, 0.00f, 0.00f, 1.80f, 0.00f, 0.00f, 0.00f},  // sunken ruins (+ coastal lagoons)
  {1.00f, 0.85f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f},  // dolmen
  {0.70f, 0.80f, 0.70f, 1.00f, 0.60f, 0.50f, 0.50f, 0.80f, 0.00f},  // fishing camp (shores only)
  {0.00f, 0.00f, 0.00f, 0.50f, 0.00f, 0.00f, 0.00f, 1.40f, 0.00f},  // bone huts
  {0.00f, 0.00f, 0.00f, 0.00f, 0.95f, 0.00f, 1.00f, 0.00f, 0.00f},  // painted rock shelter
  {0.00f, 0.00f, 0.40f, 0.00f, 0.00f, 1.50f, 0.00f, 0.00f, 0.00f},  // stilt huts (shallow water)
  {0.00f, 0.00f, 1.40f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f},  // jungle shrine
  {1.00f, 0.00f, 0.00f, 0.00f, 0.90f, 0.00f, 0.00f, 0.00f, 0.00f},  // stone corral
  {0.00f, 0.65f, 0.00f, 1.10f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f},  // watchtower
  {0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f},  // highland tarn (placed by its own rule)
  {0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.60f, 2.20f},  // igloo camp
  {0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.30f, 1.40f},  // frozen mammoth
  {0.70f, 0.30f, 0.00f, 0.00f, 0.90f, 0.40f, 0.00f, 0.00f, 0.00f},  // nesting ground
  {0.50f, 0.00f, 0.00f, 0.00f, 0.60f, 0.70f, 0.00f, 0.40f, 0.00f},  // tar pit
  {0.00f, 0.00f, 0.00f, 0.70f, 0.00f, 0.00f, 0.00f, 0.90f, 0.90f},  // hot springs
  {0.30f, 0.30f, 0.30f, 0.30f, 0.30f, 0.00f, 0.30f, 0.30f, 0.00f},  // beached skeleton (sea beaches only)
  {0.00f, 0.00f, 0.00f, 0.00f, 0.50f, 0.00f, 1.00f, 0.00f, 0.00f},  // petrified forest
  {0.80f, 0.50f, 0.00f, 0.40f, 0.00f, 0.00f, 0.00f, 0.60f, 0.00f},  // barrow
  {0.70f, 1.00f, 0.60f, 1.20f, 0.80f, 0.00f, 0.40f, 0.80f, 0.00f},  // old hut
  {1.10f, 0.90f, 0.00f, 0.60f, 0.70f, 0.00f, 0.60f, 0.40f, 0.00f},  // abandoned house
  {0.80f, 0.70f, 0.00f, 0.30f, 0.40f, 0.00f, 0.00f, 0.00f, 0.00f},  // ruined manor
};

const float P_SITE = 0.9f;   // chance a region hosts a site (with worldgen's gate and spacing rule: ~2/3)
const int NCAND = 8;         // candidate points tried per region (flat ground is rare in hills and highlands)

float baseHeight(const TerrainQuery& q, double x, double z) { return q.height(q.ctx, x, z); }

// C1 bump: 1 at t=0, 0 with zero slope at t>=1
inline float bump(float t) {
  if (t >= 1.0f) return 0.0f;
  float u = 1.0f - t * t;
  return u * u;
}
// smooth maximum (C-infinity), overshoots max(a,b) by at most k/2
inline float smax(float a, float b, float k) { return 0.5f * (a + b + std::sqrt((a - b) * (a - b) + k * k)); }
// C1 soft clamp of x to >= 0 (quadratic knee of half-width k)
inline float soft0(float x, float k) {
  if (x >= k) return x;
  if (x <= -k) return 0.0f;
  return (x + k) * (x + k) / (4.0f * k);
}

float typeRadius(int t) {
  switch (t) {
    case ST_RUINS: return 24.0f;
    case ST_STONE_CIRCLE: return 19.0f;
    case ST_CARCASS: return 22.0f;
    case ST_CAMP: return 16.0f;
    case ST_GIANT_TREE: return 26.0f;
    case ST_CAVE: return 18.0f;
    case ST_ROCK_ARCH: return 24.0f;
    case ST_TEMPLE: return 30.0f;
    case ST_CAIRN: return 18.0f;
    case ST_SUNKEN_RUINS: return 26.0f;
    case ST_DOLMEN: return 24.0f;
    case ST_FISH_CAMP: return 18.0f;
    case ST_BONE_HUTS: return 18.0f;
    case ST_ROCK_SHELTER: return 19.0f;
    case ST_STILT_HUTS: return 24.0f;
    case ST_SHRINE: return 19.0f;
    case ST_TARN: return 85.0f;  // refined from the lake size at placement
    case ST_CORRAL: return 21.0f;
    case ST_WATCHTOWER: return 19.0f;
    case ST_IGLOOS: return 20.0f;
    case ST_FROZEN_MAMMOTH: return 16.0f;
    case ST_NESTS: return 20.0f;
    case ST_TAR_PIT: return 20.0f;
    case ST_HOT_SPRINGS: return 22.0f;
    case ST_BEACHED_SKELETON: return 20.0f;
    case ST_PETRIFIED_FOREST: return 22.0f;
    case ST_BARROW: return 24.0f;
    case ST_HUT: return 18.0f;
    case ST_HOUSE: return 24.0f;
    case ST_MANOR: return 40.0f;
    default: return 20.0f;
  }
}

bool isFlattened(int t) {
  return t == ST_RUINS || t == ST_STONE_CIRCLE || t == ST_CAMP || t == ST_CAIRN || t == ST_DOLMEN || t == ST_FISH_CAMP ||
         t == ST_BONE_HUTS || t == ST_ROCK_SHELTER || t == ST_SHRINE || t == ST_CORRAL || t == ST_WATCHTOWER ||
         t == ST_IGLOOS || t == ST_FROZEN_MAMMOTH || t == ST_NESTS || t == ST_TAR_PIT || t == ST_HOT_SPRINGS ||
         t == ST_HUT || t == ST_HOUSE || t == ST_MANOR;
}

// Burial mound: radius and height of the mound (pure functions of the site, shared by terrain and mesh).
float barrowRadius(const StructureSite& s) { return s.radius * 0.46f; }
float barrowHeight(const StructureSite& s) { return 3.0f + 0.35f * (float)((s.seed >> 5) & 3u); }

// yaw snapped to one of 16 directions (temple terrain needs an exact, libm-free rotation)
inline int dir16Of(float rot) {
  int k = (int)(rot * (16.0f / TWO_PI_F) + 0.5f);
  return ((k % 16) + 16) % 16;
}

// Temple geometry shared by the terrain mound and the mesh (pure integer hashing of the site seed).
struct TempleDims {
  int tiers;
  float tierH, base, inset, stairHalf, stairSlope;
  float top() const { return tiers * tierH; }
  float edge(int i) const { return base - i * inset; }   // half-size of tier i
  float topEdge() const { return edge(tiers - 1); }
  float stairFoot() const { return topEdge() + top() / stairSlope; }
};
TempleDims templeDims(uint32_t seed) {
  TempleDims d;
  d.tiers = 3 + (int)((seed >> 3) % 2u);
  d.tierH = 2.5f + 0.15f * (float)((seed >> 7) % 4u);
  d.base = d.tiers == 4 ? 10.0f : 9.0f;
  d.inset = 2.0f;
  d.stairHalf = 1.7f;
  d.stairSlope = 1.3f;
  return d;
}
// Height of the stepped mound above the plaza at temple-local coordinates (stairs on +z).
float templeMound(const TempleDims& T, float lx, float lz) {
  float ax = lx < 0 ? -lx : lx, az = lz < 0 ? -lz : lz;
  float d = smax(ax, az, 0.5f);
  float h = 0.0f;
  for (int i = 0; i < T.tiers; i++) {
    float e = T.edge(i);
    h += T.tierH * (1.0f - smoothstepf(e - 0.7f, e + 0.35f, d));
  }
  if (lz > 0.0f) {
    float top = T.top();
    float ramp = top - soft0((lz - T.topEdge()) * T.stairSlope, 0.4f);  // flat at the top platform
    ramp = soft0(ramp, 0.4f);                                             // and meets the plaza at the foot
    ramp *= 1.0f - smoothstepf(T.stairHalf - 0.2f, T.stairHalf + 0.5f, ax);
    h = smax(h, ramp, 0.15f) - 0.075f;
  }
  return h;
}

// Irregular shoreline of a pond, oasis or tarn basin: 1 in some directions, down to ~0.7 in others (lobes and
// bays from the site seed). Polynomial in the direction (no libm), so it is identical on every platform.
float shoreShape(uint32_t seed, float dx, float dz, float d) {
  if (d < 1e-3f) return 1.0f;
  float u = dx / d, v = dz / d;
  float c2 = u * u - v * v, s2 = 2.0f * u * v;
  float c3 = u * (4.0f * u * u - 3.0f), s3 = v * (3.0f - 4.0f * v * v);
  float c4 = c2 * c2 - s2 * s2, s4 = 2.0f * c2 * s2;
  auto k = [&](int sh) { return (float)((seed >> sh) & 255u) / 127.5f - 1.0f; };
  float lobe = 0.5f * (k(0) * c2 + k(8) * s2) + 0.35f * (k(16) * c3 + k(24) * s3) + 0.25f * (k(4) * c4 + k(12) * s4);
  return 1.0f - 0.3f * (0.5f + 0.5f * clampf(lobe, -1.0f, 1.0f));
}

}  // namespace

// ============================================================== terrain shaping
float structureTerrain(const StructureSite& s, double x, double z, float baseH) {
  float dx = (float)(x - s.x), dz = (float)(z - s.z);
  float d2 = dx * dx + dz * dz;
  float R = s.radius;
  if (d2 >= R * R) return baseH;
  float d = std::sqrt(d2);
  switch (s.type) {
    case ST_RUINS:
    case ST_STONE_CIRCLE:
    case ST_CAMP:
    case ST_CAIRN:
    case ST_DOLMEN:
    case ST_FISH_CAMP:
    case ST_BONE_HUTS:
    case ST_ROCK_SHELTER:
    case ST_SHRINE:
    case ST_CORRAL:
    case ST_WATCHTOWER:
    case ST_IGLOOS:
    case ST_FROZEN_MAMMOTH:
    case ST_NESTS:
    case ST_TAR_PIT:
    case ST_HOT_SPRINGS:
    case ST_HUT:
    case ST_HOUSE:
    case ST_MANOR: {
      // full flattening of the core towards s.y, smooth (C1) blend out to the radius
      float g = 1.0f - smoothstepf(R * 0.42f, R, d);
      return lerpf(baseH, s.y, g);
    }
    case ST_TARN: {  // a deep glacial basin, its rim blending into the surrounding slopes
      if (s.waterR <= 0.0f) return baseH;
      float a = s.waterR * 1.15f;
      float depth = 3.5f + s.waterR * 0.08f;
      float target = s.waterY + 0.5f - depth * bump(d / (a * shoreShape(s.seed, dx, dz, d)));
      float g = 1.0f - smoothstepf(a, R, d);
      return std::min(baseH, lerpf(baseH, target, g));
    }
    case ST_POND:
    case ST_OASIS: {
      if (s.waterR <= 0.0f) return baseH;
      float a = s.waterR * 1.25f;
      float target = s.waterY + 0.4f - 1.9f * bump(d / (a * shoreShape(s.seed, dx, dz, d)));
      float shelf = s.type == ST_OASIS ? 5.0f : 0.0f;  // flat green ring for the palms
      float g = 1.0f - smoothstepf(a + shelf, R, d);
      return lerpf(baseH, target, g);
    }
    case ST_TEMPLE: {
      int k = dir16Of(s.rot);
      float c = DIR16_C[k], sn = DIR16_S[k];
      float lx = c * dx + sn * dz, lz = -sn * dx + c * dz;  // inverse of the mesh rotation
      float g = 1.0f - smoothstepf(R * 0.56f, R, d);
      return lerpf(baseH, s.y, g) + templeMound(templeDims(s.seed), lx, lz);
    }
    case ST_SUNKEN_RUINS:
    case ST_STILT_HUTS: {
      // shallow lagoon: the core sinks under the water level (stored in waterY)
      float target = s.waterY - (s.type == ST_STILT_HUTS ? 0.8f : 1.0f);
      float g = 1.0f - smoothstepf(R * 0.4f, R * 0.95f, d);
      return lerpf(baseH, target, g);
    }
    case ST_GIANT_TREE:
      return baseH + 1.2f * bump(d / (R * 0.55f));
    case ST_BARROW: {  // levelled ground with a rounded grassy mound, a passage cut into its front (local +z)
      int k = dir16Of(s.rot);
      float lx = DIR16_C[k] * dx + DIR16_S[k] * dz, lz = -DIR16_S[k] * dx + DIR16_C[k] * dz;
      float a = barrowRadius(s);
      float cut = (1.0f - smoothstepf(1.6f, 3.0f, lx < 0 ? -lx : lx)) * smoothstepf(a * 0.36f, a * 0.5f, lz);
      float g = 1.0f - smoothstepf(R * 0.5f, R, d);
      return lerpf(baseH, s.y, g) + barrowHeight(s) * bump(d / a) * (1.0f - cut);
    }
    default:
      return baseH;
  }
}

// ============================================================== region placement
namespace {
struct Cand {
  double x, z;
  float hc, gx, gz, g2;
  float r15min, r15max, r32min, r32max;
  float w[BI_COUNT];
  float ice;
};

void probe(const TerrainQuery& q, Cand& c) {
  c.hc = baseHeight(q, c.x, c.z);
  float hx1 = baseHeight(q, c.x + 8.0, c.z), hx0 = baseHeight(q, c.x - 8.0, c.z);
  float hz1 = baseHeight(q, c.x, c.z + 8.0), hz0 = baseHeight(q, c.x, c.z - 8.0);
  c.gx = (hx1 - hx0) * (1.0f / 16.0f);
  c.gz = (hz1 - hz0) * (1.0f / 16.0f);
  c.g2 = c.gx * c.gx + c.gz * c.gz;
  c.r15min = c.r15max = c.hc;
  c.r32min = c.r32max = c.hc;
  for (int k = 0; k < 8; k++) {
    float a = baseHeight(q, c.x + RING8_X[k] * 15.0, c.z + RING8_Z[k] * 15.0);
    float b = baseHeight(q, c.x + RING8_X[k] * 32.0, c.z + RING8_Z[k] * 32.0);
    c.r15min = a < c.r15min ? a : c.r15min;
    c.r15max = a > c.r15max ? a : c.r15max;
    c.r32min = b < c.r32min ? b : c.r32min;
    c.r32max = b > c.r32max ? b : c.r32max;
  }
  for (int b = 0; b < BI_COUNT; b++) c.w[b] = 0.0f;
  if (q.biome) q.biome(q.ctx, c.x, c.z, c.w);
  // frozen lakes: only in the mountains, so the (costly) check is skipped elsewhere
  c.ice = (q.ice && c.w[BI_MOUNTAIN] > 0.3f) ? q.ice(q.ctx, c.x, c.z) : 0.0f;
}

// Suitability score of a type at a candidate (0 = not allowed there).
float suitability(int t, const Cand& c, float wl) {
  if (c.ice > 0.02f) return 0.0f;  // nothing is built on the lake ice
  float sc = 0.0f;
  for (int b = 0; b < BI_COUNT; b++) sc += c.w[b] * PREF[t][b];
  float relief = c.r15max - c.r15min;
  bool land = c.r15min >= wl + 0.8f;
  bool coastal = c.r32min < wl - 1.0f;
  switch (t) {
    case ST_RUINS:
    case ST_STONE_CIRCLE:
    case ST_CAMP:
    case ST_DOLMEN:
      return land && c.g2 < 0.20f * 0.20f && relief < 4.5f ? sc : 0.0f;
    case ST_CAIRN:
      return land && c.g2 < 0.32f * 0.32f && relief < 8.0f ? sc : 0.0f;
    case ST_BONE_HUTS:
    case ST_SHRINE:
    case ST_CORRAL:
    case ST_WATCHTOWER:
    case ST_HUT:
    case ST_HOUSE:
      return land && c.g2 < 0.20f * 0.20f && relief < 4.5f ? sc : 0.0f;
    case ST_MANOR:  // a broad, level spot well above the water
      return land && c.g2 < 0.14f * 0.14f && relief < 3.5f && c.r32max - c.r32min < 7.0f && c.r32min > wl + 1.0f ? sc : 0.0f;
    case ST_ROCK_SHELTER:
      return land && c.g2 < 0.26f * 0.26f && relief < 6.0f ? sc : 0.0f;
    case ST_FISH_CAMP:
      // dry, gentle ground with open water 15-32 m away
      if (c.hc < wl + 1.0f || c.r15min < wl - 0.8f || c.r32min > wl - 0.3f || c.g2 > 0.2f * 0.2f || relief > 4.5f) return 0.0f;
      return sc + 0.9f;
    case ST_STILT_HUTS:
      if (c.w[BI_MARSH] + c.w[BI_JUNGLE] < 0.45f) return 0.0f;
      if (c.hc < wl - 1.2f || c.hc > wl + 0.6f || c.r15min < wl - 2.0f || c.r15max > wl + 1.5f || c.r32min < wl - 3.5f)
        return 0.0f;
      return sc;
    case ST_CARCASS:
    case ST_GIANT_TREE:
      return land && c.g2 < 0.26f * 0.26f && relief < 6.5f ? sc : 0.0f;
    case ST_POND:
      return land && c.g2 < 0.10f * 0.10f && relief < 2.6f && c.r15min > wl + 1.6f ? sc : 0.0f;
    case ST_OASIS:
      if (c.w[BI_DESERT] + c.w[BI_SAVANNA] < 0.5f) return 0.0f;
      return land && c.g2 < 0.12f * 0.12f && relief < 3.5f && c.r15min > wl + 1.6f ? sc : 0.0f;
    case ST_CAVE:  // half weight: steep ground is everywhere in the big ranges
      return c.hc > wl + 2.0f && c.g2 > 0.22f * 0.22f && c.g2 < 0.60f * 0.60f && relief > 4.0f ? sc * 0.5f : 0.0f;
    case ST_IGLOOS:
    case ST_FROZEN_MAMMOTH:
      if (c.w[BI_MOUNTAIN] + 0.5f * c.w[BI_TUNDRA] < 0.4f || c.r32min < wl + 3.0f) return 0.0f;  // not on beaches
      return land && c.g2 < 0.20f * 0.20f && relief < 5.0f ? sc : 0.0f;
    case ST_NESTS:
    case ST_HOT_SPRINGS:
      return land && c.g2 < 0.20f * 0.20f && relief < 4.5f ? sc : 0.0f;
    case ST_TAR_PIT:
    case ST_BARROW:
      return land && c.g2 < 0.16f * 0.16f && relief < 3.5f ? sc : 0.0f;
    case ST_PETRIFIED_FOREST:
      return land && c.g2 < 0.26f * 0.26f && relief < 6.0f ? sc : 0.0f;
    case ST_BEACHED_SKELETON:
      // low, gentle beach with the sea a few metres away
      if (c.hc < wl + 0.4f || c.hc > wl + 4.5f || c.r15min < wl - 1.5f || c.r32min > wl - 0.8f || c.g2 > 0.2f * 0.2f ||
          relief > 4.5f)
        return 0.0f;
      return sc + 1.2f;
    case ST_TARN:  // high, gentle hollows of the highlands, below the snow (the snowy ones are frozen lakes)
      if (c.w[BI_MOUNTAIN] > 0.3f || c.hc < wl + 90.0f) return 0.0f;
      return c.g2 < 0.14f * 0.14f && relief < 10.0f ? sc + 1.2f : 0.0f;
    case ST_ROCK_ARCH:
      if (c.hc < wl + 1.0f || c.r15min < wl - 2.5f || c.g2 > 0.35f * 0.35f || relief > 9.0f) return 0.0f;
      return sc + (coastal ? 0.6f * (1.0f - c.w[BI_MARSH]) : 0.0f);
    case ST_TEMPLE:
      return land && c.g2 < 0.22f * 0.22f && relief < 6.0f && c.r32max - c.r32min < 11.0f && c.r32min > wl + 0.5f ? sc
                                                                                                                : 0.0f;
    case ST_SUNKEN_RUINS:
      if (c.hc < wl - 1.5f || c.hc > wl + 0.5f || c.r15min < wl - 2.5f || c.r15max > wl + 1.5f || c.r32min < wl - 4.5f)
        return 0.0f;
      // marsh pools, or a shallow lagoon behind a coast (any warm/temperate biome)
      return sc + (c.r32max > wl + 0.3f ? 0.12f * (1.0f - c.w[BI_TUNDRA] - c.w[BI_MOUNTAIN]) : 0.0f);
    default:
      return 0.0f;
  }
}
}  // namespace

bool structureForRegion(int64_t rx, int64_t rz, uint32_t worldSeed, const TerrainQuery& q, StructureSite& out) {
  uint64_t ux = (uint64_t)rx, uz = (uint64_t)rz;
  int32_t ix = (int32_t)(uint32_t)(ux ^ (ux >> 32));
  int32_t iz = (int32_t)(uint32_t)(uz ^ (uz >> 32));
  uint32_t h = hash3u(ix, iz, worldSeed ^ 0x51C7A9E3u);
  h = hash3u((int32_t)h, (int32_t)(uint32_t)((ux >> 32) * 31u + (uz >> 32)), worldSeed + 0x9E37u);
  Rng r(h);
  if (r.uniform() >= P_SITE) return false;

  // draw every random value up-front so the stream never depends on terrain
  float jx[NCAND], jz[NCAND];
  for (int k = 0; k < NCAND; k++) {
    jx[k] = r.range(-1.0f, 1.0f);
    jz[k] = r.range(-1.0f, 1.0f);
  }
  float pick = r.uniform();
  float rotU = r.uniform();
  float auxU = r.uniform();
  uint32_t siteSeed = r.next();

  const float wl = q.waterLevel;
  const double jitterR = STRUCT_REGION * 0.5 - 50.0;  // 50 m from the region borders
  Cand cand[NCAND];
  float score[NCAND][ST_COUNT];
  float best[ST_COUNT];
  for (int t = 0; t < ST_COUNT; t++) best[t] = 0.0f;
  for (int k = 0; k < NCAND; k++) {
    Cand& c = cand[k];
    c.x = ((double)rx + 0.5) * STRUCT_REGION + (double)jx[k] * jitterR;
    c.z = ((double)rz + 0.5) * STRUCT_REGION + (double)jz[k] * jitterR;
    probe(q, c);
    for (int t = 0; t < ST_COUNT; t++) {
      score[k][t] = c.hc < wl - 2.0f ? 0.0f : suitability(t, c, wl);
      best[t] = score[k][t] > best[t] ? score[k][t] : best[t];
    }
  }
  // the type is drawn from the best score each type reaches anywhere in the region
  float total = 0.0f;
  for (int t = 0; t < ST_COUNT; t++) total += best[t];
  if (total <= 0.0f) return false;
  float u = pick * total;
  int type = -1;
  for (int t = 0; t < ST_COUNT; t++) {
    if (best[t] <= 0.0f) continue;
    type = t;
    if (u < best[t]) break;
    u -= best[t];
  }
  if (type < 0) return false;

  // first candidate (in drawing order) where the type fits well enough
  for (int k = 0; k < NCAND; k++) {
    if (score[k][type] <= 0.0f || score[k][type] < 0.5f * best[type]) continue;
    const Cand& c = cand[k];
    double cx = c.x, cz = c.z;
    float hc = c.hc;
    StructureSite s;
    s.type = type;
    s.x = cx;
    s.z = cz;
    s.seed = siteSeed;
    s.rot = rotU * TWO_PI_F;
    s.radius = typeRadius(type);
    s.waterY = 0.0f;
    s.waterR = 0.0f;
    s.y = hc;

    if (type == ST_ROCK_SHELTER || type == ST_FISH_CAMP || type == ST_BEACHED_SKELETON) {
      // shelter: open side (local +Z) faces downhill; fishing camp and beached skeleton: local +Z faces the water
      int bd = 0;
      float bestV = -1e30f;
      for (int i = 0; i < 16; i++) {
        float v = 0.0f;
        if (type == ST_ROCK_SHELTER) {
          v = DIR16_S[i] * c.gx - DIR16_C[i] * c.gz;
        } else {
          v = -baseHeight(q, cx - DIR16_S[i] * 30.0, cz + DIR16_C[i] * 30.0);
        }
        if (v > bestV) { bestV = v; bd = i; }
      }
      s.rot = (float)bd * (TWO_PI_F / 16.0f) + (rotU - 0.5f) * 0.3f;
    }
    if (type == ST_CAVE) {
      // mouth (local +Z) faces downhill: local +Z maps to world (-sin rot, cos rot)
      int bd = 0;
      float bestDot = -1e30f;
      for (int i = 0; i < 16; i++) {
        float dt = DIR16_S[i] * c.gx - DIR16_C[i] * c.gz;
        if (dt > bestDot) { bestDot = dt; bd = i; }
      }
      s.rot = (float)bd * (TWO_PI_F / 16.0f);
    } else if (type == ST_TARN) {
      s.waterR = 24.0f + 30.0f * auxU;
      s.radius = s.waterR * 1.3f + 14.0f;
      float a = s.waterR * 1.15f;
      float mn = hc;
      const float rads[3] = {a * 0.7f, a, (a + s.radius) * 0.5f};
      for (int i = 0; i < 3; i++)
        for (int j = 0; j < 8; j++) {
          float hh = baseHeight(q, cx + RING8_X[j] * rads[i], cz + RING8_Z[j] * rads[i]);
          mn = hh < mn ? hh : mn;
        }
      s.waterY = mn - 0.8f;  // the lowest point of the rim holds the water in
      if (hc - s.waterY > 9.0f) continue;
    } else if (type == ST_POND || type == ST_OASIS) {
      if (type == ST_POND) {
        s.waterR = 7.0f + 3.0f * auxU;
        s.radius = s.waterR * 1.25f + 9.0f;
      } else {
        s.waterR = 8.0f + 3.0f * auxU;
        s.radius = s.waterR * 1.25f + 14.0f;
      }
      float a = s.waterR * 1.25f;
      float mn = hc;
      const float rads[3] = {a * 0.75f, a, (a + s.radius) * 0.5f};
      for (int i = 0; i < 3; i++)
        for (int j = 0; j < 8; j++) {
          float hh = baseHeight(q, cx + RING8_X[j] * rads[i], cz + RING8_Z[j] * rads[i]);
          mn = hh < mn ? hh : mn;
        }
      s.waterY = mn - 0.6f;
      if (s.waterY < wl + 0.5f) continue;
      if (hc - s.waterY > (type == ST_OASIS ? 3.5f : 2.6f)) continue;
    } else if (type == ST_TEMPLE) {
      s.rot = (float)((int)(rotU * 16.0f) & 15) * (TWO_PI_F / 16.0f);
      float sum = hc;
      for (int j = 0; j < 8; j++) sum += baseHeight(q, cx + RING8_X[j] * 12.0, cz + RING8_Z[j] * 12.0);
      s.y = sum * (1.0f / 9.0f);
      if (s.y < wl + 1.0f) continue;
      out = s;  // s.y stays the plaza level (the mound rises above it)
      return true;
    } else if (type == ST_BARROW) {
      s.rot = (float)((int)(rotU * 16.0f) & 15) * (TWO_PI_F / 16.0f);  // exact, libm-free rotation for the passage cut
      float sum = hc;
      for (int j = 0; j < 8; j++) sum += baseHeight(q, cx + RING8_X[j] * 8.0, cz + RING8_Z[j] * 8.0);
      s.y = sum * (1.0f / 9.0f);
      if (s.y < wl + 1.0f) continue;
      out = s;  // s.y stays the level of the foot (the mound rises above it)
      return true;
    } else if (type == ST_SUNKEN_RUINS || type == ST_STILT_HUTS) {
      s.waterY = wl;  // shaping reference only (waterR = 0: the sea/marsh water itself fills the lagoon)
    } else if (isFlattened(type)) {
      // flatten target: mean of the center and an inner ring (gentle cut & fill)
      float sum = hc;
      for (int j = 0; j < 8; j++) sum += baseHeight(q, cx + RING8_X[j] * 8.0, cz + RING8_Z[j] * 8.0);
      s.y = sum * (1.0f / 9.0f);
      if (s.y < wl + 1.0f) continue;
    }
    s.y = structureTerrain(s, cx, cz, hc);
    out = s;
    return true;
  }
  return false;
}

// ============================================================== geometry
namespace {

vec3 jit(Rng& r, vec3 c, float amt) {
  float k = 1.0f + r.range(-amt, amt);
  return vec3(clampf(c.x * k * (1 + r.range(-amt, amt) * 0.4f), 0, 1), clampf(c.y * k, 0, 1),
              clampf(c.z * k * (1 + r.range(-amt, amt) * 0.4f), 0, 1));
}

// orthonormal basis helpers
void basisFromUp(vec3 up, vec3 hint, vec3& ax, vec3& az) {
  ax = normalize(hint - up * dot(hint, up));
  az = cross(ax, up);
}

struct Builder {
  const StructureSite& s;
  const TerrainQuery& q;
  MeshData& m;
  Rng r;
  float cr, sr;
  std::vector<StructCollider> col;
  std::vector<StructSpawn> spw;
  float bw[BI_COUNT];

  Builder(const StructureSite& s_, const TerrainQuery& q_, MeshData& m_)
      : s(s_), q(q_), m(m_), r((uint64_t)s_.seed * 2654435761ull + 77u), cr(std::cos(s_.rot)), sr(std::sin(s_.rot)) {
    for (int b = 0; b < BI_COUNT; b++) bw[b] = 0.0f;
    if (q.biome) q.biome(q.ctx, s.x, s.z, bw);
  }

  // final ground height at site-local (unrotated design) coordinates, relative to s.y
  float ground(float lx, float lz) const {
    float wx = cr * lx - sr * lz, wz = sr * lx + cr * lz;
    double X = s.x + wx, Z = s.z + wz;
    return structureTerrain(s, X, Z, q.height(q.ctx, X, Z)) - s.y;
  }
  float gmin(float lx, float lz, float rad) const {
    float g = ground(lx, lz);
    for (int k = 0; k < 6; k++) {
      float a = k * (TWO_PI_F / 6.0f);
      float v = ground(lx + std::cos(a) * rad, lz + std::sin(a) * rad);
      g = v < g ? v : g;
    }
    return g;
  }
  float gmax(float lx, float lz, float rad) const {
    float g = ground(lx, lz);
    for (int k = 0; k < 6; k++) {
      float a = k * (TWO_PI_F / 6.0f);
      float v = ground(lx + std::cos(a) * rad, lz + std::sin(a) * rad);
      g = v > g ? v : g;
    }
    return g;
  }
  vec3 onGround(float lx, float lz, float dy = 0.0f) const { return vec3(lx, ground(lx, lz) + dy, lz); }

  // solid cylinder; its bottom and top are taken from the site mesh inside it (see finish)
  void collider(float x, float z, float rad) { col.push_back({x, z, rad, 1.0f, -1.0f, 0, 0, 1, 0}); }
  // solid box (half sizes hx, hz, turned by 'ang' in the site frame), from y0 to y1 (relative to s.y)
  void boxCollider(float x, float z, float hx, float hz, float ang, float y0, float y1) {
    col.push_back({x, z, std::sqrt(hx * hx + hz * hz), y0, y1, hx, hz, std::cos(ang), std::sin(ang)});
  }
  void spawn(int cr_, float x, float z, int count) { spw.push_back({cr_, x, z, count}); }

  // ---- primitives
  // flat triangle, oriented so its normal points away from 'inside'; moss on up-facing faces
  void tri(vec3 a, vec3 b, vec3 c, vec3 inside, vec3 col_, float fa, float fb, float fc, vec3 moss = vec3(-1),
           float mossLo = 0.5f) {
    vec3 n = normalize(cross(b - a, c - a));
    if (dot(n, (a + b + c) / 3.0f - inside) < 0) { vec3 t = b; b = c; c = t; float tf = fb; fb = fc; fc = tf; n = -n; }
    vec3 cc = col_;
    if (moss.x >= 0) cc = lerp(cc, moss, smoothstepf(mossLo, mossLo + 0.3f, n.y));
    m.tri(m.add(a, n, cc, fa), m.add(b, n, cc, fb), m.add(c, n, cc, fc));
  }
  // un-oriented flat triangle (thin double-sided surfaces)
  void tri2(vec3 a, vec3 b, vec3 c, vec3 col_, float fa, float fb, float fc) {
    vec3 n = normalize(cross(b - a, c - a));
    if (n.y < 0) n = -n;
    m.tri(m.add(a, n, col_, fa), m.add(b, n, col_, fb), m.add(c, n, col_, fc));
  }
  void quad2(vec3 a, vec3 b, vec3 c, vec3 d, vec3 col_, float fa, float fb, float fc, float fd) {
    tri2(a, b, c, col_, fa, fb, fc);
    tri2(a, c, d, col_, fa, fc, fd);
  }

  // Loft between rings (same vertex count); flat shaded faces, caps optional
  void loft(const std::vector<std::vector<vec3>>& rings, vec3 c0, vec3 c1, vec3 moss, float colJit, bool capTop,
            bool capBot, float topRaise = 0.0f, float flex0 = 0.0f, float flex1 = 0.0f, float mossLo = 0.5f) {
    size_t L = rings.size(), N = rings[0].size();
    std::vector<vec3> cen(L);
    for (size_t l = 0; l < L; l++) {
      vec3 c;
      for (size_t j = 0; j < N; j++) c += rings[l][j];
      cen[l] = c / (float)N;
    }
    for (size_t l = 0; l + 1 < L; l++) {
      float t = (float)l / (float)(L > 1 ? L - 1 : 1);
      vec3 inside = (cen[l] + cen[l + 1]) * 0.5f;
      float fa = lerpf(flex0, flex1, t), fb = lerpf(flex0, flex1, (float)(l + 1) / (float)(L - 1));
      for (size_t j = 0; j < N; j++) {
        size_t j2 = (j + 1) % N;
        vec3 cc = jit(r, lerp(c0, c1, t), colJit);
        tri(rings[l][j], rings[l][j2], rings[l + 1][j2], inside, cc, fa, fa, fb, moss, mossLo);
        tri(rings[l][j], rings[l + 1][j2], rings[l + 1][j], inside, cc, fa, fb, fb, moss, mossLo);
      }
    }
    if (capTop) {
      vec3 axis = normalize(cen[L - 1] - cen[0]);
      vec3 top = cen[L - 1] + axis * topRaise;
      vec3 inside = cen[L - 1] - axis * 0.5f;
      for (size_t j = 0; j < N; j++)
        tri(rings[L - 1][j], rings[L - 1][(j + 1) % N], top, inside, jit(r, c1, colJit), flex1, flex1, flex1, moss, mossLo);
    }
    if (capBot) {
      vec3 axis = normalize(cen[L - 1] - cen[0]);
      vec3 inside = cen[0] + axis * 0.5f;
      for (size_t j = 0; j < N; j++)
        tri(rings[0][j], rings[0][(j + 1) % N], cen[0], inside, jit(r, c0, colJit), flex0, flex0, flex0, moss, mossLo);
    }
  }

  // Oriented, slightly irregular box
  void box(vec3 c, vec3 ax, vec3 ay, vec3 az, vec3 h, float jitter, vec3 col_, vec3 moss = vec3(-1), float colJit = 0.06f,
           bool capBot = true) {
    const float sx[4] = {-1, 1, 1, -1}, sz[4] = {-1, -1, 1, 1};
    std::vector<std::vector<vec3>> rings(2, std::vector<vec3>(4));
    float jm = jitter * (h.x < h.z ? (h.x < h.y ? h.x : h.y) : (h.z < h.y ? h.z : h.y));
    for (int l = 0; l < 2; l++)
      for (int k = 0; k < 4; k++)
        rings[l][k] = c + ax * (sx[k] * h.x) + ay * (l ? h.y : -h.y) + az * (sz[k] * h.z) +
                      vec3(r.range(-jm, jm), r.range(-jm, jm), r.range(-jm, jm));
    loft(rings, col_, col_, moss, colJit, true, capBot);
  }

  // Smooth tube along a polyline (bones, poles, branches, trunks)
  void tube(const std::vector<vec3>& path, const std::vector<float>& radii, int segs, vec3 c0, vec3 c1,
            float flex0 = 0.0f, float flex1 = 0.0f, bool capTop = false, bool capBot = false, vec3 capCol = vec3(-1)) {
    size_t n = path.size();
    uint32_t start = (uint32_t)m.v.size();
    vec3 prevS;
    for (size_t k = 0; k < n; k++) {
      vec3 dir = (k + 1 < n) ? path[k + 1] - path[k] : path[k] - path[k - 1];
      if (k > 0 && k + 1 < n) dir = path[k + 1] - path[k - 1];
      dir = normalize(dir);
      vec3 ref = std::fabs(dir.y) < 0.9f ? vec3(0, 1, 0) : vec3(1, 0, 0);
      vec3 sv = normalize(cross(dir, ref));
      if (k > 0 && dot(sv, prevS) < 0) sv = -sv;
      prevS = sv;
      vec3 tv = cross(sv, dir);
      float tt = (float)k / (float)(n - 1);
      vec3 cc = lerp(c0, c1, tt);
      float fl = lerpf(flex0, flex1, tt);
      for (int i = 0; i <= segs; i++) {
        float a = (float)i / segs * TWO_PI_F;
        vec3 nn = sv * std::cos(a) + tv * std::sin(a);
        m.add(path[k] + nn * radii[k], nn, cc * (0.92f + 0.08f * std::cos(a * 3)), fl);
      }
    }
    for (size_t k = 0; k + 1 < n; k++)
      for (int i = 0; i < segs; i++) {
        uint32_t a = start + (uint32_t)(k * (segs + 1) + i);
        uint32_t b = a + 1, c = a + segs + 1, d = c + 1;
        m.tri(a, c, b);
        m.tri(b, c, d);
      }
    vec3 cap = capCol.x >= 0 ? capCol : c1;
    if (capTop) {
      vec3 dn = normalize(path[n - 1] - path[n - 2]);
      uint32_t ci = m.add(path[n - 1], dn, cap, flex1);
      uint32_t base = (uint32_t)m.v.size();
      uint32_t ring = start + (uint32_t)((n - 1) * (segs + 1));
      for (int i = 0; i <= segs; i++) {
        const Vtx& v = m.v[ring + i];
        m.add(vec3(v.px, v.py, v.pz), dn, cap, flex1);
      }
      for (int i = 0; i < segs; i++) m.tri(base + i, ci, base + i + 1);
    }
    if (capBot) {
      vec3 dn = normalize(path[0] - path[1]);
      vec3 capc = capCol.x >= 0 ? capCol : c0;
      uint32_t ci = m.add(path[0], dn, capc, flex0);
      uint32_t base = (uint32_t)m.v.size();
      for (int i = 0; i <= segs; i++) {
        const Vtx& v = m.v[start + i];
        m.add(vec3(v.px, v.py, v.pz), dn, capc, flex0);
      }
      for (int i = 0; i < segs; i++) m.tri(base + i + 1, ci, base + i);
    }
  }

  // Displaced flat-shaded blob along an arbitrary basis (rocks, foliage clumps, skull...)
  void blob(vec3 c, vec3 ax, vec3 ay, vec3 az, vec3 rad, int subdiv, vec3 col_, float colVar, float displace,
            bool soft, vec3 moss = vec3(-1), float flexScale = 0.0f, float flexH = 1.0f, float darkBottom = 0.28f) {
    IcoSphere ico(subdiv);
    std::vector<vec3> p(ico.verts.size());
    for (size_t i = 0; i < p.size(); i++) {
      vec3 d = ico.verts[i];
      float k = 1.0f + r.range(-displace, displace);
      p[i] = c + (ax * (d.x * rad.x) + ay * (d.y * rad.y) + az * (d.z * rad.z)) * k;
    }
    for (size_t i = 0; i < ico.faces.size(); i += 3) {
      vec3 a = p[ico.faces[i]], b = p[ico.faces[i + 1]], cc = p[ico.faces[i + 2]];
      vec3 fc = jit(r, col_, colVar);
      vec3 n = normalize(cross(b - a, cc - a));
      float yc = dot((a + b + cc) / 3.0f - c, ay) / (rad.y + 1e-3f);
      fc = fc * ((1.0f - darkBottom) + darkBottom * clampf(yc * 0.5f + 0.5f, 0, 1));
      if (moss.x >= 0 && n.y > 0.5f) fc = lerp(fc, moss, smoothstepf(0.5f, 0.85f, n.y));
      auto fl = [&](vec3 v) { float f = clampf((v.y - (c.y - rad.y)) / flexH, 0, 1); return f * f * flexScale; };
      if (soft) {
        vec3 sn = normalize(n * 0.6f + normalize((a + b + cc) / 3.0f - c) * 0.4f + vec3(0, 0.25f, 0));
        m.tri(m.add(a, sn, fc, fl(a)), m.add(b, sn, fc, fl(b)), m.add(cc, sn, fc, fl(cc)));
      } else {
        m.tri(m.add(a, n, fc, fl(a)), m.add(b, n, fc, fl(b)), m.add(cc, n, fc, fl(cc)));
      }
    }
  }
  void rock(vec3 c, vec3 rad, int subdiv, vec3 col_, vec3 moss = vec3(0.28f, 0.38f, 0.14f)) {
    float a = r.range(0, TWO_PI_F);
    vec3 ax(std::cos(a), 0, std::sin(a)), az(-ax.z, 0, ax.x);
    blob(c, ax, vec3(0, 1, 0), az, rad, subdiv, col_, 0.08f, 0.22f, false, moss);
  }

  // Arching frond (ferns)
  void frond(vec3 base, float yaw, float len, float rise, float droop, float width, int segs, vec3 col_,
             float flexBase, float flexTip) {
    vec3 fwd(std::cos(yaw), 0, std::sin(yaw));
    vec3 side(-fwd.z, 0, fwd.x);
    std::vector<vec3> sp(segs + 1);
    for (int k = 0; k <= segs; k++) {
      float t = (float)k / segs;
      sp[k] = base + fwd * (t * len) + vec3(0, (rise * t - droop * t * t) * len, 0);
    }
    for (int k = 0; k < segs; k++) {
      float t0 = (float)k / segs, t1 = (float)(k + 1) / segs, tm = (t0 + t1) * 0.5f;
      float w = width * std::sin(PI * (0.15f + 0.85f * tm)) * (1.0f - 0.3f * tm);
      vec3 a = sp[k], b = sp[k + 1], mid = (a + b) * 0.5f, tang = normalize(b - a);
      float f0 = lerpf(flexBase, flexTip, t0), f1 = lerpf(flexBase, flexTip, t1), fm = (f0 + f1) * 0.5f;
      vec3 c = jit(r, col_, 0.12f) * (0.8f + 0.2f * (1 - tm));
      for (int sd = -1; sd <= 1; sd += 2) {
        vec3 tip = mid + side * (w * sd) + tang * (w * 0.6f) + vec3(0, -w * 0.25f, 0);
        vec3 a2 = lerp(a, b, 0.15f);
        if (sd > 0) m.softTri(a2, b, tip, c, f0, f1, fm + 0.05f);
        else m.softTri(b, a2, tip, c, f1, f0, fm + 0.05f);
      }
    }
  }
  void fern(float x, float z, float scale = 1.0f, vec3 leaf = vec3(0.30f, 0.47f, 0.17f)) {
    vec3 b = onGround(x, z, 0.02f);
    int nf = 7;
    float y0 = r.range(0, TWO_PI_F);
    for (int f = 0; f < nf; f++) {
      float yaw = y0 + (float)f / nf * TWO_PI_F + r.range(-0.3f, 0.3f);
      frond(b, yaw, r.range(0.7f, 1.0f) * scale, r.range(1.6f, 2.1f), r.range(1.3f, 1.7f), 0.13f * scale, 6, leaf,
            0.0f, 0.5f);
    }
  }
  // Grass / reed tuft made of thin blades
  void blades(vec3 base, int n, float hMin, float hMax, float spread, float w, vec3 cb, vec3 ct, float flexTip) {
    for (int i = 0; i < n; i++) {
      vec3 b = base + vec3(r.range(-spread, spread), -0.05f, r.range(-spread, spread));
      float hgt = r.range(hMin, hMax);
      float a = r.range(0, TWO_PI_F);
      vec3 side(std::cos(a), 0, std::sin(a));
      vec3 lean = vec3(-side.z, 0, side.x) * r.range(0.02f, 0.22f) * hgt;
      vec3 mid = b + vec3(0, hgt * 0.55f, 0) + lean * 0.3f, tip = b + vec3(0, hgt, 0) + lean;
      vec3 n = normalize(vec3(0, 1, 0) + vec3(-side.z, 0, side.x) * 0.3f);
      uint32_t i0 = m.add(b - side * w, n, cb, 0), i1 = m.add(b + side * w, n, cb, 0);
      uint32_t i2 = m.add(mid - side * (w * 0.7f), n, lerp(cb, ct, 0.6f), flexTip * 0.4f);
      uint32_t i3 = m.add(mid + side * (w * 0.7f), n, lerp(cb, ct, 0.6f), flexTip * 0.4f);
      uint32_t i4 = m.add(tip, n, ct, flexTip);
      m.tri(i0, i1, i3); m.tri(i0, i3, i2); m.tri(i2, i3, i4);
    }
  }

  // Finish: bake rotation into everything added since vertex 'start'
  void finish(size_t start, std::vector<StructCollider>& colOut, std::vector<StructSpawn>& spOut) {
    for (auto& c : col) {
      if (c.y0 <= c.y1) continue;  // explicit heights
      float lo = ground(c.x, c.z), hi = -1e9f, rr = c.r * c.r * 1.2f;
      for (size_t i = start; i < m.v.size(); i++) {
        const Vtx& v = m.v[i];
        float dx = v.px - c.x, dz = v.pz - c.z;
        if (dx * dx + dz * dz > rr) continue;
        lo = std::min(lo, v.py);
        hi = std::max(hi, v.py);
      }
      c.y0 = lo - 0.5f;
      c.y1 = hi > lo ? hi : lo + 1.5f;
    }
    for (size_t i = start; i < m.v.size(); i++) {
      Vtx& v = m.v[i];
      float x = v.px, z = v.pz;
      v.px = cr * x - sr * z;
      v.pz = sr * x + cr * z;
      float nx = v.nx, nz = v.nz;
      v.nx = cr * nx - sr * nz;
      v.nz = sr * nx + cr * nz;
    }
    for (auto& c : col)
      colOut.push_back({cr * c.x - sr * c.z, sr * c.x + cr * c.z, c.r, c.y0, c.y1, c.hx, c.hz, cr * c.ca - sr * c.sa,
                        sr * c.ca + cr * c.sa});
    for (auto& p : spw) spOut.push_back({p.creature, cr * p.x - sr * p.z, sr * p.x + cr * p.z, p.count});
  }
};

// ---------------------------------------------------------------- colors
const vec3 C_MOSS(0.28f, 0.38f, 0.14f);
const vec3 C_STONE_CUT(0.55f, 0.52f, 0.46f);
const vec3 C_STONE(0.47f, 0.46f, 0.43f);
const vec3 C_LICHEN(0.60f, 0.58f, 0.42f);
const vec3 C_BONE(0.80f, 0.76f, 0.66f);
const vec3 C_BONE_OLD(0.62f, 0.58f, 0.47f);
const vec3 C_BARK(0.32f, 0.25f, 0.17f);
const vec3 C_WOOD(0.62f, 0.50f, 0.34f);
const vec3 C_POLE(0.42f, 0.34f, 0.24f);
const vec3 C_HIDE(0.52f, 0.41f, 0.29f);

// ================================================================= RUINS
void column(Builder& b, float x, float z, float height, float rad, bool capital) {
  float g = b.gmin(x, z, rad + 0.3f);
  // plinth
  b.box(vec3(x, g + 0.05f, z), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(rad + 0.22f, 0.3f, rad + 0.22f), 0.08f,
        C_STONE_CUT * 0.92f, C_MOSS);
  float y = g + 0.35f;
  float top = g + 0.35f + height;
  int seg = 0;
  while (y < top - 0.2f) {
    float dh = b.r.range(0.95f, 1.25f);
    bool last = y + dh >= top - 0.2f;
    if (last) dh = top - y;
    std::vector<std::vector<vec3>> rings(2, std::vector<vec3>(8));
    float ox = b.r.range(-0.03f, 0.03f), oz = b.r.range(-0.03f, 0.03f);
    float rr = rad * (1.0f - 0.04f * seg);
    for (int l = 0; l < 2; l++)
      for (int k = 0; k < 8; k++) {
        float a = k * (TWO_PI_F / 8.0f);
        float yy = y + (l ? dh : 0.0f);
        if (l && last && !capital) yy += b.r.range(-0.25f, 0.12f);  // broken top
        rings[l][k] = vec3(x + ox + std::cos(a) * rr, yy, z + oz + std::sin(a) * rr);
      }
    b.loft(rings, C_STONE_CUT, C_STONE_CUT * 1.03f, C_MOSS, 0.05f, true, false);
    y += dh;
    seg++;
  }
  if (capital) {
    b.box(vec3(x, top + 0.18f, z), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(rad + 0.25f, 0.18f, rad + 0.25f),
          0.06f, C_STONE_CUT, C_MOSS);
  }
  b.collider(x, z, rad + 0.2f);
}

void fallenColumn(Builder& b, float x, float z, float yaw, float rad, int drums) {
  vec3 dir(std::cos(yaw), 0, std::sin(yaw));
  float t = 0;
  for (int d = 0; d < drums; d++) {
    float len = b.r.range(0.9f, 1.2f);
    float tc = t + len * 0.5f;
    float px = x + dir.x * tc, pz = z + dir.z * tc;
    float g = b.ground(px, pz);
    float yaw2 = yaw + b.r.range(-0.25f, 0.25f);
    vec3 d2(std::cos(yaw2), 0, std::sin(yaw2));
    vec3 c(px, g + rad * 0.75f, pz);
    std::vector<std::vector<vec3>> rings(2, std::vector<vec3>(8));
    vec3 up(0, 1, 0), side = cross(d2, up);
    for (int l = 0; l < 2; l++)
      for (int k = 0; k < 8; k++) {
        float a = k * (TWO_PI_F / 8.0f);
        rings[l][k] = c + d2 * ((l ? 0.5f : -0.5f) * len) + up * (std::cos(a) * rad) + side * (std::sin(a) * rad);
      }
    b.loft(rings, C_STONE_CUT * 0.97f, C_STONE_CUT, C_MOSS, 0.05f, true, true);
    b.collider(px, pz, rad);
    t += len + b.r.range(0.05f, 0.45f);
  }
}

void buildRuins(Builder& b) {
  Rng& r = b.r;
  float L = r.range(9.0f, 12.0f), hl = L * 0.5f, th = 0.8f;
  int ncol = (int)(L / 1.4f);
  float cw = L / ncol;
  int doorWall = 0;
  for (int w = 0; w < 4; w++) {
    // wall frame: A along the wall, N outward
    vec3 A, N;
    switch (w) {
      case 0: A = vec3(1, 0, 0); N = vec3(0, 0, 1); break;
      case 1: A = vec3(0, 0, -1); N = vec3(1, 0, 0); break;
      case 2: A = vec3(-1, 0, 0); N = vec3(0, 0, -1); break;
      default: A = vec3(0, 0, 1); N = vec3(-1, 0, 0); break;
    }
    float hcur = r.range(0.6f, 2.4f);
    bool collapsed = r.uniform() < 0.35f;  // one stretch of this wall fell down
    int cs = r.irange(1, ncol - 2);
    for (int k = 0; k < ncol; k++) {
      float t = -hl + (k + 0.5f) * cw;
      hcur = clampf(hcur + r.range(-0.8f, 0.8f), -0.3f, 3.0f);
      float hh = hcur;
      if (w == doorWall && (k == ncol / 2 || k == (ncol - 1) / 2)) hh = -1.0f;
      if (collapsed && (k == cs || k == cs + 1)) hh = r.range(-0.4f, 0.35f);
      if (k == 0 || k == ncol - 1) hh = (hh < 1.2f ? 1.2f : hh) + r.range(0.1f, 0.7f);
      vec3 p = A * t + N * hl;
      if (hh < 0.2f) {
        if (hh > -0.5f && hh > -0.9f) {  // rubble: a single low block
          float g = b.ground(p.x, p.z);
          b.box(vec3(p.x, g - 0.05f, p.z) + A * r.range(-0.3f, 0.3f), A, vec3(0, 1, 0), N,
                vec3(cw * 0.45f, 0.28f, th * 0.5f), 0.12f, jit(r, C_STONE_CUT, 0.05f), C_MOSS);
        }
        continue;
      }
      float g = b.gmin(p.x, p.z, 0.8f);
      float y = g - 0.35f;
      float top = b.ground(p.x, p.z) + hh;
      int course = 0;
      while (y < top - 0.18f) {
        float bh = r.range(0.5f, 0.68f);
        if (y + bh > top) bh = top - y < 0.3f ? 0.3f : top - y;
        float shift = (course & 1) ? 0.18f : -0.18f;
        float ext = cw * 0.5f - 0.03f + r.range(-0.06f, 0.04f);
        bool topBlock = y + bh >= top - 0.18f;
        float yaw = r.range(-0.04f, 0.04f) + (topBlock ? r.range(-0.12f, 0.12f) : 0.0f);
        vec3 A2 = normalize(A + N * yaw), N2 = normalize(N - A * yaw);
        vec3 c = p + A * (shift * (k == 0 || k == ncol - 1 ? 0.0f : 1.0f)) + N * r.range(-0.05f, 0.05f) +
                 (topBlock ? N * r.range(-0.12f, 0.12f) : vec3(0)) + vec3(0, y + bh * 0.5f, 0);
        vec3 col = jit(r, C_STONE_CUT, 0.06f) * (0.9f + 0.1f * clampf((y - g) / 2.5f, 0, 1));
        b.box(c, A2, vec3(0, 1, 0), N2, vec3(ext, bh * 0.5f, th * 0.5f), 0.08f, col, C_MOSS);
        y += bh;
        course++;
      }
      b.collider(p.x, p.z, 0.75f);
    }
  }
  // fallen blocks inside / just outside the walls
  for (int i = 0; i < 4; i++) {
    float x = r.range(-hl + 1.2f, hl - 1.2f), z = r.range(-hl + 1.2f, hl - 1.2f);
    float yaw = r.range(0, TWO_PI_F);
    vec3 A(std::cos(yaw), 0, std::sin(yaw));
    float tilt = r.range(-0.3f, 0.3f);
    vec3 up = normalize(vec3(0, 1, 0) + A * tilt);
    vec3 ax, az;
    basisFromUp(up, A, ax, az);
    float g = b.ground(x, z);
    b.box(vec3(x, g + 0.1f, z), ax, up, az, vec3(r.range(0.45f, 0.75f), r.range(0.25f, 0.35f), r.range(0.3f, 0.42f)), 0.1f,
          jit(r, C_STONE_CUT, 0.06f), C_MOSS);
  }
  // colonnade in front of the door
  int ncolumns = r.irange(4, 5);
  float zc = hl + r.range(3.5f, 4.5f);
  for (int i = 0; i < ncolumns; i++) {
    float x = -hl + 0.6f + (L - 1.2f) * i / (ncolumns - 1) + r.range(-0.2f, 0.2f);
    float u = r.uniform();
    if (u < 0.5f) column(b, x, zc, r.range(1.4f, 4.6f), 0.42f, false);
    else if (u < 0.65f) column(b, x, zc, 4.6f, 0.42f, true);
    else if (u < 0.85f) fallenColumn(b, x, zc, r.range(0.2f, 1.2f) + (i & 1) * 1.6f, 0.4f, r.irange(2, 4));
    else {  // only the plinth remains
      float g = b.gmin(x, zc, 0.6f);
      b.box(vec3(x, g + 0.05f, zc), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(0.64f, 0.3f, 0.64f), 0.08f,
            C_STONE_CUT * 0.92f, C_MOSS);
    }
  }
  // a column + lintel fragment at the back
  {
    float x = r.range(-hl, hl), z = -hl - r.range(3.0f, 5.0f);
    fallenColumn(b, x, z, r.range(0, TWO_PI_F), 0.4f, 3);
  }
  // scattered blocks around
  for (int i = 0; i < 12; i++) {
    float a = r.range(0, TWO_PI_F), d = r.range(hl + 1.5f, hl + 10.0f);
    float x = std::cos(a) * d, z = std::sin(a) * d;
    if (z > hl + 2.5f && z < hl + 5.5f && std::fabs(x) < hl + 1) continue;  // keep the colonnade clear
    float yaw = r.range(0, TWO_PI_F);
    vec3 A(std::cos(yaw), 0, std::sin(yaw));
    vec3 up = normalize(vec3(r.range(-0.3f, 0.3f), 1, r.range(-0.3f, 0.3f)));
    vec3 ax, az;
    basisFromUp(up, A, ax, az);
    vec3 h(r.range(0.3f, 0.7f), r.range(0.2f, 0.36f), r.range(0.25f, 0.45f));
    float g = b.gmin(x, z, 0.5f);
    b.box(vec3(x, g + h.y * 0.45f, z), ax, up, az, h, 0.12f, jit(r, C_STONE_CUT, 0.07f) * 0.95f, C_MOSS);
    if (h.x > 0.55f) b.collider(x, z, h.x * 0.8f);
  }
  // vegetation reclaiming the place
  for (int i = 0; i < 7; i++) {
    float x = r.range(-hl + 1.0f, hl - 1.0f), z = r.range(-hl + 1.0f, hl - 1.0f);
    b.fern(x, z, r.range(0.9f, 1.4f));
  }
  for (int i = 0; i < 4; i++) {
    float a = r.range(0, TWO_PI_F), d = hl + r.range(0.6f, 1.2f);
    b.fern(std::cos(a) * d, std::sin(a) * d, r.range(0.8f, 1.2f));
  }
  // a small bush in a corner
  {
    float cx = (r.uniform() < 0.5f ? -1.f : 1.f) * (hl - 1.5f), cz = -(hl - 1.5f);
    float g = b.ground(cx, cz);
    for (int i = 0; i < 3; i++) {
      float rs = r.range(0.7f, 1.0f);
      vec3 c(cx + r.range(-0.6f, 0.6f), g + rs * 0.6f, cz + r.range(-0.6f, 0.6f));
      b.blob(c, vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(rs, rs * 0.8f, rs), 1, vec3(0.24f, 0.35f, 0.15f), 0.15f,
             0.3f, true, vec3(-1), 0.3f, 2.0f);
    }
  }
  // small animals
  float warm = b.bw[BI_JUNGLE] + b.bw[BI_SAVANNA] + b.bw[BI_DESERT];
  if (warm > 0.4f) b.spawn(CR_LIZARD, 0.0f, 0.0f, 2);
  else b.spawn(CR_HOPPER, 0.0f, hl + 6.0f, 2);
}

// ================================================================= STONE CIRCLE
void menhir(Builder& b, vec3 base, vec3 up, vec3 side, float w, float t, float h, vec3 col) {
  vec3 fwd = normalize(cross(side, up));
  const float lv[5] = {-0.7f, 0.0f, 0.45f, 0.82f, 1.0f};
  const float sc[5] = {1.05f, 1.0f, 0.96f, 0.78f, 0.45f};
  std::vector<std::vector<vec3>> rings(5, std::vector<vec3>(6));
  float ph = b.r.range(0, 1.0f);
  for (int l = 0; l < 5; l++) {
    float y = l == 0 ? lv[0] : lv[l] * h;
    for (int k = 0; k < 6; k++) {
      float a = (k + ph * 0.3f) * (TWO_PI_F / 6.0f);
      float jw = b.r.range(0.88f, 1.1f);
      rings[l][k] = base + up * y + side * (std::cos(a) * w * 0.5f * sc[l] * jw) + fwd * (std::sin(a) * t * 0.5f * sc[l] * jw);
      if (l == 4) rings[l][k] += up * b.r.range(-0.12f, 0.1f) * h;
    }
  }
  // lichen-spotted stone: per-face color comes from the loft jitter, add lichen tint randomly
  vec3 c0 = col * 0.85f, c1 = b.r.uniform() < 0.4f ? lerp(col, C_LICHEN, 0.35f) : col;
  b.loft(rings, c0, c1, C_MOSS, 0.09f, true, false, 0.12f * h, 0, 0, 0.6f);
}

void buildStoneCircle(Builder& b) {
  Rng& r = b.r;
  float R0 = r.range(7.0f, 9.0f);
  int N = r.irange(7, 11);
  int fallen0 = r.irange(0, N - 1), fallen1 = (fallen0 + r.irange(2, N - 2)) % N;
  bool twoFallen = r.uniform() < 0.6f;
  int missing = r.uniform() < 0.5f ? (fallen0 + N / 2) % N : -1;
  for (int i = 0; i < N; i++) {
    if (i == missing) continue;
    float a = (float)i / N * TWO_PI_F + r.range(-0.12f, 0.12f);
    float rr = R0 + r.range(-0.3f, 0.3f);
    float x = std::cos(a) * rr, z = std::sin(a) * rr;
    vec3 radial(std::cos(a), 0, std::sin(a));
    vec3 tang(-radial.z, 0, radial.x);
    float w = r.range(0.9f, 1.4f), t = r.range(0.5f, 0.75f), h = r.range(2.3f, 4.2f);
    vec3 col = jit(r, C_STONE, 0.06f);
    bool fallen = i == fallen0 || (twoFallen && i == fallen1);
    if (!fallen) {
      float g = b.gmin(x, z, w * 0.5f);
      float lean = r.range(-0.1f, 0.1f), lean2 = r.range(-0.06f, 0.06f);
      vec3 up = normalize(vec3(0, 1, 0) + radial * lean + tang * lean2);
      menhir(b, vec3(x, g + 0.05f, z), up, tang, w, t, h, col);
      b.collider(x, z, w * 0.5f + 0.1f);
    } else {
      // fallen outward (or inward) lying on its broad face
      float dirSign = r.uniform() < 0.7f ? 1.0f : -1.0f;
      vec3 up = normalize(radial * dirSign + tang * r.range(-0.3f, 0.3f));
      vec3 side = normalize(cross(up, vec3(0, 1, 0)));
      float gx = x + up.x * h * 0.5f, gz = z + up.z * h * 0.5f;
      float g = b.gmin(gx, gz, h * 0.4f);
      vec3 base = vec3(x, g + t * 0.3f, z) - up * 0.4f;
      menhir(b, base, up, side, w, t, h, col * 0.95f);
      b.collider(x + up.x * h * 0.25f, z + up.z * h * 0.25f, w * 0.5f);
      b.collider(x + up.x * h * 0.7f, z + up.z * h * 0.7f, w * 0.45f);
    }
  }
  // altar: flat slab on two low supports (dolmen-like table)
  {
    float yaw = r.range(0, TWO_PI_F);
    vec3 A(std::cos(yaw), 0, std::sin(yaw)), Z(-A.z, 0, A.x);
    float g = b.gmin(0, 0, 1.3f);
    for (int s = -1; s <= 1; s += 2) {
      vec3 p = A * (0.75f * s);
      b.box(vec3(p.x, g + 0.25f, p.z), A, vec3(0, 1, 0), Z, vec3(0.28f, 0.45f, 0.6f), 0.15f, jit(r, C_STONE, 0.05f) * 0.9f,
            C_MOSS);
    }
    vec3 up = normalize(vec3(0, 1, 0) + A * r.range(-0.04f, 0.04f));
    vec3 ax, az;
    basisFromUp(up, A, ax, az);
    b.box(vec3(0, g + 0.88f, 0), ax, up, az, vec3(1.35f, 0.2f, 0.85f), 0.12f, jit(r, C_STONE, 0.05f), C_MOSS);
    b.collider(A.x * 0.7f, A.z * 0.7f, 0.8f);
    b.collider(-A.x * 0.7f, -A.z * 0.7f, 0.8f);
  }
  // a few small stones and flowers of the meadow
  for (int i = 0; i < 9; i++) {
    float a = r.range(0, TWO_PI_F), d = r.range(2.5f, R0 + 5.0f);
    float x = std::cos(a) * d, z = std::sin(a) * d;
    float s = r.range(0.15f, 0.4f);
    b.rock(vec3(x, b.ground(x, z) + s * 0.2f, z), vec3(s, s * 0.6f, s * 0.8f), 0, C_STONE);
  }
  for (int i = 0; i < 6; i++) {
    float a = r.range(0, TWO_PI_F), d = R0 + r.range(-0.8f, 0.8f);
    vec3 p = b.onGround(std::cos(a) * d, std::sin(a) * d);
    b.blades(p, 8, 0.35f, 0.7f, 0.35f, 0.035f, vec3(0.40f, 0.46f, 0.26f), vec3(0.70f, 0.72f, 0.48f), 0.6f);
  }
  if (b.bw[BI_SAVANNA] + b.bw[BI_PLAINS] > 0.5f) b.spawn(CR_HOPPER, R0 + 4.0f, 0.0f, 2);
}

// ================================================================= CARCASS
vec3 bezier3(vec3 a, vec3 b, vec3 c, vec3 d, float t) {
  float u = 1 - t;
  return a * (u * u * u) + b * (3 * u * u * t) + c * (3 * u * t * t) + d * (t * t * t);
}

vec3 boneCol(Builder& b, float hAboveGround) {
  vec3 c = lerp(C_BONE_OLD, C_BONE, clampf(hAboveGround / 1.5f + 0.25f, 0, 1));
  return jit(b.r, c, 0.05f);
}

void vertebra(Builder& b, vec3 c, vec3 dir, float size, float g, bool spine) {
  vec3 up(0, 1, 0);
  vec3 ax = normalize(dir), az = normalize(cross(ax, up));
  vec3 ay = cross(az, ax);
  vec3 col = boneCol(b, c.y - g);
  b.box(c, ax, ay, az, vec3(size * 0.9f, size, size * 1.05f), 0.15f, col, vec3(-1), 0.04f);
  if (spine) {  // neural spine (thin blade pointing up and slightly back)
    vec3 up2 = normalize(ay - ax * 0.35f);
    vec3 a2, z2;
    basisFromUp(up2, ax, a2, z2);
    float hh = size * b.r.range(1.6f, 2.4f);
    b.box(c + up2 * (size + hh), a2, up2, z2, vec3(size * 0.5f, hh, size * 0.18f), 0.1f, col * 1.02f, vec3(-1), 0.04f);
  } else {  // small dorsal bump
    b.box(c + ay * (size * 1.2f), ax, ay, az, vec3(size * 0.45f, size * 0.45f, size * 0.3f), 0.1f, col, vec3(-1), 0.04f);
  }
}

void looseBone(Builder& b, float x, float z, float len, float rad) {
  float yaw = b.r.range(0, TWO_PI_F);
  vec3 d(std::cos(yaw), 0, std::sin(yaw));
  vec3 p0 = b.onGround(x - d.x * len * 0.5f, z - d.z * len * 0.5f, rad * 0.5f);
  vec3 p1 = b.onGround(x + d.x * len * 0.5f, z + d.z * len * 0.5f, rad * 0.5f);
  vec3 col = jit(b.r, lerp(C_BONE_OLD, C_BONE, 0.6f), 0.05f);
  b.tube({p0, (p0 + p1) * 0.5f, p1}, {rad, rad * 0.75f, rad}, 5, col, col * 0.95f);
  int sub = len > 1.2f ? 1 : 0;
  b.blob(p0, vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(rad * 1.7f), sub, col, 0.04f, 0.15f, false);
  b.blob(p1, vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(rad * 1.5f), sub, col, 0.04f, 0.15f, false);
}

void buildCarcass(Builder& b) {
  Rng& r = b.r;
  const float x0 = -6.0f, x1 = 5.0f;
  auto spineH = [&](float x) {  // height of the spine above ground
    float t = clampf((x - x0) / (x1 - x0), 0, 1);
    return 1.35f + 1.0f * std::sin(PI * t) - 0.25f * t;
  };
  // ---- spine (back)
  for (float x = x0; x <= x1 + 0.01f; x += 0.5f) {
    float g = b.ground(x, 0);
    float yy = g + spineH(x);
    vertebra(b, vec3(x, yy, r.range(-0.04f, 0.04f)), vec3(1, (spineH(x + 0.2f) - spineH(x - 0.2f)) / 0.4f, 0),
             0.22f, g, true);
  }
  // ---- ribs
  for (float x = -4.2f; x <= 4.0f; x += 0.75f) {
    float g = b.ground(x, 0);
    float top = g + spineH(x) - 0.12f;
    float Rw = 2.1f * (1.0f - (x / 6.5f) * (x / 6.5f)) + 0.7f;
    for (int side = -1; side <= 1; side += 2) {
      float u = r.uniform();
      if (u < 0.1f) continue;                         // missing rib
      float phiMax = u < 0.25f ? r.range(0.3f, 0.5f) * PI : 0.66f * PI;  // broken short rib
      float Rh = (spineH(x) + 0.45f) / 1.5f;
      std::vector<vec3> path;
      std::vector<float> rad;
      for (int k = 0; k <= 6; k++) {
        float phi = 0.08f + (phiMax - 0.08f) * k / 6.0f;
        float zz = side * (0.18f + Rw * std::sin(phi));
        float yy = top - Rh * (1.0f - std::cos(phi));
        float xx = x - 0.35f * (1.0f - std::cos(phi)) + r.range(-0.03f, 0.03f);
        path.push_back(vec3(xx, yy, zz));
        rad.push_back(lerpf(0.13f, 0.075f, k / 6.0f));
      }
      vec3 c0 = boneCol(b, 1.5f), c1 = lerp(C_BONE_OLD, C_BONE, 0.45f);
      b.tube(path, rad, 4, c0, c1, 0, 0, phiMax < 0.6f * PI, false);
      if (phiMax > 0.6f * PI) {
        // collider where the rib enters the ground
        float zg = side * (0.18f + Rw * 0.98f);
        b.collider(x - 0.3f, zg, 0.3f);
      }
    }
  }
  // ---- pelvis and shoulder blades
  {
    float g = b.ground(x0, 0);
    vec3 c(x0 - 0.2f, g + spineH(x0) - 0.35f, 0);
    b.blob(c, vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(0.8f, 0.55f, 1.15f), 1, boneCol(b, 1.2f), 0.05f, 0.18f, false,
           vec3(-1), 0, 1, 0.25f);
    for (int s = -1; s <= 1; s += 2) {
      vec3 up = normalize(vec3(-0.2f, 1, 0.7f * s));
      vec3 ax, az;
      basisFromUp(up, vec3(1, 0, 0), ax, az);
      b.blob(c + vec3(0.2f, -0.6f, 0.95f * s), ax, up, az, vec3(0.45f, 0.75f, 0.12f), 1, boneCol(b, 0.6f), 0.05f, 0.12f, false);
    }
    b.collider(x0 - 0.2f, 0, 1.2f);
    float gs = b.ground(x1 - 0.6f, 0);
    for (int s = -1; s <= 1; s += 2) {
      vec3 up = normalize(vec3(0.35f, 1, 0.45f * s));
      vec3 ax, az;
      basisFromUp(up, vec3(1, 0, 0), ax, az);
      vec3 cs(x1 - 0.6f, gs + spineH(x1) - 0.9f, 1.55f * s);
      b.blob(cs, ax, up, az, vec3(0.75f, 0.95f, 0.12f), 1, boneCol(b, 1.0f), 0.05f, 0.1f, false);
    }
  }
  // ---- neck: lies on the ground, curving to one side
  float neckSide = r.uniform() < 0.5f ? -1.0f : 1.0f;
  {
    vec3 P0(x1 + 0.3f, spineH(x1), 0), P1(x1 + 4.0f, 1.6f, 0.6f * neckSide), P2(x1 + 7.0f, 0.3f, 2.8f * neckSide),
        P3(x1 + 9.5f, 0.25f, 5.5f * neckSide);
    const int NV = 15;
    vec3 last, lastDir;
    for (int i = 0; i < NV; i++) {
      float t = (i + 0.5f) / NV;
      vec3 p = bezier3(P0, P1, P2, P3, t);
      vec3 pn = bezier3(P0, P1, P2, P3, t + 0.02f);
      float size = lerpf(0.21f, 0.12f, t);
      float g = b.ground(p.x, p.z);
      float yy = g + (p.y > size * 0.55f ? p.y : size * 0.55f);
      vec3 dir = pn - p;
      dir.y = 0;
      vertebra(b, vec3(p.x, yy, p.z), dir, size, g, false);
      last = vec3(p.x, yy, p.z);
      lastDir = normalize(dir);
    }
    // skull
    vec3 ax = lastDir, az = normalize(cross(ax, vec3(0, 1, 0)));
    vec3 ay = cross(az, ax);
    vec3 sc = last + ax * 0.75f;
    float g = b.ground(sc.x, sc.z);
    sc.y = g + 0.35f;
    vec3 col = boneCol(b, 0.8f);
    b.blob(sc, ax, ay, az, vec3(0.62f, 0.32f, 0.34f), 1, col, 0.04f, 0.12f, false, vec3(-1), 0, 1, 0.2f);
    b.box(sc + ax * 0.55f - ay * 0.05f, ax, ay, az, vec3(0.38f, 0.14f, 0.2f), 0.12f, col, vec3(-1), 0.04f);  // snout
    b.box(sc + ax * 0.25f - ay * 0.3f + az * 0.05f, ax, ay, az, vec3(0.55f, 0.06f, 0.22f), 0.12f, col * 0.95f, vec3(-1),
          0.04f);  // jaw
    for (int s = -1; s <= 1; s += 2)  // dark eye sockets
      b.blob(sc - ax * 0.1f + ay * 0.1f + az * (0.27f * s), ax, ay, az, vec3(0.11f, 0.09f, 0.06f), 0, vec3(0.1f, 0.09f, 0.08f),
             0.02f, 0.05f, false);
    b.collider(sc.x, sc.z, 0.75f);
  }
  // ---- tail: decreasing vertebrae snaking along the ground
  {
    float ts = -neckSide;
    vec3 P0(x0 - 0.5f, spineH(x0) - 0.2f, 0), P1(x0 - 4.5f, 0.7f, 0.3f * ts), P2(x0 - 8.0f, 0.2f, 3.0f * ts),
        P3(x0 - 12.0f, 0.12f, 4.0f * ts);
    const int NV = 20;
    for (int i = 0; i < NV; i++) {
      float t = (i + 0.5f) / NV;
      vec3 p = bezier3(P0, P1, P2, P3, t), pn = bezier3(P0, P1, P2, P3, t + 0.02f);
      float size = lerpf(0.2f, 0.06f, t);
      float g = b.ground(p.x, p.z);
      float yy = g + (p.y > size * 0.35f ? p.y : size * 0.35f);
      vec3 dir = pn - p;
      dir.y = 0;
      vertebra(b, vec3(p.x, yy, p.z), dir, size, g, false);
    }
  }
  // ---- limb bones and scattered fragments
  looseBone(b, x0 + 0.5f, 3.6f * -neckSide, 2.4f, 0.2f);
  b.collider(x0 + 0.5f, 3.6f * -neckSide, 1.0f);
  looseBone(b, x1 - 1.0f, -3.9f * neckSide, 2.0f, 0.17f);
  b.collider(x1 - 1.0f, -3.9f * neckSide, 0.9f);
  for (int i = 0; i < 6; i++) {
    float a = r.range(0, TWO_PI_F), d = r.range(5.0f, 11.0f);
    looseBone(b, std::cos(a) * d, std::sin(a) * d, r.range(0.4f, 1.1f), r.range(0.05f, 0.1f));
  }
  // a single displaced rib lying flat
  {
    float x = r.range(-3.0f, 3.0f), z = 4.6f * neckSide;
    std::vector<vec3> path;
    std::vector<float> rad;
    float yaw = r.range(0, TWO_PI_F);
    vec3 d(std::cos(yaw), 0, std::sin(yaw)), sd(-d.z, 0, d.x);
    for (int k = 0; k <= 5; k++) {
      float phi = k / 5.0f * 1.9f;
      vec3 p = vec3(x, 0, z) + d * (2.0f * std::sin(phi)) + sd * (1.4f * (1 - std::cos(phi)));
      p.y = b.ground(p.x, p.z) + 0.06f;
      path.push_back(p);
      rad.push_back(lerpf(0.11f, 0.06f, k / 5.0f));
    }
    vec3 col = lerp(C_BONE_OLD, C_BONE, 0.5f);
    b.tube(path, rad, 4, col, col * 0.92f, 0, 0, true, true);
  }
  float dry = b.bw[BI_DESERT] + b.bw[BI_SAVANNA];
  if (dry > 0.3f) b.spawn(CR_LIZARD, 2.0f, 3.5f * neckSide, 3);
  else if (b.bw[BI_TUNDRA] < 0.5f) b.spawn(CR_COMPY, -3.0f, -4.5f * neckSide, 2);
}

// ================================================================= CAMP
void logSeat(Builder& b, float x, float z, float yaw, float len, float rad) {
  vec3 d(std::cos(yaw), 0, std::sin(yaw));
  vec3 p0 = vec3(x, 0, z) - d * (len * 0.5f), p1 = vec3(x, 0, z) + d * (len * 0.5f), pm = vec3(x, 0, z);
  p0.y = b.ground(p0.x, p0.z) + rad * 0.8f;
  p1.y = b.ground(p1.x, p1.z) + rad * 0.8f;
  pm.y = b.ground(pm.x, pm.z) + rad * 0.85f;
  vec3 bark = jit(b.r, C_BARK, 0.08f);
  b.tube({p0, pm, p1}, {rad, rad * 1.02f, rad * 0.95f}, 6, bark, bark * 0.9f, 0, 0, true, true, C_WOOD);
}

void tipi(Builder& b, float cx, float cz) {
  Rng& r = b.r;
  const int NP = 7;
  float Rt = r.range(1.8f, 2.2f), H = r.range(3.6f, 4.2f);
  float g = b.ground(cx, cz);
  vec3 apex(cx + r.range(-0.15f, 0.15f), g + H, cz + r.range(-0.15f, 0.15f));
  vec3 feet[NP];
  float a0 = r.range(0, TWO_PI_F);
  for (int i = 0; i < NP; i++) {
    float a = a0 + (float)i / NP * TWO_PI_F + r.range(-0.12f, 0.12f);
    float rr = Rt * r.range(0.95f, 1.05f);
    feet[i] = b.onGround(cx + std::cos(a) * rr, cz + std::sin(a) * rr, -0.15f);
  }
  for (int i = 0; i < NP; i++) {
    vec3 end = feet[i] + (apex - feet[i]) * r.range(1.15f, 1.28f);
    b.tube({feet[i], end}, {0.06f, 0.04f}, 4, jit(r, C_POLE, 0.08f), C_POLE * 0.85f, 0, 0, true);
  }
  // torn hide panels
  vec3 ctr(cx, g + H * 0.4f, cz);
  for (int i = 0; i < NP; i++) {
    if (i == 0) continue;  // doorway
    if (r.uniform() < 0.3f) continue;
    int j = (i + 1) % NP;
    float tTop = r.range(0.45f, 0.88f);
    vec3 col = jit(r, C_HIDE, 0.08f);
    const int ROWS = 3;
    vec3 prevA, prevB;
    for (int row = 0; row <= ROWS; row++) {
      float t = 0.08f + (tTop - 0.08f) * row / ROWS;
      float tearA = row == ROWS ? r.range(-0.12f, 0.02f) : 0.0f, tearB = row == ROWS ? r.range(-0.12f, 0.02f) : 0.0f;
      vec3 A = feet[i] + (apex - feet[i]) * (t + tearA), B = feet[j] + (apex - feet[j]) * (t + tearB);
      // slight outward bulge
      vec3 outA = normalize(vec3(A.x - ctr.x, 0, A.z - ctr.z)) * 0.05f, outB = normalize(vec3(B.x - ctr.x, 0, B.z - ctr.z)) * 0.05f;
      A += outA;
      B += outB;
      if (row > 0) {
        float f0 = 0.02f * (row - 1), f1 = 0.02f * row + (row == ROWS ? 0.06f : 0.0f);
        vec3 cc = col * (0.85f + 0.15f * row / ROWS);
        vec3 mid0 = (prevA + prevB) * 0.5f + normalize(vec3((prevA + prevB).x * 0.5f - ctr.x, 0, (prevA + prevB).z * 0.5f - ctr.z)) * 0.1f;
        vec3 mid1 = (A + B) * 0.5f + normalize(vec3((A + B).x * 0.5f - ctr.x, 0, (A + B).z * 0.5f - ctr.z)) * 0.1f;
        if (row == ROWS) mid1.y -= r.range(0.0f, 0.25f);  // ragged edge
        b.quad2(prevA, mid0, mid1, A, cc, f0, f0, f1, f1);
        b.quad2(mid0, prevB, B, mid1, cc, f0, f0, f1, f1);
      }
      prevA = A;
      prevB = B;
    }
  }
  b.collider(cx, cz, Rt * 0.9f);
}

void leanTo(Builder& b, float cx, float cz) {
  Rng& r = b.r;
  float half = r.range(1.6f, 2.0f), H = r.range(2.0f, 2.4f), W = 1.4f;
  float g = b.ground(cx, cz);
  for (int e = -1; e <= 1; e += 2) {
    float x = cx + e * half;
    vec3 top(x, g + H, cz);
    for (int s = -1; s <= 1; s += 2) {
      vec3 foot = b.onGround(x + r.range(-0.1f, 0.1f), cz + s * W, -0.15f);
      vec3 end = foot + (top - foot) * 1.22f;
      b.tube({foot, end}, {0.07f, 0.05f}, 4, jit(r, C_POLE, 0.08f), C_POLE * 0.85f, 0, 0, true);
    }
  }
  vec3 r0(cx - half - 0.5f, g + H + 0.02f, cz), r1(cx + half + 0.4f, g + H - 0.08f, cz);
  b.tube({r0, r1}, {0.08f, 0.07f}, 5, jit(r, C_POLE, 0.06f), C_POLE * 0.9f, 0, 0, true, true, C_WOOD);
  // hide sheet over the back slope (z < 0), with holes
  vec3 col = jit(r, C_HIDE, 0.06f) * 0.92f;
  const int NX = 4, NY = 3;
  vec3 grid[NX + 1][NY + 1];
  for (int i = 0; i <= NX; i++)
    for (int j = 0; j <= NY; j++) {
      float x = cx - half + 2 * half * i / NX;
      float t = (float)j / NY;
      float z = cz - W * t;
      float ytop = g + H + 0.06f, ybot = b.ground(x, cz - W) + 0.1f;
      float y = lerpf(ytop, ybot, t) - 0.18f * std::sin(PI * t) + r.range(-0.03f, 0.03f);
      grid[i][j] = vec3(x, y, z - (j == NY ? r.range(0.0f, 0.25f) : 0.0f));
      if (j == NY) grid[i][j].y = b.ground(grid[i][j].x, grid[i][j].z) + 0.05f;
    }
  for (int i = 0; i < NX; i++)
    for (int j = 0; j < NY; j++) {
      if (r.uniform() < 0.22f) continue;
      float f0 = 0.0f;
      b.quad2(grid[i][j], grid[i + 1][j], grid[i + 1][j + 1], grid[i][j + 1], col * (0.9f + 0.1f * r.uniform()), f0, f0, f0, f0);
    }
  b.collider(cx - half * 0.5f, cz - W * 0.4f, 1.1f);
  b.collider(cx + half * 0.5f, cz - W * 0.4f, 1.1f);
}

void collapsedTipi(Builder& b, float cx, float cz);  // defined with the other human-site props

void buildCamp(Builder& b) {
  Rng& r = b.r;
  // fire pit
  float g0 = b.ground(0, 0);
  {
    const int NS = 10;
    for (int i = 0; i < NS; i++) {
      float a = (float)i / NS * TWO_PI_F + r.range(-0.1f, 0.1f);
      float x = std::cos(a) * 0.95f, z = std::sin(a) * 0.95f;
      float s = r.range(0.2f, 0.28f);
      b.rock(vec3(x, b.ground(x, z) + s * 0.15f, z), vec3(s, s * 0.7f, s * 0.85f), 0, vec3(0.42f, 0.40f, 0.37f), vec3(-1));
    }
    // ash bed
    const int NA = 10;
    vec3 c(0, g0 + 0.1f, 0);
    vec3 ash(0.17f, 0.16f, 0.15f);
    std::vector<vec3> ring(NA);
    for (int i = 0; i < NA; i++) {
      float a = (float)i / NA * TWO_PI_F;
      float rr = r.range(0.62f, 0.78f);
      ring[i] = b.onGround(std::cos(a) * rr, std::sin(a) * rr, 0.03f);
    }
    for (int i = 0; i < NA; i++) b.tri(ring[i], ring[(i + 1) % NA], c, c - vec3(0, 1, 0), jit(r, ash, 0.15f), 0, 0, 0);
    // charred sticks
    for (int i = 0; i < 3; i++) {
      float a = r.range(0, TWO_PI_F);
      vec3 d(std::cos(a), 0, std::sin(a));
      vec3 p0 = vec3(0, g0 + 0.1f, 0) - d * 0.45f, p1 = vec3(0, g0 + r.range(0.12f, 0.3f), 0) + d * 0.4f;
      b.tube({p0, p1}, {0.045f, 0.035f}, 4, vec3(0.09f, 0.08f, 0.07f), vec3(0.14f, 0.12f, 0.1f), 0, 0, true, true);
    }
  }
  // log seats around the fire
  int nl = r.irange(2, 3);
  float la = r.range(0, TWO_PI_F);
  for (int i = 0; i < nl; i++) {
    float a = la + i * (TWO_PI_F / 3.0f) + r.range(-0.2f, 0.2f);
    float d = r.range(2.0f, 2.4f);
    float x = std::cos(a) * d, z = std::sin(a) * d;
    if (z < -2.0f && std::fabs(x) < 5.5f) z = -1.8f;  // keep clear of the tents
    logSeat(b, x, z, a + PI * 0.5f + r.range(-0.2f, 0.2f), r.range(1.6f, 2.2f), r.range(0.18f, 0.24f));
    b.collider(x, z, 0.45f);
  }
  // shelters: the layout varies per site (some tents have fallen in)
  switch ((b.s.seed >> 20) % 5u) {
    case 0: tipi(b, -4.4f, -3.6f); leanTo(b, 4.2f, -3.8f); break;
    case 1: tipi(b, -4.4f, -3.6f); tipi(b, 4.0f, -4.2f); break;
    case 2: collapsedTipi(b, -4.4f, -3.6f); leanTo(b, 4.2f, -3.8f); break;
    case 3: tipi(b, -4.6f, -3.4f); collapsedTipi(b, 4.4f, -3.6f); leanTo(b, 0.2f, -6.4f); break;
    default: leanTo(b, -4.2f, -3.8f); collapsedTipi(b, 4.2f, -3.8f); break;
  }
  // drying rack
  if (((b.s.seed >> 24) & 3u) != 0u) {
    float x0 = r.range(-1.0f, 1.5f), z0 = 4.2f;
    float gx0 = b.ground(x0 - 1.1f, z0), gx1 = b.ground(x0 + 1.1f, z0);
    float yb = (gx0 > gx1 ? gx0 : gx1) + 1.75f;
    for (int s = -1; s <= 1; s += 2) {
      float x = x0 + s * 1.1f;
      vec3 foot(x, b.ground(x, z0) - 0.2f, z0), top(x, yb, z0);
      b.tube({foot, top}, {0.07f, 0.06f}, 4, jit(r, C_POLE, 0.06f), C_POLE, 0, 0, false);
      for (int f = -1; f <= 1; f += 2)
        b.tube({top - vec3(0, 0.05f, 0), top + vec3(0.12f * f, 0.3f, 0.05f * f)}, {0.05f, 0.03f}, 4, C_POLE, C_POLE * 0.9f, 0, 0,
               true);
    }
    b.tube({vec3(x0 - 1.35f, yb + 0.06f, z0), vec3(x0 + 1.35f, yb + 0.06f, z0)}, {0.05f, 0.045f}, 4, C_POLE * 0.95f, C_POLE,
           0, 0, true, true, C_WOOD);
    int ns = r.irange(3, 5);
    for (int i = 0; i < ns; i++) {
      float x = x0 - 0.9f + 1.8f * (i + 0.5f) / ns + r.range(-0.08f, 0.08f);
      float len = r.range(0.45f, 0.85f), w = r.range(0.07f, 0.1f);
      vec3 col = jit(r, vec3(0.40f, 0.27f, 0.20f), 0.1f);
      vec3 a0(x - w, yb + 0.05f, z0), a1(x + w, yb + 0.05f, z0);
      vec3 m0(x - w * 0.9f, yb - len * 0.5f, z0 + 0.02f), m1(x + w * 0.9f, yb - len * 0.5f, z0 + 0.02f);
      vec3 e0(x - w * 0.6f, yb - len, z0 + 0.04f), e1(x + w * 0.7f, yb - len - 0.05f, z0 + 0.04f);
      b.quad2(a0, a1, m1, m0, col, 0, 0, 0.12f, 0.12f);
      b.quad2(m0, m1, e1, e0, col * 0.9f, 0.12f, 0.12f, 0.25f, 0.25f);
    }
  }
  // firewood pile next to the tipi
  if (((b.s.seed >> 26) & 3u) != 0u) {
    float x = -1.6f, z = -4.6f;
    for (int i = 0; i < 4; i++) {
      float yaw = 0.3f + r.range(-0.2f, 0.2f);
      vec3 d(std::cos(yaw), 0, std::sin(yaw));
      float off = (i % 3 - 1) * 0.2f;
      vec3 c(x + d.z * off, b.ground(x, z) + 0.08f + (i == 3 ? 0.16f : 0.0f), z - d.x * off);
      b.tube({c - d * 0.55f, c + d * 0.55f}, {0.08f, 0.07f}, 5, jit(r, C_BARK, 0.08f), C_BARK, 0, 0, true, true, C_WOOD);
    }
  }
  // scattered bones and tools
  for (int i = 0; i < 5; i++) {
    float a = r.range(0, TWO_PI_F), d = r.range(1.6f, 6.5f);
    looseBone(b, std::cos(a) * d, std::sin(a) * d, r.range(0.3f, 0.6f), r.range(0.035f, 0.06f));
  }
  {
    // stone axe lying near a log
    float a = r.range(0, TWO_PI_F);
    float x = std::cos(a) * 1.5f, z = std::sin(a) * 1.5f;
    vec3 d(std::cos(a + 1.2f), 0, std::sin(a + 1.2f));
    vec3 p0 = b.onGround(x, z, 0.03f), p1 = p0 + d * 0.6f;
    p1.y = b.ground(p1.x, p1.z) + 0.04f;
    b.tube({p0, p1}, {0.025f, 0.025f}, 4, C_POLE, C_POLE, 0, 0, true, true);
    b.blob(p1 + vec3(0, 0.03f, 0), d, vec3(0, 1, 0), vec3(-d.z, 0, d.x), vec3(0.08f, 0.05f, 0.12f), 0, vec3(0.30f, 0.29f, 0.30f),
           0.05f, 0.1f, false);
  }
  // a few sparse tufts trampled zone edge
  for (int i = 0; i < 5; i++) {
    float a = r.range(0, TWO_PI_F), d = r.range(5.0f, 8.0f);
    b.blades(b.onGround(std::cos(a) * d, std::sin(a) * d), 7, 0.3f, 0.6f, 0.3f, 0.03f, vec3(0.38f, 0.44f, 0.25f),
             vec3(0.66f, 0.68f, 0.46f), 0.6f);
  }
  b.spawn(CR_HOPPER, 5.0f, 4.0f, 2);
}

// ================================================================= GIANT TREE
void buildGiantTree(Builder& b) {
  Rng& r = b.r;
  float H = r.range(40.0f, 52.0f);
  float crownY = H * 0.62f;
  vec3 bark(0.35f, 0.29f, 0.21f), barkMoss(0.27f, 0.32f, 0.17f);
  float g = b.ground(0, 0);
  // trunk
  std::vector<vec3> path;
  std::vector<float> rad;
  vec3 lean(r.range(-0.04f, 0.04f), 1.0f, r.range(-0.04f, 0.04f));
  const float ys[6] = {-1.5f, 0.0f, 2.0f, 5.0f, 10.0f, 16.0f};
  for (int k = 0; k < 9; k++) {
    float y = k < 6 ? ys[k] : lerpf(16.0f, H * 0.82f, (float)(k - 5) / 3.0f);
    vec3 p = vec3(lean.x * y + 0.3f * std::sin(y * 0.11f), g + y, lean.z * y + 0.3f * std::cos(y * 0.09f));
    path.push_back(p);
    float rr = y < 0.0f ? 4.4f : (y < 2.0f ? lerpf(4.2f, 3.4f, y / 2.0f) : lerpf(3.4f, 1.3f, clampf((y - 2.0f) / (H * 0.8f), 0, 1)));
    rad.push_back(rr);
  }
  b.tube(path, rad, 12, barkMoss, bark, 0, 0.0f, true);
  b.collider(0, 0, 3.7f);
  // buttress roots (fins)
  int NR = r.irange(6, 8);
  float ra0 = r.range(0, TWO_PI_F);
  for (int i = 0; i < NR; i++) {
    float a = ra0 + (float)i / NR * TWO_PI_F + r.range(-0.2f, 0.2f);
    vec3 d(std::cos(a), 0, std::sin(a)), sd(-d.z, 0, d.x);
    float Lr = r.range(5.0f, 8.0f), h0 = r.range(5.0f, 8.0f);
    const int K = 6;
    vec3 pts[K + 1][4];
    for (int k = 0; k <= K; k++) {
      float t = (float)k / K;
      float dist = 2.6f + t * Lr;
      float x = d.x * dist + sd.x * std::sin(t * 2.0f) * 0.6f, z = d.z * dist + sd.z * std::sin(t * 2.0f) * 0.6f;
      float gl = b.ground(x, z);
      float ytop = gl + h0 * (1.0f - t) * (1.0f - t) + 0.25f - 0.6f * t;
      float th = lerpf(0.75f, 0.18f, t);
      pts[k][0] = vec3(x, ytop, z) + sd * th * 0.6f;
      pts[k][1] = vec3(x, ytop, z) - sd * th * 0.6f;
      pts[k][2] = vec3(x, gl - 0.6f, z) + sd * th;
      pts[k][3] = vec3(x, gl - 0.6f, z) - sd * th;
    }
    for (int k = 0; k < K; k++) {
      vec3 inside = (pts[k][0] + pts[k][3] + pts[k + 1][0] + pts[k + 1][3]) * 0.25f;
      inside.y -= 0.2f;
      float tm = (k + 0.5f) / K;
      vec3 c = jit(r, lerp(barkMoss, bark, 0.3f + 0.3f * tm), 0.06f);
      b.tri(pts[k][0], pts[k + 1][0], pts[k + 1][2], inside, c, 0, 0, 0, C_MOSS, 0.7f);
      b.tri(pts[k][0], pts[k + 1][2], pts[k][2], inside, c, 0, 0, 0, C_MOSS, 0.7f);
      b.tri(pts[k][1], pts[k + 1][1], pts[k + 1][3], inside, c, 0, 0, 0, C_MOSS, 0.7f);
      b.tri(pts[k][1], pts[k + 1][3], pts[k][3], inside, c, 0, 0, 0, C_MOSS, 0.7f);
      b.tri(pts[k][0], pts[k + 1][0], pts[k + 1][1], inside, c * 1.03f, 0, 0, 0, C_MOSS, 0.7f);
      b.tri(pts[k][0], pts[k + 1][1], pts[k][1], inside, c * 1.03f, 0, 0, 0, C_MOSS, 0.7f);
    }
    // tip cap
    b.tri(pts[K][0], pts[K][1], pts[K][3], pts[K - 1][0], bark, 0, 0, 0);
    b.tri(pts[K][0], pts[K][3], pts[K][2], pts[K - 1][0], bark, 0, 0, 0);
    b.collider(d.x * (2.6f + Lr * 0.45f), d.z * (2.6f + Lr * 0.45f), 0.7f);
  }
  // limbs + canopy
  vec3 leaf(0.22f, 0.35f, 0.14f), leaf2(0.29f, 0.40f, 0.17f);
  int NB = r.irange(6, 7);
  float ba0 = r.range(0, TWO_PI_F);
  vec3 vineCol(0.24f, 0.33f, 0.15f);
  for (int i = 0; i < NB; i++) {
    float a = ba0 + (float)i / NB * TWO_PI_F + r.range(-0.25f, 0.25f);
    vec3 d(std::cos(a), 0, std::sin(a));
    float y0 = crownY + r.range(-4.0f, 6.0f);
    float reach = r.range(10.0f, 15.0f), rise = r.range(4.0f, 9.0f);
    vec3 p0 = vec3(lean.x * y0, g + y0, lean.z * y0);
    vec3 p1 = p0 + d * (reach * 0.45f) + vec3(0, rise * 0.55f, 0);
    vec3 p2 = p0 + d * reach + vec3(0, rise, 0);
    b.tube({p0, p1, p2}, {1.0f, 0.6f, 0.3f}, 6, bark, bark * 1.05f, 0, 0.03f, true);
    // secondary twig
    vec3 sd(-d.z, 0, d.x);
    float ss = r.uniform() < 0.5f ? -1.0f : 1.0f;
    vec3 t2 = p1 + sd * (ss * r.range(4.0f, 6.0f)) + d * 2.0f + vec3(0, r.range(2.0f, 4.0f), 0);
    b.tube({p1, t2}, {0.45f, 0.2f}, 5, bark, bark, 0.02f, 0.05f, true);
    // clumps
    float cs = r.range(5.0f, 6.5f);
    b.blob(p2 + vec3(0, 1.0f, 0), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(cs, cs * 0.55f, cs), 1,
           r.uniform() < 0.5f ? leaf : leaf2, 0.12f, 0.25f, true, vec3(-1), 0.12f, 8.0f);
    float cs2 = r.range(3.5f, 4.8f);
    b.blob(t2 + vec3(0, 0.8f, 0), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(cs2, cs2 * 0.55f, cs2), 1, leaf2, 0.12f,
           0.25f, true, vec3(-1), 0.12f, 6.0f);
    // hanging vines
    int nv = r.irange(1, 2);
    for (int v = 0; v < nv; v++) {
      vec3 top = lerp(p1, p2, r.range(0.2f, 0.9f)) - vec3(0, 0.3f, 0);
      float len = r.range(6.0f, 14.0f);
      vec3 sdv(-d.z, 0, d.x);
      float w = 0.06f;
      vec3 prev0 = top - sdv * w, prev1 = top + sdv * w;
      const int NS = 4;
      for (int k = 1; k <= NS; k++) {
        float t = (float)k / NS;
        vec3 c = top + vec3(0, -len * t, 0) + d * (0.4f * std::sin(t * 3.0f));
        vec3 c0 = c - sdv * w, c1 = c + sdv * w;
        b.quad2(prev0, prev1, c1, c0, vineCol, 0.05f * (k - 1), 0.05f * (k - 1), 0.05f * k, 0.05f * k);
        prev0 = c0;
        prev1 = c1;
      }
    }
  }
  // crown top
  vec3 top = path.back();
  for (int i = 0; i < 4; i++) {
    float a = r.range(0, TWO_PI_F);
    float dd = i == 0 ? 0.0f : r.range(4.0f, 7.0f);
    float cs = r.range(5.5f, 7.0f);
    vec3 c = top + vec3(std::cos(a) * dd, r.range(1.0f, 4.0f) - (i ? 2.0f : 0.0f), std::sin(a) * dd);
    b.blob(c, vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(cs, cs * 0.6f, cs), 1, i & 1 ? leaf : leaf2, 0.12f, 0.25f,
           true, vec3(-1), 0.12f, 8.0f);
  }
  // ferns among the roots
  for (int i = 0; i < 6; i++) {
    float a = r.range(0, TWO_PI_F), d = r.range(4.5f, 9.0f);
    b.fern(std::cos(a) * d, std::sin(a) * d, r.range(1.0f, 1.5f));
  }
  b.spawn(CR_BIRD, 0.0f, 0.0f, 4);
}

// ================================================================= CAVE
void buildCave(Builder& b) {
  Rng& r = b.r;
  IcoSphere ico(2);
  size_t NVt = ico.verts.size();
  // chamber center a bit uphill (local -z); mouth faces +z (downhill)
  float cz = -1.0f;
  float gc = b.ground(0, cz);
  vec3 C(0, gc - 0.6f, cz);
  vec3 Ro(6.8f, 5.0f, 6.4f), Ri(4.6f, 3.9f, 4.4f);
  std::vector<vec3> po(NVt), pi(NVt);
  for (size_t i = 0; i < NVt; i++) {
    vec3 d = ico.verts[i];
    float k = r.range(0.86f, 1.14f), ki = r.range(0.92f, 1.08f);
    po[i] = C + vec3(d.x * Ro.x, d.y * Ro.y, d.z * Ro.z) * k;
    pi[i] = C + vec3(d.x * Ri.x, d.y * Ri.y, d.z * Ri.z) * ki;
  }
  // mouth cut: faces whose direction points forward and not too high
  size_t NF = ico.faces.size() / 3;
  std::vector<char> keep(NF, 1);
  vec3 mouthDir = normalize(vec3(0, -0.15f, 1));
  for (size_t f = 0; f < NF; f++) {
    vec3 d = normalize(ico.verts[ico.faces[f * 3]] + ico.verts[ico.faces[f * 3 + 1]] + ico.verts[ico.faces[f * 3 + 2]]);
    if (dot(d, mouthDir) > 0.62f) keep[f] = 0;
  }
  vec3 rockC(0.44f, 0.42f, 0.38f), darkC(0.11f, 0.10f, 0.09f);
  std::map<uint64_t, int> edgeCount;
  for (size_t f = 0; f < NF; f++) {
    if (!keep[f]) continue;
    uint32_t ia = ico.faces[f * 3], ib = ico.faces[f * 3 + 1], ic = ico.faces[f * 3 + 2];
    // outer face
    vec3 cc = jit(r, rockC, 0.08f);
    float yrel = (po[ia].y + po[ib].y + po[ic].y) / 3.0f - C.y;
    cc = cc * (0.8f + 0.2f * clampf(yrel / Ro.y * 0.5f + 0.5f, 0, 1));
    b.tri(po[ia], po[ib], po[ic], C, cc, 0, 0, 0, C_MOSS, 0.55f);
    // inner face (normal pointing to the chamber center), darker deeper inside
    vec3 dc = (ico.verts[ia] + ico.verts[ib] + ico.verts[ic]) / 3.0f;
    float depth = clampf(0.5f - dc.z * 0.5f, 0, 1);
    vec3 ic2 = jit(r, darkC, 0.1f) * (1.4f - 0.7f * depth);
    vec3 a = pi[ia], bb = pi[ib], c = pi[ic];
    vec3 n = normalize(cross(bb - a, c - a));
    if (dot(n, C - (a + bb + c) / 3.0f) < 0) { vec3 t = bb; bb = c; c = t; n = -n; }
    b.m.tri(b.m.add(a, n, ic2, 0), b.m.add(bb, n, ic2, 0), b.m.add(c, n, ic2, 0));
    uint32_t e[3][2] = {{ia, ib}, {ib, ic}, {ic, ia}};
    for (auto& ed : e) {
      uint64_t key = ed[0] < ed[1] ? ((uint64_t)ed[0] << 32 | ed[1]) : ((uint64_t)ed[1] << 32 | ed[0]);
      edgeCount[key]++;
    }
  }
  // rim band between outer and inner shells along the mouth boundary
  for (auto& kv : edgeCount) {
    if (kv.second != 1) continue;
    uint32_t ia = (uint32_t)(kv.first >> 32), ib = (uint32_t)(kv.first & 0xffffffffu);
    vec3 mid = (po[ia] + po[ib] + pi[ia] + pi[ib]) * 0.25f;
    vec3 cc = jit(r, rockC * 0.6f, 0.08f);
    // orientation: face roughly outward along the mouth surface; use a point behind it (toward -mouthDir)
    vec3 behind = mid - mouthDir;
    b.tri(po[ia], po[ib], pi[ib], behind, cc, 0, 0, 0);
    b.tri(po[ia], pi[ib], pi[ia], behind, cc, 0, 0, 0);
  }
  // big boulders flanking the mouth and crowning the outcrop
  for (int s = -1; s <= 1; s += 2) {
    float x = s * r.range(5.0f, 6.0f), z = r.range(2.5f, 3.8f);
    float sz = r.range(1.8f, 2.4f);
    b.rock(vec3(x, b.ground(x, z) + sz * 0.3f, z), vec3(sz, sz * 1.1f, sz * 0.9f), 1, rockC);
    b.collider(x, z, sz * 0.9f);
  }
  for (int i = 0; i < 4; i++) {
    float x = r.range(-5.0f, 5.0f), z = cz + r.range(-6.0f, -2.0f);
    float sz = r.range(2.0f, 3.2f);
    float gy = b.ground(x, z);
    float top = C.y + Ro.y * 0.8f;
    float y = gy > top - sz ? gy : top - sz * 0.6f;
    b.rock(vec3(x, y, z), vec3(sz * 1.2f, sz * 0.8f, sz), 1, rockC * 1.02f);
  }
  // scree at the entrance and below
  for (int i = 0; i < 10; i++) {
    float x = r.range(-6.0f, 6.0f), z = r.range(4.0f, 11.0f);
    float sz = r.range(0.25f, 0.8f);
    b.rock(vec3(x, b.ground(x, z) + sz * 0.15f, z), vec3(sz, sz * 0.6f, sz * 0.85f), 0, rockC);
  }
  // ferns around the mouth
  for (int i = 0; i < 5; i++) {
    float x = r.range(-6.0f, 6.0f), z = r.range(4.5f, 7.5f);
    if (std::fabs(x) < 1.8f) x += x < 0 ? -2.0f : 2.0f;
    b.fern(x, z, r.range(0.9f, 1.3f));
  }
  // walls as a ring of circles (open at the mouth)
  for (int k = 0; k < 16; k++) {
    float a = k * (TWO_PI_F / 16.0f);
    float dx = std::cos(a), dz = std::sin(a);
    if (dz > 0.55f) continue;  // mouth
    b.collider(dx * 5.6f, cz + dz * 5.4f, 1.3f);
  }
}

// ================================================================= POND
void tuft(Builder& b, float x, float z, int n, float hMin, float hMax, vec3 cb, vec3 ct, float dy);
void fernAt(Builder& b, vec3 base, float scale, vec3 leaf);

// floating lily pad (a disc with a notch), sometimes with a small flower
void lilyPad(Builder& b, float x, float z, float wy) {
  Rng& r = b.r;
  vec3 padC(0.24f, 0.40f, 0.16f);
  float pr = r.range(0.3f, 0.55f), a0 = r.range(0, TWO_PI_F);
  vec3 c(x, wy + 0.03f, z);
  vec3 col = jit(r, padC, 0.12f);
  const int NS = 8;
  for (int k = 1; k < NS; k++) {  // k=0 wedge missing: the notch
    float a = a0 + k * (TWO_PI_F / NS), a2 = a0 + (k + 1) * (TWO_PI_F / NS);
    vec3 p1 = c + vec3(std::cos(a) * pr, 0, std::sin(a) * pr), p2 = c + vec3(std::cos(a2) * pr, 0, std::sin(a2) * pr);
    b.m.tri(b.m.add(c, vec3(0, 1, 0), col, 0), b.m.add(p2, vec3(0, 1, 0), col * 0.95f, 0),
            b.m.add(p1, vec3(0, 1, 0), col * 0.95f, 0));
  }
  if (r.uniform() < 0.25f) {  // small flower
    vec3 fc = r.uniform() < 0.5f ? vec3(0.92f, 0.90f, 0.84f) : vec3(0.88f, 0.62f, 0.70f);
    vec3 fp = c + vec3(r.range(-0.1f, 0.1f), 0.02f, r.range(-0.1f, 0.1f));
    for (int k = 0; k < 5; k++) {
      float a = k * (TWO_PI_F / 5.0f);
      vec3 tip = fp + vec3(std::cos(a) * 0.14f, 0.1f, std::sin(a) * 0.14f);
      vec3 s1 = fp + vec3(std::cos(a + 0.6f) * 0.05f, 0.0f, std::sin(a + 0.6f) * 0.05f);
      vec3 s2 = fp + vec3(std::cos(a - 0.6f) * 0.05f, 0.0f, std::sin(a - 0.6f) * 0.05f);
      b.tri2(s1, tip, s2, fc, 0, 0, 0);
    }
  }
}

// clump of reeds with a few cattail heads
void reedClump(Builder& b, vec3 p) {
  Rng& r = b.r;
  int n = r.irange(9, 15);
  b.blades(p, n, 1.1f, 2.2f, 0.55f, 0.035f, vec3(0.34f, 0.42f, 0.20f), vec3(0.60f, 0.62f, 0.36f), 0.5f);
  // cattail heads
  for (int k = 0; k < 3; k++) {
    vec3 bs = p + vec3(r.range(-0.4f, 0.4f), 0, r.range(-0.4f, 0.4f));
    float hh = r.range(1.5f, 2.2f);
    vec3 top = bs + vec3(r.range(-0.1f, 0.1f), hh, r.range(-0.1f, 0.1f));
    b.tube({bs, top}, {0.015f, 0.01f}, 3, vec3(0.36f, 0.42f, 0.22f), vec3(0.45f, 0.48f, 0.28f), 0, 0.5f);
    vec3 hd = top - vec3(0, 0.12f, 0);
    b.tube({hd - vec3(0, 0.15f, 0), hd + vec3(0, 0.1f, 0)}, {0.04f, 0.04f}, 4, vec3(0.32f, 0.22f, 0.14f),
           vec3(0.36f, 0.25f, 0.16f), 0.45f, 0.5f, true, true);
  }
}

// tarn: a small lake in a basin; the water itself is the site's water disc. Its shore is dressed for the
// country around it: boulders everywhere; reeds and cattails in the shallows, lily pads, sedges, horsetails and
// ferns in temperate lands; sedges, cotton grass and mossy stones where it is cold.
void buildTarn(Builder& b) {
  Rng& r = b.r;
  float WR = b.s.waterR, wy = b.s.waterY - b.s.y;
  bool cold = b.bw[BI_MOUNTAIN] + b.bw[BI_TUNDRA] > 0.4f;
  bool lush = b.bw[BI_FOREST] + b.bw[BI_JUNGLE] + b.bw[BI_MARSH] + b.bw[BI_CONIFER] > 0.4f;
  // the real shoreline, found along 64 directions (the basin also follows the ground around it)
  const int NA = 64;
  float shore[NA];
  for (int k = 0; k < NA; k++) {
    float a = k * (TWO_PI_F / NA), d = WR * 0.6f;
    while (d < WR && b.ground(std::cos(a) * d, std::sin(a) * d) < wy) d += 0.5f;
    shore[k] = d;
  }
  // a spot at 'off' metres outside (> 0) or inside (< 0) the shoreline
  auto atShore = [&](float a, float off) {
    float u = a / TWO_PI_F * NA;
    u -= std::floor(u / NA) * NA;
    int k = (int)u % NA;
    float d = lerpf(shore[k], shore[(k + 1) % NA], u - std::floor(u)) + off;
    return vec3(std::cos(a) * d, 0.0f, std::sin(a) * d);
  };
  auto depthAt = [&](vec3 p) { return wy - b.ground(p.x, p.z); };
  int n = (cold ? 14 : 8) + (int)(WR * (cold ? 0.4f : 0.25f));
  for (int i = 0; i < n; i++) {
    vec3 p = atShore(r.range(0, TWO_PI_F), r.range(-0.5f, 0.45f * WR));
    float sz = r.uniform() < 0.2f ? r.range(1.0f, 2.2f) : r.range(0.3f, 0.9f);
    b.rock(vec3(p.x, b.ground(p.x, p.z) + sz * 0.1f, p.z), vec3(sz, sz * 0.6f, sz * 0.85f), sz > 0.8f ? 1 : 0, C_STONE,
           vec3(0.45f, 0.46f, 0.30f));
    if (sz > 0.8f) b.collider(p.x, p.z, sz * 0.9f);
  }
  vec3 sedgeB = cold ? vec3(0.36f, 0.36f, 0.22f) : vec3(0.28f, 0.40f, 0.16f);
  vec3 sedgeT = cold ? vec3(0.62f, 0.58f, 0.38f) : vec3(0.52f, 0.60f, 0.30f);
  int nSedge = 18 + (int)(WR * 0.8f);
  for (int i = 0; i < nSedge; i++) {  // sedge tufts all along the bank and in the wet margin
    vec3 p = atShore(r.range(0, TWO_PI_F), r.range(-0.6f, 3.5f));
    tuft(b, p.x, p.z, 7, 0.35f, cold ? 0.6f : 0.9f, sedgeB, sedgeT, 0.0f);
  }
  if (cold) {
    for (int i = 0; i < 10 + (int)(WR * 0.3f); i++) {  // cotton grass: slender stems with white tufts
      vec3 p = atShore(r.range(0, TWO_PI_F), r.range(-0.3f, 2.5f));
      p.y = b.ground(p.x, p.z);
      for (int k = 0; k < 5; k++) {
        vec3 bs = p + vec3(r.range(-0.3f, 0.3f), -0.05f, r.range(-0.3f, 0.3f));
        vec3 top = bs + vec3(r.range(-0.08f, 0.08f), r.range(0.35f, 0.6f), r.range(-0.08f, 0.08f));
        b.tube({bs, top}, {0.01f, 0.007f}, 3, vec3(0.38f, 0.40f, 0.22f), vec3(0.48f, 0.48f, 0.30f), 0, 0.6f);
        b.blob(top + vec3(0, 0.04f, 0), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(0.05f, 0.07f, 0.05f), 0,
               vec3(0.93f, 0.93f, 0.90f), 0.05f, 0.1f, true);
      }
    }
    return;
  }
  // reed beds standing in the shallows, in a few stretches of the shore
  int beds = 2 + (int)(WR / 15.0f);
  for (int bd = 0; bd < beds; bd++) {
    float a0 = r.range(0, TWO_PI_F), span = r.range(4.0f, 9.0f) / WR;
    int nc = 3 + (int)(span * WR / 2.0f);
    for (int i = 0; i < nc; i++) {
      vec3 p = atShore(a0 + span * (float)i / nc + r.range(-0.03f, 0.03f), -r.range(0.2f, 2.2f));
      if (depthAt(p) > 0.9f) continue;
      reedClump(b, b.onGround(p.x, p.z));
    }
  }
  // lily pads in sheltered water a few metres out
  int clusters = 1 + (int)(WR / 18.0f);
  for (int cl = 0; cl < clusters; cl++) {
    vec3 c0 = atShore(r.range(0, TWO_PI_F), -r.range(3.0f, 7.0f));
    int np = r.irange(7, 12);
    for (int i = 0; i < np; i++) {
      float x = c0.x + r.range(-2.5f, 2.5f), z = c0.z + r.range(-2.5f, 2.5f);
      float dpt = depthAt(vec3(x, 0, z));
      if (dpt < 0.4f || dpt > 3.0f || x * x + z * z > WR * WR * 0.9f) continue;
      lilyPad(b, x, z, wy);
    }
  }
  // horsetails and (in damp woods) ferns on the bank
  for (int i = 0; i < 4 + (int)(WR * 0.1f); i++) {
    vec3 p = atShore(r.range(0, TWO_PI_F), r.range(0.3f, 2.5f));
    p.y = b.ground(p.x, p.z);
    for (int k = 0; k < 6; k++) {
      vec3 bs = p + vec3(r.range(-0.4f, 0.4f), -0.1f, r.range(-0.4f, 0.4f));
      float hh = r.range(0.8f, 1.4f);
      b.tube({bs, bs + vec3(r.range(-0.1f, 0.1f), hh, r.range(-0.1f, 0.1f))}, {0.035f, 0.012f}, 4, vec3(0.32f, 0.42f, 0.18f),
             vec3(0.44f, 0.56f, 0.24f), 0, 0.8f, true);
    }
  }
  if (lush)
    for (int i = 0; i < 6 + (int)(WR * 0.15f); i++) {
      vec3 p = atShore(r.range(0, TWO_PI_F), r.range(1.5f, 5.0f));
      fernAt(b, b.onGround(p.x, p.z, 0.0f), r.range(0.7f, 1.1f), vec3(0.26f, 0.42f, 0.16f));
    }
  float fa = r.range(0, TWO_PI_F);
  vec3 fp = atShore(fa, 0.5f);
  b.spawn(CR_FROG, fp.x, fp.z, 4);
  b.spawn(CR_DRAGONFLY, fp.x * 0.6f, fp.z * 0.6f, 3);
}

void buildPond(Builder& b) {
  Rng& r = b.r;
  float wy = b.s.waterY - b.s.y;
  float WR = b.s.waterR;
  float shore = WR * 0.92f;
  // lily pads in a couple of clusters
  for (int cl = 0; cl < 2; cl++) {
    float ca = r.range(0, TWO_PI_F), cd = r.range(0.25f, 0.6f) * WR;
    float cx = std::cos(ca) * cd, czc = std::sin(ca) * cd;
    int np = r.irange(5, 8);
    for (int i = 0; i < np; i++) {
      float x = cx + r.range(-1.8f, 1.8f), z = czc + r.range(-1.8f, 1.8f);
      if (x * x + z * z > (shore - 1.0f) * (shore - 1.0f) || b.ground(x, z) > wy - 0.25f) continue;
      lilyPad(b, x, z, wy);
    }
  }
  // reed clumps along the shore (some in shallow water)
  int nc = r.irange(6, 9);
  float ra = r.range(0, TWO_PI_F);
  for (int i = 0; i < nc; i++) {
    float a = ra + i * (TWO_PI_F / nc) * r.range(0.6f, 1.0f);
    float d = shore * r.range(0.82f, 1.02f);
    reedClump(b, b.onGround(std::cos(a) * d, std::sin(a) * d));
  }
  // shore stones
  for (int i = 0; i < 10; i++) {
    float a = r.range(0, TWO_PI_F), d = WR * r.range(0.95f, 1.3f);
    float x = std::cos(a) * d, z = std::sin(a) * d;
    float sz = r.range(0.3f, 0.9f);
    b.rock(vec3(x, b.ground(x, z) + sz * 0.1f, z), vec3(sz, sz * 0.6f, sz * 0.85f), sz > 0.6f ? 1 : 0, C_STONE);
    if (sz > 0.6f) b.collider(x, z, sz * 0.9f);
  }
  // fallen log reaching into the water
  {
    float a = r.range(0, TWO_PI_F);
    vec3 d(std::cos(a), 0, std::sin(a));
    float d0 = WR * 1.2f, d1 = WR * 0.55f;
    vec3 p0(d.x * d0, 0, d.z * d0), p1(d.x * d1, 0, d.z * d1);
    vec3 side(-d.z, 0, d.x);
    p0 += side * 1.0f;
    p0.y = b.ground(p0.x, p0.z) + 0.3f;
    p1.y = wy - 0.05f;
    vec3 pm = (p0 + p1) * 0.5f;
    float gm = b.ground(pm.x, pm.z);
    pm.y = (gm + 0.3f > wy ? gm + 0.3f : wy + 0.1f);
    vec3 bark = jit(r, C_BARK, 0.06f);
    b.tube({p0, pm, p1}, {0.38f, 0.34f, 0.3f}, 7, bark, bark * 0.85f, 0, 0, true, true, C_WOOD);
    // broken branch stub + moss
    vec3 sb = lerp(p0, pm, 0.6f);
    b.tube({sb, sb + vec3(0, 0.7f, 0) + side * 0.4f}, {0.12f, 0.06f}, 4, bark, bark, 0, 0, true);
    b.blob(lerp(p0, pm, 0.3f) + vec3(0, 0.3f, 0), d, vec3(0, 1, 0), side, vec3(0.6f, 0.12f, 0.3f), 1, C_MOSS, 0.15f, 0.2f, true);
    b.collider(p0.x, p0.z, 0.5f);
  }
  // horsetails here and there
  for (int i = 0; i < 3; i++) {
    float a = r.range(0, TWO_PI_F), d = WR * r.range(1.05f, 1.35f);
    vec3 p = b.onGround(std::cos(a) * d, std::sin(a) * d);
    for (int k = 0; k < 6; k++) {
      vec3 bs = p + vec3(r.range(-0.4f, 0.4f), -0.1f, r.range(-0.4f, 0.4f));
      float hh = r.range(0.8f, 1.5f);
      b.tube({bs, bs + vec3(r.range(-0.1f, 0.1f), hh, r.range(-0.1f, 0.1f))}, {0.035f, 0.012f}, 4, vec3(0.32f, 0.42f, 0.18f),
             vec3(0.44f, 0.56f, 0.24f), 0, 0.8f, true);
    }
  }
  // life around the water
  float fa = r.range(0, TWO_PI_F);
  b.spawn(CR_FROG, std::cos(fa) * shore, std::sin(fa) * shore, 4);
  b.spawn(CR_DRAGONFLY, 0.0f, 0.0f, 3);
  float ha = fa + r.range(1.5f, 4.5f);
  b.spawn(CR_HOPPER, std::cos(ha) * (WR * 1.15f), std::sin(ha) * (WR * 1.15f), 3);
}

// ================================================================= shared helpers for the v3 landmarks
// Sedimentary strata palette, blended from the biome around the site: red-orange sandstone in hot dry
// lands, grey granite/gneiss in cold ones, ochre-beige sandstone elsewhere (coasts).
struct Strata {
  vec3 pal[4];
  float bandH, phase, dip;
  bool mossy;
  vec3 at(float x, float y) const {
    float v = (y + x * dip + phase) / bandH;
    int i = (int)std::floor(v);
    uint32_t h = hash3u(i, 17, 0x5EEDu);
    vec3 c = pal[h % 4u];
    float f = v - (float)i;
    c = c * (0.93f + 0.1f * f);  // each bed slightly lighter towards its top
    return c;
  }
  // erosion ledges: harder beds stick out, softer ones are hollowed (radial scale per bed)
  float ledge(float x, float y) const {
    int i = (int)std::floor((y + x * dip + phase) / bandH);
    uint32_t h = hash3u(i, 29, 0x1ED6u);
    return 0.9f + 0.16f * (float)(h & 255u) / 255.0f;
  }
};

Strata makeStrata(Builder& b) {
  float warm = b.bw[BI_DESERT] + b.bw[BI_SAVANNA];
  float cold = b.bw[BI_MOUNTAIN] + b.bw[BI_TUNDRA] + b.bw[BI_CONIFER];
  float mid = 1.0f - warm - cold;
  if (mid < 0.0f) mid = 0.0f;
  float tot = warm + cold + mid;
  warm /= tot; cold /= tot; mid /= tot;
  const vec3 W[4] = {vec3(0.56f, 0.27f, 0.15f), vec3(0.66f, 0.37f, 0.21f), vec3(0.47f, 0.21f, 0.12f),
                     vec3(0.74f, 0.52f, 0.34f)};
  const vec3 C[4] = {vec3(0.53f, 0.52f, 0.50f), vec3(0.44f, 0.44f, 0.45f), vec3(0.62f, 0.60f, 0.56f),
                     vec3(0.39f, 0.38f, 0.38f)};
  const vec3 M[4] = {vec3(0.60f, 0.52f, 0.40f), vec3(0.50f, 0.43f, 0.33f), vec3(0.68f, 0.62f, 0.50f),
                     vec3(0.45f, 0.38f, 0.30f)};
  Strata s;
  for (int i = 0; i < 4; i++) s.pal[i] = W[i] * warm + C[i] * cold + M[i] * mid;
  s.bandH = b.r.range(1.1f, 1.9f);
  s.phase = b.r.range(0.0f, 10.0f);
  s.dip = b.r.range(-0.08f, 0.08f);
  s.mossy = warm < 0.5f;
  return s;
}

// flat triangle coloured by the strata at its centroid, normal facing away from 'inside'
void strataTri(Builder& b, const Strata& st, vec3 a, vec3 c1, vec3 c2, vec3 inside) {
  vec3 n = normalize(cross(c1 - a, c2 - a));
  if (dot(n, (a + c1 + c2) / 3.0f - inside) < 0) { vec3 t = c1; c1 = c2; c2 = t; n = -n; }
  // per-vertex strata colours (smooth beds across faces), per-face shading variation
  float k = b.r.range(0.95f, 1.04f) * (n.y < -0.3f ? 0.8f : 1.0f);  // overhang undersides darker
  float moss = st.mossy && n.y > 0.55f ? 0.45f * smoothstepf(0.55f, 0.9f, n.y) : 0.0f;
  auto col = [&](vec3 p) { return lerp(st.at(p.x, p.y), C_LICHEN * 0.8f, moss) * k; };
  b.m.tri(b.m.add(a, n, col(a), 0), b.m.add(c1, n, col(c1), 0), b.m.add(c2, n, col(c2), 0));
}

// butte-like rock mass: stacked irregular outlines with erosion ledges, flat top
void strataPillar(Builder& b, const Strata& st, vec3 base, float rx, float rz, float h, float yaw, float taper) {
  const int N = 10;
  int L = (int)(h / 0.9f) + 2;
  float rr[N];
  for (int j = 0; j < N; j++) rr[j] = b.r.range(0.78f, 1.12f);
  vec3 ax(std::cos(yaw), 0, std::sin(yaw)), az(-ax.z, 0, ax.x);
  std::vector<std::vector<vec3>> rings(L, std::vector<vec3>(N));
  float dx = 0, dz = 0;
  for (int l = 0; l < L; l++) {
    float t = (float)l / (L - 1);
    float y = base.y - 1.5f + (h + 1.5f) * t;
    float sc = lerpf(1.0f, taper, t) * st.ledge(base.x, y);
    if (l == L - 1) sc *= 0.92f;
    dx += b.r.range(-0.12f, 0.12f);
    dz += b.r.range(-0.12f, 0.12f);
    for (int j = 0; j < N; j++) {
      float a = (float)j / N * TWO_PI_F;
      float k = sc * rr[j] * b.r.range(0.96f, 1.04f);
      rings[l][j] = vec3(base.x + dx, y + (l == L - 1 ? b.r.range(-0.25f, 0.15f) : 0.0f), base.z + dz) +
                    ax * (std::cos(a) * rx * k) + az * (std::sin(a) * rz * k);
    }
  }
  for (int l = 0; l + 1 < L; l++) {
    vec3 inside(base.x + dx, (rings[l][0].y + rings[l + 1][0].y) * 0.5f, base.z + dz);
    for (int j = 0; j < N; j++) {
      int j2 = (j + 1) % N;
      strataTri(b, st, rings[l][j], rings[l][j2], rings[l + 1][j2], inside);
      strataTri(b, st, rings[l][j], rings[l + 1][j2], rings[l + 1][j], inside);
    }
  }
  vec3 tc;
  for (int j = 0; j < N; j++) tc += rings[L - 1][j];
  tc = tc / (float)N + vec3(0, 0.1f, 0);
  for (int j = 0; j < N; j++) strataTri(b, st, rings[L - 1][j], rings[L - 1][(j + 1) % N], tc, tc - vec3(0, 1, 0));
}

// small rectangular slab with strata colour (fallen blocks, scree)
void strataBlock(Builder& b, const Strata& st, vec3 c, vec3 h, float yaw, float tilt) {
  vec3 A(std::cos(yaw), 0, std::sin(yaw));
  vec3 up = normalize(vec3(0, 1, 0) + A * tilt + vec3(-A.z, 0, A.x) * b.r.range(-0.2f, 0.2f));
  vec3 ax, az;
  basisFromUp(up, A, ax, az);
  vec3 p[8];
  float jm = 0.12f * (h.x < h.y ? (h.x < h.z ? h.x : h.z) : (h.y < h.z ? h.y : h.z));
  for (int i = 0; i < 8; i++) {
    float sx = (i & 1) ? 1.0f : -1.0f, sy = (i & 2) ? 1.0f : -1.0f, sz = (i & 4) ? 1.0f : -1.0f;
    p[i] = c + ax * (sx * h.x) + up * (sy * h.y) + az * (sz * h.z) +
           vec3(b.r.range(-jm, jm), b.r.range(-jm, jm), b.r.range(-jm, jm));
  }
  const int F[6][4] = {{0, 1, 3, 2}, {4, 6, 7, 5}, {0, 4, 5, 1}, {2, 3, 7, 6}, {0, 2, 6, 4}, {1, 5, 7, 3}};
  for (int f = 0; f < 6; f++) {
    strataTri(b, st, p[F[f][0]], p[F[f][1]], p[F[f][2]], c);
    strataTri(b, st, p[F[f][0]], p[F[f][2]], p[F[f][3]], c);
  }
}

// fern whose base is given explicitly (on ledges, block tops)
void fernAt(Builder& b, vec3 base, float scale, vec3 leaf) {
  int nf = 6;
  float y0 = b.r.range(0, TWO_PI_F);
  for (int f = 0; f < nf; f++) {
    float yaw = y0 + (float)f / nf * TWO_PI_F + b.r.range(-0.3f, 0.3f);
    b.frond(base, yaw, b.r.range(0.7f, 1.0f) * scale, b.r.range(1.6f, 2.1f), b.r.range(1.3f, 1.7f), 0.13f * scale, 5,
            leaf, 0.0f, 0.5f);
  }
}

// hanging vine strand (thin double-sided ribbon with a few leaves), swaying more towards its tip
void vine(Builder& b, vec3 top, vec3 outward, float len, vec3 col) {
  vec3 side = normalize(cross(outward, vec3(0, 1, 0)));
  const int NS = 4;
  float w = 0.06f;
  vec3 prev = top;
  for (int k = 1; k <= NS; k++) {
    float t = (float)k / NS;
    vec3 c = top + vec3(0, -len * t, 0) + outward * (0.25f * t * (1.0f - t)) + side * (0.15f * std::sin(t * 4.0f));
    float f0 = 0.08f * (k - 1), f1 = 0.08f * k;
    b.quad2(prev - side * w, prev + side * w, c + side * w, c - side * w, col, f0, f0, f1, f1);
    // a leaf
    vec3 lc = jit(b.r, col * 1.15f, 0.1f);
    float s = (k & 1) ? 1.0f : -1.0f;
    vec3 la = lerp(prev, c, 0.5f);
    b.tri2(la, la + side * (0.28f * s) + vec3(0, -0.12f, 0) + outward * 0.08f, la + vec3(0, -0.3f, 0), lc, f0, f1, f1);
    prev = c;
  }
}

// grass tuft helper on the ground
void tuft(Builder& b, float x, float z, int n, float hMin, float hMax, vec3 cb, vec3 ct, float dy = 0.0f) {
  b.blades(b.onGround(x, z, dy), n, hMin, hMax, 0.35f, 0.04f, cb, ct, 0.45f);
}

// lily pads (flat notched discs) floating at height wy
void lilyPads(Builder& b, float cx, float cz, float spread, float wy, int n, float maxR) {
  vec3 padC(0.24f, 0.40f, 0.16f);
  for (int i = 0; i < n; i++) {
    float x = cx + b.r.range(-spread, spread), z = cz + b.r.range(-spread, spread);
    if (x * x + z * z > maxR * maxR) continue;
    if (b.ground(x, z) > wy - 0.15f) continue;  // only on open water
    float pr = b.r.range(0.3f, 0.55f), a0 = b.r.range(0, TWO_PI_F);
    vec3 c(x, wy + 0.03f, z);
    vec3 col = jit(b.r, padC, 0.12f);
    const int NS = 7;
    for (int k = 1; k < NS; k++) {
      float a = a0 + k * (TWO_PI_F / NS), a2 = a0 + (k + 1) * (TWO_PI_F / NS);
      vec3 p1 = c + vec3(std::cos(a) * pr, 0, std::sin(a) * pr), p2 = c + vec3(std::cos(a2) * pr, 0, std::sin(a2) * pr);
      b.m.tri(b.m.add(c, vec3(0, 1, 0), col, 0), b.m.add(p2, vec3(0, 1, 0), col * 0.95f, 0),
              b.m.add(p1, vec3(0, 1, 0), col * 0.95f, 0));
    }
    if (b.r.uniform() < 0.3f) {  // flower
      vec3 fc = b.r.uniform() < 0.5f ? vec3(0.93f, 0.91f, 0.86f) : vec3(0.90f, 0.60f, 0.72f);
      vec3 fp = c + vec3(0, 0.02f, 0);
      for (int k = 0; k < 5; k++) {
        float a = k * (TWO_PI_F / 5.0f);
        vec3 tip = fp + vec3(std::cos(a) * 0.15f, 0.11f, std::sin(a) * 0.15f);
        vec3 s1 = fp + vec3(std::cos(a + 0.6f) * 0.05f, 0.0f, std::sin(a + 0.6f) * 0.05f);
        vec3 s2 = fp + vec3(std::cos(a - 0.6f) * 0.05f, 0.0f, std::sin(a - 0.6f) * 0.05f);
        b.tri2(s1, tip, s2, fc, 0, 0, 0);
      }
    }
  }
}

// reed clump with cattail heads
void reeds(Builder& b, vec3 p, int n, float hMax) {
  b.blades(p, n, hMax * 0.5f, hMax, 0.5f, 0.035f, vec3(0.34f, 0.42f, 0.20f), vec3(0.60f, 0.62f, 0.36f), 0.5f);
  for (int k = 0; k < 2; k++) {
    vec3 bs = p + vec3(b.r.range(-0.4f, 0.4f), 0, b.r.range(-0.4f, 0.4f));
    float hh = b.r.range(0.75f, 1.0f) * hMax;
    vec3 top = bs + vec3(b.r.range(-0.1f, 0.1f), hh, b.r.range(-0.1f, 0.1f));
    b.tube({bs, top}, {0.015f, 0.01f}, 3, vec3(0.36f, 0.42f, 0.22f), vec3(0.45f, 0.48f, 0.28f), 0, 0.5f);
    vec3 hd = top - vec3(0, 0.12f, 0);
    b.tube({hd - vec3(0, 0.15f, 0), hd + vec3(0, 0.1f, 0)}, {0.04f, 0.04f}, 4, vec3(0.32f, 0.22f, 0.14f),
           vec3(0.36f, 0.25f, 0.16f), 0.45f, 0.5f, true, true);
  }
}

// Post-pass: water stains on everything added since 'start' (dark wet stone below the surface, green algae
// band at the waterline). wy is site-local.
void waterStain(Builder& b, size_t start, float wy) {
  for (size_t i = start; i < b.m.v.size(); i++) {
    Vtx& v = b.m.v[i];
    if (v.py > wy + 0.45f) continue;
    float t = smoothstepf(wy + 0.45f, wy - 0.05f, v.py);  // 0 above, 1 at/below the waterline
    float under = smoothstepf(wy - 0.05f, wy - 0.6f, v.py);
    vec3 c(v.r, v.g, v.b);
    vec3 algae = vec3(0.30f, 0.36f, 0.18f);
    c = lerp(c, algae, 0.55f * t * (1.0f - under));
    c = lerp(c, c * vec3(0.55f, 0.62f, 0.52f), under);
    v.r = c.x; v.g = c.y; v.b = c.z;
  }
}

// ================================================================= ROCK ARCH
void buildRockArch(Builder& b) {
  Rng& r = b.r;
  Strata st = makeStrata(b);
  float S = r.range(15.0f, 24.0f);  // span between the leg axes
  float H = r.range(12.0f, 19.0f);  // height of the top of the arch above the legs' ground
  float legW = r.range(2.4f, 3.4f), topW = r.range(1.4f, 2.2f);
  float legD = r.range(3.2f, 4.8f), topD = r.range(2.2f, 3.2f);
  float gA = b.gmin(-S * 0.5f, 0, legW), gB = b.gmin(S * 0.5f, 0, legW);
  float Hc = H - topW;  // centreline apex
  // centreline: an inverted catenary (the curve a free-standing arch erodes to), a little lopsided, sampled
  // evenly along its length; continued underground along the legs
  float cat = r.range(1.0f, 1.7f), skew = r.range(-0.12f, 0.12f);
  float chA = std::cosh(cat);
  auto centre = [&](float t) {
    float u = 2.0f * t - 1.0f;
    float shape = (chA - std::cosh(cat * u)) / (chA - 1.0f);
    return vec3(S * 0.5f * (u + skew * (1.0f - u * u)), lerpf(gA, gB, t) + Hc * shape, 0);
  };
  const int NR = 56, FINE = 400;
  std::vector<float> arc(FINE + 1, 0.0f);
  for (int i = 1; i <= FINE; i++) arc[i] = arc[i - 1] + length(centre((float)i / FINE) - centre((float)(i - 1) / FINE));
  std::vector<vec3> P;
  std::vector<float> T;
  P.push_back(vec3(0));
  T.push_back(0.0f);
  for (int i = 0, f = 0; i <= NR; i++) {
    float want = arc[FINE] * i / NR;
    while (f < FINE - 1 && arc[f + 1] < want) f++;
    float t = (f + clampf((want - arc[f]) / std::max(arc[f + 1] - arc[f], 1e-5f), 0.0f, 1.0f)) / FINE;
    P.push_back(centre(t));
    T.push_back(t);
  }
  P[0] = P[1] - normalize(P[2] - P[1]) * 3.5f;
  P.push_back(P.back() + normalize(P.back() - P[P.size() - 2]) * 3.5f);
  T.push_back(1.0f);
  // cross-section rings (rounded square, eroded)
  const int M = 12;
  float ph[M], ph2[M];
  for (int j = 0; j < M; j++) { ph[j] = r.range(0, TWO_PI_F); ph2[j] = r.range(0.6f, 1.6f); }
  size_t L = P.size();
  std::vector<std::vector<vec3>> rings(L, std::vector<vec3>(M));
  for (size_t l = 0; l < L; l++) {
    vec3 tg = l == 0 ? P[1] - P[0] : (l + 1 == L ? P[l] - P[l - 1] : P[l + 1] - P[l - 1]);
    tg = normalize(tg);
    vec3 nrm = normalize(cross(vec3(0, 0, 1), tg));  // in the arch plane, pointing away from the opening
    if (nrm.y < 0 && l > 2 && l + 3 < L) nrm = -nrm;
    float t = T[l];
    float u = 2.0f * t - 1.0f;
    float au = u < 0 ? -u : u;
    float k = std::pow(au, 2.2f), flare = smoothstepf(0.72f, 1.0f, au);  // thin crown, legs swelling to the ground
    float hr = lerpf(topW, legW, k) * (1.0f + 0.4f * flare), hd = lerpf(topD, legD, k) * (1.0f + 0.25f * flare);
    for (int j = 0; j < M; j++) {
      float a = (float)j / M * TWO_PI_F;
      float ca = std::cos(a), sa = std::sin(a);
      float sq = 1.0f / std::sqrt(std::sqrt(ca * ca * ca * ca + sa * sa * sa * sa));  // squircle
      float ero = 1.0f + 0.12f * std::sin(t * 9.0f * ph2[j] + ph[j]) + r.range(-0.05f, 0.05f);
      ero *= st.ledge(P[l].x, P[l].y + ca * sq * hr * nrm.y);
      rings[l][j] = P[l] + nrm * (ca * sq * hr * ero) + vec3(0, 0, sa * sq * hd * ero);
    }
  }
  for (size_t l = 0; l + 1 < L; l++) {
    vec3 inside = (P[l] + P[l + 1]) * 0.5f;
    for (int j = 0; j < M; j++) {
      int j2 = (j + 1) % M;
      strataTri(b, st, rings[l][j], rings[l][j2], rings[l + 1][j2], inside);
      strataTri(b, st, rings[l][j], rings[l + 1][j2], rings[l + 1][j], inside);
    }
  }
  // buttresses at the feet of the legs and a remnant fin behind one leg
  for (int s = -1; s <= 1; s += 2) {
    float x = s * (S * 0.5f + legW * 0.4f);
    float g = s < 0 ? gA : gB;
    float bh = r.range(2.5f, 4.5f);
    strataPillar(b, st, vec3(x, g, r.range(-0.5f, 0.5f)), legW * 1.4f, legD * 1.2f, bh, r.range(-0.3f, 0.3f), 0.75f);
    b.collider(x, 0, legW * 1.3f);
    b.collider(x, legD * 0.7f, legW * 0.9f);
    b.collider(x, -legD * 0.7f, legW * 0.9f);
  }
  {
    int s = r.uniform() < 0.5f ? -1 : 1;
    float x = s * (S * 0.5f + legW + r.range(4.0f, 6.0f));
    float g = b.gmin(x, 0, 5.0f);
    float fh = H * r.range(0.45f, 0.7f);
    strataPillar(b, st, vec3(x, g, r.range(-1.0f, 1.0f)), r.range(4.5f, 6.0f), legD * 1.2f, fh, r.range(-0.2f, 0.2f),
                 0.8f);
    b.collider(x, 0, 4.5f);
    b.collider(x - s * 3.0f, 0, 3.5f);
  }
  // fallen blocks from the crown and scree
  for (int i = 0; i < 12; i++) {
    float x = r.range(-S * 0.6f, S * 0.6f), z = r.range(-9.0f, 9.0f);
    if (std::fabs(z) < legD + 0.5f && std::fabs(std::fabs(x) - S * 0.5f) < legW + 1.0f) continue;
    float sz = i < 4 ? r.range(1.0f, 1.8f) : r.range(0.3f, 0.8f);
    vec3 h(sz, sz * r.range(0.5f, 0.8f), sz * r.range(0.6f, 0.9f));
    float g = b.gmin(x, z, sz);
    strataBlock(b, st, vec3(x, g + h.y * 0.5f, z), h, r.range(0, TWO_PI_F), r.range(-0.35f, 0.35f));
    if (sz > 0.9f) b.collider(x, z, sz * 1.1f);
  }
  // a few hardy plants at the feet
  bool warm = !st.mossy;
  for (int i = 0; i < 6; i++) {
    float x = r.range(-S * 0.7f, S * 0.7f), z = r.range(-7.0f, 7.0f);
    if (warm) tuft(b, x, z, 7, 0.3f, 0.7f, vec3(0.50f, 0.44f, 0.26f), vec3(0.78f, 0.70f, 0.46f));
    else tuft(b, x, z, 7, 0.25f, 0.55f, vec3(0.30f, 0.38f, 0.20f), vec3(0.52f, 0.58f, 0.34f));
  }
  if (b.bw[BI_MOUNTAIN] + b.bw[BI_TUNDRA] > 0.4f) b.spawn(CR_IBEX, S * 0.5f + 6.0f, 6.0f, 3);
  else if (warm) b.spawn(CR_LIZARD, 0.0f, 5.0f, 3);
  else b.spawn(CR_CRAB, 0.0f, 6.0f, 3);
}

// ================================================================= OASIS
void palmFrond(Builder& b, vec3 top, float yaw, float len, float rise, float droop, vec3 col) {
  b.frond(top, yaw, len, rise, droop, 0.42f, 6, col, 0.12f, 0.75f);
}

void palm(Builder& b, float x, float z, vec3 lean, float H) {
  Rng& r = b.r;
  vec3 base = b.onGround(x, z, -0.4f);
  std::vector<vec3> path;
  std::vector<float> rad;
  const int NP = 6;
  for (int i = 0; i <= NP; i++) {
    float t = (float)i / NP;
    // leaning trunk that curves back upwards (classic oasis palm)
    float off = H * (0.42f * t - 0.12f * t * t);
    path.push_back(base + lean * off + vec3(0, H * t + 0.4f, 0));
    rad.push_back(lerpf(0.34f, 0.19f, std::sqrt(t)) * (i == 0 ? 1.25f : 1.0f));
  }
  vec3 bark = jit(r, vec3(0.45f, 0.38f, 0.29f), 0.06f);
  b.tube(path, rad, 6, bark * 0.8f, bark, 0.0f, 0.12f, false, false);
  // leaf-scar rings
  for (int i = 1; i < NP; i += 2) {
    vec3 p = path[i];
    b.tube({p - vec3(0, 0.08f, 0), p + vec3(0, 0.08f, 0)}, {rad[i] * 1.12f, rad[i] * 1.1f}, 6, bark * 0.7f, bark * 0.75f,
           0.12f * i / NP, 0.12f * i / NP);
  }
  vec3 top = path.back();
  // crown shaft
  b.blob(top + vec3(0, 0.15f, 0), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(0.32f, 0.38f, 0.32f), 0,
         vec3(0.40f, 0.36f, 0.20f), 0.1f, 0.1f, true, vec3(-1), 0.12f, 1.0f);
  vec3 leaf = jit(r, vec3(0.28f, 0.42f, 0.15f), 0.08f);
  int nf = r.irange(10, 13);
  float y0 = r.range(0, TWO_PI_F);
  for (int f = 0; f < nf; f++) {
    float yaw = y0 + (float)f / nf * TWO_PI_F + r.range(-0.2f, 0.2f);
    bool young = f % 4 == 0;
    float len = young ? r.range(2.6f, 3.2f) : r.range(3.6f, 4.8f);
    vec3 lc = young ? leaf * 1.12f : (f % 3 == 1 ? leaf * vec3(1.15f, 1.0f, 0.7f) : leaf);
    palmFrond(b, top + vec3(0, 0.25f, 0), yaw, len, young ? 1.4f : r.range(0.55f, 0.8f), young ? 0.9f : r.range(1.1f, 1.4f),
              lc);
  }
  // a dead hanging frond and date clusters
  {
    float yaw = r.range(0, TWO_PI_F);
    vec3 d(std::cos(yaw), 0, std::sin(yaw));
    vec3 a = top + d * 0.3f, c = top + d * 0.8f + vec3(0, -2.2f, 0);
    b.quad2(a - vec3(d.z, 0, -d.x) * 0.25f, a + vec3(d.z, 0, -d.x) * 0.25f, c + vec3(d.z, 0, -d.x) * 0.1f,
            c - vec3(d.z, 0, -d.x) * 0.1f, vec3(0.55f, 0.45f, 0.30f), 0.1f, 0.1f, 0.25f, 0.25f);
  }
  int nd = r.irange(1, 2);
  for (int i = 0; i < nd; i++) {
    float a = r.range(0, TWO_PI_F);
    vec3 c = top + vec3(std::cos(a) * 0.4f, -0.45f, std::sin(a) * 0.4f);
    b.blob(c, vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(0.3f, 0.4f, 0.3f), 0, vec3(0.78f, 0.45f, 0.16f), 0.15f,
           0.25f, false, vec3(-1), 0.15f, 1.0f);
  }
  b.collider(path[1].x, path[1].z, 0.45f);
}

void buildOasis(Builder& b) {
  Rng& r = b.r;
  float WR = b.s.waterR;
  float shore = WR * 1.02f;
  // palms in two or three groves around the water, leaning towards it
  int groves = r.irange(2, 3);
  float ga = r.range(0, TWO_PI_F);
  for (int g = 0; g < groves; g++) {
    float a0 = ga + g * (TWO_PI_F / groves) + r.range(-0.4f, 0.4f);
    int np = r.irange(2, 3);
    for (int i = 0; i < np; i++) {
      float a = a0 + r.range(-0.45f, 0.45f);
      float d = WR * r.range(1.08f, 1.45f) + r.range(0.0f, 2.5f);
      float x = std::cos(a) * d, z = std::sin(a) * d;
      vec3 toWater = normalize(vec3(-x, 0, -z));
      vec3 lean = normalize(toWater + vec3(r.range(-0.6f, 0.6f), 0, r.range(-0.6f, 0.6f))) * r.range(0.4f, 1.0f);
      palm(b, x, z, lean, r.range(6.5f, 10.5f));
    }
  }
  // green ring: lush grass tufts and a few low bushes
  vec3 gb(0.24f, 0.40f, 0.13f), gt(0.48f, 0.64f, 0.26f);
  for (int i = 0; i < 46; i++) {
    float a = r.range(0, TWO_PI_F), d = WR * r.range(1.0f, 1.25f) + r.range(0.0f, 5.0f);
    tuft(b, std::cos(a) * d, std::sin(a) * d, 6, 0.35f, 0.8f, gb, gt);
  }
  for (int i = 0; i < 4; i++) {
    float a = r.range(0, TWO_PI_F), d = WR * 1.25f + r.range(1.0f, 4.0f);
    float x = std::cos(a) * d, z = std::sin(a) * d;
    float rs = r.range(0.6f, 1.0f);
    b.blob(b.onGround(x, z, rs * 0.4f), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(rs * 1.2f, rs * 0.7f, rs), 1,
           vec3(0.26f, 0.38f, 0.15f), 0.15f, 0.3f, true, vec3(-1), 0.25f, 1.5f);
  }
  // papyrus / reed clumps at the water's edge
  int nc = r.irange(5, 8);
  float ra = r.range(0, TWO_PI_F);
  for (int i = 0; i < nc; i++) {
    float a = ra + i * (TWO_PI_F / nc) * r.range(0.7f, 1.0f);
    float d = shore * r.range(0.86f, 1.0f);
    vec3 p = b.onGround(std::cos(a) * d, std::sin(a) * d);
    if (i & 1) {
      reeds(b, p, 10, 1.9f);
    } else {  // papyrus: stems with green starburst umbels
      for (int k = 0; k < 6; k++) {
        vec3 bs = p + vec3(r.range(-0.5f, 0.5f), -0.1f, r.range(-0.5f, 0.5f));
        vec3 tp = bs + vec3(r.range(-0.3f, 0.3f), r.range(1.6f, 2.5f), r.range(-0.3f, 0.3f));
        b.tube({bs, tp}, {0.03f, 0.015f}, 3, vec3(0.32f, 0.46f, 0.20f), vec3(0.42f, 0.55f, 0.26f), 0.0f, 0.5f);
        vec3 uc(0.45f, 0.60f, 0.25f);
        for (int s = 0; s < 6; s++) {
          float aa = s * (TWO_PI_F / 6.0f) + r.range(-0.2f, 0.2f);
          vec3 tip = tp + vec3(std::cos(aa) * 0.45f, r.range(-0.05f, 0.2f), std::sin(aa) * 0.45f);
          vec3 sd(-std::sin(aa) * 0.05f, 0, std::cos(aa) * 0.05f);
          b.tri2(tp + sd, tp - sd, tip, uc, 0.5f, 0.5f, 0.65f);
        }
      }
    }
  }
  // sun-bleached rocks
  vec3 rockC = b.bw[BI_DESERT] > 0.4f ? vec3(0.70f, 0.50f, 0.34f) : vec3(0.58f, 0.52f, 0.42f);
  for (int i = 0; i < 7; i++) {
    float a = r.range(0, TWO_PI_F), d = WR * r.range(0.95f, 1.5f);
    float x = std::cos(a) * d, z = std::sin(a) * d;
    float sz = r.range(0.35f, 1.1f);
    b.rock(vec3(x, b.ground(x, z) + sz * 0.1f, z), vec3(sz, sz * 0.6f, sz * 0.85f), sz > 0.7f ? 1 : 0, rockC, vec3(-1));
    if (sz > 0.7f) b.collider(x, z, sz * 0.9f);
  }
  float fa = r.range(0, TWO_PI_F);
  b.spawn(CR_RUNNER, std::cos(fa) * (WR + 6.0f), std::sin(fa) * (WR + 6.0f), 3);
  b.spawn(CR_LIZARD, std::cos(fa + 2.5f) * (WR + 3.0f), std::sin(fa + 2.5f) * (WR + 3.0f), 2);
  b.spawn(CR_DRAGONFLY, 0.0f, 0.0f, 2);
  b.spawn(CR_FROG, std::cos(fa + 4.0f) * shore, std::sin(fa + 4.0f) * shore, 2);
  if (b.bw[BI_DESERT] > 0.5f) b.spawn(CR_SAILBACK, std::cos(fa + 1.2f) * (WR + 8.0f), std::sin(fa + 1.2f) * (WR + 8.0f), 1);
}

// ================================================================= TEMPLE
const vec3 C_TEMPLE(0.56f, 0.54f, 0.46f);
const vec3 C_JMOSS(0.22f, 0.34f, 0.12f);

void buildTemple(Builder& b) {
  Rng& r = b.r;
  TempleDims T = templeDims(b.s.seed);
  float top = T.top();
  // collapsed corner (index 0..3: +x+z, -x+z, -x-z, +x-z) and its extent
  int cc = r.irange(0, 3);
  float csx = (cc == 0 || cc == 3) ? 1.0f : -1.0f, csz = (cc < 2) ? 1.0f : -1.0f;
  float collapse = r.range(3.0f, 5.0f);
  std::vector<vec3> rubbleAt;
  // terrace facing walls
  for (int i = 0; i < T.tiers; i++) {
    float e = T.edge(i);
    float y0 = i * T.tierH, y1 = (i + 1) * T.tierH;
    int courses = i < 2 ? 2 : 1;
    for (int w = 0; w < 4; w++) {
      vec3 A, N;
      switch (w) {
        case 0: A = vec3(1, 0, 0); N = vec3(0, 0, 1); break;
        case 1: A = vec3(0, 0, -1); N = vec3(1, 0, 0); break;
        case 2: A = vec3(-1, 0, 0); N = vec3(0, 0, -1); break;
        default: A = vec3(0, 0, 1); N = vec3(-1, 0, 0); break;
      }
      float len = 2.0f * (e + 0.4f);
      int nb = (int)(len / 2.5f + 0.5f);
      float bl = len / nb;
      for (int k = 0; k < nb; k++) {
        float t = -len * 0.5f + (k + 0.5f) * bl;
        vec3 p = A * t + N * (e - 0.5f);
        if (w == 0 && std::fabs(t) < T.stairHalf + 0.2f) continue;  // the stairway
        float cornerD = std::fabs(p.x - csx * e) + std::fabs(p.z - csz * e);
        bool inCollapse = cornerD < collapse + (T.tiers - i) * 0.6f && i > 0;
        for (int c = 0; c < courses; c++) {
          float ya = lerpf(y0, y1, (float)c / courses) - (c == 0 ? 0.35f : 0.0f);
          float yb = lerpf(y0, y1, (float)(c + 1) / courses) + (c == courses - 1 ? 0.12f : 0.0f);
          if (inCollapse && (c == courses - 1 || r.uniform() < 0.6f)) {
            if (r.uniform() < 0.5f) rubbleAt.push_back(p + N * r.range(1.0f, 3.0f));
            continue;
          }
          if (r.uniform() < 0.05f) {  // a single fallen block
            rubbleAt.push_back(p + N * r.range(1.5f, 3.5f));
            continue;
          }
          float yaw = r.range(-0.03f, 0.03f);
          vec3 A2 = normalize(A + N * yaw), N2 = normalize(N - A * yaw);
          float shift = (c & 1) ? bl * 0.25f : 0.0f;
          vec3 ctr = p + A * shift + N * r.range(-0.06f, 0.06f) + vec3(0, (ya + yb) * 0.5f, 0);
          vec3 col = jit(r, C_TEMPLE, 0.07f);
          if (r.uniform() < 0.35f) col = lerp(col, C_JMOSS, r.range(0.15f, 0.4f));
          col = col * (0.85f + 0.15f * (float)i / T.tiers);
          b.box(ctr, A2, vec3(0, 1, 0), N2, vec3(bl * 0.5f - 0.03f, (yb - ya) * 0.5f, 0.9f), 0.07f, col, C_JMOSS, 0.05f,
                false);
        }
      }
    }
  }
  // stairway: steps resting on the terrain ramp, between two sloping cheek walls
  {
    int ns = (int)(top / 0.48f + 0.5f);
    float sh = top / ns, run = sh / T.stairSlope;
    for (int k = 0; k < ns; k++) {
      float yt = (k + 1) * sh;
      float zb = T.topEdge() + (top - yt) / T.stairSlope;
      bool broken = r.uniform() < 0.12f;
      float ytop = broken ? yt - sh * r.range(0.4f, 0.9f) : yt;
      vec3 col = jit(r, C_TEMPLE * 1.04f, 0.06f);
      vec3 ctr(r.range(-0.04f, 0.04f), (ytop + yt - sh - 0.35f) * 0.5f, zb + run * 0.5f - 0.05f);
      b.box(ctr, vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1),
            vec3(T.stairHalf - (broken ? r.range(0.2f, 0.8f) : 0.0f), (ytop - (yt - sh - 0.35f)) * 0.5f, run * 0.5f + 0.08f),
            0.05f, col, C_JMOSS, 0.05f, false);
    }
    float run2 = top / T.stairSlope;
    for (int s = -1; s <= 1; s += 2) {
      vec3 a(s * (T.stairHalf + 0.35f), top + 0.25f, T.topEdge() - 0.3f), c(s * (T.stairHalf + 0.35f), 0.25f,
                                                                               T.topEdge() + run2 + 0.3f);
      vec3 mid = (a + c) * 0.5f - vec3(0, 0.35f, 0);
      vec3 dir = normalize(c - a);
      vec3 up = normalize(cross(dir, vec3(1, 0, 0)));
      if (up.y < 0) up = -up;
      b.box(mid, vec3(1, 0, 0), up, dir, vec3(0.38f, 0.75f, length(c - a) * 0.5f), 0.04f, jit(r, C_TEMPLE * 0.95f, 0.05f),
            C_JMOSS, 0.05f, false);
    }
  }
  // shrine on the top platform: three walls, a doorway with a cracked lintel, no roof
  {
    float e = T.topEdge();
    float hw = e - 1.6f, hd = e - 1.9f, wh = r.range(2.2f, 2.8f), th = 0.35f;
    float y0 = top - 0.1f;
    vec3 stone = C_TEMPLE * 0.98f;
    b.box(vec3(0, y0 + wh * 0.5f, -hd), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(hw, wh * 0.5f, th), 0.05f,
          jit(r, stone, 0.05f), C_JMOSS, 0.05f, false);
    for (int s = -1; s <= 1; s += 2) {
      float wh2 = wh * r.range(0.55f, 1.0f);
      b.box(vec3(s * hw, y0 + wh2 * 0.5f, 0), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(th, wh2 * 0.5f, hd), 0.05f,
            jit(r, stone, 0.05f), C_JMOSS, 0.05f, false);
      // door jambs
      float jx = s * (hw * 0.5f + 0.5f);
      b.box(vec3(jx, y0 + wh * 0.5f, hd), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1),
            vec3(hw * 0.5f - 0.5f, wh * 0.5f, th), 0.05f, jit(r, stone, 0.05f), C_JMOSS, 0.05f, false);
      b.collider(s * hw, 0, 0.6f);
    }
    // lintel, slipped on one side
    vec3 la(-hw * 0.5f - 0.3f, y0 + wh + 0.25f, hd), lb(hw * 0.5f + 0.3f, y0 + wh + r.range(-0.6f, 0.05f), hd);
    vec3 ld = normalize(lb - la);
    b.box((la + lb) * 0.5f, ld, normalize(cross(vec3(0, 0, 1), ld)), vec3(0, 0, 1), vec3(length(lb - la) * 0.5f, 0.25f, 0.4f),
          0.05f, jit(r, stone * 1.03f, 0.05f), C_JMOSS);
    b.collider(0, -hd, 0.6f);
    // altar block inside
    b.box(vec3(0, y0 + 0.45f, -hd * 0.3f), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(0.8f, 0.45f, 0.5f), 0.1f,
          jit(r, stone * 0.9f, 0.05f), C_JMOSS);
  }
  // strangler fig on one upper corner, roots draped over the terraces
  {
    int tc = (cc + 2) % 4;
    float sx = (tc == 0 || tc == 3) ? 1.0f : -1.0f, sz = (tc < 2) ? 1.0f : -1.0f;
    int ti = T.tiers - 2 > 0 ? T.tiers - 2 : 0;
    float e = T.edge(ti) - 0.9f;
    vec3 base(sx * e, (ti + 1) * T.tierH, sz * e);
    vec3 bark = jit(r, vec3(0.50f, 0.46f, 0.38f), 0.05f);
    float th = r.range(7.0f, 10.0f);
    vec3 tp = base + vec3(sx * 1.2f, th, sz * 1.2f);
    b.tube({base - vec3(0, 0.3f, 0), base + vec3(sx * 0.2f, th * 0.5f, sz * 0.4f), tp}, {0.55f, 0.4f, 0.25f}, 6, bark,
           bark * 1.05f, 0, 0.03f, true);
    for (int k = 0; k < 5; k++) {  // roots pouring down the walls
      float a = r.range(0, TWO_PI_F);
      vec3 d(std::cos(a), 0, std::sin(a));
      if (d.x * sx + d.z * sz < 0) d = -d;
      vec3 p0 = base + vec3(0, 0.3f, 0);
      vec3 p1 = p0 + d * 1.5f + vec3(0, -0.2f, 0);
      vec3 p2 = p1 + d * 0.7f + vec3(0, -T.tierH * 0.9f, 0);
      vec3 p3 = p2 + d * 0.9f + vec3(0, -T.tierH * 0.8f, 0);
      b.tube({p0, p1, p2, p3}, {0.16f, 0.12f, 0.09f, 0.05f}, 4, bark, bark * 0.9f, 0, 0, false);
    }
    vec3 leaf(0.20f, 0.36f, 0.12f), leaf2(0.26f, 0.42f, 0.14f);
    for (int k = 0; k < 4; k++) {
      float a = r.range(0, TWO_PI_F), dd = k ? r.range(2.0f, 3.5f) : 0.0f;
      float cs = r.range(2.8f, 3.8f);
      vec3 c = tp + vec3(std::cos(a) * dd, r.range(-1.0f, 0.8f), std::sin(a) * dd);
      b.blob(c, vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(cs, cs * 0.6f, cs), 1, k & 1 ? leaf : leaf2, 0.12f,
             0.25f, true, vec3(-1), 0.12f, 5.0f);
    }
  }
  // hanging vines and ferns on the ledges
  vec3 vineC(0.18f, 0.32f, 0.10f);
  for (int i = 0; i < 26; i++) {
    int ti = r.irange(0, T.tiers - 1);
    float e = T.edge(ti);
    int w = r.irange(0, 3);
    float t = r.range(-e, e);
    vec3 A = (w & 1) ? vec3(0, 0, 1) : vec3(1, 0, 0);
    vec3 N = (w == 0) ? vec3(0, 0, 1) : (w == 1 ? vec3(1, 0, 0) : (w == 2 ? vec3(0, 0, -1) : vec3(-1, 0, 0)));
    if (w == 0 && std::fabs(t) < T.stairHalf + 0.6f) continue;
    vec3 tp = A * t + N * (e + 0.45f) + vec3(0, (ti + 1) * T.tierH + 0.1f, 0);
    vine(b, tp, N, r.range(1.0f, T.tierH * 1.1f), jit(r, vineC, 0.12f));
  }
  for (int i = 0; i < 14; i++) {
    int ti = r.irange(0, T.tiers - 1);
    float e = T.edge(ti) - 0.8f;
    int w = r.irange(0, 3);
    float t = r.range(-e, e);
    vec3 A = (w & 1) ? vec3(0, 0, 1) : vec3(1, 0, 0);
    vec3 N = (w == 0) ? vec3(0, 0, 1) : (w == 1 ? vec3(1, 0, 0) : (w == 2 ? vec3(0, 0, -1) : vec3(-1, 0, 0)));
    if (w == 0 && std::fabs(t) < T.stairHalf + 0.8f) continue;
    vec3 p = A * t + N * e + vec3(0, (ti + 1) * T.tierH + 0.12f, 0);
    fernAt(b, p, r.range(0.8f, 1.2f), vec3(0.26f, 0.44f, 0.15f));
  }
  // rubble from the collapsed corner and fallen blocks
  {
    vec3 cp(csx * (T.base + 1.0f), 0, csz * (T.base + 1.0f));
    for (int i = 0; i < 6; i++) rubbleAt.push_back(cp + vec3(r.range(-2.5f, 2.5f), 0, r.range(-2.5f, 2.5f)));
  }
  for (size_t i = 0; i < rubbleAt.size() && i < 24; i++) {
    vec3 p = rubbleAt[i];
    float yaw = r.range(0, TWO_PI_F);
    vec3 A(std::cos(yaw), 0, std::sin(yaw));
    vec3 up = normalize(vec3(r.range(-0.4f, 0.4f), 1, r.range(-0.4f, 0.4f)));
    vec3 ax, az;
    basisFromUp(up, A, ax, az);
    vec3 h(r.range(0.6f, 1.1f), r.range(0.35f, 0.6f), r.range(0.45f, 0.8f));
    float g = b.gmin(p.x, p.z, 0.7f);
    vec3 col = lerp(jit(r, C_TEMPLE, 0.07f), C_JMOSS, r.range(0.1f, 0.4f));
    b.box(vec3(p.x, g + h.y * 0.5f, p.z), ax, up, az, h, 0.12f, col, C_JMOSS, 0.06f, false);
    if (h.x > 0.8f && g < 1.0f) b.collider(p.x, p.z, h.x * 0.8f);
  }
  // stelae in front of the stairway (some leaning, one fallen and broken)
  float sf = T.stairFoot();
  int nst = r.irange(3, 4);
  for (int i = 0; i < nst; i++) {
    float x = (i - (nst - 1) * 0.5f) * r.range(3.2f, 3.8f);
    if (std::fabs(x) < 1.5f) x += x < 0 ? -1.8f : 1.8f;
    float z = sf + r.range(3.5f, 5.5f);
    float h = r.range(2.4f, 3.3f);
    vec3 col = jit(r, C_TEMPLE * 0.92f, 0.06f);
    float g = b.gmin(x, z, 0.6f);
    if (i == 1 && r.uniform() < 0.7f) {  // fallen in two pieces
      float yaw = r.range(-0.6f, 0.6f);
      vec3 d(std::sin(yaw), 0, std::cos(yaw));
      vec3 c1 = vec3(x, g + 0.25f, z) + d * (h * 0.3f), c2 = vec3(x, g + 0.2f, z) + d * (h * 0.82f) + vec3(0.3f, 0, 0);
      b.box(c1, vec3(d.z, 0, -d.x), vec3(0, 1, 0), d, vec3(0.5f, 0.24f, h * 0.3f), 0.06f, col, C_JMOSS);
      b.box(c2, vec3(d.z, 0, -d.x), vec3(0, 1, 0), d, vec3(0.48f, 0.23f, h * 0.18f), 0.08f, col * 0.95f, C_JMOSS);
      continue;
    }
    vec3 up = normalize(vec3(r.range(-0.1f, 0.1f), 1, r.range(-0.12f, 0.12f)));
    vec3 ax, az;
    basisFromUp(up, vec3(1, 0, 0), ax, az);
    b.box(vec3(x, g, z) + up * (h * 0.5f - 0.3f), ax, up, az, vec3(0.5f, h * 0.5f, 0.24f), 0.04f, col, C_JMOSS);
    // carved relief: a few raised panels on the face towards the stairs
    for (int k = 0; k < 3; k++) {
      vec3 pc = vec3(x, g, z) + up * (0.6f + k * h * 0.27f) - az * 0.26f;
      b.box(pc, ax, up, az, vec3(0.34f - 0.05f * (k & 1), 0.1f, 0.04f), 0.02f, col * 0.82f, vec3(-1), 0.04f, false);
    }
    // round altar stone in front
    if (i == 0) {
      float ax2 = x, az2 = z - 1.6f;
      float gg = b.ground(ax2, az2);
      std::vector<std::vector<vec3>> rings(2, std::vector<vec3>(10));
      for (int l = 0; l < 2; l++)
        for (int k = 0; k < 10; k++) {
          float a = k * (TWO_PI_F / 10.0f);
          rings[l][k] = vec3(ax2 + std::cos(a) * 0.75f, gg - 0.1f + l * 0.55f, az2 + std::sin(a) * 0.75f);
        }
      b.loft(rings, col * 0.9f, col, C_JMOSS, 0.04f, true, false);
      b.collider(ax2, az2, 0.8f);
    }
    b.collider(x, z, 0.6f);
  }
  // undergrowth on the plaza
  for (int i = 0; i < 9; i++) {
    float a = r.range(0, TWO_PI_F), d = r.range(T.base + 1.5f, T.base + 6.0f);
    float x = std::cos(a) * d, z = std::sin(a) * d;
    if (z > T.topEdge() && std::fabs(x) < T.stairHalf + 1.0f) continue;
    b.fern(x, z, r.range(1.0f, 1.5f), vec3(0.24f, 0.44f, 0.14f));
  }
  b.spawn(CR_COMPY, 4.0f, sf + 6.0f, 3);
  b.spawn(CR_LIZARD, -T.base - 3.0f, 0.0f, 2);
  b.spawn(CR_BIRD, 0.0f, 0.0f, 4);
}

// ================================================================= CAIRNS
void cairnStack(Builder& b, float x, float z, float H, vec3 col) {
  Rng& r = b.r;
  float g = b.gmin(x, z, 0.8f);
  float y = g - 0.15f;
  float rad = r.range(0.75f, 0.95f);
  float ox = 0, oz = 0;
  while (y < g + H - 0.3f) {
    float t = (y - g) / H;
    float rr = rad * (1.0f - 0.6f * t) * r.range(0.9f, 1.1f);
    float hh = rr * r.range(0.38f, 0.55f);
    ox += r.range(-0.06f, 0.06f);
    oz += r.range(-0.06f, 0.06f);
    vec3 c = jit(r, col, 0.07f);
    if (r.uniform() < 0.3f) c = lerp(c, C_LICHEN, 0.35f);
    b.rock(vec3(x + ox, y + hh * 0.8f, z + oz), vec3(rr, hh, rr * r.range(0.75f, 0.95f)), 0, c, C_LICHEN);
    y += hh * 1.45f;
  }
  // slender capstone standing upright
  float ch = r.range(0.45f, 0.8f);
  b.rock(vec3(x + ox, y + ch * 0.55f, z + oz), vec3(0.18f, ch, 0.14f), 0, jit(r, col * 1.05f, 0.05f), C_LICHEN);
  b.collider(x, z, rad + 0.1f);
}

void buildCairns(Builder& b) {
  Rng& r = b.r;
  vec3 stone = b.bw[BI_CONIFER] > 0.5f ? vec3(0.45f, 0.44f, 0.41f) : vec3(0.52f, 0.51f, 0.49f);
  // a short line of cairns along local x
  int nc = r.irange(3, 4);
  float tallest = 0.0f;
  int ti = 0;
  float cxs[4], czs[4];
  for (int i = 0; i < nc; i++) {
    float x = -6.0f + i * r.range(3.6f, 4.6f), z = 4.0f + r.range(-1.2f, 1.2f);
    float H = i == 1 ? r.range(2.8f, 3.6f) : r.range(1.6f, 2.8f);
    cairnStack(b, x, z, H, stone);
    cxs[i] = x; czs[i] = z;
    if (H > tallest) { tallest = H; ti = i; }
  }
  // horned skull on top of the tallest
  {
    float x = cxs[ti], z = czs[ti];
    float y = b.gmin(x, z, 0.8f) + tallest + 0.25f;
    vec3 bone = C_BONE_OLD;
    b.blob(vec3(x, y, z + 0.1f), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(0.17f, 0.15f, 0.26f), 1, bone, 0.06f, 0.1f,
           false);
    for (int s = -1; s <= 1; s += 2) {
      vec3 h0(x + s * 0.1f, y + 0.12f, z - 0.02f);
      b.tube({h0, h0 + vec3(s * 0.12f, 0.3f, -0.15f), h0 + vec3(s * 0.25f, 0.4f, -0.5f), h0 + vec3(s * 0.3f, 0.22f, -0.75f)},
             {0.06f, 0.05f, 0.035f, 0.01f}, 5, vec3(0.42f, 0.38f, 0.30f), vec3(0.30f, 0.27f, 0.22f), 0, 0, true);
    }
  }
  // ruined dry-stone shelter: low circular wall, doorway, no roof
  {
    float sx = r.range(-3.0f, 0.0f), sz = -r.range(4.5f, 6.0f);
    float R = r.range(2.5f, 3.1f);
    float door = r.range(0, TWO_PI_F);
    float broken = door + r.range(1.6f, 4.6f);
    int per = (int)(TWO_PI_F * R / 0.62f);
    for (int c = 0; c < 3; c++) {
      for (int k = 0; k < per; k++) {
        float a = (k + 0.5f * (c & 1)) * (TWO_PI_F / per);
        float dd = std::fabs(std::remainder(a - door, TWO_PI_F));
        if (dd < 0.38f) continue;
        float db = std::fabs(std::remainder(a - broken, TWO_PI_F));
        if (db < 0.8f && c + 1 > (int)(db * 3.0f)) continue;  // collapsed stretch
        if (c == 2 && r.uniform() < 0.3f) continue;
        vec3 rad(std::cos(a), 0, std::sin(a)), tan(-rad.z, 0, rad.x);
        float x = sx + rad.x * R, z = sz + rad.z * R;
        float g = b.ground(x, z);
        float y = g + 0.12f + c * 0.34f;
        vec3 col = jit(r, stone, 0.08f);
        if (r.uniform() < 0.25f) col = lerp(col, C_LICHEN, 0.4f);
        vec3 up = normalize(vec3(r.range(-0.08f, 0.08f), 1, r.range(-0.08f, 0.08f)));
        b.box(vec3(x, y, z), tan, up, rad, vec3(0.33f, 0.17f, 0.28f), 0.18f, col, C_LICHEN, 0.05f, false);
      }
    }
    for (int k = 0; k < 14; k++) {
      float a = k * (TWO_PI_F / 14.0f);
      if (std::fabs(std::remainder(a - door, TWO_PI_F)) < 0.35f) continue;
      b.collider(sx + std::cos(a) * R, sz + std::sin(a) * R, 0.45f);
    }
    // fallen stones of the broken stretch
    for (int k = 0; k < 6; k++) {
      float a = broken + r.range(-0.7f, 0.7f), d = R + r.range(0.4f, 1.4f);
      float x = sx + std::cos(a) * d, z = sz + std::sin(a) * d;
      float sz2 = r.range(0.22f, 0.38f);
      b.rock(vec3(x, b.ground(x, z) + sz2 * 0.3f, z), vec3(sz2 * 1.2f, sz2 * 0.6f, sz2), 0, jit(r, stone, 0.08f), C_LICHEN);
    }
    // old hearth
    float hx = sx + r.range(-0.4f, 0.4f), hz = sz + r.range(-0.4f, 0.4f);
    for (int k = 0; k < 7; k++) {
      float a = k * (TWO_PI_F / 7.0f);
      float x = hx + std::cos(a) * 0.5f, z = hz + std::sin(a) * 0.5f;
      b.rock(vec3(x, b.ground(x, z) + 0.05f, z), vec3(0.16f, 0.11f, 0.14f), 0, jit(r, stone * 0.8f, 0.1f));
    }
    b.blob(b.onGround(hx, hz, -0.02f), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(0.35f, 0.06f, 0.35f), 0,
           vec3(0.10f, 0.09f, 0.08f), 0.2f, 0.2f, false);
  }
  // weathered poles with a crossbar and dangling cords
  {
    float px = r.range(4.0f, 7.0f), pz = -r.range(2.0f, 5.0f);
    vec3 wood = vec3(0.50f, 0.46f, 0.40f);  // grey, sun-bleached
    vec3 f0 = b.onGround(px, pz, -0.3f), f1 = b.onGround(px + 1.8f, pz + 0.3f, -0.3f);
    vec3 t0 = f0 + vec3(r.range(-0.2f, 0.2f), r.range(2.6f, 3.0f), r.range(-0.2f, 0.2f));
    vec3 t1 = f1 + vec3(r.range(-0.3f, 0.1f), r.range(2.0f, 2.6f), r.range(-0.2f, 0.2f));
    b.tube({f0, t0}, {0.08f, 0.06f}, 5, wood * 0.9f, wood, 0, 0, true);
    b.tube({f1, t1}, {0.08f, 0.06f}, 5, wood * 0.9f, wood, 0, 0, true);
    vec3 cb0 = t0 + (f0 - t0) * 0.08f - vec3(0.2f, 0, 0), cb1 = t1 + (f1 - t1) * 0.06f + vec3(0.25f, 0, 0);
    b.tube({cb0, cb1}, {0.05f, 0.05f}, 4, wood, wood * 0.95f, 0, 0, true, true);
    for (int k = 0; k < 3; k++) {
      vec3 a = lerp(cb0, cb1, 0.25f + 0.25f * k);
      float len = r.range(0.6f, 1.1f);
      vec3 e = a + vec3(0, -len, 0);
      b.quad2(a - vec3(0.02f, 0, 0), a + vec3(0.02f, 0, 0), e + vec3(0.02f, 0, 0), e - vec3(0.02f, 0, 0),
              vec3(0.40f, 0.30f, 0.20f), 0.0f, 0.0f, 0.5f, 0.5f);
      b.blob(e, vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(0.07f, 0.09f, 0.05f), 0, k == 1 ? C_BONE : stone, 0.1f,
             0.1f, false, vec3(-1), 0.5f, 0.1f);
    }
    b.collider(px, pz, 0.25f);
    b.collider(px + 1.8f, pz + 0.3f, 0.25f);
  }
  // scattered stones and alpine tufts
  for (int i = 0; i < 10; i++) {
    float a = r.range(0, TWO_PI_F), d = r.range(3.0f, 11.0f);
    float x = std::cos(a) * d, z = std::sin(a) * d;
    float sz = r.range(0.2f, 0.55f);
    b.rock(vec3(x, b.ground(x, z) + sz * 0.15f, z), vec3(sz, sz * 0.6f, sz * 0.8f), 0, jit(r, stone, 0.08f), C_LICHEN);
  }
  for (int i = 0; i < 12; i++) {
    float a = r.range(0, TWO_PI_F), d = r.range(1.5f, 10.0f);
    tuft(b, std::cos(a) * d, std::sin(a) * d, 6, 0.2f, 0.45f, vec3(0.38f, 0.40f, 0.22f), vec3(0.70f, 0.66f, 0.42f));
  }
  if (b.bw[BI_TUNDRA] > 0.5f) b.spawn(CR_MAMMOTH, 14.0f, 10.0f, 2);
  else b.spawn(CR_IBEX, 8.0f, 8.0f, 3);
  b.spawn(CR_HOPPER, -6.0f, -8.0f, 2);
}

// ================================================================= SUNKEN RUINS
void buildSunkenRuins(Builder& b) {
  Rng& r = b.r;
  size_t start = b.m.v.size();
  float wy = b.s.waterY - b.s.y;  // water surface (site-local), ~1 m above the lagoon floor
  // colonnade: two rows of columns, some still carrying architrave beams
  int nPer = r.irange(4, 5);
  float sp = r.range(2.6f, 3.0f), rowZ = r.range(2.8f, 3.4f);
  float x0 = -(nPer - 1) * sp * 0.5f;
  float colH = r.range(4.2f, 5.2f), rad = 0.4f;
  std::vector<int> intact(2 * nPer, 0);
  for (int row = 0; row < 2; row++)
    for (int i = 0; i < nPer; i++) {
      float x = x0 + i * sp + r.range(-0.1f, 0.1f), z = (row ? rowZ : -rowZ) + r.range(-0.1f, 0.1f);
      float u = r.uniform();
      if (u < 0.45f) {
        column(b, x, z, colH, rad, true);
        intact[row * nPer + i] = 1;
      } else if (u < 0.75f) {
        column(b, x, z, r.range(1.4f, colH * 0.7f), rad, false);
      } else if (u < 0.9f) {
        fallenColumn(b, x, z, r.range(0, TWO_PI_F), rad * 0.95f, r.irange(2, 4));
      } else {
        float g = b.gmin(x, z, 0.6f);
        b.box(vec3(x, g + 0.05f, z), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(0.62f, 0.3f, 0.62f), 0.08f,
              C_STONE_CUT * 0.92f, C_MOSS);
      }
    }
  for (int row = 0; row < 2; row++)
    for (int i = 0; i + 1 < nPer; i++) {
      if (!intact[row * nPer + i] || !intact[row * nPer + i + 1]) continue;
      float z = row ? rowZ : -rowZ;
      float xa = x0 + i * sp, xb = xa + sp;
      float ga = b.gmin(xa, z, 0.7f), gb = b.gmin(xb, z, 0.7f);
      float ya = ga + 0.35f + colH + 0.36f + 0.22f, yb = gb + 0.35f + colH + 0.36f + 0.22f;
      vec3 a(xa - 0.5f, ya, z), c(xb + 0.5f, yb, z);
      vec3 d = normalize(c - a);
      b.box((a + c) * 0.5f, d, normalize(cross(vec3(0, 0, 1), d)), vec3(0, 0, 1), vec3(length(c - a) * 0.5f, 0.24f, 0.42f),
            0.05f, jit(r, C_STONE_CUT, 0.05f), C_MOSS);
    }
  // a monumental gateway half drowned at the end of the colonnade
  {
    float gx = x0 + (nPer - 1) * sp + r.range(4.5f, 6.0f);
    float ph = r.range(5.0f, 6.0f);
    for (int s = -1; s <= 1; s += 2) {
      float z = s * 1.9f;
      float g = b.gmin(gx, z, 0.8f);
      vec3 up = normalize(vec3(r.range(-0.04f, 0.04f), 1, r.range(-0.03f, 0.03f)));
      b.box(vec3(gx, g + ph * 0.5f - 0.3f, z), vec3(1, 0, 0), up, vec3(0, 0, 1), vec3(0.65f, ph * 0.5f, 0.65f), 0.05f,
            jit(r, C_STONE_CUT * 0.96f, 0.05f), C_MOSS);
      b.collider(gx, z, 0.85f);
    }
    float gy = b.gmin(gx, 0, 2.0f) + ph - 0.3f;
    b.box(vec3(gx, gy + 0.4f, 0), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(0.8f, 0.4f, 3.1f), 0.05f,
          jit(r, C_STONE_CUT, 0.05f), C_MOSS);
  }
  // collapsed back wall rising from the water
  {
    float wz = -rowZ - r.range(4.0f, 5.5f);
    float L = (nPer - 1) * sp + 3.0f;
    int nb = (int)(L / 1.5f);
    float bl = L / nb;
    float hcur = r.range(1.0f, 2.5f);
    for (int k = 0; k < nb; k++) {
      float x = -L * 0.5f + (k + 0.5f) * bl;
      hcur = clampf(hcur + r.range(-0.9f, 0.9f), 0.2f, 3.6f);
      if (k == nb / 2) hcur = 0.3f;  // breach
      float g = b.gmin(x, wz, 0.6f);
      float y = g - 0.3f;
      int course = 0;
      while (y < g + hcur) {
        float bh = r.range(0.5f, 0.65f);
        float shift = (course & 1) ? 0.2f : -0.2f;
        vec3 col = jit(r, C_STONE_CUT, 0.06f);
        b.box(vec3(x + shift, y + bh * 0.5f, wz + r.range(-0.06f, 0.06f)), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1),
              vec3(bl * 0.5f - 0.03f, bh * 0.5f, 0.42f), 0.08f, col, C_MOSS, 0.05f, false);
        y += bh;
        course++;
      }
      if (hcur > 0.5f) b.collider(x, wz, 0.75f);
    }
    // blocks fallen into the lagoon
    for (int i = 0; i < 6; i++) {
      float x = r.range(-L * 0.5f, L * 0.5f), z = wz + r.range(0.8f, 2.8f);
      float yaw = r.range(0, TWO_PI_F);
      vec3 A(std::cos(yaw), 0, std::sin(yaw));
      vec3 up = normalize(vec3(r.range(-0.4f, 0.4f), 1, r.range(-0.4f, 0.4f)));
      vec3 ax, az;
      basisFromUp(up, A, ax, az);
      float g = b.gmin(x, z, 0.5f);
      b.box(vec3(x, g + 0.15f, z), ax, up, az, vec3(r.range(0.4f, 0.7f), r.range(0.25f, 0.35f), r.range(0.3f, 0.42f)), 0.1f,
            jit(r, C_STONE_CUT, 0.06f), C_MOSS);
    }
  }
  // broad steps descending into the water on the open side
  {
    float sx = x0 - r.range(3.5f, 4.5f);
    for (int k = 0; k < 4; k++) {
      float x = sx - k * 0.8f;
      float yt = wy + 0.35f - k * 0.32f;
      float g = b.gmin(x, 0, 1.0f);
      if (yt < g + 0.1f) break;
      b.box(vec3(x, (yt + g - 0.3f) * 0.5f, r.range(-0.1f, 0.1f)), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1),
            vec3(0.45f, (yt - g + 0.3f) * 0.5f, 3.0f - k * 0.2f), 0.06f, jit(r, C_STONE_CUT, 0.05f), C_MOSS, 0.05f, false);
    }
  }
  waterStain(b, start, wy);
  // water plants
  for (int i = 0; i < 3; i++) lilyPads(b, r.range(-8.0f, 8.0f), r.range(-8.0f, 8.0f), 2.0f, wy, 6, 14.0f);
  for (int i = 0; i < 9; i++) {
    float a = r.range(0, TWO_PI_F), d = r.range(8.0f, 15.0f);
    float x = std::cos(a) * d, z = std::sin(a) * d;
    vec3 p = b.onGround(x, z);
    if (p.y < wy - 0.8f) continue;
    reeds(b, p, 11, 2.0f);
  }
  for (int i = 0; i < 3; i++) {
    float a = r.range(0, TWO_PI_F), d = r.range(6.0f, 12.0f);
    vec3 p = b.onGround(std::cos(a) * d, std::sin(a) * d);
    for (int k = 0; k < 5; k++) {
      vec3 bs = p + vec3(r.range(-0.4f, 0.4f), -0.1f, r.range(-0.4f, 0.4f));
      float hh = r.range(0.9f, 1.6f) + (wy - p.y > 0 ? wy - p.y : 0.0f);
      b.tube({bs, bs + vec3(r.range(-0.1f, 0.1f), hh, r.range(-0.1f, 0.1f))}, {0.035f, 0.012f}, 4, vec3(0.32f, 0.42f, 0.18f),
             vec3(0.44f, 0.56f, 0.24f), 0, 0.8f, true);
    }
  }
  b.spawn(CR_FROG, 6.0f, 6.0f, 4);
  b.spawn(CR_DRAGONFLY, 0.0f, 0.0f, 3);
  b.spawn(CR_CROC, -10.0f, 4.0f, 1);
}

// ================================================================= DOLMEN
void slab(Builder& b, vec3 base, vec3 along, float len, float thick, float h, float lean, vec3 col) {
  vec3 side = normalize(cross(vec3(0, 1, 0), along));
  vec3 up = normalize(vec3(0, 1, 0) + side * lean);
  vec3 ax, az;
  basisFromUp(up, along, ax, az);
  b.box(base + up * (h * 0.5f - 0.4f), ax, up, az, vec3(len * 0.5f, h * 0.5f, thick * 0.5f), 0.16f, col, C_MOSS, 0.08f);
}

void buildDolmen(Builder& b) {
  Rng& r = b.r;
  vec3 stone = jit(r, vec3(0.50f, 0.49f, 0.45f), 0.05f);
  // chamber: two side slabs, a back slab, optional front post; capstone resting on them
  float hw = r.range(1.0f, 1.25f), cl = r.range(2.2f, 2.8f), h = r.range(1.9f, 2.3f);
  float g0 = b.gmin(0, 0, 2.0f);
  for (int s = -1; s <= 1; s += 2) {
    slab(b, vec3(s * hw, g0, 0.0f), vec3(0, 0, 1), cl, 0.5f, h + r.range(-0.15f, 0.1f), s * r.range(-0.12f, 0.03f),
         jit(r, stone, 0.06f));
    b.collider(s * hw, -cl * 0.25f, 0.45f);
    b.collider(s * hw, cl * 0.25f, 0.45f);
  }
  slab(b, vec3(0, g0, -cl * 0.5f - 0.1f), vec3(1, 0, 0), hw * 2.0f + 0.4f, 0.45f, h - 0.1f, r.range(-0.05f, 0.05f),
       jit(r, stone, 0.06f));
  b.collider(0, -cl * 0.5f - 0.1f, 0.6f);
  bool frontPost = r.uniform() < 0.5f;
  if (frontPost) {
    float px = (r.uniform() < 0.5f ? -1.0f : 1.0f) * (hw - 0.1f);
    slab(b, vec3(px, g0, cl * 0.5f + 0.2f), vec3(1, 0, 0), 0.7f, 0.45f, h - 0.2f, 0.0f, jit(r, stone, 0.06f));
    b.collider(px, cl * 0.5f + 0.2f, 0.4f);
  }
  {
    float tilt = r.range(0.04f, 0.12f) * (r.uniform() < 0.5f ? -1.0f : 1.0f);
    vec3 up = normalize(vec3(tilt, 1, r.range(-0.06f, 0.06f)));
    vec3 ax, az;
    basisFromUp(up, vec3(0, 0, 1), ax, az);
    float cw = hw + r.range(0.9f, 1.3f), cd = cl * 0.5f + r.range(0.6f, 1.1f), ct = r.range(0.38f, 0.5f);
    vec3 c(0, g0 + h - 0.35f + ct * 0.8f, r.range(-0.2f, 0.2f));
    b.blob(c, az, up, ax, vec3(cw, ct, cd), 1, jit(r, stone * 1.03f, 0.04f), 0.06f, 0.12f, false, C_LICHEN, 0.0f, 1.0f, 0.4f);
  }
  // kerb of small stones (remains of a mound)
  int nk = r.irange(9, 13);
  float kr = r.range(4.2f, 5.2f);
  for (int i = 0; i < nk; i++) {
    float a = (float)i / nk * TWO_PI_F + r.range(-0.1f, 0.1f);
    if (std::sin(a) > 0.8f) continue;  // open in front
    float x = std::cos(a) * kr, z = std::sin(a) * kr * 0.9f;
    float sz = r.range(0.3f, 0.55f);
    b.rock(vec3(x, b.ground(x, z) + sz * 0.25f, z), vec3(sz, sz * 0.7f, sz * 0.85f), 0, jit(r, stone, 0.07f));
  }
  // alignment of menhirs leading to the chamber, shrinking with distance
  int nm = r.irange(5, 7);
  float z = cl * 0.5f + r.range(4.5f, 5.5f);
  float drift = r.range(-0.15f, 0.15f);
  int fallen = r.irange(1, nm - 1);
  for (int i = 0; i < nm; i++) {
    int cnt = i < 2 ? 2 : 1;  // a pair of portal stones near the dolmen, then a single line
    for (int s = 0; s < cnt; s++) {
      float x = (cnt == 2 ? (s ? 1.7f : -1.7f) : 0.0f) + drift * z + r.range(-0.2f, 0.2f);
      float mh = lerpf(2.8f, 1.3f, (float)i / (nm - 1)) * r.range(0.85f, 1.1f);
      float w = r.range(0.7f, 1.0f), t = r.range(0.45f, 0.6f);
      vec3 col = jit(r, stone, 0.06f);
      if (i == fallen && s == 0) {
        vec3 up = normalize(vec3(r.range(-1.0f, 1.0f), 0.15f, r.range(0.2f, 1.0f)));
        vec3 sd = normalize(cross(up, vec3(0, 1, 0)));
        float g = b.gmin(x + up.x * mh * 0.5f, z + up.z * mh * 0.5f, mh * 0.4f);
        menhir(b, vec3(x, g + t * 0.3f, z) - up * 0.3f, up, sd, w, t, mh, col * 0.95f);
      } else {
        float g = b.gmin(x, z, w * 0.5f);
        vec3 up = normalize(vec3(r.range(-0.08f, 0.08f), 1, r.range(-0.08f, 0.08f)));
        menhir(b, vec3(x, g + 0.05f, z), up, vec3(1, 0, 0), w, t, mh, col);
        b.collider(x, z, w * 0.5f + 0.1f);
      }
    }
    z += r.range(2.2f, 2.8f);
  }
  // grass and a few flowers around the stones
  for (int i = 0; i < 14; i++) {
    float a = r.range(0, TWO_PI_F), d = r.range(1.5f, 7.0f);
    tuft(b, std::cos(a) * d, std::sin(a) * d, 6, 0.3f, 0.65f, vec3(0.30f, 0.42f, 0.18f), vec3(0.58f, 0.66f, 0.32f));
  }
  b.spawn(CR_HOPPER, 4.0f, 8.0f, 2);
  b.spawn(CR_PROTO, -10.0f, 12.0f, 4);
}


void pole(Builder& b, vec3 a, vec3 c, float rad, vec3 col = C_POLE);

// tipi that has fallen in: poles strewn on the ground, a low tripod still standing, hide slumped in the middle
void collapsedTipi(Builder& b, float cx, float cz) {
  Rng& r = b.r;
  float Rt = r.range(1.8f, 2.2f);
  float a0 = r.range(0, TWO_PI_F);
  for (int i = 0; i < 6; i++) {
    float a = a0 + i * (TWO_PI_F / 6.0f) + r.range(-0.3f, 0.3f);
    vec3 foot = b.onGround(cx + std::cos(a) * Rt, cz + std::sin(a) * Rt, 0.06f);
    float fa = a + PI + r.range(-0.6f, 0.6f);
    vec3 end(foot.x + std::cos(fa) * 4.2f, 0, foot.z + std::sin(fa) * 4.2f);
    end.y = b.ground(end.x, end.z) + 0.06f + (i < 2 ? 0.25f : 0.0f);
    pole(b, foot, end, 0.055f);
  }
  vec3 apex(cx + r.range(-0.3f, 0.3f), b.ground(cx, cz) + r.range(1.6f, 2.2f), cz + r.range(-0.3f, 0.3f));
  for (int i = 0; i < 3; i++) {
    float a = a0 + 0.5f + i * (TWO_PI_F / 3.0f);
    vec3 foot = b.onGround(cx + std::cos(a) * Rt * 0.8f, cz + std::sin(a) * Rt * 0.8f, -0.1f);
    pole(b, foot, foot + (apex - foot) * 1.25f, 0.055f);
  }
  vec3 col = jit(r, C_HIDE, 0.06f) * 0.9f;
  const int N = 4;
  vec3 gp[N + 1][N + 1];
  for (int i = 0; i <= N; i++)
    for (int j = 0; j <= N; j++) {
      float u = (float)i / N * 2.0f - 1.0f, v = (float)j / N * 2.0f - 1.0f;
      float x = cx + u * 1.6f + r.range(-0.1f, 0.1f), z = cz + v * 1.4f + r.range(-0.1f, 0.1f);
      float bump = (1.0f - u * u) * (1.0f - v * v);
      gp[i][j] = vec3(x, b.ground(x, z) + 0.06f + bump * r.range(0.3f, 0.9f), z);
    }
  for (int i = 0; i < N; i++)
    for (int j = 0; j < N; j++) {
      if ((i == 0 || j == 0 || i == N - 1 || j == N - 1) && r.uniform() < 0.3f) continue;
      b.quad2(gp[i][j], gp[i + 1][j], gp[i + 1][j + 1], gp[i][j + 1], col * r.range(0.88f, 1.02f), 0, 0, 0, 0);
    }
  b.collider(cx, cz, Rt * 0.7f);
}

// ================================================================= shared props for human sites
const vec3 C_ASH(0.17f, 0.16f, 0.15f);
const vec3 C_THATCH(0.56f, 0.48f, 0.29f);
const vec3 C_IVORY(0.86f, 0.80f, 0.66f);
const vec3 C_SHELL(0.80f, 0.76f, 0.70f);

// cold hearth: ring of stones around an ash bed with a few charred sticks
void hearth(Builder& b, float x, float z, float s) {
  Rng& r = b.r;
  int ns = 7 + (int)(3.0f * s);
  for (int i = 0; i < ns; i++) {
    float a = (float)i / ns * TWO_PI_F + r.range(-0.12f, 0.12f);
    float px = x + std::cos(a) * 0.95f * s, pz = z + std::sin(a) * 0.95f * s;
    float sz = r.range(0.18f, 0.28f) * (0.7f + 0.3f * s);
    if (r.uniform() < 0.12f) continue;  // a few stones kicked away
    b.rock(vec3(px, b.ground(px, pz) + sz * 0.15f, pz), vec3(sz, sz * 0.7f, sz * 0.85f), 0, jit(r, vec3(0.42f, 0.40f, 0.37f), 0.06f),
           vec3(-1));
  }
  const int NA = 9;
  vec3 c(x, b.ground(x, z) + 0.08f, z);
  std::vector<vec3> ring(NA);
  for (int i = 0; i < NA; i++) {
    float a = (float)i / NA * TWO_PI_F;
    float rr = r.range(0.6f, 0.78f) * s;
    ring[i] = b.onGround(x + std::cos(a) * rr, z + std::sin(a) * rr, 0.03f);
  }
  for (int i = 0; i < NA; i++) b.tri(ring[i], ring[(i + 1) % NA], c, c - vec3(0, 1, 0), jit(r, C_ASH, 0.15f), 0, 0, 0);
  int nst = r.irange(1, 3);
  for (int i = 0; i < nst; i++) {
    float a = r.range(0, TWO_PI_F);
    vec3 d(std::cos(a), 0, std::sin(a));
    vec3 p0 = c - d * (0.45f * s), p1 = vec3(x, c.y + r.range(0.04f, 0.2f), z) + d * (0.4f * s);
    b.tube({p0, p1}, {0.045f, 0.035f}, 4, vec3(0.09f, 0.08f, 0.07f), vec3(0.14f, 0.12f, 0.1f), 0, 0, true, true);
  }
}

// straight wooden pole between two points
void pole(Builder& b, vec3 a, vec3 c, float rad, vec3 col) {
  b.tube({a, c}, {rad, rad * 0.8f}, 4, jit(b.r, col, 0.08f), col * 0.85f, 0, 0, true, true, C_WOOD);
}

// plank / beam as a box between two points (width across, thickness up)
void plank(Builder& b, vec3 a, vec3 c, float w, float t, vec3 col) {
  vec3 d = c - a;
  float L = length(d);
  vec3 ax = d / (L > 1e-4f ? L : 1.0f);
  vec3 ref = std::fabs(ax.y) < 0.9f ? vec3(0, 1, 0) : vec3(1, 0, 0);
  vec3 az = normalize(cross(ax, ref)), ay = cross(az, ax);
  if (ay.y < 0) { ay = -ay; az = -az; }
  b.box((a + c) * 0.5f, ax, ay, az, vec3(L * 0.5f, t * 0.5f, w * 0.5f), 0.04f, jit(b.r, col, 0.08f), vec3(-1), 0.08f, false);
}

// hollowed log canoe; c = rim centre, upturned = hull up (lying keel up on the shore)
void dugout(Builder& b, vec3 c, float yaw, float len, bool upturned, float roll = 0.0f) {
  vec3 fx(std::cos(yaw), 0, std::sin(yaw)), fz(-fx.z, 0, fx.x);
  vec3 up = normalize(vec3(0, 1, 0) + fz * roll);
  fz = normalize(cross(up, fx)) * -1.0f;
  const int NL = 8, NA = 7;
  float W = b.r.range(0.32f, 0.4f), D = W * 0.95f;
  vec3 wood = jit(b.r, vec3(0.38f, 0.27f, 0.17f), 0.08f);
  std::vector<vec3> p(NL * NA), axis(NL);
  for (int l = 0; l < NL; l++) {
    float u = (float)l / (NL - 1) * 2.0f - 1.0f;
    float prof = 1.0f - u * u * u * u;
    float w = W * (0.18f + 0.82f * prof), d = D * (0.45f + 0.55f * prof);
    float rise = 0.1f * u * u;
    axis[l] = c + fx * (u * len * 0.5f) + up * (upturned ? -rise : rise);
    for (int k = 0; k < NA; k++) {
      float a = PI * (float)k / (NA - 1);
      float sx = std::cos(a) * w, sy = -std::sin(a) * d;
      if (upturned) sy = -sy;
      p[l * NA + k] = axis[l] + fz * sx + up * sy;
    }
  }
  for (int l = 0; l + 1 < NL; l++)
    for (int k = 0; k + 1 < NA; k++) {
      vec3 in = (axis[l] + axis[l + 1]) * 0.5f;
      vec3 col = wood * (0.9f + 0.1f * (float)((l + k) & 1));
      b.tri(p[l * NA + k], p[(l + 1) * NA + k], p[(l + 1) * NA + k + 1], in, col, 0, 0, 0);
      b.tri(p[l * NA + k], p[(l + 1) * NA + k + 1], p[l * NA + k + 1], in, col, 0, 0, 0);
    }
  for (int e = 0; e < 2; e++) {  // closed ends
    int l = e ? NL - 1 : 0;
    vec3 in = axis[l] + fx * (e ? -0.3f : 0.3f);
    for (int k = 0; k + 1 < NA; k++) b.tri(p[l * NA + k], p[l * NA + k + 1], axis[l], in, wood * 0.8f, 0, 0, 0);
  }
}

// curved ivory tusk from base along dir, curling upwards
void tusk(Builder& b, vec3 base, vec3 dir, float len, float curl, float rad) {
  std::vector<vec3> path;
  std::vector<float> radii;
  vec3 d = normalize(dir), p = base;
  for (int k = 0; k <= 5; k++) {
    path.push_back(p);
    radii.push_back(rad * (1.0f - 0.8f * k / 5.0f));
    d = normalize(d + vec3(0, curl, 0) * 0.35f);
    p += d * (len / 5.0f);
  }
  vec3 col = jit(b.r, C_IVORY, 0.04f);
  b.tube(path, radii, 6, col * 0.92f, col, 0, 0, true, false);
}

// ================================================================= FISHING CAMP (local +Z faces the water)
void fishRack(Builder& b, float x, float z, float yaw, bool broken) {
  Rng& r = b.r;
  vec3 d(std::cos(yaw), 0, std::sin(yaw)), n(-d.z, 0, d.x);
  float half = r.range(1.2f, 1.6f), H = r.range(1.6f, 1.9f);
  vec3 tops[2];
  for (int e = 0; e < 2; e++) {
    float s = e ? 1.0f : -1.0f;
    vec3 c = vec3(x, 0, z) + d * (s * half);
    float g = b.ground(c.x, c.z);
    tops[e] = vec3(c.x, g + H, c.z);
    if (broken && e == 1) tops[e].y = b.ground(c.x, c.z) + 0.15f;  // this end collapsed
    for (int f = -1; f <= 1; f += 2) {  // A-frame legs crossing at the top
      vec3 foot = b.onGround(c.x + n.x * 0.55f * f, c.z + n.z * 0.55f * f, -0.15f);
      if (broken && e == 1) foot = b.onGround(c.x + n.x * 0.9f * f + d.x * 0.6f, c.z + n.z * 0.9f * f + d.z * 0.6f, 0.05f);
      vec3 end = foot + (tops[e] - foot) * 1.18f;
      if (broken && e == 1) end = foot + vec3(d.x, 0.08f, d.z) * 1.6f;
      pole(b, foot, end, 0.045f);
    }
  }
  vec3 a = tops[0] + vec3(0, 0.03f, 0) - d * 0.25f, c = tops[1] + vec3(0, 0.03f, 0) + d * 0.25f;
  pole(b, a, c, 0.04f);
  // hanging fish (split and dried), fewer on a broken rack
  int nf = broken ? r.irange(0, 2) : r.irange(3, 7);
  for (int i = 0; i < nf; i++) {
    float t = (i + 0.5f) / nf * 0.8f + 0.1f + r.range(-0.03f, 0.03f);
    vec3 p = lerp(a, c, t) - vec3(0, 0.03f, 0);
    float L = r.range(0.35f, 0.6f), W = L * 0.22f;
    vec3 col = jit(r, r.uniform() < 0.5f ? vec3(0.55f, 0.45f, 0.33f) : vec3(0.50f, 0.50f, 0.46f), 0.08f);
    vec3 m0 = p - vec3(0, L * 0.45f, 0), e0 = p - vec3(0, L, 0);
    b.quad2(p - d * (W * 0.4f), p + d * (W * 0.4f), m0 + d * W, m0 - d * W, col, 0.05f, 0.05f, 0.15f, 0.15f);
    b.quad2(m0 - d * W, m0 + d * W, e0 + d * (W * 0.2f), e0 - d * (W * 0.2f), col * 0.9f, 0.15f, 0.15f, 0.25f, 0.25f);
    b.tri2(e0 - d * (W * 0.2f), e0 + d * (W * 0.2f), e0 + vec3(0, -0.06f, 0) + d * (W * 0.8f), col * 0.8f, 0.25f, 0.25f, 0.3f);
    b.tri2(e0 - d * (W * 0.2f), e0 + d * (W * 0.2f), e0 + vec3(0, -0.06f, 0) - d * (W * 0.8f), col * 0.8f, 0.25f, 0.25f, 0.3f);
  }
  b.collider(x, z, 0.5f);
}

void buildFishCamp(Builder& b) {
  Rng& r = b.r;
  float wl = b.q.waterLevel - b.s.y;  // site-local water level
  hearth(b, r.range(-1.0f, 1.0f), r.range(-1.5f, -0.5f), 1.0f);
  // shelter on the landward side
  int shelter = r.irange(0, 2);
  if (shelter == 0) leanTo(b, r.range(-4.5f, -3.0f), -4.2f);
  else if (shelter == 1) tipi(b, r.range(-4.5f, -3.0f), -4.4f);
  else { tipi(b, -4.2f, -4.6f); leanTo(b, 3.6f, -4.8f); }
  // drying racks
  int nr = r.irange(1, 3);
  for (int i = 0; i < nr; i++) {
    float x = 2.5f + i * r.range(2.4f, 3.0f) - (nr > 2 ? 3.0f : 0.0f), z = r.range(0.5f, 2.5f) - (i == 2 ? 4.5f : 0.0f);
    fishRack(b, x, z, r.range(-0.4f, 0.4f) + (i == 2 ? 1.3f : 0.0f), r.uniform() < 0.3f);
  }
  // find the shore along local +Z
  float shoreZ = -1.0f;
  for (float z = 4.0f; z < 30.0f; z += 0.75f)
    if (b.ground(0.0f, z) < wl - 0.1f) { shoreZ = z; break; }
  // beached dugouts on the bank, pointing at the water
  int nd = r.irange(1, 2);
  for (int i = 0; i < nd; i++) {
    float x = (i ? 1.0f : -1.0f) * r.range(1.6f, 3.2f);
    float z = shoreZ > 0 ? shoreZ - r.range(3.0f, 4.5f) : r.range(5.0f, 7.0f);
    if (z < 4.5f) z = 4.5f;
    bool up = r.uniform() < 0.4f;
    float yaw = PI * 0.5f + r.range(-0.5f, 0.5f);
    float len = r.range(4.2f, 5.6f);
    vec3 fx(std::cos(yaw), 0, std::sin(yaw));
    float g0 = b.ground(x - fx.x * len * 0.4f, z - fx.z * len * 0.4f), g1 = b.ground(x + fx.x * len * 0.4f, z + fx.z * len * 0.4f);
    float gm = b.ground(x, z);
    float y = (g0 > g1 ? g0 : g1);
    y = (y > gm ? y : gm) + (up ? 0.12f : 0.3f);
    dugout(b, vec3(x, y, z), yaw, len, up, up ? 0.0f : r.range(-0.15f, 0.15f));
    b.collider(x, z, 1.0f);
    if (i == 0) {  // paddle next to it
      vec3 p0 = b.onGround(x + 1.0f, z - 0.6f, 0.04f), p1 = b.onGround(x + 1.3f, z + 0.9f, 0.04f);
      pole(b, p0, p1, 0.025f, C_WOOD);
      vec3 dd = normalize(p1 - p0), sd(-dd.z, 0, dd.x);
      vec3 q1 = p1 + dd * 0.55f;
      q1.y = b.ground(q1.x, q1.z) + 0.04f;
      b.quad2(p1 - sd * 0.08f, p1 + sd * 0.08f, q1 + sd * 0.1f, q1 - sd * 0.1f, C_WOOD * 0.9f, 0, 0, 0, 0);
    }
  }
  // stake fish trap in the shallows: a V of stakes pointing offshore
  if (shoreZ > 0) {
    float z0 = shoreZ + r.range(1.0f, 2.0f), x0 = r.range(-2.0f, 2.0f);
    int ns = r.irange(9, 14);
    for (int i = 0; i < ns; i++) {
      float t = (float)i / (ns - 1) * 2.0f - 1.0f;  // -1..1 across the V
      float x = x0 + t * 3.2f, z = z0 + (1.0f - std::fabs(t)) * 3.0f;
      float g = b.ground(x, z);
      if (g > wl - 0.05f || g < wl - 2.5f) continue;
      if (r.uniform() < 0.2f) continue;  // missing stakes
      vec3 foot(x, g - 0.2f, z);
      vec3 top(x + r.range(-0.15f, 0.15f), wl + r.range(0.4f, 0.9f), z + r.range(-0.15f, 0.15f));
      pole(b, foot, top, 0.045f, C_BARK);
    }
    b.spawn(CR_CRAB, x0, shoreZ - 1.0f, 2);
  }
  // shell midden
  {
    float mx = r.range(-4.5f, -2.5f), mz = r.range(1.5f, 3.0f);
    int nsh = r.irange(18, 28);
    for (int i = 0; i < nsh; i++) {
      float a = r.range(0, TWO_PI_F), d = r.range(0.0f, 1.1f) * r.range(0.4f, 1.0f);
      float x = mx + std::cos(a) * d, z = mz + std::sin(a) * d;
      float sz = r.range(0.05f, 0.09f);
      float h = 0.35f * (1.0f - d / 1.1f);
      b.blob(vec3(x, b.ground(x, z) + h * r.uniform() + sz * 0.3f, z), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1),
             vec3(sz, sz * 0.45f, sz * 0.8f), 0, jit(r, C_SHELL, 0.1f), 0.08f, 0.15f, false);
    }
  }
  // fish bones and a net hanging between two poles
  for (int i = 0; i < 4; i++) {
    float a = r.range(0, TWO_PI_F), d = r.range(1.5f, 5.0f);
    looseBone(b, std::cos(a) * d, std::sin(a) * d, r.range(0.15f, 0.3f), 0.015f);
  }
  if (r.uniform() < 0.6f) {
    float x0 = r.range(-6.0f, -4.5f), z0 = r.range(-0.5f, 1.5f);
    vec3 a0 = b.onGround(x0, z0, -0.2f), a1 = b.onGround(x0 + 0.3f, z0 + 2.6f, -0.2f);
    vec3 t0 = a0 + vec3(0, 2.0f, 0), t1 = a1 + vec3(0.1f, 1.9f, 0);
    pole(b, a0, t0 + vec3(0, 0.1f, 0), 0.04f);
    pole(b, a1, t1 + vec3(0, 0.1f, 0), 0.04f);
    vec3 ncol(0.30f, 0.27f, 0.22f);
    const int NV = 6, NH = 4;
    auto netP = [&](float u, float v) {
      vec3 top = lerp(t0, t1, u);
      return top + vec3(0, -1.5f * v - 0.25f * std::sin(PI * u) * (0.3f + v), 0.06f * v);
    };
    for (int i = 0; i <= NV; i++) {
      float u = (float)i / NV;
      vec3 p0 = netP(u, 0), p1 = netP(u, 1);
      b.quad2(p0 - vec3(0.012f, 0, 0), p0 + vec3(0.012f, 0, 0), p1 + vec3(0.012f, 0, 0), p1 - vec3(0.012f, 0, 0), ncol, 0, 0, 0.2f, 0.2f);
    }
    for (int j = 0; j <= NH; j++) {
      float v = (float)j / NH;
      for (int i = 0; i < NV; i++) {
        vec3 p0 = netP((float)i / NV, v), p1 = netP((float)(i + 1) / NV, v);
        b.quad2(p0 - vec3(0, 0.012f, 0), p1 - vec3(0, 0.012f, 0), p1 + vec3(0, 0.012f, 0), p0 + vec3(0, 0.012f, 0), ncol, 0.1f * v, 0.1f * v,
                0.1f * v, 0.1f * v);
      }
    }
  }
  for (int i = 0; i < 6; i++) {
    float a = r.range(0, TWO_PI_F), d = r.range(5.5f, 8.5f);
    tuft(b, std::cos(a) * d, std::sin(a) * d, 7, 0.3f, 0.7f, vec3(0.36f, 0.42f, 0.22f), vec3(0.64f, 0.64f, 0.40f));
  }
}

// ================================================================= MAMMOTH-BONE HUTS
void mammothSkull(Builder& b, vec3 p, float yaw, float s, bool tusks) {
  vec3 f(std::cos(yaw), 0, std::sin(yaw)), sd(-f.z, 0, f.x);
  vec3 col = jit(b.r, C_BONE_OLD, 0.05f);
  b.blob(p + vec3(0, 0.45f * s, 0), f, vec3(0, 1, 0), sd, vec3(0.55f * s, 0.6f * s, 0.5f * s), 1, col, 0.05f, 0.18f, false,
         vec3(-1), 0, 1, 0.35f);
  b.blob(p + f * (0.45f * s) + vec3(0, 0.15f * s, 0), f, vec3(0, 1, 0), sd, vec3(0.35f * s, 0.32f * s, 0.38f * s), 0, col * 0.95f,
         0.05f, 0.15f, false);
  if (tusks)
    for (int k = -1; k <= 1; k += 2)
      tusk(b, p + f * (0.6f * s) + sd * (0.22f * s * k) + vec3(0, 0.1f * s, 0), f + sd * (0.35f * k) + vec3(0, -0.25f, 0),
           1.6f * s, 0.55f, 0.08f * s);
}

void boneHut(Builder& b, float cx, float cz, float R, bool collapsed) {
  Rng& r = b.r;
  float H = R * r.range(0.95f, 1.15f);
  float door = r.range(0, TWO_PI_F);
  float g = b.ground(cx, cz);
  vec3 apex(cx, g + (collapsed ? H * 0.45f : H), cz);
  // base ring: mandibles and skulls half buried
  int nb = (int)(TWO_PI_F * R / 0.75f);
  for (int i = 0; i < nb; i++) {
    float a = door + (float)i / nb * TWO_PI_F;
    float dd = std::fabs(std::remainder(a - door, TWO_PI_F));
    if (dd < 0.3f) continue;
    float x = cx + std::cos(a) * R, z = cz + std::sin(a) * R;
    float gy = b.ground(x, z);
    if (i % 4 == 2) {
      mammothSkull(b, vec3(x, gy - 0.25f, z), a, r.range(0.55f, 0.7f), false);
    } else {
      float s = r.range(0.28f, 0.4f);
      vec3 f(std::cos(a), 0, std::sin(a));
      b.blob(vec3(x, gy + s * 0.25f, z), vec3(-f.z, 0, f.x), vec3(0, 1, 0), f, vec3(s * 1.3f, s * 0.75f, s * 0.6f), 0,
             jit(r, C_BONE_OLD, 0.06f), 0.06f, 0.2f, false, vec3(-1), 0, 1, 0.3f);
    }
  }
  // long bones leaning onto the dome
  int nl = (int)(TWO_PI_F * R / 0.5f);
  std::vector<vec3> tops(nl), feet(nl);
  for (int i = 0; i < nl; i++) {
    float a = door + (i + 0.5f) / nl * TWO_PI_F;
    float dd = std::fabs(std::remainder(a - door, TWO_PI_F));
    vec3 f(std::cos(a), 0, std::sin(a));
    feet[i] = b.onGround(cx + f.x * R * 0.95f, cz + f.z * R * 0.95f, 0.1f);
    float k = r.range(0.75f, 0.95f);
    tops[i] = lerp(feet[i], apex, k) + vec3(r.range(-0.15f, 0.15f), 0, r.range(-0.15f, 0.15f));
    if (dd < 0.35f) continue;  // doorway
    vec3 col = jit(r, lerp(C_BONE_OLD, C_BONE, 0.4f), 0.06f);
    if (collapsed && r.uniform() < 0.55f) {  // fallen outwards
      vec3 e = feet[i] + f * r.range(1.2f, 1.8f);
      e.y = b.ground(e.x, e.z) + 0.07f;
      b.tube({feet[i], e}, {0.07f, 0.06f}, 4, col, col * 0.95f, 0, 0, true);
      continue;
    }
    vec3 mid = (feet[i] + tops[i]) * 0.5f + f * 0.18f;
    b.tube({feet[i], mid, tops[i]}, {0.08f, 0.065f, 0.07f}, 4, col, col * 0.95f, 0, 0, true);
  }
  // hide cover over part of the dome (torn), or a slumped hide when collapsed
  vec3 hide = jit(r, vec3(0.45f, 0.36f, 0.26f), 0.08f);
  for (int i = 0; i < nl; i++) {
    int j = (i + 1) % nl;
    float a = door + (i + 1.0f) / nl * TWO_PI_F;
    if (std::fabs(std::remainder(a - door, TWO_PI_F)) < 0.6f) continue;
    if (r.uniform() < (collapsed ? 0.7f : 0.35f)) continue;
    float t0 = 0.15f, t1 = r.range(0.55f, 0.95f);
    vec3 A0 = lerp(feet[i], tops[i], t0), B0 = lerp(feet[j], tops[j], t0);
    vec3 A1 = lerp(feet[i], tops[i], t1), B1 = lerp(feet[j], tops[j], t1);
    vec3 out = normalize(vec3((A0.x + B0.x) * 0.5f - cx, 0, (A0.z + B0.z) * 0.5f - cz)) * 0.1f;
    b.quad2(A0 + out, B0 + out, B1 + out, A1 + out, hide * r.range(0.85f, 1.05f), 0, 0, 0.04f, 0.04f);
  }
  // tusk arch over the door
  if (!collapsed || r.uniform() < 0.5f) {
    vec3 f(std::cos(door), 0, std::sin(door)), sd(-f.z, 0, f.x);
    for (int k = -1; k <= 1; k += 2) {
      vec3 base = b.onGround(cx + f.x * (R + 0.3f) + sd.x * 0.75f * k, cz + f.z * (R + 0.3f) + sd.z * 0.75f * k, -0.2f);
      tusk(b, base, vec3(0, 1, 0) - sd * (0.5f * k) + f * 0.1f, 2.3f, -0.25f, 0.11f);
    }
  }
  b.collider(cx, cz, R * 0.9f);
}

void buildBoneHuts(Builder& b) {
  Rng& r = b.r;
  int n = r.irange(1, 3);
  int collapsedIdx = r.uniform() < 0.6f ? r.irange(0, n - 1) : -1;
  float a0 = r.range(0, TWO_PI_F);
  for (int i = 0; i < n; i++) {
    float a = a0 + i * (TWO_PI_F / n) + r.range(-0.3f, 0.3f);
    float d = n == 1 ? 3.5f : r.range(5.0f, 6.0f);
    boneHut(b, std::cos(a) * d, std::sin(a) * d, r.range(2.1f, 2.8f), i == collapsedIdx);
  }
  // shared hearth in the open, bones piled for fuel, a lone skull with tusks
  float ha = a0 + PI / n;
  float hx = n == 1 ? -1.5f : std::cos(ha) * 1.2f, hz = n == 1 ? -1.0f : std::sin(ha) * 1.2f;
  hearth(b, hx, hz, 1.1f);
  for (int i = 0; i < 7; i++) {
    float a = r.range(0, TWO_PI_F), d = r.range(0.0f, 1.0f);
    float x = hx + 3.0f + std::cos(a) * d, z = hz + std::sin(a) * d;
    looseBone(b, x, z, r.range(0.6f, 1.3f), r.range(0.05f, 0.08f));
  }
  {
    float a = r.range(0, TWO_PI_F), d = r.range(7.5f, 9.0f);
    float x = std::cos(a) * d, z = std::sin(a) * d;
    mammothSkull(b, vec3(x, b.ground(x, z) - 0.15f, z), r.range(0, TWO_PI_F), r.range(0.8f, 1.0f), true);
    b.collider(x, z, 0.8f);
  }
  for (int i = 0; i < 8; i++) {
    float a = r.range(0, TWO_PI_F), d = r.range(6.0f, 10.0f);
    tuft(b, std::cos(a) * d, std::sin(a) * d, 6, 0.2f, 0.45f, vec3(0.42f, 0.42f, 0.28f), vec3(0.70f, 0.66f, 0.46f));
  }
  b.spawn(CR_HOPPER, 8.0f, 6.0f, 2);
}

// ================================================================= PAINTED ROCK SHELTER (open side +Z)
// axis-aligned strata slab (no random tilt: its front face must stay a clean plane for the paintings)
void strataSlab(Builder& b, const Strata& st, vec3 c, vec3 h, float jm) {
  vec3 p[8];
  for (int i = 0; i < 8; i++) {
    float sx = (i & 1) ? 1.0f : -1.0f, sy = (i & 2) ? 1.0f : -1.0f, sz = (i & 4) ? 1.0f : -1.0f;
    p[i] = c + vec3(sx * h.x, sy * h.y, sz * h.z) + vec3(b.r.range(-jm, jm), b.r.range(-jm, jm), b.r.range(-jm, jm));
  }
  const int F[6][4] = {{0, 1, 3, 2}, {4, 6, 7, 5}, {0, 4, 5, 1}, {2, 3, 7, 6}, {0, 2, 6, 4}, {1, 5, 7, 3}};
  for (int f = 0; f < 6; f++) {
    strataTri(b, st, p[F[f][0]], p[F[f][1]], p[F[f][2]], c);
    strataTri(b, st, p[F[f][0]], p[F[f][2]], p[F[f][3]], c);
  }
}

// flat polygon painted on a wall facing +Z at depth z
void paintPoly(Builder& b, const vec3* pts, int n, vec3 col) {
  vec3 c;
  for (int i = 0; i < n; i++) c += pts[i];
  c = c / (float)n;
  for (int i = 0; i < n; i++) {
    const vec3 &a = pts[i], &d = pts[(i + 1) % n];
    const vec3 n(0.0f, 0.196f, 0.981f);
    b.m.tri(b.m.add(c, n, col, 0), b.m.add(a, n, col, 0), b.m.add(d, n, col, 0));
  }
}
void paintStroke(Builder& b, vec3 a, vec3 c, float w, vec3 col) {
  vec3 d = normalize(c - a), s(-d.y, d.x, 0);
  vec3 q[4] = {a - s * w, c - s * w, c + s * w, a + s * w};
  paintPoly(b, q, 4, col);
}
void handprint(Builder& b, vec3 c, float s, float tilt, vec3 col) {
  vec3 palm[6];
  for (int i = 0; i < 6; i++) {
    float a = i * (TWO_PI_F / 6.0f);
    palm[i] = c + vec3(std::cos(a) * 0.055f * s, std::sin(a) * 0.065f * s, 0);
  }
  paintPoly(b, palm, 6, col);
  for (int f = 0; f < 5; f++) {
    float a = PI * 0.5f + tilt + (f - 2) * 0.32f + (f == 0 ? -0.35f : 0.0f);
    vec3 d(std::cos(a), std::sin(a), 0);
    float len = (f == 0 ? 0.07f : (f == 2 ? 0.11f : 0.095f)) * s;
    paintStroke(b, c + d * (0.05f * s), c + d * (0.05f * s + len), 0.014f * s, col);
  }
}
// stylised animal: body, neck/head, four legs, optional horns or a tusk
void paintAnimal(Builder& b, vec3 c, float s, bool facingRight, int kind, vec3 col) {
  float fr = facingRight ? 1.0f : -1.0f;
  float bl = (kind == 1 ? 0.34f : 0.28f) * s, bh = (kind == 1 ? 0.15f : 0.1f) * s;
  vec3 body[8];
  for (int i = 0; i < 8; i++) {
    float a = i * (TWO_PI_F / 8.0f);
    body[i] = c + vec3(std::cos(a) * bl, std::sin(a) * bh + (kind == 1 && std::sin(a) > 0 ? 0.05f * s * std::cos(a) * -fr : 0.0f), 0);
  }
  paintPoly(b, body, 8, col);
  vec3 sh = c + vec3(fr * bl * 0.8f, bh * 0.3f, 0);
  vec3 head = sh + vec3(fr * 0.12f * s, (kind == 1 ? -0.02f : 0.12f) * s, 0);
  paintStroke(b, sh, head, 0.035f * s, col);
  vec3 hp[5] = {head + vec3(0, 0.04f * s, 0), head + vec3(fr * 0.08f * s, -0.01f * s, 0), head + vec3(fr * 0.02f * s, -0.05f * s, 0),
                head + vec3(-fr * 0.03f * s, -0.03f * s, 0), head + vec3(-fr * 0.03f * s, 0.03f * s, 0)};
  paintPoly(b, hp, 5, col);
  for (int l = 0; l < 4; l++) {
    float x = (l < 2 ? -0.7f : 0.6f) + (l & 1) * 0.12f;
    vec3 top = c + vec3(x * bl, -bh * 0.5f, 0);
    float lean = b.r.range(-0.06f, 0.06f) * s;
    paintStroke(b, top, top + vec3(lean + (l & 1 ? 0.03f : -0.03f) * s, -0.2f * s, 0), 0.02f * s, col);
  }
  if (kind == 0) {  // antlers / horns
    paintStroke(b, head + vec3(0, 0.03f * s, 0), head + vec3(-fr * 0.06f * s, 0.16f * s, 0), 0.012f * s, col);
    paintStroke(b, head + vec3(-fr * 0.04f * s, 0.1f * s, 0), head + vec3(fr * 0.04f * s, 0.18f * s, 0), 0.01f * s, col);
  } else if (kind == 1) {  // mammoth tusk and trunk
    paintStroke(b, head, head + vec3(fr * 0.02f * s, -0.18f * s, 0), 0.015f * s, col);
    paintStroke(b, head + vec3(0, -0.03f * s, 0), head + vec3(fr * 0.13f * s, -0.07f * s, 0), 0.012f * s, col);
  } else {  // tail
    vec3 rear = c + vec3(-fr * bl, 0, 0);
    paintStroke(b, rear, rear + vec3(-fr * 0.12f * s, -0.08f * s, 0), 0.012f * s, col);
  }
}

void buildRockShelter(Builder& b) {
  Rng& r = b.r;
  Strata st = makeStrata(b);
  float W = r.range(6.0f, 8.0f);  // half-width of the wall
  float g = b.gmin(0, -5.0f, W * 0.8f);
  float zA = -4.4f;                                  // recessed base bed (painted)
  float over = r.range(2.6f, 3.6f);                  // overhang depth
  float hA = r.range(2.1f, 2.6f);
  strataSlab(b, st, vec3(0, g + hA * 0.5f - 0.5f, zA - 1.8f), vec3(W, hA * 0.5f + 0.5f, 1.8f), 0.04f);
  float hB = r.range(1.6f, 2.2f);
  strataSlab(b, st, vec3(r.range(-0.4f, 0.4f), g + hA + hB * 0.5f, zA + over * 0.5f - 2.2f), vec3(W + 0.6f, hB * 0.5f, over * 0.5f + 2.2f),
             0.3f);
  float hC = r.range(1.2f, 2.0f);
  strataSlab(b, st, vec3(r.range(-0.8f, 0.8f), g + hA + hB + hC * 0.5f - 0.05f, zA - 1.9f), vec3(W * 0.85f, hC * 0.5f, 2.6f), 0.4f);
  // weathered boulders on top and at the ends round off the silhouette
  int nbo = r.irange(4, 7);
  for (int i = 0; i < nbo; i++) {
    float x = r.range(-W, W), z = zA - r.range(0.5f, 4.0f);
    float s = r.range(1.0f, 2.0f);
    vec3 col = jit(r, st.pal[r.irange(0, 3)], 0.05f);
    b.blob(vec3(x, g + hA + hB + hC * r.range(0.5f, 1.0f), z), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1),
           vec3(s * r.range(1.0f, 1.6f), s * 0.7f, s), 1, col, 0.06f, 0.25f, false, st.mossy ? C_MOSS : vec3(-1));
  }
  for (int s = -1; s <= 1; s += 2) {
    float sz = r.range(1.3f, 2.0f);
    b.blob(vec3(s * (W + r.range(0.0f, 1.0f)), g + hA * 0.6f, zA - r.range(0.0f, 1.5f)), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1),
           vec3(sz, sz * 1.1f, sz * 1.2f), 1, jit(r, st.pal[1], 0.05f), 0.06f, 0.22f, false, st.mossy ? C_MOSS : vec3(-1));
  }
  // back and flanks buried in a rock mass
  strataPillar(b, st, vec3(0, g, zA - 5.5f), W + 1.5f, 3.2f, hA + hB + hC + 0.5f, 0.0f, 0.85f);
  for (int s = -1; s <= 1; s += 2)
    strataPillar(b, st, vec3(s * (W + 0.8f), g, zA - 1.5f), 1.8f, 2.4f, hA + hB * r.range(0.6f, 1.0f), r.range(0, 1.0f), 0.8f);
  for (int x = -(int)W; x <= (int)W; x += 2) b.collider((float)x, zA - 1.4f, 1.5f);
  b.collider(-W - 0.8f, zA - 1.5f, 2.0f);
  b.collider(W + 0.8f, zA - 1.5f, 2.0f);
  // fallen blocks from the lip
  int nf = r.irange(1, 3);
  for (int i = 0; i < nf; i++) {
    float x = r.range(-W, W), z = zA + over + r.range(0.5f, 2.5f);
    vec3 h(r.range(0.6f, 1.2f), r.range(0.4f, 0.7f), r.range(0.5f, 1.0f));
    strataBlock(b, st, vec3(x, b.gmin(x, z, h.x) + h.y * 0.6f, z), h, r.range(0, TWO_PI_F), r.range(-0.3f, 0.3f));
    b.collider(x, z, h.x * 0.9f);
  }
  // paintings on the sheltered base bed
  vec3 ochre = jit(r, vec3(0.55f, 0.17f, 0.09f), 0.08f), dark = vec3(0.12f, 0.10f, 0.09f), white = vec3(0.80f, 0.76f, 0.68f);
  float zp = zA + 0.075f;
  float y0 = g + 0.5f, y1 = g + hA - 0.25f;
  int na = r.irange(2, 5);
  for (int i = 0; i < na; i++) {
    float x = -W * 0.75f + (W * 1.5f) * (i + r.range(0.2f, 0.8f)) / na;
    float y = r.range(y0 + 0.35f, y1 - 0.2f);
    if (b.ground(x, zA + 0.5f) > y - 0.5f) continue;
    vec3 col = r.uniform() < 0.7f ? ochre * r.range(0.8f, 1.1f) : dark;
    paintAnimal(b, vec3(x, y, zp), r.range(1.2f, 2.0f), r.uniform() < 0.5f, (int)(r.next() % 3u), col);
  }
  int nh = r.irange(3, 9);
  float hx = r.range(-W * 0.6f, W * 0.4f);
  for (int i = 0; i < nh; i++) {
    float x = hx + r.range(0.0f, 2.2f), y = r.range(y0 + 0.2f, y1);
    if (b.ground(x, zA + 0.5f) > y - 0.3f) continue;
    handprint(b, vec3(x, y, zp + 0.005f * i), r.range(0.9f, 1.15f), r.range(-0.4f, 0.4f), r.uniform() < 0.3f ? white : ochre);
  }
  int nd = r.irange(0, 2);  // rows of dots
  for (int i = 0; i < nd; i++) {
    float x = r.range(-W * 0.7f, W * 0.3f), y = r.range(y0 + 0.4f, y1 - 0.1f);
    int k = r.irange(5, 10);
    for (int j = 0; j < k; j++) {
      vec3 c(x + j * 0.11f, y + 0.02f * std::sin(j * 1.3f), zp);
      vec3 q[4] = {c + vec3(-0.025f, -0.025f, 0), c + vec3(0.025f, -0.025f, 0), c + vec3(0.025f, 0.025f, 0), c + vec3(-0.025f, 0.025f, 0)};
      paintPoly(b, q, 4, ochre);
    }
  }
  // life under the overhang: hearth, grinding stone, ochre lumps, flakes, a low windbreak
  float fx = r.range(-1.5f, 1.5f);
  hearth(b, fx, zA + 1.9f, 0.9f);
  {
    float x = fx + (r.uniform() < 0.5f ? -2.3f : 2.3f), z = zA + 1.3f;
    vec3 sc = jit(r, vec3(0.50f, 0.47f, 0.42f), 0.05f);
    b.box(b.onGround(x, z, 0.08f), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(0.45f, 0.09f, 0.3f), 0.1f, sc);
    b.rock(b.onGround(x + 0.15f, z, 0.25f), vec3(0.13f, 0.09f, 0.11f), 0, sc * 0.9f, vec3(-1));
    for (int i = 0; i < 3; i++)
      b.rock(b.onGround(x + r.range(-0.9f, 0.9f), z + r.range(0.3f, 0.8f), 0.04f), vec3(0.07f, 0.05f, 0.06f), 0, ochre * 1.1f, vec3(-1));
  }
  for (int i = 0; i < 14; i++) {
    float x = r.range(-W * 0.8f, W * 0.8f), z = zA + r.range(0.5f, 4.0f);
    vec3 p = b.onGround(x, z, 0.015f);
    float a = r.range(0, TWO_PI_F);
    vec3 d(std::cos(a) * 0.05f, 0, std::sin(a) * 0.05f), sd(-d.z, 0.0f, d.x);
    b.tri2(p - d, p + d * 1.4f, p + sd * 0.8f, vec3(0.20f, 0.19f, 0.21f), 0, 0, 0);
  }
  if (r.uniform() < 0.6f) {
    float z = zA + over + r.range(1.0f, 2.0f);
    for (int i = 0; i < 9; i++) {
      float x = -2.5f + i * 0.62f + r.range(-0.1f, 0.1f);
      if (i == 4 || r.uniform() < 0.2f) continue;
      float sz = r.range(0.22f, 0.32f);
      b.rock(b.onGround(x, z, sz * 0.4f), vec3(sz * 1.2f, sz * 0.8f, sz), 0, jit(r, st.pal[0], 0.06f), vec3(-1));
    }
  }
  for (int i = 0; i < 3; i++) looseBone(b, r.range(-W * 0.6f, W * 0.6f), zA + r.range(1.0f, 3.5f), r.range(0.3f, 0.6f), 0.04f);
  b.spawn(CR_LIZARD, 4.0f, zA + 4.0f, 2);
}

// ================================================================= STILT HUTS (shallow water)
void thatchRoof(Builder& b, vec3 c, float hx, float hz, float H, float yaw, float slump, vec3 col) {
  vec3 ax(std::cos(yaw), 0, std::sin(yaw)), az(-ax.z, 0, ax.x);
  vec3 cr[4] = {c + ax * (-hx) + az * (-hz), c + ax * hx + az * (-hz), c + ax * hx + az * hz, c + ax * (-hx) + az * hz};
  vec3 ridge0 = c + ax * (-hx * 0.45f) + vec3(0, H, 0), ridge1 = c + ax * (hx * 0.45f) + vec3(0, H - slump, 0);
  for (int k = 0; k < 4; k++) cr[k].y += (k == 1 || k == 2) ? -slump * 0.6f : 0.0f;
  vec3 in = c + vec3(0, H * 0.3f, 0);
  b.tri(cr[0], cr[1], ridge1, in, col, 0, 0, 0.05f);
  b.tri(cr[0], ridge1, ridge0, in, col * 0.95f, 0, 0.05f, 0.05f);
  b.tri(cr[2], cr[3], ridge0, in, col, 0, 0, 0.05f);
  b.tri(cr[2], ridge0, ridge1, in, col * 0.95f, 0, 0.05f, 0.05f);
  b.tri(cr[1], cr[2], ridge1, in, col * 0.9f, 0, 0, 0.05f);
  b.tri(cr[3], cr[0], ridge0, in, col * 0.9f, 0, 0, 0.05f);
  // shaggy eaves
  for (int k = 0; k < 4; k++) {
    vec3 a = cr[k], d = cr[(k + 1) % 4];
    int nb = 5;
    for (int i = 0; i < nb; i++) {
      vec3 p = lerp(a, d, (i + 0.5f) / nb);
      vec3 out = normalize(vec3(p.x - c.x, 0, p.z - c.z));
      b.tri2(p - (d - a) * (0.5f / nb), p + (d - a) * (0.5f / nb), p + out * 0.15f + vec3(0, -b.r.range(0.2f, 0.4f), 0),
             col * 0.85f, 0, 0, 0.12f);
    }
  }
}

void stiltHut(Builder& b, float cx, float cz, float yaw, float wl, bool collapsed) {
  Rng& r = b.r;
  vec3 ax(std::cos(yaw), 0, std::sin(yaw)), az(-ax.z, 0, ax.x);
  float hx = r.range(1.5f, 1.9f), hz = r.range(1.3f, 1.6f);
  float fy = wl + r.range(1.1f, 1.5f);  // floor level
  float tilt = collapsed ? r.range(0.6f, 1.0f) : 0.0f;  // drop of the +x side
  vec3 c(cx, fy, cz);
  auto P = [&](float u, float v, float dy) {  // platform-local point, u along ax, v along az
    float drop = tilt * (u / hx * 0.5f + 0.5f);
    return c + ax * u + az * v + vec3(0, dy - drop, 0);
  };
  // stilts
  for (int i = -1; i <= 1; i++)
    for (int j = -1; j <= 1; j += 2) {
      vec3 top = P(i * hx * 0.9f, j * hz * 0.85f, 0.0f);
      if (collapsed && i == 1 && j == 1) top.y -= 0.6f;  // broken stilt
      vec3 foot(top.x + r.range(-0.1f, 0.1f), b.ground(top.x, top.z) - 0.3f, top.z + r.range(-0.1f, 0.1f));
      pole(b, foot, top + vec3(0, 0.15f, 0), 0.07f, C_BARK);
    }
  // floor: planks across
  int np = (int)(hx * 2.0f / 0.32f);
  for (int i = 0; i < np; i++) {
    if (r.uniform() < (collapsed ? 0.3f : 0.08f)) continue;
    float u = -hx + (i + 0.5f) * (2.0f * hx / np);
    plank(b, P(u, -hz - 0.15f, 0.05f), P(u, hz + 0.15f, 0.05f), 0.28f, 0.07f, C_WOOD * 0.75f);
  }
  for (int j = -1; j <= 1; j += 2) pole(b, P(-hx - 0.2f, j * hz * 0.85f, -0.05f), P(hx + 0.2f, j * hz * 0.85f, -0.05f), 0.06f, C_BARK);
  // wattle walls (vertical sticks) with a doorway on -v, a few gaps
  float wh = r.range(1.4f, 1.7f);
  for (int side = 0; side < 4; side++) {
    int n = side < 2 ? (int)(hx * 2.0f / 0.22f) : (int)(hz * 2.0f / 0.22f);
    for (int i = 0; i <= n; i++) {
      float t = (float)i / n * 2.0f - 1.0f;
      float u = side < 2 ? t * hx * 0.85f : (side == 2 ? -hx : hx) * 0.85f;
      float v = side < 2 ? (side == 0 ? -hz : hz) * 0.85f : t * hz * 0.85f;
      if (side == 0 && std::fabs(t) < 0.3f) continue;  // door
      if (r.uniform() < (collapsed ? 0.55f : 0.15f)) continue;
      vec3 p0 = P(u, v, 0.08f), p1 = P(u, v, wh * r.range(0.85f, 1.0f));
      b.tube({p0, p1}, {0.03f, 0.025f}, 3, jit(r, C_POLE, 0.1f), C_POLE * 0.85f);
    }
  }
  // thatched roof, slumped and sliding when collapsed
  vec3 rc = P(0, 0, wh);
  if (collapsed) rc += az * r.range(0.4f, 0.9f) + vec3(0, -0.5f, 0);
  thatchRoof(b, rc, hx + 0.35f, hz + 0.35f, r.range(1.2f, 1.5f), yaw + (collapsed ? r.range(-0.3f, 0.3f) : 0.0f),
             collapsed ? r.range(0.5f, 0.9f) : 0.0f, jit(r, C_THATCH, 0.06f) * (collapsed ? 0.8f : 1.0f));
  b.collider(cx, cz, (hx < hz ? hx : hz) + 0.2f);
}

void buildStiltHuts(Builder& b) {
  Rng& r = b.r;
  float wl = b.q.waterLevel - b.s.y;
  size_t start = b.m.v.size();
  int n = r.irange(2, 3);
  int coll = r.irange(0, n - 1);
  float a0 = r.range(0, TWO_PI_F);
  float hxs[3], hzs[3];
  for (int i = 0; i < n; i++) {
    float a = a0 + i * (TWO_PI_F / n) + r.range(-0.25f, 0.25f);
    float d = r.range(4.5f, 6.0f);
    hxs[i] = std::cos(a) * d;
    hzs[i] = std::sin(a) * d;
    stiltHut(b, hxs[i], hzs[i], a + PI * 0.5f + r.range(-0.3f, 0.3f), wl, i == coll);
  }
  // plank walkways on short stakes between the huts and out towards -Z
  auto walkway = [&](vec3 a, vec3 c) {
    vec3 d = c - a;
    float L = length(vec3(d.x, 0, d.z));
    vec3 f = vec3(d.x, 0, d.z) / L, sd(-f.z, 0, f.x);
    int ns = (int)(L / 1.6f);
    float y = wl + 0.55f;
    for (int i = 0; i < ns; i++) {
      vec3 p0 = a + f * (i * L / ns), p1 = a + f * ((i + 1) * L / ns);
      p0.y = y; p1.y = y;
      if (r.uniform() < 0.25f) continue;  // missing plank
      plank(b, p0 + sd * 0.2f, p1 + sd * 0.2f, 0.2f, 0.05f, C_WOOD * 0.7f);
      plank(b, p0 - sd * 0.2f + vec3(0, r.range(-0.08f, 0.0f), 0), p1 - sd * 0.2f, 0.2f, 0.05f, C_WOOD * 0.7f);
      for (int s = -1; s <= 1; s += 2) {
        vec3 t = p0 + sd * (0.45f * s);
        pole(b, vec3(t.x, b.ground(t.x, t.z) - 0.3f, t.z), vec3(t.x, y + 0.1f, t.z), 0.04f, C_BARK);
      }
    }
  };
  for (int i = 0; i + 1 < n; i++) walkway(vec3(hxs[i], 0, hzs[i]) * 0.65f, vec3(hxs[i + 1], 0, hzs[i + 1]) * 0.65f);
  {
    float bx = r.range(-2.0f, 2.0f);
    walkway(vec3(bx * 0.3f, 0, -1.0f), vec3(bx, 0, -r.range(11.0f, 15.0f)));
  }
  // half-sunk dugout and a drying rack in the water
  {
    float a = r.range(0, TWO_PI_F), d = r.range(8.0f, 10.0f);
    dugout(b, vec3(std::cos(a) * d, wl - 0.05f, std::sin(a) * d), r.range(0, TWO_PI_F), r.range(4.0f, 5.0f), false, r.range(0.2f, 0.4f));
  }
  waterStain(b, start, wl);
  // reeds and lily pads around
  for (int i = 0; i < 10; i++) {
    float a = r.range(0, TWO_PI_F), d = r.range(8.0f, 14.0f);
    float x = std::cos(a) * d, z = std::sin(a) * d;
    reeds(b, b.onGround(x, z), 8, r.range(1.3f, 2.0f));
  }
  lilyPads(b, 0, 0, 12.0f, wl, 22, 14.0f);
  b.spawn(CR_FROG, 6.0f, 6.0f, 3);
  b.spawn(CR_DRAGONFLY, -4.0f, 8.0f, 2);
}

// ================================================================= JUNGLE SHRINE
void carvedHead(Builder& b, vec3 base, vec3 f, vec3 up, float s, vec3 stone) {
  vec3 sd = normalize(cross(up, f));
  f = normalize(cross(sd, up));
  auto at = [&](float x, float y, float z) { return base + sd * (x * s) + up * (y * s) + f * (z * s); };
  vec3 dk = stone * 0.45f;
  b.box(at(0, 1.0f, 0), sd, up, f, vec3(0.8f, 1.0f, 0.7f) * s, 0.06f, stone, C_JMOSS, 0.06f);       // head block
  b.box(at(0, 2.05f, -0.05f), sd, up, f, vec3(0.88f, 0.12f, 0.75f) * s, 0.05f, stone * 0.95f, C_JMOSS); // headband
  b.box(at(0, 1.45f, 0.72f), sd, up, f, vec3(0.62f, 0.09f, 0.08f) * s, 0.05f, stone * 1.05f, C_JMOSS); // brow
  for (int k = -1; k <= 1; k += 2) b.box(at(0.32f * k, 1.25f, 0.71f), sd, up, f, vec3(0.16f, 0.09f, 0.03f) * s, 0.0f, dk); // eyes
  // nose wedge
  b.tri(at(0, 1.35f, 0.72f), at(-0.16f, 0.88f, 0.72f), at(0, 0.9f, 0.95f), at(0, 1.0f, 0.5f), stone, 0, 0, 0);
  b.tri(at(0, 1.35f, 0.72f), at(0.16f, 0.88f, 0.72f), at(0, 0.9f, 0.95f), at(0, 1.0f, 0.5f), stone * 0.95f, 0, 0, 0);
  b.tri(at(-0.16f, 0.88f, 0.72f), at(0.16f, 0.88f, 0.72f), at(0, 0.9f, 0.95f), at(0, 1.0f, 0.5f), stone * 0.8f, 0, 0, 0);
  b.box(at(0, 0.58f, 0.71f), sd, up, f, vec3(0.35f, 0.07f, 0.03f) * s, 0.0f, dk);  // lips
  for (int k = -1; k <= 1; k += 2) b.box(at(0.86f * k, 1.15f, 0.0f), sd, up, f, vec3(0.1f, 0.35f, 0.2f) * s, 0.05f, stone * 0.92f, C_JMOSS); // ears
}

void buildShrine(Builder& b) {
  Rng& r = b.r;
  vec3 stone = jit(r, C_TEMPLE, 0.05f) * 0.95f;
  float P = r.range(2.8f, 3.4f), ph = r.range(0.6f, 0.9f);
  float g = b.gmin(0, 0, P);
  // platform: two stepped courses with stairs on +Z
  b.box(vec3(0, g + ph * 0.5f - 0.3f, 0), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(P, ph * 0.5f + 0.3f, P), 0.04f, stone,
        C_JMOSS, 0.08f);
  b.box(vec3(0, g + ph + 0.25f, -0.4f), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(P * 0.62f, 0.25f, P * 0.55f), 0.05f,
        stone * 1.03f, C_JMOSS, 0.08f);
  for (int k = 0; k < 2; k++)
    b.box(vec3(0, g + (k + 0.5f) * ph / 2.0f - 0.1f, P + 0.35f + (1 - k) * 0.4f), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1),
          vec3(1.1f, (k + 0.5f) * ph / 2.0f + 0.1f, 0.25f), 0.06f, stone * 0.95f, C_JMOSS, 0.08f);
  float top = g + ph + 0.5f;
  b.collider(0, 0, P * 0.95f);
  // the carved head: upright on the platform, or toppled into the undergrowth beside it
  float hs = r.range(0.8f, 1.05f);
  if (r.uniform() < 0.65f) {
    vec3 f = normalize(vec3(r.range(-0.1f, 0.1f), 0, 1));
    carvedHead(b, vec3(0, top - 0.05f, -0.6f), f, normalize(vec3(r.range(-0.05f, 0.05f), 1, 0)), hs, stone);
  } else {
    float sx = r.uniform() < 0.5f ? -1.0f : 1.0f;
    float x = sx * (P + 1.3f);
    vec3 up = normalize(vec3(sx, 0.25f, r.range(-0.3f, 0.3f)));
    vec3 f = normalize(vec3(0, 0.3f, 1));
    carvedHead(b, vec3(x - up.x * 1.0f, b.ground(x, 0) + 0.55f, 0), f, up, hs, stone * 0.95f);
    b.collider(x, 0, 1.3f);
  }
  // stelae around, some leaning, one broken
  int ns = r.irange(2, 4);
  float a0 = r.range(0, TWO_PI_F);
  for (int i = 0; i < ns; i++) {
    float a = a0 + i * (TWO_PI_F / ns) + r.range(-0.3f, 0.3f);
    float d = P + r.range(2.2f, 3.2f);
    float x = std::cos(a) * d, z = std::sin(a) * d;
    if (z > P && std::fabs(x) < 1.8f) x += x < 0 ? -2.0f : 2.0f;  // keep the stairs free
    float h = r.range(2.0f, 3.0f);
    vec3 up = normalize(vec3(r.range(-0.18f, 0.18f), 1, r.range(-0.18f, 0.18f)));
    vec3 f = normalize(vec3(-x, 0, -z)), sd = normalize(cross(up, f));
    f = normalize(cross(sd, up));
    float gy = b.gmin(x, z, 0.5f);
    bool broken = r.uniform() < 0.3f;
    float hh = broken ? h * 0.45f : h;
    b.box(vec3(x, gy - 0.3f, z) + up * (hh * 0.5f + 0.15f), sd, up, f, vec3(0.45f, hh * 0.5f + 0.15f, 0.18f), 0.05f, stone, C_JMOSS,
          0.08f);
    for (int k = 1; k <= 3 && k * 0.6f < hh; k++)  // carved bands
      b.box(vec3(x, gy - 0.3f, z) + up * (k * 0.6f + 0.1f), sd, up, f, vec3(0.48f, 0.06f, 0.2f), 0.0f, stone * 0.85f);
    if (broken) {  // the upper half lies beside it
      vec3 dir = normalize(vec3(r.range(-1, 1), 0, r.range(-1, 1)));
      vec3 c = vec3(x, 0, z) + dir * (h * 0.4f + 0.5f);
      c.y = b.ground(c.x, c.z) + 0.15f;
      b.box(c, dir, vec3(0, 1, 0), vec3(-dir.z, 0, dir.x), vec3(h * 0.27f, 0.18f, 0.45f), 0.08f, stone * 0.92f, C_JMOSS, 0.08f);
    } else {
      for (int v = 0; v < 2; v++) vine(b, vec3(x, gy + hh, z) + f * 0.2f + sd * (v ? 0.25f : -0.2f), f, r.range(0.8f, 1.6f), vec3(0.20f, 0.36f, 0.12f));
    }
    b.collider(x, z, 0.5f);
  }
  // strangler roots spilling over the platform edge
  int nr = r.irange(3, 6);
  for (int i = 0; i < nr; i++) {
    float a = r.range(0, TWO_PI_F);
    vec3 d(std::cos(a), 0, std::sin(a));
    float e = P / (std::fabs(d.x) > std::fabs(d.z) ? std::fabs(d.x) : std::fabs(d.z));
    vec3 p0 = d * (e * 0.6f) + vec3(0, top - 0.4f, 0), p1 = d * (e + 0.15f) + vec3(0, g + ph + 0.1f, 0);
    vec3 p2 = d * (e + 0.35f) + vec3(0, g + ph * 0.3f, 0), p3 = d * (e + r.range(1.2f, 2.2f));
    p3.y = b.ground(p3.x, p3.z) - 0.05f;
    vec3 rc = jit(r, vec3(0.36f, 0.30f, 0.22f), 0.08f);
    b.tube({p0, p1, p2, p3}, {0.09f, 0.11f, 0.1f, 0.06f}, 5, rc, rc * 0.9f);
  }
  // offering bowl and ferns
  b.blob(vec3(0, top + 0.12f, 0.9f), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(0.35f, 0.14f, 0.35f), 1, stone * 0.9f, 0.04f,
         0.05f, false, C_JMOSS);
  for (int i = 0; i < 9; i++) {
    float a = r.range(0, TWO_PI_F), d = r.range(P + 1.0f, P + 5.5f);
    b.fern(std::cos(a) * d, std::sin(a) * d, r.range(1.0f, 1.6f), vec3(0.24f, 0.44f, 0.15f));
  }
  b.spawn(CR_COMPY, 6.0f, 6.0f, 2);
}

// ================================================================= STONE CORRAL
void dryWall(Builder& b, float cx, float cz, float rx, float rz, int courses, float gapA, float gapW,
             const float* brk, int nbrk, vec3 stone, bool colliders) {
  Rng& r = b.r;
  float per = TWO_PI_F * std::sqrt((rx * rx + rz * rz) * 0.5f);
  int n = (int)(per / 0.68f);
  // hand-built, not a perfect ellipse: low-frequency wobble of the radius
  float ph1 = r.range(0, TWO_PI_F), ph2 = r.range(0, TWO_PI_F);
  auto wob = [&](float a) { return 1.0f + 0.06f * std::sin(2.0f * a + ph1) + 0.035f * std::sin(5.0f * a + ph2); };
  std::vector<float> gk(n);
  for (int k = 0; k < n; k++) {
    float a = (k + 0.25f) * (TWO_PI_F / n);
    gk[k] = b.ground(cx + std::cos(a) * rx * wob(a), cz + std::sin(a) * rz * wob(a));
  }
  for (int c = 0; c < courses; c++)
    for (int k = 0; k < n; k++) {
      float a = (k + 0.5f * (c & 1)) * (TWO_PI_F / n);
      if (std::fabs(std::remainder(a - gapA, TWO_PI_F)) < gapW) continue;
      int keep = courses;  // collapsed stretches keep fewer courses
      for (int i = 0; i < nbrk; i++) {
        float db = std::fabs(std::remainder(a - brk[i], TWO_PI_F));
        if (db < 0.35f) keep = db < 0.18f ? 0 : 1;
      }
      float x = cx + std::cos(a) * rx * wob(a), z = cz + std::sin(a) * rz * wob(a);
      vec3 t = normalize(vec3(-std::sin(a) * rx, 0, std::cos(a) * rz)), nn(t.z, 0, -t.x);
      if (c >= keep) {
        if (c == keep && r.uniform() < 0.6f) {  // tumbled stone beside the wall
          float off = (r.uniform() < 0.5f ? -1.0f : 1.0f) * r.range(0.5f, 1.3f);
          vec3 p = b.onGround(x + nn.x * off, z + nn.z * off, 0.1f);
          b.box(p, t, vec3(0, 1, 0), nn, vec3(r.range(0.22f, 0.3f), 0.13f, 0.2f), 0.25f, jit(r, stone, 0.08f), C_LICHEN, 0.06f, false);
        }
        continue;
      }
      float sh = r.range(0.13f, 0.17f);
      float y = gk[k] + c * 0.3f + sh - 0.06f;
      vec3 col = jit(r, stone, 0.08f);
      if (r.uniform() < 0.25f) col = lerp(col, C_LICHEN, 0.35f);
      b.box(vec3(x, y, z) + nn * r.range(-0.06f, 0.06f), t, vec3(0, 1, 0), nn, vec3(r.range(0.28f, 0.38f), sh, r.range(0.2f, 0.27f)),
            0.38f, col, C_LICHEN, 0.1f, false);
      if (colliders && c == 0 && keep >= 2 && (k % 2) == 0) b.collider(x, z, 0.4f);
    }
}

void buildCorral(Builder& b) {
  Rng& r = b.r;
  vec3 stone = b.bw[BI_SAVANNA] + b.bw[BI_DESERT] > 0.5f ? vec3(0.50f, 0.41f, 0.33f) : vec3(0.42f, 0.41f, 0.38f);
  float rx = r.range(7.0f, 9.0f), rz = r.range(5.5f, 7.0f);
  float gate = PI * 0.5f + r.range(-0.3f, 0.3f);  // gate faces +Z
  float brk[3] = {gate + r.range(1.2f, 2.0f), gate + r.range(2.6f, 3.6f), gate - r.range(1.2f, 2.2f)};
  int nb = r.irange(1, 3);
  dryWall(b, 0, 0, rx, rz, 3, gate, 0.13f, brk, nb, stone, true);
  // gate posts, one fallen
  {
    vec3 gp(std::cos(gate) * rx, 0, std::sin(gate) * rz), t(-std::sin(gate), 0, std::cos(gate));
    for (int s = -1; s <= 1; s += 2) {
      vec3 p = gp + t * (1.05f * s);
      vec3 foot = b.onGround(p.x, p.z, -0.3f);
      if (s > 0 && r.uniform() < 0.5f) {
        vec3 e = foot + normalize(vec3(r.range(-1, 1), 0, 1)) * 1.8f;
        e.y = b.ground(e.x, e.z) + 0.1f;
        pole(b, foot + vec3(0, 0.4f, 0), e, 0.09f, C_BARK);
      } else {
        vec3 top = foot + vec3(r.range(-0.1f, 0.1f), 1.9f, 0);
        pole(b, foot, top, 0.1f, C_BARK);
        b.collider(p.x, p.z, 0.2f);
        if (s < 0) {  // skull hung on the post
          b.blob(top + vec3(0, -0.15f, 0.12f), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(0.15f, 0.13f, 0.22f), 1, C_BONE_OLD,
                 0.05f, 0.1f, false);
          for (int h = -1; h <= 1; h += 2)
            b.tube({top + vec3(h * 0.1f, -0.05f, 0.1f), top + vec3(h * 0.3f, 0.05f, 0.05f), top + vec3(h * 0.38f, 0.25f, 0.0f)},
                   {0.04f, 0.03f, 0.008f}, 4, vec3(0.40f, 0.36f, 0.28f), vec3(0.30f, 0.27f, 0.22f), 0, 0, true);
        }
      }
    }
  }
  // ruined round hut against the wall, outside
  {
    float ha = gate + PI + r.range(-0.8f, 0.8f);
    float hr = r.range(2.2f, 2.7f);
    float hx = std::cos(ha) * (rx + hr + 0.2f), hz = std::sin(ha) * (rz + hr + 0.2f);
    float hb[1] = {ha + r.range(1.0f, 2.5f)};
    dryWall(b, hx, hz, hr, hr, 2, ha + PI * 0.5f, 0.25f, hb, 1, stone * 0.95f, false);
    b.collider(hx, hz, hr * 0.5f);
    hearth(b, hx + r.range(-0.4f, 0.4f), hz + r.range(-0.4f, 0.4f), 0.6f);
    for (int i = 0; i < 2; i++) {  // fallen roof poles
      float a = r.range(0, TWO_PI_F);
      vec3 p0 = b.onGround(hx + std::cos(a) * hr * 0.9f, hz + std::sin(a) * hr * 0.9f, 0.08f);
      vec3 p1 = b.onGround(hx - std::cos(a + 0.5f) * hr * 0.4f, hz - std::sin(a + 0.5f) * hr * 0.4f, 0.08f);
      pole(b, p0 + vec3(0, 0.25f, 0), p1, 0.06f);
    }
  }
  // log trough inside near the gate
  {
    float x = std::cos(gate) * rx * 0.45f + r.range(-1.5f, 1.5f), z = std::sin(gate) * rz * 0.45f;
    dugout(b, vec3(x, b.ground(x, z) + 0.3f, z), r.range(0, TWO_PI_F), r.range(1.8f, 2.4f), false);
    b.collider(x, z, 0.6f);
  }
  for (int i = 0; i < 3; i++) looseBone(b, r.range(-rx, rx) * 0.6f, r.range(-rz, rz) * 0.6f, r.range(0.3f, 0.6f), 0.04f);
  for (int i = 0; i < 14; i++) {
    float a = r.range(0, TWO_PI_F);
    float x = std::cos(a) * rx * r.range(0.9f, 1.1f), z = std::sin(a) * rz * r.range(0.9f, 1.1f);
    tuft(b, x, z, 6, 0.35f, 0.75f, vec3(0.36f, 0.42f, 0.22f), vec3(0.66f, 0.66f, 0.40f));
  }
  b.spawn(CR_PROTO, 0.0f, 0.0f, 3);
}

// ================================================================= FALLEN WATCHTOWER
void ladder(Builder& b, vec3 a, vec3 c, float w) {
  vec3 d = normalize(c - a), sd = normalize(cross(d, vec3(0, 1, 0)));
  if (length(cross(d, vec3(0, 1, 0))) < 0.1f) sd = vec3(1, 0, 0);
  for (int s = -1; s <= 1; s += 2) pole(b, a + sd * (w * s), c + sd * (w * s), 0.04f);
  float L = length(c - a);
  int n = (int)(L / 0.4f);
  for (int i = 1; i < n; i++) {
    if (b.r.uniform() < 0.15f) continue;
    vec3 p = lerp(a, c, (float)i / n);
    pole(b, p - sd * w, p + sd * w, 0.025f);
  }
}

void buildWatchtower(Builder& b) {
  Rng& r = b.r;
  float g = b.ground(0, 0);
  int state = r.irange(0, 2);  // 0 leaning, 1 fallen over, 2 standing but ruined
  float H = r.range(5.5f, 7.0f), deck = H - r.range(1.3f, 1.6f), hw = r.range(1.1f, 1.4f), foot = hw + 0.4f;
  size_t start = b.m.v.size();
  // legs (one snapped when leaning or fallen)
  for (int i = 0; i < 4; i++) {
    float sx = (i & 1) ? 1.0f : -1.0f, sz = (i & 2) ? 1.0f : -1.0f;
    vec3 f(sx * foot, g - 0.4f, sz * foot), t(sx * hw, g + H, sz * hw);
    if (state != 2 && i == 3) {  // snapped leg: stump stays at the root
      pole(b, b.onGround(sx * foot, sz * foot, -0.4f), b.onGround(sx * foot * 0.98f, sz * foot * 0.98f, r.range(1.0f, 1.8f)), 0.13f, C_BARK);
      f = lerp(f, t, 0.3f);
    }
    pole(b, f, t, 0.12f, C_BARK);
  }
  // cross braces on two sides
  for (int side = 0; side < 2; side++)
    for (int k = 0; k < 2; k++) {
      float lo = g + 0.8f, hi = g + deck - 0.3f;
      float l0 = lerpf(foot, hw, (lo - g + 0.4f) / (H + 0.4f)), l1 = lerpf(foot, hw, (hi - g + 0.4f) / (H + 0.4f));
      float s = side ? 1.0f : -1.0f;
      vec3 a(-l0, lo, s * l0), c(l1, hi, s * l1);
      if (k) { a.x = -a.x; c.x = -c.x; }
      if (r.uniform() < 0.25f) continue;
      pole(b, a, c, 0.06f);
    }
  // deck, railing, remains of the roof
  for (int i = 0; i < 6; i++) {
    if (r.uniform() < 0.2f) continue;
    float u = -hw - 0.2f + (i + 0.5f) * ((2 * hw + 0.4f) / 6.0f);
    plank(b, vec3(u, g + deck, -hw - 0.3f), vec3(u, g + deck, hw + 0.3f), (2 * hw + 0.4f) / 6.0f - 0.03f, 0.08f, C_WOOD * 0.7f);
  }
  for (int s = -1; s <= 1; s += 2) pole(b, vec3(-hw - 0.3f, g + deck - 0.1f, s * hw), vec3(hw + 0.3f, g + deck - 0.1f, s * hw), 0.08f, C_BARK);
  for (int side = 0; side < 4; side++) {
    if (r.uniform() < 0.35f) continue;
    float s = (side & 1) ? 1.0f : -1.0f;
    vec3 a = side < 2 ? vec3(-hw, g + deck + 1.0f, s * hw) : vec3(s * hw, g + deck + 1.0f, -hw);
    vec3 c = side < 2 ? vec3(hw, g + deck + 1.0f, s * hw) : vec3(s * hw, g + deck + 1.0f, hw);
    if (r.uniform() < 0.4f) c.y -= r.range(0.4f, 0.9f);  // hanging off
    pole(b, a, c, 0.045f);
  }
  if (state == 2) {  // a ragged roof skeleton
    vec3 apex(0, g + H + 1.4f, 0);
    for (int i = 0; i < 4; i++) {
      if (r.uniform() < 0.3f) continue;
      float sx = (i & 1) ? 1.0f : -1.0f, sz = (i & 2) ? 1.0f : -1.0f;
      pole(b, vec3(sx * (hw + 0.3f), g + H, sz * (hw + 0.3f)), apex, 0.05f);
    }
  }
  // tilt or topple the tower about its -z/+x foot edge
  if (state != 2) {
    float ang = state == 0 ? r.range(0.18f, 0.3f) : r.range(1.25f, 1.4f);
    float ca = std::cos(ang), sa = std::sin(ang);
    vec3 pivot(0, g - 0.2f, foot);
    for (size_t i = start; i < b.m.v.size(); i++) {
      Vtx& v = b.m.v[i];
      float y = v.py - pivot.y, z = v.pz - pivot.z;
      v.py = pivot.y + ca * y - sa * z;
      v.pz = pivot.z + sa * y + ca * z;
      float ny = v.ny, nz = v.nz;
      v.ny = ca * ny - sa * nz;
      v.nz = sa * ny + ca * nz;
    }
    if (state == 1) {  // lying along +z
      for (float z = foot; z < foot + H; z += 1.6f) b.collider(0, z, hw + 0.2f);
    } else {
      for (int i = 0; i < 4; i++) b.collider((i & 1) ? hw : -hw, (i & 2) ? foot : -foot * 0.6f, 0.3f);
    }
  } else {
    for (int i = 0; i < 4; i++) b.collider((i & 1) ? foot : -foot, (i & 2) ? foot : -foot, 0.3f);
  }
  // ladder: leaning on the tower when standing, otherwise lying in the grass
  if (state == 2 && r.uniform() < 0.6f) {
    ladder(b, b.onGround(-hw * 0.3f, -foot - 1.8f, -0.1f), vec3(-hw * 0.3f, g + deck - 0.2f, -hw - 0.35f), 0.25f);
  } else {
    float a = r.range(0, TWO_PI_F);
    vec3 p0 = b.onGround(-3.5f + std::cos(a), -3.0f + std::sin(a), 0.06f), p1 = p0 + vec3(std::cos(a + 1.3f), 0, std::sin(a + 1.3f)) * 4.0f;
    p1.y = b.ground(p1.x, p1.z) + 0.06f;
    ladder(b, p0, p1, 0.25f);
  }
  // broken palisade arc
  float pr = r.range(8.5f, 10.0f), arc0 = r.range(0, TWO_PI_F), arcL = r.range(2.2f, 3.6f);
  int np = (int)(arcL * pr / 0.45f);
  for (int i = 0; i < np; i++) {
    float a = arc0 + arcL * i / np;
    float x = std::cos(a) * pr, z = std::sin(a) * pr;
    float u = r.uniform();
    if (u < 0.3f) continue;
    float h = r.range(1.6f, 2.3f);
    vec3 base = b.onGround(x, z, -0.3f);
    vec3 dir = normalize(vec3(r.range(-0.08f, 0.08f), 1, r.range(-0.08f, 0.08f)));
    if (u < 0.45f) dir = normalize(vec3(std::cos(a) * r.range(0.5f, 1.5f), 0.35f, std::sin(a) * r.range(0.5f, 1.5f)));  // leaning out
    if (u < 0.4f) h *= r.range(0.3f, 0.6f);  // rotten stump
    vec3 top = base + dir * h;
    vec3 col = jit(r, C_BARK, 0.08f);
    b.tube({base, top, top + dir * 0.25f}, {0.1f, 0.09f, 0.01f}, 5, col, col * 0.9f);
    if (u >= 0.45f) b.collider(x, z, 0.18f);
  }
  hearth(b, r.range(2.5f, 3.5f), r.range(-4.0f, -3.0f), 0.8f);
  for (int i = 0; i < 4; i++) {  // fallen planks and a few bones
    float x = r.range(-4.0f, 4.0f), z = r.range(-4.0f, 4.0f);
    if (x * x + z * z < 6.0f) continue;
    float a = r.range(0, TWO_PI_F);
    vec3 d(std::cos(a), 0, std::sin(a));
    vec3 p0 = b.onGround(x, z, 0.05f), p1 = b.onGround(x + d.x * 1.6f, z + d.z * 1.6f, 0.05f);
    plank(b, p0, p1, 0.24f, 0.06f, C_WOOD * 0.65f);
  }
  for (int i = 0; i < 6; i++) {
    float a = r.range(0, TWO_PI_F), d = r.range(3.0f, 8.0f);
    b.fern(std::cos(a) * d, std::sin(a) * d, r.range(0.7f, 1.1f), vec3(0.26f, 0.42f, 0.16f));
  }
  b.spawn(CR_HOPPER, -5.0f, 5.0f, 2);
}

// ================================================================= IGLOO CAMP (mountains)
const vec3 C_SNOWBLOCK(0.86f, 0.89f, 0.94f);

// Dome of snow blocks laid in rings, with a low entrance tunnel (local direction 'door'). A collapsed igloo
// keeps only its lower rings and a heap of fallen blocks inside.
void igloo(Builder& b, float cx, float cz, float R, float door, bool collapsed) {
  Rng& r = b.r;
  float g = b.gmin(cx, cz, R) - 0.15f;
  const int RINGS = 6;
  int segs = 14;
  int keep = collapsed ? r.irange(2, 3) : RINGS;
  vec3 c(cx, g, cz);
  auto P = [&](int k, int i) {
    float el = (float)k / RINGS * (PI * 0.5f) * 0.96f;
    float a = door + (i + (k & 1) * 0.5f) / segs * TWO_PI_F;  // staggered joints between the rings
    float rr = R * std::cos(el);
    return c + vec3(std::cos(a) * rr, R * 0.92f * std::sin(el), std::sin(a) * rr);
  };
  for (int k = 0; k < keep; k++) {
    int n = k == RINGS - 1 ? 1 : segs;
    for (int i = 0; i < n; i++) {
      float a = door + (i + 0.5f + (k & 1) * 0.5f) / segs * TWO_PI_F;
      if (k == 0 && std::fabs(std::remainder(a - door, TWO_PI_F)) < 0.32f) continue;  // the tunnel opens here
      vec3 col = jit(r, C_SNOWBLOCK, 0.035f);
      if (k == RINGS - 1) {  // cap: closes the dome
        vec3 top = c + vec3(0, R * 0.92f, 0);
        for (int j = 0; j < segs; j++) b.tri(P(k, j), P(k, (j + 1) % segs), top, c, jit(r, C_SNOWBLOCK, 0.03f), 0, 0, 0);
        continue;
      }
      // each block slightly inset at its edges: the joints read as fine grooves
      vec3 a0 = P(k, i), a1 = P(k, (i + 1) % segs), b0 = P(k + 1, i), b1 = P(k + 1, (i + 1) % segs);
      if (k + 1 == RINGS - 1) { b0 = P(k + 1, i); b1 = P(k + 1, (i + 1) % segs); }
      vec3 m0 = (a0 + a1 + b0 + b1) * 0.25f;
      auto in = [&](vec3 p) { return lerp(p, m0, 0.06f); };
      b.tri(in(a0), in(a1), in(b1), c, col, 0, 0, 0);
      b.tri(in(a0), in(b1), in(b0), c, col * 0.985f, 0, 0, 0);
      vec3 groove = col * 0.78f;
      b.tri(a0, a1, in(a1), c, groove, 0, 0, 0);
      b.tri(a0, in(a1), in(a0), c, groove, 0, 0, 0);
      b.tri(a0, in(b0), b0, c, groove, 0, 0, 0);
      b.tri(a0, in(a0), in(b0), c, groove, 0, 0, 0);
    }
  }
  vec3 f(std::cos(door), 0, std::sin(door)), sd(-f.z, 0, f.x);
  if (!collapsed) {
    // entrance tunnel: a half barrel of blocks, dark opening at its end
    float L = R * 0.75f, tr = R * 0.42f;
    const int TS = 6;
    for (int s = 0; s < 3; s++) {
      float u0 = R * 0.85f + L * s / 3.0f, u1 = R * 0.85f + L * (s + 1) / 3.0f;
      for (int i = 0; i < TS; i++) {
        float a0 = PI * i / TS, a1 = PI * (i + 1) / TS;
        auto Q = [&](float u, float a) {
          vec3 p = vec3(cx, 0, cz) + f * u + sd * (std::cos(a) * tr);
          p.y = b.ground(p.x, p.z) - 0.1f + std::sin(a) * tr * 1.15f;
          return p;
        };
        vec3 ctr = vec3(cx, g, cz) + f * ((u0 + u1) * 0.5f);
        vec3 col = jit(r, C_SNOWBLOCK, 0.035f);
        b.tri(Q(u0, a0), Q(u1, a0), Q(u1, a1), ctr, col, 0, 0, 0);
        b.tri(Q(u0, a0), Q(u1, a1), Q(u0, a1), ctr, col * 0.98f, 0, 0, 0);
      }
    }
    // the dark mouth
    vec3 mo = vec3(cx, 0, cz) + f * (R * 0.85f + L - 0.02f);
    float gy = b.ground(mo.x, mo.z) - 0.05f;
    const int MS = 7;
    vec3 mc(mo.x, gy, mo.z);
    for (int i = 0; i < MS; i++) {
      float a0 = PI * i / MS, a1 = PI * (i + 1) / MS;
      vec3 p0 = mo + sd * (std::cos(a0) * tr * 0.8f), p1 = mo + sd * (std::cos(a1) * tr * 0.8f);
      p0.y = gy + std::sin(a0) * tr * 0.95f;
      p1.y = gy + std::sin(a1) * tr * 0.95f;
      b.tri(mc, p0, p1, mc - f, vec3(0.08f, 0.09f, 0.11f), 0, 0, 0);
    }
    b.collider(cx + f.x * (R + L * 0.5f), cz + f.z * (R + L * 0.5f), tr * 0.9f);
  } else {
    // fallen blocks inside and around
    for (int i = 0; i < 9; i++) {
      float a = r.range(0, TWO_PI_F), d = r.range(0.0f, R * 1.3f);
      float x = cx + std::cos(a) * d, z = cz + std::sin(a) * d;
      float bx = r.range(0.35f, 0.5f), by = r.range(0.18f, 0.25f), bz = r.range(0.25f, 0.35f);
      float yaw = r.range(0, TWO_PI_F);
      vec3 ax(std::cos(yaw), 0, std::sin(yaw)), az(-ax.z, 0, ax.x);
      vec3 ay = normalize(vec3(r.range(-0.3f, 0.3f), 1.0f, r.range(-0.3f, 0.3f)));
      b.box(vec3(x, b.ground(x, z) + by * 0.6f, z), ax, ay, az, vec3(bx, by, bz), 0.08f, C_SNOWBLOCK);
    }
  }
  b.collider(cx, cz, R * 0.95f);
}

// low sled: two curved runners, cross slats, a bundle of hides
void sled(Builder& b, float x, float z, float yaw) {
  Rng& r = b.r;
  vec3 f(std::cos(yaw), 0, std::sin(yaw)), sd(-f.z, 0, f.x);
  vec3 wood = jit(r, C_WOOD, 0.08f) * 0.8f;
  for (int k = -1; k <= 1; k += 2) {
    std::vector<vec3> path;
    for (int i = 0; i <= 4; i++) {
      float u = -1.2f + 2.4f * i / 4.0f;
      vec3 p = vec3(x, 0, z) + f * u + sd * (0.38f * k);
      p.y = b.ground(p.x, p.z) + 0.06f + (i == 4 ? 0.28f : 0.0f) + (i == 3 ? 0.05f : 0.0f);
      path.push_back(p);
    }
    b.tube(path, {0.04f, 0.04f, 0.04f, 0.04f, 0.035f}, 4, wood, wood, 0, 0, true, true);
  }
  for (int i = 0; i < 5; i++) {
    float u = -1.0f + 1.9f * i / 4.0f;
    vec3 p = vec3(x, 0, z) + f * u;
    float y = b.ground(p.x, p.z) + 0.16f;
    b.box(vec3(p.x, y, p.z), sd, vec3(0, 1, 0), f, vec3(0.45f, 0.02f, 0.06f), 0.0f, wood * r.range(0.9f, 1.1f));
  }
  vec3 bp = vec3(x, 0, z) - f * 0.3f;
  b.blob(vec3(bp.x, b.ground(bp.x, bp.z) + 0.38f, bp.z), f, vec3(0, 1, 0), sd, vec3(0.55f, 0.22f, 0.32f), 1,
         jit(r, C_HIDE, 0.06f), 0.05f, 0.12f, true);
  b.collider(x, z, 0.8f);
}

void buildIglooCamp(Builder& b) {
  Rng& r = b.r;
  int n = r.irange(2, 3);
  int collapsedIdx = r.uniform() < 0.45f ? r.irange(0, n - 1) : -1;
  float a0 = r.range(0, TWO_PI_F);
  float hx = 0.0f, hz = 0.0f;
  for (int i = 0; i < n; i++) {
    float a = a0 + i * (TWO_PI_F / n) + r.range(-0.25f, 0.25f);
    float d = r.range(6.0f, 7.5f);
    float x = std::cos(a) * d, z = std::sin(a) * d;
    // doors face the shared hearth in the middle
    igloo(b, x, z, r.range(2.0f, 2.6f), a + PI + r.range(-0.3f, 0.3f), i == collapsedIdx);
  }
  hearth(b, hx, hz, 0.9f);
  // windbreak: a curved wall of snow blocks on the windward side
  float wa = a0 + PI / n;
  for (int i = 0; i < 9; i++) {
    float a = wa - 0.6f + 1.2f * i / 8.0f, d = 11.0f;
    float x = std::cos(a) * d, z = std::sin(a) * d;
    vec3 tng(-std::sin(a), 0, std::cos(a));
    for (int lvl = 0; lvl < 2; lvl++) {
      if (lvl == 1 && r.uniform() < 0.3f) continue;
      float y = b.ground(x, z) + 0.2f + lvl * 0.38f;
      b.box(vec3(x, y, z), tng, vec3(0, 1, 0), vec3(std::cos(a), 0, std::sin(a)), vec3(0.62f, 0.19f, 0.25f), 0.05f,
            jit(r, C_SNOWBLOCK, 0.03f));
    }
    b.collider(x, z, 0.6f);
  }
  {
    float a = wa + PI + r.range(-0.4f, 0.4f), d = r.range(3.0f, 4.0f);
    sled(b, std::cos(a) * d, std::sin(a) * d, a + PI * 0.5f);
  }
  {
    float a = wa + PI * 0.6f, d = 9.5f;
    fishRack(b, std::cos(a) * d, std::sin(a) * d, a, r.uniform() < 0.3f);
  }
  // spears stuck in the snow, a skull with tusks
  for (int i = 0; i < 2; i++) {
    float a = r.range(0, TWO_PI_F), d = r.range(2.0f, 3.0f);
    vec3 p = b.onGround(std::cos(a) * d, std::sin(a) * d, -0.3f);
    vec3 tip = p + vec3(r.range(-0.3f, 0.3f), 2.1f, r.range(-0.3f, 0.3f));
    b.tube({p, tip}, {0.03f, 0.02f}, 4, C_WOOD * 0.7f, C_WOOD * 0.8f, 0, 0, true);
  }
  {
    float a = r.range(0, TWO_PI_F), d = r.range(12.0f, 14.0f);
    float x = std::cos(a) * d, z = std::sin(a) * d;
    mammothSkull(b, vec3(x, b.ground(x, z) - 0.2f, z), r.range(0, TWO_PI_F), r.range(0.8f, 1.0f), true);
    b.collider(x, z, 0.8f);
  }
  b.spawn(CR_HOPPER, 12.0f, -8.0f, 2);
}

// ================================================================= FROZEN MAMMOTH (mountains)
// A mammoth caught in an old ice mound: head, tusks and trunk break out of a heap of blue ice blocks,
// a hairy flank shows through a crack.
void buildFrozenMammoth(Builder& b) {
  Rng& r = b.r;
  const vec3 ICE(0.55f, 0.72f, 0.82f), ICE_W(0.80f, 0.87f, 0.92f), FUR(0.36f, 0.24f, 0.15f);
  // the ice mound: big tumbled blocks
  for (int i = 0; i < 16; i++) {
    float a = r.range(0, TWO_PI_F), d = r.range(0.0f, 5.5f);
    float x = std::cos(a) * d - 1.0f, z = std::sin(a) * d * 0.8f;
    float sz = r.range(1.4f, 2.6f) * (1.0f - d / 9.0f);
    float yaw = r.range(0, TWO_PI_F);
    vec3 ax(std::cos(yaw), 0, std::sin(yaw)), az(-ax.z, 0, ax.x);
    vec3 ay = normalize(vec3(r.range(-0.4f, 0.4f), 1.0f, r.range(-0.4f, 0.4f)));
    float y = b.ground(x, z) + sz * r.range(0.2f, 1.0f) * (1.0f - d / 8.0f) * 1.6f;
    b.box(vec3(x, y, z), ax, ay, az, vec3(sz, sz * r.range(0.5f, 0.9f), sz * r.range(0.6f, 1.0f)), 0.12f,
          lerp(ICE, ICE_W, r.uniform() * 0.6f), vec3(-1), 0.04f);
  }
  // the head emerging at the front (+x)
  float g = b.ground(3.2f, 0.0f);
  vec3 head(3.6f, g + 2.6f, 0.0f);
  b.blob(head, vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(1.1f, 1.25f, 0.95f), 1, FUR, 0.06f, 0.08f, true);
  b.blob(head + vec3(-0.4f, 0.9f, 0), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(0.7f, 0.55f, 0.6f), 1, FUR * 0.9f,
         0.06f, 0.08f, true);  // the domed crown
  // trunk hanging down and curling at the tip
  b.tube({head + vec3(0.9f, -0.3f, 0), head + vec3(1.3f, -1.2f, 0.1f), head + vec3(1.35f, -2.1f, 0.15f), head + vec3(1.6f, -2.45f, 0.2f)},
         {0.32f, 0.24f, 0.16f, 0.1f}, 6, FUR * 0.95f, FUR * 0.8f, 0, 0, false, true);
  for (int k = -1; k <= 1; k += 2) {
    tusk(b, head + vec3(0.8f, -0.6f, 0.45f * k), vec3(0.9f, -0.5f, 0.35f * k), 3.4f, 0.55f, 0.13f);
    // a small dark eye
    b.blob(head + vec3(0.75f, 0.15f, 0.62f * k), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(0.08f, 0.06f, 0.06f), 0,
           vec3(0.06f, 0.05f, 0.05f), 0.0f, 0.0f, false);
  }
  // hairy flank through a crack, and the back line breaking the ice
  b.blob(vec3(0.3f, g + 2.4f, 0.4f), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(2.6f, 1.6f, 1.5f), 1, FUR * 0.85f, 0.08f,
         0.1f, true);
  b.collider(0.0f, 0.0f, 4.2f);
  b.collider(4.0f, 0.0f, 1.4f);
}


// ================================================================= shared: flat pools
// Flat pool surface (tar, spring water) bounded by the given outline (centre colour cIn, rim colour cOut).
void poolSurface(Builder& b, vec3 c, const std::vector<vec3>& rim, vec3 cIn, vec3 cOut) {
  vec3 up(0, 1, 0);
  uint32_t ci = b.m.add(c, up, cIn, 0.0f);
  uint32_t first = (uint32_t)b.m.v.size();
  for (const vec3& p : rim) b.m.add(p, up, jit(b.r, cOut, 0.03f), 0.0f);
  uint32_t n = (uint32_t)rim.size();
  for (uint32_t k = 0; k < n; k++) b.m.tri(ci, first + (k + 1) % n, first + k);
}
// lobed outline radii (one per direction), smoothed so neighbouring lobes blend
std::vector<float> lobes(Rng& r, int n, float amt) {
  std::vector<float> w(n), s(n);
  for (int k = 0; k < n; k++) w[k] = 1.0f + r.range(-amt, amt);
  for (int k = 0; k < n; k++) s[k] = (w[(k + n - 1) % n] + 2.0f * w[k] + w[(k + 1) % n]) * 0.25f;
  return s;
}

// ================================================================= NESTING GROUND
void nest(Builder& b, float x, float z, float R, int eggs, bool hatched, vec3 eggC) {
  Rng& r = b.r;
  const vec3 MUD(0.42f, 0.34f, 0.23f), LINING(0.47f, 0.40f, 0.26f), TWIG(0.38f, 0.30f, 0.20f);
  const int N = 10;
  float g = b.gmin(x, z, R * 1.2f);
  std::vector<float> lb = lobes(r, N, 0.12f);
  const float rr[3] = {R * 1.3f, R, R * 0.6f}, yy[3] = {-0.2f, 0.42f, 0.2f};
  std::vector<std::vector<vec3>> rings(3, std::vector<vec3>(N));
  for (int l = 0; l < 3; l++)
    for (int k = 0; k < N; k++) {
      float a = k * (TWO_PI_F / N);
      rings[l][k] = vec3(x + std::cos(a) * rr[l] * lb[k], g + yy[l] + r.range(-0.04f, 0.04f), z + std::sin(a) * rr[l] * lb[k]);
    }
  b.loft(rings, MUD, LINING, vec3(-1), 0.08f, true, false, -0.12f);  // the cap is the bowl floor
  // twigs and fern litter on the rim
  for (int i = 0; i < 7; i++) {
    float a = r.range(0, TWO_PI_F), t = r.range(-0.6f, 0.6f);
    vec3 p = vec3(x + std::cos(a) * R, g + 0.42f, z + std::sin(a) * R);
    vec3 d(-std::sin(a + t), r.range(-0.1f, 0.15f), std::cos(a + t));
    b.tube({p - d * 0.45f, p + d * 0.45f}, {0.035f, 0.025f}, 3, TWIG, TWIG * 0.9f);
  }
  // the clutch, in a ring in the bowl, or the shells left by the hatchlings
  for (int i = 0; i < eggs; i++) {
    float a = i * (TWO_PI_F / eggs) + r.range(-0.2f, 0.2f), d = eggs > 4 ? R * 0.32f : R * 0.2f;
    vec3 c(x + std::cos(a) * d, g + 0.3f, z + std::sin(a) * d);
    vec3 col = jit(r, eggC, 0.05f);
    if (hatched) {
      vec3 ax(std::cos(a), 0, std::sin(a)), az(-ax.z, 0, ax.x);
      b.blob(c + vec3(0, -0.06f, 0), ax, vec3(0, 1, 0), az, vec3(0.15f, 0.08f, 0.13f), 0, col, 0.05f, 0.25f, false);
    } else {
      vec3 up = normalize(vec3(std::cos(a) * 0.35f, 1.0f, std::sin(a) * 0.35f));  // leaning towards the rim
      vec3 ax, az;
      basisFromUp(up, vec3(1, 0, 0), ax, az);
      b.blob(c + up * 0.12f, ax, up, az, vec3(0.13f, 0.21f, 0.13f), 1, col, 0.03f, 0.02f, false, vec3(-1), 0, 1, 0.15f);
    }
  }
  b.collider(x, z, R * 1.1f);
}

void buildNests(Builder& b) {
  Rng& r = b.r;
  float dry = b.bw[BI_SAVANNA] + b.bw[BI_DESERT];
  vec3 eggC = dry > 0.4f ? vec3(0.82f, 0.76f, 0.62f) : vec3(0.64f, 0.72f, 0.68f);
  int want = r.irange(5, 8), np = 0;
  float px[8], pz[8];
  for (int i = 0; i < 40 && np < want; i++) {
    float a = r.range(0, TWO_PI_F), d = r.range(0.0f, 10.5f);
    float x = std::cos(a) * d, z = std::sin(a) * d;
    bool ok = true;
    for (int j = 0; j < np; j++) ok = ok && (x - px[j]) * (x - px[j]) + (z - pz[j]) * (z - pz[j]) > 4.4f * 4.4f;
    if (!ok) continue;
    px[np] = x; pz[np] = z; np++;
    nest(b, x, z, r.range(1.1f, 1.5f), r.irange(4, 7), r.uniform() < 0.3f, eggC);
  }
  // broken shells and trampled tufts between the nests
  for (int i = 0; i < 10; i++) {
    float a = r.range(0, TWO_PI_F), d = r.range(2.0f, 13.0f);
    float x = std::cos(a) * d, z = std::sin(a) * d;
    vec3 ax(std::cos(a), 0, std::sin(a)), az(-ax.z, 0, ax.x);
    b.blob(b.onGround(x, z, 0.02f), ax, vec3(0, 1, 0), az, vec3(0.12f, 0.05f, 0.1f), 0, jit(r, eggC, 0.06f), 0.05f, 0.3f, false);
  }
  for (int i = 0; i < 12; i++) {
    float a = r.range(0, TWO_PI_F), d = r.range(3.0f, 15.0f);
    tuft(b, std::cos(a) * d, std::sin(a) * d, 5, 0.25f, 0.55f, vec3(0.34f, 0.40f, 0.18f), vec3(0.62f, 0.62f, 0.34f));
  }
  // the parents graze nearby; little egg thieves lurk
  b.spawn(dry > 0.4f || b.bw[BI_PLAINS] > 0.4f ? CR_CERATOPS : CR_DUCKBILL, 15.0f, 4.0f, 3);
  b.spawn(CR_COMPY, -12.0f, -8.0f, 2);
}

// ================================================================= TAR PIT
void buildTarPit(Builder& b) {
  Rng& r = b.r;
  const vec3 TAR(0.030f, 0.028f, 0.026f), TAR_RIM(0.07f, 0.06f, 0.05f), MUD(0.22f, 0.18f, 0.13f);
  const vec3 WOOD(0.46f, 0.43f, 0.39f);
  float R = r.range(5.0f, 6.5f);
  const int N = 22;
  std::vector<float> lb = lobes(r, N, 0.2f);
  std::vector<vec3> mud(N), tar(N);
  for (int k = 0; k < N; k++) {
    float a = k * (TWO_PI_F / N);
    float c = std::cos(a), s = std::sin(a);
    mud[k] = b.onGround(c * R * lb[k] * 1.35f, s * R * lb[k] * 1.35f, 0.03f);
    tar[k] = b.onGround(c * R * lb[k], s * R * lb[k], 0.06f);
  }
  // an oily mud ring under the black pool
  for (int k = 0; k < N; k++) {
    int k2 = (k + 1) % N;
    b.tri2(mud[k], mud[k2], tar[k2], jit(r, MUD, 0.05f), 0, 0, 0);
    b.tri2(mud[k], tar[k2], tar[k], jit(r, MUD * 0.8f, 0.05f), 0, 0, 0);
  }
  poolSurface(b, b.onGround(0, 0, 0.06f), tar, TAR, TAR_RIM);
  // slow bubbles
  for (int i = 0; i < 9; i++) {
    float a = r.range(0, TWO_PI_F), d = r.range(0.0f, R * 0.75f), s = r.range(0.12f, 0.35f);
    b.blob(b.onGround(std::cos(a) * d, std::sin(a) * d, 0.04f), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1),
           vec3(s, s * 0.55f, s), 0, TAR * 2.5f, 0.02f, 0.04f, false);
  }
  // the trapped: a mammoth skull half sunk, ribs and a leg bone sticking out of the tar
  float ya = r.range(0, TWO_PI_F);
  vec3 sk = b.onGround(std::cos(ya) * R * 0.35f, std::sin(ya) * R * 0.35f, -0.35f);
  mammothSkull(b, sk, ya + r.range(-0.8f, 0.8f), 1.2f, true);
  b.collider(sk.x, sk.z, 1.0f);
  float rb = ya + PI + r.range(-0.6f, 0.6f);
  for (int i = 0; i < 5; i++) {
    float x = std::cos(rb) * R * 0.4f + std::cos(rb + 1.57f) * (i - 2) * 0.55f;
    float z = std::sin(rb) * R * 0.4f + std::sin(rb + 1.57f) * (i - 2) * 0.55f;
    vec3 p = b.onGround(x, z, 0.0f);
    float h = r.range(0.7f, 1.4f) * (1.0f - std::fabs(i - 2.0f) * 0.15f);
    vec3 lean(std::cos(rb) * 0.5f, 0, std::sin(rb) * 0.5f);
    b.tube({p, p + vec3(0, h * 0.7f, 0) + lean * 0.3f, p + vec3(0, h, 0) + lean}, {0.09f, 0.07f, 0.04f}, 4,
           C_BONE_OLD * 0.55f, C_BONE_OLD, 0, 0, true);
  }
  {
    float a = r.range(0, TWO_PI_F), d = R * 0.55f;
    vec3 p = b.onGround(std::cos(a) * d, std::sin(a) * d, 0.0f);
    vec3 dir = normalize(vec3(r.range(-0.6f, 0.6f), 1.0f, r.range(-0.6f, 0.6f)));
    b.tube({p, p + dir * 1.3f}, {0.11f, 0.09f}, 5, C_BONE_OLD * 0.5f, C_BONE_OLD, 0, 0, true);
    b.blob(p + dir * 1.35f, vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(0.17f), 0, C_BONE_OLD, 0.04f, 0.15f, false);
  }
  for (int i = 0; i < 4; i++) {
    float a = r.range(0, TWO_PI_F), d = R * r.range(1.4f, 2.2f);
    looseBone(b, std::cos(a) * d, std::sin(a) * d, r.range(0.6f, 1.3f), r.range(0.05f, 0.1f));
  }
  // a dead tree leaning over the pool
  {
    float a = r.range(0, TWO_PI_F), d = R * 1.3f;
    vec3 p = b.onGround(std::cos(a) * d, std::sin(a) * d, -0.2f);
    vec3 in(-std::cos(a), 0, -std::sin(a));
    float H = r.range(5.0f, 7.0f);
    vec3 top = p + vec3(0, H, 0) + in * (H * 0.3f);
    b.tube({p, p + vec3(0, H * 0.5f, 0) + in * (H * 0.08f), top}, {0.3f, 0.2f, 0.08f}, 6, WOOD * 0.8f, WOOD, 0, 0, true);
    for (int k = 0; k < 4; k++) {
      float t = r.range(0.45f, 0.85f), ba = r.range(0, TWO_PI_F);
      vec3 s0 = p + (top - p) * t;
      vec3 s1 = s0 + vec3(std::cos(ba), r.range(0.3f, 0.9f), std::sin(ba)) * r.range(1.0f, 2.0f);
      b.tube({s0, s1}, {0.09f, 0.03f}, 4, WOOD, WOOD * 1.05f, 0, 0, true);
    }
    b.collider(p.x, p.z, 0.4f);
  }
  b.spawn(b.bw[BI_TUNDRA] + b.bw[BI_CONIFER] > 0.4f ? CR_FOX : CR_COMPY, R + 7.0f, 2.0f, 2);
}

// ================================================================= HOT SPRINGS
// travertine basin: a lobed, bulging rim of mineral crust rising from the ground to 'top', brim-full of warm water
void springBasin(Builder& b, float x, float z, float R, float top, vec3 rimC, vec3 wIn, vec3 wOut) {
  Rng& r = b.r;
  const int N = 18;
  std::vector<float> lb = lobes(r, N, 0.16f);
  float g = b.gmin(x, z, R * 1.5f);
  float h = top - g;
  std::vector<std::vector<vec3>> rings(4, std::vector<vec3>(N));
  std::vector<vec3> water(N);
  for (int k = 0; k < N; k++) {
    float a = k * (TWO_PI_F / N), c = std::cos(a) * lb[k], s = std::sin(a) * lb[k];
    rings[0][k] = vec3(x + c * R * 1.55f, g - 0.2f, z + s * R * 1.55f);              // foot spreading on the ground
    rings[1][k] = vec3(x + c * R * 1.18f, g + h * 0.55f, z + s * R * 1.18f);         // bulging flank
    rings[2][k] = vec3(x + c * R * 1.02f, top + r.range(0.0f, 0.04f), z + s * R * 1.02f);  // rimstone lip
    rings[3][k] = vec3(x + c * R * 0.94f, top - 0.04f, z + s * R * 0.94f);
    water[k] = vec3(x + c * R * 0.95f, top - 0.06f, z + s * R * 0.95f);
  }
  b.loft(rings, lerp(rimC, vec3(0.80f, 0.50f, 0.26f), 0.45f), rimC, vec3(-1), 0.05f, false, false);
  poolSurface(b, vec3(x, top - 0.06f, z), water, wIn, wOut);
}

void buildHotSprings(Builder& b) {
  Rng& r = b.r;
  const vec3 CREAM(0.90f, 0.84f, 0.70f), ORANGE(0.82f, 0.52f, 0.26f);
  const vec3 DEEP(0.06f, 0.36f, 0.56f), CLEAR(0.28f, 0.66f, 0.70f), GREEN(0.36f, 0.60f, 0.42f), AMBER(0.80f, 0.60f, 0.28f);
  // a cascade of basins stepping down along local +z, each overflowing into the next
  const int NB = 4;
  float bx = 0.0f, bz = -7.0f, top = 1.5f;
  for (int i = 0; i < NB; i++) {
    float t = (float)i / (NB - 1);
    float R = lerpf(2.3f, 3.6f, t) * r.range(0.9f, 1.1f);
    springBasin(b, bx, bz, R, b.ground(bx, bz) + top, lerp(CREAM, ORANGE, t * 0.6f), lerp(DEEP, GREEN, t), lerp(CLEAR, AMBER, t));
    if (top > 0.7f) b.collider(bx, bz, R);
    float R2 = lerpf(2.3f, 3.6f, (float)(i + 1) / (NB - 1));
    bz += (R + R2) * 0.95f;
    bx += r.range(-1.6f, 1.6f);
    top *= 0.6f;
  }
  // the vent: a white sinter cone in the top basin
  {
    float g = b.ground(0.0f, -7.0f);
    b.blob(vec3(0.0f, g + 1.45f, -7.0f), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(0.6f, 0.35f, 0.6f), 1, CREAM * 1.05f,
           0.04f, 0.15f, false);
  }
  // mineral runoff: orange and cream crust spreading below the last basin
  for (int i = 0; i < 12; i++) {
    float x = bx + r.range(-3.5f, 3.5f), z = bz + r.range(-1.0f, 5.0f), sz = r.range(0.8f, 1.8f);
    vec3 c = b.onGround(x, z, 0.04f);
    float a = r.range(0, TWO_PI_F);
    vec3 d1(std::cos(a) * sz, 0, std::sin(a) * sz), d2(std::cos(a + 2.1f) * sz, 0, std::sin(a + 2.1f) * sz);
    vec3 d3(std::cos(a + 4.2f) * sz, 0, std::sin(a + 4.2f) * sz);
    b.tri2(c + d1, c + d2, c + d3, jit(r, lerp(ORANGE, CREAM, r.uniform()), 0.06f), 0, 0, 0);
  }
  // sinter boulders around
  for (int i = 0; i < 6; i++) {
    float a = r.range(0, TWO_PI_F), d = r.range(8.0f, 13.0f), sz = r.range(0.4f, 0.9f);
    float x = std::cos(a) * d, z = std::sin(a) * d - 2.0f;
    b.rock(b.onGround(x, z, sz * 0.2f), vec3(sz, sz * 0.6f, sz * 0.8f), 0, jit(r, CREAM * 0.9f, 0.06f), ORANGE);
  }
  if (b.bw[BI_MOUNTAIN] > 0.5f) b.spawn(CR_IBEX, 12.0f, 6.0f, 3);
  else if (b.bw[BI_TUNDRA] > 0.4f) b.spawn(CR_MAMMOTH, 16.0f, 8.0f, 2);
  else b.spawn(CR_DEER, 14.0f, 6.0f, 3);
}

// ================================================================= BEACHED SKELETON (local +Z faces the water)
void buildBeachedSkeleton(Builder& b) {
  Rng& r = b.r;
  const vec3 WEED(0.20f, 0.26f, 0.12f);
  // a mosasaur washed up long ago: the spine lies along the beach, the tail curling towards the water
  float L = r.range(11.0f, 14.0f);
  float x0 = -L * 0.55f, x1 = L * 0.45f;
  float bend = r.range(0.6f, 1.2f);
  auto spineZ = [&](float x) { float t = (x - x0) / (x1 - x0); return bend * (1.0f - t) * (1.0f - t) * 2.0f - 0.4f; };
  for (float x = x0; x <= x1; x += 0.42f) {
    float t = (x - x0) / (x1 - x0);
    float size = lerpf(0.07f, 0.2f, smoothstepf(0.0f, 0.45f, t)) * (1.0f - 0.25f * smoothstepf(0.8f, 1.0f, t));
    float z = spineZ(x), g = b.ground(x, z);
    vertebra(b, vec3(x, g + size * 0.7f, z), vec3(1, 0, spineZ(x + 0.2f) - spineZ(x - 0.2f)), size, g, t > 0.3f && t < 0.85f);
    if (((int)(t * 20)) % 3 == 0) b.collider(x, z, 0.45f);
  }
  // ribs: on the upper (seaward) side they arch over the spine and rest on the sand; most of the others are buried
  for (float x = x0 + L * 0.42f; x < x1 - 1.0f; x += 0.5f) {
    if (r.uniform() < 0.2f) continue;
    float z = spineZ(x), g = b.ground(x, z);
    float span = r.range(1.2f, 1.9f) * (1.0f - std::fabs(x - (x0 + L * 0.65f)) / L);
    std::vector<vec3> path;
    std::vector<float> rad;
    for (int k = 0; k <= 5; k++) {
      float phi = 0.15f + 2.6f * k / 5.0f;
      path.push_back(vec3(x - 0.25f * k / 5.0f, g + 0.2f + std::sin(phi) * span * 0.6f, z + (1.0f - std::cos(phi)) * span * 0.55f));
      rad.push_back(lerpf(0.07f, 0.04f, k / 5.0f));
    }
    b.tube(path, rad, 4, boneCol(b, 1.0f), lerp(C_BONE_OLD, C_BONE, 0.5f), 0, 0, true);
  }
  // long jaws, the lower one slipped aside, full of conical teeth
  {
    float z = spineZ(x1), g = b.ground(x1 + 1.4f, z);
    vec3 skull(x1 + 1.5f, g + 0.35f, z);
    b.blob(skull, vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(1.4f, 0.32f, 0.42f), 1, boneCol(b, 0.8f), 0.05f, 0.12f,
           false, vec3(-1), 0, 1, 0.3f);
    vec3 jaw(x1 + 1.7f, g + 0.12f, z + 0.75f);
    b.blob(jaw, normalize(vec3(1, 0, 0.25f)), vec3(0, 1, 0), normalize(vec3(-0.25f, 0, 1)), vec3(1.5f, 0.14f, 0.2f), 1,
           boneCol(b, 0.3f), 0.05f, 0.1f, false);
    for (int i = 0; i < 9; i++) {
      float u = -0.9f + 0.22f * i;
      for (int s = -1; s <= 1; s += 2) {
        vec3 tb = skull + vec3(u, -0.22f, s * 0.3f * (1.0f - (u + 0.9f) * 0.25f));
        b.tube({tb, tb + vec3(0.03f, -0.16f, 0)}, {0.035f, 0.004f}, 3, C_IVORY, C_IVORY, 0, 0);
      }
    }
    b.collider(skull.x, skull.z, 1.0f);
  }
  // four paddles of small bones splayed on the sand
  for (int p = 0; p < 4; p++) {
    float x = p < 2 ? x1 - 1.8f : x0 + L * 0.45f, side = (p & 1) ? 1.0f : -1.0f;
    float z = spineZ(x) + side * 0.9f;
    float a = side * r.range(0.6f, 1.2f) + (p < 2 ? 0.4f : -0.4f);
    vec3 d(std::sin(a) * 0.4f, 0, side * std::cos(a));
    for (int k = 0; k < 6; k++)
      for (int f = -1; f <= 1; f++) {
        vec3 c = b.onGround(x + d.x * k * 0.32f + f * 0.12f * k * 0.2f, z + d.z * k * 0.32f, 0.04f);
        float len = 0.24f - 0.025f * k;
        b.tube({c - d * len * 0.5f, c + d * len * 0.5f}, {0.04f, 0.035f}, 3, boneCol(b, 0.2f), boneCol(b, 0.2f));
      }
  }
  // dried seaweed draped over bones and sand, a few shells
  for (int i = 0; i < 12; i++) {
    float x = r.range(x0, x1 + 2.0f), z = spineZ(x) + r.range(-2.5f, 3.5f);
    vec3 p = b.onGround(x, z, 0.05f);
    float a = r.range(0, TWO_PI_F), l = r.range(0.6f, 1.4f);
    vec3 d(std::cos(a) * l, 0.02f, std::sin(a) * l), s(-std::sin(a) * 0.09f, 0, std::cos(a) * 0.09f);
    b.quad2(p - s, p + s, p + d + s * 0.4f, p + d - s * 0.4f, jit(r, WEED, 0.12f), 0, 0, 0, 0);
  }
  for (int i = 0; i < 10; i++) {
    float x = r.range(x0 - 2.0f, x1 + 3.0f), z = r.range(-3.0f, 5.0f);
    b.blob(b.onGround(x, z, 0.02f), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(0.09f, 0.04f, 0.08f), 0,
           jit(r, vec3(0.86f, 0.76f, 0.70f), 0.08f), 0.06f, 0.2f, false);
  }
  b.spawn(CR_CRAB, 2.0f, 4.0f, 3);
  b.spawn(CR_CRAB, -6.0f, 6.0f, 2);
}

// ================================================================= PETRIFIED FOREST
vec3 petrifiedCol(Rng& r) {
  static const vec3 PAL[5] = {{0.60f, 0.36f, 0.27f}, {0.50f, 0.40f, 0.42f}, {0.66f, 0.54f, 0.42f}, {0.48f, 0.42f, 0.38f},
                              {0.70f, 0.48f, 0.30f}};
  return jit(r, PAL[r.irange(0, 4)], 0.05f);
}
void stoneLog(Builder& b, float x, float z, float yaw, float len, float rad) {
  Rng& r = b.r;
  vec3 dir(std::cos(yaw), 0, std::sin(yaw));
  float t = 0.0f;
  while (t < len) {
    float sl = std::min(r.range(1.2f, 2.6f), len - t + 0.2f);
    float rr = rad * (1.0f - 0.35f * t / len);
    float tc = t + sl * 0.5f;
    float px = x + dir.x * tc, pz = z + dir.z * tc;
    float roll = r.uniform() < 0.25f ? r.range(0.4f, 1.2f) : 0.0f;  // a segment that rolled off the line
    px += -dir.z * roll;
    pz += dir.x * roll;
    float yaw2 = yaw + r.range(-0.15f, 0.15f) + (roll > 0 ? r.range(-0.6f, 0.6f) : 0.0f);
    vec3 d2(std::cos(yaw2), 0, std::sin(yaw2)), up(0, 1, 0), side = cross(d2, up);
    vec3 c(px, b.ground(px, pz) + rr * 0.8f, pz);
    // round, knotty trunk section: three rings, the middle one a little swollen
    const int N = 10;
    std::vector<std::vector<vec3>> rings(3, std::vector<vec3>(N));
    for (int k = 0; k < N; k++) {
      float a = k * (TWO_PI_F / N);
      vec3 out = up * std::cos(a) + side * std::sin(a);
      for (int l = 0; l < 3; l++)
        rings[l][k] = c + d2 * ((l - 1) * 0.5f * sl) + out * (rr * r.range(0.9f, 1.05f) * (l == 1 ? 1.04f : 1.0f));
    }
    vec3 col = petrifiedCol(r);
    b.loft(rings, col, col * 1.08f, vec3(-1), 0.1f, true, true);
    b.collider(px, pz, rr);
    t += sl + r.range(0.04f, 0.3f);
  }
}
void buildPetrifiedForest(Builder& b) {
  Rng& r = b.r;
  // the trunks all fell the same way, long ago
  float fall = r.range(0, TWO_PI_F);
  int nl = r.irange(6, 9);
  for (int i = 0; i < nl; i++) {
    float a = r.range(0, TWO_PI_F), d = r.range(0.0f, 13.0f);
    stoneLog(b, std::cos(a) * d, std::sin(a) * d, fall + r.range(-0.4f, 0.4f), r.range(5.0f, 12.0f), r.range(0.35f, 0.7f));
  }
  // standing stumps with jagged tops
  for (int i = 0; i < 4; i++) {
    float a = r.range(0, TWO_PI_F), d = r.range(3.0f, 15.0f);
    float x = std::cos(a) * d, z = std::sin(a) * d, rad = r.range(0.5f, 0.95f), h = r.range(0.6f, 1.8f);
    float g = b.gmin(x, z, rad);
    const int N = 8;
    std::vector<std::vector<vec3>> rings(2, std::vector<vec3>(N));
    for (int k = 0; k < N; k++) {
      float an = k * (TWO_PI_F / N), j = r.range(0.9f, 1.08f);
      rings[0][k] = vec3(x + std::cos(an) * rad * 1.1f * j, g - 0.3f, z + std::sin(an) * rad * 1.1f * j);
      rings[1][k] = vec3(x + std::cos(an) * rad * j, g + h * r.range(0.7f, 1.0f), z + std::sin(an) * rad * j);
    }
    vec3 col = petrifiedCol(r);
    b.loft(rings, col * 0.9f, col, vec3(-1), 0.07f, true, false);
    b.collider(x, z, rad);
  }
  // chips of stone wood scattered around
  for (int i = 0; i < 26; i++) {
    float a = r.range(0, TWO_PI_F), d = r.range(1.0f, 17.0f), s = r.range(0.08f, 0.25f);
    float x = std::cos(a) * d, z = std::sin(a) * d, ya = r.range(0, TWO_PI_F);
    vec3 ax(std::cos(ya), 0, std::sin(ya)), az(-ax.z, 0, ax.x);
    b.box(b.onGround(x, z, s * 0.3f), ax, vec3(0, 1, 0), az, vec3(s * 1.6f, s * 0.6f, s), 0.2f, petrifiedCol(r));
  }
  b.spawn(b.bw[BI_DESERT] > 0.5f ? CR_SAILBACK : CR_LIZARD, 8.0f, -10.0f, 2);
  b.spawn(CR_LIZARD, -6.0f, 7.0f, 2);
}

// ================================================================= BARROW (burial mound, entrance on local +Z)
void buildBarrow(Builder& b) {
  Rng& r = b.r;
  vec3 stone = jit(r, vec3(0.50f, 0.49f, 0.45f), 0.05f);
  float a = barrowRadius(b.s);
  // kerb of stones around the foot of the mound, open at the entrance
  int nk = r.irange(16, 22);
  for (int i = 0; i < nk; i++) {
    float an = (float)i / nk * TWO_PI_F + r.range(-0.06f, 0.06f);
    float x = std::cos(an) * a * 0.9f, z = std::sin(an) * a * 0.9f;
    if (z > a * 0.5f && std::fabs(x) < 3.2f) continue;  // the passage
    float sz = r.range(0.35f, 0.6f);
    b.rock(b.onGround(x, z, sz * 0.2f), vec3(sz, sz * 0.75f, sz * 0.8f), 0, jit(r, stone, 0.07f), C_LICHEN);
    if (sz > 0.5f) b.collider(x, z, sz);
  }
  // the passage cut into the front of the mound, lined with upright slabs, closed by a lintel over the dark doorway
  float zd = a * 0.44f, gd = b.ground(0.0f, zd) - 0.15f;
  const float H = 1.5f;
  for (int sd = -1; sd <= 1; sd += 2) {
    for (int k = 0; k < 2; k++) {
      float z = zd + 0.7f + k * 1.35f;
      slab(b, vec3(sd * 1.05f, b.ground(sd * 1.05f, z), z), vec3(0, 0, 1), 1.25f, 0.35f, H + 0.5f - k * 0.3f,
           sd * r.range(-0.08f, 0.02f), jit(r, stone, 0.06f));
      b.collider(sd * 1.05f, z, 0.45f);
    }
  }
  b.box(vec3(0.0f, gd + H + 0.2f, zd + 0.25f), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(1.45f, 0.22f, 0.4f), 0.12f,
        jit(r, stone, 0.05f), C_LICHEN);
  {
    vec3 dark(0.025f, 0.022f, 0.02f), n(0, 0, 1);
    uint32_t i0 = b.m.add(vec3(-0.75f, gd - 0.3f, zd), n, dark, 0), i1 = b.m.add(vec3(0.75f, gd - 0.3f, zd), n, dark, 0);
    uint32_t i2 = b.m.add(vec3(0.75f, gd + H, zd), n, dark, 0), i3 = b.m.add(vec3(-0.75f, gd + H, zd), n, dark, 0);
    b.m.tri(i0, i1, i2);
    b.m.tri(i0, i2, i3);
  }
  // a lone standing stone on the summit, and grass tufts on the mound
  if (r.uniform() < 0.6f) {
    float x = r.range(-1.0f, 1.0f), z = r.range(-1.5f, 0.5f);
    menhir(b, vec3(x, b.ground(x, z) - 0.1f, z), vec3(0, 1, 0), vec3(1, 0, 0), 0.8f, 0.5f, r.range(1.6f, 2.4f), stone);
    b.collider(x, z, 0.5f);
  }
  for (int i = 0; i < 20; i++) {
    float an = r.range(0, TWO_PI_F), d = r.range(0.0f, a * 1.1f);
    tuft(b, std::cos(an) * d, std::sin(an) * d, 6, 0.3f, 0.7f, vec3(0.30f, 0.42f, 0.18f), vec3(0.60f, 0.66f, 0.34f));
  }
  b.spawn(CR_HOPPER, -6.0f, a + 4.0f, 2);
}

// ================================================================= DWELLINGS: old huts, houses, manors
// Abandoned homes, in the materials of their biome. Walls are made of solid box pieces, each with its own box
// collider, so the doorways can be walked through and the rooms entered.

// Piece of masonry between heights y0..y1 at (x, z) along direction t (half length hl, half thickness ht), laid
// in courses of blocks ('course' metres, 0: one block), with one box collider for the whole piece.
void wallPiece(Builder& b, float x, float z, vec3 t, float hl, float ht, float y0, float y1, vec3 col, vec3 moss,
               float course = 0.0f) {
  if (y1 - y0 < 0.08f) return;
  vec3 n(-t.z, 0, t.x);
  float y = y0;
  while (y < y1 - 0.02f) {
    float h = course > 0 ? course * b.r.range(0.75f, 1.25f) : y1 - y0;
    if (y + h > y1 - course * 0.4f) h = y1 - y;  // no sliver on top
    float in = course > 0 ? b.r.range(0.0f, 0.03f) : 0.0f;  // blocks not quite flush
    b.box(vec3(x, y + h * 0.5f, z) + n * b.r.range(-in, in), t, vec3(0, 1, 0), n, vec3(hl - 0.015f, h * 0.5f - 0.012f, ht - in),
          0.03f, jit(b.r, col, course > 0 ? 0.07f : 0.0f), moss, 0.05f, false);
    y += h;
  }
  b.boxCollider(x, z, hl, ht, std::atan2(t.z, t.x), y0 - 0.3f, y1);
}

// Straight wall from a to c (xz) standing on 'base' (NAN: on the ground), cut into vertical strips of about 'sw'
// metres, each sunk into the ground. top(u) gives the height of the wall at u (0..L along it, before ruin). Openings: [u0, u1] x [y0, y1] holes (doors, windows).
// 'ruin' 0..1 breaks the top down unevenly, a few strips down to stubs. Returns the strip tops (for rubble).
struct Opening { float u0, u1, y0, y1; };
template <class TopFn>
void stoneWall(Builder& b, vec2 a, vec2 c, float base, float T, float sw, TopFn top, const std::vector<Opening>& op,
               float ruin, vec3 stone, vec3 moss, float course = 0.0f) {
  Rng& r = b.r;
  vec2 d = c - a;
  float L = std::sqrt(d.x * d.x + d.y * d.y);
  vec3 t(d.x / L, 0, d.y / L);
  int n = std::max(1, (int)(L / sw + 0.5f));
  float w = L / n;
  float ph = r.range(0, 10), drop = 0;
  for (int i = 0; i < n; i++) {
    float u = (i + 0.5f) * w;
    float H = top(u);
    // ruin: a slow wobble plus breaks; 0 keeps the wall whole
    float wob = 0.5f + 0.3f * std::sin(u * 0.9f + ph) + 0.2f * std::sin(u * 2.3f + ph * 1.7f);
    if (r.uniform() < 0.12f * ruin) drop = r.range(0.5f, 1.0f);
    drop *= 0.6f;
    float k = clampf(ruin * (wob * 0.9f + drop), 0.0f, 0.95f);
    vec2 p = a + d * (u / L);
    float g = b.ground(p.x, p.y) - 0.3f, sb = std::isnan(base) ? g : base;
    float h = sb + H * (1.0f - k) + r.range(-0.05f, 0.05f);
    vec3 col = jit(r, stone, 0.06f) * (i & 1 ? 0.96f : 1.02f);
    float y = std::min(sb, g);
    // holes of the openings overlapping this strip (openings are snapped to whole strips by their centre)
    for (const Opening& o : op) {
      if (u < o.u0 || u > o.u1) continue;
      wallPiece(b, p.x, p.y, t, w * 0.5f, T * 0.5f, y, std::min(h, sb + o.y0), col, moss, course);
      y = sb + o.y1;
    }
    wallPiece(b, p.x, p.y, t, w * 0.5f, T * 0.5f, y, h, col, moss, course);
    if (k > 0.35f && r.uniform() < 0.5f) {  // fallen stones at the foot of a broken stretch
      float side = r.uniform() < 0.5f ? -1.0f : 1.0f;
      vec3 q = vec3(p.x, 0, p.y) + vec3(-t.z, 0, t.x) * (side * r.range(0.6f, 1.6f)) + t * r.range(-0.4f, 0.4f);
      float s = r.range(0.18f, 0.32f);
      b.box(b.onGround(q.x, q.z, s * 0.5f), t, vec3(0, 1, 0), vec3(-t.z, 0, t.x), vec3(s * 1.3f, s * 0.6f, s), 0.3f,
            jit(r, stone, 0.08f), moss, 0.06f, false);
    }
  }
}

// Gabled roof over a w x l rectangle (ridge along local x, yaw 0), eaves at height e, ridge 'rise' above them.
// 'gone' 0..1: share of the roof cover fallen in, leaving the rafters (and some of those gone too).
void gableRoof(Builder& b, vec3 c, float hx, float hz, float e, float rise, float gone, vec3 cover, vec3 wood) {
  Rng& r = b.r;
  const float over = 0.35f;
  int nr = std::max(3, (int)(hx * 2.0f / 0.9f));
  vec3 ridgeA = c + vec3(-hx - over, e + rise, 0), ridgeB = c + vec3(hx + over, e + rise, 0);
  if (r.uniform() > gone * 0.6f) plank(b, ridgeA, ridgeB, 0.18f, 0.18f, wood);
  for (int i = 0; i <= nr; i++) {
    float x = -hx - over * 0.5f + (2.0f * hx + over) * i / nr;
    for (int s = -1; s <= 1; s += 2) {
      if (r.uniform() < gone * 0.45f) continue;
      vec3 top = c + vec3(x, e + rise, 0), eave = c + vec3(x, e - over * rise / hz, s * (hz + over));
      plank(b, eave, top, 0.12f, 0.14f, wood * r.range(0.85f, 1.0f));
    }
  }
  // cover: panels between the rafters, some missing (the holes widen with 'gone')
  for (int i = 0; i < nr; i++) {
    float x0 = -hx - over + (2.0f * (hx + over)) * i / nr, x1 = -hx - over + (2.0f * (hx + over)) * (i + 1) / nr;
    for (int s = -1; s <= 1; s += 2) {
      int bands = 3;
      for (int k = 0; k < bands; k++) {
        if (r.uniform() < gone * (0.6f + 0.25f * (bands - 1 - k))) continue;  // holes open from the ridge down
        float v0 = (float)k / bands, v1 = (float)(k + 1) / bands;
        auto P = [&](float x, float v) {
          float z = s * (hz + over) * (1.0f - v);
          return c + vec3(x, e - over * rise / hz + (rise + over * rise / hz) * v + 0.08f, z);
        };
        vec3 p0 = P(x0, v0), p1 = P(x1, v0), p2 = P(x1, v1), p3 = P(x0, v1);
        vec3 col = jit(r, cover, 0.07f);
        vec3 nn = normalize(cross(p1 - p0, p3 - p0));
        if (nn.y < 0) nn = -nn;
        vec3 off = nn * 0.07f;
        b.tri(p0 + off, p1 + off, p2 + off, c, col, 0, 0, 0);
        b.tri(p0 + off, p2 + off, p3 + off, c, col, 0, 0, 0);
        b.tri2(p0, p1, p2, col * 0.7f, 0, 0, 0);
        b.tri2(p0, p2, p3, col * 0.7f, 0, 0, 0);
      }
    }
  }
}

// a young tree that took root in the ruin (trunk + a few leafy clumps)
void ruinTree(Builder& b, float x, float z, float H, vec3 leaf) {
  Rng& r = b.r;
  vec3 base = b.onGround(x, z, -0.1f);
  vec3 lean(r.range(-0.4f, 0.4f), 0, r.range(-0.4f, 0.4f));
  vec3 top = base + vec3(0, H, 0) + lean;
  b.tube({base, base + vec3(0, H * 0.5f, 0) + lean * 0.4f, top}, {0.14f, 0.1f, 0.06f}, 5, C_BARK, C_BARK * 0.9f, 0, 0.3f);
  for (int i = 0; i < 4; i++) {
    vec3 p = top + vec3(r.range(-1.1f, 1.1f), r.range(-0.9f, 0.3f), r.range(-1.1f, 1.1f));
    b.blob(p, vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(r.range(0.8f, 1.2f), r.range(0.6f, 0.9f), r.range(0.8f, 1.2f)), 1,
           leaf, 0.08f, 0.15f, true, vec3(-1), 0.6f, 2.0f);
  }
  b.collider(base.x, base.z, 0.18f);
}

void rubble(Builder& b, float x, float z, float R, int n, vec3 stone) {
  Rng& r = b.r;
  for (int i = 0; i < n; i++) {
    float a = r.range(0, TWO_PI_F), d = R * std::sqrt(r.uniform());
    float px = x + std::cos(a) * d, pz = z + std::sin(a) * d, s = r.range(0.15f, 0.35f);
    vec3 t(std::cos(a * 3.0f), 0, std::sin(a * 3.0f));
    b.box(b.onGround(px, pz, s * 0.3f), t, vec3(0, 1, 0), vec3(-t.z, 0, t.x), vec3(s * 1.4f, s * 0.55f, s), 0.35f,
          jit(r, stone, 0.08f), C_LICHEN, 0.06f, false);
  }
}

// Style of the dwellings by biome: dry lands build in sun-dried mud brick under flat roofs or thatch, the cold
// north in logs, the rest in field stone.
enum DwellStyle { DS_STONE, DS_ADOBE, DS_LOG, DS_THATCH };
int dwellStyle(const Builder& b, bool hut) {
  float dry = b.bw[BI_DESERT] + b.bw[BI_SAVANNA], wet = b.bw[BI_JUNGLE];
  if (hut) return (dry + wet > 0.5f) ? DS_THATCH : DS_LOG;
  return dry > 0.5f ? DS_ADOBE : DS_STONE;
}
const vec3 C_ADOBE(0.70f, 0.55f, 0.40f);
const vec3 C_FIELDSTONE(0.50f, 0.48f, 0.44f);
const vec3 C_SLATE(0.30f, 0.31f, 0.33f);
const vec3 C_SHINGLE(0.40f, 0.32f, 0.24f);

// ---------------------------------------------------------------- old hut
// Log cabin (temperate and cold lands) with a sagging shingle roof, or a round mud hut under a conical thatch
// (dry and jungle lands); a woodpile or a broken fence, a cold hearth inside.
void logCabin(Builder& b, float hx, float hz, float collapse) {
  Rng& r = b.r;
  const float lr = 0.15f;      // log radius
  int courses = 9;             // ~2.4 m walls
  float doorHalf = 0.55f, doorTop = 1.9f;
  for (int c = 0; c < courses; c++) {
    float y = lr + c * lr * 1.75f;
    bool alongX = (c & 1) == 0;
    for (int s = -1; s <= 1; s += 2) {
      // the wall on +z holds the doorway; the collapsed corner (+x, -z) loses its upper logs
      bool door = alongX && s > 0 && y < doorTop;
      float broken = collapse * (c >= courses - 4 ? 1.0f : 0.0f);
      vec3 logCol = jit(r, C_BARK * 1.2f, 0.08f);
      if (alongX) {
        float z = s * hz;
        float x0 = -hx - 0.35f, x1 = hx + 0.35f;
        if (broken > 0.5f && s < 0) x1 = r.range(-0.5f, 0.6f) * hx;
        if (door) {
          b.tube({vec3(x0, y, z), vec3(-doorHalf, y, z)}, {lr, lr * 0.95f}, 5, logCol, logCol * 0.9f, 0, 0, true, true, C_WOOD);
          b.tube({vec3(doorHalf, y, z), vec3(x1, y, z)}, {lr, lr * 0.95f}, 5, logCol, logCol * 0.9f, 0, 0, true, true, C_WOOD);
        } else {
          b.tube({vec3(x0, y, z), vec3(x1, y, z)}, {lr, lr * 0.95f}, 5, logCol, logCol * 0.9f, 0, 0, true, true, C_WOOD);
        }
      } else {
        float x = s * hx;
        float z0 = -hz - 0.35f, z1 = hz + 0.35f;
        if (broken > 0.5f && s > 0) z0 = r.range(-0.3f, 0.5f) * hz;
        b.tube({vec3(x, y, z0), vec3(x, y, z1)}, {lr, lr * 0.95f}, 5, logCol, logCol * 0.9f, 0, 0, true, true, C_WOOD);
      }
    }
  }
  float H = lr + (courses - 1) * lr * 1.75f + lr;
  // colliders: four walls, the doorway open
  b.boxCollider(0, -hz, hx + 0.3f, lr, 0, -0.3f, H);
  b.boxCollider(-hx, 0, lr, hz + 0.3f, 0, -0.3f, H);
  b.boxCollider(hx, 0, lr, hz + 0.3f, 0, -0.3f, H);
  float jamb = (hx + 0.35f - doorHalf) * 0.5f;  // the logs on each side of the doorway
  b.boxCollider(-doorHalf - jamb, hz, jamb, lr, 0, -0.3f, H);
  b.boxCollider(doorHalf + jamb, hz, jamb, lr, 0, -0.3f, H);
  // door lintel log and a fallen plank door
  b.tube({vec3(-doorHalf - 0.1f, doorTop + 0.1f, hz), vec3(doorHalf + 0.1f, doorTop + 0.1f, hz)}, {0.1f, 0.1f}, 4, C_WOOD * 0.7f,
         C_WOOD * 0.6f);
  plank(b, b.onGround(-0.4f, hz + 1.2f, 0.06f), b.onGround(0.5f, hz + 1.6f, 0.06f), 0.8f, 0.06f, C_WOOD * 0.6f);
  // roof: shingles on rafters, sagging and holed where the corner gave way
  gableRoof(b, vec3(0, 0, 0), hx, hz, H, hz * 0.75f, 0.15f + collapse * 0.6f, C_SHINGLE, C_WOOD * 0.6f);
  hearth(b, -hx * 0.4f, -hz * 0.3f, 0.5f);
}

void roundHut(Builder& b, float cx, float cz, float R, bool collapsed) {
  Rng& r = b.r;
  vec3 mud = jit(r, b.bw[BI_JUNGLE] > 0.4f ? vec3(0.45f, 0.36f, 0.26f) : C_ADOBE * 0.9f, 0.05f);
  int n = 12;
  float H = r.range(1.8f, 2.1f), doorA = PI * 0.5f;  // door towards +z
  for (int k = 0; k < n; k++) {
    float a = (k + 0.5f) * TWO_PI_F / n;
    float d = std::fabs(std::remainder(a - doorA, TWO_PI_F));
    vec3 t(-std::sin(a), 0, std::cos(a));
    float hl = PI * R / n + 0.03f;
    float h = H * (collapsed && d > 2.0f ? r.range(0.3f, 0.7f) : r.range(0.92f, 1.0f));
    if (d < 0.3f) {  // doorway: only the lintel band
      wallPiece(b, cx + std::cos(a) * R, cz + std::sin(a) * R, t, hl, 0.16f, 1.6f, h, mud, vec3(-1));
      continue;
    }
    wallPiece(b, cx + std::cos(a) * R, cz + std::sin(a) * R, t, hl, 0.16f, -0.3f, h, mud, vec3(-1));
  }
  // conical thatch, slumped into the hut when collapsed
  vec3 C(cx, 0, cz);
  vec3 apex = C + vec3(r.range(-0.2f, 0.2f), H + R * 1.0f, r.range(-0.2f, 0.2f));
  if (collapsed) apex = C + vec3(R * 0.3f, H * 0.7f, -R * 0.2f);
  int m = 14;
  for (int k = 0; k < m; k++) {
    if (collapsed && (k % 4) == 1) continue;
    float a0 = k * TWO_PI_F / m, a1 = (k + 1) * TWO_PI_F / m;
    float er = R + 0.45f;
    vec3 e0 = C + vec3(std::cos(a0) * er, H - 0.25f, std::sin(a0) * er), e1 = C + vec3(std::cos(a1) * er, H - 0.25f, std::sin(a1) * er);
    vec3 col = jit(r, C_THATCH, 0.06f) * (collapsed ? 0.8f : 1.0f);
    b.tri(e0, e1, apex, C + vec3(0, H * 0.5f, 0), col, 0, 0, 0.05f);
    b.tri2(e0, e1, apex, col * 0.6f, 0, 0, 0.05f);
    vec3 p = (e0 + e1) * 0.5f, out = normalize(vec3(p.x - cx, 0, p.z - cz));  // shaggy eave
    b.tri2(e0, e1, p + out * 0.15f + vec3(0, -0.35f, 0), col * 0.85f, 0, 0, 0.12f);
  }
  hearth(b, cx, cz - R * 0.3f, 0.45f);
}

void buildHut(Builder& b) {
  Rng& r = b.r;
  int style = dwellStyle(b, true);
  float collapse = r.uniform() < 0.4f ? r.range(0.5f, 1.0f) : r.range(0.0f, 0.3f);
  if (style == DS_LOG) {
    float hx = r.range(2.4f, 3.0f), hz = r.range(1.9f, 2.3f);
    logCabin(b, hx, hz, collapse);
    // woodpile against the back wall and a stump with an axe-cut top
    for (int i = 0; i < 9; i++) {
      float x = -hx + 0.6f + (i % 5) * 0.45f, y = 0.15f + (i / 5) * 0.27f;
      b.tube({vec3(x, y, -hz - 0.55f), vec3(x + 0.05f, y, -hz - 1.25f)}, {0.13f, 0.13f}, 5, jit(r, C_BARK * 1.1f, 0.1f), C_BARK,
             0, 0, true, true, C_WOOD);
    }
    b.boxCollider(-hx + 1.5f, -hz - 0.9f, 1.2f, 0.4f, 0, -0.3f, 0.6f);
    float sx = hx + 2.0f, sz = hz + 1.5f;
    b.tube({b.onGround(sx, sz, -0.1f), b.onGround(sx, sz, 0.5f)}, {0.32f, 0.3f}, 7, C_BARK, C_BARK, 0, 0, true, false);
    b.collider(sx, sz, 0.35f);
  } else {
    float R = r.range(2.2f, 2.8f);
    roundHut(b, 0, 0, R, collapse > 0.5f);
    // a second, smaller hut, fallen in
    float a = r.range(-0.6f, 0.6f) + PI;
    roundHut(b, std::cos(a) * (R * 1.9f + 1.0f), std::sin(a) * (R * 1.9f + 1.0f), R * 0.7f, true);
  }
  // broken fence of stakes around a small yard
  float fr = 6.5f;
  for (int k = 0; k < 22; k++) {
    float a = k * TWO_PI_F / 22;
    if (r.uniform() < 0.35f || std::fabs(std::remainder(a - PI * 0.5f, TWO_PI_F)) < 0.3f) continue;
    float x = std::cos(a) * fr, z = std::sin(a) * fr * 0.85f;
    vec3 foot = b.onGround(x, z, -0.2f);
    vec3 lean(r.range(-0.25f, 0.25f), 0, r.range(-0.25f, 0.25f));
    pole(b, foot, foot + vec3(0, r.range(0.9f, 1.3f), 0) + lean, 0.05f, C_POLE);
  }
  for (int i = 0; i < 14; i++) {
    float an = r.range(0, TWO_PI_F), d = r.range(2.5f, 7.0f);
    tuft(b, std::cos(an) * d, std::sin(an) * d, 6, 0.3f, 0.8f, vec3(0.30f, 0.42f, 0.18f), vec3(0.62f, 0.66f, 0.34f));
  }
}

// ---------------------------------------------------------------- abandoned house
// A farmhouse of field stone under a slate roof (temperate lands), or of mud brick under a flat roof of
// beams (dry lands): a doorway and windows, a chimney on a gable, a roof partly fallen in, a yard wall.
void buildHouse(Builder& b) {
  Rng& r = b.r;
  bool adobe = dwellStyle(b, false) == DS_ADOBE;
  vec3 stone = adobe ? C_ADOBE : C_FIELDSTONE;
  vec3 moss = adobe ? vec3(-1) : C_MOSS;
  const float crs = adobe ? 0.0f : 0.42f;  // field stone in courses; mud brick plastered smooth
  float hx = r.range(3.6f, 4.6f), hz = r.range(2.6f, 3.1f), T = 0.55f;
  float eave = adobe ? r.range(2.8f, 3.2f) : r.range(2.6f, 3.0f), rise = adobe ? 0.0f : hz * r.range(0.7f, 0.85f);
  float ruin = r.range(0.15f, 0.55f), base = -0.3f;
  auto flat = [&](float) { return eave - base; };
  auto gable = [&](float u) { return eave - base + rise * (1.0f - std::fabs(u - hz) / hz); };
  // front (+z): door in the middle, a window each side; back: one window; gables: a small window each
  float dw = 0.8f, L = 2.0f * hx;
  std::vector<Opening> front = {{hx - dw, hx + dw, 0.0f, 2.1f}, {hx * 0.35f - 0.45f, hx * 0.35f + 0.45f, 1.0f, 2.0f},
                                {L - hx * 0.35f - 0.45f, L - hx * 0.35f + 0.45f, 1.0f, 2.0f}};
  std::vector<Opening> back = {{hx * 0.6f, hx * 0.6f + 0.9f, 1.0f, 2.0f}};
  std::vector<Opening> side = {{hz - 0.4f, hz + 0.4f, 1.2f, 2.0f}};
  float sw = 0.8f;
  stoneWall(b, vec2(-hx, hz), vec2(hx, hz), base, T, sw, flat, front, ruin, stone, moss, crs);
  stoneWall(b, vec2(hx, -hz), vec2(-hx, -hz), base, T, sw, flat, back, ruin, stone, moss, crs);
  if (adobe) {
    stoneWall(b, vec2(-hx, -hz), vec2(-hx, hz), base, T, sw, flat, side, ruin, stone, moss, crs);
    stoneWall(b, vec2(hx, hz), vec2(hx, -hz), base, T, sw, flat, side, ruin * 1.4f, stone, moss, crs);
  } else {
    stoneWall(b, vec2(-hx, -hz), vec2(-hx, hz), base, T, sw, gable, side, ruin * 0.5f, stone, moss, crs);
    stoneWall(b, vec2(hx, hz), vec2(hx, -hz), base, T, sw, gable, side, ruin * 1.4f, stone, moss, crs);
    // chimney on the -x gable
    float ch = eave + rise + 0.8f;
    wallPiece(b, -hx - 0.1f, 0, vec3(0, 0, 1), 0.45f, 0.5f, base, ch, stone * 0.95f, moss, crs);
  }
  // roof
  float gone = r.range(0.3f, 0.75f);
  if (adobe) {  // flat roof of beams (vigas) poking out of the walls, a few still carrying their mat of sticks
    int nv = (int)(hz * 2.0f / 0.6f);
    for (int i = 0; i <= nv * 2; i++) {
      if (r.uniform() < gone * 0.6f) continue;
      float x = -hx + 0.3f + (2.0f * hx - 0.6f) * i / (nv * 2);
      float y = eave - 0.15f;
      if (r.uniform() < gone * 0.3f) {  // fallen in, one end on the floor
        pole(b, vec3(x, y, -hz - 0.3f), b.onGround(x + r.range(-0.5f, 0.5f), hz * r.range(-0.2f, 0.6f), 0.1f), 0.09f, C_POLE);
        continue;
      }
      pole(b, vec3(x, y, -hz - 0.5f), vec3(x, y, hz + 0.5f), 0.09f, C_POLE);
      if (r.uniform() > gone) plank(b, vec3(x - 0.3f, y + 0.12f, -hz), vec3(x + 0.3f, y + 0.12f, -hz), 2.0f * hz, 0.06f, C_THATCH * 0.8f);
    }
  } else {
    gableRoof(b, vec3(0, 0, 0), hx + T * 0.5f, hz + T * 0.5f, eave, rise, gone, C_SLATE, C_WOOD * 0.55f);
  }
  // inside: fallen roof timbers and slates, a hearth, weeds
  for (int i = 0; i < 3; i++) {
    vec3 p0 = b.onGround(r.range(-hx, hx) * 0.7f, -hz * 0.7f, 0.1f), p1 = b.onGround(r.range(-hx, hx) * 0.7f, hz * 0.5f, 0.1f);
    p0.y += r.range(0.0f, 1.2f);
    pole(b, p0, p1, 0.08f, C_WOOD * 0.5f);
  }
  rubble(b, r.range(-hx, hx) * 0.5f, 0, 1.8f, 10, adobe ? C_ADOBE : C_SLATE * 1.2f);
  hearth(b, -hx + 1.2f, 0, 0.6f);
  for (int i = 0; i < 10; i++) tuft(b, r.range(-hx, hx) * 0.8f, r.range(-hz, hz) * 0.8f, 5, 0.3f, 0.7f, vec3(0.30f, 0.42f, 0.18f), vec3(0.60f, 0.64f, 0.32f));
  // yard: a low dry-stone wall (temperate) or mud wall (dry lands) in front, broken, with a gate gap
  float yr = hx + 5.0f, yz = hz + 6.0f;
  float brk[2] = {PI * 0.5f + r.range(0.8f, 1.4f), PI * 1.5f + r.range(-0.6f, 0.6f)};
  dryWall(b, 0, 2.0f, yr, yz, 2, PI * 0.5f, 0.12f, brk, 2, adobe ? C_ADOBE * 0.95f : C_FIELDSTONE, true);
  if (!adobe && r.uniform() < 0.7f) ruinTree(b, hx + 3.0f, -hz - 2.5f, r.range(4.0f, 6.0f), vec3(0.33f, 0.46f, 0.20f));
}

// ---------------------------------------------------------------- ruined manor
// A great house of dressed stone: a two-storey main block with rows of windows, a square corner tower with a
// stair winding up inside it to a lookout, a forecourt wall with gate piers. The roof is gone but for a few
// rafters, the upper floor survives as beams, and trees grow in the rooms.
void buildManor(Builder& b) {
  Rng& r = b.r;
  bool adobe = dwellStyle(b, false) == DS_ADOBE;
  vec3 stone = adobe ? C_ADOBE * 1.05f : vec3(0.50f, 0.47f, 0.41f);
  vec3 moss = adobe ? vec3(-1) : C_MOSS;
  float hx = r.range(8.0f, 9.5f), hz = r.range(4.8f, 5.6f), T = 0.7f, base = -0.4f;
  float H = r.range(6.6f, 7.4f), floor2 = 3.4f;
  float ruin = r.range(0.25f, 0.5f);
  auto full = [&](float) { return H - base; };
  // window rows: ground floor and upper floor, one bay every ~2.4 m; a door in the middle of the front
  float L = 2.0f * hx;
  int bays = (int)(L / 2.4f);
  std::vector<Opening> front, back;
  for (int i = 0; i < bays; i++) {
    float u = (i + 0.5f) * L / bays;
    bool door = i == bays / 2;
    front.push_back({u - (door ? 0.8f : 0.45f), u + (door ? 0.8f : 0.45f), door ? 0.0f : 1.1f, door ? 2.9f : 2.5f});
    front.push_back({u - 0.45f, u + 0.45f, floor2 + 1.0f, floor2 + 2.4f});
    if (i != 0) back.push_back({u - 0.45f, u + 0.45f, 1.1f, 2.5f});
    back.push_back({u - 0.45f, u + 0.45f, floor2 + 1.0f, floor2 + 2.4f});
  }
  std::vector<Opening> side = {{hz - 0.45f, hz + 0.45f, floor2 + 1.0f, floor2 + 2.4f}};
  std::vector<Opening> sideDoor = {{hz - 0.6f, hz + 0.6f, 0.0f, 2.6f}, {hz - 0.45f, hz + 0.45f, floor2 + 1.0f, floor2 + 2.4f}};
  float sw = 1.4f, crs = 1.1f;
  stoneWall(b, vec2(-hx, hz), vec2(hx, hz), base, T, sw, full, front, ruin, stone, moss, crs);
  stoneWall(b, vec2(hx, -hz), vec2(-hx, -hz), base, T, sw, full, back, ruin * 1.3f, stone, moss, crs);
  stoneWall(b, vec2(-hx, -hz), vec2(-hx, hz), base, T, sw, full, side, ruin * 0.6f, stone, moss, crs);
  stoneWall(b, vec2(hx, hz), vec2(hx, -hz), base, T, sw, full, sideDoor, ruin * 1.6f, stone, moss, crs);
  // string course between the floors and a cornice, where the wall still stands that high
  for (int s = -1; s <= 1; s += 2)
    for (int k = 0; k < bays; k++) {
      if (r.uniform() < 0.3f) continue;
      float x0 = -hx + k * L / bays, x1 = x0 + L / bays;
      wallPiece(b, (x0 + x1) * 0.5f, s * (hz + T * 0.5f + 0.06f), vec3(1, 0, 0), (x1 - x0) * 0.5f, 0.1f, floor2 - 0.1f, floor2 + 0.12f,
                stone * 1.08f, moss);
    }
  // inner wall dividing the halls, with a wide arch-less opening
  stoneWall(b, vec2(-hx * 0.2f, -hz), vec2(-hx * 0.2f, hz), base, 0.45f, sw, [&](float) { return floor2 + 0.4f - base; },
            {{hz - 0.8f, hz + 0.8f, 0.0f, 2.6f}}, 0.4f, stone * 0.97f, moss, crs);
  // upper floor: joists across the building, many fallen; a few planks still on them
  for (float x = -hx + 0.8f; x < hx - 0.5f; x += 1.1f) {
    float u = r.uniform();
    if (u < 0.35f) continue;
    if (u < 0.55f) {
      pole(b, vec3(x, floor2, -hz + 0.3f), b.onGround(x + r.range(-0.6f, 0.6f), r.range(-0.5f, 2.5f), 0.12f), 0.12f, C_WOOD * 0.5f);
      continue;
    }
    plank(b, vec3(x, floor2, -hz + 0.1f), vec3(x, floor2, hz - 0.1f), 0.22f, 0.24f, C_WOOD * 0.5f);
  }
  // roof: a few gaunt rafters left against the sky
  gableRoof(b, vec3(0, 0, 0), hx + T * 0.5f, hz + T * 0.5f, H - 0.2f, hz * 0.7f, 0.92f, C_SLATE, C_WOOD * 0.5f);
  // corner tower with a stair of stone blocks winding up its inside to a lookout under the parapet
  {
    const float th = 2.4f;  // half size; the tower stands against the front corner (-x, +z), its door to the front
    float tx = -hx - th + 0.35f, tz = hz + th - 0.35f, TH = H + r.range(3.0f, 4.0f);
    // the door sits off centre towards the court: the forecourt's side wall meets the tower front at its middle
    std::vector<Opening> tdoor = {{th + 0.5f, th + 1.65f, 0.0f, 2.4f}};
    std::vector<Opening> slit = {{th - 0.2f, th + 0.2f, TH - 3.0f, TH - 1.8f}};
    auto ttop = [&](float) { return TH - base; };
    // walls (outside faces), the door towards the courtyard (+z side)
    stoneWall(b, vec2(tx - th, tz + th), vec2(tx + th, tz + th), base, 0.6f, 1.2f, ttop, tdoor, 0.1f, stone * 0.95f, moss, 1.1f);
    stoneWall(b, vec2(tx + th, tz - th), vec2(tx - th, tz - th), base, 0.6f, 1.2f, ttop, slit, 0.1f, stone * 0.95f, moss, 1.1f);
    stoneWall(b, vec2(tx - th, tz - th), vec2(tx - th, tz + th), base, 0.6f, 1.2f, ttop, slit, 0.1f, stone * 0.95f, moss, 1.1f);
    stoneWall(b, vec2(tx + th, tz + th), vec2(tx + th, tz - th), base, 0.6f, 1.2f, ttop, slit, 0.1f, stone * 0.95f, moss, 1.1f);
    // parapet with crenels
    for (int s = 0; s < 4; s++)
      for (int k = 0; k < 4; k++) {
        if ((k & 1) || r.uniform() < 0.2f) continue;
        float u = -th + (k + 0.5f) * (2.0f * th / 4.0f);
        vec3 p = s == 0 ? vec3(tx + u, 0, tz + th) : s == 1 ? vec3(tx + u, 0, tz - th) : s == 2 ? vec3(tx - th, 0, tz + u) : vec3(tx + th, 0, tz + u);
        vec3 t = s < 2 ? vec3(1, 0, 0) : vec3(0, 0, 1);
        wallPiece(b, p.x, p.z, t, th / 4.0f, 0.3f, TH, TH + 0.8f, stone * 0.92f, moss);
      }
    // spiral stair: blocks rising 0.36 m each around the inner walls, ending on a landing under the parapet
    float inner = th - 0.3f - 0.55f;   // stair runs at this offset from the tower centre
    int steps = (int)((TH - 0.6f) / 0.36f);
    for (int i = 0; i < steps; i++) {
      float y = 0.36f * (i + 1);
      int side = (i / 5) % 4;               // five steps per side, turning at the corners
      float f = ((i % 5) + 0.5f) / 5.0f * 2.0f - 1.0f;
      float sx, sz;
      vec3 t;
      if (side == 0) { sx = f * inner; sz = -inner; t = vec3(1, 0, 0); }
      else if (side == 1) { sx = inner; sz = f * inner; t = vec3(0, 0, 1); }
      else if (side == 2) { sx = -f * inner; sz = inner; t = vec3(1, 0, 0); }
      else { sx = -inner; sz = -f * inner; t = vec3(0, 0, 1); }
      float stepHL = inner * 2.0f / 5.0f * 0.5f + 0.02f;
      b.box(vec3(tx + sx, y - 0.18f, tz + sz), t, vec3(0, 1, 0), vec3(-t.z, 0, t.x), vec3(stepHL, 0.18f, 0.55f), 0.02f,
            jit(r, stone, 0.05f) * 0.9f, moss, 0.05f, false);
      b.boxCollider(tx + sx, tz + sz, std::max(stepHL, 0.5f), 0.55f, std::atan2(t.z, t.x), y - 0.7f, y);
    }
    // lookout: a timber platform in the well of the stair, level with its last step
    float top = 0.36f * steps, pl = inner - 0.55f;
    b.box(vec3(tx, top - 0.12f, tz), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(pl, 0.12f, pl), 0.0f, C_WOOD * 0.5f,
          vec3(-1), 0.05f, true);
    b.boxCollider(tx, tz, pl, pl, 0, top - 0.25f, top);
    for (int i = 0; i < 4; i++)  // its posts
      pole(b, vec3(tx + ((i & 1) ? pl : -pl) * 0.9f, base, tz + ((i & 2) ? pl : -pl) * 0.9f),
           vec3(tx + ((i & 1) ? pl : -pl) * 0.9f, top - 0.2f, tz + ((i & 2) ? pl : -pl) * 0.9f), 0.1f, C_WOOD * 0.45f);
  }
  // forecourt: a wall in front with two gate piers, broken in places
  {
    float fz = hz + 9.0f, fx = hx + 2.0f, fh = 2.0f;
    auto low = [&](float) { return fh + 0.3f; };
    std::vector<Opening> gate = {{fx - 1.6f, fx + 1.6f, -1.0f, 9.0f}};
    stoneWall(b, vec2(-fx, fz), vec2(fx, fz), NAN, 0.5f, 1.0f, low, gate, 0.7f, stone * 0.95f, moss, 0.55f);
    stoneWall(b, vec2(-fx, hz + 2.0f * 2.4f), vec2(-fx, fz), NAN, 0.5f, 1.0f, low, {}, 0.8f, stone * 0.95f, moss, 0.55f);
    stoneWall(b, vec2(fx, fz), vec2(fx, hz + 0.5f), NAN, 0.5f, 1.0f, low, {}, 0.9f, stone * 0.95f, moss, 0.55f);
    for (int s = -1; s <= 1; s += 2) {
      float px = s * 1.9f;
      float g = b.ground(px, fz);
      wallPiece(b, px, fz, vec3(1, 0, 0), 0.5f, 0.5f, g - 0.3f, g + fh + 1.2f, stone * 1.05f, moss);
      if (r.uniform() < 0.6f) {  // the ball finial, perhaps fallen
        bool fell = r.uniform() < 0.5f;
        vec3 c = fell ? b.onGround(px + r.range(0.8f, 1.4f) * s, fz + r.range(0.5f, 1.5f), 0.3f) : vec3(px, g + fh + 1.5f, fz);
        b.blob(c, vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(0.35f), 1, stone * 1.05f, 0.04f, 0.05f, false, moss);
      }
    }
    // steps up to the front door
    for (int i = 0; i < 2; i++)
      b.box(vec3(0, -0.1f + 0.15f * i, hz + 1.3f - i * 0.45f), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1),
            vec3(1.6f - i * 0.3f, 0.15f, 0.45f), 0.02f, stone, moss, 0.05f, false);
  }
  // rubble heaps, trees and weeds in the rooms and the court
  rubble(b, hx * 0.5f, -hz * 0.2f, 2.5f, 14, stone);
  rubble(b, -hx * 0.6f, 0.0f, 2.0f, 10, stone);
  rubble(b, hx + 1.0f, 0.0f, 1.5f, 8, stone);
  vec3 leaf = adobe ? vec3(0.42f, 0.46f, 0.22f) : vec3(0.30f, 0.44f, 0.18f);
  ruinTree(b, hx * 0.45f, r.range(-2.0f, 2.0f), r.range(6.0f, 8.5f), leaf);
  if (r.uniform() < 0.7f) ruinTree(b, -hx * 0.55f, r.range(-2.0f, 2.0f), r.range(4.5f, 6.5f), leaf * 1.05f);
  ruinTree(b, r.range(-hx, hx) * 0.6f, hz + r.range(4.0f, 7.0f), r.range(5.0f, 7.0f), leaf * 0.95f);
  for (int i = 0; i < 26; i++) {
    float x = r.range(-hx - 2.0f, hx + 2.0f), z = r.range(-hz, hz + 8.0f);
    tuft(b, x, z, 5, 0.3f, 0.8f, vec3(0.30f, 0.42f, 0.18f), vec3(0.60f, 0.64f, 0.32f));
  }
  for (int i = 0; i < 6; i++) fernAt(b, b.onGround(r.range(-hx, hx) * 0.85f, r.range(-hz, hz) * 0.8f, 0.0f), r.range(0.6f, 1.0f), vec3(0.28f, 0.44f, 0.16f));
}

}  // namespace

void buildStructure(const StructureSite& s, const TerrainQuery& q, MeshData& out, std::vector<StructCollider>& colliders,
                    std::vector<StructSpawn>& spawns) {
  size_t start = out.v.size();
  Builder b(s, q, out);
  switch (s.type) {
    case ST_RUINS: buildRuins(b); break;
    case ST_STONE_CIRCLE: buildStoneCircle(b); break;
    case ST_CARCASS: buildCarcass(b); break;
    case ST_CAMP: buildCamp(b); break;
    case ST_GIANT_TREE: buildGiantTree(b); break;
    case ST_CAVE: buildCave(b); break;
    case ST_POND: buildPond(b); break;
    case ST_TARN: buildTarn(b); break;
    case ST_ROCK_ARCH: buildRockArch(b); break;
    case ST_OASIS: buildOasis(b); break;
    case ST_TEMPLE: buildTemple(b); break;
    case ST_CAIRN: buildCairns(b); break;
    case ST_SUNKEN_RUINS: buildSunkenRuins(b); break;
    case ST_DOLMEN: buildDolmen(b); break;
    case ST_FISH_CAMP: buildFishCamp(b); break;
    case ST_BONE_HUTS: buildBoneHuts(b); break;
    case ST_ROCK_SHELTER: buildRockShelter(b); break;
    case ST_STILT_HUTS: buildStiltHuts(b); break;
    case ST_SHRINE: buildShrine(b); break;
    case ST_CORRAL: buildCorral(b); break;
    case ST_WATCHTOWER: buildWatchtower(b); break;
    case ST_IGLOOS: buildIglooCamp(b); break;
    case ST_FROZEN_MAMMOTH: buildFrozenMammoth(b); break;
    case ST_NESTS: buildNests(b); break;
    case ST_TAR_PIT: buildTarPit(b); break;
    case ST_HOT_SPRINGS: buildHotSprings(b); break;
    case ST_BEACHED_SKELETON: buildBeachedSkeleton(b); break;
    case ST_PETRIFIED_FOREST: buildPetrifiedForest(b); break;
    case ST_BARROW: buildBarrow(b); break;
    case ST_HUT: buildHut(b); break;
    case ST_HOUSE: buildHouse(b); break;
    case ST_MANOR: buildManor(b); break;
    default: break;
  }
  b.finish(start, colliders, spawns);
}
