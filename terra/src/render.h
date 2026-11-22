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

// Pollen by day, fireflies by night, snow flakes in the cold, bubbles under water.
struct Particles {
  struct P { vec3 p, v; float life, seed; int kind; };
  std::vector<P> ps;
  std::vector<float> gpu;
  GLuint vao = 0, vbo = 0;
  Rng rng{77};
  int active = 0;
  void init();
  void burstBubbles(vec3 at, int count);
  void shift(float dx, float dz);
  // groundAt(x,z) / waterAt(x,z): local-frame queries
  template <class G, class W>
  void update(float dt, float time, vec3 cam, float night, float snow, bool underwater, float waterY, vec3 lightCol,
              vec3 skyAmb, G groundAt, W waterAt);
};

bool saveScreenshot(const char* path, int w, int h);

// ------------------------------------------------------------------ template implementation
template <class G, class W>
void Particles::update(float dt, float time, vec3 cam, float night, float snow, bool underwater, float waterY, vec3 lightCol,
                       vec3 skyAmb, G groundAt, W waterAt) {
  gpu.clear();
  for (size_t i = 0; i < ps.size(); i++) {
    P& p = ps[i];
    // slot roles: 0 fireflies, 1 pollen, 2 snow, 3 bubbles
    int role = (int)(i % 4);
    float want = role == 0 ? night * (underwater ? 0 : 1)
               : role == 1 ? (1.0f - night) * 0.8f * (1.0f - snow) * (underwater ? 0 : 1)
               : role == 2 ? snow * (underwater ? 0 : 1)
               : (underwater ? 1.0f : 0.0f);
    float radius = role == 0 ? 35.0f : (role == 2 ? 30.0f : (role == 3 ? 6.0f : 22.0f));
    vec3 d = p.p - cam;
    bool dead = p.life < 0 || std::fabs(d.x) > radius || std::fabs(d.z) > radius;
    if (role == 3 && !underwater) dead = true;
    if (role == 3 && p.life >= 0 && p.p.y > waterY - 0.05f) dead = true;
    if (dead) {
      if (p.kind != 3 || !underwater) p.kind = role;
      if (p.seed > want) { p.life = -1; p.seed = rng.uniform(); continue; }
      p.kind = role;
      p.p = cam + vec3(rng.range(-radius, radius), 0, rng.range(-radius, radius));
      float g = groundAt(p.p.x, p.p.z);
      float wl = waterAt(p.p.x, p.p.z);
      float base = std::max(g, wl);
      if (role == 0) p.p.y = base + rng.range(0.3f, 2.5f);
      else if (role == 1) p.p.y = base + rng.range(0.5f, 5.0f);
      else if (role == 2) p.p.y = cam.y + rng.range(-2.0f, 14.0f);
      else p.p = cam + vec3(rng.range(-3, 3), rng.range(-4.0f, 1.0f), rng.range(-3, 3));
      p.v = role == 2 ? vec3(rng.range(-0.3f, 0.3f), -rng.range(0.6f, 1.1f), rng.range(-0.3f, 0.3f))
          : role == 3 ? vec3(0, rng.range(0.4f, 0.9f), 0)
          : vec3(rng.range(-1, 1), rng.range(-0.2f, 0.2f), rng.range(-1, 1)) * (role == 0 ? 0.6f : 0.3f);
      p.life = role == 3 ? rng.range(3, 8) : rng.range(6, 20);
    }
    p.life -= dt;
    float t = time + p.seed * 100.0f;
    if (p.kind == 0) {
      p.v += vec3(std::sin(t * 0.7f), std::sin(t * 1.3f) * 0.4f, std::cos(t * 0.9f)) * dt * 0.6f;
      p.v = p.v * (1.0f - dt * 0.3f);
      float base = std::max(groundAt(p.p.x, p.p.z), waterAt(p.p.x, p.p.z));
      if (p.p.y < base + 0.2f) p.v.y = std::fabs(p.v.y) + 0.1f;
      if (p.p.y > base + 4.0f) p.v.y -= dt * 0.5f;
    } else if (p.kind == 1) {
      p.v += vec3(0.3f + std::sin(t * 0.3f) * 0.2f, std::sin(t * 0.8f) * 0.1f, std::cos(t * 0.4f) * 0.2f) * dt * 0.3f;
      p.v = p.v * (1.0f - dt * 0.2f);
    } else if (p.kind == 2) {
      p.v.x += std::sin(t * 1.1f) * dt * 0.4f;
      p.v.z += std::cos(t * 0.9f) * dt * 0.4f;
      if (p.p.y < groundAt(p.p.x, p.p.z)) p.life = -1;
    } else {
      p.v.x = std::sin(t * 6.0f) * 0.08f;
      p.v.z = std::cos(t * 5.0f) * 0.08f;
    }
    p.p += p.v * dt;
    float fade = clampf(p.life, 0, 1) * clampf((20.0f - p.life) * 0.5f, 0, 1);
    float a = 0, size = 0.03f;
    vec3 c;
    if (p.kind == 0) {
      float blink = std::pow(std::max(0.0f, std::sin(t * 1.7f + p.seed * 30.0f)), 3.0f);
      a = blink * fade * night;
      size = 0.09f;
      c = vec3(2.25f, 3.0f, 0.75f);
    } else if (p.kind == 1) {
      a = fade * (1.0f - night) * 0.55f;
      c = (lightCol * 0.35f + skyAmb * 0.6f) * 0.8f;
    } else if (p.kind == 2) {
      a = fade * 0.8f;
      size = 0.05f;
      c = (lightCol * 0.5f + skyAmb * 1.2f) * 0.9f + vec3(0.05f);
    } else {
      a = fade * 0.35f;
      size = 0.012f;
      c = skyAmb * 2.0f + lightCol * 0.2f + vec3(0.05f, 0.08f, 0.08f);
    }
    if (a < 0.01f) continue;
    float pp[8] = {p.p.x, p.p.y, p.p.z, size, c.x, c.y, c.z, a};
    gpu.insert(gpu.end(), pp, pp + 8);
  }
  active = (int)(gpu.size() / 8);
  if (active) {
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)(gpu.size() * sizeof(float)), gpu.data());
  }
}
