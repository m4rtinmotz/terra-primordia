// v3 signature trees (two per biome): ginkgo, baobab, scale tree (Lepidodendron), dragon tree,
// dwarf birch, larch and stone pine.
// Style follows meshes.cpp / plants_biome.cpp: low-poly, flat or soft-shaded triangles, natural
// desaturated vertex colours. Shape-defining random values are drawn first so the 3 LODs of one seed match.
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

inline float flexAt(float y, float H, float s) {
  float f = clampf(y / H, 0.f, 1.f);
  return f * f * s;
}

inline vec3 dirYaw(float a) { return vec3(std::cos(a), 0, std::sin(a)); }

// Unit direction from a yaw and an elevation above the horizon.
inline vec3 dirYawElev(float a, float e) {
  return vec3(std::cos(a) * std::cos(e), std::sin(e), std::sin(a) * std::cos(e));
}

// Orthonormal frame around a direction.
void frame(vec3 dir, vec3& s, vec3& t) {
  vec3 ref = std::fabs(dir.y) < 0.9f ? vec3(0, 1, 0) : vec3(1, 0, 0);
  s = normalize(cross(dir, ref));
  t = cross(s, dir);
}

// Tapered tube along a polyline, smooth normals (same as plants_biome.cpp).
void tube(MeshData& m, const std::vector<vec3>& path, const std::vector<float>& radii, int segs,
          vec3 col0, vec3 col1, float flexH, float flexScale, bool capTop = false) {
  size_t n = path.size();
  uint32_t start = (uint32_t)m.v.size();
  for (size_t k = 0; k < n; k++) {
    vec3 dir = (k + 1 < n) ? path[k + 1] - path[k] : path[k] - path[k - 1];
    if (k > 0 && k + 1 < n) dir = path[k + 1] - path[k - 1];
    dir = normalize(dir);
    vec3 s, t;
    frame(dir, s, t);
    float tt = (float)k / (float)(n - 1);
    vec3 col = lerp(col0, col1, tt);
    float fl = flexAt(path[k].y, flexH, flexScale);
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
    vec3 dir = normalize(path[n - 1] - path[n - 2]);
    uint32_t ci = m.add(top + dir * radii[n - 1] * 0.5f, dir, col1, flexAt(top.y, flexH, flexScale));
    uint32_t ring = start + (uint32_t)((n - 1) * (segs + 1));
    for (int i = 0; i < segs; i++) m.tri(ring + i, ci, ring + i + 1);
  }
}

// Displaced flat-shaded blob (foliage clump), as in plants_biome.cpp.
void blob(MeshData& m, Rng& r, vec3 center, vec3 radii, int subdiv, vec3 col, float colVar,
          float displace, float flexH, float flexScale, bool soft, float cullY = -1e9f) {
  IcoSphere ico(subdiv);
  std::vector<vec3> p(ico.verts.size());
  for (size_t i = 0; i < p.size(); i++) {
    vec3 d = ico.verts[i];
    float k = 1.0f + r.range(-displace, displace);
    p[i] = center + vec3(d.x * radii.x, d.y * radii.y, d.z * radii.z) * k;
  }
  for (size_t i = 0; i < ico.faces.size(); i += 3) {
    vec3 a = p[ico.faces[i]], b = p[ico.faces[i + 1]], c = p[ico.faces[i + 2]];
    vec3 fc = jitterColor(r, col, colVar);
    if ((a.y + b.y + c.y) / 3.0f < cullY) continue;
    vec3 n = normalize(cross(b - a, c - a));
    float yc = ((a.y + b.y + c.y) / 3.0f - center.y) / (radii.y + 1e-3f);
    fc = fc * (0.72f + 0.28f * clampf(yc * 0.5f + 0.5f, 0, 1));
    if (soft) n = normalize(n * 0.6f + normalize((a + b + c) / 3.0f - center) * 0.4f + vec3(0, 0.25f, 0));
    m.tri(m.add(a, n, fc, flexAt(a.y, flexH, flexScale)), m.add(b, n, fc, flexAt(b.y, flexH, flexScale)),
          m.add(c, n, fc, flexAt(c.y, flexH, flexScale)));
  }
}

// Flat triangle whose normal faces away from `inside`.
void flatTriOut(MeshData& m, vec3 a, vec3 b, vec3 c, vec3 col, float fa, float fb, float fc, vec3 inside) {
  vec3 n = cross(b - a, c - a);
  if (dot(n, (a + b + c) / 3.0f - inside) < 0) m.flatTri(a, c, b, col, fa, fc, fb);
  else m.flatTri(a, b, c, col, fa, fb, fc);
}

// Soft quad a-b-c-d with per-corner colours and flex.
void softQuad(MeshData& m, vec3 a, vec3 b, vec3 c, vec3 d, vec3 ca, vec3 cb, vec3 cc, vec3 cd,
              float fa, float fb, float fc, float fd, float up = 0.8f) {
  vec3 n = normalize(cross(c - a, d - b));
  if (n.y < 0) n = -n;
  n = normalize(n + vec3(0, up, 0));
  uint32_t ia = m.add(a, n, ca, fa), ib = m.add(b, n, cb, fb), ic = m.add(c, n, cc, fc), id = m.add(d, n, cd, fd);
  m.tri(ia, ib, ic);
  m.tri(ia, ic, id);
}

// Lathe: a vertical surface of revolution given ring heights/radii and a per-vertex radial bump function.
// Smooth normals are computed from the grid. Colours come from colFn(ring, segment).
template <class RadFn, class ColFn>
void lathe(MeshData& m, const std::vector<float>& ys, int segs, RadFn radAt, ColFn colAt, float flexH, float flexScale,
           vec3 offset = vec3(0)) {
  int n = (int)ys.size();
  std::vector<vec3> P((size_t)n * (segs + 1));
  for (int k = 0; k < n; k++)
    for (int i = 0; i <= segs; i++) {
      int ii = i % segs;
      float a = (float)ii / segs * 2 * PI;
      float rr = radAt(k, ii, a);
      P[(size_t)k * (segs + 1) + i] = offset + vec3(std::cos(a) * rr, ys[k], std::sin(a) * rr);
    }
  uint32_t start = (uint32_t)m.v.size();
  for (int k = 0; k < n; k++)
    for (int i = 0; i <= segs; i++) {
      int ip = i == 0 ? segs - 1 : i - 1, in = i == segs ? 1 : i + 1;
      vec3 c = P[(size_t)k * (segs + 1) + i];
      vec3 du = P[(size_t)k * (segs + 1) + in] - P[(size_t)k * (segs + 1) + ip];
      vec3 dv = P[(size_t)std::min(k + 1, n - 1) * (segs + 1) + i] - P[(size_t)std::max(k - 1, 0) * (segs + 1) + i];
      vec3 nn = normalize(cross(dv, du));
      vec3 radial = vec3(c.x - offset.x, 0, c.z - offset.z);
      if (dot(nn, radial) < 0) nn = -nn;
      m.add(c, nn, colAt(k, i % segs), flexAt(c.y, flexH, flexScale));
    }
  for (int k = 0; k + 1 < n; k++)
    for (int i = 0; i < segs; i++) {
      uint32_t a = start + (uint32_t)(k * (segs + 1) + i);
      uint32_t b = a + 1, c = a + segs + 1, d = c + 1;
      m.tri(a, c, b);
      m.tri(b, c, d);
    }
}

// Quadratic Bezier point
inline vec3 bez(vec3 a, vec3 b, vec3 c, float t) {
  float u = 1 - t;
  return a * (u * u) + b * (2 * u * t) + c * (t * t);
}

}  // namespace

