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
  // --- v3 trees (plants_trees.cpp): two signature trees per biome
  PL_GINKGO,         // plains: broad fan-leaved ginkgo ~14 m, golden-green
  PL_BAOBAB,         // savanna: massive bottle trunk ~12 m, sparse crown
  PL_SCALE_TREE,     // marsh: Lepidodendron ~20 m, scaly pole trunk, forked crown of grassy tufts
  PL_DRAGON_TREE,    // desert: Dracaena-like umbrella of forked branches with spiky rosettes ~6 m
  PL_BIRCH,          // tundra: small white-barked dwarf birch ~5 m, sparse light crown
  PL_LARCH,          // snowy highlands (scoured knobs), taiga: slender larch ~16 m, light yellow-green conical crown
  PL_STONE_PINE,     // snowy highlands: wind-shaped stone pine ~10 m, rounded dark clumps on a twisted trunk
  // --- v3 ground cover and landmark props (plants_props.cpp)
  PL_BEACH_GRASS,    // coast: dune grass clump ~0.8 m
  PL_DRIFTWOOD,      // coast: bleached, twisted driftwood log ~4 m long, lying on sand
  PL_ALPINE_FLOWERS, // highlands: cushion plants with tiny flowers ~0.25 m
  PL_TERMITE_MOUND,  // savanna: tall cathedral termite mound ~4 m, ochre clay
  PL_HOODOO,         // desert: banded sandstone pillar ~9 m with a cap rock
  PL_SEA_STACK,      // coast: tall rock pillar standing in the sea ~25 m (base well below the water)
  PL_ERRATIC,        // tundra / plains: huge lonely glacial boulder ~5 m
  PL_KOPJE,          // savanna: pile of rounded granite boulders ~6 m
  PL_SEAWEED,        // ocean floor: swaying kelp / seaweed fronds ~3 m
  PL_CORAL,          // warm shallow sea floor: colourful coral and sponge cluster ~1.2 m
  PL_KELP,           // cool shelf: tall kelp stand, ribbons rising 6-11 m
  PL_SEA_FANS,       // warm reefs: large gorgonian fans ~2 m and whip corals
  PL_SPONGES,        // shelf and deeper sea floor: barrel sponges ~1 m and anemones
  // --- v3.3 highland props (plants_props.cpp)
  PL_SCREE,          // highlands: talus patch of angular stones (0.1-1 m) on rocky slopes, ~4 m across
  PL_CAIRN,          // highlands: stack of flat stones ~1.5 m on open alpine ground and passes
  // --- v3.2 layered jungle (plants_jungle.cpp)
  PL_EMERGENT,       // jungle: kapok-like emergent ~48 m, pale trunk, buttresses, flat umbrella crown
  PL_CANOPY_TREE,    // jungle: mid-canopy tree 18-27 m, closed rounded crown, lianas and vine strands
  PL_VINE_TREE,      // jungle: understory tree ~9 m draped in a curtain of hanging vines
  PL_HELICONIA,      // jungle: clump of paddle leaves ~2 m with red or yellow lobster-claw bracts
  // --- v4 dressing (plants_extra.cpp)
  PL_ICE_SPIRES,     // snowy highlands: cluster of leaning blue ice spikes 5-9 m
  PL_SNOW_ROCK,      // snowy highlands: grey boulder with a snow cap ~2 m
  PL_SNOWDRIFT,      // snowy highlands: long wind-sculpted drift with a cornice ~10 m
  PL_FROST_SHRUB,    // snowy highlands / tundra: bare dwarf shrub with rime ~0.7 m
  PL_ICE_BLOCKS,     // frozen lakes: pressure ridge of tumbled ice slabs ~7 m long
  PL_MOSSY_STUMP,    // forest / taiga: broken stump with moss and bracket fungi ~1 m
  PL_BONES,          // desert / savanna / tundra: bleached skeleton of a big animal ~4 m
  PL_COTTON_GRASS,   // tundra / marsh: tufts with white cotton heads ~0.5 m
  PL_SNAG,           // marsh: dead grey trunk standing in the water ~6 m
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
// v3 trees (plants_trees.cpp)
void buildGinkgo(MeshData& m, Rng& r, int detail);
void buildBaobab(MeshData& m, Rng& r, int detail);
void buildScaleTree(MeshData& m, Rng& r, int detail);
void buildDragonTree(MeshData& m, Rng& r, int detail);
void buildBirch(MeshData& m, Rng& r, int detail);
void buildLarch(MeshData& m, Rng& r, int detail);
void buildStonePine(MeshData& m, Rng& r, int detail);
// v3 props (plants_props.cpp)
void buildBeachGrass(MeshData& m, Rng& r, int detail);
void buildDriftwood(MeshData& m, Rng& r, int detail);
void buildAlpineFlowers(MeshData& m, Rng& r, int detail);
void buildTermiteMound(MeshData& m, Rng& r, int detail);
void buildHoodoo(MeshData& m, Rng& r, int detail);
void buildSeaStack(MeshData& m, Rng& r, int detail);
void buildErratic(MeshData& m, Rng& r, int detail);
void buildKopje(MeshData& m, Rng& r, int detail);
void buildSeaweed(MeshData& m, Rng& r, int detail);
void buildCoral(MeshData& m, Rng& r, int detail);
void buildKelpStand(MeshData& m, Rng& r, int detail);
void buildSeaFans(MeshData& m, Rng& r, int detail);
void buildSponges(MeshData& m, Rng& r, int detail);
void buildScree(MeshData& m, Rng& r, int detail);
void buildCairn(MeshData& m, Rng& r, int detail);
// v3.2 layered jungle (plants_jungle.cpp)
void buildEmergent(MeshData& m, Rng& r, int detail);
void buildCanopyTree(MeshData& m, Rng& r, int detail);
void buildVineTree(MeshData& m, Rng& r, int detail);
void buildHeliconia(MeshData& m, Rng& r, int detail);
// v4 dressing (plants_extra.cpp)
void buildIceSpires(MeshData& m, Rng& r, int detail);
void buildSnowRock(MeshData& m, Rng& r, int detail);
void buildSnowdrift(MeshData& m, Rng& r, int detail);
void buildFrostShrub(MeshData& m, Rng& r, int detail);
void buildIceBlocks(MeshData& m, Rng& r, int detail);
void buildMossyStump(MeshData& m, Rng& r, int detail);
void buildBones(MeshData& m, Rng& r, int detail);
void buildCottonGrass(MeshData& m, Rng& r, int detail);
void buildSnag(MeshData& m, Rng& r, int detail);

// Clears `out` and builds plant `plantId` (PlantId) at `detail` (clamped to 0..2).
// Same (plantId, detail, seed) always gives the same mesh. Shape-defining parameters
// (height, variant...) are drawn first so the LODs of one seed match.
void buildPlant(int plantId, int detail, uint32_t seed, MeshData& out);
