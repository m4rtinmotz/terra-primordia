#pragma once
// Weather: clear spells, clouds, rain (snow where it is cold), wind, and how hard it blows in the mountains.
// Runtime state, not static content: a smooth function of the seed, the world clock and the place (weather
// systems a few km across drifting with the wind), eased over a few seconds at the eye. A server could own it.
#include <cstdint>
#include "biome.h"
#include "noise.h"

struct Weather {
  float cloud = 0.3f;   // 0..1 cloud cover (0: clear sky, 1: overcast)
  float rain = 0;       // 0..1 precipitation (falls as snow where it is cold)
  float wind = 0.4f;    // 0..1 wind strength
  float storm = 0.3f;   // 0..1 how hard the mountain storm blows (never quite calm)
  float wet = 0;        // 0..1 wet ground and air (rises with rain, dries slowly afterwards)
};

struct WeatherSystem {
  Weather now;          // eased weather at the eye
  float force = -1;     // >= 0: fixed storminess (--weather, screenshots)

  void seed(uint32_t s);
  // clock: world seconds (follows the day clock); x, z: world position of the eye; bw: smoothed biome weights
  void update(float dt, double clock, double x, double z, const float* bw);
  // the raw weather at a place and time (no easing)
  Weather sample(double clock, double x, double z, const float* bw) const;

 private:
  Noise n;
  bool started = false;
};