// ================================================================ ginkgo (plains)
// Straight trunk, irregular ascending branches, airy clumps of fan-shaped leaves with a golden tint.
void buildGinkgo(MeshData& m, Rng& r, int detail) {
  float H = r.range(12.5f, 15.5f);
  float gold = r.range(0.0f, 1.0f);
  gold = gold * gold * 0.45f;  // most trees green, a few turning golden
  vec3 leafG(0.30f, 0.47f, 0.17f), leafY(0.66f, 0.58f, 0.15f);
  vec3 leaf = lerp(leafG, leafY, gold);
  vec3 bark(0.40f, 0.35f, 0.29f);
  float lean = r.range(-0.25f, 0.25f), leanA = r.range(0, 2 * PI);
  vec3 leanD = dirYaw(leanA) * lean;
  auto trunkAt = [&](float y) { return leanD * (y / H) + vec3(0, y, 0); };

  const int NB = 7;
  struct Br { float a, y, elev, len, bend; vec3 s, mid, e; } br[NB];
  float rot = r.range(0, 2 * PI);
  for (int b = 0; b < NB; b++) {
    float t = (float)b / (NB - 1);
    br[b].a = rot + b * 2.4f + r.range(-0.45f, 0.45f);
    br[b].y = H * lerpf(0.30f, 0.76f, t) + r.range(-0.5f, 0.5f);
    br[b].elev = r.range(0.32f, 0.72f) + t * 0.25f;  // ascending branches
    br[b].len = lerpf(6.4f, 3.0f, t) * r.range(0.8f, 1.15f) * (H / 14.0f);
    br[b].bend = r.range(0.2f, 0.7f);
  }
  for (int b = 0; b < NB; b++) {
    Br& p = br[b];
    p.s = trunkAt(p.y);
    vec3 d = dirYawElev(p.a, p.elev);
    p.e = p.s + d * p.len;
    p.mid = p.s + d * (p.len * 0.5f) - vec3(0, p.bend, 0) + dirYaw(p.a) * (p.bend * 0.6f);
  }
  // leaf clumps along each branch (t along the branch curve) + crown top
  struct Cl { vec3 c; float rs; float tint; };
  std::vector<Cl> cl;
  for (int b = 0; b < NB; b++) {
    const Br& p = br[b];
    float ts[3] = {0.45f, 0.75f, 1.0f};
    for (int k = 0; k < 3; k++) {
      vec3 c = bez(p.s, p.mid, p.e, ts[k]) +
               vec3(r.range(-0.35f, 0.35f), r.range(0.1f, 0.5f), r.range(-0.35f, 0.35f));
      cl.push_back({c, r.range(0.95f, 1.35f) * (0.75f + 0.25f * ts[k]) * (H / 14.0f), r.range(-0.08f, 0.2f)});
    }
  }
  vec3 top = trunkAt(H * 0.84f);
  cl.push_back({top + vec3(0, 0.3f, 0), r.range(1.1f, 1.4f), r.range(-0.05f, 0.15f)});

  // trunk
  std::vector<vec3> path;
  std::vector<float> rad;
  int tn = lodPick(detail, 5, 3, 2);
  for (int k = 0; k < tn; k++) {
    float t = (float)k / (tn - 1);
    float y = lerpf(-0.4f, H * 0.84f, t);
    path.push_back(trunkAt(y));
    rad.push_back(lerpf(0.46f, 0.07f, std::pow(t, 0.8f)) * (H / 14.0f));
  }
  tube(m, path, rad, lodPick(detail, 7, 5, 4), bark * 0.8f, bark * 1.05f, H, 0.1f);
  // root flare
  if (detail == 0)
    for (int k = 0; k < 4; k++) {
      float a = rot + k * (PI * 0.5f) + 0.4f;
      tube(m, {trunkAt(0.9f), trunkAt(0.0f) + dirYaw(a) * 0.75f + vec3(0, -0.25f, 0)}, {0.2f, 0.08f}, 4, bark * 0.8f,
           bark * 0.75f, H, 0.0f);
    }

  // branches
  if (detail < 2)
    for (int b = 0; b < NB; b++) {
      const Br& p = br[b];
      float r0 = 0.16f * (p.len / 4.0f) + 0.05f;
      if (detail == 1) tube(m, {p.s, p.mid, p.e}, {r0, r0 * 0.6f, 0.04f}, 3, bark, bark * 1.1f, H, 0.3f);
      else tube(m, {p.s, bez(p.s, p.mid, p.e, 0.33f), bez(p.s, p.mid, p.e, 0.66f), p.e}, {r0, r0 * 0.7f, r0 * 0.45f, 0.04f}, 5,
                bark, bark * 1.1f, H, 0.3f);
    }

  // foliage
  if (detail >= 2) {
    // far: the 4 long lower branches carry one enlarged clump each, the top clump covers the upper branches
    for (int b = 0; b < 4; b++) {
      const Br& p = br[b];
      const Cl& k = cl[(size_t)b * 3 + 1];
      tube(m, {p.s, k.c}, {0.16f * (p.len / 4.0f) + 0.05f, 0.06f}, 3, bark, bark * 1.1f, H, 0.3f);
      float rs = k.rs * 1.75f;
      blob(m, r, k.c, vec3(rs, rs * 0.75f, rs), 0, leaf * (1 + k.tint), 0.1f, 0.2f, H, 0.9f, true);
    }
    const Cl& k = cl.back();
    blob(m, r, k.c - vec3(0, 0.6f, 0), vec3(k.rs * 2.1f, k.rs * 1.9f, k.rs * 2.1f), 0, leaf * (1 + k.tint), 0.1f, 0.2f, H, 0.9f, true);
    return;
  }
  for (size_t c = 0; c < cl.size(); c++) {
    const Cl& k = cl[c];
    vec3 lc = lerp(leaf, leafY, clampf(k.tint, 0, 1) * 0.5f) * (1.0f + 0.15f * k.tint);
    // airy core
    float rs = k.rs * (detail == 1 ? 1.2f : 0.85f);
    if (detail == 1 && (c % 3) == 0) continue;  // LOD1 drops the inner clumps, enlarges the others
    blob(m, r, k.c, vec3(rs, rs * 0.7f, rs), 0, lc, 0.12f, 0.3f, H, 0.9f, true);
    if (detail != 0) continue;
    // fan-shaped leaf sprays poking out of the clump (bilobed fan: 4 triangles)
    int nf = 7;
    for (int f = 0; f < nf; f++) {
      float a = r.range(0, 2 * PI), e = r.range(-0.3f, 1.1f);
      vec3 d = dirYawElev(a, e);
      vec3 base = k.c + d * (k.rs * r.range(0.45f, 0.7f));
      vec3 s, t;
      frame(d, s, t);
      float L = r.range(0.55f, 0.8f) * k.rs;
      float spread = 0.85f;
      vec3 fcol = jitterColor(r, lc * 1.08f, 0.1f);
      vec3 pts[5];
      float angs[5] = {-spread, -spread * 0.4f, 0.0f, spread * 0.4f, spread};
      for (int q = 0; q < 5; q++) {
        float L2 = q == 2 ? L * 0.72f : L * (q == 0 || q == 4 ? 0.85f : 1.0f);
        pts[q] = base + (d * std::cos(angs[q]) + s * std::sin(angs[q])) * L2 + t * (L * 0.12f * (q % 2 ? 1.f : -1.f));
      }
      float fb = flexAt(base.y, H, 0.9f), ft = std::fmin(fb + 0.25f, 1.0f);
      for (int q = 0; q < 4; q++) m.softTri(base, pts[q], pts[q + 1], fcol * (q == 1 || q == 2 ? 1.0f : 0.9f), fb, ft, ft, 0.6f);
    }
  }
}

