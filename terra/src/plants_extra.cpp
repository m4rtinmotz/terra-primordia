// v4 props: dressing of the snowy highlands (ice spires, snow-capped rocks, wind drifts, frosted shrubs,
// pressure-ridge ice blocks on the frozen lakes) and of the other biomes (mossy stumps, bleached bones,
// cotton grass, dead snags in the wetlands).
// Same conventions as plants_props.cpp: origin at the ground centre, +Y up, metres at scale 1, shape-defining
// random values drawn first so the three LODs of one seed share the same silhouette.
#include "plants_biome.h"
#include "plants_util.h"

using namespace plantutil;

namespace {

// a straight prism tapering to a point: n-gon base of radius rad at 'base', apex at 'tip'
void spike(MeshData& m, vec3 base, vec3 tip, float rad, int n, float rot, vec3 colLo, vec3 colHi, Rng& r) {
  std::vector<vec3> ring = hRing(base, rad, rad, rot, n, [](float) { return 1.0f; });
  std::vector<vec3> mid(n);
  for (int i = 0; i < n; i++) mid[i] = lerp(ring[i], tip, 0.45f) + (ring[i] - base) * 0.08f;
  vec3 c = (base + tip) * 0.5f;
  for (int i = 0; i < n; i++) {
    int j = (i + 1) % n;
    vec3 cl = colLo * r.range(0.92f, 1.06f), ch = colHi * r.range(0.95f, 1.04f);
    flatTriOut(m, ring[i], ring[j], mid[j], cl, 0, 0, 0, c);
    flatTriOut(m, ring[i], mid[j], mid[i], cl * 0.97f, 0, 0, 0, c);
    flatTriOut(m, mid[i], mid[j], tip, ch, 0, 0, 0, c);
  }
}

}  // namespace

// ---------------------------------------------------------------- ice spires: a cluster of leaning ice spikes
void buildIceSpires(MeshData& m, Rng& r, int detail) {
  int n = r.irange(4, 8);
  struct Sp { vec3 base, tip; float rad, rot; int sides; };
  Sp sp[8];
  float H = r.range(5.5f, 9.0f);
  for (int i = 0; i < n; i++) {
    float a = r.range(0, 2 * PI), d = i == 0 ? 0.0f : r.range(0.8f, 2.6f);
    float h = i == 0 ? H : H * r.range(0.25f, 0.75f);
    vec3 base(std::cos(a) * d, -0.4f, std::sin(a) * d);
    vec3 lean(std::cos(a) * h * r.range(0.05f, 0.28f), 0, std::sin(a) * h * r.range(0.05f, 0.28f));
    sp[i] = {base, base + vec3(0, h, 0) + lean, h * r.range(0.11f, 0.16f), r.range(0, 2 * PI), r.irange(5, 6)};
  }
  vec3 deep(0.46f, 0.66f, 0.78f), pale(0.80f, 0.90f, 0.96f);
  int shown = detail == 0 ? n : (detail == 1 ? std::min(n, 5) : 3);
  for (int i = 0; i < shown; i++)
    spike(m, sp[i].base, sp[i].tip, sp[i].rad, detail == 2 ? 4 : sp[i].sides, sp[i].rot, deep, pale, r);
  // snow banked around the foot
  if (detail < 2)
    dome(m, vec3(0, -0.25f, 0), vec3(2.6f, 0.7f, 2.3f), 0.0f, 3, 10, r.range(0, 2 * PI),
         [&](float az, float) { return 0.85f + 0.15f * std::sin(az * 3.0f); }, [&](float, float) { return vec3(0.88f, 0.90f, 0.94f); });
}

// ---------------------------------------------------------------- grey boulder with a snow cap
void buildSnowRock(MeshData& m, Rng& r, int detail) {
  RockShape s;
  float sz = r.range(0.9f, 1.5f);
  s.rad = vec3(sz * r.range(1.0f, 1.4f), sz * r.range(0.6f, 0.9f), sz * r.range(0.9f, 1.2f));
  s.center = vec3(0, s.rad.y * 0.45f, 0);
  s.draw(r, r.irange(5, 8), 0.55f, 0.85f, 3, 0.25f);
  s.drawRough(r, 0.03f);
  float tone = r.range(-0.04f, 0.04f);
  vec3 grey(0.44f + tone, 0.45f + tone, 0.47f + tone);
  vec3 snow(0.88f, 0.90f, 0.94f);
  float capY = r.range(0.25f, 0.55f);
  rockMesh(m, s, lodPick(detail, 2, 1, 0), -0.1f, [&](vec3, vec3 n, vec3) {
    vec3 c = grey * r.range(0.86f, 1.08f) * (0.78f + 0.22f * n.y);
    if (n.y > capY) c = lerp(c, snow * r.range(0.96f, 1.0f), smoothstepf(capY, capY + 0.25f, n.y));
    return c;
  });
}

