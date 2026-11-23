# Biomes: what each one has

Reference for keeping the biomes distinct and coherent. Each biome has its own relief, ground colour,
**two signature trees**, a small understory, one or two landmark props, a few characteristic sites and its
animals. Shared everywhere: rocks, and on the shores reeds, horsetails and lily pads (lakes, rivers) or beach
grass, driftwood and beached skeletons (sea beaches). Update this file whenever a biome gains or loses
something (sources: `species.cpp` RULES, `structures.cpp` PREF, `fauna.cpp` landTable).

| Biome | Relief and ground | Trees | Understory and props | Sites | Animals |
|---|---|---|---|---|---|
| **Plains** | gently rolling, fresh green grass | oak-like broadleaf, ginkgo (small groves only) | flower meadows (white, yellow, purple), small bushes, glacial erratics | dolmen, stone circle, stone corral, ruins, watering hole, camp, nesting ground, tar pit, barrow, fishing camp | proto-ceratopsians, ceratopsians, runners, giant deer, hoppers, compys, fox, butterflies |
| **Forest** | rounded hills and valleys, dark loam | araucaria, round broadleaf | tree ferns, ferns, dark bushes, logs, mossy stumps, mushrooms | giant tree, ruins, dolmen, fallen watchtower, camp, cave, watering hole, nesting ground, barrow | hadrosaurs, stegosaurs, sauropods, giant deer, hoppers, compys, fox, butterflies |
| **Jungle** | tower-karst haystack hills, deep green | layered: emergents, canopy trees, vine trees, jungle giants, palms (rivers) | heliconias, elephant-ear plants, tree ferns, ferns, cycads, bushes, logs | overgrown temple, jungle shrine, giant tree, cave, stilt huts, sunken ruins | hadrosaurs, compys, lizards, frogs, hoppers, butterflies |
| **Taiga** | rugged low ridges, needle litter | two spruces/firs, a few larches | ferns, bushes, logs, mossy stumps, mushrooms, lichen boulders | camp, fallen watchtower, cairns, bone huts, cave, watering hole, hot springs, barrow | stegosaurs, mammoths, giant deer, woolly rhinos, hoppers, fox |
| **Savanna** | open plains with low buttes, golden grass | acacia, baobab (+ a few dead trees) | tall golden grass, dry bushes, cycads, termite mounds, kopjes, bones | giant carcass, painted rock shelter, stone corral, stone arch, oasis, nesting ground, tar pit, petrified forest | ceratopsians, runners, sauropods, lizards, proto-ceratopsians, butterflies |
| **Marshland** | flat wetland at water level, pools | swamp cypress, scale tree | reeds, horsetails, lily pads, cotton grass, dead snags, tree ferns, logs | sunken ruins, stilt huts, giant tree, watering hole, nesting ground, tar pit | crocodiles, hadrosaurs, frogs, dragonflies, butterflies |
| **Desert** | dune seas and red mesas, sand | dragon tree, dead tree | succulents, dry bushes, red boulders, hoodoos, bones | oasis, stone arch, painted rock shelter, giant carcass, ruins, cave, petrified forest | lizards, sailbacks, runners |
| **Tundra** | cold flat plains, kettle lakes | dwarf birch | dwarf shrubs, cotton grass, frosted shrubs, alpine flowers, lichen boulders, erratics, cairns, bones | bone huts, stone circle, camp, cairns, igloo camp, hot springs, giant carcass, tar pit, barrow | mammoths, woolly rhinos, hoppers, ibex, giant deer, fox |
| **Snowy highlands** | craggy snowy peaks, frozen lakes (above the snow line) | snow-laden pine, stone pine, larch | ice spires, snow-capped rocks, snowdrifts, frosted shrubs, ice ridges on the lakes, scree, cairns, alpine flowers | igloo camp, frozen mammoth, cairns, cave, stone arch, hot springs | ibex, woolly rhinos, mammoths, fox, hoppers |

Coasts (any biome): sea beaches with beach grass, driftwood and palms (warm biomes), breaking waves, sea
stacks only off rocky coasts, crabs, sea turtles, gulls; fishing camps and beached skeletons on the shore.
Under the sea: seaweed, kelp (cool), corals and sea fans (warm), sponges, reef fish, big fish, turtles,
plesiosaurs, jellyfish swarms, ammonites; ichthyosaur pods cruising at the surface and leaping out of the water.

Air and light (`biomeAmbience` in `main.cpp`): plains crisp and clear; forest a mellow green-gold light; jungle
a humid green haze under the canopy; taiga blue-grey, misty mornings; savanna golden light, warm hazy horizon;
marsh low mist over the water and a grey-green haze; desert harsh warm sun in a dusty ochre haze; tundra pale,
cold, flat light; snowy highlands a blizzard that never stops (~15-35 m of sight, white-out sky, driven snow,
a gale with no lulls; it is a low layer: flying above ~160 m leaves it below).

Particles: fireflies (forest, jungle, marsh at night), pollen (plains, meadows), seeds (plains, savanna),
dust (savanna, desert), midges (marsh, jungle), falling leaves (forests), falling snow (cold tundra, snowy
ground), wind-driven snow streaks (blizzard). Sound beds: pines (taiga), dry wind (desert, savanna), insects (jungle buzz, savanna cicadas), marsh
frogs, birdsong by biome, surf and gulls on sea beaches, gale and snow hiss in the blizzard.
