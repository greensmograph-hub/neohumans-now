// Off the planet before it goes: places are lost for good one after another, people board a ship that is built part by
// part, and the ship has to leave in time. A preset with goal = escape turns it on; presets.txt has the numbers.
#include <algorithm>
#include <cmath>
#include "campaign/campaign.h"

namespace neo {
namespace {
// The larger the map, the larger the ship.
float size(const CampaignRules& r) { return 1 + .35f * float(r.order - 1); }
}  // namespace

float Campaign::souls() const {
  float v = s.aboard + s.perished;
  for (auto& d : s.districts) v += d.souls;
  return v;
}
int Campaign::shareAboard() const { const float all = souls(); return all > 0 ? int(s.aboard * 100 / all) : 0; }
float Campaign::arkFunds() const { return s.ark < int(rules.ark.size()) ? std::round(rules.ark[size_t(s.ark)].funds * size(rules)) : 0; }
float Campaign::arkSparks() const { return s.ark < int(rules.ark.size()) ? std::round(rules.ark[size_t(s.ark)].sparks * size(rules)) : 0; }

const char* Campaign::whyNoArk() const {
  static char why[64];
  if (!escaping() || s.phase != Phase::Orders) return "Not now.";
  if (s.ark >= int(rules.ark.size())) return "The ship is finished.";
  if (s.arkLeft >= 0) return "It is being built.";
  if (s.districts[size_t(home())].owner != kPlayer) return "The shipyard is not yours. Take your home back.";
  const ArkPart& p = rules.ark[size_t(s.ark)];
  if (landmarks(kPlayer) < p.landmarks) { std::snprintf(why, sizeof why, "Needs %d landmarks held, for the parts.", p.landmarks); return why; }
  if (s.factions[kPlayer].funds < arkFunds()) return "Not enough funds.";
  if (s.factions[kPlayer].sparks < arkSparks()) return "Not enough sparks.";
  return nullptr;
}
bool Campaign::buildArk() {
  if (whyNoArk()) return false;
  s.factions[kPlayer].funds -= arkFunds();
  s.factions[kPlayer].sparks -= arkSparks();
  s.arkLeft = rules.ark[size_t(s.ark)].nights;
  say("Work starts on the " + rules.ark[size_t(s.ark)].name + ". " + std::to_string(s.arkLeft) + " nights.", 0, home());
  return true;
}
const char* Campaign::whyNoLaunch() const {
  if (!escaping() || s.phase != Phase::Orders) return "Not now.";
  if (s.ark < int(rules.ark.size())) return "The ship is not finished.";
  if (s.districts[size_t(home())].owner != kPlayer) return "The shipyard is not yours. Take your home back.";
  if (shareAboard() < rules.preset.enough) return "Too few are aboard to start again somewhere else.";
  return nullptr;
}
bool Campaign::launch() {
  // Judged as it leaves: by choice at any night, or by itself on the last one.
  if (!escaping() || s.phase != Phase::Orders || s.ark < int(rules.ark.size()) || shareAboard() < rules.preset.enough) return false;
  s.phase = Phase::Won;
  s.ending = "The ship goes up with " + std::to_string(shareAboard()) + "% of everybody on it, " + std::to_string(s.night) + " nights in. Behind it " + rules.city + " comes apart.";
  s.pending.clear();
  issue("escaped", wordsFor(-1, -1, -1), -1);
  return true;
}

void Campaign::sever() {
  for (size_t i = 0; i < s.districts.size() && i < rules.links.size(); i++) if (s.districts[i].gone) {
    rules.links[i].clear();
    for (auto& l : rules.links) l.erase(std::remove(l.begin(), l.end(), int(i)), l.end());
  }
}

void Campaign::doom(Rng& r) {
  const int yard = rules.district(rules.factions[kPlayer].home);
  // Work on the ship.
  if (s.arkLeft > 0 && s.districts[size_t(yard)].owner == kPlayer && !--s.arkLeft) {
    const ArkPart& p = rules.ark[size_t(s.ark++)];
    s.arkLeft = -1;
    s.districts[size_t(yard)].fort = std::min(kMostFort, s.districts[size_t(yard)].fort + 1);   // there is something to defend now
    say("The " + p.name + " is done. " + p.text, 1, yard);
    issue("ark_part", wordsFor(-1, -1, yard), -1);
  }
  // Boarding, once there is something to board: people walk to the yard through anywhere that is not held against
  // you. Yours send them faster, and faster the more they believe in you.
  if (s.ark > 0 && s.districts[size_t(yard)].owner == kPlayer) {
    auto open = [&](int n) { const int o = s.districts[size_t(n)].owner; return o == kPlayer || o == kNobody || peace(o); };
    std::vector<int> road{yard};
    for (size_t k = 0; k < road.size(); k++) for (int n : rules.links[size_t(road[k])]) if (open(n) && std::find(road.begin(), road.end(), n) == road.end()) road.push_back(n);
    for (int at : road) {
      DistrictState& d = s.districts[size_t(at)];
      const float rate = d.owner == kPlayer ? 1 + .15f * float(d.believer == kPlayer ? d.influence : 0) : .5f;
      const float go = std::min(d.souls, rate);
      d.souls -= go;
      s.aboard += go;
    }
  }
  // What was cracking is gone by morning.
  for (size_t i = 0; i < s.districts.size(); i++) if (DistrictState& d = s.districts[i]; d.cracking) {
    const int at = int(i), was = d.owner;
    const std::vector<std::string> fled = d.squads;
    s.perished += d.souls;
    d.squads.clear();
    d.owner = kNobody;
    if (was >= 0) station(was, at, fled);   // they had a night's warning
    d = DistrictState{};
    d.gone = true;
    d.lots = {""};
    say(rules.districts[i].name + " is gone.", was == kPlayer ? -1 : 0, at);
    for (auto& h : s.heroes) {
      if (h.to == at) { h.to = -1; h.task = Task::Guard; }
      if (h.at == at) sendHome(h, 1);
    }
    for (auto& a : s.marches) if (a.to == at) a.to = a.from;
    s.marches.erase(std::remove_if(s.marches.begin(), s.marches.end(), [&](const March& a) { return a.from == at || a.to == at; }), s.marches.end());
    s.missions.erase(std::remove_if(s.missions.begin(), s.missions.end(), [&](auto& m) { return m.at == at; }), s.missions.end());
    if (s.beats.end() == std::find(s.beats.begin(), s.beats.end(), "gone")) { s.beats.push_back("gone"); issue("first_gone", wordsFor(-1, -1, at), -1); }
    sever();
  }
  // Which go next. The farthest from the yard first, so that what is left always hangs together.
  const int tonight = s.night + 1, first = rules.preset.firstCollapse;
  if (tonight < first) return;
  const int most = int(s.districts.size()) / 2;
  int gone = 0;
  for (auto& d : s.districts) gone += d.gone;
  const int span = std::max(1, rules.preset.countdown - first);
  int more = std::min(most, (most * (tonight - first + 1) + span - 1) / span) - gone;
  for (; more > 0; more--) {
    std::vector<int> far(s.districts.size(), -1), todo{yard};
    far[size_t(yard)] = 0;
    for (size_t k = 0; k < todo.size(); k++) for (int n : rules.links[size_t(todo[k])]) if (far[size_t(n)] < 0 && !s.districts[size_t(n)].gone) { far[size_t(n)] = far[size_t(todo[k])] + 1; todo.push_back(n); }
    int best = 0;
    for (size_t i = 0; i < far.size(); i++) if (!s.districts[i].cracking) best = std::max(best, far[i]);
    std::vector<int> may;
    for (size_t i = 0; i < far.size(); i++) if (int(i) != yard && !s.districts[i].gone && !s.districts[i].cracking && far[i] == best) may.push_back(int(i));
    if (may.empty()) break;
    const int at = may[size_t(r.range(0, int(may.size()) - 1))];
    s.districts[size_t(at)].cracking = true;
    say(rules.districts[size_t(at)].name + " is coming apart. It will not be there tomorrow night.", -1, at);
  }
}

}  // namespace neo
