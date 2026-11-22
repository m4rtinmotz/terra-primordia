// Layered jungle vegetation (v3.2): emergent umbrella trees above a closed mid canopy, vine-draped
// understory trees and heliconia clumps on the ground. Style follows plants_biome.cpp: low-poly, flat or
// soft-shaded triangles, natural desaturated vertex colours. Shape-defining random values are drawn first
// so the 3 LODs of one seed match; far LODs stay very cheap because the jungle is the densest biome.
#include "plants_biome.h"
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

// Tapered tube along a polyline, smooth normals (same as plants_biome.cpp).
void tube(MeshData& m, const std::vector<vec3>& path, const std::vector<float>& radii, int segs,
          vec3 col0, vec3 col1, float flexH, float flexScale) {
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
}

// Displaced flat- or soft-shaded icosphere blob (foliage clump), darker underneath.
// cullY: faces whose centroid is below are dropped (flat-bottomed crowns are cheaper).
void blob(MeshData& m, Rng& r, vec3 center, vec3 radii, int subdiv, vec3 col, vec3 col2, float mix2, float colVar,
          float displace, float flexH, float flexScale, float cullY = -1e9f) {
  IcoSphere ico(subdiv);
  std::vector<vec3> p(ico.verts.size());
  for (size_t i = 0; i < p.size(); i++) {
    vec3 d = ico.verts[i];
    float k = 1.0f + r.range(-displace, displace);
    p[i] = center + vec3(d.x * radii.x, d.y * radii.y, d.z * radii.z) * k;
  }
  for (size_t i = 0; i < ico.faces.size(); i += 3) {
    vec3 a = p[ico.faces[i]], b = p[ico.faces[i + 1]], c = p[ico.faces[i + 2]];
    vec3 base = r.uniform() < mix2 ? lerp(col, col2, r.range(0.6f, 1.0f)) : col;
    vec3 fc = jitterColor(r, base, colVar);
    if ((a.y + b.y + c.y) / 3.0f < cullY) continue;
    vec3 n = normalize(cross(b - a, c - a));
    float yc = ((a.y + b.y + c.y) / 3.0f - center.y) / (radii.y + 1e-3f);
    fc = fc * (0.62f + 0.38f * clampf(yc * 0.5f + 0.5f, 0, 1));
    vec3 sn = normalize(n * 0.6f + normalize((a + b + c) / 3.0f - center) * 0.4f + vec3(0, 0.25f, 0));
    m.tri(m.add(a, sn, fc, flexAt(a.y, flexH, flexScale)), m.add(b, sn, fc, flexAt(b.y, flexH, flexScale)),
          m.add(c, sn, fc, flexAt(c.y, flexH, flexScale)));
  }
}

// Flat triangle whose normal faces away from `inside`.
void flatTriOut(MeshData& m, vec3 a, vec3 b, vec3 c, vec3 col, float fa, float fb, float fc, vec3 inside) {
  vec3 n = cross(b - a, c - a);
  if (dot(n, (a + b + c) / 3.0f - inside) < 0) m.flatTri(a, c, b, col, fa, fc, fb);
  else m.flatTri(a, b, c, col, fa, fb, fc);
}

// Soft (upward-biased normal) quad a-b-c-d with per-corner colors and flex.
void softQuad(MeshData& m, vec3 a, vec3 b, vec3 c, vec3 d, vec3 ca, vec3 cb, vec3 cc, vec3 cd,
              float fa, float fb, float fc, float fd, float up = 0.8f) {
  vec3 n = normalize(cross(c - a, d - b));
  if (n.y < 0) n = -n;
  n = normalize(n + vec3(0, up, 0));
  uint32_t ia = m.add(a, n, ca, fa), ib = m.add(b, n, cb, fb), ic = m.add(c, n, cc, fc), id = m.add(d, n, cd, fd);
  m.tri(ia, ib, ic);
  m.tri(ia, ic, id);
}

