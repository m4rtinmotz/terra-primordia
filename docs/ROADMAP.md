# Roadmap

## Done

### v2 (baseline)
- Infinite chunked world (128 m chunks, worker threads, floating origin), 8 climate biomes.
- Walk, run, jump, swim, dive, free flight; day/night cycle; cascaded shadows, MSAA, post-processing.
- Procedural vegetation, rocks, structures (ruins, stone circle, carcass, camp, giant tree, cave, pond).
- Procedural animals (13 kinds), synthesized audio, settings menu with presets.

### v3: relief and biomes
- English everywhere (code, UI, docs); CLAUDE.md, vision and roadmap docs; git + GitHub releases.
- Continents and oceans (down to ~55 m), continental shelves, sandy beaches and rocky sea cliffs; swimmable seas.
- New **Mountain** biome in cold regions: ridged massifs up to ~430 m, snow line driven by temperature,
  tree line, alpine meadows, scree.
- Distinct relief per biome: rolling open plains, forest hills, jungle haystack (cone karst) hills, rugged taiga
  foothills, savanna tablelands with cliffs and dry canyons, desert dune seas and red buttes, marsh flats with
  pools, tundra with kettle lakes.
- Surface materials (rock strata, snow with sparkle, sand) in the terrain shader; richer per-biome ground colours.
- Two signature trees per biome (14 species, 7 new: ginkgo, baobab, scale tree, dragon tree, dwarf birch, larch,
  stone pine) and per-biome ground cover; open plains.
- Landmark props: sea stacks, termite mounds, kopjes, hoodoos, glacial erratics, driftwood, beach grass,
  seaweed and coral on the sea floor.

- Fauna moved to a **runtime population manager** (not seeded): per-biome herds, shore animals (crabs, turtles),
  sea animals (fish schools, plesiosaurs, turtles), runtime bird flocks and pterosaurs (more over coasts and
  mountains). New animals: fish, plesiosaur, sea turtle, crab, ceratopsian, sailback, ibex, hadrosaur.
- Distant terrain ("Horizon" setting): coarse terrain and sea out to several kilometres; summits rise above the haze.
- Developer tools: `--map` world overview, `--worldhash` determinism check, `--model` asset preview, `--sitetype`.
- Vegetation density setting is purely visual (colliders never depend on settings).

### v3.1: ranges, relief, calm
- Long mountain **ranges** (several km wide, tens of km long): broad massifs, ridges, glacial valleys and passes,
  foothills; snow on the upper zones only (snow line ~215-335 m by temperature), snowy trees and falling snow there.
- Large- and medium-scale relief in every biome (rolling hills, valleys, ridges, escarpments, plateaus, basins),
  each biome keeps its own landform; rivers sit in open valleys.
- Snowy trees only on snowy ground or in the coldest tundra (cause: snow pines were placed by biome weight only).
- No more horizontal banding on steep rock (height-periodic strata removed from shader and ground colour).
- Calmer soundscape: wind much quieter, softer, breathing with long lulls, scaled by exposure (mountains, altitude).
- Marsh water: smooth, organic duckweed/scum film instead of square "QR code" noise.
- Windows x64 + Linux x64 builds, versioned source-free archives; CLAUDE.md documents the whole dev environment.

### v3.2: deep sea
- Real ocean depth: shelf 10-40 m, continental slope with canyons, abyssal plain ~180-230 m, seamounts, rocky
  reefs and sand ripples on the shelf; depth-tinted underwater haze.
- Kelp stands, sea fans/whip corals, sponges and anemones; a second reef fish species and a lone big fish.

### v3.3: mountains and a vast world
- Mountain ranges 20-30 km wide: long climb through foothills and forested valleys, 9 km massifs, ridges, horns,
  passes, high plateaus, U-shaped glacial trunk valleys, glaciers, alpine tarns, scree and cairns; summits ~1.8-2.9 km,
  snow line 1.45-1.9 km; falling snow at altitude; birds of prey circling on thermals; alpine birds and raptor cries.
