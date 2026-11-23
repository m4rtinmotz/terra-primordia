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

### v4.3: mountains in the storm, homes in ruins, solid ground
Playtest of v4.2: sunrise light shining through a mountain, plesiosaur flippers beating out of step, the blizzard
wanted twice the sight and visible from outside, biome fogs too alike, too steep a climb into the highlands,
more sites (huts, houses, manors), colliders spanning the whole height of the world, a bit more life on land.
- **Mountains** (the snowy highlands, renamed): the blizzard is now a volume in the world (`storm.*`, a map of
  the storm around the player integrated along every view ray): ~30-70 m of sight inside (twice as before), a
  white wall of drifting snow seen from outside, a ragged layer ~150 m thick seen from the air; flat light, driven
  snow, wind and sound inside as before.
- Gentler climb: the highlands rise over about twice the distance (median slope of the macro relief 19 % ->
  11 %), broader and lower snowy crags; river valleys in the uplands are dales, not gorges.
- Every biome its own air: crisp blue plains, green-gold forest, golden savanna, beige desert dust, pale lavender
  tundra, blue-grey taiga, grey-green marsh mist (colour and depth of haze differ; dawn and dusk keep their hues).
- Sun glow in the haze is shaded by the terrain: in the shadow of a ridge at sunrise the air no longer glows as
  if the sun shone through the mountain (the sky beyond keeps it).
- Three new sites, in the materials of their biome, which can be entered: **old hut** (log cabin with a sagging
  shingle roof, or round mud huts under thatch in dry lands and jungle), **abandoned house** (field-stone
  farmhouse with a slate roof fallen in, or mud brick with a beamed flat roof), **ruined manor** (two-storey hall,
  a corner tower whose stair winds up to a lookout, a forecourt with gate piers, trees growing in the rooms).
  Sites ~1.5x more frequent (one per 420 m region at most, >= 230 m apart; ~350 m between neighbours).
- Solid collisions: every collider has a bottom and a top (vegetation from its size, site pieces from their mesh),
  buildings use boxes, low rocks and stair steps can be stepped or jumped onto; nothing blocks above or below it.
- Plesiosaur: both flipper pairs beat up and down together, the rear pair a beat later.
- About 25 % more herds and small animals on land.

## Where we are / next steps
- v4.3.0 (2026-11-23): playtest fixes of v4.2 (see above).
- **Playtest of v4.3 (2026-11-23), done on branch `wip-v4.4`** (not released yet):
  - Tundra dwarf shrub rebuilt: a low mat of twigs ending in tufts of small russet/orange/olive leaves, with
    berries (it read as a faceted rock).
  - Buttress roots of the emergent, the jungle giant and the vine tree: one shared builder
    (`plantutil::buttressRoot`): plank roots flowing out of the trunk in a concave sweep down to the ground,
    snaking sideways, wedge-shaped, smooth-shaded (were flat triangular "rocket" fins).
  - Larch slimmer and airier: slim inner cone, narrower sprays, crown ~10 % narrower.
  - Tarns and watering holes: irregular shores (lobes and bays from the site seed, libm-free); the water is a
    polar grid with the true depth at every vertex, so shallows, foam fringe and edge follow the shore like the
    sea and lakes; tarns dressed by biome (reeds and cattails, lily pads, sedges, horsetails, ferns; sedges and
    cotton grass where cold).
  - Driftwood, bones, frosted shrubs and snags were drawn inside out (`tubeCol` winding), hence too dark: fixed.
  - Stone arch: an inverted catenary sampled along its length, a little lopsided, thin crown, legs swelling
    to the ground (was a flat crown on straight legs).
  - Rock and snow bump shading toned down and kept in the surface plane (strong tilts flipped normals on
    cliffs: dark blotches on savanna and desert butte faces).
  - Storm: mountain weight blurred (~250 m) so the storm thins out and sinks towards its edge instead of
    standing as a block; ~25 % less dense (sight ~40-90 m inside).
  - Animals interpolated between the 30 Hz simulation steps (smooth on high-refresh screens).
  - Every site piece can be stood on (thin walls and tall stones made the player slide off sideways).
  - Ruined manor: the tower door moved off the forecourt wall that blocked it.
  - World changed on purpose (pond/tarn basins, arch shape, manor door).
- **Playtest of wip-v4.4 (2026-11-23)**: all fine but the collisions (a house that could not be entered, rocks and
  the arch without collision or pushing the player aside, rocks inside the arch). Done:
  - New collision model (`collision.*`): sites collide with all their rigid triangles (the ~100 hand-placed
    cylinders and boxes are gone), rigid props with their own mesh per species, trees with a trunk cylinder; the
    body stands on anything walkable, slides off steep faces, bumps its head on ceilings; fast falls cannot pass
    through a surface. Checked with `--walk`: every hut, house and manor entered by its door and blocked by its
    walls; standing on the arch, the manor lookout, rocks and logs.
  - Stone arch: buttresses and the side fin no longer cut into the flared legs, fallen blocks kept clear of them.
  - `--worldhash` 133c6b93b4c1cee1.
- **Optimisation and review pass (2026-11-23)**, world unchanged (`--worldhash` 133c6b93b4c1cee1):
  - Measured (1080p, WSL d3d12): ~13-15 ms/frame, GPU bound; CPU per frame negligible; chunk generation
    ~10 ms/chunk on 6 workers (not a bottleneck; half of it is Noise::noise).
  - Storm: each view ray is clipped to the box around the stormy cells (no cost when the storm is not in view,
    was 1.3-2.7 ms); terrain/water shaders skip fully faded noise octaves, sand ripples and the shadow lookups of
    snow glints and ice glints where they cannot show; chunks drawn nearest first (early depth test).
  - Code: shared plant helpers merged into `plants_util.h` (4-5 copies of tube, jitterColor, flexAt, softQuad,
    frond... removed; meshes bit-identical), one creature builder (`creature_builder.h`) for fauna.cpp,
    creatures_land.cpp and creatures_extra.cpp, one BMP writer; `-Wall -Wextra` clean on both builds.
- Next: finish the review where it stopped: sprite sheets of all plants/props/sites (the animals were checked:
  fine), blob variants in the plant files (4 slightly different copies, kept because merging changes the
  foliage), the sea creature builder (SBuilder); then playtest and release v4.4.0.
- The long-term idea list was cleared on request (2026-11-23): the user says what to build next.
- To watch in the next playtest: the storm wall seen from outside and from the air (too uniform? too bright at
  night?), the sight inside it; the new biome hazes; walking into houses and up the manor tower; the gentler climb
  into the mountains; site density.
- Ideas / known limits after v4.3:
  - Biome adjacency: the humidity field changes fast, so a jungle can border a desert directly (no savanna in
    between); a gentler humidity field or a transition rule would help.
  - Fishing camps and beached skeletons are rare (site candidates per region seldom land on a narrow beach).
  - Breaking waves follow the depth contours only (no wave direction); sea surface without swell geometry.
  - Rivers flow at sea level only, in the lowlands; no upland streams or waterfalls yet.
  - Far-tile levels still reach 48 km although relief is now low; could shrink for performance.
  - Flying has no collisions (free flight passes through trees and walls).
  - The storm map covers ~6 km around the player: storms farther away are not drawn as walls on the horizon.
