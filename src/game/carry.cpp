// Using the surroundings: tearing out, lifting, carrying, swinging, throwing and hiding behind
// trees, rocks, cars and pieces of building.
//
// Who can lift what is the rules' decision, from might and size (CombatRules::grip). Everything else
// follows from the object's weight, shape and material, so the same code serves a brawler with a
// trash can and a kaiju with the top three floors of an office.
#include "game/game.h"

namespace neo {
namespace {

constexpr float kTear = 1.3f;   // pulling something out of the ground takes this much more than lifting it

float kilos(const Prop& p) { return propDef(p.type).mass * p.scale * p.scale * p.scale; }
Lump lumpOf(const Prop& p) { const PropDef& d = propDef(p.type); return {kilos(p) / 1000, std::max(d.box.y, d.box.z) * p.scale, d.material}; }
Lump lumpOf(const Unit& m) { return {m.scale.mass / 1000, std::max(m.def->length, m.height), "vehicle"}; }
// What it does to whoever it lands on.
void armHurl(Object& o, const CombatRules& rules, float speed) {
  const float longest = std::max({o.box.x, o.box.y, o.box.z}), kg = o.lump.tonnes * 1000;
  if (const PowerDef* p = rules.power("throw_object")) o.hurl = *p;
  o.radius = std::clamp(o.chunk ? std::cbrt(o.box.x * o.box.y * o.box.z) * .45f : std::min(longest, 3.f) * .35f, .3f, 6.f);
  o.hurl.speed = speed;
  o.hurl.cooldown = .4f;
  o.hurl.radius = std::clamp(longest * .45f, 1.f, 7.f);
  o.hurl.force = std::min(28 * std::cbrt(kg / 85) * speed / 30, 150.f);
}
bool rooted(const Prop& p) { return propDef(p.type).rooted && p.lean == 0; }
float armReach(const Unit& u) { return u.radius() + u.height * .45f; }
float liftTime(const Unit& u) { return .2f * std::sqrt(std::max(u.scale.ratio, .6f)); }

const char* family(uint8_t m) {
  switch (material(m).pattern) {
    case Pattern::Brick: case Pattern::Tiles: return "brick";
    case Pattern::Planks: case Pattern::Shingles: case Pattern::Foliage: return "timber";
    case Pattern::Glass: return "glass";
    case Pattern::Metal: case Pattern::Plates: return "steel";
    case Pattern::Coral: return "rock";
    default: return "concrete";
  }
}

// A lump of map. Its material is whatever most of its weight is.
std::unique_ptr<Object> fromPiece(LoosePiece&& p) {
  auto o = std::make_unique<Object>();
  o->chunk = true;
  float kg = 0, by[mat::Count] = {};
  for (uint8_t m : p.volume.v) { const float k = voxelKg(m); kg += k; by[m] += k; }
  const uint8_t most = uint8_t(std::max_element(by, by + mat::Count) - by);
  o->box = Vec3{float(p.volume.nx), float(p.volume.ny), float(p.volume.nz)} * kVoxel;
  o->lump = {kg / 1000, std::max({o->box.x, o->box.y, o->box.z}), family(most)};
  o->hp = material(most).strength * (1 + 2 * std::cbrt(o->lump.tonnes));
  o->from = o->pos = Vec3{float(p.origin.x), float(p.origin.y), float(p.origin.z)} * kVoxel + Vec3{o->box.x * .5f, 0, o->box.z * .5f};
  o->volume = std::move(p.volume);
  return o;
}

}  // namespace

Object* Game::held(const Unit& u) const {
  if (u.holding < 0) return nullptr;
  for (auto& o : objects) if (o->id == u.holding && !o->dead) return o.get();
  return nullptr;
}

bool Game::canLift(const Unit& u, const Prop& p) const {
  if (!p.alive || !propDef(p.type).throwable) return false;
  Lump l = lumpOf(p);
  if (rooted(p)) l.tonnes *= kTear;
  return rules->grip(u.combat, l).can;
}

int Game::nearestLiftable(const Unit& u, float range, float minTonnes) const {
  int best = -1;
  float bd = 1e9f;
  for (size_t i = 0; i < world.props.size(); i++) {
    const Prop& p = world.props[i];
    if (!p.alive || kilos(p) < minTonnes * 1000) continue;
    const float d = distXZ(p.pos, u.pos) - propDef(p.type).radius;
    if (d > range || std::fabs(p.pos.y - u.pos.y) > u.height + range) continue;
    const float score = d - std::min(kilos(p) * .002f, 4.f);   // heavy things are worth a step or two
    if (score < bd && canLift(u, p)) { bd = score; best = int(i); }
  }
  return best;
}

bool Game::canLift(const Unit& u, const Unit& m) const {
  if (!m.active || m.down || !m.machine() || &m == &u || m.gripped >= 0 || m.move != Move::Ground || length(m.vel) > 9) return false;
  return rules->grip(u.combat, lumpOf(m)).can;
}

// ------------------------------------------------------------------ picking up

// Puts it in their hands and works out what it is good for.
Object& Game::take(Unit& u, std::unique_ptr<Object> given) {
  Object& o = *given;
  const Grip g = rules->grip(u.combat, o.lump);
  const PowerDef* fists = basicPower(u);
  rules->hold(u.combat, o.lump);
  did("lift", u.id);
  const float wide = std::min(o.box.x, o.box.z), longest = std::max({o.box.x, o.box.y, o.box.z}), kg = o.lump.tonnes * 1000;
  o.id = nextObject_++;
  o.holder = o.owner = u.id;
  o.team = u.team;
  armHurl(o, *rules, g.throwSpeed);
  o.club = o.box.y > 1.65f * std::max(wide, .3f) && !o.chunk;
  if (const PowerDef* p = rules->power("swing_object")) o.swing = *p;
  const float slow = std::sqrt(std::sqrt(std::max(u.scale.ratio, 1.f)));
  o.swing.range = std::max(o.club ? longest * .8f : longest * .55f, 1.2f);
  o.swing.radius = std::clamp(longest * .3f, .6f, 6.f);
  o.swing.force = std::min(22 * std::cbrt(kg / 85), 150.f);
  o.swing.windup = (.1f + .12f * g.load) * slow;
  o.swing.cooldown = (fists ? std::max(fists->cooldown, .42f) : .5f) + .45f * g.load * slow;   // no faster than their own fists
  o.hurl.range = throwRange(o);
  u.holding = o.id;
  u.pending = nullptr;
  startAct(u, Act::Lift, liftTime(u) * 1.3f, o.from);
  emit({Fx::Impact, o.from + Vec3{0, .3f, 0}, {}, std::min(1.5f + longest * .15f, 4.f), rgb(0xa09078)});
  noise(u.pos, 12 + longest * 2, u.id);
  objects.push_back(std::move(given));
  return o;
}

float Game::throwRange(const Object& o) const { return std::clamp(o.hurl.speed * o.hurl.speed / kGravity * .8f, 8.f, 110.f); }

bool Game::grabProp(Unit& u, size_t i) {
  if (held(u) || !canLift(u, world.props[i])) return false;
  const Prop p = world.props[i];
  const PropDef& d = propDef(p.type);
  if (rooted(p)) {   // roots and pavement come up with it
    Fx f{Fx::WallBreak, p.pos, {0, 6, 0}, 1};
    for (int k = 0; k < 14; k++) f.voxels.push_back({p.pos + Vec3{rng.range(-.7f, .7f), .2f, rng.range(-.7f, .7f)}, uint8_t(k % 3 ? mat::Trunk : mat::Rubble)});
    f.count = 14;
    emit(std::move(f));
    world.paint(p.pos, .9f, Ground::Dirt, .5f);
    if (kilos(p) > 100) shout(p.pos + Vec3{0, 2, 0}, "RRRIP!", rgb(0xd8c8a8), .9f);
  }
  world.killProp(i);
  auto o = std::make_unique<Object>();
  o->type = p.type; o->scale = p.scale; o->tint = p.tint;
  o->lump = lumpOf(p);
  o->box = d.box * p.scale;
  o->hp = p.hp;
  o->from = o->pos = p.pos;
  o->fromYaw = p.yaw; o->fromLean = p.lean;
  take(u, std::move(o));
  return true;
}

// A whole machine. Friends get out first; an enemy crew comes along for the ride.
bool Game::grabMachine(Unit& u, Unit& m) {
  if (held(u) || !canLift(u, m)) return false;
  if (!hostile(u.team, m.team)) {
    if (!m.riders.empty() && m.citizen.role != Civic::None) { heard(units[size_t(m.riders[0])], "car"); deed("car"); }
    everyoneOut(m);
  }
  auto o = std::make_unique<Object>();
  o->machine = m.id;
  o->lump = lumpOf(m);
  o->box = {m.radius() * 2, m.height, std::max(m.def->length, m.radius() * 2)};
  o->hp = 1e9f;   // the rules keep count of its health
  o->from = o->pos = m.pos;
  o->fromYaw = m.yaw;
  o->tint = m.tint;
  m.orders.clear(); m.path.clear();
  m.pending = nullptr;
  m.vel = {};
  m.lastHitBy = u.id;
  Object& taken = take(u, std::move(o));
  m.gripped = taken.id;
  return true;
}

void Game::dropMachine(Unit& m) {
  for (auto& o : objects) if (o->id == m.gripped && !o->dead) {
    o->dead = true;
    if (o->holder < 0) break;
    Unit& h = units[size_t(o->holder)];
    h.holding = -1;
    rules->drop(h.combat);
    if (h.pending == &o->swing || h.pending == &o->hurl) h.pending = nullptr;
    m.pos = h.pos + yawDir(h.yaw) * (h.radius() + m.radius());
  }
  m.gripped = -1;
  m.pos.x = std::clamp(m.pos.x, 3.f, kWorldSize - 3); m.pos.z = std::clamp(m.pos.z, 3.f, kWorldSize - 3);
  m.pos.y = world.floorHeight(m.pos.x, m.pos.y + .5f, m.pos.z);
  m.prevPos = m.pos;
  m.pathGoal = m.pos;
  m.vel = {};
  m.pitch = m.bank = 0;
  setMove(m, Move::Ground);
}

// Something heavy has driven into a parked car.
void Game::knockProp(const Unit& by, size_t i, Vec3 v, bool hard) {
  const Prop p = world.props[i];
  const PropDef& d = propDef(p.type);
  world.killProp(i);
  auto o = std::make_unique<Object>();
  o->id = nextObject_++;
  o->type = p.type; o->scale = p.scale; o->tint = p.tint;
  o->lump = lumpOf(p);
  o->box = d.box * p.scale;
  o->hp = p.hp - length(v) * .6f;
  o->owner = by.id; o->team = by.team;
  armHurl(*o, *rules, length(v));
  o->gentle = !hard;
  o->pos = o->prevPos = o->from = p.pos + Vec3{0, .5f, 0};
  o->yaw = o->fromYaw = p.yaw;
  o->vel = v + Vec3{0, hard ? std::min(3 + length(v) * .2f, 9.f) : 1.5f, 0};
  if (hard) o->spin = rng.range(2.f, 5.f);
  emit({Fx::Impact, p.pos + Vec3{0, .8f, 0}, {}, hard ? 2.2f : 1.2f, rgb(0xd0c8b8)});
  if (hard) shout(p.pos + Vec3{0, 2, 0}, "KRUNCH!", rgb(0xffd060), 1.2f);
  noise(p.pos, 24, by.id);
  objects.push_back(std::move(o));
}

bool Game::grabWall(Unit& u, Vec3 at) {
  if (held(u)) return false;
  auto lift = [&](float kg) { return kg <= 0 || rules->grip(u.combat, {kg / 1000 * kTear, 3, "concrete"}).can; };
  auto out = [&](IVec3 lo, IVec3 hi, bool round) {
    LoosePiece p = world.tearOut(lo, hi, round);
    if (!p.voxels) return false;
    const Vec3 mid = Vec3{float(p.origin.x) + float(p.volume.nx) * .5f, float(p.origin.y), float(p.origin.z) + float(p.volume.nz) * .5f} * kVoxel;
    Fx f{Fx::WallBreak, mid, {0, 3, 0}, std::min(1 + float(p.voxels) * .0005f, 6.f)}; f.unit = u.id;
    for (int k = 0; k < 60; k++) {   // dust and crumbs along the break
      const int x = rng.range(0, p.volume.nx - 1), z = rng.range(0, p.volume.nz - 1), y = rng.range(0, std::min(p.volume.ny - 1, 4));
      if (const uint8_t m = p.volume.get(x, y, z)) f.voxels.push_back({Vec3{float(p.origin.x + x), float(p.origin.y + y), float(p.origin.z + z)} * kVoxel, m});
    }
    f.count = p.voxels;
    emit(std::move(f));
    shout(mid + Vec3{0, 2, 0}, "RRRIP!", rgb(0xd8c8a8), std::min(1 + float(p.voxels) * .0003f, 2.2f));
    take(u, fromPiece(std::move(p)));
    return true;
  };

  // The whole top of the building, if the hands reach the break and the back can bear the load.
  for (auto& b : world.buildings) {
    const Vec3 lo = Vec3{float(b.lo.x), float(b.lo.y), float(b.lo.z)} * kVoxel, hi = Vec3{float(b.hi.x + 1), float(b.hi.y + 1), float(b.hi.z + 1)} * kVoxel;
    if (at.x < lo.x - .5f || at.z < lo.z - .5f || at.x > hi.x + .5f || at.z > hi.z + .5f) continue;
    if (std::max(hi.x - lo.x, hi.z - lo.z) > u.height * 1.4f) break;
    float kg = 0;
    int cut = b.hi.y + 1, top = -1;
    for (int y = b.hi.y; y > b.lo.y + 3; y--) {
      float layer = 0;
      for (int z = b.lo.z; z <= b.hi.z; z++) for (int x = b.lo.x; x <= b.hi.x; x++) layer += voxelKg(world.voxels.get(x, y, z));
      if (layer > 0 && top < 0) top = y;
      if (top >= 0 && top - y > int(u.height * .7f / kVoxel)) break;
      if (!lift(kg + layer)) break;
      kg += layer;
      cut = y;
    }
    if (top - cut >= 10 && float(cut) * kVoxel < u.pos.y + u.height * 1.1f && out({b.lo.x, cut, b.lo.z}, b.hi, false)) return true;
    break;
  }

  // Otherwise the biggest lump they can manage.
  for (float r = std::min(u.height * .5f, 5.f); r > .4f; r *= .84f) {
    const IVec3 c{int(at.x / kVoxel), int(at.y / kVoxel), int(at.z / kVoxel)};
    const int n = std::max(int(r / kVoxel), 1);
    float kg = 0;
    for (int y = -n; y <= n; y++) for (int z = -n; z <= n; z++) for (int x = -n; x <= n; x++) if (x * x + y * y + z * z <= n * n) kg += voxelKg(world.voxels.get(c.x + x, c.y + y, c.z + z));
    if (kg <= 0) return false;
    if (lift(kg)) return out({c.x - n, c.y - n, c.z - n}, {c.x + n, c.y + n, c.z + n}, true);
  }
  return false;
}

bool Game::grabStreet(Unit& u) {
  if (held(u)) return false;
  const Vec3 at = u.pos + yawDir(u.yaw) * (u.radius() + .6f * u.scale.ratio);
  if (world.waterDepth(at.x, at.z) > .1f) return false;
  const Ground g = world.groundType(at.x, at.z);
  const bool paved = g == Ground::Asphalt || g == Ground::Sidewalk || g == Ground::Concrete || g == Ground::Plaza || g == Ground::LineWhite || g == Ground::LineYellow;
  for (float size = std::min(u.height * .8f, 8.f); size >= 1; size *= .8f) {
    const int n = int(size / kVoxel), h = std::max(n / 3, 2);
    LoosePiece p;
    p.volume = Volume(n, h, n);
    const Vec3 c{float(n) * .5f, float(h), float(n) * .5f};
    for (int y = 0; y < h; y++) for (int z = 0; z < n; z++) for (int x = 0; x < n; x++) {   // flat on top, ragged below
      const Vec3 d{(float(x) + .5f - c.x) / c.x, (float(y) - c.y) / c.y, (float(z) + .5f - c.z) / c.z};
      if (dot(d, d) < 1.1f - .35f * hash2f(x + y * 5, z + y * 11, world.seed)) p.volume.set(x, y, z, y == h - 1 && paved ? mat::Asphalt : y > h / 2 ? mat::Rubble : mat::RubbleBrick);
    }
    p.origin = {int(at.x / kVoxel) - n / 2, int(at.y / kVoxel), int(at.z / kVoxel) - n / 2};
    auto o = fromPiece(std::move(p));
    o->lump.tonnes *= 2;   // road is solid, unlike walls
    Lump torn = o->lump;
    torn.tonnes *= kTear;
    if (!rules->grip(u.combat, torn).can) continue;
    world.blast(at, size * .6f, 60);
    take(u, std::move(o));
    return true;
  }
  return false;
}

// Goes up to the thing and picks it up. True when done, or when it cannot be done.
bool Game::grabOrder(Unit& u, Order& o) {
  auto no = [&](const char* why) { emit({Fx::Note, u.chest() + Vec3{0, u.height * .5f, 0}, {}, 1, rgb(0xffb080), why, u.id}); return true; };
  if (held(u)) return true;
  if (o.target >= 0) {
    Unit* m = unit(o.target);
    if (!m || m->down || m->gripped >= 0) return true;
    if (length(m->vel) <= 9 && !canLift(u, *m)) return no("Too heavy!");
    const Vec3 near = m->def->length > 0 ? m->nearest(u.pos) : m->pos;
    const float r = armReach(u) + m->radius() + .5f;
    if (distXZ(u.pos, near) <= r && canLift(u, *m)) { grabMachine(u, *m); return true; }
    steerTo(u, near, r * .85f);
    return false;
  }
  if (o.prop >= 0) {
    const Prop& p = world.props[size_t(o.prop)];
    if (!p.alive) return true;
    if (!canLift(u, p)) return no("Too heavy!");
    const float r = armReach(u) + propDef(p.type).radius + .5f;
    if (distXZ(u.pos, p.pos) <= r) { grabProp(u, size_t(o.prop)); return true; }
    return steerTo(u, p.pos, r * .9f) && distXZ(u.pos, p.pos) > r + 1;
  }
  // A wall: feel for it at chest height, between here and the spot pointed at.
  const Vec3 from = u.chest(), to{o.pos.x, std::min(from.y, std::max(o.pos.y - .3f, u.pos.y + .4f)), o.pos.z}, flat{to.x - from.x, 0, to.z - from.z};
  const RayHit wall = world.voxels.raycast(from, to - from, length(to - from) + .6f);
  if (wall.hit) {
    if (distXZ(wall.pos, u.pos) <= armReach(u) + 1) return grabWall(u, wall.pos + normalize(flat) * .1f) ? true : no("Too heavy!");
    return steerTo(u, wall.pos - normalize(flat) * (u.radius() + .5f), armReach(u) * .6f) && distXZ(wall.pos, u.pos) > armReach(u) + 2;
  }
  if (distXZ(u.pos, o.pos) <= armReach(u) + 1) {
    if (world.voxels.solid(o.pos - Vec3{0, .1f, 0}) && grabWall(u, o.pos - Vec3{0, .1f, 0})) return true;   // rubble, or a roof underfoot
    faceTowards(u, o.pos, 30);
    return grabStreet(u) ? true : no("Too heavy!");
  }
  return steerTo(u, o.pos, armReach(u) * .8f) && distXZ(u.pos, o.pos) > armReach(u) + 2;
}

// ------------------------------------------------------------------ using it

bool Game::throwOrder(Unit& u, Order& o) {
  Object* k = held(u);
  Unit* t = unit(o.target);
  if (!k || (o.target >= 0 && (!t || t->down))) return true;
  const Vec3 at = t ? t->chest() : o.pos;
  if (distXZ(u.pos, at) > k->hurl.range) { steerTo(u, at, k->hurl.range * .9f); return false; }
  moveGround(u, {});
  if (u.move == Move::Air) u.pathGoal = u.pos;
  if (k->since < liftTime(u)) return false;
  return tryPower(u, k->hurl, at, o.target);
}

void Game::letGo(Unit& u) {
  Object* o = held(u);
  u.holding = -1;
  rules->drop(u.combat);
  if (!o) return;
  if (u.pending == &o->swing || u.pending == &o->hurl) u.pending = nullptr;
  o->holder = -1;
  o->gentle = true;
  o->yaw = u.yaw;
  o->pos = o->prevPos = u.pos + yawDir(u.yaw) * (u.radius() + o->radius) + Vec3{0, u.held ? .3f : u.height * .6f, 0};
  o->vel = yawDir(u.yaw) * 2.f;
}

void Game::hurl(Unit& u, const PowerDef& p, Vec3 at) {
  Object* o = held(u);
  if (!o) return;
  did("throw", u.id);
  u.holding = -1;
  rules->drop(u.combat);
  o->holder = -1;
  o->power = &p == &o->hurl ? nullptr : &p;
  o->yaw = u.yaw;
  o->pos = o->prevPos = u.pos + yawDir(u.yaw) * u.radius() + Vec3{0, u.height + o->box.y * (o->club ? .2f : .4f), 0};
  const float speed = o->power ? std::max(p.speed, o->hurl.speed) : o->hurl.speed;
  o->hurl.speed = speed;
  // Lead a moving target by the time it takes to get there.
  float time = std::max(distXZ(at, o->pos) / speed, .15f);
  if (const Unit* t = unit(u.pendingTarget)) { at += Vec3{t->vel.x, 0, t->vel.z} * (time * .8f); time = std::max(distXZ(at, o->pos) / speed, .15f); }
  const Vec3 d = at - o->pos;
  o->vel = {d.x / time, d.y / time + .5f * kGravity * time, d.z / time};
  o->spin = rng.range(3.5f, 7.f) / std::sqrt(std::max(o->lump.metres * .3f, 1.f));
  if (u.act == Act::Lift) { startAct(u, Act::Hurl, .45f * std::sqrt(std::max(u.scale.ratio, 1.f)), at); u.actTime = u.actLength * .4f; }
  emit({Fx::Dashed, u.pos, {}, std::min(u.scale.ratio, 5.f), rgb(0xd8d0c0), {}, u.id});
}

void Game::smash(Vec3 at, float radius, float force, UnitId by) {
  BlastResult r = world.gust(at, radius, force);
  if (r.removed) { Fx f{Fx::WallBreak, at, {}, radius}; f.unit = by; f.voxels = std::move(r.sample); f.count = r.removed; emit(std::move(f)); }
  for (size_t i = 0; i < world.props.size(); i++) if (const Prop& p = world.props[i]; p.alive && distXZ(p.pos, at) < radius + propDef(p.type).radius && std::fabs(p.pos.y - at.y) < radius + propDef(p.type).height) damageProp(i, force, by);
}

// A sweep through everyone in front: wide with a tree, narrow with a car.
void Game::swing(Unit& u, const PowerDef& p, Unit* t, Vec3 at) {
  Object& o = *held(u);
  const Vec3 dir = normalize(Vec3{at.x - u.pos.x, 0, at.z - u.pos.z}), tip = u.pos + dir * (u.radius() + p.range * .7f) + Vec3{0, std::min(u.height * .4f, 2.f + u.height * .1f), 0};
  const int me = u.id;
  int struck = 0;
  emit({Fx::Slash, u.chest() + dir * (p.range * .5f), dir, std::max(u.scale.ratio, o.lump.metres * .4f), p.color, p.fx, me});
  for (auto& e : units) {
    if (!e.active || e.down || !hostile(u.team, e.team)) continue;
    const Vec3 d{e.pos.x - u.pos.x, 0, e.pos.z - u.pos.z};
    if (length(d) > reach(u, p, &e) * 1.15f || dot(normalize(d), dir) < (o.club ? .1f : .6f) || e.pos.y > u.pos.y + u.height + p.range || e.pos.y + e.height < u.pos.y - 1) continue;
    hitUnit(&u, e, p, u.pos, 1, &o);
    emit({Fx::Impact, e.chest(), dir, 1.2f * std::max(u.scale.ratio, 1.f), p.color, p.fx});
    struck++;
  }
  if (struck) shout(tip + Vec3{0, 1.5f, 0}, p.shout, p.color, std::min(1 + .1f * o.lump.metres, 2.f));
  if (!t || u.scale.ratio > 1.9f || o.lump.metres > 4) smash(tip, p.radius, p.force, me);
  wear(o, 5 + 3 * float(std::min(struck, 4)), me);
}

// Things in the hands or in the way break in the end. Petrol does not wait that long.
void Game::wear(Object& o, float amount, UnitId by) {
  if (const Unit* m = unit(o.machine); m && !o.dead) { const Unit* src = unit(by); rules->worldDamage(m->combat, src ? src->combat : -1, amount * .5f); return; }
  if (o.dead || (o.hp -= amount) > 0) return;
  o.dead = true;
  Vec3 at = o.pos;
  if (Unit* u = unit(o.holder)) {
    at = u->pos + yawDir(u->yaw) * (u->radius() + o.radius) + Vec3{0, u->height * .6f, 0};
    u->holding = -1;
    u->nextGrab = std::max(u->nextGrab, time + 25);   // the computer players do not go straight for another
    rules->drop(u->combat);
    if (u->pending == &o.swing || u->pending == &o.hurl) u->pending = nullptr;
  }
  o.pos = at;
  const PropDef& d = propDef(o.type);
  if (o.chunk) {
    Fx f{Fx::WallBreak, at, o.vel * .3f, std::min(o.radius, 4.f)};
    const size_t step = std::max<size_t>(o.volume.v.size() / 240, 1);
    for (size_t i = 0; i < o.volume.v.size(); i += step) if (const uint8_t m = o.volume.v[i]) {
      const int x = int(i % size_t(o.volume.nx)), z = int(i / size_t(o.volume.nx)) % o.volume.nz, y = int(i / size_t(o.volume.nx * o.volume.nz));
      f.voxels.push_back({at + Vec3{float(x) - float(o.volume.nx) * .5f, float(y) - float(o.volume.ny) * .5f, float(z) - float(o.volume.nz) * .5f} * kVoxel, m});
    }
    emit(std::move(f));   // paid for when it was torn out
    return;
  }
  bill(at, std::min(d.mass * .00002f, .06f), by);
  Fx g{Fx::PropGone, at - Vec3{0, .8f, 0}, o.vel, d.height, o.tint};
  g.unit = int(o.type);
  emit(std::move(g));
  const Unit* src = unit(by);
  if (src) rules->lumpLands(src->combat, o.lump, at);
  if (d.blastRadius > 0) explode(at, d.blastRadius, d.blastForce, {nullptr, by, src ? src->team : Team::Civilians, true, 18});
}

// ------------------------------------------------------------------ in the air

void Game::tickObjects() {
  for (size_t i = 0; i < objects.size(); i++) {   // explosions may add to the list
    Object& o = *objects[i];
    if (o.dead) continue;
    o.since += kTick;
    if (o.holder >= 0) {
      Unit* u = unit(o.holder);
      if (!u) { o.dead = true; continue; }
      const bool lost = u->down || u->dazed > 0 || (u->move == Move::Thrown && u->hardThrown) || u->move == Move::Water || u->vitals.stunned;
      if (u->held && u->act == Act::None) { if (const Unit* e = unit(nearestEnemy(*u, 45, false))) faceTowards(*u, e->pos); }   // keeps it towards the enemy
      if (lost || ((tickCount + o.id) % 10 == 0 && !rules->grip(u->combat, o.lump).can)) letGo(*u);
      continue;
    }
    flyObject(o);
  }
  for (size_t i = 0; i < objects.size(); i++) {   // a machine goes where whoever has it takes it
    Object& o = *objects[i];
    Unit* m = unit(o.machine);
    if (!m || m->gripped != o.id) continue;
    if (o.dead) { dropMachine(*m); continue; }
    if (const Unit* h = unit(o.holder)) { m->pos = h->pos + Vec3{0, h->height, 0}; m->yaw = h->yaw; m->vel = h->vel; }
    else { m->pos = o.pos - Vec3{0, std::min(o.radius * .6f, 1.5f), 0}; m->yaw = o.yaw; m->vel = o.vel; }
  }
  objects.erase(std::remove_if(objects.begin(), objects.end(), [](auto& o) { return o->dead; }), objects.end());
}

void Game::flyObject(Object& o) {
  o.prevPos = o.pos;
  o.prevTumble = o.tumble;
  o.tumble += o.spin * kTick;
  o.vel.y -= kGravity * kTick;
  Unit* src = unit(o.owner);
  const PowerDef& p = o.power ? *o.power : o.hurl;
  const float kg = o.lump.tonnes * 1000, rest = std::min(o.radius * .6f, 1.5f);
  const int steps = std::max(1, int(length(o.vel) * kTick / std::max(o.radius * .5f, .35f)) + 1);
  bool broke = false;
  for (int i = 0; i < steps; i++) {
    const Vec3 next = o.pos + o.vel * (kTick / float(steps)), dir = normalize(o.vel);
    const float speed = length(o.vel);
    if (!o.gentle) for (auto& u : units) {
      if (!u.active || u.down || u.id == o.owner || u.id == o.machine || !hostile(o.team, u.team) || std::find(o.hit.begin(), o.hit.end(), u.id) != o.hit.end()) continue;
      const float y = std::clamp(next.y, u.pos.y, u.pos.y + u.height);
      if (length(next - Vec3{u.pos.x, y, u.pos.z}) > u.radius() + o.radius) continue;
      if (kg < u.scale.mass * 5) { o.pos = next; land(o); return; }
      // Far too heavy to be stopped by a person: on it goes.
      o.hit.push_back(u.id);
      const float heavy = std::clamp(std::sqrt(o.lump.tonnes), .6f, 2.f);
      hitUnit(src, u, p, o.pos - dir, o.power ? heavy : 1, &o);
      emit({Fx::Impact, u.chest(), dir, 1.8f, p.color, p.fx});
      o.vel = o.vel * .93f;
    }
    const Vec3 lead = next + dir * (o.radius * .8f);
    const uint8_t m = world.voxels.solid(next) ? world.voxels.at(next) : world.voxels.at(lead);
    if (m) {
      const float punch = .9f * speed * std::cbrt(kg / 85), wall = material(m).strength;
      if (o.gentle || punch < wall || speed < 9) { land(o); return; }
      BlastResult r = world.carve(next - Vec3{0, o.radius, 0}, o.radius * 1.1f, o.radius * 2.2f, punch);
      o.vel = o.vel * (1 - .22f * std::min(wall / punch, 1.f));
      if (r.removed && !broke) { broke = true; Fx f{Fx::WallBreak, lead, o.vel * .5f, std::min(o.radius, 4.f)}; f.unit = o.owner; f.voxels = std::move(r.sample); f.count = r.removed; emit(std::move(f)); }
      if (r.removed) noise(next, 24, o.owner);
    }
    const float ground = world.groundHeight(next.x, next.z);
    if (next.y < kWaterLevel - .5f && ground < kWaterLevel - 1) { emit({Fx::Splash, {next.x, kWaterLevel, next.z}, {}, std::min(1 + o.lump.metres * .5f, 8.f)}); o.dead = true; return; }
    o.pos = next;
    if (next.y - rest <= ground) { o.pos.y = ground + rest; land(o); return; }
  }
  if ((o.life -= kTick) <= 0 || !world.inBounds(o.pos, 1)) o.dead = true;
}

void Game::land(Object& o) {
  const PropDef& d = propDef(o.type);
  const float speed = length(o.vel);
  const Unit* src = unit(o.owner);
  if (!o.gentle) {
    PowerDef p = o.power ? *o.power : o.hurl;
    const float heavy = std::clamp(std::sqrt(o.lump.tonnes), .95f, 2.f);
    if (o.power) { p.radius = std::max(std::min(p.radius, 3.5f), o.hurl.radius); p.force = std::max(p.force * heavy, o.hurl.force); if (p.fx.empty()) p.fx = o.hurl.fx; }
    shout(o.pos + Vec3{0, 2, 0}, p.shout, p.color, std::min(1.1f + .1f * o.lump.metres, 2.2f));
    explode(o.pos, p.radius, p.force, {&p, o.owner, o.team, false, 0, o.power ? heavy : .45f, &o});
    if (o.power && src) rules->landed(src->combat, *o.power, o.pos);
    if (d.blastRadius > 0 && !o.chunk && o.machine < 0) o.hp = 0;
    o.hp -= speed * 1.5f;
  }
  if (Unit* m = unit(o.machine)) {   // it may get up again, and so may they
    m->pos = o.pos;
    dropMachine(*m);
    o.dead = true;
    m->yaw = m->prevYaw = o.yaw;
    m->dazed = o.gentle ? .2f : .8f;
    m->hitFlash = 1; m->sinceHit = 0;
    rules->worldDamage(m->combat, src ? src->combat : -1, o.gentle ? 2 : std::min(speed * 2.2f, 90.f));
    return;
  }
  const Vec3 at = o.pos;
  if (o.chunk) {
    o.dead = true;
    LoosePiece piece;
    for (uint8_t m : o.volume.v) piece.voxels += m != 0;
    if (!o.gentle || piece.voxels < 60) { o.hp = 0; o.dead = false; wear(o, 1, o.owner); }
    piece.volume = std::move(o.volume);
    world.depositRubble(piece, translation(at - Vec3{o.box.x * .5f, 0, o.box.z * .5f}));
    if (o.lump.tonnes > 15) emit({Fx::CollapseDust, at, {o.box.x, 0, o.box.z}, std::max(o.box.x, o.box.z)});
    return;
  }
  if (o.hp <= 0) { wear(o, 1, o.owner); o.dead = true; return; }
  // Still in one piece: it lies there until someone picks it up again.
  Prop p;
  p.type = o.type; p.pos = at; p.scale = o.scale; p.tint = o.tint; p.hp = o.hp;
  p.yaw = o.gentle ? o.yaw : dirYaw(o.vel);
  p.lean = o.club ? kPi / 2 : 0;
  world.addProp(p);
  o.dead = true;
}

// ------------------------------------------------------------------ hiding behind it

// Someone holding their ground with an object keeps it between themselves and the enemy, and
// friends close behind share it. Parked vans, rocks and so on do the same for anyone beside them
// who is low enough, which for most things means crouching.
Cover Game::coverFor(Vec3 from, const Unit& t) const {
  const Vec3 to = t.pos + Vec3{0, t.height * (t.crouched || t.low ? .5f : .92f), 0}, d = to - from;
  const float l = length(Vec3{d.x, 0, d.z});
  Cover best;
  if (l < .3f) return best;
  const Vec3 dir = Vec3{d.x, 0, d.z} * (1 / l), side{dir.z, 0, -dir.x};
  for (auto& o : objects) {
    if (o->dead || o->holder < 0) continue;
    const Unit& h = units[size_t(o->holder)];
    if (!h.held || h.team != t.team || distXZ(h.pos, t.pos) > 3 + h.radius() * 2) continue;
    const Vec3 f = yawDir(h.yaw), c = h.pos + f * (h.radius() + .4f);
    const float into = -dot(dir, f), half = o->club ? std::min(o->box.x, 1.f) * .5f : std::max(o->box.x, o->box.z) * .5f + .3f;
    if (into < .35f) continue;
    const float k = dot(c - from, f) / dot(d, f);   // how far along the shot crosses it
    if (k < 0 || k > 1) continue;
    const Vec3 x = from + d * k;
    if (std::fabs(dot(x - c, Vec3{f.z, 0, -f.x})) > half || x.y > h.pos.y + std::max(h.height, o->box.y) * 1.05f) continue;
    best.object = o.get();
    best.at = x - dir * .3f;
    return best;
  }
  for (size_t i = 0; i < world.props.size(); i++) {
    const Prop& p = world.props[i];
    const float dx = p.pos.x - t.pos.x, dz = p.pos.z - t.pos.z, near = std::max(2.4f, propDef(p.type).box.z * p.scale * .5f + .6f) + t.radius();
    if (dx * dx + dz * dz > near * near || !p.alive || !propDef(p.type).blocks || p.lean != 0) continue;
    const float before = -(dx * dir.x + dz * dir.z);   // metres in front of them, towards the shot
    if (before < .2f || before > l) continue;
    const PropDef& q = propDef(p.type);
    if (p.pos.y + q.box.y * p.scale < t.pos.y + t.height * (t.crouched || t.low ? .45f : .85f)) continue;   // a car hides nobody twice its height
    const bool car = q.box.z > q.box.x * 1.5f;
    const Vec3 f = yawDir(p.yaw);
    const float wide = car ? std::fabs(dot(f, side)) * q.box.z * .5f + std::fabs(dot(f, dir)) * q.box.x * .5f : q.radius;
    if (std::fabs(dx * side.x + dz * side.z) > wide * p.scale || to.y - d.y * before / l > p.pos.y + q.box.y * p.scale) continue;
    best.prop = int(i);
    best.at = to - d * ((before + .6f) / l);
    return best;
  }
  return best;
}

void Game::wearCover(const Cover& c, float force, UnitId by) {
  emit({Fx::Spark, c.at, {0, 1, 0}, .8f, rgb(0xffe0a0)});
  if (c.object) { const Unit* h = unit(c.object->holder); if (h) emit({Fx::Miss, h->chest() + Vec3{0, h->height * .5f, 0}, {}, 1, rgb(0xb8c0c8), "BLOCKED", h->id}); wear(*c.object, force * .5f, by); }
  // Through the queue: this may be called from the middle of an explosion.
  else if (Prop& p = world.props[size_t(c.prop)]; (p.hp -= force * .5f) <= 0) { p.hp = .01f; propQueue_.push_back({size_t(c.prop), by}); }
}

// ------------------------------------------------------------------ enemies

bool Game::useSurroundings(Unit& u, Unit& t) {
  if (u.pending) return false;
  const float d = distXZ(u.pos, t.pos);
  if (Object* o = held(u)) {
    // Throw if there is room to, otherwise close in and swing (basicPower does that).
    // A moment with it held high, longer for giants, is the warning to scatter.
    if (o->since < .45f * std::sqrt(std::max(u.scale.ratio, 1.f))) { moveGround(u, {}); faceTowards(u, t.pos, 2); return true; }
    if (d < reach(u, o->swing, &t) * 1.3f || d > o->hurl.range || !rules->canUse(u.combat, o->hurl) || !world.lineOfSight(u.chest() + Vec3{0, u.height * .4f, 0}, t.chest())) return false;
    faceTowards(u, t.pos, 20);
    u.nextGrab = time + rng.range(22.f, 34.f) * std::min(std::sqrt(std::max(u.scale.ratio, 1.f)), 1.6f);   // giants less often: each of theirs is an event
    return tryPower(u, o->hurl, t.chest(), t.id);
  }
  const PowerDef* fists = basicPower(u);
  if (time < u.nextGrab || !fists || fists->shape != PowerShape::Strike || u.move != Move::Ground || d < 6 + u.radius() || d > 60) return false;
  u.nextGrab = time + rng.range(1.f, 2.5f);
  for (auto& m : units) if (m.machine() && (m.empty() || hostile(u.team, m.team)) && distXZ(m.pos, u.pos) < armReach(u) + m.radius() + 1.5f && canLift(u, m)) return grabMachine(u, m);
  if (const int i = nearestLiftable(u, armReach(u) + 1.5f); i >= 0) return grabProp(u, size_t(i));
  // No car handy. Anyone who breaks walls by walking can have a piece of one.
  if (u.scale.treadForce <= 0) return false;
  for (float a : {0.f, .8f, -.8f, 1.6f, -1.6f}) {
    const Vec3 dir = yawDir(u.yaw + a);
    const RayHit h = world.voxels.raycast(u.chest(), dir, armReach(u) + 2);
    if (h.hit) return grabWall(u, h.pos + dir * .2f);
  }
  return false;
}

}  // namespace neo
