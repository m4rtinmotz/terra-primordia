// v3 ground cover and landmark props.
// STUB: placeholder geometry until the real builders land.
#include "plants_biome.h"

namespace {
void placeholder(MeshData& m, float h, vec3 c) {
  vec3 a(-0.3f, 0, -0.3f), b(0.3f, 0, -0.3f), d(0, 0, 0.4f), t(0, h, 0);
  m.flatTri(a, b, t, c, 0, 0, 0); m.flatTri(b, d, t, c, 0, 0, 0); m.flatTri(d, a, t, c, 0, 0, 0);
}
}  // namespace

void buildBeachGrass(MeshData& m, Rng& r, int detail) { (void)r; (void)detail; placeholder(m, 3.0f, vec3(0.8f, 0.2f, 0.8f)); }
void buildDriftwood(MeshData& m, Rng& r, int detail) { (void)r; (void)detail; placeholder(m, 3.0f, vec3(0.8f, 0.2f, 0.8f)); }
void buildAlpineFlowers(MeshData& m, Rng& r, int detail) { (void)r; (void)detail; placeholder(m, 3.0f, vec3(0.8f, 0.2f, 0.8f)); }
void buildTermiteMound(MeshData& m, Rng& r, int detail) { (void)r; (void)detail; placeholder(m, 3.0f, vec3(0.8f, 0.2f, 0.8f)); }
void buildHoodoo(MeshData& m, Rng& r, int detail) { (void)r; (void)detail; placeholder(m, 3.0f, vec3(0.8f, 0.2f, 0.8f)); }
void buildSeaStack(MeshData& m, Rng& r, int detail) { (void)r; (void)detail; placeholder(m, 3.0f, vec3(0.8f, 0.2f, 0.8f)); }
void buildErratic(MeshData& m, Rng& r, int detail) { (void)r; (void)detail; placeholder(m, 3.0f, vec3(0.8f, 0.2f, 0.8f)); }
void buildKopje(MeshData& m, Rng& r, int detail) { (void)r; (void)detail; placeholder(m, 3.0f, vec3(0.8f, 0.2f, 0.8f)); }
void buildSeaweed(MeshData& m, Rng& r, int detail) { (void)r; (void)detail; placeholder(m, 3.0f, vec3(0.8f, 0.2f, 0.8f)); }
void buildCoral(MeshData& m, Rng& r, int detail) { (void)r; (void)detail; placeholder(m, 3.0f, vec3(0.8f, 0.2f, 0.8f)); }
