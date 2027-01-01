#include "creator/ui.h"
#include <algorithm>
#include <cmath>
#include <sstream>
#include <utility>
#include "core/random.h"

namespace neo {

static char charFor(const InputEvent& e) {
  const int k = int(e.key);
  if (e.ctrl || e.alt) return 0;
  if (k >= int(Key::A) && k <= int(Key::Z)) return char((e.shift ? 'A' : 'a') + k - int(Key::A));
  if (k >= int(Key::Num0) && k <= int(Key::Num9)) return e.shift ? (k == int(Key::Num1) ? '!' : 0) : char('0' + k - int(Key::Num0));
  switch (e.key) {
    case Key::Space: return ' '; case Key::Minus: return '-'; case Key::Comma: return ','; case Key::Period: return '.'; case Key::Quote: return e.shift ? '"' : '\'';
    default: return 0;
  }
}

void Ui::input(const InputState& in) {
  for (auto& e : in.events) switch (e.type) {
    case InputEvent::MouseDown: if (e.button == MouseButton::Left) { press_ = down_ = true; } else if (e.button == MouseButton::Right) rightPress_ = true; break;
    case InputEvent::MouseUp: if (e.button == MouseButton::Left) { release_ = true; down_ = false; } break;
    case InputEvent::Wheel: wheel_ += e.y; break;
    case InputEvent::KeyDown: typed_.push_back(e); break;
    default: break;
  }
  mx_ = in.mouseX; my_ = in.mouseY;
  erasing_ = in.down[int(Key::Backspace)];
}

void Ui::begin(int fbW, int fbH, float dt) {
  s_ = std::max(1.f, std::floor(std::min(float(fbW) / 620, float(fbH) / 340)));
  w_ = float(fbW) / s_; h_ = float(fbH) / s_;
  mx_ /= s_; my_ /= s_;
  dt_ = dt; time_ += dt;
  tip_.clear();
  escape_ = false;
  if (press_) held_ = 0;
  // With a text field open, every key belongs to it; the field itself reads them from typed_.
  if (focus_.empty()) { keys = std::move(typed_); typed_.clear(); for (auto& e : keys) escape_ |= e.key == Key::Escape; } else keys.clear();
}

void Ui::end() {
  if (!tip_.empty()) {
    const auto lines = wrap(tip_, 34);
    size_t most = 0;
    for (auto& l : lines) most = std::max(most, l.size());
    Rect r{mx_ + 10, my_ + 8, float(most) * 6 + 8, float(lines.size()) * 9 + 6};
    r.x = std::min(r.x, w_ - r.w - 2); if (r.y + r.h > h_ - 2) r.y = my_ - r.h - 4;
    rect(r, rgb(0x080c0f, 245)); frame(r, ink::Edge);
    for (size_t i = 0; i < lines.size(); i++) text(r.x + 4, r.y + 4 + float(i) * 9, lines[i]);
  }
  if (press_ && !focus_.empty() && !held_) focus_.clear();
  if (release_ || !down_) held_ = 0;
  press_ = release_ = rightPress_ = false;
  wheel_ = 0;
  typed_.clear();
  lastX_ = mx_; lastY_ = my_;
  mx_ *= s_; my_ *= s_;
}

uint32_t Ui::idOf(Rect r) const { return hash2(int(r.x * 4) + int(r.w * 4) * 7919, int(r.y * 4) + int(r.h * 4) * 104729, 77) | 1; }

void Ui::frame(Rect r, Color c) {
  const float p = 1 / s_ * std::max(1.f, std::floor(s_ / 2));
  rect({r.x, r.y, r.w, p}, c); rect({r.x, r.y + r.h - p, r.w, p}, c); rect({r.x, r.y, p, r.h}, c); rect({r.x + r.w - p, r.y, p, r.h}, c);
}
void Ui::panel(Rect r) {
  rect(r, ink::Back); frame(r, ink::Edge);
  for (float sx : {0.f, 1.f}) for (float sy : {0.f, 1.f}) { rect({r.x + sx * (r.w - 5), r.y + sy * (r.h - 1), 5, 1}, ink::Gold); rect({r.x + sx * (r.w - 1), r.y + sy * (r.h - 5), 1, 5}, ink::Gold); }
}
void Ui::text(float x, float y, const std::string& s, Color c, float size) { const float k = s_ * size; x = std::round(x * s_); y = std::round(y * s_); r_.text(x + std::ceil(k * .5f), y + std::ceil(k * .5f), k, s, rgb(0, 150)); r_.text(x, y, k, s, c); }
void Ui::textIn(Rect r, const std::string& s, Color c, int align) {
  std::string t = s;
  const size_t fit = size_t(std::max(0.f, r.w / 6));
  if (t.size() > fit) t = t.substr(0, fit > 2 ? fit - 2 : fit) + (fit > 2 ? ".." : "");
  const float w = float(t.size()) * 6;
  text(align < 0 ? r.x : align > 0 ? r.x + r.w - w : r.x + (r.w - w) / 2, r.y + (r.h - 7) / 2, t, c);
}
std::vector<std::string> Ui::wrap(const std::string& s, int columns) {
  std::vector<std::string> out;
  std::istringstream lines(s);
  std::string line, word;
  while (std::getline(lines, line)) {
    std::istringstream in(line);
    std::string cur;
    while (in >> word) {
      if (!cur.empty() && int(cur.size() + 1 + word.size()) > columns) { out.push_back(cur); cur.clear(); }
      cur += (cur.empty() ? "" : " ") + word;
    }
    out.push_back(cur);
  }
  return out;
}
float Ui::paragraph(Rect r, const std::string& s, Color c) {
  float y = r.y;
  for (auto& l : wrap(s, int(r.w / 6))) { if (r.h > 0 && y + 8 > r.y + r.h) break; text(r.x, y, l, c); y += 9; }
  return y - r.y;
}

bool Ui::clicked(Rect r) {
  const uint32_t id = idOf(r);
  if (press_ && r.has(mx_, my_)) held_ = id;
  return release_ && held_ == id && r.has(mx_, my_);
}
bool Ui::button(Rect r, const std::string& label, bool on, bool enabled) {
  const bool over = r.has(mx_, my_) && (!held_ || held_ == idOf(r));
  rect(r, on ? rgb(0x6a5420) : enabled && over ? ink::Hot : ink::Field);
  frame(r, on ? ink::Gold : ink::Edge);
  textIn(r.w < 20 ? r : Rect{r.x + 3, r.y, r.w - 6, r.h}, label, !enabled ? mix(ink::Dim, rgb(0), .4f) : on ? rgb(0xffe8a8) : ink::Text, 0);
  return enabled && clicked(r);
}
bool Ui::slider(Rect r, const std::string& label, float& v, float lo, float hi, float rest) {
  const Rect bar{r.x + r.w * .5f, r.y + 2, r.w * .5f - 2, r.h - 4};
  const uint32_t id = idOf(bar);
  const float was = v;
  if (press_ && bar.has(mx_, my_)) held_ = id;
  if (held_ == id && (down_ || press_)) { v = lo + (hi - lo) * clamp01((mx_ - bar.x) / bar.w); if (std::fabs(v - rest) < (hi - lo) * .025f) v = rest; }
  if (rightPress_ && r.has(mx_, my_)) v = rest;
  auto at = [&](float q) { return bar.x + bar.w * clamp01((q - lo) / (hi - lo)); };
  textIn({r.x, r.y, r.w * .5f - 3, r.h}, label, std::fabs(v - rest) > .004f ? ink::Text : ink::Dim);
  rect(bar, ink::Field);
  const float a = std::min(at(v), at(rest)), b = std::max(at(v), at(rest));
  rect({a, bar.y + 1, b - a, bar.h - 2}, rgb(0x8a6c28));
  rect({at(rest), bar.y, .5f, bar.h}, ink::Edge);
  rect({std::clamp(at(v) - 1.5f, bar.x, bar.x + bar.w - 3), bar.y - 1, 3, bar.h + 2}, held_ == id ? rgb(0xffe8a8) : ink::Gold);
  return v != was;
}
int Ui::chooser(Rect r, const std::string& label, const std::string& value, bool open) {
  const float from = label.empty() ? 0 : r.w * .4f;
  if (!label.empty()) textIn({r.x, r.y, from - 3, r.h}, label, ink::Dim);
  const Rect box{r.x + from, r.y + 1, r.w - from, r.h - 2};
  int out = 0;
  if (button(box.left(11), "<")) out = -1;
  if (button(box.right(11), ">")) out = 1;
  if (button({box.x + 11, box.y, box.w - 22, box.h}, value, open)) out = 2;
  return out;
}
int Ui::stepper(Rect r, const std::string& label, const std::string& value, bool less, bool more) {
  textIn({r.x, r.y, r.w - 54, r.h}, label, ink::Text);
  int out = 0;
  if (button({r.x + r.w - 52, r.y + 1, 12, r.h - 2}, "-", false, less)) out = -1;
  textIn({r.x + r.w - 40, r.y, 28, r.h}, value, ink::Gold, 0);
  if (button({r.x + r.w - 12, r.y + 1, 12, r.h - 2}, "+", false, more)) out = 1;
  return out;
}
bool Ui::swatch(Rect r, Color c, bool on) {
  rect(r, c);
  frame(r, hover(r) ? rgb(0xffffff) : ink::Edge);
  if (on) { frame({r.x - 1, r.y - 1, r.w + 2, r.h + 2}, rgb(0xffffff)); frame(r, rgb(0)); }
  return clicked(r);
}
bool Ui::field(Rect r, const std::string& name, std::string& value, size_t longest, const std::string& hint) {
  const bool was = focus_ == name;
  bool changed = false;
  if (clicked(r)) focus_ = name; else if (press_ && was && !r.has(mx_, my_)) focus_.clear();
  if (was) {
    for (auto& e : typed_) {
      if (e.key == Key::Enter || e.key == Key::Escape || e.key == Key::Tab) focus_.clear();
      else if (e.key == Key::Backspace) { if (!value.empty()) { value.pop_back(); changed = true; } eraseWait_ = .4f; }
      else if (const char c = charFor(e); c && value.size() < longest) { value += c; changed = true; }
    }
    typed_.clear();
    if (erasing_ && (eraseWait_ -= dt_) <= 0 && !value.empty()) { value.pop_back(); changed = true; eraseWait_ = .04f; }
  }
  rect(r, ink::Field); frame(r, focus_ == name ? ink::Gold : ink::Edge);
  const size_t fit = size_t((r.w - 12) / 6);
  const std::string shown = value.size() > fit && focus_ == name ? value.substr(value.size() - fit) : value;
  textIn({r.x + 4, r.y, r.w - 6, r.h}, value.empty() && focus_ != name ? hint : shown, value.empty() && focus_ != name ? ink::Dim : ink::Text);
  if (focus_ == name && std::fmod(time_, 1.f) < .6f) rect({r.x + 4 + float(shown.size()) * 6, r.y + 2, 1, r.h - 4}, ink::Gold);
  return changed;
}
void Ui::column(Rect r, float& scroll, const Rows& rows) {
  float all = 0;
  for (auto& k : rows) all += k.h;
  const float most = std::max(0.f, all - r.h);
  if (most > 0) {
    if (r.has(mx_, my_) && wheel_ != 0) { scroll -= wheel_ * 26; wheel_ = 0; }
    const Rect bar{r.x + r.w - 5, r.y, 5, r.h};
    const uint32_t id = idOf(bar);
    if (press_ && bar.has(mx_, my_)) held_ = id;
    const float size = std::max(r.h * r.h / all, 12.f);
    if (held_ == id) scroll = (my_ - r.y - size / 2) / (r.h - size) * most;
    scroll = std::clamp(scroll, 0.f, most);
    rect(bar, ink::Field);
    rect({bar.x + 1, r.y + (r.h - size) * scroll / most, 3, size}, held_ == id ? ink::Gold : ink::Edge);
    r.w -= 8;
  } else scroll = 0;
  // Whole rows only, so nothing has to be cut off: skip rows until the scroll is used up.
  float skipped = 0, y = 0;
  const bool last = scroll >= most - .5f && most > 0;
  size_t i = 0;
  while (i < rows.size() && (last ? all - skipped > r.h : skipped + rows[i].h * .5f < scroll)) skipped += rows[i++].h;
  for (; i < rows.size() && y + rows[i].h <= r.h + .5f; y += rows[i++].h) if (rows[i].draw) rows[i].draw({r.x, r.y + y, r.w, rows[i].h});
}
bool Ui::dragArea(Rect r, Vec2& moved, float& wheel, bool& pressed) {
  const uint32_t id = idOf(r);
  pressed = false;
  if (press_ && !held_ && r.has(mx_, my_)) { held_ = id; pressed = true; }
  const bool over = r.has(mx_, my_);
  wheel = over ? std::exchange(wheel_, 0.f) : 0;
  const bool mine = held_ == id;
  moved = mine && !pressed ? Vec2{mx_ - lastX_, my_ - lastY_} : Vec2{};
  return mine;
}

}  // namespace neo
