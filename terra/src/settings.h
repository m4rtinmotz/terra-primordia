// User settings (video / audio / controls), presets and a tiny key=value file format.
#pragma once

struct Settings {
  int preset = 2;              // 0 Low, 1 Medium, 2 High, 3 Ultra, 4 Custom
  int shadowQuality = 3;       // 0 off, 1 low, 2 medium, 3 high, 4 ultra
  float shadowDistance = 160;  // m, 40..400
  float viewDistance = 1100;   // m, 300..2000
  float horizonDistance = 6000; // m, 0 (off) or 2000..10000: low-detail distant terrain (rendering only)
  float vegDensity = 1.0f;     // 0.3..1.0
  float grassDistance = 65;    // m, 0..100, 0 = no grass
  int msaa = 4;                // 0, 2, 4, 8
  bool vsync = true;
  float fov = 75;              // degrees, 60..110
  float volume = 0.8f;         // 0..1
  float mouseSens = 1.0f;      // 0.25..3
  bool invertY = false;
  bool fullscreen = false;
  bool showFps = false;
};

enum { PRESET_LOW = 0, PRESET_MEDIUM = 1, PRESET_HIGH = 2, PRESET_ULTRA = 3, PRESET_CUSTOM = 4, PRESET_COUNT = 4 };

// Sets shadowQuality, shadowDistance, viewDistance, horizonDistance, vegDensity, grassDistance, msaa
// (and s.preset) for presets 0..3. Other fields are untouched. Preset 4 (custom) only sets s.preset.
void applyPreset(Settings& s, int preset);

// Returns the preset (0..3) whose controlled values exactly match s, or PRESET_CUSTOM (4).
int matchPreset(const Settings& s);

// Clamps every field to its valid range (msaa snapped to 0/2/4/8, NaN -> default).
void clampSettings(Settings& s);

// Display name of a preset (0..4). UTF-8.
const char* presetName(int preset);

// Simple "key=value" text file. Unknown keys, garbage lines, '#' comments are ignored;
// missing keys keep their current value; values are clamped.
// loadSettings returns false if the file cannot be opened (s is left unchanged then).
bool loadSettings(Settings& s, const char* path);
bool saveSettings(const Settings& s, const char* path);
