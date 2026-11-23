#pragma once
// Shared low-poly building blocks for the plant and prop builders (plants_props.cpp, plants_extra.cpp):
// colour jitter, flat triangles, lathe rings, faceted rocks, domes and tubes.
#include "plants_biome.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace plantutil {

inline int lodPick(int detail, int l0, int l1, int l2) { return detail <= 0 ? l0 : (detail == 1 ? l1 : l2); }

inline vec3 jitterColor(Rng& r, vec3 c, float amt) {
  float k = 1.0f + r.range(-amt, amt);
  return vec3(clampf(c.x * k * (1 + r.range(-amt, amt) * 0.4f), 0, 1),
              clampf(c.y * k, 0, 1),
              clampf(c.z * k * (1 + r.range(-amt, amt) * 0.4f), 0, 1));
}

inline vec3 clampColor(vec3 c) { return vec3(clampf(c.x, 0, 1), clampf(c.y, 0, 1), clampf(c.z, 0, 1)); }

// Flat triangle whose normal faces away from `inside`.
inline void flatTriOut(MeshData& m, vec3 a, vec3 b, vec3 c, vec3 col, float fa, float fb, float fc, vec3 inside) {
  vec3 n = cross(b - a, c - a);
  if (dot(n, (a + b + c) / 3.0f - inside) < 0) m.flatTri(a, c, b, col, fa, fc, fb);
  else m.flatTri(a, b, c, col, fa, fb, fc);
}

// Tiny tetrahedron (seeds, bladders)
inline void tetra(MeshData& m, vec3 c, float s, vec3 col, float fl) {
  vec3 p[4] = {c + vec3(0, s, 0), c + vec3(s * 0.94f, -s * 0.33f, 0), c + vec3(-s * 0.47f, -s * 0.33f, s * 0.82f),
               c + vec3(-s * 0.47f, -s * 0.33f, -s * 0.82f)};
  flatTriOut(m, p[0], p[1], p[2], col, fl, fl, fl, c);
  flatTriOut(m, p[0], p[2], p[3], col, fl, fl, fl, c);
  flatTriOut(m, p[0], p[3], p[1], col, fl, fl, fl, c);
  flatTriOut(m, p[1], p[2], p[3], col * 0.8f, fl, fl, fl, c);
}

inline float flexAt(float y, float H, float s) {
  float f = clampf(y / H, 0.f, 1.f);
  return f * f * s;
}

inline vec3 dirYaw(float a) { return vec3(std::cos(a), 0, std::sin(a)); }

// Soft (upward-biased normal) quad a-b-c-d with per-corner colors and flex.
inline void softQuad(MeshData& m, vec3 a, vec3 b, vec3 c, vec3 d, vec3 ca, vec3 cb, vec3 cc, vec3 cd,
              float fa, float fb, float fc, float fd, float up = 0.8f) {
  vec3 n = normalize(cross(c - a, d - b));
  if (n.y < 0) n = -n;
  n = normalize(n + vec3(0, up, 0));
  uint32_t ia = m.add(a, n, ca, fa), ib = m.add(b, n, cb, fb), ic = m.add(c, n, cc, fc), id = m.add(d, n, cd, fd);
  m.tri(ia, ib, ic);
  m.tri(ia, ic, id);
}

// Tapered tube along a polyline, smooth normals; flex grows with the height (flexAt); optional flat top cap.
inline void tube(MeshData& m, const std::vector<vec3>& path, const std::vector<float>& radii, int segs,
          vec3 col0, vec3 col1, float flexH, float flexScale, bool capTop = false) {
  size_t n = path.size();
  uint32_t start = (uint32_t)m.v.size();
  for (size_t k = 0; k < n; k++) {
    vec3 dir = (k + 1 < n) ? path[k + 1] - path[k] : path[k] - path[k - 1];
    dir = normalize(dir);
    vec3 ref = std::fabs(dir.y) < 0.9f ? vec3(0, 1, 0) : vec3(1, 0, 0);
    vec3 s = normalize(cross(dir, ref));
    vec3 t = cross(s, dir);
    float tt = (float)k / (float)(n - 1);
    vec3 col = lerp(col0, col1, tt);
    float fl = flexAt(path[k].y, flexH, flexScale);
    SolidScope wood(m, m.solidOn || radii[k] >= SOLID_MIN_R);
    for (int i = 0; i <= segs; i++) {
      float a = (float)i / segs * 2 * PI;
      vec3 nn = s * std::cos(a) + t * std::sin(a);
      m.add(path[k] + nn * radii[k], nn, col * (0.92f + 0.08f * std::cos(a * 3)), fl);
    }
  }
  for (size_t k = 0; k + 1 < n; k++)
    for (int i = 0; i < segs; i++) {
      uint32_t a = start + (uint32_t)(k * (segs + 1) + i);
      uint32_t b = a + 1, c = a + segs + 1, d = c + 1;
      m.tri(a, c, b);
      m.tri(b, c, d);
    }
  if (capTop) {
    vec3 top = path[n - 1];
    SolidScope wood(m, m.solidOn || radii[n - 1] >= SOLID_MIN_R);
    uint32_t ci = m.add(top, vec3(0, 1, 0), col1, flexAt(top.y, flexH, flexScale));
    uint32_t ring = start + (uint32_t)((n - 1) * (segs + 1));
    for (int i = 0; i < segs; i++) m.tri(ring + i, ci, ring + i + 1);
  }
}

