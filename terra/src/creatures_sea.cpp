// Sea and coast creatures: reef fish, plesiosaur, giant sea turtle, crab; ichthyosaur, jellyfish, ammonite (v4.2).
// Low-poly, flat-shaded, vertex-coloured meshes with the part conventions of SH_CREATURE_VS
// (see creatures_sea_land.h). Everything depends only on the seed.
#include "creatures_sea_land.h"
#include "fauna.h"
#include "meshes.h"
#include <cmath>
#include <functional>
#include <vector>

namespace {

// One cross-section of a lofted body: centre, half-width (side axis), half-heights above / below.
struct Ring {
  vec3 c;
  float w, hu, hd;
};

// Information handed to loft colour callbacks for each face.
struct Face {
  vec3 p;   // face centre
  vec3 n;   // face normal
  float t;  // 0..1 along the loft (ring index)
  float u;  // 0..1 around the ring (0 = +side axis, 0.25 = top, 0.5 = -side axis, 0.75 = bottom)
};

using ColFn = std::function<vec3(const Face&)>;
using ModFn = std::function<float(int ring, int seg)>;
// Maps a vertex position to its animation part and pivot (lets a body bend smoothly into its tail).
struct PartAt {
  int part;
  vec3 pivot;
};
using PartFn = std::function<PartAt(vec3)>;

struct SBuilder {
  CMesh& m;
  Rng& r;

  void vert(vec3 p, vec3 n, vec3 c, vec3 pivot, int part) {
    m.v.push_back({p.x, p.y, p.z, n.x, n.y, n.z, c.x, c.y, c.z, pivot.x, pivot.y, pivot.z, (float)part});
  }
  void flat(vec3 a, vec3 b, vec3 c, vec3 col, vec3 pivot, int part) {
    vec3 n = normalize(cross(b - a, c - a));
    uint32_t s = (uint32_t)m.v.size();
    vert(a, n, col, pivot, part); vert(b, n, col, pivot, part); vert(c, n, col, pivot, part);
    m.idx.insert(m.idx.end(), {s, s + 1, s + 2});
  }
  // Triangle whose normal points away from 'inside'; part / pivot taken per vertex.
  void triOut(vec3 a, vec3 b, vec3 c, vec3 inside, vec3 col, const PartFn& pf) {
    vec3 n = normalize(cross(b - a, c - a));
    if (dot(n, (a + b + c) / 3.0f - inside) < 0) { std::swap(b, c); n = -n; }
    uint32_t s = (uint32_t)m.v.size();
    vec3 p3[3] = {a, b, c};
    for (vec3 p : p3) {
      PartAt pa = pf(p);
      vert(p, n, col, pa.pivot, pa.part);
    }
    m.idx.insert(m.idx.end(), {s, s + 1, s + 2});
  }
  // Two-sided triangle / quad (thin fins and membranes)
  void flat2(vec3 a, vec3 b, vec3 c, vec3 col, vec3 pivot, int part) {
    flat(a, b, c, col, pivot, part);
    flat(a, c, b, col, pivot, part);
  }
  void quad2(vec3 a, vec3 b, vec3 c, vec3 d, vec3 col, vec3 pivot, int part) {
    flat2(a, b, c, col, pivot, part);
    flat2(a, c, d, col, pivot, part);
  }
  vec3 shadeJit(vec3 c, float amt) { return c * (1.0f + r.range(-amt, amt)); }

  // Flat-shaded lofted body through a list of rings (closed with fans at both ends).
  // The ring frame follows the spine: side = up x dir, up' = dir x side.
  void loft(const std::vector<Ring>& rings, int segs, const ColFn& col, const PartFn& pf, float shade = 0.05f,
            const ModFn& mod = nullptr) {
    size_t n = rings.size();
    std::vector<std::vector<vec3>> P(n, std::vector<vec3>(segs));
    for (size_t k = 0; k < n; k++) {
      vec3 dir = k + 1 < n ? rings[k + 1].c - rings[k].c : rings[k].c - rings[k - 1].c;
      if (k > 0 && k + 1 < n) dir = normalize(rings[k + 1].c - rings[k].c) + normalize(rings[k].c - rings[k - 1].c);
      dir = normalize(dir);
      vec3 up0 = std::fabs(dir.y) < 0.95f ? vec3(0, 1, 0) : vec3(0, 0, 1);
      vec3 side = normalize(cross(up0, dir));
      vec3 up = cross(dir, side);
      for (int i = 0; i < segs; i++) {
        float a = (float)i / segs * 2 * PI;
        float s = std::sin(a);
        float k2 = mod ? mod((int)k, i) : 1.0f;
        P[k][i] = rings[k].c + side * (std::cos(a) * rings[k].w * k2) + up * (s * (s > 0 ? rings[k].hu : rings[k].hd) * k2);
      }
    }
    auto face = [&](vec3 a, vec3 b, vec3 c, vec3 inside, float t, float u) {
      vec3 nn = normalize(cross(b - a, c - a));
      vec3 ctr = (a + b + c) / 3.0f;
      if (dot(nn, ctr - inside) < 0) nn = -nn;
      vec3 cc = shadeJit(col(Face{ctr, nn, t, u}), shade);
      triOut(a, b, c, inside, cc, pf);
    };
    for (size_t k = 0; k + 1 < n; k++) {
      vec3 inside = (rings[k].c + rings[k + 1].c) * 0.5f;
      float t = ((float)k + 0.5f) / (float)(n - 1);
      for (int i = 0; i < segs; i++) {
        int j = (i + 1) % segs;
        float u = ((float)i + 0.5f) / segs;
        face(P[k][i], P[k][j], P[k + 1][j], inside, t, u);
        face(P[k][i], P[k + 1][j], P[k + 1][i], inside, t, u);
      }
    }
    // end caps: fan to a point slightly beyond the ring centre
    for (int e = 0; e < 2; e++) {
      size_t k = e == 0 ? 0 : n - 1;
      size_t kn = e == 0 ? 1 : n - 2;
      vec3 out = normalize(rings[k].c - rings[kn].c);
      float ext = 0.35f * std::fmin(rings[k].w, std::fmin(rings[k].hu, rings[k].hd));
      vec3 tip = rings[k].c + out * ext;
      vec3 inside = rings[k].c - out * (ext + 0.01f);
      for (int i = 0; i < segs; i++) {
        int j = (i + 1) % segs;
        face(P[k][i], P[k][j], tip, inside, e == 0 ? 0.0f : 1.0f, ((float)i + 0.5f) / segs);
      }
    }
  }

