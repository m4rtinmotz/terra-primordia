#include "render.h"
#include "shaders.h"
#include <cstdio>
#include <cstdarg>
#include <cstdlib>
#include <algorithm>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

FILE* gLogFile = nullptr;

void logf(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  if (gLogFile) { vfprintf(gLogFile, fmt, ap); fflush(gLogFile); }
  va_end(ap);
  va_start(ap, fmt);
  vfprintf(stdout, fmt, ap);
  fflush(stdout);
  va_end(ap);
}

void fatal(const std::string& msg) {
  logf("FATAL: %s\n", msg.c_str());
#ifdef _WIN32
  MessageBoxA(nullptr, msg.c_str(), "Terra Primordia - erreur", MB_OK | MB_ICONERROR);
#endif
  std::exit(1);
}

GLint Program::loc(const char* n) {
  auto it = locs.find(n);
  if (it != locs.end()) return it->second;
  GLint l = glGetUniformLocation(id, n);
  locs[n] = l;
  return l;
}

static GLuint compileShader(GLenum type, const std::string& src, const char* name) {
  GLuint s = glCreateShader(type);
  const char* p = src.c_str();
  glShaderSource(s, 1, &p, nullptr);
  glCompileShader(s);
  GLint ok = 0;
  glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    GLint len = 0;
    glGetShaderiv(s, GL_INFO_LOG_LENGTH, &len);
    std::string log(std::max(len, 1), '\0');
    glGetShaderInfoLog(s, len, nullptr, &log[0]);
    fatal(std::string("Shader compile error (") + name + (type == GL_VERTEX_SHADER ? " VS" : " FS") + "):\n" + log);
  }
  return s;
}

Program makeProgram(const char* vs, const char* fs, bool shadow, const char* name, bool withCommon) {
  std::string head = "#version 330 core\n";
  if (shadow) head += "#define SHADOW\n";
  std::string common = withCommon ? SH_COMMON : "";
  GLuint v = compileShader(GL_VERTEX_SHADER, head + common + vs, name);
  GLuint f = compileShader(GL_FRAGMENT_SHADER, head + "#define FRAGMENT\n" + common + fs, name);
  Program p;
  p.id = glCreateProgram();
  glAttachShader(p.id, v);
  glAttachShader(p.id, f);
  glLinkProgram(p.id);
  GLint ok = 0;
  glGetProgramiv(p.id, GL_LINK_STATUS, &ok);
  if (!ok) {
    GLint len = 0;
    glGetProgramiv(p.id, GL_INFO_LOG_LENGTH, &len);
    std::string log(std::max(len, 1), '\0');
    glGetProgramInfoLog(p.id, len, nullptr, &log[0]);
    fatal(std::string("Shader link error (") + name + "):\n" + log);
  }
  glDeleteShader(v);
  glDeleteShader(f);
  return p;
}

GpuMesh uploadMesh(const MeshData& m) {
  GpuMesh g;
  glGenBuffers(1, &g.vbo);
  glBindBuffer(GL_ARRAY_BUFFER, g.vbo);
  glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(std::max<size_t>(m.v.size(), 1) * sizeof(Vtx)), m.v.empty() ? nullptr : m.v.data(), GL_STATIC_DRAW);
  glGenBuffers(1, &g.ibo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.ibo);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(std::max<size_t>(m.idx.size(), 1) * 4), m.idx.empty() ? nullptr : m.idx.data(), GL_STATIC_DRAW);
  g.count = (int)m.idx.size();
  return g;
}

GLuint makeVegVao(const GpuMesh& mesh) {
  GLuint vao;
  glGenVertexArrays(1, &vao);
  glBindVertexArray(vao);
  glBindBuffer(GL_ARRAY_BUFFER, mesh.vbo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh.ibo);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)0);
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)12);
  glEnableVertexAttribArray(2);
  glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)24);
  glEnableVertexAttribArray(3);
  glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)36);
  // instance attributes: pointers are set per draw (they depend on the chunk buffer)
  glBindBuffer(GL_ARRAY_BUFFER, mesh.vbo);
  glEnableVertexAttribArray(4);
  glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, 32, (void*)0);
  glVertexAttribDivisor(4, 1);
  glEnableVertexAttribArray(5);
  glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, 32, (void*)16);
  glVertexAttribDivisor(5, 1);
  glBindVertexArray(0);
  return vao;
}

