// Carries out orders: getting into position, picking targets, starting attacks.
#include "game/game.h"

namespace neo {

float Game::reach(const Unit& u, const PowerDef& p, const Unit* t) const {
  return p.range + u.radius() + (t ? t->radius() : 0);
}

UnitId Game::nearestEnemy(const Unit& u, float range, bool needSight) const {
  UnitId best = -1;
  float bd = range;
  for (auto& o : units) {
    if (!o.active || o.down || !hostile(u.team, o.team) || (u.team == Team::Heroes && o.team == Team::Hunters)) continue;   // nobody on the team fights the police unasked
    const float d = length(o.pos - u.pos) - o.radius();
    if (needSight && d > 9 && underWater(o) && !underWater(u)) continue;
    if (d >= bd || (needSight && !world.lineOfSight(u.chest(), o.chest()))) continue;
    bd = d;
    best = o.id;
  }
  return best;
}

void Game::startAct(Unit& u, Act a, float len, Vec3 at) { u.act = a; u.actTime = 0; u.actLength = len; u.actTarget = at; }

// Begins a power if it is ready and in range. The effect follows after its wind-up.
bool Game::tryPower(Unit& u, const PowerDef& p, Vec3 at, UnitId target) {
  if (u.pending || u.dazed > 0 || u.move == Move::Thrown || u.move == Move::Leap || u.move == Move::Dash || (u.move == Move::Travel && u.trip.phase == Trip::Gone) || !rules->canUse(u.combat, p)) return false;
  const Unit* aimed = unit(target);
  if (aimed && !rules->locked(u.combat, p, aimed->combat)) return false;
  const int rounds = rules->spend(u.combat, p);
  if (!rounds) return false;
  u.pendingRounds = rounds;
  u.pending = &p;
  u.pendingIn = p.windup;
  u.pendingPos = at;
  u.pendingTarget = target;
  if (u.drives()) { if (length(xz(at - u.pos)) > .2f) u.turret = dirYaw(at - u.pos); }   // the gun turns, not the car
  else if (!u.def->aquatic) u.yaw = lerp(0, 1, 1) * dirYaw(length(xz(at - u.pos)) > .2f ? at - u.pos : yawDir(u.yaw));  // snap round: hits should feel instant
  Act a = Act::Cast;
  float len = p.windup + .3f;
  switch (p.shape) {
    case PowerShape::Strike: a = Act::Strike; u.combo++; len = p.windup + .2f; break;
    case PowerShape::Bolt: a = p.fx == "bullet" || p.fx == "rocket" || p.fx.rfind("weapon_", 0) == 0 ? Act::Shoot : Act::Cast; break;
    case PowerShape::Beam: case PowerShape::Chain: a = Act::Beam; len = p.windup + .5f; break;
    case PowerShape::Cone: case PowerShape::Burst: a = Act::Slam; break;
    case PowerShape::Hurl: a = Act::Hurl; len = p.windup + .35f; break;
    default: break;
  }
  if (const Object* o = held(u); o && &p == &o->swing) { a = Act::Swing; len = p.windup + .3f; }
  startAct(u, a, len * std::sqrt(std::max(u.scale.ratio, 1.f)), at);
  return true;
}

// Chase and hit. Returns false when the target is gone.
bool Game::engage(Unit& u, UnitId id) {
  Unit* t = unit(id);
  const PowerDef* p = basicPower(u);
  if (!t || t->down) return false;
  if (u.drives()) return driveAt(u, *t, p);
  if (!p) return false;
  const Vec3 flat = t->pos - u.pos;
  const float vertMargin = t->move == Move::Thrown ? u.height * 1.6f : u.height;
  const float d = p->shape == PowerShape::Strike ? std::max(distXZ(u.pos, t->pos), std::fabs(flat.y) - vertMargin) : length(flat);
  const float r = reach(u, *p, t);
  const bool sight = p->shape == PowerShape::Strike || p->indirect || world.lineOfSight(u.chest(), t->chest());
  // A flyer with fists swoops in on the target; the strike ends the dive.
  if (u.move == Move::Air && p->shape == PowerShape::Strike && d < 16 && rules->canUse(u.combat, *p)) {
    u.leapTo = t->pos - normalize(Vec3{flat.x, 0, flat.z}) * (t->radius() + u.radius() + .5f);
    u.moving = nullptr; u.dashHit.clear();
    if (distXZ(u.pos, t->pos) > r) { setMove(u, Move::Dash); return true; }
  }
  if (d < p->minRange && !u.held) { steerTo(u, u.pos - normalize(Vec3{flat.x, 0, flat.z}) * 6.f, .5f); return true; }   // too close to lob at
  if (d <= r && sight) {
    if (u.move == Move::Air && u.machine() && !u.held) u.pathGoal = t->pos + yawDir(dirYaw(flat * -1.f) + .5f) * std::min(r * .6f, 18.f);   // an aircraft circles what it shoots at
    else if (u.move == Move::Air) u.pathGoal = u.pos; else if (u.def->aquatic && !u.held) circleWater(u, t->pos, r); else moveGround(u, {});
    if (u.act == Act::None) faceTowards(u, t->pos, 1.5f);
    tryPower(u, *p, t->chest(), id);
  } else if (!u.held) {
    // Close the last stretch in a burst.
    if (p->shape == PowerShape::Strike && u.def->hero && d > 7 && d < 18 && !u.def->travel.empty() && u.def->travel[0].burst && u.move == Move::Ground && u.sinceHit > .2f && world.lineOfSight(u.chest(), t->chest())) {
      Vec3 stop = t->pos - normalize(Vec3{flat.x, 0, flat.z}) * (r * .8f);
      if (startTrip(u, stop, .5f, true)) return true;
    }
    steerTo(u, t->pos, sight ? r * .85f : 1);
  } else moveGround(u, {});
  return true;
}

void Game::fireOnTheMove(Unit& u) {
  if (u.crouched || u.pending || u.dazed > 0 || (u.team != Team::Heroes && u.alert != Alert::Fighting)) return;
  if (u.move == Move::Thrown || u.move == Move::Leap || u.move == Move::Dash || (u.move == Move::Travel && u.trip.phase == Trip::Gone)) return;
  const PowerDef* p = basicPower(u);
  if (!p || p->shape == PowerShape::Strike || p->range < 6.f || !rules->canUse(u.combat, *p)) return;
  auto valid = [&](const Unit* t) {
    if (!t || t->down || !hostile(u.team, t->team)) return false;
    const float d = length(t->pos - u.pos);
    if (d < p->minRange || d > reach(u, *p, t)) return false;
    return p->indirect || world.lineOfSight(u.chest(), t->chest());
  };
  Unit* t = unit(u.target);
  if (!valid(t)) {
    const UnitId id = nearestEnemy(u, p->range + u.radius(), !p->indirect);
    t = unit(id);
    if (!valid(t)) return;
  }
  u.target = t->id;
  tryPower(u, *p, t->chest(), t->id);
}

void Game::runOrders(Unit& u) {
  if (u.clinging >= 0 && (u.orders.empty() || u.orders.front().type != Order::Board)) launch(u, yawDir(u.yaw + kPi / 2) * 4.f + Vec3{0, 3, 0});   // told to do something else: lets go
  if (u.move == Move::Thrown || u.move == Move::Leap || u.move == Move::Dash || u.dazed > 0 || vitals(u).stunned) { if (u.move == Move::Air) u.pathGoal = u.pos; return; }
  while (!u.orders.empty() && u.orders.front().type == Order::Attack) {
    const Unit* t = unit(u.orders.front().target);
    if (t && !t->down && hostile(u.team, t->team)) break;
    finishOrder(u);
  }
  if (u.orders.empty()) {
    if (u.move == Move::Water && !u.def->aquatic && u.team != Team::Heroes) {  // make for the bank
      Vec3 shore = world.nav.nearestWalkable(u.pos, .3f, 30);
      moveWater(u, normalize(Vec3{shore.x - u.pos.x, 0, shore.z - u.pos.z}) * u.def->swimSpeed);
      return;
    }
    // Idle fighters defend themselves, without wandering off.
    if (u.target >= 0 && engage(u, u.target)) return;
    u.target = -1;
    moveGround(u, {});
    return;
  }
  Order& o = u.orders.front();
  switch (o.type) {
    case Order::Move:
      fireOnTheMove(u);
      if (steerTo(u, o.pos, .35f)) { finishOrder(u); u.home = u.pos; }
      break;
    case Order::Patrol:
      fireOnTheMove(u);
      if (steerTo(u, o.pos, .6f)) finishOrder(u);
      break;
    case Order::AttackMove: {
      UnitId t = u.target;
      if (Unit* x = unit(t); !x || x->down) t = u.target = nearestEnemy(u, u.def->sight * .7f, true);
      if (t >= 0 && engage(u, t)) break;
      if (steerTo(u, o.pos, .6f)) finishOrder(u);
      break;
    }
    case Order::Attack: if (!engage(u, o.target)) finishOrder(u); break;
    case Order::AttackGround: {
      const PowerDef* p = basicPower(u);
      const Vec3 at = o.prop >= 0 ? world.props[size_t(o.prop)].pos + Vec3{0, .8f, 0} : o.pos;
      if (!p || (o.prop >= 0 && !world.props[size_t(o.prop)].alive)) { finishOrder(u); break; }
      const float r = p->range + u.radius() + (o.prop >= 0 ? propDef(world.props[size_t(o.prop)].type).radius : .6f);
      if (distXZ(u.pos, at) <= r) { moveGround(u, {}); if (u.move == Move::Air) u.pathGoal = u.pos; if (u.act == Act::None) faceTowards(u, at, 2); tryPower(u, *p, at, -1); }
      else if (steerTo(u, at, r * .9f) && distXZ(u.pos, at) > r + 1.5f) finishOrder(u);
      break;
    }
    case Order::UsePower: {
      const PowerDef* p = slotPower(u, o.power);
      if (!p) { finishOrder(u); break; }
      Unit* t = unit(o.target);
      if (o.target >= 0 && (!t || t->down != p->fallen)) { finishOrder(u); break; }
      const Vec3 at = t ? t->chest() : o.pos;
      const bool self = (p->shape == PowerShape::Ward && (p->radius > 0 || p->range <= 2)) || p->shape == PowerShape::Burst;
      const bool inRange = self || distXZ(u.pos, at) <= reach(u, *p, t);
      if (inRange) { if (tryPower(u, *p, at, o.target) || rules->cooldownLeft(u.combat, *p) > .4f || !rules->canUse(u.combat, *p)) finishOrder(u); else moveGround(u, {}); }
      else steerTo(u, at, reach(u, *p, t) * .92f);
      break;
    }
    case Order::Grab: if (grabOrder(u, o)) finishOrder(u); break;
    case Order::Board: if (boardOrder(u, o)) finishOrder(u); break;
    case Order::Throw: if (throwOrder(u, o)) finishOrder(u); break;
    case Order::TravelTo:   // in style even when it is near
      fireOnTheMove(u);
      if ((u.move == Move::Ground || u.move == Move::Water) && distXZ(u.pos, o.pos) > 4 && startTrip(u, o.pos, .6f, true)) break;
      if (steerTo(u, o.pos, .6f)) finishOrder(u);
      break;
  }
}

}  // namespace neo
