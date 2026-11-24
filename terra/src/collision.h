#pragma once
// Collision against real geometry: a triangle soup with a 2D grid (x, z) for fast local queries.
// The body is an upright cylinder (feet, height, radius): triangles that are not walkable push it out sideways
// within the slab above a step height; walkable triangles carry it (rays down); anything above stops a jump.
// Used for the sites (their rigid triangles, foliage excluded) and the vegetation and props (one mesh per species,
// placed with a yaw and a uniform scale: the wood of trees and shrubs, rocks, logs, mounds...).
#include <cstdint>
#include <memory>
#include <vector>
#include "mathx.h"
#include "meshes.h"

struct CollisionMesh {
  std::vector<vec3> v;        // 3 vertices per triangle
  std::vector<vec3> n;        // unit normal per triangle
  vec3 mn{0}, mx{0};          // bounds
  float reach = 0;            // largest horizontal distance of a vertex from the origin
  float cell = 2.0f;
  int gx = 0, gz = 0;
  std::vector<uint32_t> start, items;  // grid cells (x fastest) -> triangle ids
  bool empty() const { return n.empty(); }
};

// Solid triangles of a mesh: those tagged solid (wood: trunks, branches, roots) and, with rigidAll, every triangle
// that does not sway (flex 0: rocks, logs, buildings). Foliage and tiny triangles are left out.
std::shared_ptr<CollisionMesh> buildCollisionMesh(const MeshData& m, float cell, bool rigidAll);

struct Body {
  vec3 feet;           // in the mesh frame
  float height, radius, step;
  float reach;         // supports are looked for up to this far above the feet (>= step)
};
struct Contact {
  float support = -1e9f;  // highest walkable surface under the body, at most a step above the feet
  float ceiling = 1e9f;   // lowest surface above the step height over the body's axis
};
// Pushes the body out of the mesh sideways (moves b.feet.x/z) and gathers support and ceiling.
void collideMesh(const CollisionMesh& m, Body& b, Contact& c);
