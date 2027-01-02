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

  people(rows);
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
  if (seen) for (size_t k = home ? 1 : 0; k < s.lots.size(); k++) if (const Work* w = c_.rules.work(s.lots[k])) {
    rows.push_back({12, [this, w, k, mine, orders](Rect q) {
      const bool runs = c_.works(district_);
      ui_.rect({q.x, q.y + 2, 4, 7}, kPath[size_t(w->path)]);
      ui_.text(q.x + 8, q.y + 2, w->name, runs ? ink::Text : ink::Bad);
      const Rect b{q.x + q.w - 12, q.y, 12, 11};
      if (ui_.hover(b) && mine) ui_.tip("Tear it down. The lot is free again, and so are the points it gave you.");
      else if (ui_.hover(q)) ui_.tip(words(runs ? w->text + supplies(*w) : "In ruins. It does nothing until the district is mended."));
      if (mine && ui_.button(b, "x", false, orders)) { c_.tearDown(district_, int(k)); say(w->name + " is gone."); client_.audio().playUi("ui_select"); changed = true; }
    }});
  }
  if (seen && s.owner >= 0) wishes(rows, col);
  if (!mine) return;
  if (c_.building(district_)) {
    const Work* w = c_.rules.work(s.plan);
    const Wing* wing = home && !w ? c_.rules.wing(c_.house().wing) : nullptr;
    const std::string name = w ? w->name : wing ? wing->name : "";
    rows.push_back({5, nullptr});
    rows.push_back({14, [this, name, &s](Rect q) {
      const Rect b{q.x, q.y + 1, q.w, 11};
      ui_.rect(b, ink::Field); ui_.rect({b.x, b.y, b.w * float(s.raised) / 100, b.h}, rgb(0x6a5420)); ui_.frame(b, ink::Edge);
      ui_.textIn({b.x + 4, b.y, b.w - 8, b.h}, "Going up: " + name, ink::Text);
      if (ui_.hover(b)) ui_.tip(std::to_string(s.raised) + "% built. It rises by itself, slowly. Workers on Mend help, and heroes who rebuild here make it quick.");
    }});
  }
  const char* no = c_.whyNotRebuild(district_);
  if (s.damage >= 5 || c_.building(district_) || c_.freeLot(district_) >= 0) rows.push_back({19, [this, no, orders](Rect q) {
    const Rect b{q.x, q.y + 2, q.w, 15};
    if (ui_.hover(b)) ui_.tip(no ? words(no) : "Take whoever is here, heroes, squads and workers, down into the street: clear the wreckage, raise what fell, and put something new on an empty lot.");
    if (ui_.button(b, "GO DOWN AND REBUILD", !no, orders && !no)) rebuildHere();
  }});
  if (c_.building(district_)) return;
  int open = 0;
  for (size_t k = home ? 1 : 0; k < s.lots.size(); k++) open += s.lots[k].empty();
  if (!open) { if (s.lots.size() > (home ? 1u : 0u)) note(rows, "No empty lot left.", ink::Dim, col); return; }
  heading(rows, open > 1 ? std::to_string(open) + " empty lots" : "An empty lot");
  // What they ask for comes first. What nobody here knows how to build yet is only counted.
  std::vector<const Work*> list;
  std::string later;
  int locked = 0;
  for (auto& w : c_.rules.works) {
    if (c_.has(district_, w.id)) continue;
    const char* why = c_.whyNot(w, district_);
    if (!why || c_.s.factions[kPlayer].funds < w.cost || c_.answers(w, district_)) list.push_back(&w); else { locked++; later += (later.empty() ? "" : ", ") + w.name; }
  }
  std::stable_sort(list.begin(), list.end(), [&](auto* a, auto* b) { return c_.answers(*a, district_) > c_.answers(*b, district_); });
  for (const Work* each : list) {
    const Work& w = *each;
    rows.push_back({15, [this, &w, orders](Rect q) {
      const char* why = c_.whyNot(w, district_);
      const Rect b{q.x, q.y + 1, q.w, 13};
      std::string because = why ? std::string(" ") + why : "";
      if (const Project* p = why && !w.study.empty() ? c_.rules.project(w.study) : nullptr; p && std::find(c_.s.done.begin(), c_.s.done.end(), w.study) == c_.s.done.end()) because = " Needs the project " + p->name + ".";
      if (ui_.hover(b)) ui_.tip(words(w.text + supplies(w) + because));
      if (ui_.button(b, "", false, orders && !why)) { c_.plan(w.id, district_); say(w.name + " is going up."); client_.audio().playUi("ui_power"); changed = true; }
      ui_.rect({b.x + 2, b.y + 3, 3, 7}, kPath[size_t(w.path)]);
      ui_.textIn({b.x + 8, b.y, b.w - 34, b.h}, w.name, why ? ink::Dim : c_.answers(w, district_) ? ink::Good : ink::Text);
      ui_.textIn({b.x + b.w - 30, b.y, 26, b.h}, num(w.cost), why ? ink::Dim : ink::Gold, 1);
    }});
  }
  if (locked) rows.push_back({11, [this, locked, later](Rect q) { ui_.text(q.x, q.y + 2, std::to_string(locked) + " more to unlock", ink::Dim); if (ui_.hover(q)) ui_.tip("With research, and with the name you make for yourself: " + later + "."); }});
}
// "Homes +3, next door +1", for the tips.
std::string WarMap::supplies(const Work& w) const {
  std::string out;
  for (int n = 0; n < int(c_.rules.needs.size()); n++) if (w.gives[n] || w.near[n]) {
    out += (out.empty() ? " " : "; ") + c_.rules.needs[size_t(n)].name;
    if (w.gives[n]) out += (w.gives[n] > 0 ? " +" : " ") + std::to_string(w.gives[n]);
    if (w.near[n]) out += (w.gives[n] ? ", next door" : " next door") + std::string(w.near[n] > 0 ? " +" : " ") + std::to_string(w.near[n]);
  }
  if (!out.empty()) out += ".";
  if (w.upkeep > 0) out += " Costs " + num(w.upkeep) + " a night to run.";
  return out;
}
// What the people want: five little bars, and what they say about the worst of it.
void WarMap::wishes(Rows& rows, float col) {
  const int at = district_;
  rows.push_back({5, nullptr});
  rows.push_back({21, [this, at](Rect q) {
    const float w = q.w / float(kNeeds);
    const int a = c_.ask(at);
    for (int n = 0; n < int(c_.rules.needs.size()); n++) {
      const Rect b{q.x + float(n) * w, q.y, w - 3, 20};
      const int want = c_.wants(at, n), got = c_.gets(at, n);
      const Color c = got >= want ? ink::Good : n == a ? ink::Bad : ink::Gold;
      ui_.text(b.x, b.y + 4, c_.rules.needs[size_t(n)].name, n == a ? ink::Bad : ink::Dim, std::ceil(ui_.scale() / 2) / ui_.scale());
      ui_.rect({b.x, b.y + 11, b.w, 5}, ink::Field);
      if (const float f = want <= 0 ? 1 : std::clamp(float(got) / float(want), 0.f, 1.f); f > 0) ui_.rect({b.x, b.y + 11, b.w * f, 5}, c);
      else ui_.rect({b.x, b.y + 11, 2, 5}, c);
      if (ui_.hover(b)) ui_.tip(words(c_.rules.needs[size_t(n)].name + ": they want " + std::to_string(want) + " and have " + std::to_string(got) + ". Short of it for more than " + std::to_string(kPatience) + " nights: " + c_.rules.needs[size_t(n)].text));
    }
  }});
  const int a = c_.ask(at);
  if (a < 0) { note(rows, "People here have what they need.", ink::Good, col); return; }
  const int w = c_.s.districts[size_t(at)].waited;
  note(rows, "They ask for " + c_.rules.needs[size_t(a)].word + (w > kPatience ? ", and are done waiting." : w ? ". Night " + std::to_string(w) + "." : "."), w > kPatience ? ink::Bad : ink::Gold, col);
  note(rows, "\"" + c_.plea(at) + "\"", ink::Dim, col);
}
// The same, added up over everything that is yours.
void WarMap::people(Rows& rows) {
  heading(rows, "Your people");
  int held = 0, full = 0;
  for (auto& d : c_.s.districts) if (d.owner == kPlayer) { held++; full += d.people; }
  if (!held) return;
  note(rows, words("What your districts want and get, all together. Some buildings help next door as well. When half of them lack the same thing, it all goes wrong at once."), ink::Dim, sheetW_);
  for (int n = 0; n < int(c_.rules.needs.size()); n++) {
    int want = 0, got = 0, asking = 0;
    for (size_t i = 0; i < c_.s.districts.size(); i++) if (c_.s.districts[i].owner == kPlayer) { const int w = c_.wants(int(i), n); want += w; got += std::clamp(c_.gets(int(i), n), 0, w); asking += c_.ask(int(i)) == n; }
    rows.push_back({12, [this, n, want, got, asking](Rect q) {
      ui_.text(q.x, q.y + 2, c_.rules.needs[size_t(n)].name, ink::Text);
      ui_.rect({q.x + 60, q.y + 2, 118, 6}, ink::Field);
      if (want > 0) ui_.rect({q.x + 60, q.y + 2, 118 * float(got) / float(want), 6}, asking ? ink::Gold : ink::Good);
      ui_.textIn({q.x + 184, q.y + 1, q.w - 184, 9}, asking ? std::to_string(asking) + " asking" : "no complaints", asking ? ink::Gold : ink::Dim);
      if (ui_.hover(q)) ui_.tip(c_.rules.needs[size_t(n)].text);
    }});
  }
  rows.push_back({12, [this, held, full](Rect q) { ui_.text(q.x, q.y + 2, "Crowded", ink::Text); ui_.rect({q.x + 60, q.y + 2, 118, 6}, ink::Field); ui_.rect({q.x + 60, q.y + 2, 118 * float(full) / float(held * 100), 6}, ink::Text); ui_.textIn({q.x + 184, q.y + 1, q.w - 184, 9}, "upkeep " + num(c_.upkeep(kPlayer)), ink::Dim); if (ui_.hover(q)) ui_.tip("How many people live in your districts. They move in where nothing is missing and out where nobody listens, and they are your income."); }});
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
  d.owner = d.believer = kPlayer; d.influence = 5; d.damage = std::max(d.damage, 45); d.plan.clear();
  d.lots.resize(3); d.ground.clear();
  if (district_ != c_.home()) d.lots[0] = c_.rules.work(work) ? work : "";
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
    auto put = [&](const std::string& shape, float up, size_t lot = 0) { static constexpr Vec3 where[] = {{5.4f, 0, 3.4f}, {-5.4f, 0, 3.4f}, {5.4f, 0, -3.4f}}; ModelInstance m; m.model = model(shape); m.xform = makeTransform(spot(int(i)) + where[lot % 3], Quat{}, Vec3{1, up, 1}); r_.model(m); };
    if (home) { std::string s = "hq"; for (auto& w : c_.house(d.owner).wings) s += " " + w; put(s, 1); }
    for (size_t k = home ? 1 : 0; k < d.lots.size(); k++) if (const Work* w = c_.rules.work(d.lots[k])) put(w->shape, 1, k);
    if (const Work* p = c_.rules.work(d.plan)) put(p->shape, .15f + .85f * float(d.raised) / 100, size_t(d.lot));
    for (int k = 0; k < (d.damage + 10) / 20; k++) {   // one fire for every fifth of it
      const Vec3 from = spot(int(i)) + Vec3{float(hash2(int(i), k, 3) % 100) * .1f - 5, 1.2f, float(hash2(int(i), k, 4) % 100) * .05f - 6};
      for (int p = 0; p < 5; p++) { const float t = std::fmod(time_ * .22f + float(p) * .2f + float(k) * .13f, 1.f); smoke.push_back({from + Vec3{t * 1.6f, t * 7, 0}, .8f + t * 1.7f, rgb(0x2c2a2a, uint8_t(150 * (1 - t))), float(p), 1}); }
      smoke.push_back({from, .9f + .25f * std::sin(time_ * 9 + float(k)), rgb(0xff8030, 200), float(k), 2});
    }
  }
  if (!smoke.empty()) r_.particles(smoke);
}

}  // namespace neo
