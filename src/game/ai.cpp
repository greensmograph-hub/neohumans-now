// Senses and decisions. Guards have a cone of sight, get curious, then fight (the Commandos part).
#include "game/game.h"

namespace neo {

bool Game::canSee(const Unit& u, const Unit& o) const {
  Vec3 d = o.pos - u.pos;
  const float l = length(d);
  float range = u.def->sight * std::max(1.f, std::sqrt(o.scale.ratio));
  if (o.crouched) range *= .45f;
  if (u.alert == Alert::Calm) range *= .8f;
  if (underWater(o) && !underWater(u)) range = std::min(range, 7.f);
  if (l > range) return false;
  const float angle = std::fabs(wrapAngle(dirYaw(d) - u.yaw));
  const float half = u.alert == Alert::Fighting ? kPi : u.def->sightAngle * .5f;
  if (angle > half && l > (o.crouched ? 1.2f : 3.f)) return false;
  return world.lineOfSight(u.pos + Vec3{0, u.height * .9f, 0}, o.chest());
}

void Game::perceive(Unit& u) {
  if (u.team == Team::Heroes) return;
  if ((tickCount + u.id) % 5) return;  // six times a second is plenty
  const float dt = kTick * 5;
  u.sinceSeen += dt;
  if (u.team == Team::Civilians || u.citizen.role != Civic::None) return;
  const Unit* seen = nullptr;
  float best = 1e9f;
  for (auto& o : units) {
    if (!o.active || o.down || !hostile(u.team, o.team)) continue;
    const float d = length(o.pos - u.pos);
    if (d < best && canSee(u, o)) { best = d; seen = &o; }
  }
  if (seen) {
    u.lastSeen = seen->pos;
    u.sinceSeen = 0;
    if (u.alert != Alert::Fighting) {
      u.suspicion += dt * lerp(5, 1.4f, clamp01(best / u.def->sight));
      if (u.alert == Alert::Calm && u.suspicion > .3f) { u.alert = Alert::Curious; emit({Fx::Alerted, u.chest() + Vec3{0, u.height * .6f, 0}, {}, 1, {}, "?", u.id}); }
      if (u.suspicion >= 1 || u.def->boss) {
        u.alert = Alert::Fighting;
        emit({Fx::Alerted, u.chest() + Vec3{0, u.height * .6f, 0}, {}, 1, {}, "!", u.id});
        for (auto& o : units) if (o.active && !o.down && o.team == u.team && o.id != u.id && distXZ(o.pos, u.pos) < 14 && o.alert != Alert::Fighting) { o.alert = Alert::Curious; o.suspicion = .7f; o.lastSeen = u.lastSeen; o.sinceSeen = 0; }
      }
    }
    const Unit* cur = unit(u.target);
    if (!cur || cur->down || length(cur->pos - u.pos) > best * 1.4f) u.target = seen->id;
  } else if (u.alert == Alert::Fighting && u.sinceSeen > 7 && !u.def->boss) { u.alert = Alert::Curious; u.suspicion = .5f; u.target = -1; }
  else if (u.alert == Alert::Curious && u.sinceSeen > 4) { u.suspicion -= dt * .3f; if (u.suspicion <= 0) { u.alert = Alert::Calm; u.suspicion = 0; u.orders.clear(); } }
}

void Game::think(Unit& u) {
  if (u.empty() || u.gripped >= 0) return;
  if (thinkCitizen(u)) return;
  if (u.team == Team::Heroes && u.minion) { thinkMinion(u); return; }
  if (u.team == Team::Heroes) {
    // Heroes pick up a target by themselves only when idle, and only close by.
    if (u.orders.empty() && !u.crouched && (tickCount + u.id) % 6 == 0 && !(u.drives() && !basicPower(u))) {   // a car runs nobody down unasked
      const Unit* t = unit(u.target);
      if ((!t || t->down) && !followTemper(u)) {
        const PowerDef* p = basicPower(u);
        const Personality* mood = temperOf(u);
        u.target = nearestEnemy(u, u.held && p ? p->range : std::max(mood ? mood->eager : 13.f, p ? p->range : 0.f), true);
      }
    }
    runOrders(u);
    return;
  }
  if (u.team == Team::Civilians) {
    if (u.sinceSeen < 3 && u.orders.empty()) {  // run from the noise
      Vec3 away = normalize(Vec3{u.pos.x - u.lastSeen.x + .01f, 0, u.pos.z - u.lastSeen.z});
      Order o;
      const float far = rng.range(14.f, 26.f);
      const Vec3 stray{rng.range(-8.f, 8.f), 0, rng.range(-8.f, 8.f)};
      o.pos = world.nav.nearestWalkable(u.pos + away * far + stray, .4f);
      if (world.inBounds(o.pos, 6)) u.orders.push_back(o);
      u.alert = Alert::Fighting;
    } else if (u.orders.empty() && rng.chance(.006f)) {
      Order o;
      o.pos = u.home + Vec3{rng.range(-12.f, 12.f), 0, rng.range(-4.f, 4.f)};
      u.orders.push_back(o);
      u.alert = Alert::Calm;
    }
    runOrders(u);
    return;
  }
  u.think -= kTick;
  if (vitals(u).fleeing) {  // nerve has broken: get away from the nearest enemy
    u.target = -1;
    if (u.orders.empty() || u.think <= 0) {
      u.think = 1.5f;
      u.orders.clear(); u.path.clear();
      const UnitId near = nearestEnemy(u, 60, false);
      const Vec3 from = near >= 0 ? units[size_t(near)].pos : u.lastSeen;
      Order o;
      o.pos = world.nav.nearestWalkable(u.pos + normalize(Vec3{u.pos.x - from.x + .01f, 0, u.pos.z - from.z}) * 24.f, .4f);
      if (world.inBounds(o.pos, 4)) u.orders.push_back(o);
    }
    runOrders(u);
    return;
  }
  if (u.marching) {   // on its way somewhere: it stops only for who is close, or has just hurt it
    const float baseClose = u.def->boss ? 14.f + u.radius() : 12.f;
    const PowerDef* bp = basicPower(u);
    const float rangedClose = bp && bp->range > baseClose ? std::min(bp->range * .8f, 24.f) : 0.f;
    UnitId near = nearestEnemy(u, u.sinceHit < 2.5f ? std::max(baseClose, 28.f) : baseClose, false);
    if (near < 0 && rangedClose > baseClose) near = nearestEnemy(u, rangedClose, true);
    u.alert = Alert::Fighting;
    if (near < 0) {
      u.target = -1; u.orders.clear();
      if (u.move == Move::Ground || u.move == Move::Air || u.move == Move::Water) { if (!u.pending && u.dazed <= 0 && !vitals(u).stunned) steerTo(u, u.march, 3); }
      return;
    }
    u.target = near;
  }
  if (u.alert == Alert::Fighting) {
    Unit* t = unit(u.target);
    if (t && t->down) t = nullptr;
    u.orders.clear();
    u.crouched = false;
    if (!t) { u.target = nearestEnemy(u, u.def->boss ? 500.f : 60.f, false); if (u.target < 0) { u.alert = Alert::Calm; moveGround(u, {}); } return; }
    if (u.move != Move::Ground && u.move != Move::Air && u.move != Move::Water && u.move != Move::Travel) return;
    if (u.dazed > 0 || vitals(u).stunned) return;
    if (!u.machine() && !u.def->boss) {   // an empty gun truck is there for the taking
      if (u.fetch < 0 && (tickCount + u.id) % 30 == 0) if (const UnitId m = spareMachine(u, 18); m >= 0 && rng.chance(.5f)) u.fetch = m;
      if (u.fetch >= 0) { if (boardStep(u, u.fetch)) u.fetch = -1; return; }
    }
    if (useSurroundings(u, *t)) return;
    if (u.think <= 0 && !u.pending) {
      u.think = rng.range(.35f, .8f);
      const float d = distXZ(t->pos, u.pos);
      for (int i = 0; i < kPowerSlots; i++) {
        const PowerDef* p = slotPower(u, i);
        if (!p || !rules->canUse(u.combat, *p) || d > reach(u, *p, t) || !rng.chance(.6f)) continue;
        if ((p->shape == PowerShape::Burst && d > p->radius) || (p->shape == PowerShape::LeapSlam && d < 6)) continue;
        if (d < p->minRange) continue;
        if (p->shape == PowerShape::Bolt && !p->indirect && !world.lineOfSight(u.chest(), t->chest())) continue;
        if (u.def->boss) emit({Fx::Roar, u.chest(), {}, u.scale.ratio, {}, {}, u.id});
        tryPower(u, *p, t->chest(), t->id);
        return;
      }
    }
    if (!u.pending) engage(u, u.target);
    return;
  }
  if (u.alert == Alert::Curious) {
    // Turn to look, then go and see.
    if (u.sinceSeen < .8f) { moveGround(u, {}); faceTowards(u, u.lastSeen, .5f); }
    else if (steerTo(u, u.lastSeen, 2.5f)) { moveGround(u, {}); u.yaw = wrapAngle(u.yaw + 1.3f * kTick * std::sin(time * 1.5f + float(u.id))); }
    return;
  }
  if (u.orders.empty()) {
    if (!u.patrol.empty()) {
      if (u.think <= 0) { Order o; o.type = Order::Patrol; o.pos = u.patrol[size_t(u.patrolStep++) % u.patrol.size()]; u.orders.push_back(o); u.think = rng.range(1.5f, 4.f); }
      else moveGround(u, {});
    } else if (distXZ(u.pos, u.home) > 2) steerTo(u, u.home, .8f);
    else { moveGround(u, {}); faceTowards(u, u.pos + yawDir(u.homeYaw + .7f * std::sin(time * .5f + float(u.id))), .1f); }
  } else {
    const float keep = u.vel.x;  // stroll rather than run while nothing is wrong
    (void)keep;
    const Order o = u.orders.front();
    Vec3 to{o.pos.x - u.pos.x, 0, o.pos.z - u.pos.z};
    if (length(to) < .8f) finishOrder(u);
    else { u.crouched = true; steerTo(u, o.pos, .6f); u.crouched = false; }
    if (u.stuck > 2) finishOrder(u);
  }
}

}  // namespace neo
