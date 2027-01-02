// What each power shape does in the world. Numbers come from the data files; this is only geometry.
#include "game/game.h"

namespace neo {

void Game::hitUnit(Unit* src, Unit& t, const PowerDef& p, Vec3 from, float strength, const Object* with) {
  const bool friendly = src && !hostile(src->team, t.team);
  const bool ambush = src && !friendly && t.alert == Alert::Calm && t.team != Team::Heroes && !t.def->boss;
  if (!friendly) if (const Cover c = coverFor(p.shape == PowerShape::Beam && src ? src->chest() : from, t); c && (c.object || p.shape != PowerShape::Strike)) { wearCover(c, std::max(p.force, 5.f) * strength, src ? src->id : -1); return; }
  if (!friendly) {
    if (src && src->team == Team::Heroes) strength *= difficulty.heroDamage;
    else if (src && hostile(Team::Heroes, src->team)) strength *= difficulty.enemyDamage;
    if (t.team == Team::Heroes) strength /= std::max(difficulty.heroToughness, .25f);
    else if (hostile(Team::Heroes, t.team)) strength /= std::max(difficulty.enemyToughness, .25f);
  }
  if (src) t.lastHitBy = src->id;
  if (ambush) shout(t.chest() + Vec3{0, 1.6f, 0}, "AMBUSH!", rgb(0xfff070), 1);
  if (with && !with->power) rules->lumpHits(src ? src->combat : -1, t.combat, with->lump, from, std::max(length(with->vel), 20.f), with->holder < 0, strength, ambush);
  else rules->hit(src ? src->combat : -1, t.combat, p, from, strength, ambush);
  if (friendly) return;
  t.hitFlash = 1;
  t.sinceHit = 0;
  // Mid-air juggle: hitting an airborne thrown enemy pops them back up so combos and ranged fire can juggle them.
  if (!t.down && t.move == Move::Thrown && t.pos.y > world.floorHeight(t.pos.x, t.pos.y, t.pos.z) + .35f) {
    // Each pop is weaker, so that quick guns cannot keep anyone up there, and heavy bodies hardly rise.
    const float lift = std::min((5.5f + p.force * .08f) * std::min(t.scale.knockScale, 1.f), 9.5f) * std::pow(.6f, float(t.juggles++));
    if (lift > 1) t.vel.y = std::max(t.vel.y, std::max(t.vel.y * .25f, 0.f) + lift);
    t.hardThrown = true;
  }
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
      if (const Object* o = held(u); o && &p == &o->swing) { swing(u, p, t, at); break; }
      const bool finisher = u.combo % 3 == 0;
      emit({Fx::Slash, from + dir * (p.range * .5f), dir, u.scale.ratio, p.color, p.fx, u.id});
      if (t && !t->down && distXZ(u.pos, t->pos) < reach(u, p, t) * 1.5f) {
        // Two quick blows that hold them in place, then one that sends them flying.
        PowerDef q = p;
        q.push *= finisher ? 1.f : .25f;
        hitUnit(&u, *t, q, u.pos, finisher ? 1.35f : .9f);
        emit({Fx::Impact, lerp(t->chest(), from, .25f), dir, u.scale.ratio * (finisher ? 1.6f : .9f), p.color, p.fx});
        if (finisher) shout(t->chest() + Vec3{0, 1, 0}, p.shout, p.color, 1 + .15f * u.scale.ratio);
      }
      if (p.force > 0 && (u.scale.ratio > 1.9f || !t)) explode(at, std::max(p.radius, .8f), p.force, {nullptr, u.id, u.team, false, t ? 0 : p.force * .25f});
      break;
    }
    case PowerShape::Bolt: {
      const int now = p.burstGap > 0 ? 1 : u.pendingRounds;
      for (int i = 0; i < now; i++) fireRound(u, p, t ? t->id : -1, at, i);
      if (u.pendingRounds > now) volleys.push_back({u.id, &p, t ? t->id : -1, at, now, u.pendingRounds, p.burstGap});
      break;
    }
    case PowerShape::Beam: {
      // Cuts on through walls until its force is spent.
      if (!t) dir = normalize(at + Vec3{0, .5f, 0} - from);
      float left = p.range, force = p.force;
      Vec3 end = from + dir * left;
      for (int guard = 0; guard < 24; guard++) {
        RayHit h = world.raycast(from, dir, left);
        if (!h.hit) break;
        if (h.mat == 0 || force < material(h.mat).strength) { end = h.pos; explode(h.pos, p.radius * 1.2f, force, {nullptr, u.id, u.team, false, 12}); break; }
        BlastResult r = world.blast(h.pos + dir * .3f, p.radius, force * 1.6f);
        Fx f{Fx::WallBreak, h.pos, dir * 10, 1}; f.unit = u.id;
        f.voxels = std::move(r.sample); f.count = r.removed;
        emit(std::move(f));
        force *= .88f;
        end = h.pos;
      }
      const float len = length(end - from);
      for (auto& o : units) {
        if (!o.active || o.down || !hostile(u.team, o.team)) continue;
        const float along = std::clamp(dot(o.chest() - from, dir), 0.f, len);
        if (length(o.chest() - (from + dir * along)) < p.radius * .7f + o.height * .35f) hitUnit(&u, o, p, o.chest() - dir, 1);
      }
      emit({Fx::BeamLine, from, end, p.radius, p.color, p.fx, u.id});
      rules->landed(u.combat, p, end);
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
        hitUnit(&u, o, p, u.pos, 1 - .5f * l / p.range);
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
        b.vel = normalize(d) * (30 * p.push) + Vec3{0, 6, 0};
        b.gravity = kGravity; b.spin = 5;
        world.killProp(i);
        projectiles.push_back(b);
      }
      for (float r = 2; r < p.range * .8f; r += 2.5f) { Vec3 c = u.pos + f * r + Vec3{0, 1, 0}; if (world.voxels.solid(c)) { explode(c, 2, p.force, {nullptr, u.id, u.team}); break; } }
      emit({Fx::Wave, u.pos + f * 1.f, f, p.range, p.color, p.fx, u.id});
      rules->landed(u.combat, p, u.pos + f * (p.range * .5f));
      shout(u.pos + f * 3.f + Vec3{0, 2.5f, 0}, p.shout, p.color, 1.4f);
      break;
    }
    case PowerShape::Burst:
      emit({Fx::Wave, u.pos, {}, p.radius, p.color, p.fx, u.id});
      shout(u.pos + Vec3{0, 2.5f, 0}, p.shout, p.color, 1.3f);
      explode(u.pos + Vec3{0, .5f, 0}, p.radius, p.force, {&p, u.id, u.team});
      rules->landed(u.combat, p, u.pos);
      break;
    case PowerShape::Chain: {
      std::vector<UnitId> done;
      Vec3 at2 = from;
      for (int i = 0; i < p.count && t; i++) {
        done.push_back(t->id);
        const Vec3 to = t->chest();
        emit({Fx::Lightning, at2, to, 1, p.color, p.fx, u.id});
        hitUnit(&u, *t, p, at2, 1);
        at2 = to;
        t = nullptr;
        float near = std::max(p.radius, 4.f);
        for (auto& o : units) {
          if (!o.active || o.down || !hostile(u.team, o.team) || std::find(done.begin(), done.end(), o.id) != done.end()) continue;
          if (const float d = length(o.chest() - at2); d < near) { near = d; t = &o; }
        }
      }
      rules->landed(u.combat, p, at2);
      break;
    }
    case PowerShape::Storm: rules->landed(u.combat, p, at); storms.push_back({&p, at, u.id, p.count, 0}); break;
    case PowerShape::Dash: {
      const float d = distXZ(u.pos, at);
      Vec3 flat = normalize(Vec3{at.x - u.pos.x, 0, at.z - u.pos.z});
      if (u.drives()) flat = yawDir(u.yaw + std::clamp(wrapAngle(dirYaw(flat) - u.yaw), -.6f, .6f));   // it has to point that way first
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
    case PowerShape::Hurl:
      // Whatever is in hand, or else nearest to hand; failing that, a slab of the street.
      if (!held(u)) { int i = nearestLiftable(u, 7 + u.radius(), .5f); if (i < 0 && !grabStreet(u)) i = nearestLiftable(u, 7 + u.radius()); if (i >= 0) grabProp(u, size_t(i)); }
      hurl(u, p, at);
      break;
    case PowerShape::Ward: {
      auto help = [&](Unit& o) { hitUnit(&u, o, p, u.pos, 1); emit({Fx::Shield, o.pos, {}, 6, p.color, p.fx, o.id}); };
      auto eligible = [&](const Unit& o) { return o.active && o.team == u.team && (o.down == p.fallen || (!p.fallen && o.down && o.vitals.bleedOut > 0)); };
      if (p.radius > 0) { for (size_t i = 0; i < units.size(); i++) if (Unit& o = units[i]; eligible(o) && distXZ(o.pos, u.pos) < p.radius) help(o); }
      else {  // whichever friend is nearest to where it was aimed
        Unit* best = p.fallen ? nullptr : &u;
        float near = 4;
        for (auto& o : units) if (eligible(o)) if (const float d = distXZ(o.pos, at); d < near) { near = d; best = &o; }
        if (best) help(*best);
      }
      rules->landed(u.combat, p, u.pos);
      emit({Fx::Ring, u.pos, {}, std::max(p.radius, 2.f), p.color, p.fx, u.id});
      shout(u.pos + Vec3{0, 2.5f, 0}, p.shout, p.color, 1);
      break;
    }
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
    emit({Fx::Lightning, at + Vec3{rng.range(-4.f, 4.f), 26, rng.range(-4.f, 4.f)}, at, 1, s.power->color, s.power->fx});
    explode(at + Vec3{0, .5f, 0}, 2.2f, s.power->force, {s.power, s.owner, src ? src->team : Team::Heroes});
    if (s.left-- == s.power->count) shout(s.pos + Vec3{0, 4, 0}, s.power->shout, s.power->color, 1.5f);
    if (s.left <= 0) { storms.erase(storms.begin() + long(i)); i--; }
  }
}

