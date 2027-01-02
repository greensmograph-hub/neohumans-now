// Peoples: what makes one faction live by other rules than the next. A [people] in assets/data/peoples.txt is a
// handful of numbers, and any faction can belong to one: where it does well, whether it breeds, what it makes of
// wreckage, a queen it cannot do without, the sea, and the mark it leaves on the land.
#include <algorithm>
#include <iterator>
#include "campaign/campaign.h"

namespace neo {
namespace {
template <class V, class T> bool holds(const V& v, const T& x) { return std::any_of(std::begin(v), std::end(v), [&](auto& y) { return y == x; }); }
}  // namespace

bool readPeople(const DataBlock& b, CampaignRules& r, std::vector<std::string>& errors) {
  if (b.type != "people") return false;
  static const char* const keys[] = {"name", "likes", "liked", "elsewhere", "brood", "nest", "upkeep", "salvage", "orphan", "heir", "shore", "inland", "swims", "spread", "hold", "sour", "marked"};
  for (auto& kv : b.values) if (!holds(keys, kv.first)) errors.push_back(b.where + ": unknown key '" + kv.first + "'");
  People p;
  p.id = b.id; p.name = b.str("name", b.id); p.likes = b.list("likes"); p.marked = b.str("marked", "Changed");
  p.liked = b.num("liked", 1); p.elsewhere = b.num("elsewhere", 1); p.brood = b.num("brood"); p.nest = b.integer("nest", 3); p.upkeep = b.num("upkeep", 1); p.salvage = b.num("salvage");
  p.orphan = b.num("orphan", 1); p.heir = std::max(1, b.integer("heir", 8)); p.shore = b.num("shore", 1); p.inland = b.num("inland", 1); p.swims = b.flag("swims");
  p.spread = b.num("spread"); p.hold = b.num("hold"); p.sour = b.num("sour");
  r.peoples.push_back(std::move(p));
  return true;
}
const People* CampaignRules::people(const std::string& id) const { for (auto& p : peoples) if (p.id == id) return &p; return nullptr; }

const People* Campaign::people(int f) const { return f < 0 ? nullptr : rules.people(rules.factions[size_t(f)].people); }
bool Campaign::coast(int at) const { const District& d = rules.districts[size_t(at)]; return d.coast || d.map == "coast"; }

// Where a faction can attack from there: next door, and for those who swim every other shore as well.
std::vector<int> Campaign::doors(int at, int f) const {
  std::vector<int> out = rules.links[size_t(at)];
  if (const People* p = people(f); p && p->swims && coast(at)) for (size_t i = 0; i < s.districts.size(); i++) if (int(i) != at && coast(int(i)) && !s.districts[i].gone && !holds(out, int(i))) out.push_back(int(i));
  return out;
}
float Campaign::nature(int f, int at) const {
  float v = 1;
  if (const People* p = people(f)) {
    if (s.factions[size_t(f)].mourning > 0) v *= p->orphan;
    if (at >= 0) v *= coast(at) ? p->shore : p->inland;
  }
  if (at >= 0) if (const DistrictState& d = s.districts[size_t(at)]; d.mark > 0) if (const People* p = people(d.marker); p && d.marker == f) v *= 1 + p->hold * float(d.mark);
  return v;
}
float Campaign::yield(int at) const {
  const DistrictState& d = s.districts[size_t(at)];
  float v = 1;
  if (const People* p = people(d.owner); p && !p->likes.empty()) v *= holds(p->likes, rules.districts[size_t(at)].map) || (coast(at) && holds(p->likes, "coast")) ? p->liked : p->elsewhere;
  if (d.mark > 0 && d.marker != d.owner) if (const People* p = people(d.marker)) v *= std::max(.2f, 1 - p->sour * float(d.mark));
  return v;
}
std::string Campaign::condition(int f) const {
  const People* p = people(f);
  if (!p) return {};
  std::string out;
  int marked = 0;
  for (size_t i = 0; i < s.districts.size(); i++) marked += s.districts[i].mark > 0 && s.districts[i].marker == f && visible(int(i));
  if (marked) out = p->marked + ": " + std::to_string(marked) + (marked == 1 ? " district" : " districts") + " that you can see.";
  if (const int n = s.factions[size_t(f)].mourning; n > 0) out += (out.empty() ? "" : " ") + std::string("Without a queen for another ") + std::to_string(n) + (n == 1 ? " night: strike now." : " nights: strike now.");
  return out;
}
void Campaign::scavenge(int f, int squads) {
  if (const People* p = people(f); p && squads > 0) s.factions[size_t(f)].funds += p->salvage * float(squads);
}

void Campaign::grow(Rng& r) {
  // A mark belongs to one people at a time, deepens while they are there and fades once they are not.
  for (size_t i = 0; i < s.districts.size(); i++) {
    DistrictState& d = s.districts[i];
    const People* p = people(d.owner);
    if (d.mark > 0 && d.marker != d.owner) { if (r.chance(d.owner == kPlayer ? .5f : .35f)) d.mark--; }
    else if (p && p->spread > 0 && d.mark < kDeepest && r.chance(p->spread)) { d.marker = d.owner; d.mark++; }
    if (!d.mark) d.marker = kNobody;
  }
  for (int f = 1; f < int(s.factions.size()); f++) {
    FactionState& x = s.factions[size_t(f)];
    const People* p = people(f);
    const int home = homeOf(f);
    if (!x.in || !p || home < 0) continue;
    const Troop *queen = nullptr, *young = nullptr;
    for (auto& t : rules.troops) if (t.faction == rules.factions[size_t(f)].id) {
      if (t.queen) queen = &t;
      else if (!t.champion && t.from <= s.night && (!young || t.cost < young->cost)) young = &t;
    }
    if (queen) {
      bool here = false;
      for (auto& d : s.districts) here = here || holds(d.squads, queen->id);
      for (auto& a : s.pending) here = here || holds(a.squads, queen->id);
      if (here) x.mourning = 0;
      else if (!x.mourning) { x.mourning = p->heir; say(queen->name + " is gone. " + nameOf(f) + " are falling apart, until there is another one. That takes " + std::to_string(p->heir) + " nights.", 1, home); }
      else if (!--x.mourning) { station(f, home, {queen->id}); say(nameOf(f) + " have a new queen, and one mind again.", -1, home); }
    }
    if (!young || p->brood <= 0 || x.mourning) continue;
    for (size_t i = 0; i < s.districts.size(); i++) if (DistrictState& d = s.districts[i]; d.owner == f && int(d.squads.size()) < p->nest + d.mark / 2 && r.chance(p->brood)) d.squads.push_back(young->id);
  }
}

}  // namespace neo
