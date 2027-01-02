// What a moving body does to the world around it. One rule for everyone, from size and real speed
// alone, however the body travels: on foot, flying, dashing, thrown, or any style added later.
//
// wind = size compared with a person x (speed / 25 m/s) squared. Some points on that scale:
//   1   a flyer at cruising speed, or a strolling kaiju: dust and leaves
//   4   a speedster's dash: people are shoved, loose things go over
//   9   a speedster at 75 m/s: windows burst
//   70+ a kaiju with super speed: streets torn open, walls down on both sides
// Cost is capped: a body acts once per stretch of ground covered, and only a few may break things per tick.
#include "game/game.h"

namespace neo {

float wakeWind(const Unit& u) { const float v = length(u.pos - u.prevPos) / (kTick * 25); return u.scale.ratio * v * v; }

void Game::disturb(Unit& u) {
  const float moved = length(u.pos - u.prevPos);
  if (moved < .05f || moved > 8) { u.wake = 0; return; }   // standing, or moved by something that is not travel
  const float wind = wakeWind(u);
  if (wind < 1) return;
  const float radius = std::min(u.radius() + .8f * std::sqrt(wind * u.scale.ratio), 14.f);
  if ((u.wake += moved) < std::max(radius * .8f, 2.f)) return;
  u.wake = 0;
  const Vec3 dir = normalize(u.pos - u.prevPos), mid = u.pos + Vec3{0, u.height * .4f, 0};
  const float above = u.pos.y - std::max(world.groundHeight(u.pos.x, u.pos.z), world.waterSurface(u.pos.x, u.pos.z));
  const bool low = above < radius;
  if (low && world.waterDepth(u.pos.x, u.pos.z) > .2f) {
    // disturbWater draws the spray; the wind itself throws up a ridge of water.
    world.water.displace(u.pos, std::min(radius * .6f, 7.f), std::min(radius * std::sqrt(wind) * .25f, 30.f));
  }
  else if (low) emit({Fx::Gust, {u.pos.x, u.pos.y - above, u.pos.z}, dir, radius, {}, {}, u.id});
  if (wind < 3) return;

  // People and cars nearby are thrown outwards and along. Only enemies are hurt.
  for (auto& o : units) {
    if (!o.active || o.down || o.id == u.id || o.id == u.carrier) continue;
    Vec3 d = o.chest() - mid;
    const float l = std::max(0.f, length(d) - o.radius());
    if (l > radius) continue;
    const float push = wind * (1 - l / radius) * o.scale.knockScale * 1.6f;
    const bool foe = hostile(u.team, o.team);
    if (foe && l < u.radius() * .5f + .4f && u.scale.ratio * 1.5f > o.scale.ratio) rules->rush(u.combat, o.combat, (u.pos - u.prevPos) * (1 / kTick));
    else if (foe && wind > 6 && o.scale.ratio < u.scale.ratio * 1.5f) rules->worldDamage(o.combat, u.combat, std::min(wind * .6f, 60.f) * (1 - l / radius));
    if (!foe || o.move == Move::Dash || o.move == Move::Leap) continue;
    if (push > 5) launch(o, normalize(Vec3{d.x, 0, d.z} * (1 / std::max(length(d), .1f)) + dir) * std::min(push, 30.f) + Vec3{0, std::min(push * .4f, 9.f), 0});
    else if (o.move == Move::Ground) o.vel += normalize(Vec3{d.x, 0, d.z}) * push;
  }
  if (wind < 6 || wakesThisTick_ >= 2) return;
  wakesThisTick_++;
  for (size_t i = 0; i < world.props.size(); i++) if (const Prop& p = world.props[i]; p.alive && length(p.pos + Vec3{0, 1, 0} - mid) < radius) damageProp(i, wind * 6, u.id);
  // Glass first, then timber, brick and concrete as the wind grows. Hard runners tear up the road.
  const float force = std::min(wind * 1.2f, 130.f);
  BlastResult r = world.gust(mid, radius, force);
  if (r.removed) { Fx f{Fx::WallBreak, mid, dir * 12, radius * .5f}; f.unit = u.id; f.voxels = std::move(r.sample); f.count = r.removed; emit(std::move(f)); }
  if (above < .6f && u.move != Move::Water && wind > 20) { world.blast(u.pos, std::min(u.radius() * 1.3f, 8.f), force); emit({Fx::Footfall, u.pos, {}, u.scale.ratio, {}, {}, u.id}); }
  if (wind > 15) emit({Fx::Ring, u.pos + Vec3{0, .3f, 0}, {}, radius, rgb(0xe8f0f8), "wind", u.id});
  noise(u.pos, radius * 4, u.id);
}

}  // namespace neo
