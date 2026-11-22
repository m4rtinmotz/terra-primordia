// 2D UI renderer + settings menu. See ui.h.
//
// GL state contract of Ui::end(): it sets the viewport to the full framebuffer and the
// blend func to (SRC_ALPHA, ONE_MINUS_SRC_ALPHA), and on return leaves GL_BLEND disabled,
// GL_DEPTH_TEST enabled, GL_SCISSOR_TEST disabled, GL_CULL_FACE as it was, program 0,
// VAO 0, GL_ARRAY_BUFFER 0. The active texture unit is not touched.
#include "ui.h"
#include <cmath>
#include <cstdio>
#include <cstring>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#endif
#include "thirdparty/stb_easy_font.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

// ---------------------------------------------------------------------------------------
// UTF-8 / accent mapping
// ---------------------------------------------------------------------------------------
namespace {

enum Accent { AC_NONE, AC_ACUTE, AC_GRAVE, AC_CIRC, AC_DIAER, AC_CEDIL, AC_TILDE, AC_RING };
enum Special { SP_NONE, SP_LQUOTE, SP_RQUOTE, SP_DEGREE, SP_MIDDOT };

// What to draw for a code point: up to 3 ASCII base chars, an accent on the first one,
// or a special hand-made glyph.
struct CpMap { char base[4]; Accent acc; Special sp; };

unsigned decodeUtf8(const unsigned char*& p) {
  unsigned c = *p++;
  if (c < 0x80) return c;
  int extra = 0;
  unsigned cp = 0;
  if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; extra = 1; }
  else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; extra = 2; }
  else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; extra = 3; }
  else return '?';  // stray continuation byte
  for (int i = 0; i < extra; ++i) {
    if ((*p & 0xC0) != 0x80) return '?';  // truncated sequence: do not consume
    cp = (cp << 6) | (*p++ & 0x3F);
  }
  return cp;
}

CpMap mapCp(unsigned cp) {
  CpMap m = {{0, 0, 0, 0}, AC_NONE, SP_NONE};
  auto set = [&](const char* b, Accent a) {
    for (int i = 0; i < 3 && b[i]; ++i) m.base[i] = b[i];
    m.acc = a;
  };
  if (cp >= 32 && cp < 127) { m.base[0] = (char)cp; return m; }
  // Latin-1 letters with diacritics: table indexed by cp - 0xC0.
  static const char latinBase[] = "AAAAAAACEEEEIIII" "DNOOOOOxOUUUUYTs" "aaaaaaaceeeeiiii" "dnooooo/ouuuuyty";
  static const unsigned char latinAcc[64] = {
    AC_GRAVE, AC_ACUTE, AC_CIRC, AC_TILDE, AC_DIAER, AC_RING, AC_NONE, AC_CEDIL,
    AC_GRAVE, AC_ACUTE, AC_CIRC, AC_DIAER, AC_GRAVE, AC_ACUTE, AC_CIRC, AC_DIAER,
    AC_NONE, AC_TILDE, AC_GRAVE, AC_ACUTE, AC_CIRC, AC_TILDE, AC_DIAER, AC_NONE,
    AC_NONE, AC_GRAVE, AC_ACUTE, AC_CIRC, AC_DIAER, AC_ACUTE, AC_NONE, AC_NONE,
    AC_GRAVE, AC_ACUTE, AC_CIRC, AC_TILDE, AC_DIAER, AC_RING, AC_NONE, AC_CEDIL,
    AC_GRAVE, AC_ACUTE, AC_CIRC, AC_DIAER, AC_GRAVE, AC_ACUTE, AC_CIRC, AC_DIAER,
    AC_NONE, AC_TILDE, AC_GRAVE, AC_ACUTE, AC_CIRC, AC_TILDE, AC_DIAER, AC_NONE,
    AC_NONE, AC_GRAVE, AC_ACUTE, AC_CIRC, AC_DIAER, AC_ACUTE, AC_NONE, AC_DIAER,
  };
  if (cp >= 0xC0 && cp <= 0xFF) {
    if (cp == 0xC6) { set("AE", AC_NONE); return m; }
    if (cp == 0xE6) { set("ae", AC_NONE); return m; }
    if (cp == 0xDF) { set("ss", AC_NONE); return m; }
    m.base[0] = latinBase[cp - 0xC0];
    m.acc = (Accent)latinAcc[cp - 0xC0];
    return m;
  }
  switch (cp) {
    case 0x152: set("OE", AC_NONE); break;
    case 0x153: set("oe", AC_NONE); break;
    case 0x178: set("Y", AC_DIAER); break;
    case 0xAB: m.sp = SP_LQUOTE; break;
    case 0xBB: m.sp = SP_RQUOTE; break;
    case 0xB0: m.sp = SP_DEGREE; break;
    case 0xB7: case 0x2022: m.sp = SP_MIDDOT; break;
    case 0x2026: set("...", AC_NONE); break;
    case 0x2018: case 0x2019: case 0x2032: set("'", AC_NONE); break;
    case 0x201C: case 0x201D: set("\"", AC_NONE); break;
    case 0x2010: case 0x2011: case 0x2013: case 0x2014: case 0x2212: set("-", AC_NONE); break;
    case 0xA0: case 0x202F: case 0x2009: case 0x2007: case '\t': set(" ", AC_NONE); break;
    case 0xB2: set("2", AC_NONE); break;
    case 0xB3: set("3", AC_NONE); break;
    case 0x20AC: set("E", AC_NONE); break;
    default: set("?", AC_NONE); break;
  }
  return m;
}

