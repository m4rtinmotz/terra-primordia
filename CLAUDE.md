# Terra Primordia

Procedurally generated prehistoric world, in development: the base of a planned multiplayer roguelike. Public
GitHub repo under the MIT License (`LICENSE`); outside contributions are not sought.

Start of a session: read "Where we are" in `docs/ROADMAP.md`. The work follows the user's prompts.

## Stack
C++17, OpenGL 3.3 core, GLFW 3.4, miniaudio. Developed on Debian 13 under WSL2; builds a Windows x64 `.exe`
(mingw-w64) and a Linux x64 binary. macOS is out of scope.

## Build
```sh
cd terra
./glfw.sh                         # once: static GLFW 3.4 into ../deps
cmake --workflow --preset linux   # configure + build build-linux (Release); same with win
cmake --build build-linux -j8     # incremental build
cmake --workflow --preset release-linux   # + archive in dist/ (same with release-win)
```
Packages (CMake >= 3.25): `build-essential cmake git pkg-config mingw-w64 libx11-dev libxrandr-dev
libxinerama-dev libxcursor-dev libxi-dev libxkbcommon-dev libwayland-dev wayland-protocols`, plus `xvfb
imagemagick libgl1-mesa-dri libglx-mesa0` for headless checks. The presets set `GLFW_ROOT` (static GLFW); without
it CMake would link the system `libglfw.so`. Sources: `terra/src` (flat); presets, `glfw.sh` and `cmake/`
(toolchain, cpack scripts) in `terra/`; `terra/tools/` has `shots.sh` and two CMake dev targets (`audiolevels`,
`worldstats`, not built by default). `deps/`, `build-*/`, `dist/` are git-ignored.
Warnings (`-Wall -Wextra -Wshadow` and a few more, in `CMakeLists.txt`) stay at zero on both platforms.

## Headless renders and checks
- **Never run the game on `DISPLAY=:0`**: WSLg would open a window on the user's desktop. Use Xvfb `:99`
  (`Xvfb :99 -ac -screen 0 1600x900x24 &`), `TERRA_X11=1` for runs without `--screenshot`, and wrap every run in
  `timeout`. GPU rendering: `GALLIUM_DRIVER=d3d12 MESA_D3D12_DEFAULT_ADAPTER_NAME=NVIDIA` (llvmpipe is ~4x slower).
- `terra/tools/shots.sh OUTDIR [filter]` renders fixed seed-42 views (all biomes, sea, storm, weather...).
- One shot: `build-linux/TerraPrimordia --seed 42 --size 960 540 --frames 40 --screenshot out.bmp`, with `--pos X Z`,
  `--look YAW PITCH`, `--fly H`, `--biome N`, `--site`, `--sitetype N`, `--dive [D]`, `--time H`, `--weather S`,
  `--preset 0..3`, `--frozen`, `--walk S J` (logs the body: collision tests; only in test mode, i.e.
  with `--screenshot`). Also `--map out.bmp`, `--worldhash` (static world hash: must not change unless the world
  is meant to), `--model plant|species|creature ID`.
- Sound levels: `cmake --build build-linux --target audiolevels && build-linux/audiolevels`.
- Sanitizers, after deep changes: a build dir outside the repo configured like the `linux` preset plus
  `-DCMAKE_CXX_FLAGS="-g -fsanitize=address,undefined"` (or `-fsanitize=thread`, run under `setarch -R`, as TSan
  rejects WSL2's address randomization) and the same `-fsanitize` in `CMAKE_EXE_LINKER_FLAGS`; run screenshot
  scenes with `ASAN_OPTIONS=detect_leaks=0`. Leaks and races reported inside Mesa/the GPU driver are noise; only
  reports with frames in `terra/src` count.

## Code map (`terra/src`)
`main.cpp` loop, player, time of day, render passes · `worldgen.*` deterministic world (continents, 8 biomes plus
mountains, relief, rivers) · `chunks.*`, `collision.*` 128 m chunks on worker threads, far terrain, collisions
against the real meshes · `species.*`, `meshes.*`, `plants_*.cpp`, `structures.*` vegetation, props, landmark sites ·
`fauna.*`, `creatures_*.cpp` animals · `weather.*`, `storm.*` runtime weather and the mountain storm volume ·
`render.*`, `shaders.h`, `audio.*`, `settings.*`, `ui.*`.

## Principles
- **Static world content (terrain, water, vegetation, sites) is a pure function of the seed and the world
  coordinates**, never of settings, load order, threads, time or the player. Settings only change rendering.
  Hence `-ffp-contract=off` and the libm-free maths of `noise.h` in world generation.
- Animals and weather are runtime state, not static content (a future server would own them).
- Code quality: optimized and clean, every line in its right place, no dead code or redundancy.
- Everything in English: code, comments, docs, commits.
- Keep binaries, builds, deps and archives out of git. Keep docs short; update this file when procedures change
  and "Where we are" in `docs/ROADMAP.md` when you stop.

## Releases
Version in `terra/CMakeLists.txt`; tags `vX.Y.Z`. Archives (`install()` in `cmake/package.cmake`) hold the game,
README.txt, LICENSE.txt and, on Windows, THIRD-PARTY-NOTICES.txt (`packaging/third-party-windows.txt`: the
statically linked mingw-w64 runtime and winpthreads; update it if a dependency or the toolchain changes), never
sources or dev files. Procedure: both builds warning-free, bump the version, update the roadmap, commit, merge to
`main`; `cmake --workflow --preset release-linux` and `release-win`; then
`gh release create vX.Y.Z dist/TerraPrimordia-vX.Y.Z-windows-x64.zip dist/TerraPrimordia-vX.Y.Z-linux-x64.tar.gz
--title "Terra Primordia vX.Y.Z - <theme>" --notes "<player-facing changes>"`.

## GitHub
`gh` is authenticated for the repo. Claude may commit, push, branch, open pull requests and publish releases on
its own judgment. The repo is public: never commit secrets or personal data. Unfinished work lives on `wip-*`
branches; delete branches once merged.
