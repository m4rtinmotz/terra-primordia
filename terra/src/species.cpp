#include "species.h"
#include <vector>

namespace {
std::vector<SpeciesDef> buildDefs() {
  std::vector<SpeciesDef> d(NSPECIES);
  for (int s = 0; s < SP_COUNT; s++) {
    const SpeciesInfo& si = SPECIES[s];
    float sway = (s == SP_FERN || s == SP_FLOWER_A || s == SP_FLOWER_B || s == SP_FLOWER_C || s == SP_HORSETAIL) ? 0.18f
                 : (s == SP_ROCK_A || s == SP_ROCK_B || s == SP_LOG) ? 0.0f : 0.45f;
    float sss = (s >= SP_ROCK_A && s <= SP_LOG) ? 0.0f : 0.45f;
    d[s] = {si.name, si.drawDist, si.lodDist, si.castShadow, si.collideRadius, si.boundRadius, si.boundHeight, sway, sss,
            si.drawDist < 400.0f};
  }
  for (int p = 0; p < PL_COUNT; p++) {
    const PlantSpecInfo& pi = PLANT_SPECS[p];
    d[SP_COUNT + p] = {pi.name, pi.drawDist, pi.lodDist, pi.castShadow, pi.collideRadius, pi.boundRadius, pi.boundHeight,
                       pi.sway, pi.sss, pi.drawDist < 400.0f};
  }
  return d;
}
}  // namespace

const SpeciesDef& speciesDef(int sp) {
  static const std::vector<SpeciesDef> defs = buildDefs();
  return defs[sp];
}

MeshData buildSpeciesMesh(int sp, int detail, uint32_t seed) {
  if (sp < SP_COUNT) return buildSpecies(sp, detail, seed);
  MeshData m;
  buildPlant(sp - SP_COUNT, detail, seed, m);
  return m;
}

