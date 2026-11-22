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

## Where we are / next steps
- v3.3.0 released (2026-11-22). `main` is clean; all WIP branches merged and deleted.
- Not reproducible any more: the "bright blue strip from the abyssal floor" (6 views checked after the culling fix).
- Ideas / known limits after v3.3:
  - Rivers still flow at sea level only: they fade out where their valley rises (no upland rivers, no waterfalls).
  - Distant mountain forests read lighter than they should once trees are no longer drawn (impostors would help).
  - Very high plateaus can be large blank snowfields; cirques are only suggested by tarn basins.
  - Steep cliffs show a sawtooth outline at a distance (coarse terrain LODs); a slope-aware LOD would help.
  - Chunk generation ~11 ms/chunk; with fast flight (110 m/s) streaming may lag at the horizon on slow CPUs.
  - Falling leaves / particles verified only briefly in headless shots; player feedback welcome.

## Next
- [ ] Several mesh variants per animal type (mixed fish schools).
- [ ] Weather: rain showers, fog banks in valleys at dawn, storms over the mountains; wet ground.
- [ ] Rivers that flow downhill from the mountains (today rivers follow the sea level), waterfalls, mountain streams.
- [ ] Shore waves and foam on sea beaches, underwater light shafts.
- [ ] Biome-specific ambient sound for coasts (surf, gulls) and mountains (wind gusts, echoing calls).
- [ ] Impostors for distant forests on the horizon tiles.
- [ ] Animals: grazing herd migrations, drinking at watering holes, birds landing, fish jumping.
- [ ] Naturalist notebook (seen animals and landmarks).
- [ ] Physically based sky / aerial perspective; volumetric clouds.
- [ ] Terrain texture splatting (sand ripples, rock, moss, snow).
- [ ] Epochs (Carboniferous, Jurassic, Cretaceous, Ice Age) as world flavours.
- [ ] Multiplayer prototype: server-owned time, weather and fauna; shared seed.
