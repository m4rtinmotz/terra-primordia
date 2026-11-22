// Extra biome creatures (runner, stego, dragonfly, croc, lizard, mammoth, frog).
// Low-poly, flat-shaded, slightly desaturated colors; same vertex layout and part
// conventions as fauna.cpp (see creatures_extra.h).
#include "creatures_extra.h"
#include "fauna.h"
#include "meshes.h"
#include <cmath>
#include <vector>

namespace {

struct EllOpts {
  int sub = 1;
  float pitch = 0;       // rotation about local X (positive lowers the +Z end)
  float jitter = 0;      // radial per-vertex noise (fraction of radius) for shaggy/lumpy shapes
  float spots = 0;       // probability that an upper face gets spotCol
  vec3 spotCol = vec3(0);
  float shade = 0.05f;   // random per-face brightness variation
};

struct EBuilder {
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
  // Two-sided triangle (for thin plates, wings, fins, fur strands)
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

  // Flat-shaded ellipsoid; color blends bottom->top by face normal.
  void ellipsoid(vec3 c, vec3 rad, vec3 top, vec3 bottom, int part, vec3 pivot, const EllOpts& o = EllOpts()) {
    IcoSphere ico(o.sub);
    uint32_t salt = r.next();
    std::vector<vec3> pv(ico.verts.size());
    for (size_t i = 0; i < ico.verts.size(); i++) {
      vec3 d = ico.verts[i];
      float k = 1.0f;
      if (o.jitter > 0) k += o.jitter * ((hash3u((int32_t)i, 7, salt) & 1023) / 1023.0f - 0.5f) * 2.0f;
      vec3 e(d.x * rad.x * k, d.y * rad.y * k, d.z * rad.z * k);
      pv[i] = c + rotPitch(e, o.pitch);
    }
    for (size_t i = 0; i < ico.faces.size(); i += 3) {
      vec3 p0 = pv[ico.faces[i]], p1 = pv[ico.faces[i + 1]], p2 = pv[ico.faces[i + 2]];
      vec3 n = normalize(cross(p1 - p0, p2 - p0));
      vec3 col = lerp(bottom, top, smoothstepf(-0.4f, 0.4f, n.y));
      if (o.spots > 0 && n.y > -0.1f && r.uniform() < o.spots) col = o.spotCol;
      col = col * (1.0f + r.range(-o.shade, o.shade));
      flat(p0, p1, p2, col, pivot, part);
    }
  }