struct Cell { signed char x, y; };

// Accent pixels relative to (L, top) where L = left column of a 3-wide box centered on the
// glyph, top = first accent row. Rows: 0 upper, 1 lower.
const Cell kAcute[] = {{2, 0}, {1, 1}};
const Cell kGrave[] = {{0, 0}, {1, 1}};
const Cell kCirc[] = {{1, 0}, {0, 1}, {2, 1}};
const Cell kDiaer[] = {{0, 1}, {2, 1}};
const Cell kTilde[] = {{0, 1}, {1, 0}, {2, 1}, {3, 0}};
const Cell kRing[] = {{0, -1}, {1, -1}, {2, -1}, {0, 0}, {2, 0}, {0, 1}, {1, 1}, {2, 1}};
// Cedilla relative to (L, baseline+1).
const Cell kCedil[] = {{1, 0}, {1, 1}, {0, 2}};

// Special glyphs (absolute font-unit cells) with their advance.
const Cell kLQuote[] = {{1, 3}, {0, 4}, {1, 5}, {3, 3}, {2, 4}, {3, 5}};
const Cell kRQuote[] = {{0, 3}, {1, 4}, {0, 5}, {2, 3}, {3, 4}, {2, 5}};
const Cell kDegree[] = {{0, 0}, {1, 0}, {2, 0}, {0, 1}, {2, 1}, {0, 2}, {1, 2}, {2, 2}};
const Cell kMidDot[] = {{0, 4}};

const int kLineUnits = 15;  // line advance for '\n' (12 + room for capital accents)

}  // namespace

// ---------------------------------------------------------------------------------------
// Ui
// ---------------------------------------------------------------------------------------
Ui::Ui() { buildGlyphs(); }

void Ui::buildGlyphs() {
  gq_.clear();
  for (int c = 32; c < 127; ++c) {
    char str[2] = {(char)c, 0};
    float buf[16 * 64];  // 64 quads max per glyph (actual max is ~12)
    int n = stb_easy_font_print(0, 0, str, nullptr, buf, (int)sizeof(buf));
    Glyph& g = glyphs_[c - 32];
    g.first = (unsigned short)gq_.size();
    g.count = (unsigned short)n;
    g.advance = (unsigned char)(stb_easy_font_charinfo[c - 32].advance & 15);
    int top = 100;
    for (int q = 0; q < n; ++q) {
      const float* v = buf + q * 16;  // 4 vertices x (x, y, z, rgba) = 16 floats
      GQuad gqq = {(signed char)v[0], (signed char)v[1], (signed char)v[8], (signed char)v[9]};
      if (gqq.y0 < top) top = gqq.y0;
      gq_.push_back(gqq);
    }
    g.lower = top >= 2;
  }
  glyphs_[95].count = 0;  // unused slot (DEL)
}

float Ui::unitFor(float size) {
  float u = std::floor(size / 12.f + 0.5f);
  return u < 1.f ? 1.f : u;
}

static GLuint compileShader(GLenum type, const char* src) {
  GLuint sh = glCreateShader(type);
  glShaderSource(sh, 1, &src, nullptr);
  glCompileShader(sh);
  GLint ok = 0;
  glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[1024];
    glGetShaderInfoLog(sh, sizeof(log), nullptr, log);
    std::fprintf(stderr, "UI shader error: %s\n", log);
    glDeleteShader(sh);
    return 0;
  }
  return sh;
}

bool Ui::init() {
  static const char* vs =
      "#version 330 core\n"
      "layout(location=0) in vec2 aPos;\n"
      "layout(location=1) in vec4 aCol;\n"
      "uniform vec2 uScreen;\n"
      "out vec4 vCol;\n"
      "void main(){ vCol = aCol;\n"
      "  gl_Position = vec4(aPos.x / uScreen.x * 2.0 - 1.0, 1.0 - aPos.y / uScreen.y * 2.0, 0.0, 1.0); }\n";
  static const char* fs =
      "#version 330 core\n"
      "in vec4 vCol;\n"
      "out vec4 oCol;\n"
      "void main(){ oCol = vCol; }\n";
  GLuint v = compileShader(GL_VERTEX_SHADER, vs);
  GLuint f = compileShader(GL_FRAGMENT_SHADER, fs);
  if (!v || !f) return false;
  prog_ = glCreateProgram();
  glAttachShader(prog_, v);
  glAttachShader(prog_, f);
  glLinkProgram(prog_);
  glDeleteShader(v);
  glDeleteShader(f);
  GLint ok = 0;
  glGetProgramiv(prog_, GL_LINK_STATUS, &ok);
  if (!ok) {
    char log[1024];
    glGetProgramInfoLog(prog_, sizeof(log), nullptr, log);
    std::fprintf(stderr, "UI link error: %s\n", log);
    return false;
  }
  locScreen_ = glGetUniformLocation(prog_, "uScreen");
  glGenVertexArrays(1, &vao_);
  glGenBuffers(1, &vbo_);
  glBindVertexArray(vao_);
  glBindBuffer(GL_ARRAY_BUFFER, vbo_);
  vboCap_ = 64 * 1024;
  glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)vboCap_, nullptr, GL_STREAM_DRAW);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (const void*)0);
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (const void*)(2 * sizeof(float)));
  glBindVertexArray(0);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  verts_.reserve(16 * 1024);
  return true;
}

