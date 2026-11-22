// v3 ground cover and landmark props: beach grass, driftwood, alpine cushion flowers, termite mound,
// hoodoo, sea stack, glacial erratic, kopje, kelp and coral.
// Style follows plants_biome.cpp / meshes.cpp: low-poly, flat-shaded rock and clay, soft-shaded foliage,
// desaturated natural vertex colours (sRGB 0..1, converted to linear in the shader).
// Every builder draws its shape-defining random values first, identically for all detail levels,
// so the three LODs of one seed share the same silhouette and size.
#include "plants_biome.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace {

inline int lodPick(int detail, int l0, int l1, int l2) { return detail <= 0 ? l0 : (detail == 1 ? l1 : l2); }

vec3 jitterColor(Rng& r, vec3 c, float amt) {
  float k = 1.0f + r.range(-amt, amt);
  return vec3(clampf(c.x * k * (1 + r.range(-amt, amt) * 0.4f), 0, 1),
              clampf(c.y * k, 0, 1),
              clampf(c.z * k * (1 + r.range(-amt, amt) * 0.4f), 0, 1));
}

inline vec3 clampColor(vec3 c) { return vec3(clampf(c.x, 0, 1), clampf(c.y, 0, 1), clampf(c.z, 0, 1)); }

// Flat triangle whose normal faces away from `inside`.
void flatTriOut(MeshData& m, vec3 a, vec3 b, vec3 c, vec3 col, float fa, float fb, float fc, vec3 inside) {
  vec3 n = cross(b - a, c - a);
  if (dot(n, (a + b + c) / 3.0f - inside) < 0) m.flatTri(a, c, b, col, fa, fc, fb);
  else m.flatTri(a, b, c, col, fa, fb, fc);
}

// Tiny tetrahedron (seeds, bladders)
void tetra(MeshData& m, vec3 c, float s, vec3 col, float fl) {
  vec3 p[4] = {c + vec3(0, s, 0), c + vec3(s * 0.94f, -s * 0.33f, 0), c + vec3(-s * 0.47f, -s * 0.33f, s * 0.82f),
               c + vec3(-s * 0.47f, -s * 0.33f, -s * 0.82f)};
  flatTriOut(m, p[0], p[1], p[2], col, fl, fl, fl, c);
  flatTriOut(m, p[0], p[2], p[3], col, fl, fl, fl, c);
  flatTriOut(m, p[0], p[3], p[1], col, fl, fl, fl, c);
  flatTriOut(m, p[1], p[2], p[3], col * 0.8f, fl, fl, fl, c);
}