// Plank buttress root: a thin curved fin from the trunk out to the ground (both faces at detail 0).
void buttress(MeshData& m, float a, float trunkR, float L, float h, float th, vec3 col, int detail) {
  vec3 d = dirYaw(a), sd(-d.z, 0, d.x);
  vec3 T = d * (trunkR * 0.7f) + vec3(0, h, 0), M = d * (trunkR + L * 0.4f) + vec3(0, h * 0.3f, 0);
  vec3 O = d * (trunkR + L) + vec3(0, -0.3f, 0), B = d * (trunkR * 0.7f) + vec3(0, -0.3f, 0);
  vec3 Mb = d * (trunkR + L * 0.4f) + vec3(0, -0.3f, 0);
  if (detail == 0) {
    for (int s = -1; s <= 1; s += 2) {
      vec3 o = sd * (th * s), ins = sd * (-s * 1.0f);
      flatTriOut(m, B + o, Mb + o, M + o * 0.8f, col, 0, 0, 0, ins);
      flatTriOut(m, B + o, M + o * 0.8f, T + o * 0.6f, col, 0, 0, 0, ins);
      flatTriOut(m, Mb + o, O + o * 0.4f, M + o * 0.8f, col, 0, 0, 0, ins);
    }
    vec3 c = col * 1.06f;
    flatTriOut(m, T + sd * (th * 0.6f), T - sd * (th * 0.6f), M + sd * (th * 0.8f), c, 0, 0, 0, Mb);
    flatTriOut(m, M + sd * (th * 0.8f), T - sd * (th * 0.6f), M - sd * (th * 0.8f), c, 0, 0, 0, Mb);
    flatTriOut(m, M + sd * (th * 0.8f), M - sd * (th * 0.8f), O + sd * (th * 0.4f), c, 0, 0, 0, Mb);
    flatTriOut(m, O + sd * (th * 0.4f), M - sd * (th * 0.8f), O - sd * (th * 0.4f), c, 0, 0, 0, Mb);
  } else {
    m.flatTri(B, Mb, M, col, 0, 0, 0);
    m.flatTri(B, M, T, col, 0, 0, 0);
    m.flatTri(Mb, O, M, col, 0, 0, 0);
  }
}

// Hanging liana: a thin rope from s dropping by `drop`, slightly swinging out; sways most at the bottom.
void liana(MeshData& m, vec3 s, float drop, float swing, float yaw, float rad, vec3 col, int segs) {
  vec3 d = dirYaw(yaw);
  std::vector<vec3> p;
  std::vector<float> rr;
  for (int k = 0; k <= segs; k++) {
    float t = (float)k / segs;
    p.push_back(s + d * (swing * std::sin(t * PI * 0.9f)) - vec3(0, drop * t, 0));
    rr.push_back(rad * (1.0f - 0.4f * t));
  }
  uint32_t v0 = (uint32_t)m.v.size();
  tube(m, p, rr, 3, col, col * 1.12f, 1.0f, 0.0f);
  // flex: 0.2 at the anchor, 1 at the free end
  for (uint32_t i = v0; i < (uint32_t)m.v.size(); i++) {
    float t = clampf((s.y - m.v[i].py) / std::max(drop, 0.1f), 0, 1);
    m.v[i].flex = 0.2f + 0.8f * t;
  }
}

