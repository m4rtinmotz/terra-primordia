#include "chunks.h"
#include <algorithm>
#include <cmath>
#include <unordered_set>
#include <mutex>

// Rigid species (no sway, at least half a metre tall: rocks, logs, mounds, hoodoos, ice...) collide with their
// own mesh; built once per world seed (the meshes depend on it), shared by the workers.
const std::vector<std::shared_ptr<CollisionMesh>>& speciesCollision(uint32_t seed) {
  static std::mutex mtx;
  static std::vector<std::shared_ptr<CollisionMesh>> meshes;
  static uint32_t builtFor = 0;
  std::lock_guard<std::mutex> lock(mtx);
  if (meshes.empty() || builtFor != seed) {
    meshes.assign(NSPECIES, nullptr);
    for (int sp = 0; sp < NSPECIES; sp++) {
      const SpeciesDef& d = speciesDef(sp);
      if (d.sway > 0.0f || d.boundHeight < 0.5f) continue;
      auto cm = buildCollisionMesh(buildSpeciesMesh(sp, 0, seed), 1.0f);
      if (!cm->empty()) meshes[sp] = std::move(cm);
    }
    builtFor = seed;
  }
  return meshes;
}

uint32_t hash64(int64_t x, int64_t z, uint32_t salt) {
  uint64_t h = (uint64_t)x * 0x9E3779B97F4A7C15ull ^ ((uint64_t)z + 0x632BE59BD9B4E019ull) * 0xC2B2AE3D27D4EB4Full;
  h ^= (uint64_t)salt * 0x165667B19E3779F9ull;
  h ^= h >> 31; h *= 0xBF58476D1CE4E5B9ull; h ^= h >> 29; h *= 0x94D049BB133111EBull; h ^= h >> 32;
  return (uint32_t)h;
}

// ------------------------------------------------------------------ ChunkCPU queries
float ChunkCPU::heightAt(float lx, float lz) const {
  float fx = clampf(lx / CELL, 0.0f, (float)CHUNK_CELLS - 0.0001f);
  float fz = clampf(lz / CELL, 0.0f, (float)CHUNK_CELLS - 0.0001f);
  int i = (int)fx, j = (int)fz;
  float u = fx - i, v = fz - j;
  float h00 = h[j * CV + i], h10 = h[j * CV + i + 1], h01 = h[(j + 1) * CV + i], h11 = h[(j + 1) * CV + i + 1];
  if (u > v) return h00 + (h10 - h00) * u + (h11 - h10) * v;  // same split as the mesh
  return h00 + (h11 - h01) * u + (h01 - h00) * v;
}
vec3 ChunkCPU::normalAt(float lx, float lz) const {
  float e = CELL;
  return normalize(vec3(heightAt(lx - e, lz) - heightAt(lx + e, lz), 2 * e, heightAt(lx, lz - e) - heightAt(lx, lz + e)));
}
void ChunkCPU::biomeAt(float lx, float lz, float* w) const {
  float fx = clampf((lx + 8.0f) / BG_STEP, 0.0f, BG - 1.0001f), fz = clampf((lz + 8.0f) / BG_STEP, 0.0f, BG - 1.0001f);
  int i = (int)fx, j = (int)fz;
  float u = fx - i, v = fz - j;
  const float* a = &biome[(j * BG + i) * BI_COUNT];
  const float* b = &biome[(j * BG + i + 1) * BI_COUNT];
  const float* c = &biome[((j + 1) * BG + i) * BI_COUNT];
  const float* d = &biome[((j + 1) * BG + i + 1) * BI_COUNT];
  for (int k = 0; k < BI_COUNT; k++) w[k] = (a[k] * (1 - u) + b[k] * u) * (1 - v) + (c[k] * (1 - u) + d[k] * u) * v;
}
vec3 ChunkCPU::colorAt(float lx, float lz) const {
  int i = (int)clampf(lx / CELL + 0.5f, 0, CV - 1), j = (int)clampf(lz / CELL + 0.5f, 0, CV - 1);
  const uint8_t* p = &col[(j * CV + i) * 3];
  return vec3(p[0] / 255.0f, p[1] / 255.0f, p[2] / 255.0f);
}

float ChunkCPU::matAt(float lx, float lz, int k) const {
  int i = (int)clampf(lx / CELL + 0.5f, 0, CV - 1), j = (int)clampf(lz / CELL + 0.5f, 0, CV - 1);
  return mat[(j * CV + i) * 4 + k] * (1.0f / 255.0f);
}

// ------------------------------------------------------------------ generation
namespace {

vec3 leafTint(Rng& r, float amt) {
  float y = r.range(-1, 1);
  return vec3(1.0f + r.range(-amt, amt) + y * amt * 0.5f, 1.0f + r.range(-amt, amt) * 0.7f, 1.0f + r.range(-amt, amt) - y * amt * 0.3f);
}

}  // namespace

