#!/usr/bin/env bash
# Assemble dist/TerraPrimordia.zip : game folder (exe + README) with the source code in a sub-folder.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="$HERE/dist"
rm -rf "$OUT" && mkdir -p "$OUT/TerraPrimordia/source"
cp "$HERE/build-win/TerraPrimordia.exe" "$OUT/TerraPrimordia/"
x86_64-w64-mingw32-strip "$OUT/TerraPrimordia/TerraPrimordia.exe"
sed 's/$/\r/' "$HERE/README.txt" > "$OUT/TerraPrimordia/README.txt"
cp -r "$HERE/src" "$HERE/cmake" "$HERE/CMakeLists.txt" "$HERE/build.sh" "$HERE/package.sh" "$OUT/TerraPrimordia/source/"
sed 's/$/\r/' "$HERE/BUILDING.txt" > "$OUT/TerraPrimordia/source/BUILDING.txt"
(cd "$OUT" && zip -q -r -9 TerraPrimordia.zip TerraPrimordia)
ls -la "$OUT/TerraPrimordia.zip"