// Leafy vine strand: a narrow ribbon with small leaves, hanging straight down from `top`.
void vineStrand(MeshData& m, Rng& r, vec3 top, float len, float yaw, float w, int segs, bool leaves, vec3 col, vec3 leafCol) {
  vec3 sd = dirYaw(yaw);
  vec3 out(-sd.z, 0, sd.x);
  float wob = r.range(0.0f, 2 * PI);
  vec3 prevC = top;
  for (int k = 0; k < segs; k++) {
    float t0 = (float)k / segs, t1 = (float)(k + 1) / segs;
    vec3 c0 = top - vec3(0, len * t0, 0) + out * (0.15f * std::sin(wob + t0 * 5.0f));
    vec3 c1 = top - vec3(0, len * t1, 0) + out * (0.15f * std::sin(wob + t1 * 5.0f));
    if (k == 0) c0 = prevC;
    float w0 = w * (1.0f - 0.5f * t0), w1 = w * (1.0f - 0.5f * t1);
    float f0 = 0.2f + 0.8f * t0, f1 = 0.2f + 0.8f * t1;
    vec3 ca = col * (0.9f + 0.1f * (float)(k & 1)), cb = col;
    softQuad(m, c0 - sd * w0, c0 + sd * w0, c1 + sd * w1, c1 - sd * w1, ca, ca, cb, cb, f0, f0, f1, f1, 0.3f);
    if (leaves) {
      // a small leaf pointing out and down from the joint, alternating sides
      float sgn = (k & 1) ? 1.0f : -1.0f;
      vec3 b = c1, tip = c1 + sd * (sgn * 0.32f) + out * r.range(-0.15f, 0.25f) - vec3(0, 0.22f, 0);
      vec3 sdw = out * 0.10f;
      m.flatTri(b - sdw, b + sdw, tip, jitterColor(r, leafCol, 0.1f), f1, f1, f1);
    }
    prevC = c1;
  }
}

}  // namespace

// ---------------------------------------------------------------- emergent umbrella tree (kapok-like)
void buildEmergent(MeshData& m, Rng& r, int detail) {
  float H = r.range(42.0f, 54.0f);
  float R = r.range(10.0f, 14.0f);  // crown radius
  float rot = r.range(0, 2 * PI);
  vec3 bark = jitterColor(r, vec3(0.55f, 0.53f, 0.46f), 0.05f);
  vec3 leaf = jitterColor(r, vec3(0.24f, 0.38f, 0.15f), 0.06f);
  vec3 leaf2 = r.uniform() < 0.25f ? vec3(0.46f, 0.48f, 0.20f) : vec3(0.30f, 0.44f, 0.18f);  // some carry a light flush
  vec3 vine(0.30f, 0.32f, 0.17f);
  float lx = r.range(-1.2f, 1.2f), lz = r.range(-1.2f, 1.2f);
  float crownY = H * 0.82f;
  const int NB = 5;
  vec3 tips[NB];
  float brA[NB];
  for (int b = 0; b < NB; b++) {
    brA[b] = rot + b * (2 * PI / NB) + r.range(-0.3f, 0.3f);
    float L = R * r.range(0.55f, 0.75f);
    tips[b] = vec3(lx, 0, lz) + dirYaw(brA[b]) * L + vec3(0, H * r.range(0.88f, 0.93f), 0);
  }
  float butL[5], butH[5];
  for (int b = 0; b < 5; b++) { butL[b] = r.range(3.0f, 4.6f); butH[b] = r.range(4.5f, 7.0f); }
  // trunk: tall, straight, pale
  vec3 top(lx, crownY, lz);
  std::vector<vec3> path = {{0, -0.5f, 0}, {0, 6.0f, 0}, {lx * 0.4f, H * 0.45f, lz * 0.4f}, top, top + vec3(0, H * 0.08f, 0)};
  std::vector<float> rad = {1.25f, 0.95f, 0.75f, 0.55f, 0.38f};
  if (detail >= 2) { path = {path[0], path[2], path[4]}; rad = {1.2f, 0.75f, 0.38f}; }
  tube(m, path, rad, lodPick(detail, 8, 6, 4), bark * 0.8f, bark, H, 0.05f);
  if (detail <= 1)
    for (int b = 0; b < 5; b++) buttress(m, rot + 0.6f + b * (2 * PI / 5), 1.0f, butL[b], butH[b], 0.2f, bark * 0.85f, detail);
  // near-horizontal limbs to the umbrella
  if (detail <= 1)
    for (int b = 0; b < NB; b++) {
      vec3 s = top + vec3(0, r.range(-1.0f, 1.5f), 0);
      vec3 e = tips[b] - vec3(0, 1.0f, 0);
      vec3 mid = lerp(s, e, 0.5f) + vec3(0, 1.6f, 0);
      if (detail == 0) tube(m, {s, mid, e}, {0.45f, 0.3f, 0.16f}, 5, bark, bark, H, 0.15f);
      else tube(m, {s, e}, {0.42f, 0.16f}, 3, bark, bark, H, 0.15f);
    }
  // flat umbrella crown: one wide pad per limb plus a central dome
  if (detail <= 1) {
    for (int b = 0; b < NB; b++)
      blob(m, r, tips[b] + vec3(0, 0.6f, 0), vec3(R * 0.42f, R * 0.17f, R * 0.42f), detail ? 0 : 1, leaf, leaf2, 0.3f,
           0.12f, 0.22f, H, 0.5f);
    blob(m, r, top + vec3(0, H * 0.11f, 0), vec3(R * 0.45f, R * 0.2f, R * 0.45f), detail ? 0 : 1, leaf, leaf2, 0.3f,
         0.12f, 0.22f, H, 0.5f);
  } else {
    // far: three broad pads
    for (int b = 0; b < 3; b++) {
      vec3 c = lerp(top + vec3(0, H * 0.1f, 0), tips[(b * 5) / 3], 0.55f);
      blob(m, r, c, vec3(R * 0.62f, R * 0.2f, R * 0.62f), 0, leaf, leaf2, 0.3f, 0.12f, 0.15f, H, 0.5f);
    }
  }
  // lianas dropping from the limbs, some all the way to the forest floor
  if (detail == 0)
    for (int l = 0; l < 5; l++) {
      vec3 s = lerp(top, tips[l], r.range(0.4f, 0.85f));
      liana(m, s, s.y - r.range(0.5f, 12.0f), r.range(-0.8f, 0.8f), brA[l] + 1.2f, 0.08f, vine, 4);
    }
}