// Arching frond with leaflets
inline void frond(MeshData& m, Rng& r, vec3 base, float yaw, float len, float rise, float droop, float width,
           int segs, vec3 col, float flexBase, float flexTip, float stiffLeaf = 0.0f) {
  vec3 fwd(std::cos(yaw), 0, std::sin(yaw));
  vec3 side(-fwd.z, 0, fwd.x);
  std::vector<vec3> sp(segs + 1);
  for (int k = 0; k <= segs; k++) {
    float t = (float)k / segs;
    sp[k] = base + fwd * (t * len) + vec3(0, (rise * t - droop * t * t) * len, 0);
  }
  for (int k = 0; k < segs; k++) {
    float t0 = (float)k / segs, t1 = (float)(k + 1) / segs;
    float tm = (t0 + t1) * 0.5f;
    float w = width * std::sin(PI * (0.15f + 0.85f * tm)) * (1.0f - 0.3f * tm);
    vec3 a = sp[k], b = sp[k + 1];
    vec3 mid = (a + b) * 0.5f;
    vec3 tang = normalize(b - a);
    float f0 = lerpf(flexBase, flexTip, t0), f1 = lerpf(flexBase, flexTip, t1);
    float fm = (f0 + f1) * 0.5f;
    vec3 c = jitterColor(r, col, 0.12f) * (0.8f + 0.2f * (1 - tm));
    for (int sd = -1; sd <= 1; sd += 2) {
      vec3 tip = mid + side * (w * sd) + tang * (w * 0.6f) + vec3(0, -w * (0.25f - stiffLeaf), 0);
      vec3 a2 = lerp(a, b, 0.15f);
      if (sd > 0) m.softTri(a2, b, tip, c, f0, f1, fm + 0.05f);
      else m.softTri(b, a2, tip, c, f1, f0, fm + 0.05f);
    }
  }
}

inline vec3 randDir(Rng& r) {
  float z = r.range(-1.0f, 1.0f), a = r.range(0, 2 * PI), s = std::sqrt(std::max(0.0f, 1 - z * z));
  return vec3(s * std::cos(a), z, s * std::sin(a));
}

// ---------------------------------------------------------------- ring-stack (lathe) helpers
// Rings are always generated with increasing angle (x = cos, z = sin). With that convention the
// windings below give outward normals, including on horizontal ledges between rings of different radius.
template <class IrrFn>
std::vector<vec3> hRing(vec3 c, float rx, float rz, float rot, int N, IrrFn irr) {
  std::vector<vec3> ring(N);
  for (int i = 0; i < N; i++) {
    float a = rot + (float)i / N * 2 * PI;
    float k = irr(a);
    ring[i] = c + vec3(std::cos(a) * rx * k, 0, std::sin(a) * rz * k);
  }
  return ring;
}

// Band of quads between ring `a` (below) and ring `b` (above). col(i) gives the colour of quad i.
template <class ColFn>
inline void stitch(MeshData& m, const std::vector<vec3>& a, const std::vector<vec3>& b, ColFn col, float fa = 0, float fb = 0) {
  int n = (int)a.size();
  for (int i = 0; i < n; i++) {
    int j = (i + 1) % n;
    vec3 c = col(i);
    m.flatTri(a[i], b[j], a[j], c, fa, fb, fa);
    m.flatTri(a[i], b[i], b[j], c * 0.97f, fa, fb, fb);
  }
}

