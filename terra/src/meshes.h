#pragma once
#include <vector>
#include <map>
#include "mathx.h"

// Vertex for static vegetation / props
struct Vtx {
  float px, py, pz;
  float nx, ny, nz;
  float r, g, b;
  float flex;  // 0 = rigid (base), 1 = sways fully with wind
};

// Wood thinner than this (mesh units, before the instance scale) is walked through: twigs, stems, reeds.
constexpr float SOLID_MIN_R = 0.06f;

struct MeshData {
  std::vector<Vtx> v;
  std::vector<uint32_t> idx;
  // Per vertex: part of a solid the body collides with (trunks, branches, roots: wood at least SOLID_MIN_R thick).
  // Triangles whose three vertices are solid go into the collision mesh; foliage never is.
  std::vector<uint8_t> solid;
  bool solidOn = false;  // vertices added now are solid (SolidScope; the tube builders set it by thickness)
  uint32_t add(vec3 p, vec3 n, vec3 c, float flex) {
    v.push_back({p.x, p.y, p.z, n.x, n.y, n.z, c.x, c.y, c.z, flex});
    solid.push_back(solidOn ? 1 : 0);
    return (uint32_t)v.size() - 1;
  }
  void tri(uint32_t a, uint32_t b, uint32_t c) { idx.push_back(a); idx.push_back(b); idx.push_back(c); }
  // Flat-shaded triangle with its own vertices
  void flatTri(vec3 a, vec3 b, vec3 c, vec3 col, float fa, float fb, float fc) {
    vec3 n = normalize(cross(b - a, c - a));
    tri(add(a, n, col, fa), add(b, n, col, fb), add(c, n, col, fc));
  }
  // Triangle whose normals are biased upward (soft foliage look)
  // Leaf triangle with a soft, upward-biased normal for its upper side. The stored normal belongs to the
  // triangle's front (winding) side: the shader flips it on back faces, so the underside of a leaf always gets
  // the downward normal (dimmer, lit only through the leaf), whichever way the triangle is wound.
  void softTri(vec3 a, vec3 b, vec3 c, vec3 col, float fa, float fb, float fc, float up = 0.8f) {
    vec3 g = normalize(cross(b - a, c - a));
    vec3 n = normalize((g.y < 0 ? -g : g) + vec3(0, up, 0));
    if (g.y < 0) n = -n;
    tri(add(a, n, col, fa), add(b, n, col, fb), add(c, n, col, fc));
  }
};

// Marks everything added in its lifetime as solid (custom trunks, roots, rigid parts of a swaying plant).
struct SolidScope {
  MeshData& m;
  bool prev;
  explicit SolidScope(MeshData& mesh, bool on = true) : m(mesh), prev(mesh.solidOn) { m.solidOn = on; }
  ~SolidScope() { m.solidOn = prev; }
};

// Icosphere helper (indexed unit sphere)
struct IcoSphere {
  std::vector<vec3> verts;
  std::vector<uint32_t> faces;
  explicit IcoSphere(int subdiv);
};

// Vegetation species identifiers
enum Species {
  SP_CONIFER_A, SP_CONIFER_B, SP_BROADLEAF_A, SP_BROADLEAF_B, SP_ARAUCARIA,
  SP_TREEFERN_A, SP_TREEFERN_B, SP_CYCAD, SP_BUSH_A, SP_BUSH_B, SP_FERN,
  SP_HORSETAIL, SP_ROCK_A, SP_ROCK_B, SP_LOG, SP_FLOWER_A, SP_FLOWER_B, SP_FLOWER_C,
  SP_DEADTREE, SP_GRASS, SP_COUNT
};

struct SpeciesInfo {
  const char* name;
  float drawDist;    // max render distance
  float lodDist;     // distance where LOD1 kicks in
  bool castShadow;
  float trunkRadius;  // trunk / footprint radius at scale 1 (0 = none): placement only (collisions use the mesh)
  float boundRadius;    // approx bounding radius at scale 1
  float boundHeight;
};
extern const SpeciesInfo SPECIES[SP_COUNT];

// Build mesh for a species. detail: 0 = full, 1 = low, 2 = very low (far)
MeshData buildSpecies(int sp, int detail, uint32_t seed);
