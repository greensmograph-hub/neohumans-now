// The story of a campaign, told like a comic: clues lead from the street gangs to their lieutenant, the
// lieutenant to the mastermind, and the mastermind to the last stand. Who they are is made up for each
// campaign (src/saga); what happens to them follows from what the player does.
#include <algorithm>
#include <cmath>
#include "campaign/campaign.h"

namespace neo {
namespace { template <class V, class T> bool holds(const V& v, const T& x) { return std::find(v.begin(), v.end(), x) != v.end(); } }

// ------------------------------------------------------------------ looking
int Campaign::landmarksOf(int chain) const { int n = 0; for (size_t f = 1; f < s.factions.size(); f++) if (s.factions[f].chain == chain) n += landmarks(int(f)); return n; }
bool Campaign::knownAs(int f, int chain) const { return f > 0 && s.factions[size_t(f)].known && s.factions[size_t(f)].chain == chain; }
bool Campaign::allied(int a, int b) const {
  if (a <= kPlayer || b <= kPlayer || a == b) return a == b;
  if (s.threats.size() && s.threats[0].stage != ThreatState::Asleep && s.threats[0].stage != ThreatState::Gone) return true;   // there is only one side left
  if (outsider(a) && outsider(b)) return true;   // heroes disagree, and hirelings wait to be asked
  const int c = s.factions[size_t(a)].chain;
  if (c < 0 || c != s.factions[size_t(b)].chain) return false;
  // With nobody to tell them what to do, the gangs remember that they hate each other. Nobody touches the army.
  return s.chains[size_t(c)].stage != ChainState::Gap || rules.factions[size_t(a)].hidden || rules.factions[size_t(b)].hidden;
}
int Campaign::lairOf(const std::string& villain) const {
  for (size_t i = 0; i < s.districts.size(); i++) for (auto& q : s.districts[i].squads) if (const Troop* t = rules.troop(q); t && t->villain == villain) return int(i);
  return -1;
}
float Campaign::hope() const {
  float v = 0;
  if (house().path == "rule") {   // nobody believes in a tyrant; what they hold is what they hear of
    int all = 0;
    for (auto& d : rules.districts) all += !d.landmark.empty();
    return all ? float(landmarks(kPlayer)) / float(all) : 0;
  }
  for (auto& d : s.districts) if (d.believer == kPlayer) v += float(d.influence); else if (team(d.believer) && s.factions[size_t(d.believer)].friendly()) v += .5f * float(d.influence);
  return s.districts.empty() ? 0 : v / float(s.districts.size()) / float(kMostInfluence);
}
// Each mastermind that has fallen leaves the next one with less to hide behind, so it takes more of the map.
int Campaign::cover(int chain) const {
  int standing = 0;
  for (size_t i = 0; i < s.chains.size(); i++) standing += s.chains[i].stage != ChainState::Broken && int(i) != chain;
  return std::max(2, rules.landmarksToWin - 3 * standing);
}

// ------------------------------------------------------------------ the comic
Words Campaign::wordsFor(int chain, int f, int at) {
  Rng r = roll();
  Words w{{"city", rules.city}, {"us", rules.us}, {"base", rules.base}, {"district", at >= 0 ? rules.districts[size_t(at)].name : rules.city}, {"hero", "The team"}};
  std::vector<const std::string*> up;
  for (auto& h : s.heroes) if (!h.name.empty()) up.push_back(&h.name);
  if (!up.empty()) w["hero"] = *up[size_t(r.range(0, int(up.size()) - 1))];
  auto take = [&](const std::string& id, const std::string& as) {
    const Villain* v = rules.villain(id);
    if (!v) return;
    w[as] = v->name;
    if (as != "boss" || !w.count("rumor")) for (const char* k : {"rumor", "arrival", "fall", "turn", "ending", "omen", "taunt"}) if (auto i = v->says.find(k); i != v->says.end()) w[k] = i->second;
    w["title"] = v->title;
    if (auto i = v->says.find("text"); i != v->says.end()) w["about"] = i->second;
  };
  if (chain >= 0) {
    const Chain& c = rules.chainsIn[size_t(chain)];
    w["plot"] = c.plot; w["aim"] = c.aim;
    if (const Villain* b = rules.villain(c.mastermind)) { w["boss"] = b->name; if (auto i = b->says.find("rumor"); i != b->says.end()) w["bossrumor"] = i->second; }
    take(c.lieutenant, "lt");
  }
  if (f > 0) {
    w["gang"] = nameOf(f); w["motto"] = rules.factions[size_t(f)].motto;
    for (auto& t : rules.troops) if (t.faction == rules.factions[size_t(f)].id && t.champion) { w["captain"] = t.name; break; }
  }
  return w;
}
void Campaign::issue(const std::string& beat, Words words, int f, const std::string& villain) {
  Rng r = roll();
  Writer writer(rules.book, r.next());
  if (const Villain* v = rules.villain(villain)) {
    words["villain"] = v->name; words["title"] = v->title;
    for (auto& [k, text] : v->says) if (k != "name" && k != "title" && k != "text") words[k] = text;
    if (auto i = v->says.find("text"); i != v->says.end()) words["about"] = i->second;
  }
  ComicIssue x;
  x.number = int(s.issues.size()) + 1; x.night = s.night;
  x.what = writeIssue(writer, house().path.empty() || !writer.block("issue", beat + "_" + house().path) ? beat : beat + "_" + house().path, words);
  if (x.what.title.empty()) return;
  // Whose face: kept as a unit's id.
  std::string face = x.what.face;
  if (face == "hero") face = s.heroes.empty() ? "" : s.heroes[0].unit;
  else if (face == "gang" || face == "captain") { face.clear(); if (f > 0) for (auto& t : rules.troops) if (t.faction == rules.factions[size_t(f)].id && !t.units.empty() && (face.empty() || t.champion)) { const bool lead = t.champion; if (face.empty() || lead) face = t.units[0]; if (lead) break; } }
  else if (const Villain* v = rules.villain(villain)) face = v->unit;
  else face.clear();
  x.what.face = face;
  for (auto& t : x.what.text) t = rules.words(t);
  s.issues.push_back(std::move(x));
}

// ------------------------------------------------------------------ up the ladder
void Campaign::clue(int f, float n) {
  if (f <= kPlayer) return;
  const int c = s.factions[size_t(f)].chain;
  if (c >= 0) s.chains[size_t(c)].clues += n;
}
void Campaign::reveal(int f, const char* beat) {
  FactionState& x = s.factions[size_t(f)];
  if (x.known) return;
  x.known = true;
  if (x.truce > 0) { x.truce = 0; say(nameOf(f) + " broke the truce. They had never meant it.", -1); }
  for (size_t i = s.deals.size(); i-- > 0;) if (s.deals[i].faction == f) { s.deals.erase(s.deals.begin() + long(i)); say("Your deal with " + nameOf(f) + " was never worth the paper.", -1); }
  const int c = x.chain;
  const Chain& k = rules.chainsIn[size_t(c)];
  if (!rules.factions[size_t(f)].street && s.chains[size_t(c)].stage >= ChainState::Lieutenant) beat = "traitor";
  if (beat) issue(beat, wordsFor(c, f, homeOf(f)), f, k.lieutenant);
  say("You know it now: " + nameOf(f) + " answers to somebody else.", 1);
}

void Campaign::callOut(int c, const std::string& id, int fort, Rng& r) {
  const Chain& k = rules.chainsIn[size_t(c)];
  ChainState& x = s.chains[size_t(c)];
  const int f = rules.faction(k.army);
  FactionState& army = s.factions[size_t(f)];
  if (!army.in) { army.in = true; army.funds = 30.f + 15 * float(s.daring); }
  army.chain = c; army.known = true; army.truce = 0;
  // Somewhere that matters, held by their own if possible, and as far from the Institute as can be.
  std::vector<int> far(s.districts.size(), -1), todo;
  if (const int home = homeOf(kPlayer); home >= 0) { far[size_t(home)] = 0; todo.push_back(home); }
  for (size_t i = 0; i < todo.size(); i++) for (int n : rules.links[size_t(todo[i])]) if (far[size_t(n)] < 0) { far[size_t(n)] = far[size_t(todo[i])] + 1; todo.push_back(n); }
  int best = -1;
  float most = -1;
  for (size_t i = 0; i < s.districts.size(); i++) {
    const DistrictState& d = s.districts[i];
    if (d.owner == kPlayer || threatAt(int(i)) >= 0) continue;
    const float v = 1 + float(far[i]) * 2 + (rules.districts[i].landmark.empty() ? 0 : 9) + (d.owner == f ? 12 : d.owner > 0 && s.factions[size_t(d.owner)].chain == c ? 7 : d.owner < 0 ? 4 : 0) + r.range(0.f, 4.f);
    if (lairOf(k.lieutenant) == int(i) || v <= most) continue;
    most = v; best = int(i);
  }
  std::vector<std::string> guard{id};
  for (auto& t : rules.troops) if (t.faction == k.army && !t.champion && (t.from <= s.night || t.from == 0)) { guard.push_back(t.id); guard.push_back(t.id); }
  const size_t want = size_t(std::min(kMostSquads, 4 + rules.guards + (fort > 1)));
  while (guard.size() < want) guard.push_back(guard.back());
  guard.resize(want);
  x.lair = best;
  if (best < 0) {   // you hold everything there is, so they come to you
    const int home = homeOf(kPlayer);
    if (home >= 0) s.pending.push_back({f, -1, home, guard, {}});
    x.lair = home;
    return;
  }
  DistrictState& d = s.districts[size_t(best)];
  const int before = d.owner;
  const auto old = d.squads;
  d.squads.clear();
  d.owner = f;
  if (before > 0) station(before, best, old);
  d.squads = guard;
  d.fort = std::max(d.fort, 1); d.believer = f; d.influence = 5; d.unrest = 0;
  d.seen = s.night; d.remembered = d.squads; d.rememberedOwner = f;   // it is no secret
}

void Campaign::lend(int f, int squads) {
  const int home = homeOf(kPlayer);
  const Troop* best = nullptr;
  for (auto& t : rules.troops) if (t.faction == rules.factions[size_t(f)].id && !t.champion && t.from <= s.night && (!best || t.strength > best->strength)) best = &t;
  if (home >= 0 && best) station(kPlayer, home, std::vector<std::string>(size_t(squads), best->id));
}

void Campaign::beaten(const std::string& villain, int at) {
  for (size_t c = 0; c < s.chains.size(); c++) {
    const Chain& k = rules.chainsIn[c];
    ChainState& x = s.chains[c];
    const int f = rules.faction(k.army);
    Rng r = roll();
    if (villain == k.lieutenant && x.stage == ChainState::Lieutenant) {
      x.stage = ChainState::Gap; x.since = s.night; x.lair = -1;
      std::vector<int> gangs;
      for (size_t i = 1; i < s.factions.size(); i++) if (s.factions[i].in && s.factions[i].chain == int(c) && int(i) != f) { gangs.push_back(int(i)); s.factions[i].asleep = std::max(s.factions[i].asleep, 2); }
      s.factions[size_t(f)].asleep = 3;
      // Those who were treated with respect, or who have seen enough, change sides.
      x.turned = r.chance(.25f + hope() * .5f);
      if (x.turned) { if (const int home = homeOf(kPlayer); home >= 0) station(kPlayer, home, {k.lieutenant}); x.clues += 3; }
      issue(x.turned ? "turn" : "fall", wordsFor(int(c), -1, at), -1, k.lieutenant);
      s.factions[kPlayer].sparks += 5;
      say(rules.villain(villain)->name + (x.turned ? " has changed sides, and will fight for you." : " is behind bars. The gangs have nobody to tell them what to do."), 1, at);
      if (gangs.size() > 1 && r.chance(.6f)) {
        const int g = gangs[size_t(r.range(0, int(gangs.size()) - 1))];
        s.factions[size_t(g)].chain = -1; s.factions[size_t(g)].grudge = 0;
        issue("cutloose", wordsFor(-1, g, homeOf(g)), g);
      }
    } else if (villain == k.mastermind && x.stage == ChainState::Mastermind) {
      x.stage = ChainState::Broken; x.since = s.night; x.lair = -1;
      for (size_t i = 1; i < s.factions.size(); i++) if (s.factions[i].chain == int(c)) {
        FactionState& o = s.factions[i];
        o.chain = -1;
        if (int(i) != f) { o.asleep = std::max(o.asleep, 4); continue; }
        for (auto& d : s.districts) if (d.owner == f) { d.owner = kNobody; d.squads.clear(); d.fort = 0; }   // they lay down their arms
        o.in = false;
      }
      for (size_t i = 0; i < s.districts.size(); i++) push(int(i), kPlayer, 2);
      s.factions[kPlayer].sparks += 12;
      say(rules.villain(villain)->name + " is beaten, and " + k.plot + " with them. 12 sparks, and influence everywhere.", 1, at);
      const bool last = std::all_of(s.chains.begin(), s.chains.end(), [](auto& o) { return o.stage == ChainState::Broken; });
      Words w = wordsFor(int(c), -1, at);
      w["rest"] = last ? "something much further away" : "somebody on the other side of " + rules.city;
      if (!last) for (size_t o = 0; o < s.chains.size(); o++) if (s.chains[o].stage != ChainState::Broken) w["rest"] = s.chains[o].stage == ChainState::Mastermind ? rules.villain(rules.chainsIn[o].mastermind)->name : "somebody nobody has named yet";
      if (!last || rules.finale || house().path == "rule") issue("bossfalls", w, -1, k.mastermind); else issue("victory", w, -1, k.mastermind);
    }
  }
}
void Campaign::escaped(const std::string& villain, int at, const std::vector<int>& heroes) {
  for (size_t c = 0; c < s.chains.size(); c++) if (rules.chainsIn[c].lieutenant == villain || rules.chainsIn[c].mastermind == villain) {
    if (heroes.empty() || s.chains[c].grudge++) return;   // the first time makes the cover
    Words w = wordsFor(int(c), -1, at);
    if (const std::string& n = s.heroes[size_t(heroes[0])].name; !n.empty()) w["hero"] = n;
    issue("nemesis", w, -1, villain);
  }
}

// The player's way of leading has got a name, or lost it.
void Campaign::crossroads() {
  std::string last;
  for (auto& b : s.beats) if (b.rfind("path ", 0) == 0) last = b.substr(5);
  if (last == house().path) return;
  s.beats.erase(std::remove_if(s.beats.begin(), s.beats.end(), [](auto& b) { return b.rfind("path ", 0) == 0; }), s.beats.end());
  s.beats.push_back("path " + house().path);
  int chain = -1;
  for (size_t c = 0; c < s.chains.size(); c++) if (s.chains[c].stage != ChainState::Broken) { chain = int(c); break; }
  // A mastermind who has not shown their face yet keeps the name to themselves.
  Words w = wordsFor(chain, -1, homeOf(kPlayer));
  if (chain < 0) w["boss"] = "Nobody";
  else if (s.chains[size_t(chain)].stage != ChainState::Mastermind) w["boss"] = "Somebody who still has no name";
  if (house().path.empty()) { issue(last == "rule" ? "redemption" : "doubt", w, -1); return; }
  issue("path", w, -1);
  if (house().path != "rule") return;
  for (size_t f = 1; f < s.factions.size(); f++) if (FactionState& x = s.factions[f]; x.in && x.truce > 0) { x.truce = 0; say(nameOf(int(f)) + " ended the truce. They know what you are now.", -1); }
}
// A tyrant who has beaten everybody else still has to face the people. True once that is behind them.
bool Campaign::uprising() {
  if (house().path != "rule") return true;
  for (auto& b : s.beats) if (b.rfind("uprising ", 0) == 0) return s.night > std::atoi(b.c_str() + 9);
  const int home = homeOf(kPlayer);
  const Troop* who = rules.troop("resistance");
  if (!who) for (auto& t : rules.troops) if (t.faction.empty() && !t.champion && (!who || t.strength > who->strength)) who = &t;
  if (home < 0 || !who) return true;
  s.beats.push_back("uprising " + std::to_string(s.night));
  Attack a{kNobody, -1, home, {}, {}};
  for (auto& d : s.districts) if (team(d.owner)) for (size_t q = d.squads.size(); q-- > 0;) if (rules.troop(d.squads[q])->champion && a.squads.size() < 3) { a.squads.push_back(d.squads[q]); d.squads.erase(d.squads.begin() + long(q)); }   // the other heroes lead them
  while (a.squads.size() < size_t(std::min(kMostSquads, 6 + s.daring))) a.squads.push_back(who->id);
  s.pending.push_back(a);
  issue("uprising", wordsFor(-1, -1, home), -1);
  say("They are coming for you tonight, all of them, to " + rules.districts[size_t(home)].name + ".", -1, home);
  return false;
}

// ------------------------------------------------------------------ at dawn
void Campaign::unfold(Rng& r) {
  crossroads();
  for (size_t c = 0; c < s.chains.size(); c++) {
    const Chain& k = rules.chainsIn[c];
    ChainState& x = s.chains[c];
    std::vector<int> gangs, unknown;
    for (size_t i = 1; i < s.factions.size(); i++) if (s.factions[i].in && s.factions[i].chain == int(c) && !rules.factions[i].hidden) { gangs.push_back(int(i)); if (!s.factions[i].known) unknown.push_back(int(i)); }
    const int nights = s.night - x.since;
    auto pending = [&](const std::string& troop) { return std::any_of(s.pending.begin(), s.pending.end(), [&](const Attack& a) { return holds(a.squads, troop); }); };
    if (x.stage == ChainState::Hidden) {
      x.clues += .3f + hope() * 1.2f;   // people who believe in you tell you things
      if (gangs.empty()) x.clues = std::max(x.clues, float(rules.clues));
      // One name after the other, the street gangs first.
      const int all = int(gangs.size()), found = all - int(unknown.size());
      if (!unknown.empty() && x.clues >= float(rules.clues) * float(found + 1) / float(all + 1)) {
        auto street = std::find_if(unknown.begin(), unknown.end(), [&](int f) { return rules.factions[size_t(f)].street; });
        reveal(street != unknown.end() ? *street : unknown[0], found ? nullptr : "pattern");
      }
      if (x.clues >= float(rules.clues)) {
        x.stage = ChainState::Lieutenant; x.since = s.night;
        callOut(int(c), k.lieutenant, 1, r);
        issue("lieutenant", wordsFor(int(c), -1, x.lair), -1, k.lieutenant);
        say(rules.villain(k.lieutenant)->name + " has come out, and holds " + (x.lair >= 0 ? rules.districts[size_t(x.lair)].name : rules.city) + ".", -1, x.lair);
        for (int f : unknown) reveal(f, rules.factions[size_t(f)].street ? nullptr : "traitor");
      }
      continue;
    }
    if (x.stage == ChainState::Gap) {
      int held = landmarks(kPlayer);   // your friends' count as well
      for (int f = 1; f < int(s.factions.size()); f++) if (team(f) && s.factions[size_t(f)].in && s.factions[size_t(f)].friendly()) held += landmarks(f);
      if (nights < 2 || (held < cover(int(c)) && nights < rules.patience)) continue;
      x.stage = ChainState::Mastermind; x.since = s.night;
      callOut(int(c), k.mastermind, 2, r);
      issue("mastermind", wordsFor(int(c), -1, x.lair), -1, k.mastermind);
      say(rules.villain(k.mastermind)->name + " has come in person" + (x.lair >= 0 ? ", to " + rules.districts[size_t(x.lair)].name : "") + ". This is where it ends.", -1, x.lair);
      int came = -1;
      for (size_t i = 1; i < s.factions.size(); i++) if (FactionState& o = s.factions[i]; o.in && o.chain < 0 && o.truce > 0) { lend(int(i), 1); came = int(i); say(nameOf(int(i)) + " sent people to stand with you.", 1); }
      if (came > 0) issue("allies", wordsFor(int(c), came, -1), came, k.mastermind);
      continue;
    }
    if (x.stage != ChainState::Lieutenant && x.stage != ChainState::Mastermind) continue;
    const bool top = x.stage == ChainState::Mastermind;
    const std::string& chief = top ? k.mastermind : k.lieutenant;
    // Driven out but not caught, they turn up somewhere else.
    if (const int at = lairOf(chief); at >= 0) x.lair = at;
    else if (!pending(chief)) { callOut(int(c), chief, 1, r); say(rules.villain(chief)->name + " has been seen again" + (x.lair >= 0 ? ", in " + rules.districts[size_t(x.lair)].name : "") + ".", -1, x.lair); }
    // Left alone for too long, they come to you: whoever hides from the big fight gets it on their own doorstep.
    if (const int home = homeOf(kPlayer); nights > 0 && nights % rules.patience == 0 && home >= 0 && x.lair >= 0 && s.districts[size_t(x.lair)].owner > 0 && lairOf(chief) == x.lair) {
      DistrictState& d = s.districts[size_t(x.lair)];
      Attack a{d.owner, x.lair, home, {chief}, {}};
      d.squads.erase(std::find(d.squads.begin(), d.squads.end(), chief));
      while (d.squads.size() > 1 && a.squads.size() < size_t(3 + s.daring)) { a.squads.push_back(d.squads.back()); d.squads.pop_back(); }
      s.pending.push_back(a);
      issue("march", wordsFor(int(c), d.owner, home), -1, chief);
      say(rules.villain(chief)->name + " is marching on " + rules.districts[size_t(home)].name + ". They will be there tonight.", -1, home);
    }
    // The plot takes a step.
    const int every = top ? std::max(2, k.every / 2) : k.every;
    if (nights > 0 && nights % every == 0) {
      use(k.effects, -1);
      if (k.recruits > 0) { const int f = rules.faction(k.army); if (const int home = homeOf(f); home >= 0) for (auto& t : rules.troops) if (t.faction == k.army && !t.champion) { station(f, home, std::vector<std::string>(size_t(k.recruits), t.id)); break; } }
      if (!k.steps.empty()) { Writer w(rules.book, r.next()); say(k.plot + ": " + w.fill(k.steps[size_t(r.range(0, int(k.steps.size()) - 1))], {{"boss", top ? rules.villain(k.mastermind)->name : "somebody"}, {"city", rules.city}, {"us", rules.us}, {"base", rules.base}}), -1); }
    }
    // An offer to those who still stand alone. A truce with you keeps them out of it.
    if (nights > 0 && nights % 5 == 0 && r.chance(.45f)) {
      std::vector<int> alone;
      for (size_t i = 1; i < s.factions.size(); i++) if (const FactionState& o = s.factions[i]; o.in && o.chain < 0 && o.truce <= 0 && !rules.factions[i].hidden && !dealWith(int(i)) && !(team(int(i)) && o.friendly())) alone.push_back(int(i));
      if (alone.empty()) continue;
      const int f = alone[size_t(r.range(0, int(alone.size()) - 1))], home = homeOf(f);
      Words w = wordsFor(int(c), f, home);
      const Faction& asked = rules.factions[size_t(f)];
      if (asked.role == "hireling") {   // everybody else is asked to join; these are asked what it costs
        if (!r.chance(float(asked.bids) * .02f)) continue;
        s.factions[size_t(f)].chain = int(c); s.factions[size_t(f)].known = true; s.factions[size_t(f)].until = s.night + 8;
        issue("outbid", w, f);
        say(nameOf(f) + " works for " + rules.villain(chief)->name + " now, for eight nights.", -1, home);
      } else if (asked.role != "team" && r.chance(.65f)) {
        s.factions[size_t(f)].chain = int(c); s.factions[size_t(f)].known = true;
        issue("recruit", w, f, chief);
        say(nameOf(f) + " has gone over to " + rules.villain(chief)->name + ".", -1, home);
      } else if (home >= 0) {
        DistrictState& d = s.districts[size_t(home)];
        d.squads.resize(d.squads.size() / 2); d.unrest = std::min(100, d.unrest + 40); d.fort = 0;
        s.factions[size_t(f)].grudge = 0;
        issue("crushed", w, f, chief);
        say(rules.villain(chief)->name + " burned down half of " + rules.districts[size_t(home)].name + ". " + nameOf(f) + " had said no.", -1, home);
      }
    }
  }
  // When every ladder is broken, what the masterminds were afraid of.
  if (rules.finale && !s.threats.empty() && s.threats[0].stage == ThreatState::Asleep && std::all_of(s.chains.begin(), s.chains.end(), [](auto& o) { return o.stage == ChainState::Broken; })) {
    ThreatState& t = s.threats[0];
    if (t.night > s.night + 1) { t.night = s.night + 1; return; }
    if (t.night > s.night) return;
    // Somewhere that is not the player's, or else anywhere but home.
    std::vector<int> sky;
    for (int pass = 0; pass < 2 && sky.empty(); pass++) for (size_t i = 0; i < s.districts.size(); i++) if (int(i) != homeOf(kPlayer) && (pass || s.districts[i].owner != kPlayer)) sky.push_back(int(i));
    t.at = sky.empty() ? 0 : sky[size_t(r.range(0, int(sky.size()) - 1))];
    t.stage = ThreatState::Stirring;
    for (size_t i = 1; i < s.factions.size(); i++) if (FactionState& o = s.factions[i]; o.in) { o.truce = 99; o.grudge = 0; lend(int(i), 1); say(nameOf(int(i)) + " stands with you now.", 1); }
    issue("finale", wordsFor(-1, -1, t.at), -1, "finale");
  }
}

}  // namespace neo
