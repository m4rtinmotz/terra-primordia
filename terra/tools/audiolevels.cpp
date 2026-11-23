// Offline loudness check of the synthesized soundscape (dev tool, not part of the game).
// Renders each listening context with audio::renderOffline and prints RMS levels (dBFS): total, low band
// (< ~250 Hz: wind rush / rumble), high band (> ~3 kHz: insects, hiss). Build from terra/:
//   g++ -O2 -std=c++17 -Isrc tools/audiolevels.cpp src/audio.cpp -o build-linux/audiolevels -lpthread -ldl -lm
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include "audio.h"

struct Ctx { const char* name; int biome; float night, under, waterNear, alt, high, depth; bool ground; float surf = 0, storm = 0, rain = 0; };

int main() {
  const Ctx C[] = {
      {"plains day", BI_PLAINS, 0, 0, 0, 40, 1.7f, 0, true},     {"plains night", BI_PLAINS, 1, 0, 0, 40, 1.7f, 0, true},
      {"forest day", BI_FOREST, 0, 0, 0, 80, 1.7f, 0, true},     {"forest night", BI_FOREST, 1, 0, 0, 80, 1.7f, 0, true},
      {"jungle day", BI_JUNGLE, 0, 0, 0, 60, 1.7f, 0, true},     {"jungle night", BI_JUNGLE, 1, 0, 0, 60, 1.7f, 0, true},
      {"taiga day", BI_CONIFER, 0, 0, 0, 120, 1.7f, 0, true},    {"savanna day", BI_SAVANNA, 0, 0, 0, 90, 1.7f, 0, true},
      {"desert day", BI_DESERT, 0, 0, 0, 70, 1.7f, 0, true},     {"marsh night", BI_MARSH, 1, 0, 0.8f, 2, 1.7f, 0, true},
      {"tundra day", BI_TUNDRA, 0, 0, 0, 30, 1.7f, 0, true},     {"lake shore day", BI_PLAINS, 0, 0, 1, 2, 1.7f, 0, true},
      {"sea beach day", BI_PLAINS, 0, 0, 1, 2, 1.7f, 0, true, 1}, {"sea beach night", BI_PLAINS, 1, 0, 1, 2, 1.7f, 0, true, 1},
      {"mountains day", BI_MOUNTAIN, 0, 0, 0, 200, 1.7f, 0, true},
      {"mountains night", BI_MOUNTAIN, 1, 0, 0, 200, 1.7f, 0, true},
      {"blizzard day", BI_MOUNTAIN, 0, 0, 0, 200, 1.7f, 0, true, 0, 1},
      {"blizzard night", BI_MOUNTAIN, 1, 0, 0, 200, 1.7f, 0, true, 0, 1},
      {"rain forest day", BI_FOREST, 0, 0, 0, 80, 1.7f, 0, true, 0, 0, 1},
      {"rain plains night", BI_PLAINS, 1, 0, 0, 40, 1.7f, 0, true, 0, 0, 1},
      {"light rain jungle", BI_JUNGLE, 0, 0, 0, 60, 1.7f, 0, true, 0, 0, 0.4f},
      {"flight 60m plains", BI_PLAINS, 0, 0, 0, 40, 60, 0, false},
      {"flight 800m plains", BI_PLAINS, 0, 0, 0, 40, 800, 0, false},
      {"flight 300m highlands", BI_MOUNTAIN, 0, 0, 0, 250, 300, 0, false},
      {"underwater 3m", BI_PLAINS, 0, 1, 0, 0, 0, 3, false},     {"underwater 60m", BI_PLAINS, 0, 1, 0, 0, 0, 60, false},
  };
  const int SR = audio::SAMPLE_RATE, SECS = 90;
  std::vector<float> buf((size_t)SR * 2);
  printf("%-24s %8s %8s %8s %8s\n", "context", "total", "low", "high", "peak");
  for (const Ctx& c : C) {
    AudioState s{};
    s.biome[c.biome] = 1.0f;
    s.night = c.night; s.underwater = c.under; s.waterNear = c.waterNear; s.surf = c.surf; s.storm = c.storm; s.rain = c.rain; s.wind = 0.3f + 0.7f * std::fmax(c.storm, c.rain);
    s.altitude = c.alt; s.aboveGround = c.high;
    s.onGround = c.ground; s.swimming = false; s.running = false; s.speed = 0; s.depth = c.depth;
    audio::resetOffline(7);
    audio::setMasterVolume(1.0f);
    double sum = 0, lo = 0, hi = 0, peak = 0;
    float lp = 0, lp2 = 0;
    const float aL = 1.f - std::exp(-2.f * 3.14159f * 250.f / SR), aH = 1.f - std::exp(-2.f * 3.14159f * 3000.f / SR);
    long n = 0;
    for (int sec = 0; sec < SECS; ++sec) {
      audio::renderOffline(buf.data(), SR, s);
      if (sec < 5) continue;  // settle
      for (int i = 0; i < SR; ++i) {
        float x = 0.5f * (buf[2 * i] + buf[2 * i + 1]);
        lp += (x - lp) * aL;
        lp2 += (x - lp2) * aH;
        float h = x - lp2;
        sum += x * x; lo += lp * lp; hi += h * h; n++;
        peak = std::fmax(peak, std::fabs(x));
      }
    }
    auto db = [&](double e) { return 10.0 * std::log10(e / n + 1e-20); };
    printf("%-24s %8.1f %8.1f %8.1f %8.1f\n", c.name, db(sum), db(lo), db(hi), 20.0 * std::log10(peak + 1e-12));
  }
  return 0;
}
