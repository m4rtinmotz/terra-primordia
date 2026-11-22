#include "settings.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>

namespace {

struct PresetValues { int shadowQuality; float shadowDistance, viewDistance, vegDensity, grassDistance; int msaa; float horizon; };

const PresetValues kPresets[PRESET_COUNT] = {
  {1, 70.f, 550.f, 0.5f, 30.f, 0, 3000.f},   // Low
  {2, 120.f, 800.f, 0.75f, 45.f, 2, 4000.f},  // Medium
  {3, 160.f, 1100.f, 1.0f, 65.f, 4, 6000.f},  // High
  {4, 280.f, 1600.f, 1.0f, 90.f, 8, 9000.f},  // Ultra
};

float clampf(float v, float lo, float hi, float def) {
  if (!(v == v)) return def;  // NaN
  return v < lo ? lo : (v > hi ? hi : v);
}
int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
bool feq(float a, float b) { return std::fabs(a - b) < 1e-3f; }

// Trims ASCII whitespace in place, returns pointer to first non-space char.
char* trim(char* s) {
  while (*s == ' ' || *s == '\t') ++s;
  size_t n = std::strlen(s);
  while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n')) s[--n] = 0;
  return s;
}

bool parseFloat(const char* v, float& out) {
  char* end = nullptr;
  double d = std::strtod(v, &end);
  if (end == v || !(d == d)) return false;
  while (*end == ' ' || *end == '\t') ++end;
  if (*end) return false;
  if (d > 1e9) d = 1e9;
  if (d < -1e9) d = -1e9;
  out = (float)d;
  return true;
}
bool parseInt(const char* v, int& out) {
  float f;
  if (!parseFloat(v, f)) return false;
  out = (int)std::lround(f);
  return true;
}
bool parseBool(const char* v, bool& out) {
  if (!std::strcmp(v, "1") || !std::strcmp(v, "true") || !std::strcmp(v, "yes") || !std::strcmp(v, "on") ||
      !std::strcmp(v, "oui")) { out = true; return true; }
  if (!std::strcmp(v, "0") || !std::strcmp(v, "false") || !std::strcmp(v, "no") || !std::strcmp(v, "off") ||
      !std::strcmp(v, "non")) { out = false; return true; }
  return false;
}

}  // namespace

void applyPreset(Settings& s, int preset) {
  if (preset < 0 || preset >= PRESET_COUNT) { s.preset = PRESET_CUSTOM; return; }
  const PresetValues& p = kPresets[preset];
  s.preset = preset;
  s.shadowQuality = p.shadowQuality;
  s.shadowDistance = p.shadowDistance;
  s.viewDistance = p.viewDistance;
  s.vegDensity = p.vegDensity;
  s.grassDistance = p.grassDistance;
  s.horizonDistance = p.horizon;
  s.msaa = p.msaa;
}

int matchPreset(const Settings& s) {
  for (int i = 0; i < PRESET_COUNT; ++i) {
    const PresetValues& p = kPresets[i];
    if (s.shadowQuality == p.shadowQuality && feq(s.shadowDistance, p.shadowDistance) &&
        feq(s.viewDistance, p.viewDistance) && feq(s.vegDensity, p.vegDensity) &&
        feq(s.grassDistance, p.grassDistance) && s.msaa == p.msaa && feq(s.horizonDistance, p.horizon))
      return i;
  }
  return PRESET_CUSTOM;
}

void clampSettings(Settings& s) {
  const Settings d;
  s.preset = clampi(s.preset, 0, PRESET_CUSTOM);
  s.shadowQuality = clampi(s.shadowQuality, 0, 4);
  s.shadowDistance = clampf(s.shadowDistance, 40.f, 400.f, d.shadowDistance);
  s.viewDistance = clampf(s.viewDistance, 300.f, 2000.f, d.viewDistance);
  s.vegDensity = clampf(s.vegDensity, 0.3f, 1.0f, d.vegDensity);
  s.grassDistance = clampf(s.grassDistance, 0.f, 100.f, d.grassDistance);
  s.horizonDistance = clampf(s.horizonDistance, 0.f, 10000.f, d.horizonDistance);
  if (s.horizonDistance > 0 && s.horizonDistance < 2000.f) s.horizonDistance = 2000.f;
  s.msaa = s.msaa <= 0 ? 0 : s.msaa <= 2 ? 2 : s.msaa <= 4 ? 4 : 8;
  s.fov = clampf(s.fov, 60.f, 110.f, d.fov);
  s.volume = clampf(s.volume, 0.f, 1.f, d.volume);
  s.mouseSens = clampf(s.mouseSens, 0.25f, 3.f, d.mouseSens);
}