// ================================================================ baobab (savanna)
// Massive swollen bottle trunk with fluted grey-pink bark, short root-like branches, sparse leaf clusters.
void buildBaobab(MeshData& m, Rng& r, int detail) {
  float H = r.range(11.0f, 13.0f);
  float S = H / 12.0f;
  float topY = H * r.range(0.66f, 0.72f);
  float R0 = r.range(1.5f, 1.75f) * S;
  float bulge = r.range(0.0f, 0.15f);
  float phase = r.range(0, 2 * PI);
  int flutes = r.irange(5, 7);
  float flAmp = r.range(0.04f, 0.08f);
  vec3 bark = vec3(0.50f, 0.43f, 0.39f) * r.range(0.92f, 1.06f);
  vec3 barkDark = vec3(0.38f, 0.32f, 0.29f);
  vec3 leaf(0.31f, 0.40f, 0.16f);

  const int NB = 7;
  struct Br { float a, elev, len; float forkA; float twigLen[2]; vec3 s, e, t[2]; } br[NB];
  float rot = r.range(0, 2 * PI);
  for (int b = 0; b < NB; b++) {
    br[b].a = rot + b * (2 * PI / NB) + r.range(-0.3f, 0.3f);
    br[b].elev = r.range(0.45f, 0.95f);
    br[b].len = r.range(1.8f, 2.8f) * S;
    br[b].forkA = r.range(0.35f, 0.6f);
    br[b].twigLen[0] = r.range(1.0f, 1.8f) * S;
    br[b].twigLen[1] = r.range(0.8f, 1.5f) * S;
  }
  float rTop = 0.62f * S;
  for (int b = 0; b < NB; b++) {
    Br& p = br[b];
    vec3 d = dirYawElev(p.a, p.elev);
    p.s = vec3(0, topY - 0.6f * S, 0) + dirYaw(p.a) * (rTop * 0.6f);
    p.e = p.s + d * p.len;
    for (int k = 0; k < 2; k++) {
      float ta = p.a + (k ? p.forkA : -p.forkA);
      p.t[k] = p.e + dirYawElev(ta, p.elev + r.range(-0.1f, 0.35f)) * p.twigLen[k];
    }
  }
  // leaf clusters at a subset of twig tips (sparse crown)
  struct Cl { vec3 c; float rs; };
  std::vector<Cl> cl;
  for (int b = 0; b < NB; b++)
    for (int k = 0; k < 2; k++) {
      bool keep = r.uniform() < 0.75f;
      vec3 c = br[b].t[k] + vec3(r.range(-0.2f, 0.2f), r.range(0.1f, 0.35f), r.range(-0.2f, 0.2f));
      float rs = r.range(0.65f, 1.0f) * S;
      if (keep) cl.push_back({c, rs});
    }
  // bark streak pattern per segment
  std::vector<float> streak(16);
  for (auto& s : streak) s = r.range(0.85f, 1.1f);

  // trunk profile: bottle shape, flared base, narrowing neck
  std::vector<float> ys;
  int rings = lodPick(detail, 11, 5, 4);
  for (int k = 0; k < rings; k++) ys.push_back(lerpf(-0.5f, topY, (float)k / (rings - 1)));
  auto profile = [&](float y) {
    float t = clampf(y / topY, 0, 1);
    float swell = 1.0f + bulge * std::sin(PI * clampf(t * 1.6f, 0, 1));
    float neck = lerpf(1.0f, 0.38f, smoothstepf(0.45f, 1.0f, t));
    float flare = y < 0.4f ? 1.0f + (0.4f - y) * 0.25f : 1.0f;
    return R0 * swell * neck * flare;
  };
  int segs = lodPick(detail, 14, 10, 6);
  auto radAt = [&](int k, int i, float a) {
    (void)i;
    float rr = profile(ys[k]);
    float fl = 1.0f + flAmp * std::sin(a * flutes + phase + ys[k] * 0.15f);
    return rr * fl;
  };
  auto colAt = [&](int k, int i) {
    float t = (float)k / (rings - 1);
    vec3 c = lerp(barkDark, bark, smoothstepf(0.0f, 0.25f, t));
    return c * streak[(size_t)(i * 16 / segs) % 16];
  };
  lathe(m, ys, segs, radAt, colAt, H, 0.05f);
  // cap the neck (top of the trunk) so it is closed when seen from above
  {
    float yT = ys.back();
    float rT = profile(yT);
    vec3 cT(0, yT + 0.25f * S, 0);
    (void)rT;
    uint32_t ci = m.add(cT, vec3(0, 1, 0), bark * 0.9f, 0);
    for (int i = 0; i < segs; i++) {
      float a0 = (float)i / segs * 2 * PI, a1 = (float)(i + 1) / segs * 2 * PI;
      vec3 p0(std::cos(a0) * radAt(rings - 1, i, a0), yT, std::sin(a0) * radAt(rings - 1, i, a0));
      vec3 p1(std::cos(a1) * radAt(rings - 1, i, a1), yT, std::sin(a1) * radAt(rings - 1, i, a1));
      m.tri(ci, m.add(p1, normalize(vec3(p1.x, 1.5f, p1.z)), bark * 0.95f, 0), m.add(p0, normalize(vec3(p0.x, 1.5f, p0.z)), bark * 0.95f, 0));
    }
  }

  // root-like branches
  int nb = lodPick(detail, NB, NB, 5);
  for (int b = 0; b < nb; b++) {
    const Br& p = br[b];
    vec3 mid = lerp(p.s, p.e, 0.5f) + vec3(0, 0.15f, 0);
    if (detail == 0) {
      tube(m, {p.s, mid, p.e}, {0.38f * S, 0.27f * S, 0.17f * S}, 6, bark, bark * 1.05f, H, 0.15f);
      for (int k = 0; k < 2; k++) {
        vec3 tm = lerp(p.e, p.t[k], 0.5f) + vec3(0, 0.12f, 0);
        tube(m, {p.e, tm, p.t[k]}, {0.15f * S, 0.09f * S, 0.035f}, 4, bark * 1.05f, bark * 1.1f, H, 0.25f);
      }
    } else if (detail == 1) {
      tube(m, {p.s, p.e}, {0.36f * S, 0.17f * S}, 5, bark, bark, H, 0.15f);
      for (int k = 0; k < 2; k++) tube(m, {p.e, p.t[k]}, {0.15f * S, 0.04f}, 3, bark, bark, H, 0.25f);
    } else {
      tube(m, {p.s, p.t[0]}, {0.34f * S, 0.06f}, 3, bark, bark, H, 0.15f);
    }
  }
  // sparse leaf clusters
  size_t nc = detail >= 2 ? std::min<size_t>(cl.size(), 4) : cl.size();
  for (size_t c = 0; c < nc; c++) {
    size_t ci = detail >= 2 ? (c * cl.size()) / nc : c;
    float rs = cl[ci].rs * (detail >= 2 ? 1.6f : (detail == 1 ? 1.15f : 1.0f));
    blob(m, r, cl[ci].c, vec3(rs, rs * 0.55f, rs), 0, leaf, 0.12f, 0.3f, H, 0.9f, true);
  }
}

