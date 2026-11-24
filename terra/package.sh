#!/usr/bin/env bash
# Package the player archives for a release (build both presets first, see CLAUDE.md):
#   dist/TerraPrimordia-vX.Y.Z-windows-x64.zip     TerraPrimordia.exe + README.txt (CRLF)
#   dist/TerraPrimordia-vX.Y.Z-linux-x64.tar.gz    TerraPrimordia + README.txt
# The game is closed source: archives contain ONLY what a player needs (executable + README).
# Never add source code, build scripts, CMake files, third-party sources or other dev files.
# The version comes from project(... VERSION x.y.z) in CMakeLists.txt.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
VER="v$(sed -n 's/^project(TerraPrimordia VERSION \([0-9.]*\).*/\1/p' "$HERE/CMakeLists.txt")"
[ "$VER" != "v" ] || { echo "version not found in CMakeLists.txt"; exit 1; }
OUT="$HERE/dist"
rm -rf "$OUT" && mkdir -p "$OUT"

# Guard: the binaries must have been built from this version (TERRA_VERSION is a NUL-delimited string in them)
for b in build-linux/TerraPrimordia build-win/TerraPrimordia.exe; do
  grep -aqP "\x00${VER#v}\x00" "$HERE/$b" || { echo "ERROR: $b is not a $VER build: rebuild with the presets"; exit 1; }
done

# README.txt = common text with the platform-specific "running the game" section inserted
# Oldest glibc the Linux binary accepts (highest GLIBC_x.y symbol version it references)
GLIBC="$(objdump -T "$HERE/build-linux/TerraPrimordia" | grep -o 'GLIBC_[0-9.]*' | sort -V | tail -1 | cut -d_ -f2)"
readme() {  # readme <platform-section-file> <dest>
  sed -e "/@RUNNING@/{r $1" -e 'd}' "$HERE/packaging/README.txt" \
    | sed -e "s/@VERSION@/$VER/" -e "s/@GLIBC@/$GLIBC/" > "$2"
}

# Windows
W="TerraPrimordia-$VER-windows-x64"
mkdir -p "$OUT/$W"
cp "$HERE/build-win/TerraPrimordia.exe" "$OUT/$W/"
x86_64-w64-mingw32-strip "$OUT/$W/TerraPrimordia.exe"
readme "$HERE/packaging/running-windows.txt" "$OUT/$W/README.txt.lf"
sed 's/$/\r/' "$OUT/$W/README.txt.lf" > "$OUT/$W/README.txt" && rm "$OUT/$W/README.txt.lf"
(cd "$OUT" && zip -q -r -9 "$W.zip" "$W")

# Linux
L="TerraPrimordia-$VER-linux-x64"
mkdir -p "$OUT/$L"
install -m 755 "$HERE/build-linux/TerraPrimordia" "$OUT/$L/"
strip "$OUT/$L/TerraPrimordia"
readme "$HERE/packaging/running-linux.txt" "$OUT/$L/README.txt"
(cd "$OUT" && tar -czf "$L.tar.gz" --owner=0 --group=0 "$L")

# Guard: nothing but the executable and the README may ship
for a in "$OUT/$W.zip" "$OUT/$L.tar.gz"; do
  case "$a" in *.zip) list=$(unzip -Z1 "$a") ;; *) list=$(tar -tzf "$a") ;; esac
  bad=$(echo "$list" | grep -vE '/$|/(TerraPrimordia(\.exe)?|README\.txt)$' || true)
  [ -z "$bad" ] || { echo "ERROR: unexpected files in $a:"; echo "$bad"; exit 1; }
done
ls -la "$OUT"/*.zip "$OUT"/*.tar.gz