void Ui::shutdown() {
  if (vbo_) glDeleteBuffers(1, &vbo_);
  if (vao_) glDeleteVertexArrays(1, &vao_);
  // Note: glDeleteProgram is not in the custom loader (gl.h); the program is released
  // with the context.
  vbo_ = vao_ = prog_ = 0;
  vboCap_ = 0;
}

void Ui::begin(int fbw, int fbh, float uiScale) {
  fbw_ = fbw > 0 ? fbw : 1;
  fbh_ = fbh > 0 ? fbh : 1;
  scale_ = uiScale > 0.f ? uiScale : 1.f;
  verts_.clear();
}

void Ui::quad(float x0, float y0, float x1, float y1, float r, float g, float b, float a) {
  const float v[6][2] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y0}, {x1, y1}, {x0, y1}};
  for (int i = 0; i < 6; ++i) {
    verts_.push_back(v[i][0]); verts_.push_back(v[i][1]);
    verts_.push_back(r); verts_.push_back(g); verts_.push_back(b); verts_.push_back(a);
  }
}

void Ui::rect(float x, float y, float w, float h, float r, float g, float b, float a) {
  if (w <= 0 || h <= 0 || a <= 0) return;
  // Snap edges to the pixel grid for crisp borders.
  float x0 = std::floor(x + 0.5f), y0 = std::floor(y + 0.5f);
  float x1 = std::floor(x + w + 0.5f), y1 = std::floor(y + h + 0.5f);
  if (x1 <= x0) x1 = x0 + 1;
  if (y1 <= y0) y1 = y0 + 1;
  quad(x0, y0, x1, y1, r, g, b, a);
}

// Emits (if emit) the quads of one code point at origin (ox, oy) with unit u, and returns
// its advance (pixels) through 'advance'.
void Ui::glyphQuads(float ox, float oy, float u, unsigned cp, float& advance, bool emit,
                    float r, float g, float b, float a) {
  CpMap m = mapCp(cp);
  auto cells = [&](const Cell* c, int n, float bx, float by) {
    if (!emit) return;
    for (int i = 0; i < n; ++i) {
      float x = ox + (bx + c[i].x) * u, y = oy + (by + c[i].y) * u;
      quad(x, y, x + u, y + u, r, g, b, a);
    }
  };
  advance = 0;
  if (m.sp != SP_NONE) {
    switch (m.sp) {
      case SP_LQUOTE: cells(kLQuote, 6, 0, 0); advance = 6 * u; break;
      case SP_RQUOTE: cells(kRQuote, 6, 0, 0); advance = 6 * u; break;
      case SP_DEGREE: cells(kDegree, 8, 0, 0); advance = 4 * u; break;
      case SP_MIDDOT: cells(kMidDot, 1, 1, 0); advance = 3 * u; break;
      default: break;
    }
    return;
  }
  for (int k = 0; k < 3 && m.base[k]; ++k) {
    int c = (unsigned char)m.base[k];
    if (c < 32 || c > 126) c = '?';
    const Glyph& gl = glyphs_[c - 32];
    bool accent = (k == 0 && m.acc != AC_NONE);
    // Narrow glyphs (i) get one unit of padding on each side so the accent fits.
    float pad = (accent && gl.advance < 5) ? u : 0.f;
    advance += pad;
    float gx = ox + advance;
    int minx = 100, maxx = -100, maxy = -100;
    for (int q = 0; q < gl.count; ++q) {
      const GQuad& Q = gq_[gl.first + q];
      // Dotless i under an accent: drop the dot (rows above the x-height).
      if (accent && c == 'i' && Q.y0 < 2) continue;
      if (Q.x0 < minx) minx = Q.x0;
      if (Q.x1 > maxx) maxx = Q.x1;
      if (Q.y1 > maxy) maxy = Q.y1;
      if (emit) quad(gx + Q.x0 * u, oy + Q.y0 * u, gx + Q.x1 * u, oy + Q.y1 * u, r, g, b, a);
    }
    if (accent && emit && minx <= maxx) {
      int L = (int)std::floor((minx + maxx) * 0.5f - 1.f);
      int top = gl.lower ? -1 : -3;
      switch (m.acc) {
        case AC_ACUTE: cells(kAcute, 2, (float)L + advance / u, (float)top); break;
        case AC_GRAVE: cells(kGrave, 2, (float)L + advance / u, (float)top); break;
        case AC_CIRC: cells(kCirc, 3, (float)L + advance / u, (float)top); break;
        case AC_DIAER: cells(kDiaer, 2, (float)L + advance / u, (float)top); break;
        case AC_TILDE: cells(kTilde, 4, (float)L + advance / u, (float)top); break;
        case AC_RING: cells(kRing, 8, (float)L + advance / u, (float)top - (gl.lower ? 0 : 1)); break;
        case AC_CEDIL: cells(kCedil, 3, (float)L + advance / u, (float)(maxy < 7 ? 7 : maxy)); break;
        default: break;
      }
    }
    advance += gl.advance * u + pad;
  }
}

void Ui::textPass(float x, float y, const char* utf8, float u, float r, float g, float b, float a) {
  float ox = std::floor(x + 0.5f), oy = std::floor(y + 0.5f);
  float cx = ox;
  const unsigned char* p = (const unsigned char*)utf8;
  while (*p) {
    unsigned cp = decodeUtf8(p);
    if (cp == '\n') { cx = ox; oy += kLineUnits * u; continue; }
    if (cp == '\r') continue;
    float adv;
    glyphQuads(cx, oy, u, cp, adv, true, r, g, b, a);
    cx += adv;
  }
}