// ================================================================ scale tree / Lepidodendron (marsh)
// Straight pole trunk with diamond leaf-cushion bark, dichotomous forking crown, grassy needle tufts.
void buildScaleTree(MeshData& m, Rng& r, int detail) {
  float H = r.range(18.0f, 22.0f);
  float forkY = H * r.range(0.68f, 0.74f);
  int levels = r.uniform() < 0.55f ? 3 : 2;
  float rot = r.range(0, 2 * PI);
  float R0 = r.range(0.42f, 0.5f);
  vec3 barkLo(0.33f, 0.33f, 0.25f), barkHi(0.50f, 0.49f, 0.37f);
  vec3 needle(0.27f, 0.40f, 0.14f);
  needle = jitterColor(r, needle, 0.06f);
  vec3 needleTip(0.40f, 0.50f, 0.20f);
  float lean = r.range(-0.3f, 0.3f), leanA = r.range(0, 2 * PI);
  vec3 leanD = dirYaw(leanA) * lean;
  auto trunkAt = [&](float y) { return leanD * (y / H) + vec3(0, y, 0); };

  // dichotomous branch tree: segments generated level by level (all shape draws up-front)
  struct Seg { vec3 a, b; float ra, rb; int level; };
  std::vector<Seg> segsList;
  struct Node { vec3 p; vec3 d; float len; float rad; };
  std::vector<Node> cur = {{trunkAt(forkY), vec3(0, 1, 0), H * 0.13f, R0 * 0.55f}};
  float planeA = rot;
  for (int lv = 0; lv < levels; lv++) {
    std::vector<Node> next;
    for (const Node& n : cur) {
      vec3 side = dirYaw(planeA + lv * 1.57f + r.range(-0.4f, 0.4f));
      float spread = r.range(0.38f, 0.55f) + lv * 0.08f;
      for (int k = 0; k < 2; k++) {
        float sg = k ? 1.0f : -1.0f;
        vec3 d = normalize(n.d * std::cos(spread) + side * (sg * std::sin(spread)) + vec3(0, 0.15f, 0));
        float len = n.len * r.range(0.8f, 1.0f);
        vec3 e = n.p + d * len;
        segsList.push_back({n.p, e, n.rad, n.rad * 0.72f, lv});
        next.push_back({e, d, len * 0.82f, n.rad * 0.72f});
      }
    }
    cur = next;
  }
  // terminal tufts + optional low tufts along the trunk
  struct Tuft { vec3 p; vec3 d; float L; };
  std::vector<Tuft> tufts;
  for (const Node& n : cur) tufts.push_back({n.p, n.d, r.range(2.0f, 2.6f) * (levels == 3 ? 0.85f : 1.0f)});
  int lowT = r.uniform() < 0.5f ? r.irange(1, 3) : 0;
  for (int k = 0; k < lowT; k++) {
    float y = H * r.range(0.45f, 0.62f);
    float a = r.range(0, 2 * PI);
    vec3 d = normalize(dirYaw(a) + vec3(0, 0.9f, 0));
    tufts.push_back({trunkAt(y) + d * (R0 * 0.6f), d, r.range(0.9f, 1.3f)});
  }

  // trunk with diamond leaf-cushion scales
  float topR = R0 * 0.55f;
  auto radiusAt = [&](float y) {
    float t = clampf(y / forkY, 0, 1);
    float flare = y < 1.2f ? 1.0f + (1.2f - y) * 0.35f : 1.0f;
    return lerpf(R0, topR, t) * flare;
  };
  if (detail == 0) {
    int segs = 9, rings = 22;
    float y0 = -0.4f, y1 = forkY + 0.3f;
    std::vector<vec3> P((size_t)rings * segs);
    for (int k = 0; k < rings; k++) {
      float y = lerpf(y0, y1, (float)k / (rings - 1));
      float rr = radiusAt(y);
      for (int i = 0; i < segs; i++) {
        float a = rot + ((float)i + 0.5f * (k & 1)) / segs * 2 * PI;
        P[(size_t)k * segs + i] = trunkAt(y) + vec3(std::cos(a) * rr, 0, std::sin(a) * rr);
      }
    }
    auto at = [&](int k, int i) { return P[(size_t)k * segs + ((i % segs) + segs) % segs]; };
    for (int k = 0; k + 2 < rings; k++)
      for (int i = 0; i < segs; i++) {
        // diamond: bottom at (k,i), left/right on ring k+1, top at (k+2,i)
        int il = (k & 1) ? i : i - 1, ir = il + 1;
        vec3 bot = at(k, i), top = at(k + 2, i), L = at(k + 1, il), R = at(k + 1, ir);
        vec3 ctr = trunkAt(lerpf(y0, y1, (float)(k + 1) / (rings - 1)));
        float jit = 0.92f + 0.16f * (float)(((k * 7 + i * 13) % 5)) / 4.0f;
        float fl = flexAt(bot.y, H, 0.05f);
        flatTriOut(m, bot, R, L, barkLo * jit, fl, fl, fl, ctr);
        flatTriOut(m, L, R, top, barkHi * jit, fl, fl, fl, ctr);
      }
    // close the half-diamond bands at the bottom and top
    for (int i = 0; i < segs; i++) {
      vec3 ctr0 = trunkAt(y0), ctr1 = trunkAt(y1);
      flatTriOut(m, at(0, i), at(0, i + 1), at(1, i), barkLo, 0, 0, 0, ctr0);  // ring 0 has no offset
      int kk = rings - 1;
      if (kk & 1) flatTriOut(m, at(kk, i), at(kk, i + 1), at(kk - 1, i + 1), barkHi, 0, 0, 0, ctr1);
      else flatTriOut(m, at(kk, i), at(kk, i + 1), at(kk - 1, i), barkHi, 0, 0, 0, ctr1);
    }
  } else {
    int tn = detail == 1 ? 4 : 2;
    std::vector<vec3> path;
    std::vector<float> rad;
    for (int k = 0; k < tn; k++) {
      float y = lerpf(-0.4f, forkY + 0.3f, (float)k / (tn - 1));
      path.push_back(trunkAt(y));
      rad.push_back(radiusAt(y));
    }
    tube(m, path, rad, detail == 1 ? 6 : 4, barkLo, (barkLo + barkHi) * 0.5f, H, 0.05f);
  }

  // forked branches
  for (const Seg& s : segsList) {
    if (detail >= 2 && s.level >= 2) continue;
    vec3 mid = lerp(s.a, s.b, 0.5f) + vec3(0, 0.15f, 0);
    if (detail == 0) tube(m, {s.a, mid, s.b}, {s.ra, (s.ra + s.rb) * 0.5f, s.rb}, 6, barkLo * 1.05f, barkHi * 0.9f, H, 0.2f);
    else tube(m, {s.a, s.b}, {s.ra, s.rb}, detail == 1 ? 4 : 3, barkLo, barkHi * 0.9f, H, 0.2f);
  }

  // grassy needle tufts
  for (size_t ti = 0; ti < tufts.size(); ti++) {
    const Tuft& t = tufts[ti];
    if (detail >= 2) {
      // far: one dark elongated clump per tip, sibling tips merged when there are 8 (low tufts dropped)
      if (ti >= cur.size()) continue;
      bool pair = cur.size() > 4;
      if (pair && (ti & 1)) continue;
      vec3 p = pair ? (t.p + tufts[ti + 1].p) * 0.5f : t.p;
      vec3 d = pair ? normalize(t.d + tufts[ti + 1].d) : t.d;
      float rs = t.L * (pair ? 1.05f : 0.85f);
      blob(m, r, p + d * (t.L * 0.25f), vec3(rs * (pair ? 0.95f : 0.75f), rs, rs * (pair ? 0.95f : 0.75f)), 0, needle * 0.9f, 0.08f, 0.15f, H, 0.7f, true);
      continue;
    }
    // core: an elongated bottlebrush mass around the tip
    float coreR = t.L * (detail == 1 ? 0.5f : 0.3f);
    blob(m, r, t.p + t.d * (t.L * 0.2f), vec3(coreR, coreR * 1.4f, coreR), 0, needle * 0.8f, 0.08f, 0.15f, H, 0.7f, true);
    int nn = lodPick(detail, tufts.size() > 8 ? 28 : 34, 9, 0);
    if (ti >= cur.size()) nn = nn * 2 / 3;  // low trunk tufts are smaller
    vec3 s0, t0;
    frame(t.d, s0, t0);
    for (int k = 0; k < nn; k++) {
      // needles radiate from points along the last part of the branch, sweeping up and out, outer ones drooping
      float u = r.uniform();
      vec3 base = t.p + t.d * (t.L * (u * 0.55f - 0.15f));
      float az = r.range(0, 2 * PI);
      vec3 out = s0 * std::cos(az) + t0 * std::sin(az);
      float upk = r.range(-0.2f, 0.9f);
      vec3 d = normalize(out + t.d * upk);
      float L = t.L * r.range(0.75f, 1.05f);
      vec3 mid = base + d * (L * 0.5f);
      vec3 tip = base + d * L + vec3(0, -L * r.range(0.1f, 0.35f), 0);
      vec3 w = normalize(cross(d, vec3(0, 1, 0)) + vec3(0.001f, 0, 0)) * 0.11f;
      float fb = flexAt(base.y, H, 0.7f);
      float fm = std::fmin(fb + 0.15f, 1.0f), ft = std::fmin(fb + 0.3f, 1.0f);
      vec3 c = jitterColor(r, needle, 0.1f);
      if (detail == 0) {
        m.softTri(base - w, base + w, mid, c * 0.8f, fb, fb, fm, 0.5f);
        m.softTri(mid - w * 0.6f, mid + w * 0.6f, tip, lerp(c, needleTip, 0.2f) * 0.9f, fm, fm, ft, 0.5f);
      } else {
        m.softTri(base - w * 2.0f, base + w * 2.0f, tip, c, fb, fb, ft, 0.5f);
      }
    }
  }
}

