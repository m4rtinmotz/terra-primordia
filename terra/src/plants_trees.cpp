// v3 signature trees (two per biome).
// STUB: placeholder geometry until the real builders land.
#include "plants_biome.h"

namespace {
void placeholder(MeshData& m, float h, vec3 c) {
  vec3 a(-0.3f, 0, -0.3f), b(0.3f, 0, -0.3f), d(0, 0, 0.4f), t(0, h, 0);
  m.flatTri(a, b, t, c, 0, 0, 0); m.flatTri(b, d, t, c, 0, 0, 0); m.flatTri(d, a, t, c, 0, 0, 0);
}
}  // namespace

void buildGinkgo(MeshData& m, Rng& r, int detail) { (void)r; (void)detail; placeholder(m, 3.0f, vec3(0.8f, 0.2f, 0.8f)); }
void buildBaobab(MeshData& m, Rng& r, int detail) { (void)r; (void)detail; placeholder(m, 3.0f, vec3(0.8f, 0.2f, 0.8f)); }
void buildScaleTree(MeshData& m, Rng& r, int detail) { (void)r; (void)detail; placeholder(m, 3.0f, vec3(0.8f, 0.2f, 0.8f)); }
void buildDragonTree(MeshData& m, Rng& r, int detail) { (void)r; (void)detail; placeholder(m, 3.0f, vec3(0.8f, 0.2f, 0.8f)); }
void buildBirch(MeshData& m, Rng& r, int detail) { (void)r; (void)detail; placeholder(m, 3.0f, vec3(0.8f, 0.2f, 0.8f)); }
void buildLarch(MeshData& m, Rng& r, int detail) { (void)r; (void)detail; placeholder(m, 3.0f, vec3(0.8f, 0.2f, 0.8f)); }
void buildStonePine(MeshData& m, Rng& r, int detail) { (void)r; (void)detail; placeholder(m, 3.0f, vec3(0.8f, 0.2f, 0.8f)); }
