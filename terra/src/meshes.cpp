#include "meshes.h"
#include <cmath>

const SpeciesInfo SPECIES[SP_COUNT] = {
  // name           draw   lod   shadow coll  bound  height
  {"conifer_a",     780.f, 170.f, true,  0.45f, 4.5f, 17.f},
  {"conifer_b",     780.f, 170.f, true,  0.40f, 3.5f, 14.f},
  {"broadleaf_a",   780.f, 170.f, true,  0.50f, 6.0f, 13.f},
  {"broadleaf_b",   780.f, 170.f, true,  0.45f, 5.0f, 10.f},
  {"araucaria",     820.f, 190.f, true,  0.55f, 6.0f, 24.f},
  {"treefern_a",    420.f, 110.f, true,  0.25f, 3.5f, 6.f},
  {"treefern_b",    420.f, 110.f, true,  0.22f, 3.0f, 4.5f},
  {"cycad",         300.f, 90.f,  true,  0.30f, 2.0f, 2.5f},
  {"bush_a",        320.f, 90.f,  true,  0.0f,  1.8f, 2.0f},
  {"bush_b",        320.f, 90.f,  true,  0.0f,  1.4f, 1.4f},
  {"fern",          150.f, 60.f,  false, 0.0f,  1.0f, 0.9f},
  {"horsetail",     160.f, 60.f,  false, 0.0f,  0.8f, 1.8f},
  {"rock_a",        600.f, 140.f, true,  1.5f,  1.8f, 1.4f},
  {"rock_b",        600.f, 140.f, true,  0.5f,  0.9f, 0.6f},
  {"log",           260.f, 80.f,  true,  0.0f,  3.5f, 0.8f},
  {"flower_a",      110.f, 50.f,  false, 0.0f,  0.5f, 0.6f},
  {"flower_b",      110.f, 50.f,  false, 0.0f,  0.5f, 0.6f},
  {"flower_c",      110.f, 50.f,  false, 0.0f,  0.5f, 0.6f},
  {"deadtree",      700.f, 170.f, true,  0.35f, 3.0f, 10.f},
  {"grass",         70.f,  1e9f,  false, 0.0f,  0.6f, 0.6f},
};

IcoSphere::IcoSphere(int subdiv) {
  const float t = (1.0f + std::sqrt(5.0f)) / 2.0f;
  vec3 base[12] = {{-1, t, 0}, {1, t, 0}, {-1, -t, 0}, {1, -t, 0}, {0, -1, t}, {0, 1, t},
                   {0, -1, -t}, {0, 1, -t}, {t, 0, -1}, {t, 0, 1}, {-t, 0, -1}, {-t, 0, 1}};
  for (auto& b : base) verts.push_back(normalize(b));
  uint32_t f[60] = {0, 11, 5, 0, 5, 1, 0, 1, 7, 0, 7, 10, 0, 10, 11, 1, 5, 9, 5, 11, 4, 11, 10, 2, 10, 7, 6, 7, 1, 8,
                    3, 9, 4, 3, 4, 2, 3, 2, 6, 3, 6, 8, 3, 8, 9, 4, 9, 5, 2, 4, 11, 6, 2, 10, 8, 6, 7, 9, 8, 1};
  faces.assign(f, f + 60);
  for (int s = 0; s < subdiv; s++) {
    std::map<uint64_t, uint32_t> mid;
    auto midpoint = [&](uint32_t a, uint32_t b) {
      uint64_t key = a < b ? ((uint64_t)a << 32 | b) : ((uint64_t)b << 32 | a);
      auto it = mid.find(key);
      if (it != mid.end()) return it->second;
      verts.push_back(normalize((verts[a] + verts[b]) * 0.5f));
      uint32_t id = (uint32_t)verts.size() - 1;
      mid[key] = id;
      return id;
    };
    std::vector<uint32_t> nf;
    for (size_t i = 0; i < faces.size(); i += 3) {
      uint32_t a = faces[i], b = faces[i + 1], c = faces[i + 2];
      uint32_t ab = midpoint(a, b), bc = midpoint(b, c), ca = midpoint(c, a);
      uint32_t add[12] = {a, ab, ca, b, bc, ab, c, ca, bc, ab, bc, ca};
      nf.insert(nf.end(), add, add + 12);
    }
    faces.swap(nf);
  }
}

