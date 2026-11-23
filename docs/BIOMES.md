# Biomes

Each biome has its own relief, ground colour, two signature trees, a small understory, landmark props, sites and
animals. Shared everywhere: rocks; reeds, horsetails and lily pads on lakes and rivers; beach grass, driftwood and
beached skeletons on sea beaches. Sources: `species.cpp` RULES, `structures.cpp` PREF, `fauna.cpp` landTable.

| Biome | Relief and ground | Trees | Understory and props | Sites | Animals |
|---|---|---|---|---|---|
| **Plains** | gently rolling, fresh green grass | oak-like broadleaf, ginkgo (small groves only) | flower meadows (white, yellow, purple), small bushes, glacial erratics | dolmen, stone circle, stone corral, ruins, abandoned house, ruined manor, old hut (log cabin), watering hole, camp, nesting ground, tar pit, barrow, fishing camp | proto-ceratopsians, ceratopsians, runners, giant deer, hoppers, compys, fox, butterflies |
| **Forest** | rounded hills and valleys, dark loam | araucaria, round broadleaf | tree ferns, ferns, dark bushes, logs, mossy stumps, mushrooms | giant tree, ruins, old hut (log cabin), abandoned house, ruined manor, dolmen, fallen watchtower, camp, cave, watering hole, nesting ground, barrow | hadrosaurs, stegosaurs, sauropods, giant deer, hoppers, compys, fox, butterflies |
| **Jungle** | tower-karst haystack hills, deep green | layered: emergents, canopy trees, vine trees, jungle giants, palms (rivers) | heliconias, elephant-ear plants, tree ferns, ferns, cycads, bushes, logs | overgrown temple, jungle shrine, giant tree, cave, stilt huts, old hut (round, thatched), sunken ruins | hadrosaurs, compys, lizards, frogs, hoppers, butterflies |
| **Taiga** | rugged low ridges, needle litter | two spruces/firs, a few larches | ferns, bushes, logs, mossy stumps, mushrooms, lichen boulders | old hut (log cabin), camp, fallen watchtower, cairns, bone huts, abandoned house, ruined manor, cave, watering hole, hot springs, barrow | stegosaurs, mammoths, giant deer, woolly rhinos, hoppers, fox |
| **Savanna** | open plains with low buttes, golden grass | acacia, baobab (+ a few dead trees) | tall golden grass, dry bushes, cycads, termite mounds, kopjes, bones | giant carcass, painted rock shelter, stone corral, stone arch, oasis, old hut (round, thatched), abandoned house (mud brick), ruined manor, nesting ground, tar pit, petrified forest | ceratopsians, runners, sauropods, lizards, proto-ceratopsians, butterflies |
| **Marshland** | flat wetland at water level, pools | swamp cypress, scale tree | reeds, horsetails, lily pads, cotton grass, dead snags, tree ferns, logs | sunken ruins, stilt huts, giant tree, watering hole, nesting ground, tar pit | crocodiles, hadrosaurs, frogs, dragonflies, butterflies |
| **Desert** | dune seas and red mesas, sand | dragon tree, dead tree | succulents, dry bushes, red boulders, hoodoos, bones | oasis, stone arch, painted rock shelter, giant carcass, ruins, abandoned house (mud brick), old hut (round, thatched), cave, petrified forest | lizards, sailbacks, runners |
| **Tundra** | cold flat plains, kettle lakes | dwarf birch | dwarf shrubs, cotton grass, frosted shrubs, alpine flowers, lichen boulders, erratics, cairns, bones | bone huts, stone circle, camp, old hut (log cabin), abandoned house, cairns, igloo camp, hot springs, giant carcass, tar pit, barrow | mammoths, woolly rhinos, hoppers, ibex, giant deer, fox |
| **Mountains** | craggy snowy peaks, frozen lakes (above the snow line) | snow-laden pine, stone pine, larch | ice spires, snow-capped rocks, snowdrifts, frosted shrubs, ice ridges on the lakes, scree, cairns, alpine flowers | igloo camp, frozen mammoth, cairns, cave, stone arch, hot springs | ibex, woolly rhinos, mammoths, fox, hoppers |

Tarns (gentle hollows of the uplands): irregular shores, boulders, sedges; reeds, cattails, lily pads,
horsetails and ferns where temperate, cotton grass where cold. Watering holes: reeds, lily pads, a log, horsetails.

Coasts: beach grass, driftwood, palms (warm biomes), breaking waves, sea stacks off rocky coasts, crabs, turtles,
gulls, fishing camps. Sea: seaweed, kelp (cool), corals and sea fans (warm), sponges, reef and big fish, turtles,
plesiosaurs, jellyfish, ammonites, leaping ichthyosaur pods.

Air (`biomeAmbience`, `main.cpp`): plains crisp blue; forest green-gold; jungle humid green haze under the canopy;
taiga blue-grey, misty mornings; savanna golden; marsh grey-green mist over the water; desert beige dust and harsh
sun; tundra pale lavender, flat light. Mountains: a storm always blowing (`storm.*`), thickening over ~80 m from the
edge; ~150-250 m of sight on an average day, ~60-110 m at worst; a white wall seen from outside, a layer ~150 m
thick seen from the air.

Weather (`weather.*`, everywhere): clouds, overcast, rain (snow where cold), wind. Deserts stay dry, jungles and
marshes rain most.

Particles: fireflies (forest, jungle, marsh at night), pollen and seeds (plains, savanna), dust (savanna, desert),
midges (marsh, jungle), falling leaves (forests), snow (cold places), driven snow (mountain storm), rain.
Sound: pines (taiga), dry wind (desert, savanna), insects (jungle, savanna), marsh frogs, birdsong, surf and gulls,
gale and snow hiss in the storm, rain.