void Ui::text(float x, float y, const char* utf8, float size, float r, float g, float b, float a) {
  if (!utf8 || !*utf8 || a <= 0) return;
  float u = unitFor(size);
  float sh = std::floor(u * 0.5f + 0.5f);
  if (sh < 1) sh = 1;
  textPass(x + sh, y + sh, utf8, u, 0.f, 0.f, 0.f, 0.42f * a);
  textPass(x, y, utf8, u, r, g, b, a);
}

float Ui::textWidth(const char* utf8, float size) {
  if (!utf8) return 0;
  float u = unitFor(size);
  float w = 0, best = 0;
  const unsigned char* p = (const unsigned char*)utf8;
  while (*p) {
    unsigned cp = decodeUtf8(p);
    if (cp == '\n') { if (w > best) best = w; w = 0; continue; }
    if (cp == '\r') continue;
    float adv;
    glyphQuads(0, 0, u, cp, adv, false, 0, 0, 0, 0);
    w += adv;
  }
  if (w > best) best = w;
  // Drop the trailing inter-letter gap (one unit) so centering is exact.
  return best > u ? best - u : best;
}

void Ui::end() {
  if (verts_.empty() || !prog_) { verts_.clear(); return; }
  GLint cullWas = 0;
  glGetIntegerv(GL_CULL_FACE, &cullWas);
  glViewport(0, 0, fbw_, fbh_);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  glDisable(GL_SCISSOR_TEST);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glUseProgram(prog_);
  glUniform2f(locScreen_, (float)fbw_, (float)fbh_);
  glBindVertexArray(vao_);
  glBindBuffer(GL_ARRAY_BUFFER, vbo_);
  size_t bytes = verts_.size() * sizeof(float);
  if (bytes > vboCap_) {
    while (vboCap_ < bytes) vboCap_ *= 2;
  }
  glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)vboCap_, nullptr, GL_STREAM_DRAW);  // orphan
  glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)bytes, verts_.data());
  glDrawArrays(GL_TRIANGLES, 0, (GLsizei)(verts_.size() / 6));
  glBindVertexArray(0);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  glUseProgram(0);
  glDisable(GL_BLEND);
  glEnable(GL_DEPTH_TEST);
  if (cullWas) glEnable(GL_CULL_FACE);
  verts_.clear();
}

// ---------------------------------------------------------------------------------------
// SettingsMenu
// ---------------------------------------------------------------------------------------
namespace {

enum RowId {
  R_PRESET, R_SHADOWQ, R_SHADOWDIST, R_VIEWDIST, R_HORIZON, R_VEG, R_GRASS, R_MSAA, R_VSYNC,
  R_FOV, R_VOLUME, R_SENS, R_INVERTY, R_FULLSCREEN, R_FPS
};
const int kFirstGroup2 = R_FOV;  // rows from here on are separated by a small gap

const char* const kRowLabels[SettingsMenu::ROW_COUNT] = {
  "Preset", "Shadows", "Shadow distance", "View distance", "Horizon", "Vegetation density",
  "Grass distance", "Anti-aliasing", "Vertical sync", "Field of view", "Volume",
  "Mouse sensitivity", "Invert vertical axis", "Fullscreen", "Show FPS",
};

bool isToggleRow(int r) { return r == R_VSYNC || r == R_INVERTY || r == R_FULLSCREEN || r == R_FPS; }
bool isEnumRow(int r) { return r == R_PRESET || r == R_SHADOWQ || r == R_MSAA; }

int msaaIndex(int m) { return m <= 0 ? 0 : m <= 2 ? 1 : m <= 4 ? 2 : 3; }
const int kMsaaVals[4] = {0, 2, 4, 8};

// Numeric row stepping: returns the new value (clamped, snapped to the step grid).
float stepNum(float v, float lo, float hi, float step, int dir) {
  float n = std::floor(v / step + 0.5f) * step;  // snap first so odd values realign
  if ((dir > 0 && n <= v + 1e-4f) || (dir < 0 && n >= v - 1e-4f)) n += dir * step;
  return n < lo ? lo : (n > hi ? hi : n);
}

float sensStep(float v, int dir) {
  // Fine steps below 1, coarser above.
  if (v < 1.f - 1e-4f || (v <= 1.f + 1e-4f && dir < 0)) return 0.05f;
  if (v < 2.f - 1e-4f || (v <= 2.f + 1e-4f && dir < 0)) return 0.1f;
  return 0.25f;
}

void valueText(const Settings& s, int row, char* out, size_t n) {
  static const char* const shadowNames[5] = {"Off", "Low", "Medium", "High", "Ultra"};
  switch (row) {
    case R_PRESET: std::snprintf(out, n, "%s", presetName(s.preset)); break;
    case R_SHADOWQ: std::snprintf(out, n, "%s", shadowNames[s.shadowQuality < 0 ? 0 : s.shadowQuality > 4 ? 4 : s.shadowQuality]); break;
    case R_SHADOWDIST: std::snprintf(out, n, "%d m", (int)std::lround(s.shadowDistance)); break;
    case R_VIEWDIST: std::snprintf(out, n, "%d m", (int)std::lround(s.viewDistance)); break;
    case R_HORIZON:
      if (s.horizonDistance < 1.f) std::snprintf(out, n, "Off");
      else std::snprintf(out, n, "%.1f km", (double)s.horizonDistance / 1000.0);
      break;
    case R_VEG: std::snprintf(out, n, "%d %%", (int)std::lround(s.vegDensity * 100.f)); break;
    case R_GRASS:
      if (s.grassDistance < 0.5f) std::snprintf(out, n, "Off");
      else std::snprintf(out, n, "%d m", (int)std::lround(s.grassDistance));
      break;
    case R_MSAA:
      if (s.msaa <= 0) std::snprintf(out, n, "Off");
      else std::snprintf(out, n, "MSAA %dx", kMsaaVals[msaaIndex(s.msaa)]);
      break;
    case R_VSYNC: std::snprintf(out, n, "%s", s.vsync ? "On" : "Off"); break;
    case R_FOV: std::snprintf(out, n, "%d°", (int)std::lround(s.fov)); break;
    case R_VOLUME: std::snprintf(out, n, "%d %%", (int)std::lround(s.volume * 100.f)); break;
    case R_SENS: {
      std::snprintf(out, n, "%.2f", (double)s.mouseSens);
      break;
    }
    case R_INVERTY: std::snprintf(out, n, "%s", s.invertY ? "On" : "Off"); break;
    case R_FULLSCREEN: std::snprintf(out, n, "%s", s.fullscreen ? "On" : "Off"); break;
    case R_FPS: std::snprintf(out, n, "%s", s.showFps ? "On" : "Off"); break;
    default: out[0] = 0; break;
  }
}

// Palette (display-space colors).
struct Col { float r, g, b, a; };
const Col kBackdrop = {0.02f, 0.03f, 0.035f, 0.46f};
const Col kPanel = {0.07f, 0.08f, 0.085f, 0.88f};
const Col kBorder = {1.f, 1.f, 1.f, 0.07f};
const Col kTitle = {0.95f, 0.84f, 0.62f, 1.f};
const Col kAmber = {0.91f, 0.71f, 0.40f, 1.f};
const Col kLabel = {0.79f, 0.80f, 0.76f, 1.f};
const Col kValue = {0.96f, 0.94f, 0.89f, 1.f};
const Col kDim = {0.50f, 0.51f, 0.48f, 1.f};
const Col kGreenOn = {0.62f, 0.80f, 0.58f, 1.f};
const Col kFooter = {0.82f, 0.82f, 0.78f, 0.78f};

}  // namespace

