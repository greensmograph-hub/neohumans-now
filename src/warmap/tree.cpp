// The research page as a tree: a branch in its own colour for every school, round pieces joined by lines,
// the first step at the bottom. What can be studied is in src/campaign/rules.cpp.
#include <algorithm>
#include <cmath>
#include "warmap/warmap.h"

namespace neo {
namespace {
const Color kBranch[] = {rgb(0xf0c030), rgb(0x40c8f0), rgb(0x58d870), rgb(0xf06048), rgb(0xc080f0), rgb(0xf09040)};
// The picture for a project is that of the first thing it does.
const char* iconFor(const Project& p) {
  static constexpr struct { const char* effect; const char* icon; } kinds[] = {
      {"funds", "coin"}, {"thrift", "coin"}, {"sparks", "spark"}, {"work", "gear"}, {"strength", "fist"}, {"influence", "flag"}, {"calm", "flag"},
      {"recover", "cross"}, {"heroes", "star"}, {"steady", "shield"}, {"scout", "eye"}, {"splice", "dna"}, {"vat", "vat"}, {"collar", "collar"},
      {"stable", "shield"}, {"store", "box"}, {"mix", "drop"}, {"drill", "flag"}};
  if (!p.effects.empty()) for (auto& k : kinds) if (p.effects[0].first == k.effect) return k.icon;
  return "star";
}
std::string num(float v) { char b[24]; std::snprintf(b, sizeof b, "%.0f", double(v)); return b; }
}  // namespace

void WarMap::tree(Rect r) {
  std::vector<std::string> schools;
  for (auto& p : c_.rules.projects) if (std::find(schools.begin(), schools.end(), p.school) == schools.end()) schools.push_back(p.school);
  if (schools.empty()) return;
  // Too many for one screen: the schools anybody can study, and those that hang on the headquarters or a belief.
  std::vector<std::string> half[2];
  for (auto& school : schools) half[std::any_of(c_.rules.projects.begin(), c_.rules.projects.end(), [&](auto& p) { return p.school == school && (!p.wing.empty() || p.path != Path::None); })].push_back(school);
  if (treeTab_ < 0) { const Project* p = c_.rules.project(c_.s.project); treeTab_ = p && std::find(half[1].begin(), half[1].end(), p->school) != half[1].end(); }
  if (half[0].empty() || half[1].empty()) treeTab_ = half[0].empty();
  else for (int i = 0; i < 2; i++) {
    const Rect b{r.x + r.w / 2 - 102 + float(i) * 104, r.y, 100, 12};
    if (ui_.button(b, i ? "Headquarters" : "The city", treeTab_ == i)) treeTab_ = i;
  }
  schools = half[treeTab_];
  const float wide = r.w / float(schools.size()), foot = r.y + r.h - 16;
  for (size_t s = 0; s < schools.size(); s++) {
    const Color col = kBranch[s % std::size(kBranch)], off = rgb(0x4a545a);
    const float mid = r.x + wide * (float(s) + .5f);
    std::vector<const Project*> mine;
    int top = 1, have = 0;
    auto done = [&](const Project& p) { return std::find(c_.s.done.begin(), c_.s.done.end(), p.id) != c_.s.done.end(); };
    for (auto& p : c_.rules.projects) if (p.school == schools[s]) { mine.push_back(&p); top = std::max(top, p.level); have += done(p); }
    const float step = (r.h - 32) / float(top), radius = std::clamp((step - 22) / 2, 7.f, 13.f);
    // Where each one sits: by level from the bottom, side by side where a level holds two.
    auto place = [&](const Project& p) {
      int of = 0, at = 0;
      for (const Project* q : mine) if (q->level == p.level) { if (q == &p) at = of; of++; }
      return Vec2{mid + (float(at) - float(of - 1) / 2) * std::min(62.f, wide / float(of)), foot - step * float(p.level) + radius + 2};
    };
    for (const Project* p : mine) {
      const Vec2 to = place(*p);
      const bool lit = done(*p) || c_.canStudy(*p);
      bool joined = false;
      for (const Project* q : mine) if (q->level == p->level - 1) { ui_.line(place(*q), to, done(*q) ? 2.5f : 1, done(*q) ? col : off); joined = true; }
      if (!joined) ui_.line({mid, foot}, to, lit ? 2.5f : 1, lit ? col : off);
    }
    for (const Project* p : mine) {
      const Vec2 at = place(*p);
      const bool had = done(*p), now = c_.s.project == p->id, can = c_.canStudy(*p);
      const std::string why = had ? "" : c_.whyNotStudy(*p);
      const Rect hit{at.x - radius - 6, at.y - radius, radius * 2 + 12, radius * 2 + 18};
      const bool over = ui_.hover(hit);
      ui_.disc(at, radius + (over ? 2 : 0), had || now || can ? col : off);
      ui_.disc(at, radius - 2, had ? col : over && can ? ink::Hot : rgb(0x121a20));
      if (now) { ui_.disc(at, radius - 2, rgb(0x3c3422)); ui_.ring(at, radius + 3, 2, rgb(0xffffff), c_.s.work / p->cost); }
      ui_.icon(iconFor(*p), at.x, at.y, had ? rgb(0x121a20) : can || now ? col : ink::Dim, radius >= 11 ? 1.5f : 1);
      if (had || !why.empty()) {   // a badge: taken, or shut
        const Vec2 b{at.x + radius - 1, at.y + radius - 3};
        ui_.disc(b, 6, rgb(0x0c1114));
        ui_.icon(had ? "check" : "lock", b.x, b.y, had ? ink::Good : ink::Dim);
      }
      // The name under it, on two lines at most.
      auto lines = Ui::wrap(p->name, std::max(9, int((std::min(wide, 110.f)) / 6)));
      for (const Project* q : mine) if (q != p && q->level == p->level) { lines = Ui::wrap(p->name, 10); break; }
      for (size_t i = 0; i < std::min<size_t>(lines.size(), 2); i++) {
        const float w = float(lines[i].size()) * 6, y = at.y + radius + 3 + float(i) * 8;
        ui_.rect({at.x - w / 2 - 1, y - 1, w + 2, 9}, rgb(0x10161a, 220));
        ui_.text(at.x - w / 2, y, lines[i], had || now ? col : can ? ink::Text : ink::Dim);
      }
      if (!had && why.empty()) {   // what it costs, beside it
        const std::string cost = num(p->cost);
        ui_.icon("gear", at.x + radius + 8, at.y - radius + 4, ink::Gold);
        ui_.text(at.x + radius + 14, at.y - radius + 1, cost, ink::Gold);
      }
      const std::string state = had ? "Done." : !why.empty() ? why + "." : now ? "Being studied." : num(p->cost) + " work. Click to study.";
      about(hit, p->name, words(p->text) + " " + state);
      if (can && ui_.clicked(hit)) { c_.study(p->id); did("project"); client_.audio().playUi("ui_select"); changed = true; }
    }
    // The school and how far it has got, at the root.
    const std::string name = schools[s] + " " + std::to_string(have) + "/" + std::to_string(mine.size());
    const float w = float(name.size()) * 6 + 10;
    ui_.rect({mid - w / 2, foot, w, 13}, mix(col, rgb(0x10161a), .65f));
    ui_.frame({mid - w / 2, foot, w, 13}, col);
    ui_.textIn({mid - w / 2, foot, w, 13}, name, rgb(0xffffff), 0);
  }
}

}  // namespace neo