// ================================================================ dragon tree (desert)
// Thick trunk, repeated forking into a dense umbrella, spiky rosettes of stiff blue-green leaves on top.
void buildDragonTree(MeshData& m, Rng& r, int detail) {
  float H = r.range(5.4f, 6.8f);
  float S = H / 6.0f;
  float trunkH = H * r.range(0.40f, 0.48f);
  float domeR = r.range(2.6f, 3.2f) * S;
  float R0 = r.range(0.38f, 0.48f) * S;
  int n1 = r.irange(3, 4);
  float rot = r.range(0, 2 * PI);
  vec3 bark(0.56f, 0.52f, 0.46f);
  vec3 leaf(0.25f, 0.38f, 0.32f);
  leaf = jitterColor(r, leaf, 0.05f);
  float lean = r.range(-0.2f, 0.2f);
  vec3 T(lean, trunkH, 0);
  auto domeY = [&](float rh) { float q = clampf(rh / domeR, 0, 1.2f); return H - 0.35f - q * q * 1.0f * S; };

  // 3 levels of forking: level1 (n1) -> level2 (x2) -> tips (x2)
  struct N { vec3 p; float a; int parent; };
  std::vector<N> l1, l2, tips;
  float sector = 2 * PI / n1;
  for (int i = 0; i < n1; i++) {
    float a = rot + i * sector + r.range(-0.25f, 0.25f);
    float rh = domeR * r.range(0.24f, 0.32f);
    l1.push_back({T + vec3(std::cos(a) * rh, (H - trunkH) * r.range(0.24f, 0.32f), std::sin(a) * rh), a, -1});
  }
  for (int i = 0; i < (int)l1.size(); i++)
    for (int k = 0; k < 2; k++) {
      float a = l1[i].a + (k ? 1 : -1) * sector * r.range(0.2f, 0.3f);
      float rh = domeR * r.range(0.52f, 0.62f);
      l2.push_back({vec3(T.x + std::cos(a) * rh, l1[i].p.y + (H - trunkH) * r.range(0.22f, 0.3f), T.z + std::sin(a) * rh), a, i});
    }
  for (int i = 0; i < (int)l2.size(); i++)
    for (int k = 0; k < 2; k++) {
      float a = l2[i].a + (k ? 1 : -1) * sector * r.range(0.1f, 0.16f);
      float rh = domeR * r.range(0.78f, 0.92f);
      tips.push_back({vec3(T.x + std::cos(a) * rh, 0, T.z + std::sin(a) * rh), a, i});
      tips.back().p.y = domeY(rh) - 0.35f * S;
    }
  // a few inner tips fill the dome centre
  int nInner = n1;
  for (int i = 0; i < nInner; i++) {
    float a = l1[i].a + sector * 0.5f;
    float rh = domeR * r.range(0.3f, 0.45f);
    tips.push_back({vec3(T.x + std::cos(a) * rh, 0, T.z + std::sin(a) * rh), a, -(i + 1)});
    tips.back().p.y = domeY(rh) - 0.3f * S;
  }

  // trunk (slightly swollen, short)
  int tn = lodPick(detail, 4, 3, 2);
  std::vector<vec3> path;
  std::vector<float> rad;
  for (int k = 0; k < tn; k++) {
    float t = (float)k / (tn - 1);
    path.push_back(vec3(lean * t, lerpf(-0.4f, trunkH, t), 0));
    rad.push_back(R0 * (1.05f + 0.25f * (1 - t) * (1 - t) - 0.1f * t));
  }
  tube(m, path, rad, lodPick(detail, 8, 6, 5), bark * 0.85f, bark, H, 0.02f);

  // branches
  float r1 = R0 * 0.62f, r2 = R0 * 0.42f, r3 = R0 * 0.26f;
  int sg = lodPick(detail, 6, 4, 3);
  for (auto& n : l1) {
    vec3 mid = lerp(T, n.p, 0.5f) + vec3(0, -0.05f, 0);
    if (detail == 0) tube(m, {T - vec3(0, 0.3f, 0), mid, n.p}, {r1 * 1.1f, r1, r2 * 1.05f}, sg, bark, bark, H, 0.05f);
    else if (detail == 1) tube(m, {T - vec3(0, 0.3f, 0), n.p}, {r1 * 1.1f, r2}, sg, bark, bark, H, 0.05f);
  }
  if (detail >= 2)  // far: each main branch runs on to the middle of its two children, up into the dome
    for (int i = 0; i < (int)l1.size(); i++) {
      vec3 e = (l2[(size_t)i * 2].p + l2[(size_t)i * 2 + 1].p) * 0.5f;
      tube(m, {T - vec3(0, 0.3f, 0), l1[i].p, e}, {r1 * 1.1f, r2, r3}, sg, bark, bark, H, 0.05f);
    }
  if (detail < 2) {
    for (auto& n : l2) tube(m, {l1[n.parent].p, n.p}, {r2, r3}, lodPick(detail, 5, 3, 3), bark, bark * 1.05f, H, 0.08f);
    for (auto& n : tips) {
      vec3 from = n.parent >= 0 ? l2[n.parent].p : l1[-n.parent - 1].p;
      tube(m, {from, n.p}, {r3, r3 * 0.7f}, lodPick(detail, 4, 3, 3), bark * 1.05f, bark * 1.1f, H, 0.1f);
    }
  }

  // foliage
  if (detail >= 2) {
    // one flattened dome mass
    float rh = domeR * 1.05f;
    blob(m, r, vec3(T.x, H - 1.0f * S, T.z), vec3(rh, 1.0f * S, rh), 1, leaf * 0.9f, 0.07f, 0.06f, H, 0.3f, true);
    return;
  }
  if (detail == 1) {
    // flattened clumps per level-2 node + inner clump
    for (auto& n : l2) {
      vec3 c = vec3(n.p.x, 0, n.p.z) * 1.25f - vec3(T.x, 0, T.z) * 0.25f;
      float rh = std::sqrt((c.x - T.x) * (c.x - T.x) + (c.z - T.z) * (c.z - T.z));
      c.y = domeY(rh) - 0.35f * S;
      float rs = domeR * 0.42f;
      blob(m, r, c, vec3(rs, rs * 0.45f, rs), 0, leaf, 0.08f, 0.12f, H, 0.3f, true);
    }
    blob(m, r, vec3(T.x, domeY(0) - 0.4f * S, T.z), vec3(domeR * 0.5f, domeR * 0.2f, domeR * 0.5f), 0, leaf, 0.08f, 0.1f, H, 0.3f, true);
    return;
  }
  for (auto& n : tips) {
    vec3 c = n.p;
    float fl = flexAt(c.y, H, 0.3f);
    // small dark core under the rosette
    blob(m, r, c + vec3(0, 0.1f, 0), vec3(0.6f, 0.3f, 0.6f) * S, 0, leaf * 0.7f, 0.08f, 0.15f, H, 0.3f, true);
    int nl = 16;
    float a0 = r.range(0, 2 * PI);
    for (int k = 0; k < nl; k++) {
      // stiff leaves: inner ones nearly upright, outer ones spreading, all pointed
      float a = a0 + k * 2.39996f;
      float ring = (float)k / nl;
      float elev = lerpf(1.3f, 0.12f, ring) + r.range(-0.15f, 0.15f);
      float L = r.range(0.95f, 1.2f) * S * lerpf(0.8f, 1.1f, ring);
      vec3 d = dirYawElev(a, elev);
      vec3 tip = c + d * L;
      vec3 sd = normalize(cross(d, vec3(0, 1, 0)) + vec3(0.001f, 0, 0)) * (0.09f * S);
      vec3 ridge = c + d * (L * 0.25f) + vec3(0, 0.05f * S, 0);
      vec3 lc = jitterColor(r, leaf, 0.08f) * lerpf(1.1f, 0.85f, ring);
      float ft = std::fmin(fl + 0.25f, 1.0f);
      m.softTri(c - sd, ridge, tip, lc, fl, fl, ft, 0.5f);
      m.softTri(ridge, c + sd, tip, lc * 0.88f, fl, fl, ft, 0.5f);
    }
  }
}

