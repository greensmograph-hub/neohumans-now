// A night of the campaign: who goes where, who meets whom, and what the morning brings.
#include <algorithm>
#include <cmath>
#include <set>
#include "campaign/campaign.h"

namespace neo {
namespace {
template <class V, class T> bool holds(const V& v, const T& x) { return std::find(v.begin(), v.end(), x) != v.end(); }
// Two dice, as in Dominions: a six counts five and is thrown again, so that anything can happen, rarely.
int drn(Rng& r) { int n = 0; for (int i = 0; i < 2; i++) for (int d = r.range(1, 6);; d = r.range(1, 6)) { if (d < 6) { n += d; break; } n += 5; } return n; }
float luck(Rng& r) { return std::clamp(1 + float(drn(r) - 7) * .05f, .7f, 1.8f); }
std::string plural(int n, const std::string& one) { return std::to_string(n) + " " + one + (n == 1 ? "" : "s"); }
}  // namespace

// ------------------------------------------------------------------ looking
bool Campaign::counts(int at) const {
  const DistrictState& d = s.districts[size_t(at)];
  if (d.owner == kPlayer && standing() && standing()->control) return !rules.districts[size_t(at)].landmark.empty() && d.unrest <= 35 && d.squads.size() >= 2;
  return !rules.districts[size_t(at)].landmark.empty() && d.owner >= 0 && d.believer == d.owner && d.influence >= kBelieves;
}
int Campaign::landmarks(int f) const { int n = 0; for (size_t i = 0; i < s.districts.size(); i++) n += s.districts[i].owner == f && counts(int(i)); return n; }
int Campaign::districtsOf(int f) const { int n = 0; for (auto& d : s.districts) n += d.owner == f; return n; }

float Campaign::has(const std::string& what) const {
  float v = 0;
  for (auto& id : s.done) if (const Project* p = rules.project(id)) for (auto& [k, n] : p->effects) if (k == what) v += n;
  if (const Way* w = way()) for (auto& [k, n] : w->effects) if (k == what) v += n;
  v += built(what);
  for (auto& d : s.districts) if (d.owner == kPlayer && d.found) if (const Site* x = rules.site(d.site)) for (auto& [k, n] : x->effects) if (k == what) v += n;
  return v;
}

float Campaign::incomeOf(int at) const {
  const DistrictState& d = s.districts[size_t(at)];
  const float people = d.believer == kNobody || d.owner == kNobody ? 0 : d.believer == d.owner ? .03f : -.03f;
  return float(crewWork(at, Job::Earn)) * 2 * (1 - float(d.unrest) / 100) + rules.districts[size_t(at)].income * (1 - float(d.unrest) / 100) * (1 + people * float(d.influence)) * (d.owner < 0 ? 1 : rules.factions[size_t(d.owner)].greed) * wear(at) * yield(at);
}
float Campaign::income(int f) const {
  float v = f == kPlayer ? has("funds") : f > 0 ? built("funds", f) : 0;
  const float more = f == kPlayer ? supply() : people(f) ? people(f)->upkeep : 1;
  for (size_t i = 0; i < s.districts.size(); i++) if (s.districts[i].owner == f) v += incomeOf(int(i)) - upkeepOf(s.districts[i].squads) * more;
  return v - upkeep(f);
}
float Campaign::sparksPerNight(int f) const {
  float v = f == kPlayer ? has("sparks") : f > 0 ? built("sparks", f) : 0;
  for (size_t i = 0; i < s.districts.size(); i++) if (s.districts[i].owner == f) v += rules.districts[i].sparks;
  return v;
}
float Campaign::workPerNight() const { return 2 + has("work") + std::floor(float(districtsOf(kPlayer)) / 3); }

float Campaign::strength(const std::vector<std::string>& squads, int f, int at) const {
  float v = 0;
  for (auto& id : squads) if (const Troop* t = rules.troop(id)) v += t->strength;
  if (f >= 0) v *= rules.factions[size_t(f)].grit * nature(f, at);
  if (f == kPlayer) v *= 1 + (has("strength") + 6 * has("drill")) / 100;
  if (at >= 0) { const DistrictState& d = s.districts[size_t(at)]; if (d.believer != kNobody) v *= 1 + (d.believer == f ? .03f : f == kNobody ? 0 : -.015f) * float(d.influence); }
  return v;
}

std::pair<float, float> Campaign::sides(const Battle& b) const {
  const int them = b.threat >= 0 ? kNobody : b.defending() ? b.attacker : b.defender;
  float ours = strength(b.ours, kPlayer, b.at), theirs = b.threat >= 0 ? threatStrength(b.threat) : strength(b.theirs, them, b.at);
  for (int h : b.heroes) ours += heroStrength(s.heroes[size_t(h)]);
  float& walls = b.defending() ? ours : theirs;
  if (b.threat < 0) walls = walls * (1 + .15f * float(b.fort)) + 3 * float(b.fort);
  return {ours, theirs};
}
float Campaign::odds(const Battle& b) const {
  const auto [ours, theirs] = sides(b);
  if (theirs <= 0) return 1;
  if (ours <= 0) return 0;
  Rng r(77);
  int n = 0;
  for (int i = 0; i < 300; i++) { const float a = ours * luck(r), c = theirs * luck(r); n += a > c; }
  return float(n) / 300;
}

bool Campaign::visible(int at) const {
  if (s.scan > 0 || s.districts[size_t(at)].owner == kPlayer) return true;
  std::vector<int> far(s.districts.size(), 99), todo;
  auto start = [&](int i) { if (far[size_t(i)]) { far[size_t(i)] = 0; todo.push_back(i); } };
  for (size_t i = 0; i < s.districts.size(); i++) if (s.districts[i].owner == kPlayer) start(int(i));
  for (auto& h : s.heroes) start(h.at);
  const int see = 1 + int(has("scout"));
  for (size_t k = 0; k < todo.size(); k++) for (int n : rules.links[size_t(todo[k])]) if (far[size_t(n)] == 99) { far[size_t(n)] = far[size_t(todo[k])] + 1; todo.push_back(n); }
  return far[size_t(at)] <= see;
}
void Campaign::look() {
  for (size_t i = 0; i < s.districts.size(); i++) if (visible(int(i))) { DistrictState& d = s.districts[i]; d.seen = s.night; d.remembered = d.squads; d.rememberedOwner = d.owner; }
}

Battle Campaign::preview(int to, const std::vector<int>& heroes, const std::string& job) const {
  Battle b;
  const DistrictState& d = s.districts[size_t(to)];
  b.at = to; b.defender = d.rememberedOwner; b.theirs = d.remembered; b.fort = walls(to); b.heroes = heroes;
  b.threat = threatAt(to);
  if (const MissionState* m = job.empty() ? nullptr : missionAt(to)) { b.mission = m->id; b.defender = m->squads.empty() ? kNobody : rules.faction(rules.troop(m->squads[0])->faction); b.theirs = m->squads; b.fort = 0; b.threat = -1; return b; }
  if (d.owner == kPlayer && b.threat < 0) { b.attacker = kNobody; b.theirs.clear(); b.ours = d.squads; }
  return b;
}

int Campaign::homeOf(int f) const {
  const int home = rules.district(rules.factions[size_t(f)].home);
  if (home >= 0 && s.districts[size_t(home)].owner == f) return home;
  int best = -1;
  for (size_t i = 0; i < s.districts.size(); i++) if (s.districts[i].owner == f && (best < 0 || s.districts[i].influence > s.districts[size_t(best)].influence)) best = int(i);
  return best;
}

// ------------------------------------------------------------------ the beginning
void Campaign::begin(uint32_t seed, int rivals, int daring, const std::vector<HeroState>& team, float moreSparks, const std::string& how, const std::string& preset, const Side& side) {
  std::vector<std::string> wrong;
  if (!rules.made.empty()) rules = withMade(rules, {}, wrong);   // those of the last campaign go first
  rules = castRules(rules, seed, rivals, wrong, preset, side);
  s = {};
  s.seed = seed; s.dice = seed; s.daring = std::clamp(daring, 0, 2);
  s.way = rules.way(how) ? how : "";
  const int nf = int(rules.factions.size());
  s.rivals = rivals;
  s.districts.resize(rules.districts.size());
  s.factions.resize(rules.factions.size());
  Rng r = roll();
  std::vector<int> who;
  for (int i = 1; i < nf; i++) if (holds(rules.cast, rules.factions[size_t(i)].id)) who.push_back(i);
  std::vector<std::string> sites;
  for (auto& x : rules.sites) sites.push_back(x.id);
  for (size_t i = 0; i < s.districts.size(); i++) {
    DistrictState& d = s.districts[i];
    std::string guards = rules.districts[i].guards;
    for (size_t at = 0, c; at <= guards.size(); at = c + 1) { c = std::min(guards.find(',', at), guards.size()); if (const std::string g = trim(guards.substr(at, c - at)); !g.empty()) d.squads.push_back(g); }
    d.unrest = r.range(10, 30);
    d.lots.assign(1 + hash2(int(i), int(seed % 1000000u), 21) % 2, "");
  }
  // Each hidden place is somewhere, once. Which districts have one changes from campaign to campaign.
  std::vector<int> spots;
  for (size_t i = 0; i < s.districts.size(); i++) spots.push_back(int(i));
  for (auto& x : sites) if (!spots.empty()) { const int k = r.range(0, int(spots.size()) - 1); s.districts[size_t(spots[size_t(k)])].site = x; spots.erase(spots.begin() + k); }
  auto settle = [&](int f) {
    FactionState& me = s.factions[size_t(f)];
    me.in = true;
    me.funds = f == kPlayer ? 30.f - 5 * float(s.daring) + rules.funds : 28.f + 12 * float(s.daring);
    me.sparks = f == kPlayer ? 6.f + rules.sparks + moreSparks : 0;
    std::string first;
    for (auto& t : rules.troops) if (first.empty() && t.faction == rules.factions[size_t(f)].id && t.needs.empty() && t.from <= 1 && !t.champion) first = t.id;
    DistrictState& d = s.districts[size_t(rules.district(rules.factions[size_t(f)].home))];
    d.owner = d.believer = f; d.influence = 7; d.unrest = 0; d.fort = 1;
    d.squads.assign(f == kPlayer ? 2 : 3, first);
    d.crews = 1;
    for (auto& t : rules.troops) if (t.queen && t.faction == rules.factions[size_t(f)].id) { d.squads.insert(d.squads.begin(), t.id); me.champions.push_back(t.id); }
    if (const Way* w = f == kPlayer ? way() : nullptr) { d.squads = w->squads; d.crews = w->crews; me.funds += w->funds; s.done = w->done; }
  };
  settle(kPlayer);
  for (int f : who) settle(f);
  s.heroes = team;
  if (const size_t most = size_t(beds()); s.heroes.size() > most) s.heroes.resize(most);
  for (auto& h : s.heroes) { h.at = homeOf(kPlayer); h.task = Task::Guard; h.to = -1; h.away = 0; }
  for (auto& t : rules.threats) { ThreatState x; x.night = t.from; s.threats.push_back(x); }
  s.chains.resize(rules.chainsIn.size());
  for (size_t c = 0; c < s.chains.size(); c++) { s.chains[c].since = 1; for (auto& g : rules.chainsIn[c].gangs) s.factions[size_t(rules.faction(g))].chain = int(c); }
  say(rules.text);
  // What they have heard of the player: nothing much, and the same news sounds different to everybody.
  for (int f : who) if (const Path p = rules.factions[size_t(f)].belief; p != Path::None) s.factions[size_t(f)].house.sway[size_t(p)] = 3;   // they know what they stand for
  for (int f : who) s.factions[size_t(f)].regard = rules.factions[size_t(f)].role.empty() ? -20 : r.range(-5.f, 10.f);
  // The first issue is about whoever is on the streets.
  for (int f : who) if (rules.factions[size_t(f)].street) { issue(escaping() ? "opening_doom" : rules.chains ? "opening" : "opening_free", wordsFor(-1, f, homeOf(f)), f); break; }
  if (escaping()) for (size_t i = 0; i < s.districts.size(); i++) s.districts[i].souls = rules.districts[i].income;   // roughly one unit of people for each of income
  look();
}

// ------------------------------------------------------------------ the player's turn
std::vector<int> Campaign::reach(int hero) const {
  const HeroState& h = s.heroes[size_t(hero)];
  std::set<int> out;
  std::vector<int> todo{h.at};   // through your own districts there is no end to it
  for (size_t k = 0; k < todo.size(); k++) for (int n : rules.links[size_t(todo[k])]) if (s.districts[size_t(n)].owner == kPlayer && !holds(todo, n)) todo.push_back(n);
  if (s.districts[size_t(h.at)].owner == kPlayer) out.insert(todo.begin(), todo.end());
  for (int n : rules.links[size_t(h.at)]) { out.insert(n); if (h.quick || has("reach") > 0) for (int m : rules.links[size_t(n)]) out.insert(m); }
  out.erase(h.at);
  return {out.begin(), out.end()};
}
bool Campaign::setTask(int hero, Task t, int to) {
  if (s.phase != Phase::Orders || hero < 0 || hero >= int(s.heroes.size())) return false;
  HeroState& h = s.heroes[size_t(hero)];
  if (h.away > 0) return false;
  if (t == Task::Mission) {
    if (!missionAt(to) || std::count_if(s.heroes.begin(), s.heroes.end(), [&](auto& o) { return &o != &h && o.task == t && o.to == to; }) >= kHeroesPerBattle) return false;
    h.task = t; h.to = to; h.bring = false;
    return true;
  }
  if (t == Task::Move && !holds(reach(hero), to)) return false;
  // In somebody else's district there is always something to find out.
  if (t == Task::Search && s.districts[size_t(h.at)].found && s.districts[size_t(h.at)].owner <= kPlayer) return false;
  if (t == Task::Rebuild && (s.districts[size_t(h.at)].owner != kPlayer || (!s.districts[size_t(h.at)].damage && !building(h.at)))) return false;
  h.task = t; h.to = t == Task::Move ? to : -1;
  if (t != Task::Move) h.bring = false;
  return true;
}

const char* Campaign::whyNot(const Troop& t, int at) const {
  const DistrictState& d = s.districts[size_t(at)];
  if (t.faction != rules.factions[kPlayer].id) return "Not yours to call.";
  if (!t.needs.empty() && !holds(s.done, t.needs)) return t.needs == "captives" ? "Only from a technoprison." : t.needs == "lab" ? "Only from the laboratory." : "Needs a project first.";
  if (d.owner != kPlayer) return "Only in your own districts.";
  if (d.squads.size() >= size_t(kMostSquads)) return "No room for more here.";
  if (d.unrest > 60) return "Too much unrest here.";
  if (s.factions[kPlayer].funds + .01f < t.cost * (1 - has("thrift") / 100)) return "Not enough funds.";
  return nullptr;
}
bool Campaign::hire(const std::string& id, int at) {
  const Troop* t = rules.troop(id);
  if (!t || s.phase != Phase::Orders || whyNot(*t, at)) return false;
  s.factions[kPlayer].funds -= t->cost * (1 - has("thrift") / 100);
  s.districts[size_t(at)].squads.push_back(id);
  look();
  return true;
}
bool Campaign::dismiss(int at, size_t squad) {
  DistrictState& d = s.districts[size_t(at)];
  if (s.phase != Phase::Orders || d.owner != kPlayer || squad >= d.squads.size()) return false;
  auto to = bound(at);
  d.squads.erase(d.squads.begin() + long(squad)); to.erase(to.begin() + long(squad));
  arrange(at, to);
  look();
  return true;
}
const char* Campaign::whyNotFort(int at) const {
  const DistrictState& d = s.districts[size_t(at)];
  if (d.owner != kPlayer) return "Only in your own districts.";
  if (d.fort >= kMostFort) return "As strong as it gets.";
  if (s.factions[kPlayer].funds < fortCost(at)) return "Not enough funds.";
  return nullptr;
}
bool Campaign::fortify(int at) {
  if (s.phase != Phase::Orders || whyNotFort(at)) return false;
  s.factions[kPlayer].funds -= fortCost(at);
  s.districts[size_t(at)].fort++;
  return true;
}
bool Campaign::recruit(HeroState h) {
  const int home = homeOf(kPlayer);
  if (s.phase != Phase::Orders || home < 0 || s.heroes.size() >= size_t(beds()) || s.factions[kPlayer].sparks < recruitCost()) return false;
  for (auto& o : s.heroes) if (o.unit == h.unit) return false;
  s.factions[kPlayer].sparks -= recruitCost();
  h.at = home; h.task = Task::Guard; h.to = -1; h.away = 0; h.bring = false;
  s.heroes.push_back(h);
  return true;
}
bool Campaign::canStudy(const Project& p) const {
  if (holds(s.done, p.id) || !whyNotStudy(p).empty()) return false;
  return std::all_of(rules.projects.begin(), rules.projects.end(), [&](const Project& o) { return o.school != p.school || o.level >= p.level || holds(s.done, o.id); });
}
bool Campaign::study(const std::string& id) {
  const Project* p = rules.project(id);
  if (!p || s.phase != Phase::Orders || !canStudy(*p)) return false;
  s.project = id;   // what has been worked out already carries over
  return true;
}
const char* Campaign::whyNot(const Operation& o, int at) const {
  if (!o.needs.empty() && !holds(s.done, o.needs)) return "Needs a project first.";
  if (holds(s.spent, o.id)) return "Once a night.";
  if (s.factions[kPlayer].sparks < o.cost) return "Not enough sparks.";
  if (o.at.empty()) return nullptr;
  if (at < 0) return "Pick a district on the map.";
  const DistrictState& d = s.districts[size_t(at)];
  if (o.at == "own" && d.owner != kPlayer) return "Only in your own districts.";
  if (o.at == "rival" && (d.owner <= kPlayer || !visible(at))) return "Only in a rival's district you can see.";
  for (auto& [k, v] : o.effects) if (k == "fort" && d.fort >= kMostFort) return "As strong as it gets."; else if (k.rfind("troop:", 0) == 0 && d.squads.size() >= size_t(kMostSquads)) return "No room for more here.";
  return nullptr;
}
bool Campaign::operate(const std::string& id, int at) {
  const Operation* o = rules.operation(id);
  if (!o || s.phase != Phase::Orders || whyNot(*o, at)) return false;
  s.factions[kPlayer].sparks -= o->cost;
  s.spent.push_back(id);
  use(o->effects, o->at.empty() ? -1 : at);
  look();
  return true;
}
float Campaign::truceCost(int f) const { return 15 + 5 * float(districtsOf(f)); }
const char* Campaign::whyNoTruce(int f) const {
  const FactionState& x = s.factions[size_t(f)];
  if (f <= kPlayer || !x.in) return "They are out of it.";
  if (x.truce > 0) return "You have one already.";
  if (x.grudge > 0) return "They have not forgotten the last time.";
  if (x.known && x.chain >= 0) return "They take their orders from somebody else.";
  if (house().path == "rule") return "Nobody shakes hands with a tyrant.";
  if (rules.preset.takeover && landmarks(f) >= rules.takeover - 2) return "They think they are winning.";
  if (s.factions[kPlayer].funds < truceCost(f)) return "Not enough funds.";
  return nullptr;
}
bool Campaign::makeTruce(int f) {
  if (s.phase != Phase::Orders || whyNoTruce(f)) return false;
  s.factions[kPlayer].funds -= truceCost(f);
  s.factions[size_t(f)].truce = 5;
  mind(f, 8);
  return true;
}

void Campaign::use(const std::vector<Effect>& effects, int at) {
  FactionState& me = s.factions[kPlayer];
  DistrictState* d = at >= 0 ? &s.districts[size_t(at)] : nullptr;
  for (auto& [k, v] : effects) {
    const int n = int(std::lround(v));
    if (k == "funds") me.funds = std::max(0.f, me.funds + v);
    else if (k == "sparks") me.sparks = std::max(0.f, me.sparks + v);
    else if (k == "work") s.work = std::max(0.f, s.work + v);
    else if (k == "lend" || k == "lendhero" || k == "sell" || k == "clues" || k == "strike" || k == "sabotage" || k.rfind("regard:", 0) == 0 || k.rfind("duel:", 0) == 0) special({k, v}, -1);
    else if (pathFrom(k) != Path::None) swing(pathFrom(k), n);
    else if (k == "scan") s.scan = std::max(s.scan, n);
    else if (k == "heal") { for (auto& h : s.heroes) h.away = 0; }
    else if (k == "influence_all" || k == "unrest_all") {
      for (size_t i = 0; i < s.districts.size(); i++) if (s.districts[i].owner == kPlayer) { if (k[0] == 'u') s.districts[i].unrest = std::clamp(s.districts[i].unrest + n, 0, 100); else push(int(i), kPlayer, n); }
    } else if (k.rfind("troop:", 0) == 0) {
      const int where = d ? at : homeOf(kPlayer);
      if (where >= 0) station(kPlayer, where, std::vector<std::string>(size_t(std::max(0, n)), k.substr(6)));
    } else if (!d) continue;
    else if (k == "influence") push(at, kPlayer, n);
    else if (k == "unrest") d->unrest = std::clamp(d->unrest + n, 0, 100);
    else if (k == "repair") hurt(at, -n);
    else if (k == "fort") d->fort = std::min(kMostFort, d->fort + n);
    else if (k == "asleep") { if (d->owner > kPlayer) s.factions[size_t(d->owner)].asleep = std::max(s.factions[size_t(d->owner)].asleep, n); }
    else if (k == "rout") for (int i = 0; i < n && !d->squads.empty(); i++) {   // the weakest go first, and a champion never
      auto weakest = d->squads.end();
      for (auto q = d->squads.begin(); q != d->squads.end(); ++q) if (const Troop* t = rules.troop(*q); t && !t->champion && (weakest == d->squads.end() || t->strength < rules.troop(*weakest)->strength)) weakest = q;
      if (weakest != d->squads.end()) d->squads.erase(weakest);
    }
  }
}
void Campaign::answer(size_t choice) {
  for (auto& h : rules.happenings) if (h.id == s.happening) { use(h.choices[std::min(choice, h.choices.size() - 1)].effects, -1); s.told.push_back(h.id); break; }
  s.happening.clear();
  look();
}

// ------------------------------------------------------------------ the night
void Campaign::push(int at, int f, int times) {
  if (f < 0) return;
  DistrictState& d = s.districts[size_t(at)];
  if (d.gone) return;
  for (; times < 0; times++) if (d.believer == f && d.influence > 0 && --d.influence == 0) d.believer = kNobody;
  for (; times > 0; times--) {
    if (d.believer == f) d.influence = std::min(kMostInfluence, d.influence + 1);
    else if (d.influence > 0) { if (--d.influence == 0) d.believer = kNobody; }
    else { d.believer = f; d.influence = 1; }
  }
}
void Campaign::sendHome(HeroState& h, int nights) {
  h.away = std::max(1, nights + 1 - int(has("recover")));   // tonight counts as the first
  if (const int home = homeOf(kPlayer); home >= 0) h.at = home;
  h.task = Task::Guard; h.to = -1; h.bring = false;
}
void Campaign::station(int f, int at, const std::vector<std::string>& squads) {
  for (auto& q : squads) {
    int where = s.districts[size_t(at)].owner == f && s.districts[size_t(at)].squads.size() < size_t(kMostSquads) ? at : -1;
    for (int n : rules.links[size_t(at)]) if (where < 0 && s.districts[size_t(n)].owner == f && s.districts[size_t(n)].squads.size() < size_t(kMostSquads)) where = n;
    for (size_t n = 0; n < s.districts.size(); n++) if (where < 0 && s.districts[n].owner == f && s.districts[n].squads.size() < size_t(kMostSquads)) where = int(n);
    if (where >= 0) s.districts[size_t(where)].squads.push_back(q);
  }
}
void Campaign::take(int at, int f, std::vector<std::string> squads) {
  DistrictState& d = s.districts[size_t(at)];
  if (d.owner >= 0 && d.fort > 0) d.fort--;
  if (d.owner != f) d.crews /= 2;   // half of the workers stay and work for whoever it is now
  d.owner = f;
  d.squads.clear();
  d.unrest = std::max(d.unrest, 35);
  station(f, at, squads);
  push(at, f, 1);
}
std::vector<std::string> Campaign::left(const std::vector<std::string>& squads, const std::vector<bool>& alive, int f, Rng& r) {
  std::vector<std::string> up, back;
  for (size_t i = 0; i < squads.size(); i++) {
    const Troop* t = rules.troop(squads[i]);
    if (i < alive.size() && alive[i]) up.push_back(squads[i]);
    else if (t && !t->villain.empty() && f != kPlayer) back.push_back(squads[i]);   // only your heroes can finish those, see beaten()
    else if (const int whose = t && t->champion ? rules.faction(t->faction) : -1; whose > kPlayer && !rules.factions[size_t(whose)].role.empty() && s.factions[size_t(whose)].in && homeOf(whose) >= 0) {   // heroes get hurt, and get up again
      if (whose == f) back.push_back(squads[i]); else station(whose, homeOf(whose), {squads[i]});
    } else if (t && t->champion) say(t->name + " is finished. Everybody sleeps a little better.", f == kPlayer ? -1 : 1);
    else if (f > 0 && rules.factions[size_t(f)].mend > 0 && r.chance(rules.factions[size_t(f)].mend)) back.push_back(squads[i]);
  }
  if (const int home = f >= 0 && !back.empty() ? homeOf(f) : -1; home >= 0) station(f, home, back);   // without a home a villain is found again by unfold()
  return up;
}

bool Campaign::fromHere(int i) const { const HeroState& h = s.heroes[size_t(i)]; return h.away <= 0; }

void Campaign::planHeroes() {
  // Everybody bound for the same place arrives together. Yours go first: they know the streets.
  std::vector<Attack> mine, squads = takeMarches();
  for (size_t i = 0; i < s.heroes.size(); i++) {
    HeroState& h = s.heroes[i];
    if (h.task != Task::Move || h.away > 0 || h.to < 0) continue;
    auto a = std::find_if(mine.begin(), mine.end(), [&](const Attack& x) { return x.to == h.to && int(x.heroes.size()) < kHeroesPerBattle; });
    if (a == mine.end()) { mine.push_back({kPlayer, h.at, h.to, {}, {}}); a = mine.end() - 1; }
    a->heroes.push_back(int(i));
    DistrictState& d = s.districts[size_t(h.at)];
    if (h.bring && d.owner == kPlayer) {   // up to four squads behind each, the best first
      std::stable_sort(d.squads.begin(), d.squads.end(), [&](auto& p, auto& q) { return rules.troop(p)->strength > rules.troop(q)->strength; });
      while (!d.squads.empty() && a->squads.size() < std::min(size_t(kMostSquads), a->heroes.size() * 4)) { a->squads.push_back(d.squads.front()); d.squads.erase(d.squads.begin()); }
    }
  }
  join(mine, std::move(squads));
  for (size_t i = 0; i < s.heroes.size(); i++) if (HeroState& h = s.heroes[i]; h.task == Task::Mission) {
    h.task = Task::Guard;
    const int at = h.to;
    h.to = -1;
    const MissionState* m = h.away > 0 || at < 0 ? nullptr : missionAt(at);
    if (!m) continue;
    auto a = std::find_if(mine.begin(), mine.end(), [&](const Attack& x) { return x.mission == m->id; });
    if (a == mine.end()) { mine.push_back({kPlayer, -1, at, {}, {}}); mine.back().mission = m->id; a = mine.end() - 1; }
    if (int(a->heroes.size()) < kHeroesPerBattle) a->heroes.push_back(int(i));
  }
  s.pending.insert(s.pending.begin(), mine.begin(), mine.end());
}

void Campaign::planRivals(Rng& r) {
  std::vector<int> order;
  for (int f = 1; f < int(s.factions.size()); f++) if (s.factions[size_t(f)].in) order.push_back(f);
  for (size_t i = order.size(); i > 1; i--) std::swap(order[i - 1], order[size_t(r.range(0, int(i) - 1))]);
  int bold = s.night < 3 ? 0 : 1 + (s.night > 6 && s.daring > 0 && r.chance(.6f)) + (s.night > 6 && s.daring > 1 && r.chance(.7f));   // attacks the player has to face in one night
  // What a place would take to hold against them, counting heroes less than they are worth.
  auto guard = [&](int at, int f) {
    const DistrictState& d = s.districts[size_t(at)];
    float v = strength(d.squads, d.owner, at);
    if (d.owner == kPlayer) for (auto& h : s.heroes) if (h.at == at && !h.away && h.task != Task::Move) v += heroStrength(h) * .6f;
    (void)f;
    return v * (1 + .15f * float(d.fort)) + 3 * float(d.fort);
  };
  auto exposed = [&](int at, int f) { float v = 0; for (int n : rules.links[size_t(at)]) { const DistrictState& d = s.districts[size_t(n)]; if (d.owner != f && !allied(d.owner, f)) v += d.owner == kNobody ? 1 : 3 + strength(d.squads, d.owner, -1) * .2f; } return v; };
  for (int f : order) {
    FactionState& me = s.factions[size_t(f)];
    const Faction& who = rules.factions[size_t(f)];
    std::vector<int> mine;
    for (size_t i = 0; i < s.districts.size(); i++) if (s.districts[i].owner == f) mine.push_back(int(i));
    if (mine.empty()) continue;
    // Squads with nobody to fight go where there is somebody.
    for (int at : mine) if (exposed(at, f) <= 0) {
      auto& from = s.districts[size_t(at)].squads;
      for (int n : rules.links[size_t(at)]) while (!from.empty() && !rules.troop(from.back())->queen && s.districts[size_t(n)].owner == f && s.districts[size_t(n)].squads.size() < size_t(kMostSquads)) { s.districts[size_t(n)].squads.push_back(from.back()); from.pop_back(); }
    }
    // Hiring: where the line is thinnest, or to build up for an attack.
    for (int tries = 0; tries < 6; tries++) {
      std::vector<const Troop*> may;
      for (auto& t : rules.troops) if (t.faction == who.id && t.from <= s.night + rules.ahead && t.cost * who.thrift <= me.funds && !(t.champion && holds(me.champions, t.id))) may.push_back(&t);
      if (may.empty()) break;
      int best = -1;
      float need = -1e9f;
      for (int at : mine) { const DistrictState& d = s.districts[size_t(at)]; if (d.squads.size() >= size_t(kMostSquads)) continue; const float v = exposed(at, f) * 3 - strength(d.squads, f, at) * .3f + r.range(0.f, 6.f) + (rules.districts[size_t(at)].landmark.empty() ? 0 : 4); if (v > need) { need = v; best = at; } }
      if (best < 0) break;
      const Troop* pick = may[size_t(r.range(0, int(may.size()) - 1))];
      for (auto* t : may) if (t->champion || (t->cost > pick->cost && r.chance(.55f))) pick = t;
      // With a champion nearly paid for, they wait.
      const Troop* dear = nullptr;
      for (auto& t : rules.troops) if (t.faction == who.id && t.champion && t.from <= s.night + rules.ahead && !holds(me.champions, t.id)) dear = &t;
      if (dear && !pick->champion && dear->cost * who.thrift < me.funds + income(f) * 1.5f && s.districts[size_t(best)].squads.size() >= 2) break;
      me.funds -= pick->cost * who.thrift;
      s.districts[size_t(best)].squads.push_back(pick->id);
      if (pick->champion) { me.champions.push_back(pick->id); say("Word on the street: " + pick->name + " is in town, working for " + who.name + ".", -1); }
    }
    equip(f, r);
    if (me.asleep > 0) continue;
    // Attacks, the best first.
    const int most = mine.size() >= 5 && s.night > 8 ? 2 : 1;
    for (int n = 0; n < most; n++) {
      float best = 0;
      int from = -1, to = -1;
      for (int at : mine) {
        const DistrictState& d = s.districts[size_t(at)];
        if (d.squads.size() < 2) continue;
        const float all = strength(d.squads, f, -1);
        for (int t : doors(at, f)) {
          const DistrictState& x = s.districts[size_t(t)];
          if (x.owner == f || std::any_of(s.pending.begin(), s.pending.end(), [&](const Attack& a) { return a.to == t && a.faction == f; })) continue;
          if (threatAt(t) >= 0 || allied(x.owner, f)) continue;
          if (x.owner == kPlayer && (peace(f) || bold <= 0)) continue;
          const float force = all * float(d.squads.size() - 1) / float(d.squads.size()), against = guard(t, f);
          if (force * who.daring * (.85f + .1f * float(s.daring)) < against * 1.1f + 1) continue;
          float worth = rules.districts[size_t(t)].income + (rules.districts[size_t(t)].landmark.empty() ? 0.f : 13.f) + (x.believer == f ? float(x.influence) : 0.f);
          if (x.owner == kNobody) worth += 5;
          else if (landmarks(x.owner) >= rules.landmarksToWin - 2) worth *= 1.7f;   // nobody likes a winner
          worth *= envy(t);
          if ((me.truce > 0 || team(f)) && me.chain < 0 && x.owner > kPlayer && s.factions[size_t(x.owner)].chain >= 0) worth *= 2;   // your friends go for your enemies
          worth = worth * std::min(force / std::max(against, 1.f), 2.f) * r.range(.7f, 1.3f);
          if (worth > best) { best = worth; from = at; to = t; }
        }
      }
      if (from < 0 || !r.chance(.6f + .12f * float(s.daring))) break;
      Attack a{f, from, to, {}, {}};
      auto& squads = s.districts[size_t(from)].squads;
      // A villain leads only the attacks on you, and a mastermind sends others.
      const bool ours = s.districts[size_t(to)].owner == kPlayer;
      auto stays = [&](const std::string& q) { const Troop* t = rules.troop(q); return t->queen || (!t->villain.empty() && (!ours || std::any_of(rules.chainsIn.begin(), rules.chainsIn.end(), [&](auto& k) { return k.mastermind == t->villain; }))); };
      std::stable_sort(squads.begin(), squads.end(), [&](auto& p, auto& q) { const bool a = stays(p), b = stays(q); return a != b ? b : rules.troop(p)->strength > rules.troop(q)->strength; });
      const float enough = guard(to, f) * 1.9f + 5;
      while (squads.size() > 1 && !stays(squads.front()) && (a.squads.empty() || strength(a.squads, f, -1) < enough)) { a.squads.push_back(squads.front()); squads.erase(squads.begin()); }
      if (a.squads.empty()) break;
      if (ours) bold--;
      s.pending.push_back(std::move(a));
    }
  }
}

int Campaign::wander(int i, Rng& r) const {
  const ThreatState& t = s.threats[size_t(i)];
  if (t.at < 0) return std::max(0, rules.district(rules.threats[size_t(i)].land));   // one with a place of its own
  // Towards the light: where the most sparks, people and noise are. Two of them keep out of each other's way.
  int best = t.at;
  float most = -1;
  for (int n : rules.links[size_t(t.at)]) {
    if (threatAt(n) >= 0) continue;
    const DistrictState& d = s.districts[size_t(n)];
    const float v = (rules.districts[size_t(n)].income + 5 * rules.districts[size_t(n)].sparks) * (1 - float(d.unrest) / 120) * r.range(.5f, 1.5f);
    if (v > most) { most = v; best = n; }
  }
  return best;
}
int Campaign::threatAt(int at) const { for (size_t i = 0; i < s.threats.size(); i++) if (s.threats[i].here(at)) return int(i); return -1; }
// With nobody's colors on: an uprising, or something the lab was keeping.
static const char* ownerless(const std::vector<std::string>& squads) { return squads.empty() || squads[0].rfind("resistance", 0) == 0 ? "the resistance" : "what got loose"; }
std::string Campaign::unclaimed(const std::vector<std::string>& squads, bool start) const { std::string s = ownerless(squads); if (start) s[0] = char(s[0] - 32); return s; }
std::string Campaign::who(const Battle& b) const { const int them = b.defending() ? b.attacker : b.defender; return b.threat >= 0 ? rules.threats[size_t(b.threat)].name : b.attacker == kNobody ? unclaimed(b.theirs, true) : them < 0 ? "The locals" : nameOf(them); }

void Campaign::endNight() {
  if (s.phase != Phase::Orders || !started()) return;
  if (!s.happening.empty()) answer(99);   // no answer is the last one
  s.news.clear(); s.rested.clear();
  s.read = int(s.issues.size());
  Rng r = roll();
  planRivals(r);
  planHeroes();
  riseUp(r);
  labNight();
  for (size_t i = 0; i < s.threats.size(); i++) if (s.threats[i].stage == ThreatState::Awake) s.pending.push_back({kThreat, s.threats[i].at, wander(int(i), r), {}, {}, int(i)});
  run();
}

void Campaign::run() {
  while (!s.pending.empty()) {
    const Attack a = s.pending.front();
    s.pending.erase(s.pending.begin());
    if (a.faction == kThreat ? meetThreat(a) : clash(a)) { s.phase = Phase::Battle; return; }
  }
  dawn();
}

bool Campaign::clash(const Attack& a) {
  DistrictState& d = s.districts[size_t(a.to)];
  const std::string place = rules.districts[size_t(a.to)].name;
  if (!a.mission.empty()) {
    const MissionState* m = missionAt(a.to);
    if (!m || m->id != a.mission) return false;
    s.battle = {a.to, kPlayer, kNobody, -1, -1, {}, m->squads, a.heroes, 0, 0};
    s.battle.mission = m->id;
    s.battle.grade = gradeOf(s.battle);
    if (!m->squads.empty()) return true;
    // Nobody to fight: it is about who was sent.
    Rng r = roll();
    float able = 0;
    for (int h : a.heroes) able += heroStrength(s.heroes[size_t(h)]);
    const float hard = rules.mission(m->id)->strength;
    Result x;
    x.won = able * luck(r) > hard * luck(r);
    for (size_t i = 0; i < a.heroes.size(); i++) x.heroDown.push_back(r.chance(x.won ? .1f : .4f));
    job(s.battle, x);
    return false;
  }
  const int threat = threatAt(a.to);
  const bool beast = threat >= 0;
  if (a.faction == kPlayer) {
    for (int h : a.heroes) { s.heroes[size_t(h)].task = Task::Guard; s.heroes[size_t(h)].to = -1; s.heroes[size_t(h)].bring = false; }
    if (d.owner == kPlayer && !beast) { for (int h : a.heroes) s.heroes[size_t(h)].at = a.to; station(kPlayer, a.to, a.squads); return false; }
    if (d.owner > kPlayer && !beast) {
      FactionState& x = s.factions[size_t(d.owner)];
      if (x.truce > 0) { x.truce = 0; use({{"influence_all", -1.f}}, -1); say("You broke the truce with " + nameOf(d.owner) + ". People noticed.", -1); }
      x.grudge = 5;
      for (size_t i = s.deals.size(); i-- > 0;) if (s.deals[i].faction == d.owner) endDeal(i, true);
      mind(d.owner, -20);
    }
    if (d.squads.empty() && !beast) {
      say(std::string(a.heroes.empty() ? "Your squads" : "Your team") + " walked into " + place + ". Nobody was there to stop them.", 1, a.to);
      for (int h : a.heroes) s.heroes[size_t(h)].at = a.to;
      take(a.to, kPlayer, a.squads);
      return false;
    }
    s.battle = {a.to, kPlayer, d.owner, a.from, threat, a.squads, beast ? std::vector<std::string>{} : d.squads, a.heroes, beast ? 0 : walls(a.to), 0};
  } else {
    if (d.owner == a.faction || allied(d.owner, a.faction)) { station(a.faction, d.owner == a.faction || a.from < 0 ? a.to : a.from, a.squads); return false; }
    std::vector<int> here;
    if (d.owner == kPlayer) for (size_t i = 0; i < s.heroes.size(); i++) if (s.heroes[i].at == a.to && fromHere(int(i)) && int(here.size()) < kHeroesPerBattle) here.push_back(int(i));
    if (d.squads.empty() && here.empty()) {
      if (d.owner >= 0 || visible(a.to)) say((a.faction < 0 ? unclaimed(a.squads, true) : nameOf(a.faction)) + " took " + place + (d.owner == kPlayer ? ". It was not guarded." : d.owner > 0 ? " from " + nameOf(d.owner) + "." : "."), d.owner == kPlayer ? -1 : 0, a.to);
      take(a.to, a.faction, a.squads);
      return false;
    }
    if (d.owner == kPlayer) s.battle = {a.to, a.faction, kPlayer, a.from, -1, d.squads, a.squads, here, walls(a.to), 0};
    else {   // two others: the dice decide, and news of it travels
      Rng r = roll();
      hurt(a.to, 8);
      const float walls = float(d.fort);
      const float one = strength(a.squads, a.faction, a.to) * luck(r), two = (strength(d.squads, d.owner, a.to) * (1 + .15f * walls) + 3 * walls) * luck(r);
      const bool won = one > two;
      const float close = std::min(one, two) / std::max({one, two, .1f});
      auto fate = [&](size_t n, bool winner) { std::vector<bool> up; for (size_t i = 0; i < n; i++) up.push_back(r.chance(winner ? 1 - .6f * close * close : .3f)); return up; };
      const std::vector<std::string> attackers = a.squads, holders = d.squads;
      const int owner = d.owner;
      const auto fell = [](const std::vector<bool>& up) { return int(std::count(up.begin(), up.end(), false)); };
      const auto upA = fate(attackers.size(), won), upB = fate(holders.size(), !won);
      scavenge(won ? a.faction : owner, fell(upA) + fell(upB));
      if (won) {
        d.squads.clear();
        const auto stay = left(attackers, upA, a.faction, r), flee = left(holders, upB, owner, r);
        take(a.to, a.faction, stay);
        if (owner > 0) for (int n : rules.links[size_t(a.to)]) if (s.districts[size_t(n)].owner == owner) { station(owner, n, flee); break; }
      } else {
        d.squads = left(holders, upB, owner, r);
        const auto back = left(attackers, upA, a.faction, r);
        if (a.from >= 0 && s.districts[size_t(a.from)].owner == a.faction) station(a.faction, a.from, back);
      }
      if (visible(a.to) || owner > 0) say(won ? nameOf(a.faction) + " took " + place + " from " + (owner < 0 ? "the locals" : nameOf(owner)) + "." : (owner < 0 ? "The locals" : nameOf(owner)) + " held " + place + " against " + nameOf(a.faction) + ".", 0, a.to);
      return false;
    }
  }
  Battle& b = s.battle;
  std::string helper;
  for (auto& q : friendsAt(a.to, size_t(kMostSquads) - std::min(size_t(kMostSquads), b.ours.size()), helper)) { b.ours.push_back(q); b.friends++; }
  if (b.friends) say(helper + " came to help in " + place + ".", 1, a.to);
  b.grade = gradeOf(b);
  return true;   // also when there are only squads: they can be led as well
}

bool Campaign::meetThreat(const Attack& a) {
  ThreatState& t = s.threats[size_t(a.threat)];
  const std::string& name = rules.threats[size_t(a.threat)].name;
  if (t.stage != ThreatState::Awake) return false;   // beaten earlier tonight
  if (threatAt(a.to) < 0) t.at = a.to;               // or another one got there first, and it stays
  if (t.at != a.to) return false;
  DistrictState& d = s.districts[size_t(a.to)];
  const std::string place = rules.districts[size_t(a.to)].name;
  std::vector<int> here;
  for (size_t i = 0; i < s.heroes.size(); i++) if (s.heroes[i].at == a.to && fromHere(int(i)) && int(here.size()) < kHeroesPerBattle) here.push_back(int(i));
  if ((!here.empty() || d.squads.size() >= kCompany) && d.owner == kPlayer) {
    s.battle = {a.to, kThreat, kPlayer, -1, a.threat, d.squads, {}, here, walls(a.to), 0};
    s.battle.grade = gradeOf(s.battle);
    return true;
  }
  // Nobody to stop it. Whoever is there makes it pay a little.
  t.health = std::max(.15f, t.health - strength(d.squads, d.owner, a.to) * .25f / rules.threats[size_t(a.threat)].strength);
  say(name + " came through " + place + ". " + (d.squads.empty() ? "There was nobody to stop it." : plural(int(d.squads.size()), "squad") + " tried to stop it."), d.owner == kPlayer ? -1 : 0, a.to);
  Rng r = roll();
  std::vector<bool> up;
  for (size_t i = 0; i < d.squads.size(); i++) up.push_back(r.chance(.3f));
  const auto held = d.squads;
  d.squads = left(held, up, d.owner, r);
  d.unrest = std::min(100, d.unrest + 50);
  hurt(a.to, 40);
  if (d.fort > 0) d.fort--;
  if (d.squads.empty()) d.owner = kNobody;
  return false;
}

Result Campaign::dice(const Battle& b, Rng& r) {
  const auto [a, c] = sides(b);
  const float ours = a * luck(r), theirs = c * luck(r), close = std::min(ours, theirs) / std::max({ours, theirs, .1f});
  Result x;
  x.won = ours > theirs;
  for (size_t i = 0; i < b.ours.size(); i++) x.oursLeft.push_back(r.chance(x.won ? 1 - .6f * close * close : .3f));
  for (size_t i = 0; i < b.theirs.size(); i++) x.theirsLeft.push_back(!x.won && r.chance(1 - .6f * close * close));
  for (size_t i = 0; i < b.heroes.size(); i++) x.heroDown.push_back(r.chance(x.won ? .35f * close * close : .6f));
  if (b.threat >= 0) x.threatHealth = std::max(.15f, s.threats[size_t(b.threat)].health - ours * .37f / rules.threats[size_t(b.threat)].strength);
  return x;
}
// How hardened the others are: as good as the team they are sent against, and more on a grim night.
int Campaign::gradeOf(const Battle& b) const {
  int all = 0;
  for (int h : b.heroes) all += s.heroes[size_t(h)].level - 1;
  const DistrictState& d = s.districts[size_t(b.at)];
  const bool home = d.influence > 6 && d.believer >= 0 && d.believer == (b.defending() ? b.attacker : b.defender);
  const int level = all / std::max(1, int(b.heroes.size())) - int(has("steady"));
  // A threat is a giant already. It hardens by its own rule and not with the nights, as rivals do.
  if (b.threat >= 0) { const Threat& t = rules.threats[size_t(b.threat)]; return std::clamp(level / 2 + s.daring + t.grade + (t.grows > 0 ? std::min(4, std::max(0, s.night - s.threats[size_t(b.threat)].night - 2) / t.grows) : 0), 0, 16); }
  return std::clamp(level + 1 + s.daring * 2 + s.night / 5 + home + rules.grade, 0, 16);
}
void Campaign::settle() {
  if (s.phase != Phase::Battle) return;
  Rng r = roll();
  finish(dice(s.battle, r));
}
void Campaign::retreat() {
  if (s.phase != Phase::Battle) return;
  const Battle b = s.battle;
  s.phase = Phase::Orders;
  const std::string place = rules.districts[size_t(b.at)].name;
  if (b.attacker == kPlayer) {
    say(std::string(b.heroes.empty() ? "Your squads" : "Your team") + " turned back before " + place + ".", 0, b.at);
    for (int h : b.heroes) s.heroes[size_t(h)].at = s.districts[size_t(b.from)].owner == kPlayer || homeOf(kPlayer) < 0 ? b.from : homeOf(kPlayer);
    station(kPlayer, b.from, b.ours);
  } else {
    say(std::string(b.heroes.empty() ? "Your squads" : "Your team") + " left " + place + " to " + who(b) + ".", -1, b.at);
    DistrictState& d = s.districts[size_t(b.at)];
    d.squads.clear();
    if (b.threat >= 0) { d.owner = kNobody; d.unrest = std::min(100, d.unrest + 50); } else take(b.at, b.attacker, b.theirs);
    if (const int home = homeOf(kPlayer); home >= 0) { station(kPlayer, home, b.ours); for (int h : b.heroes) s.heroes[size_t(h)].at = home; }
  }
  run();
}
void Campaign::finish(const Result& r) {
  if (s.phase != Phase::Battle) return;
  s.phase = Phase::Orders;
  (r.won ? s.won : s.lost)++;
  const Battle b = s.battle;
  apply(b, r);
  run();
}

void Campaign::apply(const Battle& b, const Result& x) {
  if (!b.mission.empty()) { job(b, x); return; }
  Rng r = roll();
  DistrictState& d = s.districts[size_t(b.at)];
  const std::string place = rules.districts[size_t(b.at)].name;
  const int them = b.defending() ? b.attacker : b.defender;
  const bool beast = b.threat >= 0;
  const std::string other = !beast && them < 0 ? (b.attacker == kNobody ? unclaimed(b.theirs, false) : "the locals") : who(b);
  auto downs = [&](int won, int lost) { for (size_t i = 0; i < b.heroes.size(); i++) { HeroState& h = s.heroes[size_t(b.heroes[i])]; const bool down = i < x.heroDown.size() && x.heroDown[i]; if (x.won ? down : true) { const int at = h.at; sendHome(h, x.won ? won : down ? lost : lost - 1); if (x.won) h.at = at; } } };
  auto ours = left({b.ours.begin(), b.ours.end() - b.friends}, x.oursLeft, kPlayer, r);   // friends go back to where they came from
  if (them > 0 && team(them)) mind(them, x.won && b.defending() ? 12 : 0);      // nothing earns respect like standing your ground
  if (x.won && them > 0 && s.factions[size_t(them)].chain >= 0) mindAll(2);
  if (x.damage > 12) mindAll(-3);
  if (x.won) season(ours, kPlayer, r);
  wreck(b, x);
  d.squads.clear();
  if (x.won) {
    if (beast) {
      const Threat& t = rules.threats[size_t(b.threat)];
      s.threats[size_t(b.threat)].stage = ThreatState::Gone;
      s.factions[kPlayer].sparks += t.reward;
      for (size_t i = 0; i < s.districts.size(); i++) push(int(i), kPlayer, 2);
      say(t.name + " is beaten, in " + place + ". Everybody was watching. " + std::to_string(int(t.reward)) + " sparks, and influence everywhere.", 1, b.at);
    } else say(b.defending() ? "You held " + place + " against " + other + "." : "You took " + place + " from " + other + ".", 1, b.at);
    // Villains are beaten by heroes, or by a whole company. Fewer squads only drive them out.
    std::vector<std::string> theirs = b.theirs, caught;
    if (!b.heroes.empty() || b.ours.size() >= kCompany) for (size_t i = theirs.size(); i-- > 0;) if (const Troop* t = rules.troop(theirs[i]); t && !t->villain.empty()) { caught.push_back(t->villain); theirs.erase(theirs.begin() + long(i)); }
    spoils(b, theirs);
    if (!beast) left(theirs, std::vector<bool>(theirs.size(), false), them, r);
    if (b.attacker == kPlayer) for (int h : b.heroes) s.heroes[size_t(h)].at = b.at;
    if (b.attacker == kPlayer && d.owner != kPlayer) take(b.at, kPlayer, ours); else station(kPlayer, b.at, ours);
    if (them > 0) clue(them, 1.5f + (std::any_of(theirs.begin(), theirs.end(), [&](auto& q) { return rules.troop(q)->champion; }) ? 1.5f : 0));
    for (auto& v : caught) beaten(v, b.at);
    push(b.at, kPlayer, 1 + std::min(2, x.saved / 2));
    if (x.damage > 12) { d.unrest = std::min(100, d.unrest + 15); say(place + " won't forget the bill: $" + std::to_string(int(x.damage)) + " million.", -1, b.at); }
    downs(1, 2);
    return;
  }
  if (beast) {
    float& health = s.threats[size_t(b.threat)].health;
    health = std::min(health, x.threatHealth);
    d.unrest = std::min(100, d.unrest + 50);
    if (b.defending() || d.owner == kPlayer) d.owner = kNobody;
  } else {
    auto theirs = left(b.theirs, x.theirsLeft, them, r);
    season(theirs, them, r);
    scavenge(them, int(std::count(x.oursLeft.begin(), x.oursLeft.end(), false)));
    if (b.defending()) take(b.at, b.attacker, theirs); else d.squads = theirs;
  }
  say(b.defending() ? "You lost " + place + " to " + other + "." : who(b) + " drove you out of " + place + ".", -1, b.at);
  for (auto& q : b.theirs) if (const Troop* t = rules.troop(q); t && !t->villain.empty()) escaped(t->villain, b.at, b.heroes);
  const int home = homeOf(kPlayer);
  const int back = b.from >= 0 && s.districts[size_t(b.from)].owner == kPlayer ? b.from : home;
  if (back >= 0) station(kPlayer, back, ours);
  downs(1, 2);
}

// ------------------------------------------------------------------ the morning
void Campaign::dawn() {
  Rng r = roll();
  const int calm = int(has("calm"));
  // What the heroes did who were not fighting.
  for (auto& h : s.heroes) {
    if (h.away > 0) { h.away--; continue; }
    DistrictState& d = s.districts[size_t(h.at)];
    const std::string place = rules.districts[size_t(h.at)].name;
    if (h.task == Task::Rally) { push(h.at, kPlayer, 2 + h.level / 4); d.unrest = std::max(0, d.unrest - 10); }
    else if (h.task == Task::Search) {
      if (const int f = d.owner; f > kPlayer) {
        clue(f, 1.5f);
        const FactionState& x = s.factions[size_t(f)];
        if (!x.known) say(h.name.empty() ? "You were seen watching " + nameOf(f) + ", and saw more." : h.name + " watched " + nameOf(f) + " all night. " + (x.chain >= 0 ? "Somebody else pays for the coffee." : "They work for nobody but themselves."), 1, h.at);
      }
      if (d.found) continue;
      if (d.site.empty() || r.chance(.75f)) {
        d.found = true;
        if (!d.site.empty()) gain("site", h.at);
        if (const Site* x = rules.site(d.site)) say("Found in " + place + ": " + x->name + ". " + x->text, 1, h.at); else say("There is nothing hidden in " + place + ".", 0, h.at);
        h.task = Task::Guard;
      } else say("Somebody in " + place + " is hiding something. Keep looking.", 0, h.at);
    } else if (h.task == Task::Rest) s.rested.push_back(h.unit);
    else if (h.task == Task::Guard) { d.unrest = std::max(0, d.unrest - 8); if (d.owner == kPlayer && r.chance(.5f)) push(h.at, kPlayer, 1); }
  }
  // Money, then influence and unrest.
  for (int f = 0; f < int(s.factions.size()); f++) if (FactionState& x = s.factions[size_t(f)]; x.in) {
    x.funds = std::max(0.f, x.funds + income(f) * (f == kPlayer ? 1.f : (1.1f + .8f * float(s.daring)) * rules.riches)); x.sparks += sparksPerNight(f);
    x.truce = std::max(0, x.truce - 1); x.grudge = std::max(0, x.grudge - 1); x.asleep = std::max(0, x.asleep - 1);
    if (f != kPlayer) continue;
    // Nobody works for nothing: with no money left and more going out than in, a squad goes home.
    if (x.funds <= 0 && income(f) < 0) for (auto& d : s.districts) if (d.owner == f && !d.squads.empty()) { say(rules.troop(d.squads.back())->name + " went home. There was nothing to pay them with.", -1); d.squads.pop_back(); break; }
  }
  // A landmark raises its own guard, so nobody holds one with a single squad for long. Yours do it once they
  // believe in you, with your simplest squad.
  for (size_t i = 0; i < s.districts.size(); i++) {
    DistrictState& d = s.districts[i];
    if (d.owner < 0 || rules.districts[i].landmark.empty() || (d.owner == kPlayer && (d.believer != kPlayer || d.influence < kBelieves))) continue;
    if (d.squads.size() >= size_t(d.owner == kPlayer ? 2 : std::min(3, 1 + s.night / 4 + (s.daring > 1)) + rules.guards)) continue;
    std::vector<const Troop*> may;
    for (auto& t : rules.troops) if (t.faction == rules.factions[size_t(d.owner)].id && !t.champion && t.needs.empty() && t.from <= s.night + (d.owner == kPlayer ? 0 : rules.ahead)) may.push_back(&t);
    if (!may.empty()) d.squads.push_back(may[d.owner == kPlayer ? 0 : size_t(r.range(0, int(may.size()) - 1))]->id);
  }
  workCrews(r);
  grow(r);
  const int word = int(has("influence"));
  for (size_t i = 0; i < s.districts.size(); i++) {
    DistrictState& d = s.districts[i];
    if (d.owner >= 0) {
      const float preach = rules.factions[size_t(d.owner)].preach;
      if (!rules.districts[i].landmark.empty() || r.chance(.35f * preach)) push(int(i), d.owner, std::max(1, int(preach)));
      if (d.owner == kPlayer && word > 0) push(int(i), kPlayer, word);
    }
    if (d.influence >= 6 && d.believer >= 0 && s.factions[size_t(d.believer)].in && r.chance(.25f * rules.factions[size_t(d.believer)].preach)) { const auto& l = rules.links[i]; if (!l.empty()) push(l[size_t(r.range(0, int(l.size()) - 1))], d.believer, 1); }
    int u = d.unrest - 5 - (d.squads.size() > 1 ? 2 : 0) - (d.owner == kPlayer ? calm : 0) + crowd(int(i)) - 4 * crewWork(int(i), Job::Build);
    if (d.owner >= 0 && d.believer >= 0) u += d.believer == d.owner ? -d.influence / 2 : d.influence;
    d.unrest = std::clamp(u, 0, 100);
  }
  buildOn(r);
  if (escaping()) doom(r);
  // An empty district that believes in somebody else goes over to them.
  for (size_t i = 0; i < s.districts.size(); i++) {
    DistrictState& d = s.districts[i];
    const int to = d.believer;
    if (to < 0 || d.gone || to == d.owner || allied(to, d.owner) || d.influence < 8 || !d.squads.empty() || !s.factions[size_t(to)].in || threatAt(int(i)) >= 0) continue;
    if (d.owner == kPlayer && std::any_of(s.heroes.begin(), s.heroes.end(), [&](const HeroState& h) { return h.at == int(i); })) continue;
    if (to != kPlayer && std::none_of(rules.links[i].begin(), rules.links[i].end(), [&](int n) { return s.districts[size_t(n)].owner == to; })) continue;
    say(rules.districts[i].name + " has gone over to " + nameOf(to) + " without a fight.", to == kPlayer ? 1 : d.owner == kPlayer ? -1 : 0, int(i));
    d.owner = to; d.unrest = std::min(d.unrest, 20);
  }
  // The project.
  s.work += workPerNight();
  if (const Project* p = rules.project(s.project); p && s.work >= p->cost) { s.work -= p->cost; s.done.push_back(p->id); s.project.clear(); say("Finished: " + p->name + ". " + p->text, 1); }
  s.scan = std::max(0, s.scan - 1);
  s.spent.clear();
  s.night++;
  for (size_t i = 0; i < s.threats.size(); i++) {
    ThreatState& t = s.threats[i];
    const Threat& what = rules.threats[i];
    if (t.stage == ThreatState::Asleep && !rules.finale && s.night >= t.night) { t.stage = ThreatState::Stirring; say(what.omen, -1); }
    else if (t.stage == ThreatState::Stirring && s.night >= t.night + 2) {
      if (t.at < 0) t.at = wander(int(i), r);
      if (threatAt(t.at) >= 0) { t.at = -1; continue; }   // waits for its turn
      t.stage = ThreatState::Awake; t.health = 1;
      issue("blowoff", wordsFor(-1, -1, t.at), -1, what.id);
      say(what.name + " has come to " + rules.districts[size_t(t.at)].name + ". Everybody you have, and everybody they have.", -1, t.at);
    }
  }
  for (int f = 1; f < int(s.factions.size()); f++) if (FactionState& x = s.factions[size_t(f)]; x.in && !rules.factions[size_t(f)].hidden && !districtsOf(f)) { x.in = false; say(nameOf(f) + " is finished in the city.", 1); }
  judge();
  if (s.phase != Phase::Orders) return;
  unfold(r);
  meet(r);
  if (rules.preset.takeover) for (int f = 1; f < int(s.factions.size()); f++) if (s.factions[size_t(f)].in && s.factions[size_t(f)].chain < 0 && !team(f) && landmarks(f) == rules.takeover - 1) say(nameOf(f) + " needs only one more landmark.", -1);
  for (size_t c = 0; c < s.chains.size(); c++) if (landmarksOf(int(c)) == rules.takeover - 1) say("Whoever is behind the gangs needs only one more landmark.", -1);
  flash(r);
  look();
}

void Campaign::judge() {
  auto lose = [&](const std::string& why, int chain, int f) {
    s.phase = Phase::Lost; s.ending = why;
    const std::string v = s.threats.size() && s.threats[0].stage == ThreatState::Awake ? "finale" : chain >= 0 ? s.chains[size_t(chain)].stage == ChainState::Hidden ? "" : s.chains[size_t(chain)].stage <= ChainState::Gap ? rules.chainsIn[size_t(chain)].lieutenant : rules.chainsIn[size_t(chain)].mastermind : "";
    Words w = wordsFor(chain, f, -1);
    if (v.empty()) w["villain"] = f > 0 ? nameOf(f) : "Somebody nobody has named";
    issue("defeat", w, f, v);
  };
  if (!districtsOf(kPlayer)) {
    int most = -1;   // whoever had come furthest
    for (size_t c = 0; c < s.chains.size(); c++) if (s.chains[c].stage != ChainState::Hidden && s.chains[c].stage != ChainState::Broken && (most < 0 || s.chains[c].stage > s.chains[size_t(most)].stage)) most = int(c);
    lose(nameOf(kPlayer) + " has nowhere left to stand.", most, -1);
    return;
  }
  if (escaping()) {
    if (nightsLeft() > 0) return;
    if (s.ark >= int(rules.ark.size()) && shareAboard() >= rules.preset.enough) { launch(); return; }
    s.phase = Phase::Lost;
    s.ending = s.ark < int(rules.ark.size()) ? "The ship was never finished. The ground under " + rules.city + " opens, and there is nowhere to go." : "The ship left with " + std::to_string(shareAboard()) + "% of the people on it. It was not enough to start again.";
    issue("too_late", wordsFor(-1, -1, -1), -1);
    return;
  }
  if (rules.preset.goal == Preset::Unity) {
    int teams = 0, friends = 0;
    for (int f = 1; f < int(s.factions.size()); f++) if (team(f) && s.factions[size_t(f)].in) { teams++; friends += s.factions[size_t(f)].friendly(); }
    if (friends == teams && uprising()) {
      s.phase = Phase::Won;
      s.ending = house().path == "rule" ? "There is one team left in " + rules.city + ", and nobody disagrees with it out loud." : teams ? "Every team in " + rules.city + " sits at one table. It took a bigger table." : "You are the only team left in " + rules.city + ". The other chairs are still there.";
      issue(house().path != "rule" ? "unity" : "reign", wordsFor(-1, -1, homeOf(kPlayer)), -1);
      return;
    }
  }
  if (rules.preset.goal == Preset::Ladders && std::all_of(s.chains.begin(), s.chains.end(), [](auto& c) { return c.stage == ChainState::Broken; }) && std::all_of(s.threats.begin(), s.threats.end(), [](auto& t) { return t.stage == ThreatState::Gone; })) {
    if (!uprising()) return;
    s.phase = Phase::Won;
    const bool tyrant = house().path == "rule";
    s.ending = tyrant ? rules.city + " is quiet, and it is yours. Nobody is left to tell you that those are two different things." : rules.city + " is safe, and knows who to thank. The siren stays on the roof.";
    if (tyrant) { issue("reign", wordsFor(-1, -1, homeOf(kPlayer)), -1); return; }
    if (rules.finale) { Words w = wordsFor(-1, -1, -1); w["ending"] = "All over the world people come out of their houses and look up. For once there is nothing there, and it is beautiful."; issue("victory", w, -1, "finale"); }
    return;
  }
  // Enough landmarks win it for the other side, if they can keep them for a few nights: the last chance to take one back.
  if (!rules.preset.takeover) return;
  int ladder = -1, alone = -1;
  for (size_t c = 0; c < s.chains.size(); c++) if (landmarksOf(int(c)) >= rules.takeover) ladder = int(c);
  for (int f = 1; f < int(s.factions.size()); f++) if (s.factions[size_t(f)].in && s.factions[size_t(f)].chain < 0 && !team(f) && landmarks(f) >= rules.takeover) alone = f;
  if (ladder < 0 && alone < 0) { if (s.grip) say("Their grip on " + rules.city + " is broken. Everybody breathes out.", 1); s.grip = 0; return; }
  const std::string have = ladder >= 0 ? "The gangs hold " + std::to_string(landmarksOf(ladder)) + " landmarks between them" : nameOf(alone) + " holds " + std::to_string(landmarks(alone)) + " landmarks";
  if (const int more = lastNights() - s.grip++; more > 0) { say(have + ". Take one back within " + (more == 1 ? "a night" : std::to_string(more) + " nights") + ", or " + rules.city + " is lost.", -1); return; }
  lose(have + ", and " + (ladder < 0 ? "nobody is left to stop them" : s.chains[size_t(ladder)].stage >= ChainState::Mastermind ? rules.villain(rules.chainsIn[size_t(ladder)].mastermind)->name + " has " + rules.city : "whoever gives them their orders has " + rules.city) + ".", ladder, alone);
}

// ------------------------------------------------------------------ a simple player
// Nobody it is at peace with, unless they are all that is left between it and the end, and would not be won over.
bool fairGame(const Campaign& c, int f) {
  if (!c.peace(f)) return true;
  const FactionState& x = c.s.factions[size_t(f)];
  return c.rules.preset.goal == Preset::Unity && c.team(f) && c.s.night > 30 && !x.friendly() && !c.dealWith(f) && x.truce <= 0;
}
void planNight(Campaign& c, Path way) {
  CampaignState& s = c.s;
  if (s.phase != Phase::Orders) return;
  if (!s.happening.empty()) {
    size_t pick = size_t(s.night % 2);
    for (auto& h : c.rules.happenings) if (h.id == s.happening && way != Path::None) for (size_t i = 0; i < h.choices.size(); i++) for (auto& [k, n] : h.choices[i].effects) if (k == pathId(way) && n > 0) pick = i;
    c.answer(pick);
  }
  if (c.escaping()) { c.buildArk(); if (!c.whyNoLaunch() && (c.shareAboard() >= 60 || c.nightsLeft() <= 1)) { c.launch(); return; } }
  if (s.project.empty() && c.way()) for (auto& p : c.rules.projects) if (p.school == "Army" && c.canStudy(p)) { c.study(p.id); break; }
  planArmy(c);
  // The strongest group takes the best place it can expect to win; the rest stand where it is thin.
  std::vector<int> up;
  for (size_t i = 0; i < s.heroes.size(); i++) if (!s.heroes[i].away) up.push_back(int(i));
  const size_t team = up.size() > 5 ? up.size() - 2 : up.size();
  std::vector<int> go(up.begin(), up.begin() + long(team));
  int best = -1;
  float worth = 0;
  const float sure = std::max(.02f, .55f - .01f * float(std::max(0, s.night - 60)));   // a campaign that drags on makes it bolder
  for (size_t d = 0; d < s.districts.size(); d++) {
    const bool beast = c.threatAt(int(d)) >= 0;
    if ((s.districts[d].owner == kPlayer && !beast) || (s.districts[d].owner > 0 && !fairGame(c, s.districts[d].owner))) continue;
    std::vector<int> can;
    for (int h : go) { const auto r = c.reach(h); if (holds(r, int(d))) can.push_back(h); }
    if (can.empty()) continue;
    if (can.size() > size_t(kHeroesPerBattle)) can.resize(size_t(kHeroesPerBattle));
    const float w = (c.rules.districts[d].income + (c.rules.districts[d].landmark.empty() ? 0.f : 14.f) + (beast ? 20.f : 0.f) + (std::any_of(s.districts[d].remembered.begin(), s.districts[d].remembered.end(), [&](auto& q) { const Troop* t = c.rules.troop(q); return t && !t->villain.empty(); }) ? 30.f : 0.f)) * std::max(0.f, c.odds(c.preview(int(d), can)) - sure);
    if (w > worth) { worth = w; best = int(d); }
  }
  // Nothing worth taking: whatever the city asks for. And money that lies about finds its way to those who sell.
  if (best < 0) for (auto& m : s.missions) { bool sent = false; for (int h : go) sent = c.setTask(h, Task::Mission, m.at) || sent; if (sent) { if (c.odds(c.preview(m.at, go, m.id)) > .6f) { best = -2; break; } for (int h : go) c.setTask(h, Task::Guard); } }
  if (c.rules.preset.goal == Preset::Unity) for (int f = 1; f < int(s.factions.size()); f++) if (c.team(f) && !s.factions[size_t(f)].friendly()) for (auto& d : c.rules.factions[size_t(f)].deals) if (c.rules.deal(d)->nights && !c.whyNoDeal(f, *c.rules.deal(d))) { c.strike(f, d); break; }
  if (s.factions[kPlayer].funds > 70 && s.deals.size() < 2) for (int f = 1; f < int(s.factions.size()); f++) for (auto& d : c.rules.factions[size_t(f)].deals) if (!c.whyNoDeal(f, *c.rules.deal(d)) && c.rules.deal(d)->scandal < 20) { c.strike(f, d); break; }
  for (int f = 1; f < int(s.factions.size()); f++) c.annex(f);
  // Somebody is on their way here: that comes first.
  int siege = -1;
  for (auto& p : s.pending) if (p.faction != kPlayer && p.to >= 0 && s.districts[size_t(p.to)].owner == kPlayer) siege = p.to;
  for (size_t i = 0; i < go.size(); i++) {
    if (siege < 0 && best == -2) break;
    if (siege >= 0) { if (s.heroes[size_t(go[i])].at == siege || !c.setTask(go[i], Task::Move, siege)) c.setTask(go[i], Task::Guard); continue; }
    if (best >= 0 && c.setTask(go[i], Task::Move, best)) { s.heroes[size_t(go[i])].bring = s.districts[size_t(s.heroes[size_t(go[i])].at)].squads.size() > 2; continue; } c.setTask(go[i], i % 2 ? Task::Rally : Task::Guard);
  }
  for (size_t i = team; i < up.size(); i++) if (!c.setTask(up[i], Task::Search)) c.setTask(up[i], Task::Rally);
  if (s.night % 3 == 0) planBuilding(c, way);   // every third night the money goes into bricks first
  // Squads for whoever has the fewest.
  for (int n = 0; n < 6; n++) {
    int thin = -1;
    for (size_t d = 0; d < s.districts.size(); d++) if (s.districts[d].owner == kPlayer && s.districts[d].unrest <= 60 && (thin < 0 || s.districts[d].squads.size() < s.districts[size_t(thin)].squads.size())) thin = int(d);
    if (const int home = c.homeOf(kPlayer); c.way() && home >= 0 && s.districts[size_t(home)].squads.size() < 4 && s.districts[size_t(home)].unrest <= 60) thin = home;
    else if (c.way()) { float least = 1e9f; for (size_t d = 0; d < s.districts.size(); d++) { bool front = false; for (int k : c.rules.links[d]) front |= s.districts[size_t(k)].owner > kPlayer; const float v = float(s.districts[d].squads.size()) - (c.rules.districts[d].landmark.empty() ? 0 : 1.5f) + (front ? 0 : 4); if (s.districts[d].owner == kPlayer && s.districts[d].unrest <= 60 && v < least) { least = v; thin = int(d); } } }
    const Troop* pick = nullptr;
    for (auto& t : c.rules.troops) if (thin >= 0 && !c.whyNot(t, thin) && (!pick || t.strength > pick->strength)) pick = &t;
    if (!pick || c.income(kPlayer) < 4) break;
    c.hire(pick->id, thin);
  }
  planBuilding(c, way);
}

}  // namespace neo
