#include "worldgen.h"
#include <algorithm>
#include <cmath>

namespace {
// Biome centres in (temperature, humidity) space, both in [-1, 1].
const float BIOME_T[BI_COUNT] = {0.00f, 0.05f, 0.72f, -0.50f, 0.60f, 0.25f, 0.80f, -0.85f};
const float BIOME_H[BI_COUNT] = {-0.15f, 0.40f, 0.58f, 0.20f, -0.40f, 0.85f, -0.80f, -0.10f};

inline float terrace(float v, float step) {
  float k = v / step;
  float f = std::floor(k);
  float t = smoothstepf(0.40f, 0.60f, k - f);
  return (f + t) * step;
}
}  // namespace

void WorldGen::init(uint32_t s) {
  seed = s;
  Noise* all[] = {&nWarp, &nBase, &nHill, &nHillMask, &nRidge, &nMount, &nRiver, &nDetail, &nTemp,
                  &nHumid, &nForest, &nMoist, &nMeadow, &nSnow, &nPatch};
  for (int i = 0; i < (int)(sizeof(all) / sizeof(all[0])); i++) all[i]->seed(s * 31u + (uint32_t)i * 7919u + 1u);
  std::lock_guard<std::mutex> lk(siteMutex);
  siteCache.clear();
}

void WorldGen::climate(double x, double z, float& t, float& h) const {
  double wx = nWarp.fbm(x * 0.00045 + 11.0, z * 0.00045 - 7.0, 3) * 500.0;
  double wz = nWarp.fbm(x * 0.00045 - 31.0, z * 0.00045 + 5.0, 3) * 500.0;
  t = clampf(nTemp.fbm((x + wx) * 0.00034, (z + wz) * 0.00034, 4) * 3.4f, -1.0f, 1.0f);
  h = clampf(nHumid.fbm((x - wz) * 0.00034, (z + wx) * 0.00034, 4) * 3.4f, -1.0f, 1.0f);
  float mount = smoothstepf(0.12f, 0.5f, nMount.fbm(x * 0.00045, z * 0.00045, 3));
  t = clampf(t - mount * 0.35f, -1.0f, 1.0f);  // mountains are colder
}

void WorldGen::biomeWeights(double x, double z, float* w) const {
  float t, h;
  climate(x, z, t, h);
  float sum = 0, bestD = 1e9f;
  int best = 0;
  for (int b = 0; b < BI_COUNT; b++) {
    float dt = t - BIOME_T[b], dh = h - BIOME_H[b];
    float d2 = dt * dt + dh * dh;
    if (d2 < bestD) { bestD = d2; best = b; }
    float k = 1.0f - d2 / 0.30f;
    k = k > 0 ? k : 0;
    k = k * k * k;  // wide pure areas, transitions spread over a few hundred metres
    // tiny inverse-distance term: keeps weights continuous where no kernel reaches (no hard switch)
    k += 1e-6f / (d2 * d2 + 1e-4f);
    w[b] = k;
    sum += k;
  }
  (void)best;
  if (sum < 1e-12f) {
    for (int b = 0; b < BI_COUNT; b++) w[b] = 1.0f / BI_COUNT;
    return;
  }
  for (int b = 0; b < BI_COUNT; b++) w[b] /= sum;
}

float WorldGen::baseHeight(double x, double z, const float* wIn, float* riverOut) const {
  float wl[BI_COUNT];
  const float* w = wIn;
  if (!w) { biomeWeights(x, z, wl); w = wl; }

  double wx = nWarp.fbm(x * 0.0016, z * 0.0016, 3) * 140.0;
  double wz = nWarp.fbm(x * 0.0016 + 31.7, z * 0.0016 - 12.3, 3) * 140.0;
  double px = x + wx, pz = z + wz;

  float continent = nBase.fbm(px * 0.0007, pz * 0.0007, 4);
  float hills = nHill.fbm(px * 0.0050, pz * 0.0050, 5);
  float hillMask = smoothstepf(-0.25f, 0.35f, nHillMask.fbm(px * 0.0012, pz * 0.0012, 3));
  float ridge = nRidge.ridged(px * 0.0024, pz * 0.0024, 5);
  float r2 = ridge * ridge;
  float mount = smoothstepf(0.12f, 0.5f, nMount.fbm(x * 0.00045, z * 0.00045, 3));
  float detail = nDetail.fbm(x * 0.03, z * 0.03, 3);
  float common = continent * 17.0f + detail * 0.6f;

  float h = 0;
  for (int b = 0; b < BI_COUNT; b++) {
    if (w[b] < 0.002f) continue;
    float hb;
    switch (b) {
      case BI_PLAINS: hb = 17.0f + hills * (3.0f + 5.0f * hillMask) + r2 * 35.0f * mount; break;
      case BI_FOREST: hb = 18.0f + hills * (5.0f + 13.0f * hillMask) + r2 * 80.0f * mount; break;
      case BI_JUNGLE: hb = 17.0f + hills * (7.0f + 16.0f * hillMask) + r2 * 70.0f * mount; break;
      case BI_CONIFER: hb = 21.0f + hills * (6.0f + 14.0f * hillMask) + r2 * 120.0f * mount; break;
      case BI_SAVANNA: hb = 17.0f + hills * (2.5f + 5.0f * hillMask) + r2 * 35.0f * mount; break;
      case BI_MARSH: hb = WATER_LEVEL - 0.35f - common * 0.97f + hills * 2.8f + detail * 0.7f; break;  // shallow pools and humps
      case BI_DESERT: {
        float raw = 23.0f + hills * (12.0f + 18.0f * hillMask) + r2 * 110.0f * mount;
        hb = terrace(raw + common, 7.0f) - common;  // mesas and terraced cliffs
        break;
      }
      default: hb = 22.0f + hills * (5.0f + 9.0f * hillMask) + r2 * 80.0f * mount; break;  // tundra
    }
    h += w[b] * hb;
  }
  h += common;

  // Rivers: zero-crossings of a warped low-frequency noise carve valleys.
  double rx = x + wx * 1.4, rz = z + wz * 1.4;
  float rv = std::fabs(nRiver.fbm(rx * 0.0011, rz * 0.0011, 3));
  float strength = 1.0f - 0.75f * w[BI_DESERT];
  float valley = (1.0f - smoothstepf(0.0f, 0.13f, rv)) * strength;
  float channel = (1.0f - smoothstepf(0.010f, 0.032f, rv)) * strength;
  float floorH = WATER_LEVEL + 1.2f + hills * 1.5f;
  if (h > floorH) {
    float v = valley * valley;
    h = lerpf(h, floorH + (h - floorH) * 0.12f, v);
  }
  h = lerpf(h, WATER_LEVEL - 2.6f + detail * 0.4f, channel);
  if (riverOut) *riverOut = std::max(channel, valley * 0.5f);
  return h;
}