// ---------------------------------------------------------------- wind drift: a long, smooth snow mound with a cornice
void buildSnowdrift(MeshData& m, Rng& r, int detail) {
  vec3 rad(r.range(3.5f, 6.0f), r.range(0.6f, 1.2f), r.range(1.6f, 2.6f));
  float lip = r.range(0.15f, 0.3f);
  int rings = lodPick(detail, 5, 3, 2), segs = lodPick(detail, 16, 10, 7);
  dome(m, vec3(0, -0.15f, 0), rad, 0.0f, rings, segs, 0.0f,
       [&](float az, float el) {
         // the lee side (z < 0) is steeper and overhangs a little: the cornice
         float lee = std::sin(az) < 0 ? 1.0f : 0.0f;
         return 1.0f + lee * lip * std::sin(el * 2.0f) - 0.1f * std::cos(az * 2.0f) * (1.0f - el);
       },
       [&](float az, float el) {
         float shade = std::sin(az) < 0 ? 0.93f : 1.0f;
         return vec3(0.87f, 0.89f, 0.94f) * shade * (0.97f + 0.03f * el);
       });
}

// ---------------------------------------------------------------- frosted dwarf shrub: bare twigs with rime
void buildFrostShrub(MeshData& m, Rng& r, int detail) {
  int stems = r.irange(5, 9);
  vec3 wood(0.30f, 0.24f, 0.20f), rime(0.86f, 0.90f, 0.95f);
  float H = r.range(0.5f, 0.9f);
  const int seg = 3;
  for (int s = 0; s < stems; s++) {
    float a = r.range(0, 2 * PI), lean = r.range(0.25f, 0.7f), h = H * r.range(0.6f, 1.0f);
    vec3 dir = normalize(vec3(std::cos(a) * lean, 1.0f, std::sin(a) * lean));
    std::vector<vec3> path = {vec3(0, -0.05f, 0), dir * h * 0.5f + vec3(r.range(-0.05f, 0.05f), 0, r.range(-0.05f, 0.05f)), dir * h};
    float rr = r.range(0.018f, 0.028f);
    if (detail < 2 || s < 4)
      tubeCol(m, path, [&](float t, float) { return rr * (1.0f - 0.7f * t); }, seg,
              [&](float t, float) { return lerp(wood, rime, smoothstepf(0.5f, 1.0f, t) * 0.7f); }, 0.0f, 0.4f, false, false, wood);
    if (detail == 0) {
      // a side twig and rime crystals at the tips
      vec3 mid = path[1];
      vec3 side = mid + normalize(vec3(-dir.z, 0.6f, dir.x)) * h * 0.3f;
      tubeCol(m, {mid, side}, [&](float t, float) { return rr * 0.6f * (1.0f - 0.6f * t); }, 3,
              [&](float t, float) { return lerp(wood, rime, t * 0.6f); }, 0.2f, 0.4f, false, false, wood);
      tetra(m, path[2], 0.035f, rime, 0.4f);
      tetra(m, side, 0.03f, rime, 0.4f);
    }
  }
}

// ---------------------------------------------------------------- pressure ridge: tumbled slabs of lake ice
void buildIceBlocks(MeshData& m, Rng& r, int detail) {
  int n = r.irange(5, 9);
  float ax = r.range(0, 2 * PI), ca = std::cos(ax), sa = std::sin(ax);
  vec3 clear(0.50f, 0.68f, 0.78f), white(0.82f, 0.88f, 0.93f);
  int shown = detail == 0 ? n : (detail == 1 ? 5 : 3);
  for (int i = 0; i < n; i++) {
    float u = r.range(-1.0f, 1.0f) * 3.2f, v = r.range(-0.4f, 0.4f);
    RockShape s;
    float sz = r.range(0.45f, 1.0f);
    s.rad = vec3(sz * r.range(1.0f, 1.6f), sz * r.range(0.25f, 0.45f), sz * r.range(0.8f, 1.2f));
    s.center = vec3(u * ca - v * sa, s.rad.y * r.range(0.2f, 0.9f), u * sa + v * ca);
    s.draw(r, r.irange(6, 9), 0.35f, 0.6f, 0, 0.0f);  // flat, sharp-edged slabs
    float k = r.uniform();
    if (i >= shown) continue;
    rockMesh(m, s, 0, -0.05f, [&](vec3, vec3 nn, vec3) {
      vec3 c = lerp(clear, white, k * 0.6f + (nn.y > 0.6f ? 0.3f : 0.0f));
      return c * r.range(0.94f, 1.04f) * (0.85f + 0.15f * nn.y);
    });
  }
}

