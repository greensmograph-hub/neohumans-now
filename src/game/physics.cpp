// Explosions, things in flight, and buildings coming down.
#include "game/game.h"

namespace neo {

void Game::noise(Vec3 pos, float radius, UnitId by) {
  for (auto& u : units) {
    if (!u.active || u.down || u.team == Team::Heroes || u.id == by || u.empty() || distXZ(u.pos, pos) > radius) continue;
    if (u.alert == Alert::Calm && u.citizen.role == Civic::None) { u.alert = Alert::Curious; u.suspicion = std::max(u.suspicion, .6f); emit({Fx::Alerted, u.chest() + Vec3{0, u.height * .6f, 0}, {}, 1, {}, "?", u.id}); }
    u.lastSeen = pos;
    u.sinceSeen = 0;
  }
}

void Game::damageProp(size_t i, float amount, UnitId by) {
  Prop& p = world.props[i];
  if (!p.alive) return;
  p.hp -= amount;
  if (p.hp > 0) return;
  const PropDef& d = propDef(p.type);
  const Vec3 at = p.pos + Vec3{0, d.height * .4f, 0};
  world.killProp(i);
  bill(p.pos, std::min(d.mass * .00002f, .06f), by);
  if (p.type == PropType::Hydrant) world.water.addSpring(p.pos, .45f, 16);
  Fx f{Fx::PropGone, p.pos, {}, d.height, p.tint};
  f.unit = int(p.type);
  emit(std::move(f));
  if (d.blastRadius > 0) { const Unit* u = unit(by); explode(at, d.blastRadius, d.blastForce, {nullptr, by, u ? u->team : Team::Civilians, true, 28}); }
}

void Game::explode(Vec3 c, float radius, float force, const BlastOptions& o) {
  Unit* src = unit(o.source);
  BlastResult r;
  const float breakForce = force * difficulty.destruction;
  if (breakForce > 0) {
    r = world.blast(c, radius, breakForce);
    Fx f{Fx::WallBreak, c, {}, radius}; f.unit = o.source;
    f.voxels = std::move(r.sample); f.count = r.removed;
    if (r.removed) emit(std::move(f));
  }
  if (force > 24 || o.power) emit({Fx::Explosion, c, {}, radius, o.power ? o.power->color : rgb(0xffa040), o.power ? o.power->fx : "fire", o.source});
  blastWater(c, radius, force);
  noise(c, radius * 6 + 10, o.source);
  for (auto& u : units) {
    if (!u.active || u.down || u.id == o.source || (o.with && o.with->machine == u.id)) continue;
    if (!o.hurtsAll && src && !hostile(o.team, u.team) && u.citizen.role != Civic::Walker) continue;
    const Vec3 d = (u.def->length > 0 ? u.nearest(c) : u.chest()) - c;
    const float reachR = radius + u.radius(), l = std::max(0.f, length(d) - u.height * .3f);
    if (l > reachR) continue;
    const float k = (1 - .6f * l / reachR) * o.strength;
    if (u.citizen.role == Civic::Walker) { if (radius > 1.2f && (force > 12 || o.damage > 0)) bystander(u, c, k, o.source); continue; }
    const Vec3 dir = normalize(Vec3{d.x, 0, d.z} + Vec3{0, .55f * length(Vec3{d.x, 0, d.z}) + .3f, 0});
    if (o.power) hitUnit(src, u, *o.power, c, k, o.with);
    else if (o.damage > 0) {
      if (src) u.lastHitBy = src->id;
      rules->worldDamage(u.combat, src ? src->combat : -1, o.damage * k);
      u.hitFlash = 1;
      const float v = (7 + force * .11f) * k * u.scale.knockScale * difficulty.knockback;
      if (v > 4) launch(u, dir * v);
    }
  }
  for (size_t i = 0; i < world.props.size(); i++) {
    Prop& p = world.props[i];
    if (!p.alive || distXZ(p.pos, c) > radius + propDef(p.type).radius * .5f || c.y > p.pos.y + propDef(p.type).height + radius) continue;
    // A short fuse through the queue, so chains of barrels ripple.
    p.hp -= force * 1.4f;
    if (p.hp <= 0) { p.hp = .01f; propQueue_.push_back({i, o.source}); }
  }
}

void Game::tickProjectiles() {
  // explode() may add projectiles, so work by index and compact at the end.
  for (size_t i = 0; i < projectiles.size(); i++) {
    Projectile b = projectiles[i];
    if (b.dead) continue;
    b.prev = b.pos;
    const bool goesOff = steerShot(b);
    if (b.dead) { projectiles[i] = b; continue; }
    if (goesOff) b.life = 0;
    b.vel.y -= b.gravity * kTick;
    const Vec3 step = b.vel * kTick;
    const float len = length(step);
    const Vec3 dir = normalize(step);
    float hitAt = 1e9f;
    Unit* struck = nullptr;
    const float fat = b.prop >= 0 ? 1.1f : .18f;
    const PowerDef& p0 = *b.power;
    Unit* src = unit(b.owner);
    for (auto& u : units) {  // whoever is in the way takes it, intended or not
      if (!u.active || u.down || u.id == b.owner || !hostile(b.team, u.team) || b.hasMet(u.id)) continue;
      // Nearest approach of this step to the middle of the body.
      float t = std::clamp(dot(u.chest() - b.pos, dir), 0.f, len);
      if (u.def->length > 0) t = std::clamp(dot(u.nearest(b.pos + dir * t) - b.pos, dir), 0.f, len);
      const Vec3 p = b.pos + dir * t;
      const float hitRad = u.radius() * (u.move == Move::Thrown ? 1.35f : 1.1f);
      const float gap = length(p - u.nearest(p)) - hitRad - fat;
      if (gap < 0 && t < hitAt) { hitAt = t; struck = &u; }
      else if (gap >= 0 && gap < 1.5f && t > 0 && t < len && !b.whizzed && !p0.look.empty()) { b.whizzed = true; rules->nearMiss(u.combat, src ? src->combat : -1, p0); }
    }
    RayHit wall = world.raycast(b.pos, dir, len + .05f);
    if (wall.hit && wall.dist < hitAt) { hitAt = wall.dist; struck = nullptr; }
    b.life -= kTick;
    if (struck) if (const Cover k = coverFor(b.pos - dir * 3.f, *struck)) {   // stopped by a raised car, or a parked one
      struck = nullptr;
      b.pos = k.at;
      hitAt = 0;
      wearCover(k, std::max(b.power->force, 5.f), b.owner);
    }
    if (b.life <= 0 && hitAt > 1e8f && b.power->returns && !b.returning) { comeBack(b); projectiles[i] = b; continue; }
    if (hitAt < 1e8f || b.life <= 0) {
      b.pos += dir * std::min(hitAt, len);
      const PowerDef& p = *b.power;
      const bool goesOn = hitAt < 1e8f && shotGoesOn(b, struck);
      b.dead = !goesOn;
      if (b.returning && b.dead && src) rules->caught(src->combat, p, true);   // stuck somewhere: gone
      projectiles[i] = b;
      if (goesOn && p.fuse > 0) continue;   // only rolled
      if (b.prop >= 0) {
        const PropDef& d = propDef(b.propType);
        const float heavy = std::sqrt(d.mass / 1000);
        Fx g{Fx::PropGone, b.pos - Vec3{0, .8f, 0}, b.vel, d.height, b.tint};
        g.unit = int(b.propType);
        emit(std::move(g));
        shout(b.pos + Vec3{0, 2, 0}, p.shout, p.color, 1.3f);
        explode(b.pos, std::max(std::min(p.radius, 3.5f), d.blastRadius), std::max(p.force * heavy, d.blastForce), {&p, b.owner, b.team, false, 0, std::clamp(heavy, .4f, 2.f)});
        if (src) rules->landed(src->combat, p, b.pos);
      } else if (p.radius > .6f) {
        shout(b.pos + Vec3{0, 2, 0}, p.shout, p.color, 1.1f);
        explode(b.pos - dir * .1f, p.radius, p.force, {&p, b.owner, b.team});
        if (src) rules->landed(src->combat, p, b.pos);
      } else {
        if (struck) hitUnit(src, *struck, p, b.pos - dir, 1);
        else if (wall.hit && p.force > 0) { BlastResult r = world.blast(b.pos + dir * .1f, .3f, p.force); Fx f{Fx::WallBreak, b.pos, {}, .3f}; f.unit = b.owner; f.voxels = std::move(r.sample); f.count = r.removed; if (r.removed) emit(std::move(f)); }
        emit({Fx::Spark, b.pos, dir * -1.f, .5f, p.color, p.fx});
      }
      continue;
    }
    b.pos += step;
    b.dead = shotMeetsWater(b);
    projectiles[i] = b;
  }
  projectiles.erase(std::remove_if(projectiles.begin(), projectiles.end(), [](const Projectile& p) { return p.dead; }), projectiles.end());
}

Mat4 FallingPiece::placed(Vec3 at, float angle) const {
  const Vec3 d = lean();
  return makeTransform(at + hinge, axisAngle(Vec3{d.z, 0, -d.x}, angle)) * translation(hinge * -1.f);
}

void Game::startFall(LoosePiece&& p) {
  FallingPiece f;
  f.id = nextPiece_++;
  f.pos = f.prevPos = Vec3{float(p.origin.x), float(p.origin.y), float(p.origin.z)} * kVoxel;
  const float w = float(p.volume.nx) * kVoxel, h = float(p.volume.ny) * kVoxel, d = float(p.volume.nz) * kVoxel;
  const Vec3 centre{f.pos.x + w * .5f, f.pos.y, f.pos.z + d * .5f};
  f.bottom = world.groundHeight(centre.x, centre.z);
  f.hinge = {w * .5f, 0, d * .5f};
  const Vec3 way = length(p.tipDirection) > .02f ? normalize(p.tipDirection) : Vec3{};
  const float across = std::fabs(way.x) * w + std::fabs(way.z) * d;
  if (p.voxels > 1500 && length(p.tipDirection) > .1f && h > across * 1.15f) {
    f.topples = true;
    f.hinge += way * (across * .5f);   // turns over its bottom edge
    f.spin = .12f;
  }
  if (cityOn_) {   // whoever last broke a piece out of the building brought this down
    breakers_.resize(world.buildings.size(), -1);
    for (size_t i = 0; i < world.buildings.size(); i++) {
      const Building& b = world.buildings[i];
      if (p.origin.x < b.lo.x || p.origin.z < b.lo.z || p.origin.x > b.hi.x || p.origin.z > b.hi.z) continue;
      bill(centre, float(p.voxels) * kVoxelCost, breakers_[i]);
      break;
    }
    if (p.voxels > 2500 && cityLife > 0 && caught_.size() < 3 && rng.chance(.6f)) caught_.push_back({centre + yawDir(rng.range(-kPi, kPi)) * (std::max(w, d) * .5f + 2), time + 4, true});
  }
  if (p.voxels > 400) emit({Fx::Collapse, centre, {}, std::sqrt(float(p.voxels)) * .1f});
  f.piece = std::move(p);
  falling.push_back(std::move(f));
}

// Goes over on its edge, faster and faster, and takes whatever stands in the way with it: the
// building next door, which may then fall in turn, and anyone or anything on the street.
bool Game::topple(FallingPiece& f) {
  const Volume& v = f.piece.volume;
  const float w = float(v.nx) * kVoxel, h = float(v.ny) * kVoxel, d = float(v.nz) * kVoxel;
  const Vec3 way = f.lean(), side{way.z, 0, -way.x}, lo = f.pos;
  f.spin += 1.5f * kGravity * 1.5f * std::sin(f.tilt + .05f) / h * kTick;
  f.tilt += f.spin * kTick;
  if (f.tilt > .5f && f.pos.y > f.bottom) { f.speed += kGravity * kTick; f.pos.y = std::max(f.pos.y - f.speed * kTick, f.bottom); }  // slides off its stump
  const Mat4 m = f.placed(f.pos, f.tilt);
  const float half = (std::fabs(side.x) * w + std::fabs(side.z) * d) * .5f;
  const Vec3 up{0, 1, 0};
  int blows = 0;
  bool grounded = false;
  for (float s = h; s > 2; s -= 2) {
    const float speed = f.spin * s;
    for (int k = -1; k <= 1; k++) {
      const Vec3 p = transform(m, f.hinge + up * s + side * (float(k) * half * .7f));
      if (!world.inBounds(p, 1) || (p.x > lo.x && p.z > lo.z && p.x < lo.x + w && p.z < lo.z + d)) continue;
      const float ground = world.groundHeight(p.x, p.z);
      grounded |= p.y < ground + .6f && s > h * .35f;
      if (blows < 3 && speed > 3 && world.voxels.solid(p)) {
        blows++;
        BlastResult r = world.gust(p, std::min(2 + w * .08f, 3.5f), std::min(speed * 8, 130.f));
        f.spin *= r.removed ? .95f : .7f;    // walls slow it down; what it cannot break stops it
        if (r.removed) { Fx g{Fx::WallBreak, p, way * speed, 2.5f}; g.unit = f.cause; g.voxels = std::move(r.sample); g.count = r.removed; emit(std::move(g)); }
      }
      if (p.y > ground + 5) continue;
      for (auto& u : units) {
        if (!u.active || u.down || u.sinceHit < .25f || u.height > h * .6f || distXZ(u.pos, p) > half * .4f + 2 || u.pos.y + u.height < p.y - 1) continue;
        rules->worldDamage(u.combat, f.cause >= 0 ? units[size_t(f.cause)].combat : -1, std::min(12 + speed * 1.5f, 60.f));
        u.sinceHit = 0; u.hitFlash = 1;
        launch(u, (way * 9.f + side * (k ? float(k) * 6 : 3.f) + up * 6.f) * std::min(u.scale.knockScale, 1.f));
      }
      for (size_t i = 0; i < world.props.size(); i++) if (world.props[i].alive && distXZ(world.props[i].pos, p) < half * .4f + 1.5f) propQueue_.push_back({i, f.cause});
    }
  }
  const bool stuck = f.tilt > .25f && f.spin < .08f;   // came to rest against something
  return grounded || stuck || f.tilt > 1.5f;
}

// The wreck has reached the ground: flatten what it fell on and leave rubble.
void Game::crumble(FallingPiece& f) {
  const Volume& v = f.piece.volume;
  if (f.topples) {
    const float h = float(v.ny) * kVoxel, width = float(std::max(v.nx, v.nz)) * kVoxel;
    world.depositRubble(f.piece, f.placed(f.pos, f.tilt));
    for (float s = 0; s <= h; s += std::max(width * .6f, 3.f)) {
      const Vec3 at = transform(f.placed(f.pos, std::max(f.tilt, 1.3f)), f.hinge + Vec3{0, s, 0});
      if (!world.inBounds(at, 1)) break;
      world.paint(at, width * .6f, Ground::Dirt, .7f);
      emit({Fx::Collapse, {at.x, world.groundHeight(at.x, at.z), at.z}, {}, std::sqrt(float(f.piece.voxels)) * .05f});
      emit({Fx::CollapseDust, at, {width, 0, width}, width});
      blastWater({at.x, world.waterSurface(at.x, at.z), at.z}, width * .6f, 80);
    }
    noise(f.pos, 90, f.cause);
    return;
  }
  const int ox = int(f.pos.x / kVoxel), oz = int(f.pos.z / kVoxel);
  if (f.piece.voxels > 2500) {
    const int y0 = int(f.bottom / kVoxel);
    for (int z = 0; z < v.nz; z++) for (int x = 0; x < v.nx; x++) {
      const int stub = 2 + int(valueNoise(float(ox + x) * .3f, float(oz + z) * .3f, world.seed) * 9);   // jagged remains of the walls
      for (int y = y0 + stub; y <= f.piece.origin.y + 2; y++) world.voxels.set(ox + x, y, oz + z, 0);
    }
  }
  blastWater(f.pos + Vec3{float(v.nx), 0, float(v.nz)} * (kVoxel * .5f), float(std::max(v.nx, v.nz)) * kVoxel * .5f, 80);
  world.depositRubble(f.piece, translation(f.pos));
  world.refreshNav(f.pos - Vec3{1, 0, 1}, f.pos + Vec3{float(v.nx) * kVoxel + 1, 0, float(v.nz) * kVoxel + 1});
  world.paint(f.pos + Vec3{float(v.nx) * kVoxel * .5f, 0, float(v.nz) * kVoxel * .5f}, float(std::max(v.nx, v.nz)) * kVoxel * .62f, Ground::Dirt, .7f);
}

void Game::tickFalling() {
  for (size_t i = 0; i < falling.size(); i++) {
    FallingPiece& f = falling[i];
    const Volume& v = f.piece.volume;
    f.prevPos = f.pos;
    f.prevTilt = f.tilt;
    if (f.topples) {
      if (topple(f)) { crumble(f); falling.erase(falling.begin() + long(i)); i--; }
      continue;
    }
    const float height = float(v.ny) * kVoxel, w = float(v.nx) * kVoxel, d = float(v.nz) * kVoxel;
    const bool touching = f.pos.y <= f.bottom + (f.piece.voxels > 2500 ? 1.5f : .1f);
    if (!touching) f.speed = std::min(f.speed + kGravity * kTick, 26.f);
    else f.speed = std::max(approach(f.speed, 5 + height * .35f, 40 * kTick), 4.f);   // storeys pancaking
    f.pos.y -= f.speed * kTick;
    const float lean = length(f.piece.tipDirection);
    f.tilt += std::min(lean, .6f) * f.speed * .035f * kTick * (f.piece.voxels > 400 ? 1.f : 2.f);
    const Vec3 centre{f.pos.x + w * .5f, f.bottom, f.pos.z + d * .5f};
    if (touching) {
      f.sunk += f.speed * kTick;
      if (f.piece.voxels > 400 && tickCount % 3 == 0) {
        Fx g{Fx::CollapseDust, centre, {w, 0, d}, std::max(w, d)};
        for (int k = 0; k < 14; k++) {
          const int x = rng.range(0, v.nx - 1), z = rng.range(0, v.nz - 1), y = std::clamp(int(f.sunk / kVoxel) + rng.range(0, 3), 0, v.ny - 1);
          if (uint8_t m = v.get(x, y, z)) g.voxels.push_back({{f.pos.x + float(x) * kVoxel, f.bottom + .6f, f.pos.z + float(z) * kVoxel}, m});
        }
        emit(std::move(g));
      }
      for (size_t k = 0; k < world.props.size(); k++) if (const Prop& q = world.props[k]; q.alive && q.pos.x > f.pos.x - 2 && q.pos.z > f.pos.z - 2 && q.pos.x < f.pos.x + w + 2 && q.pos.z < f.pos.z + d + 2) propQueue_.push_back({k, f.cause});
      for (auto& u : units) {
        if (!u.active || u.down || u.sinceHit < .25f || u.height > height || u.pos.y > f.bottom + height - f.sunk || u.pos.x < f.pos.x - .5f || u.pos.z < f.pos.z - .5f || u.pos.x > f.pos.x + w + .5f || u.pos.z > f.pos.z + d + .5f) continue;
        rules->worldDamage(u.combat, -1, std::min(6 + float(f.piece.voxels) * .006f, 45.f));
        u.sinceHit = 0;
        u.hitFlash = 1;
        Vec3 away = normalize(Vec3{u.pos.x - centre.x + .01f, 0, u.pos.z - centre.z});
        launch(u, (away * 11.f + Vec3{0, 6, 0}) * std::min(u.scale.knockScale, 1.f));
      }
    }
    if (f.sunk > height * .9f || (f.piece.voxels < 60 && touching)) {
      crumble(f);
      falling.erase(falling.begin() + long(i));
      i--;
    }
  }
}

}  // namespace neo
