#pragma once
// Rare discoverable structures (ruins, stone circles, carcasses, camps, giant trees, caves, ponds).
// Placement is fully deterministic from (worldSeed, region coordinates) and the BASE terrain.
#include <cstdint>
#include <vector>
#include "meshes.h"  // Vtx, MeshData
#include "biome.h"
#include "creature_types.h"

// Terrain access supplied by the engine. All callbacks must be deterministic.
struct TerrainQuery {
  float (*height)(void* ctx, double x, double z);                // BASE terrain height, without structure effects
  void (*biome)(void* ctx, double x, double z, float* w);        // fills w[BI_COUNT] (weights summing to ~1)
  void* ctx;
  float waterLevel;                                              // global sea/lake level (10.0)
};

enum StructureType { ST_RUINS, ST_STONE_CIRCLE, ST_CARCASS, ST_CAMP, ST_GIANT_TREE, ST_CAVE, ST_POND, ST_COUNT };

// French display names (UTF-8), e.g. for a debug overlay or a discovery message.
extern const char* const STRUCTURE_NAMES_FR[ST_COUNT];

struct StructureSite {
  int type;
  double x, z;      // world position of the center
  float y;          // FINAL ground height at center (= structureTerrain at center)
  float rot;        // yaw (radians), same convention as the vegetation shader (iRotTint.x)
  float radius;     // influence radius (m): terrain is untouched beyond it
  uint32_t seed;
  float waterY;     // local water disc (ponds)
  float waterR;     // waterR = 0 if none
};

static const double STRUCT_REGION = 480.0;  // world is divided into square regions; at most one site per region

// Region index of a world coordinate (floor division).
inline int64_t structRegionOf(double v) {
  double f = v / STRUCT_REGION;
  int64_t i = (int64_t)f;
  if ((double)i > f) i--;
  return i;
}

// Deterministic. About a third of land regions get a site. Returns false if the region is empty.
bool structureForRegion(int64_t rx, int64_t rz, uint32_t worldSeed, const TerrainQuery& q, StructureSite& out);

// Final ground height near a site given the base height. Returns baseH unchanged at distance >= s.radius,
// C1-continuous everywhere. Sum/compose for several sites is not needed: sites never overlap
// (one per region, kept radius+20 m away from region borders).
float structureTerrain(const StructureSite& s, double x, double z, float baseH);

struct StructCollider { float x, z, r; };                  // site-local (relative to site x,z), rotation baked
struct StructSpawn { int creature; float x, z; int count; }; // site-local, rotation baked

// Builds the static mesh (site-local: x,z relative to (s.x, s.z), y relative to s.y, rotation s.rot baked),
// solid colliders and suggested creature spawns. Deterministic. Output vectors are appended to.
// Triangle count <= 6000 (giant tree <= ~3500).
void buildStructure(const StructureSite& s, const TerrainQuery& q, MeshData& out,
                    std::vector<StructCollider>& colliders, std::vector<StructSpawn>& spawns);

// Conservative local bounding box of the built mesh (site-local) for culling: half-size in x/z and y range.
void structureBounds(const StructureSite& s, float& halfXZ, float& yMin, float& yMax);
