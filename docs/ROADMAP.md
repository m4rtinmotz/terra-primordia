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

## Where we are / next steps
- v3.2.0 released (2026-11-22). `main` is clean.
- Unfinished work from the v3.2 session, saved on branches (not merged, not verified; merge `main` into each,
  finish, check with screenshots, then merge):
  - `wip-jungle`: Amazon-like jungle (emergents, layered canopy, dense understory, green humid light/mist).
  - `wip-structures`: contains `wip-landmark-sites` + more abandoned camps/ruins in varied styles per biome.
  - `wip-life`: falling leaves, biome particles (pollen, dust, fireflies, midges), denser fauna, more birds.
  User requests still open: all three above (jungle, structures, ambient life + more birds in the sky).
- Known glitch: from the abyssal floor, looking sideways, a bright blue strip can show (water surface or far tiles
  seen from below).
- shots.sh: some framings fall inside geometry (forest_ground, site); add jungle_ground and deep-sea views.
- Older ideas: distance haze hides ranges beyond ~3-4 km; chunk generation ~30 % slower since v3.0 (cache macro()
  per chunk in surface()); Linux needs glibc >= 2.38; wind tuned by measurement only, get player feedback.

## Next
- [ ] Landmark sites per biome: natural arches, oases, jungle temple, cairns, sunken ruins, dolmens (started, not merged).
- [ ] Several mesh variants per animal type (mixed fish schools).
- [ ] Weather: rain showers, fog banks in valleys at dawn, storms over the mountains; wet ground.
- [ ] Rivers that flow downhill from the mountains (today rivers follow the sea level), waterfalls.
- [ ] Shore waves and foam on sea beaches, underwater light shafts.
- [ ] Biome-specific ambient sound for coasts (surf, gulls) and mountains (wind gusts, echoing calls).
- [ ] Impostors for distant forests on the horizon tiles.
- [ ] Animals: grazing herd migrations, drinking at watering holes, birds landing, fish jumping.
- [ ] Naturalist notebook (seen animals and landmarks).
- [ ] Physically based sky / aerial perspective; volumetric clouds.
- [ ] Terrain texture splatting (sand ripples, rock, moss, snow).
- [ ] Epochs (Carboniferous, Jurassic, Cretaceous, Ice Age) as world flavours.
- [ ] Multiplayer prototype: server-owned time, weather and fauna; shared seed.
