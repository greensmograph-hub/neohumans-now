// Minions on the map: squads that march by themselves, what they carry, what they have been through, and
// the workers. For every faction alike. Small functions called from the night (night.cpp) and the screen;
// the data is army.txt.
#include <algorithm>
#include <cmath>
#include <set>
#include "campaign/campaign.h"

namespace neo {
namespace {
template <class V, class T> bool holds(const V& v, const T& x) { return std::find(v.begin(), v.end(), x) != v.end(); }
std::vector<std::string> parts(const std::string& squad) {
  std::vector<std::string> out;
  for (size_t at = 0, c; at <= squad.size(); at = c + 1) { c = std::min(squad.find('+', at), squad.size()); out.push_back(squad.substr(at, c - at)); }
  return out;
}
}  // namespace

// ------------------------------------------------------------------ the data
const Kit* CampaignRules::kit(const std::string& id) const { for (auto& k : kits) if (k.id == id) return &k; return nullptr; }
const Way* CampaignRules::way(const std::string& id) const { for (auto& w : ways) if (w.id == id) return &w; return nullptr; }

bool readArmy(const DataBlock& b, CampaignRules& r, std::vector<std::string>& errors) {
  auto known = [&](std::initializer_list<const char*> keys) { for (auto& kv : b.values) if (std::none_of(keys.begin(), keys.end(), [&](const char* k) { return kv.first == k; })) errors.push_back(b.where + ": unknown key '" + kv.first + "'"); };
  auto words = [](const std::string& s) { std::vector<std::string> out; for (size_t at = 0, c; at <= s.size(); at = c + 1) { c = std::min(s.find(' ', at), s.size()); if (c > at) out.push_back(s.substr(at, c - at)); } return out; };
  if (b.type == "kit") {
    known({"name", "slot", "for", "text", "swap", "of", "add", "needs", "from", "cost", "strength", "upkeep", "grade", "swift"});
    Kit k;
    k.id = b.id; k.name = b.str("name", b.id); k.text = b.str("text"); k.needs = b.str("needs"); k.who = b.list("for"); k.of = b.list("of"); k.add = words(b.str("add"));
    const std::string slot = b.str("slot");
    if (slot == "weapons") k.slot = Kit::Weapons; else if (slot == "vehicle") k.slot = Kit::Vehicle; else if (slot == "rank") k.slot = Kit::Rank; else if (slot == "collar") k.slot = Kit::Collar; else errors.push_back(b.where + ": slot is weapons, vehicle, rank or collar");
    if (const auto s = words(b.str("swap")); s.size() == 2) { k.swap = s[0]; k.swaps = std::max(1, std::atoi(s[1].c_str())); } else if (!s.empty()) errors.push_back(b.where + ": swap needs a unit and how many");
    k.from = b.integer("from"); k.cost = b.num("cost"); k.strength = b.num("strength"); k.upkeep = b.num("upkeep"); k.grade = b.integer("grade"); k.swift = b.flag("swift");
    if (b.id.find('+') != std::string::npos) errors.push_back(b.where + ": no + in the name of a kit");
    r.kits.push_back(std::move(k));
    return true;
  }
  if (b.type == "way") {
    known({"name", "text", "heroes", "most", "funds", "crews", "squads", "done", "effects"});
    Way w;
    w.id = b.id; w.name = b.str("name", b.id); w.text = b.str("text"); w.heroes = std::max(0, b.integer("heroes", 4)); w.most = std::max(0, b.integer("most", 99)); w.funds = b.num("funds"); w.crews = std::clamp(b.integer("crews", 1), 0, kMostCrews);
    w.squads = b.list("squads"); w.done = b.list("done"); w.effects = readEffects(b.str("effects"), b.where, errors);
    r.ways.push_back(std::move(w));
    return true;
  }
  return false;
}
void checkArmy(const CampaignRules& r, std::vector<std::string>& errors) {
  for (auto& k : r.kits) if (!k.needs.empty() && !r.project(k.needs)) errors.push_back("kit " + k.id + ": there is no project '" + k.needs + "'");
  for (auto& w : r.ways) {
    for (auto& q : w.squads) if (!r.troop(q)) errors.push_back("way " + w.id + ": there is no squad '" + q + "'");
    for (auto& p : w.done) if (!r.project(p)) errors.push_back("way " + w.id + ": there is no project '" + p + "'");
  }
}

const Troop* CampaignRules::outfit(const std::string& id) const {
  if (const auto i = outfits.find(id); i != outfits.end()) return &i->second;
  const auto p = parts(id);
  const Troop* base = p[0].empty() ? nullptr : troop(p[0]);
  if (!base || p.size() > 5) return nullptr;
  Troop t = *base;
  t.id = id;
  std::string rank, gear;
  int last = -1;
  for (size_t i = 1; i < p.size(); i++) {
    const Kit* k = kit(p[i]);
    if (!k || int(k->slot) <= last) return nullptr;   // one of each, and always in the same order
    last = k->slot;
    int left = k->swaps;
    for (size_t u = t.units.size(); u-- > 0 && left > 0;) if (holds(k->of, t.units[u])) { t.units[u] = k->swap; left--; }
    t.units.insert(t.units.end(), k->add.begin(), k->add.end());
    t.strength += k->strength; t.cost += k->cost; t.upkeep += k->upkeep; t.grade += k->grade; t.swift |= k->swift;
    if (k->slot == Kit::Rank) rank = k->name + " "; else gear += (gear.empty() ? "" : ", ") + k->name;
    t.text += (t.text.empty() ? "" : " ") + k->text;
  }
  t.name = rank + t.name + (gear.empty() ? "" : " (" + gear + ")");
  return &outfits.emplace(id, std::move(t)).first->second;
}
std::string CampaignRules::withKit(const std::string& squad, const Kit& k) const {
  auto p = parts(squad);
  std::vector<std::string> by(4);
  for (size_t i = 1; i < p.size(); i++) if (const Kit* o = kit(p[i])) by[size_t(o->slot)] = o->id;
  by[size_t(k.slot)] = k.id;
  std::string out = p[0];
  for (auto& x : by) if (!x.empty()) out += "+" + x;
  return out;
}
bool CampaignRules::fits(const Kit& k, const std::string& squad, int f) const {
  const auto p = parts(squad);
  const Troop* t = troop(p[0]);
  if (!t || f < 0 || t->champion || !t->villain.empty() || holds(p, k.id) || (t->rides && k.slot == Kit::Vehicle)) return false;
  const Faction& who = factions[size_t(f)];
  // A people that is not human has things of its own, and no use for anybody else's.
  const std::string kind = f == 0 ? "player" : !who.people.empty() ? who.people : who.hidden ? "hidden" : who.street ? "street" : who.id;
  if (!holds(k.who, kind) && !holds(k.who, who.id)) return false;
  return k.swap.empty() || std::any_of(t->units.begin(), t->units.end(), [&](auto& u) { return holds(k.of, u); });
}

// ------------------------------------------------------------------ marching
std::vector<int> Campaign::marchReach(int from, bool quick) const {
  if (from < 0 || s.districts[size_t(from)].owner != kPlayer) return {};
  std::set<int> out;
  std::vector<int> mine{from};   // as for heroes: through your own districts there is no end to it
  for (size_t k = 0; k < mine.size(); k++) for (int n : rules.links[size_t(mine[k])]) if (s.districts[size_t(n)].owner == kPlayer && !holds(mine, n)) mine.push_back(n);
  // A front is a front: they can attack from any place of yours they get to.
  for (int at : mine) { out.insert(at); for (int n : rules.links[size_t(at)]) { out.insert(n); if (quick) for (int m : rules.links[size_t(n)]) out.insert(m); } }
  out.erase(from);
  return {out.begin(), out.end()};
}
std::vector<int> Campaign::bound(int at) const {
  const auto& here = s.districts[size_t(at)].squads;
  std::vector<int> to(here.size(), -1);
  for (auto& m : s.marches) if (m.from == at) for (auto& q : m.squads) for (size_t i = 0; i < here.size(); i++) if (to[i] < 0 && here[i] == q) { to[i] = m.to; break; }
  return to;
}
void Campaign::arrange(int from, const std::vector<int>& to) {
  s.marches.erase(std::remove_if(s.marches.begin(), s.marches.end(), [&](const March& m) { return m.from == from; }), s.marches.end());
  const auto& here = s.districts[size_t(from)].squads;
  for (size_t i = 0; i < here.size() && i < to.size(); i++) if (to[i] >= 0) {
    auto m = std::find_if(s.marches.begin(), s.marches.end(), [&](const March& x) { return x.from == from && x.to == to[i]; });
    if (m == s.marches.end()) { s.marches.push_back({from, to[i], {}}); m = s.marches.end() - 1; }
    m->squads.push_back(here[i]);
  }
}
bool Campaign::march(int from, const std::vector<size_t>& picks, int to) {
  if (s.phase != Phase::Orders || from < 0 || from >= int(s.districts.size()) || s.districts[size_t(from)].owner != kPlayer || picks.empty()) return false;
  const auto& here = s.districts[size_t(from)].squads;
  bool quick = true;
  for (size_t i : picks) { if (i >= here.size()) return false; quick = quick && swift(here[i]); }
  if (to != from && !holds(marchReach(from, quick), to)) return false;
  auto where = bound(from);
  for (size_t i : picks) where[i] = to == from ? -1 : to;
  arrange(from, where);
  return true;
}
std::vector<Attack> Campaign::takeMarches() {
  std::vector<Attack> out;
  for (auto& m : s.marches) {
    if (m.from < 0 || m.to < 0 || s.districts[size_t(m.from)].owner != kPlayer) continue;
    Attack a{kPlayer, m.from, m.to, {}, {}};
    auto& here = s.districts[size_t(m.from)].squads;
    for (auto& q : m.squads) if (auto i = std::find(here.begin(), here.end(), q); i != here.end()) { a.squads.push_back(q); here.erase(i); }
    if (!a.squads.empty()) out.push_back(std::move(a));
  }
  s.marches.clear();
  return out;
}
// Everybody bound for the same place arrives together, as far as there is room in one battle.
void Campaign::join(std::vector<Attack>& mine, std::vector<Attack> squads) const {
  for (auto& a : squads) for (auto& q : a.squads) {
    auto with = std::find_if(mine.begin(), mine.end(), [&](const Attack& x) { return x.to == a.to && x.squads.size() < size_t(kMostSquads); });
    if (with == mine.end()) { mine.push_back({kPlayer, a.from, a.to, {}, {}}); with = mine.end() - 1; }
    with->squads.push_back(q);
  }
}

// ------------------------------------------------------------------ equipment and experience
float Campaign::upkeepOf(const std::vector<std::string>& squads) const { float v = 0; for (auto& q : squads) { const Troop* t = rules.troop(q); v += t ? t->upkeep : 1; } return v; }

float Campaign::supply() const { int n = 0; for (auto& d : s.districts) if (d.owner == kPlayer) n += int(d.squads.size()); return 1 + .045f * float(std::max(0, n - 6)); }

const char* Campaign::whyNotKit(const Kit& k, int at, size_t i) const {
  const DistrictState& d = s.districts[size_t(at)];
  if (d.owner != kPlayer || i >= d.squads.size()) return "Only for your own squads.";
  if (k.slot == Kit::Rank) return "That has to be earned.";
  if (k.slot == Kit::Collar) return "Only the lab fits those.";
  if (!rules.fits(k, d.squads[i], kPlayer)) return "Nobody in this squad can use it.";
  if (!k.needs.empty() && !holds(s.done, k.needs)) return "Needs a project first.";
  if (d.unrest > 60) return "Too much unrest here.";
  if (s.factions[kPlayer].funds + .01f < kitCost(k)) return "Not enough funds.";
  return nullptr;
}
bool Campaign::giveKit(const std::string& id, int at, size_t i) {
  const Kit* k = rules.kit(id);
  if (!k || s.phase != Phase::Orders || at < 0 || whyNotKit(*k, at, i)) return false;
  const auto to = bound(at);
  s.factions[kPlayer].funds -= kitCost(*k);
  auto& q = s.districts[size_t(at)].squads[i];
  q = rules.withKit(q, *k);
  arrange(at, to);
  look();
  return true;
}
void Campaign::season(std::vector<std::string>& squads, int f, Rng& r) {
  for (auto& q : squads) {
    const Kit* now = nullptr;
    for (auto& x : parts(q)) if (const Kit* k = rules.kit(x); k && k->slot == Kit::Rank) now = k;
    // Ranks come in the order of the file, each harder to get than the one before.
    const Kit* next = nullptr;
    float chance = .6f;
    bool past = !now;
    for (auto& k : rules.kits) if (k.slot == Kit::Rank) { if (past) { next = &k; break; } chance *= .6f; past = &k == now; }
    if (!next || !rules.fits(*next, q, f) || !r.chance(chance)) continue;
    q = rules.withKit(q, *next);
    if (f == kPlayer) say("Word from the field: " + rules.troop(q)->name + ". They have earned it.", 1);
  }
}
void Campaign::equip(int f, Rng& r) {
  FactionState& me = s.factions[size_t(f)];
  std::vector<std::pair<int, size_t>> squads;
  for (size_t i = 0; i < s.districts.size(); i++) if (s.districts[i].owner == f) for (size_t q = 0; q < s.districts[i].squads.size(); q++) squads.push_back({int(i), q});
  if (squads.empty()) return;
  for (int n = 0; n < 2; n++) {
    const auto [at, i] = squads[size_t(r.range(0, int(squads.size()) - 1))];
    std::string& q = s.districts[size_t(at)].squads[i];
    for (auto& k : rules.kits) if (k.slot != Kit::Rank && k.from <= s.night + rules.ahead && me.funds >= k.cost * 1.3f && rules.fits(k, q, f) && r.chance(.5f)) { me.funds -= k.cost; q = rules.withKit(q, k); break; }
  }
  // Workers pay for themselves sooner or later, so they come out of what is left.
  int best = -1;
  for (size_t i = 0; i < s.districts.size(); i++) if (const DistrictState& d = s.districts[i]; d.owner == f && d.crews < kMostCrews && d.unrest < 50 && (best < 0 || d.crews < s.districts[size_t(best)].crews)) best = int(i);
  if (best < 0 || me.funds < crewCost(best) * 1.5f || !r.chance(.18f)) return;
  DistrictState& d = s.districts[size_t(best)];
  me.funds -= crewCost(best);
  d.crews++;
  d.job = d.unrest > 30 ? Job::Build : !rules.districts[size_t(best)].landmark.empty() && d.fort < kMostFort ? Job::DigIn : Job::Earn;
}

// ------------------------------------------------------------------ workers
const char* Campaign::whyNotCrew(int at) const {
  const DistrictState& d = s.districts[size_t(at)];
  if (d.owner != kPlayer) return "Only in your own districts.";
  if (d.crews >= kMostCrews) return "There is no work for more.";
  if (d.unrest > 60) return "Too much unrest here.";
  if (s.factions[kPlayer].funds + .01f < crewCost(at)) return "Not enough funds.";
  return nullptr;
}
bool Campaign::hireCrew(int at) {
  if (s.phase != Phase::Orders || at < 0 || whyNotCrew(at)) return false;
  s.factions[kPlayer].funds -= crewCost(at);
  s.districts[size_t(at)].crews++;
  return true;
}
bool Campaign::setJob(int at, Job j) {
  if (s.phase != Phase::Orders || at < 0 || s.districts[size_t(at)].owner != kPlayer) return false;
  s.districts[size_t(at)].job = j;
  return true;
}
bool Campaign::handOver(int at, size_t squad, int to) {
  DistrictState& d = s.districts[size_t(at)];
  const int home = to >= 0 && to != d.owner ? homeOf(to) : -1;
  if (home < 0 || squad >= d.squads.size() || s.districts[size_t(home)].squads.size() >= size_t(kMostSquads)) return false;
  s.districts[size_t(home)].squads.push_back(d.squads[squad]);
  d.squads.erase(d.squads.begin() + long(squad));
  return true;
}
int Campaign::crowd(int at) const { const DistrictState& d = s.districts[size_t(at)]; return d.owner < 0 || at == homeOf(d.owner) ? 0 : std::max(0, int(d.squads.size()) - 5) * 4; }

void Campaign::workCrews(Rng& r) {
  for (size_t i = 0; i < s.districts.size(); i++) {
    DistrictState& d = s.districts[i];
    if (d.owner == kPlayer) s.work += .4f * float(crewWork(int(i), Job::Build));
    if (const int n = crewWork(int(i), Job::DigIn); n > 0 && d.fort < kMostFort && r.chance(.14f * float(n))) {
      d.fort++;
      if (d.owner == kPlayer) { say("The workers in " + rules.districts[i].name + " have finished the walls.", 1, int(i)); if (d.fort >= kMostFort) d.job = Job::Earn; }
    }
  }
}

// ------------------------------------------------------------------ a simple player, for tests and the balance tool
constexpr float kHolds = 3.5f;      // squads for each place it has, before it wants another
void planArmy(Campaign& c) {
  CampaignState& s = c.s;
  const size_t n = s.districts.size();
  auto mine = [&](size_t i) { return s.districts[i].owner == kPlayer; };
  for (size_t i = 0; i < n; i++) if (mine(i)) c.setJob(int(i), s.districts[i].unrest > 30 ? Job::Build : c.way() && s.districts[i].fort < kMostFort && !c.rules.districts[i].landmark.empty() ? Job::DigIn : Job::Earn);
  if (s.factions[kPlayer].funds > 35) { int at = -1; for (size_t i = 0; i < n; i++) if (mine(i) && !c.whyNotCrew(int(i)) && (at < 0 || s.districts[i].crews < s.districts[size_t(at)].crews)) at = int(i); if (at >= 0) c.hireCrew(at); }
  if (!c.way()) return;   // with heroes, they lead
  // Everybody who can be spared goes for the one place that is worth it.
  struct Free { int at; size_t i; float strength; };
  std::vector<Free> free;
  for (size_t i = 0; i < n; i++) if (mine(i)) {
    const auto& q = s.districts[i].squads;
    bool front = false;
    for (int k : c.rules.links[i]) front |= s.districts[size_t(k)].owner > kPlayer;
    std::vector<size_t> order(q.size());
    for (size_t k = 0; k < q.size(); k++) order[k] = k;
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return c.rules.troop(q[a])->strength > c.rules.troop(q[b])->strength; });
    // Home is where it all comes from, and somebody always stands there; elsewhere the weakest stay behind.
    const size_t stay = int(i) == c.homeOf(kPlayer) ? std::max<size_t>(front ? 2 : 1, order.size() / 3) : front ? 1 + order.size() / 5 : 0;
    for (size_t k = 0; k + stay < order.size(); k++) free.push_back({int(i), order[k], c.rules.troop(q[order[k]])->strength});
  }
  std::stable_sort(free.begin(), free.end(), [](const Free& a, const Free& b) { return a.strength > b.strength; });
  const float sure = std::max(.15f, .7f - .01f * float(std::max(0, s.night - 50)));
  // Taking more than can be held only feeds them squads.
  size_t all = 0, places = 0;
  for (size_t i = 0; i < n; i++) if (mine(i)) { all += s.districts[i].squads.size(); places++; }
  const bool thin = float(all) < kHolds * float(places);
  for (int wave = 0; wave < (free.size() > 9 ? 2 : 1); wave++) {
    int best = -1;
    float worth = 0;
    std::vector<size_t> who;
    for (size_t t = 0; t < n; t++) {
      const DistrictState& d = s.districts[t];
      const bool beast = c.threatAt(int(t)) >= 0;
      if ((mine(t) && !beast) || (d.owner > kPlayer && !fairGame(c, d.owner)) || std::any_of(s.marches.begin(), s.marches.end(), [&](const March& m) { return m.to == int(t); })) continue;
      const bool villain = std::any_of(d.remembered.begin(), d.remembered.end(), [&](auto& q) { const Troop* x = c.rules.troop(q); return x && !x->villain.empty(); });
      Battle b = c.preview(int(t), {});
      std::vector<size_t> can;
      float odds = 0;
      for (size_t k = 0; k < free.size() && b.ours.size() < size_t(kMostSquads); k++) {
        if (!holds(c.marchReach(free[k].at, false), int(t))) continue;
        can.push_back(k); b.ours.push_back(s.districts[size_t(free[k].at)].squads[free[k].i]);
        odds = c.odds(b);
        if (odds > .85f && (!villain || b.ours.size() >= kCompany)) break;
      }
      if (thin && c.rules.districts[t].landmark.empty() && !villain && !beast) continue;
      if (can.empty() || (villain && can.size() < kCompany)) continue;
      const float v = (c.rules.districts[t].income + (c.rules.districts[t].landmark.empty() ? 0.f : 14.f) + (beast ? 10.f : 0.f) + (villain ? 30.f : 0.f)) * std::max(0.f, odds - sure);
      if (v > worth) { worth = v; best = int(t); who = can; }
    }
    if (best < 0) break;
    std::vector<std::vector<size_t>> from(n);
    for (size_t k : who) from[size_t(free[k].at)].push_back(free[k].i);
    for (size_t i = 0; i < n; i++) if (!from[i].empty()) c.march(int(i), from[i], best);
    for (size_t k = who.size(); k-- > 0;) free.erase(free.begin() + long(who[k]));
  }
  // Those with nobody next door go where there is somebody.
  auto front = [&](size_t i) { return mine(i) && std::any_of(c.rules.links[i].begin(), c.rules.links[i].end(), [&](int k) { return s.districts[size_t(k)].owner > kPlayer; }); };
  std::vector<int> due(n);
  for (auto& f : free) if (!front(size_t(f.at))) {
    int thin = -1;
    auto there = [&](size_t i) { return int(s.districts[i].squads.size()) + due[i] - (c.rules.districts[i].landmark.empty() ? 0 : 2); };
    for (size_t i = 0; i < n; i++) if (front(i) && (thin < 0 || there(i) < there(size_t(thin)))) thin = int(i);
    if (thin >= 0 && c.march(f.at, {f.i}, thin)) due[size_t(thin)]++;
  }
  // Good squads are better than many.
  for (int k = 0; k < 3; k++) {
    float most = 0;
    int at = -1; size_t squad = 0; std::string kit;
    for (size_t i = 0; i < n; i++) if (mine(i)) for (size_t q = 0; q < s.districts[i].squads.size(); q++) for (auto& x : c.rules.kits) if (!c.whyNotKit(x, int(i), q)) {
      bool has = false;   // what they have stays
      for (auto& p : parts(s.districts[i].squads[q])) if (const Kit* o = c.rules.kit(p)) has |= o->slot == x.slot;
      const float v = x.strength / std::max(1.f, x.cost) * (1 - .1f * x.upkeep);
      if (!has && v > most) { most = v; at = int(i); squad = q; kit = x.id; }
    }
    if (at < 0 || c.income(kPlayer) < 3) break;
    c.giveKit(kit, at, squad);
  }
}

}  // namespace neo
