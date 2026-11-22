#pragma once
// Infinite, fully deterministic world generator.
// Every function here is a pure function of (seed, absolute coordinates): the same seed and the
// same coordinates always give exactly the same terrain, biomes, vegetation and structures.
// Only +,-,*,/, floor and sqrt are used on the generation path (no libm transcendental calls), so the
// result is bit-identical between the Linux and Windows builds.
#include <vector>
#include <mutex>
#include <unordered_map>
#include "mathx.h"
#include "noise.h"
#include "biome.h"
#include "structures.h"

static const float CELL = 2.0f;           // terrain grid spacing (m)
static const int CHUNK_CELLS = 64;        // cells per chunk side
static const float CHUNK_SIZE = 128.0f;   // chunk side (m)
static const float WATER_LEVEL = 10.0f;   // global sea / lake / river level
static const float WORLD_MAX_H = 3200.0f;  // upper bound of the terrain height (highest peaks)
static const float CONT_SCALE = 3.5f;      // continentalness per noise unit (see continentRaw)

// Large-scale fields shared by the climate, the biomes and the relief.
struct Macro {
  float cont;      // continentalness: < 0 ocean, ~0 coast, > 0 land (inland grows with it)
  float mountRaw;  // 0..1 mountain range field: 0 outside, foothills ~0.1-0.35, alpine core above ~0.5
  float mount;     // 0..1 mountain influence (cools the climate)
  float massif;    // 0..1 core of a mountain range (highest massifs)
  float temp;      // -1 (polar) .. 1 (tropical), after altitude cooling
  float humid;     // -1 (arid) .. 1 (wet)
};

// Surface material of a terrain vertex (colour + masks used by the terrain shader and placement).
struct Surface {
  vec3 col;      // sRGB albedo
  float rock;    // 0..1 bare rock (cliffs, screes, strata)
  float snow;    // 0..1 snow cover
  float sand;    // 0..1 beach / dune sand
};

struct WorldGen {
  uint32_t seed = 0;
  Noise nWarp, nBase, nHill, nHillMask, nRidge, nMount, nRiver, nDetail, nTemp, nHumid;
  Noise nForest, nMoist, nMeadow, nSnow, nPatch;
  Noise nCont, nCoast, nPlateau, nCanyon, nDune, nStrata;
  float duneDirX = 1, duneDirZ = 0;  // prevailing wind of the dune seas (per world)

  void init(uint32_t seed);

  Macro macro(double x, double z) const;
  // Climate -> smooth biome weights (sum = 1)
  void climate(double x, double z, float& temp, float& humid) const;
  void biomeWeights(double x, double z, float* w) const;
  void biomeWeightsFrom(const Macro& m, float* w) const;
  float continent(double x, double z) const;   // continentalness only (cheap-ish)
  // 0..1 mountain range belt (1 on the range axis), before the coast fade. Ranges are long sinuous belts
  // several km wide and tens of km long; they also lift the continents so they rarely break at sea.
  float rangeBelt(double x, double z) const;

  // Terrain height without structure effects. w (biome weights) may be null.
  float baseHeight(double x, double z, const float* w, float* riverOut) const;

  // Snow line / tree line altitude for a temperature (-1..1).
  // snow covers the upper zones of the ranges (summits ~1.8-2.7 km, high valleys ~550-1100 m)
  static float snowLine(float temp) { return 1450.0f + 450.0f * (temp + 1.0f) * 0.5f; }
  static float treeLine(float temp) { return snowLine(temp) - 330.0f; }

  // Structures (rare discoverable sites). Thread-safe, cached, deterministic.
  bool siteForRegion(int64_t rx, int64_t rz, StructureSite& s) const;
  void sitesInBox(double x0, double z0, double x1, double z1, std::vector<StructureSite>& out) const;
  static float applySites(const std::vector<StructureSite>& sites, double x, double z, float h);
  // Final height (base + structures) computed from scratch: slow, use chunk data when available.
  float heightSlow(double x, double z) const;

  // Vegetation / colour helpers (pure)
  float forestMask(double x, double z) const;   // 0..1 local clustering of trees
  float moisture(double x, double z) const;     // 0..1
  float meadow(double x, double z) const;       // 0..1 flowery patches
  Surface surface(double x, double z, vec3 n, float h, const float* w, float river) const;
  // per-biome grass look (tint multiplier, height scale, density)
  void grassParams(const float* w, vec3& tint, float& heightScale, float& density) const;

  TerrainQuery query() const;

 private:
  float domes(double x, double z, float cell, uint32_t salt, float fill, float& id) const;
  float continentRaw(double x, double z) const;
  float seabed(double x, double z, double px, double pz, float d, float* reef) const;
  float rangeHeight(double x, double z, double px, double pz, float R, float hills, float* trunkOut) const;
  static float rangeLift(float belt) { return 0.42f * CONT_SCALE * smoothstepf(0.10f, 0.70f, belt); }
  float ergMask(double px, double pz) const { return smoothstepf(-0.05f, 0.25f, nDune.fbm(px * 0.0003, pz * 0.0003, 3)); }
  bool rawSiteForRegion(int64_t rx, int64_t rz, StructureSite& s) const;  // before the spacing rule
  mutable std::mutex siteMutex;
  mutable std::unordered_map<uint64_t, std::pair<bool, StructureSite>> siteCache;
};