- World scale x3-4: ~25 km continents, ~10 km biome regions, regional uplands and plateaus (land no longer at one
  average height), bigger landforms in every biome (tower-karst jungle hills, draa dunes, tall mesas, tablelands).
- Far terrain in three nested levels out to 48 km with its own depth range; exponential height haze (summits stand
  clear, seen from 30+ km).
- Ground, sand and shore materials rebuilt (warped multi-scale noise, soft thresholds, distance fade, sand ripples,
  rolling shore foam): no more "QR code" look.
- Soundscape unified and measured (tools/audiolevels.cpp): no rushing air in flight or under water, calmer nights.
- Merged the v3.2 WIP work: Amazon-like layered jungle, 20 site types in varied styles (rarer, spaced), falling
  leaves and biome particles, denser fauna, more birds.
- Fixes: sea chunks vanishing from altitude (water AABB below the surface), snowy tree flicker (z-fighting snow
  shell, LOD mismatch), snowy trees only in the mountain snow zone, clean cursor/focus on Alt-Tab.

### v4.0: a world of classic proportions, snowy highlands, more life
Playtest of v3.3: biomes far too big, not enough life, wanted a real snow biome; visual bugs.
- World generation rebuilt: continents ~4-8 km, biomes ~1-2 km (two-scale climate: broad zones broken into
  biomes, neighbours stay related), each biome ~10-15 % of the land; macro elevation independent of the biomes
  (coastal rise, regional uplands, rare highlands up to ~350 m). Mountain ranges removed.
- New **snowy highlands** biome (BI_SNOW replaces BI_MOUNTAIN) above a snow line on the highlands (~6 % of the
  land): craggy peaks, wind-scoured knobs, frozen lakes (flat terrain with a new ice material: cracks, clear and
  frosted patches, glossy reflections), ice spires, snow-capped rocks, wind drifts, frosted shrubs, pressure-ridge
  ice blocks on the lakes, snowy pines; sites: igloo camps and a mammoth caught in the ice; falling snow.
- Every biome re-dressed: no terraces, escarpments or fine corrugations any more; mossy stumps (forest, taiga),
  bleached skeletons (desert, savanna, tundra), cotton grass (tundra, marsh), dead snags in the swamps; fewer
  lowland-only rivers; marshes only in the lowlands (no cliffs where they met uplands).
- More life: woolly rhinoceroses, giant deer, foxes, butterflies; ~50 % more herds around the player and twice as
  much small life close by; a mild start (plains or forest).
- Fixes: holes in the terrain from the air when fast flight outran the streaming (far tiles now fill missing
  chunks; far near plane fixed), sawtooth shadows on steep slopes (shadow casters use the main-pass LODs), split
  screen when entering the water (the eye never sits within 16 cm of the waterline).
- Dev tools: `--frozen`, new shots.sh views, `tools/worldstats.cpp` (biome shares).

### v4.1: more to find, a living coast
Playtest of v4.0: a perched frozen lake, leaves lit at full brightness, a forest with too many tree kinds,
biomes hard to tell apart, still not enough life (birds, animals), far too few sites, empty beaches.
- Biome cleanup: each biome keeps its two signature trees, a small understory and its own props and sites
  (inventory in `docs/BIOMES.md`); plains get flower meadows in three colours; sea stacks only off rocky coasts.
- Sites five times denser (one per ~0.3 km2 of land, ~440 m apart instead of ~900 m) and six new ones:
  dinosaur nesting ground, tar pit, hot springs (travertine terraces), beached skeleton of a marine reptile,
  petrified forest, barrow (burial mound with a passage entrance).
- More life: about twice as many bird flocks (some passing close and low), seabirds (new gull) wheeling over
  the coasts, ~50 % more herds and small animals around the player.
- Living sea coasts: sets of breaking waves rolling in on sea beaches, swash on the wet sand, surf sound and gull
  cries.
- Fixes: frozen lakes always lie in a hollow (the ice level is taken below the lowest shore; lakes only on fairly
  level ground); leaf undersides are shaded (fern fronds and palm leaves seen from below were fully lit).
