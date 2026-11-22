#pragma once
// Biomes. Weights (float w[BI_COUNT], summing to 1) describe smooth transitions.
enum Biome {
  BI_PLAINS,    // prairies / meadows, flowers, few trees
  BI_FOREST,    // temperate prehistoric forest: araucarias, broadleaf, tree ferns
  BI_JUNGLE,    // hot & humid: dense, giant trees, palms, big leaves
  BI_CONIFER,   // cool taiga: dense conifers, mossy floor
  BI_SAVANNA,   // hot & dry: golden tall grass, acacia-like trees
  BI_MARSH,     // wetlands: shallow pools, reeds, cypresses, horsetails
  BI_DESERT,    // hot & very dry: red rock, mesas, sparse succulents
  BI_TUNDRA,    // cold: low shrubs, lichen, snow patches, sparse pines
  BI_COUNT
};
static const char* const BIOME_NAMES_FR[BI_COUNT] = {
  "Plaines", "For\xC3\xAAt", "Jungle", "For\xC3\xAAt de conif\xC3\xA8res", "Savane", "Marais", "D\xC3\xA9sert rocheux", "Toundra"};
