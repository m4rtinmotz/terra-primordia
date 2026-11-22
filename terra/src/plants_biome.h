#pragma once
// Biome-specific plant species (savanna, jungle, marsh, desert, tundra...).
// Every builder appends one mesh to `m` with its origin at the ground center, +Y up, meters at scale 1.
// detail: 0 = full (near), 1 = low (medium distance), 2 = very low (far).
// Vertex flex goes from 0 at the base to ~1 at leaf tips (drives wind sway in SH_VEG_VS).
// Meshes depend only on the Rng state passed in (deterministic, no global state).
#include <cstdint>
#include "meshes.h"

enum PlantId {
  PL_ACACIA,         // savanna umbrella tree ~9 m
  PL_PALM,           // Williamsonia / cycad-palm ~7 m
  PL_JUNGLE_GIANT,   // emergent jungle tree ~26 m with buttress roots and lianas
  PL_BIG_LEAF,       // jungle understory elephant-ear plant ~1.6 m
  PL_REEDS,          // marsh reeds with cattails ~2.2 m
  PL_CYPRESS,        // swamp cypress ~14 m with knees and hanging moss
  PL_LILY_PADS,      // floating lily pads at y = 0 (water surface)
  PL_DRY_BUSH,       // tangled thorny dry bush (desert / savanna)
  PL_SUCCULENT,      // desert aloe rosette or barrel plant ~0.8 m (variant chosen by seed)
  PL_TUNDRA_SHRUB,   // low dwarf shrub ~0.5 m
  PL_SNOW_PINE,      // cold conifer ~11 m with snow on the tiers
  PL_MUSHROOMS,      // cluster of small forest mushrooms
  PL_TALL_GRASS,     // savanna clump of tall dry golden grass ~1.1 m
  PL_BOULDER_RED,    // buildBoulder variant 0: red sandstone with strata (desert)
  PL_BOULDER_LICHEN, // buildBoulder variant 1: grey rock with lichen spots (tundra)
  PL_COUNT
};

struct PlantSpecInfo {
  const char* name;
  float drawDist, lodDist;  // max render distance / distance where LOD1 kicks in
  bool castShadow;
  float collideRadius;      // trunk/rock collision radius at scale 1 (0 = walk through)
  float boundRadius;        // approx horizontal bounding radius at scale 1
  float boundHeight;        // approx height at scale 1
  float sway;               // wind sway factor (uSway) 0..0.5
  float sss;                // foliage translucency (uSSS) 0..0.6
};
extern const PlantSpecInfo PLANT_SPECS[PL_COUNT];

void buildAcacia(MeshData& m, Rng& r, int detail);
void buildPalm(MeshData& m, Rng& r, int detail);
void buildJungleGiant(MeshData& m, Rng& r, int detail);
void buildBigLeaf(MeshData& m, Rng& r, int detail);
void buildReeds(MeshData& m, Rng& r, int detail);
void buildCypress(MeshData& m, Rng& r, int detail);
void buildLilyPads(MeshData& m, Rng& r, int detail);
void buildDryBush(MeshData& m, Rng& r, int detail);
void buildSucculent(MeshData& m, Rng& r, int detail);
void buildTundraShrub(MeshData& m, Rng& r, int detail);
void buildSnowPine(MeshData& m, Rng& r, int detail);
void buildMushrooms(MeshData& m, Rng& r, int detail);
void buildTallGrass(MeshData& m, Rng& r, int detail);
// variant 0: red sandstone desert boulder with strata bands; 1: grey tundra rock with lichen
void buildBoulder(MeshData& m, Rng& r, int detail, int variant);

// Clears `out` and builds plant `plantId` (PlantId) at `detail` (clamped to 0..2).
// Same (plantId, detail, seed) always gives the same mesh. Shape-defining parameters
// (height, variant...) are drawn first so the LODs of one seed match.
void buildPlant(int plantId, int detail, uint32_t seed, MeshData& out);