namespace {

vec3 jitterColor(Rng& r, vec3 c, float amt) {
  float k = 1.0f + r.range(-amt, amt);
  return vec3(clampf(c.x * k * (1 + r.range(-amt, amt) * 0.4f), 0, 1),
              clampf(c.y * k, 0, 1),
              clampf(c.z * k * (1 + r.range(-amt, amt) * 0.4f), 0, 1));
}

// Tapered tube along a polyline, smooth normals. flexScale: flex value at height H.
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
    float fl = clampf(path[k].y / flexH, 0.f, 1.f);
    fl = fl * fl * flexScale;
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
    float fl = clampf(top.y / flexH, 0.f, 1.f);
    uint32_t ci = m.add(top, vec3(0, 1, 0), col1, fl * fl * flexScale);
    uint32_t ring = start + (uint32_t)((n - 1) * (segs + 1));
    for (int i = 0; i < segs; i++) m.tri(ring + i, ci, ring + i + 1);
  }
}

// Displaced flat-shaded blob (foliage clump / rock)
void blob(MeshData& m, Rng& r, vec3 center, vec3 radii, int subdiv, vec3 col, float colVar,
          float displace, float flexH, float flexScale, bool soft, vec3 mossCol = vec3(-1)) {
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
    vec3 n = normalize(cross(b - a, c - a));
    // darker towards the bottom of the clump (fake occlusion)
    float yc = ((a.y + b.y + c.y) / 3.0f - center.y) / (radii.y + 1e-3f);
    fc = fc * (0.72f + 0.28f * clampf(yc * 0.5f + 0.5f, 0, 1));
    if (mossCol.x >= 0 && n.y > 0.55f) fc = lerp(fc, mossCol, smoothstepf(0.55f, 0.85f, n.y));
    auto fl = [&](vec3 q) { float f = clampf(q.y / flexH, 0, 1); return f * f * flexScale; };
    if (soft) {
      vec3 sn = normalize(n * 0.6f + normalize((a + b + c) / 3.0f - center) * 0.4f + vec3(0, 0.25f, 0));
      m.tri(m.add(a, sn, fc, fl(a)), m.add(b, sn, fc, fl(b)), m.add(c, sn, fc, fl(c)));
    } else {
      m.tri(m.add(a, n, fc, fl(a)), m.add(b, n, fc, fl(b)), m.add(c, n, fc, fl(c)));
    }
  }
}

// Arching frond with leaflets (ferns, tree ferns, cycads)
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

// ---------------------------------------------------------------- species
void buildConifer(MeshData& m, Rng& r, int detail, float H, int tiers, vec3 needle) {
  int segs = detail ? 5 : 8;
  vec3 bark(0.33f, 0.23f, 0.16f);
  std::vector<vec3> path = {{0, -0.5f, 0}, {0, H * 0.5f, 0}, {0, H * 0.95f, 0}};
  std::vector<float> rad = {0.45f, 0.28f, 0.06f};
  tube(m, path, rad, detail ? 4 : 6, bark * 0.9f, bark, H, 0.35f);
  float y0 = H * 0.22f;
  int ringN = detail ? 6 : 9;
  for (int t = 0; t < tiers; t++) {
    float tt = (float)t / (tiers - 1);
    float y = lerpf(y0, H * 0.82f, tt);
    float rad0 = lerpf(4.2f, 1.0f, tt) * r.range(0.85f, 1.1f) * (H / 16.0f);
    float th = (H - y0) / tiers * 2.0f;
    vec3 apex(r.range(-0.1f, 0.1f), y + th, r.range(-0.1f, 0.1f));
    std::vector<vec3> ring(ringN);
    float rot = r.range(0, 2 * PI);
    for (int i = 0; i < ringN; i++) {
      float a = rot + (float)i / ringN * 2 * PI;
      float rr = rad0 * r.range(0.8f, 1.15f);
      ring[i] = vec3(std::cos(a) * rr, y - rad0 * 0.25f * r.range(0.7f, 1.3f), std::sin(a) * rr);
    }
    vec3 c = jitterColor(r, needle, 0.1f) * lerpf(0.8f, 1.05f, tt);
    float flr = clampf(y / H, 0, 1);
    for (int i = 0; i < ringN; i++) {
      vec3 a = ring[i], b = ring[(i + 1) % ringN];
      // spiky mid-point between ring nodes pushes outward for a jagged look
      m.flatTri(a, apex, b, c * r.range(0.85f, 1.1f), flr * 0.6f + 0.25f, flr * flr * 0.5f, flr * 0.6f + 0.25f);
    }
    if (!detail) {  // underside skirt so tiers look full from below
      vec3 inner(0, y + th * 0.25f, 0);
      for (int i = 0; i < ringN; i++)
        m.softTri(ring[(i + 1) % ringN], inner, ring[i], c * 0.7f, flr * 0.6f + 0.25f, flr * 0.3f, flr * 0.6f + 0.25f, 2.0f);
    }
  }
  (void)segs;
}

