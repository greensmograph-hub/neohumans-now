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

// A people that changes the land does it slowly, and it stays for a while after they have gone.
std::string heldBy(const Campaign& c, int district) {
  const DistrictState& d = c.s.districts[size_t(district)];
  if (d.mark >= 2 && d.marker > 0) return c.rules.factions[size_t(d.marker)].habitat;
  const People* p = c.people(d.owner);
  return d.owner > 0 && !(p && p->spread > 0) ? c.rules.factions[size_t(d.owner)].habitat : "";
}

namespace {
// The streets as they are: the same ones all campaign long, with what was built and broken there.
void dress(const Campaign& c, int at, Briefing& out) {
  const DistrictState& d = c.s.districts[size_t(at)];
  Skirmish& s = out.fight;
  out.seed = 1 + (c.s.seed * 31u + uint32_t(at) * 977u) % 100000u;
  s.place = at * 5 + int(c.s.seed % 7);
  biomeFromName(c.rules.districts[size_t(at)].map, out.map.biome);
  for (auto& x : d.scars) s.scars.push_back({x.building, x.lost});
  s.ruin = d.damage;
  for (size_t k = 0; k < d.lots.size(); k++) {
    const Work* w = c.rules.work(d.lots[k]);
    s.lots.push_back({w ? w->shape : "lot", k < d.ground.size() ? d.ground[k] : -1});
  }
  if (at == c.home() && !s.lots.empty()) { s.lots[0].shape = "hq"; for (auto& w : c.house().wings) s.lots[0].shape += " " + w; }
  if (const Stand* x = c.standing()) s.feared = x->feared;
  // Who built it shows for good; who merely holds it shows on top of what was there.
  const std::string built = builtBy(c, at), held = heldBy(c, at);
  out.map.home = !built.empty(); out.map.habitat = out.map.home ? built : held;
}
}  // namespace

Briefing brief(const Campaign& c) {
  const Battle& b = c.s.battle;
  const District& d = c.rules.districts[size_t(b.at)];
  Briefing out;
  Skirmish& s = out.fight;
  const int them = b.defending() ? b.attacker : b.defender;
  const Threat* t = b.threat >= 0 ? &c.rules.threats[size_t(b.threat)] : nullptr;
  if (!t && them >= 0) s.maker = c.s.seed * 7919u + uint32_t(them) + 1;
  const std::string who = t ? t->name : b.attacker == kNobody ? c.unclaimed(b.theirs, false) : them < 0 ? "whoever is left here" : c.nameOf(them);
  for (char ch : d.name) s.title += char(ch >= 'a' && ch <= 'z' ? ch - 32 : ch);
  s.objective = t ? "Bring down " + t->name : b.defending() ? "Hold " + d.name + " against " + who : "Take " + d.name + " from " + who;
  s.won = t ? t->name + " is beaten" : d.name + " is yours";
  s.lost = t ? t->name + " goes on." : d.name + " is lost for tonight.";
  if (const Mission* m = b.mission.empty() ? nullptr : c.rules.mission(b.mission)) {
    s.title = m->title; s.objective = "Stop " + who + " in " + d.name; s.won = m->good; s.lost = m->bad;
  }
  for (int h : b.heroes) s.heroes.push_back(c.s.heroes[size_t(h)].unit);
  auto squads = [&](const std::vector<std::string>& from, std::vector<Skirmish::Squad>& to) { for (auto& id : from) { const Troop* t = c.rules.troop(id); to.push_back(t ? Skirmish::Squad{t->name, t->units, t->grade + (&from == &b.ours ? int(c.has("drill")) : 0)} : Skirmish::Squad{}); } };
  squads(b.ours, s.ours); squads(b.theirs, s.theirs);
  s.defending = b.defending(); s.fort = b.fort; s.grade = b.grade;
  if (t) { s.brute = t->unit; s.bruteName = t->name; s.bruteHealth = c.s.threats[size_t(b.threat)].health; }
  dress(c, b.at, out);
  return out;
}

Result debrief(const SkirmishResult& r) {
  Result out;
  out.won = r.won; out.oursLeft = r.oursLeft; out.theirsLeft = r.theirsLeft; out.heroDown = r.heroDown;
  out.saved = r.saved; out.damage = r.damage; out.threatHealth = r.brute > 0 ? r.brute : 1;
  out.fought = true;
  for (auto& [i, lost] : r.scars) out.scars.push_back({i, lost});
  return out;
}

Briefing briefRebuild(const Campaign& c, int at) {
  Briefing out;
  dress(c, at, out);
  Skirmish& s = out.fight;
  const DistrictState& d = c.s.districts[size_t(at)];
  const std::string& place = c.rules.districts[size_t(at)].name;
  s.rebuild = s.defending = true;   // they start in the middle of it
  for (char ch : place) s.title += char(ch >= 'a' && ch <= 'z' ? ch - 32 : ch);
  s.objective = "Rebuild " + place;
  s.won = place + " is standing again"; s.lost = "They drove you off the building site.";
  for (int h : c.crewAt(at)) s.heroes.push_back(c.s.heroes[size_t(h)].unit);
  auto squads = [&](const std::vector<std::string>& from, size_t most, std::vector<Skirmish::Squad>& to) { for (auto& id : from) if (const Troop* t = c.rules.troop(id); t && to.size() < most) to.push_back({t->name, t->units}); };
  squads(d.squads, 2, s.ours);
  squads(std::vector<std::string>(size_t(d.crews), "work_crew"), 5, s.ours);
  squads(c.raid(at), 4, s.theirs);
  s.raised = float(d.raised) / 100;
  s.grade = std::max(0, c.s.night / 5 - 1 + c.s.daring);
  if (at == c.home()) if (const Wing* w = c.rules.wing(c.house().wing); w && d.plan.empty()) { s.going = s.lots[0].shape + " " + w->id; s.goingName = w->name; }
  if (const Work* w = c.rules.work(d.plan)) { s.going = w->shape; s.goingName = w->name; s.goingLot = d.lot; }
  if (s.going.empty() && c.freeLot(at) >= 0) for (auto& w : c.rules.works) { const char* no = c.whyNot(w, at); s.offers.push_back({w.id, w.name, w.text, pathId(w.path), w.shape, no ? no : "", w.cost, c.answers(w, at)}); }
  return out;
}

Rebuilt debriefRebuild(const SkirmishResult& r) {
  Rebuilt out;
  for (auto& [i, lost] : r.scars) out.scars.push_back({i, lost});
  out.mended = r.mended; out.raised = r.raised; out.chosen = r.chosen; out.lot = r.lot; out.heroDown = r.heroDown; out.saved = r.saved; out.held = r.won;
  return out;
}

}  // namespace neo
