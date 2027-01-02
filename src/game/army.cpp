// The player's squads in a battle of the campaign: who is on the ground, who waits down the road, and
// calling those in. What one minion does is in team.cpp (thinkMinion).
#include "game/game.h"

namespace neo {
namespace {
constexpr int kOnTheGround = 5;       // squads; more than that and nobody can tell them apart, nor draw them on an old laptop
constexpr float kBetweenCalls = 12;
}  // namespace

// The same place, or the nearest to it that can be walked to from the one they fight over. Nobody begins
// in a walled yard: people with no powers would stand there all night.
Vec3 Game::openGround(Vec3 at) {
  const Vec3 from = world.nav.nearestWalkable(scene0_, .6f), to = world.nav.nearestWalkable(at, .6f);
  std::vector<Vec3> path;
  if (distXZ(from, to) < 2 || !world.nav.findPath(from, to, .6f, path, 40000) || path.empty() || distXZ(path.back(), to) < 2) return at;
  return path.back();
}

// Everybody in the squad, and whoever drives what it came with.
void Game::fieldSquad(size_t q, Vec3 at, float yaw, bool round) {
  const Skirmish& s = *skirmish_;
  Squad& squad = squads[q];
  at = openGround(at);
  squad.waiting = false;
  UnitId lead = -1;
  for (auto& u : units) if (lead < 0 && u.team == Team::Heroes && !u.minion) lead = u.id;
  const int hard = s.ours[q].grade + (s.defending ? s.fort * 2 : 0);
  auto add = [&](const std::string& who, Vec3 p, float way) -> Unit* {
    Unit* u = unit(spawn(who, Team::Heroes, p, way));
    if (!u) return nullptr;
    u->minion = true; u->leader = lead; u->rank = 8 + int(q) * 8 + int(squad.ids.size()); u->posted = s.defending || lead < 0;
    if (hard > 0) { rules->give(u->combat, "seasoned", 0, hard); rules->restore(u->combat); u->vitals = rules->vitals(u->combat); }
    squad.ids.push_back(u->id);
    return u;
  };
  const Vec3 ahead = yawDir(yaw), side{ahead.z, 0, -ahead.x};
  const auto& who = s.ours[q].who;
  for (size_t i = 0; i < who.size(); i++) {
    const float turn = yaw + float(i) * .22f;
    const Vec3 p = round ? at + yawDir(turn) * (10 + float(i % 2) * 2) : at - ahead * (float(i / 4) * 2) + side * (float(i % 4) * 2 - 3);
    const UnitDef* d = defs.find(who[i]);
    const bool rides = d && d->seats > 0;
    // Spawned for nobody, a machine stands there empty until its own people get in.
    const Vec3 spot = rides ? (round ? at + yawDir(turn) * 15.f : at - ahead * 7.f) : p;
    Unit* u = add(who[i], spot, round ? turn : yaw);
    if (!u || !rides) continue;
    const UnitId m = u->id;
    for (auto& name : d->crew) if (const Unit* c = add(name, spot, yaw)) { const UnitId id = c->id; climbIn(units[size_t(id)], units[size_t(m)]); }
    Unit& made = units[size_t(m)];
    made.leader = lead; made.posted = s.defending || lead < 0; made.home = made.pos;
  }
}

void Game::callIn(size_t q, Vec3 to) {
  if (!skirmish_ || q >= squads.size() || !squads[q].waiting || nextCall > 0 || outcome != Outcome::Playing) return;
  nextCall = kBetweenCalls;
  // From the side the enemy does not come from.
  const Skirmish& s = *skirmish_;
  const Vec3 dir = normalize(Vec3{entry_.x - scene0_.x, 0, entry_.z - scene0_.z}), across{dir.z, 0, -dir.x};
  Vec3 at = (s.defending ? scene0_ - dir * 34.f : entry_) + across * (q % 2 ? 6.f : -6.f);
  at.x = std::clamp(at.x, 10.f, kWorldSize - 10); at.z = std::clamp(at.z, 10.f, kWorldSize - 10);
  if (length(to) <= 0) to = scene0_;
  fieldSquad(q, at, dirYaw(to - at), false);
  Command c;
  c.units = squads[q].ids; c.order.type = Order::AttackMove; c.order.pos = to;
  command(c);
  emit({Fx::Note, at + Vec3{0, 3, 0}, {}, 1, rgb(0x80ffb0), squads[q].name});
}

// Is there anybody left of them who can still fight, or will again?
bool Game::armyStands() {
  bool up = false, ran = false;
  for (auto& q : squads) for (UnitId id : q.ids) { const Unit* u = unit(id); if (!u || u->down || u->team != Team::Heroes) continue; (u->vitals.fleeing ? ran : up) = true; }
  routed_ = up ? 0 : routed_ + kTick;
  return up || (ran && routed_ < 6);
}

void Game::tickArmy() {
  nextCall = std::max(0.f, nextCall - kTick);
  if (standing() || armyStands()) return;
  // Nobody is left to call them, so the next ones come by themselves.
  for (size_t q = 0; q < squads.size(); q++) if (squads[q].waiting) { nextCall = 0; routed_ = 0; callIn(q, scene0_); return; }
}

void Game::changeSides(UnitId id, Team to) {
  Unit* u = unit(id);
  if (!u || u->down || u->team == to) return;
  for (UnitId r : u->riders) { Unit& in = units[size_t(r)]; in.team = to; in.minion = to == Team::Heroes; rules->setTeam(in.combat, int(to)); }
  u->team = to;
  rules->setTeam(u->combat, int(to));
  u->minion = u->posted = to == Team::Heroes;
  u->leader = -1;
  u->home = u->pos;
  u->citizen = {};
  u->orders.clear(); u->path.clear(); u->patrol.clear();
  u->target = -1; u->marching = false; u->held = false;
  u->alert = Alert::Fighting;
  for (auto& o : units) if (o.target == id) o.target = -1;   // old friends and old enemies both look again
  emit({Fx::Note, u->chest() + Vec3{0, u->height * .6f, 0}, {}, 1, to == Team::Heroes ? rgb(0x80ffb0) : rgb(0xff9070), to == Team::Heroes ? "Yours now" : "Turned", id});
}

// Who begins the battle, and who waits for a call.
void Game::placeArmy(Vec3 start, float yaw) {
  const Skirmish& s = *skirmish_;
  const Vec3 ahead = yawDir(yaw), side{ahead.z, 0, -ahead.x};
  squads.clear();
  for (auto& q : s.ours) squads.push_back({q.name, {}, true});
  const size_t n = std::min(squads.size(), size_t(kOnTheGround));
  for (size_t q = 0; q < n; q++) {
    // Those who hold a place stand round it; those who came along walk behind the heroes.
    if (s.defending) fieldSquad(q, scene0_, float(q) * kTau / float(n), true);
    else fieldSquad(q, start - ahead * ((s.heroes.empty() ? 0.f : 9.f) + float(q / 2) * 6) + side * (q % 2 ? 7.f : -7.f), yaw, false);
  }
}

// Squads with nobody to tell them what to do go for whoever is nearest. For demos and tests.
void autoArmy(Game& g) {
  if (!g.inSkirmish()) return;
  if (g.mayChoose() && !g.standing()) for (auto& o : g.skirmish()->offers) if (o.why.empty()) { Command pick; pick.type = Command::Choose; pick.word = o.id; g.command(pick); break; }
  if (g.nextCall <= 0) for (size_t q = 0; q < g.squads.size(); q++) if (g.squads[q].waiting) { Command c; c.type = Command::CallIn; c.order.power = int(q); g.command(c); break; }
  if (g.standing()) return;
  for (auto& q : g.squads) {
    Vec3 mid;
    std::vector<UnitId> free;
    for (UnitId id : q.ids) if (const Unit* u = g.unit(id); u && !u->down && u->team == Team::Heroes && u->orders.empty() && !g.unit(u->target)) { mid += u->pos; free.push_back(id); }
    if (free.empty()) continue;
    mid = mid * (1 / float(free.size()));
    const Unit* best = nullptr;
    for (auto& o : g.units) if (o.active && !o.down && hostile(Team::Heroes, o.team) && !(o.vitals.fleeing && !o.def->boss) && (!best || distXZ(o.pos, mid) < distXZ(best->pos, mid))) best = &o;
    if (!best) continue;
    Command c;
    c.units = free; c.order.type = Order::AttackMove; c.order.pos = best->pos;
    g.command(c);
  }
}

}  // namespace neo