// ---------------------------------------------------------------- mid-canopy tree (closed crowns 18-28 m)
void buildCanopyTree(MeshData& m, Rng& r, int detail) {
  float H = r.range(18.0f, 27.0f);
  float CR = r.range(5.5f, 7.5f);
  float rot = r.range(0, 2 * PI);
  vec3 bark = jitterColor(r, vec3(0.46f, 0.42f, 0.34f), 0.08f);
  // per-tree foliage tone: mostly deep greens, a few olive or reddish new-flush trees break the monotony
  float tone = r.uniform();
  vec3 leaf = tone < 0.12f ? vec3(0.34f, 0.36f, 0.14f) : (tone < 0.18f ? vec3(0.36f, 0.26f, 0.16f) : vec3(0.16f, 0.31f, 0.11f));
  leaf = jitterColor(r, leaf, 0.08f);
  vec3 leaf2 = jitterColor(r, vec3(0.22f, 0.38f, 0.14f), 0.08f);
  vec3 vine(0.28f, 0.32f, 0.16f), vineLeaf(0.20f, 0.36f, 0.12f);
  float lx = r.range(-0.8f, 0.8f), lz = r.range(-0.8f, 0.8f);
  vec3 top(lx, H * 0.66f, lz);
  // crown clumps: a dome on top and a ring of lower, wider clumps (shape drawn first for all LODs)
  const int NC = 6;
  vec3 cc[NC];
  float cr[NC];
  cc[0] = top + vec3(0, H * 0.22f, 0);
  cr[0] = CR * 0.6f;
  for (int c = 1; c < NC; c++) {
    float a = rot + c * (2 * PI / (NC - 1)) + r.range(-0.25f, 0.25f);
    cc[c] = top + dirYaw(a) * (CR * r.range(0.45f, 0.65f)) + vec3(0, H * r.range(0.05f, 0.15f), 0);
    cr[c] = CR * r.range(0.45f, 0.58f);
  }
  float lianaY[3], lianaDrop[3], lianaA[3];
  for (int l = 0; l < 3; l++) {
    lianaA[l] = rot + l * 2.1f + r.range(-0.4f, 0.4f);
    lianaY[l] = r.range(0.55f, 0.7f);
    lianaDrop[l] = r.range(0.6f, 0.97f);
  }
  // trunk
  std::vector<vec3> path = {{0, -0.4f, 0}, {0, 2.5f, 0}, {lx * 0.5f, H * 0.4f, lz * 0.5f}, top, cc[0]};
  std::vector<float> rad = {0.62f, 0.46f, 0.38f, 0.28f, 0.12f};
  if (detail >= 2) { path = {path[0], top}; rad = {0.55f, 0.28f}; }
  tube(m, path, rad, lodPick(detail, 6, 5, 3), bark * 0.8f, bark, H, 0.05f);
  if (detail == 0)
    for (int b = 0; b < 3; b++) buttress(m, rot + b * 2.1f, 0.4f, r.range(0.8f, 1.4f), r.range(1.2f, 2.2f), 0.09f, bark * 0.85f, 0);
  // limbs to the outer clumps
  if (detail <= 1)
    for (int c = 1; c < NC; c += (detail ? 2 : 1)) {
      vec3 s = top - vec3(0, 1.0f, 0);
      tube(m, {s, cc[c] - vec3(0, cr[c] * 0.2f, 0)}, {0.2f, 0.08f}, 3, bark, bark, H, 0.2f);
    }
  // crown: subdivided clumps near, few coarse ones far (flat-bottomed: the underside is never seen from above)
  if (detail == 0) {
    for (int c = 0; c < NC; c++)
      blob(m, r, cc[c], vec3(cr[c], cr[c] * 0.62f, cr[c]), 1, leaf, leaf2, 0.35f, 0.1f, 0.22f, H, 0.45f);
  } else if (detail == 1) {
    for (int c = 0; c < NC; c++)
      blob(m, r, cc[c], vec3(cr[c], cr[c] * 0.62f, cr[c]) * 1.08f, 0, leaf, leaf2, 0.35f, 0.1f, 0.18f, H, 0.45f);
  } else {
    blob(m, r, top + vec3(0, H * 0.14f, 0), vec3(CR * 1.05f, CR * 0.55f, CR * 1.05f), 0, leaf, leaf2, 0.35f, 0.1f, 0.15f, H,
         0.45f, top.y - CR * 0.25f);
  }
  // hanging lianas and a few leafy vine curtains under the crown
  if (detail == 0) {
    for (int l = 0; l < 3; l++) {
      vec3 s = top + dirYaw(lianaA[l]) * (CR * 0.6f) + vec3(0, H * (lianaY[l] - 0.66f), 0);
      liana(m, s, s.y * lianaDrop[l], r.range(-0.6f, 0.6f), lianaA[l] + 1.4f, 0.05f, vine, 3);
    }
    for (int l = 0; l < 4; l++) {
      float a = rot + 0.7f + l * 1.6f;
      vec3 s = top + dirYaw(a) * (CR * r.range(0.7f, 0.95f)) + vec3(0, H * 0.04f, 0);
      vineStrand(m, r, s, s.y * r.range(0.3f, 0.6f), a + PI * 0.5f, 0.12f, 4, true, vine, vineLeaf);
    }
  }
}