template <class ColFn>
inline void capTop(MeshData& m, const std::vector<vec3>& ring, vec3 apex, ColFn col, float fr = 0, float fa = 0) {
  int n = (int)ring.size();
  for (int i = 0; i < n; i++) m.flatTri(ring[i], apex, ring[(i + 1) % n], col(i), fr, fa, fr);
}

// ---------------------------------------------------------------- faceted rock shape
// Unit sphere, pushed out by a few smooth lumps, then cut by planes (broad flat fracture facets),
// then scaled by `rad` and moved to `center`. Purely a function of the parameters (LOD independent).
struct RockShape {
  vec3 center, rad;
  int nCut = 0, nLump = 0;
  vec3 cutN[10], lumpD[6], waveD[3];
  float cutD[10] = {}, lumpA[6] = {}, waveP[3] = {}, rough = 0.0f;
  void draw(Rng& r, int cuts, float cutMin, float cutMax, int lumps, float lumpAmp) {
    nCut = std::min(cuts, 10);
    nLump = std::min(lumps, 6);
    for (int i = 0; i < nCut; i++) {
      vec3 d = randDir(r);
      d.y = d.y * 0.7f + 0.15f;  // fewer cuts underneath (buried anyway)
      cutN[i] = normalize(d);
      cutD[i] = r.range(cutMin, cutMax);
    }
    for (int i = 0; i < nLump; i++) {
      lumpD[i] = randDir(r);
      lumpA[i] = r.range(-lumpAmp, lumpAmp);
    }
  }
  // mid-frequency surface waviness (a function of the direction, so it is LOD independent)
  void drawRough(Rng& r, float amp) {
    rough = amp;
    for (int i = 0; i < 3; i++) {
      waveD[i] = randDir(r) * r.range(4.0f, 7.0f);
      waveP[i] = r.range(0, 2 * PI);
    }
  }
  vec3 eval(vec3 d) const {
    float k = 1.0f;
    for (int i = 0; i < nLump; i++) {
      float t = dot(d, lumpD[i]);
      if (t > 0) k += lumpA[i] * t * t;
    }
    if (rough > 0)
      for (int i = 0; i < 3; i++) k += rough * std::sin(dot(d, waveD[i]) + waveP[i]);
    vec3 p = d * k;
    for (int i = 0; i < nCut; i++) {
      float e = dot(p, cutN[i]) - cutD[i];
      if (e > 0) p = p - cutN[i] * e;
    }
    return center + vec3(p.x * rad.x, p.y * rad.y, p.z * rad.z);
  }
  // Ellipsoid top surface height above (x, z), or -1e9 when outside.
  float topAt(float x, float z) const {
    float dx = (x - center.x) / rad.x, dz = (z - center.z) / rad.z;
    float q = 1.0f - dx * dx - dz * dz;
    return q > 0 ? center.y + rad.y * std::sqrt(q) : -1e9f;
  }
};

// Flat-shaded rock mesh. Faces whose 3 vertices are all below cullY are dropped (buried).
// col(centroid, normal, unitDir) returns the face colour.
template <class ColFn>
inline void rockMesh(MeshData& m, const RockShape& s, int subdiv, float cullY, ColFn col) {
  IcoSphere ico(subdiv);
  std::vector<vec3> p(ico.verts.size());
  for (size_t i = 0; i < p.size(); i++) p[i] = s.eval(ico.verts[i]);
  for (size_t i = 0; i < ico.faces.size(); i += 3) {
    uint32_t ia = ico.faces[i], ib = ico.faces[i + 1], ic = ico.faces[i + 2];
    vec3 a = p[ia], b = p[ib], c = p[ic];
    if (a.y < cullY && b.y < cullY && c.y < cullY) continue;
    vec3 n = cross(b - a, c - a);
    if (length(n) < 1e-9f) continue;
    n = normalize(n);
    vec3 ud = normalize(ico.verts[ia] + ico.verts[ib] + ico.verts[ic]);
    vec3 fc = col((a + b + c) / 3.0f, n, ud);
    m.tri(m.add(a, n, fc, 0), m.add(b, n, fc, 0), m.add(c, n, fc, 0));
  }
}

