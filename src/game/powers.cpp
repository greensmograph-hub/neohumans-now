// What each power shape does in the world. Numbers come from the data files; this is only geometry.
#include "game/game.h"

namespace neo {

void Game::hitUnit(Unit* src, Unit& t, const PowerDef& p, Vec3 dir, float strength) {
  const bool ambush = src && t.alert == Alert::Calm && t.team != Team::Heroes && !t.def->boss;
  if (src) t.lastHitBy = src->id;
  if (ambush) shout(t.chest() + Vec3{0, 1.6f, 0}, "AMBUSH!", rgb(0xfff070), 1);
  rules->hit(src ? src->combat : -1, t.combat, p, dir, strength, ambush);
  t.hitFlash = 1;
  t.sinceHit = 0;
  if (t.alert != Alert::Fighting && src) { t.alert = Alert::Fighting; t.lastSeen = src->pos; t.target = src->id; }
}

void Game::releasePower(Unit& u) {
  const PowerDef& p = *std::exchange(u.pending, nullptr);
  Unit* t = unit(u.pendingTarget);
  Vec3 at = t ? t->chest() : u.pendingPos;
  const Vec3 from = u.chest() + yawDir(u.yaw) * (u.radius() + .25f * u.scale.ratio);
  Vec3 dir = normalize(at - from);
  noise(u.pos, p.force > 20 ? 34.f : 16.f, u.id);

  switch (p.shape) {
    case PowerShape::Strike: {
      const bool finisher = u.combo % 3 == 0;
      Vec3 push = normalize(Vec3{dir.x, 0, dir.z}) + Vec3{0, finisher ? .55f : .3f, 0};
      emit({Fx::Slash, from + dir * (p.range * .5f), dir, u.scale.ratio, p.color, p.fx, u.id});
      if (t && !t->down && distXZ(u.pos, t->pos) < reach(u, p, t) * 1.5f) {
        PowerDef q = p;
        q.knockback *= finisher ? 1.f : .25f;
        hitUnit(&u, *t, q, normalize(push), finisher ? 1.35f : .9f);
        emit({Fx::Impact, lerp(t->chest(), from, .25f), dir, u.scale.ratio * (finisher ? 1.6f : .9f), p.color, p.fx});
        if (finisher) shout(t->chest() + Vec3{0, 1, 0}, p.shout, p.color, 1 + .15f * u.scale.ratio);
      }
      if (p.force > 0 && (u.scale.ratio > 1.9f || !t)) explode(at, std::max(p.radius, .8f), p.force, {nullptr, u.id, u.team, false, t ? 0 : p.damage});
      break;
    }
    case PowerShape::Bolt:
      for (int i = 0; i < p.count; i++) {
        Projectile b;
        b.power = &p;
        b.owner = u.id;
        b.team = u.team;
        b.pos = b.prev = from;
        Vec3 aim = t ? at + t->vel * (length(at - from) / p.speed * .7f) : at;
        Vec3 d = aim - from;
        const float dist = length(d);
        d = normalize(d);
        const float a = rng.range(-1.f, 1.f) * p.spread, b2 = rng.range(-1.f, 1.f) * p.spread;
        Vec3 side = normalize(Vec3{d.z, 0, -d.x});
        d = normalize(d + side * a + Vec3{0, b2 * .5f, 0});
        b.vel = d * p.speed;
        if (p.arc > 0) { b.gravity = p.arc; b.vel.y += p.arc * (dist / p.speed) * .5f; }
        b.life = p.range / p.speed * 1.6f + .5f;
        projectiles.push_back(b);
      }
      emit({Fx::Muzzle, from, dir, p.force > 20 ? 1.5f : .6f, p.color, p.fx, u.id});
      break;
    case PowerShape::Beam: {
      // Cuts on through walls until its force is spent.
      if (!t) dir = normalize(at + Vec3{0, .5f, 0} - from);
      float left = p.range, force = p.force;
      Vec3 end = from + dir * left;
      for (int guard = 0; guard < 24; guard++) {
        RayHit h = world.raycast(from, dir, left);
        if (!h.hit) break;
        if (h.mat == 0 || force < material(h.mat).strength) { end = h.pos; explode(h.pos, p.radius * 1.2f, force, {nullptr, u.id, u.team, false, p.damage * .3f}); break; }
        BlastResult r = world.blast(h.pos + dir * .3f, p.radius, force * 1.6f);
        Fx f{Fx::WallBreak, h.pos, dir * 10, 1};
        f.voxels = std::move(r.sample); f.count = r.removed;
        emit(std::move(f));
        force *= .88f;
        end = h.pos;
      }
      const float len = length(end - from);
      for (auto& o : units) {
        if (!o.active || o.down || !hostile(u.team, o.team)) continue;
        const float along = std::clamp(dot(o.chest() - from, dir), 0.f, len);
        if (length(o.chest() - (from + dir * along)) < p.radius * .7f + o.height * .35f) hitUnit(&u, o, p, normalize(dir + Vec3{0, .35f, 0}), 1);
      }
      emit({Fx::BeamLine, from, end, p.radius, p.color, p.fx, u.id});
      shout(end + Vec3{0, 1.5f, 0}, p.shout, p.color, 1.2f);
      break;
    }
    case PowerShape::Cone: {
      const Vec3 f = yawDir(u.yaw);
      for (auto& o : units) {
        if (!o.active || o.down || !hostile(u.team, o.team)) continue;
        Vec3 d{o.pos.x - u.pos.x, 0, o.pos.z - u.pos.z};
        const float l = length(d);
        if (l > p.range + o.radius() || dot(normalize(d), f) < .55f) continue;
        hitUnit(&u, o, p, normalize(normalize(d) + Vec3{0, .45f, 0}), 1 - .5f * l / p.range);
      }
      for (size_t i = 0; i < world.props.size(); i++) {  // cars go tumbling
        Prop& q = world.props[i];
        Vec3 d{q.pos.x - u.pos.x, 0, q.pos.z - u.pos.z};
        const float l = length(d);
        if (!q.alive || l > p.range * .85f || dot(normalize(d), f) < .6f) continue;
        if (!propDef(q.type).throwable || propDef(q.type).mass > 1500) { damageProp(i, p.force, u.id); continue; }
        Projectile b;
        b.owner = u.id; b.team = u.team; b.power = &p; b.prop = int(i); b.propType = q.type; b.tint = q.tint; b.mass = propDef(q.type).mass;
        b.pos = b.prev = q.pos + Vec3{0, .8f, 0};
        b.vel = normalize(d) * (p.knockback * 1.1f) + Vec3{0, 6, 0};
        b.gravity = kGravity; b.spin = 5;
        world.killProp(i);
        projectiles.push_back(b);
      }
      for (float r = 2; r < p.range * .8f; r += 2.5f) { Vec3 c = u.pos + f * r + Vec3{0, 1, 0}; if (world.voxels.solid(c)) { explode(c, 2, p.force, {nullptr, u.id, u.team}); break; } }
      emit({Fx::Wave, u.pos + f * 1.f, f, p.range, p.color, p.fx, u.id});
      shout(u.pos + f * 3.f + Vec3{0, 2.5f, 0}, p.shout, p.color, 1.4f);
      break;
    }
    case PowerShape::Burst:
      emit({Fx::Wave, u.pos, {}, p.radius, p.color, p.fx, u.id});
      shout(u.pos + Vec3{0, 2.5f, 0}, p.shout, p.color, 1.3f);
      explode(u.pos + Vec3{0, .5f, 0}, p.radius, p.force, {&p, u.id, u.team});
      break;
    case PowerShape::Storm: storms.push_back({&p, at, u.id, p.count, 0}); break;
    case PowerShape::Dash: {
      const float d = distXZ(u.pos, at);
      Vec3 flat = normalize(Vec3{at.x - u.pos.x, 0, at.z - u.pos.z});
      u.leapTo = u.pos + flat * std::min(std::max(d + 2.5f, 6.f), p.range + 2);   // carry on past the target
      u.leapTo.y = u.def->flies ? std::max(at.y - .6f, world.groundHeight(u.leapTo.x, u.leapTo.z) + .3f) : u.pos.y;
      u.moving = &p;
      u.dashHit.clear();
      setMove(u, Move::Dash);
      emit({Fx::Dashed, u.pos, {}, 1.4f, p.color, p.fx, u.id});
      break;
    }
    case PowerShape::LeapSlam:
      at.y = std::max(world.groundHeight(at.x, at.z), world.voxels.topBelow(at.x, u.pos.y + 16, at.z));
      u.leapFrom = u.pos; u.leapTo = at; u.leapTime = 0; u.leapLength = (.25f + distXZ(u.pos, at) / p.speed) * std::sqrt(std::sqrt(u.scale.ratio));
      u.moving = &p;
      setMove(u, Move::Leap);
      emit({Fx::Dashed, u.pos, {}, 1.6f * u.scale.ratio, rgb(0xb0a890), p.fx, u.id});
      break;
    case PowerShape::Hurl: {
      // Take whatever is nearest to hand; failing that, tear up a slab of street.
      int best = -1;
      float bd = 7 + u.radius();
      for (size_t i = 0; i < world.props.size(); i++) {
        const Prop& q = world.props[i];
        if (!q.alive || !propDef(q.type).throwable) continue;
        const float d = distXZ(q.pos, u.pos) - (propDef(q.type).mass > 500 ? 2.5f : 0);
        if (d < bd) { bd = d; best = int(i); }
      }
      Projectile b;
      b.power = &p; b.owner = u.id; b.team = u.team;
      b.propType = PropType::Rock; b.tint = rgb(0x8a867e); b.mass = 800; b.prop = 0;
      if (best >= 0) { const Prop& q = world.props[size_t(best)]; b.propType = q.type; b.tint = q.tint; b.mass = propDef(q.type).mass; world.killProp(size_t(best)); }
      else { BlastResult r = world.blast(u.pos + yawDir(u.yaw) * 1.5f, 1.3f, 60); (void)r; emit({Fx::Impact, u.pos, {}, 1.5f, rgb(0x8a867e)}); }
      b.pos = b.prev = u.pos + Vec3{0, u.height + .8f, 0};
      Vec3 d = at - b.pos;
      const float time = std::max(length(xz(d)) / p.speed, .15f);
      b.vel = {d.x / time, d.y / time + .5f * kGravity * time, d.z / time};
      b.gravity = kGravity;
      b.spin = rng.range(3.f, 7.f);
      b.life = 5;
      projectiles.push_back(b);
      break;
    }
    case PowerShape::Ward:
      for (auto& o : units) if (o.active && !o.down && o.team == u.team && distXZ(o.pos, u.pos) < p.radius) { rules->ward(u.combat, o.combat, p); emit({Fx::Shield, o.pos, {}, p.statusTime, p.color, {}, o.id}); }
      emit({Fx::Ring, u.pos, {}, p.radius, p.color});
      shout(u.pos + Vec3{0, 2.5f, 0}, p.shout, p.color, 1);
      break;
  }
}

void Game::tickStorms() {
  for (size_t i = 0; i < storms.size(); i++) {
    Storm& s = storms[i];
    if ((s.next -= kTick) > 0) continue;
    s.next = .11f;
    Vec3 at = s.pos;
    // Lightning prefers people to pavement.
    std::vector<UnitId> near;
    const Unit* src = unit(s.owner);
    for (auto& o : units) if (o.active && !o.down && src && hostile(src->team, o.team) && distXZ(o.pos, s.pos) < s.power->radius + o.radius()) near.push_back(o.id);
    if (!near.empty() && rng.chance(.7f)) at = units[size_t(near[rng.next() % near.size()])].pos;
    else { Vec3 r = rng.inSphere(); at.x += r.x * s.power->radius; at.z += r.z * s.power->radius; }
    at.y = std::max(world.groundHeight(at.x, at.z), world.voxels.topBelow(at.x, 60, at.z));
    emit({Fx::Lightning, at + Vec3{rng.range(-4.f, 4.f), 26, rng.range(-4.f, 4.f)}, at, 1, s.power->color});
    explode(at + Vec3{0, .5f, 0}, 2.2f, s.power->force, {s.power, s.owner, src ? src->team : Team::Heroes});
    if (s.left-- == s.power->count) shout(s.pos + Vec3{0, 4, 0}, s.power->shout, s.power->color, 1.5f);
    if (s.left <= 0) { storms.erase(storms.begin() + long(i)); i--; }
  }
}

void Game::applyCombatEvents() {
  // Acting on an event can cause more, so go round a few times.
  for (int pass = 0; pass < 3; pass++) {
    auto events = rules->takeEvents();
    if (events.empty()) return;
    for (auto& e : events) {
      Unit* t = nullptr;
      for (auto& u : units) if (u.combat == e.target) { t = &u; break; }
      if (!t || !t->active) continue;
      switch (e.type) {
        case CombatEvent::Damage: emit({Fx::Damage, t->chest() + Vec3{0, t->height * .5f, 0}, {}, e.amount, t->team == Team::Heroes ? rgb(0xff6050) : rgb(0xffffff), {}, t->id}); break;
        case CombatEvent::Heal: emit({Fx::Heal, t->chest(), {}, e.amount, rgb(0x80ff90), {}, t->id}); break;
        case CombatEvent::Status: if (e.status == "stun") { t->pending = nullptr; emit({Fx::Spark, t->chest(), {}, 1, rgb(0xa0e0ff), {}, t->id}); } break;
        case CombatEvent::Knockback: {
          const float v = e.amount * t->scale.knockScale;
          if (v < 2.5f || t->down) { if (!t->down) t->vel += e.dir * (v * .5f); break; }
          launch(*t, e.dir * v + Vec3{0, std::min(v * .15f, 3.f), 0});
          emit({Fx::Launch, t->chest(), t->vel, v, {}, {}, t->id});
          break;
        }
        case CombatEvent::Down:
          t->down = true;
          t->orders.clear();
          t->pending = nullptr;
          t->act = Act::None;
          emit({Fx::Down, t->pos, {}, t->scale.ratio, {}, t->def->name, t->id});
          if (t->def->boss) explode(t->chest(), t->height * .8f, 70, {nullptr, -1, Team::Civilians, true, 30});
          else if (t->move != Move::Thrown) launch(*t, Vec3{t->vel.x * .5f, 5, t->vel.z * .5f} + yawDir(t->yaw) * -3.f);
          break;
      }
    }
  }
}

}  // namespace neo
