// Life in the water: swimmers, hulls, submarines and sea monsters. One set of forces moves them
// all. A body is pushed up by the water it displaces, pulled down by its weight, and held back by
// drag, so big things bob slowly, small ones quickly, and anything driven up fast enough leaps out.
//
// What differs is data (defs.h): how deep it sits, how deep it can go, how fast it turns, and
// whether it is a hull, which needs way on to steer and cannot leave the water.
#include "game/game.h"

namespace neo {

static Vec3 xz3(Vec3 v) { return {v.x, 0, v.z}; }

Vec3 Unit::nearest(Vec3 p) const {
  const float half = def->length * .5f - radius();
  if (spine.size() > 1) {  // a serpent: whichever part of the body is closest
    Vec3 best = chest();
    float bd = length(p - best);
    for (auto& s : spine) { const Vec3 q = s + Vec3{0, height * .5f, 0}; if (const float d = length(p - q); d < bd) { bd = d; best = q; } }
    return best;
  }
  if (half > 0) {  // long and low
    const Vec3 f = yawDir(yaw), mid = pos + Vec3{0, height * .5f, 0};
    return mid + f * std::clamp(dot(p - mid, f), -half, half);
  }
  const float lo = std::min(radius(), height * .5f);
  return {pos.x, std::clamp(p.y, pos.y + lo, std::max(pos.y + lo, pos.y + height - radius() * .6f)), pos.z};
}

bool Game::underWater(const Unit& u) const {
  return u.move == Move::Water && u.pos.y + u.height * .9f < world.waterSurface(u.pos.x, u.pos.z) - .15f;
}

// Sends a hull or a sea creature to a place. It keeps its way on through turns and slows in time to stop.
bool Game::steerWater(Unit& u, Vec3 goal, float closeEnough) {
  const UnitDef& d = *u.def;
  const float dist = distXZ(u.pos, goal), speed = length(xz(u.vel));
  closeEnough = std::max(closeEnough, std::max(d.length * .3f, .5f));
  if (dist <= closeEnough) { u.path.clear(); moveWater(u, {}); return true; }
  const float room = std::min(u.radius(), 3.f);
  if ((u.path.empty() || distXZ(goal, u.pathGoal) > std::max(2.f, dist * .15f) || u.stuck > 1) && --u.repathIn <= 0 && pathsThisTick_ < 6) {
    u.repathIn = 8 + int(rng.next() % 8);
    u.pathGoal = goal; u.pathAt = 0; u.stuck = 0;
    world.navWater.findPath(u.pos, goal, room, u.path);
    pathsThisTick_ += 1 + world.navWater.visited() / 2000;
  }
  const float turning = speed / std::max(d.swimTurn, .1f);    // radius of the circle it is able to turn
  while (u.pathAt + 1 < u.path.size() && distXZ(u.pos, u.path[u.pathAt]) < std::max(1.5f, turning * .5f)) u.pathAt++;
  if (u.pathAt >= u.path.size()) { moveWater(u, {}); return false; }
  const Vec3 next = u.path[u.pathAt], end = u.path.back();
  const float left = distXZ(u.pos, next) + (u.pathAt + 1 < u.path.size() ? distXZ(next, end) : 0);
  if (distXZ(u.pos, end) < closeEnough && distXZ(end, goal) > closeEnough) { u.path.clear(); moveWater(u, {}); return true; }   // as near as the water goes
  const Vec3 way = normalize(Vec3{next.x - u.pos.x, 0, next.z - u.pos.z});
  float want = std::min(d.swimSpeed, std::sqrt(2 * d.swimAccel * .7f * std::max(left - closeEnough * .6f, .05f)));
  // Inside its own turning circle it would orbit for ever, so it eases off to come round.
  const float off = 1 - dot(way, yawDir(u.yaw));
  if (left < turning * 2 && off > .1f) want = std::min(want, std::max(d.swimSpeed * .25f, left * d.swimTurn * .6f));
  moveWater(u, way * std::max(want, .6f));
  return false;
}

// A hull in a fight keeps moving: it turns side-on and circles at gun range.
void Game::circleWater(Unit& u, Vec3 centre, float range) {
  const Vec3 out = normalize(Vec3{u.pos.x - centre.x, 0, u.pos.z - centre.z}), side{out.z, 0, -out.x};
  const float hand = dot(side, yawDir(u.yaw)) >= 0 ? 1.f : -1.f;
  for (float h : {hand, -hand}) {
    const Vec3 to = u.pos + side * (h * 9) + out * std::clamp(range * .8f - distXZ(u.pos, centre), -5.f, 5.f);
    if (!world.navWater.lineClear(u.pos, to, std::min(u.radius(), 3.f))) continue;
    moveWater(u, normalize(Vec3{to.x - u.pos.x, 0, to.z - u.pos.z}) * (u.def->swimSpeed * .6f));
    return;
  }
  moveWater(u, {});
}

void Game::moveWater(Unit& u, Vec3 wish) {
  if (u.swamAt == tickCount) return;   // once a tick, whoever asks first
  u.swamAt = tickCount;
  const UnitDef& d = *u.def;
  // A submarine fights from below and comes up now and then to use what only works up there.
  if (d.hull && d.dive > 0 && u.team != Team::Heroes) u.diving = u.alert == Alert::Fighting && std::fmod(time + float(u.id) * 3, 16.f) < 10;
  const float h = u.height, size = std::sqrt(std::max(u.scale.ratio, .5f)), bed = world.groundHeight(u.pos.x, u.pos.z);
  const float half = std::max(d.length * .5f, u.radius()) * .8f;
  const Vec3 nose = yawDir(u.yaw), beam{nose.z, 0, -nose.x};
  auto level = [&](Vec3 p) {
    if (world.waterDepth(p.x, p.z) <= 0) p = u.pos;   // an end over dry land
    return world.waterSurface(p.x, p.z) + waterSwell(p.x, p.z, time) * clamp01(world.waterDepth(p.x, p.z) * .3f);
  };
  // A long body rides on the average of the water along it, a small one on every ripple.
  const float fore = level(u.pos + nose * half), aft = level(u.pos - nose * half), port = level(u.pos + beam * u.radius()), star = level(u.pos - beam * u.radius());
  const float surface = (fore + aft + port + star) * .25f;
  const Vec2 current = world.water.flow(u.pos.x, u.pos.z);
  const bool wreck = u.down && (d.hull || !d.swims);
  if (u.down || u.dazed > 0) wish = {};
  if (u.dazed > 0) u.dazed -= kTick;

  if (d.waterRun && !u.diving && !u.down && u.dazed <= 0 && length(wish) > 1 && distXZ(u.pos, u.pathGoal) > 5) {  // back up on top and running
    u.vel = normalize(wish) * d.speed;
    u.pos.y = surface;
    u.pitch = u.bank = 0;
    setMove(u, Move::Ground);
    return;
  }

  // How much of it is under. At rest that share is its draught; a swimmer stretched out lies higher.
  const float draught = u.scale.usesPaths && !d.hull ? lerp(d.draught, .6f, clamp01(u.pitch / 1.2f)) : d.draught;
  const float sunk = clamp01((surface - u.pos.y) / h), grip = std::min(sunk / draught, 1.f);

  // Along: thrust, and drag against the water, which may itself be moving.
  const float top = d.swimSpeed * vitals(u).speed * (u.diving && d.hull ? .75f : 1);
  Vec3 rel{u.vel.x - current.x, 0, u.vel.z - current.y};
  const float l = length(wish), want = std::min(l, top);
  float turned = 0;
  if (l > .01f) {
    const float diff = wrapAngle(dirYaw(wish) - u.yaw);
    // A rudder only bites when water runs past it. Arms and fins do not mind.
    const float way = d.hull ? clamp01(.18f + std::fabs(dot(rel, nose)) / (d.swimSpeed * .45f)) : 1;
    turned = std::clamp(diff, -d.swimTurn * way * kTick, d.swimTurn * way * kTick) * grip;
    u.yaw = wrapAngle(u.yaw + turned);
    const Vec3 n = yawDir(u.yaw), s{n.z, 0, -n.x};
    const float along = dot(rel, n), across = dot(rel, s), facing = std::max(dot(wish, n) / l, d.hull ? .25f : .1f);
    rel = n * (along + std::clamp(want * facing - along, -d.swimAccel * 1.2f * kTick, d.swimAccel * kTick) * grip) + s * (across * (1 - std::min((d.hull ? 1.9f : 3.2f) * kTick, 1.f) * grip));
  } else {
    const float along = dot(rel, nose), across = dot(rel, beam), glide = (wreck ? 1.2f : d.hull ? .7f : 1.6f) / size * kTick * grip;   // coasts on
    const float brake = d.hull && !wreck ? std::clamp(along, -d.swimAccel * .3f * kTick, d.swimAccel * .3f * kTick) * grip : 0;    // engines astern
    rel = nose * (along * (1 - std::min(glide, 1.f)) - brake) + beam * (across * (1 - std::min(2.2f * kTick * grip, 1.f)));
  }
  u.vel.x = lerp(u.vel.x, rel.x + current.x, grip > 0 ? 1.f : 0.f);
  u.vel.z = lerp(u.vel.z, rel.z + current.y, grip > 0 ? 1.f : 0.f);

  // Up and down: weight against buoyancy.
  float ay = kGravity * (sunk / draught - 1);
  const float springy = std::sqrt(kGravity / (h * draught));
  if (wreck) {  // fills and goes under, by the stern
    u.sinking = std::min(u.sinking + kTick * .35f / size, 1.f);
    ay = kGravity * (sunk / draught * (1 - u.sinking * 1.1f) - 1 + u.sinking * .85f);
    u.vel.y -= u.vel.y * std::min(1.6f * sunk * kTick, 1.f);
  } else if (u.diving && !u.down) {
    const float deepest = std::max(surface - d.dive - h, bed + (d.hull ? .4f : .15f));
    const float vy = std::clamp((std::min(deepest, surface - h - .2f) - u.pos.y) * 1.5f, -d.swimSpeed * .45f, d.swimSpeed * .45f);
    ay = sunk > .05f ? std::clamp((vy - u.vel.y) * 5, -kGravity * .8f, kGravity * .8f) : -kGravity;
  } else if (surface - u.pos.y > h * 1.25f && u.leaping <= 0) {  // well under: kicks or blows its way up
    ay = std::clamp((std::max(3.f, d.swimSpeed * .45f) - u.vel.y) * 5, -kGravity * .8f, kGravity * .8f);
  } else {
    u.vel.y -= u.vel.y * std::min((u.leaping > 0 ? .1f : .75f) * springy * (grip + .15f * grip * sunk) * kTick, 1.f);
    // Swimmers in a hurry porpoise, and a beast's strike carries it out of the water.
    if (!d.hull && u.leaping <= 0 && grip > .6f && ((!u.orders.empty() && u.orders.front().type == Order::TravelTo && length(rel) > top * .7f && (tickCount + u.id) % 40 == 0) || (u.act == Act::Strike && u.actTime < .05f && !u.scale.usesPaths))) u.leaping = .9f;
    if (u.leaping > 0) { u.leaping -= kTick; if (sunk > .2f && u.vel.y < std::sqrt(2.6f * kGravity * h)) ay += kGravity * 2.5f; }
  }
  u.vel.y = std::clamp(u.vel.y + ay * kTick, -40.f, 24.f);

  Vec3 next = u.pos + u.vel * kTick;
  // Banks, walls and, for hulls, shallows stop it.
  auto open = [&](Vec3 p) {
    if (!d.aquatic) return !world.voxels.solid(p + Vec3{0, h * .5f, 0});
    const Vec3 tip = p + normalize(xz3(u.vel)) * (d.length * .3f);
    if (world.voxels.solid(tip + Vec3{0, h * .7f, 0})) return false;
    const float here = world.groundHeight(u.pos.x, u.pos.z), there = world.groundHeight(p.x, p.z);
    return there <= here || surface - there > h * draught * .85f;      // backing off a shoal is always allowed
  };
  if (!open(next)) {
    Vec3 nx{next.x, next.y, u.pos.z}, nz{u.pos.x, next.y, next.z};
    if (open(nx)) { next = nx; u.vel.z *= .5f; } else if (open(nz)) { next = nz; u.vel.x *= .5f; } else { next = {u.pos.x, next.y, u.pos.z}; u.vel.x *= -.2f; u.vel.z *= -.2f; }
    u.stuck += kTick;
  }
  u.pos = next;
  const float floor = world.groundHeight(u.pos.x, u.pos.z);
  if (u.pos.y < floor) { u.pos.y = floor; u.vel.y = std::max(u.vel.y, 0.f); }
  const float speed = length(xz(u.vel));
  u.stridePhase += speed * kTick / (1.6f * std::max(1.f, u.scale.ratio * .6f));

  // Attitude: lies along the slope of the water, lifts its bow with speed, heels out of a turn.
  float pitch, bank;
  const float drive = clamp01(speed / std::max(d.swimSpeed, 1.f));
  if (wreck) { pitch = -.5f * u.sinking; bank = .9f * u.sinking; }
  else if (d.hull) {
    const float cover = u.pos.y + h < surface ? 0.f : 1.f;    // waves do not reach down here
    pitch = (aft - fore) / (2 * half) * cover - .13f * drive * drive * cover - std::clamp(u.vel.y * .06f, -.3f, .3f) * (1 - cover);
    bank = (port - star) / (2 * u.radius()) * cover * .8f + turned / kTick * speed * .02f;
  } else {
    pitch = u.scale.usesPaths ? (speed > 1 ? 1.35f : 0) - std::clamp(u.vel.y * .05f, -.6f, .6f) * drive : std::clamp(-u.vel.y * .07f, -.8f, .8f);
    bank = -turned / kTick * speed * .03f;
  }
  const float ease = std::min(4.5f / size * kTick, 1.f);
  u.pitch = lerp(u.pitch, std::clamp(pitch, -1.2f, 1.5f), ease);
  u.bank = lerp(u.bank, std::clamp(bank, -.9f, .9f), ease);

  if (!d.aquatic && !u.down && u.vel.y < 2 && world.waterDepth(u.pos.x, u.pos.z) < h * .5f && u.pos.y < floor + h * .3f) { setMove(u, Move::Ground); u.diving = u.crouched = false; u.path.clear(); u.pitch = u.bank = 0; }
}

// Everything that touches the water moves it, whatever else the body is doing.
void Game::disturbWater(Unit& u) {
  const float depth = world.waterDepth(u.pos.x, u.pos.z), r = u.radius(), speed = length(xz(u.vel));
  // A serpent's body follows its head like a rope.
  if (u.def->spine > 0) {
    const float gap = u.def->length / float(u.def->spine);
    if (int(u.spine.size()) != u.def->spine) { u.spine.clear(); for (int i = 0; i < u.def->spine; i++) u.spine.push_back(u.pos - yawDir(u.yaw) * (gap * float(i))); }
    u.prevSpine = u.spine;
    u.spine[0] = u.pos;
    for (size_t i = 1; i < u.spine.size(); i++) {
      Vec3& p = u.spine[i];
      const float rest = depth > 0 ? std::max(world.waterSurface(p.x, p.z) - (u.diving ? u.height + 1 : u.height * .72f), world.groundHeight(p.x, p.z)) : world.groundHeight(p.x, p.z);
      p.y = lerp(p.y, rest, .04f);
      p = u.spine[i - 1] + normalize(p - u.spine[i - 1]) * gap;
      if (i % 2 == 0 && speed > 2 && !u.diving) world.water.push(p, r * .9f, u.height * .6f, u.vel * .5f);
    }
  }
  if (depth <= 0) { u.wet = 0; return; }
  const float surface = world.waterSurface(u.pos.x, u.pos.z);
  const float now = u.wet = std::clamp(surface - u.pos.y, 0.f, u.height);
  if (now <= 0) {
    // A fast flyer close above drags up spray.
    if ((u.move != Move::Ground || u.def->waterRun) && speed > 9 && u.pos.y < surface + 3.5f) {
      const float k = 1 - (u.pos.y - surface) / 3.5f;
      world.water.push(u.pos, 1.2f * u.scale.ratio, 1.5f * k, u.vel * .35f);
      world.water.addFoam(u.pos, 1.1f * u.scale.ratio, .5f * k);
      if ((tickCount + u.id) % 3 == 0) emit({Fx::Spray, {u.pos.x, surface, u.pos.z}, u.vel, u.scale.ratio * k, {}, {}, u.id});
    }
    return;
  }
  // Going in or coming out throws water aside; how much follows from size and speed.
  const float length_ = std::max(u.def->length, 2 * r), plunge = u.vel.y;
  if (std::fabs(plunge) > 4 && now < u.height && u.splashIn <= 0) {
    world.water.displace(u.pos, std::max(r, length_ * .35f) * 1.2f, std::min(r * length_ * std::fabs(plunge) * .1f, 400.f));
    emit({Fx::Splash, {u.pos.x, surface, u.pos.z}, {}, std::min(u.scale.ratio * std::fabs(plunge) * .16f, 14.f), {}, {}, u.id});
    u.splashIn = .5f;
  }
  u.splashIn -= kTick;
  const float under = surface - (u.pos.y + u.height);       // water over its head
  if (speed > .6f && under < 2.5f) {
    const float fade = clamp01(1 - under / 2.5f);
    const Vec3 f = normalize(Vec3{u.vel.x, 0, u.vel.z});
    world.water.push(u.pos + f * (length_ * .25f), std::max(r, .7f), now, u.vel * ((u.move == Move::Ground ? .5f : .8f) * fade));
    if (length_ > 5) world.water.push(u.pos - f * (length_ * .2f), r, now, u.vel * (.7f * fade));
    if (under < .4f && speed > 3) {
      world.water.addFoam(u.pos - f * (length_ * .45f), std::max(r * .9f, .6f), std::min(speed * .035f, .5f));   // churned up astern
      if (speed > 7 && (tickCount + u.id) % 4 == 0 && u.move == Move::Water) emit({Fx::Spray, Vec3{u.pos.x, surface, u.pos.z} + f * (length_ * .42f), u.vel, std::min(r * 1.4f, 5.f), {}, {}, u.id});
    }
    if (u.move == Move::Ground && u.scale.shake > 0 && (tickCount + u.id) % 9 == 0) emit({Fx::Spray, Vec3{u.pos.x, surface, u.pos.z} + f * r, u.vel, r, {}, {}, u.id});   // a giant wading
  }
  // A flood takes the legs from under people.
  if (u.move == Move::Ground && !u.down && u.scale.usesPaths && now > u.height * .22f) {
    const Vec2 c = world.water.flow(u.pos.x, u.pos.z);
    const float flow = length(c), hold = u.def->hero ? 6.f : 3.2f;
    if (flow * now / u.height > hold * .5f) { launch(u, Vec3{c.x, 2.5f, c.y} * 1.2f); u.hardThrown = false; }
    else if (flow > .8f) { const Vec3 p = u.pos + Vec3{c.x, 0, c.y} * (kTick * clamp01(now / u.height)); if (world.nav.walkable(p, .1f)) { u.pos.x = p.x; u.pos.z = p.z; } }
  }
}

// Shots and the surface. Returns true if the shot is spent.
bool Game::shotMeetsWater(Projectile& b) {
  const float surface = world.waterSurface(b.pos.x, b.pos.z);
  if (world.waterDepth(b.pos.x, b.pos.z) <= 0) return b.power->torpedo && b.pos.y < world.groundHeight(b.pos.x, b.pos.z) + .3f;
  const Vec3 at{b.pos.x, surface, b.pos.z};
  if (b.power->torpedo) {
    if (b.pos.y > surface) { b.gravity = kGravity; return false; }          // dropped from a deck: falls in first
    if (b.gravity > 0 || b.prev.y > surface) { b.gravity = 0; emit({Fx::Splash, at, {}, .8f}); }
    // Runs just under the surface and turns towards whatever it hears ahead.
    const Vec3 dir = normalize(b.vel);
    const Unit* heard = nullptr;
    float best = 30;
    for (auto& u : units) {
      if (!u.active || u.down || !hostile(b.team, u.team) || world.waterDepth(u.pos.x, u.pos.z) < .6f || u.pos.y > surface) continue;
      const Vec3 to = u.nearest(b.pos) - b.pos;
      const float d = length(to);
      if (d < best && dot(normalize(to), dir) > .55f) { best = d; heard = &u; }
    }
    Vec3 want = Vec3{dir.x, 0, dir.z};
    float depth = surface - .7f;
    if (heard) { const Vec3 t = heard->nearest(b.pos); want = normalize(Vec3{t.x - b.pos.x, 0, t.z - b.pos.z}); depth = std::min(depth, t.y); }
    depth = std::max(depth, world.groundHeight(b.pos.x, b.pos.z) + .4f);
    const Vec3 flat = normalize(normalize(Vec3{dir.x, 0, dir.z}) + want * .07f);
    b.vel = flat * b.power->speed + Vec3{0, std::clamp((depth - b.pos.y) * 3, -8.f, 8.f), 0};
    world.water.push(b.pos, .6f, .8f, b.vel * .25f);
    world.water.addFoam(b.pos, .6f, .35f);
    return false;
  }
  if (b.pos.y > surface - .9f || b.vel.y > 0) return false;   // the top of the water stops nothing; coming up from below is fine
  world.water.displace(at, .6f + b.power->radius * .5f, .4f + b.power->radius);
  emit({Fx::Splash, at, {}, b.prop >= 0 ? 2.5f : b.power->radius > .6f ? 1.5f : .4f});
  return true;
}

void Game::blastWater(Vec3 c, float radius, float force) {
  if (world.waterDepth(c.x, c.z) <= .1f) return;
  const float surface = world.waterSurface(c.x, c.z);
  if (c.y > surface + radius * .6f) return;
  const float k = clamp01(1 - (c.y - surface) / radius) * std::min(force / 60, 1.6f);
  if (k < .1f) return;
  world.water.displace({c.x, surface, c.z}, radius * .8f, radius * radius * 1.3f * k);
  emit({Fx::Splash, {c.x, surface, c.z}, {}, radius * .9f * k});
}

}  // namespace neo