std::shared_ptr<ChunkCPU> generateChunk(const WorldGen& gen, int64_t cx, int64_t cz) {
  auto cp = std::make_shared<ChunkCPU>();
  ChunkCPU& c = *cp;
  c.cx = cx; c.cz = cz;
  c.ox = (double)cx * CHUNK_SIZE;
  c.oz = (double)cz * CHUNK_SIZE;
  const double ox = c.ox, oz = c.oz;

  // biome grid on a global 8 m lattice (identical values on shared points between chunks)
  c.biome.resize(BG * BG * BI_COUNT);
  for (int j = 0; j < BG; j++)
    for (int i = 0; i < BG; i++) gen.biomeWeights(ox - 8.0 + i * BG_STEP, oz - 8.0 + j * BG_STEP, &c.biome[(j * BG + i) * BI_COUNT]);

  // structure sites overlapping this chunk
  gen.sitesInBox(ox - 4.0, oz - 4.0, ox + CHUNK_SIZE + 4.0, oz + CHUNK_SIZE + 4.0, c.sites);

  // heights with a 1-vertex border for normals
  const int HB = CV + 2;
  std::vector<float> hh((size_t)HB * HB), riv((size_t)HB * HB), iceA((size_t)HB * HB);
  std::vector<Macro> mac((size_t)HB * HB);
  for (int j = 0; j < HB; j++)
    for (int i = 0; i < HB; i++) {
      float lx = (i - 1) * CELL, lz = (j - 1) * CELL;
      float w[BI_COUNT];
      c.biomeAt(lx, lz, w);
      double ax = ox + lx, az = oz + lz;
      float r = 0, ic = 0;
      float h = gen.baseHeight(ax, az, w, &r, &ic, &mac[(size_t)j * HB + i]);
      if (!c.sites.empty()) h = WorldGen::applySites(c.sites, ax, az, h);
      hh[(size_t)j * HB + i] = h;
      riv[(size_t)j * HB + i] = r;
      iceA[(size_t)j * HB + i] = ic;
    }
  c.h.resize(CV * CV);
  c.col.resize(CV * CV * 3);
  c.mat.resize(CV * CV * 4);
  {
    Macro mc = gen.macro(ox + CHUNK_SIZE * 0.5, oz + CHUNK_SIZE * 0.5);
    c.temp = mc.temp;
    c.cont = mc.cont;
  }
  std::vector<vec3> nrm(CV * CV);
  c.minH = 1e9f; c.maxH = -1e9f;
  for (int j = 0; j < CV; j++)
    for (int i = 0; i < CV; i++) {
      size_t k = (size_t)(j + 1) * HB + (i + 1);
      float h = hh[k];
      c.h[j * CV + i] = h;
      c.minH = std::min(c.minH, h); c.maxH = std::max(c.maxH, h);
      vec3 n = normalize(vec3(hh[k - 1] - hh[k + 1], 2 * CELL, hh[k - HB] - hh[k + HB]));
      nrm[j * CV + i] = n;
      float w[BI_COUNT];
      c.biomeAt(i * CELL, j * CELL, w);
      Surface sf = gen.surface(ox + i * CELL, oz + j * CELL, n, h, w, riv[k], iceA[k], &mac[k]);
      uint8_t* cp = &c.col[(j * CV + i) * 3];
      cp[0] = (uint8_t)(clampf(sf.col.x, 0, 1) * 255);
      cp[1] = (uint8_t)(clampf(sf.col.y, 0, 1) * 255);
      cp[2] = (uint8_t)(clampf(sf.col.z, 0, 1) * 255);
      uint8_t* mp = &c.mat[(j * CV + i) * 4];
      mp[0] = (uint8_t)(clampf(sf.rock, 0, 1) * 255);
      mp[1] = (uint8_t)(clampf(sf.snow, 0, 1) * 255);
      mp[2] = (uint8_t)(clampf(sf.sand, 0, 1) * 255);
      mp[3] = (uint8_t)(clampf(sf.ice, 0, 1) * 255);
    }

  // terrain vertices (+ skirts)
  c.tverts.resize(CHUNK_VERTS);
  auto mk = [&](int i, int j, float yoff) {
    TerrainVtx v;
    vec3 n = nrm[j * CV + i];
    v.x = i * CELL; v.y = c.h[j * CV + i] + yoff; v.z = j * CELL;
    v.nx = (int8_t)(n.x * 127); v.ny = (int8_t)(n.y * 127); v.nz = (int8_t)(n.z * 127);
    {  // material byte: snow 0..127, or sand as negative values (they never meet)
      int sn = c.mat[(j * CV + i) * 4 + 1] / 2, sa = c.mat[(j * CV + i) * 4 + 2] / 2;
      v.nw = (int8_t)(sa > sn ? -sa : sn);
    }
    v.r = c.col[(j * CV + i) * 3]; v.g = c.col[(j * CV + i) * 3 + 1]; v.b = c.col[(j * CV + i) * 3 + 2];
    v.a = c.mat[(j * CV + i) * 4];                       // rock 0..255
    v.ice = c.mat[(j * CV + i) * 4 + 3];
    v.pad0 = v.pad1 = v.pad2 = 0;
    return v;
  };
  for (int j = 0; j < CV; j++)
    for (int i = 0; i < CV; i++) c.tverts[j * CV + i] = mk(i, j, 0);
  for (int t = 0; t < CV; t++) {
    c.tverts[CV * CV + 0 * CV + t] = mk(t, 0, -6.0f);
    c.tverts[CV * CV + 1 * CV + t] = mk(t, CHUNK_CELLS, -6.0f);
    c.tverts[CV * CV + 2 * CV + t] = mk(0, t, -6.0f);
    c.tverts[CV * CV + 3 * CV + t] = mk(CHUNK_CELLS, t, -6.0f);
  }

  // water (global level). Blocks of 8x8 cells lying entirely in deep water (open sea, big lakes) become a
  // single quad; elsewhere one quad per cell where any corner is under water.
  if (c.minH < WATER_LEVEL + 0.05f) {
    const int B = 8;
    auto H = [&](int i, int j) { return c.h[j * CV + i]; };
    auto M = [&](int i, int j) {
      float w[BI_COUNT];
      c.biomeAt(i * CELL, j * CELL, w);
      return w[BI_MARSH];
    };
    // sea coast weight from the continentalness at the chunk corners (lakes and rivers lie inland)
    float seaC[4];
    for (int k = 0; k < 4; k++)
      seaC[k] = 1.0f - smoothstepf(-0.01f, 0.05f, gen.continent(ox + (k & 1) * CHUNK_SIZE, oz + (k >> 1) * CHUNK_SIZE));
    auto SEA = [&](int i, int j) {
      float u = (float)i / CHUNK_CELLS, v = (float)j / CHUNK_CELLS;
      return lerpf(lerpf(seaC[0], seaC[1], u), lerpf(seaC[2], seaC[3], u), v);
    };
    auto quad = [&](int i0, int j0, int i1, int j1) {
      WaterVtx v00{i0 * CELL, WATER_LEVEL, j0 * CELL, WATER_LEVEL - H(i0, j0), M(i0, j0), SEA(i0, j0)};
      WaterVtx v10{i1 * CELL, WATER_LEVEL, j0 * CELL, WATER_LEVEL - H(i1, j0), M(i1, j0), SEA(i1, j0)};
      WaterVtx v01{i0 * CELL, WATER_LEVEL, j1 * CELL, WATER_LEVEL - H(i0, j1), M(i0, j1), SEA(i0, j1)};
      WaterVtx v11{i1 * CELL, WATER_LEVEL, j1 * CELL, WATER_LEVEL - H(i1, j1), M(i1, j1), SEA(i1, j1)};
      c.water.insert(c.water.end(), {v00, v01, v11, v00, v11, v10});
    };
    for (int bj = 0; bj < CHUNK_CELLS; bj += B)
      for (int bi = 0; bi < CHUNK_CELLS; bi += B) {
        float mx = -1e9f, mn = 1e9f;
        for (int j = bj; j <= bj + B; j++)
          for (int i = bi; i <= bi + B; i++) { mx = std::max(mx, H(i, j)); mn = std::min(mn, H(i, j)); }
        if (mn > WATER_LEVEL + 0.05f) continue;
        if (mx < WATER_LEVEL - 3.0f) { quad(bi, bj, bi + B, bj + B); continue; }
        for (int j = bj; j < bj + B; j++)
          for (int i = bi; i < bi + B; i++) {
            float lo = std::min(std::min(H(i, j), H(i + 1, j)), std::min(H(i, j + 1), H(i + 1, j + 1)));
            if (lo > WATER_LEVEL + 0.05f) continue;
            quad(i, j, i + 1, j + 1);
          }
      }
  }

  // structures whose centre is inside this chunk: geometry, colliders, spawns, local water discs
  TerrainQuery q = gen.query();
  for (const StructureSite& s : c.sites) {
    if (s.x < ox || s.x >= ox + CHUNK_SIZE || s.z < oz || s.z >= oz + CHUNK_SIZE) continue;
    StructPiece piece;
    piece.site = s;
    std::vector<StructSpawn> sp;
    buildStructure(s, q, piece.mesh, sp);
    float dx = (float)(s.x - ox), dz = (float)(s.z - oz);
    float mn[3] = {1e9f, 1e9f, 1e9f}, mx[3] = {-1e9f, -1e9f, -1e9f};
    for (Vtx& v : piece.mesh.v) {
      v.px += dx; v.py += s.y; v.pz += dz;
      float p[3] = {v.px, v.py, v.pz};
      for (int k = 0; k < 3; k++) { mn[k] = std::min(mn[k], p[k]); mx[k] = std::max(mx[k], p[k]); }
    }
    for (int k = 0; k < 3; k++) { piece.mn[k] = mn[k]; piece.mx[k] = mx[k]; }
    if (!piece.mesh.idx.empty()) {
      auto col = buildCollisionMesh(piece.mesh, 2.0f);
      if (!col->empty()) c.siteCol.push_back(std::move(col));
      c.structs.push_back(std::move(piece));
    }
    for (const StructSpawn& ss : sp) {
      if (ss.count <= 0) continue;
      c.siteSpawns.push_back({ss.creature, ss.x + dx, ss.z + dz, ss.count});
    }
    if (s.waterR > 0.5f) {
      // pond / tarn water: a polar grid with the true depth at every vertex (rings closer together towards the
      // shore), so the shallows, the foam fringe and the edge (depth < 0 is discarded) follow the real shoreline
      // like the sea and lakes do; it never reaches past waterR (where the swimmable water ends)
      const float RING[] = {0.0f, 0.3f, 0.52f, 0.68f, 0.78f, 0.85f, 0.9f, 0.94f, 0.97f, 1.0f};
      const int NRING = (int)(sizeof(RING) / sizeof(RING[0]));
      const int SEG = std::min(128, std::max(32, (int)(2.0f * PI * s.waterR / 2.5f)));
      auto vtx = [&](float rad, int k) {
        float a = k * 2.0f * PI / SEG, rx = std::cos(a) * rad, rz = std::sin(a) * rad;
        std::vector<StructureSite> one{s};
        float h = WorldGen::applySites(one, s.x + rx, s.z + rz, gen.baseHeight(s.x + rx, s.z + rz, nullptr, nullptr));
        float w[BI_COUNT];
        c.biomeAt(dx + rx, dz + rz, w);
        return WaterVtx{dx + rx, s.waterY, dz + rz, s.waterY - h, w[BI_MARSH]};
      };
      std::vector<WaterVtx> prev(SEG, vtx(0.0f, 0)), cur(SEG);
      for (int g = 1; g < NRING; g++) {
        for (int k = 0; k < SEG; k++) cur[k] = vtx(RING[g] * s.waterR, k);
        for (int k = 0; k < SEG; k++) {
          int k2 = (k + 1) % SEG;
          if (g == 1) c.water.insert(c.water.end(), {prev[0], cur[k2], cur[k]});
          else c.water.insert(c.water.end(), {prev[k], prev[k2], cur[k2], prev[k], cur[k2], cur[k]});
        }
        prev.swap(cur);
      }
    }
  }

  // water proximity mask on a 4 m lattice (-12..140 m) for shore plants
  const int WG = 39;
  std::vector<uint8_t> wet(WG * WG, 0);
  for (int j = 0; j < WG; j++)
    for (int i = 0; i < WG; i++) {
      double ax = ox - 12.0 + i * 4.0, az = oz - 12.0 + j * 4.0;
      float h = WorldGen::applySites(c.sites, ax, az, gen.baseHeight(ax, az, nullptr, nullptr));
      bool w = h < WATER_LEVEL;
      for (const StructureSite& s : c.sites)
        if (s.waterR > 0 && (ax - s.x) * (ax - s.x) + (az - s.z) * (az - s.z) < (double)s.waterR * s.waterR && h < s.waterY) w = true;
      wet[j * WG + i] = w;
    }
  auto nearWater = [&](float lx, float lz) {
    int ci = (int)std::floor((lx + 12.0f) / 4.0f + 0.5f), cj = (int)std::floor((lz + 12.0f) / 4.0f + 0.5f);
    for (int j = cj - 2; j <= cj + 2; j++)
      for (int i = ci - 2; i <= ci + 2; i++)
        if (i >= 0 && j >= 0 && i < WG && j < WG && wet[j * WG + i]) return true;
    return false;
  };

  // vegetation
  int nRules = 0;
  const PlaceRule* rules = placeRules(nRules);
  const auto& solid = speciesCollision(gen.seed);
  std::vector<VegInstance> per[NSPECIES][NSUBC];
  std::vector<float> perRank[NSPECIES][NSUBC];
  for (int ri = 0; ri < nRules; ri++) {
    const PlaceRule& R = rules[ri];
    const SpeciesDef& def = speciesDef(R.species);
    // cells overlapping the chunk; a candidate belongs to the chunk that contains its jittered point
    int64_t i0 = (int64_t)std::floor(ox / R.cell) - 1, i1 = (int64_t)std::ceil((ox + CHUNK_SIZE) / R.cell);
    int64_t j0 = (int64_t)std::floor(oz / R.cell) - 1, j1 = (int64_t)std::ceil((oz + CHUNK_SIZE) / R.cell);
    for (int64_t j = j0; j < j1; j++)
      for (int64_t i = i0; i < i1; i++) {
        Rng r(hash64(i, j, gen.seed * 131u + (uint32_t)ri * 7919u + 1u));
        double ax = (i + r.uniform()) * R.cell, az = (j + r.uniform()) * R.cell;
        float pr = r.uniform();
        if (ax < ox || ax >= ox + CHUNK_SIZE || az < oz || az >= oz + CHUNK_SIZE) continue;
        float lx = (float)(ax - ox), lz = (float)(az - oz);
        float w[BI_COUNT];
        c.biomeAt(lx, lz, w);
        float dens = 0;
        for (int b = 0; b < BI_COUNT; b++) dens += w[b] * R.dens[b];
        if (dens <= 0.0005f) continue;
        float h = c.heightAt(lx, lz);
        float above = h - WATER_LEVEL;
        if (above < R.minAbove || above > R.maxAbove) continue;
        vec3 n = c.normalAt(lx, lz);
        float slope = 1.0f - n.y;
        if (slope > R.maxSlope) continue;
        if ((R.flags & PF_SHORE) && !nearWater(lx, lz)) continue;
        // surface: snow, bare rock and sand exclude most plants
        float mRock = c.matAt(lx, lz, 0), mSnow = c.matAt(lx, lz, 1), mSand = c.matAt(lx, lz, 2);
        float mIce = c.matAt(lx, lz, 3);
        if ((R.flags & PF_ON_ICE) ? mIce < 0.7f : mIce > 0.05f) continue;  // only ice ridges on the lake ice
        if (above > 0) {
          if (mSnow > 0.45f && !(R.flags & PF_SNOW_OK)) continue;
          if (mRock > 0.65f && !(R.flags & PF_SLOPE)) continue;
          if (mSand > 0.4f && !(R.flags & (PF_SAND_OK | PF_BEACH))) dens *= 0.1f;
        }
        // snow-laden trees only in the mountains: on snowy ground in their tree zone (never in
        // the tundra or in lowland forests, whatever their snow patches); green conifers yield to them there.
        if (R.flags & (PF_SNOWY | PF_GREEN)) {
          float tl = WorldGen::treeLine(c.temp);
          float alpine = smoothstepf(tl - 180.0f, tl - 100.0f, h);
          float snowy = above > 0 ? smoothstepf(0.18f, 0.42f, mSnow) * alpine : 0.0f;
          dens *= (R.flags & PF_SNOWY) ? snowy : 1.0f - snowy;
          if (dens <= 0.0005f) continue;
        }
        if (R.flags & (PF_TREE | PF_ALPINE)) {
          float tl = WorldGen::treeLine(c.temp);
          if (R.flags & PF_SNOWY) dens *= 1.0f - smoothstepf(tl - 40.0f, tl + 50.0f, h);  // krummholz above the line
          else if (R.flags & PF_TREE) dens *= 1.0f - smoothstepf(tl - 110.0f, tl + 10.0f, h);
          if (R.flags & PF_ALPINE) dens *= smoothstepf(tl - 120.0f, tl - 30.0f, h);
          if (dens <= 0.0005f) continue;
        }
        if (R.flags & PF_BEACH) {
          if (mSand < 0.35f || gen.continent(ax, az) > 0.1f) continue;
        }
        if (R.flags & PF_SEA_COAST) {
          float ct = gen.continent(ax, az);
          if (ct > 0.0f || ct < -0.04f) continue;
          dens *= smoothstepf(0.15f, 0.6f, gen.rockyCoast(ax, az));  // sea stacks stand off the rocky coasts
          if (dens <= 0.0005f) continue;
        }
        if (R.flags & PF_SLOPE) dens *= clampf(0.4f + 2.5f * (slope - 0.12f), 0.3f, 2.0f);
        if (R.flags & PF_REEF) dens *= 0.35f + 1.6f * mRock;  // sea floor life gathers on the rocky reefs
        if ((R.flags & PF_ROCKY) && (dens *= smoothstepf(0.35f, 0.70f, mRock)) <= 0.0005f) continue;
        if (R.flags & (PF_FOREST | PF_OPEN)) {
          float fm = gen.forestMask(ax, az);
          // the jungle is thick everywhere: its understory only thins a little outside the forest clusters
          if (R.flags & PF_FOREST) dens *= lerpf(0.2f + 0.8f * fm, 0.6f + 0.4f * fm, w[BI_JUNGLE]);
          if (R.flags & PF_OPEN) dens *= 1.0f - 0.8f * fm;
        }
        if (R.flags & PF_MEADOW) dens *= gen.meadow(ax, az);
        if (R.flags & PF_RIVER) {
          int vi = (int)clampf(lx / CELL + 0.5f, 0, CV - 1) + 1, vj = (int)clampf(lz / CELL + 0.5f, 0, CV - 1) + 1;
          float lush = w[BI_FOREST] + w[BI_JUNGLE] + w[BI_MARSH] + 0.5f * w[BI_PLAINS];  // no ferns on snowy banks
          dens += 0.3f * riv[(size_t)vj * HB + vi] * lush;
        }
        if (pr > dens) continue;
        // keep structures clear
        bool blocked = false;
        for (const StructureSite& s : c.sites) {
          double dx = ax - s.x, dz = az - s.z;
          float k = (s.type == ST_POND) ? (def.collideRadius > 0 ? 1.0f : 0.0f) : (s.type == ST_GIANT_TREE ? 0.45f : 0.7f);
          if (s.type == ST_POND && s.waterR > 0 && (R.flags & (PF_SHORE | PF_ON_WATER))) k = 0;
          if (dx * dx + dz * dz < (double)(s.radius * k) * (s.radius * k)) { blocked = true; break; }
        }
        if (blocked) continue;
        int sp = R.species;
        if (sp == SP_FLOWER_A) {  // colour patches
          uint32_t patch = hash64((int64_t)std::floor(ax / 40.0), (int64_t)std::floor(az / 40.0), gen.seed + 99u);
          sp = SP_FLOWER_A + (int)(patch % 3u);
        }
        float s = r.range(R.scaleMin, R.scaleMax);
        float y = (R.flags & PF_ON_WATER) ? WATER_LEVEL + 0.02f : h - R.sink * s - (def.collideRadius > 0 ? slope * 1.5f : 0.0f);
        vec3 tint = (def.sss > 0) ? leafTint(r, 0.13f) : vec3(r.range(0.9f, 1.08f));
        int si = (int)clampf(lx / SUB_SIZE, 0, SUB - 1), sj = (int)clampf(lz / SUB_SIZE, 0, SUB - 1);
        per[sp][sj * SUB + si].push_back({lx, y, lz, s, r.range(0, 2 * PI), tint.x, tint.y, tint.z});
        float rank = r.uniform();
        perRank[sp][sj * SUB + si].push_back(rank);
        // colliders never depend on the density setting (the world must be identical for everyone)
        const float rot = per[sp][sj * SUB + si].back().rot;
        if (const CollisionMesh* cm = solid[sp].get()) {  // rigid prop: its own mesh
          float reach = cm->reach * s;
          c.props[sj * SUB + si].push_back({lx, y, lz, s, std::cos(rot), std::sin(rot), reach, y + cm->mn.y * s, y + cm->mx.y * s, sp});
          c.propReach = std::max(c.propReach, reach);
        } else if (def.collideRadius > 0) {  // tree: its trunk
          float cr = def.collideRadius * s, ch = def.boundHeight * s;
          c.colliders[sj * SUB + si].push_back({lx, lz, cr, y - 0.5f, y + ch, colliderTop(cr, ch)});
        }
      }
  }
  // flatten: species -> sub-cell, each sub-cell sorted by rank
  for (int sp = 0; sp < NSPECIES; sp++) {
    const SpeciesDef& def = speciesDef(sp);
    for (int b = 0; b < NSUBC; b++) {
      auto& v = per[sp][b];
      auto& rk = perRank[sp][b];
      std::vector<int> order(v.size());
      for (size_t k = 0; k < order.size(); k++) order[k] = (int)k;
      std::sort(order.begin(), order.end(), [&](int a, int bb) { return rk[a] < rk[bb] || (rk[a] == rk[bb] && a < bb); });
      SubRange& R = c.ranges[sp][b];
      R.start = (int)c.veg.size();
      R.count = (int)v.size();
      float mn[3] = {1e9f, 1e9f, 1e9f}, mx[3] = {-1e9f, -1e9f, -1e9f};
      for (int k : order) {
        const VegInstance& in = v[k];
        c.veg.push_back(in);
        c.rank.push_back(rk[k]);
        mn[0] = std::min(mn[0], in.x); mn[1] = std::min(mn[1], in.y); mn[2] = std::min(mn[2], in.z);
        mx[0] = std::max(mx[0], in.x); mx[1] = std::max(mx[1], in.y + def.boundHeight * in.scale); mx[2] = std::max(mx[2], in.z);
      }
      float pad = def.boundRadius * 1.5f;
      R.mn[0] = mn[0] - pad; R.mn[1] = mn[1] - 1.0f; R.mn[2] = mn[2] - pad;
      R.mx[0] = mx[0] + pad; R.mx[1] = mx[1] + 1.0f; R.mx[2] = mx[2] + pad;
    }
  }

  return cp;
}

