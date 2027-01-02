// Everybody who is not on a villain's ladder: hero institutions with a belief of their own, neutrals with a
// price list, and what any faction will trade. What they think of the player (FactionState::regard) moves a
// little every night towards how they see the world, and a lot when something happens. Also the jobs that
// heroes can be sent on. What is on offer is in assets/data/deals.txt.
#include <algorithm>
#include <cmath>
#include "campaign/campaign.h"

namespace neo {
namespace {
template <class V, class T> bool holds(const V& v, const T& x) { return std::find(v.begin(), v.end(), x) != v.end(); }
constexpr int kDriftBack = -20;   // better than this again, and a feud is over
}  // namespace

// ------------------------------------------------------------------ looking
const DealState* Campaign::dealWith(int f) const { for (auto& d : s.deals) if (d.faction == f) return &d; return nullptr; }
const MissionState* Campaign::missionAt(int at) const { for (auto& m : s.missions) if (m.at == at) return &m; return nullptr; }
bool Campaign::peace(int f) const {
  const FactionState& x = s.factions[size_t(f)];
  if (x.truce > 0 || dealWith(f)) return true;
  return outsider(f) && !x.hostile() && !(team(f) && house().path == "rule");
}
int Campaign::boughtFrom(int f) const {
  int n = 0;
  for (auto& p : s.districts) if (p.owner == kPlayer) for (auto& q : p.squads) n += rules.troop(q)->faction == rules.factions[size_t(f)].id;
  return n;
}
int Campaign::sorePoint() const {
  int best = -1;
  float most = 0;
  for (size_t i = 0; i < s.districts.size(); i++) {
    const DistrictState& d = s.districts[i];
    if (d.owner <= kPlayer || d.squads.empty() || peace(d.owner)) continue;
    const FactionState& x = s.factions[size_t(d.owner)];
    float v = strength(d.squads, d.owner, int(i)) * (x.chain >= 0 && x.known ? 2.f : 1.f);
    if (std::any_of(d.squads.begin(), d.squads.end(), [&](auto& q) { return !rules.troop(q)->villain.empty(); })) v *= 2;
    if (v > most) { most = v; best = int(i); }
  }
  return best;
}
// Friends next door send the best they have.
std::vector<std::string> Campaign::friendsAt(int at, size_t room, std::string& who) const {
  std::vector<std::string> out;
  for (int f = 1; f < int(s.factions.size()) && out.size() < std::min(room, size_t(2)); f++) {
    const FactionState& x = s.factions[size_t(f)];
    if (!x.in || !x.friendly() || !outsider(f) || s.battle.attacker == f || s.battle.defender == f) continue;
    const Troop* best = nullptr;
    for (size_t i = 0; i < s.districts.size(); i++) {
      if (s.districts[i].owner != f || (int(i) != at && !holds(rules.links[size_t(at)], int(i)))) continue;
      for (auto& d : s.districts) if (d.owner == f) for (auto& q : d.squads) if (const Troop* t = rules.troop(q); t->faction == rules.factions[size_t(f)].id && t->champion && (!best || t->strength > best->strength)) best = t;
      break;
    }
    if (best) { out.push_back(best->id); who += (who.empty() ? "" : " and ") + best->name; }
  }
  return out;
}

// ------------------------------------------------------------------ what they think
void Campaign::mind(int f, float n) { if (f > kPlayer) { float& v = s.factions[size_t(f)].regard; v = std::clamp(v + n, -100.f, 100.f); } }
void Campaign::mindAll(float n) { for (int f = 1; f < int(s.factions.size()); f++) if (team(f)) mind(f, n); }

// ------------------------------------------------------------------ trade
const char* Campaign::whyNoDeal(int f, const Deal& d) const {
  const FactionState& x = s.factions[size_t(f)];
  if (s.phase != Phase::Orders) return "Not now.";
  if (f <= kPlayer || !x.in || homeOf(f) < 0) return "They are out of it.";
  if (x.chain >= 0 && x.known) return "They work for somebody else.";
  if (dealWith(f)) return "You have a deal with them already.";
  if (x.grudge > 0) return "They have not forgotten the last time.";
  if (x.regard < float(d.regard)) return d.regard > 0 ? "They would have to like you better first." : "They don't trust you enough.";
  if (team(f) && house().path == "rule") return "Nobody shakes hands with a tyrant.";
  for (auto& [k, v] : d.effects) { if (k == "funds" && s.factions[kPlayer].funds < -v) return "Not enough funds."; if (k == "sparks" && s.factions[kPlayer].sparks < -v) return "Not enough sparks."; }
  for (auto& [k, v] : d.effects) {
    if ((k == "strike" || k == "sabotage") && sorePoint() < 0) return "There is nobody to do it to.";
    if (k == "sell") {
      int spare = 0;
      for (auto& p : s.districts) if (p.owner == f) for (auto& q : p.squads) spare += !rules.troop(q)->champion;
      if (spare <= int(v)) return "They need the squads they have.";
      if (const int home = homeOf(kPlayer); home < 0 || s.districts[size_t(home)].squads.size() + size_t(v) > size_t(kMostSquads)) return "There is no room for them at home.";
    }
    if (k == "lendhero") { bool any = false; for (auto& p : s.districts) if (p.owner == f) for (auto& q : p.squads) any = any || rules.troop(q)->champion; if (!any) return "None of their heroes is in town."; }
  }
  return nullptr;
}
bool Campaign::strike(int f, const std::string& id) {
  const Deal* d = rules.deal(id);
  if (!d || f <= kPlayer || !holds(rules.factions[size_t(f)].deals, id) || whyNoDeal(f, *d)) return false;
  const int kept = boughtFrom(f);
  for (auto& e : d->effects) if (e.first == "lend" || e.first == "lendhero" || e.first == "sell") special(e, f); else use({e}, -1);
  if (d->nights > 0) s.deals.push_back({id, f, s.night + d->nights, kept});
  mind(f, 5);
  const Words w = wordsFor(-1, f, -1);
  if (!team(f) && !holds(s.beats, "hired " + rules.factions[size_t(f)].id)) { s.beats.push_back("hired " + rules.factions[size_t(f)].id); issue("hired", w, f); }
  Rng r = roll();
  if (d->scandal > 0 && r.chance(float(d->scandal) * .01f)) {
    use({{"influence_all", -1.f}}, -1);
    mindAll(-12);
    say("It got out who paid " + nameOf(f) + ". People think less of you.", -1);
    issue("scandal", w, f);
  }
  return true;
}
// Whoever was lent goes home. A deal that was broken is remembered.
void Campaign::endDeal(size_t i, bool broken) {
  const DealState x = s.deals[i];
  s.deals.erase(s.deals.begin() + long(i));
  const Deal* d = rules.deal(x.id);
  const std::string& id = rules.factions[size_t(x.faction)].id;
  int lent = 0;
  for (auto& [k, v] : d->effects) if (k == "lend" || k == "lendhero") lent += int(v);
  lent = std::min(lent, std::max(0, boughtFrom(x.faction) - x.kept));   // some may have fallen, and some were bought for good
  std::vector<std::string> back;
  for (auto& p : s.districts) if (p.owner == kPlayer) for (size_t q = p.squads.size(); q-- > 0 && lent > 0;) if (rules.troop(p.squads[q])->faction == id) { back.push_back(p.squads[q]); p.squads.erase(p.squads.begin() + long(q)); lent--; }
  if (const int home = homeOf(x.faction); home >= 0) station(x.faction, home, back);
  mind(x.faction, broken ? -25 : 8);
  if (broken) s.factions[size_t(x.faction)].grudge = 4;
  say(broken ? "Your deal with " + nameOf(x.faction) + " is off, and they will not forget why." : "Your deal with " + nameOf(x.faction) + " is done. Both sides kept it.", broken ? -1 : 0);
}
void Campaign::special(const Effect& e, int f) {
  const auto& [k, v] = e;
  const int n = int(std::lround(v)), home = homeOf(kPlayer);
  if (k.rfind("regard:", 0) == 0) mind(rules.faction(k.substr(7)), v);
  else if (k.rfind("duel:", 0) == 0) duel(rules.faction(k.substr(5)));
  else if (k == "clues") { for (size_t c = 0; c < s.chains.size(); c++) if (s.chains[c].stage == ChainState::Hidden) { s.chains[c].clues += v; break; } }
  else if (k == "strike" || k == "sabotage") {
    const int at = sorePoint();
    if (at < 0) return;
    use(k == "strike" ? std::vector<Effect>{{"rout", v}} : std::vector<Effect>{{"asleep", v}, {"fort", -9.f}, {"unrest", 30.f}}, at);
    s.districts[size_t(at)].fort = std::max(0, s.districts[size_t(at)].fort);
    say((k == "strike" ? "Something happened in the night in " : "Nothing starts, and nothing locks, in ") + rules.districts[size_t(at)].name + ". " + nameOf(s.districts[size_t(at)].owner) + " are looking for somebody to blame.", 1, at);
  } else if (f > kPlayer && home >= 0 && k == "sell") {
    // The best they can spare, and for good.
    for (int i = 0; i < n; i++) {
      int at = -1;
      size_t best = 0;
      for (size_t p = 0; p < s.districts.size(); p++) if (s.districts[p].owner == f) for (size_t q = 0; q < s.districts[p].squads.size(); q++) if (const Troop* t = rules.troop(s.districts[p].squads[q]); !t->champion && (at < 0 || t->strength > rules.troop(s.districts[size_t(at)].squads[best])->strength)) { at = int(p); best = q; }
      if (at < 0 || !handOver(at, best, kPlayer)) break;
    }
  } else if (f > kPlayer && home >= 0 && k == "lend") lend(f, n);
  else if (f > kPlayer && home >= 0 && k == "lendhero") {
    // One of a kind, so they leave the place where they are.
    DistrictState* from = nullptr;
    size_t best = 0;
    for (auto& d : s.districts) if (d.owner == f) for (size_t q = 0; q < d.squads.size(); q++) if (const Troop* t = rules.troop(d.squads[q]); t->champion && (!from || t->strength > rules.troop(from->squads[best])->strength)) { from = &d; best = q; }
    if (!from) return;
    const std::string who = from->squads[best];
    from->squads.erase(from->squads.begin() + long(best));
    station(kPlayer, home, {who});
  }
}

// ------------------------------------------------------------------ one big house
float Campaign::annexCost(int f) const { return 20 + 15 * float(districtsOf(f)); }
const char* Campaign::whyNoAnnex(int f) const {
  const FactionState& x = s.factions[size_t(f)];
  if (s.phase != Phase::Orders) return "Not now.";
  if (f <= kPlayer || !x.in || rules.factions[size_t(f)].hidden) return "They are out of it.";
  if (x.chain >= 0 && x.known) return "They work for somebody else.";
  if (x.regard < 70) return "They would have to think the world of you: regard 70.";
  if (districtsOf(kPlayer) < 2 * districtsOf(f)) return "You would have to be twice their size.";
  if (s.factions[kPlayer].funds < annexCost(f)) return "Not enough funds.";
  return nullptr;
}
bool Campaign::annex(int f) {
  if (whyNoAnnex(f)) return false;
  FactionState& x = s.factions[size_t(f)];
  s.factions[kPlayer].funds -= annexCost(f);
  issue("annexed", wordsFor(-1, f, homeOf(f)), f);
  s.deals.erase(std::remove_if(s.deals.begin(), s.deals.end(), [&](auto& d) { return d.faction == f; }), s.deals.end());
  for (size_t i = 0; i < s.districts.size(); i++) {
    DistrictState& d = s.districts[i];
    if (d.believer == f) { d.believer = kPlayer; d.influence = std::max(1, d.influence - 2); }
    if (d.owner == f) { d.owner = kPlayer; d.unrest = std::min(100, d.unrest + 10); }
  }
  s.factions[kPlayer].sparks += x.sparks * .5f;
  x.in = false; x.regard = 100;
  say(nameOf(f) + " are part of " + rules.us + " now, with everybody they have.", 1);
  look();
  return true;
}

// ------------------------------------------------------------------ hero against hero
void Campaign::duel(int f) {
  if (f <= kPlayer || !s.factions[size_t(f)].in || homeOf(f) < 0) return;
  // Where most of the player's heroes are, if that is the player's.
  int to = homeOf(kPlayer), most = 0;
  for (size_t i = 0; i < s.districts.size(); i++) if (s.districts[i].owner == kPlayer) if (const int n = int(std::count_if(s.heroes.begin(), s.heroes.end(), [&](auto& h) { return h.at == int(i) && !h.away; })); n > most) { most = n; to = int(i); }
  if (to < 0) return;
  Attack a{f, homeOf(f), to, {}, {}};
  for (auto& d : s.districts) if (d.owner == f) for (size_t q = d.squads.size(); q-- > 0;) if (rules.troop(d.squads[q])->champion) { a.squads.push_back(d.squads[q]); d.squads.erase(d.squads.begin() + long(q)); }
  auto& there = s.districts[size_t(a.from)].squads;
  while (there.size() > 1 && a.squads.size() < 3) { a.squads.push_back(there.back()); there.pop_back(); }
  if (a.squads.empty()) return;
  s.pending.push_back(a);
  issue("duel", wordsFor(-1, f, to), f);
  say(nameOf(f) + " are on their way to " + rules.districts[size_t(to)].name + " tonight.", -1, to);
}

// ------------------------------------------------------------------ jobs
void Campaign::job(const Battle& b, const Result& x) {
  const Mission* m = rules.mission(b.mission);
  s.missions.erase(std::remove_if(s.missions.begin(), s.missions.end(), [&](auto& o) { return o.id == b.mission; }), s.missions.end());
  if (!m) return;
  for (size_t i = 0; i < b.heroes.size(); i++) if (i < x.heroDown.size() && x.heroDown[i]) { HeroState& h = s.heroes[size_t(b.heroes[i])]; const int at = h.at; sendHome(h, 1); if (x.won) h.at = at; }
  say(x.won ? m->good : m->bad, x.won ? 1 : -1, b.at);
  use(x.won ? m->win : m->lose, -1);
  if (x.won && !m->prey.empty()) {
    s.beats.push_back("caught " + m->id);   // that one is caught or finished: there is only one of each
    gain("giant", b.at);
    takeAlive(m->prey, b.at, true);
  }
  if (x.won) { push(b.at, kPlayer, 1); mindAll(3); }
}

// ------------------------------------------------------------------ at dawn
void Campaign::meet(Rng& r) {
  const bool tyrant = house().path == "rule";
  // Deals: pay, or lose it.
  for (size_t i = s.deals.size(); i-- > 0;) {
    const DealState x = s.deals[i];
    const Deal* d = rules.deal(x.id);
    if (!s.factions[size_t(x.faction)].in) { endDeal(i, false); continue; }
    if (s.night >= x.until) { endDeal(i, false); continue; }
    bool paid = true;
    for (auto& [k, v] : d->nightly) paid = paid && !((k == "funds" && s.factions[kPlayer].funds < -v) || (k == "sparks" && s.factions[kPlayer].sparks < -v));
    if (paid) use(d->nightly, -1); else endDeal(i, true);
  }
  for (int f = 1; f < int(s.factions.size()); f++) {
    FactionState& x = s.factions[size_t(f)];
    const Faction& who = rules.factions[size_t(f)];
    if (!x.in || who.hidden) continue;
    if (x.until > 0 && s.night >= x.until) { x.until = 0; x.chain = -1; say(nameOf(f) + " work for nobody again. Their contract ran out."); }
    if (x.chain >= 0) { if (x.known) x.regard = std::min(x.regard, -50.f); continue; }
    // Towards what they make of somebody like the player.
    const float deal = dealWith(f) ? 30.f : 0.f, friction = rules.preset.friction;
    const float to = team(f) ? (tyrant ? -100.f : 60 - 110 * friction * apart(kPlayer, f) + 25 * hope()) + deal : (who.role.empty() ? -20.f : 0.f) + deal * 1.5f;
    const float before = x.regard, step = (tyrant && team(f) ? 12.f : 1.2f) * friction;
    x.regard += std::clamp(to - x.regard, -step, step);
    if (!team(f)) continue;
    auto once = [&](const char* beat) { const std::string b = std::string(beat) + " " + who.id; if (holds(s.beats, b)) return false; s.beats.push_back(b); return true; };
    auto again = [&](const char* beat) { s.beats.erase(std::remove(s.beats.begin(), s.beats.end(), std::string(beat) + " " + who.id), s.beats.end()); };
    const Words w = wordsFor(-1, f, homeOf(f));
    if (s.night >= 2 && once("met")) { issue("newteam", w, f); continue; }
    if (x.regard > float(kDriftBack) && holds(s.beats, "feud " + who.id)) { again("feud"); again("pact"); say(nameOf(f) + " are speaking to you again.", 1); }
    if (x.friendly()) { if (once("pact")) { again("drift"); issue("pact", w, f); say(nameOf(f) + " are your friends now. Their heroes join battles next to their " + "districts.", 1); } }
    else if (x.hostile()) { if (once("feud")) { again("pact"); if (!tyrant) issue("feud", w, f); say(nameOf(f) + " have turned against you.", -1); } }
    else if (x.regard < -15 && before > x.regard && once("drift")) issue("drift", w, f);
  }
  if (tyrant && !holds(s.beats, "coalition")) for (int f = 1; f < int(s.factions.size()); f++) if (team(f) && s.factions[size_t(f)].in) { s.beats.push_back("coalition"); issue("coalition", wordsFor(-1, f, homeOf(f)), f); break; }

  // Jobs come and go.
  for (size_t i = s.missions.size(); i-- > 0;) if (s.night > s.missions[i].until) {
    const Mission* m = rules.mission(s.missions[i].id);
    say("Nobody came. " + m->bad, -1, s.missions[i].at);
    s.missions.erase(s.missions.begin() + long(i));
  }
  if (s.missions.size() < 2 && s.night >= 2 && r.chance(.3f)) {
    std::vector<const Mission*> may;
    for (auto& m : rules.missions) if (m.prey.empty() && m.from <= s.night && std::none_of(s.missions.begin(), s.missions.end(), [&](auto& o) { return o.id == m.id; }) && !holds(s.beats, "job " + m.id)) may.push_back(&m);
    if (may.empty()) { s.beats.erase(std::remove_if(s.beats.begin(), s.beats.end(), [](auto& b) { return b.rfind("job ", 0) == 0; }), s.beats.end()); return; }
    const Mission& m = *may[size_t(r.range(0, int(may.size()) - 1))];
    MissionState x{m.id, -1, s.night + m.nights - 1, {}};
    std::vector<int> where;
    for (size_t i = 0; i < s.districts.size(); i++) if (!s.districts[i].gone && !missionAt(int(i)) && threatAt(int(i)) < 0) where.push_back(int(i));
    if (where.empty()) return;
    x.at = where[size_t(r.range(0, int(where.size()) - 1))];
    if (m.foes != "none") {
      // Somebody who is not the player's friend, and does not mind this kind of work.
      std::vector<int> foes;
      for (int f = 1; f < int(s.factions.size()); f++) if (s.factions[size_t(f)].in && !outsider(f) && !rules.factions[size_t(f)].hidden && (m.foes != "gang" || rules.factions[size_t(f)].street)) foes.push_back(f);
      if (foes.empty()) return;
      const std::string& who = rules.factions[size_t(foes[size_t(r.range(0, int(foes.size()) - 1))])].id;
      const Troop* best = nullptr;
      for (auto& t : rules.troops) if (t.faction == who && !t.champion && t.from <= s.night + rules.ahead && (!best || t.strength > best->strength)) best = &t;
      if (!best) return;
      const float hard = m.strength * (1 + .02f * float(s.night)) * (.85f + .15f * float(s.daring));
      for (float v = 0; v < hard && x.squads.size() < 5; v += best->strength) x.squads.push_back(best->id);
    }
    s.beats.push_back("job " + m.id);
    s.missions.push_back(x);
    say("They are asking for you in " + rules.districts[size_t(x.at)].name + ": " + m.text, 0, x.at);
  }
}

// What asks for an answer today: a flashpoint with another team now and then, or anything else.
void Campaign::flash(Rng& r) {
  if (!r.chance(.5f)) return;
  std::vector<const Happening*> may, hot;
  for (auto& h : rules.happenings) {
    if (h.from > s.night || holds(s.told, h.id)) continue;
    if (h.team.empty()) { may.push_back(&h); continue; }
    const int f = rules.faction(h.team);
    if (s.factions[size_t(f)].in && outsider(f) && house().path != "rule" && holds(s.beats, "met " + h.team)) hot.push_back(&h);
  }
  const bool heat = !hot.empty() && s.night - s.flashed >= int(5 / rules.preset.friction) && (may.empty() || r.chance(.7f));
  auto& from = heat ? hot : may;
  if (from.empty()) return;
  if (heat) s.flashed = s.night;
  s.happening = from[size_t(r.range(0, int(from.size()) - 1))]->id;
}

}  // namespace neo
