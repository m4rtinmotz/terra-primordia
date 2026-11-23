#include "plants_biome.h"
#include "plants_util.h"
#include <cmath>

// Biome plant species. Style follows meshes.cpp: low-poly, flat or soft-shaded triangles,
// desaturated natural albedo (sRGB-like, converted to linear in the shader).

const PlantSpecInfo PLANT_SPECS[PL_COUNT] = {
  // name            draw   lod    shadow coll   bound  height sway   sss
  {"acacia",         800.f, 180.f, true,  0.35f, 6.8f,  9.4f,  0.30f, 0.45f},
  {"palm",           620.f, 150.f, true,  0.28f, 4.0f,  9.0f,  0.40f, 0.45f},
  {"jungle_giant",   950.f, 230.f, true,  1.20f, 12.8f, 28.5f,  0.15f, 0.45f},
  {"big_leaf",       220.f, 70.f,  true,  0.0f,  1.5f,  1.8f,  0.30f, 0.55f},
  {"reeds",          180.f, 60.f,  false, 0.0f,  0.8f,  2.5f,  0.35f, 0.50f},
  {"cypress",        820.f, 180.f, true,  0.75f, 7.8f,  15.8f, 0.20f, 0.40f},
  {"lily_pads",      160.f, 60.f,  false, 0.0f,  1.6f,  0.15f, 0.03f, 0.30f},
  {"dry_bush",       300.f, 90.f,  true,  0.0f,  1.4f,  1.5f,  0.12f, 0.20f},
  {"succulent",      200.f, 70.f,  false, 0.0f,  0.75f, 1.4f,  0.04f, 0.30f},
  {"tundra_shrub",   160.f, 60.f,  false, 0.0f,  0.8f,  0.55f, 0.12f, 0.35f},
  {"snow_pine",      780.f, 170.f, true,  0.35f, 4.1f,  12.0f, 0.25f, 0.25f},
  {"mushrooms",      60.f,  30.f,  false, 0.0f,  0.35f, 0.32f, 0.0f,  0.20f},
  {"tall_grass",     120.f, 50.f,  false, 0.0f,  0.6f,  1.3f,  0.40f, 0.60f},
  {"boulder_red",    600.f, 140.f, true,  1.30f, 2.0f,  2.0f,  0.0f,  0.0f},
  {"boulder_lichen", 600.f, 140.f, true,  1.10f, 1.7f,  1.3f,  0.0f,  0.0f},
  // v3 trees
  {"ginkgo", 850.f, 190.f, true,  0.40f, 7.5f,  15.5f, 0.25f, 0.45f},
  {"baobab", 900.f, 200.f, true,  1.70f, 5.3f,  12.7f, 0.08f, 0.35f},
  {"scale_tree", 850.f, 190.f, true,  0.50f, 5.5f,  22.5f, 0.15f, 0.40f},
  {"dragon_tree", 700.f, 160.f, true,  0.50f, 3.8f,  6.7f,  0.08f, 0.30f},
  {"birch", 600.f, 140.f, true,  0.15f, 2.5f,  6.2f,  0.35f, 0.45f},
  {"larch", 850.f, 190.f, true,  0.35f, 4.0f,  17.6f, 0.25f, 0.40f},
  {"stone_pine", 800.f, 180.f, true,  0.45f, 6.2f,  10.7f, 0.18f, 0.30f},
  // v3 ground cover and landmark props
  {"beach_grass", 150.f, 55.f, false, 0.0f, 0.7f, 1.0f, 0.40f, 0.55f},
  {"driftwood", 300.f, 90.f, true, 0.0f, 2.6f, 0.8f, 0.0f, 0.0f},
  {"alpine_flowers", 110.f, 45.f, false, 0.0f, 0.4f, 0.15f, 0.05f, 0.35f},
  {"termite_mound", 700.f, 160.f, true, 0.9f, 1.6f, 4.0f, 0.0f, 0.0f},
  {"hoodoo", 1200.f, 260.f, true, 1.5f, 3.8f, 9.0f, 0.0f, 0.0f},
  {"sea_stack", 1500.f, 320.f, true, 5.5f, 14.0f, 26.0f, 0.0f, 0.0f},
  {"erratic", 1000.f, 220.f, true, 3.0f, 4.5f, 4.6f, 0.0f, 0.0f},
  {"kopje", 1100.f, 240.f, true, 3.2f, 4.5f, 5.5f, 0.0f, 0.0f},
  {"seaweed",        140.f, 50.f,  false, 0.0f,  0.9f,  3.2f,  0.45f, 0.50f},
  {"coral", 120.f, 45.f, false, 0.0f, 1.0f, 1.0f, 0.05f, 0.30f},
  {"kelp",           160.f, 55.f,  false, 0.0f,  1.2f,  11.0f, 0.30f, 0.50f},
  {"sea_fans",       120.f, 45.f,  false, 0.0f,  1.4f,  2.0f,  0.04f, 0.35f},
  {"sponges",        110.f, 40.f,  false, 0.0f,  1.2f,  1.2f,  0.0f,  0.10f},
  {"scree",          300.f, 80.f,  true,  0.0f,  2.6f,  0.9f,  0.0f,  0.0f},
  {"cairn",          500.f, 130.f, true,  0.45f, 0.7f,  1.7f,  0.0f,  0.0f},
  // v3.2 layered jungle: the canopy layer is the densest tree layer of the game, so it gets a shorter reach
  // (the far terrain tiles darken jungle ground into a canopy mass beyond it) and early, cheap LODs
  {"emergent",       1300.f, 260.f, true,  1.20f, 14.0f, 56.0f, 0.10f, 0.45f},
  {"canopy_tree",    700.f, 70.f,   true,  0.45f, 7.5f,  27.0f, 0.15f, 0.45f},
  {"vine_tree",      330.f, 70.f,   true,  0.20f, 3.6f,  10.0f, 0.25f, 0.50f},
  {"heliconia",      150.f, 50.f,   false, 0.0f,  1.2f,  2.4f,  0.30f, 0.55f},
  // v4 dressing
  {"ice_spires",     1000.f, 220.f, true,  1.2f,  3.2f,  9.0f,  0.0f,  0.60f},
  {"snow_rock",      500.f, 120.f,  true,  0.9f,  1.8f,  1.4f,  0.0f,  0.0f},
  {"snowdrift",      500.f, 120.f,  true,  0.0f,  6.0f,  1.3f,  0.0f,  0.10f},
  {"frost_shrub",    120.f, 45.f,   false, 0.0f,  0.6f,  0.9f,  0.10f, 0.20f},
  {"ice_blocks",     600.f, 140.f,  true,  0.0f,  4.0f,  1.6f,  0.0f,  0.50f},
  {"mossy_stump",    220.f, 70.f,   true,  0.45f, 0.9f,  1.2f,  0.0f,  0.10f},
  {"bones",          300.f, 90.f,   true,  0.0f,  2.4f,  1.2f,  0.0f,  0.10f},
  {"cotton_grass",   110.f, 45.f,   false, 0.0f,  0.5f,  0.65f, 0.35f, 0.50f},
  {"snag",           650.f, 150.f,  true,  0.25f, 2.2f,  8.5f,  0.0f,  0.0f},
};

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

// Tapered tube along a polyline, smooth normals (same as meshes.cpp).
void tube(MeshData& m, const std::vector<vec3>& path, const std::vector<float>& radii, int segs,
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
    uint32_t ci = m.add(top, vec3(0, 1, 0), col1, flexAt(top.y, flexH, flexScale));
    uint32_t ring = start + (uint32_t)((n - 1) * (segs + 1));
    for (int i = 0; i < segs; i++) m.tri(ring + i, ci, ring + i + 1);
  }
}

// Displaced flat-shaded blob (foliage clump / rock). Extensions over meshes.cpp:
// col2/mix2: per-face random mix with a second color; cullY: faces whose centroid is below are dropped.
void blob(MeshData& m, Rng& r, vec3 center, vec3 radii, int subdiv, vec3 col, float colVar,
          float displace, float flexH, float flexScale, bool soft,
          vec3 col2 = vec3(-1), float mix2 = 0.0f, float cullY = -1e9f) {
  IcoSphere ico(subdiv);
  std::vector<vec3> p(ico.verts.size());
  for (size_t i = 0; i < p.size(); i++) {
    vec3 d = ico.verts[i];
    float k = 1.0f + r.range(-displace, displace);
    p[i] = center + vec3(d.x * radii.x, d.y * radii.y, d.z * radii.z) * k;
  }
  for (size_t i = 0; i < ico.faces.size(); i += 3) {
    vec3 a = p[ico.faces[i]], b = p[ico.faces[i + 1]], c = p[ico.faces[i + 2]];
    vec3 base = col;
    if (col2.x >= 0 && r.uniform() < mix2) base = lerp(col, col2, r.range(0.6f, 1.0f));
    vec3 fc = jitterColor(r, base, colVar);
    if ((a.y + b.y + c.y) / 3.0f < cullY) continue;
    vec3 n = normalize(cross(b - a, c - a));
    float yc = ((a.y + b.y + c.y) / 3.0f - center.y) / (radii.y + 1e-3f);
    fc = fc * (0.72f + 0.28f * clampf(yc * 0.5f + 0.5f, 0, 1));
    if (soft) {
      vec3 sn = normalize(n * 0.6f + normalize((a + b + c) / 3.0f - center) * 0.4f + vec3(0, 0.25f, 0));
      m.tri(m.add(a, sn, fc, flexAt(a.y, flexH, flexScale)), m.add(b, sn, fc, flexAt(b.y, flexH, flexScale)),
            m.add(c, sn, fc, flexAt(c.y, flexH, flexScale)));
    } else {
      m.tri(m.add(a, n, fc, flexAt(a.y, flexH, flexScale)), m.add(b, n, fc, flexAt(b.y, flexH, flexScale)),
            m.add(c, n, fc, flexAt(c.y, flexH, flexScale)));
    }
  }
}