std::shared_ptr<GrassCPU> generateGrass(const WorldGen& gen, const ChunkCPU& c) {
  auto gp = std::make_shared<GrassCPU>();
  GrassCPU& g = *gp;
  const float cs = 1.0f;
  std::vector<VegInstance> per[NSUBC];
  int64_t i0 = (int64_t)std::llround(c.ox / cs), j0 = (int64_t)std::llround(c.oz / cs);
  int n = (int)(CHUNK_SIZE / cs);
  for (int j = 0; j < n; j++)
    for (int i = 0; i < n; i++) {
      Rng r(hash64(i0 + i, j0 + j, gen.seed * 31u + 12345u));
      float lx = (i + r.uniform()) * cs, lz = (j + r.uniform()) * cs;
      float pr = r.uniform();
      float h = c.heightAt(lx, lz);
      if (h < WATER_LEVEL + 0.25f) continue;
      if (c.matAt(lx, lz, 1) > 0.35f || c.matAt(lx, lz, 0) > 0.55f || c.matAt(lx, lz, 2) > 0.5f || c.matAt(lx, lz, 3) > 0.05f) continue;
      vec3 nrm = c.normalAt(lx, lz);
      float slope = 1.0f - nrm.y;
      if (slope > 0.5f) continue;
      float w[BI_COUNT];
      c.biomeAt(lx, lz, w);
      vec3 tint;
      float hs, dens;
      gen.grassParams(w, tint, hs, dens);
      dens *= (1.0f - smoothstepf(0.3f, 0.5f, slope));
      if (pr > dens) continue;
      // structures keep their ground (ponds keep shore grass)
      bool blocked = false;
      for (const StructureSite& s : c.sites) {
        if (s.type == ST_POND || s.type == ST_GIANT_TREE) continue;
        double dx = c.ox + lx - s.x, dz = c.oz + lz - s.z;
        if (dx * dx + dz * dz < (double)(s.radius * 0.5f) * (s.radius * 0.5f)) { blocked = true; break; }
      }
      if (blocked) continue;
      if (pr > dens * (1.0f - 0.5f * gen.forestMask(c.ox + lx, c.oz + lz))) continue;
      vec3 gc = c.colorAt(lx, lz);
      vec3 lin(gc.x * gc.x * std::sqrt(gc.x), gc.y * gc.y * std::sqrt(gc.y), gc.z * gc.z * std::sqrt(gc.z));  // ~pow 2.5
      float k = r.range(0.95f, 1.3f);
      int si = (int)clampf(lx / SUB_SIZE, 0, SUB - 1), sj = (int)clampf(lz / SUB_SIZE, 0, SUB - 1);
      per[sj * SUB + si].push_back({lx, h - 0.02f, lz, r.range(0.65f, 1.15f) * hs, r.range(0, 2 * PI),
                                    lin.x * k * tint.x, lin.y * k * tint.y, lin.z * k * tint.z});
    }
  for (int b = 0; b < NSUBC; b++) {
    SubRange& R = g.ranges[b];
    R.start = (int)g.inst.size();
    R.count = (int)per[b].size();
    float ymin = 1e9f, ymax = -1e9f;
    for (auto& in : per[b]) { ymin = std::min(ymin, in.y); ymax = std::max(ymax, in.y); }
    int si = b % SUB, sj = b / SUB;
    R.mn[0] = si * SUB_SIZE - 1; R.mn[1] = ymin - 0.5f; R.mn[2] = sj * SUB_SIZE - 1;
    R.mx[0] = (si + 1) * SUB_SIZE + 1; R.mx[1] = ymax + 1.5f; R.mx[2] = (sj + 1) * SUB_SIZE + 1;
    g.inst.insert(g.inst.end(), per[b].begin(), per[b].end());
  }
  return gp;
}

