#pragma once
// Shared low-poly builder for the creature meshes (fauna.cpp, creatures_land.cpp, creatures_extra.cpp): flat-shaded
// triangles, ellipsoids and tapered limbs, each vertex tagged with its animated part and pivot (see fauna.h).
#include <cmath>
#include <vector>
#include "fauna.h"
#include "meshes.h"

struct EllOpts {
  int sub = 1;
  float pitch = 0;       // rotation about local X (positive lowers the +Z end)
  float jitter = 0;      // radial per-vertex noise (fraction of radius) for lumpy shapes
  float stripes = 0;     // transverse back stripes: frequency along local z (0 = none)
  vec3 stripeCol = vec3(0);
  float spots = 0;       // probability that an upper face gets spotCol
  vec3 spotCol = vec3(0);
  float shade = 0.05f;   // random per-face brightness variation
  float blendLo = -0.4f, blendHi = 0.4f;  // normal.y range of the bottom -> top colour blend
};

struct CreatureBuilder {
  CMesh& m;
  Rng& r;

  void vert(vec3 p, vec3 n, vec3 c, vec3 pivot, int part) {
    m.v.push_back({p.x, p.y, p.z, n.x, n.y, n.z, c.x, c.y, c.z, pivot.x, pivot.y, pivot.z, (float)part});
  }
  void flat(vec3 a, vec3 b, vec3 c, vec3 col, vec3 pivot, int part) {
    vec3 n = normalize(cross(b - a, c - a));
    uint32_t s = (uint32_t)m.v.size();
    vert(a, n, col, pivot, part); vert(b, n, col, pivot, part); vert(c, n, col, pivot, part);
    m.idx.push_back(s); m.idx.push_back(s + 1); m.idx.push_back(s + 2);
  }
  // One-sided triangle oriented so that its normal faces `want`.
  void facing(vec3 a, vec3 b, vec3 c, vec3 want, vec3 col, vec3 pivot, int part) {
    if (dot(cross(b - a, c - a), want) >= 0) flat(a, b, c, col, pivot, part);
    else flat(a, c, b, col, pivot, part);
  }
  // Two-sided triangle (thin membranes, teeth, beards)
  void flat2(vec3 a, vec3 b, vec3 c, vec3 col, vec3 pivot, int part) {
    flat(a, b, c, col, pivot, part);
    flat(a, c, b, col, pivot, part);
  }
  void quad2(vec3 a, vec3 b, vec3 c, vec3 d, vec3 col, vec3 pivot, int part) {
    flat2(a, b, c, col, pivot, part);
    flat2(a, c, d, col, pivot, part);
  }

  static vec3 rotPitch(vec3 d, float a) {
    float c = std::cos(a), s = std::sin(a);
    return vec3(d.x, d.y * c - d.z * s, d.y * s + d.z * c);
  }

  // Flat-shaded ellipsoid; colour blends bottom->top by face normal, optional back stripes / spots.
  void ellipsoid(vec3 c, vec3 rad, vec3 top, vec3 bottom, int part, vec3 pivot, const EllOpts& o = EllOpts()) {
    IcoSphere ico(o.sub);
    uint32_t salt = r.next();
    std::vector<vec3> pv(ico.verts.size()), lv(ico.verts.size());
    for (size_t i = 0; i < ico.verts.size(); i++) {
      vec3 d = ico.verts[i];
      float k = 1.0f;
      if (o.jitter > 0) k += o.jitter * ((hash3u((int32_t)i, 7, salt) & 1023) / 1023.0f - 0.5f) * 2.0f;
      lv[i] = vec3(d.x * rad.x * k, d.y * rad.y * k, d.z * rad.z * k);
      pv[i] = c + rotPitch(lv[i], o.pitch);
    }
    for (size_t i = 0; i < ico.faces.size(); i += 3) {
      uint32_t i0 = ico.faces[i], i1 = ico.faces[i + 1], i2 = ico.faces[i + 2];
      vec3 p0 = pv[i0], p1 = pv[i1], p2 = pv[i2];
      vec3 n = normalize(cross(p1 - p0, p2 - p0));
      vec3 col = lerp(bottom, top, smoothstepf(o.blendLo, o.blendHi, n.y));
      if (o.stripes > 0 && n.y > 0.15f) {
        float lz = (lv[i0].z + lv[i1].z + lv[i2].z) / 3.0f;
        if (std::sin(lz * o.stripes) > 0.25f) col = lerp(col, o.stripeCol, smoothstepf(0.15f, 0.6f, n.y) * 0.8f);
      }
      if (o.spots > 0 && n.y > -0.1f && r.uniform() < o.spots) col = o.spotCol;
      col = col * (1.0f + r.range(-o.shade, o.shade));
      flat(p0, p1, p2, col, pivot, part);
    }
  }