// Arching frond with leaflets (same as meshes.cpp)
void frond(MeshData& m, Rng& r, vec3 base, float yaw, float len, float rise, float droop, float width,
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

// Grass-like blade. ntris: 3 = quad + tip, 2 = kite, 1 = single triangle.
void blade(MeshData& m, vec3 base, float h, float w, float yaw, float bend, vec3 cb, vec3 cm, vec3 ct,
           int ntris, float flexBase = 0.0f) {
  vec3 side(std::cos(yaw), 0, std::sin(yaw));
  vec3 bendDir(-side.z, 0, side.x);
  vec3 b0 = base - side * w, b1 = base + side * w;
  vec3 mid = base + vec3(0, h * 0.55f, 0) + bendDir * (bend * 0.3f);
  vec3 m0 = mid - side * (w * 0.7f), m1 = mid + side * (w * 0.7f);
  vec3 tip = base + vec3(0, h * (1.0f - 0.25f * bend / (h + 1e-3f)), 0) + bendDir * bend;
  vec3 n = normalize(vec3(0, 1, 0) + bendDir * 0.3f);
  float fm = lerpf(flexBase, 1.0f, 0.4f);
  if (ntris >= 3) {
    uint32_t i0 = m.add(b0, n, cb, flexBase), i1 = m.add(b1, n, cb, flexBase);
    uint32_t i2 = m.add(m0, n, cm, fm), i3 = m.add(m1, n, cm, fm);
    uint32_t i4 = m.add(tip, n, ct, 1.0f);
    m.tri(i0, i1, i3); m.tri(i0, i3, i2); m.tri(i2, i3, i4);
  } else if (ntris == 2) {
    uint32_t i0 = m.add(b0, n, cb, flexBase), i1 = m.add(b1, n, cb, flexBase);
    uint32_t i3 = m.add(m1, n, cm, fm), i4 = m.add(tip, n, ct, 1.0f);
    m.tri(i0, i1, i3); m.tri(i0, i3, i4);
  } else {
    uint32_t i0 = m.add(b0, n, cb, flexBase), i1 = m.add(b1, n, cb, flexBase);
    uint32_t i4 = m.add(tip, n, lerp(cm, ct, 0.5f), 1.0f);
    m.tri(i0, i1, i4);
  }
}

// Tiny tetrahedron (berries, seeds)
void tetra(MeshData& m, vec3 c, float s, vec3 col, float fl) {
  vec3 p[4] = {c + vec3(0, s, 0), c + vec3(s * 0.94f, -s * 0.33f, 0), c + vec3(-s * 0.47f, -s * 0.33f, s * 0.82f),
               c + vec3(-s * 0.47f, -s * 0.33f, -s * 0.82f)};
  flatTriOut(m, p[0], p[1], p[2], col, fl, fl, fl, c);
  flatTriOut(m, p[0], p[2], p[3], col, fl, fl, fl, c);
  flatTriOut(m, p[0], p[3], p[1], col, fl, fl, fl, c);
  flatTriOut(m, p[1], p[2], p[3], col * 0.8f, fl, fl, fl, c);
}

}  // namespace

// ---------------------------------------------------------------- acacia (savanna)
void buildAcacia(MeshData& m, Rng& r, int detail) {
  float H = r.range(8.0f, 9.5f);
  float twist = r.range(0, 2 * PI);
  float lean = r.range(0.3f, 0.9f), leanA = r.range(0, 2 * PI);
  float forkY = H * r.range(0.40f, 0.48f);
  float canopyY = H * 0.86f;
  vec3 bark(0.37f, 0.31f, 0.25f);
  vec3 leaf(0.35f, 0.42f, 0.18f);
  // shape parameters drawn up-front so all LODs share the silhouette
  float brA[4], brLen[4];
  float rot = r.range(0, 2 * PI);
  for (int b = 0; b < 4; b++) {
    brA[b] = rot + b * (PI * 0.5f) + r.range(-0.35f, 0.35f);
    brLen[b] = r.range(2.4f, 3.6f);
  }
  vec3 leanD(std::cos(leanA), 0, std::sin(leanA));

  // twisted trunk
  int tn = lodPick(detail, 5, 3, 2);
  std::vector<vec3> path;
  std::vector<float> rad;
  for (int k = 0; k < tn; k++) {
    float t = (float)k / (tn - 1);
    float y = -0.4f + (forkY + 0.4f) * t;
    float wob = std::sin(PI * t) * 0.3f;
    path.push_back(leanD * (lean * t) + vec3(std::cos(twist + t * 4.0f) * wob, y, std::sin(twist + t * 4.0f) * wob));
    rad.push_back(lerpf(0.42f, 0.27f, t));
  }
  tube(m, path, rad, lodPick(detail, 7, 5, 4), bark * 0.8f, bark, H, 0.12f);
  vec3 fork = path.back();

  // branches spreading up and out
  int nb = lodPick(detail, 4, 4, 0);
  vec3 tips[4];
  for (int b = 0; b < 4; b++) {
    vec3 d(std::cos(brA[b]), 0, std::sin(brA[b]));
    tips[b] = vec3(fork.x, 0, fork.z) + d * brLen[b] + vec3(0, canopyY - 0.5f, 0);
  }
  for (int b = 0; b < nb; b++) {
    vec3 e = tips[b];
    vec3 mid = lerp(fork, e, 0.45f) + vec3(0, 0.5f, 0) + vec3(r.range(-0.3f, 0.3f), 0, r.range(-0.3f, 0.3f));
    if (detail >= 1) tube(m, {fork, e}, {0.22f, 0.09f}, 3, bark, bark * 1.05f, H, 0.25f);
    else tube(m, {fork, mid, e}, {0.24f, 0.16f, 0.08f}, 5, bark, bark * 1.05f, H, 0.25f);
  }

  // flat umbrella canopy: squashed clumps at nearly the same height
  struct Clump { vec3 c; float rs; };
  std::vector<Clump> cl;
  cl.push_back({vec3(fork.x, canopyY + 0.25f, fork.z), r.range(2.6f, 3.0f)});
  for (int b = 0; b < 4; b++) cl.push_back({tips[b] + vec3(r.range(-0.4f, 0.4f), r.range(0.2f, 0.5f), r.range(-0.4f, 0.4f)), r.range(1.9f, 2.4f)});
  for (int b = 0; b < 4; b++) {
    vec3 c = (tips[b] + tips[(b + 1) % 4]) * 0.5f;
    vec3 out = normalize(vec3(c.x - fork.x, 0, c.z - fork.z));
    cl.push_back({c + out * r.range(0.6f, 1.2f) + vec3(0, r.range(0.0f, 0.35f), 0), r.range(1.6f, 2.1f)});
  }
  int nc = lodPick(detail, 9, 7, 5);  // L2: center + the four branch tips, enlarged
  for (int c = 0; c < nc; c++) {
    const Clump& k = cl[c];
    float rs = k.rs * (detail >= 2 ? 1.2f : 1.0f);
    blob(m, r, k.c, vec3(rs, rs * 0.30f, rs), detail ? 0 : 1, leaf, 0.12f, 0.18f, H, 0.9f, true);
  }
}

