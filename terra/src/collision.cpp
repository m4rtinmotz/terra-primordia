#include "collision.h"
#include <algorithm>
#include <cmath>

std::shared_ptr<CollisionMesh> buildCollisionMesh(const MeshData& m, float cell, bool rigidAll) {
  auto out = std::make_shared<CollisionMesh>();
  CollisionMesh& c = *out;
  for (size_t i = 0; i + 2 < m.idx.size(); i += 3) {
    uint32_t ia = m.idx[i], ib = m.idx[i + 1], id = m.idx[i + 2];
    const Vtx& a = m.v[ia];
    const Vtx& b = m.v[ib];
    const Vtx& d = m.v[id];
    bool wood = m.solid[ia] && m.solid[ib] && m.solid[id];
    bool rigid = rigidAll && a.flex <= 1e-4f && b.flex <= 1e-4f && d.flex <= 1e-4f;  // sways in the wind: foliage
    if (!wood && !rigid) continue;
    vec3 pa(a.px, a.py, a.pz), pb(b.px, b.py, b.pz), pd(d.px, d.py, d.pz);
    vec3 cr = cross(pb - pa, pd - pa);
    float len = length(cr);
    if (len < 0.004f) continue;  // smaller than ~5 cm: pebbles, petals
    c.v.insert(c.v.end(), {pa, pb, pd});
    c.n.push_back(cr / len);
  }
  if (c.empty()) return out;
  c.mn = c.mx = c.v[0];
  for (const vec3& p : c.v) {
    c.reach = std::max(c.reach, std::sqrt(p.x * p.x + p.z * p.z));
    c.mn = vec3(std::min(c.mn.x, p.x), std::min(c.mn.y, p.y), std::min(c.mn.z, p.z));
    c.mx = vec3(std::max(c.mx.x, p.x), std::max(c.mx.y, p.y), std::max(c.mx.z, p.z));
  }
  c.cell = std::max(cell, std::max(c.mx.x - c.mn.x, c.mx.z - c.mn.z) / 256.0f);
  c.gx = std::max(1, (int)std::ceil((c.mx.x - c.mn.x) / c.cell));
  c.gz = std::max(1, (int)std::ceil((c.mx.z - c.mn.z) / c.cell));
  auto range = [&](size_t t, int& i0, int& i1, int& j0, int& j1) {
    const vec3* p = &c.v[t * 3];
    float x0 = std::min(p[0].x, std::min(p[1].x, p[2].x)), x1 = std::max(p[0].x, std::max(p[1].x, p[2].x));
    float z0 = std::min(p[0].z, std::min(p[1].z, p[2].z)), z1 = std::max(p[0].z, std::max(p[1].z, p[2].z));
    i0 = std::clamp((int)((x0 - c.mn.x) / c.cell), 0, c.gx - 1);
    i1 = std::clamp((int)((x1 - c.mn.x) / c.cell), 0, c.gx - 1);
    j0 = std::clamp((int)((z0 - c.mn.z) / c.cell), 0, c.gz - 1);
    j1 = std::clamp((int)((z1 - c.mn.z) / c.cell), 0, c.gz - 1);
  };
  c.start.assign((size_t)c.gx * c.gz + 1, 0);
  for (size_t t = 0; t < c.n.size(); t++) {
    int i0, i1, j0, j1;
    range(t, i0, i1, j0, j1);
    for (int j = j0; j <= j1; j++)
      for (int i = i0; i <= i1; i++) c.start[(size_t)j * c.gx + i + 1]++;
  }
  for (size_t k = 1; k < c.start.size(); k++) c.start[k] += c.start[k - 1];
  c.items.resize(c.start.back());
  std::vector<uint32_t> fill(c.start.begin(), c.start.end() - 1);
  for (size_t t = 0; t < c.n.size(); t++) {
    int i0, i1, j0, j1;
    range(t, i0, i1, j0, j1);
    for (int j = j0; j <= j1; j++)
      for (int i = i0; i <= i1; i++) c.items[fill[(size_t)j * c.gx + i]++] = (uint32_t)t;
  }
  return out;
}