// ------------------------------------------------------------------ distant terrain tiles
std::shared_ptr<FarTileCPU> generateFarTile(const WorldGen& gen, int level, int64_t tx, int64_t tz) {
  auto tp = std::make_shared<FarTileCPU>();
  FarTileCPU& t = *tp;
  const float size = farTileSize(level);
  t.level = level;
  t.tx = tx; t.tz = tz;
  t.ox = (double)tx * size;
  t.oz = (double)tz * size;
  const float step = size / FAR_N;
  const int HB = FAR_V + 2;
  std::vector<float> hh((size_t)HB * HB), iceA((size_t)HB * HB);
  std::vector<Macro> mac((size_t)HB * HB);
  for (int j = 0; j < HB; j++)
    for (int i = 0; i < HB; i++) {
      size_t k = (size_t)j * HB + i;
      hh[k] = gen.baseHeight(t.ox + (i - 1) * step, t.oz + (j - 1) * step, nullptr, nullptr, &iceA[k], &mac[k]);
    }
  t.minH = 1e9f; t.maxH = -1e9f;
  t.verts.resize(FAR_V * FAR_V + 4 * FAR_V);
  std::vector<float> marsh((size_t)FAR_V * FAR_V);
  for (int j = 0; j < FAR_V; j++)
    for (int i = 0; i < FAR_V; i++) {
      size_t k = (size_t)(j + 1) * HB + (i + 1);
      float h = hh[k];
      t.minH = std::min(t.minH, h); t.maxH = std::max(t.maxH, h);
      vec3 n = normalize(vec3(hh[k - 1] - hh[k + 1], 2 * step, hh[k - HB] - hh[k + HB]));
      double ax = t.ox + i * step, az = t.oz + j * step;
      float w[BI_COUNT];
      gen.biomeWeightsFrom(mac[k], w);
      marsh[(size_t)j * FAR_V + i] = w[BI_MARSH];
      Surface sf = gen.surface(ax, az, n, h, w, 0.0f, iceA[k], &mac[k]);
      TerrainVtx v;
      // slightly lower, more so for coarser levels: finer data wins wherever two of them overlap
      v.x = i * step; v.y = h - 1.5f - 3.0f * (float)level; v.z = j * step;
      v.nx = (int8_t)(n.x * 127); v.ny = (int8_t)(n.y * 127); v.nz = (int8_t)(n.z * 127);
      v.nw = (int8_t)(sf.sand > sf.snow ? -clampf(sf.sand, 0, 1) * 127 : clampf(sf.snow, 0, 1) * 127);  // snow, or -sand
      v.r = (uint8_t)(clampf(sf.col.x, 0, 1) * 255); v.g = (uint8_t)(clampf(sf.col.y, 0, 1) * 255);
      v.b = (uint8_t)(clampf(sf.col.z, 0, 1) * 255); v.a = (uint8_t)(clampf(sf.rock, 0, 1) * 255);
      v.ice = (uint8_t)(clampf(sf.ice, 0, 1) * 255);
      v.pad0 = v.pad1 = v.pad2 = 0;
      t.verts[j * FAR_V + i] = v;
    }
  auto skirt = [&](int side, int k, int i, int j) {
    TerrainVtx v = t.verts[j * FAR_V + i];
    v.y -= 40.0f * (float)(1 << (2 * level));
    t.verts[FAR_V * FAR_V + side * FAR_V + k] = v;
  };
  for (int k = 0; k < FAR_V; k++) {
    skirt(0, k, k, 0); skirt(1, k, k, FAR_N); skirt(2, k, 0, k); skirt(3, k, FAR_N, k);
  }
  // sea, lakes and rivers: one quad per 4x4 block in open water, per cell along the shores (no blocky rivers)
  if (t.minH < WATER_LEVEL) {
    const int B = 4;
    for (int bj = 0; bj < FAR_N; bj += B)
      for (int bi = 0; bi < FAR_N; bi += B) {
        float mn = 1e9f;
        for (int j = bj; j <= bj + B; j++)
          for (int i = bi; i <= bi + B; i++) mn = std::min(mn, hh[(size_t)(j + 1) * HB + i + 1]);
        if (mn >= WATER_LEVEL) continue;
        auto wv = [&](int i, int j) {
          return WaterVtx{i * step, WATER_LEVEL, j * step, WATER_LEVEL - hh[(size_t)(j + 1) * HB + i + 1],
                          marsh[(size_t)j * FAR_V + i]};
        };
        auto quad = [&](int i0, int j0, int i1, int j1) {
          WaterVtx a = wv(i0, j0), b = wv(i1, j0), c = wv(i0, j1), d = wv(i1, j1);
          t.water.insert(t.water.end(), {a, c, d, a, d, b});
        };
        float mx = -1e9f;
        for (int j = bj; j <= bj + B; j++)
          for (int i = bi; i <= bi + B; i++) mx = std::max(mx, hh[(size_t)(j + 1) * HB + i + 1]);
        if (mx < WATER_LEVEL) { quad(bi, bj, bi + B, bj + B); continue; }
        for (int j = bj; j < bj + B; j++)
          for (int i = bi; i < bi + B; i++) {
            float lo = 1e9f;
            for (int k = 0; k < 4; k++) lo = std::min(lo, hh[(size_t)(j + 1 + k / 2) * HB + i + 1 + k % 2]);
            if (lo < WATER_LEVEL) quad(i, j, i + 1, j + 1);
          }
      }
  }
  return tp;
}