// ---------------------------------------------------------------- Williamsonia / cycad-palm
void buildPalm(MeshData& m, Rng& r, int detail) {
  float H = r.range(6.0f, 7.5f);
  float bendA = r.range(0, 2 * PI), bend = r.range(0.2f, 0.8f);
  vec3 bd(std::cos(bendA), 0, std::sin(bendA));
  vec3 bark(0.40f, 0.33f, 0.24f);
  vec3 leaf(0.28f, 0.41f, 0.16f);
  auto axis = [&](float t) { return bd * (bend * t * t) + vec3(0, -0.3f + (H + 0.3f) * t, 0); };

  // trunk: rings offset by half a segment -> diamond lattice of leaf-base scars
  int segs = lodPick(detail, 7, 5, 4);
  int rings = lodPick(detail, 16, 6, 2);
  std::vector<std::vector<vec3>> ring(rings + 1);
  for (int k = 0; k <= rings; k++) {
    float t = (float)k / rings;
    vec3 c = axis(t);
    float rr = lerpf(0.30f, 0.19f, t) * ((k & 1) ? 1.10f : 0.94f);
    if (k == 0) rr = 0.36f;
    float off = (k & 1) ? 0.5f : 0.0f;
    for (int i = 0; i < segs; i++) {
      float a = (i + off) / segs * 2 * PI;
      ring[k].push_back(c + vec3(std::cos(a) * rr, 0, std::sin(a) * rr));
    }
  }
  for (int k = 0; k < rings; k++) {
    vec3 cen = (axis((float)k / rings) + axis((float)(k + 1) / rings)) * 0.5f;
    float fl0 = flexAt(ring[k][0].y, H, 0.25f), fl1 = flexAt(ring[k + 1][0].y, H, 0.25f);
    vec3 cl = bark * (1.0f + 0.06f * ((k * 7) % 3)), cd = bark * 0.72f;
    for (int i = 0; i < segs; i++) {
      int j = (i + 1) % segs;
      if ((k & 1) == 0) {
        flatTriOut(m, ring[k][i], ring[k][j], ring[k + 1][i], cl, fl0, fl0, fl1, cen);
        flatTriOut(m, ring[k + 1][i], ring[k][j], ring[k + 1][j], cd, fl1, fl0, fl1, cen);
      } else {
        flatTriOut(m, ring[k][i], ring[k][j], ring[k + 1][j], cd, fl0, fl0, fl1, cen);
        flatTriOut(m, ring[k + 1][i], ring[k + 1][j], ring[k][i], cl, fl1, fl1, fl0, cen);
      }
    }
  }
  vec3 top = axis(1.0f);
  // crown bulb
  blob(m, r, top + vec3(0, 0.1f, 0), vec3(0.32f, 0.3f, 0.32f), 0, bark * 0.9f, 0.08f, 0.1f, H, 0.3f, false);
  // long arching fronds
  int nf = lodPick(detail, 16, 9, 6);
  int fs = lodPick(detail, 9, 5, 3);
  float rot = r.range(0, 2 * PI);
  for (int f = 0; f < nf; f++) {
    float yaw = rot + (float)f / nf * 2 * PI + r.range(-0.15f, 0.15f);
    float tier = (f & 1) ? 1.0f : 0.0f;
    frond(m, r, top + vec3(0, 0.15f * tier, 0), yaw, r.range(2.8f, 3.6f) * (1.0f - 0.12f * tier), r.range(0.55f, 0.85f) + 0.3f * tier,
          r.range(1.1f, 1.4f), 0.30f, fs, leaf, 0.3f, 1.0f, 0.1f);
  }
  if (detail == 0) {
    // young upright fronds
    for (int f = 0; f < 4; f++)
      frond(m, r, top + vec3(0, 0.2f, 0), r.range(0, 2 * PI), 1.6f, 2.2f, 0.9f, 0.2f, 4, leaf * 1.15f, 0.3f, 0.7f, 0.1f);
    // Williamsonia flower cones nestled in the crown
    vec3 cone(0.58f, 0.46f, 0.30f);
    for (int c = 0; c < 3; c++) {
      float a = rot + c * 2.1f;
      vec3 p = top + vec3(std::cos(a) * 0.45f, 0.35f, std::sin(a) * 0.45f);
      blob(m, r, p, vec3(0.12f, 0.2f, 0.12f), 0, cone, 0.1f, 0.15f, H, 0.4f, false);
    }
  }
}

// ---------------------------------------------------------------- emergent jungle giant
void buildJungleGiant(MeshData& m, Rng& r, int detail) {
  float H = r.range(24.0f, 28.0f);
  vec3 bark(0.52f, 0.47f, 0.39f);
  vec3 leaf(0.22f, 0.37f, 0.14f);
  vec3 leaf2(0.28f, 0.42f, 0.16f);
  vec3 vine(0.30f, 0.33f, 0.18f);
  float sway = r.range(-0.6f, 0.6f);
  float rot = r.range(0, 2 * PI);
  float crownY = H * 0.74f;
  // branch parameters (shared by all LODs)
  float brA[6], brLen[6], brY[6];
  for (int b = 0; b < 6; b++) {
    brA[b] = rot + b * (2 * PI / 6) + r.range(-0.3f, 0.3f);
    brLen[b] = r.range(5.0f, 8.0f);
    brY[b] = crownY + r.range(-1.5f, 1.0f);
  }
  // trunk
  std::vector<vec3> path = {{0, -0.5f, 0}, {0, 4.0f, 0}, {sway * 0.4f, H * 0.45f, 0}, {sway, crownY, sway * 0.3f}, {sway, H * 0.86f, sway * 0.3f}};
  std::vector<float> rad = {1.05f, 0.85f, 0.68f, 0.52f, 0.35f};
  if (detail >= 2) { path = {path[0], path[2], path[4]}; rad = {1.0f, 0.68f, 0.35f}; }
  tube(m, path, rad, lodPick(detail, 8, 6, 4), bark * 0.75f, bark, H, 0.12f);
  // buttress roots: plank roots flowing out of the trunk and down to the ground
  int nbut = lodPick(detail, 5, 4, 0);
  for (int b = 0; b < nbut; b++) {
    float a = rot + 0.4f + (float)b / nbut * 2 * PI + r.range(-0.25f, 0.25f);
    float L = r.range(2.0f, 4.2f), h = r.range(2.4f, 5.2f);
    plantutil::buttressRoot(m, a, 0.95f, L, h, 0.38f, (float)((b * 3) % 5 - 2) * 0.4f, bark * 0.85f, detail);
  }
  // major branches
  vec3 trunkTop = path.back();
  int nb = lodPick(detail, 6, 4, 0);
  vec3 tips[6];
  for (int b = 0; b < 6; b++) {
    vec3 d(std::cos(brA[b]), 0, std::sin(brA[b]));
    tips[b] = vec3(sway, 0, sway * 0.3f) + d * brLen[b] + vec3(0, brY[b] + 3.0f, 0);
  }
  for (int b = 0; b < nb; b++) {
    int bi = detail >= 1 ? (b * 3) / 2 : b;
    vec3 s(sway, brY[bi] - 1.5f, sway * 0.3f);
    vec3 e = tips[bi];
    vec3 mid = lerp(s, e, 0.5f) + vec3(0, 0.6f, 0);
    if (detail) tube(m, {s, e}, {0.38f, 0.14f}, 3, bark, bark, H, 0.3f);
    else tube(m, {s, mid, e}, {0.4f, 0.26f, 0.14f}, 5, bark, bark, H, 0.3f);
  }
  // high broad canopy
  int nc = lodPick(detail, 9, 8, 4);
  for (int c = 0; c < nc; c++) {
    vec3 cen;
    float rs;
    if (c < 6) {
      int bi = detail >= 2 ? (c * 3) / 2 : c;
      cen = tips[bi] + vec3(r.range(-0.8f, 0.8f), r.range(0.2f, 1.0f), r.range(-0.8f, 0.8f));
      rs = r.range(3.4f, 4.4f) * (detail >= 2 ? 1.25f : 1.0f);
    } else {
      float a = rot + c * 2.4f;
      cen = trunkTop + vec3(std::cos(a) * 2.0f, r.range(1.2f, 2.6f), std::sin(a) * 2.0f);
      rs = r.range(3.2f, 4.0f);
    }
    if (detail >= 2 && c == 3) { cen = trunkTop + vec3(0, 2.0f, 0); rs = 4.5f; }
    blob(m, r, cen, vec3(rs, rs * 0.5f, rs), detail ? 0 : 1, (c & 1) ? leaf2 : leaf, 0.12f, 0.25f, H, 1.0f, true);
  }
  // hanging lianas
  if (detail == 0) {
    for (int l = 0; l < 4; l++) {
      int bi = (l * 5 + 1) % 6;
      vec3 s = lerp(vec3(sway, brY[bi] - 1.5f, sway * 0.3f), tips[bi], r.range(0.45f, 0.8f));
      float drop = r.range(7.0f, 14.0f);
      float sw = r.range(-0.6f, 0.6f);
      std::vector<vec3> lp;
      for (int k = 0; k <= 3; k++) {
        float t = k / 3.0f;
        lp.push_back(s + vec3(sw * std::sin(t * PI), -drop * t, sw * 0.5f * t));
      }
      tube(m, lp, {0.07f, 0.06f, 0.05f, 0.04f}, 3, vine, vine * 1.1f, H, 0.8f);
    }
  }
}

// ---------------------------------------------------------------- elephant-ear understory plant
void buildBigLeaf(MeshData& m, Rng& r, int detail) {
  struct LeafP { float a, h, L, pitch, roll; };
  LeafP lp[7];
  float rot = r.range(0, 2 * PI);
  for (int i = 0; i < 7; i++) {
    lp[i].a = rot + i * 2.4f + r.range(-0.3f, 0.3f);
    lp[i].h = r.range(0.7f, 1.25f) * (i < 3 ? 1.1f : 0.85f);
    lp[i].L = r.range(0.75f, 1.05f);
    lp[i].pitch = r.range(0.15f, 0.6f);
    lp[i].roll = r.range(-0.25f, 0.25f);
  }
  vec3 stem(0.34f, 0.44f, 0.20f);
  vec3 rib(0.42f, 0.54f, 0.26f), edge(0.20f, 0.36f, 0.12f);
  int nl = lodPick(detail, 7, 5, 3);
  int S = lodPick(detail, 6, 3, 2);
  for (int i = 0; i < nl; i++) {
    const LeafP& p = lp[i];
    vec3 d(std::cos(p.a), 0, std::sin(p.a)), sd(-d.z, 0, d.x);
    vec3 base = d * 0.06f;
    vec3 P = d * (p.h * 0.32f) + vec3(0, p.h, 0);
    float H = 1.8f;
    if (detail == 0) tube(m, {base, lerp(base, P, 0.5f) + vec3(0, 0.05f, 0), P}, {0.035f, 0.028f, 0.02f}, 3, stem * 0.9f, stem, H, 0.6f);
    else if (detail == 1) tube(m, {base, P}, {0.035f, 0.02f}, 3, stem, stem, H, 0.6f);
    else m.flatTri(base - sd * 0.04f, base + sd * 0.04f, P, stem, 0, 0, flexAt(P.y, H, 0.6f));
    // blade hangs from the petiole tip, heart-shaped, cupped along the midrib
    vec3 dir = normalize(d * std::cos(p.pitch) - vec3(0, std::sin(p.pitch), 0));
    vec3 bsd = normalize(sd + vec3(0, p.roll, 0));
    float W = p.L * 0.42f;
    std::vector<vec3> mid(S + 1), le(S + 1), ri(S + 1);
    std::vector<float> fl(S + 1);
    for (int k = 0; k <= S; k++) {
      float t = -0.18f + 1.18f * (float)k / S;
      float tt = clampf(t, 0.f, 1.f);
      vec3 c = P + dir * (t * p.L) - vec3(0, tt * tt * 0.3f * p.L, 0);
      float w = (k == S) ? 0.0f : W * std::pow(std::sin(PI * clampf((t + 0.18f) / 1.18f * 0.92f + 0.08f, 0, 1)), 0.7f);
      if (t < 0) w = W * 0.75f;  // basal lobes
      mid[k] = c + vec3(0, 0.02f, 0);
      le[k] = c - bsd * w - vec3(0, w * 0.22f, 0);
      ri[k] = c + bsd * w - vec3(0, w * 0.22f, 0);
      fl[k] = clampf(0.45f + 0.55f * tt, 0, 1);
    }
    vec3 rj = jitterColor(r, rib, 0.06f), ej = jitterColor(r, edge, 0.08f);
    for (int k = 0; k < S; k++) {
      softQuad(m, mid[k], le[k], le[k + 1], mid[k + 1], rj, ej, ej, rj, fl[k], fl[k], fl[k + 1], fl[k + 1], 0.6f);
      softQuad(m, mid[k], mid[k + 1], ri[k + 1], ri[k], rj, rj, ej, ej, fl[k], fl[k + 1], fl[k + 1], fl[k], 0.6f);
    }
  }
}

