#include "worldgen.h"
#include <algorithm>
#include <cmath>

namespace {
// Lowland biome centres in (temperature, humidity) space, both in [-1, 1]. BI_MOUNTAIN is not placed by
// climate: it comes from the mountain field (see biomeWeightsFrom).
const float BIOME_T[BI_COUNT] = {0.00f, 0.05f, 0.72f, -0.50f, 0.60f, 0.25f, 0.80f, -0.85f, 0.0f};
const float BIOME_H[BI_COUNT] = {-0.15f, 0.40f, 0.58f, 0.20f, -0.40f, 0.85f, -0.80f, -0.10f, 0.0f};

inline float terrace(float v, float step) {
  float k = v / step;
  float f = std::floor(k);
  float t = smoothstepf(0.40f, 0.60f, k - f);
  return (f + t) * step;
}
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
  double wx = nWarp.fbm(x * 0.00006 - 3.1, z * 0.00006 + 8.3, 3) * 3000.0;
  double wz = nWarp.fbm(x * 0.00006 + 21.7, z * 0.00006 - 4.4, 3) * 3000.0;
  // ~25 km continents and seas, coastlines detailed by the higher octaves. Scaled so that near a coast the value
  // changes per metre as fast as it always did: beaches, sea cliffs and the shelf keep their real sizes.
  return (nCont.fbm((x + wx) * 0.000045, (z + wz) * 0.000045, 8) * 1.8f + 0.16f) * CONT_SCALE;
}

float WorldGen::continent(double x, double z) const { return continentRaw(x, z) + rangeLift(rangeBelt(x, z)); }

// Mountain ranges follow the zero line of a strongly warped, very low frequency field (~70 km), which draws
// long sinuous belts. |f| / |grad f| estimates the distance to that line in metres, so a range keeps an even
// width (20-30 km) wherever the field is steep or flat. A second field makes ranges come and go.
float WorldGen::rangeBelt(double x, double z) const {
  float pres = smoothstepf(-0.30f, 0.06f, nMount.noise(x * 0.0000095 - 21.0, z * 0.0000095 + 14.0));
  if (pres <= 0.0f) return 0.0f;  // no range in this region (cheap early out)
  double wx = nWarp.fbm(x * 0.00003 + 41.3, z * 0.00003 - 17.9, 2) * 9000.0;
  double wz = nWarp.fbm(x * 0.00003 - 63.1, z * 0.00003 + 29.4, 2) * 9000.0;
  const double F = 0.000014;
  double qx = (x + wx) * F, qz = (z + wz) * F;
  float f = nMount.fbm(qx, qz, 2);
  const double E = 150.0;  // finite difference step (m)
  float fx = nMount.fbm(qx + E * F, qz, 2), fz = nMount.fbm(qx, qz + E * F, 2);
  float g2 = ((fx - f) * (fx - f) + (fz - f) * (fz - f)) / (float)(E * E);
  float d = std::fabs(f) / std::sqrt(std::max(g2, 1e-14f));  // metres to the range axis (approx.)
  float var = nMount.noise(x * 0.00003 + 9.0, z * 0.00003 - 3.0);
  float halfW = 10000.0f + 5000.0f * smoothstepf(-0.35f, 0.35f, var);  // 10 .. 15 km half width
  return smooth01(1.0f - d / halfW) * pres;
}

