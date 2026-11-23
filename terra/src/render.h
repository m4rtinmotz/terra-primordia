#pragma once
// GPU helpers: shader programs, meshes, cascaded shadow maps, scene render targets, particles.
#include <string>
#include <vector>
#include <unordered_map>
#include "gl.h"
#include "mathx.h"
#include "meshes.h"
#include "fauna.h"

void logf(const char* fmt, ...);
[[noreturn]] void fatal(const std::string& msg);

struct Program {
  GLuint id = 0;
  std::unordered_map<std::string, GLint> locs;
  GLint loc(const char* n);
  void use() const { glUseProgram(id); }
  void i1(const char* n, int v) { glUniform1i(loc(n), v); }
  void f1(const char* n, float v) { glUniform1f(loc(n), v); }
  void v2(const char* n, float x, float y) { glUniform2f(loc(n), x, y); }
  void v3(const char* n, vec3 v) { glUniform3f(loc(n), v.x, v.y, v.z); }
  void v4(const char* n, const float* v) { glUniform4f(loc(n), v[0], v[1], v[2], v[3]); }
  void m4(const char* n, const mat4& m) { glUniformMatrix4fv(loc(n), 1, GL_FALSE, m.m); }
};
// withCommon=false: the sources are used as-is after the #version line
Program makeProgram(const char* vs, const char* fs, bool shadow, const char* name, bool withCommon = true);

struct GpuMesh { GLuint vbo = 0, ibo = 0; int count = 0; };
GpuMesh uploadMesh(const MeshData& m);
// VAO for an instanced vegetation mesh; instance attributes 4/5 are re-pointed per draw.
GLuint makeVegVao(const GpuMesh& mesh);

struct CreatureGpu {
  GLuint vao = 0, vbo = 0, ibo = 0, instVbo = 0;
  int count = 0, n = 0;
  size_t capacity = 0;
  void init(const CMesh& m);
  void upload(const std::vector<CreatureInstance>& v);
  void draw();
};

// Cascaded shadow maps in a depth texture array.
struct Shadows {
  GLuint tex = 0, fbo = 0, dummy = 0;
  int n = 0, res = 0, pcf = 1;
  mat4 mats[4];
  Frustum fr[4];
  float ends[4] = {0, 0, 0, 0}, texelW[4] = {0, 0, 0, 0}, bias[4] = {0, 0, 0, 0};
  float farDist = 0;
  void create(int quality);   // 0 off .. 4 ultra
  void destroy();
  // eye/fwd/right/up: camera basis (render-local), lightDir: towards the light
  void compute(vec3 eye, vec3 fwd, vec3 right, vec3 up, float fovY, float aspect, vec3 lightDir, float shadowDist);
  void bindForSampling(int unit) const;
};

// Off-screen scene target: optional MSAA, resolved into a texture for post-processing.
struct SceneTargets {
  int w = 0, h = 0, samples = 0;
  GLuint msFbo = 0, msColor = 0, msDepth = 0, fbo = 0, colorTex = 0, depthRb = 0;
  void create(int w, int h, int samples);
  void destroy();
  GLuint drawFbo() const { return samples ? msFbo : fbo; }
  void resolve();
};


// Ambient particles around the camera (runtime eye candy, not part of the static world): fireflies at dusk and
// night, pollen and wind-borne seeds, snow flakes, bubbles and marine snow under water, leaves falling from the
// tree crowns nearby, sunlit dust motes, midge swarms over damp ground, spray on the surf line, wind-driven snow
// in the mountain storm, rain.
enum ParticleRole { PR_FIREFLY, PR_POLLEN, PR_SNOW, PR_BUBBLE, PR_LEAF, PR_DUST, PR_MIDGE, PR_SPRAY, PR_DRIFT, PR_RAIN, PR_COUNT };
enum LeafPalette { LP_JUNGLE, LP_AUTUMN, LP_GOLDEN, LP_RUST, LP_DRY, LP_COUNT };

// A tree crown that sheds leaves (local frame): centre, radius, palette, shedding rate 0..1.
struct LeafSource { vec3 c; float r; int pal; float rate; };

struct ParticleEnv {
  float time = 0, night = 0;
  bool underwater = false;
  float waterY = 0, seaLevel = 0;
  vec3 lightCol, skyAmb;
  vec3 wind;                    // horizontal wind (m/s)
  float amount[PR_COUNT] = {};  // 0..1 share of each role's slots in use (bubbles follow 'underwater')
  float seeds = 0;              // share of the pollen that are fluffy wind-borne seeds
};

