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
    if (!o.active || o.down || !hostile(u.team, o.team)) continue;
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
  if (u.pending || u.dazed > 0 || u.move == Move::Thrown || u.move == Move::Leap || u.move == Move::Dash || !rules->canUse(u.combat, p)) return false;
  const Unit* aimed = unit(target);
  if (aimed && !rules->locked(u.combat, p, aimed->combat)) return false;
  const int rounds = rules->spend(u.combat, p);
  if (!rounds) return false;
  u.pendingRounds = rounds;
  u.pending = &p;
  u.pendingIn = p.windup;
  u.pendingPos = at;
  u.pendingTarget = target;
  if (!u.def->aquatic) u.yaw = lerp(0, 1, 1) * dirYaw(length(xz(at - u.pos)) > .2f ? at - u.pos : yawDir(u.yaw));  // snap round: hits should feel instant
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

bool Game::travel(Unit& u, Vec3 to) {
  if (u.pending || u.dazed > 0 || (u.move != Move::Ground && u.move != Move::Air && u.move != Move::Water) || u.def->aquatic) return false;
  const float d = distXZ(u.pos, to);
  const float hop = u.def->travel == Travel::Leap ? 26.f : 20.f;
  if (d < 2) return false;
  Vec3 at = d > hop ? lerp(u.pos, to, hop / d) : to;
  switch (u.def->travel) {
    case Travel::Leap:
      at.y = std::max(world.groundHeight(at.x, at.z), world.voxels.topBelow(at.x, u.pos.y + 14, at.z));
      if (world.waterDepth(at.x, at.z) > 1 && at.y < world.waterSurface(at.x, at.z)) return false;
      u.leapFrom = u.pos; u.leapTo = at; u.leapTime = 0; u.leapLength = .28f + distXZ(u.pos, at) * .02f;
      u.moving = nullptr;
      setMove(u, Move::Leap);
      emit({Fx::Dashed, u.pos, {}, 1.5f, rgb(0xb0a890), {}, u.id});
      return true;
    case Travel::Dash: {
      if (u.move == Move::Water && !u.def->waterRun) return false;
      // Stop short of walls. If one is right in front, walk round it instead.
      const Vec3 way = normalize(Vec3{at.x - u.pos.x, 0, at.z - u.pos.z});
      const RayHit wall = world.voxels.raycast(u.pos + Vec3{0, u.height * .5f, 0}, way, distXZ(u.pos, at) + 1);
      if (wall.hit) { if (wall.dist < 3.5f) return false; at = u.pos + way * (wall.dist - 1); }
      at = world.nav.nearestWalkable(at, .3f);
      if (distXZ(u.pos, at) < 2) return false;
      u.leapTo = at; u.moving = nullptr; u.dashHit.clear();
      setMove(u, Move::Dash);
      emit({Fx::Dashed, u.pos, {}, 1, rgb(0xfff0c0), {}, u.id});
      return true;
    }
    default: return false;
  }
}

// Chase and hit. Returns false when the target is gone.
bool Game::engage(Unit& u, UnitId id) {
  Unit* t = unit(id);
  const PowerDef* p = basicPower(u);
  if (!t || t->down || !p) return false;
  const Vec3 flat = t->pos - u.pos;
  const float d = p->shape == PowerShape::Strike ? std::max(distXZ(u.pos, t->pos), std::fabs(flat.y) - u.height) : length(flat);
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
    if (u.move == Move::Air) u.pathGoal = u.pos; else if (u.def->aquatic && !u.held) circleWater(u, t->pos, r); else moveGround(u, {});
    if (u.act == Act::None) faceTowards(u, t->pos, 1.5f);
    tryPower(u, *p, t->chest(), id);
  } else if (!u.held) {
    // Close the last stretch in a burst.
    if (p->shape == PowerShape::Strike && u.def->hero && d > 7 && d < 18 && u.def->travel != Travel::Run && u.move == Move::Ground && u.sinceHit > .2f && world.lineOfSight(u.chest(), t->chest())) {
      Vec3 stop = t->pos - normalize(Vec3{flat.x, 0, flat.z}) * (r * .8f);
      if (travel(u, stop)) return true;
    }
    steerTo(u, t->pos, sight ? r * .85f : 1);
  } else moveGround(u, {});
  return true;
}

void Game::runOrders(Unit& u) {
  if (u.move == Move::Thrown || u.move == Move::Leap || u.move == Move::Dash || u.dazed > 0 || vitals(u).stunned) { if (u.move == Move::Air) u.pathGoal = u.pos; return; }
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
    case Order::Move: if (steerTo(u, o.pos, .35f)) { finishOrder(u); u.home = u.pos; } break;
    case Order::Patrol: if (steerTo(u, o.pos, .6f)) finishOrder(u); break;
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
    case Order::Throw: if (throwOrder(u, o)) finishOrder(u); break;
    case Order::TravelTo:
      if (u.def->travel == Travel::Run || u.def->travel == Travel::Fly) { if (steerTo(u, o.pos, .35f)) finishOrder(u); }
      else if (distXZ(u.pos, o.pos) < 2.5f) o.type = Order::Move;
      else if ((u.move == Move::Ground || u.move == Move::Water) && !travel(u, o.pos)) { if (steerTo(u, o.pos, .35f)) finishOrder(u); }
      break;
  }
}

}  // namespace neo