void buildBroadleaf(MeshData& m, Rng& r, int detail, float H, vec3 leaf, int clumps) {
  vec3 bark(0.38f, 0.30f, 0.22f);
  int ts = detail ? 4 : 7;
  float lean = r.range(-0.4f, 0.4f);
  std::vector<vec3> path = {{0, -0.5f, 0}, {lean * 0.3f, H * 0.35f, 0}, {lean, H * 0.6f, lean * 0.3f}};
  std::vector<float> rad = {0.6f, 0.42f, 0.28f};
  tube(m, path, rad, ts, bark * 0.85f, bark, H, 0.15f);
  vec3 top = path.back();
  // branches
  int nb = detail >= 2 ? 2 : (detail ? 3 : 5);
  std::vector<vec3> tips;
  for (int b = 0; b < nb; b++) {
    float a = (float)b / nb * 2 * PI + r.range(-0.4f, 0.4f);
    float len = H * r.range(0.28f, 0.42f);
    vec3 start = lerp(path[1], top, r.range(0.3f, 1.0f));
    vec3 end = start + vec3(std::cos(a) * len, len * r.range(0.5f, 0.9f), std::sin(a) * len);
    tube(m, {start, (start + end) * 0.5f + vec3(0, 0.3f, 0), end}, {0.22f, 0.15f, 0.08f}, detail ? 3 : 5,
         bark, bark, H, 0.3f);
    tips.push_back(end);
  }
  tips.push_back(top + vec3(0, H * 0.25f, 0));
  int sub = detail ? 0 : 1;
  for (int c = 0; c < clumps; c++) {
    vec3 tp = tips[c % tips.size()];
    vec3 cen = tp + vec3(r.range(-1.5f, 1.5f), r.range(-0.5f, 1.2f), r.range(-1.5f, 1.5f)) * (H / 12.0f);
    float rs = r.range(2.2f, 3.4f) * (H / 12.0f);
    blob(m, r, cen, vec3(rs, rs * 0.75f, rs), sub, leaf, 0.12f, 0.25f, H, 0.6f, true);
  }
}

void buildAraucaria(MeshData& m, Rng& r, int detail, float H) {
  vec3 bark(0.40f, 0.31f, 0.24f);
  vec3 leaf(0.16f, 0.30f, 0.12f);
  tube(m, {{0, -0.5f, 0}, {0, H * 0.5f, 0}, {0, H, 0}}, {0.65f, 0.45f, 0.2f}, detail ? 5 : 8, bark * 0.8f, bark, H, 0.1f, true);
  int whorls = detail >= 2 ? 2 : (detail ? 3 : 5);
  for (int w = 0; w < whorls; w++) {
    float y = lerpf(H * 0.68f, H * 0.97f, (float)w / (whorls - 1));
    int nb = detail >= 2 ? 4 : 5;
    float len = lerpf(5.5f, 2.0f, (float)w / (whorls - 1));
    float rot = r.range(0, 2 * PI);
    for (int b = 0; b < nb; b++) {
      float a = rot + (float)b / nb * 2 * PI;
      vec3 s(0, y, 0);
      vec3 e(std::cos(a) * len, y + len * 0.15f, std::sin(a) * len);
      tube(m, {s, e}, {0.15f, 0.07f}, 3, bark, bark, H, 0.3f);
      blob(m, r, e + vec3(0, 0.3f, 0), vec3(1.7f, 0.7f, 1.7f), detail ? 0 : 1, leaf, 0.12f, 0.2f, H, 0.5f, true);
    }
  }
  blob(m, r, vec3(0, H + 0.5f, 0), vec3(2.0f, 1.0f, 2.0f), detail ? 0 : 1, leaf, 0.1f, 0.2f, H, 0.5f, true);
}

