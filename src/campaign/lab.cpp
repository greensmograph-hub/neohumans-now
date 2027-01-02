// The laboratory: samples from the field, neohumans and creatures made from them, and creatures taken alive.
// The data is assets/data/lab.txt. Part of Campaign.
#include <algorithm>
#include "campaign/campaign.h"

namespace neo {
namespace {
template <class V, class T> bool holds(const V& v, const T& x) { return std::find(v.begin(), v.end(), x) != v.end(); }
const char* const kCollar = "+collared";
}  // namespace

const Sample* CampaignRules::sample(const std::string& id) const { for (auto& x : samples) if (x.id == id) return &x; return nullptr; }

bool readLab(const DataBlock& b, CampaignRules& r, std::vector<std::string>& errors) {
  auto known = [&](std::initializer_list<const char*> keys) { for (auto& kv : b.values) if (std::none_of(keys.begin(), keys.end(), [&](const char* k) { return kv.first == k; })) errors.push_back(b.where + ": unknown key '" + kv.first + "'"); };
  if (b.type == "sample") {
    known({"name", "text", "from", "chance", "source", "grows", "risk"});
    r.samples.push_back({b.id, b.str("name", b.id), b.str("text"), b.str("from"), b.str("source"), b.str("grows"), std::clamp(b.integer("chance", 50), 0, 100), std::clamp(b.integer("risk"), 0, 100)});
    return true;
  }
  if (b.type == "bench") {
    known({"wing", "funds", "sparks", "nights", "stability", "budget", "troop"});
    if (b.id == "rogue") { r.rogue = b.str("troop"); return true; }
    if (b.id != "neohuman" && b.id != "creature") { errors.push_back(b.where + ": a bench is neohuman, creature or rogue"); return true; }
    Bench& x = b.id == "neohuman" ? r.people_bench : r.creature_bench;
    x.wing = b.str("wing"); x.funds = b.num("funds"); x.sparks = b.num("sparks"); x.nights = std::max(1, b.integer("nights", 2)); x.stability = std::clamp(b.integer("stability", 80), 0, 100); x.budget = std::max(10, b.integer("budget", 100));
    return true;
  }
  return false;
}
// After everything is read: names that lead nowhere, and a collared giant for every threat.
void checkLab(CampaignRules& r, std::vector<std::string>& errors) {
  for (auto& x : r.samples) if (!x.grows.empty() && !r.troop(x.grows)) errors.push_back("sample " + x.id + ": there is no squad '" + x.grows + "'");
  for (auto& m : r.missions) if (!m.prey.empty() && !r.troop(m.prey)) errors.push_back("mission " + m.id + ": there is no squad '" + m.prey + "'");
  if (!r.rogue.empty() && !r.troop(r.rogue)) errors.push_back("bench rogue: there is no squad '" + r.rogue + "'");
  for (auto& t : r.threats) if (!r.troop("caged_" + t.id)) {
    Troop c;
    c.id = "caged_" + t.id; c.name = t.name; c.units = {t.unit}; c.cost = 0; c.strength = t.strength * .5f; c.upkeep = 5; c.needs = "lab"; c.champion = true;
    r.troops.push_back(std::move(c));
  }
}

// ------------------------------------------------------------------ looking
bool Campaign::labStands() const { const auto& w = house().wings; return !rules.people_bench.wing.empty() && holds(w, rules.people_bench.wing); }
int Campaign::sampleRoom() const { return 4 + int(has("store")); }
int Campaign::mostInMix() const { return 2 + int(has("mix")); }
int Campaign::sampleCount(const std::string& id) const { return int(std::count(s.samples.begin(), s.samples.end(), id)); }
bool Campaign::wild(const std::string& squad) const {
  const Troop* t = rules.troop(squad);
  return t && !t->units.empty() && std::all_of(t->units.begin(), t->units.end(), [](auto& u) { return u.rfind("beast:", 0) == 0; });
}
bool Campaign::collared(const std::string& squad) { return squad.find(kCollar) != std::string::npos; }
int Campaign::stability(const std::vector<std::string>& mix, bool creature, bool forced) const {
  int v = (creature ? rules.creature_bench : rules.people_bench).stability;
  for (auto& id : mix) if (const Sample* x = rules.sample(id)) v -= x->risk;
  v -= 8 * std::max(0, int(mix.size()) - 1) + (forced ? 10 : 0);
  return std::clamp(v + int(has("stable")), 10, 95);
}

// ------------------------------------------------------------------ the field
// Dice of its own, so that a campaign that never builds a laboratory goes exactly as it did before there was one.
static Rng labDice(const CampaignState& s, int salt) { return Rng(hash2(int(s.seed & 0xffffff), s.night * 97 + salt, 31)); }

void Campaign::gain(const std::string& from, int at) {
  if (!labStands()) return;
  Rng r = labDice(s, at * 13 + int(s.samples.size()) + int(from.size()) * 101);
  for (auto& x : rules.samples) {
    if (x.from != from || !r.chance(float(x.chance) / 100)) continue;
    if (int(s.samples.size()) >= sampleRoom()) { say("There was a sample of " + x.name + " to be had, and no room left to keep it.", 0, at); return; }
    s.samples.push_back(x.id);
    say("The lab has a new sample: " + x.name + ".", 1, at);
    return;
  }
}
bool Campaign::takeAlive(const std::string& squad, int at, bool giant) {
  const Troop* t = rules.troop(squad);
  const int home = homeOf(kPlayer);
  if (!t || home < 0 || has("collar") <= 0 || !t->villain.empty()) return false;
  Rng r = labDice(s, at * 7 + 1000 + int(squad.size()));
  if (!giant && !r.chance(.35f)) return false;
  const std::string base = squad.substr(0, squad.find('+')), caught = base + kCollar;
  const size_t had = std::count_if(s.districts.begin(), s.districts.end(), [&](auto& d) { return d.owner == kPlayer && d.squads.size() < size_t(kMostSquads); });
  if (!had) return false;
  station(kPlayer, home, {caught});
  say("Taken alive, and collared: " + t->name + ". It fights for you now.", 1, at);
  return true;
}
// What a battle that was won leaves behind: samples, and creatures that can be kept.
void Campaign::spoils(const Battle& b, std::vector<std::string>& beaten) {
  if (b.threat >= 0) {
    gain("giant", b.at); gain("giant", b.at);
    takeAlive("caged_" + rules.threats[size_t(b.threat)].id, b.at, true);
    return;
  }
  const int them = b.defending() ? b.attacker : b.defender;
  const People* p = them > 0 ? people(them) : nullptr;
  bool beasts = false, villain = false;
  for (size_t i = beaten.size(); i-- > 0;) {
    const Troop* t = rules.troop(beaten[i]);
    if (!t) continue;
    villain |= !t->villain.empty();
    if (!wild(beaten[i])) continue;
    beasts = true;
    if (takeAlive(beaten[i], b.at, t->champion)) beaten.erase(beaten.begin() + long(i));
  }
  if (villain) gain("villain", b.at);
  if (p) gain(p->id, b.at);
  else if (beasts) gain("beasts", b.at);
}

// ------------------------------------------------------------------ the bench
const char* Campaign::whyNotBrew(const std::vector<std::string>& mix, bool creature, bool forced) const {
  const Bench& b = creature ? rules.creature_bench : rules.people_bench;
  (void)forced;
  if (!labStands()) return "Your headquarters needs a Laboratory wing.";
  if (has(creature ? "vat" : "splice") <= 0) return creature ? "Research Growth Vats first." : "Research Reading Genes first.";
  if (s.vat.left > 0) return "The lab is busy.";
  if (mix.empty()) return "Pick a sample.";
  if (int(mix.size()) > (creature ? 1 : mostInMix())) return "Too many samples for one go.";
  for (auto& id : mix) {
    const Sample* x = rules.sample(id);
    if (!x || int(std::count(mix.begin(), mix.end(), id)) > sampleCount(id)) return "You do not have that sample.";
    if (creature && x->grows.empty()) return "Nothing grows from that.";
  }
  if (!creature && int(s.heroes.size() + s.subjects.size()) >= beds()) return "No locker left for another hero.";
  if (s.factions[kPlayer].funds + .01f < b.funds) return "Not enough funds.";
  if (s.factions[kPlayer].sparks + .01f < b.sparks) return "Not enough sparks.";
  return nullptr;
}
bool Campaign::brew(std::vector<std::string> mix, bool creature, bool forced) {   // its own copy: it may be the jars themselves
  if (s.phase != Phase::Orders || whyNotBrew(mix, creature, forced)) return false;
  const Bench& b = creature ? rules.creature_bench : rules.people_bench;
  s.factions[kPlayer].funds -= b.funds;
  s.factions[kPlayer].sparks -= b.sparks;
  for (auto& id : mix) s.samples.erase(std::find(s.samples.begin(), s.samples.end(), id));
  s.vat = {mix, b.nights, creature, forced && !creature};
  return true;
}
void Campaign::labNight() {
  Rng r = labDice(s, 5);
  const int home = homeOf(kPlayer);
  // What is being kept tries the door.
  const float loose = 1 / (1 + has("stable") / 5);
  for (size_t i = 0; i < s.districts.size(); i++) {
    DistrictState& d = s.districts[i];
    if (d.owner != kPlayer) continue;
    for (size_t q = 0; q < d.squads.size(); q++) {
      if (!collared(d.squads[q])) continue;
      const Troop* t = rules.troop(d.squads[q]);
      if (!t || !r.chance((t->strength >= 14 ? .04f : .015f) * loose)) continue;
      const std::string free = d.squads[q].substr(0, d.squads[q].find('+'));
      say(t->name + " has slipped its collar in " + rules.districts[i].name + "!", -1, int(i));
      d.squads.erase(d.squads.begin() + long(q));
      s.pending.push_back({kNobody, int(i), int(i), {free}, {}});
      break;
    }
  }
  if (s.vat.left <= 0 || --s.vat.left > 0) return;
  const Vat vat = s.vat;
  s.vat = {};
  if (home < 0) return;
  const int roll = r.range(0, 99), safe = stability(vat.samples, vat.creature, vat.forced);
  const int outcome = roll < safe ? 0 : roll < safe + (100 - safe) / 2 ? 1 : 2;
  if (vat.creature) {
    const Sample* x = vat.samples.empty() ? nullptr : rules.sample(vat.samples[0]);
    const Troop* t = x ? rules.troop(x->grows) : nullptr;
    if (!t) return;
    if (outcome == 2) {
      say("The tank broke. " + t->name + " is loose in " + rules.districts[size_t(home)].name + "!", -1, home);
      s.pending.push_back({kNobody, home, home, {t->id}, {}});
    } else {
      station(kPlayer, home, {t->id + kCollar});
      say(t->name + " is grown, collared and yours." + (outcome == 1 ? " It came out slow to wake, and the noise upset the neighbors." : ""), 1, home);
      if (outcome == 1) s.districts[size_t(home)].unrest = std::min(100, s.districts[size_t(home)].unrest + 15);
    }
    return;
  }
  if (vat.forced) {
    swing(Path::Rule, 1);
    s.districts[size_t(home)].unrest = std::min(100, s.districts[size_t(home)].unrest + 10);
  }
  if (outcome == 2) {
    say("The procedure went wrong. Somebody who was a person this morning has walked out through the wall.", -1, home);
    if (!rules.rogue.empty()) s.pending.push_back({kNobody, home, home, {rules.rogue}, {}});
    return;
  }
  s.subjects.push_back({vat.samples, int(hash2(int(s.seed & 0xffffff), s.night, 47) & 0xffffff), outcome == 1});
  say(outcome == 1 ? "A new neohuman has woken up, and not quite as planned. They need a few nights in bed." : "A new neohuman has woken up, and is asking for breakfast.", 1, home);
}
bool Campaign::adopt(size_t i, HeroState h) {
  const int home = homeOf(kPlayer);
  if (i >= s.subjects.size() || home < 0 || s.heroes.size() >= size_t(beds())) return false;
  for (auto& o : s.heroes) if (o.unit == h.unit) return false;
  h.at = home; h.task = Task::Guard; h.to = -1; h.bring = false; h.away = s.subjects[i].quirk ? 3 : 0;
  s.subjects.erase(s.subjects.begin() + long(i));
  s.heroes.push_back(std::move(h));
  return true;
}

// ------------------------------------------------------------------ giants to go after
const char* Campaign::whyNotHunt() const {
  if (!labStands() || has("collar") <= 0) return "Research Control Collars first.";
  for (auto& m : s.missions) if (const Mission* x = rules.mission(m.id); x && !x->prey.empty()) return "There is one to catch already.";
  if (huntNext().empty()) return "There is nothing big left out there.";
  if (s.factions[kPlayer].sparks < kHuntCost) return "Not enough sparks.";
  return nullptr;
}
std::string Campaign::huntNext() const {
  for (auto& m : rules.missions) if (!m.prey.empty() && !holds(s.beats, "caught " + m.id)) return m.id;
  return "";
}
bool Campaign::hunt() {
  if (s.phase != Phase::Orders || whyNotHunt()) return false;
  const Mission* m = rules.mission(huntNext());
  std::vector<int> where;
  for (size_t i = 0; i < s.districts.size(); i++) if (!s.districts[i].gone && !missionAt(int(i)) && threatAt(int(i)) < 0) where.push_back(int(i));
  if (!m || where.empty()) return false;
  Rng r = labDice(s, 9);
  const int at = where[size_t(r.range(0, int(where.size()) - 1))];
  s.factions[kPlayer].sparks -= kHuntCost;
  s.missions.push_back({m->id, at, s.night + m->nights - 1, {m->prey}});
  say(m->text + " It is in " + rules.districts[size_t(at)].name + ".", 0, at);
  return true;
}

}  // namespace neo
