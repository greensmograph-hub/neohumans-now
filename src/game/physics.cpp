// Explosions, things in flight, and buildings coming down.
#include "game/game.h"

namespace neo {

void Game::noise(Vec3 pos, float radius, UnitId by) {
  for (auto& u : units) {
    if (!u.active || u.down || u.team == Team::Heroes || u.id == by || distXZ(u.pos, pos) > radius) continue;
    if (u.alert == Alert::Calm) { u.alert = Alert::Curious; u.suspicion = std::max(u.suspicion, .6f); emit({Fx::Alerted, u.chest() + Vec3{0, u.height * .6f, 0}, {}, 1, {}, "?", u.id}); }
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
  if (p.type == PropType::Hydrant) world.water.addSpring(p.pos, .45f, 16);
  Fx f{Fx::PropGone, p.pos, {}, d.height, p.tint};
  f.unit = int(p.type);
  emit(std::move(f));
  if (d.blastRadius > 0) { const Unit* u = unit(by); explode(at, d.blastRadius, d.blastForce, {nullptr, by, u ? u->team : Team::Civilians, true, 28}); }
}

void Game::explode(Vec3 c, float radius, float force, const BlastOptions& o) {
  Unit* src = unit(o.source);
  BlastResult r;
  if (force > 0) {
    r = world.blast(c, radius, force);
    Fx f{Fx::WallBreak, c, {}, radius};
    f.voxels = std::move(r.sample); f.count = r.removed;
    if (r.removed) emit(std::move(f));
    if (force > 24) emit({Fx::Explosion, c, {}, radius, o.power ? o.power->color : rgb(0xffa040), o.power ? o.power->fx : "fire", o.source});
  }
  blastWater(c, radius, force);
  noise(c, radius * 6 + 10, o.source);
  for (auto& u : units) {
    if (!u.active || u.down || u.id == o.source) continue;
    if (!o.hurtsAll && src && !hostile(o.team, u.team)) continue;
    const Vec3 d = (u.def->aquatic ? u.nearest(c) : u.chest()) - c;
    const float reachR = radius + u.radius(), l = std::max(0.f, length(d) - u.height * .3f);
    if (l > reachR) continue;
    const float k = 1 - .6f * l / reachR;
    const Vec3 dir = normalize(Vec3{d.x, 0, d.z} + Vec3{0, .55f * length(Vec3{d.x, 0, d.z}) + .3f, 0});
    if (o.power) hitUnit(src, u, *o.power, dir, k);
    else if (o.damage > 0) {
      if (src) u.lastHitBy = src->id;
      rules->worldDamage(u.combat, src ? src->combat : -1, o.damage * k);
      u.hitFlash = 1;
      const float v = (7 + force * .11f) * k * u.scale.knockScale;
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
    b.vel.y -= b.gravity * kTick;
    const Vec3 step = b.vel * kTick;
    const float len = length(step);
    const Vec3 dir = normalize(step);
    float hitAt = 1e9f;
    Unit* struck = nullptr;
    const float fat = b.prop >= 0 ? 1.1f : .18f;
    for (auto& u : units) {  // whoever is in the way takes it, intended or not
      if (!u.active || u.down || u.id == b.owner || !hostile(b.team, u.team)) continue;
      // Nearest approach of this step to the middle of the body.
      float t = std::clamp(dot(u.chest() - b.pos, dir), 0.f, len);
      if (u.def->length > 0) t = std::clamp(dot(u.nearest(b.pos + dir * t) - b.pos, dir), 0.f, len);
      const Vec3 p = b.pos + dir * t;
      if (length(p - u.nearest(p)) < u.radius() * 1.1f + fat && t < hitAt) { hitAt = t; struck = &u; }
    }
    RayHit wall = world.raycast(b.pos, dir, len + .05f);
    if (wall.hit && wall.dist < hitAt) { hitAt = wall.dist; struck = nullptr; }
    b.life -= kTick;
    if (hitAt < 1e8f || b.life <= 0) {
      b.pos += dir * std::min(hitAt, len);
      b.dead = true;
      projectiles[i] = b;
      Unit* src = unit(b.owner);
      const PowerDef& p = *b.power;
      if (b.prop >= 0) {
        const PropDef& d = propDef(b.propType);
        const float heavy = std::sqrt(d.mass / 1000);
        Fx g{Fx::PropGone, b.pos - Vec3{0, .8f, 0}, b.vel, d.height, b.tint};
        g.unit = int(b.propType);
        emit(std::move(g));
        shout(b.pos + Vec3{0, 2, 0}, p.shout, p.color, 1.3f);
        PowerDef scaled = p;
        scaled.damage *= heavy;
        // The stored power outlives this call only inside explode(), which copies what it needs.
        explode(b.pos, std::max(std::min(p.radius, 3.5f), d.blastRadius), std::max(p.force * heavy, d.blastForce), {&scaled, b.owner, b.team});
      } else if (p.radius > .6f) {
        shout(b.pos + Vec3{0, 2, 0}, p.shout, p.color, 1.1f);
        explode(b.pos - dir * .1f, p.radius, p.force, {&p, b.owner, b.team});
      } else {
        if (struck) hitUnit(src, *struck, p, normalize(dir + Vec3{0, .2f, 0}), 1);
        else if (wall.hit && p.force > 0) { BlastResult r = world.blast(b.pos + dir * .1f, .3f, p.force); Fx f{Fx::WallBreak, b.pos, {}, .3f}; f.voxels = std::move(r.sample); f.count = r.removed; if (r.removed) emit(std::move(f)); }
        emit({Fx::Spark, b.pos, dir * -1.f, .5f, p.color});
      }
      continue;
    }
    b.pos += step;
    b.dead = shotMeetsWater(b);
    projectiles[i] = b;
  }
  projectiles.erase(std::remove_if(projectiles.begin(), projectiles.end(), [](const Projectile& p) { return p.dead; }), projectiles.end());
}

// The wreck has reached the ground: flatten what it fell on and leave rubble.
void Game::crumble(FallingPiece& f) {
  const Volume& v = f.piece.volume;
  const int ox = int(f.pos.x / kVoxel), oz = int(f.pos.z / kVoxel);
  if (f.piece.voxels > 2500) {
    const int y0 = int(f.bottom / kVoxel);
    for (int z = 0; z < v.nz; z++) for (int x = 0; x < v.nx; x++) {
      const int stub = 2 + int(valueNoise(float(ox + x) * .3f, float(oz + z) * .3f, world.seed) * 9);   // jagged remains of the walls
      for (int y = y0 + stub; y <= f.piece.origin.y + 2; y++) world.voxels.set(ox + x, y, oz + z, 0);
    }
  }
  blastWater(f.pos + Vec3{float(v.nx), 0, float(v.nz)} * (kVoxel * .5f), float(std::max(v.nx, v.nz)) * kVoxel * .5f, 80);
  world.depositRubble(f.piece, f.pos);
  world.refreshNav(f.pos - Vec3{1, 0, 1}, f.pos + Vec3{float(v.nx) * kVoxel + 1, 0, float(v.nz) * kVoxel + 1});
  world.paint(f.pos + Vec3{float(v.nx) * kVoxel * .5f, 0, float(v.nz) * kVoxel * .5f}, float(std::max(v.nx, v.nz)) * kVoxel * .62f, Ground::Dirt, .7f);
}

void Game::tickFalling() {
  for (size_t i = 0; i < falling.size(); i++) {
    FallingPiece& f = falling[i];
    const Volume& v = f.piece.volume;
    f.prevPos = f.pos;
    f.prevTilt = f.tilt;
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
