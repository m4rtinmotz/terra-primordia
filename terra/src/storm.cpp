#include "storm.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include "biome.h"
#include "mathx.h"
#include "worldgen.h"

static const float STORM_ABOVE = 150.0f;  // top of the storm layer above the (smoothed) ground
static const float STORM_FADE = 70.0f;    // it thins out over this height below its top
static const float STORM_EDGE_DROP = 90.0f;  // and sinks by up to this much towards its edge (as in stormDensity)
static const float STORM_RAMP = 80.0f;    // from the edge of the mountains it thickens to full strength over this
                                          // distance, the same whatever the size of the range (as in stormDensity)

static float strengthAt(float edgeDist) { return smoothstepf(0.0f, STORM_RAMP, edgeDist); }

// Map texels: R = signed distance to the edge of the mountains (m, > 0 inside), G = top of the storm (world y).
static std::vector<float> buildStorm(const WorldGen* g, double cx, double cz) {
  const int N = StormMap::N;
  const float C = StormMap::CELL;
  const double x0 = cx - N * 0.5 * C, z0 = cz - N * 0.5 * C;
  std::vector<float> m((size_t)N * N), h((size_t)N * N, 0.0f), out((size_t)N * N * 2);
  for (int j = 0; j < N; j++)
    for (int i = 0; i < N; i++) {
      Macro mc = g->macro(x0 + (i + 0.5) * C, z0 + (j + 0.5) * C);
      float bw[BI_COUNT];
      g->biomeWeightsFrom(mc, bw);
      m[(size_t)j * N + i] = bw[BI_MOUNTAIN];
    }
  // the edge is where the mountain weight crosses 1/2: texels next to it get their distance to the crossing
  // (interpolated between texel centres), the rest is propagated with a two-pass chamfer over 8 neighbours
  std::vector<float> d((size_t)N * N, 1e9f);
  for (int j = 0; j < N; j++)
    for (int i = 0; i < N; i++) {
      size_t k = (size_t)j * N + i;
      const int di[4] = {1, -1, 0, 0}, dj[4] = {0, 0, 1, -1};
      for (int q = 0; q < 4; q++) {
        int a = i + di[q], b = j + dj[q];
        if (a < 0 || b < 0 || a >= N || b >= N) continue;
        float mk = m[k], mn = m[(size_t)b * N + a];
        if ((mk >= 0.5f) == (mn >= 0.5f)) continue;
        d[k] = std::min(d[k], (mk - 0.5f) / (mk - mn) * C);
      }
    }
  const float D1 = C, D2 = C * 1.41421356f;
  for (int j = 0; j < N; j++)
    for (int i = 0; i < N; i++) {
      float& v = d[(size_t)j * N + i];
      if (i > 0) v = std::min(v, d[(size_t)j * N + i - 1] + D1);
      if (j > 0) {
        v = std::min(v, d[(size_t)(j - 1) * N + i] + D1);
        if (i > 0) v = std::min(v, d[(size_t)(j - 1) * N + i - 1] + D2);
        if (i + 1 < N) v = std::min(v, d[(size_t)(j - 1) * N + i + 1] + D2);
      }
    }
  for (int j = N - 1; j >= 0; j--)
    for (int i = N - 1; i >= 0; i--) {
      float& v = d[(size_t)j * N + i];
      if (i + 1 < N) v = std::min(v, d[(size_t)j * N + i + 1] + D1);
      if (j + 1 < N) {
        v = std::min(v, d[(size_t)(j + 1) * N + i] + D1);
        if (i + 1 < N) v = std::min(v, d[(size_t)(j + 1) * N + i + 1] + D2);
        if (i > 0) v = std::min(v, d[(size_t)(j + 1) * N + i - 1] + D2);
      }
    }
  std::vector<float> w((size_t)N * N);
  for (size_t k = 0; k < d.size(); k++) {
    d[k] = std::min(d[k], 4000.0f) * (m[k] >= 0.5f ? 1.0f : -1.0f);
    w[k] = strengthAt(d[k]);
  }
  // ground heights where the storm is (and around it, so the top stays level at its edges), smoothed
  const int B = 3;
  std::vector<uint8_t> need((size_t)N * N, 0);
  for (int j = 0; j < N; j++)
    for (int i = 0; i < N; i++) {
      if (w[(size_t)j * N + i] <= 0) continue;
      for (int b = std::max(j - 2 * B, 0); b <= std::min(j + 2 * B, N - 1); b++)
        for (int a = std::max(i - 2 * B, 0); a <= std::min(i + 2 * B, N - 1); a++) need[(size_t)b * N + a] = 1;
    }
  for (int j = 0; j < N; j++)
    for (int i = 0; i < N; i++)
      if (need[(size_t)j * N + i])
        h[(size_t)j * N + i] = std::max(g->baseHeight(x0 + (i + 0.5) * StormMap::CELL, z0 + (j + 0.5) * StormMap::CELL,
                                                      nullptr, nullptr), WATER_LEVEL);
  for (int j = 0; j < N; j++)
    for (int i = 0; i < N; i++) {
      float s = 0, n = 0;
      for (int b = std::max(j - B, 0); b <= std::min(j + B, N - 1); b++)
        for (int a = std::max(i - B, 0); a <= std::min(i + B, N - 1); a++)
          if (need[(size_t)b * N + a]) { s += h[(size_t)b * N + a]; n++; }
      size_t k = (size_t)j * N + i;
      out[k * 2] = d[k];
      out[k * 2 + 1] = (n > 0 ? s / n : WATER_LEVEL) + STORM_ABOVE;
    }
  return out;
}

