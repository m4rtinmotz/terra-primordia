#!/usr/bin/env bash
# Build the release binaries of Terra Primordia:
#   build-win/TerraPrimordia.exe   Windows x64, fully static (mingw-w64 cross-compile)
#   build-linux/TerraPrimordia     Linux x64, GLFW + libstdc++ linked statically
# Third-party GLFW 3.4 is cloned once into ../deps/glfw-src and built per platform into ../deps
# (git-ignored, rebuilt automatically when missing).
# Requirements (Debian/Ubuntu):
#   sudo apt install build-essential cmake git zip mingw-w64 \
#        libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libxkbcommon-dev \
#        libwayland-dev wayland-protocols
# Usage: ./build.sh [win|linux]   (default: both)
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
DEPS="${DEPS:-$(cd "$HERE/.." && pwd)/deps}"
TARGETS="${1:-win linux}"
JOBS="$(nproc)"
mkdir -p "$DEPS"
[ -d "$DEPS/glfw-src" ] || git clone --depth 1 --branch 3.4 https://github.com/glfw/glfw.git "$DEPS/glfw-src"

glfw() {  # glfw <name> [extra cmake args...]: static GLFW install into $DEPS/glfw-<name>
  local name="$1"; shift
  [ -f "$DEPS/glfw-$name/lib/libglfw3.a" ] && return 0
  cmake -S "$DEPS/glfw-src" -B "$DEPS/glfw-build-$name" -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF \
    -DGLFW_BUILD_EXAMPLES=OFF -DGLFW_BUILD_TESTS=OFF -DGLFW_BUILD_DOCS=OFF \
    -DCMAKE_INSTALL_PREFIX="$DEPS/glfw-$name" -DCMAKE_INSTALL_LIBDIR=lib "$@"
  cmake --build "$DEPS/glfw-build-$name" -j"$JOBS"
  cmake --install "$DEPS/glfw-build-$name"
}

for t in $TARGETS; do
  case "$t" in
    win)
      glfw win -DCMAKE_TOOLCHAIN_FILE="$HERE/cmake/mingw-toolchain.cmake"
      cmake -S "$HERE" -B "$HERE/build-win" -DCMAKE_TOOLCHAIN_FILE="$HERE/cmake/mingw-toolchain.cmake" \
        -DGLFW_ROOT="$DEPS/glfw-win" -DCMAKE_BUILD_TYPE=Release
      cmake --build "$HERE/build-win" -j"$JOBS"
      echo "OK: build-win/TerraPrimordia.exe" ;;
    linux)
      glfw linux -DCMAKE_POSITION_INDEPENDENT_CODE=ON
      cmake -S "$HERE" -B "$HERE/build-linux" -DGLFW_ROOT="$DEPS/glfw-linux" -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
      cmake --build "$HERE/build-linux" -j"$JOBS"
      echo "OK: build-linux/TerraPrimordia" ;;
    *) echo "unknown target: $t (use win or linux)"; exit 1 ;;
  esac
done
