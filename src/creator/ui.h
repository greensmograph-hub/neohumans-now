// The creator's controls. Immediate mode: call a control each frame, and it draws itself and says
// whether it was used. Measured in interface units, which are whole pixels at every window size.
#pragma once
#include <functional>
#include <string>
#include <vector>
#include "gfx/renderer.h"
#include "platform/platform.h"

namespace neo {

struct Rect {
  float x = 0, y = 0, w = 0, h = 0;
  bool has(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
  Rect left(float n) const { return {x, y, n, h}; }
  Rect right(float n) const { return {x + w - n, y, n, h}; }
  Rect inset(float n) const { return {x + n, y + n, w - 2 * n, h - 2 * n}; }
};

namespace ink { inline const Color Text = rgb(0xe8e6dc), Dim = rgb(0x98a09a), Gold = rgb(0xe8b848), Good = rgb(0x78d878), Bad = rgb(0xe87058), Back = rgb(0x10161a, 224), Edge = rgb(0x4a5456, 200), Field = rgb(0x1e272c), Hot = rgb(0x34424a); }

struct Row { float h; std::function<void(Rect)> draw; };   // one line of a scrolling column
using Rows = std::vector<Row>;

class Ui {
 public:
  explicit Ui(Renderer& r) : r_(r) {}
  // Gathers what happened since the last frame. May be called more than once before begin().
  void input(const InputState& in);
  void begin(int fbW, int fbH, float dt);
  void end();                                  // draws the tip, forgets this frame's clicks

  float width() const { return w_; }
  float height() const { return h_; }
  float scale() const { return s_; }

  void rect(Rect r, Color c) { r_.rect(r.x * s_, r.y * s_, r.w * s_, r.h * s_, c); }
  void frame(Rect r, Color c);
  void panel(Rect r);
  void text(float x, float y, const std::string& s, Color c = ink::Text, float size = 1);
  void textIn(Rect r, const std::string& s, Color c = ink::Text, int align = -1);   // -1 left, 0 middle, 1 right; cut to fit
  float paragraph(Rect r, const std::string& s, Color c = ink::Dim);                 // wraps; returns the height used
  static std::vector<std::string> wrap(const std::string& s, int columns);
  void tip(const std::string& s) { tip_ = s; }

  // icons.cpp. Middles and sizes in interface units. A picture is 9 by 9 of `pixel`; one that is not known is a moon.
  void icon(const std::string& name, float cx, float cy, Color c, float pixel = 1);
  void disc(Vec2 at, float radius, Color c);
  void ring(Vec2 at, float radius, float width, Color c, float part = 1);   // clockwise from the top
  void line(Vec2 a, Vec2 b, float width, Color c);

  bool hover(Rect r) const { return !held_ && r.has(mx_, my_); }
  bool clicked(Rect r);                        // pressed and let go inside
  bool button(Rect r, const std::string& label, bool on = false, bool enabled = true);
  // Dragging sets the value; a right click puts it back to rest.
  bool slider(Rect r, const std::string& label, float& v, float lo, float hi, float rest);
  // "label  < value >". Returns -1 or 1 for the arrows, 2 for a click on the value.
  int chooser(Rect r, const std::string& label, const std::string& value, bool open = false);
  int stepper(Rect r, const std::string& label, const std::string& value, bool canLess, bool canMore);   // -1, 0, 1
  bool swatch(Rect r, Color c, bool on = false);
  bool field(Rect r, const std::string& name, std::string& value, size_t longest, const std::string& hint);
  // Rows from top to bottom with a scroll bar when they do not fit.
  void column(Rect r, float& scroll, const Rows& rows);

  bool held() const { return held_ != 0 || down_; }
  bool typing() const { return !focus_.empty(); }
  bool escape() const { return escape_; }
  // For whatever lies under the panels: drag and wheel that no control has taken.
  bool dragArea(Rect r, Vec2& moved, float& wheel, bool& pressed);
  bool pressedIn(Rect r) const { return press_ && r.has(mx_, my_); }
  bool rightClicked(Rect r) const { return rightPress_ && !held_ && r.has(mx_, my_); }
  bool buttonDown() const { return down_; }
  Vec2 mouse() const { return {mx_, my_}; }
  std::vector<InputEvent> keys;                // key presses no text field took

 private:
  uint32_t idOf(Rect r) const;
  Renderer& r_;
  float s_ = 2, w_ = 640, h_ = 360;
  float mx_ = -1, my_ = -1, lastX_ = 0, lastY_ = 0, wheel_ = 0, time_ = 0, dt_ = 0, eraseWait_ = 0;
  bool down_ = false, press_ = false, release_ = false, rightPress_ = false, escape_ = false, erasing_ = false;
  uint32_t held_ = 0;                          // the control the mouse went down on
  std::string focus_, tip_;
  std::vector<InputEvent> typed_;
};

}  // namespace neo
