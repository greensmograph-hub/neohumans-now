// People with a gun and no powers get behind something when somebody shoots back. What stops a shot is
// coverFor() in carry.cpp; this is only about going there and keeping low. The same for every side.
#include "game/game.h"

namespace neo {
namespace {
constexpr float kLook = 9;            // how far anybody runs for it
}

// Somewhere near with something solid between it and the one who shoots, still in range of them.
bool Game::findCover(Unit& u, const Unit& from, float range) const {
  float best = kLook;
  bool found = false;
  for (size_t i = 0; i < world.props.size(); i++) {
    const Prop& p = world.props[i];
    if (!p.alive || p.lean != 0 || distXZ(p.pos, u.pos) > kLook + 2) continue;
    const PropDef& q = propDef(p.type);
    if (!q.blocks || q.radius * p.scale < .33f || p.hp < q.hp * .35f) continue;   // nothing about to give
    const float top = q.box.y * p.scale;
    if (top < u.height * .6f || std::fabs(p.pos.y - u.pos.y) > .8f) continue;
    const Vec3 away = normalize(Vec3{p.pos.x - from.pos.x, 0, p.pos.z - from.pos.z}), side{away.z, 0, -away.x}, f = yawDir(p.yaw);
    const bool car = q.box.z > q.box.x * 1.5f;
    auto half = [&](Vec3 d) { return p.scale * (car ? std::fabs(dot(f, d)) * q.box.z * .5f + std::fabs(f.x * d.z - f.z * d.x) * q.box.x * .5f : q.radius); };
    const float out = half(away) + u.radius() + .25f, wide = half(side);
    for (float s : {0.f, -1.f, 1.f}) {
      if (s != 0 && wide < 1.3f) break;   // room for one
      const Vec3 at = p.pos + away * out + side * (s * (wide - .5f));
      const float d = distXZ(at, u.pos);
      if (d >= best || distXZ(at, from.pos) > range * .95f || !world.nav.walkable(at, u.radius())) continue;
      if (std::any_of(units.begin(), units.end(), [&](const Unit& o) { return o.active && !o.down && o.id != u.id && (distXZ(o.pos, at) < .8f || (o.coverProp != kNoCover && distXZ(o.coverAt, at) < .8f)); })) continue;
      if (!world.lineOfSight(Vec3{at.x, at.y + u.height * .62f, at.z}, from.chest())) continue;
      best = d; found = true;
      u.coverAt = at; u.coverProp = int(i);
    }
  }
  return found;
}

// With nothing to hide behind, at least nobody stands in a heap: a few steps to the side, where there is room.
bool Game::findRoom(Unit& u, const Unit& from, float range) const {
  const Vec3 away = normalize(Vec3{u.pos.x - from.pos.x, 0, u.pos.z - from.pos.z}), side{away.z, 0, -away.x};
  float left = 0, right = 0;
  int close = 0;
  for (auto& o : units) {
    if (!o.active || o.down || o.id == u.id || o.team != u.team || o.machine() || distXZ(o.pos, u.pos) > 6) continue;
    close += distXZ(o.pos, u.pos) < 1.3f;
    const float s = dot(o.pos - u.pos, side);
    (s > 0 ? right : left) += 1;
  }
  if (!close) return false;
  const float way = left == right ? (u.id % 2 ? 1.f : -1.f) : left < right ? -1.f : 1.f;
  for (float step : {3.f, 5.f, 1.6f}) {
    const Vec3 at = u.pos + side * (way * step) + away * (float(u.id % 3) * .9f);
    if (distXZ(at, from.pos) > range * .95f || !world.inBounds(at, 4) || !world.nav.walkable(at, u.radius()) || !world.lineOfSight(Vec3{at.x, at.y + u.height * .62f, at.z}, from.chest())) continue;
    if (std::any_of(units.begin(), units.end(), [&](const Unit& o) { return o.active && !o.down && o.id != u.id && (distXZ(o.pos, at) < 1.1f || (o.coverProp != kNoCover && distXZ(o.coverAt, at) < 1.1f)); })) continue;
    u.coverAt = at; u.coverProp = kSpread;
    return true;
  }
  return false;
}

// True while it is still on the way there. Called with a target in range and in sight.
bool Game::takeCover(Unit& u, const Unit& t, float range) {
  if (u.def->hero || u.def->boss || u.machine() || u.def->flies || u.move != Move::Ground || !u.scale.usesPaths || range < 8) return false;
  const PowerDef* his = basicPower(t);
  const bool shoots = t.drives() || (his && his->shape != PowerShape::Strike && his->range >= 8);
  // Fists are coming: nothing to gain behind a car. Nor is there from something that looks over it, or from
  // one of the heroes, who would only pick it up.
  if (!shoots || t.def->hero || distXZ(t.pos, u.pos) < 5 || t.height > u.height * 2.5f) { u.coverProp = kNoCover; return false; }
  if (u.held) { u.low = true; if (!coverFor(t.chest(), u)) u.low = false; return false; }
  const auto good = [&] { if (u.coverProp == kSpread) return distXZ(u.coverAt, t.pos) <= range; const Prop& p = world.props[size_t(u.coverProp)]; return p.alive && p.lean == 0 && distXZ(u.coverAt, t.pos) <= range && dot(normalize(u.coverAt - p.pos), normalize(p.pos - t.pos)) > .35f; };
  if (u.coverProp != kNoCover && (u.stuck > 1 || !good())) { u.coverProp = kNoCover; u.coverIn = 2; }
  if (u.coverProp == kNoCover) {
    if ((u.coverIn -= kTick) > 0) return false;
    u.coverIn = 1.2f + float(u.id % 7) * .1f;
    if (!findCover(u, t, range) && !findRoom(u, t, range)) return false;
  }
  if (distXZ(u.pos, u.coverAt) > .6f) { if (u.pending) return false; steerTo(u, u.coverAt, .4f); return true; }
  if (u.coverProp == kSpread) u.coverProp = kNoCover; else u.low = true;
  return false;
}

}  // namespace neo
