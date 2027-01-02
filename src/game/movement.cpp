// How bodies move: on foot, through the air, and when something has hit them. Water is in water.cpp.
#include "game/game.h"

namespace neo {

void Game::faceTowards(Unit& u, Vec3 p, float rate) {
  if (u.def->aquatic || u.drives()) return;   // steers, see water.cpp and machines.cpp
  Vec3 d = p - u.pos;
  if (d.x * d.x + d.z * d.z < 1e-4f) return;
  float diff = wrapAngle(dirYaw(d) - u.yaw), step = u.def->turn * rate * kTick / std::sqrt(std::max(u.scale.ratio, .5f));
  u.yaw = wrapAngle(u.yaw + std::clamp(diff, -step, step));
}

void Game::launch(Unit& u, Vec3 v) {
  if (u.gripped >= 0) return;   // goes where whoever has it takes it
  u.clinging = -1;
  if (u.drives() && u.move == Move::Ground && !u.down && length(v) < 7) { u.vel += Vec3{v.x, 0, v.z} * .6f; return; }   // rocks on its springs
  if (u.def->hull && u.move == Move::Water) { u.vel += v * .3f; return; }   // rocks, and stays in the water
  u.vel = v;
  u.hardThrown = length(v) > 6;
  u.path.clear();
  u.pending = nullptr;
  u.moving = nullptr;
  setMove(u, Move::Thrown);
}

// Walks towards a goal, round obstacles if the body is small enough to need to.
// Long searches count as several, so that a crowd setting off together spreads the work over a few ticks.
bool Game::findRoute(const Unit& u, Vec3 goal, std::vector<Vec3>& out) {
  const bool found = world.nav.findPath(u.pos, goal, std::min(u.radius(), .5f), out);
  pathsThisTick_ += 1 + world.nav.visited() / 2000;
  return found;
}

bool Game::steerTo(Unit& u, Vec3 goal, float closeEnough) {
  if (u.move == Move::Water && u.def->aquatic) return steerWater(u, goal, closeEnough);
  const float d = distXZ(u.pos, goal);
  if (u.move == Move::Travel) { u.trip.wanted = true; u.trip.goal = goal; u.trip.closeEnough = closeEnough; return false; }
  if (startTrip(u, goal, closeEnough, false)) return false;
  const bool allowFly = u.def->flies && !(u.team == Team::Heroes && formation == Formation::Grounded);
  if (u.move == Move::Air || allowFly) {
    if (allowFly && (u.move == Move::Ground || u.move == Move::Water) && d > closeEnough + 3) { setMove(u, Move::Air); u.vel.y = 9; emit({Fx::Dashed, u.pos, {}, 1, rgb(0xd8d0c0), {}, u.id}); }
    if (u.move == Move::Air) { u.pathGoal = goal; return d < closeEnough + 1.5f; }
  }
  if (u.drives()) return driveTo(u, goal, closeEnough);
  if (d <= closeEnough) { u.path.clear(); moveGround(u, {}); return true; }
  Vec3 next = goal;
  if (u.barge > 0 && u.move == Move::Ground) {
    u.barge -= kTick;
    if (u.barge <= 0) u.path.clear();
    bargeTowards(u, normalize(Vec3{goal.x - u.pos.x, 0, goal.z - u.pos.z}));
    return false;
  }
  const bool onRoof = u.pos.y > world.groundHeight(u.pos.x, u.pos.z) + 1.5f;  // the grid is for street level: just walk off
  if (u.scale.usesPaths && !onRoof && (u.move == Move::Ground || u.move == Move::Water)) {
    const bool moved = distXZ(goal, u.pathGoal) > std::max(1.f, d * .15f);
    if ((u.path.empty() || moved || u.stuck > .5f) && --u.repathIn <= 0 && pathsThisTick_ < 6) {
      u.repathIn = 6 + int(rng.next() % 6);
      u.pathGoal = goal;
      u.pathAt = 0;
      u.stuck = 0;
      findRoute(u, goal, u.path);
    }
    while (u.pathAt < u.path.size() && distXZ(u.pos, u.path[u.pathAt]) < .45f) u.pathAt++;
    if (u.pathAt < u.path.size()) next = u.path[u.pathAt];
    else if (!u.path.empty()) {  // as near as it gets
      const bool near = distXZ(u.path.back(), goal) > closeEnough;
      u.path.clear();
      if (near) {
        // Walled in, or the target is. A hero makes a door.
        if (u.def->hero && u.move == Move::Ground && d > closeEnough + 2) { u.barge = .9f; emit({Fx::Dashed, u.pos, {}, 1, rgb(0xd8d0c0), {}, u.id}); return false; }
        moveGround(u, {});
        return true;
      }
    }
  }
  Vec3 dir = normalize(Vec3{next.x - u.pos.x, 0, next.z - u.pos.z});
  const bool swimming = u.move == Move::Water;
  float speed = (swimming ? std::min(u.def->swimSpeed, std::sqrt(2 * u.def->swimAccel * d) + .5f) : u.def->speed * (u.crouched ? .45f : 1)) * vitals(u).speed;
  if (!swimming && !u.def->waterRun) speed *= 1 - .5f * clamp01(world.waterDepth(u.pos.x, u.pos.z) / (u.height * .6f));   // wading
  if (next.x == goal.x && next.z == goal.z) speed = std::min(speed, std::max(1.f, (d - closeEnough * .5f) * 7));
  moveGround(u, dir * speed);
  return false;
}

void Game::moveUnit(Unit& u) {
  if (u.gripped >= 0 || u.clinging >= 0) return;   // carried along: see tickObjects and tickMachines
  switch (u.move) {
    case Move::Ground: {
      float floor = world.floorHeight(u.pos.x, u.pos.y, u.pos.z, u.scale.stepUp);
      const float surface = world.waterSurface(u.pos.x, u.pos.z);
      if (u.def->aquatic) {  // aground: slither back if it can
        u.vel = {};
        if (surface - floor > u.height * u.def->draught * .9f) { setMove(u, Move::Water); break; }
        const Vec3 sea = world.navWater.nearestWalkable(u.pos, .5f, 20);
        u.pos += normalize(Vec3{sea.x - u.pos.x, 0, sea.z - u.pos.z}) * (2.5f * kTick);
        u.pos.y = approach(u.pos.y, floor, 7 * kTick);
        break;
      }
      if (u.def->waterRun && surface > floor && length(u.vel) > 9) floor = surface;
      if (u.pos.y - floor > u.scale.stepUp + .15f) { Vec3 v = u.vel; launch(u, v); u.hardThrown = false; break; }
      if (!u.down && u.def->swims && surface - floor > u.height * .6f && world.waterDepth(u.pos.x, u.pos.z) > .02f) {   // depth as well: on dry land the surface is a coarser copy of the ground
        setMove(u, Move::Water); break; }
      u.pos.y = approach(u.pos.y, floor, 7 * u.scale.ratio * kTick);
      if (u.drives()) { u.dazed = std::max(0.f, u.dazed - kTick); drive(u); break; }
      if (u.down) { u.vel = {}; break; }
      if (u.dazed > 0) { u.dazed -= kTick; u.vel = {}; if (u.dazed <= 0) startAct(u, Act::GetUp, .28f, u.pos); break; }
      if (!u.scale.usesPaths) treadThrough(u);
      break;
    }
    case Move::Air: moveAir(u, u.pathGoal, u.def->hover, 1); break;
    case Move::Water: moveWater(u, {}); break;   // if its orders have not moved it already
    case Move::Thrown: moveThrown(u); break;
    case Move::Leap: moveLeap(u); break;
    case Move::Dash: moveDash(u); break;
    case Move::Travel: moveTravel(u); break;
  }
  u.pos.x = std::clamp(u.pos.x, 2.f, kWorldSize - 2);
  u.pos.z = std::clamp(u.pos.z, 2.f, kWorldSize - 2);
}

void Game::moveGround(Unit& u, Vec3 wish) {
  if (u.drives()) { u.wheel = wish; return; }
  if (u.move == Move::Water) { moveWater(u, wish); return; }
  if (u.move != Move::Ground || u.dazed > 0) return;
  // Rooted for the beat of an attack.
  if (u.act != Act::None && u.act != Act::Shoot && u.actTime < u.actLength * .6f) wish = wish * .15f;
  Vec3 dv = wish - Vec3{u.vel.x, 0, u.vel.z};
  const float step = u.def->accel * kTick, l = length(dv);
  if (l > step) dv = dv * (step / l);
  u.vel = {u.vel.x + dv.x, 0, u.vel.z + dv.z};
  const float speed = length(u.vel);
  if (speed < .05f) { u.vel = {}; return; }
  if (u.act == Act::None) faceTowards(u, u.pos + u.vel);
  Vec3 next = u.pos + u.vel * kTick;
  if (u.scale.usesPaths) {
    // Slide along whatever is in the way.
    auto open = [&](Vec3 p) { return world.nav.walkable(p, .1f) || !world.nav.walkable(u.pos, .1f) || u.pos.y > world.groundHeight(u.pos.x, u.pos.z) + .8f; };
    if (!open(next)) {
      Vec3 nx{next.x, next.y, u.pos.z}, nz{u.pos.x, next.y, next.z};
      if (open(nx)) next = nx; else if (open(nz)) next = nz; else { next = u.pos; }
      u.stuck += kTick;
    }
  }
  takeStride(u, distXZ(u.pos, next));
  u.pos.x = next.x;
  u.pos.z = next.z;
}

void Game::takeStride(Unit& u, float moved) {
  const int before = int(u.stridePhase * 2);
  u.stridePhase += moved / u.scale.stride;
  if (u.scale.shake > 0 && int(u.stridePhase * 2) != before) {
    emit({Fx::Footfall, u.pos + yawDir(u.yaw) * (u.height * .15f), {}, u.scale.ratio, {}, {}, u.id});
    if (u.scale.ratio > 5) world.paint(u.pos + yawDir(u.yaw) * (u.height * .15f), u.radius() * .7f, Ground::Scorch, .5f);
    for (auto& o : units)  // anyone underfoot
      if (o.active && !o.down && o.id != u.id && o.height < u.scale.trample && o.move == Move::Ground && distXZ(o.pos, u.pos) < u.radius() * 1.25f) {
        rules->worldDamage(o.combat, u.combat, 18 * u.scale.ratio);
        Vec3 away = normalize(Vec3{o.pos.x - u.pos.x + .01f, 0, o.pos.z - u.pos.z});
        launch(o, away * (4 + u.scale.ratio * 1.5f) + Vec3{0, 6, 0});
      }
  }
}

// Shoulder first through a wall.
void Game::bargeTowards(Unit& u, Vec3 dir) {
  u.vel = dir * u.def->speed;
  u.yaw = dirYaw(dir);
  const Vec3 next = u.pos + u.vel * kTick;
  BlastResult r = world.carve(next + dir * .35f + Vec3{0, .1f, 0}, u.radius() + .35f, u.height + .15f, 400);
  if (r.removed > 0) {
    Fx f{Fx::WallBreak, next + dir * .5f + Vec3{0, u.height * .5f, 0}, u.vel * 1.5f, 1.2f}; f.unit = u.id;
    f.voxels = std::move(r.sample); f.count = r.removed;
    emit(std::move(f));
    noise(u.pos, 18, u.id);
  }
  u.pos.x = next.x;
  u.pos.z = next.z;
  u.stridePhase += length(u.vel) * kTick / u.scale.stride;
}

// Large bodies do not go round buildings.
void Game::treadThrough(Unit& u) {
  const float speed = length(xz(u.vel));
  if (speed < .2f) return;
  const Vec3 ahead = u.pos + normalize(Vec3{u.vel.x, 0, u.vel.z}) * (u.radius() * .6f);
  BlastResult r = world.carve(ahead + Vec3{0, u.scale.stepUp * .5f, 0}, u.radius() * 1.05f, u.height * .95f, u.scale.treadForce);
  if (r.removed > 0) {
    u.vel = u.vel * std::max(.55f, 1 - float(r.removed) / (60 * u.scale.ratio * u.scale.ratio));
    Fx f{Fx::WallBreak, ahead + Vec3{0, u.height * .4f, 0}, u.vel, u.scale.ratio}; f.unit = u.id;
    f.voxels = std::move(r.sample); f.count = r.removed;
    emit(std::move(f));
  }
  for (size_t i = 0; i < world.props.size(); i++) {
    Prop& p = world.props[i];
    if (p.alive && distXZ(p.pos, ahead) < u.radius() + propDef(p.type).radius * .6f && std::fabs(p.pos.y - u.pos.y) < u.height) propQueue_.push_back({i, u.id});
  }
}

// Flight with momentum. Thrust goes where the body points, the body can only turn so fast, and
// sideways speed bleeds off gradually, so turns are arcs and the body banks into them.
void Game::moveAir(Unit& u, Vec3 goal, bool hover, float speedScale) {
  const UnitDef& d = *u.def;
  if (u.down) { launch(u, u.vel); return; }
  Vec3 to{goal.x - u.pos.x, 0, goal.z - u.pos.z};
  const float dist = length(to);
  Vec3 flat{u.vel.x, 0, u.vel.z};
  const float speed = length(flat);
  const float brake = speed * speed / (2 * d.flyAccel * 1.3f);
  float want = d.flySpeed * speedScale * vitals(u).flySpeed;
  if (hover && dist < brake + 1.5f) want = std::min(want, dist * 2.2f);
  if (!hover) want = std::max(want, d.flySpeed * .6f);

  // Turn. At low speed a hoverer can face anywhere; at speed the nose leads and the path follows.
  const float turnRate = hover ? lerp(d.turn, d.flyTurn, clamp01(speed / (d.flySpeed * .5f))) : d.flyTurn;
  float turned = 0;
  const bool aiming = u.act != Act::None && speed < d.flySpeed * .5f;
  if (dist > 1.2f && !aiming) {
    const float diff = wrapAngle(dirYaw(to) - u.yaw);
    turned = std::clamp(diff, -turnRate * kTick, turnRate * kTick);
    u.yaw = wrapAngle(u.yaw + turned);
  }
  const Vec3 nose = yawDir(u.yaw);
  Vec3 wish;
  if (hover && speed < 5 && dist < 6) wish = normalize(to) * want;                 // drift into place
  else wish = nose * (want * std::max(.35f, dist > .5f ? dot(nose, normalize(to)) : 1.f));
  Vec3 dv = wish - flat;
  // Split into thrust along the nose and grip across it.
  const Vec3 side{nose.z, 0, -nose.x};
  const float fwd = std::clamp(dot(dv, nose), -d.flyAccel * 1.3f * kTick, d.flyAccel * kTick);
  const float lat = std::clamp(dot(dv, side), -d.flyAccel * .9f * kTick, d.flyAccel * .9f * kTick);
  u.vel += nose * fwd + side * lat;

  // Height: clear whatever is coming, sooner at speed; dive to reach a low target.
  float clearance = world.groundHeight(u.pos.x, u.pos.z);
  for (float a = 0; a <= 1; a += .25f) {
    Vec3 p = u.pos + Vec3{u.vel.x, 0, u.vel.z} * (a * 1.1f);
    clearance = std::max(clearance, std::max(world.groundHeight(p.x, p.z), world.voxels.topBelow(p.x, u.pos.y + 60, p.z)) - 0.f);
  }
  const bool landing = (u.orders.empty() && u.crouched) || (u.team == Team::Heroes && formation == Formation::Grounded);
  const float cruise = landing ? 0 : d.cruise * (1 + .05f * std::sin(time * 1.9f + float(u.id)));
  const float ground = std::max(world.floorHeight(u.pos.x, u.pos.y, u.pos.z), world.waterSurface(u.pos.x, u.pos.z));
  float targetY = landing ? ground : std::max(ground + cruise, clearance + 1.5f);
  const float climb = std::clamp((targetY - u.pos.y) * 2.6f, -d.flySpeed * .7f, d.flySpeed * .6f);
  u.vel.y = approach(u.vel.y, climb, d.flyAccel * 1.6f * kTick);

  Vec3 next = u.pos + u.vel * kTick;
  if (world.voxels.solid(next + Vec3{0, u.height * .5f, 0})) { u.vel = {u.vel.x * .3f, std::max(u.vel.y, 8.f), u.vel.z * .3f}; next = u.pos + Vec3{0, u.vel.y * kTick, 0}; }
  if (landing && world.waterDepth(next.x, next.z) > u.height * .6f && next.y < ground + .1f) { u.pos = next; u.crouched = false; setMove(u, Move::Water); return; }
  const float floor = world.floorHeight(next.x, next.y, next.z);
  if (next.y <= floor + .02f) { next.y = floor; u.vel.y = 0; if (landing) { setMove(u, Move::Ground); u.crouched = false; emit({Fx::Ring, next, {}, 1.2f, rgb(0xd8d0c0)}); } }
  u.pos = next;

  const float now = length(xz(u.vel));
  u.bank = lerp(u.bank, std::clamp(-turned / kTick * now * .055f, -1.1f, 1.1f), .16f);
  u.pitch = lerp(u.pitch, clamp01(now / d.flySpeed) * 1.15f - std::clamp(u.vel.y * .03f, -.5f, .5f), .14f);
}

// Knocked flying. Hit a wall hard enough and the wall loses.
void Game::moveThrown(Unit& u) {
  u.vel.y -= kGravity * kTick;
  const float speed = length(u.vel);
  const int steps = std::max(1, int(speed * kTick / .3f));
  const float h = kTick / float(steps);
  for (int i = 0; i < steps; i++) {
    Vec3 next = u.pos + u.vel * h;
    const Vec3 mid = next + Vec3{0, u.height * .5f, 0};
    const Vec3 lead = mid + normalize(Vec3{u.vel.x, 0, u.vel.z}) * u.radius();
    if (world.voxels.solid(mid) || world.voxels.solid(lead)) {
      const float now = length(u.vel);
      const float punch = now * 2.6f * std::pow(u.scale.mass / 85, .33f);   // how strong a wall it breaks
      const uint8_t m = world.voxels.solid(lead) ? world.voxels.at(lead) : world.voxels.at(mid);
      const bool breaks = now > 7 && punch > material(m).strength;
      if (now > 7) {
        rules->worldDamage(u.combat, u.lastHitBy >= 0 ? units[size_t(u.lastHitBy)].combat : -1, now * (breaks ? .45f : .9f));
        u.hitFlash = .6f;
        noise(u.pos, 20, u.lastHitBy);
      }
      if (breaks) {
        BlastResult r = world.carve(next + yawDir(dirYaw(u.vel)) * .2f, u.radius() + .45f, u.height + .25f, punch);
        Fx f{Fx::WallBreak, lead, u.vel, u.scale.ratio}; f.unit = u.lastHitBy;
        f.voxels = std::move(r.sample); f.count = r.removed;
        emit(std::move(f));
        u.vel = u.vel * .8f;
        next = u.pos + u.vel * h;
      } else {
        if (now > 7) emit({Fx::Impact, lead, {}, u.scale.ratio, rgb(0xd0c8b8)});
        // Bounce off the face that was hit.
        const bool bx = world.voxels.solid({lead.x, mid.y, u.pos.z}), bz = world.voxels.solid({u.pos.x, mid.y, lead.z});
        if (bx || !bz) u.vel.x *= -.3f;
        if (bz || !bx) u.vel.z *= -.3f;
        next = u.pos;
        next.y += std::min(u.vel.y, 0.f) * h;
      }
    }
    const float floor = world.floorHeight(next.x, std::max(next.y, u.pos.y), next.z, .3f), surface = world.waterSurface(next.x, next.z);
    if (next.y <= floor && u.vel.y <= 0) {
      if (surface - floor > u.height * .6f && next.y < surface && u.def->swims && world.waterDepth(next.x, next.z) > .02f) { u.pos = next; u.vel = u.vel * .5f; u.hardThrown = false; setMove(u, Move::Water); return; }
      next.y = floor;
      const float fall = -u.vel.y;
      u.pos = next;
      if (!u.hardThrown) { u.vel.y = 0; setMove(u, Move::Ground); return; }
      if (fall > 13) rules->worldDamage(u.combat, -1, (fall - 13) * 1.2f);
      if (fall > 5) emit({Fx::Impact, next, {}, u.scale.ratio, rgb(0xa09880)});
      if (fall > 6) { u.vel = {u.vel.x * .6f, fall * .28f, u.vel.z * .6f}; }
      else {
        u.vel = {u.vel.x * .86f, 0, u.vel.z * .86f};  // skid
        if (length(u.vel) < 2.5f) { u.vel = {}; setMove(u, Move::Ground); u.hardThrown = false; u.dazed = u.def->hero || u.def->boss ? .12f : .45f; return; }
      }
      continue;
    }
    if (surface > floor + u.height * .6f && next.y < surface - u.height * .5f && world.waterDepth(next.x, next.z) > .02f) {
      if (u.def->swims) { u.pos = next; u.vel = u.vel * .5f; u.hardThrown = false; setMove(u, Move::Water); return; }
      u.vel = u.vel * (1 - 1.5f * h);   // sinks like a stone
    }
    u.pos = next;
  }
  if (u.pos.y < -20) u.pos.y = world.groundHeight(u.pos.x, u.pos.z);
}

void Game::moveLeap(Unit& u) {
  u.leapTime += kTick;
  const float t = std::min(u.leapTime / u.leapLength, 1.f);
  const float arc = 1.5f + distXZ(u.leapFrom, u.leapTo) * .28f;
  Vec3 p = lerp(u.leapFrom, u.leapTo, t);
  p.y += arc * 4 * t * (1 - t);
  u.vel = (p - u.pos) * (1 / kTick);
  u.pos = p;
  faceTowards(u, u.leapTo, 3);
  if (t < 1) return;
  const PowerDef* p2 = std::exchange(u.moving, nullptr);
  setMove(u, Move::Ground);
  u.vel = {};
  u.pos.y = world.floorHeight(u.pos.x, u.pos.y + .5f, u.pos.z, 1);
  if (p2) {
    startAct(u, Act::Slam, .32f, u.pos);
    emit({Fx::Wave, u.pos, {}, p2->radius, p2->color});
    shout(u.pos + Vec3{0, 2.5f, 0}, p2->shout, p2->color, 1.4f);
    explode(u.pos + Vec3{0, .4f, 0}, p2->radius, p2->force, {p2, u.id, u.team});
    rules->landed(u.combat, *p2, u.pos);
  } else {
    emit({Fx::Impact, u.pos, {}, 1.6f, rgb(0xb0a890)});
    emit({Fx::Ring, u.pos, {}, 2.2f, rgb(0xd8d0c0)});
  }
}

void Game::moveDash(Unit& u) {
  const PowerDef* p = u.moving;
  const float speed = p ? p->speed : 38;
  Vec3 to = u.leapTo - u.pos;
  if (u.def->flies) { to.y += .6f; } else to.y = 0;
  const float left = length(to);
  const Vec3 dir = normalize(to);
  u.vel = dir * speed;
  const float stepLen = std::min(speed * kTick, left);
  const int n = std::max(1, int(stepLen / .3f));
  bool blocked = false;
  for (int i = 0; i < n && !blocked; i++) {
    Vec3 next = u.pos + dir * (stepLen / float(n));
    if (!u.def->flies) {
      const float floor = world.floorHeight(next.x, next.y, next.z);
      const float surface = world.waterSurface(next.x, next.z);
      if (!u.def->waterRun && surface - floor > 1) { blocked = true; break; }
      next.y = u.def->waterRun ? std::max(floor, surface) : floor;
    }
    const Vec3 mid = next + Vec3{0, u.height * .5f, 0} + dir * u.radius();
    if (world.voxels.solid(mid)) {
      if (p && p->force > material(world.voxels.at(mid)).strength) {
        BlastResult r = world.carve(next + dir * .3f, u.radius() + .4f, u.height + .2f, p->force);
        Fx f{Fx::WallBreak, mid, u.vel, 1}; f.unit = u.id;
        f.voxels = std::move(r.sample); f.count = r.removed;
        emit(std::move(f));
      } else { blocked = true; break; }
    }
    u.pos = next;
    u.yaw = dirYaw(dir);
    if (p) for (auto& o : units) {
      if (!o.active || o.down || !hostile(u.team, o.team) || length(o.chest() - u.chest()) > p->radius + o.radius()) continue;
      if (std::find(u.dashHit.begin(), u.dashHit.end(), o.id) != u.dashHit.end()) continue;
      u.dashHit.push_back(o.id);
      hitUnit(&u, o, *p, o.chest() - dir, 1);
      if (u.dashHit.size() == 1) shout(o.chest() + Vec3{0, 1, 0}, p->shout, p->color, 1.2f);
    }
  }
  u.stridePhase += stepLen / u.scale.stride * .5f;
  if (blocked || left < .4f || u.moveTime > 1.6f) {
    u.moving = nullptr;
    u.vel = dir * (blocked ? 0.f : u.drives() ? speed * .55f : 5.f);
    setMove(u, u.def->flies ? Move::Air : Move::Ground);
    u.pathGoal = u.pos;
    if (p) { startAct(u, Act::Strike, .25f, u.pos + dir); rules->landed(u.combat, *p, u.pos); }
  }
}

// Keeps bodies from standing inside each other.
void Game::separate() {
  constexpr int kCells = 64;
  constexpr float kCell = kWorldSize / kCells;
  cellHead_.assign(kCells * kCells, -1);
  cellNext_.assign(units.size(), -1);
  auto cellOf = [](Vec3 p) { return std::clamp(int(p.x / kCell), 0, kCells - 1) + kCells * std::clamp(int(p.z / kCell), 0, kCells - 1); };
  for (auto& u : units) if (u.active && !u.down && u.gripped < 0 && u.clinging < 0 && (u.move == Move::Ground || u.move == Move::Air || u.move == Move::Water)) { int c = cellOf(u.pos); cellNext_[size_t(u.id)] = cellHead_[size_t(c)]; cellHead_[size_t(c)] = u.id; }
  for (int c = 0; c < kCells * kCells; c++)
    for (int i = cellHead_[size_t(c)]; i >= 0; i = cellNext_[size_t(i)])
      for (int dz = 0; dz <= 1; dz++)
        for (int dx = dz ? -1 : 0; dx <= 1; dx++) {
          const int nx = c % kCells + dx, nz = c / kCells + dz;
          if (nx < 0 || nx >= kCells || nz >= kCells) continue;
          for (int j = dx || dz ? cellHead_[size_t(nx + nz * kCells)] : cellNext_[size_t(i)]; j >= 0; j = cellNext_[size_t(j)]) {
            Unit &a = units[size_t(i)], &b = units[size_t(j)];
            const float r = a.radius() + b.radius();
            if (std::fabs(a.pos.y - b.pos.y) > std::max(a.height, b.height) * .6f) continue;
            Vec3 d{b.pos.x - a.pos.x, 0, b.pos.z - a.pos.z};
            const float l = length(d);
            if (l >= r || a.move == Move::Travel || b.move == Move::Travel) continue;
            d = l > .01f ? d * (1 / l) : yawDir(float(i));
            const float push = (r - l) * .5f, wa = b.scale.mass / (a.scale.mass + b.scale.mass);
            auto nudge = [&](Unit& u, Vec3 v) {
              Vec3 p = u.pos + v;
              if (u.move != Move::Ground || !u.scale.usesPaths || world.nav.walkable(p, .1f)) { u.pos.x = p.x; u.pos.z = p.z; }
            };
            nudge(a, d * (-push * wa));
            nudge(b, d * (push * (1 - wa)));
          }
        }
}

}  // namespace neo
