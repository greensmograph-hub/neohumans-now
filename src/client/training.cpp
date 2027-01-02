// The tutorial on the screen: the page with the lesson on it, and telling the game about what only the
// screen knows. The lessons are in assets/data/lessons.txt and game/training.cpp plays them.
#include <utility>
#include "client/client.h"

namespace neo {
namespace {
const Color kInk = rgb(0xe8e6dc), kDim = rgb(0x98a09a), kAmber = rgb(0xe8b848), kGood = rgb(0x78d878);

std::vector<std::string> wrapped(const std::string& s, size_t columns) {
  std::vector<std::string> out;
  std::string line;
  for (size_t at = 0, c; at < s.size(); at = c + 1) {
    c = std::min(s.find(' ', at), s.size());
    const std::string word = s.substr(at, c - at);
    if (!line.empty() && line.size() + 1 + word.size() > columns) { out.push_back(line); line.clear(); }
    line += (line.empty() ? "" : " ") + word;
  }
  if (!line.empty()) out.push_back(line);
  return out;
}
}  // namespace

std::string Client::words(std::string s) const {
  const bool swap = controls.swapMouseButtons;
  auto keys = [&](std::initializer_list<Action> list) { std::string out; for (Action a : list) out += (out.empty() ? "" : " ") + keyOf(a); return out; };
  const bool arrows = controls.key[int(Action::CamLeft)] == Key::Left && controls.key[int(Action::CamRight)] == Key::Right && controls.key[int(Action::CamUp)] == Key::Up && controls.key[int(Action::CamDown)] == Key::Down;
  const std::pair<const char*, std::string> list[] = {
      {"{select}", swap ? "Right" : "Left"}, {"{order}", swap ? "Left" : "Right"},
      {"{camera}", (arrows ? "arrow keys" : keys({Action::CamUp, Action::CamLeft, Action::CamDown, Action::CamRight})) + (controls.edgeScroll ? ", or push the edge" : "")},
      {"{powers}", keys({Action::Power1, Action::Power2, Action::Power3, Action::Power4})},
      {"{all}", keyOf(Action::SelectAll)}, {"{next}", keyOf(Action::NextHero)}, {"{pause}", keyOf(Action::Pause)},
      {"{slower}", keyOf(Action::SpeedDown)}, {"{faster}", keyOf(Action::SpeedUp)}, {"{grab}", keyOf(Action::GrabThrow)},
      {"{smash}", keyOf(Action::ForceFire)}, {"{board}", keyOf(Action::Board)}, {"{perk}", keyOf(Action::LevelUp)},
      {"{help}", keyOf(Action::Help)}, {"{options}", keyOf(Action::Options)}};
  for (auto& [from, to] : list) for (size_t at = 0; (at = s.find(from, at)) != std::string::npos; at += to.size()) s.replace(at, std::string(from).size(), to);
  return s;
}

void Client::train(const std::string& part) {
  next_ = part;
  setDemo(false);
  newBattle(7);
  showHelp = false;
  setZoom(10);
  lessonSeen_ = -1; panned_ = 0; lastFocus_ = wantFocus_; lastZoom_ = wantZoom_;
}

void Client::did(const char* what) {
  if (!game_ || !game_->inTraining()) return;
  Command c;
  c.type = Command::Did; c.word = what;
  game_->command(c);
}

void Client::watchLesson() {
  Game& g = *game_;
  if (!g.inTraining()) return;
  panned_ += distXZ(wantFocus_, lastFocus_);
  lastFocus_ = wantFocus_;
  if (panned_ > 12) did("pan");
  if (lastZoom_ > 0 && std::fabs(wantZoom_ / lastZoom_ - 1) > .1f) did("zoom");
  const int now = g.stage * 2 + g.lessonOver();
  if (now == lessonSeen_) return;
  if (g.lessonOver()) audio_.playUi("ui_power");
  else { panned_ = 0; lastZoom_ = wantZoom_; }
  lessonSeen_ = now;
}

// Enter on the last page: on to the next part. Otherwise only leaves.
void Client::finishLesson(bool all) {
  const std::string was = part_;
  if (!all) { wantHeroes = true; return; }
  if (was == "basics") train("powers"); else wantMapLesson = true;
}

void Client::pointAt(const char* what, float x, float y, float w, float h) {
  if (!game_->inTraining() || game_->lessonOver() || game_->outcome != Outcome::Playing || !game_->lesson.lesson || game_->lesson.lesson->point != what) return;
  const float u = ui_, out = (3 + 1.5f * std::sin(time_ * 5)) * u, t = 1.5f * u;
  x -= out; y -= out; w += out * 2; h += out * 2;
  for (auto& e : {Vec4{x, y, w, t}, Vec4{x, y + h - t, w, t}, Vec4{x, y, t, h}, Vec4{x + w - t, y, t, h}}) r_->rect(e.x, e.y, e.z, e.w, kAmber);
}

void Client::drawLesson() {
  const Game& g = *game_;
  const LessonState& s = g.lesson;
  if (!g.inTraining() || !s.lesson) return;
  if (g.outcome != Outcome::Playing) { if (g.outcome == Outcome::Won) learned(part_); return; }
  const float u = ui_, x = 6 * u, y = 6 * u, w = 232 * u, pad = 9 * u;
  constexpr size_t kColumns = 35;
  const auto text = wrapped(words(s.lesson->text), kColumns);
  std::vector<std::vector<std::string>> tasks;
  size_t lines = 0;
  for (size_t i = 0; i < s.got.size(); i++) {
    const auto& t = s.lesson->tasks[i];
    tasks.push_back(wrapped(words(t.label) + (t.need > 1 ? " (" + std::to_string(s.got[i]) + "/" + std::to_string(t.need) + ")" : ""), kColumns - 3));
    lines += tasks.back().size();
  }
  const bool page = s.got.empty(), over = g.lessonOver();
  const float h = pad * 2 + (14 + float(text.size()) * 10 + (page ? 0 : 5) + float(lines) * 10 + float(tasks.size()) * 2 + 21) * u;
  panel(x, y, w, h, true);
  buttons_.push_back({x, y, w, h, nullptr});   // a click on the page is not an order
  float at = y + pad;
  label(x + pad, at, s.lesson->title, kAmber);
  const std::string n = std::to_string(g.stage + 1) + " of " + std::to_string(g.lessons());
  label(x + w - pad - Renderer::textWidth(n, u), at, n, kDim);
  at += 14 * u;
  for (auto& l : text) { label(x + pad, at, l, kInk); at += 10 * u; }
  if (!page) at += 5 * u;
  for (size_t i = 0; i < tasks.size(); i++) {
    const bool done = s.got[i] >= s.lesson->tasks[i].need || over;
    r_->rect(x + pad, at, 7 * u, 7 * u, done ? kGood : rgb(0x4a5456));
    if (!done) r_->rect(x + pad + u, at + u, 5 * u, 5 * u, rgb(0x10161a));
    for (auto& l : tasks[i]) { label(x + pad + 12 * u, at, l, done ? kGood : kAmber); at += 10 * u; }
    at += 2 * u;
  }
  const float bh = 14 * u, by = y + h - bh - 6 * u;
  auto button = [&](float bx, float bw, const std::string& name, Color c, std::function<void(bool)> press) {
    const bool hot = mx_ >= bx && mx_ < bx + bw && my_ >= by && my_ < by + bh;
    panel(bx, by, bw, bh, hot);
    label(bx + (bw - Renderer::textWidth(name, u)) / 2, by + 3.5f * u, name, hot ? rgb(0xffffff) : c);
    buttons_.push_back({bx, by, bw, bh, std::move(press)});
  };
  if (over) label(x + pad, by + 3.5f * u, page ? "" : "Well done!", kGood);
  else button(x + pad, 78 * u, page ? "Next" : "Skip this", page ? kAmber : kDim, [this](bool) { paused = false; did("next"); audio_.playUi("ui_select"); });
  button(x + w - pad - 78 * u, 78 * u, "Leave", kDim, [this](bool) { finishLesson(false); });
}

}  // namespace neo