// ------------------------------------------------------------------ structures
TerrainQuery WorldGen::query() const {
  TerrainQuery q;
  q.ctx = (void*)this;
  q.height = [](void* c, double x, double z) { return ((const WorldGen*)c)->baseHeight(x, z, nullptr, nullptr); };
  q.biome = [](void* c, double x, double z, float* w) { ((const WorldGen*)c)->biomeWeights(x, z, w); };
  q.waterLevel = WATER_LEVEL;
  return q;
}

bool WorldGen::siteForRegion(int64_t rx, int64_t rz, StructureSite& s) const {
  uint64_t key = ((uint64_t)(uint32_t)rx) | ((uint64_t)(uint32_t)rz << 32);
  {
    std::lock_guard<std::mutex> lk(siteMutex);
    auto it = siteCache.find(key);
    if (it != siteCache.end()) { s = it->second.second; return it->second.first; }
  }
  StructureSite tmp{};
  // keep structures rare: only ~2/3 of the regions are even considered
  bool ok = (hash3u((int32_t)rx, (int32_t)rz, seed * 77u + 5u) % 100u) < 62u &&
            structureForRegion(rx, rz, seed, query(), tmp);
  std::lock_guard<std::mutex> lk(siteMutex);
  if (siteCache.size() > 20000) siteCache.clear();
  siteCache[key] = {ok, tmp};
  s = tmp;
  return ok;
}

void WorldGen::sitesInBox(double x0, double z0, double x1, double z1, std::vector<StructureSite>& out) const {
  const double M = 150.0;  // max structure influence radius
  int64_t rx0 = (int64_t)std::floor((x0 - M) / STRUCT_REGION), rx1 = (int64_t)std::floor((x1 + M) / STRUCT_REGION);
  int64_t rz0 = (int64_t)std::floor((z0 - M) / STRUCT_REGION), rz1 = (int64_t)std::floor((z1 + M) / STRUCT_REGION);
  for (int64_t rz = rz0; rz <= rz1; rz++)
    for (int64_t rx = rx0; rx <= rx1; rx++) {
      StructureSite s;
      if (!siteForRegion(rx, rz, s)) continue;
      if (s.x + s.radius < x0 || s.x - s.radius > x1 || s.z + s.radius < z0 || s.z - s.radius > z1) continue;
      out.push_back(s);
    }
}

float WorldGen::applySites(const std::vector<StructureSite>& sites, double x, double z, float h) {
  for (const StructureSite& s : sites) {
    double dx = x - s.x, dz = z - s.z;
    if (dx * dx + dz * dz < (double)s.radius * s.radius) h = structureTerrain(s, x, z, h);
  }
  return h;
}

float WorldGen::heightSlow(double x, double z) const {
  std::vector<StructureSite> sites;
  sitesInBox(x, z, x, z, sites);
  return applySites(sites, x, z, baseHeight(x, z, nullptr, nullptr));
}

// ------------------------------------------------------------------ vegetation & colour helpers
float WorldGen::forestMask(double x, double z) const {
  return smoothstepf(-0.22f, 0.25f, nForest.fbm(x * 0.0028, z * 0.0028, 4));
}
float WorldGen::moisture(double x, double z) const {
  return clampf(nMoist.fbm(x * 0.002, z * 0.002, 3) * 0.6f + 0.5f, 0.0f, 1.0f);
}
float WorldGen::meadow(double x, double z) const {
  return smoothstepf(0.1f, 0.4f, nMeadow.fbm(x * 0.004, z * 0.004, 3));
}

