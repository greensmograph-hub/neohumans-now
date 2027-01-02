// The player's institution: what it builds, what it mends, and what it becomes by that.
// Small functions called from the night (night.cpp) and the screen; the data is institution.txt.
#include <cmath>
#include <cstdlib>
#include "campaign/campaign.h"

namespace neo {
namespace {
template <class V, class T> bool holds(const V& v, const T& x) { return std::find(v.begin(), v.end(), x) != v.end(); }
float sum(const std::vector<Effect>& e, const std::string& what) { float v = 0; for (auto& [k, n] : e) if (k == what) v += n; return v; }
constexpr int kNamed = 3, kAhead = 2;              // points to be called something, and how far in front
constexpr int kCrew = 14;                          // how much of a building goes up in a night by itself
}  // namespace

const char* pathId(Path p) { static const char* const ids[] = {"future", "kin", "rule", ""}; return ids[size_t(p)]; }
Path pathFrom(const std::string& id) { for (int i = 0; i < kPaths; i++) if (id == pathId(Path(i))) return Path(i); return Path::None; }

std::string writeScars(const std::vector<Scar>& s) {
  std::string o;
  for (auto& x : s) o += (o.empty() ? "" : ", ") + std::to_string(x.building) + ":" + std::to_string(x.lost);
  return o;
}
std::vector<Scar> readScars(const std::vector<std::string>& v) {
  std::vector<Scar> out;
  for (auto& x : v) { const size_t c = x.find(':'); if (c != std::string::npos && out.size() < 24) out.push_back({std::clamp(std::atoi(x.c_str()), 0, 9999), std::clamp(std::atoi(x.c_str() + c + 1), 0, 100)}); }
  return out;
}

// ------------------------------------------------------------------ the data
const Work* CampaignRules::work(const std::string& id) const { for (auto& w : works) if (w.id == id) return &w; return nullptr; }
const Wing* CampaignRules::wing(const std::string& id) const { for (auto& w : wings) if (w.id == id) return &w; return nullptr; }

bool readInstitution(const DataBlock& b, CampaignRules& r, std::vector<std::string>& errors) {
  auto known = [&](std::initializer_list<const char*> keys) { for (auto& kv : b.values) if (std::none_of(keys.begin(), keys.end(), [&](const char* k) { return kv.first == k; })) errors.push_back(b.where + ": unknown key '" + kv.first + "'"); };
  auto path = [&](const char* key) { const std::string p = b.str(key); if (!p.empty() && pathFrom(p) == Path::None) errors.push_back(b.where + ": unknown path '" + p + "'"); return pathFrom(p); };
  const std::string name = b.str("name", b.id), text = b.str("text");
  if (b.type == "work") {
    known({"name", "text", "path", "points", "needs", "shape", "cost", "here", "effects", "captives"});
    Work w;
    w.id = b.id; w.name = name; w.text = text; w.shape = b.str("shape", b.id); w.path = path("path"); w.points = b.integer("points"); w.needs = b.integer("needs"); w.cost = b.num("cost", 20); w.captives = b.str("captives");
    w.effects = readEffects(b.str("effects"), b.where, errors);
    // What it does where it stands has keys of its own.
    for (auto& one : b.list("here")) {
      const size_t sp = one.find(' ');
      const std::string key = one.substr(0, sp);
      if (sp == std::string::npos || (key != "income" && key != "calm" && key != "belief" && key != "guard")) { errors.push_back(b.where + ": unknown effect here '" + one + "'"); continue; }
      w.here.push_back({key, float(std::atof(one.c_str() + sp))});
    }
    r.works.push_back(std::move(w));
    return true;
  }
  if (b.type == "wing") {
    known({"name", "text", "path", "points", "needs", "after", "cost", "effects"});
    r.wings.push_back({b.id, name, text, path("path"), b.integer("points"), b.integer("needs"), b.integer("after"), b.num("cost", 20), readEffects(b.str("effects"), b.where, errors)});
    return true;
  }
  if (b.type == "stand") {
    known({"name", "word", "path", "also", "text", "cost", "effects", "neglect", "doubt", "envy", "uprising", "control", "feared"});
    Stand s;
    s.id = b.id; s.name = name; s.word = b.str("word", name); s.text = text; s.cost = b.str("cost"); s.path = path("path"); s.also = path("also");
    if (s.path == Path::None) errors.push_back(b.where + ": a stand needs a path");
    s.effects = readEffects(b.str("effects"), b.where, errors);
    s.neglect = b.integer("neglect"); s.doubt = b.integer("doubt"); s.envy = b.integer("envy"); s.uprising = b.integer("uprising"); s.control = b.flag("control"); s.feared = b.flag("feared");
    r.stands.push_back(std::move(s));
    return true;
  }
  return false;
}

// ------------------------------------------------------------------ looking
const Stand* Campaign::standing() const { for (auto& x : rules.stands) if (x.id == s.stand) return &x; return nullptr; }

float Campaign::trust() const {
  float v = 0;
  for (auto& d : s.districts) if (d.believer == kPlayer) v += float(d.influence);
  return s.districts.empty() ? 0 : v / float(s.districts.size() * size_t(kMostInfluence));
}

float Campaign::built(const std::string& what) const {
  float v = 0;
  for (size_t i = 0; i < s.districts.size(); i++) if (s.districts[i].owner == kPlayer && works(int(i))) if (const Work* w = rules.work(s.districts[i].work)) v += sum(w->effects, what);
  for (auto& id : s.wings) if (const Wing* w = rules.wing(id)) v += sum(w->effects, what);
  if (const Stand* x = standing()) v += sum(x->effects, what);
  return v;
}
float Campaign::here(int at, const std::string& what) const {
  const DistrictState& d = s.districts[size_t(at)];
  const Work* w = d.owner == kPlayer && works(at) ? rules.work(d.work) : nullptr;
  return w ? sum(w->here, what) : 0;
}
float Campaign::wear(int at) const { return (1 - float(s.districts[size_t(at)].damage) / 250) * (1 + here(at, "income") / 100); }
int Campaign::walls(int at) const { return std::min(kMostFort, s.districts[size_t(at)].fort + int(here(at, "guard"))); }
float Campaign::envy(int at) const {
  const Stand* x = standing();
  return x && s.districts[size_t(at)].owner == kPlayer && works(at) ? 1 + float(x->envy) / 100 : 1;
}

std::string Campaign::rank() const {
  static const char* const names[] = {"A Hideout", "A Field Station", "A Headquarters", "An Institution"};
  return names[std::min<size_t>(3, s.wings.size() / 2)];
}

// ------------------------------------------------------------------ building
const char* Campaign::whyNot(const Work& w, int at) const {
  const DistrictState& d = s.districts[size_t(at)];
  if (d.owner != kPlayer) return "Only in your own districts.";
  if (at == home()) return "Your headquarters stands here.";
  if (d.work == w.id) return "It stands here already.";
  if (!d.plan.empty()) return "Something is going up here already.";
  if (w.path != Path::None && s.sway[size_t(w.path)] < w.needs) return w.path == Path::Future ? "You have not built enough for the future yet." : w.path == Path::Kin ? "You have not done enough for your own kind yet." : "You have not taken enough control yet.";
  if (s.factions[kPlayer].funds < w.cost) return "Not enough funds.";
  return nullptr;
}
bool Campaign::plan(const std::string& id, int at) {
  const Work* w = rules.work(id);
  if (!w || s.phase != Phase::Orders || at < 0 || whyNot(*w, at)) return false;
  s.factions[kPlayer].funds -= w->cost;
  DistrictState& d = s.districts[size_t(at)];
  // Tearing something down is a decision as well.
  if (const Work* old = rules.work(d.work); old && old->path != Path::None) swing(old->path, -old->points);
  d.work.clear(); d.plan = id; d.raised = 0;
  return true;
}
const char* Campaign::whyNot(const Wing& w) const {
  const int at = home();
  if (holds(s.wings, w.id)) return "It stands already.";
  if (at < 0 || s.districts[size_t(at)].owner != kPlayer) return "You have lost your headquarters.";
  if (!s.wing.empty()) return "One wing at a time.";
  if (int(s.wings.size()) < w.after) return "The headquarters is too small for it yet.";
  if (w.path != Path::None && s.sway[size_t(w.path)] < w.needs) return "That is not who you are. Not yet.";
  if (s.factions[kPlayer].funds < w.cost) return "Not enough funds.";
  return nullptr;
}
bool Campaign::raise(const std::string& id) {
  const Wing* w = rules.wing(id);
  if (!w || s.phase != Phase::Orders || whyNot(*w)) return false;
  s.factions[kPlayer].funds -= w->cost;
  s.wing = id;
  s.districts[size_t(home())].raised = 0;
  return true;
}
void Campaign::finishBuilding(int at) {
  DistrictState& d = s.districts[size_t(at)];
  d.raised = 0;
  const std::string place = rules.districts[size_t(at)].name;
  if (at == home() && !s.wing.empty()) {
    const std::string before = rank();
    const Wing* w = rules.wing(s.wing);
    s.wings.push_back(std::exchange(s.wing, ""));
    say("Your headquarters has a new wing: " + w->name + ". " + w->text, 1, at);
    if (rank() != before) say("It is not what it was. People have started to call it a proper place: " + rank() + ".", 1, at);
    swing(w->path, w->points);
  } else if (const Work* w = rules.work(d.plan)) {
    d.work = std::exchange(d.plan, "");
    push(at, kPlayer, w->path == Path::Rule ? 0 : 2);
    say("Finished in " + place + ": " + w->name + ". " + w->text, 1, at);
    if (w->path == Path::None) { if (s.sway[size_t(Path::Rule)] > 0) swing(Path::Rule, -1); } else swing(w->path, w->points);
  }
}

// ------------------------------------------------------------------ what it turns into
void Campaign::swing(Path p, int points) {
  if (p == Path::None || !points) return;
  int& v = s.sway[size_t(p)];
  v = std::clamp(v + points, 0, 99);
  nameIt();
}
void Campaign::nameIt() {
  int top = 0;
  for (int i = 1; i < kPaths; i++) if (s.sway[i] > s.sway[top]) top = i;
  int next = top == 0 ? 1 : 0;
  for (int i = 0; i < kPaths; i++) if (i != top && s.sway[i] > s.sway[next]) next = i;
  const Stand* now = nullptr;
  for (auto& x : rules.stands) {
    const int p = int(x.path), q = int(x.also);
    if (x.also == Path::None ? p == top && s.sway[top] >= kNamed && s.sway[top] - s.sway[next] >= kAhead
                             : ((p == top && q == next) || (p == next && q == top)) && s.sway[next] >= kNamed && s.sway[top] - s.sway[next] < kAhead) now = &x;
  }
  // A name sticks until there are too few points to carry it, so that one vote does not turn everything.
  if (!now) { if (const Stand* x = standing(); x && s.sway[size_t(x->path)] >= kNamed - 1) return; }
  const std::string id = now ? now->id : "";
  if (id == s.stand) return;
  const Stand* was = standing();
  s.stand = id;
  s.path = now ? pathId(now->path) : "";
  if (now) say("They have a new name for you: " + now->word + ". " + now->text + " " + now->cost, now->path == Path::Rule ? -1 : 1);
  else if (was) say("Nobody calls you " + was->word + " any more. What you are now is up to you.", 1);
}
const char* Campaign::whyNotFound() const { return !s.belief.empty() ? "That has been said." : s.night > 2 ? "It is too late for speeches. They go by what you do now." : nullptr; }
bool Campaign::found(Path p) {
  if (p == Path::None || s.phase != Phase::Orders || whyNotFound()) return false;
  s.belief = pathId(p);
  swing(p, 1);
  return true;
}

// ------------------------------------------------------------------ damage
void Campaign::hurt(int at, int damage) {
  DistrictState& d = s.districts[size_t(at)];
  const int was = d.damage;
  d.damage = std::clamp(d.damage + damage, 0, 100);
  // Less damage means less of every broken building.
  if (d.damage < was) { for (auto& x : d.scars) x.lost = x.lost * d.damage / std::max(1, was); d.scars.erase(std::remove_if(d.scars.begin(), d.scars.end(), [](auto& x) { return x.lost < 8; }), d.scars.end()); }
}
void Campaign::wreck(const Battle& b, const Result& x) {
  DistrictState& d = s.districts[size_t(b.at)];
  if (x.fought) {
    int all = 0;
    for (auto& k : x.scars) all += k.lost;
    d.scars = x.scars;
    d.damage = std::clamp(std::max(all / 4, d.damage * 3 / 4), 0, 100);   // four buildings flattened is as bad as it gets
  } else hurt(b.at, b.threat >= 0 ? 30 : 6 + 2 * int(std::min<size_t>(6, b.theirs.size())));
  // Those who are beaten where there is a place to put them.
  if (!x.won || b.threat >= 0) return;
  for (size_t i = 0; i < s.districts.size(); i++) if (const Work* w = s.districts[i].owner == kPlayer && works(int(i)) ? rules.work(s.districts[i].work) : nullptr; w && !w->captives.empty()) {
    if (const Troop* t = rules.troop(w->captives)) { station(kPlayer, int(i), {t->id}); say("The prisoners from " + rules.districts[size_t(b.at)].name + " went to " + w->name + ". A squad of " + t->name + " came out.", 0, int(i)); }
    break;
  }
}

std::vector<int> Campaign::crewAt(int at) const {
  std::vector<int> out;
  for (size_t i = 0; i < s.heroes.size(); i++) if (s.heroes[i].at == at && !s.heroes[i].away && s.heroes[i].task != Task::Move && int(out.size()) < kHeroesPerBattle) out.push_back(int(i));
  return out;
}
const char* Campaign::whyNotRebuild(int at) const {
  const DistrictState& d = s.districts[size_t(at)];
  if (d.owner != kPlayer) return "Only in your own districts.";
  if (threatAt(at) >= 0) return "Not with that standing in the street.";
  if (d.damage < 5 && !building(at) && (at == home() || !d.work.empty())) return "Nothing is broken here.";
  if (holds(s.spent, "rebuild " + rules.districts[size_t(at)].id)) return "Done for tonight.";
  if (crewAt(at).empty()) return "None of your heroes is here. Send some first, they can start tomorrow.";
  return nullptr;
}
std::vector<std::string> Campaign::raid(int at) const {
  const DistrictState& d = s.districts[size_t(at)];
  Rng r(s.seed * 97u + uint32_t(s.night) * 31u + uint32_t(at));
  std::vector<int> near;
  for (int n : rules.links[size_t(at)]) if (const int f = s.districts[size_t(n)].owner; f > kPlayer && s.factions[size_t(f)].truce <= 0 && s.factions[size_t(f)].asleep <= 0) near.push_back(f);
  if (!r.chance(near.empty() ? float(d.unrest) / 120 : .55f + float(d.unrest) / 200)) return {};
  const Stand* x = standing();
  std::string who = near.empty() ? "" : rules.factions[size_t(near[size_t(r.range(0, int(near.size()) - 1))])].id;
  if (near.empty() && x && x->uprising) who = "resistance";
  const Troop* pick = nullptr;
  for (auto& t : rules.troops) {
    if (who == "resistance" ? t.id == who : who.empty() ? t.id == "looters" : t.faction == who && !t.champion && t.from <= s.night) if (!pick || t.cost < pick->cost) pick = &t;
  }
  return pick ? std::vector<std::string>(size_t(1 + (s.night > 8)), pick->id) : std::vector<std::string>{};
}
void Campaign::rebuilt(int at, const Rebuilt& x) {
  if (s.phase != Phase::Orders || at < 0 || at >= int(s.districts.size())) return;
  DistrictState& d = s.districts[size_t(at)];
  const std::string place = rules.districts[size_t(at)].name;
  const std::vector<int> crew = crewAt(at);
  s.spent.push_back("rebuild " + rules.districts[size_t(at)].id);
  if (!x.chosen.empty()) plan(x.chosen, at);
  const int before = d.damage;
  d.scars = x.scars;
  d.damage = std::clamp(int(std::lround(float(d.damage) * (1 - clamp01(x.mended)))), 0, 100);
  // People believe in whoever turned up with a shovel.
  const int mended = before - d.damage;
  push(at, kPlayer, std::min(3, (mended + 10) / 20) + std::min(2, x.saved / 2));
  d.unrest = std::max(0, d.unrest - mended / 2);
  if (mended > 0) say(d.damage < 5 ? place + " is whole again. You did it with your own hands, and everybody saw." : "You put part of " + place + " back up. " + std::to_string(d.damage) + "% is still broken.", 1, at);
  if (building(at)) { d.raised = std::max(d.raised, int(clamp01(x.raised) * 100)); if (d.raised >= 100) finishBuilding(at); }
  if (!x.held) say("They drove you off the building site in " + place + ".", -1, at);
  for (size_t i = 0; i < crew.size(); i++) if (i < x.heroDown.size() && x.heroDown[i]) sendHome(s.heroes[size_t(crew[i])], 1);
  look();
}

// ------------------------------------------------------------------ the night, and the morning
// Under somebody who rules by force, the places held most lightly have had enough.
void Campaign::riseUp(Rng& r) {
  const Stand* x = standing();
  const Troop* t = rules.troop("resistance");
  if (!x || !x->uprising || !t || !r.chance(float(x->uprising) / 100)) return;
  int at = -1;
  float least = 1e9f;
  for (size_t i = 0; i < s.districts.size(); i++) {
    const DistrictState& d = s.districts[i];
    if (d.owner != kPlayer || int(i) == home() || threatAt(int(i)) >= 0) continue;
    const float held = strength(d.squads, kPlayer, int(i)) - float(d.unrest) * .1f + r.range(0.f, 6.f);
    if (held < least) { least = held; at = int(i); }
  }
  if (at < 0) return;
  s.pending.push_back({kNobody, at, at, std::vector<std::string>(size_t(std::min(5, 1 + s.night / 5)), t->id), {}});
}

void Campaign::buildOn(Rng& r) {
  const Stand* x = standing();
  for (size_t i = 0; i < s.districts.size(); i++) {
    DistrictState& d = s.districts[i];
    if (d.owner != kPlayer) { if (d.damage) hurt(int(i), d.owner < 0 ? -2 : -4); continue; }
    int hands = 0, skill = 0;
    for (auto& h : s.heroes) if (h.at == int(i) && !h.away && h.task == Task::Rebuild) { hands++; skill += int(mendRate(h)); }
    if (holds(s.spent, "rebuild " + rules.districts[i].id)) hands = skill = 0;   // they have done their bit tonight
    const int was = d.damage;
    if (d.damage) hurt(int(i), -skill - (d.believer == kPlayer && d.influence >= kBelieves ? 5 : 2));   // people build for themselves where they trust you
    if (was && !d.damage) say(rules.districts[i].name + " is whole again.", 1, int(i));
    if (hands && was) push(int(i), kPlayer, 1);
    if (building(int(i)) && d.damage < 60 && (d.raised += kCrew + skill * 3 / 2) >= 100) finishBuilding(int(i));
    if (hands && !d.damage && !building(int(i))) for (auto& h : s.heroes) if (h.at == int(i) && h.task == Task::Rebuild) h.task = Task::Guard;
    // What a work does where it stands.
    d.unrest = std::max(std::clamp(d.unrest - int(here(int(i), "calm")), 0, 100), d.damage / 5);
    push(int(i), kPlayer, int(here(int(i), "belief")));
    if (d.damage >= 50 && r.chance(.3f)) push(int(i), kPlayer, -1);   // nobody came
    const Work* w = rules.work(d.work);
    if (!x || (w && w->path != Path::None && (w->path == x->path || w->path == x->also)) || int(i) == home()) continue;
    d.unrest = std::min(100, d.unrest + x->neglect);
    if (r.chance(float(x->doubt) / 100)) push(int(i), kPlayer, -1);
  }
}

// For tests and the balance tool: builds what it can afford, towards one way or for everybody.
void planBuilding(Campaign& c, Path way) {
  CampaignState& s = c.s;
  for (int h = 0; h < int(s.heroes.size()); h++) if (auto& x = s.heroes[size_t(h)]; !x.away && x.task == Task::Guard && (s.districts[size_t(x.at)].damage >= 15 || c.building(x.at))) c.setTask(h, Task::Rebuild);
  if (s.factions[kPlayer].funds < 30) return;
  const Wing* wing = nullptr;
  for (auto& w : c.rules.wings) if (!c.whyNot(w) && (w.path == Path::None || w.path == way) && (!wing || w.cost < wing->cost)) wing = &w;
  if (wing) c.raise(wing->id);
  for (size_t i = 0; i < s.districts.size(); i++) {
    if (s.districts[i].owner != kPlayer || !s.districts[i].work.empty() || s.districts[i].influence < kBelieves) continue;
    const Work* best = nullptr;
    for (auto& w : c.rules.works) if (w.path == way && !c.whyNot(w, int(i)) && (!best || w.cost > best->cost)) best = &w;
    if (best && s.factions[kPlayer].funds > best->cost + 10) { c.plan(best->id, int(i)); break; }
  }
}

}  // namespace neo
