#pragma once
// Infinite, fully deterministic world generator.
// Every function here is a pure function of (seed, absolute coordinates): the same seed and the
// same coordinates always give exactly the same terrain, biomes, vegetation and structures.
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

struct WorldGen {
  uint32_t seed = 0;
  Noise nWarp, nBase, nHill, nHillMask, nRidge, nMount, nRiver, nDetail, nTemp, nHumid;
  Noise nForest, nMoist, nMeadow, nSnow, nPatch;

  void init(uint32_t seed);

  // Climate -> smooth biome weights (sum = 1)
  void climate(double x, double z, float& temp, float& humid) const;
  void biomeWeights(double x, double z, float* w) const;

  // Terrain height without structure effects. w (biome weights) may be null.
  float baseHeight(double x, double z, const float* w, float* riverOut) const;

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
  vec3 groundColor(double x, double z, vec3 n, float h, const float* w, float river) const;
  // per-biome grass look (tint multiplier, height scale, density)
  void grassParams(const float* w, vec3& tint, float& heightScale, float& density) const;

  TerrainQuery query() const;

 private:
  mutable std::mutex siteMutex;
  mutable std::unordered_map<uint64_t, std::pair<bool, StructureSite>> siteCache;
};
