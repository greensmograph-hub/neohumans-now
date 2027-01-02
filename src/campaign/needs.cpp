// What people want, what they get, and what they do about the difference. One pass a night over the
// districts, the same at every scale: what a work supplies reaches next door, so places hold each other up
// or go dark together. The needs themselves are in needs.txt.
#include <cmath>
#include "campaign/campaign.h"

namespace neo {

// Everybody wants one thing badly, is nearly fine for the rest, and asks for more of everything as the place fills up: dealt by the seed.
int Campaign::wants(int at, int need) const {
  static constexpr int deal[kNeeds] = {3, 1, 1, 1, 0};
  int order[kNeeds];
  for (int i = 0; i < kNeeds; i++) order[i] = i;
  for (int i = kNeeds - 1; i > 0; i--) std::swap(order[i], order[hash2(at, i, s.seed ^ 77u) % uint32_t(i + 1)]);
  const DistrictState& d = s.districts[size_t(at)];
  return (deal[order[need]] * (50 + d.people) + 50) / 100;
}
int Campaign::gets(int at, int need) const {
  const DistrictState& d = s.districts[size_t(at)];
  int v = 0;
  auto add = [&](int from, bool next) { if (works(from)) for (auto& id : s.districts[size_t(from)].lots) if (const Work* w = rules.work(id)) v += next ? w->near[need] : w->gives[need]; };
  add(at, false);
  // Workers and squads do some of it themselves.
  const Need& n = rules.needs[size_t(need)];
  if (!n.crew.empty()) v += crewWork(at, n.crew == "earn" ? Job::Earn : n.crew == "mend" ? Job::Build : Job::DigIn);
  if (n.squads && d.owner >= 0) v += int(d.squads.size()) / n.squads;
  if (d.owner >= 0) for (int next : rules.links[size_t(at)]) if (s.districts[size_t(next)].owner == d.owner) add(next, true);
  return v;
}
int Campaign::ask(int at) const {
  int worst = -1, most = 1;   // one short of something is life
  for (int n = 0; n < int(rules.needs.size()); n++) if (const int lack = wants(at, n) - gets(at, n); lack > most) { most = lack; worst = n; }
  return worst;
}
bool Campaign::answers(const Work& w, int at) const { const int a = ask(at); return a >= 0 && w.gives[a] >= 2; }
const std::string& Campaign::plea(int at) const {
  static const std::string none;
  const int a = ask(at);
  if (a < 0) return none;
  const auto& lines = rules.needs[size_t(a)].ask;
  return lines[hash2(at, a, s.seed) % uint32_t(lines.size())];
}

// How bad it has got: nothing at first, then 1, and 3 when nobody has listened for weeks.
float Campaign::patience(int at) const { const int w = s.districts[size_t(at)].waited - kPatience; return w <= 0 ? 0 : std::min(3.f, 1 + float(w - 1) / 5); }

void Campaign::listen(Rng& r) {
  const int nf = int(s.factions.size());
  std::vector<int> held(size_t(nf), 0), lacking(size_t(nf * kNeeds), 0);
  for (size_t i = 0; i < s.districts.size(); i++) {
    DistrictState& d = s.districts[i];
    // Gangs and the like never promised anybody anything. Their people ask the next one to come along.
    if (d.owner < 0 || (d.owner != kPlayer && !rules.factions[size_t(d.owner)].house)) { d.waited = 0; continue; }
    const int a = ask(int(i));
    held[size_t(d.owner)]++;
    if (a < 0) {   // nothing missing: people move in, settle down, and say who did it
      d.waited = 0;
      if (d.damage < 20 && d.unrest < 40) d.people = std::min(100, d.people + 4);
      d.unrest = std::max(0, d.unrest - 4);
      if (r.chance(.3f)) push(int(i), d.owner, 1);
      continue;
    }
    lacking[size_t(d.owner * kNeeds + a)]++;
    const Need& n = rules.needs[size_t(a)];
    const std::string& place = rules.districts[i].name;
    d.waited++;
    if (d.waited <= kPatience) continue;
    if (d.owner == kPlayer && d.waited == kPatience + 1) say(place + " has asked for " + n.word + " long enough. \"" + plea(int(i)) + "\" " + n.text, -1, int(i));
    // Whoever rules by force needs more of it.
    const int hard = standing(d.owner) && standing(d.owner)->control ? 2 : 1;
    const float bad = patience(int(i));
    d.people = std::max(0, d.people - int(std::lround(float(n.people) * bad)));
    d.unrest = std::min(100, d.unrest + int(std::lround(float(n.unrest * hard) * bad)));
    if (r.chance(float(n.doubt) / 100 * bad)) push(int(i), d.owner, -1);
  }
  // Short of the same thing nearly everywhere: it all goes at once, and all over.
  if (s.night % 6) return;
  for (int f = 0; f < nf; f++) for (int n = 0; n < int(rules.needs.size()); n++) {
    const int lack = lacking[size_t(f * kNeeds + n)];
    if (lack < 3 || lack * 2 < held[size_t(f)]) continue;
    if (f == kPlayer) say(rules.needs[size_t(n)].crisis, -1);
    for (size_t i = 0; i < s.districts.size(); i++) if (DistrictState& d = s.districts[i]; d.owner == f && ask(int(i)) == n) { d.unrest = std::min(100, d.unrest + 15); d.people = std::max(0, d.people - 5); }
  }
}

}  // namespace neo