float SettingsMenu::Layout::rowY(int i) const {
  return rowsY + i * rowH + (i >= kFirstGroup2 ? 14.f * s : 0.f);
}

SettingsMenu::Layout SettingsMenu::layout(int fbw, int fbh) {
  Layout L;
  if (fbw < 1) fbw = 1;
  if (fbh < 1) fbh = 1;
  float s = std::fmin(fbh / 900.f, fbw / 1000.f);
  if (s < 0.55f) s = 0.55f;
  L.s = s;
  L.textSize = 26.f * s;
  L.titleSize = 44.f * s;
  float u = Ui::unitFor(L.textSize);
  L.rowH = std::floor(std::fmax(36.f * s, 11.f * u) + 0.5f);
  L.arrowW = std::floor(std::fmax(34.f * s, 12.f * u) + 0.5f);
  L.valW = std::floor(std::fmax(270.f * s, 80.f * u + 2.f * L.arrowW) + 0.5f);
  float margin = std::floor(36.f * s + 0.5f);
  // Label column needs ~150 units for the longest label.
  L.pw = std::floor(std::fmax(720.f * s, 150.f * u + 24.f * s + L.valW + 2.f * margin) + 0.5f);
  if (L.pw > fbw - 16.f) L.pw = (float)fbw - 16.f;
  L.btnH = std::floor(std::fmax(44.f * s, 13.f * u) + 0.5f);
  L.btnW = std::floor(std::fmax(220.f * s, 80.f * u) + 0.5f);
  L.btnGap = std::floor(20.f * s + 0.5f);
  float titleH = std::floor(92.f * s + 0.5f);
  float rowsH = ROW_COUNT * L.rowH + 14.f * s;
  L.ph = titleH + rowsH + std::floor(24.f * s) + L.btnH + std::floor(30.f * s);
  L.px = std::floor((fbw - L.pw) * 0.5f);
  L.py = std::floor((fbh - L.ph) * 0.5f - 12.f * s);
  if (L.py < 4.f) L.py = 4.f;
  L.rowsY = L.py + titleH;
  L.valX = L.px + L.pw - margin - L.valW;
  L.btnY = std::floor(L.rowsY + rowsH + 24.f * s);
  return L;
}

int SettingsMenu::hitTest(const Layout& L, double mx, double my) const {
  if (mx < L.px || mx >= L.px + L.pw) return -1;
  for (int i = 0; i < ROW_COUNT; ++i) {
    float y = L.rowY(i);
    if (my >= y && my < y + L.rowH) return i;
  }
  float bx = L.px + (L.pw - 2.f * L.btnW - L.btnGap) * 0.5f;
  if (my >= L.btnY && my < L.btnY + L.btnH) {
    if (mx >= bx && mx < bx + L.btnW) return ITEM_RESUME;
    if (mx >= bx + L.btnW + L.btnGap && mx < bx + 2.f * L.btnW + L.btnGap) return ITEM_QUIT;
  }
  return -1;
}

