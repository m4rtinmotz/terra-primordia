#!/usr/bin/env bash
# Build the static GLFW 3.4 the game links against (needed once, before the CMake presets):
#   ../deps/glfw-linux and ../deps/glfw-win   (git-ignored; GLFW is cloned into ../deps/glfw-src)
# Requirements (Debian/Ubuntu):
#   sudo apt install build-essential cmake git zip pkg-config mingw-w64 \
#        libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libxkbcommon-dev \
#        libwayland-dev wayland-protocols
# Usage: ./glfw.sh [win|linux]   (default: both; skips what is already built)
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
DEPS="$(cd "$HERE/.." && pwd)/deps"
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

for t in ${1:-win linux}; do
  case "$t" in
    win)   glfw win -DCMAKE_TOOLCHAIN_FILE="$HERE/cmake/mingw-toolchain.cmake" ;;
    linux) glfw linux -DCMAKE_POSITION_INDEPENDENT_CODE=ON ;;
    *) echo "unknown target: $t (use win or linux)"; exit 1 ;;
  esac
done
echo "OK: GLFW in $DEPS"