Macro WorldGen::macro(double x, double z) const {
  Macro m;
  float belt = rangeBelt(x, z);
  m.cont = continentRaw(x, z) + rangeLift(belt);
  // climate regions ~10 km across: a biome takes tens of minutes to cross on foot
  double wx = nWarp.fbm(x * 0.00013 + 11.0, z * 0.00013 - 7.0, 3) * 1700.0;
  double wz = nWarp.fbm(x * 0.00013 - 31.0, z * 0.00013 + 5.0, 3) * 1700.0;
  float t = clampf(nTemp.fbm((x + wx) * 0.0001, (z + wz) * 0.0001, 4) * 3.4f, -1.0f, 1.0f);
  float h = clampf(nHumid.fbm((x - wz) * 0.0001, (z + wx) * 0.0001, 4) * 3.4f, -1.0f, 1.0f);
  // ranges sink into the sea over several km at the coasts (they may still reach it as high headlands)
  float raw = belt * smoothstepf(0.05f, 1.6f, m.cont);
  m.mountRaw = raw;
  m.mount = smoothstepf(0.15f, 0.75f, raw);
  m.massif = smoothstepf(0.30f, 0.90f, raw);
  m.temp = clampf(t - m.mount * 0.40f, -1.0f, 1.0f);  // mountains are cold
  m.humid = h;
  return m;
}

void WorldGen::climate(double x, double z, float& t, float& h) const {
  Macro m = macro(x, z);
  t = m.temp;
  h = m.humid;
}