vec3 WorldGen::groundColor(double x, double z, vec3 n, float h, const float* w, float river) const {
  static const vec3 GRASS[BI_COUNT] = {
      {0.40f, 0.52f, 0.20f},  // plains
      {0.30f, 0.39f, 0.16f},  // forest
      {0.23f, 0.38f, 0.13f},  // jungle
      {0.31f, 0.32f, 0.19f},  // conifer
      {0.67f, 0.58f, 0.32f},  // savanna
      {0.31f, 0.35f, 0.17f},  // marsh
      {0.76f, 0.49f, 0.31f},  // desert sand
      {0.50f, 0.52f, 0.40f},  // tundra
  };
  float slope = 1.0f - n.y;
  float moist = moisture(x, z);
  float var = nPatch.fbm(x * 0.02, z * 0.02, 2);
  float fr = forestMask(x, z);

  vec3 c(0);
  for (int b = 0; b < BI_COUNT; b++) c += GRASS[b] * w[b];
  // moisture / patch variation
  c = c * (0.92f + 0.16f * moist + var * 0.10f);
  // meadows brighten plains & forest clearings; dense woods darken the floor
  float md = meadow(x, z) * (1.0f - fr) * (w[BI_PLAINS] + w[BI_FOREST]);
  c = lerp(c, vec3(0.43f, 0.56f, 0.19f), md * 0.45f);
  c = c * (1.0f - fr * 0.18f * (w[BI_FOREST] + w[BI_JUNGLE] + w[BI_CONIFER]));
  // savanna dry patches
  c = lerp(c, vec3(0.58f, 0.47f, 0.28f), w[BI_SAVANNA] * smoothstepf(0.1f, 0.5f, var) * 0.5f);

  vec3 dirt(0.42f, 0.33f, 0.22f);
  vec3 rock = lerp(vec3(0.46f, 0.44f, 0.40f), vec3(0.60f, 0.33f, 0.22f), w[BI_DESERT]);
  rock = lerp(rock, vec3(0.52f, 0.52f, 0.50f), w[BI_TUNDRA]);
  vec3 sand = lerp(vec3(0.70f, 0.63f, 0.46f), vec3(0.34f, 0.30f, 0.21f), w[BI_MARSH]);
  vec3 mud(0.33f, 0.29f, 0.21f);

  c = lerp(c, dirt, smoothstepf(0.22f, 0.38f, slope) * (1.0f - w[BI_DESERT] * 0.6f));
  // desert: red rock outcrops show through the sand on gentle slopes too
  c = lerp(c, rock * (0.95f + var * 0.2f), w[BI_DESERT] * smoothstepf(0.10f, 0.28f, slope));
  c = lerp(c, rock * (0.9f + var * 0.25f), smoothstepf(0.36f, 0.55f, slope));
  c = lerp(c, rock, smoothstepf(95.0f, 135.0f, h) * 0.8f);
  // snow: tundra patches and cold summits
  float t, hu;
  climate(x, z, t, hu);
  float snow = w[BI_TUNDRA] * smoothstepf(0.05f, 0.45f, nSnow.fbm(x * 0.006, z * 0.006, 3)) * 0.9f;
  snow = std::max(snow, smoothstepf(115.0f, 150.0f, h) * smoothstepf(0.2f, -0.5f, t));
  snow *= 1.0f - smoothstepf(0.45f, 0.7f, slope);
  c = lerp(c, vec3(0.90f, 0.92f, 0.95f), clampf(snow, 0.0f, 1.0f));
  // shores and water beds
  float shore = 1.0f - smoothstepf(WATER_LEVEL + 0.3f, WATER_LEVEL + 1.6f, h);
  c = lerp(c, sand, shore * (1.0f - w[BI_MARSH] * 0.5f));
  if (h < WATER_LEVEL) c = lerp(sand, mud, smoothstepf(WATER_LEVEL, WATER_LEVEL - 3.0f, h));
  (void)river;
  return c;
}

void WorldGen::grassParams(const float* w, vec3& tint, float& heightScale, float& density) const {
  static const float H[BI_COUNT] = {1.0f, 0.9f, 1.2f, 0.7f, 1.45f, 1.3f, 0.6f, 0.5f};
  static const float D[BI_COUNT] = {0.85f, 0.45f, 0.55f, 0.30f, 0.80f, 0.65f, 0.04f, 0.40f};
  static const vec3 T[BI_COUNT] = {{1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f}, {0.95f, 1.05f, 0.95f}, {1.0f, 1.0f, 1.0f},
                                   {1.15f, 1.05f, 0.85f}, {1.0f, 1.05f, 0.95f}, {1.1f, 1.0f, 0.85f}, {1.05f, 1.0f, 0.9f}};
  tint = vec3(0);
  heightScale = 0;
  density = 0;
  for (int b = 0; b < BI_COUNT; b++) {
    tint += T[b] * w[b];
    heightScale += H[b] * w[b];
    density += D[b] * w[b];
  }
}
