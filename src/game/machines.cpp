// Cars, tanks, aircraft and walking machines: getting in and out, taking them from somebody else,
// driving on wheels and tracks, and what happens when one is wrecked.
//
// A machine is an ordinary unit whose definition has seats. It fights, flies and walks through the
// same code as everybody else; with nobody in it, it stands there. Who wins a fight for the seat is
// the rules' decision (CombatRules::wrest), and so is what a driver lends the machine.
#include "game/game.h"

namespace neo {
namespace {
constexpr float kHeave = .35f;        // seconds between one pull at the hatch and the next
constexpr int kHeavesToWin = 2;
constexpr float kBreakHold = -7;      // a heave lost by this much, and they are shaken off
constexpr float kShove = 5, kFling = 15;   // metres a second at which a parked car is pushed aside, and sent flying
bool closed(const Unit& m) { return m.down || m.gripped >= 0 || m.move == Move::Thrown; }
}  // namespace

const UnitDef* Game::carFrom(const Prop& p) const {
  if (!p.alive || p.lean != 0) return nullptr;
  for (auto& [id, d] : defs.units) if (d.parked == int(p.type)) return &d;
  return nullptr;
}

bool Game::mayBoard(const Unit& u, const UnitDef& m) const {
  return m.seats > 0 && !u.machine() && !u.def->aquatic && fitsInside(u.height, m.height, m.open);
}

// ------------------------------------------------------------------ in and out

bool Game::climbIn(Unit& u, Unit& m) {
  if (u.aboard >= 0 || u.down || closed(m) || freeSeats(m) <= 0 || !mayBoard(u, *m.def) || (!m.riders.empty() && m.team != u.team)) return false;
  if (held(u)) letGo(u);
  if (u.move == Move::Travel) closeTrip(u, false);
  u.clinging = u.fetch = -1;
  if (!rules->board(u.combat, m.combat)) return false;
  did("board", u.id);
  if (m.riders.empty()) {
    m.citizen = {};
    m.team = u.team;
    m.minion = u.minion; m.leader = u.leader; m.rank = u.rank; m.posted = u.posted; m.placed = false;   // theirs to drive
    m.home = m.pos; m.homeYaw = m.yaw;
    m.orders.clear(); m.path.clear();
    m.target = -1;
    m.alert = u.alert; m.suspicion = u.suspicion; m.lastSeen = u.lastSeen;
    m.held = m.crouched = false;
  }
  m.riders.push_back(u.id);
  u.aboard = m.id;
  u.active = false;
  u.orders.clear(); u.path.clear();
  u.pending = nullptr; u.moving = nullptr;
  u.act = Act::None;
  u.target = -1;
  u.vel = {};
  u.held = u.crouched = false;
  u.pos = u.prevPos = m.pos;
  u.move = m.def->flies ? Move::Air : Move::Ground;
  u.vitals = rules->vitals(u.combat);
  m.vitals = rules->vitals(m.combat);
  return true;
}

bool Game::putAboard(UnitId who, UnitId machine) {
  Unit* u = unit(who);
  Unit* m = unit(machine);
  return u && m && climbIn(*u, *m);
}

void Game::stepOut(Unit& u, Vec3 thrown) {
  if (u.aboard < 0) return;
  Unit& m = units[size_t(u.aboard)];
  const bool drove = !m.riders.empty() && m.riders[0] == u.id;
  m.riders.erase(std::remove(m.riders.begin(), m.riders.end(), u.id), m.riders.end());
  u.aboard = -1;
  u.active = true;
  rules->leave(u.combat);
  u.vitals = rules->vitals(u.combat);

  // By the door, if there is room beside it, and on whichever side there is.
  const Vec3 f = yawDir(m.yaw), side{f.z, 0, -f.x};
  const float gap = m.radius() + u.radius() + .35f, back = float(m.riders.size() % 3) * 1.1f - .5f;
  const float floor = world.floorHeight(m.pos.x, m.pos.y + .5f, m.pos.z);
  const bool high = m.pos.y > floor + 1.5f;
  Vec3 at = m.pos + Vec3{0, high || length(thrown) > 0 ? m.height * .6f : 0, 0};
  if (!high) for (const Vec3 d : {side * -gap + f * back, side * gap + f * back, f * -(m.def->length * .5f + gap), f * (m.def->length * .5f + gap)}) {
    const Vec3 p = m.pos + d;
    if (!world.inBounds(p, 2) || !world.nav.walkable(p, .2f) || world.waterDepth(p.x, p.z) > u.height * .6f) continue;
    at = {p.x, length(thrown) > 0 ? at.y : world.floorHeight(p.x, m.pos.y + .5f, p.z), p.z};
    break;
  }
  u.pos = u.prevPos = at;
  u.yaw = u.prevYaw = m.yaw;
  u.pitch = u.prevPitch = u.bank = u.prevBank = 0;
  u.home = {at.x, 0, at.z};
  u.pathGoal = at;
  u.dazed = 0;
  u.sinceHit = m.sinceHit;
  u.alert = m.alert; u.lastSeen = m.lastSeen; u.suspicion = m.suspicion;
  u.move = Move::Ground;
  u.vel = {m.vel.x, 0, m.vel.z};
  if (u.down) return;
  if (length(thrown) > 0) launch(u, thrown);
  else if (u.def->flies && high) { setMove(u, Move::Air); u.vel = m.vel; }
  else if (high || length(m.vel) > 7) { launch(u, m.vel * .8f + side * -3.f + Vec3{0, 3, 0}); u.hardThrown = false; }   // rolls clear
  else u.vel = {};

  // The chase goes on with whoever was driving.
  if (drove && quarry == m.id) { quarry = u.id; u.marching = m.marching; u.march = m.march; m.marching = false; }
  // In a hero's machine, minions are passengers. With no hero left they get out as well.
  if (!m.minion && !m.riders.empty() && std::all_of(m.riders.begin(), m.riders.end(), [&](UnitId r) { return units[size_t(r)].minion; })) everyoneOut(m);
  if (drove) m.lastDriver = u.id;
  if (!m.riders.empty() || m.team == Team::Civilians) return;
  m.lastTeam = m.team;
  m.team = Team::Civilians;
  rules->setTeam(m.combat, int(m.team));
  m.orders.clear(); m.path.clear();
  m.pending = nullptr;
  m.target = -1;
  m.alert = Alert::Calm;
}

void Game::everyoneOut(Unit& m) {
  while (!m.riders.empty()) stepOut(units[size_t(m.riders.back())]);
}

// Goes up, and takes its people with it only so far: they are thrown clear, singed.
void Game::wreck(Unit& m) {
  if (m.gripped >= 0) dropMachine(m);
  for (auto& c : units) if (c.active && c.clinging == m.id) { c.clinging = -1; launch(c, yawDir(float(c.id)) * 6.f + Vec3{0, 7, 0}); }
  const UnitId by = m.lastHitBy;
  const float r = std::clamp(2 + m.height, 3.5f, 9.f);
  emit({Fx::Note, m.chest() + Vec3{0, m.height * .6f, 0}, {}, 1, rgb(0xffb060), m.def->name + " is wrecked", m.id});
  explode(m.chest(), r, std::min(30 + m.scale.mass * .004f, 75.f), {nullptr, -1, Team::Civilians, true, 20});
  m.vel = {};
  if (m.def->flies && m.move == Move::Air) { setMove(m, Move::Thrown); m.hardThrown = true; }
  float way = m.yaw + 1;
  while (!m.riders.empty()) {
    Unit& u = units[size_t(m.riders.back())];
    way += 2.1f;
    stepOut(u, yawDir(way) * 7.f + Vec3{0, 8, 0});
    u.lastHitBy = by;
    rules->worldDamage(u.combat, by >= 0 ? units[size_t(by)].combat : -1, 12);
    u.hitFlash = 1;
    u.sinceHit = 0;
  }
}

// One pull at the hatch. Two good ones and the driver is out on the street.
void Game::heave(Unit& u, Unit& m, bool& done) {
  u.grapple = kHeave;
  m.lastHitBy = u.id;
  m.alert = Alert::Fighting;
  const int by = rules->wrest(u.combat, m.combat);
  startAct(u, Act::Strike, .25f, m.chest());
  emit({Fx::Spark, u.pos + Vec3{0, .3f, 0}, {0, 1, 0}, .8f, rgb(0xffe0a0)});
  if (by <= kBreakHold) {
    emit({Fx::Note, u.chest() + Vec3{0, u.height * .5f, 0}, {}, 1, rgb(0xffb080), "Shaken off!", u.id});
    u.heaves = 0;
    const Vec3 f = yawDir(m.yaw);
    launch(u, Vec3{f.z, 0, -f.x} * (rng.chance(.5f) ? 7.f : -7.f) + Vec3{0, 5, 0});
    return;
  }
  if (by <= 0 || ++u.heaves < kHeavesToWin) return;
  shout(m.chest() + Vec3{0, m.height * .6f + 1, 0}, "GET OUT!", rgb(0xffe070), 1.2f);
  float way = m.yaw + kPi * .5f;
  while (!m.riders.empty()) {
    Unit& r = units[size_t(m.riders.back())];
    stepOut(r, yawDir(way) * 6.f + Vec3{0, 6, 0});
    way += kPi * .8f;
    r.lastHitBy = u.id;
    r.alert = Alert::Fighting; r.target = u.id; r.lastSeen = u.pos;
    rules->worldDamage(r.combat, u.combat, 8);
    r.hitFlash = 1; r.sinceHit = 0;
  }
  u.clinging = -1;
  done = climbIn(u, m);
  noise(m.pos, 20, u.id);
}

bool Game::boardStep(Unit& u, UnitId id) {
  Unit* m = unit(id);
  auto no = [&](const char* why) { u.clinging = -1; if (u.team == Team::Heroes && !u.minion) emit({Fx::Note, u.chest() + Vec3{0, u.height * .5f, 0}, {}, 1, rgb(0xffb080), why, u.id}); return true; };
  if (!m || m->down) { u.clinging = -1; return true; }
  const bool theirs = !m->riders.empty() && m->team != u.team;
  const bool lent = theirs && !hostile(u.team, m->team) && (m->citizen.role == Civic::Traffic || m->citizen.role == Civic::Patrol);
  if (theirs && !lent && !hostile(u.team, m->team)) return no("Somebody is in it");
  if (lent) {   // the driver stops for them, and gets out
    if (distXZ(u.pos, m->pos) < 22) m->held = true;
    if (distXZ(u.pos, m->nearest(u.pos)) > m->radius() + u.radius() + 2.5f) { steerTo(u, m->pos, 1); return false; }
    const Unit& owner = units[size_t(m->riders[0])];
    heard(owner, "car");
    everyoneOut(*m);
    deed("car");
    return climbIn(u, *m) || no("Cannot get in");
  }
  if (!mayBoard(u, *m->def)) return no(u.def->aquatic || u.machine() ? "Cannot get in" : "Does not fit");
  if (!theirs && freeSeats(*m) <= 0) return no("No seat left");
  if (m->gripped >= 0) return no("It is in somebody's hands");

  if (u.clinging == id) {
    if (!theirs) { u.clinging = -1; return climbIn(u, *m); }   // somebody else threw them out
    bool done = false;
    if ((u.grapple -= kTick) <= 0) heave(u, *m, done);
    return done;
  }
  // For one that is being driven it takes a jump.
  const float reachIt = m->radius() + u.radius() + (theirs && u.def->hero ? 6.5f : theirs ? 2.f : 1.6f);
  const Vec3 near = m->def->length > 0 ? m->nearest(u.pos) : m->pos;
  const float up = m->pos.y - u.pos.y;
  const bool climbs = u.def->flies || !u.def->travel.empty();
  if (distXZ(u.pos, near) <= reachIt && up < (climbs && u.def->hero ? 14.f : 3.f) && up > (u.def->flies ? -25.f : -6.f)) {
    if (!theirs) return climbIn(u, *m) || no("Cannot get in");
    if (held(u)) letGo(u);
    if (u.move == Move::Travel) closeTrip(u, false);
    u.clinging = id;
    u.grapple = .2f;
    u.heaves = 0;
    u.vel = {};
    setMove(u, Move::Ground);
    emit({Fx::Dashed, u.pos, {}, 1, rgb(0xd8d0c0), {}, u.id});
    m->alert = Alert::Fighting;
    return false;
  }
  steerTo(u, near + Vec3{m->vel.x, 0, m->vel.z} * .3f, std::max(reachIt * .8f, .5f));
  return false;
}

// A car at the kerb is scenery until somebody wants it.
bool Game::boardOrder(Unit& u, Order& o) {
  if (o.prop >= 0) {
    if (size_t(o.prop) >= world.props.size()) return true;
    const Prop p = world.props[size_t(o.prop)];
    const UnitDef* d = carFrom(p);
    if (!d) return true;
    if (!mayBoard(u, *d)) { emit({Fx::Note, u.chest() + Vec3{0, u.height * .5f, 0}, {}, 1, rgb(0xffb080), u.def->aquatic || u.machine() ? "Cannot get in" : "Does not fit", u.id}); return true; }
    const float r = propDef(p.type).radius + u.radius() + 1.2f;
    if (distXZ(u.pos, p.pos) > r) return steerTo(u, p.pos, r * .9f) && distXZ(u.pos, p.pos) > r + 1;
    const float hurt = p.hp / propDef(p.type).hp;
    world.killProp(size_t(o.prop));
    o.prop = -1;
    o.target = spawn(d->id, Team::Civilians, p.pos, p.yaw);
    Unit* m = unit(o.target);
    if (!m) return true;
    m->tint = p.tint;
    m->prevYaw = m->yaw = p.yaw;
    if (hurt < .95f) rules->worldDamage(m->combat, -1, (1 - hurt) * m->vitals.maxHealth * .8f);
  }
  return boardStep(u, o.target);
}

// The nearest empty machine that somebody on foot could take, guns first.
UnitId Game::spareMachine(const Unit& u, float range) const {
  UnitId best = -1;
  float bd = range;
  for (auto& m : units) {
    if (!m.active || m.down || !m.empty() || m.gripped >= 0 || length(m.vel) > 2 || !mayBoard(u, *m.def) || !basicPower(m)) continue;
    const float d = distXZ(m.pos, u.pos);
    if (d < bd && std::fabs(m.pos.y - u.pos.y) < 3) { bd = d; best = m.id; }
  }
  return best;
}

// ------------------------------------------------------------------ driving

// Chooses where to point the wheel, as steerTo does for feet. True once there, or as near as it gets.
bool Game::driveTo(Unit& u, Vec3 goal, float closeEnough) {
  const float d = distXZ(u.pos, goal), speed = length(xz(u.vel)), half = u.def->length * .5f;
  if (d <= closeEnough + half * .6f) { u.path.clear(); u.wheel = {}; return true; }
  const bool moved = distXZ(goal, u.pathGoal) > std::max(1.5f, d * .15f);
  if ((u.path.empty() || moved || u.stuck > .6f) && --u.repathIn <= 0 && pathsThisTick_ < 6) {
    u.repathIn = 8 + int(rng.next() % 6);
    u.pathGoal = goal;
    u.pathAt = 0;
    u.stuck = 0;
    const float wide = std::clamp(u.def->beam * .5f + .25f, .5f, 3.4f);
    Vec3 from = u.pos;
    if (!world.nav.walkable(from, wide)) from = world.nav.nearestWalkable(from, wide, 6);
    if (!world.nav.findPath(from, goal, wide, u.path, 15000, 3)) u.path.clear();
    pathsThisTick_ += 1 + world.nav.visited() / 2000;
  }
  const float ahead = 2.5f + speed * .18f;
  while (u.pathAt < u.path.size() && distXZ(u.pos, u.path[u.pathAt]) < ahead && u.pathAt + 1 < u.path.size()) u.pathAt++;
  Vec3 next = goal;
  float left = d;
  bool last = true;
  if (u.pathAt < u.path.size()) {
    next = u.path[u.pathAt];
    last = u.pathAt + 1 == u.path.size();
    if (last && distXZ(u.pos, next) < 1 + half * .6f) { u.path.clear(); u.wheel = {}; return true; }
    left = distXZ(u.pos, next);
  }
  const Vec3 dir = normalize(Vec3{next.x - u.pos.x, 0, next.z - u.pos.z});
  float want = u.def->speed * vitals(u).speed;
  const float brake = u.def->accel * 1.6f;
  // Slow enough for the corner after this one, and to stop at the end.
  float corner = 0;
  if (!last) {
    const Vec3 then = normalize(Vec3{u.path[u.pathAt + 1].x - next.x, 0, u.path[u.pathAt + 1].z - next.z});
    corner = lerp(7, u.def->speed, clamp01(dot(dir, then) * 1.4f - .4f));
  }
  want = std::min(want, std::sqrt(corner * corner + 2 * brake * std::max(left - (last ? closeEnough * .5f + .4f : 1.f), 0.f)) + (last ? .6f : 0));
  u.wheel = dir * want;
  return false;
}

// One tick of wheels or tracks. It goes where it points, points only as fast as it can turn, and
// slides when asked for more than the tyres can give.
void Game::drive(Unit& u) {
  const UnitDef& d = *u.def;
  const Vec3 wish = std::exchange(u.wheel, Vec3{});
  const bool manned = (d.seats == 0 || !u.riders.empty()) && !u.down && !vitals(u).stunned && u.dazed <= 0;
  Vec3 nose = yawDir(u.yaw);
  float fwd = u.vel.x * nose.x + u.vel.z * nose.z;
  Vec3 slide = Vec3{u.vel.x, 0, u.vel.z} - nose * fwd;
  float turned = 0;
  if (!manned) fwd = approach(fwd, 0, (u.down ? 20.f : 4.f) * kTick);
  else {
    float want = length(wish);
    const float diff = want > .1f ? wrapAngle(dirYaw(wish) - u.yaw) : 0;
    u.reversing = std::max(0.f, u.reversing - kTick);
    if (d.drive == Drive::Wheels) {
      if (u.reversing <= 0 && want > .1f && std::fabs(diff) > 2.1f && fwd < 4 && fwd > -1) u.reversing = .7f;
      const bool back = u.reversing > 0;
      if (back) want = -std::min(7.f, d.speed * .4f);
      else want *= std::fabs(diff) > 1.2f ? .35f : std::fabs(diff) > .5f ? .7f : 1;   // lifts off for the bend
      fwd = approach(fwd, want, (want * fwd < 0 || std::fabs(want) < std::fabs(fwd) ? d.accel * 1.6f : d.accel) * kTick);
      const float rate = std::min(d.turn, std::fabs(fwd) / std::max(d.turnCircle, .5f)) * kTick;
      turned = std::clamp(back ? -diff : diff, -rate, rate) * (back ? -1.f : 1.f);
      if (back) turned = std::clamp(diff, -rate, rate);
    } else {
      const float rate = d.turn * kTick;
      turned = std::clamp(diff, -rate, rate);
      if (u.reversing > 0) want = -d.speed * .5f;
      else if (std::fabs(diff) > .6f) want = 0;
      fwd = approach(fwd, want, d.accel * (std::fabs(want) < std::fabs(fwd) ? 1.6f : 1.f) * kTick);
    }
    for (auto& c : units) if (c.active && c.clinging == u.id) { turned += .5f * kTick * std::sin(time * 5) * clamp01(std::fabs(fwd) / 8); break; }   // tries to throw them off
  }
  u.yaw = wrapAngle(u.yaw + turned);
  // The speed it had stays where it was going; the tyres bring it round.
  const Vec3 flat = nose * fwd + slide;
  nose = yawDir(u.yaw);
  fwd = dot(flat, nose);
  slide = flat - nose * fwd;
  const float skid = length(slide), caught = std::min(skid, d.grip * kTick);
  if (skid > 0) { slide = slide * ((skid - caught) / skid); fwd += caught * .6f * (fwd < 0 ? -1.f : 1.f) * (manned ? 1.f : 0.f); }
  if (manned) fwd = std::clamp(fwd, -d.speed * .5f, d.speed * 1.6f);
  const float wade = world.waterDepth(u.pos.x, u.pos.z);
  if (wade > .1f) fwd *= 1 - clamp01(wade / u.height) * 2.f * kTick;
  u.vel = nose * fwd + slide;
  const float speed = length(u.vel);
  if (speed < .05f) u.vel = {};
  else {
    if (speed > 1.5f) shoulder(u);
    Vec3 next = u.pos + Vec3{u.vel.x, 0, u.vel.z} * kTick;
    // The corners of whichever end is leading. The middle is never tested, so it cannot be shut in.
    const Vec3 side{nose.z, 0, -nose.x};
    const float end = (fwd < 0 ? -1.f : 1.f) * d.length * .5f, half = d.beam * .42f;
    for (float k : {0.f, -1.f, 1.f}) {
      const Vec3 p = next + nose * end + side * (half * k) + Vec3{0, std::min(u.scale.stepUp + .25f, u.height * .6f), 0};
      if (world.voxels.solid(p) || world.voxels.solid(p + Vec3{0, u.height * .4f, 0})) { if (!crash(u, p)) next = u.pos; break; }
    }
    // Nor does it climb what is too steep for it, or drive off the map.
    const float rise = world.floorHeight(next.x, u.pos.y, next.z, u.scale.stepUp) - u.pos.y;
    if (rise > u.scale.stepUp + .3f || !world.inBounds(next, 3)) { u.vel = u.vel * -.2f; u.stuck += .2f; next = u.pos; }
    if (distXZ(next, u.pos) < .3f * kTick && manned && length(wish) > 1) u.stuck += kTick;
    u.stridePhase += distXZ(next, u.pos) * (fwd < 0 ? -1.f : 1.f);   // how far the wheels have rolled, in metres
    u.pos.x = next.x;
    u.pos.z = next.z;
  }
  // Lies along the slope, and leans out of its turns.
  const Vec3 along = yawDir(u.yaw) * (d.length * .35f);
  const float front = world.floorHeight(u.pos.x + along.x, u.pos.y, u.pos.z + along.z, u.scale.stepUp), rear = world.floorHeight(u.pos.x - along.x, u.pos.y, u.pos.z - along.z, u.scale.stepUp);
  u.pitch = lerp(u.pitch, std::clamp(std::atan2(rear - front, d.length * .7f), -.5f, .5f), .3f);
  u.bank = lerp(u.bank, std::clamp(turned / kTick * fwd * (d.drive == Drive::Wheels ? .006f : .001f), -.14f, .14f), .2f);
}

// Meets a wall. What is hard enough stops it; the rest it goes through.
bool Game::crash(Unit& u, Vec3 at) {
  const float speed = length(u.vel), punch = speed * 1.3f * std::cbrt(u.scale.mass / 85) + u.scale.treadForce;
  const uint8_t m = world.voxels.solid(at) ? world.voxels.at(at) : world.voxels.at(at + Vec3{0, u.height * .4f, 0});
  const Vec3 dir = normalize(u.vel);
  if (punch > material(m).strength) {
    BlastResult r = world.carve(Vec3{at.x, u.pos.y + .1f, at.z} + dir * .3f, u.def->beam * .5f + .35f, u.height + .2f, punch);
    if (r.removed > 0) {
      const float slow = clamp01(material(m).strength / std::max(punch, 1.f));
      u.vel = u.vel * (1 - .25f * slow);
      if (u.scale.treadForce < material(m).strength) rules->worldDamage(u.combat, -1, speed * .12f);
      Fx f{Fx::WallBreak, at, u.vel, 1.2f}; f.unit = u.id;
      f.voxels = std::move(r.sample); f.count = r.removed;
      emit(std::move(f));
      noise(at, 24, u.id);
      return true;
    }
  }
  if (speed > 6) {
    emit({Fx::Impact, at, {}, 1.4f, rgb(0xd0c8b8)});
    rules->worldDamage(u.combat, -1, (speed - 6) * .7f);
    u.hitFlash = .6f;
    noise(at, 20, u.id);
  }
  u.vel = u.vel * -.18f;
  u.reversing = .6f;
  u.stuck += .35f;
  return false;
}

// Whoever is in front of it goes over the bonnet, and whatever is there goes flying.
void Game::shoulder(Unit& u) {
  const float speed = length(u.vel);
  const Vec3 dir = u.vel * (1 / speed), nose = yawDir(u.yaw), side{nose.z, 0, -nose.x};
  const float sign = dot(nose, dir) < 0 ? -1.f : 1.f;
  const Vec3 front = u.pos + nose * (sign * u.def->length * .5f);
  const float half = u.def->beam * .5f;
  auto touches = [&](Vec3 p, float r) {   // the leading end, as a box a stride deep
    const Vec3 d{p.x - front.x, 0, p.z - front.z};
    const float ahead = dot(d, nose) * sign;
    return std::fabs(dot(d, side)) < half + r && ahead > -u.def->length * .35f - r && ahead < r + speed * kTick + .1f;
  };
  for (size_t i = 0; i < world.props.size(); i++) {
    Prop& p = world.props[i];
    if (!p.alive) continue;
    const float dx = p.pos.x - front.x, dz = p.pos.z - front.z;
    if (dx * dx + dz * dz > 49 || std::fabs(p.pos.y - u.pos.y) > u.height) continue;
    const PropDef& d = propDef(p.type);
    if (!touches(p.pos, std::min(d.radius, .9f) * p.scale)) continue;
    const float kg = d.mass * p.scale * p.scale * p.scale;
    const bool car = p.type <= PropType::Pickup;
    if (car && u.scale.mass > kg * .5f) {
      if (u.scale.mass > kg * 10 && speed > 3) { propQueue_.push_back({i, u.id}); u.vel = u.vel * .9f; }   // flat
      else if (speed > kShove) {
        const float across = dot(p.pos - u.pos, side);
        knockProp(u, i, dir * (speed * .75f) + side * (across > 0 ? 2.5f : -2.5f), speed > kFling);
        u.vel = u.vel * (1 - .45f * std::min(kg / u.scale.mass, 1.5f));
        rules->worldDamage(u.combat, -1, speed * .25f);
        return;   // the list of props has changed
      } else { u.vel = u.vel * -.1f; u.stuck += .3f; }
    } else if (kg < 45 || speed * std::cbrt(u.scale.mass / 85) * 1.3f + u.scale.treadForce > d.hp * (d.rooted ? .45f : .3f)) {
      propQueue_.push_back({i, u.id});
      if (kg > 45) { u.vel = u.vel * (1 - .3f * std::min(kg / u.scale.mass, 1.f)); rules->worldDamage(u.combat, -1, speed * .05f); }
    } else { if (speed > 6) { emit({Fx::Impact, p.pos + Vec3{0, 1, 0}, {}, 1.4f, rgb(0xd0c8b8)}); rules->worldDamage(u.combat, -1, (speed - 6) * .6f); } u.vel = u.vel * -.15f; u.reversing = .6f; u.stuck += .3f; return; }
  }
  const Team side_ = u.def->seats > 0 && u.riders.empty() ? u.lastTeam : u.team;
  const int by = u.riders.empty() && u.lastDriver >= 0 ? u.lastDriver : u.id;
  for (auto& o : units) {
    if (!o.active || o.down || o.id == u.id || o.clinging >= 0 || o.gripped >= 0) continue;
    const float dx = o.pos.x - front.x, dz = o.pos.z - front.z, r = o.radius();
    if (dx * dx + dz * dz > (6 + r) * (6 + r) || o.pos.y > u.pos.y + u.height || o.pos.y + o.height < u.pos.y || !touches(o.pos, r)) continue;
    const float across = dot(o.pos - u.pos, side);
    const Vec3 out = side * (across > 0 ? 1.f : -1.f);
    if (!hostile(side_, o.team)) {   // friends and passers-by jump for it
      if (speed > 4 && o.move == Move::Ground && o.dazed <= 0 && !o.machine() && o.height < u.height * 2) { launch(o, out * 5.f + Vec3{0, 3.5f, 0}); o.hardThrown = false; }
      else if (o.machine() && o.scale.mass > u.scale.mass * .3f) { u.vel = u.vel * .4f; }
      continue;
    }
    if (speed < 3 || o.sinceHit < .35f) continue;
    o.lastHitBy = by;
    o.sinceHit = 0; o.hitFlash = 1;
    if (o.alert != Alert::Fighting && o.team != Team::Heroes) { o.alert = Alert::Fighting; o.lastSeen = u.pos; o.target = u.id; }
    rules->rush(u.combat, o.combat, u.vel);
    const float heavy = o.scale.mass / u.scale.mass;
    emit({Fx::Impact, o.chest(), dir, std::min(1 + speed * .05f, 2.5f), rgb(0xffe0a0)});
    if (speed > 12) shout(o.chest() + Vec3{0, 1.4f, 0}, heavy > .6f ? "KRUNCH!" : "WHAM!", rgb(0xffd060), 1.1f);
    if (heavy < .6f) launch(o, dir * (speed * .8f) + out * 2.f + Vec3{0, std::min(3 + speed * .25f, 9.f), 0});
    if (heavy > .3f) { u.vel = u.vel * std::max(1 - heavy * .6f, -.15f); rules->worldDamage(u.combat, o.combat, speed * std::min(heavy, 2.f) * .5f); if (heavy > 1.5f) u.reversing = .7f; }
  }
}

// Fights with what it has. Guns shoot, on the move if it has wheels; a plain car is its own weapon.
bool Game::driveAt(Unit& u, Unit& t, const PowerDef* gun) {
  const float d = distXZ(u.pos, t.pos);
  const Vec3 to = normalize(Vec3{t.pos.x - u.pos.x, 0, t.pos.z - u.pos.z}), nose = yawDir(u.yaw);
  if (gun) {
    const float r = reach(u, *gun, &t);
    const bool sight = gun->indirect || world.lineOfSight(u.chest() + Vec3{0, u.height * .3f, 0}, t.chest());
    const bool inRange = d <= r && d >= gun->minRange && sight;
    if (inRange) tryPower(u, *gun, t.chest(), t.id);
    if (u.held) { u.wheel = {}; return true; }
    if (!inRange && d >= gun->minRange) { driveTo(u, t.pos, sight ? r * .8f : 4); return true; }
    if (u.def->drive == Drive::Tracks) { if (d < gun->minRange) driveTo(u, u.pos - to * 10.f, 1); else u.wheel = to * .2f; return true; }   // keeps its front to them
    // Round and round them, firing.
    const float ring = std::clamp(r * .55f, 9.f, 18.f), turnWay = u.id % 2 ? 1.f : -1.f;
    const float a = dirYaw(to * -1.f) + turnWay * .8f;
    driveTo(u, t.pos + yawDir(a) * ring, 2);
    return true;
  }
  if (u.held) { u.wheel = {}; return true; }
  if (t.pos.y > u.pos.y + u.height + 2) { driveTo(u, t.pos, 8); return true; }   // it cannot fly
  // Run at them, carry on past, and come round for another.
  const float along = dot(nose, to);
  if (d < 10 && along < .6f && length(u.vel) > 5) { u.wheel = nose * (u.def->speed * .8f); return true; }
  if (d < 10 && along < .6f && u.reversing <= 0) { driveTo(u, u.pos + nose * 12.f, 2); return true; }
  const bool clear = d < 24 && world.nav.lineClear(u.pos, t.pos, std::min(u.def->beam * .5f, 1.2f));
  if (clear) { u.path.clear(); u.wheel = normalize(Vec3{t.pos.x + t.vel.x * .25f - u.pos.x, 0, t.pos.z + t.vel.z * .25f - u.pos.z}) * (u.def->speed * vitals(u).speed); return true; }
  driveTo(u, t.pos, 0);
  return true;
}

// ------------------------------------------------------------------ once a tick

void Game::tickMachines() {
  for (size_t i = 0; i < units.size(); i++) {
    Unit& u = units[i];
    if (u.active && u.clinging >= 0) {   // on the roof, holding on
      Unit* m = unit(u.clinging);
      if (!m || m->down || u.down) { u.clinging = -1; if (!u.down) launch(u, {0, 4, 0}); continue; }
      const Vec3 f = yawDir(m->yaw);
      u.pos = m->pos + f * (-m->def->length * .08f) + Vec3{f.z, 0, -f.x} * (m->radius() * .35f) + Vec3{0, m->height * .92f, 0};
      u.yaw = m->yaw;
      u.vel = m->vel;
      continue;
    }
    if (!u.active || !(u.machine() || u.drives())) continue;
    for (UnitId r : u.riders) {
      Unit& p = units[size_t(r)];
      p.prevPos = u.prevPos; p.pos = u.pos; p.prevYaw = u.prevYaw; p.yaw = u.yaw;
      p.vitals = rules->vitals(p.combat);
      p.sinceHit = u.sinceHit;
    }
    u.prevTurret = u.turret;
    if (u.drives()) {
      const Unit* t = unit(u.target);
      const float want = u.act != Act::None ? dirYaw(u.actTarget - u.pos) : t && !t->down ? dirYaw(t->pos - u.pos) : u.yaw;
      if (length(xz(u.vel)) > 0 || u.act != Act::None || t) u.turret = wrapAngle(u.turret + std::clamp(wrapAngle(want - u.turret), -6 * kTick, 6 * kTick));
    }
    if (u.down || u.gripped >= 0 || u.def->aquatic || u.move == Move::Air || u.move == Move::Thrown) continue;
    if (world.waterDepth(u.pos.x, u.pos.z) > u.height * .75f && (tickCount + u.id) % 15 == 0) {   // drowned engine
      if (!u.riders.empty()) everyoneOut(u);
      rules->worldDamage(u.combat, -1, u.vitals.maxHealth * .2f);
    }
  }
}

}  // namespace neo
