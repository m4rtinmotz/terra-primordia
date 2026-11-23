# Terra Primordia

Contemplative first-person walk through an infinite, procedurally generated prehistoric world.
No combat, no score: walk, swim, fly freely, watch the light change. Every asset (meshes, textures,
sounds) is generated in code. **Closed source**: the GitHub repo is private and must stay private.

Start of a session: read `docs/ROADMAP.md` ("Where we are / next steps") to resume. `docs/VISION.md` is the
one-page direction (mood, long-term: deep time, roguelike, multiplayer); change it only when the direction changes.
Playtest feedback: the user writes raw notes in `playtest/PLAYTEST.md` with screenshots next to it (git-ignored,
local only). When asked, read them, sort them into `docs/ROADMAP.md`, then clear the handled entries.

## Stack
- C++17, OpenGL 3.3 core, GLFW 3.4, miniaudio (sound is synthesized). Single executable, no asset files.
- Developed on Debian 13 under WSL2 (renders headless, see below); builds a fully static Windows x64 `.exe` (mingw-w64 cross-compile)
  and a Linux x64 binary (GLFW, libstdc++ and libgcc linked statically: needs only glibc >= 2.38 + system GL/X11
  or Wayland, loaded at runtime). macOS is out of scope.

## Repository layout
```
CLAUDE.md            this file (dev environment, conventions, procedures)
docs/VISION.md       one-page vision        docs/ROADMAP.md   done / where we are / next steps
docs/BIOMES.md       per-biome inventory (trees, props, sites, animals): keep it in sync with the content
docs/BUILDING.md     human build notes (also Windows-native builds with MSYS2 or Visual Studio)
terra/CMakeLists.txt project + VERSION (single source of the game version)
terra/build.sh       builds deps + release binaries      terra/package.sh   release archives
terra/cmake/         mingw-toolchain.cmake (the only copy)
terra/packaging/     player README template + per-platform "running the game" sections
terra/tools/         dev tools: shots.sh (visual regression screenshots), audiolevels.cpp (offline sound levels),
                     worldstats.cpp (biome shares and relief statistics)
terra/src/           all sources (flat), terra/src/thirdparty/ (miniaudio.h, stb_easy_font.h: single headers)
deps/                git-ignored, created by build.sh: glfw-src (clone of GLFW 3.4, not vendored),
                     glfw-build-{win,linux}, glfw-{win,linux} (static installs)
terra/build-linux/, terra/build-win/, terra/dist/    git-ignored build outputs
```

## Build
```sh
cd terra
./build.sh                 # both platforms (first run clones and builds GLFW into ../deps); ./build.sh linux|win
cmake --build build-linux -j8        # quick incremental Linux build (after one ./build.sh linux)
cmake --build build-win -j8          # quick incremental Windows build
```
Packages needed: `build-essential cmake git zip pkg-config mingw-w64 libx11-dev libxrandr-dev libxinerama-dev
libxcursor-dev libxi-dev libxkbcommon-dev libwayland-dev wayland-protocols`, plus for headless checks `xvfb imagemagick
libgl1-mesa-dri libglx-mesa0` (after an environment reset: `sudo apt-get install -y` all of them). Git identity is
repo-local (`git config user.name/user.email` as in `git log`); set it again after a reset.
Pitfalls: GLFW's Linux configure needs `pkg-config`; if `deps/glfw-*` gets stale, delete it and rerun build.sh.
`build-linux` must be configured with `-DGLFW_ROOT=../deps/glfw-linux` (build.sh does it) or it links the
system `libglfw.so` and the shipped binary would require it.

