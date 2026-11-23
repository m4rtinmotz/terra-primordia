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
static const float WORLD_MAX_H = 700.0f;   // upper bound of the terrain height (highest snowy peaks ~350 m)

// Large-scale fields shared by the climate, the biomes and the relief. None of them depends on the biome
// weights, so the biomes can depend on them (the snowy highlands come from the elevation).
struct Macro {
  float cont;      // continentalness: < 0 sea, ~0 coast, > 0 land (inland grows with it)
  float elev;      // macro elevation above the coastal plain (m): regional uplands + highlands
  float high;      // 0..1 highland field (1 on the rare high plateaus)
  float temp0;     // -1 (polar) .. 1 (tropical), climate before altitude cooling
  float temp;      // after altitude cooling
  float humid;     // -1 (arid) .. 1 (wet)
  float snow;      // 0..1 weight of the snowy highlands biome
};

// Surface material of a terrain vertex (colour + masks used by the terrain shader and placement).
struct Surface {
  vec3 col;      // sRGB albedo
  float rock;    // 0..1 bare rock (cliffs, screes, crags)
  float snow;    // 0..1 snow cover
  float sand;    // 0..1 beach / dune sand
  float ice;     // 0..1 lake ice (frozen lakes of the snowy highlands)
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
  void biomeWeights(double x, double z, float* w) const;
  void biomeWeightsFrom(const Macro& m, float* w) const;
  float continent(double x, double z) const;   // continentalness only (cheap-ish)
  float rockyCoast(double x, double z) const;  // 0..1 where coasts are rocky (sea cliffs, sea stacks)

  // Terrain height without structure effects. w (biome weights) may be null. riverOut: 0..1 river channel /
  // valley; iceOut: 0..1 frozen lake surface (flat ice); macroOut: the large-scale fields at (x, z), to be
  // handed to biomeWeightsFrom / surface instead of computing them again (they are the costly part).
  float baseHeight(double x, double z, const float* w, float* riverOut, float* iceOut = nullptr, Macro* macroOut = nullptr) const;

  // Macro elevation where the snowy highlands begin, for a climate temperature (before altitude cooling).
  static float snowLine(float temp0) { return 136.0f + 22.0f * temp0; }
  // Trees thin out above this terrain height (the bare summits of the snowy highlands).
  static float treeLine(float temp) { return 262.0f + 20.0f * temp; }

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
  Surface surface(double x, double z, vec3 n, float h, const float* w, float river, float ice = 0.0f,
                  const Macro* m = nullptr) const;  // m: macro(x, z) if already known
  // per-biome grass look (tint multiplier, height scale, density)
  void grassParams(const float* w, vec3& tint, float& heightScale, float& density) const;

  TerrainQuery query() const;

 private:
  float domes(double x, double z, float cell, uint32_t salt, float fill, float& id) const;
  // frozen lake basins (0..1), their ice level, and a wider 0..1 shelter around them where the peaks fade out
  float lakes(double x, double z, float& level, float& wide) const;
  float lakeLevel(int64_t cellX, int64_t cellZ, double cx, double cz, float R) const;
  float snowGround(double x, double z, float* snow) const;
  float cliffs(double x, double z, float cont, float marsh) const;
  float continentRaw(double x, double z) const;
  float seabed(double x, double z, double px, double pz, float d, float* reef) const;
  float ergMask(double px, double pz) const { return smoothstepf(-0.05f, 0.25f, nDune.fbm(px * 0.0009, pz * 0.0009, 3)); }
  bool rawSiteForRegion(int64_t rx, int64_t rz, StructureSite& s) const;  // before the spacing rule
  mutable std::mutex siteMutex;
  mutable std::unordered_map<uint64_t, std::pair<bool, StructureSite>> siteCache;
};
