# Building Terra Primordia

Developer notes, never shipped to players. The full dev environment (headless renders, tools, release
procedure) is in `CLAUDE.md`.

## Linux (Debian/Ubuntu): Windows x64 .exe and Linux x64 binary
```sh
sudo apt install build-essential cmake git zip pkg-config mingw-w64 \
     libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libxkbcommon-dev \
     libwayland-dev wayland-protocols
cd terra
./glfw.sh                        # once: static GLFW into ../deps
cmake --workflow --preset win    # build-win/TerraPrimordia.exe (static)
cmake --workflow --preset linux  # build-linux/TerraPrimordia (static GLFW)
cmake --workflow --preset release-win     # same, then dist/TerraPrimordia-vX.Y.Z-windows-x64.zip
cmake --workflow --preset release-linux   # same, then dist/TerraPrimordia-vX.Y.Z-linux-x64.tar.gz
```
The presets need CMake 3.25 or newer (the project itself only needs 3.16). Dev tools (sound levels, biome
shares) are extra targets: `cmake --build build-linux --target audiolevels worldstats`.

## Windows with MSYS2 (MinGW64)
Not covered by the presets and not tested recently: it links the system GLFW (`find_package`) instead of the
static build used for releases.
```sh
pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-cmake mingw-w64-x86_64-glfw make
cmake -S terra -B build -G "MinGW Makefiles"
cmake --build build
```

## Windows with Visual Studio and vcpkg
```sh
vcpkg install glfw3
cmake -S terra -B build -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake
cmake --build build --config Release
```