## Screenshots and visual checks (headless)
Dev machine: Debian 13 under WSL2 with an NVIDIA RTX 5060. **Never render on `DISPLAY=:0`** (WSLg would open a
window on the user's Windows desktop): always use Xvfb `:99` (`Xvfb :99 -ac -screen 0 1600x900x24 &` once).
GLFW prefers Wayland and connects to WSLg's default `wayland-0` socket even with `DISPLAY=:99`: screenshot runs
force X11 in code; for any other run (no `--screenshot`) set `TERRA_X11=1`. A test shot whose BMP is twice the
`--size` means it went through WSLg (HiDPI scale 2), not Xvfb.
GPU rendering stays headless: `GALLIUM_DRIVER=d3d12 MESA_D3D12_DEFAULT_ADAPTER_NAME=NVIDIA` (Mesa d3d12 driver;
without the adapter name it picks the integrated AMD GPU), ~3.5 s per shot instead of ~14 s with llvmpipe
(check with `glxinfo -B`). `shots.sh` sets this automatically when `/dev/dxg` exists (`GPU=0` forces llvmpipe).
- `terra/tools/shots.sh OUTDIR [filter]`: fixed seed-42 viewpoints (each biome from the ground and from the air,
  mountains ground/air/frozen lake/dusk, highlands from afar, high flight, sea from high above, deep sea, marsh
  water, a site, a sea beach, underwater, sunset), PNGs in OUTDIR; `filter` is a substring of the view name; `JOBS=N` parallel renders (default 6 on GPU, 3 on llvmpipe; the full set takes well under a minute on GPU).
  Test shots wait (bounded) until all horizon tiles are uploaded, so distant terrain is complete. Use it before/after any visual
  change and compare (`montage -label '%t' *.png -tile 2x -geometry 640x360+2+2 sheet.png`, then view the sheet).
- Single shot: `DISPLAY=:99 GALLIUM_DRIVER=d3d12 MESA_D3D12_DEFAULT_ADAPTER_NAME=NVIDIA timeout 120 build-linux/TerraPrimordia --seed 42 --size 960 540 --frames 40
  --screenshot out.bmp` (+ `--pos X Z`, `--look YAW PITCH`, `--fly H`, `--biome N`, `--site`, `--dive`, `--time H`,
  `--preset 0..3`, `--peek CREATURE_TYPE`, `--frozen` nearest frozen lake, `--walk S J` walks forward S seconds
  (J=1 jumping; S>=100 stands S-100 s; with `--fly` drops from there) and logs the body: collision tests).
  Test runs log the average frame time from frame 30 (`--frames 300 --size 1920 1080` to compare performance;
  under WSL ~5 ms of each frame is presentation overhead). Always wrap runs in `timeout`; `convert out.bmp out.png` to view.
- `--map out.bmp [SIZE_M]` top-down overview (`--maph`: coloured by height, best to judge relief); `--sitestats R`
  site counts/spacing/cost; `--sitetype N` / `--siten N` go to a site; `--worldhash` prints a hash of the static world (determinism check:
  must be identical across runs and between builds that do not intend to change the world).
- Asset preview: `--model plant|species|creature ID [--detail 0..2] [--yaw DEG] --screenshot f.bmp` renders one
  mesh from two angles next to a 1.8 m red reference pole and logs its vertex count and bounds.
- llvmpipe (fallback) is CPU heavy: run at most 4-5 renders in parallel.
- Sound: `g++ -O2 -std=c++17 -Isrc tools/audiolevels.cpp src/audio.cpp -o build-linux/audiolevels -lpthread -ldl -lm`
  prints RMS levels (total / low band / high band) per listening context; verify sound changes with it. Reference
  (v4.2): most contexts -27..-40 dB, the blizzard the loudest at about -24 dB.
- Changing the playtest content of a biome (plants, sites, animals): update `docs/BIOMES.md` in the same commit.

## Code map (`terra/src`)
- `main.cpp` game loop, player (walk / swim / dive / fly), floating origin, time of day (`computeAtmos`) and per-biome
  air (`biomeAmbience`: hazes, mists, light, the mountain blizzard), render passes, asset preview.
- `storm.*` the mountain blizzard as a volume: a map of the storm around the player built on a worker thread,
  integrated along each view ray in the shaders (`stormAmount`); weather, not static content.
- `worldgen.*` deterministic world: continents (~4-8 km) and seas, macro elevation (coastal rise, regional uplands,
  rare highlands to ~350 m; `Macro`), two-scale climate -> 8 climate biomes of ~1-2 km plus BI_MOUNTAIN (mountains,
  from the elevation above `snowLine`), per-biome relief, frozen lakes (`lakes`, flat terrain with an ice material),
  lowland rivers, surface materials (ground colour, rock, snow, sand, ice).
  Balance check: `tools/worldstats.cpp` prints land share, heights and biome shares (build line in its header).
- `chunks.*` 128 m chunks generated on worker threads: terrain, water, vegetation, structures, grass; queries.
  Collisions (`resolveCollision`): tree trunks are cylinders; rigid props (rocks, logs, mounds...) and sites
  collide with their own meshes (`collision.*`).
  Distant terrain: three nested far-tile levels (1/4/16 km tiles) out to 48 km, drawn in a separate depth range.
- `collision.*` collision against real geometry: rigid triangles (flex 0: foliage excluded) in a 2D grid; the body
  is an upright cylinder pushed out of steep faces, carried by walkable ones (<= ~50 deg), stopped by ceilings.
- `species.*` vegetation registry and placement rules per biome; `meshes.*`, `plants_*.cpp` plant/prop meshes
  (`plants_jungle.cpp`: layered jungle; `plants_props.cpp`: landmark props; `plants_extra.cpp`: mountain
  dressing and v4 props; `plants_util.h`: shared builders used by every plant file: colour jitter, LOD pick,
  flex, tubes, fronds, faceted rocks, domes, buttress roots).
- `structures.*` landmark sites (32 types, one per 420 m region at most, >= 230 m apart; biome preferences in
  `PREF`; every rigid triangle of a site is solid, so doorways and stairs work as built); `fauna.*`, `creatures_*.cpp` animals (meshes built with `creature_builder.h`, runtime spawning, behaviour, bird flocks and gulls, sea life:
  fish schools, jellyfish, ammonites, turtles, plesiosaurs, leaping ichthyosaur pods). `--peek N` finds one of type N.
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
  Calm soundscape: wind is subtle and contextual, never a constant roar.
- Snow (ground, snowy tree variants, falling snow) only where it is cold or high (snow cover / snow line).
- Everything in English: code, comments, docs, file names, in-game text, commit messages.
- Keep binaries, builds, deps and archives out of git (see `.gitignore`).
- Keep docs alive: update this file as soon as the environment, procedures or conventions change; leave a short
  "where we are / next steps" in `docs/ROADMAP.md` whenever you stop.

## Releases
- Version: `project(TerraPrimordia VERSION X.Y.Z)` in `terra/CMakeLists.txt` (compiled in as `TERRA_VERSION`).
  Tags are `vX.Y.Z` (the old `v3.0` tag predates this scheme).
- **Archives contain ONLY what a player needs**: the executable and README.txt. Never ship source code, build
  scripts, CMake files, third-party sources or any dev file. `package.sh` enforces this (fails on any other file).
  Release notes must not link to sources.
- Procedure:
  1. Hygiene pass (before each release, not after every step): dead code, compiler warnings (both builds must be
     warning-free), naming/style consistency, stale files, docs up to date.
  2. Bump the version in CMakeLists.txt, update `docs/ROADMAP.md`, commit, merge to `main`.
  3. `cd terra && ./build.sh && ./package.sh` -> `dist/TerraPrimordia-vX.Y.Z-windows-x64.zip` and
     `dist/TerraPrimordia-vX.Y.Z-linux-x64.tar.gz`; run `tools/shots.sh` on the release build and look at it.
  4. `gh release create vX.Y.Z dist/TerraPrimordia-vX.Y.Z-windows-x64.zip dist/TerraPrimordia-vX.Y.Z-linux-x64.tar.gz
     --title "Terra Primordia vX.Y.Z - <theme>" --notes "<player-facing changes>"`.

## GitHub
`gh` is authenticated for the private repo `terra-primordia`. Claude may commit, push, open branches and
pull requests, and publish releases (both platform archives attached) on its own judgment. Never force-push
or rewrite published history. Never make the repo public. Unfinished work lives on `wip-*` branches
(none open after v3.3.0); delete branches once merged, locally and on GitHub.