// ---------------------------------------------------------------- understory tree draped in vine curtains
void buildVineTree(MeshData& m, Rng& r, int detail) {
  float H = r.range(7.0f, 11.0f);
  float CR = r.range(2.4f, 3.4f);
  float rot = r.range(0, 2 * PI);
  vec3 bark = jitterColor(r, vec3(0.40f, 0.37f, 0.30f), 0.08f);
  vec3 leaf = jitterColor(r, vec3(0.15f, 0.30f, 0.10f), 0.08f), leaf2(0.24f, 0.40f, 0.14f);
  vec3 vine = jitterColor(r, vec3(0.22f, 0.36f, 0.13f), 0.08f), vineLeaf(0.28f, 0.46f, 0.16f);
  float lean = r.range(-0.7f, 0.7f);
  vec3 top(lean, H * 0.82f, lean * 0.4f);
  const int NS = 14;
  float sA[NS], sR[NS], sL[NS];
  for (int k = 0; k < NS; k++) {
    sA[k] = rot + k * (2 * PI / NS) + r.range(-0.2f, 0.2f);
    sR[k] = CR * r.range(0.65f, 1.0f);
    sL[k] = r.range(0.45f, 0.92f);
  }
  tube(m, {{0, -0.3f, 0}, {lean * 0.3f, H * 0.4f, 0}, top}, {0.22f, 0.17f, 0.11f}, lodPick(detail, 5, 4, 3), bark * 0.85f, bark, H, 0.1f);
  // crown: two or three flattened clumps
  int nb = lodPick(detail, 3, 2, 1);
  for (int b = 0; b < nb; b++) {
    vec3 c = top + (b == 0 ? vec3(0, 0.6f, 0) : dirYaw(rot + b * 2.6f) * (CR * 0.45f) + vec3(0, 0.1f, 0));
    float rs = (nb == 1 ? 1.15f : 0.75f) * CR;
    blob(m, r, c, vec3(rs, rs * 0.45f, rs), detail ? 0 : 1, leaf, leaf2, 0.3f, 0.1f, 0.2f, H, 0.35f);
  }
  // vine curtain hanging from the crown rim, most strands reaching low over the ground
  int ns = lodPick(detail, NS, 8, 5);
  for (int k = 0; k < ns; k++) {
    int i = (k * NS) / ns;
    vec3 s = top + dirYaw(sA[i]) * sR[i] + vec3(0, -0.1f, 0);
    float len = s.y * sL[i];
    if (detail == 2) {
      vec3 sd = dirYaw(sA[i] + PI * 0.5f) * 0.3f;
      softQuad(m, s - sd, s + sd, s + sd * 0.5f - vec3(0, len, 0), s - sd * 0.5f - vec3(0, len, 0), vine, vine, vine, vine,
               0.2f, 0.2f, 1.0f, 1.0f, 0.3f);
    } else {
      vineStrand(m, r, s, len, sA[i] + PI * 0.5f, detail ? 0.2f : 0.13f, detail ? 2 : 5, detail == 0, vine, vineLeaf);
    }
  }
}