// ================================================================ dwarf birch (tundra)
// Two or three thin white stems with dark marks, small sparse light-green or autumn-yellow crown.
void buildBirch(MeshData& m, Rng& r, int detail) {
  float H = r.range(4.2f, 5.6f);
  int ns = r.uniform() < 0.25f ? 1 : r.irange(2, 3);
  float autumn = r.uniform() < 0.35f ? r.range(0.6f, 1.0f) : r.range(0.0f, 0.25f);
  vec3 leaf = lerp(vec3(0.38f, 0.52f, 0.19f), vec3(0.80f, 0.62f, 0.16f), autumn);
  vec3 white(0.86f, 0.85f, 0.80f), dark(0.13f, 0.12f, 0.11f);
  float rot = r.range(0, 2 * PI);

  struct Stem { vec3 base, bend, top; float rad, h; };
  std::vector<Stem> st;
  for (int s = 0; s < ns; s++) {
    float a = rot + s * (2 * PI / ns) + r.range(-0.3f, 0.3f);
    vec3 out = dirYaw(a);
    float h = H * (s == 0 ? 1.0f : r.range(0.72f, 0.92f));
    float lean = ns == 1 ? r.range(0.1f, 0.35f) : r.range(0.35f, 0.8f);
    vec3 base = out * (ns == 1 ? 0.0f : 0.14f) + vec3(0, -0.3f, 0);
    vec3 top = base + out * (lean * h * 0.35f) + vec3(r.range(-0.2f, 0.2f), h, r.range(-0.2f, 0.2f));
    vec3 bend = lerp(base, top, 0.5f) + out * r.range(0.05f, 0.35f) + vec3(r.range(-0.15f, 0.15f), 0, r.range(-0.15f, 0.15f));
    st.push_back({base, bend, top, r.range(0.08f, 0.11f) * (h / H + 0.2f), h});
  }
  // side twigs + small leaf clumps per stem (drawn up-front)
  const int NT = 7;
  struct Twig { int stem; float t; vec3 e; };
  struct Cl { vec3 c; float rs; float tint; };
  std::vector<Twig> tw;
  std::vector<Cl> cl;
  for (int s = 0; s < ns; s++) {
    const Stem& S = st[s];
    float a0 = r.range(0, 2 * PI);
    for (int k = 0; k < NT; k++) {
      float t = lerpf(0.4f, 0.9f, (float)k / (NT - 1)) + r.range(-0.04f, 0.04f);
      vec3 p = bez(S.base, S.bend, S.top, t);
      float a = a0 + k * 2.4f + r.range(-0.4f, 0.4f);
      vec3 e = p + dirYawElev(a, r.range(0.15f, 0.7f)) * (S.h * r.range(0.14f, 0.24f) * (1.15f - t * 0.5f));
      tw.push_back({s, t, e});
      cl.push_back({e + vec3(0, r.range(-0.05f, 0.15f), 0), r.range(0.36f, 0.5f) * (H / 5.0f), r.range(-0.1f, 0.12f)});
    }
    cl.push_back({S.top + vec3(0, 0.05f, 0), r.range(0.45f, 0.6f) * (H / 5.0f), r.range(-0.1f, 0.12f)});
  }
  const int perStem = NT + 1;
  // dark lenticel marks: (stem, height t, angle, width) drawn up-front
  struct Mark { int stem; float t, a, w; };
  std::vector<Mark> marks;
  for (int s = 0; s < ns; s++)
    for (int k = 0; k < 14; k++) marks.push_back({s, r.range(0.04f, 0.8f), r.range(0, 2 * PI), r.range(0.5f, 1.4f)});

  // stems
  int rings = lodPick(detail, 6, 3, 2);
  int segs = lodPick(detail, 6, 4, 3);
  for (int s = 0; s < ns; s++) {
    const Stem& S = st[s];
    std::vector<vec3> path;
    std::vector<float> rad;
    for (int k = 0; k < rings; k++) {
      float t = (float)k / (rings - 1);
      path.push_back(bez(S.base, S.bend, S.top, t));
      rad.push_back(lerpf(S.rad, S.rad * 0.25f, t));
    }
    tube(m, path, rad, segs, lerp(dark, white, 0.35f), white, H, 0.35f);
  }
  // crisp dark horizontal marks just outside the bark
  if (detail == 0)
    for (const Mark& k : marks) {
      const Stem& S = st[k.stem];
      vec3 p = bez(S.base, S.bend, S.top, k.t);
      vec3 dir = normalize(bez(S.base, S.bend, S.top, k.t + 0.03f) - bez(S.base, S.bend, S.top, k.t - 0.03f));
      vec3 sv, tv;
      frame(dir, sv, tv);
      float rr = lerpf(S.rad, S.rad * 0.25f, k.t) * 1.06f + 0.004f;
      float hh = 0.025f + 0.02f * k.w;
      vec3 n0 = sv * std::cos(k.a) + tv * std::sin(k.a);
      vec3 n1 = sv * std::cos(k.a + k.w) + tv * std::sin(k.a + k.w);
      vec3 nm = normalize(n0 + n1);
      vec3 q0 = p + n0 * rr, q1 = p + n1 * rr, qm = p + nm * rr;
      vec3 up = dir * hh;
      float fl = flexAt(p.y, H, 0.35f);
      vec3 c = dark * (0.9f + 0.3f * (k.w - 0.5f));
      uint32_t i0 = m.add(q0 - up * 0.5f, n0, c, fl), i1 = m.add(qm - up * 0.6f, nm, c, fl), i2 = m.add(q1 - up * 0.5f, n1, c, fl);
      uint32_t i3 = m.add(q0 + up * 0.5f, n0, c, fl), i4 = m.add(qm + up * 0.6f, nm, c, fl), i5 = m.add(q1 + up * 0.5f, n1, c, fl);
      m.tri(i0, i1, i4); m.tri(i0, i4, i3); m.tri(i1, i2, i5); m.tri(i1, i5, i4);
    }
  // twigs
  if (detail == 0)
    for (const Twig& t : tw) {
      const Stem& S = st[t.stem];
      vec3 p = bez(S.base, S.bend, S.top, t.t);
      tube(m, {p, t.e}, {S.rad * 0.35f, 0.012f}, 3, white * 0.7f, vec3(0.35f, 0.24f, 0.18f), H, 0.5f);
    }
  // sparse crown of small clumps
  for (size_t c = 0; c < cl.size(); c++) {
    int k = (int)(c % perStem);
    if (detail >= 2 && !(k == 2 || k == perStem - 1)) continue;  // far: 2 enlarged clumps per stem
    if (detail == 1 && (k & 1) == 0 && k != perStem - 1) continue;  // medium: every other clump, enlarged
    float rs = cl[c].rs * lodPick(detail, 1.0f, 1.3f, 1.8f);
    vec3 lc = leaf * (1.0f + cl[c].tint);
    vec3 cc = cl[c].c;
    if (detail >= 1 && k < NT) {
      // no twigs at these LODs: pull the clump towards its stem so it does not float
      const Twig& t = tw[(size_t)(c / perStem) * NT + k];
      const Stem& S = st[t.stem];
      cc = lerp(bez(S.base, S.bend, S.top, t.t), cc, detail == 1 ? 0.55f : 0.4f);
    }
    blob(m, r, cc, vec3(rs, rs * 0.75f, rs), 0, lc * (detail == 0 ? 0.85f : 1.0f), 0.12f, 0.35f, H, 0.9f, true);
    if (detail == 0) {
      // loose leaf flecks around a small core make the clump lacy
      for (int f = 0; f < 7; f++) {
        vec3 d = dirYawElev(r.range(0, 2 * PI), r.range(-0.5f, 1.0f));
        vec3 p = cl[c].c + d * (rs * r.range(0.8f, 1.6f));
        vec3 s, t;
        frame(d, s, t);
        float fl = flexAt(p.y, H, 0.95f);
        m.softTri(p - s * 0.16f, p + s * 0.16f, p + d * 0.26f + t * 0.06f, jitterColor(r, lc * 1.05f, 0.1f), fl, fl, fl, 0.6f);
      }
    }
  }
}

