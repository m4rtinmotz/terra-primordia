#!/usr/bin/env bash
# Reusable visual regression shots: renders a fixed set of viewpoints (seed 42) headlessly and
# writes PNGs to OUT (default: build-linux/shots). Needs Xvfb on :99 and ImageMagick.
#   tools/shots.sh [OUT] [filter]     e.g. tools/shots.sh /tmp/shots mount
set -uo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${1:-$HERE/build-linux/shots}"; FILTER="${2:-}"
BIN="$HERE/build-linux/TerraPrimordia"
mkdir -p "$OUT"
pgrep -x Xvfb >/dev/null || { Xvfb :99 -ac -screen 0 1600x900x24 >/dev/null 2>&1 & sleep 2; }
# name | arguments (seed 42 is added)
VIEWS=(
  "start_ground|--time 10"
  "start_air|--time 10 --fly 120 --look 0 -12"
  "plains_ground|--biome 0 --time 10"
  "plains_air|--biome 0 --time 10 --fly 150 --look 30 -10"
  "forest_ground|--biome 1 --time 10"
  "forest_air|--biome 1 --time 10 --fly 150 --look 30 -10"
  "jungle_air|--biome 2 --time 10 --fly 150 --look 30 -10"
  "taiga_air|--biome 3 --time 10 --fly 150 --look 30 -10"
  "savanna_air|--biome 4 --time 16 --fly 150 --look 30 -10"
  "marsh_top|--pos -1060 2640 --time 12 --fly 60 --look 0 -35"
  "marsh_ground|--biome 5 --time 12"
  "desert_air|--biome 6 --time 15 --fly 150 --look 30 -10"
  "tundra_air|--biome 7 --time 11 --fly 150 --look 30 -10"
  "mount_ground|--biome 8 --time 11 --look 270 5"
  "mount_air|--biome 8 --time 11 --fly 250 --look 270 -12"
  "mount_far|--biome 8 --time 11 --fly 600 --look 200 -15"
  "site|--site --time 10"
  "sea_dive|--time 12 --dive"
  "sunset|--biome 0 --time 17.9 --fly 80 --look 270 -5"
)
run() {
  local name="$1" args="$2"
  DISPLAY=:99 timeout 120 "$BIN" --seed 42 --size 960 540 --frames 40 $args --screenshot "$OUT/$name.bmp" \
    > "$OUT/$name.log" 2>&1 && convert "$OUT/$name.bmp" "$OUT/$name.png" && rm -f "$OUT/$name.bmp"
  grep -h "test screenshot" "$OUT/$name.log" | sed "s|.*: ok|$name: ok|"
}
N=0
for v in "${VIEWS[@]}"; do
  name="${v%%|*}"; args="${v#*|}"
  [[ -n "$FILTER" && "$name" != *"$FILTER"* ]] && continue
  run "$name" "$args" &
  N=$((N+1)); (( N % 3 == 0 )) && wait
done
wait