// ------------------------------------------------------------------ creatures
void CreatureGpu::init(const CMesh& m) {
  glGenVertexArrays(1, &vao);
  glBindVertexArray(vao);
  glGenBuffers(1, &vbo);
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(std::max<size_t>(m.v.size(), 1) * sizeof(CVtx)), m.v.empty() ? nullptr : m.v.data(), GL_STATIC_DRAW);
  glGenBuffers(1, &ibo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(std::max<size_t>(m.idx.size(), 1) * 4), m.idx.empty() ? nullptr : m.idx.data(), GL_STATIC_DRAW);
  count = (int)m.idx.size();
  const int S = sizeof(CVtx);
  glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, S, (void*)0);
  glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, S, (void*)12);
  glEnableVertexAttribArray(2); glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, S, (void*)24);
  glEnableVertexAttribArray(3); glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, S, (void*)36);
  glEnableVertexAttribArray(4); glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, S, (void*)48);
  glGenBuffers(1, &instVbo);
  glBindBuffer(GL_ARRAY_BUFFER, instVbo);
  capacity = 64;
  glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(capacity * sizeof(CreatureInstance)), nullptr, GL_DYNAMIC_DRAW);
  const int IS = sizeof(CreatureInstance);
  for (int a = 0; a < 3; a++) {
    glEnableVertexAttribArray(5 + a);
    glVertexAttribPointer(5 + a, 4, GL_FLOAT, GL_FALSE, IS, (void*)(size_t)(a * 16));
    glVertexAttribDivisor(5 + a, 1);
  }
  glBindVertexArray(0);
}
void CreatureGpu::upload(const std::vector<CreatureInstance>& v) {
  n = (int)v.size();
  if (!n) return;
  glBindBuffer(GL_ARRAY_BUFFER, instVbo);
  if (v.size() > capacity) {
    capacity = v.size() * 2;
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(capacity * sizeof(CreatureInstance)), nullptr, GL_DYNAMIC_DRAW);
  }
  glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)(v.size() * sizeof(CreatureInstance)), v.data());
}
void CreatureGpu::draw() {
  if (!n || !count) return;
  glBindVertexArray(vao);
  glDrawElementsInstanced(GL_TRIANGLES, count, GL_UNSIGNED_INT, (void*)0, n);
}

// ------------------------------------------------------------------ shadows
static void depthArrayParams() {
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
}

void Shadows::create(int quality) {
  destroy();
  if (!dummy) {  // always keep a valid depth-array texture to bind
    glGenTextures(1, &dummy);
    glBindTexture(GL_TEXTURE_2D_ARRAY, dummy);
    float one = 1.0f;
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT24, 1, 1, 1, 0, GL_DEPTH_COMPONENT, GL_FLOAT, &one);
    depthArrayParams();
  }
  static const int N[5] = {0, 2, 2, 3, 4};
  static const int RES[5] = {0, 1024, 1536, 2048, 2048};
  n = N[std::max(0, std::min(4, quality))];
  res = RES[std::max(0, std::min(4, quality))];
  pcf = quality >= 4 ? 2 : 1;
  if (!n) return;
  glGenTextures(1, &tex);
  glBindTexture(GL_TEXTURE_2D_ARRAY, tex);
  glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT24, res, res, n, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
  depthArrayParams();
  glGenFramebuffers(1, &fbo);
  glBindFramebuffer(GL_FRAMEBUFFER, fbo);
  glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, tex, 0, 0);
  glDrawBuffer(GL_NONE);
  glReadBuffer(GL_NONE);
  GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  if (st != GL_FRAMEBUFFER_COMPLETE) {
    logf("Shadow framebuffer incomplete (0x%x): shadows disabled\n", st);
    destroy();
  }
}

void Shadows::destroy() {
  if (tex) glDeleteTextures(1, &tex);
  if (fbo) glDeleteFramebuffers(1, &fbo);
  tex = fbo = 0;
  n = 0;
}

