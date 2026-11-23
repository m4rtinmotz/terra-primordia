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

static std::vector<float> buildStorm(const WorldGen* g, double cx, double cz) {
  const int N = StormMap::N;
  const double x0 = cx - N * 0.5 * StormMap::CELL, z0 = cz - N * 0.5 * StormMap::CELL;
  std::vector<float> w((size_t)N * N), h((size_t)N * N, 0.0f), out((size_t)N * N * 2);
  for (int j = 0; j < N; j++)
    for (int i = 0; i < N; i++) {
      Macro m = g->macro(x0 + (i + 0.5) * StormMap::CELL, z0 + (j + 0.5) * StormMap::CELL);
      float bw[BI_COUNT];
      g->biomeWeightsFrom(m, bw);
      w[(size_t)j * N + i] = bw[BI_MOUNTAIN];
    }
  // the storm thins out gradually towards the edge of the mountains (over ~250 m) instead of standing as a wall:
  // the mountain weight blurred (two box passes per axis), then taken from about the edge inwards
  const int R = 4;
  std::vector<float> t((size_t)N * N);
  for (int pass = 0; pass < 4; pass++) {
    bool alongX = (pass & 1) == 0;
    for (int j = 0; j < N; j++)
      for (int i = 0; i < N; i++) {
        float s = 0;
        int n = 0;
        for (int k = -R; k <= R; k++) {
          int a = alongX ? i + k : i, b = alongX ? j : j + k;
          if (a < 0 || b < 0 || a >= N || b >= N) continue;
          s += w[(size_t)b * N + a];
          n++;
        }
        t[(size_t)j * N + i] = s / n;
      }
    w.swap(t);
  }
  for (float& v : w) v = smoothstepf(0.05f, 0.55f, v);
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
      out[k * 2] = w[k];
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
        if (data[k] <= 0) continue;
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
      const float border[4] = {0, 0, 0, 0};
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
  float w = bil(0), top = bil(1) - STORM_EDGE_DROP * (1.0f - w);
  return w * smoothstepf(top, top - STORM_FADE, y);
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