// ---------------------------------------------------------------- marsh reeds with cattails
void buildReeds(MeshData& m, Rng& r, int detail) {
  int nbl = lodPick(detail, 36, 20, 10);
  int bt = lodPick(detail, 3, 3, 1);
  vec3 cb(0.30f, 0.36f, 0.18f), cm(0.42f, 0.50f, 0.24f), ct(0.62f, 0.60f, 0.36f);
  for (int b = 0; b < nbl; b++) {
    float a = r.range(0, 2 * PI), d = std::sqrt(r.uniform()) * 0.38f;
    vec3 base(std::cos(a) * d, -0.05f, std::sin(a) * d);
    float h = r.range(1.3f, 2.3f);
    float w = r.range(0.02f, 0.035f) * (detail >= 2 ? 1.8f : 1.0f);
    float k = r.range(0.85f, 1.1f);
    blade(m, base, h, w, r.range(0, 2 * PI), r.range(0.1f, 0.5f), cb * k, cm * k, ct * k, bt);
  }
  int nct = lodPick(detail, 5, 2, 1);
  vec3 stem(0.38f, 0.46f, 0.22f), head(0.36f, 0.23f, 0.13f);
  for (int c = 0; c < nct; c++) {
    float a = r.range(0, 2 * PI), d = r.range(0.0f, 0.3f);
    vec3 base(std::cos(a) * d, -0.05f, std::sin(a) * d);
    float h = r.range(1.8f, 2.4f);
    vec3 top = base + vec3(r.range(-0.12f, 0.12f), h, r.range(-0.12f, 0.12f));
    vec3 sd = normalize(cross(top - base, vec3(0, 0, 1))) * 0.012f;
    float H = 2.4f;
    m.softTri(base - sd, base + sd, top + vec3(0, 0.12f, 0), stem, 0, 0, 1.0f);
    vec3 h0 = lerp(base, top, 0.80f), h1 = lerp(base, top, 0.97f);
    tube(m, {h0, h1}, {0.042f, 0.04f}, detail ? 3 : 4, head * 0.9f, head, H, 1.0f, detail == 0);
  }
}

// ---------------------------------------------------------------- swamp cypress
void buildCypress(MeshData& m, Rng& r, int detail) {
  float H = r.range(12.5f, 15.0f);
  vec3 bark(0.43f, 0.34f, 0.27f);
  vec3 leaf(0.30f, 0.40f, 0.20f);
  vec3 moss(0.56f, 0.58f, 0.47f);
  float rot = r.range(0, 2 * PI);
  float lean = r.range(-0.4f, 0.4f);
  // branch / clump parameters shared by all LODs
  struct Br { float a, y, len; } br[7];
  for (int b = 0; b < 7; b++) {
    br[b].a = rot + b * 2.4f + r.range(-0.3f, 0.3f);
    br[b].y = H * lerpf(0.42f, 0.86f, b / 6.0f) + r.range(-0.4f, 0.4f);
    br[b].len = lerpf(4.2f, 2.0f, b / 6.0f) * r.range(0.85f, 1.15f);
  }
  auto trunkAt = [&](float y) { return vec3(lean * y / H, y, lean * 0.3f * y / H); };
  std::vector<vec3> path = {trunkAt(-0.4f), trunkAt(0.6f), trunkAt(2.2f), trunkAt(H * 0.5f), trunkAt(H * 0.85f), trunkAt(H)};
  std::vector<float> rad = {1.35f, 0.85f, 0.55f, 0.42f, 0.26f, 0.08f};
  if (detail >= 2) { path = {path[0], path[2], path[5]}; rad = {1.2f, 0.5f, 0.1f}; }
  else if (detail == 1) { path = {path[0], path[1], path[3], path[5]}; rad = {1.3f, 0.8f, 0.4f, 0.08f}; }
  tube(m, path, rad, lodPick(detail, 8, 6, 4), bark * 0.75f, bark, H, 0.12f);
  // knees: little woody cones poking out of the mud around the base
  int nk = lodPick(detail, 7, 3, 0);
  for (int k = 0; k < nk; k++) {
    float a = rot + k * 2.0f + r.range(-0.3f, 0.3f), d = r.range(1.8f, 3.4f);
    vec3 b(std::cos(a) * d, -0.2f, std::sin(a) * d);
    float h = r.range(0.3f, 0.75f);
    tube(m, {b, b + vec3(r.range(-0.05f, 0.05f), h, r.range(-0.05f, 0.05f))}, {r.range(0.12f, 0.18f), 0.035f},
         detail ? 3 : 4, bark * 0.8f, bark * 1.05f, H, 0.0f, detail == 0);
  }
  // branches and flattened foliage tiers
  int nb = lodPick(detail, 7, 5, 4);
  int nmoss = lodPick(detail, 7, 3, 0);
  for (int b = 0; b < nb; b++) {
    int bi = detail >= 1 ? (b * 6) / (nb - 1) : b;
    const Br& p = br[bi];
    vec3 d(std::cos(p.a), 0, std::sin(p.a));
    vec3 s = trunkAt(p.y - 0.8f);
    vec3 e = s + d * p.len + vec3(0, 0.6f, 0);
    if (detail < 2) tube(m, {s, e}, {0.2f, 0.07f}, 3, bark, bark, H, 0.3f);
    vec3 cen = e + vec3(0, 0.3f, 0) - d * 0.3f;
    float rs = 1.4f + p.len * 0.38f;
    blob(m, r, cen, vec3(rs, rs * 0.42f, rs), detail ? 0 : 1, leaf, 0.12f, 0.25f, H, 0.9f, true);
    // hanging moss strands under the clump
    for (int k = 0; k < nmoss; k++) {
      float a = r.range(0, 2 * PI), dd = r.range(0.2f, 0.85f) * rs;
      vec3 A = cen + vec3(std::cos(a) * dd, -rs * 0.3f, std::sin(a) * dd);
      float L = r.range(0.8f, 2.2f), w = r.range(0.06f, 0.11f);
      vec3 sd(std::cos(a + 1.3f) * w, 0, std::sin(a + 1.3f) * w);
      vec3 M = A + vec3(r.range(-0.1f, 0.1f), -L * 0.55f, r.range(-0.1f, 0.1f));
      vec3 T = A + vec3(r.range(-0.2f, 0.2f), -L, r.range(-0.2f, 0.2f));
      float fa = flexAt(A.y, H, 0.9f);
      vec3 mc = jitterColor(r, moss, 0.08f);
      if (detail == 0) {
        softQuad(m, A - sd, A + sd, M + sd * 0.6f, M - sd * 0.6f, mc, mc, mc * 0.9f, mc * 0.9f, fa, fa, fa + 0.15f, fa + 0.15f, 0.4f);
        m.softTri(M - sd * 0.6f, M + sd * 0.6f, T, mc * 0.85f, fa + 0.15f, fa + 0.15f, fa + 0.3f, 0.4f);
      } else {
        m.softTri(A - sd * 1.3f, A + sd * 1.3f, T, mc * 0.9f, fa, fa, fa + 0.3f, 0.4f);
      }
    }
  }
  // crown top
  if (detail < 2) blob(m, r, trunkAt(H) + vec3(0, -0.2f, 0), vec3(1.5f, 1.0f, 1.5f), detail ? 0 : 1, leaf * 1.05f, 0.12f, 0.2f, H, 0.9f, true);
}

