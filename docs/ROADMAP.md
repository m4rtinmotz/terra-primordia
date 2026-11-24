# Roadmap

## Done
- **v2** Infinite chunked world, 8 climate biomes, walk / swim / dive / fly, day-night cycle, shadows, procedural
  plants, rocks, sites, 13 animals, synthesized sound, settings menu.
- **v3** Continents and seas, distinct relief per biome, signature trees, landmark props, runtime fauna (herds,
  shore and sea animals, bird flocks), distant terrain, dev tools (`--map`, `--worldhash`, `--model`).
- **v3.1-v3.3** Mountain ranges, calmer soundscape, deep sea with kelp and reefs, far terrain to 48 km with
  height haze, rebuilt ground materials, 20 site types, falling leaves and biome particles.
- **v4.0** Classic proportions: continents ~4-8 km, biomes ~1-2 km, snowy highlands with frozen lakes; more life.
- **v4.1** Sites five times denser (six new), living sea coasts (breaking waves, gulls), biome cleanup.
- **v4.2** Each biome its own air, the mountain blizzard, sea life (ichthyosaurs, jellyfish, ammonites).
- **v4.3** The storm as a volume in the world, a gentler climb into the mountains, huts, houses and manors that
  can be entered, solid colliders.
- **v4.4** Weather (clear spells, clouds, overcast, rain or snow, wind) drifting across the land; the mountain
  storm always there at a moderate level, thickening over ~80 m from the mountain edge; collisions against
  the real geometry of sites and rigid props; smooth water entry; reworked tundra shrub, buttress roots,
  larch, ponds and stone arch; animals interpolated between simulation steps; faster rendering (near world
  drawn before the far tiles and the sky, storm ray clipping, cheaper terrain shading: up to ~17 % per frame).
- **v4.5** Collisions against the real wood of trees (trunks, thick branches and roots; no more trunk
  cylinders; foliage and twigs never collide); water crossed continuously by the eye, no drops on the screen.

## Where we are
- v4.5.0 released (2026-11-24). `--worldhash` (seed 42) bdaf8ed93f6497e6 (changed on purpose: colliders).
- Build tooling reworked after v4.5.0 (no game change): `build.sh` and `package.sh` are gone; CMake presets
  (`linux`, `win`, `release-*` workflows, archives through cpack), `terra/glfw.sh` for the static GLFW, dev tools
  as CMake targets (see `CLAUDE.md`). Docs reduced to README, ROADMAP and CLAUDE.
- No pending task list: the user says what to build next.

## Long term
- **Deep time:** worlds or regions with an epoch (Carboniferous swamps, Jurassic fern prairies, Ice Age steppes).
- **Seasons:** dry and wet seasons, snow that settles.
- **A naturalist's notebook** (optional): animals and landmarks seen are sketched into a journal.
- **Roguelike mode** (planned, design open): runs with gentle goals, built on the same world.
- **Multiplayer** (planned): a shared seed, a server owning time, weather and fauna; other walkers as quiet
  silhouettes.
