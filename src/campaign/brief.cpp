// Turns a battle on the map into one on the ground, and what came of it back again.
#include "campaign/brief.h"
#include <algorithm>

namespace neo {

std::string builtBy(const Campaign& c, int district) {
  const District& d = c.rules.districts[size_t(district)];
  if (!d.habitat.empty()) return d.habitat;
  for (auto& f : c.rules.factions) if (f.home == d.id && !f.habitat.empty() && std::find(c.rules.cast.begin(), c.rules.cast.end(), f.id) != c.rules.cast.end()) return f.habitat;
  return "";
}

Briefing brief(const Campaign& c) {
  const Battle& b = c.s.battle;
  const District& d = c.rules.districts[size_t(b.at)];
  Briefing out;
  Skirmish& s = out.fight;
  const int them = b.defending() ? b.attacker : b.defender;
  const Threat* t = b.threat >= 0 ? &c.rules.threats[size_t(b.threat)] : nullptr;
  const std::string who = t ? t->name : them < 0 ? "whoever is left here" : c.nameOf(them);
  for (char ch : d.name) s.title += char(ch >= 'a' && ch <= 'z' ? ch - 32 : ch);
  s.objective = t ? "Bring down " + t->name : b.defending() ? "Hold " + d.name + " against " + who : "Take " + d.name + " from " + who;
  s.won = t ? t->name + " is beaten" : d.name + " is yours";
  s.lost = t ? t->name + " goes on." : d.name + " is lost for tonight.";
  for (int h : b.heroes) s.heroes.push_back(c.s.heroes[size_t(h)].unit);
  auto squads = [&](const std::vector<std::string>& from, std::vector<Skirmish::Squad>& to) { for (auto& id : from) { const Troop* t = c.rules.troop(id); to.push_back(t ? Skirmish::Squad{t->name, t->units} : Skirmish::Squad{}); } };
  squads(b.ours, s.ours); squads(b.theirs, s.theirs);
  s.defending = b.defending(); s.fort = b.fort; s.grade = b.grade;
  if (t) { s.brute = t->unit; s.bruteName = t->name; s.bruteHealth = c.s.threats[size_t(b.threat)].health; }
  // The same district is the same streets all campaign long.
  out.seed = 1 + (c.s.seed * 31u + uint32_t(b.at) * 977u) % 100000u;
  s.place = b.at * 5 + int(c.s.seed % 7);
  biomeFromName(d.map, out.map.biome);
  // Who built it shows for good; who merely holds it shows on top of what was there.
  const std::string built = builtBy(c, b.at), held = c.s.districts[size_t(b.at)].owner > 0 ? c.rules.factions[size_t(c.s.districts[size_t(b.at)].owner)].habitat : "";
  out.map.home = !built.empty(); out.map.habitat = out.map.home ? built : held;
  return out;
}

Result debrief(const SkirmishResult& r) {
  Result out;
  out.won = r.won; out.oursLeft = r.oursLeft; out.theirsLeft = r.theirsLeft; out.heroDown = r.heroDown;
  out.saved = r.saved; out.damage = r.damage; out.threatHealth = r.brute > 0 ? r.brute : 1;
  return out;
}

}  // namespace neo
