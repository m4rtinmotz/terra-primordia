#include "fauna.h"
#include "meshes.h"
#include "chunks.h"
#include "creatures_extra.h"
#include "creatures_sea_land.h"
#include <cstdlib>
#include <algorithm>
#include <cmath>
#include <chrono>

// ------------------------------------------------------------------ creature meshes
namespace {

struct CBuilder {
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
  // Ellipsoid, flat-shaded; color: top/bottom blend by normal, optional stripes along z
  void ellipsoid(vec3 c, vec3 rad, vec3 top, vec3 bottom, int part, vec3 pivot, int sub = 1,
                 float stripes = 0, vec3 stripeCol = vec3(0)) {
    IcoSphere ico(sub);
    for (size_t i = 0; i < ico.faces.size(); i += 3) {
      vec3 p[3];
      for (int k = 0; k < 3; k++) {
        vec3 d = ico.verts[ico.faces[i + k]];
        p[k] = c + vec3(d.x * rad.x, d.y * rad.y, d.z * rad.z);
      }
      vec3 n = normalize(cross(p[1] - p[0], p[2] - p[0]));
      vec3 col = lerp(bottom, top, smoothstepf(-0.4f, 0.4f, n.y));
      vec3 ctr = (p[0] + p[1] + p[2]) / 3.0f;
      if (stripes > 0 && n.y > 0.0f && std::sin(ctr.z * stripes) > 0.4f) col = lerp(col, stripeCol, 0.7f);
      col = col * (0.95f + r.range(-0.05f, 0.05f));
      flat(p[0], p[1], p[2], col, pivot, part);
    }
  }
  // Tapered limb along a polyline
  void limb(const std::vector<vec3>& path, const std::vector<float>& rad, vec3 col, int part, vec3 pivot, int segs = 5) {
    size_t n = path.size();
    uint32_t start = (uint32_t)m.v.size();
    for (size_t k = 0; k < n; k++) {
      vec3 dir = normalize(k + 1 < n ? path[k + 1] - path[k] : path[k] - path[k - 1]);
      vec3 ref = std::fabs(dir.y) < 0.9f ? vec3(0, 1, 0) : vec3(1, 0, 0);
      vec3 s = normalize(cross(dir, ref)), t = cross(s, dir);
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
    // close tip
    vec3 tip = path[n - 1];
    uint32_t ti = (uint32_t)m.v.size();
    vert(tip + normalize(path[n - 1] - path[n - 2]) * rad[n - 1], normalize(path[n - 1] - path[n - 2]), col, pivot, part);
    uint32_t ring = start + (uint32_t)((n - 1) * (segs + 1));
    for (int i = 0; i < segs; i++) m.idx.insert(m.idx.end(), {ring + i, ti, ring + i + 1});
  }
  void eye(vec3 c, float rr, vec3 pivot, int part) {
    ellipsoid(c, vec3(rr), vec3(0.05f), vec3(0.02f), part, pivot, 0);
  }
};

void buildCompy(CBuilder& b) {
  vec3 top(0.36f, 0.42f, 0.18f), belly(0.72f, 0.66f, 0.45f), stripe(0.20f, 0.22f, 0.10f);
  if (b.r.uniform() < 0.5f) { top = vec3(0.50f, 0.36f, 0.20f); stripe = vec3(0.28f, 0.18f, 0.10f); }
  vec3 O(0);
  b.ellipsoid(vec3(0, 0.44f, 0), vec3(0.12f, 0.14f, 0.26f), top, belly, 0, O, 1, 22.0f, stripe);
  vec3 tp(0, 0.45f, -0.18f);
  b.limb({tp, vec3(0, 0.43f, -0.5f), vec3(0, 0.38f, -0.85f)}, {0.09f, 0.05f, 0.012f}, top, 5, tp);
  vec3 np(0, 0.47f, 0.18f);
  b.limb({np, vec3(0, 0.58f, 0.3f), vec3(0, 0.64f, 0.38f)}, {0.065f, 0.05f, 0.045f}, top, 6, np);
  b.ellipsoid(vec3(0, 0.66f, 0.45f), vec3(0.055f, 0.06f, 0.11f), top, belly, 6, np, 1);
  b.eye(vec3(0.045f, 0.69f, 0.47f), 0.014f, np, 6);
  b.eye(vec3(-0.045f, 0.69f, 0.47f), 0.014f, np, 6);
  for (int s = -1; s <= 1; s += 2) {
    vec3 hip(0.08f * s, 0.42f, 0.02f);
    int part = s > 0 ? 1 : 2;
    b.limb({hip, vec3(0.1f * s, 0.24f, 0.10f), vec3(0.1f * s, 0.10f, -0.02f), vec3(0.1f * s, 0.01f, 0.06f)},
           {0.05f, 0.03f, 0.02f, 0.015f}, top * 0.9f, part, hip, 4);
    // tiny arms
    b.limb({vec3(0.07f * s, 0.42f, 0.18f), vec3(0.09f * s, 0.34f, 0.24f)}, {0.018f, 0.01f}, top, 0, O, 3);
  }
}

void buildHopper(CBuilder& b) {
  vec3 fur(0.45f, 0.36f, 0.26f), belly(0.75f, 0.68f, 0.55f);
  if (b.r.uniform() < 0.4f) fur = vec3(0.38f, 0.38f, 0.36f);
  vec3 O(0);
  b.ellipsoid(vec3(0, 0.15f, 0), vec3(0.09f, 0.09f, 0.16f), fur, belly, 0, O, 1);
  vec3 np(0, 0.17f, 0.1f);
  b.ellipsoid(vec3(0, 0.21f, 0.17f), vec3(0.065f, 0.06f, 0.08f), fur, belly, 6, np, 1);
  b.eye(vec3(0.045f, 0.235f, 0.2f), 0.012f, np, 6);
  b.eye(vec3(-0.045f, 0.235f, 0.2f), 0.012f, np, 6);
  for (int s = -1; s <= 1; s += 2) {
    b.limb({vec3(0.03f * s, 0.26f, 0.15f), vec3(0.05f * s, 0.34f, 0.12f)}, {0.022f, 0.008f}, fur, 6, np, 3);
  }
  vec3 tp(0, 0.15f, -0.14f);
  b.limb({tp, vec3(0, 0.12f, -0.3f), vec3(0, 0.16f, -0.42f)}, {0.025f, 0.015f, 0.006f}, fur, 5, tp, 4);
  vec3 hips[4] = {{0.06f, 0.12f, 0.09f}, {-0.06f, 0.12f, 0.09f}, {0.06f, 0.12f, -0.08f}, {-0.06f, 0.12f, -0.08f}};
  for (int l = 0; l < 4; l++) {
    vec3 h = hips[l];
    b.limb({h, h + vec3(0, -0.07f, 0.02f), vec3(h.x, 0.0f, h.z + 0.03f)}, {0.025f, 0.018f, 0.012f}, fur * 0.85f, l + 1, h, 4);
  }
}

void buildProto(CBuilder& b) {
  vec3 skin(0.55f, 0.48f, 0.32f), belly(0.78f, 0.72f, 0.56f), stripe(0.40f, 0.30f, 0.20f);
  if (b.r.uniform() < 0.5f) { skin = vec3(0.45f, 0.48f, 0.30f); stripe = vec3(0.30f, 0.34f, 0.18f); }
  vec3 O(0);
  b.ellipsoid(vec3(0, 0.66f, 0), vec3(0.32f, 0.3f, 0.6f), skin, belly, 0, O, 2, 9.0f, stripe);
  vec3 np(0, 0.66f, 0.45f);
  b.ellipsoid(vec3(0, 0.66f, 0.82f), vec3(0.17f, 0.19f, 0.26f), skin, belly, 6, np, 1);
  b.ellipsoid(vec3(0, 0.86f, 0.62f), vec3(0.3f, 0.24f, 0.05f), skin * 1.1f, vec3(0.65f, 0.35f, 0.25f), 6, np, 1);
  b.limb({vec3(0, 0.62f, 1.0f), vec3(0, 0.52f, 1.12f)}, {0.07f, 0.02f}, vec3(0.25f, 0.22f, 0.2f), 6, np, 4);
  b.eye(vec3(0.12f, 0.74f, 0.9f), 0.025f, np, 6);
  b.eye(vec3(-0.12f, 0.74f, 0.9f), 0.025f, np, 6);
  vec3 tp(0, 0.66f, -0.5f);
  b.limb({tp, vec3(0, 0.58f, -1.0f), vec3(0, 0.45f, -1.45f)}, {0.18f, 0.1f, 0.02f}, skin, 5, tp);
  vec3 hips[4] = {{0.22f, 0.58f, 0.35f}, {-0.22f, 0.58f, 0.35f}, {0.22f, 0.6f, -0.35f}, {-0.22f, 0.6f, -0.35f}};
  for (int l = 0; l < 4; l++) {
    vec3 h = hips[l];
    b.limb({h, vec3(h.x * 1.1f, 0.3f, h.z + 0.04f), vec3(h.x * 1.1f, 0.0f, h.z)}, {0.11f, 0.08f, 0.07f}, skin * 0.85f, l + 1, h);
  }
}

void buildSauropod(CBuilder& b) {
  vec3 skin(0.46f, 0.47f, 0.40f), belly(0.66f, 0.63f, 0.52f), stripe(0.36f, 0.38f, 0.30f);
  vec3 O(0);
  b.ellipsoid(vec3(0, 4.3f, 0), vec3(1.7f, 1.8f, 3.3f), skin, belly, 0, O, 2, 2.0f, stripe);
  vec3 np(0, 4.8f, 2.6f);
  b.limb({np, vec3(0, 6.8f, 4.6f), vec3(0, 9.4f, 6.2f), vec3(0, 11.2f, 7.0f)}, {0.95f, 0.65f, 0.42f, 0.32f}, skin, 6, np, 8);
  b.ellipsoid(vec3(0, 11.3f, 7.4f), vec3(0.38f, 0.36f, 0.62f), skin, belly, 6, np, 1);
  b.eye(vec3(0.3f, 11.45f, 7.6f), 0.07f, np, 6);
  b.eye(vec3(-0.3f, 11.45f, 7.6f), 0.07f, np, 6);
  vec3 tp(0, 4.4f, -2.8f);
  b.limb({tp, vec3(0, 4.0f, -6.0f), vec3(0, 3.0f, -9.5f), vec3(0, 2.0f, -13.0f)}, {1.0f, 0.6f, 0.3f, 0.06f}, skin, 5, tp, 8);
  vec3 hips[4] = {{1.0f, 3.6f, 1.9f}, {-1.0f, 3.6f, 1.9f}, {1.0f, 3.8f, -1.9f}, {-1.0f, 3.8f, -1.9f}};
  for (int l = 0; l < 4; l++) {
    vec3 h = hips[l];
    b.limb({h, vec3(h.x * 1.05f, 1.8f, h.z + 0.1f), vec3(h.x * 1.05f, 0.0f, h.z)}, {0.62f, 0.5f, 0.55f}, skin * 0.85f, l + 1, h, 7);
  }
}

void buildBird(CBuilder& b) {
  vec3 dark(0.16f, 0.15f, 0.15f), belly(0.45f, 0.40f, 0.35f);
  if (b.r.uniform() < 0.5f) dark = vec3(0.30f, 0.22f, 0.15f);
  vec3 O(0);
  b.ellipsoid(vec3(0, 0, 0), vec3(0.07f, 0.07f, 0.2f), dark, belly, 0, O, 1);
  b.ellipsoid(vec3(0, 0.03f, 0.2f), vec3(0.05f, 0.05f, 0.06f), dark, dark, 0, O, 0);
  b.limb({vec3(0, 0.03f, 0.25f), vec3(0, 0.02f, 0.32f)}, {0.015f, 0.003f}, vec3(0.6f, 0.5f, 0.2f), 0, O, 3);
  // tail fan
  b.flat(vec3(0, 0.01f, -0.15f), vec3(0.08f, 0.0f, -0.32f), vec3(-0.08f, 0.0f, -0.32f), dark, O, 0);
  b.flat(vec3(0, 0.01f, -0.15f), vec3(-0.08f, 0.0f, -0.32f), vec3(0.08f, 0.0f, -0.32f), dark, O, 0);
  for (int s = -1; s <= 1; s += 2) {
    int part = s > 0 ? 7 : 8;
    vec3 piv(0.05f * s, 0.02f, 0.03f);
    vec3 a = piv, bb(0.35f * s, 0.03f, 0.08f), c(0.62f * s, 0.0f, -0.05f), d(0.3f * s, 0.01f, -0.12f), e(0.05f * s, 0.01f, -0.1f);
    vec3 col = dark * 1.1f;
    // two-sided wing triangles
    b.flat(a, bb, d, col, piv, part); b.flat(a, d, bb, col, piv, part);
    b.flat(bb, c, d, col, piv, part); b.flat(bb, d, c, col, piv, part);
    b.flat(a, d, e, col, piv, part); b.flat(a, e, d, col, piv, part);
  }
}

// seabird: white body and head, pale grey upper wings with black tips, long narrow wings (span ~1.3 m)
void buildGull(CBuilder& b) {
  vec3 white(0.92f, 0.92f, 0.90f), grey(0.62f, 0.65f, 0.68f), black(0.10f, 0.10f, 0.11f), beak(0.90f, 0.72f, 0.20f);
  vec3 O(0);
  b.ellipsoid(vec3(0, 0, 0), vec3(0.075f, 0.075f, 0.22f), white, white * 0.95f, 0, O, 1);
  b.ellipsoid(vec3(0, 0.04f, 0.22f), vec3(0.055f, 0.055f, 0.065f), white, white, 0, O, 0);
  b.limb({vec3(0, 0.035f, 0.28f), vec3(0, 0.02f, 0.35f)}, {0.016f, 0.004f}, beak, 0, O, 3);
  b.flat(vec3(0, 0.01f, -0.16f), vec3(0.07f, 0.0f, -0.3f), vec3(-0.07f, 0.0f, -0.3f), white, O, 0);
  b.flat(vec3(0, 0.01f, -0.16f), vec3(-0.07f, 0.0f, -0.3f), vec3(0.07f, 0.0f, -0.3f), white, O, 0);
  for (int s = -1; s <= 1; s += 2) {
    int part = s > 0 ? 7 : 8;
    vec3 piv(0.05f * s, 0.02f, 0.03f);
    vec3 a = piv, bb(0.36f * s, 0.04f, 0.07f), c(0.70f * s, 0.0f, -0.08f), d(0.34f * s, 0.01f, -0.09f), e(0.05f * s, 0.01f, -0.08f);
    vec3 tip(0.55f * s, 0.01f, -0.02f);
    // upper side grey, underside white (two one-sided layers), black wing tips
    b.flat(a, bb, d, grey, piv, part); b.flat(a, d, bb, white, piv, part);
    b.flat(bb, tip, d, grey, piv, part); b.flat(bb, d, tip, white, piv, part);
    b.flat(tip, c, d, black, piv, part); b.flat(tip, d, c, black, piv, part);
    b.flat(bb, c, tip, black, piv, part); b.flat(bb, tip, c, black, piv, part);
    b.flat(a, d, e, grey, piv, part); b.flat(a, e, d, white, piv, part);
  }
}

// large soaring bird of prey: broad wings with fingered tips, fanned tail, pale head (wingspan ~2.3 m)
void buildRaptor(CBuilder& b) {
  vec3 brown(0.27f, 0.19f, 0.13f), dark(0.15f, 0.11f, 0.08f), pale(0.82f, 0.78f, 0.68f), beak(0.85f, 0.70f, 0.25f);
  if (b.r.uniform() < 0.4f) { brown = vec3(0.34f, 0.27f, 0.20f); pale = vec3(0.62f, 0.55f, 0.45f); }  // duller morph
  vec3 O(0);
  b.ellipsoid(vec3(0, 0, 0), vec3(0.13f, 0.12f, 0.36f), brown, brown * 1.15f, 0, O, 1);
  b.ellipsoid(vec3(0, 0.05f, 0.36f), vec3(0.08f, 0.08f, 0.1f), pale, pale, 0, O, 0);
  b.limb({vec3(0, 0.05f, 0.44f), vec3(0, 0.01f, 0.52f)}, {0.03f, 0.006f}, beak, 0, O, 3);
  // fanned tail
  for (int k = -2; k <= 2; k++) {
    float a = k * 0.16f;
    vec3 t0(0, 0.01f, -0.3f), t1(std::sin(a - 0.08f) * 0.32f, 0.0f, -0.3f - std::cos(a - 0.08f) * 0.32f),
        t2(std::sin(a + 0.08f) * 0.32f, 0.0f, -0.3f - std::cos(a + 0.08f) * 0.32f);
    b.flat(t0, t1, t2, dark, O, 0); b.flat(t0, t2, t1, dark, O, 0);
  }
  for (int s = -1; s <= 1; s += 2) {
    int part = s > 0 ? 7 : 8;
    vec3 piv(0.1f * s, 0.03f, 0.05f);
    // broad inner wing (leading edge forward, long trailing edge) ...
    vec3 a = piv, lead(0.55f * s, 0.05f, 0.14f), wrist(0.95f * s, 0.06f, 0.06f), trail(0.85f * s, 0.03f, -0.22f), root(0.1f * s, 0.02f, -0.2f);
    b.flat(a, lead, root, brown, piv, part); b.flat(a, root, lead, brown, piv, part);
    b.flat(lead, wrist, trail, brown, piv, part); b.flat(lead, trail, wrist, brown, piv, part);
    b.flat(lead, trail, root, brown * 0.9f, piv, part); b.flat(lead, root, trail, brown * 0.9f, piv, part);
    // ... and splayed primaries ("fingers") at the tip, slightly upswept
    for (int f = 0; f < 5; f++) {
      float t = f / 4.0f;
      vec3 base = lerp(wrist, trail, t * 0.8f);
      vec3 tip = base + vec3((0.32f - 0.06f * t) * s, 0.04f + 0.02f * t, 0.02f - 0.12f * t);
      vec3 side = lerp(wrist, trail, t * 0.8f + 0.12f);
      b.flat(base, tip, side, dark, piv, part); b.flat(base, side, tip, dark, piv, part);
    }
  }
}

void buildPtero(CBuilder& b) {
  vec3 skin(0.52f, 0.40f, 0.32f), membrane(0.62f, 0.42f, 0.30f), belly(0.8f, 0.72f, 0.6f);
  vec3 O(0);
  b.ellipsoid(vec3(0, 0, 0), vec3(0.18f, 0.18f, 0.55f), skin, belly, 0, O, 1);
  b.limb({vec3(0, 0.08f, 0.45f), vec3(0, 0.2f, 0.75f)}, {0.09f, 0.07f}, skin, 0, O, 4);
  b.ellipsoid(vec3(0, 0.22f, 0.85f), vec3(0.08f, 0.1f, 0.18f), skin, belly, 0, O, 1);
  b.limb({vec3(0, 0.2f, 0.95f), vec3(0, 0.15f, 1.5f)}, {0.06f, 0.008f}, vec3(0.7f, 0.6f, 0.4f), 0, O, 4);  // beak
  b.limb({vec3(0, 0.27f, 0.82f), vec3(0, 0.5f, 0.45f)}, {0.05f, 0.005f}, vec3(0.7f, 0.25f, 0.15f), 0, O, 4);  // crest
  for (int s = -1; s <= 1; s += 2) {
    int part = s > 0 ? 7 : 8;
    vec3 piv(0.12f * s, 0.05f, 0.2f);
    vec3 a = piv, f1(1.5f * s, 0.1f, 0.35f), f2(3.4f * s, 0.0f, -0.1f), m1(1.6f * s, 0.0f, -0.5f), m2(0.15f * s, 0.0f, -0.4f);
    vec3 col = membrane;
    b.flat(a, f1, m1, col, piv, part); b.flat(a, m1, f1, col, piv, part);
    b.flat(f1, f2, m1, col, piv, part); b.flat(f1, m1, f2, col, piv, part);
    b.flat(a, m1, m2, col, piv, part); b.flat(a, m2, m1, col, piv, part);
    b.limb({a, f1, f2}, {0.05f, 0.03f, 0.01f}, skin, part, piv, 3);
  }
}

}  // namespace

static CMesh buildRaptorMesh(uint32_t seed);
static CMesh buildGullMesh(uint32_t seed);
CMesh buildCreature(int type, uint32_t seed) {
  if (type == CR_RAPTOR) return buildRaptorMesh(seed);
  if (type == CR_GULL) return buildGullMesh(seed);
  if (type >= CR_FISH) return buildCreatureNew(type, seed);
  if (type >= CR_RUNNER) return buildCreatureExtra(type, seed);
  CMesh m;
  Rng r(seed * 31 + type * 1009 + 5);
  CBuilder b{m, r};
  switch (type) {
    case CR_COMPY: buildCompy(b); break;
    case CR_HOPPER: buildHopper(b); break;
    case CR_PROTO: buildProto(b); break;
    case CR_SAUROPOD: buildSauropod(b); break;
    case CR_BIRD: buildBird(b); break;
    case CR_PTERO: buildPtero(b); break;
  }
  return m;
}

static CMesh buildRaptorMesh(uint32_t seed) {
  CMesh m;
  Rng r(seed * 31 + CR_RAPTOR * 1009 + 5);
  CBuilder b{m, r};
  buildRaptor(b);
  return m;
}
static CMesh buildGullMesh(uint32_t seed) {
  CMesh m;
  Rng r(seed * 31 + CR_GULL * 1009 + 5);
  CBuilder b{m, r};
  buildGull(b);
  return m;
}


// ------------------------------------------------------------------ parameters
namespace {
const float STEP = 1.0f / 30.0f;       // fixed simulation step
const float POP_RADIUS = 380.0f;        // herds counted as "around the player"
const float DEACTIVATE = 560.0f;        // herds farther than this (and unseen) are removed

std::vector<CreatureParams> buildParams() {
  std::vector<CreatureParams> P(CR_COUNT);
  //            walk  run  flee strideK turn  minH  slope gmin gmax smin  smax wander flying flyH
  P[CR_COMPY] = {1.5f, 7.0f, 13.f, 7.0f, 4.0f, 0.25f, 0.50f, 3, 6, 1.40f, 1.80f, 14.f, false, 0};
  P[CR_HOPPER] = {1.1f, 5.5f, 8.0f, 9.0f, 6.0f, 0.25f, 0.55f, 2, 4, 1.60f, 2.00f, 10.f, false, 0};
  P[CR_PROTO] = {1.0f, 4.2f, 11.f, 4.5f, 1.6f, 0.30f, 0.42f, 4, 7, 1.00f, 1.30f, 22.f, false, 0};
  P[CR_SAUROPOD] = {1.2f, 1.2f, 0.0f, 1.8f, 0.3f, -1.6f, 0.30f, 2, 4, 0.80f, 1.15f, 60.f, false, 0};
  P[CR_BIRD] = {10.f, 16.f, 0.0f, 0.0f, 2.0f, 0.0f, 1.0f, 12, 22, 1.40f, 1.90f, 400.f, true, 50};
  P[CR_PTERO] = {11.f, 11.f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1, 1, 0.80f, 1.20f, 90.f, true, 90};
  // sensible defaults for the extra creatures, overridden by the module's hints
  P[CR_RUNNER] = {1.8f, 9.0f, 18.f, 4.0f, 3.0f, 0.3f, 0.45f, 4, 8, 0.9f, 1.15f, 25.f, false, 0};
  P[CR_STEGO] = {0.9f, 3.0f, 9.0f, 2.8f, 1.0f, 0.3f, 0.38f, 2, 4, 0.9f, 1.15f, 22.f, false, 0};
  P[CR_DRAGONFLY] = {3.0f, 6.0f, 3.0f, 0.0f, 6.0f, -3.0f, 1.0f, 2, 4, 0.9f, 1.2f, 12.f, true, 1.5f};
  P[CR_CROC] = {0.5f, 3.2f, 6.0f, 3.0f, 1.0f, -1.2f, 0.35f, 1, 2, 0.85f, 1.2f, 10.f, false, 0};
  P[CR_LIZARD] = {1.2f, 6.0f, 5.0f, 14.f, 7.0f, 0.2f, 0.6f, 1, 3, 0.9f, 1.3f, 8.f, false, 0};
  P[CR_MAMMOTH] = {1.1f, 3.5f, 14.f, 2.2f, 0.6f, 0.3f, 0.35f, 3, 6, 0.85f, 1.1f, 35.f, false, 0};
  P[CR_FROG] = {1.0f, 2.5f, 3.5f, 6.0f, 6.0f, -0.4f, 0.5f, 2, 5, 0.9f, 1.3f, 5.f, false, 0};
  // v3 creatures (provisional, tuned with the runtime spawner)
  P[CR_FISH] = {1.2f, 3.5f, 5.0f, 10.0f, 4.0f, -2.5f, 1.0f, 6, 14, 0.08f, 0.12f, 12.f, false, 0};
  P[CR_FISH2] = P[CR_FISH];
  P[CR_BIGFISH] = {0.9f, 3.0f, 6.0f, 10.0f, 1.2f, -2.5f, 1.0f, 1, 1, 0.34f, 0.48f, 40.f, false, 0};
  P[CR_RAPTOR] = {12.f, 12.f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1, 1, 0.9f, 1.3f, 200.f, true, 200};
  P[CR_PLESIO] = {2.0f, 3.5f, 0.0f, 1.0f, 0.4f, -6.0f, 1.0f, 1, 2, 0.85f, 1.15f, 90.f, false, 0};
  P[CR_TURTLE] = {0.45f, 1.3f, 6.0f, 1.8f, 1.0f, -1.2f, 0.30f, 1, 2, 0.8f, 1.1f, 20.f, false, 0};
  P[CR_CRAB] = {0.35f, 1.6f, 4.0f, 16.0f, 6.0f, -0.3f, 0.55f, 2, 5, 0.08f, 0.12f, 6.f, false, 0};
  P[CR_CERATOPS] = {1.0f, 3.8f, 12.f, 2.4f, 0.8f, 0.4f, 0.35f, 3, 6, 0.85f, 1.1f, 30.f, false, 0};
  P[CR_SAILBACK] = {0.5f, 2.8f, 6.0f, 5.0f, 1.2f, 0.4f, 0.45f, 1, 2, 0.85f, 1.15f, 12.f, false, 0};
  P[CR_IBEX] = {1.2f, 6.5f, 16.f, 7.0f, 3.5f, 0.5f, 0.8f, 3, 7, 0.9f, 1.1f, 25.f, false, 0};
  P[CR_DUCKBILL] = {1.1f, 4.5f, 14.f, 2.2f, 0.9f, 0.2f, 0.38f, 3, 6, 0.9f, 1.15f, 28.f, false, 0};
  // v4 ice-age mammals and butterflies
  P[CR_RHINO] = {0.9f, 4.0f, 13.f, 2.2f, 0.7f, 0.3f, 0.40f, 1, 3, 0.9f, 1.1f, 30.f, false, 0};
  P[CR_FOX] = {1.4f, 7.5f, 18.f, 9.0f, 4.0f, 0.3f, 0.60f, 1, 2, 0.9f, 1.1f, 30.f, false, 0};
  P[CR_DEER] = {1.2f, 8.0f, 24.f, 2.6f, 1.2f, 0.3f, 0.45f, 3, 7, 0.9f, 1.1f, 35.f, false, 0};
  P[CR_BUTTERFLY] = {1.2f, 3.0f, 2.5f, 0.0f, 5.0f, 0.0f, 1.0f, 2, 5, 0.09f, 0.12f, 8.f, true, 1.0f};
  P[CR_GULL] = {9.f, 14.f, 0.0f, 0.0f, 2.0f, 0.0f, 1.0f, 3, 7, 1.0f, 1.25f, 150.f, true, 20};
  // v4.2 sea life
  P[CR_ICHTHYO] = {3.4f, 7.0f, 0.0f, 1.0f, 0.9f, -4.0f, 1.0f, 3, 6, 0.85f, 1.15f, 140.f, false, 0};
  P[CR_JELLY] = {0.18f, 0.3f, 0.0f, 1.0f, 0.5f, -3.0f, 1.0f, 6, 14, 0.8f, 1.5f, 14.f, false, 0};
  P[CR_AMMONITE] = {0.6f, 2.2f, 4.0f, 1.0f, 1.5f, -3.0f, 1.0f, 3, 6, 0.8f, 1.3f, 25.f, false, 0};
  int n = (int)(sizeof(CREATURE_HINTS_EXTRA) / sizeof(CREATURE_HINTS_EXTRA[0]));
  for (int i = 0; i < n; i++) {
    const CreatureHint& h = CREATURE_HINTS_EXTRA[i];
    if (h.type < CR_RUNNER || h.type >= CR_COUNT) continue;
    CreatureParams& p = P[h.type];
    p.walk = h.walk; p.run = h.run; p.flee = h.flee; p.strideK = h.strideK; p.turn = h.turnRate;
    p.minH = h.minHeightAboveWater; p.maxSlope = h.maxSlope; p.groupMin = h.groupMin; p.groupMax = std::max(h.groupMin, h.groupMax);
    p.scaleMin = h.scaleMin; p.scaleMax = h.scaleMax; p.wander = h.wanderRadius; p.flying = h.flying; p.flyHeight = h.flyHeight;
  }
  return P;
}
bool shoreType(int t) { return t == CR_CRAB || t == CR_TURTLE; }
bool snowOk(int t) { return t == CR_MAMMOTH || t == CR_IBEX || t == CR_HOPPER || t == CR_RHINO || t == CR_FOX || t == CR_DEER; }
float minSwimDepth(int t) {
  switch (t) {
    case CR_PLESIO: return 6.0f;
    case CR_BIGFISH: case CR_AMMONITE: return 4.0f;
    case CR_ICHTHYO: return 3.5f;
    case CR_JELLY: return 2.5f;
    default: return schoolFish(t) ? 1.6f : 1.4f;
  }
}
// small swimmers kept close to the player (they are only seen within the murk distance under water)
bool nearSwimmer(int t) { return schoolFish(t) || t == CR_JELLY || t == CR_AMMONITE; }

struct SpawnRow { int type; float w; };
// Land creature mix per biome (relative weights). Sea and shore animals are chosen separately.
void landTable(int biome, std::vector<SpawnRow>& out) {
  switch (biome) {
    case BI_PLAINS: out = {{CR_PROTO, 0.2f}, {CR_CERATOPS, 0.2f}, {CR_RUNNER, 0.15f}, {CR_HOPPER, 0.15f}, {CR_COMPY, 0.1f}, {CR_DEER, 0.1f}, {CR_BUTTERFLY, 0.2f}, {CR_FOX, 0.05f}}; break;
    case BI_FOREST: out = {{CR_COMPY, 0.2f}, {CR_DUCKBILL, 0.2f}, {CR_STEGO, 0.15f}, {CR_HOPPER, 0.15f}, {CR_SAUROPOD, 0.1f}, {CR_DEER, 0.1f}, {CR_FOX, 0.08f}, {CR_BUTTERFLY, 0.1f}}; break;
    case BI_JUNGLE: out = {{CR_COMPY, 0.25f}, {CR_DUCKBILL, 0.2f}, {CR_LIZARD, 0.15f}, {CR_FROG, 0.15f}, {CR_HOPPER, 0.1f}, {CR_BUTTERFLY, 0.2f}}; break;
    case BI_CONIFER: out = {{CR_STEGO, 0.2f}, {CR_HOPPER, 0.2f}, {CR_COMPY, 0.1f}, {CR_MAMMOTH, 0.15f}, {CR_DEER, 0.2f}, {CR_FOX, 0.12f}, {CR_RHINO, 0.06f}}; break;
    case BI_SAVANNA: out = {{CR_CERATOPS, 0.25f}, {CR_RUNNER, 0.2f}, {CR_SAUROPOD, 0.15f}, {CR_LIZARD, 0.15f}, {CR_PROTO, 0.1f}, {CR_BUTTERFLY, 0.15f}}; break;
    case BI_MARSH: out = {{CR_CROC, 0.2f}, {CR_DUCKBILL, 0.2f}, {CR_FROG, 0.2f}, {CR_DRAGONFLY, 0.25f}, {CR_BUTTERFLY, 0.1f}}; break;
    case BI_DESERT: out = {{CR_LIZARD, 0.45f}, {CR_SAILBACK, 0.35f}, {CR_RUNNER, 0.2f}}; break;
    case BI_TUNDRA: out = {{CR_MAMMOTH, 0.35f}, {CR_HOPPER, 0.2f}, {CR_IBEX, 0.1f}, {CR_RHINO, 0.15f}, {CR_FOX, 0.12f}, {CR_DEER, 0.1f}}; break;
    default: out = {{CR_IBEX, 0.35f}, {CR_RHINO, 0.2f}, {CR_MAMMOTH, 0.15f}, {CR_FOX, 0.2f}, {CR_HOPPER, 0.1f}}; break;  // mountains
  }
}
uint64_t runtimeSeed() {
  return (uint64_t)std::chrono::high_resolution_clock::now().time_since_epoch().count() ^ 0x5DEECE66Dull;
}

bool grazer(int t) {
  return t == CR_PROTO || t == CR_SAUROPOD || t == CR_HOPPER || t == CR_STEGO || t == CR_MAMMOTH || t == CR_RUNNER ||
         t == CR_CERATOPS || t == CR_IBEX || t == CR_DUCKBILL || t == CR_TURTLE || t == CR_RHINO || t == CR_DEER;
}
bool giant(int t) { return t == CR_SAUROPOD || t == CR_MAMMOTH; }
}  // namespace

const CreatureParams& creatureParams(int type) {
  static const std::vector<CreatureParams> P = buildParams();
  return P[type];
}

// ------------------------------------------------------------------ helpers
void Fauna::init(const ChunkManager* c, uint32_t worldSeed) {
  cm = c;
  seed = worldSeed;
  clear();
  rt = Rng(runtimeSeed());
}
void Fauna::clear() {
  animals.clear(); herds.clear(); siteVisits.clear(); birds.clear(); flocks.clear(); pteros.clear(); raptors.clear();
  splashes.clear();
  for (auto& v : inst) v.clear();
  accum = 0;
}

float Fauna::groundH(float x, float z) const { return cm->height(originX + x, originZ + z); }
float Fauna::waterH(float x, float z) const { return cm->waterLevelAt(originX + x, originZ + z); }

bool Fauna::validGround(int type, float x, float z, bool swim) const {
  const CreatureParams& p = creatureParams(type);
  double ax = originX + x, az = originZ + z;
  float h = cm->height(ax, az);
  float wl = cm->waterLevelAt(ax, az);
  if (swim) return wl - h >= minSwimDepth(type);
  if (h < WATER_LEVEL + p.minH) return false;
  if (p.minH >= 0 && wl > h + 0.25f) return false;  // land animals also avoid pond water
  if (shoreType(type) && h > WATER_LEVEL + 3.5f) return false;  // crabs and turtles stay by the sea
  if (1.0f - cm->normal(ax, az).y >= p.maxSlope) return false;
  if (!snowOk(type) && cm->material(ax, az, 1) > 0.5f) return false;
  if (giant(type)) {  // giants keep to open land
    float w[BI_COUNT];
    cm->biome(ax, az, w);
    float woods = (w[BI_FOREST] + w[BI_JUNGLE] + w[BI_CONIFER]) * cm->gen->forestMask(ax, az);
    if (woods > 0.3f) return false;
  }
  return true;
}

bool Fauna::inView(float x, float z, float maxDist) const {
  float dx = x - playerPos.x, dz = z - playerPos.z;
  float d = std::sqrt(dx * dx + dz * dz);
  if (d > maxDist) return false;
  if (d < 1e-3f) return true;
  float fl = std::sqrt(camFwd.x * camFwd.x + camFwd.z * camFwd.z);
  if (fl < 1e-3f) return true;
  return (dx * camFwd.x + dz * camFwd.z) / (d * fl) > 0.40f;
}

void Fauna::rebase(float dx, float dz) {
  vec3 d(dx, 0, dz);
  auto shift = [&](CreatureInstance& c) { c.x -= dx; c.z -= dz; };
  for (auto& a : animals) { a.pos -= d; a.target -= d; a.anchor -= d; shift(a.prev); }
  for (auto& h : herds) { h.center -= d; h.home -= d; }
  for (auto& b : birds) { b.pos -= d; shift(b.prev); }
  for (auto& f : flocks) { f.home -= d; f.target -= d; }
  for (auto& p : pteros) { p.center -= d; shift(p.prev); }
  for (auto& p : raptors) { p.center -= d; shift(p.prev); }
  playerPos -= d;
  originX += dx;
  originZ += dz;
}

// ------------------------------------------------------------------ spawning (runtime, not deterministic)
int Fauna::spawnHerdAt(int type, float x, float z, int count, bool swim) {
  const CreatureParams& P = creatureParams(type);
  Herd h;
  h.id = nextId++;
  h.type = type;
  h.swim = swim;
  h.center = vec3(x, 0, z);
  h.home = h.center;
  h.alive = true;
  h.timer = rt.range(10, 30);
  int hid = -1;
  for (size_t i = 0; i < herds.size(); i++)
    if (!herds[i].alive) { hid = (int)i; break; }
  if (hid < 0) { herds.push_back(h); hid = (int)herds.size() - 1; } else herds[hid] = h;
  float spread = schoolFish(type) ? 3.0f : P.wander * 0.5f;
  int made = 0;
  for (int k = 0; k < count; k++) {
    float px = x, pz = z;
    bool ok = false;
    for (int t = 0; t < 8 && !ok; t++) {
      float qx = x + rt.range(-spread, spread), qz = z + rt.range(-spread, spread);
      if (validGround(type, qx, qz, swim)) { px = qx; pz = qz; ok = true; }
    }
    if (!ok && !validGround(type, px, pz, swim)) continue;
    Animal a;
    a.type = type;
    a.swim = swim;
    a.rng = Rng(rt.next() * 2654435761ull + 17u);
    float g = groundH(px, pz), wl = waterH(px, pz);
    a.pos = vec3(px, g, pz);
    if (swim) {
      float top = wl - (type == CR_PLESIO ? 0.05f : 0.6f);
      // fish stay in the sunlit upper water (at most ~16 m down) even over the deep sea
      a.pos.y = type == CR_PLESIO ? top : type == CR_ICHTHYO ? std::max(g + 1.0f, wl - 1.0f) : clampf(std::max(lerpf(g, wl, a.rng.range(0.3f, 0.7f)), wl - 16.0f), g + 0.5f, top);
      a.anchor = vec3(a.rng.range(-3.0f, 3.0f), a.rng.range(-0.8f, 0.8f), a.rng.range(-3.0f, 3.0f));
      if (type == CR_ICHTHYO) a.dive = a.rng.range(1.0f, 12.0f);
    } else {
      a.anchor = a.pos;
    }
    if (P.flying) a.pos.y = std::max(g, wl) + a.rng.range(0.8f, 2.2f);
    a.yaw = a.rng.range(-PI, PI);
    a.target = a.pos;
    a.timer = a.rng.range(0.5f, 6.0f);
    a.scale = a.rng.range(P.scaleMin, P.scaleMax);
    a.tint = a.rng.uniform();
    a.herd = hid;
    a.phase = a.rng.range(0, 10);
    a.fade = 0;
    animals.push_back(a);
    made++;
  }
  if (!made) herds[hid].alive = false;
  return made;
}

// Keeps a living but uncrowded population around the player. Spawns happen out of sight when possible.
void Fauna::populate() {
  int landHerds = 0, sea = 0, nearSwim = 0;
  int perType[CR_COUNT] = {};
  for (const Herd& h : herds) {
    if (!h.alive) continue;
    float dx = h.center.x - playerPos.x, dz = h.center.z - playerPos.z;
    float d2 = dx * dx + dz * dz;
    if (nearSwimmer(h.type)) { if (d2 < 160.0f * 160.0f) nearSwim++; continue; }
    if (d2 > POP_RADIUS * POP_RADIUS) continue;
    perType[h.type]++;
    if (h.swim || h.type == CR_PLESIO) sea++;
    else landHerds++;
  }
  // fish schools, jellyfish swarms and ammonites: close by (they are small), whenever there is water around
  // (two species of reef fish, so neighbouring schools differ in colour and shape)
  if (nearSwim < 11) {
    float a = rt.range(0, 2 * PI), d = rt.range(22.0f, 110.0f);
    float x = playerPos.x + std::cos(a) * d, z = playerPos.z + std::sin(a) * d;
    float u = rt.uniform();
    int ft = u < 0.30f ? CR_FISH2 : u < 0.62f ? CR_FISH : u < 0.82f ? CR_JELLY : CR_AMMONITE;
    if (!(d < 45.0f && inView(x, z, 1e9f)) && validGround(ft, x, z, true)) {
      const CreatureParams& P = creatureParams(ft);
      spawnHerdAt(ft, x, z, rt.irange(P.groupMin, P.groupMax), true);
    }
  }
  for (int attempt = 0; attempt < 8; attempt++) {
    float a = rt.range(0, 2 * PI), d = rt.range(100.0f, 330.0f);
    float x = playerPos.x + std::cos(a) * d, z = playerPos.z + std::sin(a) * d;
    if (d < 200.0f && inView(x, z, 1e9f)) continue;  // do not pop up in front of the player
    double ax = originX + x, az = originZ + z;
    float g = groundH(x, z), wl = waterH(x, z), depth = wl - g;
    std::vector<SpawnRow> rows;
    bool swim = false;
    if (depth > 1.4f) {
      if (sea >= 9) continue;
      float cont = cm->gen->continent(ax, az);
      rows.push_back({CR_TURTLE, depth < 20.0f ? 0.4f : 0.05f});
      if (depth > 5.0f) rows.push_back({CR_BIGFISH, depth < 60.0f ? 0.5f : 0.25f});
      if (depth > 8.0f && cont < -0.02f) rows.push_back({CR_PLESIO, 0.6f});
      if (depth > 4.0f) rows.push_back({CR_ICHTHYO, depth > 12.0f ? 0.8f : 0.4f});
      swim = true;
    } else {
      if (landHerds >= 30) continue;
      float sand = cm->material(ax, az, 2);
      bool shore = depth < 0.3f && g < WATER_LEVEL + 3.0f && sand > 0.4f && cm->gen->continent(ax, az) < 0.1f;
      if (shore) {
        rows = {{CR_CRAB, 0.6f}, {CR_TURTLE, 0.25f}, {CR_CROC, 0.15f}};
      } else {
        float w[BI_COUNT];
        cm->biome(ax, az, w);
        std::vector<SpawnRow> tab;
        for (int b = 0; b < BI_COUNT; b++) {
          if (w[b] < 0.02f) continue;
          landTable(b, tab);
          for (auto& t : tab)
            if (!(t.type == CR_BUTTERFLY && nightLevel > 0.5f)) rows.push_back({t.type, t.w * w[b]});
        }
      }
    }
    float tot = 0;
    for (auto& r : rows) tot += r.w;
    if (tot <= 0) continue;
    float pick = rt.uniform() * tot;
    int type = rows.back().type;
    for (auto& r : rows) { if (pick < r.w) { type = r.type; break; } pick -= r.w; }
    if (perType[type] >= 4) continue;                                          // variety over crowds
    if ((type == CR_SAUROPOD || type == CR_MAMMOTH || type == CR_PLESIO) && rt.uniform() < 0.4f) continue;  // giants are rarer
    if (!validGround(type, x, z, swim)) continue;
    const CreatureParams& P = creatureParams(type);
    if (spawnHerdAt(type, x, z, rt.irange(P.groupMin, std::max(P.groupMin, P.groupMax)), swim) > 0) {
      perType[type]++;
      if (swim) sea++; else landHerds++;
    }
  }
}

// Small life close by (lizards, frogs, dragonflies, crabs, little dinosaurs): a few groups within ~170 m,
// so walking around one keeps meeting something, without herds of big animals everywhere.
namespace {
bool smallLife(int t) {
  return t == CR_COMPY || t == CR_LIZARD || t == CR_FROG || t == CR_DRAGONFLY || t == CR_CRAB || t == CR_HOPPER ||
         t == CR_FOX || t == CR_BUTTERFLY;
}
}  // namespace
void Fauna::populateSmall() {
  int small = 0;
  for (const Herd& h : herds) {
    if (!h.alive || !smallLife(h.type)) continue;
    float dx = h.center.x - playerPos.x, dz = h.center.z - playerPos.z;
    if (dx * dx + dz * dz < 170.0f * 170.0f) small++;
  }
  if (small >= 16) return;
  float a = rt.range(0, 2 * PI), d = rt.range(35.0f, 150.0f);
  float x = playerPos.x + std::cos(a) * d, z = playerPos.z + std::sin(a) * d;
  if (d < 90.0f && inView(x, z, 1e9f)) return;
  double ax = originX + x, az = originZ + z;
  float g = groundH(x, z), depth = waterH(x, z) - g;
  if (depth > 0.3f) return;
  std::vector<SpawnRow> rows, tab;
  float sand = cm->material(ax, az, 2);
  if (g < WATER_LEVEL + 3.0f && sand > 0.4f && cm->gen->continent(ax, az) < 0.1f) rows.push_back({CR_CRAB, 1.0f});
  float w[BI_COUNT];
  cm->biome(ax, az, w);
  for (int b = 0; b < BI_COUNT; b++) {
    if (w[b] < 0.02f) continue;
    landTable(b, tab);
    for (auto& t : tab)
      if (smallLife(t.type) && !(t.type == CR_BUTTERFLY && nightLevel > 0.5f)) rows.push_back({t.type, t.w * w[b]});
  }
  float tot = 0;
  for (auto& r : rows) tot += r.w;
  if (tot <= 0) return;
  float pick = rt.uniform() * tot;
  int type = rows.back().type;
  for (auto& r : rows) { if (pick < r.w) { type = r.type; break; } pick -= r.w; }
  if (!validGround(type, x, z, false)) return;
  const CreatureParams& P = creatureParams(type);
  spawnHerdAt(type, x, z, rt.irange(P.groupMin, std::max(P.groupMin, P.groupMax)), false);
}

// Structures suggest animals (a pond attracts drinkers, a carcass scavengers...). The engine decides at
// runtime whether they are there when the player comes by.
void Fauna::spawnSiteAnimals() {
  double px = originX + playerPos.x, pz = originZ + playerPos.z;
  for (const auto& kv : cm->chunks) {
    const Chunk& c = kv.second;
    if (!c.cpu || c.cpu->siteSpawns.empty()) continue;
    double dx = c.cpu->ox + CHUNK_SIZE * 0.5 - px, dz = c.cpu->oz + CHUNK_SIZE * 0.5 - pz;
    double d2 = dx * dx + dz * dz;
    if (d2 > 300.0 * 300.0 || d2 < 120.0 * 120.0) continue;
    auto it = siteVisits.find(kv.first);
    if (it != siteVisits.end() && clock - it->second < 240.0f) continue;
    siteVisits[kv.first] = clock;
    for (const StructSpawn& ss : c.cpu->siteSpawns) {
      if (ss.creature == CR_BIRD || ss.creature == CR_PTERO || rt.uniform() > 0.7f) continue;
      float x = (float)(c.cpu->ox + ss.x - originX), z = (float)(c.cpu->oz + ss.z - originZ);
      spawnHerdAt(ss.creature, x, z, ss.count, false);
    }
  }
}

// ------------------------------------------------------------------ ground creatures
void Fauna::updateAnimal(Animal& a, float dt) {
  const CreatureParams& p = creatureParams(a.type);
  Herd& h = herds[a.herd];
  a.avoidTimer -= dt;
  a.fade = std::min(1.0f, a.fade + dt / 1.5f);
  float dx = a.pos.x - playerPos.x, dz = a.pos.z - playerPos.z;
  float d = std::sqrt(dx * dx + dz * dz);
  if (p.flee > 0 && d < p.flee * (a.state == 2 ? 1.6f : 1.0f)) {
    if (a.state != 2) { a.timer = a.rng.range(2.0f, 4.0f); fleeEvents++; }
    else a.timer = std::max(a.timer, 1.0f);
    a.state = 2;
    if (a.avoidTimer <= 0) {
      float inv = 1.0f / std::max(d, 0.1f);
      vec3 away(dx * inv, 0, dz * inv);
      if (a.type == CR_CROC || a.type == CR_FROG || a.type == CR_CRAB || a.type == CR_TURTLE) {  // head for the water
        float best = 1e9f;
        for (int k = 0; k < 8; k++) {
          float an = k * PI / 4;
          vec3 dd(std::cos(an), 0, std::sin(an));
          if (dot(dd, away) < -0.2f) continue;
          float hh = groundH(a.pos.x + dd.x * 12, a.pos.z + dd.z * 12);
          if (hh < best) { best = hh; away = dd; }
        }
      }
      float jit = std::sin(a.phase * 0.1f + a.tint * 10.0f) * 0.6f;
      float cx = away.x * std::cos(jit) - away.z * std::sin(jit), cz = away.x * std::sin(jit) + away.z * std::cos(jit);
      a.target = a.pos + vec3(cx, 0, cz) * 25.0f;
    }
    a.grazing = false;
  }
  float desired = 0;
  switch (a.state) {
    case 0:
      a.timer -= dt;
      if (a.timer <= 0) {
        for (int t = 0; t < 6; t++) {
          float tx = h.center.x + a.rng.range(-p.wander, p.wander), tz = h.center.z + a.rng.range(-p.wander, p.wander);
          if (validGround(a.type, tx, tz)) { a.target = vec3(tx, 0, tz); a.state = 1; break; }
        }
        a.timer = a.state == 1 ? 25.0f : a.rng.range(1.0f, 3.0f);
      }
      break;
    case 1: {
      desired = p.walk;
      if (a.type == CR_LIZARD) desired = (std::fmod(a.timer, 1.6f) < 0.6f) ? p.walk * 3.0f : 0.0f;  // darting
      float tx = a.target.x - a.pos.x, tz = a.target.z - a.pos.z;
      a.timer -= dt;
      if (tx * tx + tz * tz < 1.0f || a.timer <= 0) {
        a.state = 0;
        float idleMin = (a.type == CR_CROC) ? 12.0f : (a.type == CR_FROG ? 3.0f : 2.0f);
        float idleMax = (a.type == CR_CROC) ? 35.0f : 9.0f;
        a.timer = a.rng.range(idleMin, idleMax);
        a.grazing = grazer(a.type) && a.rng.uniform() < 0.65f;
      }
      break;
    }
    case 2:
      desired = p.run;
      a.timer -= dt;
      if (a.timer <= 0 && d > p.flee * 1.5f) {
        a.state = 0;
        a.timer = a.rng.range(1.0f, 4.0f);
        h.center = a.pos;
      }
      break;
  }
  // frogs move by hops only
  if (a.type == CR_FROG) {
    if (a.lift <= 0.0f && desired > 0) { a.liftV = a.state == 2 ? 3.0f : 2.2f; a.lift = 0.001f; }
    if (a.lift > 0) {
      a.liftV -= 14.0f * dt;
      a.lift += a.liftV * dt;
      if (a.lift <= 0) { a.lift = 0; a.liftV = 0; }
    }
    desired = a.lift > 0 ? (a.state == 2 ? p.run : p.walk) * 1.5f : 0.0f;
  }
  float tx = a.target.x - a.pos.x, tz = a.target.z - a.pos.z;
  if (a.state != 0 && tx * tx + tz * tz > 0.01f) {
    float want = std::atan2(tz, tx);
    float diff = wrapAngle(want - a.yaw);
    float maxTurn = p.turn * dt * (a.state == 2 ? 1.6f : 1.0f);
    a.yaw = wrapAngle(a.yaw + clampf(diff, -maxTurn, maxTurn));
    if (std::fabs(diff) > 1.2f) desired *= 0.4f;
  }
  a.speed += (desired - a.speed) * std::min(1.0f, dt * (a.state == 2 ? 4.0f : 2.0f));
  vec3 fwd(std::cos(a.yaw), 0, std::sin(a.yaw));
  vec3 np = a.pos + fwd * (a.speed * dt);
  if (a.speed > 0.01f) {
    if (validGround(a.type, np.x + fwd.x * 0.8f * a.scale, np.z + fwd.z * 0.8f * a.scale)) {
      a.pos = np;
    } else if (a.avoidTimer > 0) {
      a.speed *= 0.9f;
    } else {
      static const float offs[] = {0.5f, 1.0f, 1.5f, 2.1f, 2.7f, 3.14f};
      float sgn = a.rng.uniform() < 0.5f ? 1.0f : -1.0f;
      float probe = 1.0f + 1.2f * a.scale * (giant(a.type) ? 3.0f : 1.0f);
      bool done = false;
      for (float o : offs) {
        for (int side = 0; side < 2 && !done; side++) {
          float yy = a.yaw + o * (side ? -sgn : sgn);
          vec3 dd(std::cos(yy), 0, std::sin(yy));
          if (validGround(a.type, a.pos.x + dd.x * probe, a.pos.z + dd.z * probe)) {
            a.target = a.pos + dd * a.rng.range(6.0f, 14.0f);
            done = true;
          }
        }
        if (done) break;
      }
      a.avoidTimer = 1.2f;
      a.speed *= 0.5f;
      if (a.state == 0) { a.state = 1; a.timer = 25.0f; }
    }
  }
  if (!giant(a.type) && a.type != CR_CROC) {
    double ax = originX + a.pos.x, az = originZ + a.pos.z;
    vec3 before = a.pos;
    cm->resolveCollision(ax, az, groundH(a.pos.x, a.pos.z), 1.0f * a.scale, 0.25f * a.scale);
    a.pos.x = (float)(ax - originX);
    a.pos.z = (float)(az - originZ);
    if (!validGround(a.type, a.pos.x, a.pos.z)) a.pos = before;
  }
  float g = groundH(a.pos.x, a.pos.z);
  float wl = waterH(a.pos.x, a.pos.z);
  a.pos.y = g;
  if ((a.type == CR_CROC || a.type == CR_FROG || a.type == CR_TURTLE) && wl > g + 0.2f)
    a.pos.y = std::max(g, wl - (a.type == CR_FROG ? 0.05f : (a.type == CR_TURTLE ? 0.8f : 0.35f)));  // swim at the surface
  float L = (giant(a.type) ? 3.0f : 0.5f) * a.scale;
  float hf = groundH(a.pos.x + fwd.x * L, a.pos.z + fwd.z * L);
  float hb = groundH(a.pos.x - fwd.x * L, a.pos.z - fwd.z * L);
  float targetPitch = std::atan2(hf - hb, 2 * L) * (a.type == CR_COMPY || a.type == CR_RUNNER ? 0.4f : 0.8f);
  if (a.pos.y > g + 0.1f) targetPitch = 0;
  a.pitch += (targetPitch - a.pitch) * std::min(1.0f, dt * 4.0f);
  a.phase += dt * (a.speed * p.strideK / std::max(a.scale, 0.3f));
  a.headTarget = (a.state == 0 && a.grazing) ? 0.6f : 0.0f;
  if (a.type == CR_SAUROPOD && a.state == 0 && !a.grazing) a.headTarget = -0.1f + 0.1f * std::sin(a.timer);
  a.head += (a.headTarget - a.head) * std::min(1.0f, dt * 2.0f);
  if (a.type == CR_HOPPER) a.lift = std::fabs(std::sin(a.phase * 0.5f)) * std::min(a.speed / 2.0f, 1.0f) * 0.22f * a.scale;
}

// open-water swimmers: fish schools, plesiosaurs, swimming turtles
void Fauna::updateSwimmer(Animal& a, float dt) {
  const CreatureParams& p = creatureParams(a.type);
  Herd& h = herds[a.herd];
  a.fade = std::min(1.0f, a.fade + dt / 1.5f);
  vec3 eyeP = playerPos + vec3(0, 1.0f, 0);
  vec3 rel = a.pos - eyeP;
  float d = length(rel);
  a.timer -= dt;
  if (p.flee > 0 && d < p.flee && a.state != 2) {
    a.state = 2;
    a.timer = a.rng.range(1.5f, 3.0f);
    vec3 away = rel / std::max(d, 0.1f);
    a.target = a.pos + vec3(away.x, away.y * 0.3f, away.z) * 12.0f;
    if (schoolFish(a.type)) h.center = h.center + vec3(away.x, 0, away.z) * 8.0f;  // the whole school shies away
  }
  if (a.state == 2 && a.timer <= 0) a.state = 1;
  float g = groundH(a.pos.x, a.pos.z), wl = waterH(a.pos.x, a.pos.z);
  vec3 goal;
  float desired;
  if (schoolFish(a.type)) {
    // each fish circles its slot around the school centre
    float ang = a.phase * 0.02f;
    vec3 off(a.anchor.x * std::cos(ang) - a.anchor.z * std::sin(ang), a.anchor.y, a.anchor.x * std::sin(ang) + a.anchor.z * std::cos(ang));
    goal = h.center + off;
    float gg = groundH(goal.x, goal.z), gw = waterH(goal.x, goal.z);
    goal.y = clampf(std::max(lerpf(gg, gw, 0.5f), gw - 12.0f) + off.y, gg + 0.5f, gw - 0.5f);
    desired = a.state == 2 ? p.run : clampf(length(goal - a.pos) * 0.8f, 0.3f, p.walk * 1.8f);
    if (a.state == 2) goal = a.target;
  } else {
    if (a.state != 2 && (a.timer <= 0 || length(vec3(a.target.x - a.pos.x, 0, a.target.z - a.pos.z)) < 3.0f)) {
      a.state = 1;
      a.timer = a.rng.range(15.0f, 40.0f);
      for (int t = 0; t < 8; t++) {
        float tx = h.center.x + a.rng.range(-p.wander, p.wander), tz = h.center.z + a.rng.range(-p.wander, p.wander);
        if (validGround(a.type, tx, tz, true)) { a.target = vec3(tx, 0, tz); break; }
      }
      if (a.type == CR_PLESIO) a.dive = a.rng.uniform() < 0.3f ? a.rng.range(6.0f, 14.0f) : 0.0f;
    }
    goal = a.target;
    desired = a.state == 2 ? p.run : p.walk;
    if (a.type == CR_PLESIO) {
      a.dive -= dt;
      goal.y = a.dive > 0 ? std::max(g + 1.5f, wl - 3.5f) : wl - 0.05f;
    } else if (a.type == CR_BIGFISH) {
      goal.y = clampf(std::max(lerpf(g, wl, 0.35f), wl - 18.0f), g + 1.0f, wl - 1.5f);  // cruises low over the floor
    } else if (a.type == CR_AMMONITE) {
      goal.y = clampf(std::max(lerpf(g, wl, 0.4f), wl - 12.0f) + a.anchor.y, g + 1.0f, wl - 1.2f);
    } else if (a.type == CR_JELLY) {
      goal.y = clampf(wl - 1.5f - (a.anchor.y + 0.8f) * 4.0f, g + 1.0f, wl - 0.8f);  // a layer 1.5-8 m down
      goal.x = a.target.x + a.anchor.x;
      goal.z = a.target.z + a.anchor.z;
    } else if (a.type == CR_ICHTHYO) {
      goal.y = clampf(wl - 0.75f + a.anchor.y * 0.4f, g + 1.0f, wl - 0.45f);  // the dorsal fin cuts the surface
      if (a.dive < 3.0f) desired = p.run;  // speeding up before a leap
    } else {
      goal.y = clampf(wl - 1.2f, g + 0.6f, wl - 0.5f);
    }
  }
  vec3 to = goal - a.pos;
  float hd = std::sqrt(to.x * to.x + to.z * to.z);
  if (hd > 0.05f) {
    float want = std::atan2(to.z, to.x);
    float diff = wrapAngle(want - a.yaw);
    float maxTurn = p.turn * dt * (a.state == 2 ? 2.0f : 1.0f);
    a.yaw = wrapAngle(a.yaw + clampf(diff, -maxTurn, maxTurn));
    if (std::fabs(diff) > 1.4f) desired *= 0.5f;
  }
  a.speed += (desired - a.speed) * std::min(1.0f, dt * 2.0f);
  vec3 fwd(std::cos(a.yaw), 0, std::sin(a.yaw));
  vec3 np = a.pos + fwd * (a.speed * dt);
  if (validGround(a.type, np.x + fwd.x * 0.6f, np.z + fwd.z * 0.6f, true)) {
    a.pos.x = np.x;
    a.pos.z = np.z;
  } else {
    a.yaw = wrapAngle(a.yaw + a.rng.range(1.2f, 2.4f));  // shallow ahead: turn back to open water
    a.target = h.center;
    a.speed *= 0.5f;
  }
  g = groundH(a.pos.x, a.pos.z);
  wl = waterH(a.pos.x, a.pos.z);
  if (a.type == CR_ICHTHYO && !a.airborne) {  // porpoising: leaps clear of the water now and then
    a.dive -= dt;
    if (a.dive <= 0 && a.pos.y > wl - 1.3f && a.speed > 4.0f && wl - g > 4.0f) {
      a.airborne = true;
      a.leapV = a.rng.range(6.5f, 8.0f);  // clears the water by ~1.5-2.5 m
      a.dive = a.rng.range(4.0f, 16.0f);
      splashes.push_back(vec3(a.pos.x, wl, a.pos.z));
    }
  }
  if (a.airborne) {  // ballistic arc out of the water and back in, nose following the flight path
    a.leapV -= 9.8f * dt;
    a.pos.y += a.leapV * dt;
    a.pitch = clampf(std::atan2(a.leapV, std::max(a.speed, 1.0f)), -1.0f, 1.0f);
    if (a.leapV < 0.0f && a.pos.y < wl - 0.8f) {
      a.airborne = false;
      splashes.push_back(vec3(a.pos.x, wl, a.pos.z));
    }
  } else {
    float vy = clampf(goal.y - a.pos.y, -1.0f, 1.0f) * (a.type == CR_PLESIO ? 0.6f : a.type == CR_JELLY ? 0.25f : 1.2f);
    a.pos.y += vy * dt;
    float top = a.type == CR_PLESIO ? wl - 0.05f : wl - 0.4f;
    a.pos.y = clampf(a.pos.y, std::min(g + 0.4f, top), top);
    float pt = a.type == CR_JELLY ? 0.0f : clampf(vy * 0.35f, -0.5f, 0.5f);  // jellyfish stay upright
    a.pitch += (pt - a.pitch) * std::min(1.0f, dt * 3.0f);
  }
  float stroke = fishBody(a.type) ? 9.0f : a.type == CR_ICHTHYO ? 2.4f : 1.4f;
  if (a.type == CR_JELLY) a.phase += dt * 4.0f;  // the bell pulses at its own pace
  else a.phase += dt * (0.6f + a.speed) * stroke / std::max(a.scale, 0.3f) * (fishBody(a.type) ? 0.12f : 1.0f);
  a.headTarget = a.type == CR_PLESIO ? -0.35f + 0.15f * std::sin(a.phase * 0.15f) : 0.0f;
  a.head += (a.headTarget - a.head) * std::min(1.0f, dt * 1.5f);
}

// dragonflies: hover and dart around their home spot, low over water and reeds
void Fauna::updateFlyer(Animal& a, float dt) {
  const CreatureParams& p = creatureParams(a.type);
  a.fade = std::min(1.0f, a.fade + dt / 1.5f);
  float dx = a.pos.x - playerPos.x, dz = a.pos.z - playerPos.z;
  float d = std::sqrt(dx * dx + dz * dz);
  a.timer -= dt;
  if (d < p.flee && a.state != 2) {
    a.state = 2;
    a.timer = 1.0f;
    float inv = 1.0f / std::max(d, 0.1f);
    a.target = a.pos + vec3(dx * inv, 0.3f, dz * inv) * 6.0f;
  }
  if (a.timer <= 0) {
    a.state = a.state == 1 ? 0 : 1;  // alternate hover / dart
    a.timer = a.state == 1 ? a.rng.range(0.4f, 1.2f) : a.rng.range(0.6f, 2.5f);
    if (a.state == 1) {
      float tx = a.anchor.x + a.rng.range(-p.wander, p.wander), tz = a.anchor.z + a.rng.range(-p.wander, p.wander);
      float base = std::max(groundH(tx, tz), waterH(tx, tz));
      a.target = vec3(tx, base + a.rng.range(0.5f, 2.5f), tz);
    } else {
      a.target = a.pos;
    }
  }
  vec3 to = a.target - a.pos;
  float dist = length(to);
  float sp = (a.state == 0) ? 0.0f : (a.state == 2 ? p.run : p.walk);
  vec3 vel = dist > 0.05f ? to / dist * std::min(sp, dist * 4.0f) : vec3(0);
  a.pos += vel * dt;
  // tiny hover jitter
  a.pos.y += std::sin(a.phase * 0.07f) * 0.004f;
  float base = std::max(groundH(a.pos.x, a.pos.z), waterH(a.pos.x, a.pos.z));
  a.pos.y = clampf(a.pos.y, base + 0.3f, base + 4.0f);
  if (length(vec3(vel.x, 0, vel.z)) > 0.2f) {
    float want = std::atan2(vel.z, vel.x);
    a.yaw = wrapAngle(a.yaw + clampf(wrapAngle(want - a.yaw), -p.turn * dt, p.turn * dt));
  }
  a.speed = length(vel);
  a.phase += dt * (a.type == CR_BUTTERFLY ? 13.0f : 70.0f);  // lazy wing beats / a dragonfly's buzz
  a.pitch = 0;
}

// ------------------------------------------------------------------ birds and pterosaurs (one flock / ptero per 1 km region, deterministic)
// Bird flocks and soaring pterosaurs are spawned at runtime around the player (several flocks by day,
// pterosaurs favour coasts and highlands) and forgotten when far away.
void Fauna::manageFlocks() {
  double px = originX + playerPos.x, pz = originZ + playerPos.z;
  bool removed = false;
  for (auto& f : flocks) {
    float dx = f.home.x - playerPos.x, dz = f.home.z - playerPos.z;
    if (f.alive && dx * dx + dz * dz > 1300.0f * 1300.0f) { f.alive = false; removed = true; }
  }
  pteros.erase(std::remove_if(pteros.begin(), pteros.end(), [&](const Ptero& p) {
    float dx = p.center.x - playerPos.x, dz = p.center.z - playerPos.z;
    return dx * dx + dz * dz > 1300.0f * 1300.0f;
  }), pteros.end());
  raptors.erase(std::remove_if(raptors.begin(), raptors.end(), [&](const Ptero& p) {
    float dx = p.center.x - playerPos.x, dz = p.center.z - playerPos.z;
    return dx * dx + dz * dz > 1500.0f * 1500.0f;
  }), raptors.end());
  if (removed) {
    birds.erase(std::remove_if(birds.begin(), birds.end(), [&](const Bird& b) { return !flocks[b.flock].alive; }), birds.end());
    std::vector<int> remap(flocks.size(), -1);
    std::vector<Flock> nf;
    for (size_t i = 0; i < flocks.size(); i++)
      if (flocks[i].alive) { remap[i] = (int)nf.size(); nf.push_back(flocks[i]); }
    flocks.swap(nf);
    for (auto& b : birds) b.flock = remap[b.flock];
  }
  // by day: six or seven flocks (some of them high and far, some passing close), a few big birds soaring on
  // thermals, and seabirds wheeling over the coast; at night a single flock
  int alive = 0, soaring = 0, sea = 0;
  for (auto& f : flocks) {
    if (!f.alive) continue;
    if (f.sea) sea++;
    else if (f.soar) soaring++;
    else alive++;
  }
  bool dayTime = nightLevel < 0.5f;
  int wantFlocks = dayTime ? 9 : 1, wantSoar = dayTime ? 3 : 0;
  bool soar = soaring < wantSoar && (alive >= wantFlocks || rt.uniform() < 0.4f);
  if ((alive < wantFlocks || soar) && rt.uniform() < 0.35f) {
    bool high = !soar && rt.uniform() < 0.25f, near = !soar && !high && rt.uniform() < 0.35f;
    float a = rt.range(0, 2 * PI);
    float d = soar ? rt.range(150.0f, 450.0f) : high ? rt.range(300.0f, 800.0f) : near ? rt.range(90.0f, 220.0f) : rt.range(220.0f, 600.0f);
    Flock f;
    f.region = nextId++;
    f.rng = Rng(rt.next() + 777u);
    f.home = vec3(playerPos.x + std::cos(a) * d, 0, playerPos.z + std::sin(a) * d);
    f.soar = soar;
    f.altitude = soar ? f.rng.range(70, 140) : high ? f.rng.range(90, 160) : near ? f.rng.range(18, 35) : f.rng.range(30, 60);
    f.radius = f.rng.range(35, 70);
    f.dir = f.rng.uniform() < 0.5f ? -1.0f : 1.0f;
    f.target = f.home;
    f.target.y = std::max(groundH(f.home.x, f.home.z), WATER_LEVEL) + f.altitude;
    f.timer = f.rng.range(5, 20);
    f.alive = true;
    int idx = (int)flocks.size();
    flocks.push_back(f);
    int n = soar ? f.rng.irange(1, 3) : high ? f.rng.irange(8, 16) : near ? f.rng.irange(6, 12) : f.rng.irange(14, 26);
    for (int k = 0; k < n; k++) {
      Bird b;
      b.flock = idx;
      float spread = soar ? f.radius : 15.0f;
      b.pos = f.target + vec3(f.rng.range(-spread, spread), f.rng.range(-5, 5), f.rng.range(-spread, spread));
      b.vel = vec3(f.rng.range(-1, 1), 0, f.rng.range(-1, 1)) * 8.0f;
      b.phase = f.rng.range(0, 10);
      b.scale = soar ? f.rng.range(2.3f, 2.9f) : f.rng.range(1.4f, 1.9f);
      b.tint = f.rng.uniform();
      birds.push_back(b);
    }
  }
  // seabirds: small groups wheeling low over the beaches and the water just off the coast
  int wantSea = dayTime ? 5 : 0;
  if (sea < wantSea && rt.uniform() < 0.3f) {
    for (int attempt = 0; attempt < 6; attempt++) {
      float a = rt.range(0, 2 * PI), d = rt.range(60.0f, 380.0f);
      float x = playerPos.x + std::cos(a) * d, z = playerPos.z + std::sin(a) * d;
      double ax = originX + x, az = originZ + z;
      float cont = cm->gen->continent(ax, az);
      if (cont > 0.06f || cont < -0.08f) continue;  // the coastal strip, on either side of the shore
      Flock f;
      f.region = nextId++;
      f.rng = Rng(rt.next() + 31337u);
      f.home = vec3(x, 0, z);
      f.soar = true;
      f.sea = true;
      f.altitude = f.rng.range(9, 26);
      f.radius = f.rng.range(20, 55);
      f.dir = f.rng.uniform() < 0.5f ? -1.0f : 1.0f;
      f.target = vec3(x, std::max(groundH(x, z), WATER_LEVEL) + f.altitude, z);
      f.timer = f.rng.range(5, 15);
      f.alive = true;
      int idx = (int)flocks.size();
      flocks.push_back(f);
      int n = f.rng.irange(3, 7);
      for (int k = 0; k < n; k++) {
        Bird b;
        b.flock = idx;
        b.type = CR_GULL;
        b.pos = f.target + vec3(f.rng.range(-f.radius, f.radius), f.rng.range(-4, 4), f.rng.range(-f.radius, f.radius));
        b.vel = vec3(f.rng.range(-1, 1), 0, f.rng.range(-1, 1)) * 8.0f;
        b.phase = f.rng.range(0, 10);
        b.scale = f.rng.range(1.0f, 1.25f);
        b.tint = f.rng.uniform();
        birds.push_back(b);
      }
      break;
    }
  }
  // pterosaurs: more of them over coasts and the mountains
  float w[BI_COUNT];
  cm->biome(px, pz, w);
  float cont = cm->gen->continent(px, pz);
  bool coast = cont < 0.12f;
  // birds of prey soar over the highlands (and over the buttes and mesas of the dry lands), riding thermals
  // high above the slopes
  float relief = groundH(px, pz) - WATER_LEVEL;
  int wantR = (w[BI_MOUNTAIN] > 0.3f || relief > 160.0f) ? 2 : ((w[BI_SAVANNA] + w[BI_DESERT] > 0.5f || relief > 70.0f) ? 1 : 0);
  if ((int)raptors.size() < wantR && rt.uniform() < 0.25f) {
    float a = rt.range(0, 2 * PI), d = rt.range(150.0f, 700.0f);
    Ptero p;
    p.region = nextId++;
    p.rng = Rng(rt.next() + 4242u);
    p.center = vec3(playerPos.x + std::cos(a) * d, 0, playerPos.z + std::sin(a) * d);
    p.radius = p.rng.range(35, 110);
    p.height = p.rng.range(60, 260);
    p.angle = p.rng.range(0, 2 * PI);
    p.speed = p.rng.range(10, 14);
    p.scale = p.rng.range(0.9f, 1.3f);
    p.dir = p.rng.uniform() < 0.5f ? -1.0f : 1.0f;
    raptors.push_back(p);
  }
  int want = 1 + (coast ? 1 : 0) + (w[BI_MOUNTAIN] > 0.4f ? 1 : 0);
  if ((int)pteros.size() < want && rt.uniform() < 0.2f) {
    float a = rt.range(0, 2 * PI), d = rt.range(250.0f, 600.0f);
    Ptero p;
    p.region = nextId++;
    p.rng = Rng(rt.next() + 999u);
    p.center = vec3(playerPos.x + std::cos(a) * d, 0, playerPos.z + std::sin(a) * d);
    p.radius = p.rng.range(40, 90);
    p.height = coast ? p.rng.range(25, 55) : p.rng.range(70, 120);
    p.angle = p.rng.range(0, 2 * PI);
    p.speed = p.rng.range(9, 13);
    p.scale = p.rng.range(0.8f, 1.2f) * (w[BI_MOUNTAIN] > 0.4f ? 1.4f : 1.0f);
    p.dir = p.rng.uniform() < 0.5f ? -1.0f : 1.0f;
    pteros.push_back(p);
  }
}

void Fauna::updateBirds(float dt) {
  for (auto& f : flocks) {
    f.timer -= dt;
    if (f.timer <= 0) {
      float a = f.rng.range(0, 2 * PI), rr = f.sea ? f.rng.range(10, 120) : f.rng.range(40, 420);
      float tx = f.home.x + std::cos(a) * rr, tz = f.home.z + std::sin(a) * rr;
      f.target = vec3(tx, std::max(groundH(tx, tz), WATER_LEVEL) + f.altitude, tz);
      f.timer = f.rng.range(8, 25);
    }
  }
  for (size_t i = 0; i < birds.size(); i++) {
    Bird& b = birds[i];
    Flock& fl = flocks[b.flock];
    if (fl.soar) {  // circle on a thermal: mostly gliding, banked
      vec3 rel = b.pos - fl.target;
      float rl = std::sqrt(rel.x * rel.x + rel.z * rel.z) + 0.01f;
      vec3 tang = vec3(-rel.z, 0, rel.x) * (fl.dir / rl);
      vec3 radial = vec3(rel.x, 0, rel.z) * (clampf(fl.radius - rl, -6.0f, 6.0f) * 0.25f / rl);
      vec3 desired = tang * 10.0f + radial + vec3(0, clampf(fl.target.y - b.pos.y, -3.0f, 3.0f) * 0.4f, 0);
      vec3 acc = (desired - b.vel) * 0.8f;
      b.vel += acc * dt;
      b.pos += b.vel * dt;
      float gNow = std::max(groundH(b.pos.x, b.pos.z), WATER_LEVEL);
      if (b.pos.y < gNow + (fl.sea ? 5.0f : 20.0f)) b.vel.y = std::max(b.vel.y, 2.0f);
      b.glideTimer -= dt;
      if (b.glideTimer <= 0) {
        b.glideTimer = fl.rng.range(fl.sea ? 1.5f : 3.0f, fl.sea ? 5.0f : 9.0f);
        b.flap = fl.rng.uniform() < (fl.sea ? 0.4f : 0.15f) ? 1.0f : 0.0f;
      }
      b.phase += dt * (b.flap > 0.5f ? 9.0f : 1.5f);
      vec3 fwd = normalize(b.vel);
      float bank = clampf((-rel.x * -fwd.z - rel.z * fwd.x) / rl * 0.45f, -0.6f, 0.6f);  // lean into the turn
      b.roll += (bank - b.roll) * std::min(1.0f, dt * 2.0f);
      continue;
    }
    vec3 sep, ali, coh;
    int n = 0;
    for (size_t j = 0; j < birds.size(); j++) {
      if (i == j || birds[j].flock != b.flock) continue;
      vec3 d = birds[j].pos - b.pos;
      float l2 = dot(d, d);
      if (l2 > 400.0f) continue;
      n++;
      ali += birds[j].vel;
      coh += birds[j].pos;
      if (l2 < 9.0f) sep -= d / (l2 + 0.1f);
    }
    vec3 acc;
    if (n > 0) acc += (ali / (float)n - b.vel) * 0.8f + (coh / (float)n - b.pos) * 0.25f + sep * 6.0f;
    Flock& f = flocks[b.flock];
    acc += normalize(f.target - b.pos) * 3.0f;
    float ground = std::max(groundH(b.pos.x, b.pos.z), WATER_LEVEL);
    ground = std::max(ground, groundH(b.pos.x + b.vel.x * 1.5f, b.pos.z + b.vel.z * 1.5f));
    ground = std::max(ground, groundH(b.pos.x + b.vel.x * 3.0f, b.pos.z + b.vel.z * 3.0f));
    bool low = b.pos.y < ground + 15.0f;
    if (low) acc.y += (ground + 15.0f - b.pos.y) * 2.0f;
    b.vel += acc * dt;
    float sp = length(b.vel);
    if (sp > 16.0f) b.vel = b.vel * (16.0f / sp);
    if (sp < 8.0f) b.vel = normalize(b.vel + vec3(0.01f, 0, 0)) * 8.0f;
    b.vel.y = clampf(b.vel.y, -5.0f, low ? 12.0f : 5.0f);
    b.pos += b.vel * dt;
    float gNow = std::max(groundH(b.pos.x, b.pos.z), WATER_LEVEL);
    if (b.pos.y < gNow + 2.0f) { b.pos.y = gNow + 2.0f; b.vel.y = std::max(b.vel.y, 0.0f); }
    b.glideTimer -= dt;
    if (b.glideTimer <= 0) {
      b.glideTimer = f.rng.range(1.0f, 4.0f);
      b.flap = (f.rng.uniform() < 0.55f || b.vel.y > 1.0f) ? 1.0f : 0.0f;
    }
    float flapTarget = b.vel.y > 1.5f ? 1.0f : b.flap;
    b.phase += dt * (flapTarget > 0.5f ? 15.0f : 2.0f);
    vec3 fwd = normalize(b.vel);
    vec3 right(-fwd.z, 0, fwd.x);
    float targetRoll = clampf(dot(acc, right) * 0.08f, -0.7f, 0.7f);
    b.roll += (targetRoll - b.roll) * std::min(1.0f, dt * 3.0f);
  }
}

void Fauna::updatePteros(float dt) {
  for (auto& p : raptors) {  // slow drift of the thermal, wide circles, wings almost never beat
    p.center.x += std::sin(p.angle * 0.07f) * dt * 2.5f;
    p.center.z += std::cos(p.angle * 0.05f) * dt * 2.5f;
    p.angle += p.dir * p.speed / p.radius * dt;
    p.height += std::sin(p.angle * 0.3f) * dt * 1.2f;  // spiralling up and gliding down
    p.flapTimer -= dt;
    if (p.flapTimer <= 0) { p.flapTimer = p.rng.range(6, 16); p.flap = p.rng.uniform() < 0.12f ? 1.0f : 0.0f; }
    p.phase += dt * (p.flap > 0.5f ? 3.2f : 0.3f);
  }
  for (auto& p : pteros) {
    p.center.x += std::sin(p.angle * 0.13f) * dt * 1.5f;
    p.center.z += std::cos(p.angle * 0.11f) * dt * 1.5f;
    p.angle += p.dir * p.speed / p.radius * dt;
    p.flapTimer -= dt;
    if (p.flapTimer <= 0) { p.flapTimer = p.rng.range(3, 9); p.flap = p.rng.uniform() < 0.35f ? 1.0f : 0.0f; }
    p.phase += dt * (p.flap > 0.5f ? 4.5f : 0.6f);
  }
}

// ------------------------------------------------------------------ main update
void Fauna::update(float dt, vec3 player, vec3 viewDir, float night) {
  playerPos = player;
  camFwd = viewDir;
  accum += std::min(dt, 0.25f);
  int steps = 0;
  while (accum >= STEP && steps < 4) {
    snapshot();
    step(STEP, night);
    accum -= STEP;
    steps++;
  }
  if (steps == 4) accum = 0;
  buildInstances(accum / STEP);
}

void Fauna::step(float dt, float night) {
  static int tick = 0;
  tick++;
  clock += dt;
  nightLevel = night;
  if (tick % 15 == 0) populate();
  if (tick % 15 == 7) populateSmall();
  if (tick % 45 == 0) spawnSiteAnimals();
  if (tick % 30 == 0) manageFlocks();
  // forget herds that are far away and that nobody is looking at
  for (size_t i = 0; i < herds.size(); i++) {
    Herd& h = herds[i];
    if (!h.alive) continue;
    float dx = h.center.x - playerPos.x, dz = h.center.z - playerPos.z;
    float d2 = dx * dx + dz * dz;
    float lim = nearSwimmer(h.type) ? 220.0f : DEACTIVATE;
    if (d2 < lim * lim) continue;
    bool seen = false;
    if (!nearSwimmer(h.type) && d2 < DEACTIVATE * DEACTIVATE * 2.0f)
      for (const Animal& a : animals)
        if (a.herd == (int)i && inView(a.pos.x, a.pos.z, 1e9f)) { seen = true; break; }
    if (seen) continue;
    h.alive = false;
    for (Animal& a : animals)
      if (a.herd == (int)i) a.herd = -1;
  }
  animals.erase(std::remove_if(animals.begin(), animals.end(), [](const Animal& a) { return a.herd < 0; }), animals.end());
  // herd centres drift
  for (auto& h : herds) {
    if (!h.alive) continue;
    h.timer -= dt;
    if (h.timer <= 0) {
      h.timer = schoolFish(h.type) ? rt.range(4, 10) : rt.range(15, 40);
      const CreatureParams& p = creatureParams(h.type);
      if (p.flying || h.type == CR_FROG || h.type == CR_CROC || h.type == CR_CRAB) continue;  // these stay home
      float reach = schoolFish(h.type) ? 12.0f : 2.0f * p.wander;
      for (int t = 0; t < 6; t++) {
        float nx = h.center.x + rt.range(-reach, reach), nz = h.center.z + rt.range(-reach, reach);
        if (validGround(h.type, nx, nz, h.swim)) { h.center = vec3(nx, 0, nz); break; }
      }
    }
  }
  for (auto& a : animals) {
    if (creatureParams(a.type).flying) updateFlyer(a, dt);
    else if (a.swim) updateSwimmer(a, dt);
    else updateAnimal(a, dt);
  }
  updateBirds(dt);
  updatePteros(dt);
}

CreatureInstance Fauna::drawState(const Animal& a) const {
  const CreatureParams& p = creatureParams(a.type);
  float amp = p.flying ? 0.8f : std::min(a.speed / std::max(p.walk, 0.1f), 1.6f) * 0.7f;
  if (a.type == CR_HOPPER) amp *= 0.6f;
  if (a.type == CR_FROG) amp = a.lift > 0 ? 1.0f : 0.0f;
  if (fishBody(a.type)) amp = (a.type == CR_BIGFISH ? 0.6f : 0.9f) + std::min(a.speed, 3.0f) * 0.3f;
  if (a.swim && !fishBody(a.type)) amp = 0.35f + std::min(a.speed / std::max(p.walk, 0.1f), 1.5f) * 0.45f;
  if (a.type == CR_ICHTHYO) amp = a.airborne ? 0.15f : 0.35f + std::min(a.speed, 7.0f) * 0.03f;
  if (a.type == CR_JELLY) amp = 0.22f;
  if (a.type == CR_AMMONITE) amp = 0.3f;
  float sc = a.scale * smoothstepf(0.0f, 1.0f, a.fade);
  return {a.pos.x, a.pos.y, a.pos.z, a.yaw, sc, a.phase, amp, a.head, a.pitch, 0.0f, a.lift, a.tint};
}

CreatureInstance Fauna::drawState(const Bird& b) const {
  vec3 v = normalize(b.vel);
  float amp = b.flap > 0.5f || b.vel.y > 1.5f ? 0.9f : 0.12f;
  return {b.pos.x, b.pos.y, b.pos.z, std::atan2(v.z, v.x), b.scale, b.phase, amp, 0,
          std::asin(clampf(v.y, -1, 1)), b.roll, 0, b.tint};
}

CreatureInstance Fauna::drawState(const Ptero& p, bool raptor) const {
  float x = p.center.x + std::cos(p.angle) * p.radius, z = p.center.z + std::sin(p.angle) * p.radius;
  float y, amp;
  if (raptor) {
    // height over the thermal's ground, but always well clear of the slope below the bird
    y = std::max(std::max(groundH(p.center.x, p.center.z), WATER_LEVEL) + p.height, std::max(groundH(x, z), WATER_LEVEL) + 35.0f);
    amp = p.flap > 0.5f ? 0.45f : 0.03f;
  } else {
    y = std::max(groundH(x, z), WATER_LEVEL) + p.height + std::sin(p.angle * 0.5f) * 5.0f;
    amp = p.flap > 0.5f ? 0.6f : 0.05f;
  }
  return {x, y, z, p.angle + p.dir * PI * 0.5f, p.scale, p.phase, amp, 0, 0.0f, p.dir * (raptor ? 0.3f : 0.35f), 0, 0.5f};
}

// remember what every creature looked like before the next step
void Fauna::snapshot() {
  for (auto& a : animals) { a.prev = drawState(a); a.hasPrev = true; }
  for (auto& b : birds) { b.prev = drawState(b); b.hasPrev = true; }
  for (auto& p : raptors) { p.prev = drawState(p, true); p.hasPrev = true; }
  for (auto& p : pteros) { p.prev = drawState(p, false); p.hasPrev = true; }
}

static float lerpAngle(float a, float b, float t) {
  float d = std::remainder(b - a, 2.0f * PI);
  return a + d * t;
}

// state between the previous step (t=0) and the current one (t=1); a jump (respawn) is not smoothed
static CreatureInstance blend(const CreatureInstance& p, const CreatureInstance& c, bool hasPrev, float t) {
  float dx = c.x - p.x, dy = c.y - p.y, dz = c.z - p.z;
  if (!hasPrev || dx * dx + dy * dy + dz * dz > 400.0f) return c;
  auto L = [t](float a, float b) { return a + (b - a) * t; };
  return {L(p.x, c.x), L(p.y, c.y), L(p.z, c.z), lerpAngle(p.yaw, c.yaw, t), L(p.scale, c.scale), L(p.phase, c.phase),
          L(p.amp, c.amp), L(p.head, c.head), lerpAngle(p.pitch, c.pitch, t), lerpAngle(p.roll, c.roll, t), L(p.lift, c.lift), c.tint};
}

void Fauna::buildInstances(float alpha) {
  for (int t = 0; t < CR_COUNT; t++) inst[t].clear();
  for (auto& a : animals) inst[a.type].push_back(blend(a.prev, drawState(a), a.hasPrev, alpha));
  for (auto& b : birds) inst[b.type].push_back(blend(b.prev, drawState(b), b.hasPrev, alpha));
  for (auto& p : raptors) inst[CR_RAPTOR].push_back(blend(p.prev, drawState(p, true), p.hasPrev, alpha));
  for (auto& p : pteros) inst[CR_PTERO].push_back(blend(p.prev, drawState(p, false), p.hasPrev, alpha));
}