struct Particles {
  struct P {
    vec3 p, v, dir;
    float life = -1, age = 0, seed = 0, var = 0, ang = 0, spin = 0;
    int role = 0, pal = 0;
    bool landed = false;
  };
  static const int NSWARM = 6;
  std::vector<P> ps;
  std::vector<float> gpu;
  std::vector<LeafSource> leafSources;  // refreshed by the caller every so often
  vec3 swarm[NSWARM];
  float swarmT[NSWARM] = {}, swarmL[NSWARM] = {};
  vec3 sprayAt;
  float sprayT = 0;
  GLuint vao = 0, vbo = 0;
  Rng rng{77};
  int active = 0;
  int drawn[PR_COUNT] = {};  // particles drawn last update, per role (logged with test screenshots)
  void init();
  void burstBubbles(vec3 at, int count);
  void burstSpray(vec3 at, int count);  // splash on the water surface (an animal leaping)
  void shift(float dx, float dz);
  static vec3 leafColor(int pal, float v);  // linear albedo
  // groundAt(x,z) / waterAt(x,z): local-frame queries
  template <class G, class W>
  void update(float dt, vec3 cam, const ParticleEnv& e, G groundAt, W waterAt);
};

// 24-bit BMP from RGB rows (topDown: first row is the top of the image, else the bottom as GL reads it)
bool writeBMP(const char* path, int w, int h, const std::vector<uint8_t>& rgb, bool topDown);
bool saveScreenshot(const char* path, int w, int h);