// Smooth-shaded dome (cushion plant, brain coral). Ellipsoid cap from elevation elMin to the pole,
// rings x segs grid plus apex. bump(az, el) multiplies the radius; col(az, el) gives vertex colours.
template <class BumpFn, class ColFn>
inline void dome(MeshData& m, vec3 c, vec3 rad, float elMin, int rings, int segs, float rot, BumpFn bump, ColFn col,
          float flex = 0.0f) {
  auto pos = [&](float az, float el) {
    float k = bump(az, el);
    return c + vec3(std::cos(el) * std::cos(az) * rad.x, std::sin(el) * rad.y, std::cos(el) * std::sin(az) * rad.z) * k;
  };
  auto nrm = [&](float az, float el) {
    return normalize(vec3(std::cos(el) * std::cos(az) / rad.x, std::sin(el) / rad.y, std::cos(el) * std::sin(az) / rad.z));
  };
  uint32_t start = (uint32_t)m.v.size();
  for (int k = 0; k < rings; k++) {
    float el = elMin + (PI * 0.5f - elMin) * (float)k / rings;
    for (int i = 0; i < segs; i++) {
      float az = rot + (float)i / segs * 2 * PI;
      m.add(pos(az, el), nrm(az, el), col(az, el), flex * (float)k / rings);
    }
  }
  uint32_t apex = m.add(pos(rot, PI * 0.5f), vec3(0, 1, 0), col(rot, PI * 0.5f), flex);
  for (int k = 0; k + 1 < rings; k++)
    for (int i = 0; i < segs; i++) {
      int j = (i + 1) % segs;
      uint32_t a = start + k * segs + i, b = start + k * segs + j, c2 = a + segs, d = b + segs;
      m.tri(a, d, b);
      m.tri(a, c2, d);
    }
  uint32_t top = start + (rings - 1) * segs;
  for (int i = 0; i < segs; i++) m.tri(top + i, apex, top + (i + 1) % segs);
}

// Smooth tube along a polyline with per-vertex colour col(t, angle); optional caps.
template <class RadFn, class ColFn>
inline void tubeCol(MeshData& m, const std::vector<vec3>& path, RadFn radius, int segs, ColFn col, float flex0, float flex1,
             bool capStart, bool capEnd, vec3 capCol) {
  size_t n = path.size();
  uint32_t start = (uint32_t)m.v.size();
  vec3 prevS(0);
  for (size_t k = 0; k < n; k++) {
    vec3 dir = (k + 1 < n) ? path[k + 1] - path[k] : path[k] - path[k - 1];
    if (k > 0 && k + 1 < n) dir = path[k + 1] - path[k - 1];
    dir = normalize(dir);
    vec3 ref = std::fabs(dir.y) < 0.9f ? vec3(0, 1, 0) : vec3(1, 0, 0);
    vec3 s = normalize(cross(dir, ref));
    if (k > 0 && dot(s, prevS) < 0) s = -s;
    prevS = s;
    vec3 t = cross(s, dir);
    float tt = (float)k / (float)(n - 1);
    float fl = lerpf(flex0, flex1, tt);
    SolidScope wood(m, m.solidOn || radius(tt, 0.0f) >= SOLID_MIN_R);
    for (int i = 0; i < segs; i++) {
      float a = (float)i / segs * 2 * PI;
      vec3 nn = s * std::cos(a) + t * std::sin(a);
      m.add(path[k] + nn * radius(tt, a), nn, col(tt, a), fl);
    }
  }
  // winding: t = s x dir, so the ring angle turns clockwise seen from ahead (along -dir): faces are wound
  // (a, d, b) to be front-facing from outside
  for (size_t k = 0; k + 1 < n; k++)
    for (int i = 0; i < segs; i++) {
      int j = (i + 1) % segs;
      uint32_t a = start + (uint32_t)(k * segs + i), b = start + (uint32_t)(k * segs + j);
      uint32_t c = a + segs, d = b + segs;
      m.tri(a, d, b);
      m.tri(a, c, d);
    }
  auto cap = [&](size_t k, bool atEnd) {
    vec3 dir = atEnd ? normalize(path[n - 1] - path[n - 2]) : normalize(path[0] - path[1]);
    uint32_t ring = start + (uint32_t)(k * segs);
    float fl = atEnd ? flex1 : flex0;
    SolidScope wood(m, m.solid[ring] != 0);
    uint32_t ci = m.add(path[k] + dir * (radius(atEnd ? 1.0f : 0.0f, 0.0f) * 0.15f), dir, capCol, fl);
    uint32_t first = (uint32_t)m.v.size();
    for (int i = 0; i < segs; i++) {
      const Vtx& v = m.v[ring + i];
      m.add(vec3(v.px, v.py, v.pz), dir, capCol * 0.92f, fl);
    }
    for (int i = 0; i < segs; i++) {
      int j = (i + 1) % segs;
      if (atEnd) m.tri(first + j, first + i, ci);
      else m.tri(first + i, first + j, ci);
    }
  };
  if (capStart) cap(0, false);
  if (capEnd) cap(n - 1, true);
}