// ---------------------------------------------------------------- lily pads (y = 0 is the water surface)
void buildLilyPads(MeshData& m, Rng& r, int detail) {
  struct Pad { float x, z, rad, notch; int tint; };
  Pad pads[10];
  for (int i = 0; i < 10; i++) {
    float a = r.range(0, 2 * PI), d = std::sqrt(r.uniform()) * 1.25f;
    pads[i] = {std::cos(a) * d, std::sin(a) * d, r.range(0.18f, 0.38f), r.range(0, 2 * PI), (int)(r.next() % 4)};
  }
  float fx[2], fz[2];
  int flowers = 1 + (int)(r.next() % 2);
  for (int i = 0; i < 2; i++) { fx[i] = pads[i * 3].x * 0.7f + r.range(-0.15f, 0.15f); fz[i] = pads[i * 3].z * 0.7f + r.range(-0.15f, 0.15f); }
  vec3 cIn(0.34f, 0.46f, 0.20f), cRim(0.23f, 0.37f, 0.15f), cRed(0.42f, 0.33f, 0.20f);
  int np = lodPick(detail, 10, 6, 4);
  int seg = lodPick(detail, 8, 5, 4);
  vec3 up(0, 1, 0);
  for (int i = 0; i < np; i++) {
    const Pad& p = pads[i];
    float y = 0.03f + 0.004f * i;
    vec3 c(p.x, y, p.z);
    vec3 rim = p.tint == 0 ? cRed : cRim;
    float fl = 0.06f;
    uint32_t ci = m.add(c, up, cIn * (0.92f + 0.03f * p.tint), fl);
    uint32_t first = (uint32_t)m.v.size();
    for (int k = 0; k <= seg; k++) {
      float a = p.notch + 0.22f + (2 * PI - 0.44f) * k / seg;
      float rr = p.rad * (k == 0 || k == seg ? 0.97f : 1.0f);
      m.add(c + vec3(std::cos(a) * rr, 0.012f, std::sin(a) * rr), normalize(vec3(std::cos(a) * 0.15f, 1, std::sin(a) * 0.15f)), rim, fl);
    }
    for (int k = 0; k < seg; k++) m.tri(ci, first + k + 1, first + k);
  }
  int nfl = lodPick(detail, flowers, 1, 0);
  vec3 petal = (r.next() & 1) ? vec3(0.93f, 0.89f, 0.86f) : vec3(0.92f, 0.78f, 0.82f);
  for (int f = 0; f < nfl; f++) {
    vec3 c(fx[f], 0.05f, fz[f]);
    float fl = 0.08f;
    int layers = detail ? 1 : 2;
    for (int l = 0; l < layers; l++) {
      int n = l == 0 ? (detail ? 5 : 7) : 5;
      float len = l == 0 ? 0.13f : 0.09f, lift = l == 0 ? 0.05f : 0.09f;
      float off = l * 0.6f;
      for (int k = 0; k < n; k++) {
        float a = off + (float)k / n * 2 * PI;
        vec3 d(std::cos(a), 0, std::sin(a)), sd(-d.z, 0, d.x);
        m.softTri(c + sd * 0.025f, c - sd * 0.025f, c + d * len + vec3(0, lift, 0), petal * (l ? 1.0f : 0.94f), fl, fl, fl, 1.2f);
      }
    }
    m.softTri(c + vec3(-0.025f, 0.05f, -0.02f), c + vec3(0.03f, 0.05f, 0), c + vec3(0, 0.05f, 0.03f), vec3(0.88f, 0.72f, 0.25f), fl, fl, fl, 2.0f);
  }
}

// ---------------------------------------------------------------- dry thorny bush
namespace {
void dryTwig(MeshData& m, Rng& r, vec3 s, vec3 dir, float len, float rad, int depth, int maxDepth, int kids,
             bool twoSect, vec3 c0, vec3 c1, vec3 leafC, bool leaves) {
  vec3 kink = normalize(dir + vec3(r.range(-0.4f, 0.4f), r.range(-0.2f, 0.3f), r.range(-0.4f, 0.4f)));
  vec3 mid = s + dir * (len * 0.5f);
  vec3 e = mid + kink * (len * 0.5f);
  float t0 = (float)depth / (maxDepth + 1), t1 = (float)(depth + 1) / (maxDepth + 1);
  vec3 ca = lerp(c0, c1, t0), cb = lerp(c0, c1, t1);
  if (twoSect) tube(m, {s, mid, e}, {rad, rad * 0.75f, rad * 0.45f}, 3, ca, cb, 1.6f, 0.5f);
  else tube(m, {s, e}, {rad, rad * 0.45f}, 3, ca, cb, 1.6f, 0.5f);
  if (depth >= maxDepth) {
    if (leaves) {
      for (int l = 0; l < 2; l++) {
        vec3 p = e + vec3(r.range(-0.08f, 0.08f), r.range(-0.03f, 0.06f), r.range(-0.08f, 0.08f));
        float a = r.range(0, 2 * PI);
        vec3 d(std::cos(a) * 0.09f, 0.02f, std::sin(a) * 0.09f), sd(-d.z * 0.35f, 0, d.x * 0.35f);
        float fl = flexAt(p.y, 1.6f, 0.5f) + 0.1f;
        m.softTri(p, p + d + sd, p + d - sd, jitterColor(r, leafC, 0.12f), fl, fl, fl);
      }
    }
    return;
  }
  for (int k = 0; k < kids; k++) {
    vec3 nd = normalize(kink + vec3(r.range(-0.8f, 0.8f), r.range(-0.15f, 0.45f), r.range(-0.8f, 0.8f)));
    vec3 st = k == 0 ? e : lerp(mid, e, r.range(0.2f, 0.8f));
    dryTwig(m, r, st, nd, len * r.range(0.55f, 0.75f), rad * 0.6f, depth + 1, maxDepth, kids, false, c0, c1, leafC, leaves);
  }
}
}  // namespace

void buildDryBush(MeshData& m, Rng& r, int detail) {
  vec3 c0(0.38f, 0.33f, 0.28f), c1(0.55f, 0.50f, 0.44f), leafC(0.42f, 0.44f, 0.24f);
  float S = r.range(0.85f, 1.15f);
  float rot = r.range(0, 2 * PI);
  int stems = 4;
  int maxDepth = lodPick(detail, 2, 1, 0);
  int kids = 2;
  for (int s = 0; s < stems; s++) {
    // every LOD consumes the same per-stem draws first so stems stay put
    float a = rot + s * (PI * 0.5f) + r.range(-0.4f, 0.4f);
    float el = r.range(0.55f, 1.05f);
    float len = r.range(0.55f, 0.8f) * S * (detail >= 2 ? 1.5f : 1.0f);
    vec3 dir(std::cos(a) * std::cos(el), std::sin(el), std::sin(a) * std::cos(el));
    Rng sub(r.next());
    dryTwig(m, sub, vec3(0, -0.05f, 0), dir, len, 0.045f * S, 0, maxDepth, kids, detail == 0, c0, c1, leafC, detail == 0);
  }
}

// ---------------------------------------------------------------- desert succulent (aloe rosette or barrel)
namespace {
void aloeLeaf(MeshData& m, vec3 base, float yaw, float el, float L, float W, int S, vec3 col, vec3 tipCol) {
  vec3 d(std::cos(yaw), 0, std::sin(yaw)), sd(-d.z, 0, d.x);
  std::vector<vec3> L_(S), R_(S), K_(S);
  std::vector<float> fl(S + 1);
  vec3 tip;
  for (int k = 0; k <= S; k++) {
    float t = (float)k / S;
    float e = el - t * t * 0.7f;  // arches outward near the tip
    vec3 c = base + d * (std::cos(el) * t * L * 0.6f + std::cos(e) * t * L * 0.4f) + vec3(0, (std::sin(el) * 0.6f + std::sin(e) * 0.4f) * t * L, 0);
    fl[k] = 0.05f + 0.25f * t;
    if (k == S) { tip = c; break; }
    float w = W * (1.0f - t * 0.85f);
    vec3 upn = normalize(vec3(-d.x * std::sin(e), std::cos(e), -d.z * std::sin(e)));
    L_[k] = c - sd * w + upn * (w * 0.15f);
    R_[k] = c + sd * w + upn * (w * 0.15f);
    K_[k] = c - upn * (w * 0.55f);
  }
  vec3 top = col * 1.1f, bot = col * 0.8f;
  for (int k = 0; k < S; k++) {
    float t = (float)k / S;
    vec3 ct = lerp(top, tipCol, t * t), cs = lerp(bot, tipCol * 0.85f, t * t);
    if (k + 1 < S) {
      vec3 cen = (L_[k] + R_[k] + K_[k] + L_[k + 1] + R_[k + 1] + K_[k + 1]) / 6.0f;
      flatTriOut(m, L_[k], R_[k], R_[k + 1], ct, fl[k], fl[k], fl[k + 1], cen);
      flatTriOut(m, L_[k], R_[k + 1], L_[k + 1], ct, fl[k], fl[k + 1], fl[k + 1], cen);
      flatTriOut(m, L_[k], K_[k], K_[k + 1], cs, fl[k], fl[k], fl[k + 1], cen);
      flatTriOut(m, L_[k], K_[k + 1], L_[k + 1], cs, fl[k], fl[k + 1], fl[k + 1], cen);
      flatTriOut(m, K_[k], R_[k], R_[k + 1], cs, fl[k], fl[k], fl[k + 1], cen);
      flatTriOut(m, K_[k], R_[k + 1], K_[k + 1], cs, fl[k], fl[k + 1], fl[k + 1], cen);
    } else {
      vec3 cen = (L_[k] + R_[k] + K_[k] + tip) / 4.0f;
      flatTriOut(m, L_[k], R_[k], tip, lerp(ct, tipCol, 0.6f), fl[k], fl[k], fl[S], cen);
      flatTriOut(m, L_[k], K_[k], tip, lerp(cs, tipCol, 0.6f), fl[k], fl[k], fl[S], cen);
      flatTriOut(m, K_[k], R_[k], tip, lerp(cs, tipCol, 0.6f), fl[k], fl[k], fl[S], cen);
    }
  }
}

void barrel(MeshData& m, vec3 c, float h, float R, int N, int K, vec3 col, vec3 flowerCol, int flowers, float rot) {
  // lathe from below ground to the apex, ribs alternate in/out
  std::vector<std::vector<vec3>> ring(K);
  for (int k = 0; k < K; k++) {
    float u = (float)k / K;
    float phi = lerpf(-0.45f, 0.92f, u) * PI * 0.5f;
    float rr = R * std::cos(phi) * (1.0f + 0.08f * std::sin(u * PI));
    float y = h * 0.42f + h * 0.58f * std::sin(phi);
    for (int i = 0; i < N; i++) {
      float a = rot + (float)i / N * 2 * PI;
      float rib = (i & 1) ? 0.86f : 1.0f;
      ring[k].push_back(c + vec3(std::cos(a) * rr * rib, y, std::sin(a) * rr * rib));
    }
  }
  vec3 apex = c + vec3(0, h * 1.0f + 0.02f, 0);
  vec3 axisC = c + vec3(0, h * 0.4f, 0);
  for (int k = 0; k + 1 < K; k++) {
    float sh = 0.85f + 0.15f * (float)k / K;
    for (int i = 0; i < N; i++) {
      int j = (i + 1) % N;
      vec3 cc = col * sh * ((i & 1) ? 0.9f : 1.05f);
      flatTriOut(m, ring[k][i], ring[k][j], ring[k + 1][j], cc, 0, 0, 0.02f, axisC);
      flatTriOut(m, ring[k][i], ring[k + 1][j], ring[k + 1][i], cc, 0, 0.02f, 0.02f, axisC);
    }
  }
  for (int i = 0; i < N; i++) flatTriOut(m, ring[K - 1][i], ring[K - 1][(i + 1) % N], apex, col * 1.08f, 0.02f, 0.02f, 0.03f, axisC);
  // a crown of small flowers around the apex
  for (int f = 0; f < flowers; f++) {
    float a = rot + (f + 0.5f) / flowers * 2 * PI;
    vec3 p = apex + vec3(std::cos(a) * R * 0.25f, -0.01f, std::sin(a) * R * 0.25f);
    vec3 d(std::cos(a) * 0.06f, 0.04f, std::sin(a) * 0.06f), sd(-d.z * 0.6f, 0, d.x * 0.6f);
    m.softTri(p - sd, p + sd, p + d, flowerCol, 0.05f, 0.05f, 0.08f, 1.0f);
  }
}
}  // namespace