- Code: dead code removed (unused functions, site-state hook, debug counters), chunk generation 17 % faster
  (large-scale fields computed once per vertex), `tools/audiolevels.cpp` fixed for the v4 biomes.

### v4.2: the air of each biome, life at sea
Playtest of v4.1: falling leaves glowing in the shade, biomes liked but wanting their own atmosphere (the
jungle haze praised; an oppressive snow biome asked for: a storm that never stops, ~20 m of sight), pixelated
frozen-lake shorelines, still not enough fauna, above all at sea.
- Per-biome air (`biomeAmbience`): **blizzard over the snowy highlands** (sight ~15-35 m breathing with the
  gusts, white-out sky, flat shadowless light, wind-driven snow streaks skimming the ground, a gale without lulls
  and the hiss of driven snow; a low layer: flying above ~160 m leaves it below); marsh mists (also seen from the
  air), blue-grey taiga with misty mornings, dusty ochre desert haze and harsh sun, golden savanna light, crisp
  plains air, pale tundra light, mellow forest light; the jungle haze kept.
- Sea life: ichthyosaur pods cruising at the surface and leaping out of the water (with spray), drifting jellyfish
  swarms, ammonites; twice as many fish schools and large sea animals around the player.
- More life on land: ~30 % more herds, more small animals, more bird flocks and seabird groups.
- Fixes: falling leaves are shaded (shadow map, foliage ambient) instead of glowing; frozen-lake shorelines are
  smooth curves (a wide ice ramp per vertex, the edge drawn in the shader) instead of following the triangles.
- Dev: `--peek` waits until an animal of that type appears and meets swimmers at their depth; blizzard contexts
  in `tools/audiolevels.cpp`.

## Where we are / next steps
- v4.2.0 (2026-11-23): playtest fixes of v4.1 (see above). `main` is clean, no WIP branch.
- To watch in the next playtest: the blizzard (too dense? too loud? how it feels to walk through for long),
  the other biome moods (taiga and tundra are subtle; desert dust), ichthyosaur leaps seen from the shore,
  jellyfish and ammonites when diving, overall animal density.
- Ideas / known limits after v4.1:
  - Biome adjacency: the humidity field changes fast, so a jungle can border a desert directly (no savanna in
    between); a gentler humidity field or a transition rule would help.
  - Fishing camps and beached skeletons are rare (8 site candidates per region seldom land on a narrow beach).
  - Breaking waves follow the depth contours only (no wave direction); sea surface without swell geometry.
  - Rivers flow at sea level only, in the lowlands; no upland streams or waterfalls yet.
  - The deep-sea shot view looks into open water (dark); seas are now smaller and mostly shelf.
  - Far-tile levels still reach 48 km although relief is now low; could shrink for performance.

## Next
- [ ] Several mesh variants per animal type (mixed fish schools).
- [ ] Weather: rain showers, fog banks in valleys at dawn, thunderstorms; wet ground.
- [ ] Rivers that flow downhill from the highlands (today rivers follow the sea level), waterfalls, mountain streams.
- [ ] Life on the sea horizon: plesiosaur blows offshore, fish jumping, pterosaurs diving for fish.
- [ ] Underwater light shafts.
- [ ] Creaking ice on the frozen lakes; steam over the hot springs.
- [ ] Weather variety in the snowy highlands (calmer spells between storms?) if the constant blizzard tires.
- [ ] Impostors for distant forests on the horizon tiles.
- [ ] Animals: grazing herd migrations, drinking at watering holes, birds landing, fish jumping.
- [ ] Naturalist notebook (seen animals and landmarks).
- [ ] Physically based sky / aerial perspective; volumetric clouds.
- [ ] Terrain texture splatting (sand ripples, rock, moss, snow).
- [ ] Epochs (Carboniferous, Jurassic, Cretaceous, Ice Age) as world flavours.
- [ ] Multiplayer prototype: server-owned time, weather and fauna; shared seed.
