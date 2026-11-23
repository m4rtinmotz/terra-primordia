#pragma once
// Biomes. Weights (float w[BI_COUNT], summing to 1) describe smooth transitions.
// Oceans and beaches are not biomes: they come from the relief (continentalness) and apply on top of
// whatever climate biome a place has. The snowy highlands are the one biome given by the altitude.
enum Biome {
  BI_PLAINS,    // open rolling grassland: flower meadows, lone ginkgos and oaks
  BI_FOREST,    // temperate hill forest: araucarias and broadleaf trees, ferns, logs
  BI_JUNGLE,    // hot & humid: dense haystack hills, giant emergent trees and palms
  BI_CONIFER,   // cool taiga on rugged foothills: dense spruces and firs, mossy floor
  BI_SAVANNA,   // hot & dry tablelands with cliffs and dry canyons: acacias, baobabs, termite mounds
  BI_MARSH,     // flat wetlands at water level: pools, reeds, swamp cypresses and scale trees
  BI_DESERT,    // dune seas and red mesas with hoodoos: dragon trees, succulents
  BI_TUNDRA,    // cold flat plains with kettle lakes and erratic boulders: dwarf birches, snow pines
  BI_SNOW,      // snowy highlands above the snow line: craggy peaks, frozen lakes, snowy pines, igloos
  BI_COUNT
};
static const char* const BIOME_NAMES[BI_COUNT] = {
  "Plains", "Forest", "Jungle", "Taiga", "Savanna", "Marshland", "Desert", "Tundra", "Snowy highlands"};