void WorldGen::biomeWeightsFrom(const Macro& m, float* w) const {
  float sum = 0;
  for (int b = 0; b < BI_COUNT; b++) {
    if (b == BI_MOUNTAIN) { w[b] = 0; continue; }
    float dt = m.temp - BIOME_T[b], dh = m.humid - BIOME_H[b];
    float d2 = dt * dt + dh * dh;
    float k = 1.0f - d2 / 0.30f;
    k = k > 0 ? k : 0;
    k = k * k * k;  // wide pure areas, transitions spread over a few hundred metres
    // tiny inverse-distance term: keeps weights continuous where no kernel reaches (no hard switch)
    k += 1e-6f / (d2 * d2 + 1e-4f);
    w[b] = k;
    sum += k;
  }
  float wm = smoothstepf(0.34f, 0.62f, m.mountRaw);  // alpine core; foothills keep their lowland biome
  for (int b = 0; b < BI_COUNT; b++) w[b] = (sum > 1e-12f ? w[b] / sum : 1.0f / (BI_COUNT - 1)) * (1.0f - wm);
  w[BI_MOUNTAIN] = wm;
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

// ------------------------------------------------------------------ relief
namespace {
// Shared relief layers, amplitude and style per biome (blended by biome weight, so transitions stay smooth).
//                                PLAINS FOREST JUNGLE TAIGA SAVANNA MARSH DESERT TUNDRA MOUNTAIN
const float REL_REG[BI_COUNT] = {90.0f, 170.0f, 110.0f, 190.0f, 210.0f, 0.0f, 180.0f, 55.0f, 150.0f};  // 15-40 km uplands
const float REL_BIG[BI_COUNT] = {45.0f, 62.0f, 50.0f, 70.0f, 40.0f, 0.0f, 45.0f, 24.0f, 40.0f};   // 3-7 km rises, basins
const float REL_MID[BI_COUNT] = {12.0f, 26.0f, 10.0f, 22.0f, 6.0f, 0.0f, 8.0f, 6.0f, 16.0f};      // 300-1200 m hills
const float REL_RDG[BI_COUNT] = {0.0f, 0.55f, 0.0f, 0.8f, 0.0f, 0.0f, 0.0f, 0.0f, 0.6f};         // mid hills -> ridges
const float REL_ESC[BI_COUNT] = {8.0f, 18.0f, 0.0f, 24.0f, 0.0f, 0.0f, 0.0f, 6.0f, 0.0f};        // escarpments, uplands
const float REL_TER[BI_COUNT] = {0.0f, 0.0f, 0.0f, 0.0f, 0.7f, 0.0f, 0.8f, 0.0f, 0.0f};          // stepped uplands
}  // namespace

// Relief, from the largest scale down:
//  - regional elevation (15-40 km): coastal lowlands, inland uplands and high plateaus (up to ~250 m), basins;
//  - per-biome landforms: rolling plains, forest hills, jungle tower karst, taiga ridges, savanna tablelands and
//    canyons, desert draa dunes and mesas, wetlands at the water level, tundra kettle lakes;
//  - mountain ranges (20-30 km wide belts): broad uplift to high valleys at ~550-850 m, 9 km massifs and 3 km
//    ridges rising to ~1.8-2.7 km summits, long glacial trunk valleys, passes, high plateaus;
//  - rivers in open valleys, carved down to the water level.
float WorldGen::baseHeight(double x, double z, const float* wIn, float* riverOut) const {
  Macro M = macro(x, z);
  float wl[BI_COUNT];
  const float* w = wIn;
  if (!w) { biomeWeightsFrom(M, wl); w = wl; }

  double wx = nWarp.fbm(x * 0.0009, z * 0.0009, 3) * 250.0;
  double wz = nWarp.fbm(x * 0.0009 + 31.7, z * 0.0009 - 12.3, 3) * 250.0;
  double px = x + wx, pz = z + wz;

  float rolling = nBase.fbm(px * 0.0009, pz * 0.0009, 4);
  float hills = nHill.fbm(px * 0.0030, pz * 0.0030, 5);
  float hillMask = smoothstepf(-0.25f, 0.35f, nHillMask.fbm(px * 0.0007, pz * 0.0007, 3));
  float detail = nDetail.fbm(x * 0.03, z * 0.03, 3);
  const float cont = M.cont;

  // ---- coastal profile: sea floor, shallows, beach, low coastal plain (continuous, flat at the shoreline)
  float base;
  if (cont < 0) {
    base = seabed(x, z, px, pz, -cont * 0.6f, nullptr);  // wider shelves than the coast scale alone gives
  } else {
    base = WATER_LEVEL - 1.5f + 3.5f * smoothstepf(0.0f, 0.07f, cont);
  }
  base += detail * 0.4f;
  // rocky coasts: cliffs rise straight from the sea where the coast field says so (never in wetlands)
  float cliffK = smoothstepf(0.10f, 0.32f, nCoast.fbm(x * 0.0011, z * 0.0011, 3)) * (1.0f - w[BI_MARSH]);
  float cliffH = 12.0f + 14.0f * smoothstepf(-0.3f, 0.4f, nCoast.fbm(x * 0.004 + 5.3, z * 0.004, 2));
  base += cliffK * cliffH * smoothstepf(0.006f, 0.022f, cont);
  const float inland = smoothstepf(0.03f, 0.20f, cont);
  const float hinter = smoothstepf(0.10f, 2.2f, cont);  // the hinterland rises over ~5-8 km from the coast
  const float wet = 1.0f - smoothstepf(0.15f, 0.70f, w[BI_MARSH]);  // wetlands stay flat at the water level

  // ---- shared large and medium scale relief (amplitude and style per biome)
  float aReg = 0, aBig = 0, aMid = 0, kRdg = 0, aEsc = 0, kTer = 0;
  for (int b = 0; b < BI_COUNT; b++) {
    aReg += REL_REG[b] * w[b]; aBig += REL_BIG[b] * w[b]; aMid += REL_MID[b] * w[b]; kRdg += REL_RDG[b] * w[b];
    aEsc += REL_ESC[b] * w[b]; kTer += REL_TER[b] * w[b];
  }
  float ridge = (kRdg > 0.002f || w[BI_CONIFER] > 0.002f) ? nRidge.ridged(px * 0.0007, pz * 0.0007, 5) : 0.0f;
  float shared = 0;
  if (aBig + aMid + aEsc + aReg > 0.01f) {
    // regional uplands and plateaus (tens of km): the land is not one average height above the sea.
    // Dry lands step up in broad tiers (tablelands); elsewhere the uplands roll.
    float reg = nBase.fbm(px * 0.000045 - 17.0, pz * 0.000045 + 23.0, 3);
    float rs = smooth01(reg * 1.5f + 0.45f);
    if (kTer > 0.002f) rs = lerpf(rs, terrace(rs * 4.0f, 1.0f) / 4.0f, kTer * 0.8f);
    // broad rises, uplands and basins (3-7 km)
    float big = nBase.fbm(px * 0.00017 + 7.7, pz * 0.00017 - 3.3, 3);
    float bs = smooth01(big * 1.3f + 0.5f) * 1.15f - 0.15f;  // -0.15 (basins, sometimes lakes) .. 1
    if (kTer > 0.002f) bs = lerpf(bs, terrace(bs * 6.0f, 1.0f) / 6.0f, kTer);  // stepped uplands in the dry lands
    // hills and hollows (300-1200 m), sharpened into ridges in forests, taiga and mountains
    float mid = nHill.fbm(px * 0.0013 - 5.1, pz * 0.0013 + 8.9, 3) * 1.8f;
    mid = lerpf(mid, ridge * 2.0f - 0.6f, kRdg);
    // escarpments: flat-topped uplands with steep scarps
    float esc = 0;
    if (aEsc > 0.01f) esc = smoothstepf(0.02f, 0.14f, nPlateau.fbm(px * 0.0005 + 3.3, pz * 0.0005 - 8.8, 3));
    shared = (aBig * bs + aMid * mid + aEsc * esc) * wet;
    shared += aReg * rs * hinter * wet;
  }

  // ---- per-biome relief (absolute heights, blended by biome weight)
  float h = 0;
  for (int b = 0; b < BI_COUNT; b++) {
    if (w[b] < 0.002f) continue;
    float ha;
    switch (b) {
      case BI_PLAINS:  // wide, gently rolling, very open
        ha = base + inland * (3.0f + rolling * 10.0f + hills * (2.0f + 4.0f * hillMask) + shared);
        break;
      case BI_FOREST:  // rounded hills and valleys
        ha = base + inland * (8.0f + rolling * 16.0f + hills * (10.0f + 14.0f * hillMask) + shared);
        break;
      case BI_JUNGLE: {  // tower karst: big steep-sided haystack hills (60-130 m) over rolling ground
        float id;
        float d1 = domes(px, pz, 230.0f, 101u, 0.80f, id);
        float d2 = domes(px + 31.0, pz - 17.0, 120.0f, 202u, 0.55f, id);
        ha = base + inland * (4.0f + std::max(d1 * (70.0f + 60.0f * hillMask), d2 * 38.0f) + hills * 6.0f + rolling * 6.0f + shared);
        break;
      }
      case BI_CONIFER:  // rugged taiga foothills
        ha = base + inland * (10.0f + ridge * ridge * 110.0f + hills * 14.0f + rolling * 12.0f + shared);
        break;
      case BI_SAVANNA: {  // tablelands with cliff edges, cut by dry canyons
        float pl = nPlateau.fbm(px * 0.0009, pz * 0.0009, 4);
        float tier1 = smoothstepf(0.08f, 0.17f, pl), tier2 = smoothstepf(0.30f, 0.38f, pl);
        float top = 3.0f + rolling * 5.0f + hills * 2.0f + tier1 * (32.0f + 16.0f * hillMask) + tier2 * 24.0f;
        float cn = std::fabs(nCanyon.fbm(px * 0.0008, pz * 0.0008, 3));
        float canyon = 1.0f - smoothstepf(0.010f, 0.030f, cn);
        top -= canyon * (14.0f + tier1 * 30.0f + tier2 * 14.0f);
        ha = base + inland * (top + shared);
        if (canyon > 0 && base > WATER_LEVEL + 1.4f) ha = std::max(ha, WATER_LEVEL + 1.6f);  // dry canyon floors
        break;
      }
      case BI_MARSH: {  // flat wetland at water level: pools and humps
        float marsh = WATER_LEVEL - 0.35f + hills * 2.6f + detail * 0.7f + rolling * 1.0f;
        ha = lerpf(base, marsh, smoothstepf(0.0f, 0.05f, cont));
        break;
      }
      case BI_DESERT: {  // sand seas of big draa dunes, and rock deserts with mesas and buttes
        float erg = ergMask(px, pz);
        // draa: long dune ridges ~400 m apart, 20-60 m tall (gentle windward side, steep slip face) ...
        double u = (x * duneDirX + z * duneDirZ + wx * 0.8) / 380.0;
        double v = (-x * duneDirZ + z * duneDirX) / 600.0;
        float f = fractd(u + nDune.fbm(v * 0.9, u * 0.15, 2) * 0.6);
        float prof = f < 0.72f ? smooth01(f / 0.72f) : smooth01((1.0f - f) / 0.28f);
        float amp = 18.0f + 42.0f * smoothstepf(-0.4f, 0.5f, nDune.fbm(x * 0.0012 + 9.1, z * 0.0012, 2));
        // ... with smaller dunes (~70 m) riding on them
        double u2 = (x * duneDirX + z * duneDirZ) / 72.0, v2 = (-x * duneDirZ + z * duneDirX) / 110.0;
        float f2 = fractd(u2 + nDune.fbm(v2, u2 * 0.2, 2) * 0.5);
        float prof2 = f2 < 0.7f ? smooth01(f2 / 0.7f) : smooth01((1.0f - f2) / 0.3f);
        float dunes = 4.0f + prof * amp + prof2 * (2.5f + 3.5f * prof) + rolling * 6.0f;
        // rock desert: flat sand and gravel plains with tall flat-topped buttes and mesas (60-130 m)
        float bm = nPlateau.fbm(px * 0.0011 + 17.0, pz * 0.0011 - 9.0, 4);
        float butte = smoothstepf(0.195f, 0.25f, bm), cap = smoothstepf(0.325f, 0.36f, bm);
        float rockPlain = 4.0f + rolling * 8.0f + hills * 2.0f + butte * (60.0f + 40.0f * hillMask) + cap * 32.0f;
        rockPlain = terrace(rockPlain + detail * 0.6f, 8.0f) * 0.35f + rockPlain * 0.65f;  // ledges on the walls
        // dry basins stay above the water level (pans, not lakes)
        ha = base + inland * (lerpf(rockPlain, dunes, erg) + std::max(shared, -2.0f));
        break;
      }
      case BI_TUNDRA: {  // low cold plains dotted with kettle lakes
        ha = base + inland * (3.0f + rolling * 6.0f + hills * 3.0f + shared);
        float id;
        float pit = domes(px - 77.0, pz + 51.0, 260.0f, 303u, 0.35f, id);
        // kettle lakes only where the plain lies close to the water (no pits sunk into uplands)
        float low = 1.0f - smoothstepf(WATER_LEVEL + 6.0f, WATER_LEVEL + 22.0f, ha);
        ha = lerpf(ha, WATER_LEVEL - 1.4f + detail * 0.3f, smoothstepf(0.05f, 0.45f, pit) * inland * low);
        break;
      }
      default:  // BI_MOUNTAIN: alpine meadows; the range relief itself is added below for every biome
        ha = base + inland * (10.0f + rolling * 14.0f + hills * 8.0f + shared);
        break;
    }
    h += w[b] * ha;
  }

  // ---- mountain ranges. Added whatever the biome, so foothills rise through the neighbouring lowlands.
  const float R = M.mountRaw;
  float trunk = 0.0f;
  if (R > 0.0005f) {
    h += rangeHeight(x, z, px, pz, R, hills, &trunk) * inland * (1.0f - w[BI_MARSH]);
  }

  // ---- rivers: zero-crossings of a warped low-frequency noise carve valleys down to the water level.
  // Valleys widen where the land around is high, so rivers run in open valleys rather than slot gorges.
  // Towards a mountain range a river narrows down to its source (full depth, shrinking width), so its bed
  // never rises above the water: no dry or climbing river beds. Deserts keep shallow dry wadis.
  double rx = x + wx * 1.4, rz = z + wz * 1.4;
  float rv = std::fabs(nRiver.fbm(rx * 0.00035, rz * 0.00035, 3)) * 1.6f;
  float strength = (1.0f - 0.75f * w[BI_DESERT]) * smoothstepf(0.04f, 0.12f, cont);
  float span = 1.0f - smoothstepf(0.06f, 0.24f, R);
  float floorH = WATER_LEVEL + 1.2f + hills * 1.5f;
  float relief = clampf(h - floorH, 0.0f, 420.0f);
  float valley = 0, channel = 0;
  if (span > 0.002f && strength > 0.0f) {
    valley = (1.0f - smoothstepf(0.0f, (0.13f + relief * 0.0016f) * (0.35f + 0.65f * span), rv)) * strength *
             smoothstepf(0.0f, 0.25f, span);
    channel = (1.0f - smoothstepf(0.010f * span, 0.032f * span, rv)) * strength;
  }
  if (h > floorH) {
    float vv = valley * valley;
    h = lerpf(h, floorH + (h - floorH) * 0.07f, vv);
  }
  // the channel only cuts where the valley floor is already close to the water: where the floor rises (uplands,
  // foothills) the river thins out to its source instead of sawing a slot canyon down to the water level
  channel *= 1.0f - smoothstepf(WATER_LEVEL + 8.0f, WATER_LEVEL + 30.0f, h);
  if (h > WATER_LEVEL - 2.6f) h = lerpf(h, WATER_LEVEL - 2.6f + detail * 0.4f, channel);
  if (riverOut) *riverOut = std::max(channel, valley * 0.5f);
  return std::min(h, WORLD_MAX_H);
}

// Mountain range relief above the lowland (m). R: range field (0 outside .. 1 on the axis). trunkOut: 0..1 in
// the floor of a glacial trunk valley.
float WorldGen::rangeHeight(double x, double z, double px, double pz, float R, float hills, float* trunkOut) const {
  // broad uplift: foothills on the outer belt, high valley floors (~550-850 m) in the core. It rises over
  // 6-10 km, so the approach to a range is a long climb, not a wall.
  float up = 820.0f * R;
  float env = smoothstepf(0.20f, 0.75f, R);  // where the high relief grows
  // massifs (~9 km) and ridges (~3 km): ridged noise gives sharp crests; t^2 (2 - t) keeps the valley floors
  // broad and U-shaped while the crests stay sharp. Ridges run everywhere in the core, so there are slopes
  // to climb all around, not flat high plains between isolated blocks.
  float m1 = nRidge.ridged(px * 0.00011 + 71.0, pz * 0.00011 - 33.0, 3);
  float t1 = clampf((m1 - 0.10f) * 1.2f, 0.0f, 1.0f);
  float massif = t1 * t1 * (2.0f - t1);
  float m2 = nMount.ridged(px * 0.00036 - 12.0, pz * 0.00036 + 45.0, 3);
  float t2 = clampf((m2 - 0.12f) * 1.2f, 0.0f, 1.0f);
  float ridges = t2 * t2 * (2.0f - t2);
  float m3 = nMount.ridged(px * 0.0011 + 5.0, pz * 0.0011 - 9.0, 2);    // spurs and gullies (~900 m)
  float crag = nDetail.ridged(px * 0.0045 + 5.0, pz * 0.0045 - 7.0, 2);  // rocky crests
  // high plateaus: in places the core is a broad, rolling plateau with lower summits on top
  float plat = smoothstepf(0.32f, 0.55f, nPlateau.fbm(x * 0.00004 + 3.3, z * 0.00004 - 8.8, 2)) * env;
  // passes: the crest line dips in places
  float pass = smoothstepf(-0.35f, 0.30f, nMount.fbm(x * 0.0001 + 3.0, z * 0.0001 + 8.0, 2));
  // long glacial trunk valleys wind through the range: flat floors ~0.5-1 km wide between km-long flanks,
  // walkable ways into the heart of the range
  float tv = std::fabs(nCanyon.fbm(px * 0.00005 - 61.0, pz * 0.00005 + 27.0, 2));
  float trunk = 1.0f - smoothstepf(0.010f, 0.12f, tv);
  trunk = trunk * trunk * (3.0f - 2.0f * trunk) * env;
  if (trunkOut) *trunkOut = trunk;
  float relief = env * (0.45f + 0.55f * pass) * (1.0f - 0.92f * trunk);
  // horns: the tops of the massifs sharpen into peaks; crags and gullies roughen the high faces
  float horns = t1 * t1 * t1 * t2;
  float high = relief * (1050.0f * massif * (1.0f - 0.55f * plat) + 380.0f * horns * (1.0f - plat) +
                         480.0f * ridges * (0.55f + 0.45f * massif) + 190.0f * m3 * (0.4f + 0.6f * massif) +
                         90.0f * crag * crag * massif * (0.3f + 0.7f * t2));
  float foot = smooth01(R * 2.4f) * (1.0f - env) * (25.0f + 70.0f * m3);  // rolling foothills on the outer belt
  return up * (1.0f - 0.25f * trunk) + plat * 420.0f * (1.0f - trunk) + high + foot + hills * 15.0f * env;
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
  q.waterLevel = WATER_LEVEL;
  return q;
}

// A region keeps its candidate site only if no neighbouring region's candidate is closer than
// SITE_MIN_SPACING with a higher priority (pure function of the candidates: no recursion, deterministic).
bool WorldGen::siteForRegion(int64_t rx, int64_t rz, StructureSite& s) const {
  const double SITE_MIN_SPACING = 500.0;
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

Surface WorldGen::surface(double x, double z, vec3 n, float h, const float* w, float river) const {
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
      {0.33f, 0.42f, 0.21f},  // mountains: alpine meadow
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
      {0.50f, 0.50f, 0.46f},  // mountains: scree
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
  float md = meadow(x, z) * (1.0f - fr) * (w[BI_PLAINS] + w[BI_FOREST] + w[BI_MOUNTAIN] * 0.6f);
  c = lerp(c, vec3(0.45f, 0.58f, 0.20f), md * 0.40f);

  // rock tone: broad patches of lighter / darker and warmer / cooler stone. Deliberately independent of the
  // altitude: height-driven strata turned into dense horizontal stripes on steep faces.
  float sv = nStrata.fbm(x * 0.012, z * 0.012, 3);
  float sw = nStrata.fbm(x * 0.004 + 41.3, z * 0.004 - 17.9, 2);
  float layered = w[BI_DESERT] + w[BI_SAVANNA] + w[BI_MOUNTAIN] * 0.5f + w[BI_CONIFER] * 0.3f + 0.25f;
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
  // above the tree line: alpine meadows give way to scree and bare rock
  float tl = treeLine(M.temp);
  float alpine = smoothstepf(tl - 20.0f, tl + 150.0f, h + var * 40.0f);
  rockK = std::max(rockK, alpine * (0.62f + 0.38f * smoothstepf(0.08f, 0.26f, slope)));
  rockK = clampf(rockK, 0.0f, 1.0f);
  // scree: pale, grey talus fans on the moderately steep slopes of the high mountains
  float scree = alpine * smoothstepf(0.12f, 0.24f, slope) * (1.0f - smoothstepf(0.40f, 0.55f, slope)) *
                smoothstepf(-0.1f, 0.3f, nPatch.fbm(x * 0.008 - 5.0, z * 0.008 + 2.0, 2));
  vec3 rockC = lerp(rock * (0.9f + var * 0.25f), vec3(0.58f, 0.57f, 0.54f) * (0.92f + var * 0.15f), scree * 0.7f);
  c = lerp(c, rockC, rockK);

  // snow: altitude (snow line depends on the temperature), tundra patches; steep faces stay bare
  float sl = snowLine(M.temp);
  float hs = h + nSnow.fbm(x * 0.004, z * 0.004, 3) * 70.0f + nSnow.fbm(x * 0.02 + 3.0, z * 0.02, 2) * 15.0f;
  float snow = smoothstepf(sl - 50.0f, sl + 60.0f, hs);
  // patchy dusting from below the tree line up to the snow line (snow-laden trees grow on it)
  float dustK = smoothstepf(tl - 60.0f, tl + 60.0f, hs);
  if (dustK > 0.0f) {
    float pn = nSnow.fbm(x * 0.03 + 7.1, z * 0.03 - 3.3, 2);
    snow = std::max(snow, dustK * smoothstepf(0.0f, 0.24f, pn + dustK * 0.12f - 0.12f) * 0.45f);
  }
  // glaciers: ice fills the floors of the high valleys and flows down the trunk valleys below the snow line
  float glacier = 0.0f;
  if (M.mountRaw > 0.2f && h > sl - 450.0f) {
    double gx = nWarp.fbm(x * 0.0009, z * 0.0009, 3) * 250.0, gz = nWarp.fbm(x * 0.0009 + 31.7, z * 0.0009 - 12.3, 3) * 250.0;
    float tv = std::fabs(nCanyon.fbm((x + gx) * 0.00005 - 61.0, (z + gz) * 0.00005 + 27.0, 2));
    float tongue = (1.0f - smoothstepf(0.008f, 0.03f, tv)) * smoothstepf(sl - 450.0f, sl - 250.0f, h);
    float basin = smoothstepf(sl - 120.0f, sl + 40.0f, h) * (1.0f - smoothstepf(0.06f, 0.16f, slope));
    glacier = std::max(tongue, basin) * smoothstepf(0.2f, 0.4f, M.mountRaw) * (1.0f - smoothstepf(0.22f, 0.36f, slope));
  }
  if (w[BI_TUNDRA] > 0.0f) {  // tundra snow fields, wider in the coldest tundra
    float polar = smoothstepf(-0.7f, -0.9f, M.temp) * 0.12f;
    snow = std::max(snow, w[BI_TUNDRA] * smoothstepf(0.30f - polar, 0.55f - polar, nSnow.fbm(x * 0.006, z * 0.006, 3)) * 0.8f);
  }
  snow *= 1.0f - smoothstepf(0.38f, 0.56f, slope);  // steep faces stay bare rock
  snow = clampf(std::max(snow, glacier), 0.0f, 1.0f);
  c = lerp(c, vec3(0.86f, 0.88f, 0.93f), snow);
  // glacier ice: blue-white, greyer at the dirty margins (moraines)
  vec3 ice = lerp(vec3(0.62f, 0.66f, 0.66f), vec3(0.74f, 0.84f, 0.90f), smoothstepf(0.3f, 0.8f, glacier));
  c = lerp(c, ice * (0.95f + var * 0.08f), glacier * (1.0f - smoothstepf(sl - 50.0f, sl + 150.0f, hs) * 0.6f));

  // woods: the ground under the canopy is dark and slightly bluish, so forests read as dark masses at any
  // distance, also beyond the tree draw distance and on the distant tiles (mountain slopes are wooded below
  // the tree line)
  float mwood = w[BI_MOUNTAIN] * (0.3f + 0.6f * (1.0f - smoothstepf(tl - 120.0f, tl, h)));
  float woods = (w[BI_FOREST] + w[BI_JUNGLE] + w[BI_CONIFER] + 0.4f * w[BI_MARSH] + mwood) * (0.3f + 0.7f * fr) * (1.0f - rockK) *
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
  return s;
}

void WorldGen::grassParams(const float* w, vec3& tint, float& heightScale, float& density) const {
  static const float H[BI_COUNT] = {1.0f, 0.9f, 1.2f, 0.7f, 1.45f, 1.3f, 0.6f, 0.5f, 0.55f};
  static const float D[BI_COUNT] = {0.85f, 0.45f, 0.55f, 0.30f, 0.80f, 0.65f, 0.04f, 0.40f, 0.55f};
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