const char* presetName(int preset) {
  static const char* const names[] = {"Low", "Medium", "High", "Ultra", "Custom"};
  return names[clampi(preset, 0, 4)];
}

bool loadSettings(Settings& s, const char* path) {
  if (!path) return false;
  FILE* f = std::fopen(path, "rb");
  if (!f) return false;
  Settings t = s;
  char line[512];
  while (std::fgets(line, sizeof(line), f)) {
    char* l = trim(line);
    if (!*l || *l == '#' || *l == ';') continue;
    char* eq = std::strchr(l, '=');
    if (!eq) continue;
    *eq = 0;
    char* key = trim(l);
    char* val = trim(eq + 1);
    float fv; int iv; bool bv;
    if (!std::strcmp(key, "preset")) { if (parseInt(val, iv)) t.preset = iv; }
    else if (!std::strcmp(key, "shadowQuality")) { if (parseInt(val, iv)) t.shadowQuality = iv; }
    else if (!std::strcmp(key, "shadowDistance")) { if (parseFloat(val, fv)) t.shadowDistance = fv; }
    else if (!std::strcmp(key, "viewDistance")) { if (parseFloat(val, fv)) t.viewDistance = fv; }
    else if (!std::strcmp(key, "vegDensity")) { if (parseFloat(val, fv)) t.vegDensity = fv; }
    else if (!std::strcmp(key, "grassDistance")) { if (parseFloat(val, fv)) t.grassDistance = fv; }
    else if (!std::strcmp(key, "horizonDistance")) { if (parseFloat(val, fv)) t.horizonDistance = fv; }
    else if (!std::strcmp(key, "msaa")) { if (parseInt(val, iv)) t.msaa = iv; }
    else if (!std::strcmp(key, "vsync")) { if (parseBool(val, bv)) t.vsync = bv; }
    else if (!std::strcmp(key, "fov")) { if (parseFloat(val, fv)) t.fov = fv; }
    else if (!std::strcmp(key, "volume")) { if (parseFloat(val, fv)) t.volume = fv; }
    else if (!std::strcmp(key, "mouseSens")) { if (parseFloat(val, fv)) t.mouseSens = fv; }
    else if (!std::strcmp(key, "invertY")) { if (parseBool(val, bv)) t.invertY = bv; }
    else if (!std::strcmp(key, "fullscreen")) { if (parseBool(val, bv)) t.fullscreen = bv; }
    else if (!std::strcmp(key, "showFps")) { if (parseBool(val, bv)) t.showFps = bv; }
  }
  std::fclose(f);
  clampSettings(t);
  // A named preset must agree with the stored values; otherwise it is a custom setup.
  if (t.preset != PRESET_CUSTOM && matchPreset(t) != t.preset) t.preset = PRESET_CUSTOM;
  s = t;
  return true;
}

bool saveSettings(const Settings& in, const char* path) {
  if (!path) return false;
  Settings s = in;
  clampSettings(s);
  FILE* f = std::fopen(path, "wb");
  if (!f) return false;
  int ok = std::fprintf(f,
      "# Terra Primordia - settings (key=value)\n"
      "preset=%d\n"
      "shadowQuality=%d\n"
      "shadowDistance=%g\n"
      "viewDistance=%g\n"
      "vegDensity=%g\n"
      "grassDistance=%g\n"
      "horizonDistance=%g\n"
      "msaa=%d\n"
      "vsync=%d\n"
      "fov=%g\n"
      "volume=%g\n"
      "mouseSens=%g\n"
      "invertY=%d\n"
      "fullscreen=%d\n"
      "showFps=%d\n",
      s.preset, s.shadowQuality, (double)s.shadowDistance, (double)s.viewDistance, (double)s.vegDensity,
      (double)s.grassDistance, (double)s.horizonDistance, s.msaa, s.vsync ? 1 : 0, (double)s.fov, (double)s.volume, (double)s.mouseSens,
      s.invertY ? 1 : 0, s.fullscreen ? 1 : 0, s.showFps ? 1 : 0);
  bool good = ok > 0;
  if (std::fclose(f) != 0) good = false;
  return good;
}