  // Flat-shaded ellipsoid with optional deformation of the unit-sphere direction.
  void ellipsoid(vec3 c, vec3 rad, const ColFn& col, int part, vec3 pivot, int sub = 1, float shade = 0.05f,
                 const std::function<vec3(vec3)>& deform = nullptr) {
    IcoSphere ico(sub);
    std::vector<vec3> pv(ico.verts.size());
    for (size_t i = 0; i < ico.verts.size(); i++) {
      vec3 d = ico.verts[i];
      if (deform) d = deform(d);
      pv[i] = c + vec3(d.x * rad.x, d.y * rad.y, d.z * rad.z);
    }
    PartFn pf = [&](vec3) { return PartAt{part, pivot}; };
    for (size_t i = 0; i < ico.faces.size(); i += 3) {
      vec3 a = pv[ico.faces[i]], b = pv[ico.faces[i + 1]], d = pv[ico.faces[i + 2]];
      vec3 nn = normalize(cross(b - a, d - a));
      vec3 ctr = (a + b + d) / 3.0f;
      if (dot(nn, ctr - c) < 0) nn = -nn;
      triOut(a, b, d, c, shadeJit(col(Face{ctr, nn, 0, 0}), shade), pf);
    }
  }
  void ellipsoid(vec3 c, vec3 rad, vec3 top, vec3 bottom, int part, vec3 pivot, int sub = 1, float shade = 0.05f) {
    ellipsoid(c, rad, [&](const Face& f) { return lerp(bottom, top, smoothstepf(-0.4f, 0.4f, f.n.y)); }, part, pivot, sub,
              shade);
  }