// ---------------------------------------------------------------- mossy stump with bracket fungi
void buildMossyStump(MeshData& m, Rng& r, int detail) {
  float rad = r.range(0.35f, 0.6f), H = r.range(0.4f, 1.1f);
  int N = lodPick(detail, 9, 7, 5);
  vec3 bark(0.30f, 0.23f, 0.17f), wood(0.55f, 0.44f, 0.30f), moss(0.22f, 0.30f, 0.11f);
  float rot = r.range(0, 2 * PI);
  float irr[12];
  for (int i = 0; i < 12; i++) irr[i] = r.range(0.85f, 1.15f);
  auto ir = [&](float a) { int k = ((int)((a - rot) / (2 * PI) * N + 0.5f) % N + N) % N; return irr[k % 12]; };
  std::vector<vec3> r0 = hRing(vec3(0, -0.2f, 0), rad * 1.2f, rad * 1.2f, rot, N, ir);    // root flare
  std::vector<vec3> r1 = hRing(vec3(0, H * 0.35f, 0), rad, rad, rot, N, ir);
  std::vector<vec3> r2 = hRing(vec3(0, H, 0), rad * 0.95f, rad * 0.95f, rot, N, ir);
  // jagged broken top
  for (int i = 0; i < N; i++) r2[i].y += r.range(-0.12f, 0.18f) * (i % 2 ? 1.0f : 0.5f);
  float mossSide = r.range(0, 2 * PI);
  auto colAt = [&](int i, float y) {
    float a = rot + (float)i / N * 2 * PI;
    float mk = 0.5f + 0.5f * std::cos(a - mossSide);
    return lerp(bark * r.range(0.9f, 1.1f), moss * r.range(0.9f, 1.1f), smoothstepf(0.35f, 0.9f, mk) * (1.0f - y * 0.7f));
  };
  stitch(m, r0, r1, [&](int i) { return colAt(i, 0.0f); });
  stitch(m, r1, r2, [&](int i) { return colAt(i, 0.6f); });
  vec3 top(0, H + 0.02f, 0);
  capTop(m, r2, top, [&](int) { return wood * r.range(0.85f, 1.05f); });
  if (detail < 2) {  // bracket fungi: small flat half-discs on the trunk
    int nf = r.irange(2, 4);
    vec3 fun = r.uniform() < 0.5f ? vec3(0.78f, 0.66f, 0.46f) : vec3(0.70f, 0.42f, 0.22f);
    for (int f = 0; f < nf; f++) {
      float a = r.range(0, 2 * PI), y = r.range(0.15f, 0.8f) * H, s = r.range(0.10f, 0.18f);
      vec3 c(std::cos(a) * rad * 1.02f, y, std::sin(a) * rad * 1.02f);
      vec3 out(std::cos(a), 0, std::sin(a)), side(-std::sin(a), 0, std::cos(a));
      vec3 p0 = c - side * s, p1 = c + side * s, p2 = c + out * s * 1.1f;
      m.flatTri(p0, p2, p1, fun, 0, 0, 0);
      m.flatTri(p0, p1, p2, fun * 0.7f, 0, 0, 0);
    }
  }
}

