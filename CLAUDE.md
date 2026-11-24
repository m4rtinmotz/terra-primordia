# Terra Primordia

Contemplative first-person walk through an infinite, procedurally generated prehistoric world. No combat, no
score: walk, swim, fly, watch the light and the weather change. Every asset (meshes, textures, sounds) is
generated in code. **Closed source**: the GitHub repo is private and must stay private.

Start of a session: read `docs/ROADMAP.md` ("Where we are"). `docs/VISION.md` is the one-page direction (change it
only when the direction changes). Playtest: the user writes notes in `playtest/PLAYTEST.md` with screenshots next
to it (git-ignored). When asked, read them, handle them, record the result in `docs/ROADMAP.md`, then clear the
handled entries. The roadmap keeps no list of pending tasks: the user says what to build next.

## Stack
C++17, OpenGL 3.3 core, GLFW 3.4, miniaudio (synthesized sound). Single executable, no asset files. Developed on
Debian 13 under WSL2; builds a static Windows x64 `.exe` (mingw-w64) and a Linux x64 binary (GLFW, libstdc++,
libgcc static; needs glibc >= 2.38 and system GL/X11 or Wayland). macOS is out of scope.

## Layout
```
README.md  repo front page (screenshots in docs/img: seed 42, Ultra, refresh them on big visual changes)
CLAUDE.md   this file           docs/VISION.md   direction        docs/ROADMAP.md   done / where we are
docs/BIOMES.md  per-biome content (keep in sync)   docs/BUILDING.md  human build notes (also native Windows)
terra/CMakeLists.txt  project + VERSION (single source of the version), dev tool targets
terra/CMakePresets.json  linux and win: configure, build, package, workflows (release-linux / release-win)
terra/glfw.sh  static GLFW into ../deps        terra/packaging/  player README parts
terra/cmake/  mingw toolchain; package.cmake, package-post.cmake, readme.cmake (release archives via cpack)
terra/tools/  shots.sh (visual regression), audiolevels.cpp (sound levels), worldstats.cpp (biome shares);
              the two .cpp are CMake targets (`--target audiolevels worldstats`, not built by default)
terra/src/    all sources (flat); thirdparty/ (miniaudio.h, stb_easy_font.h)
deps/ (GLFW clone and static builds), terra/build-linux/, build-win/, dist/   git-ignored, created by the scripts
```

## Build
```sh
cd terra
./glfw.sh                       # once: static GLFW 3.4 into ../deps (glfw-linux, glfw-win); ./glfw.sh linux|win
cmake --workflow --preset linux # configure + build build-linux (Release); same with win
cmake --build build-linux -j8   # incremental build (same with build-win)
```
Packages (CMake >= 3.25): `build-essential cmake git pkg-config mingw-w64 libx11-dev libxrandr-dev libxinerama-dev
libxcursor-dev libxi-dev libxkbcommon-dev libwayland-dev wayland-protocols`, plus `xvfb imagemagick
libgl1-mesa-dri libglx-mesa0` for headless checks (after an environment reset: `sudo apt-get install -y` all).
Git identity is the global one (`git config --global user.name` / `user.email`); set it again after a reset.
GLFW's Linux configure needs `pkg-config`; if `deps/glfw-*` is stale, delete it and rerun glfw.sh. The presets set
`GLFW_ROOT` (static GLFW); without it CMake would link the system `libglfw.so`. VS Code gets IntelliSense from
CMake Tools (these presets).