  // Tapered tube along a polyline (smooth normals), color lerps from c0 to c1 along the path.
  void limb(const std::vector<vec3>& path, const std::vector<float>& rad, vec3 c0, vec3 c1, int part, vec3 pivot,
            int segs = 5) {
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
        vec3 nn = s * std::cos(a) + t * std::sin(a);
        vert(path[k] + nn * rad[k], nn, col, pivot, part);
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
  // Slight per-individual color variation.
  vec3 vary(vec3 c, float amt) {
    float k = 1.0f + r.range(-amt, amt);
    return vec3(c.x * (k + r.range(-amt, amt) * 0.4f), c.y * k, c.z * (k + r.range(-amt, amt) * 0.4f));
  }
};

// Point on the surface of an axis-aligned ellipsoid, given yaw around Y (0 = +X) and latitude.
vec3 ellPoint(vec3 c, vec3 rad, float yaw, float lat) {
  float cl = std::cos(lat);
  return c + vec3(std::cos(yaw) * cl * rad.x, std::sin(lat) * rad.y, std::sin(yaw) * cl * rad.z);
}

// ------------------------------------------------------------------ runner (ornithomimid)
void buildRunnerB(EBuilder& b) {
  vec3 top(0.58f, 0.50f, 0.38f), belly(0.80f, 0.75f, 0.64f), dark(0.36f, 0.31f, 0.25f);
  if (b.r.uniform() < 0.45f) { top = vec3(0.50f, 0.49f, 0.46f); dark = vec3(0.30f, 0.29f, 0.28f); }
  top = b.vary(top, 0.05f);
  vec3 legCol(0.56f, 0.50f, 0.40f), beak(0.34f, 0.31f, 0.27f);
  vec3 O(0);
  EllOpts ob; ob.sub = 2; ob.pitch = -0.08f; ob.jitter = 0.04f;
  b.ellipsoid(vec3(0, 1.22f, 0), vec3(0.25f, 0.30f, 0.56f), top, belly, 0, O, ob);
  // folded wing feathers on the flanks
  for (int s = -1; s <= 1; s += 2) {
    vec3 a(0.22f * s, 1.36f, 0.30f), c(0.27f * s, 1.12f, -0.38f), d(0.24f * s, 1.32f, -0.30f), e(0.25f * s, 1.05f, 0.05f);
    b.flat2(a, e, c, dark, O, 0);
    b.flat2(a, c, d, dark * 1.15f, O, 0);
    // small arms
    b.limb({vec3(0.18f * s, 1.22f, 0.40f), vec3(0.22f * s, 1.05f, 0.52f), vec3(0.20f * s, 0.98f, 0.64f)},
           {0.035f, 0.022f, 0.01f}, top, 0, O, 4);
  }
  // neck + head
  vec3 np(0, 1.34f, 0.42f);
  b.limb({np, vec3(0, 1.58f, 0.56f), vec3(0, 1.86f, 0.66f), vec3(0, 2.02f, 0.72f)}, {0.12f, 0.075f, 0.058f, 0.05f},
         top, belly * 0.95f, 6, np, 6);
  EllOpts oh; oh.sub = 1;
  b.ellipsoid(vec3(0, 2.05f, 0.80f), vec3(0.062f, 0.066f, 0.105f), top, belly, 6, np, oh);
  b.limb({vec3(0, 2.03f, 0.87f), vec3(0, 2.01f, 0.94f), vec3(0, 1.985f, 1.0f)}, {0.036f, 0.022f, 0.006f}, beak, 6, np, 5);
  b.eye(vec3(0.047f, 2.08f, 0.83f), 0.016f, np, 6);
  b.eye(vec3(-0.047f, 2.08f, 0.83f), 0.016f, np, 6);
  // tail with a feather fan
  vec3 tp(0, 1.26f, -0.42f);
  b.limb({tp, vec3(0, 1.25f, -0.9f), vec3(0, 1.19f, -1.4f), vec3(0, 1.12f, -1.82f)}, {0.14f, 0.09f, 0.045f, 0.012f},
         top, dark, 5, tp, 6);
  b.flat2(vec3(0, 1.20f, -1.2f), vec3(0.17f, 1.14f, -1.75f), vec3(0, 1.13f, -1.95f), dark, tp, 5);
  b.flat2(vec3(0, 1.20f, -1.2f), vec3(0, 1.13f, -1.95f), vec3(-0.17f, 1.14f, -1.75f), dark, tp, 5);
  // legs: feathered thigh, long scaly shin, three-toed foot
  for (int s = -1; s <= 1; s += 2) {
    int part = s > 0 ? 1 : 2;
    vec3 hip(0.15f * s, 1.12f, 0.06f);
    EllOpts ot; ot.sub = 1; ot.pitch = 0.35f;
    b.ellipsoid(vec3(0.15f * s, 1.04f, 0.09f), vec3(0.07f, 0.15f, 0.09f), top, top * 0.9f, part, hip, ot);
    b.limb({hip, vec3(0.17f * s, 0.74f, 0.20f), vec3(0.16f * s, 0.30f, -0.04f), vec3(0.16f * s, 0.04f, 0.06f)},
           {0.06f, 0.04f, 0.026f, 0.022f}, legCol, part, hip, 5);
    vec3 f(0.16f * s, 0.03f, 0.06f);
    b.cone(f, f + vec3(0.05f * s, -0.02f, 0.16f), 0.018f, legCol * 0.85f, part, hip, 3);
    b.cone(f, f + vec3(0, -0.02f, 0.19f), 0.02f, legCol * 0.85f, part, hip, 3);
    b.cone(f, f + vec3(-0.05f * s, -0.02f, 0.15f), 0.018f, legCol * 0.85f, part, hip, 3);
  }
}

// ------------------------------------------------------------------ stego (plated quadruped)
void buildStegoB(EBuilder& b) {
  vec3 skin(0.42f, 0.44f, 0.30f), belly(0.66f, 0.62f, 0.48f), plate(0.68f, 0.44f, 0.26f), plateTip(0.62f, 0.30f, 0.20f);
  if (b.r.uniform() < 0.5f) { skin = vec3(0.47f, 0.41f, 0.29f); plate = vec3(0.66f, 0.50f, 0.28f); }
  skin = b.vary(skin, 0.05f);
  vec3 O(0);
  const vec3 bc(0, 1.78f, -0.2f), br(0.8f, 0.74f, 1.85f);
  const float pitch = 0.13f;  // back rises toward the hips (front at +Z is lower)
  EllOpts ob; ob.sub = 2; ob.pitch = pitch; ob.jitter = 0.03f;
  b.ellipsoid(bc, br, skin, belly, 0, O, ob);
  // neck + small low head
  vec3 np(0, 1.5f, 1.45f);
  b.limb({np, vec3(0, 1.26f, 1.95f), vec3(0, 1.02f, 2.3f)}, {0.44f, 0.28f, 0.19f}, skin, 6, np, 7);
  EllOpts oh; oh.sub = 1;
  b.ellipsoid(vec3(0, 0.96f, 2.5f), vec3(0.17f, 0.17f, 0.3f), skin, belly, 6, np, oh);
  b.limb({vec3(0, 0.9f, 2.72f), vec3(0, 0.84f, 2.84f)}, {0.09f, 0.03f}, vec3(0.30f, 0.27f, 0.22f), 6, np, 4);
  b.eye(vec3(0.13f, 1.03f, 2.56f), 0.03f, np, 6);
  b.eye(vec3(-0.13f, 1.03f, 2.56f), 0.03f, np, 6);
  // tail
  vec3 tp(0, 1.82f, -1.62f);
  std::vector<vec3> tail = {tp, vec3(0, 1.66f, -2.5f), vec3(0, 1.36f, -3.4f), vec3(0, 1.08f, -4.25f)};
  std::vector<float> trad = {0.48f, 0.31f, 0.17f, 0.06f};
  b.limb(tail, trad, skin, skin * 0.9f, 5, tp, 7);
  // thagomizer: 2 pairs of spikes
  for (int k = 0; k < 2; k++) {
    float t = 0.72f + 0.16f * k;  // along the last tail segments
    vec3 p = lerp(tail[2], tail[3], (t - 0.6667f) * 3.0f);
    for (int s = -1; s <= 1; s += 2)
      b.cone(p + vec3(0.05f * s, 0.04f, 0), p + vec3(0.62f * s, 0.32f, -0.22f - 0.1f * k), 0.065f,
             vec3(0.74f, 0.68f, 0.55f), 5, tp, 4);
  }
  // dorsal plates: two alternating rows following the back and tail
  auto plateAt = [&](vec3 base, float h, int side, int part, vec3 piv) {
    float w = h * 0.9f;
    float lean = 0.12f * side;
    vec3 f = base + vec3(lean * h * 0.4f, h * 0.45f, w * 0.5f);
    vec3 t = base + vec3(lean * h, h, -w * 0.08f);
    vec3 k = base + vec3(lean * h * 0.4f, h * 0.42f, -w * 0.5f);
    vec3 col = b.vary(plate, 0.06f);
    b.flat2(base, f, t, lerp(col, plateTip, 0.3f), piv, part);
    b.flat2(base, t, k, col, piv, part);
  };
  int idx = 0;
  // back: sample the rotated ellipsoid top
  for (float z = 1.35f; z > -1.65f; z -= 0.33f, idx++) {
    float zz = z - bc.z;
    float u = zz / br.z;
    float yTop = br.y * std::sqrt(std::fmax(0.0f, 1.0f - u * u));
    // apply the body pitch to the local top point (0, yTop, zz)
    float yy = yTop * std::cos(pitch) - zz * std::sin(pitch);
    float zr = yTop * std::sin(pitch) + zz * std::cos(pitch);
    int side = (idx & 1) ? 1 : -1;
    float h = 0.3f + 0.6f * std::exp(-(z + 0.35f) * (z + 0.35f) * 0.9f);
    plateAt(vec3(0.07f * side, bc.y + yy - 0.06f, bc.z + zr), h, side, 0, O);
  }
  // tail plates
  for (int k = 0; k < 4; k++, idx++) {
    float t = 0.12f + 0.15f * k;
    float seg = t * 3.0f;
    int i0 = (int)seg;
    vec3 p = lerp(tail[i0], tail[i0 + 1], seg - (float)i0);
    float rr = trad[i0] + (trad[i0 + 1] - trad[i0]) * (seg - (float)i0);
    int side = (idx & 1) ? 1 : -1;
    plateAt(p + vec3(0.05f * side, rr * 0.85f, 0), 0.36f - 0.07f * k, side, 5, tp);
  }
  // neck plates (small)
  for (int k = 0; k < 2; k++, idx++) {
    int side = (idx & 1) ? 1 : -1;
    vec3 p = lerp(np, vec3(0, 1.26f, 1.95f), 0.25f + 0.45f * k);
    plateAt(p + vec3(0.05f * side, 0.3f - 0.06f * k, 0), 0.24f - 0.05f * k, side, 6, np);
  }
  // legs: front shorter than back
  vec3 legCol = skin * 0.85f, foot(0.36f, 0.33f, 0.27f);
  for (int s = -1; s <= 1; s += 2) {
    vec3 fh(0.48f * s, 1.38f, 0.95f);
    int pf = s > 0 ? 1 : 2;
    b.limb({fh, vec3(0.54f * s, 0.62f, 1.02f), vec3(0.54f * s, 0.2f, 1.0f)},
           {0.26f, 0.18f, 0.2f}, legCol, foot, pf, fh, 7);
    vec3 bh(0.56f * s, 1.8f, -0.9f);
    int pb = s > 0 ? 3 : 4;
    EllOpts ot; ot.sub = 1; ot.pitch = -0.2f;
    b.ellipsoid(vec3(0.6f * s, 1.42f, -0.85f), vec3(0.22f, 0.48f, 0.36f), skin, legCol, pb, bh, ot);
    b.limb({bh, vec3(0.6f * s, 0.88f, -0.68f), vec3(0.6f * s, 0.45f, -0.88f), vec3(0.6f * s, 0.21f, -0.84f)},
           {0.3f, 0.22f, 0.19f, 0.21f}, legCol, foot, pb, bh, 7);
  }
}

// ------------------------------------------------------------------ dragonfly (Meganeura)
void buildDragonflyB(EBuilder& b) {
  vec3 body(0.20f, 0.40f, 0.42f), body2(0.14f, 0.29f, 0.25f), dark(0.10f, 0.12f, 0.12f);
  if (b.r.uniform() < 0.4f) { body = vec3(0.22f, 0.36f, 0.50f); body2 = vec3(0.14f, 0.20f, 0.32f); }
  body = b.vary(body, 0.06f);
  vec3 wing(0.58f, 0.64f, 0.66f), vein(0.38f, 0.40f, 0.38f), stigma(0.18f, 0.16f, 0.14f);
  vec3 O(0);
  EllOpts o1; o1.sub = 1;
  b.ellipsoid(vec3(0, 0, 0.04f), vec3(0.034f, 0.04f, 0.065f), body, body2, 0, O, o1);  // thorax
  EllOpts o0; o0.sub = 0; o0.shade = 0.02f;
  b.ellipsoid(vec3(0, 0.004f, 0.118f), vec3(0.03f, 0.026f, 0.022f), body2, dark, 0, O, o0);  // head
  // big compound eyes (green-brown, glossy dark)
  for (int s = -1; s <= 1; s += 2) {
    EllOpts oe; oe.sub = 1; oe.shade = 0.08f;
    b.ellipsoid(vec3(0.022f * s, 0.012f, 0.128f), vec3(0.021f, 0.022f, 0.02f), vec3(0.30f, 0.36f, 0.22f),
                vec3(0.12f, 0.14f, 0.10f), 0, O, oe);
  }
  // segmented abdomen: alternating colored beads
  float z = -0.02f;
  for (int k = 0; k < 9; k++) {
    float len = 0.036f, rr = 0.016f - 0.0007f * k;
    vec3 c = (k & 1) ? body2 : body;
    if (k == 8) c = dark;
    b.ellipsoid(vec3(0, -0.004f - 0.0012f * k, z - len * 0.5f), vec3(rr, rr * 1.05f, len * 0.62f), c, c * 0.6f, 0, O, o0);
    z -= len;
  }
  // tail appendages
  b.cone(vec3(0, -0.014f, z + 0.01f), vec3(0.012f, -0.012f, z - 0.03f), 0.004f, dark, 0, O, 3);
  b.cone(vec3(0, -0.014f, z + 0.01f), vec3(-0.012f, -0.012f, z - 0.03f), 0.004f, dark, 0, O, 3);
  // six legs tucked under the thorax
  for (int s = -1; s <= 1; s += 2)
    for (int k = 0; k < 3; k++) {
      vec3 a(0.015f * s, -0.03f, 0.07f - 0.025f * k);
      b.limb({a, a + vec3(0.03f * s, -0.02f, 0.01f), a + vec3(0.035f * s, -0.045f, -0.01f)}, {0.003f, 0.0025f, 0.0015f},
             dark, 0, O, 3);
    }
  // four long narrow wings, two per side, all on the wing parts
  for (int s = -1; s <= 1; s += 2) {
    int part = s > 0 ? 7 : 8;
    for (int w = 0; w < 2; w++) {
      vec3 piv(0.02f * s, 0.032f, w == 0 ? 0.075f : 0.025f);
      float sweep = w == 0 ? 0.02f : -0.03f;
      float span = w == 0 ? 0.34f : 0.32f;
      float chord = w == 0 ? 0.05f : 0.065f;
      // leading edge points and trailing edge points
      vec3 le0 = piv + vec3(0.01f * s, 0, 0.012f);
      vec3 le1 = piv + vec3(span * 0.5f * s, 0.004f, 0.016f + sweep);
      vec3 le2 = piv + vec3(span * s, 0.0f, 0.0f + sweep * 1.4f);
      vec3 te0 = piv + vec3(0.01f * s, 0, -chord * 0.4f);
      vec3 te1 = piv + vec3(span * 0.5f * s, 0.002f, 0.016f + sweep - chord);
      vec3 te2 = piv + vec3(span * 0.9f * s, 0.0f, sweep * 1.4f - chord * 0.55f);
      vec3 wc = wing * (1.0f + b.r.range(-0.03f, 0.03f));
      b.quad2(le0, le1, te1, te0, wc, piv, part);
      b.quad2(le1, le2, te2, te1, wc * 0.97f, piv, part);
      // leading-edge vein and pterostigma (slightly above the membrane)
      vec3 up(0, 0.0015f, 0);
      b.quad2(le0 + up, le1 + up, le1 + up + vec3(0, 0, -0.006f), le0 + up + vec3(0, 0, -0.006f), vein, piv, part);
      b.quad2(le1 + up, le2 + up, le2 + up + vec3(0, 0, -0.005f), le1 + up + vec3(0, 0, -0.006f), vein, piv, part);
      vec3 sp = lerp(le1, le2, 0.78f) + up;
      b.quad2(sp, sp + vec3(0.025f * s, 0, -0.002f), sp + vec3(0.025f * s, 0, -0.012f), sp + vec3(0, 0, -0.012f), stigma,
              piv, part);
    }
  }
}

// ------------------------------------------------------------------ crocodilian
void buildCrocB(EBuilder& b) {
  vec3 top(0.27f, 0.30f, 0.22f), belly(0.60f, 0.57f, 0.45f), scute(0.19f, 0.21f, 0.15f);
  if (b.r.uniform() < 0.5f) { top = vec3(0.31f, 0.30f, 0.23f); scute = vec3(0.21f, 0.20f, 0.15f); }
  top = b.vary(top, 0.05f);
  vec3 O(0);
  EllOpts ob; ob.sub = 2; ob.jitter = 0.03f; ob.spots = 0.12f; ob.spotCol = scute;
  b.ellipsoid(vec3(0, 0.27f, 0.08f), vec3(0.44f, 0.19f, 0.98f), top, belly, 0, O, ob);
  // head: skull + long flat snout
  vec3 hp(0, 0.29f, 0.92f);
  EllOpts oh; oh.sub = 1; oh.jitter = 0.03f;
  b.ellipsoid(vec3(0, 0.27f, 1.16f), vec3(0.25f, 0.13f, 0.28f), top, belly, 6, hp, oh);
  b.ellipsoid(vec3(0, 0.22f, 1.6f), vec3(0.135f, 0.07f, 0.44f), top, belly, 6, hp, oh);
  b.ellipsoid(vec3(0, 0.26f, 1.98f), vec3(0.06f, 0.035f, 0.05f), top, top * 0.8f, 6, hp, EllOpts());  // nostrils
  for (int s = -1; s <= 1; s += 2) {
    EllOpts oe; oe.sub = 0;
    b.ellipsoid(vec3(0.1f * s, 0.375f, 1.2f), vec3(0.055f, 0.045f, 0.06f), top, top, 6, hp, oe);  // eye bumps
    b.eye(vec3(0.12f * s, 0.40f, 1.235f), 0.022f, hp, 6, vec3(0.45f, 0.40f, 0.12f));
    // a few teeth along the jaw line
    for (int k = 0; k < 5; k++) {
      float zz = 1.32f + 0.12f * k;
      float x = (0.15f - 0.012f * k) * s;
      vec3 a(x, 0.195f, zz), c(x, 0.195f, zz + 0.035f), d(x * 1.02f, 0.15f, zz + 0.017f);
      b.flat2(a, c, d, vec3(0.80f, 0.77f, 0.66f), hp, 6);
    }
  }
  // tail
  vec3 tp(0, 0.27f, -0.68f);
  std::vector<vec3> tail = {tp, vec3(0, 0.25f, -1.25f), vec3(0, 0.2f, -1.75f), vec3(0, 0.14f, -2.15f)};
  std::vector<float> trad = {0.2f, 0.15f, 0.085f, 0.02f};
  b.limb(tail, trad, top, scute, 5, tp, 6);
  // scute ridges: two rows on the back, merging into a double then single crest on the tail
  auto fin = [&](vec3 p, float h, float len, vec3 piv, int part) {
    b.flat2(p + vec3(0, 0, len * 0.5f), p + vec3(0, h, -len * 0.1f), p + vec3(0, 0, -len * 0.5f), scute, piv, part);
  };
  for (float z = 0.85f; z > -0.75f; z -= 0.16f) {
    float u = (z - 0.08f) / 0.98f;
    float y = 0.27f + 0.19f * std::sqrt(std::fmax(0.0f, 1.0f - u * u));
    for (int s = -1; s <= 1; s += 2) fin(vec3(0.12f * s, y - 0.015f, z), 0.05f, 0.12f, O, 0);
  }
  for (int k = 0; k < 9; k++) {
    float t = (float)k / 9.0f;
    float seg = t * 3.0f;
    int i0 = (int)seg;
    vec3 p = lerp(tail[i0], tail[i0 + 1], seg - (float)i0);
    float rr = trad[i0] + (trad[i0 + 1] - trad[i0]) * (seg - (float)i0);
    float h = 0.09f * (1.0f - t * 0.6f);
    if (k < 4) {
      for (int s = -1; s <= 1; s += 2) fin(p + vec3(0.06f * s * (1.0f - t * 2.0f), rr * 0.9f, 0), h, 0.13f, tp, 5);
    } else {
      fin(p + vec3(0, rr * 0.9f, 0), h, 0.14f, tp, 5);
    }
  }
  // short sprawled legs
  vec3 legCol = top * 0.9f;
  for (int s = -1; s <= 1; s += 2) {
    vec3 fh(0.3f * s, 0.22f, 0.62f);
    int pf = s > 0 ? 1 : 2;
    b.limb({fh, vec3(0.5f * s, 0.2f, 0.68f), vec3(0.6f * s, 0.03f, 0.72f)}, {0.09f, 0.065f, 0.05f}, legCol, pf, fh, 5);
    vec3 ff(0.6f * s, 0.02f, 0.72f);
    b.flat2(ff + vec3(-0.06f * s, 0, -0.03f), ff + vec3(0.1f * s, -0.01f, 0.14f), ff + vec3(0.1f * s, -0.01f, -0.05f),
            legCol * 0.8f, fh, pf);
    vec3 bh(0.32f * s, 0.22f, -0.5f);
    int pb = s > 0 ? 3 : 4;
    b.limb({bh, vec3(0.54f * s, 0.21f, -0.54f), vec3(0.64f * s, 0.03f, -0.48f)}, {0.12f, 0.08f, 0.055f}, legCol, pb, bh,
           5);
    vec3 bf(0.64f * s, 0.02f, -0.48f);
    b.flat2(bf + vec3(-0.06f * s, 0, -0.04f), bf + vec3(0.12f * s, -0.01f, 0.16f), bf + vec3(0.14f * s, -0.01f, -0.06f),
            legCol * 0.8f, bh, pb);
  }
}

// ------------------------------------------------------------------ lizard
void buildLizardB(EBuilder& b) {
  vec3 top(0.70f, 0.60f, 0.42f), belly(0.84f, 0.78f, 0.62f), spot(0.30f, 0.24f, 0.17f);
  if (b.r.uniform() < 0.4f) { top = vec3(0.60f, 0.52f, 0.40f); spot = vec3(0.26f, 0.22f, 0.18f); }
  top = b.vary(top, 0.06f);
  vec3 O(0);
  EllOpts ob; ob.sub = 1; ob.spots = 0.3f; ob.spotCol = spot;
  b.ellipsoid(vec3(0, 0.042f, 0.02f), vec3(0.033f, 0.022f, 0.078f), top, belly, 0, O, ob);
  vec3 np(0, 0.046f, 0.085f);
  EllOpts oh; oh.sub = 1; oh.spots = 0.12f; oh.spotCol = spot;
  b.ellipsoid(vec3(0, 0.05f, 0.125f), vec3(0.022f, 0.016f, 0.04f), top, belly, 6, np, oh);
  b.eye(vec3(0.016f, 0.058f, 0.14f), 0.0055f, np, 6);
  b.eye(vec3(-0.016f, 0.058f, 0.14f), 0.0055f, np, 6);
  vec3 tp(0, 0.042f, -0.045f);
  b.limb({tp, vec3(0, 0.034f, -0.11f), vec3(0, 0.024f, -0.19f), vec3(0, 0.016f, -0.27f)}, {0.019f, 0.012f, 0.006f, 0.0015f},
         top, spot * 1.3f, 5, tp, 5);
  vec3 legCol = top * 0.9f;
  for (int s = -1; s <= 1; s += 2) {
    vec3 fh(0.024f * s, 0.036f, 0.06f), bh(0.024f * s, 0.036f, -0.03f);
    b.limb({fh, vec3(0.05f * s, 0.032f, 0.07f), vec3(0.058f * s, 0.002f, 0.08f)}, {0.008f, 0.006f, 0.004f}, legCol,
           s > 0 ? 1 : 2, fh, 4);
    b.limb({bh, vec3(0.052f * s, 0.032f, -0.036f), vec3(0.062f * s, 0.002f, -0.05f)}, {0.009f, 0.006f, 0.004f}, legCol,
           s > 0 ? 3 : 4, bh, 4);
  }
}

// ------------------------------------------------------------------ woolly mammoth
void buildMammothB(EBuilder& b) {
  vec3 fur(0.40f, 0.31f, 0.23f), furDark(0.25f, 0.19f, 0.14f), ivory(0.84f, 0.78f, 0.64f);
  if (b.r.uniform() < 0.4f) { fur = vec3(0.45f, 0.37f, 0.28f); furDark = vec3(0.29f, 0.23f, 0.17f); }
  fur = b.vary(fur, 0.06f);
  vec3 O(0);
  const vec3 bc(0, 2.25f, -0.1f), br(1.05f, 1.15f, 1.65f);
  EllOpts ob; ob.sub = 2; ob.jitter = 0.07f;
  b.ellipsoid(bc, br, fur, furDark, 0, O, ob);
  EllOpts oy; oy.sub = 1; oy.jitter = 0.1f;
  b.ellipsoid(vec3(0, 2.95f, 0.7f), vec3(0.78f, 0.52f, 0.8f), fur, furDark, 0, O, oy);  // shoulder hump
  // fur skirt: hanging jagged strands around the lower body
  int strands = 44;
  for (int i = 0; i < strands; i++) {
    bool low = (i & 1) != 0;
    float yaw = (float)i / strands * 2 * PI + b.r.range(-0.05f, 0.05f);
    vec3 p = ellPoint(bc, br * 0.97f, yaw, low ? -0.6f : -0.2f);
    vec3 out = normalize(vec3(std::cos(yaw), 0, std::sin(yaw) * 0.6f));
    vec3 side = normalize(cross(vec3(0, 1, 0), out));
    float len = low ? b.r.range(0.45f, 0.7f) : b.r.range(0.6f, 0.95f), w = b.r.range(0.2f, 0.3f);
    vec3 tip = p + vec3(0, -len, 0) + out * 0.08f;
    vec3 col = lerp(furDark, fur, b.r.range(0.0f, 0.5f));
    b.flat2(p + side * w, p - side * w, tip, col, O, 0);
  }
  // domed head with trunk, tusks, small ears
  vec3 hp(0, 2.75f, 1.35f);
  EllOpts oh; oh.sub = 1; oh.jitter = 0.07f;
  b.ellipsoid(vec3(0, 2.85f, 1.95f), vec3(0.55f, 0.72f, 0.55f), fur, furDark, 6, hp, oh);
  b.ellipsoid(vec3(0, 3.5f, 1.85f), vec3(0.38f, 0.36f, 0.4f), fur, fur, 6, hp, oh);
  vec3 trunkCol = fur * 0.85f;
  b.limb({vec3(0, 2.6f, 2.35f), vec3(0, 2.05f, 2.62f), vec3(0, 1.4f, 2.66f), vec3(0, 0.9f, 2.6f), vec3(0, 0.62f, 2.72f)},
         {0.24f, 0.18f, 0.13f, 0.1f, 0.08f}, trunkCol, furDark, 6, hp, 7);
  for (int s = -1; s <= 1; s += 2) {
    vec3 t0(0.26f * s, 2.35f, 2.3f);
    b.limb({t0, vec3(0.42f * s, 1.75f, 2.65f), vec3(0.62f * s, 1.45f, 3.2f), vec3(0.56f * s, 1.65f, 3.75f),
            vec3(0.32f * s, 2.0f, 3.95f)},
           {0.1f, 0.09f, 0.075f, 0.055f, 0.025f}, ivory, ivory * 0.9f, 6, hp, 6);
    EllOpts oe; oe.sub = 0;
    b.ellipsoid(vec3(0.5f * s, 3.0f, 1.7f), vec3(0.08f, 0.22f, 0.18f), furDark, furDark, 6, hp, oe);
    b.eye(vec3(0.42f * s, 3.05f, 2.2f), 0.04f, hp, 6);
  }
  // short tail with a tuft
  vec3 tp(0, 2.75f, -1.7f);
  b.limb({tp, vec3(0, 2.4f, -1.9f), vec3(0, 2.0f, -1.95f)}, {0.09f, 0.06f, 0.04f}, fur, furDark, 5, tp, 4);
  b.flat2(vec3(0.06f, 2.05f, -1.95f), vec3(-0.06f, 2.05f, -1.95f), vec3(0, 1.75f, -1.98f), furDark, tp, 5);
  // pillar legs with shaggy fur on the upper part (strands swing with the legs)
  vec3 hips[4] = {{0.55f, 1.85f, 0.85f}, {-0.55f, 1.85f, 0.85f}, {0.58f, 1.85f, -0.95f}, {-0.58f, 1.85f, -0.95f}};
  for (int l = 0; l < 4; l++) {
    vec3 h = hips[l];
    b.limb({h, vec3(h.x, 1.0f, h.z + 0.05f), vec3(h.x, 0.33f, h.z)}, {0.4f, 0.31f, 0.33f}, furDark, vec3(0.22f, 0.17f, 0.12f),
           l + 1, h, 7);
    for (int k = 0; k < 6; k++) {
      float yaw = (float)k / 6 * 2 * PI + 0.3f;
      vec3 out(std::cos(yaw), 0, std::sin(yaw));
      vec3 p = vec3(h.x, 1.45f, h.z) + out * 0.36f;
      vec3 side = normalize(cross(vec3(0, 1, 0), out));
      float len = b.r.range(0.45f, 0.65f);
      b.flat2(p + side * 0.16f, p - side * 0.16f, p + vec3(0, -len, 0) + out * 0.06f, lerp(furDark, fur, 0.3f), h, l + 1);
    }
  }
}

// ------------------------------------------------------------------ frog (sitting)
void buildFrogB(EBuilder& b) {
  vec3 top(0.40f, 0.50f, 0.24f), belly(0.80f, 0.78f, 0.58f), spot(0.20f, 0.26f, 0.12f);
  if (b.r.uniform() < 0.35f) { top = vec3(0.50f, 0.44f, 0.26f); spot = vec3(0.26f, 0.20f, 0.12f); }
  top = b.vary(top, 0.06f);
  vec3 O(0);
  EllOpts ob; ob.sub = 1; ob.pitch = -0.45f; ob.spots = 0.22f; ob.spotCol = spot;
  b.ellipsoid(vec3(0, 0.032f, -0.005f), vec3(0.034f, 0.024f, 0.044f), top, belly, 0, O, ob);
  vec3 np(0, 0.04f, 0.02f);
  EllOpts oh; oh.sub = 1; oh.pitch = -0.15f;
  b.ellipsoid(vec3(0, 0.047f, 0.038f), vec3(0.03f, 0.018f, 0.026f), top, belly, 6, np, oh);
  for (int s = -1; s <= 1; s += 2) {
    EllOpts oe; oe.sub = 0;
    b.ellipsoid(vec3(0.017f * s, 0.06f, 0.042f), vec3(0.0085f), top, top, 6, np, oe);
    b.eye(vec3(0.019f * s, 0.064f, 0.046f), 0.0065f, np, 6, vec3(0.06f, 0.05f, 0.03f));
  }
  vec3 legCol = top * 0.92f;
  for (int s = -1; s <= 1; s += 2) {
    // front legs: straight props
    vec3 fh(0.02f * s, 0.03f, 0.03f);
    b.limb({fh, vec3(0.026f * s, 0.014f, 0.042f), vec3(0.028f * s, 0.002f, 0.046f)}, {0.0055f, 0.0045f, 0.004f}, legCol,
           s > 0 ? 1 : 2, fh, 4);
    b.flat2(vec3(0.028f * s, 0.001f, 0.046f), vec3(0.04f * s, 0.0f, 0.058f), vec3(0.018f * s, 0.0f, 0.06f), legCol, fh,
            s > 0 ? 1 : 2);
    // hind legs: folded big thigh + shin + long foot
    vec3 bh(0.026f * s, 0.024f, -0.03f);
    int pb = s > 0 ? 3 : 4;
    EllOpts ot; ot.sub = 0; ot.pitch = 0.2f;
    b.ellipsoid(vec3(0.034f * s, 0.018f, -0.012f), vec3(0.011f, 0.012f, 0.028f), top, legCol, pb, bh, ot);
    b.limb({vec3(0.036f * s, 0.012f, 0.012f), vec3(0.042f * s, 0.008f, -0.024f), vec3(0.04f * s, 0.003f, -0.03f)},
           {0.006f, 0.005f, 0.004f}, legCol, pb, bh, 4);
    b.flat2(vec3(0.04f * s, 0.001f, -0.03f), vec3(0.054f * s, 0.0f, 0.012f), vec3(0.034f * s, 0.0f, 0.016f), legCol, bh, pb);
  }
}

}  // namespace

// Small creatures are authored in metres but stored at 10x (see creatureMeshUnitExtra()):
// SH_CREATURE_VS adds a fixed 0.04 local-unit body bob, which would detach the body from
// the legs/wings of a 5 cm tall animal. At 10x the bob is 4 mm in the world.
static const float SMALL_UNIT = 10.0f;

static CMesh buildWith(int type, uint32_t seed, void (*fn)(EBuilder&), float unit = 1.0f) {
  CMesh m;
  Rng r(seed * 31u + (uint32_t)type * 1009u + 5u);
  EBuilder b{m, r};
  fn(b);
  if (unit != 1.0f)
    for (CVtx& v : m.v) {
      v.px *= unit; v.py *= unit; v.pz *= unit;
      v.vx *= unit; v.vy *= unit; v.vz *= unit;
    }
  return m;
}

CMesh buildRunner(uint32_t seed) { return buildWith(CR_RUNNER, seed, buildRunnerB); }
CMesh buildStego(uint32_t seed) { return buildWith(CR_STEGO, seed, buildStegoB); }
CMesh buildDragonfly(uint32_t seed) { return buildWith(CR_DRAGONFLY, seed, buildDragonflyB, SMALL_UNIT); }
CMesh buildCroc(uint32_t seed) { return buildWith(CR_CROC, seed, buildCrocB); }
CMesh buildLizard(uint32_t seed) { return buildWith(CR_LIZARD, seed, buildLizardB, SMALL_UNIT); }
CMesh buildMammoth(uint32_t seed) { return buildWith(CR_MAMMOTH, seed, buildMammothB); }
CMesh buildFrog(uint32_t seed) { return buildWith(CR_FROG, seed, buildFrogB, SMALL_UNIT); }

float creatureMeshUnitExtra(int type) {
  return (type == CR_DRAGONFLY || type == CR_LIZARD || type == CR_FROG) ? 1.0f / SMALL_UNIT : 1.0f;
}

CMesh buildCreatureExtra(int type, uint32_t seed) {
  switch (type) {
    case CR_RUNNER: return buildRunner(seed);
    case CR_STEGO: return buildStego(seed);
    case CR_DRAGONFLY: return buildDragonfly(seed);
    case CR_CROC: return buildCroc(seed);
    case CR_LIZARD: return buildLizard(seed);
    case CR_MAMMOTH: return buildMammoth(seed);
    case CR_FROG: return buildFrog(seed);
    default: return CMesh();
  }
}

// clang-format off
const CreatureHint CREATURE_HINTS_EXTRA[CREATURE_HINTS_EXTRA_COUNT] = {
  // type          name                          walk   run    flee  strideK turn  minH    slope grpMin grpMax scMin  scMax  wander flying flyH
  {CR_RUNNER,    "Ornithomime",                  1.6f,  9.0f,  22.f, 2.6f,  3.0f,  0.30f,  0.45f, 3, 7,  0.90f, 1.10f, 25.f, false, 0.0f},
  {CR_STEGO,     "St\xC3\xA9gosaure",            0.9f,  2.2f,  7.0f, 2.0f,  0.8f,  0.30f,  0.38f, 1, 3,  0.85f, 1.10f, 30.f, false, 0.0f},
  {CR_DRAGONFLY, "M\xC3\xA9ganeura",             2.5f,  6.0f,  3.0f, 0.0f,  5.0f,  0.00f,  1.00f, 1, 2,  0.090f, 0.115f, 12.f, true,  1.3f},
  {CR_CROC,      "Crocodilien",                  0.6f,  3.5f,  7.0f, 6.0f,  1.0f, -0.60f,  0.30f, 1, 2,  0.85f, 1.15f, 10.f, false, 0.0f},
  {CR_LIZARD,    "L\xC3\xA9zard",                0.6f,  3.0f,  5.0f, 4.0f,  8.0f,  0.50f,  0.70f, 1, 1,  0.090f, 0.120f,  6.f, false, 0.0f},
  {CR_MAMMOTH,   "Mammouth laineux",             1.0f,  3.0f,  12.f, 1.6f,  0.6f,  0.30f,  0.40f, 3, 6,  0.85f, 1.10f, 40.f, false, 0.0f},
  {CR_FROG,      "Grenouille",                   0.3f,  1.6f,  2.5f, 1.5f,  6.0f, -0.15f,  0.35f, 1, 3,  0.090f, 0.125f,  3.f, false, 0.0f},
};
// clang-format on

const CreatureHint* creatureHintExtra(int type) {
  if (type < CR_RUNNER || type > CR_FROG) return nullptr;
  return &CREATURE_HINTS_EXTRA[type - CR_RUNNER];
}
