# Terra Primordia

Contemplative first-person walk through an infinite, procedurally generated prehistoric world.
No combat, no score: walk, swim, fly freely, watch the light change. Every asset (meshes, textures,
sounds) is generated in code.

## Stack
- C++17, OpenGL 3.3 core, GLFW 3.4, miniaudio (sound is synthesized). Single executable, no assets.
- Developed on Linux and cross-compiled to a fully static Windows `.exe` with mingw-w64.
- Project lives in `terra/`. GLFW for Windows is built into `deps/` (repo root, git-ignored).

## Build, run, package
```sh
cd terra
./build.sh            # builds deps/glfw-win if needed, then build-win/TerraPrimordia.exe and build-linux/TerraPrimordia
cmake --build build-linux -j8        # quick incremental Linux build
cmake --build build-win -j8          # quick incremental Windows build
./package.sh          # dist/TerraPrimordia.zip (exe + README + sources), attach it to a GitHub release
```
Headless testing (no GPU needed, Mesa llvmpipe): start `Xvfb :99 -ac -screen 0 1600x900x24 &` once, then
`DISPLAY=:99 timeout 120 build-linux/TerraPrimordia --seed 42 --size 960 540 --frames 30 --screenshot out.bmp`
(always wrap runs in `timeout`; convert BMP to PNG with ImageMagick `convert` to view them).
Useful flags: `--pos X Z`, `--look YAW PITCH`, `--fly H`, `--biome N`, `--site`, `--dive`, `--time H`,
`--preset 0..3`, `--peek CREATURE_TYPE`, `--worldhash` (determinism check).
Asset preview: `--model plant|species|creature ID [--detail 0..2] [--yaw DEG] --screenshot f.bmp` renders one
mesh from two angles next to a 1.8 m red reference pole and logs its vertex count and bounds.

## Code map (`terra/src`)
- `main.cpp` game loop, player (walk / swim / dive / fly), floating origin, render passes, notes, asset preview.
- `worldgen.*` deterministic world: continents and oceans, climate -> biomes, relief per biome, rivers, ground colour.
- `chunks.*` 128 m chunks generated on worker threads: terrain, water, vegetation, structures, grass; queries.
- `species.*` vegetation registry and placement rules per biome; `meshes.*`, `plants_*.cpp` plant/prop meshes.
- `structures.*` rare landmark sites; `fauna.*`, `creatures_*.cpp` animals (meshes, runtime spawning, behaviour).
- `render.*`, `shaders.h` GL helpers and GLSL; `audio.*` synthesized sound; `settings.*`, `ui.*` menu and text.

## Key rules
- **Static world content (terrain, water, vegetation, structures) is a pure function of the seed and the
  world coordinates.** Never let it depend on graphics settings, load order, threads, time or the player.
  Settings only change rendering (draw distance, density thinning of non-colliding small plants, shadows...).
  Compile with `-ffp-contract=off`; avoid `std::sin`/`pow` differences across libms in world generation
  where possible (prefer polynomial / table-free maths already used in `noise.h`).
- **Animals are not part of the static world**: they are spawned and simulated at runtime by the engine
  (non-deterministic), which keeps the door open for a server-driven multiplayer later.
- Contemplative mood: no combat, no fail states, no HUD clutter. Animals flee or ignore the player.
- Everything in English: code, comments, docs, file names, in-game text, commit messages.
- Keep binaries, builds and ZIPs out of git (see `.gitignore`); ZIPs are attached to GitHub releases.
- Keep `docs/VISION.md` and `docs/ROADMAP.md` up to date when features land.

## GitHub
`gh` is authenticated for the private repo `terra-primordia`. Claude may commit, push, open branches and
pull requests, and publish releases (with the Windows ZIP attached) on its own judgment. Never force-push
or rewrite published history.
