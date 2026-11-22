// Immediate-mode 2D UI: batched colored rects + pixel font text (stb_easy_font with
// Latin accents), and the in-game settings menu ("Paused").
#pragma once
#include <vector>
#include "gl.h"
#include "settings.h"

class Ui {
public:
  Ui();
  bool init();      // compiles the shader, creates VAO/VBO (needs a current GL 3.3 context)
  void shutdown();
  // Starts a frame. Coordinates are framebuffer pixels, origin top-left, y down.
  // uiScale is stored for callers (see scale()); text size is always in pixels.
  void begin(int fbw, int fbh, float uiScale);
  void rect(float x, float y, float w, float h, float r, float g, float b, float a);
  // (x, y) = top-left of the text line (top of capital letters). size = line height in
  // pixels (glyphs are a 12-unit grid; the unit is snapped to an integer number of pixels).
  // Supports '\n'. Draws a subtle dark drop shadow under the text.
  void text(float x, float y, const char* utf8, float size, float r, float g, float b, float a);
  float textWidth(const char* utf8, float size);  // width of the longest line, in pixels
  void end();       // draws everything batched (see GL state contract in ui.cpp)

  static float unitFor(float size);  // pixel size of one font unit for a given text size
  float scale() const { return scale_; }
  int width() const { return fbw_; }
  int height() const { return fbh_; }

private:
  struct GQuad { signed char x0, y0, x1, y1; };  // in font units
  struct Glyph { unsigned short first, count; unsigned char advance; bool lower; };
  void buildGlyphs();
  void quad(float x0, float y0, float x1, float y1, float r, float g, float b, float a);
  void glyphQuads(float ox, float oy, float u, unsigned cp, float& advance, bool emit,
                  float r, float g, float b, float a);
  void textPass(float x, float y, const char* utf8, float u, float r, float g, float b, float a);

  std::vector<GQuad> gq_;
  Glyph glyphs_[96];
  std::vector<float> verts_;  // x, y, r, g, b, a per vertex
  GLuint prog_ = 0, vao_ = 0, vbo_ = 0;
  GLint locScreen_ = -1;
  size_t vboCap_ = 0;
  int fbw_ = 1, fbh_ = 1;
  float scale_ = 1.f;
};

// Input for one menu frame. mx/my are in FRAMEBUFFER pixels (top-left origin).
// clicked / enter / back / up / down / left / right are edge-triggered (true on the frame
// the button/key was pressed); mouseDown is the held state; wheel = scroll delta (+ = up).
struct UiInput {
  double mx = -1, my = -1;
  bool mouseDown = false, clicked = false;
  float wheel = 0;
  bool up = false, down = false, left = false, right = false, enter = false, back = false;
  int fbw = 1, fbh = 1;
};

enum MenuAction { MA_NONE, MA_RESUME, MA_QUIT };

enum ChangeBits {
  CH_SHADOWS = 1, CH_VIEW = 2, CH_VEG = 4, CH_GRASS = 8, CH_MSAA = 16, CH_VSYNC = 32, CH_FOV = 64,
  CH_VOLUME = 128, CH_SENS = 256, CH_FULLSCREEN = 512, CH_MISC = 1024
};

class SettingsMenu {
public:
  enum { ROW_COUNT = 15, ITEM_RESUME = 15, ITEM_QUIT = 16, ITEM_COUNT = 17 };
  bool isOpen() const { return open_; }
  int selection() const { return sel_; }  // selected item (0..13 rows, 14 Reprendre, 15 Quitter)
  int hovered() const { return hover_; }   // item under the mouse at the last update, or -1
  void open();
  void close() { open_ = false; }
  // Processes input; modifies s and ORs the affected ChangeBits into 'changed'
  // (changed is not cleared). Returns MA_RESUME (menu closed itself) or MA_QUIT.
  MenuAction update(const UiInput& in, Settings& s, unsigned& changed);
  // Draws the dimmed backdrop, the panel and the footer line (may be null). Call between
  // ui.begin() and ui.end().
  void draw(Ui& ui, const Settings& s, int fbw, int fbh, const char* footer);

private:
  struct Layout {
    float s, px, py, pw, ph, rowH, rowsY, valX, valW, arrowW, btnY, btnH, btnW, btnGap, textSize, titleSize;
    float rowY(int i) const;  // top of setting row i
  };
  static Layout layout(int fbw, int fbh);
  int hitTest(const Layout& L, double mx, double my) const;
  unsigned stepRow(Settings& s, int row, int dir, bool wrap);
  bool canStep(const Settings& s, int row, int dir) const;

  bool open_ = false;
  int sel_ = ITEM_RESUME;
  int hover_ = -1;
  float wheelAcc_ = 0;
  double lastMx_ = -1e9, lastMy_ = -1e9;
};