void ChunkManager::freeFar(FarTile& t) {
  if (t.vao) glDeleteVertexArrays(1, &t.vao);
  if (t.vbo) glDeleteBuffers(1, &t.vbo);
  if (t.wvao) glDeleteVertexArrays(1, &t.wvao);
  if (t.wvbo) glDeleteBuffers(1, &t.wvbo);
  t.vao = t.vbo = t.wvao = t.wvbo = 0;
}

static float farDist(int level, int64_t tx, int64_t tz, double px, double pz) {
  const double T = farTileSize(level);
  double x0 = tx * T, z0 = tz * T;
  double dx = std::max(std::max(x0 - px, px - (x0 + T)), 0.0);
  double dz = std::max(std::max(z0 - pz, pz - (z0 + T)), 0.0);
  return (float)std::sqrt(dx * dx + dz * dz);
}

bool ChunkManager::farLevelReady(int level) const {
  if (farRadius[level] <= 0) return false;
  for (auto& kv : farTiles[level])
    if (kv.second.state != 2) return false;
  return true;
}

void ChunkManager::updateFar(double px, double pz, const float* radius, int maxUploads) {
  if (!farIbo) {
    auto gidx = [](int i, int j) { return (uint32_t)(j * FAR_V + i); };
    std::vector<uint32_t> idx;
    for (int j = 0; j < FAR_N; j++)
      for (int i = 0; i < FAR_N; i++) {
        uint32_t a = gidx(i, j), b = gidx(i + 1, j), c = gidx(i, j + 1), d = gidx(i + 1, j + 1);
        idx.insert(idx.end(), {a, c, d, a, d, b});
      }
    for (int k = 0; k < FAR_N; k++) {
      uint32_t e[4][2] = {{gidx(k, 0), gidx(k + 1, 0)}, {gidx(k, FAR_N), gidx(k + 1, FAR_N)},
                          {gidx(0, k), gidx(0, k + 1)}, {gidx(FAR_N, k), gidx(FAR_N, k + 1)}};
      for (int side = 0; side < 4; side++) {
        uint32_t s0 = (uint32_t)(FAR_V * FAR_V + side * FAR_V + k), s1 = s0 + 1;
        idx.insert(idx.end(), {e[side][0], e[side][1], s1, e[side][0], s1, s0});
      }
    }
    glGenBuffers(1, &farIbo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, farIbo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(idx.size() * 4), idx.data(), GL_STATIC_DRAW);
    farIdxCount = (int)idx.size();
  }
  for (int L = 0; L < FAR_LEVELS; L++) {
    farRadius[L] = radius[L];
    auto& tiles = farTiles[L];
    const float T = farTileSize(L);
    // evict
    for (auto it = tiles.begin(); it != tiles.end();) {
      if (radius[L] <= 0 || farDist(L, it->second.tx, it->second.tz, px, pz) > radius[L] + T) {
        freeFar(it->second);
        it = tiles.erase(it);
      } else ++it;
    }
    if (radius[L] <= 0) continue;
    // request (behind the chunk work: priorities are offset; nearer levels first)
    int64_t ptx = (int64_t)std::floor(px / T), ptz = (int64_t)std::floor(pz / T);
    int R = (int)std::ceil(radius[L] / T) + 1;
    {
      std::lock_guard<std::mutex> lk(mtx);
      for (int64_t dz = -R; dz <= R; dz++)
        for (int64_t dx = -R; dx <= R; dx++) {
          int64_t tx = ptx + dx, tz = ptz + dz;
          float d = farDist(L, tx, tz, px, pz);
          if (d > radius[L]) continue;
          uint64_t k = chunkKey(tx, tz);
          if (tiles.count(k)) continue;
          FarTile& t = tiles[k];
          t.level = L; t.tx = tx; t.tz = tz;
          jobs.push_back({2 + L, tx, tz, 1500.0f + 500.0f * L + d * 0.5f / (float)(1 << (2 * L)), nullptr});
        }
    }
    cv.notify_all();
    int up = 0;
    for (auto& kv : tiles) {
      FarTile& t = kv.second;
      if (t.state != 1 || up >= maxUploads) continue;
      const FarTileCPU& d = *t.cpu;
      glGenVertexArrays(1, &t.vao);
      glBindVertexArray(t.vao);
      glGenBuffers(1, &t.vbo);
      glBindBuffer(GL_ARRAY_BUFFER, t.vbo);
      glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(d.verts.size() * sizeof(TerrainVtx)), d.verts.data(), GL_STATIC_DRAW);
      glEnableVertexAttribArray(0);
      glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(TerrainVtx), (void*)0);
      glEnableVertexAttribArray(1);
      glVertexAttribPointer(1, 4, GL_BYTE, GL_TRUE, sizeof(TerrainVtx), (void*)12);
      glEnableVertexAttribArray(2);
      glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(TerrainVtx), (void*)16);
      glEnableVertexAttribArray(3);
      glVertexAttribPointer(3, 1, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(TerrainVtx), (void*)20);
      glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, farIbo);
      if (!d.water.empty()) {
        glGenVertexArrays(1, &t.wvao);
        glBindVertexArray(t.wvao);
        glGenBuffers(1, &t.wvbo);
        glBindBuffer(GL_ARRAY_BUFFER, t.wvbo);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(d.water.size() * sizeof(WaterVtx)), d.water.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(WaterVtx), (void*)0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, sizeof(WaterVtx), (void*)12);
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, sizeof(WaterVtx), (void*)16);
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(WaterVtx), (void*)20);
        t.wcount = (int)d.water.size();
      }
      glBindVertexArray(0);
      t.ox = d.ox; t.oz = d.oz; t.minH = d.minH; t.maxH = d.maxH;
      t.cpu.reset();
      t.state = 2;
      up++;
    }
  }
}

