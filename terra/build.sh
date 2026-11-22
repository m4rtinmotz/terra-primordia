#!/usr/bin/env bash
# Build Terra Primordia for Windows (static .exe via mingw-w64) and Linux, then package the ZIP.
# Requirements (Debian/Ubuntu): sudo apt install build-essential cmake git zip mingw-w64 libglfw3-dev
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
DEPS="${DEPS:-$(cd "$HERE/.." && pwd)/deps}"
mkdir -p "$DEPS"

# 1) GLFW 3.4, static, for Windows
if [ ! -f "$DEPS/glfw-win/lib/libglfw3.a" ]; then
  [ -d "$DEPS/glfw-src" ] || git clone --depth 1 --branch 3.4 https://github.com/glfw/glfw.git "$DEPS/glfw-src"
  cmake -S "$DEPS/glfw-src" -B "$DEPS/glfw-build-win" -DCMAKE_TOOLCHAIN_FILE="$HERE/cmake/mingw-toolchain.cmake" \
    -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF -DGLFW_BUILD_EXAMPLES=OFF -DGLFW_BUILD_TESTS=OFF \
    -DGLFW_BUILD_DOCS=OFF -DCMAKE_INSTALL_PREFIX="$DEPS/glfw-win"
  cmake --build "$DEPS/glfw-build-win" -j"$(nproc)"
  cmake --install "$DEPS/glfw-build-win"
fi

# 2) Windows build
cmake -S "$HERE" -B "$HERE/build-win" -DCMAKE_TOOLCHAIN_FILE="$HERE/cmake/mingw-toolchain.cmake" \
  -DGLFW_ROOT="$DEPS/glfw-win" -DCMAKE_BUILD_TYPE=Release
cmake --build "$HERE/build-win" -j"$(nproc)"
x86_64-w64-mingw32-strip "$HERE/build-win/TerraPrimordia.exe"

# 3) Linux build (uses the system GLFW package)
cmake -S "$HERE" -B "$HERE/build-linux" -DCMAKE_BUILD_TYPE=Release
cmake --build "$HERE/build-linux" -j"$(nproc)"
echo "OK: build-win/TerraPrimordia.exe and build-linux/TerraPrimordia"