  void ellipsoid(vec3 c, vec3 rad, vec3 top, vec3 bottom, int part, vec3 pivot, int sub, float stripes = 0,
                 vec3 stripeCol = vec3(0)) {
    EllOpts o;
    o.sub = sub;
    o.stripes = stripes;
    o.stripeCol = stripeCol;
    ellipsoid(c, rad, top, bottom, part, pivot, o);
  }

  // Tapered tube along a polyline (smooth normals); colour lerps c0 -> c1 along the path.
  // aspect > 1 makes the cross-section taller than wide (deep tails).
  void limb(const std::vector<vec3>& path, const std::vector<float>& rad, vec3 c0, vec3 c1, int part, vec3 pivot,
            int segs = 5, float aspect = 1.0f) {
    size_t n = path.size();
    uint32_t start = (uint32_t)m.v.size();
    for (size_t k = 0; k < n; k++) {
      vec3 dir = normalize(k + 1 < n ? path[k + 1] - path[k] : path[k] - path[k - 1]);
      if (k > 0 && k + 1 < n) dir = normalize(normalize(path[k + 1] - path[k]) + normalize(path[k] - path[k - 1]));
      vec3 ref = std::fabs(dir.y) < 0.9f ? vec3(0, 1, 0) : vec3(1, 0, 0);
      vec3 s = normalize(cross(dir, ref)), t = cross(s, dir);
      vec3 col = lerp(c0, c1, n > 1 ? (float)k / (float)(n - 1) : 0.0f);
      for (int i = 0; i <= segs; i++) {
        float a = (float)i / segs * 2 * PI;
        vec3 off = s * (std::cos(a) * rad[k]) + t * (std::sin(a) * rad[k] * aspect);
        vec3 nn = normalize(s * std::cos(a) + t * (std::sin(a) / aspect));
        vert(path[k] + off, nn, col, pivot, part);
      }
    }
    for (size_t k = 0; k + 1 < n; k++)
      for (int i = 0; i < segs; i++) {
        uint32_t a = start + (uint32_t)(k * (segs + 1) + i), b = a + 1, c = a + segs + 1, d = c + 1;
        m.idx.insert(m.idx.end(), {a, c, b, b, c, d});
      }
    vec3 tipDir = normalize(path[n - 1] - path[n - 2]);
    uint32_t ti = (uint32_t)m.v.size();
    vert(path[n - 1] + tipDir * rad[n - 1], tipDir, c1, pivot, part);
    uint32_t ring = start + (uint32_t)((n - 1) * (segs + 1));
    for (int i = 0; i < segs; i++) m.idx.insert(m.idx.end(), {ring + i, ti, ring + i + 1});
  }
  void limb(const std::vector<vec3>& path, const std::vector<float>& rad, vec3 col, int part, vec3 pivot, int segs = 5) {
    limb(path, rad, col, col, part, pivot, segs);
  }
  void cone(vec3 base, vec3 tip, float rr, vec3 col, int part, vec3 pivot, int segs = 4) {
    limb({base, tip}, {rr, rr * 0.08f}, col, part, pivot, segs);
  }
  void eye(vec3 c, float rr, vec3 pivot, int part, vec3 col = vec3(0.05f)) {
    EllOpts o; o.sub = 0; o.shade = 0;
    ellipsoid(c, vec3(rr), col, col * 0.4f, part, pivot, o);
  }
  // Slight per-individual colour variation.
  vec3 vary(vec3 c, float amt) {
    float k = 1.0f + r.range(-amt, amt);
    return vec3(c.x * (k + r.range(-amt, amt) * 0.4f), c.y * k, c.z * (k + r.range(-amt, amt) * 0.4f));
  }
};