// ------------------------------------------------------------------ manager
void ChunkManager::init(const WorldGen* g, int threads) {
  propMeshes = speciesCollision(g->seed);
  gen = g;
  quit = false;
  for (int t = 0; t < std::max(1, threads); t++) workers.emplace_back([this]() { workerLoop(); });
}

void ChunkManager::shutdown() {
  {
    std::lock_guard<std::mutex> lk(mtx);
    quit = true;
    jobs.clear();
  }
  cv.notify_all();
  for (auto& t : workers) t.join();
  workers.clear();
  for (auto& kv : chunks) freeGpu(kv.second);
  chunks.clear();
  for (auto& tiles : farTiles) {
    for (auto& kv : tiles) freeFar(kv.second);
    tiles.clear();
  }
  if (farIbo) glDeleteBuffers(1, &farIbo);
  farIbo = 0;
}

void ChunkManager::workerLoop() {
  for (;;) {
    Job job;
    {
      std::unique_lock<std::mutex> lk(mtx);
      cv.wait(lk, [&]() { return quit || !jobs.empty(); });
      if (quit) return;
      size_t best = 0;
      for (size_t k = 1; k < jobs.size(); k++)
        if (jobs[k].prio < jobs[best].prio) best = k;
      job = jobs[best];
      jobs[best] = jobs.back();
      jobs.pop_back();
      running++;
    }
    Result res;
    res.type = job.type; res.cx = job.cx; res.cz = job.cz;
    if (job.type == 0) res.chunk = generateChunk(*gen, job.cx, job.cz);
    else if (job.type >= 2) res.far = generateFarTile(*gen, job.type - 2, job.cx, job.cz);
    else if (job.src) res.grass = generateGrass(*gen, *job.src);
    {
      std::lock_guard<std::mutex> lk(mtx);
      results.push_back(std::move(res));
      running--;
    }
  }
}

static float chunkDist(int64_t cx, int64_t cz, double px, double pz) {
  double x0 = cx * (double)CHUNK_SIZE, z0 = cz * (double)CHUNK_SIZE;
  double dx = std::max(std::max(x0 - px, px - (x0 + CHUNK_SIZE)), 0.0);
  double dz = std::max(std::max(z0 - pz, pz - (z0 + CHUNK_SIZE)), 0.0);
  return (float)std::sqrt(dx * dx + dz * dz);
}

int ChunkManager::update(double px, double pz, float loadRadius, float grassRadius, int maxUploads) {
  int64_t pcx = (int64_t)std::floor(px / CHUNK_SIZE), pcz = (int64_t)std::floor(pz / CHUNK_SIZE);
  int R = (int)std::ceil(loadRadius / CHUNK_SIZE) + 1;
  bool changed = false;
  for (int64_t dz = -R; dz <= R; dz++)
    for (int64_t dx = -R; dx <= R; dx++) {
      int64_t cx = pcx + dx, cz = pcz + dz;
      if (chunkDist(cx, cz, px, pz) > loadRadius) continue;
      uint64_t k = chunkKey(cx, cz);
      if (chunks.find(k) == chunks.end()) {
        Chunk& c = chunks[k];
        c.cx = cx; c.cz = cz; c.state = Chunk::QUEUED;
        changed = true;
      }
    }
  // collect finished work
  std::vector<Result> done;
  {
    std::lock_guard<std::mutex> lk(mtx);
    done.swap(results);
  }
  for (Result& r : done) {
    if (r.type >= 2) {
      auto& tiles = farTiles[r.type - 2];
      auto ft = tiles.find(chunkKey(r.cx, r.cz));
      if (ft != tiles.end() && ft->second.state == 0) { ft->second.cpu = r.far; ft->second.state = 1; }
      continue;
    }
    auto it = chunks.find(chunkKey(r.cx, r.cz));
    if (it == chunks.end()) continue;
    Chunk& c = it->second;
    if (r.type == 0) {
      if (c.state == Chunk::QUEUED || c.state == Chunk::RUNNING) { c.cpu = r.chunk; c.state = Chunk::READY; }
    } else if (c.grassState == 1 && r.grass) {
      c.grass = r.grass;
      c.grassState = 2;
    }
  }
  // evict far chunks
  for (auto it = chunks.begin(); it != chunks.end();) {
    Chunk& c = it->second;
    float d = chunkDist(c.cx, c.cz, px, pz);
    if (d > loadRadius + 2 * CHUNK_SIZE) {
      freeGpu(c);
      it = chunks.erase(it);
      changed = true;
      continue;
    }
    // grass lifetime
    if (c.grassState >= 2 && d > grassRadius + 2 * CHUNK_SIZE) {
      if (c.grassVbo) glDeleteBuffers(1, &c.grassVbo);
      c.grassVbo = 0;
      c.grass.reset();
      c.grassState = 0;
    }
    ++it;
  }
  // (re)prioritise work
  double moved = std::fabs(px - lastPx) + std::fabs(pz - lastPz);
  if (changed || moved > 12.0) {
    lastPx = px; lastPz = pz;
    std::lock_guard<std::mutex> lk(mtx);
    std::unordered_set<uint64_t> inQueue;
    std::vector<Job> keep;
    for (const Job& j : jobs) {
      if (j.type >= 2) { if (farTiles[j.type - 2].count(chunkKey(j.cx, j.cz))) keep.push_back(j); continue; }
      auto it = chunks.find(chunkKey(j.cx, j.cz));
      if (it == chunks.end()) continue;
      if (j.type == 0 && it->second.state != Chunk::QUEUED) continue;
      Job nj = j;
      nj.prio = chunkDist(j.cx, j.cz, px, pz) + (j.type == 1 ? -40.0f : 0.0f);
      keep.push_back(nj);
      if (j.type == 0) inQueue.insert(chunkKey(j.cx, j.cz));
    }
    jobs.swap(keep);
    for (auto& kv : chunks) {
      Chunk& c = kv.second;
      if (c.state == Chunk::QUEUED && !inQueue.count(kv.first)) {
        jobs.push_back({0, c.cx, c.cz, chunkDist(c.cx, c.cz, px, pz), nullptr});
        c.state = Chunk::QUEUED;
      }
    }
  }
  // mark queued chunks that a worker took (no longer in the job list) as running
  {
    std::lock_guard<std::mutex> lk(mtx);
    std::unordered_set<uint64_t> q;
    for (const Job& j : jobs)
      if (j.type == 0) q.insert(chunkKey(j.cx, j.cz));
    for (auto& kv : chunks)
      if (kv.second.state == Chunk::QUEUED && !q.count(kv.first)) kv.second.state = Chunk::RUNNING;
  }
  cv.notify_all();
  // grass requests
  if (grassRadius > 0) {
    std::lock_guard<std::mutex> lk(mtx);
    for (auto& kv : chunks) {
      Chunk& c = kv.second;
      if (c.state != Chunk::UPLOADED || c.grassState != 0) continue;
      float d = chunkDist(c.cx, c.cz, px, pz);
      if (d > grassRadius + 16.0f) continue;
      jobs.push_back({1, c.cx, c.cz, d - 40.0f, c.cpu});
      c.grassState = 1;
    }
  }
  cv.notify_all();
  // uploads, nearest first
  std::vector<std::pair<float, Chunk*>> ready;
  for (auto& kv : chunks)
    if (kv.second.state == Chunk::READY) ready.push_back({chunkDist(kv.second.cx, kv.second.cz, px, pz), &kv.second});
  std::sort(ready.begin(), ready.end(), [](const std::pair<float, Chunk*>& a, const std::pair<float, Chunk*>& b) { return a.first < b.first; });
  int up = 0;
  for (auto& r : ready) {
    if (up >= maxUploads) break;
    upload(*r.second);
    up++;
  }
  int gup = 0;
  for (auto& kv : chunks)
    if (kv.second.grassState == 2 && gup < 3) { uploadGrass(kv.second); gup++; }
  for (auto& kv : chunks)
    if (kv.second.state == Chunk::UPLOADED && kv.second.densityApplied != vegDensity) applyDensity(kv.second, vegDensity);
  return up;
}

