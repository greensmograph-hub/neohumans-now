// The Team page: how far everybody has come, what still hurts, who gets on with whom, the perks to
// choose, and the crew that goes along. What it shows is Client::record.
#include <algorithm>
#include "creator/creator.h"

namespace neo {

// The unit ids that the battle button would send in, as enlistTeam() picks them.
std::vector<std::string> Creator::nextTeam() const {
  if (travelTeam_) return movers();
  std::vector<std::string> v;
  for (auto& id : roster_.team) if (roster_.find(id)) v.push_back("hero:" + id);
  if (v.empty()) v.push_back("hero:" + hero_.build.id);
  for (const char* friendly : {"skylance", "big_monday", "quickstep", "madame_static"}) if (v.size() < 4) v.push_back(friendly);
  return v;
}

const Hero* Creator::ownHero(const std::string& unit) const {
  if (unit.rfind("hero:", 0) != 0) return nullptr;
  const std::string id = unit.substr(5);
  if (id == hero_.build.id) return &hero_;
  const auto* e = roster_.find(id);
  return e ? &e->hero : nullptr;
}
std::string Creator::nameOf(const std::string& unit) const {
  if (const Hero* h = ownHero(unit)) return h->build.name.empty() ? "Nameless" : h->build.name;
  const UnitDef* d = client_.unitDefs().find(unit);
  return d ? d->name : "";
}

void Creator::teamPage(Rows& rows) {
  const auto next = nextTeam();
  auto known = [&](const std::string& id) { return std::find(next.begin(), next.end(), id) != next.end() || client_.record.careers.count(id); };
  if (!known(mate_)) mate_ = next[0];
  auto person = [&](const std::string& unit) {
    rows.push_back({25, [this, unit](Rect r) {
      const Career& c = client_.record.of(unit);
      const int level = levelOf(c);
      const Rect box{r.x, r.y + 1, r.w, 23};
      const bool on = mate_ == unit, pick = perksToPick(c) > 0;
      ui_.rect(box, on ? rgb(0x3c3422) : ui_.hover(box) ? ink::Hot : ink::Field);
      ui_.frame(box, on ? ink::Gold : ink::Edge);
      ui_.textIn({r.x + 5, r.y + 3, r.w - 60, 10}, nameOf(unit));
      ui_.textIn({r.x + r.w - 56, r.y + 3, 51, 10}, "Level " + std::to_string(level), ink::Gold, 1);
      const float from = xpForLevel(level), to = xpForLevel(level + 1);
      const Rect bar{r.x + 5, r.y + 16, 70, 3};
      ui_.rect(bar, rgb(0x0c1114));
      ui_.rect({bar.x, bar.y, bar.w * (level >= kTopLevel ? 1.f : clamp01((c.xp - from) / (to - from))), bar.h}, ink::Gold);
      if (pick) ui_.textIn({r.x + 80, r.y + 13, r.w - 85, 10}, "Pick a perk", ink::Good, 1);
      else if (!c.hurts.empty()) ui_.textIn({r.x + 80, r.y + 13, r.w - 85, 10}, c.hurts.size() > 1 ? "2 injuries" : "Injured", ink::Bad, 1);
      if (ui_.clicked(box)) { mate_ = unit; sideScroll_ = 0; }
    }});
  };
  {
    const Standing& s = client_.unitDefs().city.standing(client_.record.reputation);
    heading(rows, "The city's verdict");
    rows.push_back({24, [this, &s](Rect r) {
      const float rep = client_.record.reputation;
      const Color c = rep < 38 ? ink::Bad : rep < 60 ? ink::Gold : ink::Good;
      if (ui_.hover(r)) ui_.tip(s.text);
      ui_.textIn({r.x + 5, r.y + 2, r.w - 60, 10}, s.name, c);
      ui_.textIn({r.x + r.w - 76, r.y + 2, 71, 10}, std::to_string(client_.record.saved) + " saved", ink::Dim, 1);
      const Rect bar{r.x + 5, r.y + 15, r.w - 10, 4};
      ui_.rect(bar, rgb(0x0c1114));
      ui_.rect({bar.x, bar.y, bar.w * rep / 100, bar.h}, c);
    }});
  }
  heading(rows, "Going into battle");
  for (auto& id : next) person(id);
  note(rows, "Tick others on the Heroes page.");
  heading(rows, "Minions");
  for (auto& c : client_.unitDefs().team.crews) rows.push_back({16, [this, &c](Rect r) {
    const Rect b{r.x, r.y + 1, r.w, 14};
    const int left = c.won - client_.record.won;
    if (ui_.hover(b)) ui_.tip(c.text);
    if (ui_.button(b, left > 0 ? c.name + ": win " + std::to_string(left) + " more" : c.name, client_.record.crew == c.id, left <= 0)) { client_.record.crew = c.id; client_.recordChanged = true; }
  }});
  std::vector<std::string> rest;
  for (auto& [id, c] : client_.record.careers) if (std::find(next.begin(), next.end(), id) == next.end() && !nameOf(id).empty()) rest.push_back(id);
  if (!rest.empty()) { heading(rows, "Resting"); note(rows, "Those who rest heal twice as fast."); }
  for (auto& id : rest) person(id);
}

// One person, on the right.
void Creator::careerDetail(Rect r) {
  const std::string unit = mate_;
  const TeamRules& t = client_.unitDefs().team;
  const Career& c = client_.record.of(unit);
  const Hero* own = ownHero(unit);
  const UnitDef* d = client_.unitDefs().find(unit);
  const int level = levelOf(c);
  Rows rows;
  auto line = [&](const std::string& s, Color ink = ink::Text) { for (auto& l : Ui::wrap(s, 26)) rows.push_back({10, [this, l, ink](Rect b) { ui_.textIn(b, l, ink); }}); };
  line(nameOf(unit), ink::Gold);
  line("Level " + std::to_string(level) + (level < kTopLevel ? ", " + std::to_string(int(xpForLevel(level + 1) - c.xp + .99f)) + " to the next" : ", the highest"));
  line(std::to_string(c.battles) + " battles, " + std::to_string(c.takedowns) + " takedowns", ink::Dim);
  if (unit == "hero:") line("Save this hero to keep what they learn.", ink::Bad);

  if (const auto offer = perkOffer(t, unit, c); !offer.empty()) {
    heading(rows, "Pick a perk");
    for (size_t i = 0; i < offer.size(); i++) {
      const Perk* p = offer[i];
      const auto text = Ui::wrap(p->text, 24);
      rows.push_back({float(text.size()) * 9 + 15, [this, p, text, unit](Rect b) {
        const Rect box{b.x, b.y + 1, b.w, b.h - 2};
        ui_.rect(box, ui_.hover(box) ? rgb(0x4a3c18) : ink::Field); ui_.frame(box, ink::Gold);
        ui_.textIn({b.x + 5, b.y + 2, b.w - 8, 10}, p->name, ink::Gold);
        for (size_t k = 0; k < text.size(); k++) ui_.textIn({b.x + 5, b.y + 12 + float(k) * 9, b.w - 8, 9}, text[k]);
        if (ui_.clicked(box)) { client_.record.careers[unit].perks.push_back(p->id); client_.recordChanged = true; say(nameOf(unit) + " learned " + p->name + "."); }
      }});
    }
  }
  if (!c.hurts.empty()) {
    heading(rows, "Injuries");
    for (auto& h : c.hurts) {
      const nh::combat::DefId s = client_.combatData().statuses.find(h.id);
      line(s == nh::combat::kNone ? h.id : client_.combatData().statuses[s].name, ink::Bad);
      const auto w = t.wounds.find(h.id);
      line((w == t.wounds.end() ? "" : w->second.text + " ") + "Healed in " + std::to_string(h.battles) + (h.battles == 1 ? " win." : " wins."), ink::Dim);
    }
  }
  if (const Personality* p = t.personality(own ? own->personality : d ? d->personality : "")) { heading(rows, p->name); line(p->text, ink::Dim); }
  if (!c.perks.empty()) {
    heading(rows, "Perks");
    for (auto& id : c.perks) if (const Perk* p = t.perk(id)) rows.push_back({11, [this, p](Rect b) { if (ui_.hover(b)) ui_.tip(p->text); ui_.textIn(b, p->name); }});
  }
  std::vector<std::pair<std::string, int>> friends;
  for (auto& [key, n] : client_.record.together) {
    const size_t plus = key.find('+');
    const std::string a = key.substr(0, plus), b = plus == std::string::npos ? "" : key.substr(plus + 1), other = a == unit ? b : b == unit ? a : "";
    if (const int level = bondLevel(client_.record, a, b); level > 0 && !other.empty() && !nameOf(other).empty()) friends.push_back({nameOf(other), level});
  }
  std::stable_sort(friends.begin(), friends.end(), [](auto& a, auto& b) { return a.second > b.second; });
  if (!friends.empty()) {
    heading(rows, "Stronger together");
    for (auto& [who, n] : friends) line(who + ": " + bondName(n), n > 1 ? ink::Good : ink::Text);
  }
  ui_.column(r, sideScroll_, rows);
}

}  // namespace neo
