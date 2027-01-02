// Turns a battle on the map into one on the ground, and what came of it back again.
#include "campaign/brief.h"

namespace neo {

Briefing brief(const Campaign& c) {
  const Battle& b = c.s.battle;
  const District& d = c.rules.districts[size_t(b.at)];
  Briefing out;
  Skirmish& s = out.fight;
  const int them = b.defending() ? b.attacker : b.defender;
  const std::string who = b.kaiju ? "Old Brine" : them < 0 ? "whoever is left here" : c.nameOf(them);
  for (char ch : d.name) s.title += char(ch >= 'a' && ch <= 'z' ? ch - 32 : ch);
  s.objective = b.kaiju ? "Bring down Old Brine" : b.defending() ? "Hold " + d.name + " against " + who : "Take " + d.name + " from " + who;
  s.won = b.kaiju ? "Old Brine is beaten" : d.name + " is yours";
  s.lost = b.kaiju ? "Old Brine goes on." : d.name + " is lost for tonight.";
  for (int h : b.heroes) s.heroes.push_back(c.s.heroes[size_t(h)].unit);
  auto squads = [&](const std::vector<std::string>& from, std::vector<Skirmish::Squad>& to) { for (auto& id : from) { const Troop* t = c.rules.troop(id); to.push_back(t ? Skirmish::Squad{t->name, t->units} : Skirmish::Squad{}); } };
  squads(b.ours, s.ours); squads(b.theirs, s.theirs);
  s.defending = b.defending(); s.fort = b.fort; s.grade = b.grade;
  s.kaiju = b.kaiju ? c.s.kaiju.health : 0;
  // The same district is the same streets all campaign long.
  out.seed = 1 + (c.s.seed * 31u + uint32_t(b.at) * 977u) % 100000u;
  s.place = b.at * 5 + int(c.s.seed % 7);
  biomeFromName(d.map, out.map.biome);
  return out;
}

Result debrief(const SkirmishResult& r) {
  Result out;
  out.won = r.won; out.oursLeft = r.oursLeft; out.theirsLeft = r.theirsLeft; out.heroDown = r.heroDown;
  out.saved = r.saved; out.damage = r.damage; out.kaijuHealth = r.kaiju > 0 ? r.kaiju : 1;
  return out;
}

}  // namespace neo
