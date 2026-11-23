#!/usr/bin/env bash
# Reusable visual regression shots: renders a fixed set of viewpoints (seed 42) headlessly and
# writes PNGs to OUT (default: build-linux/shots). Needs Xvfb on :99 and ImageMagick.
#   tools/shots.sh [OUT] [filter]     e.g. tools/shots.sh /tmp/shots mount
set -uo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${1:-$HERE/build-linux/shots}"; FILTER="${2:-}"
BIN="$HERE/build-linux/TerraPrimordia"
# WSL2: render on the GPU through Mesa's d3d12 driver (still headless under Xvfb, no window on the
# Windows desktop). GPU=0 forces llvmpipe. Prefers the NVIDIA adapter over an integrated GPU.
if [[ "${GPU:-1}" != 0 && -e /dev/dxg ]]; then
  export TERRA_X11=1 GALLIUM_DRIVER=d3d12 MESA_D3D12_DEFAULT_ADAPTER_NAME="${MESA_D3D12_DEFAULT_ADAPTER_NAME:-NVIDIA}"
  JOBS="${JOBS:-6}"
fi
JOBS="${JOBS:-3}"   # parallel renders (llvmpipe is CPU heavy)
mkdir -p "$OUT"
pgrep -x Xvfb >/dev/null || { Xvfb :99 -ac -screen 0 1600x900x24 >/dev/null 2>&1 & sleep 2; }
# name | arguments (seed 42 is added)
VIEWS=(
  "start_ground|--time 10"
  "start_air|--time 10 --fly 120 --look 0 -12"
  "plains_ground|--biome 0 --time 10"
  "plains_air|--biome 0 --time 10 --fly 150 --look 30 -10"
  "forest_ground|--biome 1 --time 10 --look 60 2"
  "forest_air|--biome 1 --time 10 --fly 150 --look 30 -10"
  "jungle_ground|--biome 2 --time 10 --look 300 2"
  "jungle_air|--biome 2 --time 10 --fly 150 --look 30 -10"
  "taiga_air|--biome 3 --time 10 --fly 150 --look 30 -10"
  "savanna_air|--biome 4 --time 16 --fly 150 --look 30 -10"
  "marsh_ground|--biome 5 --time 12"
  "marsh_top|--biome 5 --time 12 --fly 60 --look 0 -35"
  "desert_air|--biome 6 --time 15 --fly 150 --look 30 -10"
  "tundra_air|--biome 7 --time 11 --fly 150 --look 30 -10"
  "snow_ground|--frozen --time 11 --look 210 3"
  "snow_air|--biome 8 --time 11 --fly 150 --look 30 -10"
  "snow_lake|--frozen --time 11 --look 30 -4"
  "snow_dusk|--frozen --time 17.6 --look 120 3"
  "highland_far|--biome 1 --time 11 --fly 40 --look 120 2"
  "flight_high|--time 11 --fly 700 --look 270 -14"
  "sea_high|--biome 5 --time 11 --fly 600 --look 200 -35"
  "beach|--sitetype 26 --siteview 16 --time 10"
  "sea_dive|--time 12 --dive"
  "deep_sea|--pos 36000 10000 --time 12 --dive 30 --look 90 -10"
  "site|--site --time 10"
  "sunset|--biome 0 --time 17.9 --fly 80 --look 270 -5"
  "rain_ground|--biome 1 --time 11 --look 60 2 --weather 0.95"
  "overcast_air|--biome 0 --time 14 --fly 150 --look 30 -10 --weather 0.65"
  "snow_storm|--frozen --time 11 --look 210 3 --weather 1"
)
run() {
  local name="$1" args="$2"
  [[ "$args" != *--weather* ]] && args="$args --weather 0.4"  # fair weather unless the view sets it
  DISPLAY=:99 timeout 120 "$BIN" --seed 42 --size 960 540 --frames 40 $args --screenshot "$OUT/$name.bmp" \
    > "$OUT/$name.log" 2>&1 && convert "$OUT/$name.bmp" "$OUT/$name.png" && rm -f "$OUT/$name.bmp"
  grep -h "test screenshot" "$OUT/$name.log" | sed "s|.*: ok|$name: ok|"
}
N=0
for v in "${VIEWS[@]}"; do
  name="${v%%|*}"; args="${v#*|}"
  [[ -n "$FILTER" && "$name" != *"$FILTER"* ]] && continue
  run "$name" "$args" &
  N=$((N+1)); (( N % JOBS == 0 )) && wait
done
wait