void buildSucculent(MeshData& m, Rng& r, int detail) {
  bool isBarrel = r.uniform() < 0.35f;
  bool hasFlower = r.uniform() < 0.55f;
  float S = r.range(0.85f, 1.15f);
  float rot = r.range(0, 2 * PI);
  vec3 col = jitterColor(r, vec3(0.40f, 0.52f, 0.46f), 0.05f);
  if (isBarrel) {
    vec3 bc(0.36f, 0.50f, 0.41f);
    vec3 fc = (r.next() & 1) ? vec3(0.80f, 0.48f, 0.52f) : vec3(0.86f, 0.70f, 0.32f);
    float h = r.range(0.5f, 0.8f) * S;
    float pupA = r.range(0, 2 * PI), pupS = r.range(0.45f, 0.6f);
    barrel(m, vec3(0, -0.08f, 0), h, 0.30f * S, lodPick(detail, 14, 8, 6), lodPick(detail, 6, 3, 2), bc, fc,
           detail == 0 && hasFlower ? 5 : 0, rot);
    if (detail == 0) {
      vec3 pc(std::cos(pupA) * 0.42f * S, -0.05f, std::sin(pupA) * 0.42f * S);
      barrel(m, pc, h * pupS, 0.30f * S * pupS, 10, 4, bc * 1.05f, fc, 0, rot + 1.0f);
    }
    return;
  }
  // aloe rosette
  int nl = lodPick(detail, 12, 8, 5);
  int sect = lodPick(detail, 3, 2, 1);
  vec3 tipCol(0.52f, 0.42f, 0.36f);
  float stalkH = r.range(0.8f, 1.1f) * S;
  for (int i = 0; i < nl; i++) {
    float t = (float)i / nl;
    float yaw = rot + i * 2.39996f;  // golden angle spiral
    float el = lerpf(1.25f, 0.35f, t) + r.range(-0.08f, 0.08f);
    float L = lerpf(0.42f, 0.7f, t) * S * r.range(0.9f, 1.1f);
    float W = 0.075f * S * (detail >= 2 ? 1.3f : 1.0f);
    aloeLeaf(m, vec3(0, -0.02f, 0), yaw, el, L, W, sect, col, tipCol);
  }
  if (hasFlower && detail < 2) {
    vec3 stalk(0.44f, 0.46f, 0.32f), bloom(0.82f, 0.48f, 0.26f);
    vec3 top(0.06f, stalkH, 0.03f);
    tube(m, {vec3(0, 0.1f, 0), top * 0.5f, top}, {0.02f, 0.016f, 0.012f}, detail ? 3 : 4, stalk, stalk, 1.2f, 0.5f);
    if (detail == 0) blob(m, r, top + vec3(0, 0.1f, 0), vec3(0.05f, 0.14f, 0.05f), 0, bloom, 0.08f, 0.15f, 1.2f, 0.5f, false);
    else tetra(m, top + vec3(0, 0.06f, 0), 0.08f, bloom, 0.5f);
  }
}

// ---------------------------------------------------------------- tundra dwarf shrub
// A low spreading mat of woody twigs ending in tufts of small leaves (russet, orange and olive), with berries:
// an open, ragged silhouette, nothing like a boulder.
void buildTundraShrub(MeshData& m, Rng& r, int detail) {
  const vec3 pal[4] = {vec3(0.50f, 0.25f, 0.15f), vec3(0.60f, 0.36f, 0.14f), vec3(0.38f, 0.40f, 0.18f), vec3(0.26f, 0.34f, 0.14f)};
  int dom = (int)(r.next() % 3);
  float S = r.range(0.85f, 1.2f), R = 0.55f * S, H = 0.38f * S;
  vec3 twig(0.30f, 0.18f, 0.12f);
  const int NT = 22;
  struct Tuft { vec3 p; vec3 c; uint64_t seed; } tf[NT];
  for (int i = 0; i < NT; i++) {  // every LOD draws all tufts first, so they stay put
    float a = r.range(0, 2 * PI), d = std::sqrt(r.uniform()) * R;
    float y = H * (1.0f - 0.8f * (d / R) * (d / R)) * r.range(0.8f, 1.05f);
    int k = r.uniform() < 0.6f ? dom : (int)(r.next() % 4);
    tf[i] = {vec3(std::cos(a) * d, y, std::sin(a) * d), jitterColor(r, pal[k], 0.12f), r.next()};
  }
  int nt = lodPick(detail, NT, 14, 8), nl = lodPick(detail, 10, 7, 5);
  float big = detail >= 2 ? 1.6f : (detail == 1 ? 1.2f : 1.0f);
  for (int i = 0; i < nt; i++) {
    Rng q(tf[i].seed);
    vec3 p = tf[i].p;
    if (detail == 0) {  // the woody twig from the root crown to the tuft, kinked
      vec3 root(p.x * 0.25f, -0.03f, p.z * 0.25f);
      vec3 mid = lerp(root, p, 0.5f) + vec3(q.range(-0.05f, 0.05f), q.range(0.0f, 0.06f), q.range(-0.05f, 0.05f));
      tube(m, {root, mid, p}, {0.014f * S, 0.010f * S, 0.006f * S}, 3, twig * 0.8f, twig, 1.0f, 0.4f);
    }
    float fl = flexAt(p.y, 0.6f, 0.3f) + 0.1f;
    for (int l = 0; l < nl; l++) {  // small leaves fanning out and up from the tuft
      float a = q.range(0, 2 * PI), el = q.range(-0.1f, 0.8f), L = q.range(0.13f, 0.2f) * S * big;
      vec3 d(std::cos(a) * std::cos(el), std::sin(el), std::sin(a) * std::cos(el));
      vec3 sd = normalize(cross(d, vec3(0, 1, 0))) * (L * 0.28f);
      vec3 b = p + d * (L * 0.1f), mid = p + d * (L * 0.5f), tip = p + d * L;
      vec3 c = jitterColor(q, tf[i].c, 0.1f);
      m.softTri(b, mid + sd, tip, c, fl, fl, fl + 0.05f);
      m.softTri(b, tip, mid - sd, c * 0.92f, fl, fl + 0.05f, fl);
    }
  }
  if (detail == 0) {
    vec3 berry = (r.next() & 1) ? vec3(0.55f, 0.12f, 0.14f) : vec3(0.22f, 0.24f, 0.42f);
    for (int b = 0; b < 7; b++) tetra(m, tf[b * 2].p + vec3(r.range(-0.04f, 0.04f), 0.02f, r.range(-0.04f, 0.04f)), 0.03f, berry, 0.2f);
  }
}

