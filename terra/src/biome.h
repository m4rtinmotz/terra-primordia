#pragma once
// Biomes. Weights (float w[BI_COUNT], summing to 1) describe smooth transitions.
// Oceans, beaches and snow are not biomes: they come from the relief (continentalness, altitude)
// and apply on top of whatever climate biome a place has.
enum Biome {
  BI_PLAINS,    // open rolling grassland: flower meadows, lone ginkgos and oaks
  BI_FOREST,    // temperate hill forest: araucarias and broadleaf trees, ferns, logs
  BI_JUNGLE,    // hot & humid: dense haystack hills, giant emergent trees and palms
  BI_CONIFER,   // cool taiga on rugged foothills: dense spruces and firs, mossy floor
  BI_SAVANNA,   // hot & dry tablelands with cliffs and dry canyons: acacias, baobabs, termite mounds
  BI_MARSH,     // flat wetlands at water level: pools, reeds, swamp cypresses and scale trees
  BI_DESERT,    // dune seas and red mesas with hoodoos: dragon trees, succulents
  BI_TUNDRA,    // cold flat plains with kettle lakes and erratic boulders: dwarf birches, snow pines
  BI_MOUNTAIN,  // cores of the long mountain ranges: larches, stone pines, alpine meadows, snowy upper zones
  BI_COUNT
};
static const char* const BIOME_NAMES[BI_COUNT] = {
  "Plains", "Forest", "Jungle", "Taiga", "Savanna", "Marshland", "Desert", "Tundra", "Mountains"};
