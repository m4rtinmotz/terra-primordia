#include "worldgen.h"
#include <algorithm>
#include <cmath>

namespace {
// Lowland biome centres in (temperature, humidity) space, both in [-1, 1]. BI_SNOW is not placed by
// climate: it comes from the macro elevation (see biomeWeightsFrom).
const float BIOME_T[BI_COUNT] = {0.05f, 0.00f, 0.70f, -0.50f, 0.55f, 0.30f, 0.75f, -0.80f, 0.0f};
const float BIOME_H[BI_COUNT] = {-0.20f, 0.40f, 0.50f, 0.20f, -0.35f, 0.75f, -0.65f, -0.15f, 0.0f};
// strength of each climate kernel: evens out the share of the land each biome gets
const float BIOME_K[BI_COUNT] = {1.0f, 1.25f, 0.9f, 1.0f, 1.0f, 1.5f, 0.8f, 0.45f, 0.0f};

inline float fractd(double v) { return (float)(v - std::floor(v)); }
inline float smooth01(float t) { t = clampf(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
}  // namespace

void WorldGen::init(uint32_t s) {
  seed = s;
  Noise* all[] = {&nWarp, &nBase, &nHill, &nHillMask, &nRidge, &nMount, &nRiver, &nDetail, &nTemp, &nHumid, &nForest,
                  &nMoist, &nMeadow, &nSnow, &nPatch, &nCont, &nCoast, &nPlateau, &nCanyon, &nDune, &nStrata};
  for (int i = 0; i < (int)(sizeof(all) / sizeof(all[0])); i++) all[i]->seed(s * 31u + (uint32_t)i * 7919u + 1u);
  // prevailing wind of the dune seas: one of 16 directions (table, no trig on the generation path)
  static const float DIRX[16] = {1.0f, 0.92388f, 0.70711f, 0.38268f, 0.0f, -0.38268f, -0.70711f, -0.92388f,
                                 -1.0f, -0.92388f, -0.70711f, -0.38268f, 0.0f, 0.38268f, 0.70711f, 0.92388f};
  int k = (int)(hash3u(7, 11, s) % 16u);
  duneDirX = DIRX[k];
  duneDirZ = DIRX[(k + 4) % 16];
  std::lock_guard<std::mutex> lk(siteMutex);
  siteCache.clear();
}

// ------------------------------------------------------------------ large scale fields
float WorldGen::continentRaw(double x, double z) const {
  double wx = nWarp.fbm(x * 0.0002 - 3.1, z * 0.0002 + 8.3, 3) * 900.0;
  double wz = nWarp.fbm(x * 0.0002 + 21.7, z * 0.0002 - 4.4, 3) * 900.0;
  // continents and seas of ~4-8 km, coastlines detailed by the higher octaves
  return nCont.fbm((x + wx) * 0.00016, (z + wz) * 0.00016, 7) * 1.8f + 0.16f;
}

float WorldGen::continent(double x, double z) const { return continentRaw(x, z); }

Macro WorldGen::macro(double x, double z) const {
  Macro m;
  m.cont = continentRaw(x, z);
  // ---- elevation: the land rises gently from the coast over ~2 km, rolls over regional uplands (~4 km) and,
  // here and there, climbs to rare highlands (broad massifs and plateaus ~1.5-3 km across, ~200-250 m high)
  double ex = nWarp.fbm(x * 0.0004 + 5.3, z * 0.0004 - 2.9, 2) * 500.0;
  double ez = nWarp.fbm(x * 0.0004 - 13.7, z * 0.0004 + 7.1, 2) * 500.0;
  float hinter = smoothstepf(0.02f, 0.75f, m.cont);
  float reg = smooth01(nBase.fbm((x + ex) * 0.00022 - 17.0, (z + ez) * 0.00022 + 23.0, 3) * 1.4f + 0.5f);
  float hf = nPlateau.fbm((x + ex) * 0.00024 + 3.3, (z + ez) * 0.00024 - 8.8, 3);
  float hl = smoothstepf(-0.02f, 0.28f, hf);
  m.high = hl;
  m.elev = hinter * (6.0f + 42.0f * reg + 225.0f * hl * smoothstepf(0.10f, 0.45f, m.cont));
  // ---- climate: broad climate zones (~10 km) broken into biomes of ~1-2 km. Neighbouring biomes stay
  // climatically related (no jungle next to the tundra).
  double wx = nWarp.fbm(x * 0.0008 + 11.0, z * 0.0008 - 7.0, 3) * 280.0;
  double wz = nWarp.fbm(x * 0.0008 - 31.0, z * 0.0008 + 5.0, 3) * 280.0;
  float tL = nTemp.fbm((x + wx) * 0.00009, (z + wz) * 0.00009, 3) * 2.6f;
  float tM = nTemp.fbm((x + wx) * 0.00065 + 41.0, (z + wz) * 0.00065 - 13.0, 3) * 1.5f;
  float hL = nHumid.fbm((x - wz) * 0.00011, (z + wx) * 0.00011, 3) * 1.8f;
  float hM = nHumid.fbm((x - wz) * 0.0007 - 23.0, (z + wx) * 0.0007 + 57.0, 3) * 2.2f;
  // spread the values (noise sums crowd around 0): every climate, so every biome, gets a fair share
  auto spread = [](float v) { v = clampf(v * 1.05f, -1.0f, 1.0f); return v * (1.5f - 0.5f * v * v); };
  m.temp0 = spread(tL + tM);
  m.humid = spread(hL + hM);
  m.temp = clampf(m.temp0 - m.elev * 0.0018f, -1.0f, 1.0f);  // highlands are cold
  // ---- snowy highlands: above a snow line that depends on the climate, with a ragged edge
  float edge = nSnow.fbm(x * 0.0035, z * 0.0035, 3) * 14.0f;
  float sl = snowLine(m.temp0);
  m.snow = smoothstepf(sl - 14.0f, sl + 16.0f, m.elev + edge);
  return m;
}

void WorldGen::climate(double x, double z, float& t, float& h) const {
  Macro m = macro(x, z);
  t = m.temp;
  h = m.humid;
}

void WorldGen::biomeWeightsFrom(const Macro& m, float* w) const {
  float sum = 0;
  float low = 1.0f - smoothstepf(14.0f, 32.0f, m.elev);  // wetlands only in the lowlands
  for (int b = 0; b < BI_COUNT; b++) {
    if (b == BI_SNOW) { w[b] = 0; continue; }
    float dt = m.temp - BIOME_T[b], dh = m.humid - BIOME_H[b];
    float d2 = dt * dt + dh * dh;
    float k = 1.0f - d2 / 0.30f;
    k = k > 0 ? k : 0;
    k = k * k * k * BIOME_K[b];  // wide pure areas, transitions spread over ~100-200 m
    // tiny inverse-distance term: keeps weights continuous where no kernel reaches (no hard switch)
    k += 1e-6f / (d2 * d2 + 1e-4f);
    w[b] = k;
    sum += k;
  }
  for (int b = 0; b < BI_COUNT; b++) w[b] = sum > 1e-12f ? w[b] / sum : 1.0f / (BI_COUNT - 1);
  // wetlands lie flat at the water level, so they only exist in the lowlands: above, their share goes to the
  // neighbouring biomes (after the normalisation, or it would come back)
  float moved = w[BI_MARSH] * (1.0f - low);
  if (moved > 0.0f) {
    w[BI_MARSH] -= moved;
    float rest = 1.0f - w[BI_MARSH] - moved;
    if (rest > 1e-4f) {
      for (int b = 0; b < BI_COUNT; b++)
        if (b != BI_MARSH && b != BI_SNOW) w[b] += moved * w[b] / rest;
    } else {
      w[BI_FOREST] += moved;
    }
  }
  float ws = m.snow;
  for (int b = 0; b < BI_COUNT; b++) w[b] *= 1.0f - ws;
  w[BI_SNOW] = ws;
}

void WorldGen::biomeWeights(double x, double z, float* w) const { biomeWeightsFrom(macro(x, z), w); }

// Cellular field of rounded mounds: every cell of 'cell' metres holds (with probability 'fill') one mound of
// random height and radius. Returns the highest mound value (0..1) and its cell hash in 'id'.
float WorldGen::domes(double x, double z, float cell, uint32_t salt, float fill, float& id) const {
  double fx = x / cell, fz = z / cell;
  int64_t ix = (int64_t)std::floor(fx), iz = (int64_t)std::floor(fz);
  float best = 0;
  id = 0;
  for (int dz = -1; dz <= 1; dz++)
    for (int dx = -1; dx <= 1; dx++) {
      uint32_t hs = hash3u((int32_t)(ix + dx), (int32_t)(iz + dz), seed * 0x9E37u + salt);
      Rng r(hs);
      if (r.uniform() > fill) continue;
      float cx = (float)((double)(ix + dx) + 0.15 + 0.7 * r.uniform() - fx);
      float cz = (float)((double)(iz + dz) + 0.15 + 0.7 * r.uniform() - fz);
      float height = r.range(0.45f, 1.0f);
      float rad = r.range(0.55f, 0.95f);
      float d2 = (cx * cx + cz * cz) / (rad * rad);
      if (d2 >= 1.0f) continue;
      float v = height * (1.0f - d2 * d2);  // steep sides, rounded top
      if (v > best) { best = v; id = (float)(hs & 0xffff) / 65535.0f; }
    }
  return best;
}

// Sea cliffs: on rocky coasts the land rises straight from the sea (never in wetlands). The term stays on
// inland, where it is just part of the coastal plain's height.
float WorldGen::rockyCoast(double x, double z) const { return smoothstepf(0.10f, 0.32f, nCoast.fbm(x * 0.0011, z * 0.0011, 3)); }

float WorldGen::cliffs(double x, double z, float cont, float marsh) const {
  float cliffK = rockyCoast(x, z) * (1.0f - marsh);
  float cliffH = 8.0f + 10.0f * smoothstepf(-0.3f, 0.4f, nCoast.fbm(x * 0.004 + 5.3, z * 0.004, 2));
  return cliffK * cliffH * smoothstepf(0.006f, 0.022f, cont);
}

// Ground of the snowy highlands before the peaks and the lakes (the knolls over the macro elevation), as in
// baseHeight without the fine detail. Frozen lakes take their ice level from it.
float WorldGen::snowGround(double x, double z, float* snow) const {
  Macro M = macro(x, z);
  double px = x + nWarp.fbm(x * 0.0016, z * 0.0016, 2) * 70.0;
  double pz = z + nWarp.fbm(x * 0.0016 + 31.7, z * 0.0016 - 12.3, 2) * 70.0;
  float rolling = nBase.fbm(px * 0.0021, pz * 0.0021, 3);
  float hills = nHill.fbm(px * 0.0055, pz * 0.0055, 3);
  float base = WATER_LEVEL - 1.5f + 3.5f * smoothstepf(0.0f, 0.07f, M.cont) + cliffs(x, z, M.cont, 0.0f);
  if (snow) *snow = M.snow;
  return base + smoothstepf(0.03f, 0.20f, M.cont) * (4.0f + hills * 5.0f + rolling * 6.0f + M.elev);
}

// Frozen lake basins of the snowy highlands: irregular round basins (~40-110 m) on a 260 m lattice.
// Returns 0 outside, rising to 1 in the middle of a lake, and the ice level of that lake: just below the
// lowest ground around the basin, so the ice always lies in a hollow (never perched above its shores). A lake
// only forms on fairly level ground well inside the snowy highlands; 'wide' is a 0..1 shelter around the
// lakes where the peaks fade out.
float WorldGen::lakes(double x, double z, float& level, float& wide) const {
  const double cell = 260.0;
  double fx = x / cell, fz = z / cell;
  int64_t ix = (int64_t)std::floor(fx), iz = (int64_t)std::floor(fz);
  float best = 0;
  wide = 0;
  level = 0;
  for (int dz = -1; dz <= 1; dz++)
    for (int dx = -1; dx <= 1; dx++) {
      uint32_t hs = hash3u((int32_t)(ix + dx), (int32_t)(iz + dz), seed * 0x7F4Au + 911u);
      Rng r(hs);
      if (r.uniform() > 0.8f) continue;
      double px = ((double)(ix + dx) + 0.25 + 0.5 * r.uniform()) * cell;
      double pz = ((double)(iz + dz) + 0.25 + 0.5 * r.uniform()) * cell;
      float rad = r.range(22.0f, 58.0f);
      float ddx = (float)(x - px), ddz = (float)(z - pz);
      float d = std::sqrt(ddx * ddx + ddz * ddz);
      if (d >= rad * 1.22f * 3.4f) continue;
      float lv = lakeLevel(ix + dx, iz + dz, px, pz, rad * 1.9f);
      if (lv < -1e8f) continue;
      // lobed outline: the radius wobbles with the direction (cheap, no trig)
      float wob = 1.0f + 0.22f * nPatch.noise(x * 0.025 + (double)(hs & 255), z * 0.025);
      float tw = d / (rad * wob * 3.4f);  // wide shelter: the peaks keep away from the lake
      if (tw < 1.0f) wide = std::max(wide, 1.0f - tw * tw);
      float t = d / (rad * wob * 1.9f);  // 1.9: the basin rim reaches out beyond the ice
      if (t >= 1.0f) continue;
      float v = 1.0f - t * t;
      if (v > best) { best = v; level = lv; }
    }
  return best;
}

// Ice level of one lake (basin radius R), or -1e9 if no lake forms there. Sampled on the ground around and
// inside the basin; cached per thread (a pure function of the seed and the lake, so the cache cannot change
// the result).
float WorldGen::lakeLevel(int64_t cellX, int64_t cellZ, double cx, double cz, float R) const {
  struct Entry { uint32_t seed; int64_t cx, cz; float level; };
  static thread_local std::vector<Entry> cache;
  for (const Entry& e : cache)
    if (e.cx == cellX && e.cz == cellZ && e.seed == seed) return e.level;
  static const float RX[8] = {1.0f, 0.70711f, 0.0f, -0.70711f, -1.0f, -0.70711f, 0.0f, 0.70711f};
  float snow = 0;
  float lo = snowGround(cx, cz, &snow), hi = lo, minSnow = snow;
  for (int ring = 0; ring < 2; ring++) {
    float rr = R * (ring == 0 ? 0.55f : 1.2f);
    for (int k = 0; k < 8; k++) {
      float g = snowGround(cx + RX[k] * rr, cz + RX[(k + 2) & 7] * rr, &snow);
      lo = std::min(lo, g);
      hi = std::max(hi, g);
      minSnow = std::min(minSnow, snow);
    }
  }
  // only on fairly level ground (no pit dug into a slope) well inside the snowy highlands
  float level = (hi - lo < 18.0f && minSnow > 0.9f) ? lo - 1.2f : -1e9f;
  if (cache.size() >= 256) cache.erase(cache.begin(), cache.begin() + 128);
  cache.push_back({seed, cellX, cellZ, level});
  return level;
}

// ------------------------------------------------------------------ relief
// Relief, from the largest scale down:
//  - macro elevation (see macro): coastal plains, regional uplands (~40 m), rare highlands (~200-250 m);
//  - per-biome landforms of tens of metres: gently rolling plains, rounded forest hills, jungle tower karst,
//    taiga ridges, savanna plains with low buttes, desert dunes and mesas, wetlands at the water level, tundra
//    kettle lakes, and on the highlands above the snow line: craggy snowy peaks and frozen lakes;
//  - rivers in open valleys through the lowlands, carved down to the water level.
float WorldGen::baseHeight(double x, double z, const float* wIn, float* riverOut, float* iceOut) const {
  Macro M = macro(x, z);
  float wl[BI_COUNT];
  const float* w = wIn;
  if (!w) { biomeWeightsFrom(M, wl); w = wl; }

  // gentle domain warp: bends the landforms without stretching them into parallel ridges
  double wx = nWarp.fbm(x * 0.0016, z * 0.0016, 2) * 70.0;
  double wz = nWarp.fbm(x * 0.0016 + 31.7, z * 0.0016 - 12.3, 2) * 70.0;
  double px = x + wx, pz = z + wz;

  float rolling = nBase.fbm(px * 0.0021, pz * 0.0021, 3);              // ~500 m swells
  float hills = nHill.fbm(px * 0.0055, pz * 0.0055, 3);                // ~180 m hills (no fine ripples)
  float hillMask = smoothstepf(-0.25f, 0.35f, nHillMask.fbm(px * 0.0011, pz * 0.0011, 2));
  float detail = nDetail.fbm(x * 0.03, z * 0.03, 2);
  const float cont = M.cont;

  // ---- coastal profile: sea floor, shallows, beach, low coastal plain (continuous, flat at the shoreline)
  float base;
  if (cont < 0) {
    base = seabed(x, z, px, pz, -cont * 0.9f, nullptr);
  } else {
    base = WATER_LEVEL - 1.5f + 3.5f * smoothstepf(0.0f, 0.07f, cont);
  }
  base += detail * 0.3f;
  base += cliffs(x, z, cont, w[BI_MARSH]);  // rocky coasts
  const float inland = smoothstepf(0.03f, 0.20f, cont);

  // ---- per-biome landforms (heights above the macro elevation, blended by biome weight)
  float h = 0;
  float iceK = 0;
  for (int b = 0; b < BI_COUNT; b++) {
    if (w[b] < 0.002f) continue;
    float ha;
    switch (b) {
      case BI_PLAINS:  // wide, gently rolling, very open
        ha = base + inland * (2.0f + rolling * 7.0f + hills * (1.5f + 3.0f * hillMask) + M.elev);
        break;
      case BI_FOREST:  // rounded hills and valleys
        ha = base + inland * (6.0f + rolling * 13.0f + hills * (7.0f + 10.0f * hillMask) + M.elev);
        break;
      case BI_JUNGLE: {  // tower karst: steep-sided haystack hills (25-50 m) over rolling ground
        float id;
        float d1 = domes(px, pz, 150.0f, 101u, 0.75f, id);
        float d2 = domes(px + 31.0, pz - 17.0, 80.0f, 202u, 0.50f, id);
        ha = base + inland * (3.0f + std::max(d1 * (26.0f + 24.0f * hillMask), d2 * 14.0f) + hills * 3.0f + rolling * 5.0f + M.elev);
        break;
      }
      case BI_CONIFER: {  // taiga: low rugged ridges and boggy hollows
        float ridge = nRidge.ridged(px * 0.0016, pz * 0.0016, 3);
        ha = base + inland * (6.0f + ridge * ridge * 38.0f + hills * 6.0f + rolling * 7.0f + M.elev);
        break;
      }
      case BI_SAVANNA: {  // open plains with scattered low buttes
        float pl = nPlateau.fbm(px * 0.0024 + 41.0, pz * 0.0024 - 7.0, 3);
        float butte = smoothstepf(0.30f, 0.42f, pl);
        ha = base + inland * (2.5f + rolling * 5.0f + hills * 2.0f + butte * (10.0f + 8.0f * hillMask) + M.elev);
        break;
      }
      case BI_MARSH: {  // flat wetland at water level: pools and humps
        float marsh = WATER_LEVEL - 0.35f + hills * 1.6f + detail * 0.5f + rolling * 0.8f;
        ha = lerpf(base, marsh, smoothstepf(0.0f, 0.05f, cont));
        break;
      }
      case BI_DESERT: {  // sand seas of big dunes, and rock deserts with mesas and buttes
        float erg = ergMask(px, pz);
        // dune ridges ~200 m apart, 8-22 m tall (gentle windward side, steep slip face) ...
        double u = (x * duneDirX + z * duneDirZ + wx * 0.8) / 190.0;
        double v = (-x * duneDirZ + z * duneDirX) / 320.0;
        float f = fractd(u + nDune.fbm(v * 0.9, u * 0.15, 2) * 0.6);
        float prof = f < 0.72f ? smooth01(f / 0.72f) : smooth01((1.0f - f) / 0.28f);
        float amp = 8.0f + 14.0f * smoothstepf(-0.4f, 0.5f, nDune.fbm(x * 0.002 + 9.1, z * 0.002, 2));
        // ... with small dunes (~40 m) riding on them
        double u2 = (x * duneDirX + z * duneDirZ) / 42.0, v2 = (-x * duneDirZ + z * duneDirX) / 70.0;
        float f2 = fractd(u2 + nDune.fbm(v2, u2 * 0.2, 2) * 0.5);
        float prof2 = f2 < 0.7f ? smooth01(f2 / 0.7f) : smooth01((1.0f - f2) / 0.3f);
        float dunes = 3.0f + prof * amp + prof2 * (1.2f + 2.0f * prof) + rolling * 4.0f;
        // rock desert: flat gravel plains with flat-topped buttes and mesas (18-38 m)
        float bm = nPlateau.fbm(px * 0.0022 + 17.0, pz * 0.0022 - 9.0, 3);
        float butte = smoothstepf(0.22f, 0.29f, bm), cap = smoothstepf(0.36f, 0.40f, bm);
        float rockPlain = 3.0f + rolling * 5.0f + hills * 1.5f + butte * (18.0f + 12.0f * hillMask) + cap * 8.0f;
        ha = base + inland * (lerpf(rockPlain, dunes, erg) + M.elev);
        break;
      }
      case BI_TUNDRA: {  // low cold plains dotted with kettle lakes
        ha = base + inland * (2.0f + rolling * 4.0f + hills * 2.0f + M.elev);
        float id;
        float pit = domes(px - 77.0, pz + 51.0, 150.0f, 303u, 0.35f, id);
        // kettle lakes only where the plain lies close to the water (no pits sunk into uplands)
        float low = 1.0f - smoothstepf(WATER_LEVEL + 5.0f, WATER_LEVEL + 16.0f, ha);
        ha = lerpf(ha, WATER_LEVEL - 1.2f + detail * 0.3f, smoothstepf(0.05f, 0.45f, pit) * inland * low);
        break;
      }
      default: {  // BI_SNOW: snowy highlands: craggy peaks and knolls over the plateau, frozen lakes in hollows
        float r1 = nRidge.ridged(px * 0.0019 + 71.0, pz * 0.0019 - 33.0, 3);
        float r2 = nMount.ridged(px * 0.0050 - 12.0, pz * 0.0050 + 45.0, 2);
        float massif = smoothstepf(-0.15f, 0.45f, nMount.fbm(px * 0.0011 + 9.0, pz * 0.0011 - 3.0, 2));
        float t1 = clampf((r1 - 0.22f) * 1.6f, 0.0f, 1.0f);
        float peaks = t1 * t1 * (3.0f - 2.0f * t1) * (35.0f + 75.0f * massif) + r2 * r2 * 14.0f * (0.3f + 0.7f * massif);
        float knolls = 4.0f + hills * 5.0f + rolling * 6.0f;
        // frozen lakes: basins on the gentle ground between the peaks, the ice perfectly flat
        float iceY, wide;
        float lk = lakes(x, z, iceY, wide) * (1.0f - massif * 0.8f);
        float terrain = knolls + peaks * (1.0f - smoothstepf(0.0f, 0.75f, wide * (1.0f - massif * 0.8f)));
        ha = base + inland * (terrain + M.elev);
        if (lk > 0.0f) {
          ha = lerpf(ha, iceY, smoothstepf(0.10f, 0.42f, lk));  // flat from lk = 0.42 inwards
          iceK = std::max(iceK, smoothstepf(0.42f, 0.47f, lk) * w[b]);
        }
        break;
      }
    }
    h += w[b] * ha;
  }

  // ---- rivers: zero-crossings of a warped low-frequency noise carve valleys down to the water level, in
  // the lowlands only (they fade out to their source as the land climbs to the uplands and highlands).
  // Deserts keep shallow dry wadis.
  double rx = x + wx * 2.0, rz = z + wz * 2.0;
  float rv = std::fabs(nRiver.fbm(rx * 0.00036, rz * 0.00036, 3)) * 1.6f;
  float strength = (1.0f - 0.75f * w[BI_DESERT]) * smoothstepf(0.04f, 0.12f, cont) * (1.0f - w[BI_SNOW]);
  float span = 1.0f - smoothstepf(35.0f, 90.0f, M.elev);
  float floorH = WATER_LEVEL + 1.2f + hills * 0.8f;
  float relief = clampf(h - floorH, 0.0f, 120.0f);
  float valley = 0, channel = 0;
  if (span > 0.002f && strength > 0.0f) {
    valley = (1.0f - smoothstepf(0.0f, (0.10f + relief * 0.004f) * (0.35f + 0.65f * span), rv)) * strength *
             smoothstepf(0.0f, 0.25f, span);
    channel = (1.0f - smoothstepf(0.012f * span, 0.036f * span, rv)) * strength;
  }
  if (h > floorH) {
    float vv = valley * valley;
    h = lerpf(h, floorH + (h - floorH) * 0.07f, vv);
  }
  // the channel only cuts where the valley floor is already close to the water: where the floor rises the
  // river thins out to its source instead of sawing a slot canyon down to the water level
  channel *= 1.0f - smoothstepf(WATER_LEVEL + 6.0f, WATER_LEVEL + 20.0f, h);
  if (h > WATER_LEVEL - 2.4f) h = lerpf(h, WATER_LEVEL - 2.4f + detail * 0.4f, channel);
  if (riverOut) *riverOut = std::max(channel, valley * 0.5f);
  if (iceOut) *iceOut = iceK * (1.0f - valley);
  return std::min(h, WORLD_MAX_H);
}

// ------------------------------------------------------------------ sea floor
// Depth profile from the shore (d = -continentalness): shallows, a continental shelf 10-40 m deep whose width
// varies, a steeper slope cut by submarine canyons, then an abyssal plain ~180-230 m deep with abyssal hills.
// Seamounts rise from the deep, some almost to the surface. The shelf carries rocky reefs and outcrops and,
// between them, sand ripples and larger sand waves. Near the shore (d < 0.03) it is the old profile, so beaches,
// coasts and sea cliffs are unchanged. reef (optional) returns 0..1 bare rock for the floor colour.
float WorldGen::seabed(double x, double z, double px, double pz, float d, float* reef) const {
  float h = WATER_LEVEL - 1.5f - 8.0f * smoothstepf(0.0f, 0.05f, d);
  float undul = nHill.fbm(x * 0.002, z * 0.002, 3);
  h += undul * 4.0f * smoothstepf(0.0f, 0.1f, d);  // undulating sea floor
  // shelf: gently down to ~22-38 m, its outer edge 0.10..0.24 (continentalness units) from the shore
  float shelfN = nCoast.fbm(x * 0.00035 + 19.0, z * 0.00035 - 7.0, 2);
  float edge = 0.17f + 0.12f * clampf(shelfN * 1.6f, -0.6f, 0.6f);
  h -= (12.0f + 10.0f * smoothstepf(-0.3f, 0.3f, undul)) * smoothstepf(0.03f, edge, d);
  // continental slope down to the abyssal plain
  float slope = smoothstepf(edge, edge + 0.20f, d);
  h -= 165.0f * slope;
  float slopeZone = smoothstepf(edge - 0.05f, edge + 0.02f, d) * (1.0f - smoothstepf(edge + 0.16f, edge + 0.30f, d));
  // submarine canyons cutting the shelf edge and the slope
  if (slopeZone > 0.0f) {
    float cn = std::fabs(nCanyon.fbm(px * 0.0011 + 13.0, pz * 0.0011 - 29.0, 3));
    float canyon = 1.0f - smoothstepf(0.015f, 0.075f, cn);
    h -= canyon * canyon * slopeZone * (30.0f + 25.0f * slope);
  }
  // abyssal hills
  float abyss = smoothstepf(edge + 0.10f, edge + 0.30f, d);
  if (abyss > 0.0f) h += nHill.fbm(x * 0.0011 + 5.0, z * 0.0011 - 9.0, 3) * 22.0f * abyss;
  // seamounts: broad steep-sided cones off the shelf, a few rising to 6-15 m under the surface
  float deepK = smoothstepf(edge + 0.02f, edge + 0.14f, d);
  if (deepK > 0.0f) {
    float id;
    float sm = domes(px + 311.0, pz - 177.0, 1100.0f, 404u, 0.30f, id);
    if (sm > 0.0f) {
      float top = WATER_LEVEL - 6.0f - 70.0f * id * id;  // summit depth 6 .. ~76 m
      float cone = top - (1.0f - sm) * 260.0f;
      h = std::max(h, lerpf(h, cone, deepK));
    }
  }
  // rocky reefs and outcrops on the shelf and the seamount tops; sand ripples and sand waves in between
  float depth = WATER_LEVEL - h;
  float shelfK = smoothstepf(3.0f, 8.0f, depth) * (1.0f - smoothstepf(45.0f, 70.0f, depth));
  float rk = 0.0f;
  if (shelfK > 0.0f) {
    float rm = smoothstepf(-0.12f, 0.18f, nPatch.fbm(x * 0.0024 - 3.3, z * 0.0024 + 8.1, 3));
    float rr = nRidge.ridged(x * 0.011 + 2.2, z * 0.011 - 6.4, 3);
    rk = rm * shelfK;
    float knobs = rk > 0.05f ? smoothstepf(0.50f, 0.85f, nDetail.ridged(x * 0.045 + 1.7, z * 0.045 - 2.9, 2)) : 0.0f;
    h += std::min(rk * (smoothstepf(0.30f, 0.80f, rr) * 7.0f + knobs * 2.5f + 1.0f), std::max(depth - 2.5f, 0.0f));
    // ripples (~9 m) and sand waves (~70 m) perpendicular to a world-wide current
    double u = x * duneDirZ - z * duneDirX;
    float w1 = fractd(u / 9.0 + undul * 1.3), w2 = fractd(u / 70.0 + undul * 0.6);
    float rip = std::fabs(w1 - 0.5f) * 2.0f, wave = std::fabs(w2 - 0.5f) * 2.0f;
    h += (1.0f - rk) * shelfK * (rip * rip * 0.45f + smooth01(wave) * 1.4f);
  }
  if (reef) *reef = clampf(rk * 1.2f + slopeZone * 0.35f, 0.0f, 1.0f);
  return h;
}

// ------------------------------------------------------------------ structures
TerrainQuery WorldGen::query() const {
  TerrainQuery q;
  q.ctx = (void*)this;
  q.height = [](void* c, double x, double z) { return ((const WorldGen*)c)->baseHeight(x, z, nullptr, nullptr); };
  q.biome = [](void* c, double x, double z, float* w) { ((const WorldGen*)c)->biomeWeights(x, z, w); };
  q.ice = [](void* c, double x, double z) {
    float ice = 0;
    ((const WorldGen*)c)->baseHeight(x, z, nullptr, nullptr, &ice);
    return ice;
  };
  q.waterLevel = WATER_LEVEL;
  return q;
}

// A region keeps its candidate site only if no neighbouring region's candidate is closer than
// SITE_MIN_SPACING with a higher priority (pure function of the candidates: no recursion, deterministic).
bool WorldGen::siteForRegion(int64_t rx, int64_t rz, StructureSite& s) const {
  const double SITE_MIN_SPACING = 280.0;  // > twice the largest site radius: sites never overlap
  if (!rawSiteForRegion(rx, rz, s)) return false;
  uint32_t pr = hash3u((int32_t)rx, (int32_t)rz, seed ^ 0x6A09E667u);
  for (int dz = -1; dz <= 1; dz++)
    for (int dx = -1; dx <= 1; dx++) {
      if (!dx && !dz) continue;
      StructureSite o;
      if (!rawSiteForRegion(rx + dx, rz + dz, o)) continue;
      double ddx = o.x - s.x, ddz = o.z - s.z;
      if (ddx * ddx + ddz * ddz >= SITE_MIN_SPACING * SITE_MIN_SPACING) continue;
      uint32_t po = hash3u((int32_t)(rx + dx), (int32_t)(rz + dz), seed ^ 0x6A09E667u);
      if (po > pr || (po == pr && (dz > 0 || (dz == 0 && dx > 0)))) return false;
    }
  return true;
}

bool WorldGen::rawSiteForRegion(int64_t rx, int64_t rz, StructureSite& s) const {
  uint64_t key = ((uint64_t)(uint32_t)rx) | ((uint64_t)(uint32_t)rz << 32);
  {
    std::lock_guard<std::mutex> lk(siteMutex);
    auto it = siteCache.find(key);
    if (it != siteCache.end()) { s = it->second.second; return it->second.first; }
  }
  StructureSite tmp{};
  // a few regions stay empty on purpose (open country between the sites)
  bool ok = (hash3u((int32_t)rx, (int32_t)rz, seed * 77u + 5u) % 100u) < 90u &&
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

Surface WorldGen::surface(double x, double z, vec3 n, float h, const float* w, float river, float ice) const {
  // Ground cover per biome: main colour and a secondary "patch" colour mixed in by noise.
  static const vec3 GROUND[BI_COUNT] = {
      {0.40f, 0.53f, 0.20f},  // plains: fresh green
      {0.29f, 0.36f, 0.15f},  // forest: dark loam and moss
      {0.18f, 0.36f, 0.10f},  // jungle: deep saturated green
      {0.30f, 0.31f, 0.18f},  // taiga: needle litter, olive
      {0.62f, 0.52f, 0.28f},  // savanna: golden grass
      {0.28f, 0.34f, 0.15f},  // marsh: dark olive
      {0.78f, 0.53f, 0.31f},  // desert: dune sand
      {0.40f, 0.44f, 0.29f},  // tundra: grey-green moss and lichen
      {0.36f, 0.42f, 0.30f},  // snowy highlands: wind-bitten alpine turf (where the snow is blown off)
  };
  static const vec3 PATCH[BI_COUNT] = {
      {0.55f, 0.58f, 0.24f},  // plains: dry yellowish swathes
      {0.38f, 0.29f, 0.16f},  // forest: brown leaf litter
      {0.52f, 0.27f, 0.15f},  // jungle: red laterite soil
      {0.24f, 0.37f, 0.14f},  // taiga: bright moss
      {0.58f, 0.32f, 0.18f},  // savanna: red earth
      {0.36f, 0.44f, 0.14f},  // marsh: bright wet moss
      {0.72f, 0.47f, 0.30f},  // desert: darker windblown sand
      {0.50f, 0.36f, 0.24f},  // tundra: rusty dwarf shrubs
      {0.50f, 0.50f, 0.46f},  // snowy highlands: grey gravel
  };
  // Rock colour per biome (strata are added on top)
  static const vec3 ROCK[BI_COUNT] = {
      {0.50f, 0.47f, 0.42f}, {0.44f, 0.42f, 0.38f}, {0.36f, 0.37f, 0.31f}, {0.45f, 0.45f, 0.44f}, {0.66f, 0.40f, 0.25f},
      {0.40f, 0.38f, 0.33f}, {0.68f, 0.35f, 0.21f}, {0.52f, 0.52f, 0.51f}, {0.44f, 0.44f, 0.46f},
  };
  Surface s;
  float slope = 1.0f - n.y;
  float moist = moisture(x, z);
  float var = nPatch.fbm(x * 0.02, z * 0.02, 2);
  float patchK = smoothstepf(-0.05f, 0.45f, nPatch.fbm(x * 0.006 + 13.0, z * 0.006, 3));
  float fr = forestMask(x, z);
  Macro M = macro(x, z);

  vec3 c(0), rock(0);
  for (int b = 0; b < BI_COUNT; b++) {
    if (w[b] <= 0) continue;
    c += lerp(GROUND[b], PATCH[b], patchK * 0.75f) * w[b];
    rock += ROCK[b] * w[b];
  }
  c = c * (0.92f + 0.16f * moist + var * 0.10f);
  // meadows brighten plains & forest clearings; dense woods darken the floor
  float md = meadow(x, z) * (1.0f - fr) * (w[BI_PLAINS] + w[BI_FOREST]);
  c = lerp(c, vec3(0.45f, 0.58f, 0.20f), md * 0.40f);

  // rock tone: broad patches of lighter / darker and warmer / cooler stone. Deliberately independent of the
  // altitude: height-driven strata turned into dense horizontal stripes on steep faces.
  float sv = nStrata.fbm(x * 0.012, z * 0.012, 3);
  float sw = nStrata.fbm(x * 0.004 + 41.3, z * 0.004 - 17.9, 2);
  float layered = w[BI_DESERT] + w[BI_SAVANNA] + w[BI_SNOW] * 0.4f + w[BI_CONIFER] * 0.3f + 0.25f;
  rock = rock * (1.0f + layered * 0.30f * sv);
  rock = lerp(rock, rock * vec3(1.12f, 0.95f, 0.85f), layered * smoothstepf(0.05f, 0.35f, sw) * 0.5f);

  vec3 dirt(0.42f, 0.33f, 0.22f);
  // jungle hills stay green even when steep; dune slip faces stay sand
  float lush = w[BI_JUNGLE];
  float dune = 0;
  if (w[BI_DESERT] > 0.01f) {
    double wx = nWarp.fbm(x * 0.0016, z * 0.0016, 3) * 140.0, wz = nWarp.fbm(x * 0.0016 + 31.7, z * 0.0016 - 12.3, 3) * 140.0;
    dune = ergMask(x + wx, z + wz) * w[BI_DESERT];
  }
  float steep0 = 0.36f + 0.22f * lush, steep1 = 0.55f + 0.2f * lush;
  float rockK = smoothstepf(steep0, steep1, slope) * (1.0f - dune);
  c = lerp(c, dirt, smoothstepf(0.22f + 0.2f * lush, 0.38f + 0.25f * lush, slope) * (1.0f - w[BI_DESERT] * 0.6f) * (1.0f - 0.6f * lush));
  // dry lands: red rock shows through on gentle slopes too (mesas, plateau rims), never on dunes
  rockK = std::max(rockK, (w[BI_DESERT] + w[BI_SAVANNA] * 0.7f) * smoothstepf(0.12f, 0.30f, slope) * (1.0f - dune));
  // above the tree line: alpine turf gives way to scree and bare rock (summits of the snowy highlands)
  float tl = treeLine(M.temp);
  float alpine = smoothstepf(tl - 40.0f, tl + 50.0f, h + var * 20.0f);
  rockK = std::max(rockK, alpine * (0.45f + 0.55f * smoothstepf(0.08f, 0.26f, slope)));
  rockK = clampf(rockK, 0.0f, 1.0f);
  // scree: pale, grey talus fans on the moderately steep slopes of the high ground
  float highK = std::max(alpine, w[BI_SNOW]);
  float scree = highK * smoothstepf(0.12f, 0.24f, slope) * (1.0f - smoothstepf(0.40f, 0.55f, slope)) *
                smoothstepf(-0.1f, 0.3f, nPatch.fbm(x * 0.008 - 5.0, z * 0.008 + 2.0, 2));
  vec3 rockC = lerp(rock * (0.9f + var * 0.25f), vec3(0.58f, 0.57f, 0.54f) * (0.92f + var * 0.15f), scree * 0.7f);
  c = lerp(c, rockC, rockK);

  // snow: the snowy highlands are white all over, except wind-scoured knobs and steep faces; a patchy dusting
  // creeps down just below their edge; the tundra has its snow fields
  float sl = snowLine(M.temp0);
  float sn1 = nSnow.fbm(x * 0.004, z * 0.004, 3), sn2 = nSnow.fbm(x * 0.02 + 3.0, z * 0.02, 2);
  float snow = smoothstepf(0.15f, 0.55f, w[BI_SNOW] + sn1 * 0.25f);
  snow *= 1.0f - 0.55f * smoothstepf(0.25f, 0.45f, sn2) * smoothstepf(0.06f, 0.20f, slope);  // scoured knobs
  float dustK = smoothstepf(sl - 55.0f, sl - 5.0f, M.elev + sn1 * 20.0f) * (1.0f - w[BI_SNOW]);
  if (dustK > 0.0f) {
    float pn = nSnow.fbm(x * 0.03 + 7.1, z * 0.03 - 3.3, 2);
    snow = std::max(snow, dustK * smoothstepf(0.0f, 0.24f, pn + dustK * 0.12f - 0.12f) * 0.55f);
  }
  if (w[BI_TUNDRA] > 0.0f) {  // tundra snow fields, wider in the coldest tundra
    float polar = smoothstepf(-0.7f, -0.9f, M.temp) * 0.12f;
    snow = std::max(snow, w[BI_TUNDRA] * smoothstepf(0.30f - polar, 0.55f - polar, nSnow.fbm(x * 0.006, z * 0.006, 3)) * 0.8f);
  }
  snow *= 1.0f - smoothstepf(0.42f, 0.60f, slope);  // steep faces stay bare rock
  snow = clampf(snow, 0.0f, 1.0f);
  c = lerp(c, vec3(0.86f, 0.88f, 0.93f), snow);
  // lake ice: dark clear ice in the middle, whiter (snow-dusted, frosted) towards the shores
  if (ice > 0.0f) {
    float frost = smoothstepf(-0.2f, 0.4f, nSnow.fbm(x * 0.012 + 4.0, z * 0.012 - 6.0, 3));
    vec3 iceC = lerp(vec3(0.24f, 0.36f, 0.44f), vec3(0.66f, 0.74f, 0.80f), frost * 0.6f);
    c = lerp(c, iceC, ice);
    snow *= 1.0f - ice;
    rockK *= 1.0f - ice;
  }

  // woods: the ground under the canopy is dark and slightly bluish, so forests read as dark masses at any
  // distance, also beyond the tree draw distance and on the distant tiles (highland slopes are wooded below
  // the tree line)
  float woods = (w[BI_FOREST] + w[BI_JUNGLE] + w[BI_CONIFER] + 0.4f * w[BI_MARSH]) * (0.3f + 0.7f * fr) * (1.0f - rockK) *
                (1.0f - snow) * (h > WATER_LEVEL + 0.5f ? 1.0f : 0.0f);
  c = lerp(c, c * vec3(0.55f, 0.66f, 0.62f), clampf(woods, 0.0f, 1.0f) * 0.75f);

  // beaches on sea coasts: warm pale sand in hot climates, grey shingle in the cold
  float beach = (1.0f - smoothstepf(WATER_LEVEL + 1.6f, WATER_LEVEL + 3.4f, h)) * (1.0f - smoothstepf(0.06f, 0.12f, M.cont)) *
                (1.0f - smoothstepf(0.25f, 0.45f, slope));
  vec3 sandCol = lerp(vec3(0.52f, 0.50f, 0.46f), vec3(0.78f, 0.69f, 0.52f), smoothstepf(-0.6f, 0.3f, M.temp));
  sandCol = lerp(sandCol, vec3(0.34f, 0.30f, 0.21f), w[BI_MARSH]);
  float shore = 1.0f - smoothstepf(WATER_LEVEL + 0.3f, WATER_LEVEL + 1.6f, h);  // lake & river banks
  vec3 bank = lerp(vec3(0.62f, 0.56f, 0.42f), vec3(0.34f, 0.30f, 0.21f), w[BI_MARSH]);
  c = lerp(c, bank, shore * (1.0f - w[BI_MARSH] * 0.5f) * (1.0f - snow));
  c = lerp(c, sandCol * (0.95f + var * 0.1f), beach * (1.0f - snow));
  float sand = std::max(beach, w[BI_DESERT] * (1.0f - rockK));
  // water beds: sand in the shallows, darker silt and rock deeper down
  if (h < WATER_LEVEL) {
    vec3 floorCol = lerp(sandCol, vec3(0.30f, 0.30f, 0.26f), smoothstepf(WATER_LEVEL - 2.0f, WATER_LEVEL - 25.0f, h));
    floorCol = lerp(floorCol, vec3(0.33f, 0.29f, 0.21f), w[BI_MARSH] * (1.0f - smoothstepf(0.0f, -0.05f, M.cont)));
    c = lerp(floorCol, rock * 0.8f, rockK * 0.6f);
    if (M.cont < 0.0f) {  // sea floor: pale shelf sand, dark silt in the deep, encrusted rock on the reefs
      float depth = WATER_LEVEL - h;
      vec3 sea = lerp(sandCol * (0.92f + var * 0.12f), vec3(0.24f, 0.25f, 0.24f), smoothstepf(18.0f, 90.0f, depth));
      float shelfK = smoothstepf(3.0f, 8.0f, depth) * (1.0f - smoothstepf(45.0f, 70.0f, depth));
      float reefK = shelfK * smoothstepf(-0.12f, 0.18f, nPatch.fbm(x * 0.0024 - 3.3, z * 0.0024 + 8.1, 3));
      // reef rock crusted with coralline algae: pinkish in warm seas, olive in cool ones, mottled
      vec3 crust = lerp(vec3(0.30f, 0.34f, 0.20f), vec3(0.50f, 0.32f, 0.36f), smoothstepf(-0.2f, 0.5f, M.temp));
      vec3 encrusted = lerp(rock * 0.55f, crust, 0.45f + 0.35f * var);
      sea = lerp(sea, sea * vec3(0.78f, 0.84f, 0.70f), shelfK * smoothstepf(0.0f, 0.5f, var) * 0.6f);  // seagrass / silt patches
      float rk = clampf(std::max(reefK * (0.55f + 0.45f * smoothstepf(0.05f, 0.25f, slope)), rockK * 0.8f), 0.0f, 1.0f);
      float k = smoothstepf(0.0f, -0.04f, M.cont) * (1.0f - w[BI_MARSH]);
      c = lerp(c, lerp(sea, encrusted, rk), k);
      rockK = lerpf(rockK, rk, k);
    }
    snow = 0;
  }
  (void)river;
  s.col = c;
  s.rock = rockK;
  s.snow = snow;
  s.sand = sand;
  s.ice = clampf(ice, 0.0f, 1.0f);
  return s;
}

void WorldGen::grassParams(const float* w, vec3& tint, float& heightScale, float& density) const {
  static const float H[BI_COUNT] = {1.0f, 0.9f, 1.2f, 0.7f, 1.45f, 1.3f, 0.6f, 0.5f, 0.45f};
  static const float D[BI_COUNT] = {0.85f, 0.45f, 0.55f, 0.30f, 0.80f, 0.65f, 0.04f, 0.40f, 0.25f};
  static const vec3 T[BI_COUNT] = {{1.0f, 1.0f, 1.0f},    {1.0f, 1.0f, 1.0f},  {0.95f, 1.05f, 0.95f},
                                   {1.0f, 1.0f, 1.0f},    {1.15f, 1.05f, 0.85f}, {1.0f, 1.05f, 0.95f},
                                   {1.1f, 1.0f, 0.85f},   {1.05f, 1.0f, 0.9f},  {1.0f, 1.04f, 0.92f}};
  tint = vec3(0);
  heightScale = 0;
  density = 0;
  for (int b = 0; b < BI_COUNT; b++) {
    tint += T[b] * w[b];
    heightScale += H[b] * w[b];
    density += D[b] * w[b];
  }
}