// ---------------------------------------------------------------- snow-laden pine
void buildSnowPine(MeshData& m, Rng& r, int detail) {
  float H = r.range(10.0f, 12.0f);
  vec3 bark(0.32f, 0.24f, 0.18f);
  vec3 needle(0.14f, 0.25f, 0.16f);
  vec3 snow(0.88f, 0.90f, 0.94f);
  int tiers = lodPick(detail, 8, 5, 3);
  int tips = lodPick(detail, 10, 8, 6);
  bool jag = detail == 0;
  tube(m, {{0, -0.5f, 0}, {0, H * 0.5f, 0}, {0, H * 0.97f, 0}}, {0.38f, 0.24f, 0.05f}, detail ? 4 : 6, bark * 0.85f, bark, H, 0.3f);
  float y0 = H * 0.16f;
  for (int t = 0; t < tiers; t++) {
    float tt = (float)t / (tiers - 1);
    float y = lerpf(y0, H * 0.8f, tt);
    float rad0 = lerpf(3.4f, 0.9f, tt) * r.range(0.9f, 1.08f) * (H / 11.0f);
    float th = std::fmin((H - y0) / tiers * (detail >= 2 ? 2.4f : 1.9f), H - y);
    vec3 apex(r.range(-0.08f, 0.08f), y + th, r.range(-0.08f, 0.08f));
    int n = jag ? tips * 2 : tips;
    // part of this tier (from its apex) hidden under the next one: the snow band starts below it, so every LOD
    // shows about the same amount of snow (LOD 0 has many overlapping tiers, LOD 2 three tall ones)
    float spacing = (H * 0.8f - y0) / (tiers - 1);
    float hidden = t < tiers - 1 ? clampf((th + rad0 * 0.22f - spacing) / (th + rad0 * 0.3f), 0.0f, 0.85f) : 0.0f;
    // Each needle face is split at the snow line: snow on the upper part, needles below. The two parts share
    // their edge exactly (no snow shell floating a few cm above the needles: that z-fought at a distance).
    std::vector<vec3> ring(n);
    std::vector<float> sk(n);  // fraction from the apex down the branch where the snow ends
    float rot = r.range(0, 2 * PI);
    for (int i = 0; i < n; i++) {
      float a = rot + (float)i / n * 2 * PI;
      bool isTip = !jag || (i & 1) == 0;
      float rr = rad0 * (isTip ? r.range(0.9f, 1.12f) : r.range(0.62f, 0.74f));
      float droop = rad0 * (isTip ? 0.32f : 0.18f) * r.range(0.8f, 1.2f);
      ring[i] = vec3(std::cos(a) * rr, y - droop, std::sin(a) * rr);
      sk[i] = hidden + (1.0f - hidden) * (isTip ? r.range(0.42f, 0.55f) : 0.36f);
    }
    vec3 c = jitterColor(r, needle, 0.08f) * lerpf(0.85f, 1.05f, tt);
    float flr = clampf(y / H, 0, 1);
    float fRing = flr * 0.6f + 0.25f, fApex = flr * flr * 0.5f;
    for (int i = 0; i < n; i++) {
      int j = (i + 1) % n;
      vec3 a = ring[i], b = ring[j];
      vec3 sa = lerp(apex, a, sk[i]), sb = lerp(apex, b, sk[j]);
      float fa = lerpf(fApex, fRing, sk[i]), fb = lerpf(fApex, fRing, sk[j]);
      vec3 cc = c * r.range(0.88f, 1.08f);
      m.flatTri(a, sa, b, cc, fRing, fa, fRing);
      m.flatTri(b, sa, sb, cc, fRing, fa, fb);
      if (detail < 2) {
        vec3 inner(0, y + th * 0.2f, 0);
        m.softTri(b, inner, a, c * 0.65f, fRing, flr * 0.3f, fRing, 2.0f);
      }
      // snow cap: the upper part of the face, normal bent upwards (soft, bright)
      vec3 sn = normalize(cross(sa - apex, sb - apex));
      if (sn.y < 0) sn = -sn;
      sn = normalize(sn + vec3(0, 0.5f, 0));
      vec3 sc = snow * r.range(0.95f, 1.0f);
      m.tri(m.add(sa, sn, sc, fa), m.add(apex, sn, sc, fApex), m.add(sb, sn, sc, fb));
    }
  }
}

// ---------------------------------------------------------------- forest mushroom cluster
void buildMushrooms(MeshData& m, Rng& r, int detail) {
  struct Mu { vec3 p; float h, cr, tilt, ta; };
  Mu mu[6];
  vec3 capA = (r.next() % 3 == 0) ? vec3(0.66f, 0.50f, 0.36f) : vec3(0.82f, 0.74f, 0.60f);
  vec3 capB = capA * vec3(0.88f, 0.84f, 0.80f);
  vec3 stemC(0.84f, 0.80f, 0.72f), gills(0.68f, 0.62f, 0.52f);
  for (int i = 0; i < 6; i++) {
    float a = r.range(0, 2 * PI), d = i == 0 ? 0.0f : r.range(0.06f, 0.24f);
    float h = i == 0 ? r.range(0.16f, 0.24f) : r.range(0.05f, 0.17f);
    mu[i] = {vec3(std::cos(a) * d, -0.02f, std::sin(a) * d), h, h * r.range(0.45f, 0.7f), r.range(0.0f, 0.25f), r.range(0, 2 * PI)};
  }
  int n = lodPick(detail, 6, 4, 3);
  int seg = lodPick(detail, 8, 6, 4);
  for (int i = 0; i < n; i++) {
    const Mu& u = mu[i];
    vec3 tiltD(std::cos(u.ta) * u.tilt, 1, std::sin(u.ta) * u.tilt);
    tiltD = normalize(tiltD);
    vec3 top = u.p + tiltD * u.h;
    float sr = u.cr * 0.25f;
    if (detail < 2) tube(m, {u.p, top}, {sr * 1.15f, sr}, lodPick(detail, 5, 4, 3), stemC * 0.9f, stemC, 1.0f, 0.0f);
    else m.flatTri(u.p - vec3(sr, 0, 0), u.p + vec3(sr, 0, 0), top, stemC, 0, 0, 0);
    // cap: rim ring, (mid ring), apex
    vec3 cc = (i & 1) ? capB : capA;
    vec3 rimC = top + vec3(0, -u.cr * 0.18f, 0), apex = top + vec3(0, u.cr * 0.5f, 0);
    std::vector<vec3> rim(seg), mid(seg);
    for (int k = 0; k < seg; k++) {
      float a = (float)k / seg * 2 * PI;
      vec3 d(std::cos(a), 0, std::sin(a));
      rim[k] = rimC + d * u.cr;
      mid[k] = top + vec3(0, u.cr * 0.28f, 0) + d * (u.cr * 0.72f);
    }
    vec3 inside = top;
    for (int k = 0; k < seg; k++) {
      int j = (k + 1) % seg;
      if (detail == 0) {
        flatTriOut(m, rim[k], rim[j], mid[j], cc, 0, 0, 0, inside);
        flatTriOut(m, rim[k], mid[j], mid[k], cc, 0, 0, 0, inside);
        flatTriOut(m, mid[k], mid[j], apex, cc * 0.9f, 0, 0, 0, inside);
        flatTriOut(m, rim[k], rim[j], top - vec3(0, u.cr * 0.08f, 0), gills, 0, 0, 0, apex + vec3(0, u.cr * 2, 0));
      } else {
        flatTriOut(m, rim[k], rim[j], apex, cc, 0, 0, 0, inside);
        if (detail == 1) flatTriOut(m, rim[k], rim[j], top - vec3(0, u.cr * 0.08f, 0), gills, 0, 0, 0, apex + vec3(0, u.cr * 2, 0));
      }
    }
  }
}

// ---------------------------------------------------------------- savanna tall grass clump
void buildTallGrass(MeshData& m, Rng& r, int detail) {
  int nb = lodPick(detail, 40, 12, 7);
  int bt = lodPick(detail, 3, 2, 1);
  vec3 cb(0.46f, 0.43f, 0.24f), cm(0.70f, 0.61f, 0.34f), ct(0.86f, 0.77f, 0.48f);
  for (int b = 0; b < nb; b++) {
    float a = r.range(0, 2 * PI), d = std::sqrt(r.uniform()) * 0.32f;
    vec3 base(std::cos(a) * d, -0.04f, std::sin(a) * d);
    float h = r.range(0.65f, 1.15f);
    float w = r.range(0.018f, 0.03f) * (detail ? 1.8f : 1.0f);
    float k = r.range(0.85f, 1.1f);
    // blades lean outward from the clump center
    float yaw = a + PI * 0.5f + r.range(-0.4f, 0.4f);
    blade(m, base, h, w, yaw, r.range(0.15f, 0.45f), cb * k, cm * k, ct * k, bt);
  }
  int ns = lodPick(detail, 8, 3, 0);
  vec3 seedC(0.80f, 0.70f, 0.46f);
  for (int s = 0; s < ns; s++) {
    float a = r.range(0, 2 * PI), d = r.range(0.0f, 0.22f);
    vec3 base(std::cos(a) * d, -0.04f, std::sin(a) * d);
    vec3 top = base + vec3(std::cos(a) * 0.15f, r.range(1.05f, 1.3f), std::sin(a) * 0.15f);
    vec3 sd(-std::sin(a) * 0.008f, 0, std::cos(a) * 0.008f);
    m.softTri(base - sd, base + sd, top, cm * 0.9f, 0, 0, 0.9f);
    // feathery seed head: elongated diamond hanging slightly
    vec3 dir = normalize(top - base);
    vec3 hs = sd * 4.0f;
    vec3 h0 = top, h1 = top + dir * 0.12f + vec3(std::cos(a) * 0.05f, 0, std::sin(a) * 0.05f), hm = (h0 + h1) * 0.5f;
    m.softTri(h0, hm + hs, h1, seedC, 0.9f, 0.95f, 1.0f);
    m.softTri(h0, h1, hm - hs, seedC * 0.92f, 0.9f, 1.0f, 0.95f);
  }
}