void buildTreeFern(MeshData& m, Rng& r, int detail, float H, int nFronds) {
  vec3 bark(0.28f, 0.20f, 0.13f);
  vec3 leaf(0.28f, 0.44f, 0.16f);
  float bend = r.range(-0.5f, 0.5f);
  vec3 top(bend, H, bend * 0.3f);
  tube(m, {{0, -0.3f, 0}, {bend * 0.3f, H * 0.5f, 0}, top}, {0.28f, 0.22f, 0.25f}, detail ? 4 : 6, bark, bark * 1.2f, H, 0.2f, true);
  int segs = detail >= 2 ? 3 : (detail ? 5 : 12);
  for (int f = 0; f < nFronds; f++) {
    float yaw = (float)f / nFronds * 2 * PI + r.range(-0.2f, 0.2f);
    frond(m, r, top, yaw, r.range(2.4f, 3.2f), r.range(0.5f, 0.9f), r.range(1.0f, 1.5f), 0.36f, segs, leaf, 0.2f, 1.0f);
  }
  // fiddleheads in the center
  for (int f = 0; f < 3; f++) {
    float yaw = r.range(0, 2 * PI);
    frond(m, r, top, yaw, 1.0f, 1.6f, 0.6f, 0.2f, 3, leaf * 1.2f, 0.2f, 0.5f);
  }
}

void buildCycad(MeshData& m, Rng& r, int detail) {
  vec3 bark(0.36f, 0.30f, 0.20f);
  vec3 leaf(0.27f, 0.38f, 0.17f);
  float H = r.range(1.2f, 1.8f);
  std::vector<vec3> path;
  std::vector<float> rad;
  int n = detail ? 3 : 6;
  for (int k = 0; k <= n; k++) {
    path.push_back(vec3(0, -0.3f + (H + 0.3f) * k / n, 0));
    rad.push_back(0.30f - 0.08f * k / n + ((k & 1) ? 0.035f : 0.0f));
  }
  tube(m, path, rad, detail ? 5 : 8, bark * 0.8f, bark, 3.0f, 0.05f, true);
  int nf = detail ? 9 : 16;
  for (int f = 0; f < nf; f++) {
    float yaw = (float)f / nf * 2 * PI + r.range(-0.2f, 0.2f);
    frond(m, r, vec3(0, H, 0), yaw, r.range(1.6f, 2.2f), r.range(1.5f, 2.2f), r.range(1.1f, 1.6f), 0.2f,
          detail ? 4 : 9, leaf, 0.1f, 0.6f, 0.2f);
  }
}

void buildBush(MeshData& m, Rng& r, int detail, float S, vec3 leaf, int clumps) {
  for (int c = 0; c < clumps; c++) {
    float rs = r.range(0.6f, 1.0f) * S;
    vec3 cen(r.range(-0.7f, 0.7f) * S, rs * 0.6f + r.range(0.0f, 0.4f) * S, r.range(-0.7f, 0.7f) * S);
    blob(m, r, cen, vec3(rs, rs * 0.8f, rs), detail ? 0 : 1, leaf, 0.15f, 0.3f, 2.5f * S, 0.4f, true);
  }
  // a few berries
  if (!detail && r.uniform() < 0.5f) {
    vec3 berry(0.45f, 0.10f, 0.16f);
    for (int b = 0; b < 8; b++) {
      vec3 p(r.range(-1, 1) * S, r.range(0.6f, 1.4f) * S, r.range(-1, 1) * S);
      blob(m, r, p, vec3(0.035f), 0, berry, 0.1f, 0.0f, 2.5f * S, 0.4f, false);
    }
  }
}