// ---------------------------------------------------------------- bleached bones: skull, ribs and scattered bones
void buildBones(MeshData& m, Rng& r, int detail) {
  vec3 bone(0.86f, 0.82f, 0.70f);
  float S = r.range(0.8f, 1.3f);
  float yaw = r.range(0, 2 * PI), cy = std::cos(yaw), sy = std::sin(yaw);
  auto rot = [&](vec3 p) { return vec3(p.x * cy - p.z * sy, p.y, p.x * sy + p.z * cy); };
  // skull: a long faceted rock-like shape with a horn or crest
  RockShape sk;
  sk.rad = vec3(0.55f, 0.28f, 0.30f) * S;
  sk.center = rot(vec3(1.6f * S, 0.18f * S, 0));
  sk.draw(r, 6, 0.6f, 0.9f, 2, 0.2f);
  rockMesh(m, sk, detail == 0 ? 1 : 0, -0.05f, [&](vec3, vec3 n, vec3) { return bone * r.range(0.9f, 1.02f) * (0.8f + 0.2f * n.y); });
  if (detail < 2) {
    vec3 hb = sk.center + rot(vec3(-0.1f, 0.2f, 0.12f) * S);
    tubeCol(m, {hb, hb + rot(vec3(-0.25f, 0.35f, 0.2f) * S)}, [&](float t, float) { return 0.06f * S * (1.0f - t * 0.85f); }, 4,
            [&](float, float) { return bone * 0.9f; }, 0, 0, false, false, bone);
  }
  // spine and ribs: arches rising from a line
  int nr = lodPick(detail, 7, 5, 3);
  vec3 sp0 = rot(vec3(1.0f * S, 0.1f, 0)), sp1 = rot(vec3(-1.6f * S, 0.1f, 0));
  tubeCol(m, {sp0, sp1}, [&](float, float) { return 0.07f * S; }, 4, [&](float, float) { return bone * 0.88f; }, 0, 0, false, false, bone);
  for (int i = 0; i < nr; i++) {
    float t = (i + 0.5f) / nr;
    vec3 b = lerp(sp0, sp1, t);
    float h = S * (0.9f - 0.5f * std::fabs(t - 0.35f)) * r.range(0.8f, 1.1f);
    for (int sd = -1; sd <= 1; sd += 2) {
      if (r.uniform() < 0.2f) continue;  // a few ribs are missing
      vec3 side = rot(vec3(0, 0, (float)sd));
      std::vector<vec3> path = {b, b + side * h * 0.45f + vec3(0, h * 0.55f, 0), b + side * h * 0.85f + vec3(0, h * 0.35f, 0),
                                b + side * h * 1.0f + vec3(0, -0.02f, 0)};
      tubeCol(m, path, [&](float tt, float) { return 0.045f * S * (1.0f - 0.5f * tt); }, detail == 0 ? 4 : 3,
              [&](float, float) { return bone * r.range(0.9f, 1.0f); }, 0, 0, false, false, bone);
    }
  }
}

// ---------------------------------------------------------------- cotton grass: green tufts with white fluffy heads
void buildCottonGrass(MeshData& m, Rng& r, int detail) {
  int n = r.irange(6, 11);
  vec3 blade(0.42f, 0.50f, 0.22f), cotton(0.95f, 0.95f, 0.92f);
  for (int i = 0; i < n; i++) {
    float a = r.range(0, 2 * PI), d = r.range(0.0f, 0.35f);
    vec3 b(std::cos(a) * d, 0, std::sin(a) * d);
    float h = r.range(0.35f, 0.6f);
    vec3 tip = b + vec3(r.range(-0.08f, 0.08f), h, r.range(-0.08f, 0.08f));
    vec3 side(0.012f, 0, 0.012f);
    m.softTri(b - side, b + side, tip, blade * r.range(0.85f, 1.1f), 0, 0, 1.0f, 0.3f);
    if (detail < 2 || i < 4) {
      float s = r.range(0.035f, 0.055f);
      tetra(m, tip, s, cotton, 1.0f);
      if (detail == 0) tetra(m, tip + vec3(0, s * 0.6f, 0), s * 0.8f, cotton * 0.97f, 1.0f);
    }
  }
}

// ---------------------------------------------------------------- dead snag: a broken grey trunk standing in the swamp
void buildSnag(MeshData& m, Rng& r, int detail) {
  float H = r.range(4.0f, 8.0f), rad = r.range(0.18f, 0.32f);
  vec3 grey(0.52f, 0.50f, 0.46f), dark(0.30f, 0.29f, 0.26f);
  vec3 lean(r.range(-0.4f, 0.4f), 0, r.range(-0.4f, 0.4f));
  std::vector<vec3> trunk = {vec3(0, -1.0f, 0), vec3(0, H * 0.4f, 0) + lean * 0.3f, vec3(0, H, 0) + lean};
  int segs = lodPick(detail, 6, 5, 4);
  tubeCol(m, trunk, [&](float t, float) { return rad * (1.0f - 0.55f * t); }, segs,
          [&](float t, float) { return lerp(dark, grey, smoothstepf(0.05f, 0.3f, t)); }, 0, 0.05f, false, true, grey * 0.8f);
  if (detail < 2) {
    int nb = r.irange(2, 4);
    for (int i = 0; i < nb; i++) {
      float t = r.range(0.45f, 0.85f), a = r.range(0, 2 * PI);
      vec3 b = lerp(trunk[1], trunk[2], (t - 0.4f) / 0.6f);
      float L = r.range(0.8f, 1.8f);
      vec3 e = b + vec3(std::cos(a) * L, L * r.range(0.2f, 0.7f), std::sin(a) * L);
      tubeCol(m, {b, e}, [&](float tt, float) { return rad * 0.3f * (1.0f - 0.7f * tt); }, 3,
              [&](float, float) { return grey * r.range(0.9f, 1.05f); }, 0.05f, 0.15f, false, false, grey);
    }
  }
}
