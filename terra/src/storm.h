#pragma once
// The blizzard of the mountains as a volume in the world: a map of the storm around the player (strength, top of
// the storm layer) built on a worker thread from the world generator. The shaders integrate it along each view
// ray (stormAmount in shaders.h), so the storm is a white wall seen from outside, thickening over the first ~80 m inside the mountains (a signed
// distance to their edge, so the same on any range), and ~60-250 m of sight inside depending on the weather.
// Weather, not static content: it may depend on the player's position and time.
#include <cstdint>
#include <future>
#include <vector>
#include "gl.h"

struct WorldGen;

struct StormMap {
  static constexpr int N = 192;          // texels per side
  static constexpr float CELL = 32.0f;   // metres per texel: the map covers ~6 km around the player
  GLuint tex = 0;
  double cx = 1e30, cz = 1e30;           // world position of the centre of the uploaded map
  bool any = false;                      // some storm in the uploaded map

  // Rebuilds the map in the background when the player strays from its centre; 'wait' blocks for it (start-up).
  void update(const WorldGen& g, double px, double pz, bool wait);
  // Storm density 0..1 at a world position (CPU copy of the map).
  float at(double x, double z, float y) const;
  // Shader info: render-local corner of texel (0,0), texel size, texel count (0 = no storm anywhere near).
  void info(double ox, double oz, float out[4]) const;
  // Render-local box (x0, z0, x1, z1) around every stormy texel: rays that miss it skip the integration.
  void box(double ox, double oz, float out[4]) const;
  float top = 0;                         // highest storm top in the map (world y)

 private:
  std::vector<float> data;               // RG: signed distance to the mountain edge (m), storm top (world y)
  std::future<std::vector<float>> job;
  double jx = 0, jz = 0;
  int bi0 = 0, bj0 = 0, bi1 = -1, bj1 = -1;  // texel range of the stormy cells
};