void buildFern(MeshData& m, Rng& r, int detail) {
  vec3 leaf(0.30f, 0.47f, 0.17f);
  int nf = detail ? 5 : 9;
  for (int f = 0; f < nf; f++) {
    float yaw = (float)f / nf * 2 * PI + r.range(-0.3f, 0.3f);
    frond(m, r, vec3(0, 0.02f, 0), yaw, r.range(0.7f, 1.0f), r.range(1.6f, 2.1f), r.range(1.3f, 1.7f), 0.13f,
          detail ? 3 : 8, leaf, 0.0f, 1.0f);
  }
}

void buildHorsetail(MeshData& m, Rng& r, int detail) {
  vec3 stem(0.40f, 0.52f, 0.22f);
  int n = detail ? 4 : 9;
  for (int s = 0; s < n; s++) {
    vec3 base(r.range(-0.35f, 0.35f), -0.1f, r.range(-0.35f, 0.35f));
    float h = r.range(0.9f, 1.8f);
    vec3 top = base + vec3(r.range(-0.15f, 0.15f), h, r.range(-0.15f, 0.15f));
    tube(m, {base, (base + top) * 0.5f, top}, {0.035f, 0.03f, 0.012f}, 4, stem * 0.8f, stem * 1.1f, 1.8f, 1.0f, true);
    if (!detail) {
      // whorls of thin needles
      for (int w = 1; w < 5; w++) {
        vec3 c = lerp(base, top, w / 5.0f);
        for (int k = 0; k < 6; k++) {
          float a = k / 6.0f * 2 * PI;
          vec3 d(std::cos(a) * 0.18f, -0.06f, std::sin(a) * 0.18f);
          float fl = clampf(c.y / 1.8f, 0, 1);
          m.softTri(c + vec3(0, 0.015f, 0), c + d, c - vec3(0, 0.015f, 0), stem * 0.9f, fl, fl, fl);
        }
      }
    }
  }
}

void buildRock(MeshData& m, Rng& r, int detail, vec3 radii) {
  vec3 rock(0.46f, 0.45f, 0.42f);
  vec3 moss(0.28f, 0.38f, 0.14f);
  blob(m, r, vec3(0, radii.y * 0.35f, 0), radii, detail >= 2 ? 0 : (detail ? 1 : 2), rock, 0.08f, 0.22f, 10.0f, 0.0f, false, moss);
}

void buildLog(MeshData& m, Rng& r, int detail) {
  vec3 bark(0.32f, 0.25f, 0.17f);
  float L = r.range(5.0f, 7.0f);
  std::vector<vec3> path = {{-L / 2, 0.35f, 0}, {0, 0.4f, 0.1f}, {L / 2, 0.3f, 0}};
  tube(m, path, {0.4f, 0.36f, 0.3f}, detail ? 5 : 8, bark, bark * 0.9f, 10.0f, 0.0f);
  // moss patches + exposed wood ends
  vec3 wood(0.62f, 0.50f, 0.34f);
  for (int e = 0; e < 2; e++) {
    vec3 c = path[e == 0 ? 0 : 2];
    float rr = e == 0 ? 0.4f : 0.3f;
    int segs = detail ? 5 : 8;
    vec3 n(e == 0 ? -1.f : 1.f, 0, 0);
    uint32_t ci = m.add(c, n, wood, 0);
    uint32_t first = (uint32_t)m.v.size();
    for (int i = 0; i <= segs; i++) {
      float a = (float)i / segs * 2 * PI;
      m.add(c + vec3(0, std::cos(a) * rr, std::sin(a) * rr), n, wood * 0.9f, 0);
    }
    for (int i = 0; i < segs; i++) {
      if (e == 0) m.tri(ci, first + i, first + i + 1);
      else m.tri(ci, first + i + 1, first + i);
    }
  }
  if (!detail) {
    vec3 moss(0.30f, 0.42f, 0.14f);
    for (int k = 0; k < 4; k++) {
      float x = r.range(-L / 2.5f, L / 2.5f);
      blob(m, r, vec3(x, 0.68f, 0), vec3(0.5f, 0.12f, 0.35f), 1, moss, 0.15f, 0.2f, 10.0f, 0.0f, true);
    }
    // a couple of fern sprouts growing on the log
    for (int k = 0; k < 2; k++) {
      float x = r.range(-L / 3, L / 3);
      for (int f = 0; f < 4; f++)
        frond(m, r, vec3(x, 0.7f, 0), r.range(0, 2 * PI), 0.5f, 1.2f, 1.2f, 0.1f, 3, vec3(0.26f, 0.5f, 0.12f), 0.0f, 0.8f);
    }
  }
}

