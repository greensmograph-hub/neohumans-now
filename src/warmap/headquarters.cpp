// The institution on the map: the headquarters' page, what a district shows of damage and building, going down
// to rebuild, and the little models of it all. The rules are in src/campaign/institution.cpp.
#include <cmath>
#include "warmap/warmap.h"
#include "world/works.h"

namespace neo {
namespace {
std::string num(float v) { return std::to_string(int(std::lround(v))); }
const Color kPath[] = {rgb(0x70e8ff), rgb(0xf0c060), rgb(0xf06050), rgb(0x90e090)};
constexpr const char* kPathName[] = {"Future", "Our own", "Control", "Everybody"};
constexpr const char* kPathTip[] = {"Technology that carries everybody forward.", "Neohumans first. The rest looks after itself.", "Order, by whatever it takes."};
}  // namespace

// ------------------------------------------------------------------ the page
void WarMap::headquarters(Rows& rows) {
  const House& h = c_.house();
  const int at = c_.home();
  const bool mine = at >= 0 && c_.s.districts[size_t(at)].owner == kPlayer;
  rows.push_back({12, [this](Rect q) { ui_.text(q.x, q.y, c_.rank(), ink::Text); ui_.textIn({q.x + 120, q.y - 1, q.w - 124, 9}, std::to_string(c_.house().wings.size()) + " of " + std::to_string(c_.rules.wings.size()) + " wings", ink::Gold, 1); }});
  if (!mine) note(rows, "You have lost your headquarters. Take it back before you build.", ink::Bad, sheetW_);

  // What people make of it.
  heading(rows, "What you are becoming");
  const Stand* now = c_.standing();
  if (now) { note(rows, now->name + ": " + now->text, kPath[size_t(now->path)], sheetW_); note(rows, now->cost, ink::Dim, sheetW_); }
  else note(rows, words("Nobody has a name for you yet. It comes from what you build and decide, and it can change again."), ink::Dim, sheetW_);
  for (int i = 0; i < kPaths; i++) rows.push_back({11, [this, i](Rect q) {
    const int v = c_.house().sway[i];
    ui_.text(q.x, q.y + 2, kPathName[i], ink::Text);
    for (int k = 0; k < 10; k++) { const Rect b{q.x + 60 + float(k) * 12, q.y + 2, 10, 6}; ui_.rect(b, k < v ? kPath[i] : ink::Field); }
    ui_.textIn({q.x + 184, q.y + 1, 30, 9}, std::to_string(v), ink::Dim);
    if (ui_.hover(q)) ui_.tip(std::string(kPathTip[i]) + " With 3 points, and 2 more than on the others, people have a name for you.");
  }});
  rows.push_back({12, [this](Rect q) {
    ui_.text(q.x, q.y + 2, "Trust", ink::Text);
    ui_.rect({q.x + 60, q.y + 2, 118, 6}, ink::Field); ui_.rect({q.x + 60, q.y + 2, 118 * c_.trust(), 6}, ink::Good);
    ui_.textIn({q.x + 184, q.y + 1, 40, 9}, num(c_.trust() * 100) + "%", ink::Dim);
    if (ui_.hover(q)) ui_.tip("How much of the map believes in you. Mending what is broken and building for everybody earn it.");
  }});
  if (!c_.whyNotFound()) {
    note(rows, "You can say what you stand for, in the first two nights. It is a small push, and nobody will hold you to it.", ink::Dim, sheetW_);
    rows.push_back({18, [this](Rect q) {
      const float w = (q.w - 12) / 3;
      for (int i = 0; i < kPaths; i++) {
        const Rect b{q.x + float(i) * (w + 4), q.y + 2, w, 14};
        if (ui_.hover(b)) ui_.tip(std::string(kPathTip[i]) + " One point that way to start with.");
        if (ui_.button(b, kPathName[i])) { c_.found(Path(i)); client_.audio().playUi("ui_power"); changed = true; }
      }
    }});
  } else if (!h.belief.empty()) note(rows, std::string("Founded on: ") + kPathName[size_t(pathFrom(h.belief))] + ".", ink::Dim, sheetW_);

  heading(rows, "Wings, one at a time");
  for (auto& w : c_.rules.wings) {
    const auto lines = Ui::wrap(w.text, int((sheetW_ - 10) / 6));
    rows.push_back({16 + 9 * float(lines.size()), [this, &w, lines, at](Rect q) {
      const House& h = c_.house();
      const bool done = std::find(h.wings.begin(), h.wings.end(), w.id) != h.wings.end(), going = h.wing == w.id;
      const char* no = c_.whyNot(w);
      const Rect b{q.x, q.y + 1, q.w, q.h - 2};
      ui_.rect(b, going ? rgb(0x3c3422) : !no && ui_.hover(b) ? ink::Hot : ink::Field);
      if (going) ui_.rect({b.x, b.y, b.w * float(c_.s.districts[size_t(at)].raised) / 100, b.h}, rgb(0x5a4820));
      ui_.frame(b, going ? ink::Gold : ink::Edge);
      ui_.rect({b.x, b.y, 2, b.h}, kPath[size_t(w.path)]);
      ui_.text(b.x + 6, b.y + 3, w.name, done ? ink::Good : no ? ink::Dim : ink::Text);
      ui_.textIn({b.x + b.w - 84, b.y + 2, 80, 9}, done ? "Standing" : going ? num(float(c_.s.districts[size_t(at)].raised)) + "% up" : num(w.cost) + " funds", done ? ink::Good : ink::Gold, 1);
      for (size_t i = 0; i < lines.size(); i++) ui_.text(b.x + 6, b.y + 13 + float(i) * 9, lines[i], ink::Dim);
      if (!done && !going && no && ui_.hover(b)) ui_.tip(no);
      if (!no && ui_.clicked(b)) { c_.raise(w.id); say("The " + w.name + " is going up. Heroes at home can help."); client_.audio().playUi("ui_power"); changed = true; }
    }});
  }
}

// ------------------------------------------------------------------ in the district's panel
void WarMap::cityWorks(Rows& rows, float col, bool orders) {
  const size_t at = size_t(district_);
  const DistrictState& s = c_.s.districts[at];
  const bool seen = c_.visible(district_), mine = s.owner == kPlayer, home = s.owner >= 0 && district_ == c_.home(s.owner);
  if (s.damage > 0) {
    rows.push_back({10, [this, &s](Rect q) {
      ui_.text(q.x, q.y, "Damage", ink::Dim);
      ui_.textIn({q.x + 54, q.y - 1, q.w - 54, 9}, std::to_string(s.damage) + "%", s.damage > 50 ? ink::Bad : ink::Gold, 1);
      if (ui_.hover(q)) ui_.tip("What the fighting has broken. It costs income, keeps people restless, and from 60% on nothing you built works. Your heroes can mend it.");
    }});
  }
  if (seen && !home) if (const Work* w = c_.rules.work(s.work)) {
    rows.push_back({5, nullptr});
    rows.push_back({10, [this, w](Rect q) { ui_.rect({q.x, q.y, 4, 7}, kPath[size_t(w->path)]); ui_.text(q.x + 8, q.y, w->name, ink::Text); }});
    note(rows, c_.works(district_) ? w->text : "In ruins. It does nothing until the district is mended.", c_.works(district_) ? ink::Dim : ink::Bad, col);
  }
  if (!mine) return;
  if (c_.building(district_)) {
    const Work* w = c_.rules.work(s.plan);
    const Wing* wing = home ? c_.rules.wing(c_.house().wing) : nullptr;
    const std::string name = w ? w->name : wing ? wing->name : "";
    rows.push_back({5, nullptr});
    rows.push_back({14, [this, name, &s](Rect q) {
      const Rect b{q.x, q.y + 1, q.w, 11};
      ui_.rect(b, ink::Field); ui_.rect({b.x, b.y, b.w * float(s.raised) / 100, b.h}, rgb(0x6a5420)); ui_.frame(b, ink::Edge);
      ui_.textIn({b.x + 4, b.y, b.w - 8, b.h}, "Going up: " + name, ink::Text);
      if (ui_.hover(b)) ui_.tip(std::to_string(s.raised) + "% built. It rises by itself, slowly. Heroes who rebuild here make it quick.");
    }});
  }
  const char* no = c_.whyNotRebuild(district_);
  if (s.damage >= 5 || c_.building(district_) || (!home && s.work.empty())) rows.push_back({19, [this, no, orders](Rect q) {
    const Rect b{q.x, q.y + 2, q.w, 15};
    if (ui_.hover(b)) ui_.tip(no ? words(no) : "Take the heroes who are here down into the street: clear the wreckage, raise what fell, and put something new on the empty lot.");
    if (ui_.button(b, "GO DOWN AND REBUILD", !no, orders && !no)) rebuildHere();
  }});
  if (home || !s.plan.empty()) return;
  heading(rows, s.work.empty() ? "The empty lot" : "Put something else there");
  for (auto& w : c_.rules.works) {
    if (w.id == s.work) continue;
    rows.push_back({15, [this, &w, orders](Rect q) {
      const char* why = c_.whyNot(w, district_);
      const Rect b{q.x, q.y + 1, q.w, 13};
      std::string because = why ? std::string(" ") + why : "";
      if (const Project* p = why && !w.study.empty() ? c_.rules.project(w.study) : nullptr; p && std::find(c_.s.done.begin(), c_.s.done.end(), w.study) == c_.s.done.end()) because = " Needs the project " + p->name + ".";
      if (ui_.hover(b)) ui_.tip(words(w.text + because));
      if (ui_.button(b, "", false, orders && !why)) { c_.plan(w.id, district_); say(w.name + " is going up."); client_.audio().playUi("ui_power"); changed = true; }
      ui_.rect({b.x + 2, b.y + 3, 3, 7}, kPath[size_t(w.path)]);
      ui_.textIn({b.x + 8, b.y, b.w - 34, b.h}, w.name, why ? ink::Dim : ink::Text);
      ui_.textIn({b.x + b.w - 30, b.y, 26, b.h}, num(w.cost), why ? ink::Dim : ink::Gold, 1);
    }});
  }
}

// ------------------------------------------------------------------ down into the street
void WarMap::rebuildHere() {
  if (district_ < 0 || c_.whyNotRebuild(district_)) return;
  refresh();
  rebuildAt_ = district_;
  briefing = briefRebuild(c_, district_);
  wantBattle = true;
}
void WarMap::stageRebuild(const std::string& work) {
  if (district_ < 0) district_ = c_.home();
  DistrictState& d = c_.s.districts[size_t(district_)];
  d.owner = d.believer = kPlayer; d.influence = 5; d.damage = std::max(d.damage, 45); d.work = c_.rules.work(work) ? work : ""; d.plan.clear();
  c_.s.factions[kPlayer].funds += 200;
  for (auto& h : c_.s.heroes) { h.at = district_; h.away = 0; h.task = Task::Guard; }
  c_.s.phase = Phase::Orders;
  c_.s.spent.clear();
  for (auto& t : c_.s.threats) t.stage = ThreatState::Gone;
  rebuildHere();
}
// True when the battle in the client was no battle but this.
bool WarMap::doneRebuilding() {
  if (rebuildAt_ < 0 || !client_.game().rebuilding()) return false;
  Rebuilt r = debriefRebuild(client_.game().skirmishResult());
  r.held = client_.game().outcome != Outcome::Lost;   // going home early is no defeat
  const int at = std::exchange(rebuildAt_, -1);
  refresh();
  const size_t before = c_.s.news.size();
  c_.rebuilt(at, r);
  if (c_.s.news.size() > before) say(c_.s.news.back().text, c_.s.news.back().tone < 0);
  refresh();
  sheet_ = Sheet::None;
  district_ = at;
  changed = true;
  return true;
}

// ------------------------------------------------------------------ on the table
void WarMap::drawWorks() {
  auto model = [&](const std::string& shape) {
    auto it = workModels_.find(shape);
    if (it == workModels_.end()) { const Volume v = makeWork(shape, 30, 30, 0, 5); it = workModels_.emplace(shape, r_.addModel(v, .125f, {15, 0, 15})).first; }
    return it->second;
  };
  std::vector<Particle> smoke;
  for (size_t i = 0; i < c_.s.districts.size(); i++) {
    const DistrictState& d = c_.s.districts[i];
    if (!c_.visible(int(i))) continue;
    const bool home = d.owner >= 0 && int(i) == c_.home(d.owner) && (d.owner == kPlayer || c_.rules.factions[size_t(d.owner)].house);
    const Vec3 at = spot(int(i)) + Vec3{5.4f, 0, 3.4f};
    auto put = [&](const std::string& shape, float up) { ModelInstance m; m.model = model(shape); m.xform = makeTransform(at, Quat{}, Vec3{1, up, 1}); r_.model(m); };
    if (home) { std::string s = "hq"; for (auto& w : c_.house(d.owner).wings) s += " " + w; put(s, 1); }
    else if (const Work* w = c_.rules.work(d.work)) put(w->shape, 1);
    else if (const Work* p = c_.rules.work(d.plan)) put(p->shape, .15f + .85f * float(d.raised) / 100);
    for (int k = 0; k < (d.damage + 10) / 20; k++) {   // one fire for every fifth of it
      const Vec3 from = spot(int(i)) + Vec3{float(hash2(int(i), k, 3) % 100) * .1f - 5, 1.2f, float(hash2(int(i), k, 4) % 100) * .05f - 6};
      for (int p = 0; p < 5; p++) { const float t = std::fmod(time_ * .22f + float(p) * .2f + float(k) * .13f, 1.f); smoke.push_back({from + Vec3{t * 1.6f, t * 7, 0}, .8f + t * 1.7f, rgb(0x2c2a2a, uint8_t(150 * (1 - t))), float(p), 1}); }
      smoke.push_back({from, .9f + .25f * std::sin(time_ * 9 + float(k)), rgb(0xff8030, 200), float(k), 2});
    }
  }
  if (!smoke.empty()) r_.particles(smoke);
}

}  // namespace neo