## Headless renders and checks
- **Never render on `DISPLAY=:0`** (WSLg opens a window on the user's desktop): use Xvfb `:99`
  (`Xvfb :99 -ac -screen 0 1600x900x24 &`). Screenshot runs force X11; other runs need `TERRA_X11=1` (GLFW
  otherwise connects to WSLg's Wayland socket). A BMP twice the `--size` went through WSLg.
- GPU: `GALLIUM_DRIVER=d3d12 MESA_D3D12_DEFAULT_ADAPTER_NAME=NVIDIA` (~3.5 s per shot; llvmpipe ~14 s, at most
  4-5 in parallel). shots.sh sets it when `/dev/dxg` exists (`GPU=0` forces llvmpipe).
- `terra/tools/shots.sh OUTDIR [filter]`: fixed seed-42 views (every biome from the ground and the air, mountains,
  high flight, sea, underwater, a site, a beach, sunset, rain, overcast, storm at its worst), fair weather unless a
  view sets `--weather`; `JOBS=N`. Use it before and after any visual change and compare
  (`montage -label '%t' *.png -tile 2x -geometry 640x360+2+2 sheet.png`).
- Single shot: `DISPLAY=:99 GALLIUM_DRIVER=d3d12 MESA_D3D12_DEFAULT_ADAPTER_NAME=NVIDIA timeout 120
  build-linux/TerraPrimordia --seed 42 --size 960 540 --frames 40 --screenshot out.bmp`, plus `--pos X Z`,
  `--look YAW PITCH`, `--fly H`, `--biome N`, `--site`, `--sitetype N`, `--siten K`, `--dive [D]`, `--time H`,
  `--weather S` (0 clear .. 1 rain / worst storm), `--preset 0..3`, `--peek TYPE`, `--frozen`, `--walk S J`
  (walks S seconds, J=1 jumping, S>=100 stands S-100 s, logs the body: collision tests). Test runs log the frame
  time from frame 30 (`--frames 300 --size 1920 1080`; WSL adds ~5 ms per frame). Always wrap runs in `timeout`.
- `--map out.bmp [SIZE_M]` (`--maph`: by height), `--sitestats R`, `--worldhash` (static world hash: identical
  across runs and across builds that do not mean to change the world), `--model plant|species|creature ID
  [--detail 0..2] [--yaw DEG]` (one mesh next to a 1.8 m pole, logs vertices and bounds).
- Sound: `cmake --build build-linux --target audiolevels && build-linux/audiolevels` prints RMS levels per
  context. Reference: most contexts -27..-40 dB, rain ~-30 dB, blizzard the loudest at ~-24 dB.

## Code map (`terra/src`)
- `main.cpp` game loop, player (walk / swim / dive / fly), floating origin, time of day (`computeAtmos`), weather
  light (`applyWeather`), per-biome air (`biomeAmbience`), render passes, post-process, asset preview.
- `weather.*` runtime weather (clouds, rain/snow, wind, storm strength): weather systems drifting over the land,
  a function of seed, world clock and place.
- `storm.*` the mountain storm as a volume: a map around the player (signed distance to the mountain edge, storm
  top) built on a worker thread and integrated along each view ray in the shaders (`stormAmount`).
- `worldgen.*` deterministic world: continents and seas, macro elevation (`Macro`), climate -> 8 biomes plus
  mountains (above the snow line), relief, frozen lakes, rivers, surface materials.
- `chunks.*` 128 m chunks on worker threads (terrain, water, vegetation, sites, grass), queries, collisions
  (`resolveCollision`: trunk cylinders, rigid props and sites against their meshes); far terrain in three nested
  levels to 48 km. `collision.*` triangle grid, upright-cylinder body.
- `species.*` vegetation registry and placement; `meshes.*`, `plants_*.cpp` plant and prop meshes
  (`plants_util.h`: shared builders). `structures.*` landmark sites (32 types, `PREF` per biome).
- `fauna.*`, `creatures_*.cpp` animals (`creature_builder.h`), spawning, behaviour, birds, sea life.
- `render.*` GL helpers, shadows, particles; `shaders.h` GLSL; `audio.*` synthesized sound; `settings.*`, `ui.*`.

## Rules
- **Static world content (terrain, water, vegetation, sites) is a pure function of the seed and the world
  coordinates**, never of settings, load order, threads, time or the player. Settings only change rendering.
  `-ffp-contract=off`; prefer the libm-free maths of `noise.h` in world generation.
- **Animals and weather are runtime state**, not static content (a future server would own them).
- Contemplative mood: no combat, no fail states, no HUD clutter; animals flee or ignore the player; calm
  soundscape, wind subtle and contextual.
- Snow only where it is cold or high.
- Everything in English: code, comments, docs, file names, in-game text, commits.
- Lean code: only what is needed; remove dead code on every review.
- Keep binaries, builds, deps and archives out of git.
- Keep docs short and alive: update this file when procedures change, `docs/BIOMES.md` with any biome content
  change (same commit), and "Where we are" in `docs/ROADMAP.md` whenever you stop.

## Releases
- Version in `terra/CMakeLists.txt` (`TERRA_VERSION`); tags `vX.Y.Z`.
- **Archives contain only the executable and README.txt** (`install()` in `cmake/package.cmake` lists them).
  Release notes never link to sources.
- Procedure: (1) hygiene pass: dead code, both builds warning-free, docs up to date; (2) bump the version, update
  the roadmap, commit, merge to `main`; (3) `cd terra && cmake --workflow --preset release-linux && cmake --workflow
  --preset release-win` (configure, build, `dist/` archives), run `tools/shots.sh` on the release build and
  look at it; (4)
  `gh release create vX.Y.Z dist/TerraPrimordia-vX.Y.Z-windows-x64.zip
  dist/TerraPrimordia-vX.Y.Z-linux-x64.tar.gz --title "Terra Primordia vX.Y.Z - <theme>" --notes "<player-facing
  changes>"`.

## GitHub
`gh` is authenticated for the private repo `terra-primordia`. Claude may commit, push, branch, open pull requests
and publish releases on its own judgment. Never force-push or rewrite published history. Never make the repo
public. Unfinished work lives on `wip-*` branches; delete branches once merged (locally and on GitHub).