void StormMap::update(const WorldGen& g, double px, double pz, bool wait) {
  if (job.valid() && (wait || job.wait_for(std::chrono::seconds(0)) == std::future_status::ready)) {
    data = job.get();
    cx = jx;
    cz = jz;
    any = false;
    top = 0;
    bi0 = bj0 = N;
    bi1 = bj1 = -1;
    for (int j = 0; j < N; j++)
      for (int i = 0; i < N; i++) {
        size_t k = ((size_t)j * N + i) * 2;
        if (data[k] <= 0) continue;  // outside the mountains
        any = true;
        top = std::max(top, data[k + 1]);
        bi0 = std::min(bi0, i); bi1 = std::max(bi1, i);
        bj0 = std::min(bj0, j); bj1 = std::max(bj1, j);
      }
    if (!tex) {
      glGenTextures(1, &tex);
      glBindTexture(GL_TEXTURE_2D, tex);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
      const float border[4] = {-1000.0f, 0, 0, 0};  // far outside the mountains
      glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, border);
    }
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16F, N, N, 0, GL_RG, GL_FLOAT, data.data());
    glActiveTexture(GL_TEXTURE0);
  }
  const double STRAY = 900.0;  // the map reaches >= 2 km ahead of the player at all times
  if (!job.valid() && (std::fabs(px - cx) > STRAY || std::fabs(pz - cz) > STRAY)) {
    jx = std::round(px / CELL) * CELL;
    jz = std::round(pz / CELL) * CELL;
    job = std::async(std::launch::async, buildStorm, &g, jx, jz);
    if (wait) update(g, px, pz, true);
  }
}

float StormMap::at(double x, double z, float y) const {
  if (!any) return 0.0f;
  float u = (float)((x - cx) / CELL) + N * 0.5f - 0.5f, v = (float)((z - cz) / CELL) + N * 0.5f - 0.5f;
  if (u < 0 || v < 0 || u >= N - 1 || v >= N - 1) return 0.0f;
  int i = (int)u, j = (int)v;
  float fu = u - i, fv = v - j;
  auto T = [&](int a, int b, int c) { return data[((size_t)b * N + a) * 2 + c]; };
  auto bil = [&](int c) {
    return lerpf(lerpf(T(i, j, c), T(i + 1, j, c), fu), lerpf(T(i, j + 1, c), T(i + 1, j + 1, c), fu), fv);
  };
  float w = strengthAt(bil(0)), topY = bil(1) - STORM_EDGE_DROP * (1.0f - w);
  return w * smoothstepf(topY, topY - STORM_FADE, y);
}

void StormMap::box(double ox, double oz, float out[4]) const {
  double x0 = cx - N * 0.5 * CELL - ox, z0 = cz - N * 0.5 * CELL - oz;
  out[0] = (float)(x0 + (bi0 - 1) * CELL);
  out[1] = (float)(z0 + (bj0 - 1) * CELL);
  out[2] = (float)(x0 + (bi1 + 2) * CELL);
  out[3] = (float)(z0 + (bj1 + 2) * CELL);
}

void StormMap::info(double ox, double oz, float out[4]) const {
  out[0] = (float)(cx - N * 0.5 * CELL - ox);
  out[1] = (float)(cz - N * 0.5 * CELL - oz);
  out[2] = CELL;
  out[3] = any ? (float)N : 0.0f;
}