// ---------------------------------------------------------------- heliconia clump (paddle leaves, red bracts)
void buildHeliconia(MeshData& m, Rng& r, int detail) {
  struct LeafP { float a, h, L, el, roll; };
  const int NL = 7;
  LeafP lp[NL];
  float rot = r.range(0, 2 * PI);
  for (int i = 0; i < NL; i++) {
    lp[i].a = rot + i * 2.4f + r.range(-0.3f, 0.3f);
    lp[i].h = r.range(0.7f, 1.3f);
    lp[i].L = r.range(0.9f, 1.4f);
    lp[i].el = r.range(0.5f, 1.15f);
    lp[i].roll = r.range(-0.3f, 0.3f);
  }
  bool yellow = r.uniform() < 0.3f;
  vec3 bractC = yellow ? vec3(0.92f, 0.66f, 0.12f) : vec3(0.82f, 0.16f, 0.10f);
  vec3 bractTip = yellow ? vec3(0.95f, 0.85f, 0.30f) : vec3(0.95f, 0.72f, 0.18f);
  float flA[2] = {rot + 1.0f, rot + 3.6f}, flH[2] = {r.range(1.3f, 1.7f), r.range(1.1f, 1.5f)};
  vec3 stem(0.30f, 0.42f, 0.18f), rib(0.36f, 0.56f, 0.22f), edge(0.18f, 0.40f, 0.12f);
  const float HH = 2.6f;
  int nl = lodPick(detail, NL, 5, 3);
  int S = lodPick(detail, 4, 2, 1);
  for (int i = 0; i < nl; i++) {
    const LeafP& p = lp[i];
    vec3 d = dirYaw(p.a), sd(-d.z, 0, d.x);
    vec3 base = d * 0.08f, P = d * (p.h * 0.15f) + vec3(0, p.h, 0);
    if (detail == 0) tube(m, {base, P}, {0.03f, 0.022f}, 3, stem * 0.9f, stem, HH, 0.5f);
    else m.flatTri(base - sd * 0.04f, base + sd * 0.04f, P, stem, 0, 0, flexAt(P.y, HH, 0.5f));
    // long paddle blade rising from the petiole, tip bending over
    vec3 dir = normalize(d * std::cos(p.el) + vec3(0, std::sin(p.el), 0));
    vec3 bsd = normalize(sd + vec3(0, p.roll, 0));
    float W = p.L * 0.17f;
    vec3 rj = jitterColor(r, rib, 0.07f), ej = jitterColor(r, edge, 0.08f);
    vec3 pm = P, pl = P, pr = P;
    float pf = flexAt(P.y, HH, 0.5f);
    for (int k = 1; k <= S; k++) {
      float t = (float)k / S;
      vec3 c = P + dir * (t * p.L) - vec3(0, t * t * 0.35f * p.L, 0) + d * (t * t * 0.2f * p.L);
      float w = (k == S) ? W * 0.15f : W * std::sin(PI * (0.15f + 0.85f * t));
      vec3 nm = c + vec3(0, 0.015f, 0), nl2 = c - bsd * w, nr = c + bsd * w;
      float f = clampf(pf + 0.6f * t, 0, 1);
      softQuad(m, pm, pl, nl2, nm, rj, ej, ej, rj, pf, pf, f, f, 0.5f);
      softQuad(m, pm, nm, nr, pr, rj, rj, ej, ej, pf, f, f, pf, 0.5f);
      pm = nm; pl = nl2; pr = nr; pf = f;
    }
  }
  // inflorescences: upright stalk with alternating boat-shaped bracts
  int nf = lodPick(detail, 2, 1, 0);
  int nbr = lodPick(detail, 6, 4, 0);
  for (int f = 0; f < nf; f++) {
    vec3 d = dirYaw(flA[f]), sd(-d.z, 0, d.x);
    vec3 top = d * 0.35f + vec3(0, flH[f], 0);
    tube(m, {d * 0.05f, top}, {0.025f, 0.02f}, 3, stem, stem, HH, 0.5f);
    for (int b = 0; b < nbr; b++) {
      float t = (float)b / nbr;
      vec3 j = lerp(top - vec3(0, 0.55f, 0), top, t) + d * (0.02f * b);
      float sgn = (b & 1) ? 1.0f : -1.0f;
      float L = 0.2f * (1.0f - 0.4f * t);
      vec3 tip = j + sd * (sgn * L) + vec3(0, L * 0.6f, 0);
      vec3 back = j + vec3(0, 0.06f, 0);
      float fl = flexAt(j.y, HH, 0.5f);
      vec3 col = jitterColor(r, bractC, 0.06f);
      flatTriOut(m, j - d * 0.03f, back - d * 0.03f, tip, col, fl, fl, fl, j - d);
      flatTriOut(m, j + d * 0.03f, back + d * 0.03f, tip, lerp(col, bractTip, 0.5f), fl, fl, fl, j + d);
    }
  }
}
