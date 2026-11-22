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

## Where we are / next steps
- v3.1.0 released (2026-11-22). `main` is clean; `wip-landmark-sites` holds unfinished per-biome landmark sites.
- Visual check views: `terra/tools/shots.sh`. Some camera framings fell inside geometry after the relief change
  (forest_ground, site): improve the view list (e.g. pick a clear spot near the --biome result).
- Ideas from this round: distance haze hides ranges beyond ~3-4 km (aerial perspective work would show the
  ranges off); chunk generation is ~30 % slower since v3.0 (macro() per vertex in surface(), cache it per chunk);
  Linux binary needs glibc >= 2.38 (an older-distro build container would widen support);
  the wind was tuned by measurement only: get player feedback.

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
