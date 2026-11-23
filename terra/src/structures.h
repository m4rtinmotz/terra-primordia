#pragma once
// Rare discoverable landmarks: abandoned human traces (ruins, stone circles, camps, dolmens, cairns,
// an overgrown temple, sunken ruins, fishing camps, mammoth-bone huts, painted rock shelters, stilt huts,
// jungle shrines, stone corrals, watchtowers) and natural ones (carcasses, giant trees, caves, ponds,
// rock arches, oases, nesting grounds, tar pits, hot springs, petrified forests). Placement is fully deterministic from (worldSeed, region coordinates) and the BASE terrain.
#include <cstdint>
#include <vector>
#include "meshes.h"  // Vtx, MeshData
#include "biome.h"
#include "creature_types.h"

// Terrain access supplied by the engine. All callbacks must be deterministic.
struct TerrainQuery {
  float (*height)(void* ctx, double x, double z);                // BASE terrain height, without structure effects
  void (*biome)(void* ctx, double x, double z, float* w);        // fills w[BI_COUNT] (weights summing to ~1)
  float (*ice)(void* ctx, double x, double z);                   // 0..1 lake ice at the BASE terrain (may be null)
  void* ctx;
  float waterLevel;                                              // global sea/lake level (10.0)
};

enum StructureType {
  ST_RUINS,         // walled ruin with a colonnade (plains, forest, savanna, desert)
  ST_STONE_CIRCLE,  // ring of menhirs (plains, tundra, savanna)
  ST_CARCASS,       // giant skeleton (savanna, desert, tundra)
  ST_CAMP,          // abandoned hunters' camp (taiga, tundra, forest)
  ST_GIANT_TREE,    // ancient giant tree (forest, jungle, marsh)
  ST_CAVE,          // cave mouth in a slope (snowy highlands, jungle, taiga, desert)
  ST_POND,          // watering hole (plains, forest, marsh, highlands)
  ST_ROCK_ARCH,     // natural stone arch with strata (desert, savanna, highlands, rocky coasts)
  ST_OASIS,         // palm-ringed pool (desert, savanna)
  ST_TEMPLE,        // overgrown stepped pyramid that can be climbed (jungle)
  ST_CAIRN,         // stacked-stone cairns and a ruined dry-stone shelter (snowy highlands, tundra, taiga)
  ST_SUNKEN_RUINS,  // half-submerged columns in shallow water (marsh, coastal lagoons)
  ST_DOLMEN,        // megalithic dolmen with a menhir alignment (plains, forest)
  ST_FISH_CAMP,     // fishing camp on a shore: drying racks, beached dugouts, a stake fish trap (any coast)
  ST_BONE_HUTS,     // mammoth-bone huts, some collapsed (tundra, taiga)
  ST_ROCK_SHELTER,  // rock overhang with ochre paintings and a cold hearth (savanna, desert, highlands)
  ST_STILT_HUTS,    // huts on stilts over shallow water, walkways, one collapsed (marsh)
  ST_SHRINE,        // overgrown stone platform with a carved head and stelae (jungle)
  ST_CORRAL,        // herders' dry-stone corral with a ruined round hut (plains, savanna)
  ST_WATCHTOWER,    // collapsed wooden watchtower inside a broken palisade (taiga, forest)
  ST_TARN,          // highland lake (25-55 m) in a high, flat hollow below the snow, boulder shores
  ST_IGLOOS,        // igloo camp: snow-block domes, hearth, windbreak, sled, drying rack (snowy highlands, tundra)
  ST_FROZEN_MAMMOTH,// a mammoth breaking out of an old ice mound (snowy highlands)
  ST_NESTS,         // dinosaur nesting ground: mud nests with clutches of eggs, some hatched (savanna, plains, forest, marsh)
  ST_TAR_PIT,       // black tar pool with trapped bones and a dead tree (plains, savanna, marsh, tundra)
  ST_HOT_SPRINGS,   // cascade of travertine basins of warm turquoise water (tundra, snowy highlands, taiga)
  ST_BEACHED_SKELETON, // skeleton of a great marine reptile washed up on a beach (sea beaches)
  ST_PETRIFIED_FOREST, // fallen trunks turned to banded stone, stumps and chips (desert, savanna)
  ST_BARROW,        // grassy burial mound with a kerb of stones and a portal entrance (plains, forest, tundra, taiga)
  ST_COUNT
};

// Hook for later (roguelike / multiplayer): a human site could be lived in again. The static world only
// ever generates SS_ABANDONED; another state would come from runtime or server data layered on top of the
// site (keyed by its region), never from world generation. No gameplay uses it yet.
enum SiteState { SS_ABANDONED, SS_ACTIVE, SS_HOSTILE };
// True for types built by people that could host such a state (camps, huts, shelters, towers...).
bool structureIsSettlement(int type);

// Display names (UTF-8), shown as a discovery message.
extern const char* const STRUCTURE_NAMES[ST_COUNT];

struct StructureSite {
  int type;
  double x, z;      // world position of the center
  float y;          // FINAL ground height at center (= structureTerrain at center); for the temple, the level
                    // of the plaza around the pyramid (its mound rises above it)
  float rot;        // yaw (radians), same convention as the vegetation shader (iRotTint.x)
  float radius;     // influence radius (m): terrain is untouched beyond it
  uint32_t seed;
  float waterY;     // local water disc (ponds, oases)
  float waterR;     // waterR = 0 if none
  uint8_t state;    // SiteState; always SS_ABANDONED from world generation (see the hook above)
};

static const double STRUCT_REGION = 520.0;  // world is divided into square regions; at most one site per region

// Region index of a world coordinate (floor division).
inline int64_t structRegionOf(double v) {
  double f = v / STRUCT_REGION;
  int64_t i = (int64_t)f;
  if ((double)i > f) i--;
  return i;
}

// Deterministic. About 2/3 of the land regions get a site (together with the region gate and spacing rule in worldgen).
// Returns false if the region is empty.
bool structureForRegion(int64_t rx, int64_t rz, uint32_t worldSeed, const TerrainQuery& q, StructureSite& out);

// Final ground height near a site given the base height. Returns baseH unchanged at distance >= s.radius,
// C1-continuous everywhere. Sum/compose for several sites is not needed: sites never overlap
// (they stay SITE_MIN_SPACING apart, see WorldGen::siteForRegion).
float structureTerrain(const StructureSite& s, double x, double z, float baseH);

struct StructCollider { float x, z, r; };                  // site-local (relative to site x,z), rotation baked
struct StructSpawn { int creature; float x, z; int count; }; // site-local, rotation baked

// Builds the static mesh (site-local: x,z relative to (s.x, s.z), y relative to s.y, rotation s.rot baked),
// solid colliders and suggested creature spawns. Deterministic. Output vectors are appended to.
// Triangle count <= 6000.
void buildStructure(const StructureSite& s, const TerrainQuery& q, MeshData& out,
                    std::vector<StructCollider>& colliders, std::vector<StructSpawn>& spawns);

// Conservative local bounding box of the built mesh (site-local) for culling: half-size in x/z and y range.
void structureBounds(const StructureSite& s, float& halfXZ, float& yMin, float& yMax);