bool ChunkManager::ready(double x, double z, float radius) const {
  int64_t pcx = (int64_t)std::floor(x / CHUNK_SIZE), pcz = (int64_t)std::floor(z / CHUNK_SIZE);
  int R = (int)std::ceil(radius / CHUNK_SIZE) + 1;
  for (int64_t dz = -R; dz <= R; dz++)
    for (int64_t dx = -R; dx <= R; dx++) {
      if (chunkDist(pcx + dx, pcz + dz, x, z) > radius) continue;
      const Chunk* c = find(pcx + dx, pcz + dz);
      if (!c || c->state != Chunk::UPLOADED) return false;
    }
  return true;
}

void ChunkManager::applyDensity(Chunk& c, float density) {
  const ChunkCPU& d = *c.cpu;
  for (int sp = 0; sp < NSPECIES; sp++) {
    bool thin = speciesDef(sp).small && speciesDef(sp).collideRadius <= 0;  // density setting: visual only
    for (int b = 0; b < NSUBC; b++) {
      const SubRange& R = d.ranges[sp][b];
      if (!thin || density >= 0.999f) { c.drawCount[sp][b] = R.count; continue; }
      const float* first = d.rank.data() + R.start;
      c.drawCount[sp][b] = (int)(std::lower_bound(first, first + R.count, density) - first);
    }
  }
  for (int sp = 0; sp < NSPECIES; sp++) {
    int tot = 0;
    float mn[3] = {1e9f, 1e9f, 1e9f}, mx[3] = {-1e9f, -1e9f, -1e9f};
    for (int b = 0; b < NSUBC; b++) {
      if (!c.drawCount[sp][b]) continue;
      tot += c.drawCount[sp][b];
      const SubRange& R = d.ranges[sp][b];
      for (int k = 0; k < 3; k++) { mn[k] = std::min(mn[k], R.mn[k]); mx[k] = std::max(mx[k], R.mx[k]); }
    }
    c.spTotal[sp] = tot;
    for (int k = 0; k < 3; k++) { c.spMn[sp][k] = mn[k]; c.spMx[sp][k] = mx[k]; }
  }
  c.densityApplied = density;
}

void ChunkManager::upload(Chunk& c) {
  const ChunkCPU& d = *c.cpu;
  glGenVertexArrays(1, &c.tvao);
  glBindVertexArray(c.tvao);
  glGenBuffers(1, &c.tvbo);
  glBindBuffer(GL_ARRAY_BUFFER, c.tvbo);
  glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(d.tverts.size() * sizeof(TerrainVtx)), d.tverts.data(), GL_STATIC_DRAW);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(TerrainVtx), (void*)0);
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(1, 4, GL_BYTE, GL_TRUE, sizeof(TerrainVtx), (void*)12);
  glEnableVertexAttribArray(2);
  glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(TerrainVtx), (void*)16);
  glEnableVertexAttribArray(3);
  glVertexAttribPointer(3, 1, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(TerrainVtx), (void*)20);
  if (!d.water.empty()) {
    glGenVertexArrays(1, &c.wvao);
    glBindVertexArray(c.wvao);
    glGenBuffers(1, &c.wvbo);
    glBindBuffer(GL_ARRAY_BUFFER, c.wvbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(d.water.size() * sizeof(WaterVtx)), d.water.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(WaterVtx), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, sizeof(WaterVtx), (void*)12);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, sizeof(WaterVtx), (void*)16);
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(WaterVtx), (void*)20);
    c.wcount = (int)d.water.size();
  }
  glBindVertexArray(0);
  if (!d.veg.empty()) {
    glGenBuffers(1, &c.vegVbo);
    glBindBuffer(GL_ARRAY_BUFFER, c.vegVbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(d.veg.size() * sizeof(VegInstance)), d.veg.data(), GL_STATIC_DRAW);
  }
  for (const StructPiece& p : d.structs) {
    GpuStruct g;
    glGenVertexArrays(1, &g.vao);
    glBindVertexArray(g.vao);
    glGenBuffers(1, &g.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, g.vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(p.mesh.v.size() * sizeof(Vtx)), p.mesh.v.data(), GL_STATIC_DRAW);
    glGenBuffers(1, &g.ibo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(p.mesh.idx.size() * 4), p.mesh.idx.data(), GL_STATIC_DRAW);
    for (int a = 0; a < 4; a++) glEnableVertexAttribArray(a);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)12);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)24);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)36);
    VegInstance id{0, 0, 0, 1, 0, 1, 1, 1};
    glGenBuffers(1, &g.inst);
    glBindBuffer(GL_ARRAY_BUFFER, g.inst);
    glBufferData(GL_ARRAY_BUFFER, sizeof(id), &id, GL_STATIC_DRAW);
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(VegInstance), (void*)0);
    glVertexAttribDivisor(4, 1);
    glEnableVertexAttribArray(5);
    glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, sizeof(VegInstance), (void*)16);
    glVertexAttribDivisor(5, 1);
    g.count = (int)p.mesh.idx.size();
    for (int k = 0; k < 3; k++) { g.mn[k] = p.mn[k]; g.mx[k] = p.mx[k]; }
    c.structs.push_back(g);
  }
  glBindVertexArray(0);
  c.state = Chunk::UPLOADED;
  applyDensity(c, vegDensity);
  // the vertex arrays live on the GPU now; workers only read heights/colours/biomes/sites
  ChunkCPU& m = const_cast<ChunkCPU&>(*c.cpu);
  std::vector<TerrainVtx>().swap(m.tverts);
  std::vector<WaterVtx>().swap(m.water);
}

void ChunkManager::uploadGrass(Chunk& c) {
  if (!c.grass) { c.grassState = 0; return; }
  if (!c.grass->inst.empty()) {
    glGenBuffers(1, &c.grassVbo);
    glBindBuffer(GL_ARRAY_BUFFER, c.grassVbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(c.grass->inst.size() * sizeof(VegInstance)), c.grass->inst.data(), GL_STATIC_DRAW);
  }
  c.grassState = 3;
}

