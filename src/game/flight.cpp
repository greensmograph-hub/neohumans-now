// How rounds leave the barrel and fly: bursts, guided missiles, grenades that roll, boomerangs,
// ricochets. Every kind is a mix of the flight numbers in PowerDef, which come from the weapon in
// the combat rules, so a new weapon needs no code here. What a round hits is in physics.cpp.
#include "game/game.h"

namespace neo {

// Turns a velocity towards a direction by at most `angle`, keeping its speed.
static Vec3 turned(Vec3 vel, Vec3 want, float angle) {
  const float speed = length(vel);
  const Vec3 d = vel * (1 / std::max(speed, .001f));
  const float c = std::clamp(dot(d, want), -1.f, 1.f);
  if (std::acos(c) <= angle) return want * speed;
  Vec3 side = want - d * c;
  side = length(side) > .001f ? normalize(side) : normalize(Vec3{d.z, 0, -d.x} + Vec3{.001f, 0, 0});
  return (d * std::cos(angle) + side * std::sin(angle)) * speed;
}

void Game::fireRound(Unit& u, const PowerDef& p, UnitId target, Vec3 at, int round) {
  const Unit* t = unit(target);
  const Vec3 from = u.chest() + yawDir(u.drives() ? u.turret : u.yaw) * (u.radius() + .25f * u.scale.ratio) + Vec3{0, u.drives() ? u.height * .3f : 0, 0};
  Projectile b;
  b.power = &p; b.owner = u.id; b.team = u.team; b.target = target;
  b.pos = b.prev = from;
  b.piercing = p.pierce; b.bounces = p.bounces;
  b.life = p.range / p.speed * 1.6f + .5f;
  Vec3 aim = at;
  if (t) { const Vec3 mid = t->def->length > 0 ? t->nearest(from) : t->chest(); aim = p.homing > 0 ? mid : mid + t->vel * (length(mid - from) / p.speed * .7f); }
  Vec3 d = aim - from;
  const float dist = length(d), flat = length(xz(d));
  const float stray = rules->scatter(u.combat, p, round);
  const float a = rng.range(-1.f, 1.f) * stray, b2 = rng.range(-1.f, 1.f) * stray;
  if (p.indirect) {  // up and over whatever is in between
    const float time = std::clamp(flat / 18, 2.f, 3.2f), miss = std::tan(std::min(stray, .5f)) * flat;
    d += Vec3{a, 0, b2} * (miss / std::max(stray, .001f));
    b.gravity = kGravity;
    b.vel = {d.x / time, d.y / time + .5f * kGravity * time, d.z / time};
    b.life = time * 1.5f + p.fuse;
  } else {
    d = normalize(d);
    const Vec3 side = normalize(Vec3{d.z, 0, -d.x});
    d = normalize(d + side * a + Vec3{0, b2 * .5f, 0});
    if (p.curve > 0) {  // starts wide of the mark by just as much as it will bend back
      const float off = std::min(p.curve * dist / p.speed * .5f, 1.1f), yaw = dirYaw(d) - off;
      const float level = length(xz(d));
      d = Vec3{yawDir(yaw).x * level, d.y, yawDir(yaw).z * level};
    }
    b.vel = d * p.speed;
    if (p.topAttack && t && flat > 8) b.vel = normalize(d + Vec3{0, .8f, 0}) * p.speed;
    if (p.arc > 0) { b.gravity = p.arc; b.vel.y += p.arc * (dist / p.speed) * .5f; }
    if (p.returns) b.life = dist / p.speed + 2.f / p.speed;
  }
  projectiles.push_back(b);
  emit({Fx::Muzzle, from, normalize(b.vel), p.force > 20 ? 1.5f : .6f, p.color, p.fx, u.id});
}

void Game::tickVolleys() {
  for (size_t i = 0; i < volleys.size(); i++) {
    Volley& v = volleys[i];
    Unit* u = unit(v.owner);
    if (!u || u->down || u->dazed > 0) { volleys.erase(volleys.begin() + long(i)); i--; continue; }
    for (v.next -= kTick; v.next <= 0 && v.round < v.rounds; v.next += v.power->burstGap) {
      const Unit* t = unit(v.target);
      fireRound(*u, *v.power, t && t->down ? -1 : v.target, t ? t->chest() : v.at, v.round++);
    }
    if (v.round >= v.rounds) { volleys.erase(volleys.begin() + long(i)); i--; }
  }
}

// Before each step: turn, chase, come home. True when it goes off here.
bool Game::steerShot(Projectile& b) {
  const PowerDef& p = *b.power;
  b.age++;
  if (b.returning) {
    Unit* u = unit(b.owner);
    if (!u || u->down) { b.returning = false; b.gravity = kGravity; return false; }
    const Vec3 to = u->chest() - b.pos;
    if (length(to) < p.speed * kTick + u->radius() + .5f) { rules->caught(u->combat, p, false); b.dead = true; return false; }
    b.vel = turned(b.vel, normalize(to), (7 + float(b.age) * .1f) * kTick);
    return false;
  }
  if (b.resting >= 0) { b.resting += kTick; return b.resting >= p.fuse; }
  if (p.curve > 0) {
    const float flat = length(xz(b.vel));
    const Vec3 d = yawDir(dirYaw(b.vel) + p.curve * kTick);
    b.vel = {d.x * flat, b.vel.y, d.z * flat};
  }
  if (b.age % 5 == 0 && rules->shotDown(p, int(b.team), b.pos)) {
    emit({Fx::Cue, b.pos, {}, 1, {}, "event_intercept"});
    shout(b.pos + Vec3{0, 1, 0}, "INTERCEPTED", rgb(0xa0e0ff), .8f);
    b.dead = true;
    return false;
  }
  if (p.homing <= 0 || p.torpedo) return false;   // torpedoes listen for themselves, see water.cpp
  Unit* t = unit(b.target);
  if (!t || t->down) return false;
  Vec3 to = t->nearest(b.pos) - b.pos;
  const float l = length(to);
  if (!b.tricked && l < p.speed * .7f) {
    b.tricked = true;
    if (rules->decoyed(t->combat)) { b.target = -1; return false; }
  }
  if (l < t->radius() + p.speed * kTick * .5f + p.radius * .3f) return true;
  if (p.topAttack && length(xz(to)) > 12) to.y += std::min(length(xz(to)) * .5f, 12.f);   // climbs, then comes down on top
  b.vel = turned(b.vel, normalize(to), p.homing * (1 + float(b.age) * .06f) * kTick);   // ever tighter, so it never circles
  return false;
}

// It met a person or a wall. True when it flies on rather than stopping here.
bool Game::shotGoesOn(Projectile& b, Unit* struck) {
  const PowerDef& p = *b.power;
  const Vec3 dir = normalize(b.vel);
  if (struck) {
    b.met[size_t(b.meetings++) % b.met.size()] = struck->id;
    if (p.fuse > 0 && b.prop < 0) { b.vel = b.vel * -.15f; if (b.resting < 0) b.resting = 0; return true; }   // a grenade drops at their feet
    if (b.piercing > 0) { b.piercing--; return true; }
  } else if (p.fuse > 0 && b.prop < 0) {
    if (b.resting < 0) b.resting = 0;
    b.gravity = kGravity;
    bounceOff(b, .35f);
    return true;
  }
  if (b.bounces > 0 && !b.returning) {
    b.bounces--;
    // A trick shot: on to the nearest one it has a clear line to, or else off the wall.
    const Unit* next = nullptr;
    float best = 14;
    for (auto& o : units) {
      if (!o.active || o.down || !hostile(b.team, o.team) || b.hasMet(o.id)) continue;
      const float d = length(o.chest() - b.pos);
      if (d < best && world.lineOfSight(b.pos - dir * .3f, o.chest())) { best = d; next = &o; }
    }
    if (next) { b.pos -= dir * .2f; b.vel = normalize(next->chest() - b.pos) * p.speed; b.target = next->id; }
    else if (!struck) bounceOff(b, 1);
    if (next || !struck) { b.life = std::max(b.life, best / p.speed + .3f); emit({Fx::Spark, b.pos, dir * -1.f, .7f, p.color, p.fx}); return true; }
  }
  if (p.returns && !b.returning) { b.vel = b.vel * -1.f; comeBack(b); return true; }
  return false;
}

void Game::comeBack(Projectile& b) {
  b.returning = true;
  b.gravity = 0;
  b.age = 0;
  b.meetings = 0;
  b.met.fill(-1);
  b.life = 4;
  b.vel = normalize(b.vel) * b.power->speed;
}

// Blocks are square, so the wall that was hit faces along one axis: whichever one is blocked.
void Game::bounceOff(Projectile& b, float keep) {
  const Vec3 dir = normalize(b.vel), back = b.pos - dir * .12f;
  auto blocked = [&](Vec3 q) { return world.voxels.solid(q) || q.y < world.groundHeight(q.x, q.z); };
  auto sign = [](float v) { return v < 0 ? -1.f : 1.f; };
  bool any = false;
  if (blocked(back + Vec3{0, sign(dir.y) * .25f, 0})) { b.vel.y *= -1; any = true; }
  if (blocked(back + Vec3{sign(dir.x) * .25f, 0, 0})) { b.vel.x *= -1; any = true; }
  if (blocked(back + Vec3{0, 0, sign(dir.z) * .25f})) { b.vel.z *= -1; any = true; }
  if (!any) b.vel = b.vel * -1.f;
  b.vel = b.vel * keep;
  b.pos = back;
}

}  // namespace neo
