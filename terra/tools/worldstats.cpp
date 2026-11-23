// Dev tool: biome shares and relief statistics of a world (no GL). Build and run from terra/:
//   g++ -O2 -std=c++17 -ffp-contract=off -Isrc tools/worldstats.cpp src/worldgen.cpp src/structures.cpp src/meshes.cpp \
//       -o build-linux/worldstats -lpthread && build-linux/worldstats [SEED] [HALF_SIZE_M]
#include "worldgen.h"
#include <cstdio>
#include <cstdlib>
int main(int argc, char** argv) {
  WorldGen g; g.init(argc > 1 ? atoi(argv[1]) : 42);
  double R = argc > 2 ? atof(argv[2]) : 40000; int N = 400;
  double cnt[BI_COUNT] = {0}; int land = 0, tot = 0, high = 0; double hsum = 0; float hmax = -1e9;
  int riv = 0;
  for (int j = 0; j < N; j++) for (int i = 0; i < N; i++) {
    double x = -R + 2 * R * (i + 0.5) / N, z = -R + 2 * R * (j + 0.5) / N;
    float w[BI_COUNT]; g.biomeWeights(x, z, w); float r = 0;
    float h = g.baseHeight(x, z, w, &r); tot++;
    if (h < WATER_LEVEL) continue;
    land++; hsum += h; if (h > hmax) hmax = h; if (h > 100) high++; if (r > 0.5f) riv++;
    for (int b = 0; b < BI_COUNT; b++) cnt[b] += w[b];
  }
  printf("land %.1f%%  mean h %.0f  max %.0f  >100m %.1f%% rivers(on land) %.1f%%\n", 100.0 * land / tot, hsum / land, hmax, 100.0 * high / land, 100.0*riv/land);
  for (int b = 0; b < BI_COUNT; b++) printf("  %-16s %5.1f%%\n", BIOME_NAMES[b], 100.0 * cnt[b] / land);
}
