#pragma once
#include "mathx.h"

// Seeded 2D gradient (Perlin) noise with fbm / ridged variants.
// Inputs are doubles so the (infinite) world keeps full precision far from the origin.
// Only +,-,*,/ and floor are used: results are bit-identical on every x86-64 machine.
struct Noise {
  uint8_t perm[512];
  void seed(uint32_t s) {
    Rng r(s);
    for (int i = 0; i < 256; i++) perm[i] = (uint8_t)i;
    for (int i = 255; i > 0; i--) {
      int j = (int)(r.next() % (uint32_t)(i + 1));
      uint8_t t = perm[i]; perm[i] = perm[j]; perm[j] = t;
    }
    for (int i = 0; i < 256; i++) perm[256 + i] = perm[i];
  }
  static float grad(int h, float x, float y) {
    switch (h & 7) {
      case 0: return x + y;
      case 1: return -x + y;
      case 2: return x - y;
      case 3: return -x - y;
      case 4: return x * 1.41421f;
      case 5: return -x * 1.41421f;
      case 6: return y * 1.41421f;
      default: return -y * 1.41421f;
    }
  }
  static float fade(float t) { return t * t * t * (t * (t * 6 - 15) + 10); }
  // Approx range [-1, 1]
  float noise(double x, double y) const {
    double fx = std::floor(x), fy = std::floor(y);
    int X = (int)((int64_t)fx & 255), Y = (int)((int64_t)fy & 255);
    float xf = (float)(x - fx), yf = (float)(y - fy);
    float u = fade(xf), v = fade(yf);
    int a = perm[X] + Y, b = perm[X + 1] + Y;
    float n00 = grad(perm[a], xf, yf), n10 = grad(perm[b], xf - 1, yf);
    float n01 = grad(perm[a + 1], xf, yf - 1), n11 = grad(perm[b + 1], xf - 1, yf - 1);
    return lerpf(lerpf(n00, n10, u), lerpf(n01, n11, u), v) * 0.9f;
  }
  float fbm(double x, double y, int oct, double lac = 2.0, float gain = 0.5f) const {
    float sum = 0, amp = 1, norm = 0;
    for (int i = 0; i < oct; i++) {
      sum += noise(x, y) * amp;
      norm += amp;
      amp *= gain;
      double nx = x * 1.6 - y * 1.2, ny = x * 1.2 + y * 1.6;  // rotate to hide grid artifacts
      x = nx * (lac / 2.0) + 17.13;
      y = ny * (lac / 2.0) - 9.71;
    }
    return sum / norm;
  }
  // Ridged multifractal, range ~[0,1]
  float ridged(double x, double y, int oct) const {
    float sum = 0, amp = 1, norm = 0, prev = 1;
    for (int i = 0; i < oct; i++) {
      float n = 1.0f - std::fabs(noise(x, y));
      n *= n;
      sum += n * amp * prev;
      norm += amp;
      prev = clampf(n * 1.2f, 0.f, 1.f);
      amp *= 0.5f;
      double nx = x * 1.6 - y * 1.2, ny = x * 1.2 + y * 1.6;
      x = nx + 3.7; y = ny - 5.1;
    }
    return sum / norm;
  }
};
