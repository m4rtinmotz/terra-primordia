#pragma once
// Unified vegetation species registry (original species + biome plants) and placement rules.
#include "meshes.h"
#include "plants_biome.h"
#include "biome.h"

// Species ids: 0..SP_COUNT-1 are the original species (meshes.h), then the biome plants.
static const int NSPECIES = SP_COUNT + PL_COUNT;
inline int plantSpecies(int pl) { return SP_COUNT + pl; }

struct SpeciesDef {
  const char* name;
  float drawDist, lodDist;
  bool castShadow;
  float collideRadius, boundRadius, boundHeight;
  float sway, sss;
  bool small;        // shrinks with distance near its draw distance (fade) and is thinned by the density setting
};
const SpeciesDef& speciesDef(int sp);
MeshData buildSpeciesMesh(int sp, int detail, uint32_t seed);

// Placement rule: candidates on a jittered grid of 'cell' meters; density blended from biome weights.
enum PlaceFlags {
  PF_FOREST = 1,      // multiplied by the local forest clustering mask
  PF_OPEN = 2,        // multiplied by (1 - forest mask): clearings / meadows
  PF_SHORE = 4,       // only close to water (height in [minAbove, maxAbove] is the main filter)
  PF_ON_WATER = 8,    // floats on the water surface (lily pads): y = WATER_LEVEL
  PF_SLOPE = 16,      // likes slopes (rocks)
  PF_MEADOW = 32,     // multiplied by meadow mask
  PF_RIVER = 64,      // boosted near rivers
  PF_TREE = 128,      // thins out towards the tree line, gone above it
  PF_BEACH = 256,     // only on sea beaches (sand, just above the water, near the coast)
  PF_SEA_COAST = 512, // only in the sea close to a rocky shore (sea stacks)
  PF_SAND_OK = 1024,  // grows on sand / dunes (others are mostly excluded from sand)
  PF_SNOW_OK = 2048,  // tolerates snow cover
  PF_ALPINE = 4096,   // only around and above the tree line (alpine meadows)
  PF_SNOWY = 8192,    // snow-laden variant: only on snowy ground of the snowy highlands; grows a bit above the tree line
  PF_GREEN = 16384,   // snow-free conifer: yields to the snow-laden variant wherever that one may grow
  PF_REEF = 32768,    // sea floor: prefers rocky reefs (rock mask under water)
  PF_ROCKY = 65536,   // only on bare rock / scree ground (rock mask)
  PF_ON_ICE = 131072, // only on the ice of frozen lakes (everything else stays off the ice)
};
struct PlaceRule {
  int species;
  float cell;
  float dens[BI_COUNT];
  float minAbove, maxAbove;  // height above WATER_LEVEL allowed
  float maxSlope;
  float scaleMin, scaleMax;
  int flags;
  float sink;                // how much the base is sunk into the ground (m, scaled)
};
const PlaceRule* placeRules(int& count);