// Densities per biome, order: PLAINS, FOREST, JUNGLE, CONIFER, SAVANNA, MARSH, DESERT, TUNDRA.
// Values are acceptance probabilities per candidate at full strength; kept moderate on purpose
// (pleasant, not saturated).
static const PlaceRule RULES[] = {
  // species                 cell   densities                                              minAbove maxAbove slope  smin  smax flags                 sink
  {SP_CONIFER_A,             7.5f, {0.03f, 0.16f, 0.02f, 0.50f, 0.00f, 0.00f, 0.00f, 0.05f},  0.7f, 200.f, 0.32f, 0.70f, 1.30f, PF_FOREST, 0.2f},
  {SP_CONIFER_B,             7.5f, {0.03f, 0.14f, 0.00f, 0.42f, 0.00f, 0.00f, 0.00f, 0.07f},  0.7f, 200.f, 0.32f, 0.70f, 1.30f, PF_FOREST, 0.2f},
  {SP_BROADLEAF_A,           7.5f, {0.05f, 0.28f, 0.22f, 0.05f, 0.00f, 0.02f, 0.00f, 0.00f},  0.7f, 200.f, 0.32f, 0.70f, 1.30f, PF_FOREST, 0.2f},
  {SP_BROADLEAF_B,           7.5f, {0.06f, 0.26f, 0.18f, 0.04f, 0.02f, 0.02f, 0.00f, 0.00f},  0.7f, 200.f, 0.32f, 0.70f, 1.30f, PF_FOREST, 0.2f},
  {SP_ARAUCARIA,            12.0f, {0.03f, 0.18f, 0.05f, 0.04f, 0.02f, 0.00f, 0.00f, 0.00f},  0.7f, 200.f, 0.32f, 0.75f, 1.25f, PF_FOREST, 0.2f},
  {SP_DEADTREE,             25.0f, {0.02f, 0.03f, 0.00f, 0.04f, 0.05f, 0.12f, 0.04f, 0.05f},  0.3f, 200.f, 0.35f, 0.80f, 1.20f, 0, 0.2f},
  {SP_TREEFERN_A,            6.0f, {0.02f, 0.22f, 0.32f, 0.02f, 0.00f, 0.06f, 0.00f, 0.00f},  0.4f, 200.f, 0.40f, 0.75f, 1.30f, PF_FOREST | PF_RIVER, 0.1f},
  {SP_TREEFERN_B,            6.0f, {0.02f, 0.18f, 0.26f, 0.00f, 0.00f, 0.05f, 0.00f, 0.00f},  0.4f, 200.f, 0.40f, 0.75f, 1.30f, PF_FOREST | PF_RIVER, 0.1f},
  {SP_CYCAD,                 7.0f, {0.04f, 0.05f, 0.04f, 0.00f, 0.07f, 0.00f, 0.03f, 0.00f},  0.4f, 200.f, 0.40f, 0.70f, 1.30f, 0, 0.1f},
  {SP_BUSH_A,                4.5f, {0.08f, 0.18f, 0.25f, 0.10f, 0.03f, 0.05f, 0.00f, 0.02f},  0.5f, 200.f, 0.45f, 0.70f, 1.50f, PF_FOREST, 0.15f},
  {SP_BUSH_B,                4.5f, {0.10f, 0.15f, 0.20f, 0.08f, 0.04f, 0.04f, 0.00f, 0.03f},  0.5f, 200.f, 0.45f, 0.70f, 1.50f, 0, 0.15f},
  {SP_FERN,                  2.8f, {0.03f, 0.30f, 0.40f, 0.22f, 0.00f, 0.10f, 0.00f, 0.02f},  0.3f, 200.f, 0.50f, 0.70f, 1.50f, PF_FOREST | PF_RIVER, 0.05f},
  {SP_HORSETAIL,             3.2f, {0.25f, 0.25f, 0.25f, 0.20f, 0.12f, 0.55f, 0.00f, 0.12f}, -0.5f, 3.0f, 0.40f, 0.70f, 1.25f, PF_SHORE, 0.05f},
  {SP_ROCK_A,               16.0f, {0.04f, 0.04f, 0.03f, 0.06f, 0.03f, 0.01f, 0.02f, 0.05f}, -2.0f, 400.f, 1.00f, 0.50f, 1.60f, PF_SLOPE, 0.25f},
  {SP_ROCK_B,                7.0f, {0.03f, 0.03f, 0.02f, 0.05f, 0.03f, 0.02f, 0.02f, 0.05f}, -1.5f, 400.f, 1.00f, 0.40f, 1.40f, PF_SLOPE | PF_RIVER, 0.15f},
  {SP_LOG,                  20.0f, {0.00f, 0.28f, 0.22f, 0.32f, 0.00f, 0.10f, 0.00f, 0.00f},  0.8f, 200.f, 0.25f, 0.80f, 1.20f, PF_FOREST, 0.1f},
  {SP_FLOWER_A,              2.5f, {0.32f, 0.08f, 0.00f, 0.00f, 0.03f, 0.00f, 0.00f, 0.04f},  0.8f, 200.f, 0.35f, 0.80f, 1.40f, PF_MEADOW | PF_OPEN, 0.03f},
  {plantSpecies(PL_ACACIA), 14.0f, {0.02f, 0.00f, 0.00f, 0.00f, 0.28f, 0.00f, 0.01f, 0.00f},  0.7f, 200.f, 0.30f, 0.75f, 1.25f, 0, 0.2f},
  {plantSpecies(PL_PALM),    8.0f, {0.01f, 0.05f, 0.28f, 0.00f, 0.03f, 0.02f, 0.00f, 0.00f},  0.5f, 200.f, 0.35f, 0.75f, 1.25f, PF_RIVER, 0.15f},
  {plantSpecies(PL_JUNGLE_GIANT), 16.0f, {0.0f, 0.02f, 0.32f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f},   0.8f, 200.f, 0.30f, 0.80f, 1.20f, PF_FOREST, 0.3f},
  {plantSpecies(PL_BIG_LEAF), 4.0f, {0.00f, 0.03f, 0.36f, 0.00f, 0.00f, 0.02f, 0.00f, 0.00f},  0.4f, 200.f, 0.45f, 0.70f, 1.30f, PF_FOREST, 0.05f},
  {plantSpecies(PL_REEDS),   2.6f, {0.12f, 0.08f, 0.08f, 0.04f, 0.04f, 0.70f, 0.00f, 0.04f}, -0.6f, 1.2f, 0.35f, 0.70f, 1.30f, PF_SHORE, 0.05f},
  {plantSpecies(PL_CYPRESS), 9.0f, {0.00f, 0.00f, 0.02f, 0.00f, 0.00f, 0.12f, 0.00f, 0.00f}, -0.5f, 4.0f, 0.30f, 0.75f, 1.25f, 0, 0.2f},
  {plantSpecies(PL_LILY_PADS), 5.0f, {0.04f, 0.04f, 0.08f, 0.00f, 0.00f, 0.42f, 0.00f, 0.00f}, -2.5f, -0.3f, 1.0f, 0.70f, 1.40f, PF_ON_WATER, 0.0f},
  {plantSpecies(PL_DRY_BUSH), 7.0f, {0.02f, 0.00f, 0.00f, 0.00f, 0.10f, 0.00f, 0.09f, 0.02f},  0.5f, 200.f, 0.45f, 0.70f, 1.30f, 0, 0.1f},
  {plantSpecies(PL_SUCCULENT), 6.0f, {0.0f, 0.0f, 0.0f, 0.0f, 0.04f, 0.0f, 0.15f, 0.0f},     0.5f, 200.f, 0.45f, 0.70f, 1.40f, 0, 0.05f},
  {plantSpecies(PL_TUNDRA_SHRUB), 3.5f, {0.0f, 0.0f, 0.0f, 0.04f, 0.0f, 0.0f, 0.0f, 0.32f},   0.4f, 200.f, 0.50f, 0.70f, 1.40f, 0, 0.05f},
  {plantSpecies(PL_SNOW_PINE), 9.0f, {0.0f, 0.0f, 0.0f, 0.08f, 0.0f, 0.0f, 0.0f, 0.12f},      0.7f, 200.f, 0.35f, 0.70f, 1.25f, PF_FOREST, 0.2f},
  {plantSpecies(PL_MUSHROOMS), 5.0f, {0.0f, 0.07f, 0.04f, 0.09f, 0.0f, 0.02f, 0.0f, 0.0f},    0.5f, 200.f, 0.40f, 0.70f, 1.40f, PF_FOREST, 0.02f},
  {plantSpecies(PL_TALL_GRASS), 2.2f, {0.04f, 0.0f, 0.0f, 0.0f, 0.42f, 0.00f, 0.0f, 0.0f},    0.4f, 200.f, 0.40f, 0.75f, 1.30f, PF_OPEN, 0.05f},
  {plantSpecies(PL_BOULDER_RED), 9.0f, {0.0f, 0.0f, 0.0f, 0.0f, 0.02f, 0.0f, 0.09f, 0.0f},  -1.0f, 400.f, 1.00f, 0.50f, 1.80f, 0, 0.25f},
  {plantSpecies(PL_BOULDER_LICHEN), 14.0f, {0.0f, 0.0f, 0.0f, 0.03f, 0.0f, 0.0f, 0.0f, 0.09f}, -1.0f, 400.f, 1.00f, 0.50f, 1.50f, PF_SLOPE, 0.25f},
};

const PlaceRule* placeRules(int& count) {
  count = (int)(sizeof(RULES) / sizeof(RULES[0]));
  return RULES;
}