void SettingsMenu::open() {
  open_ = true;
  sel_ = ITEM_RESUME;
  hover_ = -1;
  wheelAcc_ = 0;
  lastMx_ = lastMy_ = -1e9;
}

bool SettingsMenu::canStep(const Settings& s, int row, int dir) const {
  switch (row) {
    case R_PRESET: return dir < 0 ? s.preset > 0 : s.preset < PRESET_ULTRA;
    case R_SHADOWQ: return dir < 0 ? s.shadowQuality > 0 : s.shadowQuality < 4;
    case R_SHADOWDIST: return dir < 0 ? s.shadowDistance > 40.f + 1e-3f : s.shadowDistance < 400.f - 1e-3f;
    case R_VIEWDIST: return dir < 0 ? s.viewDistance > 300.f + 1e-3f : s.viewDistance < 2000.f - 1e-3f;
    case R_HORIZON: return dir < 0 ? s.horizonDistance > 1e-3f : s.horizonDistance < 10000.f - 1e-3f;
    case R_VEG: return dir < 0 ? s.vegDensity > 0.3f + 1e-4f : s.vegDensity < 1.f - 1e-4f;
    case R_GRASS: return dir < 0 ? s.grassDistance > 1e-3f : s.grassDistance < 100.f - 1e-3f;
    case R_MSAA: return dir < 0 ? s.msaa > 0 : s.msaa < 8;
    case R_FOV: return dir < 0 ? s.fov > 60.f + 1e-3f : s.fov < 110.f - 1e-3f;
    case R_VOLUME: return dir < 0 ? s.volume > 1e-4f : s.volume < 1.f - 1e-4f;
    case R_SENS: return dir < 0 ? s.mouseSens > 0.25f + 1e-4f : s.mouseSens < 3.f - 1e-4f;
    default: return true;  // toggles
  }
}

// Changes one row by dir (+1/-1). 'wrap' makes enums cycle (used by Enter / label clicks).
unsigned SettingsMenu::stepRow(Settings& s, int row, int dir, bool wrap) {
  if (dir == 0) return 0;
  Settings before = s;
  unsigned bits = 0;
  switch (row) {
    case R_PRESET: {
      int p = s.preset;
      if (wrap) p = (p >= PRESET_ULTRA) ? 0 : p + 1;
      else if (p == PRESET_CUSTOM) p = dir < 0 ? PRESET_ULTRA : PRESET_CUSTOM;
      else p += dir;
      if (p < 0 || p > PRESET_CUSTOM || p == PRESET_CUSTOM) return 0;
      applyPreset(s, p);
      if (s.shadowQuality != before.shadowQuality || s.shadowDistance != before.shadowDistance) bits |= CH_SHADOWS;
      if (s.viewDistance != before.viewDistance || s.horizonDistance != before.horizonDistance) bits |= CH_VIEW;
      if (s.vegDensity != before.vegDensity) bits |= CH_VEG;
      if (s.grassDistance != before.grassDistance) bits |= CH_GRASS;
      if (s.msaa != before.msaa) bits |= CH_MSAA;
      if (s.preset != before.preset) bits |= CH_MISC;
      return bits;
    }
    case R_SHADOWQ: {
      int q = s.shadowQuality + dir;
      if (wrap) q = (s.shadowQuality + 1) % 5;
      s.shadowQuality = q < 0 ? 0 : q > 4 ? 4 : q;
      bits = CH_SHADOWS;
      break;
    }
    case R_SHADOWDIST: s.shadowDistance = stepNum(s.shadowDistance, 40.f, 400.f, 10.f, dir); bits = CH_SHADOWS; break;
    case R_VIEWDIST: s.viewDistance = stepNum(s.viewDistance, 300.f, 2000.f, 50.f, dir); bits = CH_VIEW; break;
    case R_HORIZON:
      if (s.horizonDistance < 1.f) s.horizonDistance = dir > 0 ? 2000.f : 0.f;
      else s.horizonDistance = (dir < 0 && s.horizonDistance <= 2000.f) ? 0.f : stepNum(s.horizonDistance, 2000.f, 10000.f, 1000.f, dir);
      bits = CH_VIEW;
      break;
    case R_VEG: s.vegDensity = stepNum(s.vegDensity, 0.3f, 1.f, 0.05f, dir); bits = CH_VEG; break;
    case R_GRASS: s.grassDistance = stepNum(s.grassDistance, 0.f, 100.f, 5.f, dir); bits = CH_GRASS; break;
    case R_MSAA: {
      int i = msaaIndex(s.msaa) + dir;
      if (wrap) i = (msaaIndex(s.msaa) + 1) % 4;
      s.msaa = kMsaaVals[i < 0 ? 0 : i > 3 ? 3 : i];
      bits = CH_MSAA;
      break;
    }
    case R_VSYNC: s.vsync = !s.vsync; return CH_VSYNC;
    case R_FOV: s.fov = stepNum(s.fov, 60.f, 110.f, 5.f, dir); return s.fov != before.fov ? CH_FOV : 0;
    case R_VOLUME: s.volume = stepNum(s.volume, 0.f, 1.f, 0.05f, dir); return s.volume != before.volume ? CH_VOLUME : 0;
    case R_SENS: s.mouseSens = stepNum(s.mouseSens, 0.25f, 3.f, sensStep(s.mouseSens, dir), dir);
      return s.mouseSens != before.mouseSens ? CH_SENS : 0;
    case R_INVERTY: s.invertY = !s.invertY; return CH_SENS;
    case R_FULLSCREEN: s.fullscreen = !s.fullscreen; return CH_FULLSCREEN;
    case R_FPS: s.showFps = !s.showFps; return CH_MISC;
    default: return 0;
  }
  // Preset-controlled value changed: the preset becomes "Custom" unless the values
  // happen to match a named preset exactly.
  bool same = s.shadowQuality == before.shadowQuality && s.shadowDistance == before.shadowDistance &&
              s.viewDistance == before.viewDistance && s.vegDensity == before.vegDensity &&
              s.grassDistance == before.grassDistance && s.msaa == before.msaa && s.horizonDistance == before.horizonDistance;
  if (same) return 0;
  s.preset = matchPreset(s);
  if (s.preset != before.preset) bits |= CH_MISC;
  return bits;
}

