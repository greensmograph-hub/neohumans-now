// Squads and workers on the map: picking squads, sending them off without a hero, what they carry, and
// what the work crews do. The rules are in campaign/army.cpp.
#include "warmap/warmap.h"
#include <cstdio>

namespace neo {
namespace {
std::string num(float v) { char b[24]; std::snprintf(b, sizeof b, "%.0f", double(v)); return b; }
// "Street Watch" and, for a second line, "Veteran, Rifles".
std::pair<std::string, std::string> inTwo(const CampaignRules& r, const std::string& squad) {
  std::pair<std::string, std::string> out;
  for (size_t at = 0, c; at <= squad.size(); at = c + 1) {
    c = std::min(squad.find('+', at), squad.size());
    const std::string part = squad.substr(at, c - at);
    if (!at) { const Troop* t = r.troop(part); out.first = t ? t->name : part; }
    else if (const Kit* k = r.kit(part)) out.second = k->slot == Kit::Rank ? k->name + ", " + out.second : out.second + k->name + ", ";
  }
  if (!out.second.empty()) out.second.resize(out.second.size() - 2);
  return out;
}
std::string squadsOf(int n) { return std::to_string(n) + (n == 1 ? " squad" : " squads"); }
}  // namespace

// The squads picked, if they are all still where they were.
const std::vector<size_t>& WarMap::picked() {
  const bool there = pickFrom_ >= 0 && size_t(pickFrom_) < c_.s.districts.size() && c_.s.phase == Phase::Orders && c_.s.districts[size_t(pickFrom_)].owner == kPlayer;
  if (!there || std::any_of(picks_.begin(), picks_.end(), [&](size_t i) { return i >= c_.s.districts[size_t(pickFrom_)].squads.size(); })) dropPicks();
  return picks_;
}
void WarMap::dropPicks() { picks_.clear(); pickFrom_ = -1; }

void WarMap::pick(int at, size_t i) {
  if (pickFrom_ != at) { picks_.clear(); pickFrom_ = at; }
  const auto k = std::find(picks_.begin(), picks_.end(), i);
  if (k == picks_.end()) picks_.push_back(i); else picks_.erase(k);
  if (picks_.empty()) pickFrom_ = -1;
}

void WarMap::sendSquads(int to) {
  const auto who = picked();
  if (who.empty() || to < 0) return;
  const std::string& name = c_.rules.districts[size_t(to)].name;
  if (!c_.march(pickFrom_, who, to)) { say(name + " is too far for these squads tonight.", true); return; }
  if (to == pickFrom_) say(squadsOf(int(who.size())) + " will stay.");
  else say(squadsOf(int(who.size())) + (who.size() == 1 ? " goes to " : " go to ") + name + " tonight.");
  client_.audio().playUi("ui_order_move");
  did("send");
  changed = true;
  dropPicks();
}

// In the panel of a district: what the picked ones could do there. False when none are picked.
bool WarMap::marchRow(Rows& rows, bool orders, float col) {
  const auto who = picked();
  if (who.empty() || pickFrom_ == district_) return false;
  const auto& here = c_.s.districts[size_t(pickFrom_)].squads;
  const bool quick = std::all_of(who.begin(), who.end(), [&](size_t i) { return c_.swift(here[i]); });
  const auto can = c_.marchReach(pickFrom_, quick);
  rows.push_back({6, nullptr});
  if (std::find(can.begin(), can.end(), district_) == can.end()) { note(rows, "Too far for the squads you picked. They go by your own places, or next door. Gun trucks and gunships reach two away.", ink::Dim, col); return true; }
  const bool mine = c_.s.districts[size_t(district_)].owner == kPlayer && c_.threatAt(district_) < 0;
  rows.push_back({18, [this, n = int(who.size()), orders, mine](Rect q) { if (ui_.button({q.x, q.y + 1, q.w, 15}, (mine ? "Move " : "Attack with ") + squadsOf(n), false, orders)) sendSquads(district_); }});
  if (mine || !(c_.visible(district_) || c_.s.districts[size_t(district_)].seen)) return true;
  // With everybody else already on the way there.
  Battle b = c_.preview(district_, {});
  for (auto& m : c_.s.marches) if (m.to == district_) b.ours.insert(b.ours.end(), m.squads.begin(), m.squads.end());
  for (size_t h = 0; h < c_.s.heroes.size(); h++) if (c_.s.heroes[h].task == Task::Move && c_.s.heroes[h].to == district_ && !c_.s.heroes[h].away) b.heroes.push_back(int(h));
  const auto bound = c_.bound(pickFrom_);
  for (size_t i : who) if (bound[i] != district_) b.ours.push_back(here[i]);
  if (b.ours.size() > size_t(kMostSquads)) b.ours.resize(size_t(kMostSquads));
  const float odds = c_.odds(b);
  rows.push_back({10, [this, odds](Rect q) { ui_.text(q.x, q.y + 1, num(odds * 100) + "% if left to the dice", odds > .7f ? ink::Good : odds > .4f ? ink::Gold : ink::Bad, 1); if (ui_.hover(q)) ui_.tip("With everybody already on the way there. Fought by you, it is up to you."); }});
  if (std::any_of(b.theirs.begin(), b.theirs.end(), [&](auto& t) { const Troop* x = c_.rules.troop(t); return x && !x->villain.empty(); }) && b.heroes.empty() && b.ours.size() < kCompany) note(rows, "A villain is there. It takes a hero, or " + std::to_string(kCompany) + " squads, to catch them. Fewer only drive them out.", ink::Gold, col);
  return true;
}

// Your own squads: click to pick, E for equipment, x to send home.
void WarMap::squadRows(Rows& rows, bool orders, float col) {
  const DistrictState& s = c_.s.districts[size_t(district_)];
  const auto bound = c_.bound(district_);
  picked();
  for (size_t i = 0; i < s.squads.size(); i++) {
    const Troop* t = c_.rules.troop(s.squads[i]);
    if (!t) continue;
    const int to = bound[i];
    const auto [name, gear] = inTwo(c_.rules, s.squads[i]);
    const float tall = gear.empty() ? 25 : 34;
    rows.push_back({tall + 2, [this, t, i, to, orders, name = name, gear = gear, tall](Rect q) {
      const bool on = pickFrom_ == district_ && std::find(picks_.begin(), picks_.end(), i) != picks_.end();
      const Rect b{q.x, q.y, q.w, tall}, top{q.x, q.y, q.w, tall - 13};
      ui_.rect(b, on ? rgb(0x3c3422) : ui_.hover(top) && orders ? ink::Hot : ink::Field);
      if (on) ui_.frame(b, ink::Gold);
      ui_.textIn({b.x + 3, b.y + 1, b.w - 36, 9}, to >= 0 ? "> " + c_.rules.districts[size_t(to)].name : name, t->champion ? rgb(0xffe070) : to >= 0 ? ink::Gold : ink::Text);
      ui_.icon("fist", b.x + b.w - 26, b.y + 5, ink::Dim);
      ui_.textIn({b.x + b.w - 20, b.y + 1, 18, 9}, num(t->strength), ink::Text, 1);
      if (!gear.empty()) ui_.textIn({b.x + 3, b.y + 10, b.w - 6, 9}, gear, ink::Dim);
      if (ui_.hover(top)) ui_.tip(t->name + ". " + t->text + " Strength " + num(t->strength) + ", costs " + num(t->upkeep * c_.supply()) + " a night." + (t->swift ? " Reaches places two away." : "") + " Click to pick it, then right-click the map.");
      if (ui_.clicked(top) && orders) { pick(district_, i); client_.audio().playUi("ui_select"); }
      const float half = (b.w - 6) / 2;
      const Rect e{b.x + 2, b.y + tall - 12, half, 11}, x{b.x + 4 + half, b.y + tall - 12, half, 11};
      if (ui_.hover(e)) ui_.tip("Give this squad better gear.");
      if (ui_.button(e, "", equip_ == int(i), orders)) equip_ = equip_ == int(i) ? -1 : int(i);
      ui_.icon("wrench", e.x + 9, e.y + 5.5f, orders ? ink::Gold : ink::Dim);
      ui_.textIn({e.x + 14, e.y, e.w - 15, e.h}, "Equip", orders ? ink::Text : ink::Dim, 0);
      if (ui_.hover(x)) ui_.tip("Send this squad home. It is gone for good.");
      if (ui_.button(x, "", false, orders)) { c_.dismiss(district_, i); dropPicks(); equip_ = -1; changed = true; }
      ui_.icon("house", x.x + 9, x.y + 5.5f, orders ? ink::Bad : ink::Dim);
      ui_.textIn({x.x + 14, x.y, x.w - 15, x.h}, "Dismiss", orders ? ink::Text : ink::Dim, 0);
    }});
    if (equip_ != int(i)) continue;
    for (auto& k : c_.rules.kits) if (c_.rules.fits(k, s.squads[i], kPlayer) && k.slot != Kit::Rank) rows.push_back({14, [this, &k, i, orders](Rect q) {
      const char* no = c_.whyNotKit(k, district_, i);
      const Rect b{q.x + 8, q.y + 1, q.w - 8, 12};
      const Project* p = k.needs.empty() || std::find(c_.s.done.begin(), c_.s.done.end(), k.needs) != c_.s.done.end() ? nullptr : c_.rules.project(k.needs);
      if (ui_.hover(b)) ui_.tip(k.text + " Strength " + num(k.strength) + " more." + (p ? " Needs the project " + p->name + "." : no ? std::string(" ") + no : ""));
      if (ui_.button(b, "", false, orders && !no)) { c_.giveKit(k.id, district_, i); dropPicks(); equip_ = -1; client_.audio().playUi("ui_power"); changed = true; return; }
      ui_.textIn({b.x + 4, b.y, b.w - 30, b.h}, k.name, no ? ink::Dim : ink::Text);
      ui_.textIn({b.x + b.w - 40, b.y, 26, b.h}, num(c_.kitCost(k)), no ? ink::Dim : ink::Gold, 1);
      ui_.icon("coin", b.x + b.w - 7, b.y + b.h / 2, no ? ink::Dim : ink::Gold);
    }});
  }
  if (const int n = c_.crowd(district_)) note(rows, "So many soldiers make people nervous: " + std::to_string(n) + " unrest a night.", ink::Bad, col);
  if (s.squads.size() > 1) rows.push_back({15, [this, n = s.squads.size(), orders](Rect q) {
    const bool all = pickFrom_ == district_ && picks_.size() == n;
    if (ui_.button({q.x, q.y + 1, q.w, 12}, all ? "Pick none" : "Pick all", false, orders)) { dropPicks(); if (!all) for (size_t i = 0; i < n; i++) pick(district_, i); }
  }});
}

void WarMap::crewRows(Rows& rows, bool orders, float col) {
  const DistrictState& s = c_.s.districts[size_t(district_)];
  heading(rows, "Workers (" + std::to_string(s.crews) + " of " + std::to_string(kMostCrews) + ")");
  if (s.crews) rows.push_back({15, [this, &s, orders](Rect q) {
    static constexpr struct { const char* name; const char* tip; Job job; } jobs[] = {
        {"Earn", "They keep shops, trucks and docks running: 2 funds a night from each crew, and work for people who ask for it.", Job::Earn},
        {"Mend", "They clear streets and mend roofs. Each crew brings damage and unrest down by 4 a night, speeds up what is being built here and helps with your project.", Job::Build},
        {"Dig in", "They work on a stronghold, for nothing but their time.", Job::DigIn}};
    const float w = (q.w - 4) / 3;
    for (int i = 0; i < 3; i++) {
      const Rect b{q.x + float(i) * (w + 2), q.y + 1, w, 13};
      if (ui_.hover(b)) ui_.tip(jobs[i].tip);
      if (ui_.button(b, jobs[i].name, s.job == jobs[i].job, orders)) { c_.setJob(district_, jobs[i].job); changed = true; }
    }
  }});
  else note(rows, "Nobody works for you here yet.", ink::Dim, col);
  if (s.crews < kMostCrews) rows.push_back({15, [this, orders](Rect q) {
    const char* no = c_.whyNotCrew(district_);
    const Rect b{q.x, q.y + 1, q.w, 13};
    if (ui_.hover(b)) ui_.tip(std::string("Mechanics, cooks, drivers and masons. They earn, rebuild or dig in, and half of them stay if the place is lost. ") + (no ? no : ""));
    if (ui_.button(b, "", false, orders && !no)) { c_.hireCrew(district_); client_.audio().playUi("ui_select"); changed = true; }
    ui_.textIn({b.x + 4, b.y, b.w - 30, b.h}, "Hire a work crew", no ? ink::Dim : ink::Text);
    ui_.textIn({b.x + b.w - 40, b.y, 26, b.h}, num(c_.crewCost(district_)), no ? ink::Dim : ink::Gold, 1);
    ui_.icon("coin", b.x + b.w - 7, b.y + b.h / 2, no ? ink::Dim : ink::Gold);
  }});
}

// On the left, under the heroes: where your squads are.
void WarMap::armyRows(Rows& rows) {
  int all = 0;
  for (auto& d : c_.s.districts) if (d.owner == kPlayer) all += int(d.squads.size());
  rows.push_back({14, [this, all](Rect q) {
    ui_.text(q.x, q.y + 4, "ARMY", ink::Gold);
    ui_.textIn({q.x + 30, q.y + 3, q.w - 30, 9}, squadsOf(all), ink::Dim, 1);
    if (ui_.hover(q)) ui_.tip("The more squads you have, the more each one costs to supply: " + num(c_.supply() * 100) + "% at the moment.");
  }});
  for (size_t i = 0; i < c_.s.districts.size(); i++) {
    const DistrictState& d = c_.s.districts[i];
    if (d.owner != kPlayer || (d.squads.empty() && !d.crews)) continue;
    int away = 0;
    for (int to : c_.bound(int(i))) away += to >= 0;
    rows.push_back({12, [this, i, &d, away](Rect q) {
      const Rect b{q.x, q.y, q.w, 11};
      if (ui_.hover(b) || district_ == int(i)) ui_.rect(b, ink::Hot);
      ui_.textIn({b.x + 2, b.y + 1, b.w - 32, 9}, c_.rules.districts[i].name, away ? ink::Gold : ink::Text);
      ui_.textIn({b.x + b.w - 30, b.y + 1, 28, 9}, std::to_string(d.squads.size()), d.squads.empty() ? ink::Bad : ink::Text, 1);
      if (ui_.hover(b)) ui_.tip(squadsOf(int(d.squads.size())) + (away ? ", " + std::to_string(away) + " leaving tonight" : "") + ", " + std::to_string(d.crews) + (d.crews == 1 ? " work crew." : " work crews.") + " Click to look.");
      if (ui_.clicked(b)) { district_ = int(i); sideScroll_ = 0; }
    }});
  }
}

}  // namespace neo