void ChunkManager::freeGpu(Chunk& c) {
  if (c.tvao) glDeleteVertexArrays(1, &c.tvao);
  if (c.tvbo) glDeleteBuffers(1, &c.tvbo);
  if (c.wvao) glDeleteVertexArrays(1, &c.wvao);
  if (c.wvbo) glDeleteBuffers(1, &c.wvbo);
  if (c.vegVbo) glDeleteBuffers(1, &c.vegVbo);
  if (c.grassVbo) glDeleteBuffers(1, &c.grassVbo);
  for (GpuStruct& g : c.structs) {
    glDeleteVertexArrays(1, &g.vao);
    GLuint b[3] = {g.vbo, g.ibo, g.inst};
    glDeleteBuffers(3, b);
  }
  c.structs.clear();
  c.tvao = c.tvbo = c.wvao = c.wvbo = c.vegVbo = c.grassVbo = 0;
}

// ------------------------------------------------------------------ queries
const Chunk* ChunkManager::find(int64_t cx, int64_t cz) const {
  auto it = chunks.find(chunkKey(cx, cz));
  return it == chunks.end() ? nullptr : &it->second;
}

float ChunkManager::height(double x, double z) const {
  int64_t cx = (int64_t)std::floor(x / CHUNK_SIZE), cz = (int64_t)std::floor(z / CHUNK_SIZE);
  const Chunk* c = find(cx, cz);
  if (c && c->cpu) return c->cpu->heightAt((float)(x - c->cpu->ox), (float)(z - c->cpu->oz));
  return gen->heightSlow(x, z);
}

vec3 ChunkManager::normal(double x, double z) const {
  float e = CELL;
  return normalize(vec3(height(x - e, z) - height(x + e, z), 2 * e, height(x, z - e) - height(x, z + e)));
}

void ChunkManager::biome(double x, double z, float* w) const {
  int64_t cx = (int64_t)std::floor(x / CHUNK_SIZE), cz = (int64_t)std::floor(z / CHUNK_SIZE);
  const Chunk* c = find(cx, cz);
  if (c && c->cpu) { c->cpu->biomeAt((float)(x - c->cpu->ox), (float)(z - c->cpu->oz), w); return; }
  gen->biomeWeights(x, z, w);
}

float ChunkManager::waterLevelAt(double x, double z) const {
  float level = -1e9f;
  if (height(x, z) < WATER_LEVEL) level = WATER_LEVEL;
  int64_t cx = (int64_t)std::floor(x / CHUNK_SIZE), cz = (int64_t)std::floor(z / CHUNK_SIZE);
  const Chunk* c = find(cx, cz);
  if (c && c->cpu)
    for (const StructureSite& s : c->cpu->sites) {
      if (s.waterR <= 0) continue;
      double dx = x - s.x, dz = z - s.z;
      if (dx * dx + dz * dz < (double)s.waterR * s.waterR && height(x, z) < s.waterY) level = std::max(level, s.waterY);
    }
  return level;
}

float ChunkManager::material(double x, double z, int k) const {
  int64_t cx = (int64_t)std::floor(x / CHUNK_SIZE), cz = (int64_t)std::floor(z / CHUNK_SIZE);
  const Chunk* c = find(cx, cz);
  if (!c || !c->cpu) return 0.0f;
  return c->cpu->matAt((float)(x - c->cpu->ox), (float)(z - c->cpu->oz), k);
}

Contact ChunkManager::resolveCollision(double& x, double& z, float feetY, float height, float radius, float fellFrom) const {
  const float STEP = 0.45f;  // what lies this close above the feet is stepped onto
  const float reach = STEP + std::max(fellFrom - feetY, 0.0f);  // a fast fall must not pass through a surface
  int64_t pcx = (int64_t)std::floor(x / CHUNK_SIZE), pcz = (int64_t)std::floor(z / CHUNK_SIZE);
  Contact out;
  // the body pushed out sideways three times over (corners), contacts gathered on the last pass
  for (int iter = 0; iter < 3; iter++) {
    bool last = iter == 2;
    for (int64_t dz = -1; dz <= 1; dz++)
      for (int64_t dx = -1; dx <= 1; dx++) {
        const Chunk* ch = find(pcx + dx, pcz + dz);
        if (!ch || !ch->cpu) continue;
        const ChunkCPU& d = *ch->cpu;
        float lx = (float)(x - d.ox), lz = (float)(z - d.oz);
        float margin = radius + std::max(3.0f, d.propReach);
        if (lx > -margin && lz > -margin && lx < CHUNK_SIZE + margin && lz < CHUNK_SIZE + margin)
          for (int b = 0; b < NSUBC; b++) {
            float sx0 = (b % SUB) * SUB_SIZE, sz0 = (b / SUB) * SUB_SIZE;
            if (lx < sx0 - margin || lx > sx0 + SUB_SIZE + margin || lz < sz0 - margin || lz > sz0 + SUB_SIZE + margin) continue;
            for (const Collider& col : d.colliders[b]) {  // trunks
              float ex = lx - col.x, ez = lz - col.z, rr = col.r + radius, d2 = ex * ex + ez * ez;
              if (d2 >= rr * rr) continue;
              if (col.top && col.y1 <= feetY + reach) {  // a low stump: stood on
                if (last && d2 < (col.r + radius * 0.5f) * (col.r + radius * 0.5f)) out.support = std::max(out.support, col.y1);
                continue;
              }
              if (col.y1 <= feetY + STEP || col.y0 >= feetY + height) continue;
              float dd = std::sqrt(d2);
              if (dd < 1e-4f) { ex = 1; ez = 0; dd = 1; }
              lx = col.x + ex / dd * rr;
              lz = col.z + ez / dd * rr;
            }
            for (const PropCollider& p : d.props[b]) {  // rocks, logs, mounds: their mesh, in its own frame
              float ex = lx - p.x, ez = lz - p.z, rr = p.r + radius;
              if (ex * ex + ez * ez >= rr * rr || feetY + height < p.y0 || feetY - 1.0f > p.y1) continue;
              const CollisionMesh* cm = propMeshes[p.species].get();
              if (!cm) continue;
              float inv = 1.0f / p.scale;
              Body body{vec3((p.c * ex + p.s * ez) * inv, (feetY - p.y) * inv, (-p.s * ex + p.c * ez) * inv), height * inv,
                        radius * inv, STEP * inv, reach * inv};
              Contact c;
              collideMesh(*cm, body, c);
              float bx = body.feet.x * p.scale, bz = body.feet.z * p.scale;
              lx = p.x + p.c * bx - p.s * bz;
              lz = p.z + p.s * bx + p.c * bz;
              if (last) {
                out.support = std::max(out.support, c.support > -1e8f ? p.y + c.support * p.scale : -1e9f);
                out.ceiling = std::min(out.ceiling, c.ceiling < 1e8f ? p.y + c.ceiling * p.scale : 1e9f);
              }
            }
          }
        for (const auto& cm : d.siteCol) {  // sites, in chunk-local coordinates
          Body body{vec3(lx, feetY, lz), height, radius, STEP, reach};
          Contact c;
          collideMesh(*cm, body, c);
          lx = body.feet.x;
          lz = body.feet.z;
          if (last) {
            out.support = std::max(out.support, c.support);
            out.ceiling = std::min(out.ceiling, c.ceiling);
          }
        }
        x = d.ox + lx;
        z = d.oz + lz;
      }
  }
  return out;
}

const StructureSite* ChunkManager::nearestSite(double x, double z, float maxDist) const {
  const StructureSite* best = nullptr;
  double bd = (double)maxDist * maxDist;
  int64_t pcx = (int64_t)std::floor(x / CHUNK_SIZE), pcz = (int64_t)std::floor(z / CHUNK_SIZE);
  for (int64_t dz = -1; dz <= 1; dz++)
    for (int64_t dx = -1; dx <= 1; dx++) {
      const Chunk* c = find(pcx + dx, pcz + dz);
      if (!c || !c->cpu) continue;
      for (const StructureSite& s : c->cpu->sites) {
        double d2 = (x - s.x) * (x - s.x) + (z - s.z) * (z - s.z);
        if (d2 < bd) { bd = d2; best = &s; }
      }
    }
  return best;
}