// Buttress root of a big tropical tree, for a trunk standing at the origin: a plank root that flows out of the
// trunk at height h and sweeps down in a concave curve to the ground L metres out, bending sideways (bend -1..1),
// wedge-shaped in section (half thickness th at the foot, thinner at the crest), smooth-shaded. Rigid and solid.
inline void buttressRoot(MeshData& m, float yaw, float trunkR, float L, float h, float th, float bend, vec3 col, int detail) {
  const int K = detail == 0 ? 8 : 4, NR = 7;  // stations along the root, points around its section
  vec3 d(std::cos(yaw), 0, std::sin(yaw)), sd(-d.z, 0, d.x);
  auto centre = [&](float t) {  // bends to one side and snakes a little
    return d * (trunkR * 0.55f + t * (L + trunkR * 0.45f)) + sd * (bend * L * (0.25f * t * t + 0.07f * std::sin(t * 4.5f)));
  };
  std::vector<vec3> P((size_t)(K + 1) * NR);
  std::vector<vec3> mid(K + 1);
  for (int k = 0; k <= K; k++) {
    float t = (float)k / K;
    vec3 c = centre(t), tan = centre(std::min(t + 0.05f, 1.0f)) - centre(std::max(t - 0.05f, 0.0f));
    vec3 side = normalize(vec3(-tan.z, 0, tan.x));
    float y0 = -0.4f, y1 = -0.15f + (h + 0.15f) * std::pow(1.0f - t, 1.8f);
    float wb = th * (1.6f - 1.1f * t), wt = th * 0.4f * (1.0f - 0.5f * t), wm = lerpf(wb, wt, 0.55f) * 1.05f;
    float ym = lerpf(y0, y1, 0.55f);
    vec3 ring[NR] = {c + side * -wb + vec3(0, y0, 0), c + side * -wm + vec3(0, ym, 0), c + side * -wt + vec3(0, y1, 0),
                     c + vec3(0, y1 + wt * 0.6f, 0),
                     c + side * wt + vec3(0, y1, 0), c + side * wm + vec3(0, ym, 0), c + side * wb + vec3(0, y0, 0)};
    for (int i = 0; i < NR; i++) P[(size_t)k * NR + i] = ring[i];
    mid[k] = c + vec3(0, (y0 + y1) * 0.5f, 0);
  }
  // smooth normals: area-weighted face normals, each turned away from the section's middle line
  std::vector<vec3> N(P.size(), vec3(0));
  auto face = [&](size_t a, size_t b, size_t c, vec3 in) {
    vec3 n = cross(P[b] - P[a], P[c] - P[a]);
    if (dot(n, (P[a] + P[b] + P[c]) / 3.0f - in) < 0) n = -n;
    N[a] += n; N[b] += n; N[c] += n;
  };
  for (int k = 0; k < K; k++)
    for (int i = 0; i + 1 < NR; i++) {
      size_t a = (size_t)k * NR + i, b = a + 1, c = a + NR, e = c + 1;
      vec3 in = (mid[k] + mid[k + 1]) * 0.5f;
      face(a, b, e, in);
      face(a, e, c, in);
    }
  uint32_t base = (uint32_t)m.v.size();
  SolidScope wood(m);
  for (size_t i = 0; i < P.size(); i++) {
    float hf = clampf((P[i].y + 0.4f) / std::max(h, 0.5f), 0.0f, 1.0f);
    m.add(P[i], normalize(N[i] + vec3(0, 1e-4f, 0)), col * (0.82f + 0.18f * std::sqrt(hf)), 0.0f);
  }
  for (int k = 0; k < K; k++)
    for (int i = 0; i + 1 < NR; i++) {
      uint32_t a = base + (uint32_t)(k * NR + i), b = a + 1, c = a + NR, e = c + 1;
      vec3 in = (mid[k] + mid[k + 1]) * 0.5f;
      vec3 n = cross(P[b - base] - P[a - base], P[e - base] - P[a - base]);
      if (dot(n, (P[a - base] + P[e - base]) * 0.5f - in) >= 0) { m.tri(a, b, e); m.tri(a, e, c); }
      else { m.tri(a, e, b); m.tri(a, c, e); }
    }
}

}  // namespace plantutil
