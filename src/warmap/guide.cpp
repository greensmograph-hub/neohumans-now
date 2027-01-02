// The campaign part of the tutorial (assets/data/lessons.txt): a page over the map that goes along with
// whatever campaign the player has, and notices what they do. Every page can also just be turned.
#include <cmath>
#include "warmap/warmap.h"

namespace neo {
namespace { constexpr float kPraise = 1.2f; }

const std::vector<Lesson>& WarMap::course() {
  if (course_.empty()) for (auto& l : client_.unitDefs().lessons) if (l.part == "campaign") course_.push_back(l);
  return course_;
}

void WarMap::teach() {
  guiding_ = true;
  openPage(0);
  if (going()) { sheet_ = Sheet::None; return; }
  // Somebody learning starts small, and among rivals who think twice.
  setScale(scales_[0].id);
  daring_ = 0; rivals_ = 3; preset_ = 0; step_ = 0;
  sheet_ = Sheet::New;
}

void WarMap::openPage(size_t n) {
  if (n >= course().size()) {
    guiding_ = false;
    client_.learned("campaign");
    return;
  }
  pageAt_ = n; pageDone_ = -1;
  page_.open(course_[n]);
}

void WarMap::did(const char* what) {
  if (!guiding_ || pageDone_ >= 0 || !page_.did(what) || !page_.done()) return;
  pageDone_ = time_;
}

float WarMap::guideHeight() {
  if (!guiding_ || !c_.started() || sheet_ == Sheet::New || sheet_ == Sheet::Comic || c_.s.phase == Phase::Won || c_.s.phase == Phase::Lost) return 0;
  if (pageDone_ >= 0 && time_ - pageDone_ > kPraise) {
    if (sheet_ == Sheet::Projects) sheet_ = Sheet::None;   // done there; the next page is about the map
    openPage(pageAt_ + 1);
    if (!guiding_) return 0;
  }
  const float w = std::min(ui_.width() - 310.f, 320.f) - 16;
  float h = 42 + 9 * float(Ui::wrap(words(page_.lesson->text), int(w / 6)).size());
  for (auto& t : page_.lesson->tasks) h += 2 + 9 * float(Ui::wrap(client_.words(words(t.label)), int((w - 11) / 6)).size());
  return h;
}

void WarMap::guide(Rect r) {
  ui_.panel(r);
  ui_.frame(r, ink::Gold);
  const float x = r.x + 8, w = r.w - 16;
  ui_.text(x, r.y + 7, words(page_.lesson->title), ink::Gold);
  ui_.textIn({x, r.y + 6, w, 9}, std::to_string(pageAt_ + 1) + " of " + std::to_string(course_.size()), ink::Dim, 1);
  float y = r.y + 19;
  y += ui_.paragraph({x, y, w, 0}, words(page_.lesson->text), ink::Text) + 2;
  for (size_t i = 0; i < page_.got.size(); i++) {
    const bool done = page_.got[i] >= page_.lesson->tasks[i].need;
    ui_.rect({x, y + 1, 6, 6}, done ? ink::Good : ink::Field); ui_.frame({x, y + 1, 6, 6}, done ? ink::Good : ink::Gold);
    for (auto& l : Ui::wrap(client_.words(words(page_.lesson->tasks[i].label)), int((w - 11) / 6))) { ui_.text(x + 11, y + 1, l, done ? ink::Good : ink::Gold); y += 9; }
    y += 2;
  }
  const Rect next{r.x + r.w - 68, r.y + r.h - 18, 60, 13}, leave{x, r.y + r.h - 18, 78, 13};
  const bool last = pageAt_ + 1 == course_.size();
  if (ui_.button(next, last ? "Done" : "Next", page_.got.empty() || pageDone_ >= 0)) { client_.audio().playUi("ui_select"); openPage(pageAt_ + 1); }
  else if (ui_.button(leave, "Stop guide")) openPage(course_.size());
}

void WarMap::pointAt(const char* what, Rect r) {
  if (!guiding_ || pageDone_ >= 0 || !page_.lesson || page_.lesson->point != what || sheet_ != Sheet::None) return;
  const float out = 1 + .5f * std::sin(time_ * 5);
  for (float i : {0.f, .5f, 1.f}) ui_.frame({r.x - out - i, r.y - out - i, r.w + 2 * (out + i), r.h + 2 * (out + i)}, ink::Gold);
}

}  // namespace neo