void buildDeadTree(MeshData& m, Rng& r, int detail) {
  vec3 wood(0.45f, 0.40f, 0.34f);
  float H = r.range(7.0f, 10.0f);
  tube(m, {{0, -0.5f, 0}, {0.2f, H * 0.5f, 0}, {0.1f, H, 0.3f}}, {0.45f, 0.32f, 0.12f}, detail ? 4 : 6, wood * 0.8f, wood, H, 0.05f, true);
  int nb = detail ? 2 : 4;
  for (int b = 0; b < nb; b++) {
    float a = r.range(0, 2 * PI);
    vec3 s(0.15f, H * r.range(0.4f, 0.85f), 0);
    float len = r.range(1.5f, 3.0f);
    vec3 e = s + vec3(std::cos(a) * len, len * r.range(0.3f, 0.9f), std::sin(a) * len);
    tube(m, {s, e}, {0.14f, 0.04f}, 3, wood, wood, H, 0.1f, true);
  }
}

void buildFlower(MeshData& m, Rng& r, int detail, vec3 petal) {
  vec3 stem(0.25f, 0.45f, 0.15f);
  int n = detail ? 2 : 5;
  for (int s = 0; s < n; s++) {
    vec3 base(r.range(-0.25f, 0.25f), -0.05f, r.range(-0.25f, 0.25f));
    float h = r.range(0.25f, 0.55f);
    vec3 top = base + vec3(r.range(-0.08f, 0.08f), h, r.range(-0.08f, 0.08f));
    tube(m, {base, top}, {0.015f, 0.01f}, 3, stem, stem, 0.6f, 1.0f);
    float fl = clampf(top.y / 0.6f, 0, 1);
    int petals = detail ? 4 : 6;
    vec3 pc = jitterColor(r, petal, 0.08f);
    for (int p = 0; p < petals; p++) {
      float a = (float)p / petals * 2 * PI;
      vec3 d1(std::cos(a - 0.35f) * 0.08f, 0.02f, std::sin(a - 0.35f) * 0.08f);
      vec3 d2(std::cos(a + 0.35f) * 0.08f, 0.02f, std::sin(a + 0.35f) * 0.08f);
      m.softTri(top, top + d1, top + d2, pc, fl, fl, fl, 1.5f);
    }
    m.softTri(top + vec3(-0.02f, 0.025f, -0.02f), top + vec3(0.03f, 0.025f, 0), top + vec3(0, 0.025f, 0.03f),
              vec3(0.9f, 0.75f, 0.2f), fl, fl, fl, 2.0f);
    // leaves at the base
    for (int l = 0; l < 2; l++) {
      float a = r.range(0, 2 * PI);
      vec3 d(std::cos(a) * 0.15f, 0.06f, std::sin(a) * 0.15f);
      vec3 sd(-d.z * 0.3f, 0, d.x * 0.3f);
      m.softTri(base + vec3(0, 0.05f, 0), base + d + sd, base + d - sd + vec3(0, 0.05f, 0), stem, 0.1f, 0.4f, 0.4f);
    }
  }
}