vec3 randDir(Rng& r) {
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
void stitch(MeshData& m, const std::vector<vec3>& a, const std::vector<vec3>& b, ColFn col, float fa = 0, float fb = 0) {
  int n = (int)a.size();
  for (int i = 0; i < n; i++) {
    int j = (i + 1) % n;
    vec3 c = col(i);
    m.flatTri(a[i], b[j], a[j], c, fa, fb, fa);
    m.flatTri(a[i], b[i], b[j], c * 0.97f, fa, fb, fb);
  }
}

template <class ColFn>
void capTop(MeshData& m, const std::vector<vec3>& ring, vec3 apex, ColFn col, float fr = 0, float fa = 0) {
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
void rockMesh(MeshData& m, const RockShape& s, int subdiv, float cullY, ColFn col) {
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
void dome(MeshData& m, vec3 c, vec3 rad, float elMin, int rings, int segs, float rot, BumpFn bump, ColFn col,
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
void tubeCol(MeshData& m, const std::vector<vec3>& path, RadFn radius, int segs, ColFn col, float flex0, float flex1,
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
    for (int i = 0; i < segs; i++) {
      float a = (float)i / segs * 2 * PI;
      vec3 nn = s * std::cos(a) + t * std::sin(a);
      m.add(path[k] + nn * radius(tt, a), nn, col(tt, a), fl);
    }
  }
  // winding: (s, t, dir) right-handed -> ring angle increases counter-clockwise around dir
  for (size_t k = 0; k + 1 < n; k++)
    for (int i = 0; i < segs; i++) {
      int j = (i + 1) % segs;
      uint32_t a = start + (uint32_t)(k * segs + i), b = start + (uint32_t)(k * segs + j);
      uint32_t c = a + segs, d = b + segs;
      m.tri(a, b, d);
      m.tri(a, d, c);
    }
  auto cap = [&](size_t k, bool atEnd) {
    vec3 dir = atEnd ? normalize(path[n - 1] - path[n - 2]) : normalize(path[0] - path[1]);
    uint32_t ring = start + (uint32_t)(k * segs);
    float fl = atEnd ? flex1 : flex0;
    uint32_t ci = m.add(path[k] + dir * (radius(atEnd ? 1.0f : 0.0f, 0.0f) * 0.15f), dir, capCol, fl);
    uint32_t first = (uint32_t)m.v.size();
    for (int i = 0; i < segs; i++) {
      const Vtx& v = m.v[ring + i];
      m.add(vec3(v.px, v.py, v.pz), dir, capCol * 0.92f, fl);
    }
    for (int i = 0; i < segs; i++) {
      int j = (i + 1) % segs;
      if (atEnd) m.tri(first + i, first + j, ci);
      else m.tri(first + j, first + i, ci);
    }
  };
  if (capStart) cap(0, false);
  if (capEnd) cap(n - 1, true);
}

}  // namespace

// ---------------------------------------------------------------- coastal dune grass (marram)
void buildBeachGrass(MeshData& m, Rng& r, int detail) {
  const int NB = 36, NS = 5;
  struct Blade { float a, d, h, w, th0, arch, yaw, k; bool dry; } bl[NB];
  for (int i = 0; i < NB; i++) {
    Blade& b = bl[i];
    b.a = r.range(0, 2 * PI);
    b.d = std::sqrt(r.uniform()) * 0.14f;
    b.h = r.range(0.5f, 0.92f);
    b.w = r.range(0.014f, 0.022f);
    b.th0 = r.range(0.08f, 0.35f);
    b.arch = r.range(0.6f, 1.6f);
    b.yaw = r.range(-0.5f, 0.5f);
    b.k = r.range(0.88f, 1.1f);
    b.dry = r.uniform() < 0.22f;
  }
  struct Spike { float a, d, h, lean; } sp[NS];
  for (int i = 0; i < NS; i++) sp[i] = {r.range(0, 2 * PI), r.range(0.0f, 0.08f), r.range(0.8f, 1.0f), r.range(0.05f, 0.2f)};

  int nb = lodPick(detail, NB, 14, 10);
  int segs = lodPick(detail, 3, 2, 2);
  float wMul = lodPick(detail, 10, 17, 24) * 0.1f;
  vec3 cb(0.34f, 0.40f, 0.20f), cm(0.48f, 0.55f, 0.30f), ct(0.66f, 0.66f, 0.44f);
  vec3 db(0.50f, 0.47f, 0.30f), dm(0.64f, 0.58f, 0.40f), dt(0.74f, 0.68f, 0.50f);
  for (int bi = 0; bi < nb; bi++) {
    const Blade& b = bl[bi * NB / nb];
    vec3 out(std::cos(b.a + b.yaw), 0, std::sin(b.a + b.yaw));
    vec3 side(-out.z, 0, out.x);
    vec3 p(std::cos(b.a) * b.d, -0.03f, std::sin(b.a) * b.d);
    vec3 c0 = (b.dry ? db : cb) * b.k, c1 = (b.dry ? dm : cm) * b.k, c2 = (b.dry ? dt : ct) * b.k;
    float L = b.h / segs;
    uint32_t prevL = 0, prevR = 0;
    for (int s = 0; s < segs; s++) {
      float tm = ((float)s + 0.5f) / segs;
      float th = b.th0 + b.arch * tm * tm;  // angle from vertical grows towards the tip -> arching blade
      vec3 dir = out * std::sin(th) + vec3(0, std::cos(th), 0);
      vec3 q = p + dir * L;
      float t0 = (float)s / segs, t1 = (float)(s + 1) / segs;
      vec3 n = normalize(cross(side, dir));
      if (n.y < 0) n = -n;
      n = normalize(n + vec3(0, 0.6f, 0));
      float w0 = b.w * wMul * (1.0f - 0.85f * t0);
      vec3 col0 = t0 < 0.5f ? lerp(c0, c1, t0 * 2) : lerp(c1, c2, t0 * 2 - 1);
      vec3 col1 = t1 < 0.5f ? lerp(c0, c1, t1 * 2) : lerp(c1, c2, t1 * 2 - 1);
      if (s == 0) {
        prevL = m.add(p - side * w0, n, col0, 0.0f);
        prevR = m.add(p + side * w0, n, col0, 0.0f);
      }
      float f1 = std::pow(t1, 1.5f);
      if (s + 1 < segs) {
        float w1 = b.w * wMul * (1.0f - 0.85f * t1);
        uint32_t l = m.add(q - side * w1, n, col1, f1), rr = m.add(q + side * w1, n, col1, f1);
        m.tri(prevL, prevR, rr);
        m.tri(prevL, rr, l);
        prevL = l;
        prevR = rr;
      } else {
        uint32_t tip = m.add(q, n, col1, 1.0f);
        m.tri(prevL, prevR, tip);
      }
      p = q;
    }
  }
  // stiff flower spikes (marram inflorescence): thin stalk + narrow spindle head
  int ns = lodPick(detail, NS, 3, 0);
  vec3 stalkC(0.50f, 0.52f, 0.34f), headC(0.62f, 0.56f, 0.40f);
  for (int i = 0; i < ns; i++) {
    const Spike& s = sp[i];
    vec3 dirOut(std::cos(s.a), 0, std::sin(s.a));
    vec3 side(-dirOut.z, 0, dirOut.x);
    vec3 base = dirOut * s.d + vec3(0, -0.03f, 0);
    vec3 top = base + dirOut * (s.lean * s.h) + vec3(0, s.h, 0);
    vec3 mid = lerp(base, top, 0.72f);
    float w = detail ? 0.012f : 0.006f;
    m.softTri(base - side * w, base + side * w, mid, stalkC, 0, 0, 0.6f);
    if (detail == 0) {
      vec3 hm = lerp(mid, top, 0.45f);
      m.softTri(mid, hm + side * 0.016f, top, headC, 0.6f, 0.8f, 1.0f);
      m.softTri(mid, top, hm - side * 0.016f, headC * 0.92f, 0.6f, 1.0f, 0.8f);
      vec3 s2 = normalize(cross(side, top - mid)) * 0.016f;
      m.softTri(mid, hm + s2, top, headC * 0.96f, 0.6f, 0.8f, 1.0f);
    } else {
      m.softTri(mid - side * 0.02f, mid + side * 0.02f, top, headC, 0.6f, 0.6f, 1.0f);
    }
  }
}

// ---------------------------------------------------------------- bleached driftwood log
void buildDriftwood(MeshData& m, Rng& r, int detail) {
  float L = r.range(3.4f, 4.6f);
  float R0 = r.range(0.19f, 0.27f);
  float twist = r.range(2.5f, 6.0f);
  float ph[5];
  for (float& p : ph) p = r.range(0, 2 * PI);
  float wz = r.range(0.12f, 0.3f), wy = r.range(0.02f, 0.06f);
  vec3 silver(0.58f, 0.57f, 0.54f), groove(0.33f, 0.32f, 0.30f), warm(0.54f, 0.48f, 0.40f), inner(0.52f, 0.47f, 0.39f);
  float warmPh = r.range(0, 2 * PI);
  // roots at the x = -L/2 end
  int nRoot = r.irange(5, 7);
  struct Root { float phi, len, rad, curl, down; } roots[7];
  float rootRot = r.range(0, 2 * PI);
  for (int i = 0; i < nRoot; i++)
    roots[i] = {rootRot + (float)i / nRoot * 2 * PI + r.range(-0.35f, 0.35f), r.range(0.35f, 0.75f), r.range(0.12f, 0.18f),
                r.range(-0.5f, 0.5f), r.range(0.3f, 0.7f)};
  int nStub = r.irange(1, 2);
  struct Stub { float t, phi, len, tilt; } stubs[2];
  for (int i = 0; i < nStub; i++) stubs[i] = {r.range(0.35f, 0.8f), r.range(-1.2f, 1.2f), r.range(0.18f, 0.4f), r.range(0.3f, 0.9f)};

  auto radiusAt = [&](float t) {
    float flare = std::max(0.0f, 1.0f - t * 5.0f);
    return R0 * (1.0f - 0.42f * t) * (1.0f + 0.07f * std::sin(t * 9.0f + ph[1])) * (1.0f + 0.7f * flare * flare);
  };
  auto centreAt = [&](float t) {
    float x = (t - 0.5f) * L;
    float z = wz * std::sin(t * PI * 1.3f + ph[0]);
    float y = radiusAt(t) * 0.85f - 0.1f + wy * (0.5f + 0.5f * std::sin(t * 7.0f + ph[2]));
    return vec3(x, y, z);
  };
  int K = lodPick(detail, 12, 6, 3);
  int segs = lodPick(detail, 12, 7, 4);
  std::vector<vec3> path(K);
  for (int k = 0; k < K; k++) path[k] = centreAt((float)k / (K - 1));
  auto woodCol = [&](float t, float a, float tw) {
    float g = 0.5f + 0.5f * std::sin(a * 3.0f + tw * t + ph[3]);
    vec3 c = lerp(groove, silver, 0.35f + 0.65f * g * g);
    float w = 0.5f + 0.5f * std::sin(t * 5.0f + warmPh);
    return lerp(c, warm, 0.35f * w * w);
  };
  tubeCol(
      m, path,
      [&](float t, float a) { return radiusAt(t) * (1.0f + (detail ? 0.0f : 0.11f) * std::sin(a * 3.0f + twist * t + ph[3])); },
      segs, [&](float t, float a) { return woodCol(t, a, twist); }, 0, 0, true, true, inner);
  // root flare: crooked roots radiating from the base end, lying on / sinking into the sand
  int nr = detail >= 2 ? std::min(nRoot, 3) : nRoot;
  int rs = lodPick(detail, 5, 4, 3), rk = lodPick(detail, 4, 3, 2);
  vec3 endP = centreAt(0.0f);
  float endR = radiusAt(0.0f);
  for (int i = 0; i < nr; i++) {
    const Root& ro = roots[i];
    vec3 radial(0, std::cos(ro.phi), std::sin(ro.phi));
    std::vector<vec3> rp(rk);
    for (int k = 0; k < rk; k++) {
      float t = (float)k / (rk - 1);
      vec3 p = endP + radial * (endR * 0.45f + ro.len * 0.75f * t) + vec3(-ro.len * 0.6f * t, 0, 0) +
               vec3(0, 0, ro.curl * ro.len * t * t * 0.5f);
      p.y -= ro.down * ro.len * t * t;
      p.y = std::max(p.y, -0.12f + 0.02f * k);
      rp[k] = p;
    }
    float rr = ro.rad;
    tubeCol(
        m, rp, [&](float t, float) { return rr * (1.0f - 0.6f * t); }, rs,
        [&](float t, float a) { return woodCol(t, a, 1.0f) * 0.96f; }, 0, 0, false, detail < 2, inner);
  }
  // broken branch stubs
  if (detail < 2)
    for (int i = 0; i < nStub; i++) {
      const Stub& s = stubs[i];
      vec3 c = centreAt(s.t);
      float rad = radiusAt(s.t);
      vec3 dir = normalize(vec3(std::cos(s.tilt) * 0.6f, std::cos(s.phi), std::sin(s.phi)));
      std::vector<vec3> sp2 = {c + dir * (rad * 0.3f), c + dir * (rad + s.len * 0.5f) + vec3(0.06f, 0, 0),
                               c + dir * (rad + s.len)};
      float sr = rad * 0.5f;
      tubeCol(
          m, sp2, [&](float t, float) { return sr * (1.0f - 0.35f * t); }, detail ? 4 : 6,
          [&](float t, float a) { return woodCol(t, a, 2.0f); }, 0, 0, false, true, inner);
    }
}

// ---------------------------------------------------------------- alpine cushion plants with tiny flowers
void buildAlpineFlowers(MeshData& m, Rng& r, int detail) {
  static const vec3 FLOWERS[5] = {vec3(0.96f, 0.96f, 0.93f), vec3(0.94f, 0.56f, 0.72f), vec3(0.62f, 0.44f, 0.84f),
                                  vec3(0.96f, 0.82f, 0.30f), vec3(0.42f, 0.54f, 0.92f)};
  int main = r.irange(0, 4);
  vec3 moss = jitterColor(r, vec3(0.25f, 0.36f, 0.15f), 0.08f);
  int nc = r.irange(2, 4);
  struct Cushion { vec3 c, rad; float rot, ph0, ph1; } cu[4];
  for (int i = 0; i < nc; i++) {
    float a = r.range(0, 2 * PI), d = i == 0 ? 0.0f : r.range(0.14f, 0.24f);
    float rx = i == 0 ? r.range(0.16f, 0.24f) : r.range(0.09f, 0.16f);
    vec3 rad(rx, rx * r.range(0.5f, 0.7f), rx * r.range(0.85f, 1.1f));
    cu[i] = {vec3(std::cos(a) * d, -rad.y * 0.2f, std::sin(a) * d), rad, r.range(0, 2 * PI), r.range(0, 2 * PI), r.range(0, 2 * PI)};
  }
  const int NF = 34;
  struct Flower { int ci; float az, el, s; int col; float rot; } fl[NF];
  for (int i = 0; i < NF; i++) {
    int ci = i % nc;
    fl[i] = {ci, r.range(0, 2 * PI), r.range(0.35f, 1.4f), r.range(0.016f, 0.026f),
             r.uniform() < 0.2f ? 0 : main, r.range(0, 2 * PI)};
  }
  auto bumpOf = [&](const Cushion& c) {
    return [&c](float az, float el) { return 1.0f + 0.08f * std::sin(3 * az + c.ph0) * std::cos(el) + 0.05f * std::sin(5 * az + c.ph1) * std::cos(el * 0.7f) +
                                     0.03f * std::sin(9 * az + 7 * el + c.ph0); };
  };
  int rings = lodPick(detail, 3, 2, 2), segs = lodPick(detail, 9, 6, 5);
  vec3 fc = FLOWERS[main];
  int ncd = detail >= 2 ? std::min(nc, 2) : nc;
  for (int i = 0; i < ncd; i++) {
    const Cushion& c = cu[i];
    auto bump = bumpOf(c);
    float ph = c.ph0;
    dome(m, c.c, c.rad, -0.15f, rings, segs, c.rot, bump,
         [&](float az, float el) {
           float s = std::sin(el);
           float speck = std::sin(az * 11.0f + el * 17.0f + ph) * std::sin(az * 7.0f - el * 13.0f);
           vec3 col = moss * (0.75f + 0.35f * s) * (0.9f + 0.16f * speck);
           // far LOD: flowers become a soft tint of the cushion top
           if (detail >= 2 && el > 0.6f) col = lerp(col, fc, 0.2f);
           return clampColor(col);
         },
         0.15f);
  }
  int nf = lodPick(detail, NF, 14, 0);
  for (int i = 0; i < nf; i++) {
    const Flower& f = fl[i];
    const Cushion& c = cu[f.ci];
    float k = bumpOf(c)(f.az, f.el);
    vec3 p = c.c + vec3(std::cos(f.el) * std::cos(f.az) * c.rad.x, std::sin(f.el) * c.rad.y,
                        std::cos(f.el) * std::sin(f.az) * c.rad.z) * (k * 1.02f);
    vec3 n = normalize(vec3(std::cos(f.el) * std::cos(f.az) / c.rad.x, std::sin(f.el) / c.rad.y,
                            std::cos(f.el) * std::sin(f.az) / c.rad.z));
    vec3 ref = std::fabs(n.y) < 0.9f ? vec3(0, 1, 0) : vec3(1, 0, 0);
    vec3 u = normalize(cross(n, ref)), v = cross(n, u);
    float s = f.s * (detail ? 1.5f : 1.0f);
    vec3 col = FLOWERS[f.col];
    vec3 lift = p + n * 0.006f;
    vec3 pts[6];
    for (int j = 0; j < 6; j++) {
      float a = f.rot + j * PI / 3;
      pts[j] = lift + (u * std::cos(a) + v * std::sin(a)) * s;
    }
    // six-pointed star = two triangles, plus a yellow-orange eye at LOD0
    m.tri(m.add(pts[0], n, col, 0.15f), m.add(pts[2], n, col, 0.15f), m.add(pts[4], n, col, 0.15f));
    m.tri(m.add(pts[1], n, col * 0.94f, 0.15f), m.add(pts[3], n, col * 0.94f, 0.15f), m.add(pts[5], n, col * 0.94f, 0.15f));
    if (detail == 0) {
      vec3 eye = f.col == 3 ? vec3(0.85f, 0.50f, 0.15f) : vec3(0.95f, 0.85f, 0.35f);
      vec3 e0 = lift + n * 0.003f;
      m.tri(m.add(e0 + u * (s * 0.3f), n, eye, 0.15f), m.add(e0 + (v * 0.87f - u * 0.5f) * (s * 0.3f), n, eye, 0.15f),
            m.add(e0 + (v * -0.87f - u * 0.5f) * (s * 0.3f), n, eye, 0.15f));
    }
  }
}

// ---------------------------------------------------------------- cathedral termite mound
void buildTermiteMound(MeshData& m, Rng& r, int detail) {
  float H = r.range(3.4f, 4.6f);
  int ns = r.irange(4, 7);
  struct Spire { vec3 pos, lean; float h, rb, rt, depth, ph, twist; int nf; } sp[7];
  for (int i = 0; i < ns; i++) {
    Spire& s = sp[i];
    float a = r.range(0, 2 * PI), d = i == 0 ? r.range(0.0f, 0.2f) : r.range(0.4f, 0.85f);
    s.pos = vec3(std::cos(a) * d, -0.25f, std::sin(a) * d);
    s.h = i == 0 ? H : H * r.range(0.4f, 0.88f);
    s.rb = i == 0 ? r.range(0.7f, 0.9f) : r.range(0.45f, 0.65f) * (0.6f + 0.4f * s.h / H);
    s.rt = r.range(0.1f, 0.17f);
    float la = a + r.range(-0.5f, 0.5f);
    float lm = (i == 0 ? 0.03f : 0.08f) * s.h;
    s.lean = vec3(std::cos(la) * lm, 0, std::sin(la) * lm);
    s.depth = r.range(0.12f, 0.22f);
    s.ph = r.range(0, 2 * PI);
    s.twist = r.range(-0.6f, 0.6f);
    s.nf = r.irange(4, 6);
  }
  std::sort(sp, sp + ns, [](const Spire& a, const Spire& b) { return a.h > b.h; });
  float bodyR = r.range(1.2f, 1.45f), bodyH = H * r.range(0.2f, 0.28f), bodyPh = r.range(0, 2 * PI);
  int bodyFl = r.irange(7, 9);

  vec3 dark(0.44f, 0.25f, 0.16f), mid(0.58f, 0.34f, 0.21f), light(0.68f, 0.45f, 0.29f);
  auto clay = [&](float y, float groove) {
    float f = clampf(y / H, 0, 1);
    vec3 c = f < 0.35f ? lerp(dark, mid, f / 0.35f) : lerp(mid, light, (f - 0.35f) / 0.65f);
    float band = 0.5f + 0.5f * std::sin(y * 7.0f);
    return c * (0.95f + 0.05f * band) * (1.0f - 0.22f * groove);
  };
  bool flutes = detail == 0;
  // wide base mound with buttress ridges
  {
    int N = lodPick(detail, 14, 8, 6);
    int K = lodPick(detail, 4, 3, 2);
    float rot = bodyPh;
    std::vector<vec3> prev;
    for (int k = 0; k < K; k++) {
      float f = (float)k / (K - 1);
      float y = lerpf(-0.3f, bodyH, f);
      float rad = bodyR * (1.0f - 0.6f * std::sqrt(f)) * (k == 0 ? 1.05f : 1.0f);
      auto irr = [&](float a) {
        float g = 0.5f + 0.5f * std::cos(bodyFl * a + bodyPh);
        return (flutes || detail == 1 ? 1.0f - 0.16f * (1.0f - g) : 1.0f) * (1.0f + 0.06f * std::sin(2 * a + bodyPh));
      };
      std::vector<vec3> ring = hRing(vec3(0, y, 0), rad, rad, rot, N, irr);
      if (k > 0)
        stitch(m, prev, ring, [&](int i) {
          float a = rot + ((float)i + 0.5f) / N * 2 * PI;
          return clay(y, flutes ? 0.5f - 0.5f * std::cos(bodyFl * a + bodyPh) : 0.0f);
        });
      prev = ring;
    }
  }
  // fluted spires / chimneys
  int nsp = detail >= 2 ? std::min(ns, 4) : ns;
  for (int si = 0; si < nsp; si++) {
    const Spire& s = sp[si];
    bool small = s.h < 2.0f;
    int N = lodPick(detail, si == 0 ? 12 : 10, 7, 5);
    int K = lodPick(detail, si == 0 ? 9 : (small ? 5 : 7), 4, 3);
    float rot = s.ph;
    std::vector<vec3> prev;
    for (int k = 0; k <= K; k++) {
      float f = (float)k / K;  // the last ring carries the rounded tip
      float y = s.pos.y + f * s.h;
      float fb = 1.0f - f;
      float rad = lerpf(s.rb, s.rt, std::pow(f, 0.75f)) * (1.0f + 0.4f * fb * fb * fb) *
                  (1.0f + 0.08f * std::sin(f * 8.0f + s.ph) + 0.05f * std::sin(f * 19.0f + s.ph * 2.0f));
      vec3 c = s.pos + s.lean * (f * f) + vec3(0, f * s.h, 0);
      float tw = s.twist * f;
      auto irr = [&](float a) {
        if (!flutes) return 1.0f + 0.05f * std::sin(3 * a + s.ph);
        float g = 0.5f + 0.5f * std::cos(s.nf * a + s.ph + tw);
        return 1.0f - s.depth * (1.0f - g) * (1.0f - 0.5f * f);
      };
      std::vector<vec3> ring = hRing(c, rad, rad, rot, N, irr);
      if (k > 0)
        stitch(m, prev, ring, [&](int i) {
          float a = rot + ((float)i + 0.5f) / N * 2 * PI;
          float g = flutes ? 0.5f - 0.5f * std::cos(s.nf * a + s.ph + tw) : 0.0f;
          return clay(y, g * 0.8f);
        });
      prev = ring;
    }
    vec3 apex = s.pos + s.lean + vec3(0, s.h + s.rt * 0.9f, 0);
    capTop(m, prev, apex, [&](int) { return clay(s.pos.y + s.h, 0.0f) * 1.02f; });
  }
}

// ---------------------------------------------------------------- banded sandstone hoodoo
void buildHoodoo(MeshData& m, Rng& r, int detail) {
  float H = r.range(7.5f, 10.0f);
  float u = r.uniform();
  int np = u < 0.5f ? 1 : (u < 0.82f ? 2 : 3);
  // strata are shared by all pillars (absolute heights) so the bands line up across fused columns
  static const vec3 PAL[4] = {vec3(0.74f, 0.42f, 0.24f), vec3(0.82f, 0.68f, 0.52f), vec3(0.62f, 0.30f, 0.20f),
                              vec3(0.78f, 0.54f, 0.36f)};
  const int MB = 16;
  float yb[MB + 1];
  float hard[MB];
  int colI[MB];
  int nb = 0;
  yb[0] = -0.4f;
  int pat = r.irange(0, 3);
  while (nb < MB && yb[nb] < H) {
    yb[nb + 1] = yb[nb] + r.range(0.55f, 1.3f);
    hard[nb] = r.range(-1.0f, 1.0f);
    colI[nb] = (pat + nb + (r.uniform() < 0.25f ? 1 : 0)) % 4;
    nb++;
  }
  struct Pillar { vec3 pos, lean; float h, R0, capH, capR, rot, ph[4]; } pl[3];
  for (int i = 0; i < np; i++) {
    Pillar& p = pl[i];
    float a = r.range(0, 2 * PI), d = i == 0 ? 0.0f : r.range(1.4f, 2.0f);
    p.pos = vec3(std::cos(a) * d, 0, std::sin(a) * d);
    float tot = i == 0 ? H : H * r.range(0.45f, 0.78f);
    p.capH = r.range(0.8f, 1.25f) * (i == 0 ? 1.0f : 0.8f);
    p.h = tot - p.capH;
    p.R0 = r.range(1.25f, 1.55f) * (i == 0 ? 1.0f : r.range(0.7f, 0.85f));
    p.capR = p.R0 * r.range(0.8f, 1.0f);
    float la = r.range(0, 2 * PI), lm = r.range(0.1f, 0.4f);
    p.lean = vec3(std::cos(la) * lm, 0, std::sin(la) * lm);
    p.rot = r.range(0, 2 * PI);
    for (float& f : p.ph) f = r.range(0, 2 * PI);
  }
  vec3 capCol(0.42f, 0.30f, 0.24f), talus(0.64f, 0.45f, 0.30f);
  int N = lodPick(detail, np == 3 ? 8 : 10, 6, 5);
  for (int pi = 0; pi < np; pi++) {
    const Pillar& p = pl[pi];
    auto trend = [&](float y) {
      float f = clampf(y / p.h, 0, 1);
      return p.R0 * (1.0f - 0.36f * f) * (1.0f - 0.38f * smoothstepf(0.72f, 1.0f, f));
    };
    auto centre = [&](float y) {
      float f = clampf(y / p.h, 0, 1);
      return p.pos + p.lean * (f * f) + vec3(0, y, 0);
    };
    auto irr = [&](float a) { return 1.0f + 0.09f * std::sin(2 * a + p.ph[0]) + 0.05f * std::sin(3 * a + p.ph[1]); };
    auto bandOf = [&](float y) {
      int k = 0;
      while (k + 1 < nb && yb[k + 1] <= y) k++;
      return k;
    };
    // column rings: (y, radius multiplier)
    std::vector<std::pair<float, float>> rings;
    if (detail == 0) {
      for (int k = 0; k < nb && yb[k] < p.h; k++) {
        float s = 1.0f + 0.11f * hard[k];
        rings.push_back({yb[k], s * 0.95f});
        float ym = std::min((yb[k] + yb[k + 1]) * 0.5f, p.h);
        if (ym < p.h - 0.05f) rings.push_back({ym, s * 1.02f});
      }
    } else if (detail == 1) {
      for (int k = 0; k < nb && yb[k] < p.h; k++) rings.push_back({yb[k], 1.0f + 0.11f * hard[k]});
    } else {
      rings = {{-0.4f, 1.0f}, {p.h * 0.5f, 1.0f}, {p.h * 0.82f, 1.0f}};
    }
    rings.push_back({p.h, 0.95f});
    std::vector<vec3> prev;
    for (size_t k = 0; k < rings.size(); k++) {
      float y = rings[k].first;
      float rad = trend(y) * rings[k].second;
      std::vector<vec3> ring = hRing(centre(y), rad, rad, p.rot, N, irr);
      if (k > 0) {
        float ym = (rings[k - 1].first + y) * 0.5f;
        int bk = bandOf(ym);
        vec3 bc = PAL[colI[bk]];
        if (detail >= 2) {  // far: average of the bands covered by this coarse segment
          vec3 acc(0);
          int cnt = 0;
          for (int q = 0; q < nb; q++) {
            float yq = (yb[q] + yb[q + 1]) * 0.5f;
            if (yq >= rings[k - 1].first && yq < y) { acc += PAL[colI[q]]; cnt++; }
          }
          if (cnt) bc = acc / (float)cnt;
        }
        stitch(m, prev, ring, [&](int i) { return jitterColor(r, bc * (0.96f + 0.04f * (float)(i & 1)), 0.04f); });
      }
      prev = ring;
    }
    // cap rock: undercut, wider, darker; slightly tilted
    {
      float y0 = p.h - 0.05f;
      vec3 c0 = centre(p.h);
      auto capIrr = [&](float a) { return 1.0f + 0.15f * std::sin(2 * a + p.ph[2]) + 0.08f * std::sin(3 * a + p.ph[3]); };
      float tilt = 0.12f;
      vec3 tdir(std::cos(p.ph[2]), 0, std::sin(p.ph[2]));
      auto capRing = [&](float dy, float rr) {
        std::vector<vec3> ring = hRing(c0 + vec3(0, dy, 0), p.capR * rr, p.capR * rr, p.rot + 0.3f, N, capIrr);
        for (vec3& q : ring) q.y += dot(q - c0, tdir) * tilt;
        return ring;
      };
      std::vector<vec3> cr0 = capRing(y0 - p.h, 0.62f);
      std::vector<vec3> cr1 = capRing(p.capH * 0.4f, 1.0f);
      vec3 apex = c0 + vec3(0, p.capH * 1.05f, 0) + tdir * 0.1f;
      auto cc = [&](int) { return jitterColor(r, capCol, 0.06f); };
      auto ccTop = [&](int) { return jitterColor(r, capCol * 1.12f, 0.06f); };
      // underside (joins the neck)
      if (detail < 2) {
        stitch(m, prev, cr0, [&](int) { return capCol * 0.8f; });
        stitch(m, cr0, cr1, cc);
      } else {
        stitch(m, prev, cr1, cc);
      }
      if (detail == 0) {
        std::vector<vec3> cr2 = capRing(p.capH * 0.82f, 0.78f);
        stitch(m, cr1, cr2, cc);
        capTop(m, cr2, apex, ccTop);
      } else {
        capTop(m, cr1, apex, ccTop);
      }
    }
    // talus skirt of fallen debris around the foot (far LOD: main pillar only)
    if (detail < 2 || pi == 0) {
      int Ns = lodPick(detail, 12, 7, 5);
      auto irr2 = [&](float a) { return 1.0f + 0.15f * std::sin(3 * a + p.ph[1]) + 0.08f * std::sin(5 * a + p.ph[3]); };
      std::vector<vec3> r0 = hRing(p.pos + vec3(0, -0.15f, 0), p.R0 * 1.9f, p.R0 * 1.9f, p.rot, Ns, irr2);
      std::vector<vec3> r2 = hRing(p.pos + vec3(0, 0.6f, 0), p.R0 * 0.92f, p.R0 * 0.92f, p.rot, Ns, irr);
      if (detail == 0) {
        std::vector<vec3> r1 = hRing(p.pos + vec3(0, 0.18f, 0), p.R0 * 1.35f, p.R0 * 1.35f, p.rot, Ns, irr2);
        stitch(m, r0, r1, [&](int) { return jitterColor(r, talus, 0.07f); });
        stitch(m, r1, r2, [&](int) { return jitterColor(r, talus * 0.95f, 0.07f); });
      } else {
        stitch(m, r0, r2, [&](int) { return jitterColor(r, talus, 0.05f); });
      }
    }
  }
}

// ---------------------------------------------------------------- sea stack
namespace {
struct StackParams {
  vec3 pos;
  float top, Rb, Rt, ez, rot, ph[4];
  vec3 lean;
  bool grass;
};
// Layered rock pillar from y = -6 to p.top. Strata heights are shared (absolute) between stacks.
void seaStackPillar(MeshData& m, Rng& r, const StackParams& p, const float* yb, const float* hard, const int* colI,
                    int nb, int detail, const int* guanoI, int nGuano, float guanoDepth) {
  static const vec3 ROCK[4] = {vec3(0.48f, 0.43f, 0.37f), vec3(0.58f, 0.53f, 0.46f), vec3(0.40f, 0.36f, 0.32f),
                               vec3(0.55f, 0.52f, 0.47f)};
  vec3 algae(0.28f, 0.31f, 0.24f), guano(0.88f, 0.88f, 0.84f), grassC(0.33f, 0.44f, 0.19f), soil(0.40f, 0.34f, 0.26f);
  int N = lodPick(detail, 14, 8, 6);
  float y0 = -6.0f, H = p.top - y0;
  auto trend = [&](float y) {
    float f = clampf((y - y0) / H, 0, 1);
    float notch = 1.0f - 0.12f * (1.0f - smoothstepf(0.0f, 1.6f, std::fabs(y - 0.6f)));  // wave-cut notch
    return lerpf(p.Rb, p.Rt, std::pow(f, 0.8f)) * notch;
  };
  auto centre = [&](float y) {
    float f = clampf((y - y0) / H, 0, 1);
    return p.pos + p.lean * (f * f) + vec3(0, y, 0);
  };
  auto irr = [&](float a) {
    return 1.0f + 0.16f * std::sin(2 * a + p.ph[0]) + 0.08f * std::sin(3 * a + p.ph[1]) + 0.05f * std::sin(5 * a + p.ph[2]);
  };
  std::vector<std::pair<float, float>> rings;  // (y, radius multiplier)
  int step = lodPick(detail, 1, 2, 4);
  for (int k = 0; k < nb && yb[k] < p.top - 0.5f; k += step) rings.push_back({yb[k], 1.0f + 0.1f * hard[k]});
  rings.push_back({p.top, 0.97f});
  float rough = lodPick(detail, 10, 6, 0) * 0.01f;
  std::vector<vec3> prev;
  for (size_t k = 0; k < rings.size(); k++) {
    float y = rings[k].first;
    float rad = trend(y) * rings[k].second;
    std::vector<vec3> ring = hRing(centre(y), rad, rad * p.ez, p.rot, N, irr);
    if (rough > 0 && k + 1 < rings.size() && k > 0)
      for (vec3& q : ring) {
        vec3 c = centre(y);
        q = c + (q - c) * (1.0f + r.range(-rough, rough));
        q.y += r.range(-0.15f, 0.15f);
      }
    if (k > 0) {
      float ylo = rings[k - 1].first, yhi = y, ym = (ylo + yhi) * 0.5f;
      int bk = 0;
      while (bk + 1 < nb && yb[bk + 1] <= ym) bk++;
      vec3 base = ROCK[colI[bk]];
      stitch(m, prev, ring, [&](int i) {
        vec3 c = jitterColor(r, base, 0.06f);
        if (ym < 1.0f) c = lerp(c, algae, clampf((1.0f - ym) * 0.35f, 0, 0.7f));  // wet, algae-covered foot
        for (int g = 0; g < nGuano; g++)
          if (i == guanoI[g] % N) {
            float depth = (p.top - ym) / guanoDepth;
            if (depth < 1.0f) c = lerp(c, guano, 0.7f * (1.0f - depth));
          }
        return c;
      });
    }
    prev = ring;
  }
  // top: grassy cap with a slight overhanging turf lip, or bare guano-stained rock
  vec3 c = centre(p.top);
  float rt = trend(p.top) * 0.97f;
  if (p.grass) {
    std::vector<vec3> lip = hRing(c + vec3(0, 0.35f, 0), rt * 1.03f, rt * 1.03f * p.ez, p.rot, N, irr);
    stitch(m, prev, lip, [&](int) { return jitterColor(r, soil, 0.08f); });
    if (detail < 2) {
      std::vector<vec3> d1 = hRing(c + vec3(0, 1.0f, 0), rt * 0.72f, rt * 0.72f * p.ez, p.rot, N, irr);
      stitch(m, lip, d1, [&](int) { return jitterColor(r, grassC, 0.12f); });
      capTop(m, d1, c + vec3(0, 1.45f, 0), [&](int) { return jitterColor(r, grassC * 1.08f, 0.1f); });
    } else {
      capTop(m, lip, c + vec3(0, 1.3f, 0), [&](int) { return grassC; });
    }
  } else {
    capTop(m, prev, c + vec3(0, rt * 0.35f, 0), [&](int i) {
      return jitterColor(r, (i & 1) ? lerp(ROCK[1], guano, 0.5f) : ROCK[3], 0.06f);
    });
  }
}
}  // namespace

void buildSeaStack(MeshData& m, Rng& r, int detail) {
  float top = r.range(21.0f, 27.0f);
  StackParams main;
  main.pos = vec3(0);
  main.top = top;
  main.Rb = r.range(6.0f, 7.5f);
  main.Rt = main.Rb * r.range(0.6f, 0.8f);
  main.ez = r.range(0.65f, 0.85f);
  main.rot = r.range(0, 2 * PI);
  for (float& f : main.ph) f = r.range(0, 2 * PI);
  float la = r.range(0, 2 * PI), lm = r.range(0.3f, 1.2f);
  main.lean = vec3(std::cos(la) * lm, 0, std::sin(la) * lm);
  main.grass = true;
  // strata (absolute heights)
  const int MB = 24;
  float yb[MB + 1], hard[MB];
  int colI[MB], nb = 0;
  yb[0] = -6.0f;
  while (nb < MB && yb[nb] < top + 1) {
    yb[nb + 1] = yb[nb] + r.range(1.3f, 2.6f);
    hard[nb] = r.range(-1.0f, 1.0f);
    colI[nb] = r.irange(0, 3);
    nb++;
  }
  int guanoI[4], nGuano = r.irange(2, 4);
  for (int i = 0; i < 4; i++) guanoI[i] = r.irange(0, 40);
  float guanoDepth = r.range(5.0f, 10.0f);
  // variant: 0 none, 1 natural arch at the base, 2 second smaller stack
  float vu = r.uniform();
  int variant = vu < 0.35f ? 1 : (vu < 0.7f ? 2 : 0);
  float exA = r.range(0, 2 * PI);
  // arch params
  float span = r.range(8.0f, 11.0f), archH = r.range(6.0f, 8.5f), archW = r.range(4.0f, 5.5f), archT = r.range(2.8f, 3.6f);
  // second stack params
  StackParams sec;
  sec.top = top * r.range(0.3f, 0.55f);
  sec.Rb = main.Rb * r.range(0.45f, 0.6f);
  sec.Rt = sec.Rb * r.range(0.55f, 0.8f);
  sec.ez = r.range(0.75f, 1.0f);
  sec.rot = r.range(0, 2 * PI);
  for (float& f : sec.ph) f = r.range(0, 2 * PI);
  float sd = main.Rb + sec.Rb + r.range(1.5f, 3.5f);
  sec.pos = vec3(std::cos(exA) * sd, 0, std::sin(exA) * sd);
  sec.lean = vec3(std::cos(exA) * 0.4f, 0, std::sin(exA) * 0.4f);
  sec.grass = sec.top > 9.0f;
  int gs[4];
  for (int i = 0; i < 4; i++) gs[i] = r.irange(0, 40);

  seaStackPillar(m, r, main, yb, hard, colI, nb, detail, guanoI, nGuano, guanoDepth);
  if (variant == 2) seaStackPillar(m, r, sec, yb, hard, colI, nb, detail, gs, 2, 3.0f);
  if (variant == 1) {
    // natural arch: a thick bent tube of rock leaving the stack side and plunging back into the sea
    vec3 dir(std::cos(exA), 0, std::sin(exA)), side(-dir.z, 0, dir.x);
    vec3 C = dir * (main.Rb * 0.3f + span * 0.5f);
    int K = lodPick(detail, 11, 7, 5);
    std::vector<vec3> path;
    path.push_back(C - dir * (span * 0.5f) + vec3(0, -6.0f, 0));
    for (int k = 0; k < K; k++) {
      float th = (float)k / (K - 1) * PI;
      path.push_back(C - dir * (std::cos(th) * span * 0.5f) + vec3(0, std::sin(th) * archH + 0.5f, 0));
    }
    path.push_back(C + dir * (span * 0.5f + 0.3f) + vec3(0, -6.0f, 0));
    int S = lodPick(detail, 6, 5, 4);
    std::vector<std::vector<vec3>> rings(path.size());
    for (size_t k = 0; k < path.size(); k++) {
      vec3 t = k == 0 ? path[1] - path[0] : (k + 1 == path.size() ? path[k] - path[k - 1] : path[k + 1] - path[k - 1]);
      t = normalize(t);
      vec3 nrm = normalize(cross(side, t));  // in the arch plane, perpendicular to the tangent
      float thick = archT * (k == 0 || k + 1 == path.size() ? 1.5f : 1.0f);
      float wide = archW * (k == 0 || k + 1 == path.size() ? 1.3f : 1.0f);
      for (int i = 0; i < S; i++) {
        float a = (float)i / S * 2 * PI + 0.4f;
        rings[k].push_back(path[k] + side * (std::cos(a) * wide * 0.5f) + nrm * (std::sin(a) * thick * 0.5f));
      }
    }
    static const vec3 ROCK[4] = {vec3(0.48f, 0.43f, 0.37f), vec3(0.58f, 0.53f, 0.46f), vec3(0.40f, 0.36f, 0.32f),
                                 vec3(0.55f, 0.52f, 0.47f)};
    for (size_t k = 0; k + 1 < rings.size(); k++) {
      vec3 inside = (path[k] + path[k + 1]) * 0.5f;
      for (int i = 0; i < S; i++) {
        int j = (i + 1) % S;
        vec3 a = rings[k][i], b = rings[k][j], c = rings[k + 1][j], d = rings[k + 1][i];
        float ym = (a.y + c.y) * 0.5f;
        int bk = 0;
        while (bk + 1 < nb && yb[bk + 1] <= ym) bk++;
        vec3 col = jitterColor(r, ROCK[colI[bk]], 0.06f);
        if (ym < 1.0f) col = lerp(col, vec3(0.28f, 0.31f, 0.24f), clampf((1.0f - ym) * 0.35f, 0, 0.7f));
        if (a.y > path[k].y + 0.3f && ym > archH * 0.7f) col = lerp(col, vec3(0.33f, 0.44f, 0.19f), 0.45f);  // turf on top
        flatTriOut(m, a, b, c, col, 0, 0, 0, inside);
        flatTriOut(m, a, c, d, col * 0.97f, 0, 0, 0, inside);
      }
    }
  }
}

// ---------------------------------------------------------------- glacial erratic boulder
void buildErratic(MeshData& m, Rng& r, int detail) {
  RockShape s;
  s.rad = vec3(r.range(3.0f, 3.6f), r.range(2.6f, 3.1f), r.range(2.6f, 3.2f));
  s.center = vec3(0, s.rad.y * r.range(0.58f, 0.66f), 0);
  s.draw(r, r.irange(7, 10), 0.6f, 0.86f, 5, 0.3f);
  s.drawRough(r, 0.035f);
  // lichen patches (unit-direction space)
  const int NL = 12;
  vec3 lDir[NL], lCol[NL];
  float lRad[NL];
  static const vec3 LICHEN[3] = {vec3(0.72f, 0.42f, 0.14f), vec3(0.50f, 0.55f, 0.24f), vec3(0.60f, 0.64f, 0.54f)};
  for (int i = 0; i < NL; i++) {
    vec3 d = randDir(r);
    d.y = std::fabs(d.y) * 0.8f + 0.1f;
    lDir[i] = normalize(d);
    lCol[i] = LICHEN[r.irange(0, 2)];
    lRad[i] = r.range(0.14f, 0.32f);
  }
  // a couple of broken-off fragments at its foot (LOD0/1)
  RockShape fr[3];
  int nfr = r.irange(1, 3);
  float fa0 = r.range(0, 2 * PI);
  for (int i = 0; i < nfr; i++) {
    float a = fa0 + r.range(-0.9f, 0.9f), d = s.rad.x * r.range(0.95f, 1.3f), sz = r.range(0.35f, 0.8f);
    fr[i].rad = vec3(sz * r.range(1.0f, 1.4f), sz * r.range(0.5f, 0.8f), sz);
    fr[i].center = vec3(std::cos(a) * d, fr[i].rad.y * 0.3f, std::sin(a) * d);
    fr[i].draw(r, 3, 0.55f, 0.85f, 2, 0.2f);
  }
  float tint = r.range(-0.03f, 0.03f);
  vec3 granite(0.50f + tint, 0.49f + tint * 0.5f, 0.47f);
  int sub = lodPick(detail, 3, 2, 1);
  float cy = s.center.y, ry = s.rad.y;
  rockMesh(m, s, sub, -0.15f, [&](vec3 c, vec3 n, vec3 ud) {
    vec3 col = granite * r.range(0.86f, 1.1f);  // speckled granite
    float h = clampf((c.y - cy) / ry * 0.5f + 0.5f, 0, 1);
    col = col * (0.72f + 0.32f * h);
    if (c.y < 0.3f) col = lerp(col, vec3(0.36f, 0.34f, 0.30f), 0.4f);  // earthy foot
    if (n.y > -0.1f)
      for (int i = 0; i < NL; i++) {
        float d = length(ud - lDir[i]);
        if (d < lRad[i]) {
          float p = 1.0f - d / lRad[i];
          if (detail >= 1 || r.uniform() < 0.2f + 0.7f * p) col = lerp(col, lCol[i], 0.5f + 0.3f * p);
          break;
        }
      }
    return col;
  });
  if (detail < 2)
    for (int i = 0; i < nfr; i++)
      rockMesh(m, fr[i], detail == 0 && i == 0 ? 1 : 0, -0.1f, [&](vec3, vec3 n, vec3) { return granite * r.range(0.8f, 0.95f) * (0.85f + 0.15f * n.y); });
}

// ---------------------------------------------------------------- kopje: stacked granite boulders
void buildKopje(MeshData& m, Rng& r, int detail) {
  int nb = r.irange(3, 7);
  RockShape b[7];
  float hue[7];
  float baseA = r.range(0, 2 * PI);
  // big base pair
  for (int i = 0; i < 2; i++) {
    float a = baseA + i * PI + r.range(-0.3f, 0.3f);
    float rr = r.range(2.0f, 2.6f) * (i ? 0.85f : 1.0f);
    b[i].rad = vec3(rr * r.range(1.05f, 1.3f), rr * r.range(0.65f, 0.85f), rr);
    vec3 p(std::cos(a) * rr * 0.75f, 0, std::sin(a) * rr * 0.75f);
    b[i].center = p + vec3(0, b[i].rad.y * 0.7f, 0);
  }
  // stacked boulders: each rests on the highest boulder surface under it (ellipsoid approximation)
  for (int i = 2; i < nb; i++) {
    bool last = i == nb - 1;
    float rr = last ? r.range(0.9f, 1.3f) : r.range(1.1f, 1.7f);
    b[i].rad = vec3(rr * r.range(1.0f, 1.35f), rr * r.range(0.65f, 0.9f), rr);
    // middle boulders settle where they rest lowest among a few tries (a pile spreads out);
    // the last one is balanced on the very top
    float bestY = 1e9f;
    vec3 bestP(0);
    for (int t = 0; t < 4; t++) {
      float a = r.range(0, 2 * PI), d = last ? r.range(0.0f, 0.6f) : r.range(1.0f, 2.6f);
      vec3 p(std::cos(a) * d, 0, std::sin(a) * d);
      float y = b[i].rad.y * 0.85f;
      for (int j = 0; j < i; j++) y = std::max(y, b[j].topAt(p.x, p.z) + b[i].rad.y * 0.7f);
      if (last ? (t == 0 || y > bestY) : y < bestY) { bestY = y; bestP = p; }
    }
    b[i].center = bestP + vec3(0, bestY, 0);
  }
  for (int i = 0; i < nb; i++) {
    b[i].draw(r, r.irange(3, 5), 0.72f, 0.92f, 4, 0.15f);
    b[i].drawRough(r, 0.03f);
    hue[i] = r.range(-0.04f, 0.04f);
  }
  // grass tufts in the cracks: between pairs of touching boulders
  struct Tuft { vec3 p; float h, rot; } tufts[6];
  int nt = 0;
  for (int i = 0; i < nb && nt < 6; i++)
    for (int j = i + 1; j < nb && nt < 6; j++) {
      vec3 d = b[j].center - b[i].center;
      float dl = length(d);
      if (dl > (b[i].rad.x + b[j].rad.x) * 1.05f) continue;
      vec3 p = b[i].center + d * (b[i].rad.x / (b[i].rad.x + b[j].rad.x));
      p.y = std::max(b[i].topAt(p.x, p.z), b[j].topAt(p.x, p.z));
      if (p.y < -1e8f) p.y = std::min(b[i].center.y, b[j].center.y) + 0.3f;
      p.y = std::max(p.y - 0.25f, 0.0f);
      tufts[nt++] = {p, r.range(0.5f, 0.9f), r.range(0, 2 * PI)};
    }
  for (int t = 0; t < 2 && nt < 6; t++) {
    float a = r.range(0, 2 * PI);
    vec3 p(std::cos(a) * 3.2f, -0.05f, std::sin(a) * 3.2f);
    tufts[nt++] = {p, r.range(0.5f, 0.85f), r.range(0, 2 * PI)};
  }

  vec3 granite(0.58f, 0.49f, 0.46f), varnish(0.38f, 0.32f, 0.30f);
  for (int i = 0; i < nb; i++) {
    int sub = detail == 0 ? (i < 2 ? 2 : 1) : (detail == 1 ? (i < 4 ? 1 : 0) : 0);

    vec3 gc = granite + vec3(hue[i], hue[i] * 0.5f, 0);
    float cy = b[i].center.y, ry = b[i].rad.y;
    float ph = hue[i] * 100.0f;
    rockMesh(m, b[i], sub, -0.2f, [&](vec3 c, vec3 n, vec3 ud) {
      vec3 col = gc * r.range(0.93f, 1.06f);
      float h = clampf((c.y - cy) / ry * 0.5f + 0.5f, 0, 1);
      col = col * (0.7f + 0.34f * h);
      // dark rain streaks on the steep flanks
      float az = std::atan2(ud.z, ud.x);
      if (n.y < 0.55f && n.y > -0.3f && std::sin(az * 5.0f + ph) > 0.6f) col = lerp(col, varnish, 0.45f);
      if (c.y < 0.25f) col = col * 0.85f;
      return col;
    });
  }
  // dry grass tufts
  if (detail < 2) {
    int blades = detail == 0 ? 8 : 4;
    vec3 grassC(0.66f, 0.58f, 0.36f);
    for (int t = 0; t < nt; t++) {
      const Tuft& tf = tufts[t];
      for (int k = 0; k < blades; k++) {
        float a = tf.rot + (float)k / blades * 2 * PI;
        vec3 o(std::cos(a), 0, std::sin(a));
        vec3 sd(-o.z, 0, o.x);
        float w = detail ? 0.08f : 0.05f;
        vec3 tip = tf.p + o * (tf.h * 0.45f) + vec3(0, tf.h * (0.75f + 0.25f * (float)(k & 1)), 0);
        m.softTri(tf.p - sd * w, tf.p + sd * w, tip, grassC * (0.9f + 0.1f * (float)(k % 3)), 0, 0, 1.0f);
      }
    }
  }
}

// ---------------------------------------------------------------- kelp
void buildSeaweed(MeshData& m, Rng& r, int detail) {
  const int NF = 8;
  struct Frond { float a, lean, h, w, freq, amp, ph, twist, k, green; } f[NF];
  for (int i = 0; i < NF; i++) {
    f[i] = {r.range(0, 2 * PI), r.range(0.08f, 0.3f), r.range(1.8f, 3.3f), r.range(0.1f, 0.17f), r.range(1.2f, 2.2f),
            r.range(0.15f, 0.35f), r.range(0, 2 * PI), r.range(-2.5f, 2.5f), r.range(0.88f, 1.1f), r.range(0.0f, 1.0f)};
  }
  std::sort(f, f + NF, [](const Frond& a, const Frond& b) { return a.h > b.h; });
  vec3 stipe(0.32f, 0.26f, 0.12f), brown(0.46f, 0.37f, 0.16f), green(0.38f, 0.42f, 0.18f), edge(0.56f, 0.48f, 0.24f);
  int nf = lodPick(detail, NF, 6, 4);
  int segs = lodPick(detail, 11, 6, 4);
  float wMul = lodPick(detail, 10, 13, 16) * 0.1f;
  // holdfast: small dark root claws
  if (detail < 2) {
    int nh = detail == 0 ? 6 : 4;
    for (int i = 0; i < nh; i++) {
      float a = (float)i / nh * 2 * PI + f[0].a;
      vec3 o(std::cos(a), 0, std::sin(a)), sd(-o.z, 0, o.x);
      m.flatTri(vec3(0, 0.12f, 0) + sd * 0.03f, vec3(0, 0.12f, 0) - sd * 0.03f, o * 0.2f + vec3(0, -0.05f, 0),
                stipe * 0.8f, 0, 0, 0);
    }
  }
  for (int fi = 0; fi < nf; fi++) {
    const Frond& fr = f[fi];
    vec3 out(std::cos(fr.a), 0, std::sin(fr.a)), side(-out.z, 0, out.x);
    vec3 blade = lerp(brown, green, fr.green) * fr.k;
    auto centre = [&](float t) {
      return out * (0.03f + fr.lean * fr.h * t) + side * (fr.amp * std::sin(2 * PI * fr.freq * t + fr.ph) * t) +
             vec3(0, fr.h * t - 0.03f, 0);
    };
    auto width = [&](float t) {
      return (0.012f + fr.w * smoothstepf(0.04f, 0.25f, t) * (1.0f - 0.85f * smoothstepf(0.7f, 1.0f, t))) * wMul;
    };
    auto across = [&](float t) {
      float th = fr.a + PI * 0.5f + fr.twist * t;
      return vec3(std::cos(th), 0, std::sin(th));
    };
    uint32_t prev[3] = {0, 0, 0};
    for (int s = 0; s <= segs; s++) {
      float t = (float)s / segs;
      vec3 c = centre(t);
      vec3 tang = normalize(centre(std::min(1.0f, t + 0.02f)) - centre(std::max(0.0f, t - 0.02f)));
      vec3 ac = across(t);
      vec3 n = normalize(cross(tang, ac));
      vec3 sn = normalize(n + vec3(0, 0.5f, 0));  // soft, slightly upward normal (translucent blade)
      float w = width(t);
      float fl = std::pow(t, 1.2f);
      vec3 cc = t < 0.12f ? lerp(stipe, blade, t / 0.12f) : blade * (0.9f + 0.15f * t);
      uint32_t cur[3];
      if (detail == 0) {
        // ruffled edges: the edge vertices bob up and down along the blade
        float ruff = 0.035f * std::sin(t * 38.0f + fr.ph) * smoothstepf(0.1f, 0.3f, t);
        cur[0] = m.add(c - ac * w + n * ruff, sn, lerp(cc, edge, 0.35f), fl);
        cur[1] = m.add(c, sn, cc * 0.92f, fl);
        cur[2] = m.add(c + ac * w - n * ruff, sn, lerp(cc, edge, 0.35f), fl);
        if (s > 0) {
          m.tri(prev[0], prev[1], cur[1]);
          m.tri(prev[0], cur[1], cur[0]);
          m.tri(prev[1], prev[2], cur[2]);
          m.tri(prev[1], cur[2], cur[1]);
        }
      } else {
        cur[0] = m.add(c - ac * w, sn, cc, fl);
        cur[2] = m.add(c + ac * w, sn, cc, fl);
        if (s > 0) {
          m.tri(prev[0], prev[2], cur[2]);
          m.tri(prev[0], cur[2], cur[0]);
        }
      }
      for (int q = 0; q < 3; q++) prev[q] = cur[q];
    }
    // gas bladder where the stipe meets the blade
    if (detail == 0) tetra(m, centre(0.1f), 0.03f, vec3(0.52f, 0.48f, 0.22f), 0.1f);
  }
}

// ---------------------------------------------------------------- coral and sponge cluster
void buildCoral(MeshData& m, Rng& r, int detail) {
  static const vec3 PAL[6] = {vec3(0.88f, 0.44f, 0.56f), vec3(0.92f, 0.52f, 0.24f), vec3(0.56f, 0.34f, 0.66f),
                              vec3(0.90f, 0.78f, 0.30f), vec3(0.82f, 0.30f, 0.28f), vec3(0.72f, 0.26f, 0.46f)};
  int base = r.irange(0, 5);
  auto pick = [&](int off) { return PAL[(base + off) % 6]; };
  // dead-coral rubble mound tying the cluster together
  RockShape rub;
  rub.rad = vec3(r.range(0.32f, 0.42f), r.range(0.12f, 0.18f), r.range(0.3f, 0.4f));
  rub.center = vec3(0, -0.04f, 0);
  rub.draw(r, 2, 0.75f, 0.9f, 3, 0.25f);
  // brain coral (grooved dome) + plain boulder coral dome
  struct Dome { vec3 c; float rad, ph; int col; } dm[2];
  for (int i = 0; i < 2; i++) {
    float a = r.range(0, 2 * PI), d = r.range(0.32f, 0.5f);
    float rad = i == 0 ? r.range(0.24f, 0.34f) : r.range(0.13f, 0.2f);
    dm[i] = {vec3(std::cos(a) * d, -rad * 0.2f, std::sin(a) * d), rad, r.range(0, 2 * PI), r.irange(0, 5)};
  }
  // branching (staghorn) colony: 5 primaries each forking in two
  float stA = r.range(0, 2 * PI);
  vec3 stBase(std::cos(stA) * 0.22f, 0.05f, std::sin(stA) * 0.22f);
  const int NP = 5;
  struct Br { float a, el, len, fa[2], fel[2], flen[2]; } br[NP];
  for (int i = 0; i < NP; i++) {
    br[i].a = stA + (float)i / NP * 2 * PI + r.range(-0.35f, 0.35f);
    br[i].el = r.range(0.7f, 1.2f);
    br[i].len = r.range(0.3f, 0.45f);
    for (int k = 0; k < 2; k++) {
      br[i].fa[k] = br[i].a + (k ? 1.0f : -1.0f) * r.range(0.3f, 0.7f);
      br[i].fel[k] = r.range(0.95f, 1.45f);
      br[i].flen[k] = r.range(0.3f, 0.55f);
    }
  }
  int stCol = r.irange(0, 5);
  // tube sponges (flaring vases)
  const int NT = 3;
  struct Tube { vec3 p; float h, rad, lean, la; } tb[NT];
  float spA = stA + PI + r.range(-0.6f, 0.6f);
  vec3 spBase(std::cos(spA) * 0.3f, -0.02f, std::sin(spA) * 0.3f);
  for (int i = 0; i < NT; i++) {
    float a = r.range(0, 2 * PI), d = i == 0 ? 0.0f : r.range(0.08f, 0.14f);
    tb[i] = {spBase + vec3(std::cos(a) * d, 0, std::sin(a) * d), i == 0 ? r.range(0.75f, 1.1f) : r.range(0.35f, 0.65f),
             r.range(0.05f, 0.08f), r.range(0.05f, 0.25f), a};
  }
  int spCol = r.irange(0, 5);
  // sea fan
  float fanA = r.range(0, 2 * PI), fanR = r.range(0.55f, 0.8f);
  float fanPos = spA + r.range(1.2f, 2.0f);
  vec3 fanBase(std::cos(fanPos) * 0.42f, -0.02f, std::sin(fanPos) * 0.42f);
  int fanCol = r.irange(0, 5);

  // --- rubble base
  vec3 rubC(0.50f, 0.46f, 0.42f);
  if (detail < 2)
    rockMesh(m, rub, 0, -0.03f, [&](vec3, vec3 n, vec3) { return rubC * r.range(0.85f, 1.05f) * (0.8f + 0.2f * n.y); });
  // --- domes
  for (int i = 0; i < 2; i++) {
    const Dome& d = dm[i];
    if (detail >= 2 && i == 1) break;
    vec3 col = pick(d.col);
    float ph = d.ph;
    bool brain = i == 0;
    int rings = brain ? lodPick(detail, 3, 2, 1) : lodPick(detail, 2, 1, 1);
    int segs = brain ? lodPick(detail, 10, 6, 5) : lodPick(detail, 7, 5, 4);
    dome(m, d.c, vec3(d.rad, d.rad * 0.8f, d.rad), 0.0f, rings, segs, ph,
         [&](float az, float el) { return brain ? 1.0f + 0.04f * std::sin(az * 5.0f + el * 7.0f + ph) : 1.0f; },
         [&](float az, float el) {
           if (!brain || detail > 0) return col * 0.92f;
           float g = std::sin(az * 5.0f + el * 7.0f + ph + std::sin(el * 4.0f + az * 3.0f) * 1.6f);
           return col * (0.68f + 0.3f * (g > 0 ? 1.0f : 0.0f));
         });
  }
  // --- staghorn
  {
    vec3 col = pick(stCol + 1), tip = clampColor(col * 1.15f + vec3(0.1f));
    auto branch = [&](vec3 a, vec3 b, float r0, float r1, int segs, bool cap) {
      tubeCol(
          m, {a, b}, [&](float t, float) { return lerpf(r0, r1, t); }, segs,
          [&](float t, float) { return lerp(col, tip, t); }, 0, 0, false, cap, tip);
    };
    int np = lodPick(detail, NP, NP, 3);
    for (int i = 0; i < np; i++) {
      const Br& b = br[i];
      vec3 d(std::cos(b.a) * std::cos(b.el), std::sin(b.el), std::sin(b.a) * std::cos(b.el));
      vec3 e = stBase + d * b.len;
      if (detail >= 2) {
        // far: one flat blade per primary + fork, reaching the fork tip height
        vec3 d2(std::cos(b.fa[0]) * std::cos(b.fel[0]), std::sin(b.fel[0]), std::sin(b.fa[0]) * std::cos(b.fel[0]));
        vec3 tipP = e + d2 * b.flen[0];
        vec3 sd = normalize(cross(tipP - stBase, vec3(0, 1, 0))) * 0.07f;
        m.softTri(stBase - sd, stBase + sd, tipP, col, 0, 0, 0, 0.3f);
        continue;
      }
      branch(stBase, e, 0.045f, 0.035f, 3, false);
      for (int k = 0; k < 2; k++) {
        vec3 d2(std::cos(b.fa[k]) * std::cos(b.fel[k]), std::sin(b.fel[k]), std::sin(b.fa[k]) * std::cos(b.fel[k]));
        vec3 f0 = e - d * 0.02f, f1 = e + d2 * b.flen[k];
        if (detail == 0) {
          branch(f0, f1, 0.033f, 0.016f, 3, false);
        } else if (k == 0) {
          vec3 sd = normalize(cross(f1 - f0, vec3(0, 1, 0))) * 0.035f;
          m.softTri(f0 - sd, f0 + sd, f1, tip, 0, 0, 0, 0.3f);
        }
      }
    }
  }
  // --- tube sponges: flaring vases with a dark interior
  {
    vec3 col = pick(spCol + 2);
    int S = lodPick(detail, 5, 4, 3);
    for (int i = 0; i < NT; i++) {
      const Tube& t = tb[i];
      vec3 top = t.p + vec3(std::cos(t.la) * t.lean * t.h, t.h, std::sin(t.la) * t.lean * t.h);
      std::vector<vec3> o0(S), o1(S), i1(S);
      for (int k = 0; k < S; k++) {
        float a = (float)k / S * 2 * PI + t.la;
        vec3 d(std::cos(a), 0, std::sin(a));
        o0[k] = t.p + d * (t.rad * 0.8f);
        o1[k] = top + d * (t.rad * 1.2f);
        i1[k] = top + d * (t.rad * 0.85f) - vec3(0, 0.015f, 0);
      }
      vec3 c = col * (0.9f + 0.1f * (float)i / NT);
      stitch(m, o0, o1, [&](int k) { return c * (0.85f + 0.08f * (float)(k & 1)); });
      if (detail == 0) {
        // rim and an inner wall going down into the dark cavity
        for (int k = 0; k < S; k++) {
          int j = (k + 1) % S;
          m.flatTri(o1[k], o1[j], i1[j], c * 1.08f, 0, 0, 0);
          m.flatTri(o1[k], i1[j], i1[k], c * 1.08f, 0, 0, 0);
          vec3 dk = i1[k] + (t.p - top) * 0.5f, dj = i1[j] + (t.p - top) * 0.5f;
          m.flatTri(i1[k], i1[j], dj, c * 0.3f, 0, 0, 0);
          m.flatTri(i1[k], dj, dk, c * 0.3f, 0, 0, 0);
        }
      } else if (detail == 1) {
        vec3 cc = top - vec3(0, 0.04f, 0);
        for (int k = 0; k < S; k++) m.flatTri(o1[k], o1[(k + 1) % S], cc, c * 0.3f, 0, 0, 0);
      }
    }
  }
  // --- sea fan: flat lacy fan in a vertical plane, swaying a little
  {
    vec3 col = pick(fanCol + 3);
    vec3 dir(std::cos(fanA), 0, std::sin(fanA));
    int nsec = lodPick(detail, 7, 4, 2);
    std::vector<vec3> outer(nsec + 1), inner(nsec + 1);
    for (int k = 0; k <= nsec; k++) {
      float a = lerpf(0.3f, PI - 0.3f, (float)k / nsec);
      float rr = fanR * (0.85f + 0.15f * std::sin(a * 3.0f + fanA));
      outer[k] = fanBase + dir * (std::cos(a) * rr) + vec3(0, std::sin(a) * rr + 0.08f, 0);
      inner[k] = fanBase + dir * (std::cos(a) * rr * 0.45f) + vec3(0, std::sin(a) * rr * 0.45f + 0.07f, 0);
    }
    vec3 stalkTop = fanBase + vec3(0, 0.08f, 0);
    for (int k = 0; k < nsec; k++) {
      vec3 c = col * ((k & 1) ? 0.82f : 1.0f);
      if (detail == 0) {
        m.softTri(stalkTop, inner[k], inner[k + 1], c * 0.85f, 0.0f, 0.12f, 0.12f, 0.3f);
        m.softTri(inner[k], outer[k], outer[k + 1], c, 0.12f, 0.3f, 0.3f, 0.3f);
        m.softTri(inner[k], outer[k + 1], inner[k + 1], c * 0.9f, 0.12f, 0.3f, 0.12f, 0.3f);
      } else {
        m.softTri(stalkTop, outer[k], outer[k + 1], c, 0.0f, 0.3f, 0.3f, 0.3f);
      }
    }
    if (detail == 0) {
      vec3 sd = vec3(-dir.z, 0, dir.x) * 0.02f;
      m.flatTri(fanBase - sd - dir * 0.02f, fanBase + sd + dir * 0.02f, stalkTop, col * 0.6f, 0, 0, 0);
    }
  }
}

// ---------------------------------------------------------------- tall kelp stand (cool shelves)
// A holdfast with 4-6 long stipes (6-11 m) rising towards the light, each a twisting ribbon that widens into a
// long golden-brown blade, with short side blades and a gas float. Long thin ribbons: cheap, but they fill the
// water column.
void buildKelpStand(MeshData& m, Rng& r, int detail) {
  vec3 stipeC(0.30f, 0.25f, 0.11f), bladeC(0.50f, 0.40f, 0.15f), tipC(0.58f, 0.50f, 0.20f), floatC(0.55f, 0.47f, 0.20f);
  const int NS = 6;
  struct Stipe { float a, lean, h, amp, ph, freq, k, off, bl[16]; } st[NS];
  int nAll = r.irange(4, NS);
  for (int i = 0; i < NS; i++) {
    st[i] = {r.range(0, 2 * PI), r.range(0.04f, 0.16f), r.range(6.0f, 11.0f), r.range(0.3f, 0.8f), r.range(0, 2 * PI),
             r.range(0.6f, 1.2f), r.range(0.85f, 1.1f), r.range(0.0f, 0.25f), {}};
    for (int b = 0; b < 16; b++) st[i].bl[b] = r.range(0.6f, 1.1f);
  }
  float holdA = r.range(0, 2 * PI);
  int ns = std::min(nAll, lodPick(detail, NS, 3, 2));
  int segs = lodPick(detail, 12, 7, 4);
  for (int si = 0; si < ns; si++) {
    const Stipe& S = st[si];
    vec3 out(std::cos(S.a), 0, std::sin(S.a)), side(-out.z, 0, out.x);
    vec3 base = out * S.off;
    auto centre = [&](float t) {
      return base + out * (S.lean * S.h * t) + side * (S.amp * std::sin(2 * PI * S.freq * t + S.ph) * t) +
             vec3(0, S.h * t, 0);
    };
    uint32_t p0 = 0, p1 = 0;
    for (int s = 0; s <= segs; s++) {
      float t = (float)s / segs;
      vec3 c = centre(t);
      float th = S.a + PI * 0.5f + t * 2.2f + S.ph;
      vec3 ac(std::cos(th), 0, std::sin(th));
      float w = 0.03f + 0.16f * smoothstepf(0.45f, 0.75f, t) * (1.0f - 0.7f * smoothstepf(0.9f, 1.0f, t));
      if (detail > 0) w *= 1.3f;
      vec3 n = normalize(cross(ac, vec3(0, 1, 0)) + vec3(0, 0.4f, 0));
      vec3 cc = lerp(stipeC, lerp(bladeC, tipC, t), smoothstepf(0.3f, 0.6f, t)) * S.k;
      uint32_t c0 = m.add(c - ac * w, n, cc, t), c1 = m.add(c + ac * w, n, cc, t);
      if (s > 0) { m.tri(p0, p1, c1); m.tri(p0, c1, c0); }
      p0 = c0; p1 = c1;
      // short alternate side blades along the lower two thirds
      if (detail < 2 && s > 0 && t < 0.7f && (s % 2 == 0)) {
        float bs = (s & 2) ? 1.0f : -1.0f;
        vec3 bdir = normalize(ac * bs + vec3(0, 0.9f, 0));
        float bl = S.bl[s & 15];
        vec3 tipP = c + bdir * bl;
        vec3 wv = normalize(cross(bdir, ac)) * 0.09f;
        m.softTri(c, c + bdir * (bl * 0.5f) + wv, tipP, bladeC * S.k * 0.95f, t, t + 0.05f, t + 0.1f, 0.4f);
        m.softTri(c, tipP, c + bdir * (bl * 0.5f) - wv, bladeC * S.k * 0.88f, t, t + 0.1f, t + 0.05f, 0.4f);
      }
    }
    if (detail == 0) tetra(m, centre(0.72f), 0.07f, floatC, 0.72f);
  }
  if (detail < 2) {  // holdfast: a low tangle of dark root claws
    for (int i = 0; i < 6; i++) {
      float a = (float)i / 6 * 2 * PI + holdA;
      vec3 o(std::cos(a), 0, std::sin(a)), sd(-o.z, 0, o.x);
      m.flatTri(vec3(0, 0.25f, 0) + sd * 0.05f, vec3(0, 0.25f, 0) - sd * 0.05f, o * 0.35f + vec3(0, -0.05f, 0),
                stipeC * 0.75f, 0, 0, 0);
    }
  }
}

// ---------------------------------------------------------------- gorgonian garden (warm reefs)
// Two or three large sea fans (1.1-2.2 m) all facing the same current, plus a few whip corals.
void buildSeaFans(MeshData& m, Rng& r, int detail) {
  static const vec3 PAL[5] = {vec3(0.62f, 0.20f, 0.42f), vec3(0.86f, 0.42f, 0.18f), vec3(0.90f, 0.74f, 0.26f),
                              vec3(0.70f, 0.20f, 0.22f), vec3(0.46f, 0.30f, 0.62f)};
  float face = r.range(0, 2 * PI);
  const int NF = 3, NW = 5;
  struct Fan { vec3 col; float a, pa, pd, R, ht; } fan[NF];
  for (int i = 0; i < NF; i++) {
    fan[i].col = PAL[r.irange(0, 4)] * r.range(0.85f, 1.05f);
    fan[i].a = face + r.range(-0.25f, 0.25f);
    fan[i].pa = r.range(0, 2 * PI);
    fan[i].pd = i == 0 ? 0.0f : r.range(0.6f, 1.0f);
    fan[i].R = (i == 0 ? r.range(1.6f, 2.2f) : r.range(1.1f, 1.6f)) * 0.5f;
    fan[i].ht = fan[i].R * r.range(1.4f, 1.8f);  // taller than wide
  }
  int nAll = r.irange(2, NF);
  struct Whip { float a, d, h, bend; } wh[NW];
  for (int i = 0; i < NW; i++) wh[i] = {r.range(0, 2 * PI), r.range(0.3f, 1.1f), r.range(0.7f, 1.4f), r.range(0.1f, 0.35f)};
  vec3 wc = PAL[r.irange(0, 4)];

  int nf = std::min(nAll, lodPick(detail, NF, 2, 1));
  for (int fi = 0; fi < nf; fi++) {
    const Fan& F = fan[fi];
    vec3 dir(std::cos(F.a), 0, std::sin(F.a));
    vec3 base(std::cos(F.pa) * F.pd, -0.03f, std::sin(F.pa) * F.pd);
    int nsec = lodPick(detail, 9, 5, 3), nring = detail == 0 ? 3 : 1;
    vec3 stalk = base + vec3(0, 0.18f, 0);
    std::vector<vec3> prev(nsec + 1, stalk);
    for (int ri = 1; ri <= nring; ri++) {
      float f = (float)ri / nring;
      std::vector<vec3> ring(nsec + 1);
      for (int k = 0; k <= nsec; k++) {
        float t = (float)k / nsec, ang = lerpf(0.25f, PI - 0.25f, t);
        float rr = f * (0.85f + 0.15f * std::sin(t * 9.0f + fi * 2.0f));
        ring[k] = stalk + dir * (std::cos(ang) * F.R * rr) + vec3(0, std::sin(ang) * F.ht * rr, 0);
      }
      // each cell is shrunk towards its centre: open gaps make the fan read as a lacy mesh, not a slab
      const float g = detail == 0 ? 0.78f : 1.0f;
      auto cell = [&](vec3 a, vec3 b, vec3 c, vec3 col, float fa, float fb, float fc) {
        vec3 o = (a + b + c) / 3.0f;
        m.softTri(o + (a - o) * g, o + (b - o) * g, o + (c - o) * g, col, fa, fb, fc, 0.3f);
      };
      for (int k = 0; k < nsec; k++) {
        vec3 c = F.col * (((k + ri) & 1) ? 0.84f : 1.0f) * (0.8f + 0.2f * f);
        float fa = 0.25f * (f - 1.0f / nring), fb = 0.25f * f;
        if (ri == 1) {
          cell(stalk, ring[k], ring[k + 1], c, 0, fb, fb);
        } else {
          cell(prev[k], ring[k], ring[k + 1], c, fa, fb, fb);
          cell(prev[k], ring[k + 1], prev[k + 1], c * 0.94f, fa, fb, fa);
        }
      }
      prev = ring;
    }
    vec3 sd = vec3(-dir.z, 0, dir.x) * 0.04f;
    m.flatTri(base - sd - dir * 0.04f, base + sd + dir * 0.04f, stalk, F.col * 0.55f, 0, 0, 0);
  }
  int nw = lodPick(detail, NW, 3, 0);
  for (int i = 0; i < nw; i++) {  // whip corals: thin bending rods
    const Whip& W = wh[i];
    vec3 b(std::cos(W.a) * W.d, -0.02f, std::sin(W.a) * W.d), o(std::cos(W.a + 1.3f), 0, std::sin(W.a + 1.3f));
    vec3 mid = b + vec3(0, W.h * 0.55f, 0) + o * (W.bend * 0.3f), tip = b + vec3(0, W.h, 0) + o * W.bend;
    vec3 s = vec3(-o.z, 0, o.x) * 0.025f;
    m.softTri(b - s, b + s, mid, wc * 0.85f, 0, 0, 0.15f, 0.2f);
    m.softTri(mid - s * 0.7f, mid + s * 0.7f, tip, wc, 0.15f, 0.15f, 0.35f, 0.2f);
  }
}

// ---------------------------------------------------------------- sponges (shelf and deeper water, any climate)
// A big barrel sponge (0.6-1.2 m) with a dark open top, two smaller ones and a few sea anemones.
void buildSponges(MeshData& m, Rng& r, int detail) {
  static const vec3 PAL[5] = {vec3(0.66f, 0.42f, 0.28f), vec3(0.74f, 0.62f, 0.42f), vec3(0.55f, 0.32f, 0.40f),
                              vec3(0.80f, 0.68f, 0.30f), vec3(0.78f, 0.76f, 0.68f)};
  const int NB = 3, NA = 3;
  struct Barrel { vec3 col, p; float a, h, rad; } br[NB];
  for (int i = 0; i < NB; i++) {
    br[i].col = PAL[r.irange(0, 4)] * r.range(0.85f, 1.05f);
    br[i].a = r.range(0, 2 * PI);
    float d = i == 0 ? 0.0f : r.range(0.55f, 0.9f);
    br[i].p = vec3(std::cos(br[i].a) * d, -0.05f, std::sin(br[i].a) * d);
    br[i].h = i == 0 ? r.range(0.6f, 1.2f) : r.range(0.3f, 0.6f);
    br[i].rad = br[i].h * r.range(0.45f, 0.6f);
  }
  vec3 an = r.uniform() < 0.5f ? vec3(0.85f, 0.45f, 0.55f) : vec3(0.70f, 0.75f, 0.40f);
  vec3 anP[NA];
  for (int i = 0; i < NA; i++) {
    float a = r.range(0, 2 * PI), d = r.range(0.4f, 1.0f);
    anP[i] = vec3(std::cos(a) * d, 0.02f, std::sin(a) * d);
  }
  int nb = lodPick(detail, NB, 2, 1);
  for (int bi = 0; bi < nb; bi++) {
    const Barrel& B = br[bi];
    int S = lodPick(detail, 9, 6, 5);
    const int NR = 4;
    const float prof[NR] = {0.55f, 0.95f, 1.0f, 0.82f};  // barrel profile, narrower rim
    std::vector<vec3> rings[NR];
    for (int k = 0; k < NR; k++) {
      float y = B.h * (float)k / (NR - 1);
      rings[k] = hRing(B.p + vec3(0, y, 0), B.rad * prof[k], B.rad * prof[k], B.a, S,
                       [&](float az) { return 1.0f + 0.06f * std::sin(az * 5.0f + y * 9.0f); });
    }
    for (int k = 0; k + 1 < NR; k++)
      stitch(m, rings[k], rings[k + 1], [&](int i) { return B.col * (0.82f + 0.12f * (float)((i + k) & 1)); });
    if (detail < 2) capTop(m, rings[NR - 1], B.p + vec3(0, B.h * 0.45f, 0), [&](int) { return B.col * 0.22f; });
  }
  if (detail == 0) {  // sea anemones: short tentacle crowns
    for (int i = 0; i < NA; i++)
      for (int t = 0; t < 7; t++) {
        float ta = (float)t / 7 * 2 * PI + i;
        vec3 o(std::cos(ta), 0, std::sin(ta)), sd(-o.z, 0, o.x);
        m.softTri(anP[i] + sd * 0.025f, anP[i] - sd * 0.025f, anP[i] + o * 0.12f + vec3(0, 0.16f, 0), an, 0, 0, 0.3f, 0.3f);
      }
  }
}

// ---------------------------------------------------------------- scree: a talus patch of angular stones
void buildScree(MeshData& m, Rng& r, int detail) {
  const int N = 22;
  struct St { vec3 p; float sz; float tone; };
  St st[N];
  float ax = r.range(0, 2 * PI), ca = std::cos(ax), sa = std::sin(ax);
  for (int i = 0; i < N; i++) {  // an elongated fan: a few blocks, many small stones
    float u = r.range(-1.0f, 1.0f), v = r.range(-1.0f, 1.0f) * 0.55f;
    float sz = i < 2 ? r.range(0.55f, 0.95f) : (i < 8 ? r.range(0.22f, 0.45f) : r.range(0.09f, 0.22f));
    st[i] = {vec3((u * ca - v * sa) * 2.1f, 0, (u * sa + v * ca) * 2.1f), sz, r.range(-0.06f, 0.06f)};
  }
  int n = detail == 0 ? N : (detail == 1 ? 10 : 4);
  for (int i = 0; i < n; i++) {
    RockShape s;
    float sz = st[i].sz;
    s.rad = vec3(sz * r.range(0.9f, 1.4f), sz * r.range(0.45f, 0.75f), sz * r.range(0.8f, 1.2f));
    s.center = st[i].p + vec3(0, s.rad.y * 0.35f, 0);
    s.draw(r, r.irange(4, 7), 0.45f, 0.8f, 0, 0.0f);  // sharp, freshly broken faces
    vec3 base(0.53f + st[i].tone, 0.52f + st[i].tone, 0.50f + st[i].tone * 0.6f);
    rockMesh(m, s, i < 2 && detail == 0 ? 1 : 0, -0.05f, [&](vec3, vec3 nn, vec3) {
      return base * r.range(0.85f, 1.08f) * (0.8f + 0.2f * nn.y);
    });
  }
}

// ---------------------------------------------------------------- cairn: stacked flat stones
void buildCairn(MeshData& m, Rng& r, int detail) {
  int n = r.irange(6, 9);
  float y = 0.0f, rad = r.range(0.55f, 0.7f);
  vec3 off(0);
  vec3 lichen(0.62f, 0.60f, 0.38f);
  for (int i = 0; i < n; i++) {
    RockShape s;
    float th = rad * r.range(0.32f, 0.45f);
    s.rad = vec3(rad * r.range(0.95f, 1.15f), th, rad * r.range(0.85f, 1.05f));
    off += vec3(r.range(-0.06f, 0.06f), 0, r.range(-0.06f, 0.06f));
    s.center = off + vec3(0, y + th * 0.8f, 0);
    s.draw(r, r.irange(4, 6), 0.55f, 0.85f, 0, 0.0f);
    float tone = r.range(-0.05f, 0.05f);
    vec3 grey(0.50f + tone, 0.49f + tone, 0.46f + tone);
    bool lich = r.uniform() < 0.4f;
    rockMesh(m, s, detail == 0 ? 1 : 0, -0.1f, [&](vec3, vec3 nn, vec3) {
      vec3 c = grey * r.range(0.88f, 1.06f);
      if (lich && nn.y > 0.3f) c = lerp(c, lichen, 0.35f);
      return c * (0.78f + 0.22f * nn.y);
    });
    y += th * 1.55f;
    rad *= r.range(0.74f, 0.86f);
    if (detail == 2 && i >= 3) break;
  }
}