// ================================================================ larch (mountains, taiga)
// Slender conical crown of soft, feathery light yellow-green sprays with drooping tips, reddish-brown trunk.
void buildLarch(MeshData& m, Rng& r, int detail) {
  float H = r.range(14.5f, 17.5f);
  float S = H / 16.0f;
  vec3 bark(0.45f, 0.28f, 0.20f);
  float tintG = r.range(0.0f, 0.3f);
  vec3 leaf = lerp(vec3(0.42f, 0.55f, 0.20f), vec3(0.62f, 0.58f, 0.18f), tintG);
  float crownBase = H * r.range(0.14f, 0.22f);
  float maxR = r.range(2.7f, 3.2f) * S;
  float lean = r.range(-0.2f, 0.2f), leanA = r.range(0, 2 * PI);
  vec3 leanD = dirYaw(leanA) * lean;
  auto trunkAt = [&](float y) { return leanD * (y / H) * (y / H) + vec3(0, y, 0); };
  auto crownR = [&](float y) {
    // slender cone, widest around 20% of the crown height
    float t = clampf((y - crownBase) / (H - crownBase), 0, 1);
    float w = t < 0.18f ? lerpf(0.75f, 1.0f, t / 0.18f) : lerpf(1.0f, 0.06f, (t - 0.18f) / 0.82f);
    return maxR * w;
  };

  // spiral of branches (drawn up-front)
  const int NB = 44;
  struct Br { float y, a, len, rise, droop; float tint; } br[NB];
  for (int b = 0; b < NB; b++) {
    float t = (float)b / (NB - 1);
    br[b].y = lerpf(crownBase, H * 0.95f, std::pow(t, 0.9f)) + r.range(-0.2f, 0.2f);
    br[b].a = b * 2.39996f + r.range(-0.3f, 0.3f);
    br[b].len = crownR(br[b].y) * r.range(0.8f, 1.12f) + 0.25f;
    br[b].rise = r.range(0.0f, 0.2f);
    br[b].droop = r.range(0.4f, 0.72f);
    br[b].tint = r.range(-0.1f, 0.1f);
  }

  // trunk
  int tn = lodPick(detail, 5, 3, 2);
  std::vector<vec3> path;
  std::vector<float> rad;
  for (int k = 0; k < tn; k++) {
    float t = (float)k / (tn - 1);
    float y = lerpf(-0.4f, H, t);
    path.push_back(trunkAt(y));
    rad.push_back(lerpf(0.36f * S, 0.03f, std::pow(t, 0.75f)));
  }
  tube(m, path, rad, lodPick(detail, 7, 5, 4), bark * 0.8f, bark * 1.1f, H, 0.15f);

  if (detail >= 2) {
    // far: 4 stacked soft cones with jagged rims
    int tiers = 4;
    for (int t = 0; t < tiers; t++) {
      float tt = (float)t / tiers;
      float y = lerpf(crownBase + 0.3f, H * 0.78f, tt);
      float apexY = std::fmin(y + (H - crownBase) * 0.42f, H + 0.2f);
      float rr = crownR(y + 0.6f) * 1.08f;
      int n = 10;
      vec3 apex = trunkAt(apexY);
      vec3 lc = leaf * lerpf(0.85f, 1.05f, tt);
      for (int i = 0; i < n; i++) {
        float a0 = (float)i / n * 2 * PI + t * 0.4f, a1 = (float)(i + 1) / n * 2 * PI + t * 0.4f;
        vec3 p0 = trunkAt(y) + dirYaw(a0) * rr - vec3(0, rr * 0.35f, 0);
        vec3 p1 = trunkAt(y) + dirYaw(a1) * rr - vec3(0, rr * 0.35f, 0);
        float fr = flexAt(y, H, 0.6f);
        m.softTri(p0, apex, p1, lc * (0.92f + 0.08f * (i & 1)), fr, flexAt(apexY, H, 0.6f), fr, 0.7f);
      }
    }
    return;
  }

  // branch sprays: drooping ribbons with a soft ridge and serrated (feathery) edges
  int stride = detail == 1 ? 2 : 1;
  int segs = detail == 1 ? 2 : 5;
  for (int b = 0; b < NB; b += stride) {
    const Br& p = br[b];
    vec3 d = dirYaw(p.a);
    vec3 side(-d.z, 0, d.x);
    vec3 s = trunkAt(p.y) - vec3(0, 0.1f, 0);
    float len = p.len * (detail == 1 ? 1.1f : 1.0f);
    float w0 = (0.24f + len * 0.14f) * (detail == 1 ? 1.4f : 1.0f);
    std::vector<vec3> c(segs + 1), lft(segs + 1), rgt(segs + 1);
    for (int k = 0; k <= segs; k++) {
      float t = (float)k / segs;
      c[k] = s + d * (len * t) + vec3(0, (p.rise * t - p.droop * t * t) * len, 0);
      // serrated edge: alternate full / narrow width so the spray outline looks needly
      float saw = (detail == 0 && (k & 1)) ? 0.55f : 1.0f;
      float w = w0 * std::sin(PI * (0.2f + 0.7f * t)) * saw * (k == segs ? 0.25f : 1.0f);
      lft[k] = c[k] - side * w - vec3(0, w * 0.5f, 0);
      rgt[k] = c[k] + side * w - vec3(0, w * 0.5f, 0);
    }
    vec3 lc = jitterColor(r, leaf * (1.0f + p.tint), 0.06f);
    float h01 = clampf(p.y / H, 0, 1);
    lc = lc * lerpf(0.82f, 1.05f, h01);
    for (int k = 0; k < segs; k++) {
      float f0 = flexAt(c[k].y, H, 0.6f) + 0.2f * (float)k / segs;
      float f1 = flexAt(c[k + 1].y, H, 0.6f) + 0.2f * (float)(k + 1) / segs;
      vec3 ct = lc * (1.0f + 0.04f * k);
      vec3 cs = lc * 0.78f;
      softQuad(m, c[k], c[k + 1], lft[k + 1], lft[k], ct, ct, cs, cs, f0, f1, f1, f0, 0.7f);
      softQuad(m, c[k], rgt[k], rgt[k + 1], c[k + 1], ct, cs, cs, ct, f0, f0, f1, f1, 0.7f);
    }
  }
  // slim dark inner cone along the trunk: the gaps between the sprays stay airy, without seeing straight through
  {
    const int n = detail == 0 ? 9 : 7;
    float ys[4] = {crownBase + 0.2f, lerpf(crownBase, H, 0.3f), lerpf(crownBase, H, 0.62f), H * 0.97f};
    vec3 cc = leaf * (detail == 0 ? 0.72f : 0.8f);
    for (int k = 0; k < 3; k++) {
      float r0 = crownR(ys[k]) * 0.24f, r1 = k == 2 ? 0.05f : crownR(ys[k + 1]) * 0.24f;
      float f0 = flexAt(ys[k], H, 0.4f), f1 = flexAt(ys[k + 1], H, 0.4f);
      for (int i = 0; i < n; i++) {
        float a0 = (float)i / n * 2 * PI, a1 = (float)(i + 1) / n * 2 * PI;
        vec3 p0 = trunkAt(ys[k]) + dirYaw(a0) * r0 - vec3(0, r0 * 0.4f, 0), p1 = trunkAt(ys[k]) + dirYaw(a1) * r0 - vec3(0, r0 * 0.4f, 0);
        vec3 q0 = trunkAt(ys[k + 1]) + dirYaw(a0) * r1, q1 = trunkAt(ys[k + 1]) + dirYaw(a1) * r1;
        softQuad(m, p0, p1, q1, q0, cc, cc, cc * 1.1f, cc * 1.1f, f0, f0, f1, f1, 0.3f);
      }
    }
  }
  // leader tip
  vec3 top = trunkAt(H);
  float ft = flexAt(H, H, 0.6f);
  for (int i = 0; i < 4; i++) {
    float a = i * PI * 0.5f;
    vec3 p0 = trunkAt(H - 1.2f * S) + dirYaw(a) * 0.3f, p1 = trunkAt(H - 1.2f * S) + dirYaw(a + PI * 0.5f) * 0.3f;
    m.softTri(p0, top + vec3(0, 0.2f, 0), p1, leaf * 1.05f, ft * 0.7f, ft, ft * 0.7f, 0.5f);
  }
}