// ------------------------------------------------------------------ template implementation
template <class G, class W>
void Particles::update(float dt, vec3 cam, const ParticleEnv& e, G groundAt, W waterAt) {
  static const float RADIUS[PR_COUNT] = {35, 22, 30, 6, 40, 14, 40, 26, 13, 15};
  gpu.clear();
  for (int r = 0; r < PR_COUNT; r++) drawn[r] = 0;
  const float day = 1.0f - e.night, t0 = e.time;
  // midge swarms hover over water or damp ground; re-seeded (with a fade) when left behind or after a while
  if (e.amount[PR_MIDGE] > 0 && !e.underwater) {
    for (int k = 0; k < NSWARM; k++) {
      swarmT[k] -= dt;
      vec3 d = swarm[k] - cam;
      if (swarmT[k] > 0 && std::fabs(d.x) < 42.0f && std::fabs(d.z) < 42.0f) continue;
      for (int tries = 0; tries < 4; tries++) {
        float x = cam.x + rng.range(-32, 32), z = cam.z + rng.range(-32, 32);
        float g = groundAt(x, z), w = waterAt(x, z);
        swarm[k] = vec3(x, std::max(g, w) + rng.range(0.6f, 2.0f), z);
        if (w > g) break;  // prefer water
      }
      swarmL[k] = swarmT[k] = rng.range(25.0f, 70.0f);
    }
  }
  sprayT -= dt;
  for (size_t i = 0; i < ps.size(); i++) {
    P& p = ps[i];
    const int role = p.role;
    float want = e.underwater ? (role == PR_BUBBLE ? 1.0f : role == PR_DUST ? 0.7f : 0.0f)
                              : (role == PR_BUBBLE ? 0.0f : e.amount[role]);
    float radius = RADIUS[role];
    vec3 d = p.p - cam;
    bool dead = p.life < 0 || std::fabs(d.x) > radius || std::fabs(d.z) > radius;
    if (role == PR_BUBBLE && (!e.underwater || p.p.y > e.waterY - 0.05f)) dead = true;
    if (role == PR_MIDGE) dead = p.life < 0 || want <= 0;
    if (role == PR_DUST && p.life >= 0 && e.underwater != (p.p.y < e.waterY)) dead = true;
    if (dead) {
      p.life = -1;
      if (p.seed >= want) continue;  // a fixed share of the slots: the live count follows 'want'
      p.age = 0;
      p.landed = false;
      p.var = rng.uniform();
      vec3 r(rng.range(-radius, radius), 0, rng.range(-radius, radius));
      switch (role) {
        case PR_FIREFLY: case PR_POLLEN: {
          p.p = cam + r;
          float base = std::max(groundAt(p.p.x, p.p.z), waterAt(p.p.x, p.p.z));
          p.p.y = base + (role == PR_FIREFLY ? rng.range(0.3f, 2.5f) : rng.range(0.5f, 5.0f));
          p.v = vec3(rng.range(-1, 1), rng.range(-0.2f, 0.2f), rng.range(-1, 1)) * (role == PR_FIREFLY ? 0.6f : 0.3f);
          p.life = rng.range(6, 20);
          break;
        }
        case PR_SNOW:
          p.p = cam + r;
          p.p.y = cam.y + rng.range(-2.0f, 14.0f);
          p.v = vec3(rng.range(-0.3f, 0.3f), -rng.range(0.6f, 1.1f), rng.range(-0.3f, 0.3f));
          p.life = rng.range(6, 20);
          break;
        case PR_BUBBLE:
          p.p = cam + vec3(rng.range(-3, 3), rng.range(-4.0f, 1.0f), rng.range(-3, 3));
          p.v = vec3(0, rng.range(0.4f, 0.9f), 0);
          p.life = rng.range(3, 8);
          break;
        case PR_LEAF: {
          if (leafSources.empty()) continue;
          const LeafSource& s = leafSources[rng.next() % leafSources.size()];
          if (rng.uniform() > s.rate) continue;
          float a = rng.range(0, 2 * PI), rr = s.r * std::sqrt(rng.uniform());
          p.p = s.c + vec3(std::cos(a) * rr, rng.range(-0.6f, 0.05f) * s.r, std::sin(a) * rr);
          if (p.p.y < groundAt(p.p.x, p.p.z) + 1.0f) continue;
          float th = rng.range(0, 2 * PI);
          p.dir = vec3(std::cos(th), 0, std::sin(th));
          p.v = vec3(0);
          p.ang = rng.range(0, 2 * PI);
          p.spin = rng.range(-1.6f, 1.6f);
          p.pal = s.pal;
          p.life = 60.0f;
          break;
        }
        case PR_DUST:
          if (e.underwater) {  // marine snow
            p.p = cam + vec3(rng.range(-10, 10), rng.range(-6.0f, 2.0f), rng.range(-10, 10));
            if (p.p.y > e.waterY - 0.2f) continue;
          } else {
            p.p = cam + vec3(r.x, rng.range(-2.0f, 3.5f), r.z);
            p.p.y = std::max(p.p.y, std::max(groundAt(p.p.x, p.p.z), waterAt(p.p.x, p.p.z)) + 0.2f);
          }
          p.v = vec3(rng.range(-0.1f, 0.1f), rng.range(-0.05f, 0.05f), rng.range(-0.1f, 0.1f));
          p.life = rng.range(6, 14);
          break;
        case PR_MIDGE:
          p.life = rng.range(3, 9);
          break;
        case PR_SPRAY: {
          if (sprayT <= 0 || rng.uniform() < 0.3f) {  // look for the surf line: shallow sea water
            float x = cam.x + r.x, z = cam.z + r.z;
            float g = groundAt(x, z), w = waterAt(x, z);
            if (std::fabs(w - e.seaLevel) > 0.3f || w - g < 0.05f || w - g > 1.0f) continue;
            sprayAt = vec3(x, w, z);
            sprayT = rng.range(0.3f, 0.9f);
          }
          p.p = sprayAt + vec3(rng.range(-0.9f, 0.9f), 0.05f, rng.range(-0.9f, 0.9f));
          p.v = e.wind * 0.5f + vec3(rng.range(-0.5f, 0.5f), rng.range(0.9f, 2.3f), rng.range(-0.5f, 0.5f));
          p.life = rng.range(0.7f, 1.5f);
          break;
        }
        case PR_DRIFT:  // blizzard: snow driven by the wind, some of it skimming the ground
          p.p = cam + vec3(r.x, rng.range(-1.7f, 6.0f), r.z);
          p.p.y = std::max(p.p.y, groundAt(p.p.x, p.p.z) + 0.05f);
          p.v = e.wind * rng.range(0.75f, 1.2f) + vec3(rng.range(-1.0f, 1.0f), -rng.range(0.6f, 1.8f), rng.range(-1.0f, 1.0f));
          p.life = rng.range(1.5f, 4.0f);
          break;
        case PR_RAIN:
          p.p = cam + vec3(r.x, rng.range(-3.0f, 14.0f), r.z);
          p.v = e.wind * 0.6f + vec3(0, -rng.range(7.0f, 9.5f), 0);
          p.dir.y = std::max(groundAt(p.p.x, p.p.z), waterAt(p.p.x, p.p.z));  // where it lands (falls nearly straight)
          p.life = 4.0f;
          break;
        default: continue;
      }
    }
    p.life -= dt;
    p.age += dt;
    float t = t0 + p.seed * 100.0f;
    float a = 0, size = 0.03f, shape = 0, squash = 1;
    vec3 c;
    switch (role) {
      case PR_FIREFLY: {
        p.v += vec3(std::sin(t * 0.7f), std::sin(t * 1.3f) * 0.4f, std::cos(t * 0.9f)) * dt * 0.6f;
        p.v = p.v * (1.0f - dt * 0.3f);
        float base = std::max(groundAt(p.p.x, p.p.z), waterAt(p.p.x, p.p.z));
        if (p.p.y < base + 0.2f) p.v.y = std::fabs(p.v.y) + 0.1f;
        if (p.p.y > base + 4.0f) p.v.y -= dt * 0.5f;
        float blink = std::pow(std::max(0.0f, std::sin(t * 1.7f + p.seed * 30.0f)), 3.0f);
        a = blink * e.night;
        size = 0.09f;
        c = vec3(2.25f, 3.0f, 0.75f);
        break;
      }
      case PR_POLLEN:
        if (p.var < e.seeds) {  // fluffy seed: rides the wind, bobs on the air
          p.v += (e.wind * 0.45f + vec3(std::sin(t * 0.5f) * 0.3f, std::sin(t * 0.7f) * 0.15f - 0.03f, std::cos(t * 0.6f) * 0.3f) - p.v) * dt * 0.6f;
          a = day * 0.7f;
          size = 0.05f;
          c = (e.lightCol * 0.45f + e.skyAmb * 1.4f) * 0.9f;
        } else {
          p.v += vec3(0.3f + std::sin(t * 0.3f) * 0.2f, std::sin(t * 0.8f) * 0.1f, std::cos(t * 0.4f) * 0.2f) * dt * 0.3f;
          p.v = p.v * (1.0f - dt * 0.2f);
          a = day * 0.55f;
          c = (e.lightCol * 0.35f + e.skyAmb * 0.6f) * 0.8f;
        }
        break;
      case PR_SNOW:
        p.v.x += std::sin(t * 1.1f) * dt * 0.4f;
        p.v.z += std::cos(t * 0.9f) * dt * 0.4f;
        if (p.p.y < groundAt(p.p.x, p.p.z)) p.life = -1;
        a = 0.8f;
        size = 0.05f;
        c = (e.lightCol * 0.5f + e.skyAmb * 1.2f) * 0.9f + vec3(0.05f);
        break;
      case PR_BUBBLE:
        p.v.x = std::sin(t * 6.0f) * 0.08f;
        p.v.z = std::cos(t * 5.0f) * 0.08f;
        a = 0.35f;
        size = 0.012f;
        c = e.skyAmb * 2.0f + e.lightCol * 0.2f + vec3(0.05f, 0.08f, 0.08f);
        break;
      case PR_LEAF: {
        float ph = t * (1.1f + p.var * 1.2f);
        if (!p.landed) {  // tumbling flutter: side-to-side sway, faster drop when edge-on
          float sw = std::sin(ph);
          p.v.x = e.wind.x * 0.3f + p.dir.x * sw * 0.75f;
          p.v.z = e.wind.z * 0.3f + p.dir.z * sw * 0.75f;
          p.v.y = -(0.35f + 0.55f * std::fabs(std::cos(ph))) * (0.8f + p.var * 0.4f);
          p.ang += p.spin * dt;
          squash = std::cos(ph * 0.5f + p.var * 6.0f);
          float g = groundAt(p.p.x, p.p.z), w = waterAt(p.p.x, p.p.z);
          if (p.p.y + p.v.y * dt <= std::max(g, w) + 0.03f) {
            p.landed = true;
            p.p.y = std::max(g, w) + 0.03f;
            p.v = w > g ? e.wind * 0.04f : vec3(0);  // floats away slowly on water
            p.life = std::min(p.life, rng.range(4.0f, 9.0f));
          }
        } else {
          squash = 0.55f;
        }
        a = clampf(p.age * 1.5f, 0, 1);
        size = (p.pal == LP_JUNGLE ? 0.2f : 0.15f) * (0.75f + p.var * 0.5f);
        c = leafColor(p.pal, p.var) * (squash < 0 ? 0.8f : 1.0f);  // albedo: lit in the shader (shadows)
        shape = 1;
        break;
      }
      case PR_DUST:
        if (e.underwater) {  // marine snow: slow sinking flecks
          p.v.y = -0.04f;
          p.v.x = std::sin(t * 0.4f) * 0.05f;
          p.v.z = std::cos(t * 0.3f) * 0.05f;
          a = 0.45f;
          size = 0.02f;
          c = e.skyAmb * 1.6f + e.lightCol * 0.15f + vec3(0.02f, 0.04f, 0.04f);
        } else {  // dust motes glinting in the sun
          p.v += (vec3(std::sin(t * 0.37f), std::sin(t * 0.23f) * 0.4f, std::cos(t * 0.31f)) * 0.08f + e.wind * 0.05f - p.v) * dt * 0.5f;
          float glint = 0.55f + 0.45f * std::sin(t * 2.3f + p.seed * 50.0f);
          a = day * glint * 0.6f;
          size = 0.02f;
          c = e.lightCol * 0.3f + e.skyAmb * 0.25f;
        }
        break;
      case PR_MIDGE: {
        int k = (int)(i % NSWARM);
        float w = 0.6f + p.var * 0.7f;
        p.p = swarm[k] + vec3(std::sin(t * (2.1f + p.var * 2.0f) + p.seed * 40.0f) * 0.8f,
                              std::sin(t * (3.3f + p.var)) * 0.35f + std::sin(t * 7.0f + p.seed * 9.0f) * 0.1f,
                              std::cos(t * (1.7f + p.var * 2.3f) + p.seed * 17.0f) * 0.8f) * w;
        p.v = vec3(0);
        a = 0.8f * clampf(swarmT[k] * 0.5f, 0, 1) * clampf((swarmL[k] - swarmT[k]) * 0.5f, 0, 1);
        size = 0.016f;
        c = e.lightCol * 0.06f + e.skyAmb * 0.15f;
        shape = 2;
        break;
      }
      case PR_DRIFT: {
        // eddies; flakes reaching the ground skim along it (spindrift) instead of settling
        p.v += vec3(std::sin(t * 3.1f), std::sin(t * 2.3f) * 0.5f, std::cos(t * 2.7f)) * (3.0f * dt);
        p.v += (e.wind - vec3(p.v.x, 0.0f, p.v.z)) * (0.8f * dt);
        float g = groundAt(p.p.x, p.p.z);
        if (p.p.y < g + 0.05f) { p.p.y = g + 0.05f; p.v.y = std::fabs(p.v.y) * 0.3f; }
        a = 0.6f;
        size = 0.022f;
        c = (e.lightCol * 0.5f + e.skyAmb * 1.2f) * 0.95f + vec3(0.04f);
        shape = 3;
        break;
      }
      case PR_RAIN: {
        if (p.p.y < p.dir.y) p.life = -1;
        a = 0.4f;
        size = 0.011f;
        c = e.skyAmb * 1.5f + e.lightCol * 0.2f + vec3(0.02f);
        shape = 3;
        break;
      }
      case PR_SPRAY:
        p.v.y -= 3.5f * dt;
        if (p.p.y < sprayAt.y - 0.5f) p.life = -1;
        a = 0.45f;
        size = 0.045f;
        c = e.skyAmb * 1.7f + e.lightCol * 0.45f;
        break;
      default: break;
    }
    p.p += p.v * dt;
    if (role != PR_MIDGE) {
      float fadeIn = (role == PR_LEAF || role == PR_BUBBLE) ? 1.0f : clampf(p.age * (role == PR_SPRAY ? 8.0f : role == PR_DRIFT || role == PR_RAIN ? 4.0f : 0.5f), 0, 1);
      a *= clampf(p.life, 0, 1) * fadeIn;
    }
    if (a < 0.01f) continue;
    drawn[role]++;
    float pp[12] = {p.p.x, p.p.y, p.p.z, size, c.x, c.y, c.z, a, shape, p.ang, squash, 0};
    if (shape == 3) { pp[9] = p.v.x; pp[10] = p.v.y; pp[11] = p.v.z; }  // streak along the motion
    gpu.insert(gpu.end(), pp, pp + 12);
  }
  active = (int)(gpu.size() / 12);
  if (active) {
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)(gpu.size() * sizeof(float)), gpu.data());
  }
}
