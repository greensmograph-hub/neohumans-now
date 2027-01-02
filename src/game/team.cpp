// Levels, injuries, personalities and minions. Each tick it lets the team talk, keeps friends close to
// each other stronger, and steers the crew; settle() writes a battle into the record.
#include <cstdio>
#include "game/game.h"

namespace neo {

// ---- what there is ----
static std::vector<std::string> cut(const std::string& s, char by) {
  std::vector<std::string> out;
  for (size_t at = 0, c; at <= s.size(); at = c + 1) { c = std::min(s.find(by, at), s.size()); if (std::string w = trim(s.substr(at, c - at)); !w.empty()) out.push_back(w); }
  return out;
}

static bool readLine(Lines& into, const std::string& key, const std::string& value) {
  for (const char* k : {"start", "kill", "hurt", "down", "boss", "level", "win", "idle"}) if (key == k) { into[key] = cut(value, '|'); return true; }
  return false;
}

bool TeamRules::read(const DataBlock& b, std::vector<std::string>& errors) {
  auto check = [&](std::initializer_list<const char*> known, Lines* lines) {
    for (auto& [k, v] : b.values) if (std::none_of(known.begin(), known.end(), [&, &k = k](const char* n) { return k == n; }) && !(lines && readLine(*lines, k, v)) && k != "line") errors.push_back(b.where + ": unknown key '" + k + "'");
  };
  if (b.type == "perk") {
    check({"name", "text", "rule", "needs", "crew", "heal", "xp"}, nullptr);
    perks.push_back({b.id, b.str("name", b.id), b.str("text"), b.str("rule"), b.integer("needs", 2), b.integer("crew"), b.integer("heal"), b.num("xp", 1)});
  } else if (b.type == "wound") {
    check({"text", "becomes", "battles", "common"}, nullptr);
    wounds[b.id] = {b.id, b.str("text"), b.str("becomes"), std::max(1, b.integer("battles", 2)), b.flag("common")};
  } else if (b.type == "personality") {
    Personality p{b.id, b.str("name", b.id), b.str("text"), b.str("rule"), b.str("alone"), b.num("eager", 13), b.num("guard"), b.num("retreat"), b.num("xp", 1), {}};
    check({"name", "text", "rule", "alone", "eager", "guard", "retreat", "xp"}, &p.lines);
    personalities.push_back(std::move(p));
  } else if (b.type == "voice") check({}, &voices[b.id]);
  else if (b.type == "talk") {
    check({"bond"}, nullptr);
    Talk t{b.id, b.integer("bond"), {}};
    for (auto& [k, v] : b.values) if (k == "line") { const auto p = cut(v, '|'); if (p.size() == 2) t.lines.push_back({p[0], p[1]}); else errors.push_back(b.where + ": line needs who | words"); }
    talks.push_back(std::move(t));
  } else if (b.type == "crew") {
    check({"name", "text", "units", "won"}, nullptr);
    crews.push_back({b.id, b.str("name", b.id), b.str("text"), b.list("units"), b.integer("won")});
  } else return false;
  return true;
}

// ---- what a team has ----
float xpForLevel(int level) { return 32.f * float(level - 1) * float(level); }
int levelOf(const Career& c) { int l = 1; while (l < kTopLevel && c.xp >= xpForLevel(l + 1)) l++; return l; }
int perksToPick(const Career& c) { return std::max(0, levelOf(c) - 1 - int(c.perks.size())); }

std::vector<const Perk*> perkOffer(const TeamRules& r, const std::string& unit, const Career& c) {
  if (!perksToPick(c)) return {};
  std::vector<const Perk*> left;
  for (auto& p : r.perks) if (p.needs <= int(c.perks.size()) + 2 && std::find(c.perks.begin(), c.perks.end(), p.id) == c.perks.end()) left.push_back(&p);
  uint32_t h = 2166136261u;
  for (char ch : unit) h = (h ^ uint8_t(ch)) * 16777619u;
  Rng dice(h + uint32_t(c.perks.size()) * 7919u);
  while (left.size() > 3) left.erase(left.begin() + dice.range(0, int(left.size()) - 1));
  return left;
}

std::string bondKey(const std::string& a, const std::string& b) { return a < b ? a + "+" + b : b + "+" + a; }
int bondLevel(const TeamRecord& t, const std::string& a, const std::string& b) {
  const auto i = t.together.find(bondKey(a, b));
  const int n = i == t.together.end() ? 0 : i->second;
  return n >= 12 ? 3 : n >= 6 ? 2 : n >= 2 ? 1 : 0;
}
const char* bondName(int level) { static const char* const names[] = {"New to each other", "Teammates", "Friends", "Inseparable"}; return names[std::clamp(level, 0, 3)]; }

std::string saveTeam(const TeamRecord& t) {
  std::string s = "[team record]\ncrew = " + t.crew + "\nwon = " + std::to_string(t.won) + "\nreputation = " + std::to_string(t.reputation) + "\nsaved = " + std::to_string(t.saved) + "\n";
  for (auto& [id, c] : t.careers) {
    s += "\n[career " + id + "]\nxp = " + std::to_string(c.xp) + "\nbattles = " + std::to_string(c.battles) + "\ntakedowns = " + std::to_string(c.takedowns) + "\nfalls = " + std::to_string(c.falls) + "\n";
    std::string perks, hurts;
    for (auto& p : c.perks) perks += (perks.empty() ? "" : ", ") + p;
    for (auto& h : c.hurts) hurts += (hurts.empty() ? "" : ", ") + h.id + " " + std::to_string(h.battles);
    if (!perks.empty()) s += "perks = " + perks + "\n";
    if (!hurts.empty()) s += "injuries = " + hurts + "\n";
  }
  for (auto& [who, n] : t.together) s += "\n[together " + who + "]\nbattles = " + std::to_string(n) + "\n";
  return s;
}

TeamRecord loadTeam(const TeamRules& r, const std::vector<DataBlock>& data) {
  TeamRecord t;
  auto count = [](const DataBlock& b, const char* k) { return int(std::clamp(b.num(k), 0.f, 1e6f)); };
  for (auto& b : data) {
    if (b.type == "team") { t.won = count(b, "won"); t.saved = count(b, "saved"); t.reputation = std::clamp(b.num("reputation", kFreshReputation), 0.f, 100.f); if (const Crew* c = r.crew(b.str("crew")); c && c->won <= t.won) t.crew = c->id; }
    else if (b.type == "together") t.together[b.id] = count(b, "battles");
    else if (b.type == "career") {
      Career c;
      c.xp = std::clamp(b.num("xp"), 0.f, 1e6f);
      c.battles = count(b, "battles"); c.takedowns = count(b, "takedowns"); c.falls = count(b, "falls");
      for (auto& p : b.list("perks")) if (r.perk(p) && int(c.perks.size()) < levelOf(c) - 1 && std::find(c.perks.begin(), c.perks.end(), p) == c.perks.end()) c.perks.push_back(p);
      for (auto& h : b.list("injuries")) {
        const auto w = cut(h, ' ');
        if (w.size() == 2 && r.wounds.count(w[0]) && c.hurts.size() < kMostHurts) c.hurts.push_back({w[0], std::clamp(std::atoi(w[1].c_str()), 1, 9)});
      }
      t.careers[b.id] = std::move(c);
    }
  }
  return t;
}

void absorb(TeamRecord& into, const TeamRecord& battle) {
  for (auto& [id, c] : battle.careers) {
    if (id == "hero:") continue;   // a hero nobody has saved
    Career& mine = into.careers[id];
    std::vector<std::string> perks = std::move(mine.perks);
    for (auto& p : c.perks) if (std::find(perks.begin(), perks.end(), p) == perks.end()) perks.push_back(p);
    mine = c;
    if (int(perks.size()) > levelOf(c) - 1) perks.resize(size_t(levelOf(c) - 1));
    mine.perks = std::move(perks);
  }
  into.together = battle.together;
  into.won = battle.won;
  into.reputation = battle.reputation;
  into.saved = battle.saved;
}

// ---- in battle ----
const Personality* Game::temperOf(const Unit& u) const { return u.minion ? nullptr : defs.team.personality(u.def->personality); }

int Game::standing() const {
  int n = 0;
  for (auto& u : units) n += u.active && !u.down && u.team == Team::Heroes && !u.minion;
  return n;
}

// Puts a hero's history on a fresh body: what they have learned, what they are like and what still hurts.
void Game::applyCareer(Unit& u) {
  if (!u.def->hero || u.minion) return;
  const Career& c = record.of(u.def->id);
  if (const int level = levelOf(c); level > 1) rules->give(u.combat, "veteran", 0, level - 1);
  for (auto& id : c.perks) if (const Perk* p = defs.team.perk(id); p && !p->rule.empty()) rules->give(u.combat, p->rule);
  if (const Personality* p = temperOf(u); p && !p->rule.empty()) rules->give(u.combat, p->rule);
  for (auto& h : c.hurts) rules->give(u.combat, h.id, -1);
  rules->restore(u.combat);
  u.vitals = rules->vitals(u.combat);
  u.scars.clear();
}

// The other side sends its better people against a better team. In the story that grows with the
// chapters, so a strong team gets an easy start and a new one is never asked for more than it has.
void Game::harden(Unit& u) {
  if (custom_) return;
  if (challenge_ < 0) {
    int all = 0, heroes = 0;
    for (auto& h : units) if (h.team == Team::Heroes && h.def->hero && !h.minion) { all += levelOf(record.of(h.def->id)) - 1; heroes++; }
    challenge_ = heroes ? all / heroes : 0;
    if (story_) challenge_ = std::min(challenge_, stage);
  }
  if (challenge_ > 0) { rules->give(u.combat, "seasoned", 0, challenge_); rules->restore(u.combat); u.vitals = rules->vitals(u.combat); }
}

// The crew comes up round the heroes. Called again at each chapter, it makes up the losses.
void Game::muster() {
  for (auto& u : units) if (u.here() && u.minion && u.crew) { if (u.aboard >= 0) stepOut(u); if (!u.down) letGo(u); u.active = false; }
  const Crew* crew = defs.team.crew(record.crew);
  const Unit* lead = nullptr;
  for (auto& u : units) if (!lead && u.active && !u.down && u.team == Team::Heroes && u.def->hero && !u.def->aquatic) lead = &u;
  if (!crew || crew->units.empty() || !lead) return;
  int more = 0, level = 0, heroes = 0;
  for (auto& u : units) if (u.active && u.team == Team::Heroes && u.def->hero) {
    const Career& c = record.of(u.def->id);
    level += levelOf(c); heroes++;
    for (auto& id : c.perks) if (const Perk* p = defs.team.perk(id)) more += p->crew;
  }
  const int n = int(crew->units.size()) + more + level / std::max(heroes, 1) / 4 + (defs.city.standings.empty() ? 0 : standingNow().crew);
  const Vec3 at = lead->pos, back = yawDir(lead->yaw) * -1.f, side{back.z, 0, -back.x};
  const UnitId leader = lead->id;
  const float yaw = lead->yaw;
  for (int i = 0; i < n; i++) {
    const Vec3 p = at + back * (5.5f + float(i / 4) * 2.2f) + side * (float(i % 4) * 2.2f - 3.3f);
    const UnitId id = spawn(crew->units[size_t(i) % crew->units.size()], Team::Heroes, p, yaw);
    if (Unit* u = unit(id)) { u->minion = u->crew = true; u->leader = leader; u->rank = i; }
  }
}

// Minions. What the player orders comes first; after that they keep up with their leader and fight whoever is near.
void Game::thinkMinion(Unit& u) {
  if (!u.orders.empty()) { runOrders(u); return; }
  if (u.move == Move::Thrown || u.move == Move::Leap || u.move == Move::Dash || u.dazed > 0 || u.vitals.stunned) return;
  Unit* lead = unit(u.leader);
  if (!lead || lead->down || lead->team != u.team) {
    lead = nullptr;
    for (auto& h : units) if (h.active && !h.down && h.team == u.team && !h.minion && (!lead || distXZ(h.pos, u.pos) < distXZ(lead->pos, u.pos))) lead = &h;
    u.leader = lead ? lead->id : -1;
  }
  const bool follows = lead && !u.posted && !u.held;
  // Room in the leader's car, and it is standing still: in they get.
  if (follows && lead->machine() && freeSeats(*lead) > 0 && lead->gripped < 0 && length(lead->vel) < 3 && mayBoard(u, *lead->def) && distXZ(lead->pos, u.pos) < 14) { boardStep(u, lead->id); return; }
  const float away = follows ? distXZ(lead->pos, u.pos) : 0;
  const bool scared = u.vitals.fleeing;
  const PowerDef* weapon = basicPower(u);
  const bool brawler = !weapon || weapon->range < 5;
  // Nobody sensible boxes a war machine: unless told to, fists stay out of it and the rest keep well back.
  auto tooBig = [&](UnitId id) { const Unit* t = unit(id); return t && brawler && t->def->boss && t->height > u.height * 2; };
  if (follows && (tickCount + u.id) % 15 == 0) { u.wary = false; for (auto& b : units) if (b.active && !b.down && b.def->boss && b.height > u.height * 2 && hostile(u.team, b.team) && distXZ(b.pos, lead->pos) < 40) { u.wary = true; u.fear = b.pos; } }
  if (scared || away > 30) u.target = -1;
  else if ((tickCount + u.id) % 6 == 0) {
    const Unit* t = unit(u.target);
    const PowerDef* p = weapon;
    if (!t || t->down || !hostile(u.team, t->team)) {
      u.target = nearestEnemy(u, u.held && p ? p->range : std::max(15.f, p ? p->range : 0.f), true);
      // Otherwise help with whatever the leader is hitting.
      if (u.target < 0 && follows) { const Unit* his = unit(!lead->orders.empty() && lead->orders.front().type == Order::Attack ? lead->orders.front().target : lead->target); if (his && !his->down && hostile(u.team, his->team) && distXZ(his->pos, u.pos) < 32) u.target = his->id; }
      if (tooBig(u.target)) u.target = -1;
    }
  }
  if (u.target >= 0 && engage(u, u.target)) return;
  u.target = -1;
  if (!follows) { if (u.posted && !u.held && distXZ(u.pos, u.home) > 3) steerTo(u, u.home, 1); else moveGround(u, {}); return; }
  // A place in a loose block behind the leader. It moves only when he has, so that nobody fidgets.
  if (u.wary) {   // behind the leader as seen from the monster, out of reach of its feet
    const Vec3 off = normalize(Vec3{lead->pos.x - u.fear.x + .01f, 0, lead->pos.z - u.fear.z}), side{off.z, 0, -off.x};
    const Vec3 want = world.nav.nearestWalkable(u.fear + off * std::max(20.f, distXZ(lead->pos, u.fear) + 5) + side * (float(u.rank) * 2.f - 7), .5f);
    if (distXZ(u.home, want) > 5) u.home = want;
    u.placed = false;
  } else if (distXZ(u.home, lead->pos) > 7 + lead->radius() + float(u.rank / 4) * 2 || !u.placed) {
    const Vec3 heading = length(xz(lead->vel)) > 1 ? normalize(Vec3{lead->vel.x, 0, lead->vel.z}) : yawDir(lead->yaw), side{heading.z, 0, -heading.x};
    u.home = lead->pos - heading * (2.5f + lead->radius() + float(u.rank / 4) * 1.8f) + side * (float(u.rank % 4) * 1.8f - 2.7f);
    u.placed = true;
  }
  if (distXZ(u.pos, u.home) < 1.5f) moveGround(u, {}); else steerTo(u, u.home, 1);
}

// With no orders, a hero does what somebody like that would do. True if they have found something.
bool Game::followTemper(Unit& u) {
  const Personality* p = temperOf(u);
  if (!p || u.held || u.crouched) return false;
  if (p->retreat > 0 && u.vitals.health < u.vitals.maxHealth * p->retreat && u.nextRetreat < time) {
    if (const UnitId near = nearestEnemy(u, 14, false); near >= 0) {
      const Vec3 from = units[size_t(near)].pos;
      Order o;
      o.pos = world.nav.nearestWalkable(u.pos + normalize(Vec3{u.pos.x - from.x + .01f, 0, u.pos.z - from.z}) * 15.f, .5f);
      u.nextRetreat = time + 8;
      if (world.inBounds(o.pos, 6)) { u.target = -1; u.orders.push_back(o); return true; }
    }
  }
  if (p->guard > 0) for (auto& f : units) {
    if (!f.active || f.down || f.id == u.id || f.team != u.team || f.minion || f.sinceHit > 1.5f || distXZ(f.pos, u.pos) > p->guard) continue;
    const Unit* foe = unit(f.lastHitBy);
    if (foe && !foe->down && hostile(u.team, foe->team) && distXZ(foe->pos, u.pos) < p->guard * 1.3f) { u.target = foe->id; return true; }
  }
  return false;
}

// ---- talking ----
// Chatter has its own dice, so that words never change how a battle goes.
bool Game::say(const Unit& u, const char* when, float chance, bool sure) {
  if (!u.here() || u.minion || !u.def->hero || (u.down && !sure) || !chatter_.chance(chance)) return false;
  if (time < (sure ? quietUntil_ - 2.5f : quietUntil_)) return false;
  const std::vector<std::string>* words = nullptr;
  if (const Personality* p = temperOf(u)) if (auto i = p->lines.find(when); i != p->lines.end()) words = &i->second;
  if (auto v = defs.team.voices.find(u.def->id); v != defs.team.voices.end()) if (auto i = v->second.find(when); i != v->second.end()) words = &i->second;
  if (!words || words->empty()) return false;
  speak(u.id, (*words)[size_t(chatter_.range(0, int(words->size()) - 1))]);
  return true;
}
void Game::speak(UnitId who, const std::string& words) {
  speech.erase(std::remove_if(speech.begin(), speech.end(), [&](const Speech& s) { return s.who == who; }), speech.end());
  speech.push_back({who, words, 0});
  quietUntil_ = time + 4.5f;
}

const Unit* Game::anyHero(UnitId but) {
  std::vector<const Unit*> up;
  for (auto& u : units) if (u.here() && !u.down && u.team == Team::Heroes && u.def->hero && !u.minion && u.id != but) up.push_back(&u);
  return up.empty() ? nullptr : up[size_t(chatter_.range(0, int(up.size()) - 1))];
}

// One of the short talks whose speakers are all here, or else a line from somebody.
void Game::openWithTalk() {
  std::vector<const Talk*> fit;
  for (auto& t : defs.team.talks) {
    bool ok = !t.lines.empty() && std::find(talked_.begin(), talked_.end(), t.id) == talked_.end();
    for (auto& [who, words] : t.lines) ok = ok && std::any_of(units.begin(), units.end(), [&, &who = who](const Unit& u) { return u.here() && !u.down && u.team == Team::Heroes && u.def->id == who; });
    if (ok && t.bond > 0) ok = bondLevel(record, t.lines[0].first, t.lines[std::min<size_t>(1, t.lines.size() - 1)].first) >= t.bond;
    if (ok) fit.push_back(&t);
  }
  if (!fit.empty() && chatter_.chance(.6f)) { talk_ = fit[size_t(chatter_.range(0, int(fit.size()) - 1))]; talkAt_ = 0; talked_.push_back(talk_->id); }
  else if (const Unit* u = anyHero()) say(*u, "start", 1, true);
}

// ---- experience ----
void Game::learn(Unit& u, float xp) {
  if (!u.def->hero || u.minion || xp <= 0) return;
  Career& c = record.careers[u.def->id];
  const int before = levelOf(c);
  c.xp += xp;
  const int after = levelOf(c);
  if (after == before) return;
  if (!u.down) for (int i = before; i < after; i++) rules->give(u.combat, "veteran");
  emit({Fx::Shout, u.chest() + Vec3{0, u.height * .6f, 0}, {}, 1.1f, rgb(0xffe070), "LEVEL UP!", u.id});
  emit({Fx::LevelUp, u.pos, {}, u.scale.ratio, rgb(0xffe070), {}, u.id});
  say(u, "level", 1, true);
}

constexpr int kBossWorth = 240;   // a kaiju is worth thousands to the combat rules; nobody learns that much in a day
// Half to whoever struck the last blow, half shared by the team, whether or not they are still standing.
void Game::shareExperience(const Unit& fallen) {
  if (custom_ || training_ || !hostile(Team::Heroes, fallen.team) || fallen.citizen.role != Civic::None) return;   // nobody learns from beating up the police
  std::vector<Unit*> team;
  float faster = 1;
  for (auto& u : units) if (u.here() && u.team == Team::Heroes && u.def->hero && !u.minion) {
    team.push_back(&u);
    for (auto& id : record.of(u.def->id).perks) if (const Perk* p = defs.team.perk(id)) faster = std::max(faster, p->xp);
  }
  if (team.empty()) return;
  const float worth = float(std::clamp(rules->worth(fallen.combat), fallen.def->boss ? kBossWorth : 1, kBossWorth)) * faster * difficulty.xpScale;
  Unit* by = const_cast<Unit*>(driver(unit(fallen.lastHitBy)));   // running somebody over is the driver's doing
  if (by && (by->minion || !by->def->hero || by->team != Team::Heroes)) by = nullptr;
  if (by) record.careers[by->def->id].takedowns++;
  for (Unit* u : team) { const Personality* p = temperOf(*u); learn(*u, (worth * (by ? .5f : 1.f) / float(team.size()) + (u == by ? worth * .5f : 0)) * (p ? p->xp : 1)); }
}

bool Game::pickPerk(Unit& u, int which) {
  if (!u.def->hero || u.minion) return false;
  const auto offer = perkOffer(defs.team, u.def->id, record.of(u.def->id));
  if (which < 0 || which >= int(offer.size())) return false;
  record.careers[u.def->id].perks.push_back(offer[size_t(which)]->id);
  if (!offer[size_t(which)]->rule.empty() && !u.down) rules->give(u.combat, offer[size_t(which)]->rule);
  emit({Fx::Note, u.chest() + Vec3{0, u.height * .6f, 0}, {}, 1, rgb(0xffe070), offer[size_t(which)]->name, u.id});
  return true;
}

// ---- the end of a battle, or of a chapter ----
// Winning heals old injuries by a battle and keeps the new ones. Losing keeps what was learned, and the
// bodies go back to how they were, so that a second try is never harder than the first.
void Game::settle(bool won) {
  if (custom_ || training_) return;
  settled++;
  report.clear();
  printHeadline(won);
  std::vector<std::string> here;
  for (auto& u : units) {
    if (!u.here() || u.team != Team::Heroes || !u.def->hero || u.minion) continue;
    if (std::find(here.begin(), here.end(), u.def->id) != here.end()) continue;
    here.push_back(u.def->id);
    Career& c = record.careers[u.def->id];
    c.battles++;
    c.falls += u.down;
    if (!won) continue;
    std::vector<std::string> now = u.down ? u.scars : rules->injuries(u.combat);
    auto takeOut = [&](const std::string& id) { const auto i = std::find(now.begin(), now.end(), id); if (i == now.end()) return false; now.erase(i); return true; };
    std::vector<Career::Hurt> keep;
    int heal = 0;
    for (auto& id : c.perks) if (const Perk* p = defs.team.perk(id)) heal += p->heal;
    for (auto& h : c.hurts) {   // the old ones; one that is gone was healed during the fight
      const bool still = takeOut(h.id);
      if (still && --h.battles > 0) keep.push_back(h); else report.push_back({u.def->id, u.def->name + " has recovered: " + rules->statusName(h.id), false});
    }
    std::vector<std::string> fresh;
    for (auto& id : now) if (auto w = defs.team.wounds.find(id); w != defs.team.wounds.end()) fresh.push_back(id);
    if (u.down && fresh.empty()) {   // nobody is knocked out for nothing
      std::vector<std::string> may;
      for (auto& [id, w] : defs.team.wounds) if (w.common && rules->canSuffer(u.combat, id)) may.push_back(id);
      if (!may.empty()) fresh.push_back(may[size_t(rng.range(0, int(may.size()) - 1))]);
    }
    for (auto& id : fresh) {
      const Wound& w = defs.team.wounds.at(id);
      const std::string as = w.becomes.empty() ? id : w.becomes;
      const auto old = std::find_if(keep.begin(), keep.end(), [&](auto& h) { return h.id == as; });
      const int battles = std::max(1, w.battles - heal);
      if (old != keep.end()) { old->battles = std::max(old->battles, battles); continue; }
      if (keep.size() >= kMostHurts) break;
      keep.push_back({as, battles});
      report.push_back({u.def->id, u.def->name + " is injured: " + rules->statusName(as) + ", " + std::to_string(battles) + (battles == 1 ? " battle" : " battles"), true});
    }
    c.hurts = std::move(keep);
  }
  if (won) {
    record.won++;
    for (auto& [id, c] : record.careers) if (std::find(here.begin(), here.end(), id) == here.end())   // a rest heals twice as fast
      c.hurts.erase(std::remove_if(c.hurts.begin(), c.hurts.end(), [](auto& h) { return (h.battles -= 2) <= 0; }), c.hurts.end());
    for (size_t i = 0; i < here.size(); i++) for (size_t k = i + 1; k < here.size(); k++) {
      const int before = bondLevel(record, here[i], here[k]);
      record.together[bondKey(here[i], here[k])]++;
      if (const int after = bondLevel(record, here[i], here[k]); after > before) report.push_back({here[i], defs.find(here[i])->name + " and " + defs.find(here[k])->name + ": " + bondName(after), false});
    }
    for (auto& c : defs.team.crews) if (c.won == record.won) report.push_back({"", "New minions: " + c.name, false});
    if (const Unit* u = anyHero()) say(*u, "win", 1, true);
  }
}

void Game::tickTeam() {
  for (auto& s : speech) s.age += kTick;
  speech.erase(std::remove_if(speech.begin(), speech.end(), [](const Speech& s) { return s.age > s.length(); }), speech.end());
  if (talk_ && time >= quietUntil_ - 1.7f) {
    const auto& [who, words] = talk_->lines[talkAt_++];
    const Unit* by = nullptr;
    for (auto& u : units) if (u.here() && !u.down && u.team == Team::Heroes && u.def->id == who) by = &u;
    if (by) speak(by->id, words);
    if (!by || talkAt_ >= talk_->lines.size()) talk_ = nullptr;
  }
  // The first words wait for the banner, and in the story for Dispatch.
  if (talkIn_ > 0 && (talkIn_ -= kTick) <= 0 && outcome == Outcome::Playing) openWithTalk();
  if (tickCount % 15) return;

  std::vector<Unit*> team;
  for (auto& u : units) if (u.active && !u.down && u.team == Team::Heroes && u.def->hero && !u.minion) team.push_back(&u);
  for (size_t i = 0; i < team.size(); i++) {
    bool company = false;
    for (size_t k = 0; k < team.size(); k++) if (k != i) {
      const float d = distXZ(team[i]->pos, team[k]->pos);
      company |= d < 12;
      if (k > i && d < 14) if (const int b = bondLevel(record, team[i]->def->id, team[k]->def->id)) for (Unit* u : {team[i], team[k]}) rules->give(u->combat, "bond_" + std::to_string(b));
    }
    Unit& u = *team[i];
    if (const Personality* p = temperOf(u); p && !company && !p->alone.empty()) rules->give(u.combat, p->alone);
    const float share = u.vitals.health / std::max(u.vitals.maxHealth, 1.f);
    if (share > .7f) u.complained = false;
    if (share < .35f && !u.complained && say(u, "hurt", 1, true)) u.complained = true;
  }
  bool fight = false;
  for (auto& u : units) if (u.active && !u.down && hostile(Team::Heroes, u.team)) {
    fight |= u.alert == Alert::Fighting;
    if (u.def->boss && !u.announced && time > 3) { u.announced = true; if (const Unit* h = anyHero()) say(*h, "boss", 1, true); }
  }
  for (const Unit* u : team) fight |= u->sinceHit < 5;
  idle_ = fight ? 0 : idle_ + kTick * 15;
  if (idle_ > 25 && outcome == Outcome::Playing) { idle_ = 0; if (const Unit* h = anyHero()) say(*h, "idle", 1); }
}

// Everybody feels it when one of the team goes down; those who are close to them most of all.
void Game::mourn(const Unit& fallen) {
  const Unit* closest = nullptr;
  int best = -1;
  for (auto& u : units) {
    if (!u.active || u.down || u.team != Team::Heroes || !u.def->hero || u.minion || u.id == fallen.id) continue;
    const int b = bondLevel(record, u.def->id, fallen.def->id);
    if (b > 0) rules->give(u.combat, "avenging_friend", 6.f + 4.f * float(b));
    if (b > best) { best = b; closest = &u; }
  }
  if (closest) say(*closest, "down", 1, true);
}

}  // namespace neo