MenuAction SettingsMenu::update(const UiInput& in, Settings& s, unsigned& changed) {
  if (!open_) return MA_NONE;
  if (in.back) { close(); return MA_RESUME; }
  Layout L = layout(in.fbw, in.fbh);
  hover_ = hitTest(L, in.mx, in.my);
  bool moved = std::fabs(in.mx - lastMx_) > 0.5 || std::fabs(in.my - lastMy_) > 0.5;
  lastMx_ = in.mx;
  lastMy_ = in.my;
  if (moved && hover_ >= 0) sel_ = hover_;

  // Keyboard.
  if (in.up) sel_ = (sel_ + ITEM_COUNT - 1) % ITEM_COUNT;
  if (in.down) sel_ = (sel_ + 1) % ITEM_COUNT;
  if (sel_ < ROW_COUNT) {
    if (in.left && canStep(s, sel_, -1)) changed |= stepRow(s, sel_, -1, false);
    if (in.right && canStep(s, sel_, +1)) changed |= stepRow(s, sel_, +1, false);
    if (in.enter && (isToggleRow(sel_) || isEnumRow(sel_))) changed |= stepRow(s, sel_, +1, true);
  } else {
    if (in.left || in.right) sel_ = sel_ == ITEM_RESUME ? ITEM_QUIT : ITEM_RESUME;
    if (in.enter) {
      if (sel_ == ITEM_QUIT) return MA_QUIT;
      close();
      return MA_RESUME;
    }
  }

  // Mouse wheel over a row (accumulated for smooth touchpads).
  if (hover_ >= 0 && hover_ < ROW_COUNT) {
    wheelAcc_ += in.wheel;
    while (wheelAcc_ >= 1.f) { wheelAcc_ -= 1.f; if (canStep(s, hover_, +1)) changed |= stepRow(s, hover_, +1, false); }
    while (wheelAcc_ <= -1.f) { wheelAcc_ += 1.f; if (canStep(s, hover_, -1)) changed |= stepRow(s, hover_, -1, false); }
  } else {
    wheelAcc_ = 0;
  }

  // Mouse click.
  if (in.clicked && hover_ >= 0) {
    sel_ = hover_;
    if (hover_ == ITEM_QUIT) return MA_QUIT;
    if (hover_ == ITEM_RESUME) { close(); return MA_RESUME; }
    int row = hover_;
    if (in.mx >= L.valX - L.arrowW * 0.5f) {
      int dir = in.mx < L.valX + L.valW * 0.5f ? -1 : +1;
      if (isToggleRow(row)) changed |= stepRow(s, row, +1, true);
      else if (canStep(s, row, dir)) changed |= stepRow(s, row, dir, false);
    } else if (isToggleRow(row) || isEnumRow(row)) {
      changed |= stepRow(s, row, +1, true);  // click on the label: cycle
    }
  }
  return MA_NONE;
}