namespace {

// Triangle clipped to the slab lo <= y <= hi, projected on (x, z). Returns the vertex count (0: misses the slab).
int clipSlab(const vec3* t, float lo, float hi, vec2* out) {
  vec3 a[5], b[5];
  int na = 3, nb = 0;
  for (int i = 0; i < 3; i++) a[i] = t[i];
  auto clip = [](const vec3* in, int n, vec3* res, float h, float sgn) {  // keeps sgn * (y - h) >= 0
    int k = 0;
    for (int i = 0; i < n; i++) {
      const vec3& p = in[i];
      const vec3& q = in[(i + 1) % n];
      float dp = sgn * (p.y - h), dq = sgn * (q.y - h);
      if (dp >= 0) res[k++] = p;
      if ((dp >= 0) != (dq >= 0) && k < 5) res[k++] = p + (q - p) * (dp / (dp - dq));
    }
    return k;
  };
  nb = clip(a, na, b, lo, 1.0f);
  if (nb == 0) return 0;
  na = clip(b, nb, a, hi, -1.0f);
  for (int i = 0; i < na; i++) out[i] = vec2(a[i].x, a[i].z);
  return na;
}

float cross2(vec2 a, vec2 b) { return a.x * b.y - a.y * b.x; }

// Pushes point p out of the 2D polygon (convex) to at least radius r; nh: the face's horizontal normal.
bool pushOut(const vec2* poly, int n, vec2& p, float r, vec2 nh) {
  float area = 0;
  for (int i = 0; i < n; i++) area += cross2(poly[i], poly[(i + 1) % n]);
  bool inside = std::fabs(area) > 1e-6f;
  float best = 1e30f;
  vec2 bq = p;
  for (int i = 0; i < n; i++) {
    vec2 a = poly[i], b = poly[(i + 1) % n], e = b - a;
    if (inside && area * cross2(e, p - a) < 0) inside = false;
    float l2 = dot(e, e);
    float t = l2 > 1e-12f ? std::clamp(dot(p - a, e) / l2, 0.0f, 1.0f) : 0.0f;
    vec2 q = a + e * t, d = p - q;
    float d2 = dot(d, d);
    if (d2 < best) { best = d2; bq = q; }
  }
  if (inside) {
    // the axis runs through the face: leave along its normal, across the rest of the polygon, plus the radius
    float exit = 1e30f;
    for (int i = 0; i < n; i++) {
      vec2 a = poly[i], e = poly[(i + 1) % n] - a;
      vec2 out = area > 0 ? vec2(e.y, -e.x) : vec2(-e.y, e.x);
      float den = dot(out, nh);
      if (den > 1e-6f) exit = std::min(exit, dot(out, a - p) / den);
    }
    if (exit > 1e29f) return false;
    p = p + nh * (exit + r);
    return true;
  }
  float d = std::sqrt(best);
  if (d >= r) return false;
  vec2 dir = d > 1e-5f ? (p - bq) * (1.0f / d) : nh;
  p = bq + dir * r;
  return true;
}

// Height of the triangle plane over (x, z), if (x, z) is inside the triangle's footprint.
bool heightAt(const vec3* t, float x, float z, float& y) {
  float x0 = t[1].x - t[0].x, z0 = t[1].z - t[0].z, x1 = t[2].x - t[0].x, z1 = t[2].z - t[0].z;
  float den = x0 * z1 - x1 * z0;
  if (std::fabs(den) < 1e-7f) return false;
  float px = x - t[0].x, pz = z - t[0].z;
  float u = (px * z1 - x1 * pz) / den, v = (x0 * pz - px * z0) / den;
  if (u < -1e-4f || v < -1e-4f || u + v > 1.0001f) return false;
  y = t[0].y + u * (t[1].y - t[0].y) + v * (t[2].y - t[0].y);
  return true;
}

}  // namespace

void collideMesh(const CollisionMesh& m, Body& b, Contact& c) {
  if (m.empty()) return;
  float r = b.radius;
  float lo = b.feet.y + b.step, hi = b.feet.y + b.height;
  if (std::max(hi, b.feet.y + b.reach) < m.mn.y || b.feet.y - 1.0f > m.mx.y) return;
  if (b.feet.x + r < m.mn.x || b.feet.x - r > m.mx.x || b.feet.z + r < m.mn.z || b.feet.z - r > m.mx.z) return;
  static thread_local std::vector<uint32_t> ids;
  ids.clear();
  int i0 = std::clamp((int)((b.feet.x - r - m.mn.x) / m.cell), 0, m.gx - 1);
  int i1 = std::clamp((int)((b.feet.x + r - m.mn.x) / m.cell), 0, m.gx - 1);
  int j0 = std::clamp((int)((b.feet.z - r - m.mn.z) / m.cell), 0, m.gz - 1);
  int j1 = std::clamp((int)((b.feet.z + r - m.mn.z) / m.cell), 0, m.gz - 1);
  for (int j = j0; j <= j1; j++)
    for (int i = i0; i <= i1; i++) {
      size_t k = (size_t)j * m.gx + i;
      ids.insert(ids.end(), m.items.begin() + m.start[k], m.items.begin() + m.start[k + 1]);
    }
  if (j1 > j0 || i1 > i0) {
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
  }
  // sideways: steep faces and overhangs within the slab between the step height and the head
  vec2 p(b.feet.x, b.feet.z);
  for (uint32_t t : ids) {
    const vec3& n = m.n[t];
    if (n.y > 0.7f || n.y < -0.7f) continue;  // floors carry, ceilings stop jumps
    vec2 poly[5];
    int np = clipSlab(&m.v[(size_t)t * 3], lo, hi, poly);
    if (np < 2) continue;
    vec2 nh(n.x, n.z);
    float hl = std::sqrt(dot(nh, nh));
    pushOut(poly, np, p, r, hl > 1e-3f ? nh * (1.0f / hl) : vec2(0, 0));
  }
  b.feet.x = p.x;
  b.feet.z = p.y;
  // support: rays down at the axis and half a radius around it; ceiling: a ray up the axis
  const float off[5][2] = {{0, 0}, {0.5f, 0}, {-0.5f, 0}, {0, 0.5f}, {0, -0.5f}};
  for (uint32_t t : ids) {
    const vec3* tv = &m.v[(size_t)t * 3];
    float ny = std::fabs(m.n[t].y), y;
    if (heightAt(tv, p.x, p.y, y) && y > lo && y < c.ceiling) c.ceiling = y;
    if (ny < 0.6f) continue;
    for (const auto& o : off)
      if (heightAt(tv, p.x + o[0] * r, p.y + o[1] * r, y) && y <= b.feet.y + b.reach && y > c.support) c.support = y;
  }
}