void Shadows::compute(vec3 eye, vec3 fwd, vec3 right, vec3 up, float fovY, float aspect, vec3 L, float shadowDist) {
  if (!n) return;
  farDist = shadowDist;
  const float nearD = 0.5f;
  float th = std::tan(fovY * 0.5f), tw = th * aspect;
  float prev = 0.0f;
  vec3 lup = std::fabs(L.y) > 0.99f ? vec3(0, 0, 1) : vec3(0, 1, 0);
  mat4 lv = lookAt(vec3(0), -L, lup);
  for (int i = 0; i < n; i++) {
    float r = (float)(i + 1) / n;
    float lin = nearD + (shadowDist - nearD) * r;
    float lg = nearD * std::pow(shadowDist / nearD, r);
    ends[i] = lerpf(lin, lg, 0.72f);
    float d0 = prev * 0.6f, d1 = ends[i];
    // bounding sphere of the slice: rigid with the camera, so its size never changes when looking around
    vec3 corners[8];
    int k = 0;
    for (int s = 0; s < 2; s++) {
      float d = s ? d1 : d0;
      vec3 c = eye + fwd * d;
      for (int sx = -1; sx <= 1; sx += 2)
        for (int sy = -1; sy <= 1; sy += 2) corners[k++] = c + right * (tw * d * sx) + up * (th * d * sy);
    }
    vec3 center(0);
    for (auto& c : corners) center += c;
    center = center / 8.0f;
    float R = 0;
    for (auto& c : corners) R = std::max(R, length(c - center));
    R = std::ceil(R * 4.0f) / 4.0f + 1.0f;
    // snap to whole texels in light space: no shimmering when the camera moves
    vec3 c = transformPoint(lv, center);
    float texel = 2.0f * R / res;
    c.x = std::floor(c.x / texel) * texel;
    c.y = std::floor(c.y / texel) * texel;
    float zn = -c.z - R - 300.0f, zf = -c.z + R + 30.0f;
    mats[i] = ortho(c.x - R, c.x + R, c.y - R, c.y + R, zn, zf) * lv;
    fr[i].fromMatrix(mats[i]);
    texelW[i] = texel;
    bias[i] = (0.04f + texel * 0.8f) / (zf - zn);
    prev = ends[i];
  }
}

void Shadows::bindForSampling(int unit) const {
  glActiveTexture(GL_TEXTURE0 + unit);
  glBindTexture(GL_TEXTURE_2D_ARRAY, n ? tex : dummy);
}

// ------------------------------------------------------------------ scene targets
void SceneTargets::create(int w_, int h_, int samples_) {
  destroy();
  w = std::max(1, w_); h = std::max(1, h_);
  GLint maxS = 0;
  glGetIntegerv(GL_MAX_SAMPLES, &maxS);
  samples = std::min(samples_, (int)maxS);
  if (samples < 2) samples = 0;
  glGenTextures(1, &colorTex);
  glBindTexture(GL_TEXTURE_2D, colorTex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glGenRenderbuffers(1, &depthRb);
  glBindRenderbuffer(GL_RENDERBUFFER, depthRb);
  glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
  glGenFramebuffers(1, &fbo);
  glBindFramebuffer(GL_FRAMEBUFFER, fbo);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTex, 0);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depthRb);
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) fatal("Impossible de creer le tampon de rendu.");
  if (samples) {
    glGenRenderbuffers(1, &msColor);
    glBindRenderbuffer(GL_RENDERBUFFER, msColor);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA8, w, h);
    glGenRenderbuffers(1, &msDepth);
    glBindRenderbuffer(GL_RENDERBUFFER, msDepth);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT24, w, h);
    glGenFramebuffers(1, &msFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, msFbo);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, msColor);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, msDepth);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
      logf("MSAA framebuffer incomplete: anti-aliasing disabled\n");
      glBindFramebuffer(GL_FRAMEBUFFER, 0);
      glDeleteFramebuffers(1, &msFbo);
      GLuint rb[2] = {msColor, msDepth};
      glDeleteRenderbuffers(2, rb);
      msFbo = msColor = msDepth = 0;
      samples = 0;
    }
  }
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void SceneTargets::destroy() {
  if (msFbo) glDeleteFramebuffers(1, &msFbo);
  if (fbo) glDeleteFramebuffers(1, &fbo);
  GLuint rb[3] = {msColor, msDepth, depthRb};
  for (GLuint r : rb)
    if (r) glDeleteRenderbuffers(1, &r);
  if (colorTex) glDeleteTextures(1, &colorTex);
  msFbo = msColor = msDepth = fbo = colorTex = depthRb = 0;
}