void SettingsMenu::draw(Ui& ui, const Settings& s, int fbw, int fbh, const char* footer) {
  if (!open_) return;
  Layout L = layout(fbw, fbh);
  float u = Ui::unitFor(L.textSize);
  float capH = 7.f * u;
  float line = std::fmax(1.f, std::floor(L.s + 0.5f));

  // Backdrop + panel.
  ui.rect(0, 0, (float)fbw, (float)fbh, kBackdrop.r, kBackdrop.g, kBackdrop.b, kBackdrop.a);
  ui.rect(L.px, L.py, L.pw, L.ph, kPanel.r, kPanel.g, kPanel.b, kPanel.a);
  ui.rect(L.px, L.py, L.pw, line, kBorder.r, kBorder.g, kBorder.b, kBorder.a);
  ui.rect(L.px, L.py + L.ph - line, L.pw, line, kBorder.r, kBorder.g, kBorder.b, kBorder.a);
  ui.rect(L.px, L.py + line, line, L.ph - 2 * line, kBorder.r, kBorder.g, kBorder.b, kBorder.a);
  ui.rect(L.px + L.pw - line, L.py + line, line, L.ph - 2 * line, kBorder.r, kBorder.g, kBorder.b, kBorder.a);

  // Title with a short amber underline.
  const char* title = "Paused";
  float tu = Ui::unitFor(L.titleSize);
  float tw = ui.textWidth(title, L.titleSize);
  float ty = L.py + std::floor(26.f * L.s);
  ui.text(L.px + (L.pw - tw) * 0.5f, ty, title, L.titleSize, kTitle.r, kTitle.g, kTitle.b, kTitle.a);
  float ulW = std::floor(56.f * L.s);
  ui.rect(L.px + (L.pw - ulW) * 0.5f, ty + 7.f * tu + std::floor(12.f * L.s), ulW, std::fmax(2.f, line * 2.f),
          kAmber.r, kAmber.g, kAmber.b, 0.85f);

  float labelX = L.px + std::floor(36.f * L.s);
  float rowPad = std::floor(14.f * L.s);
  // Group separator.
  {
    float y = L.rowY(kFirstGroup2) - 7.f * L.s - line * 0.5f;
    ui.rect(labelX, y, L.pw - 2.f * (labelX - L.px), line, 1.f, 1.f, 1.f, 0.07f);
  }

  char buf[64];
  for (int i = 0; i < ROW_COUNT; ++i) {
    float y = L.rowY(i);
    bool hov = hover_ == i, sel = sel_ == i;
    if (sel || hov) {
      ui.rect(L.px + rowPad, y + 1, L.pw - 2.f * rowPad, L.rowH - 2, 1.f, 1.f, 1.f, sel ? 0.065f : 0.04f);
      if (sel) ui.rect(L.px + rowPad, y + 1, std::fmax(2.f, 3.f * L.s), L.rowH - 2, kAmber.r, kAmber.g, kAmber.b, 0.9f);
    }
    float ty2 = std::floor(y + (L.rowH - capH) * 0.5f);
    const Col& lc = (sel || hov) ? kValue : kLabel;
    ui.text(labelX, ty2, kRowLabels[i], L.textSize, lc.r, lc.g, lc.b, lc.a);

    // Value with arrows.
    valueText(s, i, buf, sizeof(buf));
    bool inactive = (i == R_SHADOWDIST && s.shadowQuality == 0);
    Col vc = inactive ? kDim : kValue;
    if (isToggleRow(i)) vc = (buf[0] == 'O') ? kGreenOn : kDim;
    if (i == R_PRESET && s.preset == PRESET_CUSTOM) vc = kAmber;
    float vw = ui.textWidth(buf, L.textSize);
    ui.text(std::floor(L.valX + (L.valW - vw) * 0.5f), ty2, buf, L.textSize, vc.r, vc.g, vc.b, vc.a);
    bool canL = canStep(s, i, -1), canR = canStep(s, i, +1);
    float aw = ui.textWidth("<", L.textSize);
    float arrowA = (sel || hov) ? 1.f : 0.75f;
    Col al = canL ? kAmber : kDim, ar = canR ? kAmber : kDim;
    if (isToggleRow(i)) { al = ar = kAmber; }
    ui.text(std::floor(L.valX + (L.arrowW - aw) * 0.5f), ty2, "<", L.textSize, al.r, al.g, al.b,
            (canL || isToggleRow(i)) ? arrowA : 0.35f);
    ui.text(std::floor(L.valX + L.valW - L.arrowW + (L.arrowW - aw) * 0.5f), ty2, ">", L.textSize, ar.r, ar.g, ar.b,
            (canR || isToggleRow(i)) ? arrowA : 0.35f);
  }

  // Buttons.
  float bx = L.px + std::floor((L.pw - 2.f * L.btnW - L.btnGap) * 0.5f);
  for (int b = 0; b < 2; ++b) {
    int item = b == 0 ? ITEM_RESUME : ITEM_QUIT;
    float x = bx + b * (L.btnW + L.btnGap);
    bool hov = hover_ == item, sel = sel_ == item;
    if (b == 0) {
      float k = hov ? 1.18f : 1.f;
      ui.rect(x, L.btnY, L.btnW, L.btnH, 0.29f * k, 0.41f * k, 0.30f * k, 0.95f);
    } else {
      ui.rect(x, L.btnY, L.btnW, L.btnH, 1.f, 1.f, 1.f, hov ? 0.13f : 0.07f);
    }
    if (sel) {
      float t = std::fmax(1.f, line * 2.f);
      ui.rect(x, L.btnY, L.btnW, t, kAmber.r, kAmber.g, kAmber.b, 0.9f);
      ui.rect(x, L.btnY + L.btnH - t, L.btnW, t, kAmber.r, kAmber.g, kAmber.b, 0.9f);
      ui.rect(x, L.btnY + t, t, L.btnH - 2 * t, kAmber.r, kAmber.g, kAmber.b, 0.9f);
      ui.rect(x + L.btnW - t, L.btnY + t, t, L.btnH - 2 * t, kAmber.r, kAmber.g, kAmber.b, 0.9f);
    }
    const char* label = b == 0 ? "Resume" : "Quit game";
    float w = ui.textWidth(label, L.textSize);
    ui.text(std::floor(x + (L.btnW - w) * 0.5f), std::floor(L.btnY + (L.btnH - capH) * 0.5f), label, L.textSize,
            kValue.r, kValue.g, kValue.b, 1.f);
  }

  // Footer line at the bottom of the screen.
  if (footer && *footer) {
    float fs = 24.f * L.s;
    float fw = ui.textWidth(footer, fs);
    float fy = std::fmin((float)fbh - std::floor(30.f * L.s) - 7.f * Ui::unitFor(fs), L.py + L.ph + std::floor(18.f * L.s));
    if (fy < L.py + L.ph + 4.f) fy = L.py + L.ph + 4.f;
    ui.text(std::floor(((float)fbw - fw) * 0.5f), fy, footer, fs, kFooter.r, kFooter.g, kFooter.b, kFooter.a);
  }
}
