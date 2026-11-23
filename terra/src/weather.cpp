#include "weather.h"
#include <algorithm>
#include <cmath>

// How the climate of each biome leans: storminess offset (dry lands clear, wet lands cloudy) and how much of
// the cloud actually rains.
static const float LEAN[BI_COUNT] = {0.0f, 0.04f, 0.10f, 0.05f, -0.10f, 0.07f, -0.25f, 0.0f, 0.05f};
static const float RAINS[BI_COUNT] = {1.0f, 1.0f, 1.3f, 1.0f, 0.6f, 1.2f, 0.15f, 0.8f, 1.0f};

void WeatherSystem::seed(uint32_t s) { n.seed(s * 2654435761u + 0x5eedu); }

Weather WeatherSystem::sample(double clock, double x, double z, const float* bw) const {
  Weather w;
  // weather systems ~7 km across drift with the prevailing wind of the world and change as they go
  double ang = 6.2831853 * (0.5 + 0.5 * n.noise(17.3, 4.1));
  double vx = std::cos(ang) * 5.0, vz = std::sin(ang) * 5.0;
  float field = n.fbm((x - vx * clock) / 7000.0 + 311.0, (z - vz * clock) / 7000.0 + clock / 6000.0, 2);
  float spell = n.noise(clock / 3600.0 + 91.0, 13.3);  // spells of fair and foul weather everywhere
  float lean = 0, rains = 0;
  for (int b = 0; b < BI_COUNT; b++) { lean += bw[b] * LEAN[b]; rains += bw[b] * RAINS[b]; }
  float s = force >= 0 ? force : clampf(0.5f + 1.1f * field + 0.45f * spell + lean, 0.0f, 1.0f);
  w.cloud = smoothstepf(0.15f, 0.80f, s);
  w.rain = smoothstepf(0.70f, 0.90f, s) * std::min(1.0f, rains);
  if (rains < 1.0f) w.rain *= smoothstepf(0.0f, 1.0f, rains);  // deserts: a rare light shower at most
  float gust = 0.5f + 0.5f * n.noise(clock / 40.0 + 7.0, 3.0);
  w.wind = clampf(0.15f + 0.6f * s + 0.25f * gust, 0.0f, 1.0f);
  w.storm = 0.25f + 0.75f * smoothstepf(0.35f, 0.9f, s);
  w.wet = w.rain;
  return w;
}

void WeatherSystem::update(float dt, double clock, double x, double z, const float* bw) {
  Weather t = sample(clock, x, z, bw);
  if (!started || force >= 0) {
    now = t;
    started = true;
    return;
  }
  float k = std::min(1.0f, dt * 0.25f);  // a few seconds: flying fast through a front does not snap
  now.cloud += (t.cloud - now.cloud) * k;
  now.rain += (t.rain - now.rain) * k;
  now.wind += (t.wind - now.wind) * k;
  now.storm += (t.storm - now.storm) * k;
  // the ground wets in a minute of rain and takes a few minutes to dry
  now.wet += (now.rain - now.wet) * std::min(1.0f, dt * (now.rain > now.wet ? 0.03f : 0.006f));
}