void SceneTargets::resolve() {
  if (!samples) return;
  glBindFramebuffer(GL_READ_FRAMEBUFFER, msFbo);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
  glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

// ------------------------------------------------------------------ particles
void Particles::init() {
  // slots per role: fireflies, pollen, snow, bubbles, leaves, dust, midges, spray, storm snow, rain
  static const int SLOTS[PR_COUNT] = {140, 180, 400, 120, 300, 160, 192, 96, 1400, 1500};
  ps.clear();
  for (int r = 0; r < PR_COUNT; r++)
    for (int k = 0; k < SLOTS[r]; k++) {
      P p;
      p.role = r;
      p.seed = rng.uniform();
      ps.push_back(p);
    }
  for (int k = 0; k < NSWARM; k++) swarmT[k] = swarmL[k] = 0;
  glGenVertexArrays(1, &vao);
  glBindVertexArray(vao);
  glGenBuffers(1, &vbo);
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(ps.size() * 12 * sizeof(float)), nullptr, GL_DYNAMIC_DRAW);
  for (int k = 0; k < 3; k++) {
    glEnableVertexAttribArray(k);
    glVertexAttribPointer(k, 4, GL_FLOAT, GL_FALSE, 48, (void*)(uintptr_t)(16 * k));
  }
  glBindVertexArray(0);
}
void Particles::burstBubbles(vec3 at, int count) {
  for (auto& p : ps) {
    if (p.role != PR_BUBBLE) continue;
    if (count-- <= 0) break;
    p.p = at + vec3(rng.range(-0.4f, 0.4f), rng.range(-0.6f, 0.2f), rng.range(-0.4f, 0.4f));
    p.v = vec3(0, rng.range(0.6f, 1.4f), 0);
    p.life = rng.range(1.5f, 4.0f);
    p.age = 1.0f;
  }
}
void Particles::burstSpray(vec3 at, int count) {
  for (auto& p : ps) {
    if (p.role != PR_SPRAY || p.life > 0) continue;
    if (count-- <= 0) break;
    p.p = at + vec3(rng.range(-0.8f, 0.8f), 0.05f, rng.range(-0.8f, 0.8f));
    p.v = vec3(rng.range(-1.2f, 1.2f), rng.range(1.5f, 4.0f), rng.range(-1.2f, 1.2f));
    p.life = rng.range(0.8f, 1.5f);
    p.age = 1.0f;
  }
  sprayAt.y = at.y;  // the drops die back at this surface
}
void Particles::shift(float dx, float dz) {
  vec3 d(dx, 0, dz);
  for (auto& p : ps) p.p -= d;
  for (auto& s : leafSources) s.c -= d;
  for (auto& s : swarm) s -= d;
  sprayAt -= d;
}
vec3 Particles::leafColor(int pal, float v) {
  // linear albedos, four tones per palette (picked by the leaf's variation)
  static const vec3 PAL[LP_COUNT][4] = {
      {{0.05f, 0.15f, 0.02f}, {0.09f, 0.21f, 0.02f}, {0.07f, 0.12f, 0.02f}, {0.30f, 0.26f, 0.04f}},  // jungle: greens, a yellowed one
      {{0.62f, 0.36f, 0.03f}, {0.60f, 0.17f, 0.02f}, {0.30f, 0.07f, 0.02f}, {0.26f, 0.30f, 0.04f}},  // autumn: yellow, orange, russet
      {{0.78f, 0.52f, 0.04f}, {0.66f, 0.46f, 0.07f}, {0.70f, 0.58f, 0.10f}, {0.45f, 0.40f, 0.05f}},  // golden: ginkgo, birch, larch
      {{0.33f, 0.11f, 0.02f}, {0.26f, 0.12f, 0.04f}, {0.40f, 0.18f, 0.04f}, {0.20f, 0.14f, 0.05f}},  // rust: swamp cypress
      {{0.30f, 0.30f, 0.06f}, {0.40f, 0.28f, 0.07f}, {0.24f, 0.22f, 0.06f}, {0.45f, 0.36f, 0.10f}},  // dry: acacia, baobab
  };
  int k = std::min(3, (int)(v * 4.0f));
  return PAL[std::max(0, std::min(pal, LP_COUNT - 1))][k];
}

// ------------------------------------------------------------------ screenshots
bool writeBMP(const char* path, int w, int h, const std::vector<uint8_t>& rgb, bool topDown) {
  FILE* f = fopen(path, "wb");
  if (!f) return false;
  int rowSize = (w * 3 + 3) & ~3;
  uint32_t dataSize = (uint32_t)(rowSize * h);
  uint8_t hdr[54] = {'B', 'M'};
  auto put32 = [&](int off, uint32_t v) { for (int i = 0; i < 4; i++) hdr[off + i] = (uint8_t)(v >> (8 * i)); };
  put32(2, 54 + dataSize); put32(10, 54); put32(14, 40); put32(18, (uint32_t)w); put32(22, (uint32_t)h);
  hdr[26] = 1; hdr[28] = 24; put32(34, dataSize);
  fwrite(hdr, 1, 54, f);
  std::vector<uint8_t> row(rowSize, 0);
  for (int y = 0; y < h; y++) {
    for (int x = 0; x < w; x++) {
      const uint8_t* p = &rgb[((size_t)(topDown ? h - 1 - y : y) * w + x) * 3];  // BMP rows go bottom-up
      row[x * 3 + 0] = p[2]; row[x * 3 + 1] = p[1]; row[x * 3 + 2] = p[0];
    }
    fwrite(row.data(), 1, rowSize, f);
  }
  fclose(f);
  return true;
}

bool saveScreenshot(const char* path, int w, int h) {
  std::vector<uint8_t> px((size_t)w * h * 3);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  glReadBuffer(GL_BACK);
  glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
  return writeBMP(path, w, h, px, false);
}