Unit* Game::fighter(CombatId id) {
  for (auto& u : units) if (u.combat == id && u.active) return &u;
  return nullptr;
}

void Game::applyCombatEvents() {
  // Acting on an event can cause more, so go round a few times.
  for (int pass = 0; pass < 3; pass++) {
    auto events = rules->takeEvents();
    if (events.empty()) return;
    for (auto& e : events) {
      if (e.type == CombatEvent::Summoned) {
        const UnitDef* known = nullptr;
        for (auto& [id, d] : defs.units) if (d.rules == e.text && !d.hero) { known = &d; break; }
        if (!known && !summoned_.count(e.text)) {
          UnitDef d;
          d.id = d.rules = e.text; d.name = rules->nameOf(e.text); d.height = rules->heightOf(e.text);
          d.body = d.height > 12 ? "kaiju" : d.height > 4 ? "mecha" : "average_m";
          summoned_[e.text] = d;
        }
        const UnitId id = spawn(known ? known->id : e.text, Team(rules->vitals(e.target).team), e.vec, 0, e.target);
        if (Unit* u = unit(id)) { u->alert = Alert::Fighting; if (u->team == Team::Heroes) { const Unit* by = fighter(e.source); u->minion = true; u->rank = id % 8; if (by) u->leader = by->id; } emit({Fx::Ring, u->pos, {}, u->height, rgb(0xd0c0ff), {}, id}); }
        continue;
      }
      if (e.type == CombatEvent::Reaction) { emit({Fx::Reaction, e.vec, {}, e.amount, {}, e.text}); continue; }
      Unit* t = fighter(e.target);
      if (!t) continue;
      const Vec3 over = t->chest() + Vec3{0, t->height * .5f, 0};
      switch (e.type) {
        case CombatEvent::Damage: emit({Fx::Damage, over, {}, e.amount, t->team == Team::Heroes ? rgb(0xff6050) : rgb(0xffffff), {}, t->id}); break;
        case CombatEvent::Heal: emit({Fx::Heal, t->chest(), {}, e.amount, rgb(0x80ff90), {}, t->id}); break;
        case CombatEvent::Miss: emit({Fx::Miss, over, {}, 1, rgb(0xb8c0c8), e.text, t->id}); break;
        case CombatEvent::Status: emit({Fx::Status, over, {}, 1, e.bad ? rgb(0xff9060) : rgb(0x90e0ff), e.text, t->id}); break;
        case CombatEvent::Cue: emit({Fx::Cue, t->chest(), {}, t->scale.ratio, {}, e.text, t->id}); if (e.text == "event_reload" && t->team == Team::Heroes) emit({Fx::Note, over, {}, 1, rgb(0xffe080), "Reloading", t->id}); break;
        case CombatEvent::Message: emit({Fx::Note, over, {}, 1, rgb(0xffe080), e.text, t->id}); break;
        case CombatEvent::Knockback: {
          const Vec3 kv = e.vec * difficulty.knockback;
          const float v = length(kv);
          if (v < 2.5f || t->down) { if (!t->down) t->vel += kv * .5f; break; }
          launch(*t, kv + Vec3{0, std::min(v * .15f, 3.f), 0});
          emit({Fx::Launch, t->chest(), t->vel, v, {}, {}, t->id});
          break;
        }
        case CombatEvent::Fall: if (!t->down && t->move == Move::Air) { launch(*t, t->vel); emit({Fx::Launch, t->chest(), t->vel, 8, {}, {}, t->id}); } break;
        case CombatEvent::TravelCut: if (!t->down && t->move == Move::Travel && !t->trip.ending) { endTrip(*t, 2); } break;
        case CombatEvent::Revived:
          t->down = false;
          t->dazed = .3f;
          t->reviveProgress = 0;
          shout(t->chest() + Vec3{0, 1.4f, 0}, "BACK UP!", rgb(0x80ff90), 1.1f);
          emit({Fx::Heal, t->chest(), {}, 1, rgb(0x80ff90), {}, t->id});
          break;
        case CombatEvent::Down:
          if (t->down) break;
          t->down = true;
          t->reviveProgress = 0;
          if (t->def->boss && teamDid(t->lastHitBy) && hostile(Team::Heroes, t->team)) deed("boss");
          t->orders.clear();
          t->pending = nullptr;
          t->act = Act::None;
          emit({Fx::Down, t->pos, {}, t->scale.ratio, {}, t->def->name, t->id});
          if (t->team == Team::Heroes && t->def->hero && !t->minion) { t->scars = rules->injuries(t->combat); mourn(*t); }
          else if (hostile(Team::Heroes, t->team)) {
            shareExperience(*t);
            if (const Unit* by = driver(unit(t->lastHitBy)); by && by->team == Team::Heroes) say(*by, "kill", t->def->boss ? 1.f : .12f);
          }
          if (t->citizen.role != Civic::None) citizenDown(*t);
          if (t->machine()) { wreck(*t); break; }
          if (!e.text.empty()) { emit({Fx::Note, over, {}, 1, rgb(0xffe080), e.text, t->id}); break; }
          if (t->def->boss) explode(t->chest(), t->height * .8f, 70, {nullptr, -1, Team::Civilians, true, 30});
          else if (t->move != Move::Thrown) launch(*t, Vec3{t->vel.x * .5f, 5, t->vel.z * .5f} + yawDir(t->yaw) * -3.f);
          break;
        default: break;
      }
    }
  }
}

}  // namespace neo
