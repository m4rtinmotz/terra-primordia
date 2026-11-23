// v3 land creatures: ceratops (frilled horned herbivore), sailback (Dimetrodon-like synapsid),
// ibex (mountain goat-antelope) and duckbill (crested hadrosaur).
// Low-poly, flat-shaded, vertex-coloured; same vertex layout and part conventions as fauna.cpp
// (see creatures_sea_land.h): +Z forward, +Y up, +X left, feet at y = 0, legs are parts 1-4 pivoting
// at the hips / shoulders, 5 the tail, 6 the neck + head.
#include "creatures_sea_land.h"
#include "fauna.h"
#include "meshes.h"
#include <cmath>
#include <vector>

namespace {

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

struct LBuilder {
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

// Half-width (x) of an axis-aligned ellipsoid at local height dy and depth dz (0 outside).
float ellHalfWidth(vec3 rad, float dy, float dz) {
  float q = 1.0f - (dy * dy) / (rad.y * rad.y) - (dz * dz) / (rad.z * rad.z);
  return q > 0 ? rad.x * std::sqrt(q) : 0.0f;
}
// Top (y) of an axis-aligned ellipsoid centred at c at depth z.
float ellTop(vec3 c, vec3 rad, float z) {
  float u = (z - c.z) / rad.z;
  return c.y + rad.y * std::sqrt(std::fmax(0.0f, 1.0f - u * u));
}

// ------------------------------------------------------------------ ceratops
// Bony frill: a thick, slightly cupped fan behind the skull with a scalloped rim and a coloured pattern.
void ceratopsFrill(LBuilder& b, vec3 c0, vec3 up, float R, vec3 skin, vec3 bandA, vec3 bandB, vec3 rim, vec3 spot,
                   vec3 piv) {
  const int S = 14;
  const float halfA = 1.72f;
  const float rings[4] = {0.0f, 0.42f, 0.74f, 1.0f};
  vec3 side(1, 0, 0);
  vec3 nrm = normalize(cross(side, up));  // faces forward / up
  const float th = 0.05f;
  auto P = [&](int k, int i) {
    float a = -halfA + 2.0f * halfA * (float)i / S;
    float rr = R * rings[k];
    float cup = 0.16f * (rings[k] * rings[k]) * std::fabs(std::sin(a));  // sides curve forward
    return c0 + (side * (std::sin(a) * 1.05f) + up * std::cos(a)) * rr + nrm * cup;
  };
  for (int i = 0; i < S; i++) {
    float am = -halfA + 2.0f * halfA * ((float)i + 0.5f) / S;
    bool eyeSpot = std::fabs(std::fabs(am) - 0.85f) < 0.2f;
    for (int k = 0; k < 3; k++) {
      vec3 col = k == 0 ? skin : (k == 1 ? bandA : bandB);
      if (k == 1 && eyeSpot) col = spot;
      col = col * (1.0f + b.r.range(-0.04f, 0.04f));
      vec3 back = lerp(skin, col, 0.35f) * 0.85f;
      vec3 a0 = P(k, i), a1 = P(k, i + 1), b0 = P(k + 1, i), b1 = P(k + 1, i + 1);
      // front surface
      b.facing(a0 + nrm * th, b0 + nrm * th, b1 + nrm * th, nrm, col, piv, 6);
      if (k > 0) b.facing(a0 + nrm * th, b1 + nrm * th, a1 + nrm * th, nrm, col, piv, 6);
      // back surface
      b.facing(a0 - nrm * th, b0 - nrm * th, b1 - nrm * th, -nrm, back, piv, 6);
      if (k > 0) b.facing(a0 - nrm * th, b1 - nrm * th, a1 - nrm * th, -nrm, back, piv, 6);
    }
    // rim band + scallop (epoccipital) on the outer edge
    vec3 e0 = P(3, i), e1 = P(3, i + 1);
    vec3 out = normalize((e0 + e1) * 0.5f - c0);
    b.facing(e0 + nrm * th, e1 + nrm * th, e1 - nrm * th, out, rim, piv, 6);
    b.facing(e0 + nrm * th, e1 - nrm * th, e0 - nrm * th, out, rim, piv, 6);
    vec3 apex = (e0 + e1) * 0.5f + out * (R * 0.11f);
    vec3 sc = rim * (1.0f + b.r.range(-0.05f, 0.08f));
    b.facing(e0 + nrm * th, e1 + nrm * th, apex, nrm, sc, piv, 6);
    b.facing(e0 - nrm * th, e1 - nrm * th, apex, -nrm, sc * 0.85f, piv, 6);
  }
}

void buildCeratopsB(LBuilder& b) {
  vec3 skin(0.50f, 0.45f, 0.31f), belly(0.70f, 0.64f, 0.50f), stripe(0.33f, 0.30f, 0.21f);
  float pick = b.r.uniform();
  if (pick < 0.33f) { skin = vec3(0.42f, 0.43f, 0.29f); stripe = vec3(0.27f, 0.29f, 0.19f); }        // olive
  else if (pick < 0.6f) { skin = vec3(0.58f, 0.49f, 0.35f); stripe = vec3(0.40f, 0.31f, 0.22f); }    // sandy
  skin = b.vary(skin, 0.05f);
  // frill palettes (bandA, bandB, rim, eye spot)
  vec3 pal[4][4] = {
      {{0.78f, 0.62f, 0.40f}, {0.66f, 0.28f, 0.18f}, {0.38f, 0.20f, 0.14f}, {0.22f, 0.14f, 0.10f}},  // cream / rust
      {{0.82f, 0.54f, 0.22f}, {0.48f, 0.30f, 0.18f}, {0.30f, 0.20f, 0.14f}, {0.86f, 0.78f, 0.52f}},  // orange / brown
      {{0.70f, 0.68f, 0.52f}, {0.30f, 0.42f, 0.44f}, {0.20f, 0.26f, 0.26f}, {0.62f, 0.26f, 0.18f}},  // bone / teal
      {{0.80f, 0.70f, 0.30f}, {0.58f, 0.22f, 0.16f}, {0.30f, 0.16f, 0.12f}, {0.20f, 0.18f, 0.14f}},  // yellow / red
  };
  int pi = b.r.irange(0, 3);
  vec3 horn(0.80f, 0.74f, 0.60f), hornTip(0.30f, 0.27f, 0.22f), beak(0.22f, 0.20f, 0.18f), foot(0.30f, 0.28f, 0.24f);
  vec3 O(0);
  // body: main barrel + rump + chest masses
  EllOpts ob; ob.sub = 2; ob.pitch = 0.06f; ob.jitter = 0.03f; ob.stripes = 4.2f; ob.stripeCol = stripe;
  b.ellipsoid(vec3(0, 1.6f, -0.15f), vec3(0.95f, 0.82f, 2.0f), skin, belly, 0, O, ob);
  EllOpts om; om.sub = 1; om.jitter = 0.03f; om.stripes = 4.2f; om.stripeCol = stripe;
  b.ellipsoid(vec3(0, 1.72f, -0.95f), vec3(0.86f, 0.72f, 1.05f), skin, belly, 0, O, om);
  b.ellipsoid(vec3(0, 1.45f, 0.85f), vec3(0.82f, 0.74f, 0.95f), skin, belly, 0, O, om);
  // neck + head (part 6, pivot at the neck base)
  vec3 np(0, 1.58f, 1.25f);
  b.limb({np, vec3(0, 1.56f, 1.9f), vec3(0, 1.45f, 2.2f)}, {0.56f, 0.5f, 0.42f}, skin, 6, np, 6);
  EllOpts oh; oh.sub = 1; oh.pitch = 0.35f; oh.jitter = 0.02f;
  b.ellipsoid(vec3(0, 1.38f, 2.55f), vec3(0.38f, 0.42f, 0.74f), skin, belly, 6, np, oh);
  EllOpts oj; oj.sub = 1; oj.pitch = 0.3f;
  b.ellipsoid(vec3(0, 1.0f, 2.68f), vec3(0.27f, 0.17f, 0.5f), skin * 0.95f, belly, 6, np, oj);  // lower jaw
  // parrot beak
  b.limb({vec3(0, 1.12f, 3.12f), vec3(0, 0.94f, 3.36f), vec3(0, 0.76f, 3.42f)}, {0.17f, 0.1f, 0.025f}, beak * 1.3f,
         beak, 6, np, 5);
  // horns: two long brow horns and a short nose horn
  float hornLen = b.r.range(0.9f, 1.1f);
  for (int s = -1; s <= 1; s += 2) {
    vec3 h0(0.2f * s, 1.7f, 2.38f);
    vec3 h1 = h0 + vec3(0.07f * s, 0.32f, 0.5f) * hornLen;
    vec3 h2 = h0 + vec3(0.1f * s, 0.46f, 1.1f) * hornLen;
    b.limb({h0, h1, h2}, {0.12f, 0.08f, 0.012f}, horn, hornTip, 6, np, 5);
    b.eye(vec3(0.31f * s, 1.55f, 2.5f), 0.05f, np, 6);
    b.cone(vec3(0.3f * s, 1.12f, 2.42f), vec3(0.5f * s, 1.0f, 2.4f), 0.09f, horn * 0.9f, 6, np, 4);  // cheek horn
  }
  b.limb({vec3(0, 1.3f, 2.98f), vec3(0, 1.5f, 3.06f), vec3(0, 1.64f, 3.16f)}, {0.1f, 0.06f, 0.01f}, horn, hornTip, 6, np,
         4);
  ceratopsFrill(b, vec3(0, 1.55f, 2.08f), normalize(vec3(0, 0.78f, -0.62f)), 1.15f, skin, pal[pi][0], pal[pi][1],
                pal[pi][2], pal[pi][3], np);
  // thick tail
  vec3 tp(0, 1.7f, -1.6f);
  b.limb({tp, vec3(0, 1.58f, -2.5f), vec3(0, 1.3f, -3.25f), vec3(0, 0.98f, -3.8f)}, {0.5f, 0.36f, 0.2f, 0.05f}, skin,
         skin * 0.9f, 5, tp, 7, 1.05f);
  // legs: front sprawl a little at the elbow, hind are pillars with a big thigh
  vec3 legCol = skin * 0.88f;
  for (int s = -1; s <= 1; s += 2) {
    vec3 fh(0.6f * s, 1.38f, 1.05f);
    int pf = s > 0 ? 1 : 2;
    b.limb({fh, vec3(0.76f * s, 0.86f, 1.1f), vec3(0.72f * s, 0.34f, 1.14f), vec3(0.72f * s, 0.16f, 1.16f)},
           {0.32f, 0.23f, 0.2f, 0.21f}, legCol, foot, pf, fh, 6);
    EllOpts of; of.sub = 1;
    b.ellipsoid(vec3(0.72f * s, 0.11f, 1.2f), vec3(0.23f, 0.12f, 0.26f), foot, foot * 0.8f, pf, fh, of);
    vec3 bh(0.64f * s, 1.62f, -0.95f);
    int pb = s > 0 ? 3 : 4;
    EllOpts ot; ot.sub = 1; ot.pitch = -0.2f;
    b.ellipsoid(vec3(0.68f * s, 1.3f, -0.9f), vec3(0.3f, 0.62f, 0.52f), skin, legCol, pb, bh, ot);
    b.limb({bh, vec3(0.72f * s, 0.86f, -0.74f), vec3(0.72f * s, 0.44f, -0.98f), vec3(0.72f * s, 0.2f, -0.92f)},
           {0.36f, 0.27f, 0.22f, 0.23f}, legCol, foot, pb, bh, 6);
    b.ellipsoid(vec3(0.72f * s, 0.11f, -0.85f), vec3(0.26f, 0.12f, 0.31f), foot, foot * 0.8f, pb, bh, of);
  }
}

// ------------------------------------------------------------------ sailback (Dimetrodon-like)
void buildSailbackB(LBuilder& b) {
  vec3 skin(0.44f, 0.40f, 0.30f), belly(0.68f, 0.62f, 0.48f), spot(0.30f, 0.27f, 0.20f);
  if (b.r.uniform() < 0.45f) { skin = vec3(0.50f, 0.37f, 0.28f); spot = vec3(0.34f, 0.24f, 0.18f); }
  skin = b.vary(skin, 0.05f);
  vec3 sail(0.80f, 0.40f, 0.20f), sailDark(0.50f, 0.20f, 0.13f);
  if (b.r.uniform() < 0.4f) { sail = vec3(0.78f, 0.50f, 0.22f); sailDark = vec3(0.46f, 0.24f, 0.14f); }
  sail = b.vary(sail, 0.06f);
  vec3 tooth(0.90f, 0.87f, 0.76f), claw(0.22f, 0.20f, 0.17f);
  vec3 O(0);
  const vec3 bc(0, 0.5f, -0.05f), br(0.3f, 0.26f, 0.8f);
  EllOpts ob; ob.sub = 2; ob.jitter = 0.03f; ob.spots = 0.14f; ob.spotCol = spot;
  b.ellipsoid(bc, br, skin, belly, 0, O, ob);
  // sail: spines rising from the back, membrane with dark vertical stripes
  const int N = 11;
  const float z0 = 0.58f, z1 = -0.66f;
  vec3 base[N], top[N];
  float sailH = b.r.range(0.78f, 0.95f);
  for (int i = 0; i < N; i++) {
    float t = (float)i / (N - 1);
    float z = lerpf(z0, z1, t);
    float y = ellTop(bc, br, z) - 0.035f;
    float h = sailH * std::pow(std::sin(PI * (0.06f + 0.88f * t)), 0.7f) + 0.06f;
    base[i] = vec3(0, y, z);
    top[i] = base[i] + vec3(0, h, -0.12f * h);
  }
  for (int i = 0; i < N; i++)
    b.limb({base[i] - vec3(0, 0.03f, 0), top[i] + vec3(0, 0.04f, 0)}, {0.02f, 0.007f}, sailDark * 0.8f, 0, O, 3);
  for (int i = 0; i + 1 < N; i++) {
    // membrane edge sags slightly between spine tips
    vec3 t0 = top[i] - vec3(0, 0.02f, 0), t1 = top[i + 1] - vec3(0, 0.02f, 0);
    vec3 tm = (t0 + t1) * 0.5f - vec3(0, 0.05f, 0);
    vec3 bm = (base[i] + base[i + 1]) * 0.5f;
    vec3 m0 = lerp(base[i], t0, 0.45f), m1 = lerp(base[i + 1], t1, 0.45f), mm = lerp(bm, tm, 0.45f);
    vec3 lowA = lerp(skin, sail, 0.55f), lowB = lerp(skin, sailDark, 0.6f);
    bool darkFirst = (i & 1) != 0;
    vec3 cA = darkFirst ? sailDark : sail, cB = darkFirst ? sail : sailDark;
    vec3 lA = darkFirst ? lowB : lowA, lB = darkFirst ? lowA : lowB;
    float k = 1.0f + b.r.range(-0.05f, 0.05f);
    b.quad2(base[i], bm, mm, m0, lA * k, O, 0);
    b.quad2(bm, base[i + 1], m1, mm, lB * k, O, 0);
    b.quad2(m0, mm, tm, t0, cA * k, O, 0);
    b.quad2(mm, m1, t1, tm, cB * k, O, 0);
  }
  // short neck + big deep skull with a visible tooth row
  vec3 np(0, 0.53f, 0.68f);
  b.limb({vec3(0, 0.5f, 0.5f), vec3(0, 0.55f, 0.86f)}, {0.19f, 0.16f}, skin, 6, np, 6);
  const vec3 sc(0, 0.6f, 1.02f), sr(0.14f, 0.18f, 0.32f);
  EllOpts oh; oh.sub = 1; oh.jitter = 0.03f;
  b.ellipsoid(sc, sr, skin, belly, 6, np, oh);
  EllOpts os; os.sub = 1;
  b.ellipsoid(vec3(0, 0.58f, 1.24f), vec3(0.09f, 0.12f, 0.16f), skin, belly, 6, np, os);  // snout
  const vec3 jc(0, 0.46f, 1.06f), jr(0.11f, 0.06f, 0.28f);
  b.ellipsoid(jc, jr, skin * 0.95f, belly, 6, np, os);  // lower jaw
  for (int s = -1; s <= 1; s += 2) {
    // dark lip line + downward pointing teeth along the upper jaw
    float yl = 0.5f;
    for (int k = 0; k < 7; k++) {
      float z = 0.86f + 0.07f * k;
      float hw = std::fmax(ellHalfWidth(sr, yl - sc.y, z - sc.z), ellHalfWidth(jr, yl - jc.y, z - jc.z));
      if (z > 1.12f) hw = std::fmax(hw, ellHalfWidth(vec3(0.09f, 0.12f, 0.16f), yl - 0.58f, z - 1.24f));
      hw = std::fmax(hw, 0.04f) + 0.006f;
      float len = (k == 4) ? 0.055f : 0.03f;  // one bigger canine-like tooth
      vec3 a(hw * s, yl + 0.01f, z - 0.018f), c(hw * s, yl + 0.01f, z + 0.018f), t(hw * s, yl - len, z);
      b.flat2(a, c, t, tooth, np, 6);
      float z2 = z + 0.07f;
      float hw2 = std::fmax(ellHalfWidth(sr, yl - sc.y, z2 - sc.z), ellHalfWidth(jr, yl - jc.y, z2 - jc.z));
      if (z2 > 1.12f) hw2 = std::fmax(hw2, ellHalfWidth(vec3(0.09f, 0.12f, 0.16f), yl - 0.58f, z2 - 1.24f));
      hw2 = std::fmax(hw2, 0.04f) + 0.004f;
      if (k < 6) b.quad2(vec3(hw * s, yl + 0.012f, z), vec3(hw2 * s, yl + 0.012f, z2), vec3(hw2 * s, yl - 0.002f, z2),
                         vec3(hw * s, yl - 0.002f, z), vec3(0.14f, 0.09f, 0.08f), np, 6);
    }
    b.eye(vec3(0.115f * s, 0.69f, 1.0f), 0.026f, np, 6, vec3(0.12f, 0.09f, 0.04f));
  }
  // long tail
  vec3 tp(0, 0.48f, -0.65f);
  b.limb({tp, vec3(0, 0.42f, -1.1f), vec3(0, 0.3f, -1.45f), vec3(0, 0.17f, -1.78f)}, {0.17f, 0.12f, 0.06f, 0.015f}, skin,
         skin * 0.85f, 5, tp, 6);
  // sprawling legs: upper limb goes out sideways, lower limb down to a splayed foot
  vec3 legCol = skin * 0.9f;
  for (int s = -1; s <= 1; s += 2) {
    for (int fb = 0; fb < 2; fb++) {
      bool front = fb == 0;
      float zb = front ? 0.46f : -0.48f;
      vec3 sh(0.19f * s, 0.43f, zb);
      vec3 el(0.39f * s, 0.4f, zb + (front ? 0.04f : 0.05f));
      vec3 ft(0.47f * s, 0.07f, zb + (front ? 0.1f : 0.0f));
      int part = front ? (s > 0 ? 1 : 2) : (s > 0 ? 3 : 4);
      float rr = front ? 0.09f : 0.11f;
      b.limb({sh, el, ft}, {rr, rr * 0.85f, rr * 0.6f}, legCol, legCol * 0.85f, part, sh, 5);
      EllOpts of; of.sub = 0; of.shade = 0.03f;
      vec3 fc = ft + vec3(0.01f * s, -0.035f, 0.05f);
      b.ellipsoid(fc, vec3(0.06f, 0.03f, 0.08f), legCol * 0.85f, legCol * 0.7f, part, sh, of);
      for (int k = 0; k < 4; k++) {
        float a = (-0.5f + 0.33f * k) * s;
        vec3 d(std::sin(a) * 0.9f, 0, std::cos(a));
        b.cone(fc + d * 0.05f, fc + d * 0.13f + vec3(0, -0.02f, 0), 0.016f, claw, part, sh, 3);
      }
    }
  }
}

// ------------------------------------------------------------------ ibex (goat-antelope)
void buildIbexB(LBuilder& b) {
  vec3 coat(0.36f, 0.29f, 0.22f), belly(0.74f, 0.69f, 0.60f), dark(0.20f, 0.16f, 0.12f);
  if (b.r.uniform() < 0.4f) { coat = vec3(0.34f, 0.32f, 0.29f); dark = vec3(0.24f, 0.23f, 0.21f); }
  coat = b.vary(coat, 0.05f);
  vec3 horn(0.34f, 0.30f, 0.25f), hoof(0.14f, 0.12f, 0.10f);
  bool male = b.r.uniform() < 0.6f;
  float hornK = male ? b.r.range(0.95f, 1.1f) : b.r.range(0.45f, 0.55f);
  vec3 O(0);
  EllOpts ob; ob.sub = 2; ob.pitch = -0.04f; ob.jitter = 0.015f; ob.blendLo = -0.8f; ob.blendHi = -0.25f;
  b.ellipsoid(vec3(0, 0.74f, 0), vec3(0.19f, 0.2f, 0.47f), coat, belly, 0, O, ob);
  EllOpts oc; oc.sub = 1; oc.jitter = 0.01f; oc.blendLo = -0.8f; oc.blendHi = -0.25f;
  b.ellipsoid(vec3(0, 0.77f, 0.25f), vec3(0.16f, 0.19f, 0.22f), coat, belly, 0, O, oc);   // chest / withers
  b.ellipsoid(vec3(0, 0.75f, -0.27f), vec3(0.165f, 0.175f, 0.2f), coat, belly, 0, O, oc);  // rump
  // neck + head (part 6)
  vec3 np(0, 0.86f, 0.36f);
  b.limb({np, vec3(0, 0.98f, 0.48f), vec3(0, 1.08f, 0.57f)}, {0.11f, 0.085f, 0.07f}, coat, coat, 6, np, 6);
  EllOpts oh; oh.sub = 1; oh.pitch = 0.55f;
  b.ellipsoid(vec3(0, 1.08f, 0.66f), vec3(0.065f, 0.075f, 0.15f), coat, belly, 6, np, oh);
  b.ellipsoid(vec3(0, 1.0f, 0.75f), vec3(0.045f, 0.05f, 0.06f), dark * 1.3f, dark, 6, np, oh);  // muzzle
  // beard
  b.flat2(vec3(0.025f, 0.98f, 0.66f), vec3(-0.025f, 0.98f, 0.66f), vec3(0, 0.86f, 0.62f), dark, np, 6);
  b.flat2(vec3(0.02f, 0.96f, 0.7f), vec3(-0.02f, 0.96f, 0.7f), vec3(0, 0.88f, 0.66f), dark * 1.1f, np, 6);
  for (int s = -1; s <= 1; s += 2) {
    b.eye(vec3(0.058f * s, 1.12f, 0.64f), 0.013f, np, 6);
    // ears
    vec3 e0(0.05f * s, 1.15f, 0.56f);
    b.flat2(e0, e0 + vec3(0.1f * s, 0.03f, -0.02f), e0 + vec3(0.03f * s, 0.0f, -0.04f), coat * 0.9f, np, 6);
    // big ridged horns sweeping back in an arc
    vec3 hb(0.03f * s, 1.15f, 0.6f);
    const int K = 11;
    std::vector<vec3> path;
    std::vector<float> rad;
    float arc = 3.0f * hornK, R = 0.26f * hornK;
    for (int k = 0; k < K; k++) {
      float t = (float)k / (K - 1);
      float a = t * arc * 0.75f;  // angle along the arc (0 = pointing up)
      vec3 p = hb + vec3((0.02f + 0.1f * t * t) * s * hornK, R * std::sin(a + 0.25f) - R * std::sin(0.25f),
                         R * std::cos(a + 0.25f) - R * std::cos(0.25f));
      path.push_back(p);
      float rr = 0.04f * (1.0f - 0.82f * t) * (male ? 1.0f : 0.8f);
      if (k % 2 == 1 && k < K - 2) rr *= 1.22f;  // knobbed ridges
      rad.push_back(rr);
    }
    b.limb(path, rad, horn, horn * 0.75f, 6, np, 5);
  }
  // short dark tail
  vec3 tp(0, 0.86f, -0.45f);
  b.limb({tp, vec3(0, 0.9f, -0.52f), vec3(0, 0.86f, -0.58f)}, {0.03f, 0.03f, 0.01f}, dark, 5, tp, 4);
  // slender legs with hooves; hind legs with a backward hock
  for (int s = -1; s <= 1; s += 2) {
    int pf = s > 0 ? 1 : 2, pb = s > 0 ? 3 : 4;
    vec3 fh(0.1f * s, 0.72f, 0.3f);
    b.limb({fh, vec3(0.11f * s, 0.46f, 0.33f), vec3(0.11f * s, 0.24f, 0.31f), vec3(0.11f * s, 0.05f, 0.32f)},
           {0.07f, 0.04f, 0.028f, 0.024f}, coat, dark, pf, fh, 5);
    b.cone(vec3(0.11f * s, 0.06f, 0.32f), vec3(0.11f * s, -0.005f, 0.35f), 0.03f, hoof, pf, fh, 4);
    vec3 bh(0.11f * s, 0.76f, -0.3f);
    EllOpts ot; ot.sub = 1; ot.pitch = -0.3f;
    b.ellipsoid(vec3(0.115f * s, 0.62f, -0.27f), vec3(0.075f, 0.16f, 0.1f), coat, coat * 0.9f, pb, bh, ot);
    b.limb({bh, vec3(0.12f * s, 0.48f, -0.2f), vec3(0.12f * s, 0.3f, -0.37f), vec3(0.12f * s, 0.05f, -0.33f)},
           {0.065f, 0.04f, 0.028f, 0.024f}, coat, dark, pb, bh, 5);
    b.cone(vec3(0.12f * s, 0.06f, -0.33f), vec3(0.12f * s, -0.005f, -0.3f), 0.03f, hoof, pb, bh, 4);
  }
}

// ------------------------------------------------------------------ duckbill (crested hadrosaur)
void buildDuckbillB(LBuilder& b) {
  vec3 skin(0.42f, 0.43f, 0.30f), belly(0.66f, 0.62f, 0.49f), stripe(0.28f, 0.29f, 0.20f);
  if (b.r.uniform() < 0.4f) { skin = vec3(0.47f, 0.42f, 0.31f); stripe = vec3(0.31f, 0.26f, 0.19f); }
  skin = b.vary(skin, 0.05f);
  vec3 crestCols[3] = {{0.62f, 0.32f, 0.20f}, {0.36f, 0.42f, 0.46f}, {0.56f, 0.46f, 0.26f}};
  vec3 crest = lerp(skin, crestCols[b.r.irange(0, 2)], 0.75f);
  vec3 bill(0.50f, 0.47f, 0.38f), foot(0.30f, 0.28f, 0.23f);
  vec3 O(0);
  EllOpts ob; ob.sub = 2; ob.pitch = 0.17f; ob.jitter = 0.03f; ob.stripes = 3.6f; ob.stripeCol = stripe; ob.blendLo = -0.7f; ob.blendHi = 0.1f;
  b.ellipsoid(vec3(0, 2.62f, -0.5f), vec3(0.95f, 0.95f, 2.3f), skin, belly, 0, O, ob);
  EllOpts om; om.sub = 1; om.jitter = 0.03f; om.stripes = 3.6f; om.stripeCol = stripe; om.blendLo = -0.7f; om.blendHi = 0.1f;
  b.ellipsoid(vec3(0, 2.78f, -1.35f), vec3(0.86f, 0.82f, 1.25f), skin, belly, 0, O, om);
  b.ellipsoid(vec3(0, 2.05f, 0.95f), vec3(0.74f, 0.8f, 1.0f), skin, belly, 0, O, om);
  // neck + head (part 6)
  vec3 np(0, 2.3f, 1.25f);
  b.limb({np, vec3(0, 2.55f, 1.95f), vec3(0, 2.92f, 2.55f)}, {0.6f, 0.46f, 0.34f}, skin, skin, 6, np, 7, 1.1f);
  EllOpts oh; oh.sub = 1; oh.pitch = 0.25f;
  b.ellipsoid(vec3(0, 3.1f, 3.0f), vec3(0.25f, 0.3f, 0.48f), skin, belly, 6, np, oh);
  EllOpts obl; obl.sub = 1; obl.pitch = 0.38f; obl.shade = 0.03f;
  b.ellipsoid(vec3(0, 2.86f, 3.5f), vec3(0.23f, 0.12f, 0.36f), bill, bill * 0.8f, 6, np, obl);  // flat duck bill
  b.ellipsoid(vec3(0, 2.8f, 3.2f), vec3(0.19f, 0.13f, 0.34f), skin * 0.95f, belly, 6, np, oh);  // lower jaw
  for (int s = -1; s <= 1; s += 2) b.eye(vec3(0.21f * s, 3.2f, 2.98f), 0.055f, np, 6);
  // long backward tubular crest
  float cl = b.r.range(0.9f, 1.1f);
  vec3 c0(0, 3.3f, 3.15f);
  b.limb({c0, c0 + vec3(0, 0.3f, -0.45f) * cl, c0 + vec3(0, 0.55f, -0.98f) * cl, c0 + vec3(0, 0.64f, -1.38f) * cl},
         {0.09f, 0.11f, 0.1f, 0.06f}, lerp(skin, crest, 0.5f), crest, 6, np, 6, 1.2f);
  // tail held horizontally, laterally compressed
  vec3 tp(0, 2.85f, -2.0f);
  b.limb({tp, vec3(0, 2.86f, -3.3f), vec3(0, 2.68f, -4.5f), vec3(0, 2.38f, -5.5f)}, {0.6f, 0.42f, 0.22f, 0.05f}, skin,
         skin * 0.9f, 5, tp, 7, 1.2f);
  // hind legs: big thigh, backward ankle, three-toed foot
  for (int s = -1; s <= 1; s += 2) {
    int pf = s > 0 ? 1 : 2, pb = s > 0 ? 3 : 4;
    vec3 bh(0.66f * s, 2.62f, -1.1f);
    EllOpts ot; ot.sub = 1; ot.pitch = -0.25f;
    b.ellipsoid(vec3(0.7f * s, 2.12f, -0.98f), vec3(0.3f, 0.8f, 0.64f), skin, skin * 0.92f, pb, bh, ot);
    b.limb({bh, vec3(0.72f * s, 1.5f, -0.55f), vec3(0.72f * s, 0.62f, -1.15f), vec3(0.72f * s, 0.16f, -0.92f)},
           {0.44f, 0.32f, 0.21f, 0.17f}, skin * 0.85f, foot, pb, bh, 7);
    vec3 f(0.72f * s, 0.11f, -0.86f);
    EllOpts of; of.sub = 1;
    b.ellipsoid(f, vec3(0.2f, 0.11f, 0.22f), foot, foot * 0.8f, pb, bh, of);
    for (int k = -1; k <= 1; k++)
      b.limb({f + vec3(0.1f * k, 0, 0.05f), f + vec3(0.16f * k, -0.06f, 0.38f - 0.05f * std::fabs((float)k))},
             {0.08f, 0.05f}, foot, foot * 0.75f, pb, bh, 4);
    // forelegs: shorter and thinner, hoof-like hands
    vec3 fh(0.5f * s, 1.92f, 1.15f);
    b.limb({fh, vec3(0.57f * s, 1.22f, 0.98f), vec3(0.57f * s, 0.42f, 1.2f), vec3(0.57f * s, 0.12f, 1.28f)},
           {0.24f, 0.16f, 0.11f, 0.12f}, skin * 0.88f, foot, pf, fh, 6);
    EllOpts oha; oha.sub = 1;
    b.ellipsoid(vec3(0.57f * s, 0.08f, 1.31f), vec3(0.13f, 0.08f, 0.15f), foot, foot * 0.8f, pf, fh, oha);
  }
}

// ------------------------------------------------------------------ v4: woolly rhinoceros (Coelodonta)
// ~1.7 m at the shoulder hump, ~3.6 m long, shaggy brown coat, two horns (the front one long and swept).
void buildRhinoB(LBuilder& b) {
  vec3 fur(0.40f, 0.29f, 0.19f), furDark(0.24f, 0.17f, 0.11f), belly(0.30f, 0.22f, 0.15f);
  if (b.r.uniform() < 0.4f) { fur = vec3(0.47f, 0.37f, 0.25f); furDark = vec3(0.30f, 0.22f, 0.14f); }
  fur = b.vary(fur, 0.05f);
  vec3 horn(0.32f, 0.28f, 0.22f), hoof(0.15f, 0.13f, 0.11f);
  vec3 O(0);
  EllOpts ob; ob.sub = 2; ob.jitter = 0.05f; ob.blendLo = -0.8f; ob.blendHi = 0.0f; ob.shade = 0.07f;
  b.ellipsoid(vec3(0, 1.15f, -0.1f), vec3(0.72f, 0.7f, 1.45f), fur, belly, 0, O, ob);
  EllOpts oh; oh.sub = 1; oh.jitter = 0.06f; oh.blendLo = -0.8f; oh.blendHi = 0.0f; oh.shade = 0.07f;
  b.ellipsoid(vec3(0, 1.45f, 0.55f), vec3(0.62f, 0.55f, 0.75f), fur, belly, 0, O, oh);   // shoulder hump
  // shaggy fringe under the belly: hanging flaps
  for (int i = 0; i < 9; i++) {
    float z = -1.1f + 2.1f * i / 8.0f;
    for (int s = -1; s <= 1; s += 2) {
      vec3 a(0.5f * s, 0.75f, z - 0.12f), c(0.5f * s, 0.75f, z + 0.12f), d(0.46f * s, 0.42f + b.r.range(0.0f, 0.08f), z);
      b.flat2(a, c, d, furDark * b.r.range(0.9f, 1.1f), O, 0);
    }
  }
  // head (part 6), carried low
  vec3 np(0, 1.2f, 1.05f);
  b.limb({np, vec3(0, 1.0f, 1.45f)}, {0.45f, 0.36f}, fur, fur, 6, np, 7);
  EllOpts ohd; ohd.sub = 1; ohd.pitch = 0.45f; ohd.jitter = 0.03f;
  b.ellipsoid(vec3(0, 0.85f, 1.75f), vec3(0.3f, 0.32f, 0.55f), fur * 0.95f, furDark, 6, np, ohd);
  b.limb({vec3(0, 0.82f, 2.2f), vec3(0, 1.3f, 2.55f), vec3(0, 1.75f, 2.5f)}, {0.13f, 0.08f, 0.02f}, horn, horn * 0.8f, 6, np, 5);
  b.limb({vec3(0, 1.05f, 1.95f), vec3(0, 1.35f, 2.0f)}, {0.09f, 0.02f}, horn, horn * 0.8f, 6, np, 4);
  for (int s = -1; s <= 1; s += 2) {
    b.eye(vec3(0.24f * s, 1.0f, 1.75f), 0.035f, np, 6);
    vec3 e0(0.17f * s, 1.23f, 1.45f);
    b.flat2(e0, e0 + vec3(0.1f * s, 0.18f, -0.06f), e0 + vec3(0.02f * s, 0.05f, -0.12f), furDark, np, 6);
  }
  // short tail
  vec3 tp(0, 1.25f, -1.5f);
  b.limb({tp, vec3(0, 1.05f, -1.62f), vec3(0, 0.85f, -1.65f)}, {0.07f, 0.05f, 0.03f}, furDark, 5, tp, 4);
  // short thick legs
  for (int s = -1; s <= 1; s += 2) {
    int pf = s > 0 ? 1 : 2, pb = s > 0 ? 3 : 4;
    vec3 fh(0.42f * s, 1.0f, 0.8f), bh(0.42f * s, 1.0f, -0.95f);
    b.limb({fh, vec3(0.44f * s, 0.55f, 0.85f), vec3(0.44f * s, 0.08f, 0.85f)}, {0.24f, 0.17f, 0.15f}, fur, furDark, pf, fh, 6);
    b.limb({bh, vec3(0.44f * s, 0.55f, -0.85f), vec3(0.44f * s, 0.08f, -0.92f)}, {0.26f, 0.17f, 0.15f}, fur, furDark, pb, bh, 6);
    EllOpts of; of.sub = 0;
    b.ellipsoid(vec3(0.44f * s, 0.05f, 0.87f), vec3(0.15f, 0.07f, 0.17f), hoof, hoof, pf, fh, of);
    b.ellipsoid(vec3(0.44f * s, 0.05f, -0.9f), vec3(0.15f, 0.07f, 0.17f), hoof, hoof, pb, bh, of);
  }
}

// ------------------------------------------------------------------ v4: fox (arctic white or red)
// ~0.4 m at the shoulder, ~1 m nose to tail tip.
void buildFoxB(LBuilder& b) {
  bool arctic = b.r.uniform() < 0.5f;
  vec3 coat = arctic ? vec3(0.86f, 0.86f, 0.84f) : vec3(0.70f, 0.38f, 0.16f);
  vec3 belly = arctic ? vec3(0.92f, 0.92f, 0.90f) : vec3(0.88f, 0.84f, 0.76f);
  vec3 dark = arctic ? vec3(0.55f, 0.55f, 0.55f) : vec3(0.16f, 0.12f, 0.10f);
  coat = b.vary(coat, 0.04f);
  vec3 O(0);
  EllOpts ob; ob.sub = 1; ob.blendLo = -0.7f; ob.blendHi = -0.1f;
  b.ellipsoid(vec3(0, 0.36f, 0), vec3(0.11f, 0.12f, 0.27f), coat, belly, 0, O, ob);
  b.ellipsoid(vec3(0, 0.38f, 0.17f), vec3(0.1f, 0.12f, 0.13f), coat, belly, 0, O, ob);  // chest
  // head (part 6): wedge with a pointed snout and big ears
  vec3 np(0, 0.42f, 0.24f);
  b.limb({np, vec3(0, 0.48f, 0.33f)}, {0.075f, 0.065f}, coat, coat, 6, np, 5);
  EllOpts oh; oh.sub = 1;
  b.ellipsoid(vec3(0, 0.5f, 0.38f), vec3(0.075f, 0.065f, 0.08f), coat, belly, 6, np, oh);
  b.limb({vec3(0, 0.49f, 0.42f), vec3(0, 0.465f, 0.53f)}, {0.04f, 0.014f}, coat, dark, 6, np, 5);
  for (int s = -1; s <= 1; s += 2) {
    b.eye(vec3(0.04f * s, 0.53f, 0.43f), 0.011f, np, 6);
    vec3 e0(0.04f * s, 0.55f, 0.36f);
    b.flat2(e0, e0 + vec3(0.035f * s, 0.09f, -0.01f), e0 + vec3(0.0f, 0.02f, -0.05f), dark * 0.9f + coat * 0.1f, np, 6);
  }
  // big bushy tail (part 5), white tip
  vec3 tp(0, 0.38f, -0.25f);
  b.limb({tp, vec3(0, 0.33f, -0.4f), vec3(0, 0.27f, -0.55f), vec3(0, 0.25f, -0.66f)}, {0.05f, 0.08f, 0.075f, 0.035f}, coat,
         arctic ? coat : vec3(0.92f, 0.90f, 0.86f), 5, tp, 6);
  for (int s = -1; s <= 1; s += 2) {
    int pf = s > 0 ? 1 : 2, pb = s > 0 ? 3 : 4;
    vec3 fh(0.06f * s, 0.32f, 0.17f), bh(0.06f * s, 0.34f, -0.17f);
    b.limb({fh, vec3(0.06f * s, 0.16f, 0.18f), vec3(0.06f * s, 0.01f, 0.19f)}, {0.03f, 0.018f, 0.016f}, coat, dark, pf, fh, 4);
    b.limb({bh, vec3(0.065f * s, 0.2f, -0.13f), vec3(0.065f * s, 0.09f, -0.2f), vec3(0.065f * s, 0.01f, -0.18f)},
           {0.04f, 0.022f, 0.017f, 0.016f}, coat, dark, pb, bh, 4);
  }
}

// ------------------------------------------------------------------ v4: giant deer (Megaloceros)
// ~2 m at the shoulder; males carry huge palmate antlers (~3 m span).
void buildDeerB(LBuilder& b) {
  vec3 coat(0.50f, 0.37f, 0.24f), belly(0.78f, 0.70f, 0.56f), dark(0.24f, 0.18f, 0.13f), mane(0.36f, 0.27f, 0.18f);
  if (b.r.uniform() < 0.4f) coat = vec3(0.45f, 0.38f, 0.30f);
  coat = b.vary(coat, 0.05f);
  vec3 antler(0.66f, 0.58f, 0.44f), hoof(0.14f, 0.12f, 0.10f);
  bool male = b.r.uniform() < 0.55f;
  vec3 O(0);
  EllOpts ob; ob.sub = 2; ob.pitch = -0.05f; ob.jitter = 0.015f; ob.blendLo = -0.8f; ob.blendHi = -0.25f;
  b.ellipsoid(vec3(0, 1.6f, 0), vec3(0.4f, 0.45f, 1.0f), coat, belly, 0, O, ob);
  EllOpts oc; oc.sub = 1; oc.blendLo = -0.8f; oc.blendHi = -0.25f;
  b.ellipsoid(vec3(0, 1.72f, 0.55f), vec3(0.37f, 0.45f, 0.45f), coat, belly, 0, O, oc);   // withers
  // neck with a dark mane, head (part 6)
  vec3 np(0, 1.85f, 0.8f);
  b.limb({np, vec3(0, 2.15f, 1.1f), vec3(0, 2.38f, 1.28f)}, {0.24f, 0.17f, 0.13f}, mane, coat, 6, np, 6);
  EllOpts oh; oh.sub = 1; oh.pitch = 0.6f;
  b.ellipsoid(vec3(0, 2.38f, 1.45f), vec3(0.12f, 0.14f, 0.3f), coat, belly, 6, np, oh);
  b.ellipsoid(vec3(0, 2.22f, 1.62f), vec3(0.08f, 0.08f, 0.1f), dark * 1.4f, dark, 6, np, oh);  // muzzle
  for (int s = -1; s <= 1; s += 2) {
    b.eye(vec3(0.1f * s, 2.47f, 1.42f), 0.022f, np, 6);
    vec3 e0(0.09f * s, 2.55f, 1.32f);
    b.flat2(e0, e0 + vec3(0.17f * s, 0.05f, -0.03f), e0 + vec3(0.05f * s, 0.0f, -0.08f), coat * 0.9f, np, 6);
    if (male) {
      // antler: beam out sideways and up, a broad palm with tines along its rim, a brow tine forward
      vec3 a0(0.07f * s, 2.62f, 1.3f);
      vec3 a1 = a0 + vec3(0.45f * s, 0.25f, 0.05f), a2 = a0 + vec3(0.9f * s, 0.45f, -0.05f);
      b.limb({a0, a1, a2}, {0.045f, 0.04f, 0.035f}, antler, antler, 6, np, 4);
      b.limb({a0 + vec3(0.05f * s, 0.05f, 0.02f), a0 + vec3(0.18f * s, 0.12f, 0.35f)}, {0.03f, 0.008f}, antler, antler, 6, np, 4);
      vec3 p0 = a2, p1 = a2 + vec3(0.65f * s, 0.25f, 0.15f), p2 = a2 + vec3(0.55f * s, 0.55f, -0.45f), p3 = a2 + vec3(0.05f * s, 0.35f, -0.5f);
      b.quad2(p0, p1, p2, p3, antler * 0.95f, np, 6);
      vec3 rim[4] = {p1, lerp(p1, p2, 0.5f), p2, lerp(p2, p3, 0.5f)};
      for (int k = 0; k < 4; k++) {
        vec3 dir = normalize(rim[k] - (p0 + p2) * 0.5f) + vec3(0, 0.4f, 0);
        b.cone(rim[k], rim[k] + normalize(dir) * 0.28f, 0.035f, antler, 6, np, 3);
      }
    }
  }
  // short tail
  vec3 tp(0, 1.82f, -0.98f);
  b.limb({tp, vec3(0, 1.7f, -1.06f)}, {0.05f, 0.03f}, dark, 5, tp, 4);
  // long slender legs
  for (int s = -1; s <= 1; s += 2) {
    int pf = s > 0 ? 1 : 2, pb = s > 0 ? 3 : 4;
    vec3 fh(0.22f * s, 1.55f, 0.62f);
    b.limb({fh, vec3(0.23f * s, 1.0f, 0.66f), vec3(0.23f * s, 0.5f, 0.62f), vec3(0.23f * s, 0.06f, 0.64f)},
           {0.13f, 0.07f, 0.05f, 0.045f}, coat, dark, pf, fh, 5);
    b.cone(vec3(0.23f * s, 0.07f, 0.64f), vec3(0.23f * s, -0.005f, 0.69f), 0.05f, hoof, pf, fh, 4);
    vec3 bh(0.24f * s, 1.6f, -0.6f);
    EllOpts ot; ot.sub = 1; ot.pitch = -0.3f;
    b.ellipsoid(vec3(0.24f * s, 1.3f, -0.55f), vec3(0.14f, 0.32f, 0.2f), coat, coat * 0.9f, pb, bh, ot);
    b.limb({bh, vec3(0.25f * s, 1.0f, -0.42f), vec3(0.25f * s, 0.6f, -0.75f), vec3(0.25f * s, 0.06f, -0.68f)},
           {0.12f, 0.07f, 0.05f, 0.045f}, coat, dark, pb, bh, 5);
    b.cone(vec3(0.25f * s, 0.07f, -0.68f), vec3(0.25f * s, -0.005f, -0.63f), 0.05f, hoof, pb, bh, 4);
  }
}

// ------------------------------------------------------------------ v4: butterfly (x10 mesh)
// ~7 cm wingspan... at mesh unit 0.1: built ~0.8 units wide, drawn at scale ~0.09-0.12.
void buildButterflyB(LBuilder& b) {
  static const vec3 PAL[5][2] = {{{0.95f, 0.62f, 0.12f}, {0.20f, 0.12f, 0.06f}},   // orange / brown
                                 {{0.95f, 0.92f, 0.70f}, {0.30f, 0.30f, 0.26f}},   // cream / grey
                                 {{0.30f, 0.55f, 0.95f}, {0.08f, 0.10f, 0.20f}},   // blue / black
                                 {{0.95f, 0.85f, 0.20f}, {0.15f, 0.12f, 0.06f}},   // yellow / black
                                 {{0.80f, 0.25f, 0.20f}, {0.12f, 0.08f, 0.08f}}};  // red / black
  int k = b.r.irange(0, 4);
  vec3 c0 = b.vary(PAL[k][0], 0.06f), c1 = PAL[k][1];
  vec3 O(0), body(0.12f, 0.10f, 0.08f);
  b.limb({vec3(0, 0, -0.18f), vec3(0, 0.01f, 0.0f), vec3(0, 0.02f, 0.14f)}, {0.025f, 0.035f, 0.028f}, body, 0, O, 4);
  b.eye(vec3(0, 0.025f, 0.17f), 0.03f, O, 0, body);
  for (int s = -1; s <= 1; s += 2) {
    int part = s > 0 ? 7 : 8;
    vec3 piv(0.02f * s, 0.03f, 0.0f);
    // forewing: big rounded triangle; hindwing: smaller lobe behind
    vec3 f0 = piv + vec3(0, 0, 0.08f), f1 = piv + vec3(0.42f * s, 0.02f, 0.2f), f2 = piv + vec3(0.48f * s, 0.01f, -0.02f),
         f3 = piv + vec3(0.12f * s, 0.0f, -0.05f);
    b.quad2(f0, f1, f2, f3, c0, piv, part);
    vec3 m0 = lerp(f1, f2, 0.5f);
    b.flat2(f1, m0, lerp(f0, f1, 0.6f), c1, piv, part);  // dark wing tip
    vec3 h0 = piv + vec3(0, 0, -0.03f), h1 = piv + vec3(0.32f * s, 0.0f, -0.08f), h2 = piv + vec3(0.22f * s, -0.01f, -0.3f),
         h3 = piv + vec3(0.05f * s, 0.0f, -0.22f);
    b.quad2(h0, h1, h2, h3, c0 * 0.9f, piv, part);
    b.flat2(h1, h2, lerp(h0, h2, 0.5f), lerp(c0, c1, 0.5f), piv, part);
  }
  // antennae
  for (int s = -1; s <= 1; s += 2)
    b.limb({vec3(0.01f * s, 0.04f, 0.18f), vec3(0.06f * s, 0.12f, 0.3f)}, {0.006f, 0.008f}, body, 0, O, 3);
}

CMesh buildWith(int type, uint32_t seed, void (*fn)(LBuilder&)) {
  CMesh m;
  Rng r(seed * 31u + (uint32_t)type * 1009u + 5u);
  LBuilder b{m, r};
  fn(b);
  return m;
}

}  // namespace

CMesh buildCeratops(uint32_t seed) { return buildWith(CR_CERATOPS, seed, buildCeratopsB); }
CMesh buildSailback(uint32_t seed) { return buildWith(CR_SAILBACK, seed, buildSailbackB); }
CMesh buildIbex(uint32_t seed) { return buildWith(CR_IBEX, seed, buildIbexB); }
CMesh buildDuckbill(uint32_t seed) { return buildWith(CR_DUCKBILL, seed, buildDuckbillB); }
CMesh buildRhino(uint32_t seed) { return buildWith(CR_RHINO, seed, buildRhinoB); }
CMesh buildFox(uint32_t seed) { return buildWith(CR_FOX, seed, buildFoxB); }
CMesh buildDeer(uint32_t seed) { return buildWith(CR_DEER, seed, buildDeerB); }
CMesh buildButterfly(uint32_t seed) { return buildWith(CR_BUTTERFLY, seed, buildButterflyB); }


CMesh buildCreatureNew(int type, uint32_t seed) {
  switch (type) {
    case CR_FISH: return buildFish(seed);
    case CR_FISH2: return buildFish2(seed);
    case CR_BIGFISH: return buildBigFish(seed);
    case CR_PLESIO: return buildPlesio(seed);
    case CR_TURTLE: return buildTurtle(seed);
    case CR_CRAB: return buildCrab(seed);
    case CR_CERATOPS: return buildCeratops(seed);
    case CR_SAILBACK: return buildSailback(seed);
    case CR_IBEX: return buildIbex(seed);
    case CR_DUCKBILL: return buildDuckbill(seed);
    case CR_RHINO: return buildRhino(seed);
    case CR_FOX: return buildFox(seed);
    case CR_DEER: return buildDeer(seed);
    case CR_BUTTERFLY: return buildButterfly(seed);
    case CR_ICHTHYO: return buildIchthyo(seed);
    case CR_JELLY: return buildJelly(seed);
    case CR_AMMONITE: return buildAmmonite(seed);
    default: return CMesh();
  }
}