// ================================================================ stone pine / Pinus cembra (mountains)
// Twisted trunk, a few strong up-curving branches carrying flattened dark blue-green needle pads,
// wind-shaped: the crown streams leeward, windward branches are short or dead.
void buildStonePine(MeshData& m, Rng& r, int detail) {
  float H = r.range(9.0f, 11.0f);
  float S = H / 10.0f;
  float windA = r.range(0, 2 * PI);  // leeward direction: the crown streams this way
  vec3 wind = dirYaw(windA);
  float twist = r.range(0, 2 * PI);
  float wob = r.range(0.2f, 0.4f) * S;
  float bendK = r.range(1.0f, 1.8f) * S;
  vec3 bark(0.38f, 0.30f, 0.26f);
  vec3 needle(0.14f, 0.25f, 0.21f);
  needle = jitterColor(r, needle, 0.05f);
  vec3 deadWood(0.60f, 0.57f, 0.52f);
  float R0 = r.range(0.38f, 0.48f) * S;
  float topY = H * 0.84f;
  auto trunkAt = [&](float y) {
    float t = clampf(y / H, 0, 1);
    return wind * (t * t * bendK) +
           vec3(std::cos(twist + t * 5.0f) * wob * std::sin(PI * t), y, std::sin(twist + t * 5.0f) * wob * std::sin(PI * t));
  };

  // a few strong branches; windward ones are short, leeward ones long
  const int NB = 6;
  struct Br { float y, a, len, elev; vec3 s, mid, e; } br[NB];
  float rot = r.range(0, 2 * PI);
  for (int b = 0; b < NB; b++) {
    float t = (float)b / (NB - 1);
    br[b].y = H * lerpf(0.30f, 0.76f, t) + r.range(-0.3f, 0.3f);
    br[b].a = rot + b * 2.3f + r.range(-0.3f, 0.3f);
    float lee = 0.5f + 0.5f * std::cos(br[b].a - windA);  // 1 = leeward
    br[b].len = lerpf(3.4f, 1.9f, t) * lerpf(0.45f, 1.35f, lee) * r.range(0.9f, 1.1f) * S;
    br[b].elev = r.range(0.05f, 0.35f);
  }
  for (int b = 0; b < NB; b++) {
    Br& p = br[b];
    p.s = trunkAt(p.y);
    vec3 d = dirYawElev(p.a, p.elev);
    vec3 d2 = normalize(d + wind * 0.4f);
    p.mid = p.s + d * (p.len * 0.6f);
    // tips curve upward (candelabra) and drift downwind
    p.e = p.mid + normalize(d2 + vec3(0, 1.0f, 0)) * (p.len * 0.5f);
  }
  // flattened needle pads: one at each branch tip, one mid-branch, two at the crown top
  struct Cl { vec3 c; vec3 rs; float tint; int br; };
  std::vector<Cl> cl;
  for (int b = 0; b < NB; b++) {
    const Br& p = br[b];
    float k = clampf(p.len / (2.5f * S), 0.5f, 1.4f);
    cl.push_back({p.e + vec3(0, 0.3f, 0) + wind * 0.25f, vec3(1.3f, 0.75f, 1.3f) * (S * lerpf(0.75f, 1.1f, k)), r.range(-0.08f, 0.08f), b});
    cl.push_back({lerp(p.s, p.mid, 0.7f) + vec3(0, 0.45f, 0), vec3(0.95f, 0.55f, 0.95f) * (S * lerpf(0.7f, 1.05f, k)), r.range(-0.1f, 0.05f), b});
  }
  vec3 top = trunkAt(topY);
  cl.push_back({top + vec3(0, 0.7f, 0) + wind * 0.35f, vec3(1.45f, 0.95f, 1.45f) * S, r.range(-0.05f, 0.1f), -1});
  cl.push_back({trunkAt(topY - 1.4f * S) + wind * 1.0f * S + vec3(0, 0.3f, 0), vec3(1.25f, 0.7f, 1.25f) * S, r.range(-0.08f, 0.06f), -2});
  for (auto& c : cl)
    c.c = c.c + vec3(r.range(-0.2f, 0.2f), r.range(-0.15f, 0.15f), r.range(-0.2f, 0.2f));
  // a bleached dead branch on the windward side
  bool dead = r.uniform() < 0.65f;
  float deadY = H * r.range(0.35f, 0.55f);
  float deadA = windA + PI + r.range(-0.5f, 0.5f);
  float deadL = r.range(1.2f, 2.0f) * S;
  float deadE = r.range(-0.1f, 0.3f);

  // trunk
  int tn = lodPick(detail, 7, 4, 2);
  std::vector<vec3> path;
  std::vector<float> rad;
  for (int k = 0; k < tn; k++) {
    float t = (float)k / (tn - 1);
    float y = lerpf(-0.4f, topY + 0.6f, t);
    path.push_back(trunkAt(y));
    rad.push_back(lerpf(R0, 0.09f, std::pow(t, 0.85f)) * (t < 0.12f ? 1.0f + (0.12f - t) * 2.5f : 1.0f));
  }
  tube(m, path, rad, lodPick(detail, 8, 6, 4), bark * 0.75f, bark * 1.05f, H, 0.08f);

  if (detail < 2) {
    for (int b = 0; b < NB; b++) {
      const Br& p = br[b];
      float r0 = (0.11f + 0.05f * p.len) * S;
      if (detail == 0) tube(m, {p.s, p.mid, bez(p.mid, p.mid + (p.e - p.mid) * 0.4f, p.e, 0.5f), p.e}, {r0, r0 * 0.72f, r0 * 0.5f, r0 * 0.3f}, 5, bark, bark * 1.1f, H, 0.2f);
      else tube(m, {p.s, p.mid, p.e}, {r0, r0 * 0.65f, r0 * 0.3f}, 4, bark, bark * 1.1f, H, 0.2f);
    }
    if (dead) {
      vec3 s = trunkAt(deadY);
      vec3 e = s + dirYawElev(deadA, deadE) * deadL;
      vec3 e2 = e + dirYawElev(deadA + 0.6f, 0.4f) * (deadL * 0.4f);
      tube(m, {s, e, e2}, {0.09f * S, 0.05f * S, 0.015f}, detail ? 3 : 4, deadWood * 0.9f, deadWood, H, 0.1f);
    }
  }

  // needle pads: lighter on top, dark underneath
  for (size_t c = 0; c < cl.size(); c++) {
    const Cl& k = cl[c];
    bool outer = (c % 2) == 0 || k.br < 0;
    if (detail >= 2 && (!outer || k.br == -2)) continue;
    float g = detail >= 2 ? 1.25f : (detail == 1 ? 1.06f : 1.0f);
    vec3 col = needle * (1.0f + k.tint);
    blob(m, r, k.c, k.rs * g, detail == 0 ? 1 : 0, col, 0.1f, detail == 0 ? 0.22f : 0.14f, H, 0.75f, true);
  }
}