  // Tapered tube along a polyline (smooth normals), colour lerps from c0 to c1.
  void tube(const std::vector<vec3>& path, const std::vector<float>& rad, vec3 c0, vec3 c1, int part, vec3 pivot,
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
  void cone(vec3 base, vec3 tip, float rr, vec3 col, int part, vec3 pivot, int segs = 4) {
    tube({base, tip}, {rr, rr * 0.08f}, col, col, part, pivot, segs);
  }
  void eye(vec3 c, float rr, vec3 pivot, int part, vec3 col = vec3(0.04f)) {
    ellipsoid(c, vec3(rr), col, col * 0.4f, part, pivot, 0, 0.0f);
  }
  vec3 vary(vec3 c, float amt) {
    float k = 1.0f + r.range(-amt, amt);
    return vec3(c.x * (k + r.range(-amt, amt) * 0.4f), c.y * k, c.z * (k + r.range(-amt, amt) * 0.4f));
  }
};

PartFn fixedPart(int part, vec3 pivot) {
  return [part, pivot](vec3) { return PartAt{part, pivot}; };
}

// Soft blotchy pattern in [0,1] from a position (cheap sum of sines, phase from the seed).
float blotch(vec3 p, float freq, float ph) {
  float v = std::sin(p.x * freq * 1.3f + ph) * std::sin(p.z * freq + ph * 1.7f) +
            0.6f * std::sin((p.x + p.z) * freq * 2.1f + p.y * freq * 1.6f + ph * 0.6f);
  return clampf(v * 0.5f + 0.5f, 0.0f, 1.0f);
}

// ------------------------------------------------------------------ reef fish (x10 mesh)
// variant 0: CR_FISH; 1: CR_FISH2, always a scheme different from CR_FISH's; 2: big slender fish (CR_BIGFISH)
void fishB(SBuilder& b, uint32_t seed, int variant = 0) {
  // colour schemes: 0 blue tang, 1 clownfish, 2 silver, 3 butterflyfish, 4 parrotfish, 5 grouper, 6 coelacanth
  int scheme = (int)(hash3u((int32_t)seed, CR_FISH, 0x5eafu) % 5u);  // decorrelated from nearby seeds
  if (variant == 1) scheme = (scheme + 1 + (int)(hash3u((int32_t)seed, CR_FISH2, 0x77u) % 4u)) % 5;
  if (variant == 2) scheme = 5 + (int)(hash3u((int32_t)seed, CR_BIGFISH, 0x31u) % 2u);
  vec3 top, belly, fin, tailCol, band(0.96f, 0.95f, 0.92f), dark(0.05f, 0.05f, 0.07f), iris(0.85f, 0.75f, 0.35f);
  switch (scheme) {
    case 0: top = vec3(0.08f, 0.24f, 0.66f); belly = vec3(0.22f, 0.48f, 0.86f); fin = vec3(0.06f, 0.12f, 0.35f);
            tailCol = vec3(0.98f, 0.80f, 0.10f); break;
    case 1: top = vec3(0.96f, 0.42f, 0.08f); belly = vec3(0.98f, 0.58f, 0.22f); fin = vec3(0.92f, 0.38f, 0.08f);
            tailCol = fin; break;
    case 2: top = vec3(0.30f, 0.42f, 0.52f); belly = vec3(0.86f, 0.88f, 0.90f); fin = vec3(0.70f, 0.72f, 0.66f);
            tailCol = vec3(0.92f, 0.80f, 0.30f); iris = vec3(0.92f, 0.92f, 0.88f); break;
    case 3: top = vec3(0.98f, 0.82f, 0.14f); belly = vec3(0.98f, 0.94f, 0.70f); fin = vec3(0.98f, 0.78f, 0.10f);
            tailCol = vec3(0.96f, 0.92f, 0.80f); break;
    case 4: top = vec3(0.12f, 0.62f, 0.56f); belly = vec3(0.95f, 0.58f, 0.56f); fin = vec3(0.92f, 0.46f, 0.52f);
            tailCol = vec3(0.20f, 0.70f, 0.62f); iris = vec3(0.95f, 0.62f, 0.30f); break;
    case 5: top = vec3(0.32f, 0.30f, 0.22f); belly = vec3(0.62f, 0.58f, 0.46f); fin = vec3(0.30f, 0.27f, 0.20f);
            tailCol = fin; iris = vec3(0.80f, 0.55f, 0.25f); break;
    default: top = vec3(0.12f, 0.18f, 0.32f); belly = vec3(0.26f, 0.34f, 0.46f); fin = vec3(0.14f, 0.20f, 0.34f);
             tailCol = fin; band = vec3(0.86f, 0.88f, 0.84f); iris = vec3(0.55f, 0.80f, 0.70f); break;
  }
  top = b.vary(top, 0.06f);
  belly = b.vary(belly, 0.05f);
  float ph = b.r.range(0.0f, 6.28f);
  vec3 O(0);
  const float ZP = -0.55f;  // the body bends into the tail behind this point
  const vec3 tailPiv(0, 0, ZP);
  PartFn bodyPart = [&](vec3 p) { return p.z < ZP ? PartAt{5, tailPiv} : PartAt{0, O}; };

  // body: deep, laterally flattened; rings placed so that colour bands fall on ring intervals
  std::vector<Ring> R = {
      {{0, -0.06f, 1.90f}, 0.03f, 0.04f, 0.04f}, {{0, -0.04f, 1.76f}, 0.12f, 0.20f, 0.16f},
      {{0, -0.01f, 1.56f}, 0.19f, 0.40f, 0.33f}, {{0, 0.01f, 1.30f}, 0.24f, 0.56f, 0.46f},
      {{0, 0.02f, 1.08f}, 0.26f, 0.64f, 0.54f},  {{0, 0.02f, 0.55f}, 0.27f, 0.70f, 0.60f},
      {{0, 0.01f, 0.22f}, 0.25f, 0.67f, 0.58f},  {{0, 0.0f, -0.08f}, 0.22f, 0.58f, 0.52f},
      {{0, 0.0f, -0.55f}, 0.15f, 0.40f, 0.36f},  {{0, 0.0f, -0.88f}, 0.09f, 0.22f, 0.21f},
      {{0, 0.0f, -1.05f}, 0.065f, 0.15f, 0.15f}, {{0, 0.0f, -1.20f}, 0.05f, 0.17f, 0.17f}};
  if (variant == 2)  // big fish: a slender, torpedo-like body (a bit wider, much less deep)
    for (Ring& q : R) { q.hu *= 0.58f; q.hd *= 0.58f; q.w *= 1.15f; }
  auto bodyCol = [&](const Face& f) {
    vec3 c = lerp(belly, top, smoothstepf(-0.35f, 0.45f, f.n.y + f.p.y * 0.4f));
    float z = f.p.z;
    if (z > 1.72f) return lerp(c, dark, 0.35f);  // lips
    switch (scheme) {
      case 0:  // dark sweep along the upper flank, yellow tail stalk
        if (f.p.y > 0.12f && f.p.y < 0.45f && z > -0.3f && z < 1.1f && std::fabs(f.n.x) > 0.5f) c = lerp(c, dark, 0.75f);
        if (z < -0.85f) c = tailCol;
        break;
      case 1:  // three white bands with black edges
        if ((z > 1.08f && z < 1.30f) || (z > -0.08f && z < 0.22f) || (z > -1.05f && z < -0.88f)) c = band;
        else if ((z > 1.30f && z < 1.56f) || (z > 0.22f && z < 0.55f) || (z > -0.55f && z < -0.08f)) c = lerp(c, dark, 0.12f);
        break;
      case 2:  // lateral golden stripe
        if (std::fabs(f.p.y + 0.02f) < 0.12f && std::fabs(f.n.x) > 0.6f) c = lerp(c, tailCol, 0.7f);
        break;
      case 3:  // black eye band and a false eye spot near the tail
        if (z > 1.30f && z < 1.56f) c = dark;
        if (z > -0.55f && z < -0.08f && f.p.y > 0.18f) c = lerp(c, dark, 0.85f);
        break;
      case 5:  // grouper: dark saddles and blotches
        c = lerp(c, top * 0.55f, 0.6f * blotch(f.p * 2.2f, 1.6f, ph));
        break;
      case 6:  // coelacanth: steel blue with irregular pale spots
        if (blotch(f.p * 4.5f, 3.0f, ph) > 0.72f) c = band * 0.8f;
        break;
      default:  // scale mottling
        c = lerp(c, top * 1.15f, 0.35f * blotch(f.p * 3.0f, 2.0f, ph));
        break;
    }
    return c;
  };
  b.loft(R, 10, bodyCol, bodyPart, 0.04f);

  // forked tail fin (part 5)
  {
    vec3 tc = tailCol;
    vec3 rt(0, 0.13f, -1.12f), rb(0, -0.13f, -1.12f), notch(0, 0.0f, -1.50f);
    vec3 tt(0, 0.74f, -1.86f), tb(0, -0.74f, -1.86f), mt(0, 0.42f, -1.42f), mb(0, -0.42f, -1.42f);
    vec3 edge = scheme == 1 ? dark : tc * 0.85f;
    b.flat2(rt, mt, notch, tc, tailPiv, 5);
    b.flat2(mt, tt, notch, edge, tailPiv, 5);
    b.flat2(rt, notch, rb, tc, tailPiv, 5);
    b.flat2(rb, notch, mb, tc, tailPiv, 5);
    b.flat2(mb, notch, tb, edge, tailPiv, 5);
  }
  // dorsal fin: spiny front, soft rounded rear; base follows the back
  auto topAt = [&](float z) {
    for (size_t k = 0; k + 1 < R.size(); k++)
      if (z <= R[k].c.z && z >= R[k + 1].c.z) {
        float t = (z - R[k].c.z) / (R[k + 1].c.z - R[k].c.z);
        return vec2(lerpf(R[k].c.y + R[k].hu, R[k + 1].c.y + R[k + 1].hu, t),
                    lerpf(R[k].c.y - R[k].hd, R[k + 1].c.y - R[k + 1].hd, t));
      }
    return vec2(0, 0);
  };
  {
    const int N = 6;
    float z0 = 1.15f, z1 = -0.80f;
    vec3 fc = scheme == 0 ? fin : lerp(fin, top, 0.3f);
    for (int i = 0; i < N; i++) {
      float za = lerpf(z0, z1, (float)i / N), zb = lerpf(z0, z1, (float)(i + 1) / N);
      float ha = 0.30f + 0.22f * std::sin(PI * std::fmin(1.0f, (float)i / N * 1.4f + 0.25f));
      float hb = 0.30f + 0.22f * std::sin(PI * std::fmin(1.0f, (float)(i + 1) / N * 1.4f + 0.25f));
      if (i + 1 == N) hb = 0.02f;
      vec3 ba(0, topAt(za).x - 0.05f, za), bb(0, topAt(zb).x - 0.05f, zb);
      vec3 ta(0, ba.y + ha, za - 0.16f), tb(0, bb.y + hb, zb - 0.16f);
      vec3 cc = (i & 1) ? fc : fc * 0.88f;
      if (scheme == 1) cc = (i == 0 || i + 1 == N) ? dark : cc;
      PartAt pa = bodyPart(vec3(0, 0, zb));
      b.quad2(ba, bb, tb, ta, cc, pa.pivot, pa.part);
    }
  }
  // anal fin
  {
    float za = 0.05f, zb = -0.78f;
    vec3 ba(0, topAt(za).y + 0.05f, za), bb(0, topAt(zb).y + 0.04f, zb);
    vec3 ta(0, ba.y - 0.30f, za - 0.25f), tb(0, bb.y - 0.12f, zb - 0.12f);
    b.quad2(ba, bb, tb, ta, fin * 0.95f, O, 0);
  }
  // pelvic fins and pectoral fins (pectorals on the flapping parts 7 / 8)
  for (int s = -1; s <= 1; s += 2) {
    vec3 pr(0.10f * s, topAt(0.95f).y + 0.06f, 0.95f);
    b.flat2(pr, pr + vec3(0.12f * s, -0.30f, -0.30f), pr + vec3(0.02f * s, -0.12f, -0.38f), fin, O, 0);
    vec3 piv(0.21f * s, -0.12f, 1.02f);
    int part = s > 0 ? 7 : 8;
    vec3 a = piv + vec3(0, 0.08f, 0.02f), c = piv + vec3(0.16f * s, 0.02f, -0.48f), d = piv + vec3(0.12f * s, -0.16f, -0.40f),
         e = piv + vec3(0, -0.10f, 0);
    vec3 pc = lerp(fin, belly, 0.35f);
    b.quad2(a, c, d, e, pc, piv, part);
  }
  // eyes: iris disc + pupil
  for (int s = -1; s <= 1; s += 2) {
    vec3 ec(0.175f * s, 0.15f, 1.42f);
    b.ellipsoid(ec, vec3(0.06f, 0.11f, 0.11f), iris, iris * 0.8f, 0, O, 0, 0.0f);
    b.ellipsoid(ec + vec3(0.04f * s, 0, 0.01f), vec3(0.04f, 0.066f, 0.066f), dark, dark, 0, O, 0, 0.0f);
  }
}

// ------------------------------------------------------------------ plesiosaur (~9 m)
void plesioB(SBuilder& b) {
  vec3 top(0.22f, 0.29f, 0.34f), belly(0.78f, 0.77f, 0.70f), mott(0.14f, 0.19f, 0.23f);
  if (b.r.uniform() < 0.4f) { top = vec3(0.30f, 0.32f, 0.30f); mott = vec3(0.20f, 0.22f, 0.20f); }
  top = b.vary(top, 0.06f);
  float ph = b.r.range(0.0f, 6.28f);
  vec3 O(0);
  auto skin = [&](const Face& f) {
    float k = smoothstepf(-0.45f, 0.25f, f.n.y);
    vec3 c = lerp(belly, top, k);
    float bl = blotch(f.p, 1.7f, ph);
    if (k > 0.5f && bl > 0.68f) c = lerp(c, mott, 0.7f);
    else if (k > 0.5f && bl < 0.15f) c = c * 1.18f;
    return c;
  };

  // body: broad, flat teardrop; back top ~ +0.3, belly ~ -0.75
  std::vector<Ring> body = {
      {{0, -0.06f, 2.05f}, 0.30f, 0.26f, 0.26f}, {{0, -0.10f, 1.65f}, 0.68f, 0.38f, 0.44f},
      {{0, -0.17f, 1.05f}, 0.96f, 0.46f, 0.54f}, {{0, -0.20f, 0.30f}, 1.06f, 0.50f, 0.56f},
      {{0, -0.20f, -0.45f}, 1.00f, 0.48f, 0.53f}, {{0, -0.18f, -1.15f}, 0.78f, 0.40f, 0.46f},
      {{0, -0.15f, -1.72f}, 0.48f, 0.30f, 0.33f}, {{0, -0.13f, -2.15f}, 0.24f, 0.20f, 0.21f}};
  b.loft(body, 14, skin, fixedPart(0, O), 0.04f);

  // short tail (part 5) with a small vertical fin
  vec3 tp(0, -0.13f, -2.0f);
  std::vector<vec3> tail = {tp, vec3(0, -0.15f, -2.7f), vec3(0, -0.18f, -3.3f), vec3(0, -0.21f, -3.85f)};
  b.tube(tail, {0.24f, 0.16f, 0.09f, 0.02f}, top, top * 0.85f, 5, tp, 7);
  b.flat2(vec3(0, -0.06f, -3.0f), vec3(0, 0.12f, -3.55f), vec3(0, -0.14f, -3.75f), top * 0.85f, tp, 5);
  b.flat2(vec3(0, -0.26f, -3.1f), vec3(0, -0.24f, -3.75f), vec3(0, -0.42f, -3.6f), top * 0.85f, tp, 5);

  // long neck (part 6) held low and forward in a gentle arc
  vec3 np(0, -0.06f, 1.75f);
  std::vector<vec3> neck = {vec3(0, -0.08f, 1.55f), vec3(0, 0.0f, 2.25f), vec3(0, 0.18f, 2.95f),
                            vec3(0, 0.44f, 3.6f),  vec3(0, 0.72f, 4.15f), vec3(0, 0.88f, 4.55f)};
  std::vector<Ring> nr;
  float nrad[6] = {0.42f, 0.33f, 0.26f, 0.21f, 0.17f, 0.15f};
  for (int k = 0; k < 6; k++) nr.push_back({neck[k], nrad[k], nrad[k] * 0.95f, nrad[k] * 1.05f});
  b.loft(nr, 9, skin, fixedPart(6, np), 0.03f);

  // head: flattened skull, pale jaw, teeth, eyes
  vec3 hc(0, 0.93f, 4.82f);
  b.ellipsoid(hc, vec3(0.18f, 0.145f, 0.40f), [&](const Face& f) {
    vec3 c = lerp(belly, top, smoothstepf(-0.3f, 0.3f, f.n.y));
    return c;
  }, 6, np, 1, 0.04f, [](vec3 d) {
    // narrower, pointed snout at the front
    float k = d.z > 0 ? 1.0f - 0.35f * d.z : 1.0f;
    return vec3(d.x * k, d.y * (d.z > 0 ? 1.0f - 0.25f * d.z : 1.0f), d.z);
  });
  vec3 mouth(0.08f, 0.07f, 0.065f);
  for (int s = -1; s <= 1; s += 2) {
    // dark mouth line
    b.flat2(vec3(0.115f * s, 0.89f, 4.60f), vec3(0.03f * s, 0.89f, 5.17f), vec3(0.10f * s, 0.86f, 4.62f), mouth, np, 6);
    for (int k = 0; k < 4; k++) {
      float z = 4.70f + 0.11f * k;
      float u = (z - hc.z) / 0.38f;
      float x = 0.16f * (1.0f - 0.35f * u) * std::sqrt(std::fmax(0.0f, 1.0f - u * u)) * 0.85f;
      vec3 base(x * s, 0.885f, z);
      b.cone(base, base + vec3(0.025f * s, -0.075f, 0.02f), 0.018f, vec3(0.92f, 0.90f, 0.82f), 6, np, 3);
    }
    b.eye(vec3(0.105f * s, 0.99f, 4.72f), 0.032f, np, 6);
  }

  // flippers: long hydrofoils; the front pair (parts 7 / 8) and the rear pair (9 / 10) beat up and down together,
  // the rear one a beat later
  auto flipper = [&](vec3 root, const std::vector<vec3>& offs, const std::vector<float>& chord,
                     const std::vector<float>& thick, int part) {
    std::vector<Ring> rr;
    for (size_t k = 0; k < offs.size(); k++) rr.push_back({root + offs[k], chord[k], thick[k], thick[k]});
    b.loft(rr, 8, [&](const Face& f) {
      vec3 c = lerp(belly * 0.9f, top, smoothstepf(-0.3f, 0.3f, f.n.y));
      return f.t > 0.8f ? c * 0.85f : c;
    }, fixedPart(part, root), 0.04f);
  };
  for (int s = -1; s <= 1; s += 2) {
    vec3 fr(0.78f * s, -0.42f, 0.95f);
    flipper(fr, {vec3(-0.25f * s, 0.03f, 0.0f), vec3(0.8f * s, -0.10f, -0.30f), vec3(1.6f * s, -0.18f, -0.80f),
                 vec3(2.25f * s, -0.22f, -1.35f), vec3(2.5f * s, -0.23f, -1.6f)},
            {0.36f, 0.36f, 0.30f, 0.17f, 0.05f}, {0.12f, 0.09f, 0.07f, 0.045f, 0.02f}, s > 0 ? 7 : 8);
    vec3 rr(0.62f * s, -0.45f, -1.15f);
    flipper(rr, {vec3(-0.2f * s, 0.03f, 0.05f), vec3(0.6f * s, -0.08f, -0.45f), vec3(1.15f * s, -0.14f, -1.0f),
                 vec3(1.5f * s, -0.16f, -1.45f), vec3(1.62f * s, -0.16f, -1.62f)},
            {0.30f, 0.30f, 0.24f, 0.13f, 0.04f}, {0.11f, 0.08f, 0.06f, 0.04f, 0.02f}, s > 0 ? 9 : 10);
  }
}

// ------------------------------------------------------------------ giant sea turtle (~3 m)
void turtleB(SBuilder& b) {
  vec3 shell(0.30f, 0.27f, 0.17f), ridge(0.52f, 0.47f, 0.32f), plastron(0.74f, 0.70f, 0.56f);
  vec3 skin(0.27f, 0.33f, 0.26f), skinBelly(0.56f, 0.56f, 0.44f), spot(0.48f, 0.50f, 0.38f), horn(0.24f, 0.22f, 0.18f);
  if (b.r.uniform() < 0.45f) { shell = vec3(0.25f, 0.26f, 0.19f); ridge = vec3(0.44f, 0.44f, 0.33f); }
  shell = b.vary(shell, 0.06f);
  skin = b.vary(skin, 0.05f);
  float ph = b.r.range(0.0f, 6.28f);
  vec3 O(0);
  const float Y = 0.46f;  // shell centre line height (belly resting just above the sand)

  // carapace: leathery dome with five longitudinal keels, pointed at the rear
  std::vector<Ring> sh = {
      {{0, Y + 0.03f, -1.28f}, 0.06f, 0.05f, 0.03f}, {{0, Y + 0.02f, -1.08f}, 0.40f, 0.24f, 0.10f},
      {{0, Y, -0.78f}, 0.72f, 0.40f, 0.15f},        {{0, Y, -0.38f}, 0.88f, 0.52f, 0.18f},
      {{0, Y, 0.08f}, 0.90f, 0.55f, 0.19f},         {{0, Y + 0.01f, 0.50f}, 0.80f, 0.50f, 0.18f},
      {{0, Y + 0.03f, 0.82f}, 0.58f, 0.38f, 0.15f}, {{0, Y + 0.04f, 1.0f}, 0.30f, 0.20f, 0.10f},
      {{0, Y + 0.04f, 1.06f}, 0.06f, 0.05f, 0.04f}};
  const int SEG = 20;  // index 5 = top centre; keels at 1, 3, 5, 7, 9; rim at 0 / 10
  auto isKeel = [](int i) { return i == 1 || i == 3 || i == 5 || i == 7 || i == 9; };
  b.loft(sh, SEG,
         [&](const Face& f) {
           float u = f.u * SEG;  // fractional segment index of the face centre
           if (f.u > 0.5f) return lerp(plastron, plastron * 0.85f, blotch(f.p, 3.0f, ph));
           int near = (int)std::floor(u + 0.5f);
           vec3 c = shell;
           if (isKeel(near) || isKeel((int)u) || isKeel((int)u + 1)) {
             // faces touching a keel: lighter ridge tone on the crest
             float d = std::fabs(u - std::floor(u + 0.5f));
             c = lerp(shell, ridge, isKeel(near) ? 0.75f - d : 0.2f);
           }
           if (u < 0.6f || u > 9.4f) c = c * 0.8f;  // shaded rim
           c = lerp(c, c * 0.78f, blotch(f.p, 4.0f, ph) * 0.6f);
           return c;
         },
         fixedPart(0, O), 0.04f,
         [&](int k, int i) {
           if (k == 0 || k + 1 == (int)sh.size()) return 1.0f;
           if (i == 0 || i == SEG / 2) return 1.05f;  // marginal rim overhang
           if (i > 0 && i < SEG / 2 && isKeel(i)) return 1.09f;
           return 1.0f;
         });

  auto skinCol = [&](const Face& f) {
    vec3 c = lerp(skinBelly, skin, smoothstepf(-0.4f, 0.3f, f.n.y));
    if (f.n.y > 0.0f && blotch(f.p, 9.0f, ph) > 0.8f) c = lerp(c, spot, 0.6f);
    return c;
  };
  // neck + big beaked head (part 6)
  vec3 np(0, Y + 0.04f, 0.85f);
  b.loft({{np + vec3(0, 0, -0.1f), 0.26f, 0.22f, 0.22f}, {vec3(0, Y + 0.08f, 1.12f), 0.22f, 0.20f, 0.19f},
          {vec3(0, Y + 0.11f, 1.30f), 0.20f, 0.19f, 0.18f}},
         10, skinCol, fixedPart(6, np), 0.04f);
  vec3 hc(0, Y + 0.14f, 1.48f);
  b.ellipsoid(hc, vec3(0.21f, 0.19f, 0.30f), skinCol, 6, np, 1, 0.04f, [](vec3 d) {
    return vec3(d.x * (d.z > 0 ? 1.0f - 0.3f * d.z : 1.0f), d.y, d.z);  // tapers toward the beak
  });
  // hooked beak: upper hook, lower jaw, mouth line
  b.tube({hc + vec3(0, 0.02f, 0.22f), hc + vec3(0, -0.02f, 0.34f), hc + vec3(0, -0.12f, 0.39f)},
         {0.10f, 0.07f, 0.015f}, horn * 1.3f, horn, 6, np, 6);
  b.ellipsoid(hc + vec3(0, -0.1f, 0.18f), vec3(0.14f, 0.08f, 0.17f), horn * 1.5f, horn * 1.2f, 6, np, 0);
  for (int s = -1; s <= 1; s += 2) {
    b.eye(hc + vec3(0.15f * s, 0.07f, 0.08f), 0.04f, np, 6);
    b.ellipsoid(hc + vec3(0.135f * s, 0.075f, 0.075f), vec3(0.04f, 0.035f, 0.065f), skin * 0.8f, skin * 0.8f, 6, np, 0, 0.0f);
  }

  // flippers: big front pair (7 / 8) reaching the sand, small rear pair (9 / 10) beating with them, a beat later
  auto flipper = [&](vec3 root, const std::vector<vec3>& offs, const std::vector<float>& chord,
                     const std::vector<float>& thick, int part) {
    std::vector<Ring> rr;
    for (size_t k = 0; k < offs.size(); k++) rr.push_back({root + offs[k], chord[k], thick[k], thick[k]});
    b.loft(rr, 8, [&](const Face& f) {
      vec3 c = skinCol(f);
      if (f.t > 0.15f && f.n.y > 0.3f && blotch(f.p, 7.0f, ph) > 0.65f) c = lerp(c, spot, 0.5f);
      return f.t > 0.85f ? c * 0.85f : c;
    }, fixedPart(part, root), 0.04f);
  };
  for (int s = -1; s <= 1; s += 2) {
    vec3 fr(0.62f * s, Y - 0.04f, 0.60f);
    flipper(fr, {vec3(-0.15f * s, 0.02f, 0), vec3(0.45f * s, -0.12f, -0.02f), vec3(1.0f * s, -0.28f, -0.18f),
                 vec3(1.45f * s, -0.38f, -0.48f), vec3(1.62f * s, -0.40f, -0.64f)},
            {0.26f, 0.34f, 0.33f, 0.21f, 0.06f}, {0.10f, 0.07f, 0.05f, 0.035f, 0.02f}, s > 0 ? 7 : 8);
    vec3 rr(0.48f * s, Y - 0.05f, -0.85f);
    flipper(rr, {vec3(-0.12f * s, 0.02f, 0.05f), vec3(0.32f * s, -0.15f, -0.25f), vec3(0.58f * s, -0.30f, -0.52f),
                 vec3(0.66f * s, -0.33f, -0.62f)},
            {0.18f, 0.24f, 0.16f, 0.05f}, {0.08f, 0.05f, 0.03f, 0.015f}, s > 0 ? 9 : 10);
  }
  // tiny tail (part 5)
  vec3 tp(0, Y - 0.02f, -1.1f);
  b.tube({tp, vec3(0, Y - 0.08f, -1.38f), vec3(0, Y - 0.14f, -1.52f)}, {0.09f, 0.05f, 0.01f}, skin, skin * 0.85f, 5, tp, 5);
}

// ------------------------------------------------------------------ crab (x10 mesh)
// The crab walks sideways: its eyes and claws face +X, so the engine's forward motion (+Z) is a
// sideways scuttle, and the fore-aft leg swing (rotX) lifts and plants the legs, which splay along Z.
void crabB(SBuilder& b, uint32_t seed) {
  int scheme = (int)(hash3u((int32_t)seed, CR_CRAB, 0xc4abu) % 4u);
  vec3 top, under(0.94f, 0.86f, 0.72f), legA, legB, tip(0.16f, 0.10f, 0.08f);
  switch (scheme) {
    case 0: top = vec3(0.82f, 0.28f, 0.12f); legA = vec3(0.86f, 0.40f, 0.20f); legB = vec3(0.96f, 0.66f, 0.46f); break;
    case 1: top = vec3(0.60f, 0.45f, 0.27f); legA = vec3(0.66f, 0.52f, 0.34f); legB = vec3(0.80f, 0.70f, 0.52f); break;
    case 2: top = vec3(0.92f, 0.50f, 0.16f); legA = vec3(0.95f, 0.58f, 0.24f); legB = vec3(0.98f, 0.80f, 0.56f); break;
    default: top = vec3(0.56f, 0.20f, 0.18f); legA = vec3(0.66f, 0.30f, 0.24f); legB = vec3(0.86f, 0.62f, 0.50f); break;
  }
  top = b.vary(top, 0.06f);
  legB = lerp(legA, legB, 0.55f);  // pale only toward the tips
  float ph = b.r.range(0.0f, 6.28f);
  vec3 O(0);
  vec3 speck = scheme == 1 ? vec3(0.52f, 0.40f, 0.26f) : top * 0.72f;

  // carapace: wide (along Z), flat, broader at the front (+X), with a slightly raised centre
  const vec3 cc(0, 0.80f, 0);
  b.ellipsoid(cc, vec3(0.95f, 0.36f, 1.32f),
              [&](const Face& f) {
                vec3 c = lerp(under, top, smoothstepf(-0.5f, 0.1f, f.n.y));
                if (f.n.y > 0.2f && blotch(f.p, 4.0f, ph) > 0.72f) c = lerp(c, speck, 0.7f);
                return c;
              },
              0, O, 1, 0.06f, [](vec3 d) {
                float front = d.x > 0 ? 1.0f : 0.8f;
                float wz = 1.0f - 0.22f * std::fmax(0.0f, -d.x);  // narrower toward the back
                float hy = d.y > 0 ? 1.0f : 0.5f;                  // flat underside
                return vec3(d.x * front, d.y * hy, d.z * wz);
              });
  // eight walking legs splayed along +-Z. Gait groups: A = {L1, L3, R2, R4}, B = {R1, R3, L2, L4}.
  // Crab left is -Z, right is +Z. Parts 1 & 4 share a phase, 2 & 3 the opposite one.
  float lx[4] = {0.50f, 0.15f, -0.22f, -0.55f};
  for (int s = -1; s <= 1; s += 2) {
    bool left = s < 0;
    for (int k = 0; k < 4; k++) {
      bool groupA = left ? (k % 2 == 0) : (k % 2 == 1);
      int part = groupA ? (left ? 1 : 4) : (left ? 3 : 2);
      float x = lx[k];
      float zr = 1.05f - 0.12f * std::fabs(x);
      vec3 root(x, 0.70f, zr * s);
      float splay = x * 0.9f;  // front legs reach forward, rear legs backward
      vec3 knee(x + splay * 0.45f, 1.0f, (zr + 0.72f) * s);
      vec3 foot(x + splay * 0.85f, 0.0f, (zr + 1.12f - 0.05f * k) * s);
      b.tube({root, knee, foot}, {0.17f, 0.13f, 0.045f}, legA, legB, part, root, 4);
    }
  }
  // claws: the right one (+Z) much larger
  for (int s = -1; s <= 1; s += 2) {
    bool right = s > 0;
    float k = right ? 1.12f : 0.7f;
    vec3 sh(0.78f, 0.66f, 0.55f * s);
    vec3 el(1.25f, 0.70f, (0.95f + 0.15f * k) * s);
    vec3 wr(1.70f, 0.78f, (0.70f + 0.15f * k) * s);
    b.tube({sh, el, wr}, {0.13f, 0.12f * k + 0.02f, 0.10f * k + 0.02f}, legA, top, 0, O, 5);
    vec3 pc = wr + vec3(0.30f * k, 0.04f, -0.06f * s);
    b.ellipsoid(pc, vec3(0.46f, 0.32f, 0.27f) * k, [&](const Face& f) {
      return lerp(under, top * 1.05f, smoothstepf(-0.5f, 0.2f, f.n.y));
    }, 0, O, 0, 0.05f);
    vec3 fb = pc + vec3(0.36f * k, -0.06f * k, -0.03f * s);
    b.tube({fb, fb + vec3(0.30f * k, -0.03f, -0.06f * s), fb + vec3(0.48f * k, 0.02f, -0.10f * s)},
           {0.09f * k, 0.065f * k, 0.015f}, top, tip, 0, O, 4);
    vec3 db = pc + vec3(0.30f * k, 0.15f * k, -0.02f * s);
    b.tube({db, db + vec3(0.30f * k, 0.06f * k, -0.05f * s), db + vec3(0.50f * k, -0.04f * k, -0.10f * s)},
           {0.08f * k, 0.06f * k, 0.015f}, top, tip, 0, O, 4);
  }
  // eyes on stalks
  for (int s = -1; s <= 1; s += 2) {
    vec3 a(0.80f, 0.98f, 0.28f * s), e(0.98f, 1.34f, 0.36f * s);
    b.tube({a, e}, {0.06f, 0.045f}, top, legB, 0, O, 4);
    b.eye(e + vec3(0.02f, 0.05f, 0), 0.085f, O, 0);
  }
  // mouth plate
  b.flat2(vec3(0.93f, 0.66f, -0.18f), vec3(0.93f, 0.66f, 0.18f), vec3(0.80f, 0.56f, 0.0f), legA * 0.8f, O, 0);
}


// ------------------------------------------------------------------ ichthyosaur (~3.9 m)
// Dolphin-shaped marine reptile: long thin snout, huge eyes, dorsal fin, vertical crescent tail fin that
// sweeps sideways (part 5 bends the rear body into it), front flippers 7 / 8, small rear flippers 3 / 4.
void ichthyoB(SBuilder& b) {
  vec3 top(0.18f, 0.24f, 0.31f), belly(0.82f, 0.82f, 0.78f), flank(0.42f, 0.48f, 0.54f);
  if (b.r.uniform() < 0.4f) { top = vec3(0.26f, 0.27f, 0.28f); flank = vec3(0.48f, 0.48f, 0.47f); }
  top = b.vary(top, 0.06f);
  vec3 O(0);
  const float ZP = -0.5f;
  const vec3 tailPiv(0, 0, ZP);
  PartFn bodyPart = [&](vec3 p) { return p.z < ZP ? PartAt{5, tailPiv} : PartAt{0, O}; };
  auto skin = [&](const Face& f) {
    float k = smoothstepf(-0.5f, 0.35f, f.n.y + f.p.y * 0.5f);
    vec3 c = lerp(belly, top, k);
    if (k > 0.3f && k < 0.6f && f.p.z > -1.0f && f.p.z < 1.0f) c = lerp(c, flank, 0.5f);  // pale flank streak
    return c;
  };
  std::vector<Ring> R = {
      {{0, -0.02f, 2.15f}, 0.02f, 0.02f, 0.02f}, {{0, -0.02f, 1.85f}, 0.05f, 0.05f, 0.05f},
      {{0, -0.01f, 1.55f}, 0.09f, 0.09f, 0.08f}, {{0, 0.0f, 1.30f}, 0.17f, 0.18f, 0.16f},
      {{0, 0.0f, 1.05f}, 0.25f, 0.27f, 0.25f},   {{0, 0.0f, 0.70f}, 0.33f, 0.36f, 0.36f},
      {{0, 0.0f, 0.25f}, 0.36f, 0.40f, 0.40f},   {{0, 0.0f, -0.25f}, 0.33f, 0.37f, 0.36f},
      {{0, 0.0f, -0.70f}, 0.24f, 0.27f, 0.25f},  {{0, 0.0f, -1.10f}, 0.14f, 0.15f, 0.14f},
      {{0, 0.0f, -1.45f}, 0.08f, 0.09f, 0.08f},  {{0, 0.0f, -1.70f}, 0.06f, 0.06f, 0.06f}};
  b.loft(R, 10, skin, bodyPart, 0.04f);
  // crescent tail fin (vertical, part 5)
  vec3 tc = top * 0.9f;
  vec3 root(0, 0, -1.62f), up(0, 0.78f, -2.12f), dn(0, -0.62f, -2.05f), notch(0, 0.0f, -1.85f);
  b.flat2(root, up, notch, tc, tailPiv, 5);
  b.flat2(root + vec3(0, 0.06f, 0), up, vec3(0, 0.36f, -1.80f), tc, tailPiv, 5);
  b.flat2(root, notch, dn, tc, tailPiv, 5);
  b.flat2(root - vec3(0, 0.06f, 0), vec3(0, -0.30f, -1.78f), dn, tc, tailPiv, 5);
  // dorsal fin
  b.flat2(vec3(0, 0.36f, 0.25f), vec3(0, 0.80f, -0.30f), vec3(0, 0.33f, -0.45f), top, O, 0);
  // flippers: long front paddles (7 / 8), small rear ones (3 / 4)
  for (int s = -1; s <= 1; s += 2) {
    vec3 fp(0.26f * s, -0.22f, 0.75f);
    b.quad2(fp + vec3(0, 0.03f, 0.10f), fp + vec3(0.55f * s, -0.22f, -0.12f), fp + vec3(0.58f * s, -0.26f, -0.30f),
            fp + vec3(0, -0.02f, -0.18f), lerp(top, belly, 0.3f), fp, s > 0 ? 7 : 8);
    vec3 rp(0.20f * s, -0.18f, -0.55f);
    b.quad2(rp + vec3(0, 0.02f, 0.06f), rp + vec3(0.30f * s, -0.12f, -0.10f), rp + vec3(0.30f * s, -0.14f, -0.22f),
            rp + vec3(0, -0.01f, -0.12f), lerp(top, belly, 0.3f), rp, s > 0 ? 3 : 4);
  }
  // huge eyes with a pale bony ring; dark mouth line along the snout
  for (int s = -1; s <= 1; s += 2) {
    b.ellipsoid(vec3(0.165f * s, 0.07f, 1.22f), vec3(0.03f, 0.085f, 0.085f), vec3(0.78f, 0.74f, 0.62f), vec3(0.6f, 0.56f, 0.46f),
                0, O, 0, 0.0f);
    b.eye(vec3(0.185f * s, 0.07f, 1.22f), 0.055f, O, 0);
    b.flat2(vec3(0.06f * s, -0.05f, 1.95f), vec3(0.13f * s, -0.07f, 1.40f), vec3(0.12f * s, -0.10f, 1.42f),
            vec3(0.10f, 0.10f, 0.10f), O, 0);
  }
}

// ------------------------------------------------------------------ jellyfish (~0.6 m bell)
// Bell around the vertical axis; its two halves (+X part 7, -X part 8) close and open with the pulse;
// tentacles and frilly oral arms hang below (part 6: they sway a little).
void jellyB(SBuilder& b, uint32_t seed) {
  int scheme = (int)(hash3u((int32_t)seed, 0x1e11, 0x3au) % 3u);
  vec3 bell, inner, tent;
  switch (scheme) {
    case 0: bell = vec3(0.86f, 0.78f, 0.94f); inner = vec3(0.70f, 0.42f, 0.74f); tent = vec3(0.80f, 0.66f, 0.88f); break;
    case 1: bell = vec3(0.76f, 0.88f, 0.96f); inner = vec3(0.42f, 0.60f, 0.86f); tent = vec3(0.70f, 0.82f, 0.94f); break;
    default: bell = vec3(0.98f, 0.82f, 0.70f); inner = vec3(0.90f, 0.52f, 0.36f); tent = vec3(0.96f, 0.74f, 0.60f); break;
  }
  bell = b.vary(bell, 0.04f);
  const vec3 piv(0, 0.17f, 0);
  PartFn half = [&](vec3 p) {
    if (std::fabs(p.x) < 0.005f) return PartAt{0, vec3(0)};
    return PartAt{p.x > 0 ? 7 : 8, piv};
  };
  std::vector<Ring> R = {{{0, 0.22f, 0}, 0.02f, 0.02f, 0.02f}, {{0, 0.20f, 0}, 0.13f, 0.13f, 0.13f},
                         {{0, 0.15f, 0}, 0.22f, 0.22f, 0.22f}, {{0, 0.07f, 0}, 0.28f, 0.28f, 0.28f},
                         {{0, 0.0f, 0}, 0.30f, 0.30f, 0.30f},  {{0, -0.04f, 0}, 0.27f, 0.27f, 0.27f}};
  b.loft(R, 12, [&](const Face& f) { return f.n.y < -0.3f ? lerp(bell, inner, 0.35f) : bell; }, half, 0.03f);
  // four gonad loops seen through the bell
  for (int k = 0; k < 4; k++) {
    float a = k * PI * 0.5f + PI * 0.25f;
    b.ellipsoid(vec3(std::cos(a) * 0.09f, 0.17f, std::sin(a) * 0.09f), vec3(0.06f, 0.035f, 0.06f), inner, inner, 0, vec3(0), 0, 0.0f);
  }
  const vec3 tp(0, 0, 0);
  for (int k = 0; k < 10; k++) {
    float a = k * 2 * PI / 10 + 0.2f, len = b.r.range(0.7f, 1.2f);
    vec3 r0(std::cos(a) * 0.25f, -0.03f, std::sin(a) * 0.25f);
    std::vector<vec3> path;
    for (int j = 0; j <= 4; j++) {
      float t = j / 4.0f;
      path.push_back(r0 + vec3(std::sin(t * 5.0f + a) * 0.04f, -len * t, std::cos(t * 4.0f + a) * 0.04f));
    }
    b.tube(path, {0.010f, 0.009f, 0.008f, 0.006f, 0.003f}, tent, tent * 0.9f, 6, tp, 3);
  }
  for (int k = 0; k < 4; k++) {  // frilly oral arms
    float a = k * PI * 0.5f;
    std::vector<vec3> path;
    for (int j = 0; j <= 4; j++) {
      float t = j / 4.0f;
      path.push_back(vec3(std::cos(a) * (0.03f + 0.05f * t), -0.02f - 0.55f * t, std::sin(a) * (0.03f + 0.05f * t)) +
                     vec3(std::sin(t * 7.0f + k) * 0.03f, 0, std::cos(t * 6.0f + k) * 0.03f));
    }
    b.tube(path, {0.035f, 0.045f, 0.04f, 0.03f, 0.01f}, inner, lerp(inner, tent, 0.5f), 6, tp, 5);
  }
}

// ------------------------------------------------------------------ ammonite (~0.5 m shell)
// Coiled, ribbed shell in the YZ plane, swimming shell first (+Z) by jet propulsion, tentacles trailing
// from the aperture at the back (part 6).
void ammoniteB(SBuilder& b, uint32_t seed) {
  int scheme = (int)(hash3u((int32_t)seed, 0xa770, 0x51u) % 3u);
  vec3 shell, rib, body(0.62f, 0.34f, 0.28f);
  switch (scheme) {
    case 0: shell = vec3(0.88f, 0.80f, 0.64f); rib = vec3(0.56f, 0.40f, 0.26f); break;
    case 1: shell = vec3(0.92f, 0.70f, 0.48f); rib = vec3(0.70f, 0.36f, 0.20f); break;
    default: shell = vec3(0.80f, 0.82f, 0.76f); rib = vec3(0.46f, 0.48f, 0.44f); break;
  }
  shell = b.vary(shell, 0.05f);
  vec3 O(0);
  // log spiral r = a e^(k th); the coil ends at th1 where the tube runs backwards (-Z) at the bottom
  const int N = 44, SEG = 8;
  const float th1 = 3.5f * PI, k = 0.21f, a0 = 0.25f / std::exp(k * th1);
  const vec3 ctr(0, 0.04f, 0.02f);
  auto at = [&](float th) { float r = a0 * std::exp(k * th); return ctr + vec3(0, r * std::sin(th), -r * std::cos(th)); };
  std::vector<vec3> P((size_t)(N + 1) * SEG), C(N + 1);
  for (int i = 0; i <= N; i++) {
    float th = th1 * (0.12f + 0.88f * i / N);
    vec3 c = at(th), dir = normalize(at(th + 0.01f) - c);
    vec3 side(1, 0, 0), up = cross(dir, side);
    float tr = 0.42f * a0 * std::exp(k * th);
    C[i] = c;
    for (int j = 0; j < SEG; j++) {
      float an = j * 2 * PI / SEG;
      P[(size_t)i * SEG + j] = c + side * (std::cos(an) * tr * 0.75f) + up * (std::sin(an) * tr);
    }
  }
  PartFn body0 = fixedPart(0, O);
  for (int i = 0; i < N; i++) {
    vec3 col = (i % 3 == 0) ? rib : shell;
    vec3 inside = (C[i] + C[i + 1]) * 0.5f;
    for (int j = 0; j < SEG; j++) {
      int j2 = (j + 1) % SEG;
      vec3 p00 = P[(size_t)i * SEG + j], p01 = P[(size_t)i * SEG + j2], p10 = P[(size_t)(i + 1) * SEG + j],
           p11 = P[(size_t)(i + 1) * SEG + j2];
      b.triOut(p00, p01, p11, inside, b.shadeJit(col, 0.04f), body0);
      b.triOut(p00, p11, p10, inside, b.shadeJit(col, 0.04f), body0);
    }
  }
  // aperture: dark opening, the soft body and its eyes, tentacles streaming backwards
  vec3 ap = C[N], apDir = normalize(C[N] - C[N - 1]);
  float tr = 0.42f * 0.25f;
  for (int j = 0; j < SEG; j++)
    b.triOut(P[(size_t)N * SEG + j], P[(size_t)N * SEG + (j + 1) % SEG], ap + apDir * 0.01f, ap - apDir * 0.05f,
             vec3(0.18f, 0.10f, 0.08f), body0);
  vec3 bc = ap + apDir * 0.05f;
  b.ellipsoid(bc, vec3(tr * 0.6f, tr * 0.8f, tr * 0.8f), body, body * 0.8f, 0, O, 1, 0.05f);
  for (int s = -1; s <= 1; s += 2) b.eye(bc + vec3(tr * 0.55f * s, tr * 0.3f, 0.0f), 0.018f, O, 0);
  const vec3 tp = bc;
  for (int t = 0; t < 8; t++) {
    float an = t * 2 * PI / 8;
    vec3 r0 = bc + vec3(std::cos(an) * tr * 0.4f, std::sin(an) * tr * 0.5f - 0.02f, -0.03f);
    float len = b.r.range(0.20f, 0.34f);
    vec3 dir = normalize(vec3(std::cos(an) * 0.35f, std::sin(an) * 0.3f - 0.25f, -1.0f));
    b.tube({r0, r0 + dir * len * 0.5f + vec3(0, -0.02f, 0), r0 + dir * len}, {0.012f, 0.009f, 0.003f}, body, body * 0.85f, 6, tp, 3);
  }
}
}  // namespace

CMesh buildFish(uint32_t seed) {
  CMesh m;
  Rng r(seed * 31 + CR_FISH * 1009 + 5);
  SBuilder b{m, r};
  fishB(b, seed);
  return m;
}

CMesh buildFish2(uint32_t seed) {
  CMesh m;
  Rng r(seed * 31 + CR_FISH2 * 1009 + 5);
  SBuilder b{m, r};
  fishB(b, seed, 1);
  return m;
}

CMesh buildBigFish(uint32_t seed) {
  CMesh m;
  Rng r(seed * 31 + CR_BIGFISH * 1009 + 5);
  SBuilder b{m, r};
  fishB(b, seed, 2);
  return m;
}

CMesh buildPlesio(uint32_t seed) {
  CMesh m;
  Rng r(seed * 31 + CR_PLESIO * 1009 + 5);
  SBuilder b{m, r};
  plesioB(b);
  return m;
}

CMesh buildTurtle(uint32_t seed) {
  CMesh m;
  Rng r(seed * 31 + CR_TURTLE * 1009 + 5);
  SBuilder b{m, r};
  turtleB(b);
  return m;
}

CMesh buildCrab(uint32_t seed) {
  CMesh m;
  Rng r(seed * 31 + CR_CRAB * 1009 + 5);
  SBuilder b{m, r};
  crabB(b, seed);
  return m;
}

CMesh buildIchthyo(uint32_t seed) {
  CMesh m;
  Rng r(seed * 31 + CR_ICHTHYO * 1009 + 5);
  SBuilder b{m, r};
  ichthyoB(b);
  return m;
}

CMesh buildJelly(uint32_t seed) {
  CMesh m;
  Rng r(seed * 31 + CR_JELLY * 1009 + 5);
  SBuilder b{m, r};
  jellyB(b, seed);
  return m;
}

CMesh buildAmmonite(uint32_t seed) {
  CMesh m;
  Rng r(seed * 31 + CR_AMMONITE * 1009 + 5);
  SBuilder b{m, r};
  ammoniteB(b, seed);
  return m;
}