void buildGrass(MeshData& m, Rng& r, int blades) {
  for (int b = 0; b < blades; b++) {
    vec3 base(r.range(-0.35f, 0.35f), -0.03f, r.range(-0.35f, 0.35f));
    float h = r.range(0.22f, 0.48f);
    float w = r.range(0.03f, 0.05f);
    float a = r.range(0, 2 * PI);
    vec3 side(std::cos(a), 0, std::sin(a));
    vec3 bendDir(-side.z, 0, side.x);
    float bend = r.range(0.05f, 0.25f);
    vec3 b0 = base - side * w, b1 = base + side * w;
    vec3 mid = base + vec3(0, h * 0.55f, 0) + bendDir * (bend * 0.3f);
    vec3 m0 = mid - side * (w * 0.7f), m1 = mid + side * (w * 0.7f);
    vec3 tip = base + vec3(0, h, 0) + bendDir * bend;
    vec3 cb(0.42f, 0.47f, 0.38f), cm(0.74f, 0.80f, 0.66f), ct(0.94f, 0.96f, 0.80f);
    vec3 n = normalize(vec3(0, 1, 0) + bendDir * 0.3f);
    uint32_t i0 = m.add(b0, n, cb, 0), i1 = m.add(b1, n, cb, 0);
    uint32_t i2 = m.add(m0, n, cm, 0.4f), i3 = m.add(m1, n, cm, 0.4f);
    uint32_t i4 = m.add(tip, n, ct, 1.0f);
    m.tri(i0, i1, i3); m.tri(i0, i3, i2); m.tri(i2, i3, i4);
  }
}

}  // namespace

MeshData buildSpecies(int sp, int detail, uint32_t seed) {
  MeshData m;
  Rng r(seed * 131 + sp * 7919 + 17);
  switch (sp) {
    case SP_CONIFER_A: buildConifer(m, r, detail, 17.0f, detail ? 5 : 8, vec3(0.13f, 0.27f, 0.14f)); break;
    case SP_CONIFER_B: buildConifer(m, r, detail, 13.0f, detail ? 4 : 6, vec3(0.18f, 0.30f, 0.12f)); break;
    case SP_BROADLEAF_A: buildBroadleaf(m, r, detail, 12.0f, vec3(0.25f, 0.39f, 0.15f), detail >= 2 ? 4 : (detail ? 7 : 11)); break;
    case SP_BROADLEAF_B: buildBroadleaf(m, r, detail, 9.0f, vec3(0.33f, 0.44f, 0.18f), detail >= 2 ? 3 : (detail ? 6 : 9)); break;
    case SP_ARAUCARIA: buildAraucaria(m, r, detail, 22.0f); break;
    case SP_TREEFERN_A: buildTreeFern(m, r, detail, 4.5f, detail >= 2 ? 6 : (detail ? 8 : 13)); break;
    case SP_TREEFERN_B: buildTreeFern(m, r, detail, 2.8f, detail >= 2 ? 5 : (detail ? 7 : 10)); break;
    case SP_CYCAD: buildCycad(m, r, detail); break;
    case SP_BUSH_A: buildBush(m, r, detail, 1.0f, vec3(0.24f, 0.35f, 0.15f), detail ? 3 : 5); break;
    case SP_BUSH_B: buildBush(m, r, detail, 0.7f, vec3(0.32f, 0.41f, 0.19f), detail ? 2 : 4); break;
    case SP_FERN: buildFern(m, r, detail); break;
    case SP_HORSETAIL: buildHorsetail(m, r, detail); break;
    case SP_ROCK_A: buildRock(m, r, detail, vec3(1.8f, 1.2f, 1.5f)); break;
    case SP_ROCK_B: buildRock(m, r, detail, vec3(0.7f, 0.45f, 0.6f)); break;
    case SP_LOG: buildLog(m, r, detail); break;
    case SP_FLOWER_A: buildFlower(m, r, detail, vec3(0.95f, 0.92f, 0.85f)); break;
    case SP_FLOWER_B: buildFlower(m, r, detail, vec3(0.95f, 0.75f, 0.20f)); break;
    case SP_FLOWER_C: buildFlower(m, r, detail, vec3(0.75f, 0.45f, 0.85f)); break;
    case SP_DEADTREE: buildDeadTree(m, r, detail); break;
    case SP_GRASS: buildGrass(m, r, 9); break;
    default: break;
  }
  return m;
}
