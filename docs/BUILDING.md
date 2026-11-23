# Building Terra Primordia

Developer notes (never shipped to players). See also CLAUDE.md.

## Code layout (terra/src/)
```
  main.cpp          game loop, player (walk, swim, dive, fly), floating origin, menu,
                    on-screen notes, render passes, developer tools (--map, --model...)
  render.*          GLSL programs, cascaded shadows, MSAA target + post-processing, particles
  shaders.h         all GLSL shaders
  worldgen.*        deterministic infinite world: continents and seas, macro elevation (uplands,
                    highlands), climate -> 9 biomes (snowy highlands by altitude), per-biome relief,
                    frozen lakes, rivers, surface materials
  chunks.*          128 m chunks generated on worker threads (terrain, water, vegetation,
                    structures, grass) plus the distant terrain ring; world queries
  species.*         vegetation catalogue and placement rules per biome
  meshes.*, plants_*.cpp     procedural plant, rock and prop meshes
  structures.*      landmark sites
  fauna.*, creatures_*.cpp   animals: meshes, runtime spawning and behaviour
  audio.*           100 % synthesized sound (miniaudio for the audio output)
  settings.*, ui.*  settings, presets, pause menu and on-screen text
  gl.*              minimal OpenGL 3.3 loader
  thirdparty/       miniaudio.h and stb_easy_font.h (public domain)
```

## Determinism
Static world content (terrain, water, vegetation, structures) only uses the
seed and the coordinates (no time, thread or settings dependency, no FMA:
-ffp-contract=off). Same seed + same coordinates = same world. Animals are spawned at
runtime and are not part of the static world.

## From Linux (Debian/Ubuntu): Windows x64 .exe + Linux x64 binary
```sh
sudo apt install build-essential cmake git zip pkg-config mingw-w64 \
     libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libxkbcommon-dev \
     libwayland-dev wayland-protocols
cd terra
./build.sh      # => build-win/TerraPrimordia.exe (static, no DLL) and build-linux/TerraPrimordia (static GLFW)
./package.sh    # => dist/TerraPrimordia-vX.Y.Z-windows-x64.zip and dist/TerraPrimordia-vX.Y.Z-linux-x64.tar.gz
```

## From Windows with MSYS2 (MinGW64)
```sh
pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-cmake mingw-w64-x86_64-glfw make
cmake -S terra -B build -G "MinGW Makefiles"
cmake --build build
```

## From Windows with Visual Studio + vcpkg
```sh
vcpkg install glfw3
cmake -S terra -B build -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake
cmake --build build --config Release
```

## Developer options
```
--seed N  --time H  --size W H  --pos X Z  --look YAW PITCH  --fly HEIGHT
--frames N --screenshot file.bmp      (render N frames, save a capture and quit)
--biome 0..8   --site   --sitetype N   --dive   --menu   --preset 0..3   --audio
--peek TYPE --fov F                    (frame the nearest animal of that type)
--map file.bmp [SIZE_M]                (top-down overview of the world, then quit)
--worldhash                            (hash of the static content around the start)
--model plant|species|creature ID [--detail 0..2] [--yaw DEG]   (asset preview)
```
terra/tools/shots.sh renders a fixed set of viewpoints for visual regression checks.