// ---------------------------------------------------------------- boulders
void buildBoulder(MeshData& m, Rng& r, int detail, int variant) {
  if (variant == 0) {
    // Red sandstone: stacked lathe rings, each band slightly offset -> eroded strata ledges.
    int N = lodPick(detail, 12, 8, 6);
    float sx = r.range(1.3f, 1.8f), sz = r.range(1.0f, 1.4f), H = r.range(1.3f, 1.9f);
    float rot = r.range(0, 2 * PI);
    float ph[4];
    for (int i = 0; i < 4; i++) ph[i] = r.range(0, 2 * PI);
    // profile: (height fraction, radius factor)
    static const float P0[7][2] = {{-0.25f, 0.92f}, {0.15f, 1.0f}, {0.32f, 0.93f}, {0.50f, 0.98f}, {0.68f, 0.88f}, {0.86f, 0.74f}, {1.0f, 0.42f}};
    static const float P1[4][2] = {{-0.25f, 0.95f}, {0.35f, 0.98f}, {0.75f, 0.84f}, {1.0f, 0.45f}};
    static const float P2[3][2] = {{-0.25f, 0.95f}, {0.6f, 0.92f}, {1.0f, 0.45f}};
    const float (*P)[2] = detail == 0 ? P0 : (detail == 1 ? P1 : P2);
    int K = lodPick(detail, 7, 4, 3);
    vec3 bands[3] = {vec3(0.64f, 0.38f, 0.26f), vec3(0.72f, 0.48f, 0.33f), vec3(0.56f, 0.32f, 0.22f)};
    std::vector<std::vector<vec3>> ring(K);
    for (int k = 0; k < K; k++) {
      float y = P[k][0] * H;
      float sh = (k & 1) ? 0.12f : -0.08f;  // ledge offset per band
      for (int i = 0; i < N; i++) {
        float a = rot + (float)i / N * 2 * PI;
        float irr = 1.0f + 0.10f * std::sin(a * 2 + ph[0]) + 0.07f * std::sin(a * 3 + ph[1] + k * 0.4f) + 0.04f * std::sin(a * 5 + ph[2]);
        float rr = P[k][1] * irr;
        ring[k].push_back(vec3(std::cos(a) * sx * rr + sh * 0.3f, y, std::sin(a) * sz * rr + sh * 0.2f));
      }
    }
    vec3 cen(0, H * 0.4f, 0);
    for (int k = 0; k + 1 < K; k++) {
      vec3 bc = bands[(k + (int)(ph[3] * 3)) % 3];
      for (int i = 0; i < N; i++) {
        int j = (i + 1) % N;
        vec3 c = jitterColor(r, bc, 0.05f);
        flatTriOut(m, ring[k][i], ring[k][j], ring[k + 1][j], c, 0, 0, 0, cen);
        flatTriOut(m, ring[k][i], ring[k + 1][j], ring[k + 1][i], c * 0.97f, 0, 0, 0, cen);
      }
    }
    // slightly domed top, paler (sun-bleached)
    vec3 apex(r.range(-0.15f, 0.15f), H * 1.06f, r.range(-0.15f, 0.15f));
    for (int i = 0; i < N; i++)
      flatTriOut(m, ring[K - 1][i], ring[K - 1][(i + 1) % N], apex, jitterColor(r, vec3(0.76f, 0.56f, 0.42f), 0.04f), 0, 0, 0, cen);
    return;
  }
  // Grey tundra rock with orange / pale lichen spots on exposed faces.
  vec3 rad(r.range(1.1f, 1.5f), r.range(0.75f, 1.0f), r.range(0.9f, 1.3f));
  vec3 rock(0.50f, 0.50f, 0.48f);
  vec3 spots[7];
  vec3 spotC[7];
  float spotR[7];
  for (int s = 0; s < 7; s++) {
    float a = r.range(0, 2 * PI), el = r.range(0.0f, 1.3f);
    spots[s] = vec3(std::cos(a) * std::cos(el) * rad.x, rad.y * 0.25f + std::sin(el) * rad.y, std::sin(a) * std::cos(el) * rad.z);
    spotC[s] = (s % 3 == 0) ? vec3(0.74f, 0.70f, 0.58f) : vec3(0.76f, 0.50f, 0.20f);
    spotR[s] = r.range(0.25f, 0.5f);
  }
  IcoSphere ico(lodPick(detail, 2, 1, 0));
  vec3 center(0, rad.y * 0.25f, 0);
  std::vector<vec3> p(ico.verts.size());
  for (size_t i = 0; i < p.size(); i++) {
    vec3 d = ico.verts[i];
    float k = 1.0f + r.range(-0.18f, 0.18f);
    if (d.y > 0.6f) k *= 0.92f;  // glacier-rounded, flatter top
    p[i] = center + vec3(d.x * rad.x, d.y * rad.y, d.z * rad.z) * k;
  }
  for (size_t i = 0; i < ico.faces.size(); i += 3) {
    vec3 a = p[ico.faces[i]], b = p[ico.faces[i + 1]], c = p[ico.faces[i + 2]];
    vec3 fc = jitterColor(r, rock, 0.07f);
    vec3 ctr = (a + b + c) / 3.0f;
    if (ctr.y < -0.05f) continue;  // buried: skip
    vec3 n = normalize(cross(b - a, c - a));
    fc = fc * (0.75f + 0.25f * clampf((ctr.y - center.y) / rad.y * 0.5f + 0.5f, 0, 1));
    for (int s = 0; s < 7; s++) {
      float d = length(ctr - spots[s]);
      if (d < spotR[s] && n.y > -0.2f) { fc = lerp(fc, spotC[s], 0.8f * (1.0f - d / spotR[s] * 0.5f)); break; }
    }
    m.tri(m.add(a, n, fc, 0), m.add(b, n, fc, 0), m.add(c, n, fc, 0));
  }
}

// ---------------------------------------------------------------- dispatcher
void buildPlant(int plantId, int detail, uint32_t seed, MeshData& out) {
  out.v.clear();
  out.idx.clear();
  detail = detail < 0 ? 0 : (detail > 2 ? 2 : detail);
  Rng r((uint64_t)seed * 131u + (uint64_t)plantId * 7919u + 17u);
  switch (plantId) {
    case PL_ACACIA: buildAcacia(out, r, detail); break;
    case PL_PALM: buildPalm(out, r, detail); break;
    case PL_JUNGLE_GIANT: buildJungleGiant(out, r, detail); break;
    case PL_BIG_LEAF: buildBigLeaf(out, r, detail); break;
    case PL_REEDS: buildReeds(out, r, detail); break;
    case PL_CYPRESS: buildCypress(out, r, detail); break;
    case PL_LILY_PADS: buildLilyPads(out, r, detail); break;
    case PL_DRY_BUSH: buildDryBush(out, r, detail); break;
    case PL_SUCCULENT: buildSucculent(out, r, detail); break;
    case PL_TUNDRA_SHRUB: buildTundraShrub(out, r, detail); break;
    case PL_SNOW_PINE: buildSnowPine(out, r, detail); break;
    case PL_MUSHROOMS: buildMushrooms(out, r, detail); break;
    case PL_TALL_GRASS: buildTallGrass(out, r, detail); break;
    case PL_BOULDER_RED: buildBoulder(out, r, detail, 0); break;
    case PL_BOULDER_LICHEN: buildBoulder(out, r, detail, 1); break;
    case PL_GINKGO: buildGinkgo(out, r, detail); break;
    case PL_BAOBAB: buildBaobab(out, r, detail); break;
    case PL_SCALE_TREE: buildScaleTree(out, r, detail); break;
    case PL_DRAGON_TREE: buildDragonTree(out, r, detail); break;
    case PL_BIRCH: buildBirch(out, r, detail); break;
    case PL_LARCH: buildLarch(out, r, detail); break;
    case PL_STONE_PINE: buildStonePine(out, r, detail); break;
    case PL_BEACH_GRASS: buildBeachGrass(out, r, detail); break;
    case PL_DRIFTWOOD: buildDriftwood(out, r, detail); break;
    case PL_ALPINE_FLOWERS: buildAlpineFlowers(out, r, detail); break;
    case PL_TERMITE_MOUND: buildTermiteMound(out, r, detail); break;
    case PL_HOODOO: buildHoodoo(out, r, detail); break;
    case PL_SEA_STACK: buildSeaStack(out, r, detail); break;
    case PL_ERRATIC: buildErratic(out, r, detail); break;
    case PL_KOPJE: buildKopje(out, r, detail); break;
    case PL_SEAWEED: buildSeaweed(out, r, detail); break;
    case PL_CORAL: buildCoral(out, r, detail); break;
    case PL_KELP: buildKelpStand(out, r, detail); break;
    case PL_SEA_FANS: buildSeaFans(out, r, detail); break;
    case PL_SPONGES: buildSponges(out, r, detail); break;
    case PL_SCREE: buildScree(out, r, detail); break;
    case PL_CAIRN: buildCairn(out, r, detail); break;
    case PL_EMERGENT: buildEmergent(out, r, detail); break;
    case PL_CANOPY_TREE: buildCanopyTree(out, r, detail); break;
    case PL_VINE_TREE: buildVineTree(out, r, detail); break;
    case PL_HELICONIA: buildHeliconia(out, r, detail); break;
    case PL_ICE_SPIRES: buildIceSpires(out, r, detail); break;
    case PL_SNOW_ROCK: buildSnowRock(out, r, detail); break;
    case PL_SNOWDRIFT: buildSnowdrift(out, r, detail); break;
    case PL_FROST_SHRUB: buildFrostShrub(out, r, detail); break;
    case PL_ICE_BLOCKS: buildIceBlocks(out, r, detail); break;
    case PL_MOSSY_STUMP: buildMossyStump(out, r, detail); break;
    case PL_BONES: buildBones(out, r, detail); break;
    case PL_COTTON_GRASS: buildCottonGrass(out, r, detail); break;
    case PL_SNAG: buildSnag(out, r, detail); break;
    default: break;
  }
}
