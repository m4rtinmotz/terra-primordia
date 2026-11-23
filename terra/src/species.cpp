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

// Densities per biome, order: PLAINS, FOREST, JUNGLE, TAIGA, SAVANNA, MARSH, DESERT, TUNDRA, SNOW.
// Values are acceptance probabilities per candidate at full strength; kept moderate on purpose
// (pleasant, not saturated). Plains stay open: their trees only gather in small groves.
static const PlaceRule RULES[] = {
  // species                  cell   densities                                                              minAbove maxAbove slope smin smax flags sink
  // signature trees: plains (oak-like broadleaf, ginkgo), forest (araucaria, broadleaf), jungle (giant, palm),
  // taiga (two conifers), savanna (acacia, baobab), marsh (cypress, scale tree), desert (dragon tree, dead tree),
  // tundra (dwarf birch, snow pine), snowy highlands (snow pine; larch and stone pine on the scoured knobs).
  // The snow pine has snow baked into its mesh, so it is never placed by biome alone: PF_SNOWY restricts it to
  // snowy ground of the snowy highlands, where the green conifers (PF_GREEN) give way to it (never in the
  // tundra or lowland forests). Its densities say how dense a snowy wood is per biome.
  {SP_BROADLEAF_A,              9.0f, {0.045f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f},    0.7f, 4000.0f, 0.32f, 0.75f, 1.35f, PF_FOREST|PF_TREE, 0.20f},
  {plantSpecies(PL_GINKGO),    11.0f, {0.060f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f},    0.7f, 4000.0f, 0.32f, 0.75f, 1.25f, PF_FOREST|PF_TREE, 0.20f},
  {SP_ARAUCARIA,               11.0f, {0.000f, 0.220f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f},    0.7f, 4000.0f, 0.32f, 0.75f, 1.25f, PF_FOREST|PF_TREE, 0.20f},
  {SP_BROADLEAF_B,              7.5f, {0.000f, 0.300f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f},    0.7f, 4000.0f, 0.32f, 0.70f, 1.30f, PF_FOREST|PF_TREE, 0.20f},
  {plantSpecies(PL_JUNGLE_GIANT),  16.0f, {0.000f, 0.000f, 0.300f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f},    0.8f, 4000.0f, 0.30f, 0.80f, 1.20f, PF_FOREST|PF_TREE, 0.30f},
  {plantSpecies(PL_PALM),       8.0f, {0.000f, 0.000f, 0.240f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f},    0.5f, 4000.0f, 0.35f, 0.75f, 1.25f, PF_RIVER|PF_TREE, 0.15f},
  {SP_CONIFER_A,                7.5f, {0.000f, 0.000f, 0.000f, 0.500f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f},    0.7f, 4000.0f, 0.34f, 0.70f, 1.30f, PF_FOREST|PF_TREE|PF_GREEN, 0.20f},
  {SP_CONIFER_B,                7.5f, {0.000f, 0.000f, 0.000f, 0.420f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f},    0.7f, 4000.0f, 0.34f, 0.70f, 1.30f, PF_FOREST|PF_TREE|PF_GREEN, 0.20f},
  {plantSpecies(PL_ACACIA),    14.0f, {0.000f, 0.000f, 0.000f, 0.000f, 0.260f, 0.000f, 0.000f, 0.000f, 0.000f},    0.7f, 4000.0f, 0.30f, 0.75f, 1.25f, PF_TREE, 0.20f},
  {plantSpecies(PL_BAOBAB),    30.0f, {0.000f, 0.000f, 0.000f, 0.000f, 0.240f, 0.000f, 0.000f, 0.000f, 0.000f},    0.7f, 4000.0f, 0.25f, 0.80f, 1.20f, PF_TREE, 0.30f},
  {plantSpecies(PL_CYPRESS),    9.0f, {0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.150f, 0.000f, 0.000f, 0.000f},   -0.5f,    6.0f, 0.30f, 0.75f, 1.25f, PF_TREE, 0.20f},
  {plantSpecies(PL_SCALE_TREE),  10.0f, {0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.150f, 0.000f, 0.000f, 0.000f},   -0.3f,    8.0f, 0.30f, 0.75f, 1.25f, PF_TREE, 0.20f},
  {plantSpecies(PL_DRAGON_TREE),  17.0f, {0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.140f, 0.000f, 0.000f},    0.7f, 4000.0f, 0.35f, 0.75f, 1.25f, PF_TREE|PF_SAND_OK, 0.15f},
  {SP_DEADTREE,                25.0f, {0.000f, 0.000f, 0.000f, 0.000f, 0.020f, 0.000f, 0.060f, 0.000f, 0.000f},    0.3f, 4000.0f, 0.35f, 0.80f, 1.20f, PF_SAND_OK, 0.20f},
  {plantSpecies(PL_BIRCH),      7.0f, {0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.170f, 0.000f},    0.6f, 4000.0f, 0.35f, 0.70f, 1.30f, PF_FOREST|PF_TREE|PF_SNOW_OK, 0.15f},
  {plantSpecies(PL_SNOW_PINE),   9.0f, {0.000f, 0.000f, 0.000f, 0.450f, 0.000f, 0.000f, 0.000f, 0.120f, 0.300f},    0.7f, 4000.0f, 0.38f, 0.70f, 1.25f, PF_FOREST|PF_TREE|PF_SNOW_OK|PF_SNOWY, 0.20f},
  {plantSpecies(PL_LARCH),      9.0f, {0.000f, 0.000f, 0.000f, 0.030f, 0.000f, 0.000f, 0.000f, 0.000f, 0.060f},    0.7f, 4000.0f, 0.40f, 0.70f, 1.25f, PF_FOREST|PF_TREE|PF_SNOW_OK|PF_GREEN, 0.20f},
  {plantSpecies(PL_STONE_PINE),  11.0f, {0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.060f},    0.7f, 4000.0f, 0.42f, 0.70f, 1.25f, PF_TREE|PF_SNOW_OK|PF_GREEN, 0.20f},
  // layered jungle (v3.2): emergents tower over a closed mid canopy; neither follows the forest clustering mask, so
  // the jungle stays a continuous roof (its clearings come from rivers, slopes and the existing giant/palm mix)
  {plantSpecies(PL_EMERGENT),   34.0f, {0.000f, 0.000f, 0.550f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f},    1.0f, 4000.0f, 0.28f, 0.85f, 1.15f, PF_TREE, 0.40f},
  {plantSpecies(PL_CANOPY_TREE), 10.0f, {0.000f, 0.000f, 0.820f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f},    0.8f, 4000.0f, 0.34f, 0.80f, 1.20f, PF_TREE, 0.20f},
  {plantSpecies(PL_VINE_TREE),   8.0f, {0.000f, 0.000f, 0.380f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f},    0.6f, 4000.0f, 0.38f, 0.80f, 1.20f, PF_FOREST|PF_TREE, 0.10f},
  {plantSpecies(PL_HELICONIA),   4.2f, {0.000f, 0.000f, 0.400f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f},    0.4f, 4000.0f, 0.45f, 0.75f, 1.30f, PF_FOREST|PF_RIVER, 0.05f},
  // understory and ground cover
  {SP_TREEFERN_A,               6.0f, {0.000f, 0.140f, 0.280f, 0.000f, 0.000f, 0.060f, 0.000f, 0.000f, 0.000f},    0.4f, 4000.0f, 0.40f, 0.75f, 1.30f, PF_FOREST|PF_RIVER|PF_TREE, 0.10f},
  {SP_TREEFERN_B,               6.0f, {0.000f, 0.000f, 0.220f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f},    0.4f, 4000.0f, 0.40f, 0.75f, 1.30f, PF_FOREST|PF_RIVER|PF_TREE, 0.10f},
  {SP_CYCAD,                    7.0f, {0.000f, 0.000f, 0.040f, 0.000f, 0.060f, 0.000f, 0.000f, 0.000f, 0.000f},    0.4f, 4000.0f, 0.40f, 0.70f, 1.30f, PF_TREE, 0.10f},
  {SP_BUSH_A,                   4.5f, {0.000f, 0.150f, 0.360f, 0.100f, 0.000f, 0.050f, 0.000f, 0.000f, 0.000f},    0.5f, 4000.0f, 0.45f, 0.70f, 1.50f, PF_FOREST, 0.15f},
  {SP_BUSH_B,                   4.5f, {0.060f, 0.000f, 0.000f, 0.000f, 0.030f, 0.000f, 0.000f, 0.000f, 0.000f},    0.5f, 4000.0f, 0.45f, 0.70f, 1.50f, 0, 0.15f},
  {SP_FERN,                     2.8f, {0.000f, 0.300f, 0.650f, 0.220f, 0.000f, 0.100f, 0.000f, 0.000f, 0.000f},    0.3f, 4000.0f, 0.50f, 0.70f, 1.50f, PF_FOREST|PF_RIVER, 0.05f},
  {SP_HORSETAIL,                3.2f, {0.250f, 0.250f, 0.250f, 0.200f, 0.120f, 0.550f, 0.000f, 0.120f, 0.000f},   -0.5f,    3.0f, 0.40f, 0.70f, 1.25f, PF_SHORE, 0.05f},
  {SP_LOG,                     20.0f, {0.000f, 0.280f, 0.220f, 0.320f, 0.000f, 0.100f, 0.000f, 0.000f, 0.000f},    0.8f, 4000.0f, 0.25f, 0.80f, 1.20f, PF_FOREST, 0.10f},
  // flower meadows of the plains: white, yellow and purple patches
  {SP_FLOWER_A,                 2.5f, {0.160f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.040f, 0.000f},    0.8f, 4000.0f, 0.35f, 0.80f, 1.40f, PF_MEADOW|PF_OPEN, 0.03f},
  {SP_FLOWER_B,                 2.5f, {0.120f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f},    0.8f, 4000.0f, 0.35f, 0.80f, 1.40f, PF_MEADOW|PF_OPEN, 0.03f},
  {SP_FLOWER_C,                 2.8f, {0.100f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f},    0.8f, 4000.0f, 0.35f, 0.80f, 1.40f, PF_MEADOW|PF_OPEN, 0.03f},
  {plantSpecies(PL_BIG_LEAF),   4.0f, {0.000f, 0.000f, 0.480f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f},    0.4f, 4000.0f, 0.45f, 0.70f, 1.30f, PF_FOREST, 0.05f},
  {plantSpecies(PL_REEDS),      2.6f, {0.120f, 0.080f, 0.080f, 0.040f, 0.040f, 0.700f, 0.000f, 0.040f, 0.000f},   -0.6f,    1.2f, 0.35f, 0.70f, 1.30f, PF_SHORE, 0.05f},
  {plantSpecies(PL_LILY_PADS),   5.0f, {0.040f, 0.040f, 0.080f, 0.000f, 0.000f, 0.420f, 0.000f, 0.000f, 0.000f},   -2.5f,   -0.3f, 1.00f, 0.70f, 1.40f, PF_ON_WATER, 0.00f},
  {plantSpecies(PL_DRY_BUSH),   7.0f, {0.000f, 0.000f, 0.000f, 0.000f, 0.100f, 0.000f, 0.080f, 0.000f, 0.000f},    0.5f, 4000.0f, 0.45f, 0.70f, 1.30f, PF_SAND_OK, 0.10f},
  {plantSpecies(PL_SUCCULENT),   6.0f, {0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.160f, 0.000f, 0.000f},    0.5f, 4000.0f, 0.45f, 0.70f, 1.40f, PF_SAND_OK, 0.05f},
  {plantSpecies(PL_TUNDRA_SHRUB),   3.5f, {0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.320f, 0.000f},    0.4f, 4000.0f, 0.50f, 0.70f, 1.40f, PF_SNOW_OK, 0.05f},
  {plantSpecies(PL_MUSHROOMS),   5.0f, {0.000f, 0.070f, 0.040f, 0.090f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f},    0.5f, 4000.0f, 0.40f, 0.70f, 1.40f, PF_FOREST, 0.02f},
  {plantSpecies(PL_TALL_GRASS),   2.2f, {0.000f, 0.000f, 0.000f, 0.000f, 0.420f, 0.000f, 0.000f, 0.000f, 0.000f},    0.4f, 4000.0f, 0.40f, 0.75f, 1.30f, PF_OPEN, 0.05f},
  {plantSpecies(PL_ALPINE_FLOWERS),   3.0f, {0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.050f, 0.100f},    0.5f, 4000.0f, 0.50f, 0.70f, 1.40f, PF_ALPINE, 0.03f},
  {plantSpecies(PL_BEACH_GRASS),   3.0f, {0.350f, 0.350f, 0.300f, 0.300f, 0.300f, 0.250f, 0.200f, 0.150f, 0.250f},    0.2f,    3.5f, 0.40f, 0.75f, 1.30f, PF_BEACH, 0.05f},
  {plantSpecies(PL_DRIFTWOOD),  22.0f, {0.120f, 0.140f, 0.120f, 0.140f, 0.100f, 0.100f, 0.080f, 0.120f, 0.120f},    0.1f,    2.5f, 0.30f, 0.80f, 1.30f, PF_BEACH, 0.10f},
  {plantSpecies(PL_PALM),      12.0f, {0.000f, 0.000f, 0.500f, 0.000f, 0.300f, 0.100f, 0.280f, 0.000f, 0.000f},    0.4f,    4.0f, 0.35f, 0.75f, 1.30f, PF_BEACH, 0.15f},
  // rocks and landmark props
  {SP_ROCK_A,                  16.0f, {0.040f, 0.040f, 0.030f, 0.060f, 0.030f, 0.010f, 0.020f, 0.050f, 0.020f},   -2.0f, 4000.0f, 1.00f, 0.50f, 1.60f, PF_SLOPE|PF_SNOW_OK|PF_SAND_OK, 0.25f},
  {SP_ROCK_B,                   7.0f, {0.030f, 0.030f, 0.020f, 0.050f, 0.030f, 0.020f, 0.020f, 0.050f, 0.020f},   -1.5f, 4000.0f, 1.00f, 0.40f, 1.40f, PF_SLOPE|PF_RIVER|PF_SNOW_OK, 0.15f},
  {plantSpecies(PL_BOULDER_RED),   9.0f, {0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.090f, 0.000f, 0.000f},   -1.0f, 4000.0f, 1.00f, 0.50f, 1.80f, PF_SAND_OK, 0.25f},
  {plantSpecies(PL_BOULDER_LICHEN),  14.0f, {0.000f, 0.000f, 0.000f, 0.030f, 0.000f, 0.000f, 0.000f, 0.050f, 0.000f},   -1.0f, 4000.0f, 1.00f, 0.50f, 1.50f, PF_SLOPE|PF_SNOW_OK, 0.25f},
  {plantSpecies(PL_TERMITE_MOUND),  26.0f, {0.000f, 0.000f, 0.000f, 0.000f, 0.180f, 0.000f, 0.000f, 0.000f, 0.000f},    0.8f, 4000.0f, 0.25f, 0.70f, 1.30f, PF_OPEN, 0.20f},
  {plantSpecies(PL_KOPJE),     70.0f, {0.000f, 0.000f, 0.000f, 0.000f, 0.160f, 0.000f, 0.000f, 0.000f, 0.000f},    0.8f, 4000.0f, 0.35f, 0.80f, 1.30f, 0, 0.40f},
  {plantSpecies(PL_HOODOO),    40.0f, {0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.100f, 0.000f, 0.000f},    0.8f, 4000.0f, 0.45f, 0.70f, 1.40f, 0, 0.30f},
  {plantSpecies(PL_ERRATIC),   50.0f, {0.040f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.140f, 0.000f},    0.6f, 4000.0f, 0.35f, 0.70f, 1.40f, PF_SNOW_OK, 0.50f},
  {plantSpecies(PL_SEA_STACK),  60.0f, {0.250f, 0.250f, 0.250f, 0.250f, 0.250f, 0.000f, 0.250f, 0.250f, 0.250f},  -14.0f,   -1.0f, 1.00f, 0.60f, 1.30f, PF_SEA_COAST, 0.00f},
  // under water
  {plantSpecies(PL_SEAWEED),    5.0f, {0.250f, 0.250f, 0.000f, 0.300f, 0.050f, 0.100f, 0.000f, 0.300f, 0.200f},  -22.0f,   -1.6f, 0.60f, 0.70f, 1.40f, PF_SAND_OK, 0.05f},
  {plantSpecies(PL_CORAL),      6.0f, {0.040f, 0.000f, 0.300f, 0.000f, 0.250f, 0.000f, 0.250f, 0.000f, 0.000f},  -14.0f,   -1.3f, 0.50f, 0.70f, 1.40f, PF_SAND_OK|PF_REEF, 0.10f},
  {SP_ROCK_A,                  10.0f, {0.150f, 0.150f, 0.150f, 0.150f, 0.150f, 0.050f, 0.150f, 0.150f, 0.150f},  -70.0f,   -3.0f, 1.00f, 0.60f, 1.80f, PF_SAND_OK|PF_REEF, 0.30f},
  // deeper sea floor: kelp stands on cool shelves, gorgonian gardens on warm reefs, sponges everywhere
  {plantSpecies(PL_KELP),       7.0f, {0.200f, 0.220f, 0.000f, 0.260f, 0.000f, 0.050f, 0.000f, 0.220f, 0.200f},  -26.0f,   -5.0f, 0.45f, 0.70f, 1.30f, PF_SAND_OK|PF_REEF, 0.10f},
  {plantSpecies(PL_SEA_FANS),  11.0f, {0.030f, 0.000f, 0.250f, 0.000f, 0.200f, 0.000f, 0.200f, 0.000f, 0.000f},  -40.0f,   -3.0f, 0.70f, 0.70f, 1.40f, PF_SAND_OK|PF_REEF, 0.05f},
  // highland props: talus on the rocky slopes, cairns on open alpine ground
  {plantSpecies(PL_SCREE),      7.0f, {0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.030f, 0.150f},    0.5f, 4000.0f, 0.80f, 0.70f, 1.50f, PF_SLOPE|PF_SNOW_OK|PF_ROCKY|PF_SAND_OK, 0.10f},
  {plantSpecies(PL_CAIRN),    140.0f, {0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.010f, 0.060f},    0.5f, 4000.0f, 0.22f, 0.85f, 1.20f, PF_ALPINE|PF_SNOW_OK|PF_SLOPE, 0.10f},
  // v4 dressing: the snowy highlands (ice spires, snow-capped rocks, drifts, frosted shrubs, ice ridges on the lakes)
  // and the other biomes (mossy stumps, bleached bones, cotton grass, dead snags in the swamps)
  {plantSpecies(PL_ICE_SPIRES),  70.0f, {0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.120f},    0.5f, 4000.0f, 0.35f, 0.70f, 1.30f, PF_SNOW_OK, 0.30f},
  {plantSpecies(PL_SNOW_ROCK),   12.0f, {0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.180f},    0.3f, 4000.0f, 0.60f, 0.60f, 1.50f, PF_SNOW_OK|PF_SLOPE, 0.25f},
  {plantSpecies(PL_SNOWDRIFT),   24.0f, {0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.220f},    0.5f, 4000.0f, 0.22f, 0.70f, 1.30f, PF_SNOW_OK|PF_OPEN, 0.30f},
  {plantSpecies(PL_FROST_SHRUB),  3.5f, {0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.030f, 0.120f},    0.4f, 4000.0f, 0.45f, 0.70f, 1.40f, PF_SNOW_OK, 0.05f},
  {plantSpecies(PL_ICE_BLOCKS),  26.0f, {0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.300f},    0.0f, 4000.0f, 1.00f, 0.70f, 1.30f, PF_ON_ICE|PF_SNOW_OK, 0.10f},
  {plantSpecies(PL_MOSSY_STUMP), 14.0f, {0.000f, 0.120f, 0.000f, 0.150f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f},    0.5f, 4000.0f, 0.40f, 0.70f, 1.40f, PF_FOREST, 0.10f},
  {plantSpecies(PL_BONES),       90.0f, {0.000f, 0.000f, 0.000f, 0.000f, 0.050f, 0.000f, 0.100f, 0.030f, 0.000f},    0.8f, 4000.0f, 0.30f, 0.80f, 1.30f, PF_SAND_OK|PF_OPEN, 0.10f},
  {plantSpecies(PL_COTTON_GRASS), 3.0f, {0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.150f, 0.000f, 0.250f, 0.000f},    0.2f, 4000.0f, 0.40f, 0.70f, 1.40f, PF_SNOW_OK, 0.03f},
  {plantSpecies(PL_SNAG),        18.0f, {0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.100f, 0.000f, 0.000f, 0.000f},   -1.5f,    1.0f, 0.40f, 0.75f, 1.25f, PF_SHORE, 0.30f},
  {plantSpecies(PL_SPONGES),   14.0f, {0.080f, 0.080f, 0.120f, 0.080f, 0.100f, 0.040f, 0.100f, 0.060f, 0.060f},  -90.0f,   -6.0f, 0.80f, 0.70f, 1.40f, PF_SAND_OK|PF_REEF, 0.08f},
};

const PlaceRule* placeRules(int& count) {
  count = (int)(sizeof(RULES) / sizeof(RULES[0]));
  return RULES;
}
