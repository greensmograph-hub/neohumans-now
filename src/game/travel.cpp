// Crossing the city in style. Who has which style is data (travel.h); this is how each one moves.
//
// steerTo() calls startTrip() for anyone with far to go, so every order, chase and AI decision gets
// it for free. While the trip lasts Unit::move is Move::Travel, and steerTo only refreshes the goal.
// When nobody refreshes it (the order ended, the unit was stunned) the trip comes down by itself.
// A trip that cannot go on ends the same way, and the body walks. What speed does to the street is
// wake.cpp's business; it follows from really moving the body here.
#include "game/game.h"

namespace neo {
namespace {
Vec3 flat(Vec3 v) { return {v.x, 0, v.z}; }
constexpr float kLineReel = 22;     // m/s
constexpr int kMaxBounds = 6;       // leaps between two lines before a swinger gives up and runs

// Turns the level part of vel towards want, by at most step.
void push(Unit& u, Vec3 want, float step) {
  Vec3 d = want - flat(u.vel);
  const float l = length(d);
  if (l > step) d = d * (step / l);
  u.vel += d;
}
}  // namespace

// ---------------------------------------------------------------- setting off and arriving
bool Game::startTrip(Unit& u, Vec3 goal, float closeEnough, bool anyDistance) {
  if (u.def->travel.empty() || u.travelRest > 0 || u.crouched || u.down || u.dazed > 0 || u.pending || u.barge > 0) return false;
  if ((u.move != Move::Ground && u.move != Move::Air && u.move != Move::Water) || u.def->aquatic || u.diving || vitals(u).speed < .05f) return false;
  const float d = distXZ(u.pos, goal) - closeEnough;
  const bool indoors = u.scale.usesPaths && roofed(u, u.pos);
  bool tried = false;
  for (size_t i = 0; i < u.def->travel.size(); i++) {
    const TravelStyle& s = u.def->travel[i];
    if (d < (anyDistance ? 3.f : s.minTrip * std::max(u.scale.span, .3f))) continue;
    tried = true;
    u.trip = {};
    u.trip.style = int(i);
    u.trip.goal = u.trip.aim = goal;
    u.trip.to.y = -1e9f;
    u.trip.closeEnough = closeEnough;
    u.trip.wanted = true;
    u.trip.heading = dirYaw(goal - u.pos);
    u.trip.speed = length(flat(u.vel));
    if (u.team == Team::Heroes && formation == Formation::Grounded && (s.motion == Motion::Jet || s.motion == Motion::Hover || s.motion == Motion::Surf)) continue;
    if (u.move == Move::Air && s.motion != Motion::Jet && s.motion != Motion::Hover) continue;
    if (u.move == Move::Water && (s.motion == Motion::Flip || s.motion == Motion::Sprint || s.motion == Motion::Burrow || s.motion == Motion::Roll)) continue;   // nothing to push off
    if (indoors && s.motion != Motion::Sprint && s.motion != Motion::Teleport && s.motion != Motion::Roll && s.motion != Motion::Burrow) continue;   // walk out first
    if (u.holding >= 0 && (s.motion == Motion::Swing || s.motion == Motion::Flip)) continue;   // no free hand
    if (s.motion == Motion::Leap && !planLeap(u, s)) continue;
    if (s.motion == Motion::Swing && !findAnchor(u, s, u.pos + Vec3{0, u.height * .9f + 3 * u.scale.span, 0})) continue;
    if (s.motion == Motion::Jet && !s.rule.empty() && rules->fuel(u.combat) < .35f) continue;
    if (!s.rule.empty() && !rules->startTravel(u.combat, s.rule)) continue;
    u.path.clear();
    setMove(u, Move::Travel);
    if (!s.start.empty()) emit({Fx::Show, u.pos, {}, std::max(u.scale.ratio, .3f), s.color, s.start, u.id});
    emit({Fx::Dashed, u.pos, {}, u.scale.ratio, s.color, {}, u.id});
    return true;
  }
  u.trip = {};
  if (tried) u.travelRest = .5f;
  return false;
}

// Called by setMove whenever a body stops travelling, whatever the reason.
void Game::closeTrip(Unit& u, bool cutShort) {
  const std::string& rule = u.def->travel[size_t(u.trip.style)].rule;
  if (!rule.empty()) rules->endTravel(u.combat, cutShort);
  u.trip = {};
}

void Game::endTrip(Unit& u, float rest) {
  u.travelRest = std::max(u.travelRest, rest);
  const TravelStyle& s = u.def->travel[size_t(u.trip.style)];
  if (!s.land.empty() && (s.motion == Motion::Surf || s.motion == Motion::Sprint || s.motion == Motion::Jet)) emit({Fx::Show, u.pos, {}, std::max(u.scale.ratio, .3f), s.color, s.land, u.id});
  const float floor = world.floorHeight(u.pos.x, u.pos.y, u.pos.z, u.scale.stepUp);
  if (u.def->flies && !(u.team == Team::Heroes && formation == Formation::Grounded)) { u.pathGoal = u.trip.goal; setMove(u, Move::Air); return; }
  if (u.pos.y > floor + u.scale.stepUp) {   // drop the last bit
    const float v = length(flat(u.vel));
    if (v > 6) u.vel = {u.vel.x * 6 / v, u.vel.y, u.vel.z * 6 / v};
    u.hardThrown = false;
    setMove(u, Move::Thrown);
    return;
  }
  u.pos.y = floor;
  u.vel.y = 0;
  const float v = length(u.vel), most = u.def->speed;
  if (v > most) u.vel = u.vel * (most / v);
  setMove(u, Move::Ground);
}

void Game::moveTravel(Unit& u) {
  if (u.down) { launch(u, u.vel); return; }
  Trip& t = u.trip;
  const TravelStyle& s = u.def->travel[size_t(t.style)];
  t.phaseTime += kTick;
  t.prevSpin = t.spin;
  t.ending = !std::exchange(t.wanted, false);
  // No nearer for three seconds means this way is not working.
  const Vec3 aimed = t.aim;
  takeAim(u, s.motion == Motion::Leap ? s.range * u.scale.span * .8f : s.motion == Motion::Swing ? 14 * u.scale.span : s.motion == Motion::Flip ? 5 * u.scale.span : s.motion == Motion::Burrow ? 1.5f : 1e9f);
  if (distXZ(aimed, t.aim) > 3) t.best = 1e9f;
  const float d = distXZ(u.pos, t.aim);
  t.best += kTick;
  if (d < t.best - .3f * u.scale.span) { t.best = d; t.stall = 0; }
  else if ((t.stall += kTick) > 3 && !t.ending) { endTrip(u, 4); return; }
  switch (s.motion) {
    case Motion::Leap: travelLeap(u, s); break;
    case Motion::Flip: travelFlip(u, s); break;
    case Motion::Swing: travelSwing(u, s); break;
    case Motion::Surf: travelSurf(u, s); break;
    case Motion::Teleport: travelTeleport(u, s); break;
    case Motion::Sprint: travelSprint(u, s); break;
    case Motion::Jet: travelJet(u, s); break;
    case Motion::Hover: travelHover(u, s); break;
    case Motion::Burrow: travelBurrow(u, s); break;
    case Motion::Roll: travelRoll(u, s); break;
  }
  if (u.move == Move::Travel) u.trip.airborne = u.pos.y > world.floorHeight(u.pos.x, u.pos.y, u.pos.z) + .4f * u.scale.span;
}

// ---------------------------------------------------------------- finding the way
float Game::topAt(Vec3 p) const { return std::max({world.groundHeight(p.x, p.z), world.voxels.topBelow(p.x, 63, p.z), world.openHeight(p.x, p.z)}); }

bool Game::roofed(const Unit& u, Vec3 p) const { return world.voxels.topBelow(p.x, 63, p.z) > p.y + u.height; }

bool Game::dryLine(const Unit& u, Vec3 a, Vec3 b, float swimmable) const {
  const float d = distXZ(a, b);
  float wet = 0;
  for (float x = 0; x < d; x += 2) {
    const Vec3 p = lerp(a, b, x / d);
    if (world.waterDepth(p.x, p.z) > u.height * .6f) { if ((wet += 2) > swimmable) return false; }
    else wet = 0;
  }
  return true;
}

// Straight for the goal, unless there is more water on the way than this style can clear. Then the
// walking route knows where the bridge is, and the furthest point of it in reach is the next aim.
void Game::takeAim(Unit& u, float swimmable) {
  Trip& t = u.trip;
  if (--t.aimIn > 0) { if (t.route.empty()) t.aim = t.goal; return; }
  t.aimIn = 8;
  if (u.def->travel[size_t(t.style)].motion == Motion::Swing && u.scale.usesPaths && followStreets(u)) return;
  if (swimmable > 1e8f || u.def->travel[size_t(t.style)].motion == Motion::Sprint) { if (t.route.empty()) t.aim = t.goal; return; }
  if (dryLine(u, u.pos, t.goal, swimmable)) { t.route.clear(); t.aim = t.goal; return; }
  if (t.route.empty() && pathsThisTick_ < 6) { findRoute(u, t.goal, t.route); }
  t.aim = t.goal;
  for (size_t i = t.route.size(); i-- > 0;) if (dryLine(u, u.pos, t.route[i], swimmable)) { if (distXZ(u.pos, t.route[i]) > 2) t.aim = t.route[i]; break; }
}

// Lines need walls on both sides, so a swinger goes by the streets and not over the roofs: aim a
// good way along the walking route from the nearest point on it.
bool Game::followStreets(Unit& u) {
  Trip& t = u.trip;
  if (distXZ(t.to, t.goal) > 2 || t.to.y < -1e8f) {
    if (pathsThisTick_ >= 6) return false;
    t.to = t.goal;
    if (!findRoute(u, t.goal, t.route)) t.route.clear();
    else t.route.insert(t.route.begin(), u.pos);
  }
  if (t.route.size() < 2) return false;
  float best = 1e9f, along = 0;
  size_t leg = 0;
  for (size_t i = 0; i + 1 < t.route.size(); i++) {
    const Vec3 a = flat(t.route[i]), d = flat(t.route[i + 1]) - a;
    const float k = clamp01(dot(flat(u.pos) - a, d) / std::max(dot(d, d), 1e-4f)), off = distXZ(u.pos, a + d * k);
    if (off <= best) { best = off; leg = i; along = k * length(d); }
  }
  if (best > 30) { t.to.y = -1e9f; return false; }   // knocked far off: ask again next time
  // As far along as it can see from street level, so that corners are turned and not cut.
  const float eye = std::min(u.pos.y, world.groundHeight(u.pos.x, u.pos.z) + 5 * u.scale.span) + u.height * .5f;
  const Vec3 from{u.pos.x, eye, u.pos.z};
  for (float look : {18.f, 12.f, 7.f}) {
    float ahead = look * u.scale.span + along;
    Vec3 p = t.goal;
    for (size_t i = leg; i + 1 < t.route.size(); i++) {
      const float l = distXZ(t.route[i], t.route[i + 1]);
      if (ahead < l) { p = lerp(t.route[i], t.route[i + 1], ahead / l); break; }
      ahead -= l;
    }
    t.aim = p;
    const Vec3 d = flat(p - u.pos);
    if (const float l = length(d); l < 1 || !world.voxels.raycast(from, d * (1 / l), l).hit) break;
  }
  return true;
}

// Leans a heading away from tall buildings when there is a lower way past. Anything up to easy is no bother.
Vec3 Game::weave(const Unit& u, Vec3 dir, float look, float easy) const {
  const float yaw = dirYaw(dir);
  float best = 1e9f;
  Vec3 out = dir;
  for (float a : {0.f, .35f, -.35f, .7f, -.7f}) {
    const Vec3 to = yawDir(yaw + a);
    float top = 0;
    for (float k : {.3f, .6f, 1.f}) top = std::max(top, topAt(u.pos + to * (look * k)) - u.pos.y);
    const float cost = std::max(0.f, top - easy) + std::fabs(a) * 6;
    if (cost < best) { best = cost; out = to; }
  }
  return out;
}

// ---------------------------------------------------------------- moving through the air
int Game::fly(Unit& u) {
  int touch = Clear;
  const float len = length(u.vel) * kTick;
  const int n = std::max(1, int(len / std::max(.3f, u.radius() * .8f)));
  const float h = kTick / float(n);
  for (int i = 0; i < n; i++) {
    Vec3 next = u.pos + u.vel * h;
    if (u.scale.usesPaths) {
      const Vec3 ahead = normalize(flat(u.vel)) * u.radius(), mid = next + Vec3{0, u.height * .5f, 0};
      // An open door or window is still a building: over it, not in.
      if (world.voxels.solid(mid) || world.voxels.solid(mid + ahead) || (roofed(u, next + ahead) && !roofed(u, u.pos))) { touch |= Wall; next.x = u.pos.x; next.z = u.pos.z; }
      else if (u.vel.y > 0 && world.voxels.solid(next + Vec3{0, u.height, 0})) { u.vel.y = 0; next.y = u.pos.y; }
      else if (world.voxels.solid(next + ahead + Vec3{0, u.height * .1f, 0})) next.y += std::min(.25f, u.height * .3f);   // over the lip
    }
    const float floor = world.floorHeight(next.x, std::max(next.y, u.pos.y), next.z, .3f);
    if (next.y <= floor && u.vel.y <= 0) { next.y = floor; u.pos = next; return touch | Floor; }
    u.pos = next;
    if (next.y < world.waterSurface(next.x, next.z) - u.height * .3f && world.waterDepth(next.x, next.z) > u.height * .6f) return touch | Wet;
    if (touch) break;
  }
  if (!u.scale.usesPaths) treadThrough(u);
  return touch;
}

// Free fall, steered to come down on the goal when it is near.
void Game::fallTowards(Unit& u, const TravelStyle& s) {
  Trip& t = u.trip;
  u.vel.y -= kGravity * kTick;
  const Vec3 to = flat(t.aim - u.pos);
  const float above = std::max(0.f, u.pos.y - world.floorHeight(u.pos.x, u.pos.y, u.pos.z));
  const float left = (u.vel.y + std::sqrt(u.vel.y * u.vel.y + 2 * kGravity * above)) / kGravity;
  float want = s.speed * u.scale.pace * std::clamp(vitals(u).speed, .25f, 1.f) * .8f;
  if (t.ending) want = std::min(want, length(flat(u.vel)));
  else if (t.aim.x == t.goal.x && t.aim.z == t.goal.z) want = std::min(want, length(to) / std::max(left, .12f));
  push(u, normalize(to) * want, s.accel * u.scale.pace * kTick);
  if (length(flat(u.vel)) > 2) t.heading = dirYaw(u.vel);
  if (u.act == Act::None) faceTowards(u, u.pos + yawDir(t.heading), 2);
  t.spin += t.spinRate * kTick;
}

// Straight up the face of a building and over the edge.
void Game::climbWall(Unit& u, const TravelStyle& s) {
  Trip& t = u.trip;
  const Vec3 dir = yawDir(t.heading), face = u.pos + dir * (u.radius() + .35f);
  const bool wall = world.voxels.topBelow(face.x, 63, face.z) > u.pos.y + u.height * .05f;   // windows and all
  if (distXZ(u.pos, t.goal) < t.closeEnough + 2.5f) { endTrip(u, 0); return; }
  if (wall && t.phaseTime > 5) { endTrip(u, 3); return; }
  if (world.voxels.solid(u.pos + Vec3{0, u.height + .3f, 0})) { const Vec3 out = u.pos - dir * .3f; if (world.voxels.solid(out + Vec3{0, u.height * .5f, 0})) { endTrip(u, 3); return; } u.pos = out; u.yaw = t.heading; return; }   // out round an awning
  u.yaw = t.heading;
  u.vel = {0, 15 * u.scale.pace, 0};
  u.stridePhase += u.vel.y * kTick / u.scale.stride;
  if (wall) { u.pos += u.vel * kTick; return; }
  u.vel = dir * std::max(9.f, s.speed * .55f) * u.scale.pace + Vec3{0, 6 * u.scale.pace, 0};
  t.phase = Trip::Airborne;
  t.phaseTime = 0;
  t.spin = t.prevSpin = 0;
  t.spinRate = kTau / .6f;
}

// A landing, by the same measure as wake.cpp: a person leaves a ring of dust, a giant leaves a crater.
void Game::touchDown(Unit& u, const TravelStyle& s, float speed) {
  const float wind = u.scale.ratio * speed * speed / 625;
  emit({Fx::Ring, u.pos, {}, 2.2f * u.scale.ratio, s.color});
  if (wind > .4f) emit({Fx::Impact, u.pos, {}, std::max(u.scale.ratio, .4f) * 1.5f, rgb(0xb0a890)});
  if (!s.land.empty()) emit({Fx::Show, u.pos, {}, std::max(u.scale.ratio, .3f), s.color, s.land, u.id});
  if (wind < 2) return;
  const float radius = std::min(u.radius() + 1.2f * std::sqrt(wind * u.scale.ratio), 15.f), force = std::min(wind * 5, 140.f);
  BlastResult r = world.blast(u.pos + Vec3{0, .3f, 0}, radius, force);
  if (r.removed) { Fx f{Fx::WallBreak, u.pos, {}, radius * .5f}; f.unit = u.id; f.voxels = std::move(r.sample); f.count = r.removed; emit(std::move(f)); }
  if (u.scale.shake > 0) emit({Fx::Footfall, u.pos, {}, u.scale.ratio * 1.5f, {}, {}, u.id});
  for (auto& o : units) {
    if (!o.active || o.down || o.id == u.id || !hostile(u.team, o.team)) continue;
    const float l = length(o.pos - u.pos) - o.radius();
    if (l > radius) continue;
    const float k = 1 - .6f * std::max(l, 0.f) / radius;
    o.lastHitBy = u.id;
    rules->worldDamage(o.combat, u.combat, std::min(4 + wind * 1.5f, 70.f) * k);
    const float v = std::min(5 + wind * .5f, 26.f) * k * o.scale.knockScale;
    if (v > 4) launch(o, normalize(flat(o.pos - u.pos) + Vec3{.01f, 0, 0}) * v + Vec3{0, v * .5f, 0});
  }
  noise(u.pos, radius * 4 + 8, u.id);
}

// ---------------------------------------------------------------- leaping
bool Game::planLeap(Unit& u, const TravelStyle& s) {
  Trip& t = u.trip;
  const Vec3 dir = normalize(flat(t.aim - u.pos));
  const float left = std::max(0.f, distXZ(u.pos, t.aim) - (t.aim.x == t.goal.x && t.aim.z == t.goal.z ? t.closeEnough * .8f : 0)), most = s.range * u.scale.span;
  if (left < .5f) return false;
  const float d = left <= most ? left : left < most * 1.4f ? left * .5f : most;
  bool found = false;
  for (float k : {1.f, .8f, .6f, 1.2f, .4f}) {
    if (d * k > left + .1f || d * k > most * 1.2f) continue;
    Vec3 p = u.pos + dir * (d * k);
    if (!world.inBounds(p) || world.waterDepth(p.x, p.z) > u.height * .5f) continue;
    p.y = u.scale.usesPaths ? topAt(p) : world.groundHeight(p.x, p.z);   // giants come down through roofs
    if (world.waterDepth(p.x, p.z) > 0) p.y = world.groundHeight(p.x, p.z);
    t.to = p;
    found = true;
    break;
  }
  if (!found) return false;
  t.from = u.pos;
  const float go = distXZ(t.from, t.to);
  t.arc = s.height * .1f * go + u.scale.span;
  if (u.scale.usesPaths) for (float q = .1f; q < .95f; q += .1f) {   // high enough to clear what is between
    const Vec3 p = lerp(t.from, t.to, q);
    t.arc = std::max(t.arc, (topAt(p) + .8f - p.y) / (4 * q * (1 - q)));
  }
  t.arc = std::min(t.arc, 60.f);
  t.length = std::max(go / (s.speed * u.scale.pace) + .18f, std::sqrt(8 * t.arc / 75));   // heavy bodies hang longer because they go higher
  t.heading = dirYaw(dir);
  return true;
}

void Game::travelLeap(Unit& u, const TravelStyle& s) {
  Trip& t = u.trip;
  const float gather = .07f * std::max(1.f, u.scale.span);
  if (t.phase == Trip::Ready || t.phase == Trip::Landing) {
    u.vel = {};
    if (t.phaseTime < gather) return;
    if (t.phase == Trip::Landing) {
      if (t.ending || distXZ(u.pos, t.goal) <= t.closeEnough + 1.5f) { endTrip(u, 0); return; }
      if (!planLeap(u, s)) { endTrip(u, 2.5f); return; }
    } else t.from = u.pos;
    t.phase = Trip::Airborne;
    t.phaseTime = 0;
    touchDown(u, s, 10);   // pushing off
  }
  const float q = std::min((t.phaseTime + kTick) / t.length, 1.f);
  Vec3 p = lerp(t.from, t.to, q);
  p.y += t.arc * 4 * q * (1 - q);
  u.vel = (p - u.pos) * (1 / kTick);
  u.pos = p;
  u.yaw = t.heading;
  if (!u.scale.usesPaths) { const Vec3 v = u.vel; treadThrough(u); u.vel = v; }
  if (q < 1) return;
  u.pos.y = world.floorHeight(u.pos.x, u.pos.y + .3f, u.pos.z, u.scale.stepUp);
  touchDown(u, s, length(u.vel));
  t.phase = Trip::Landing;
  t.phaseTime = 0;
}

// ---------------------------------------------------------------- flipping: free running
void Game::travelFlip(Unit& u, const TravelStyle& s) {
  Trip& t = u.trip;
  const float top = s.speed * u.scale.pace * std::clamp(vitals(u).speed, .25f, 1.f), reachUp = s.height * u.scale.span;
  const float left = distXZ(u.pos, t.goal) - t.closeEnough;
  auto spring = [&](float up, int turns) {
    t.phase = Trip::Airborne; t.phaseTime = 0;
    u.vel.y = up;
    t.spin = t.prevSpin = 0;
    t.spinRate = float(turns) * kTau / std::max(2 * up / kGravity, .25f);
  };
  if (t.phase == Trip::OnWall) { climbWall(u, s); return; }
  if (t.phase == Trip::Airborne) {
    fallTowards(u, s);
    const int touch = fly(u);
    if (touch & Wet) { endTrip(u, 2); return; }
    if (touch & Floor) {
      touchDown(u, s, -u.vel.y);
      u.vel.y = 0; t.phase = Trip::Running; t.phaseTime = 0; t.spin = t.prevSpin = 0;
      if (t.ending || left < 2) endTrip(u, 0);
    } else if (touch & Wall) { t.phase = Trip::OnWall; t.phaseTime = 0; t.spin = t.prevSpin = 0; }
    return;
  }
  // On its feet.
  t.phase = Trip::Running;
  if (t.ending || left < 1) { endTrip(u, 0); return; }
  // Flipping is what a swinger does where there is nothing to hang from. Back on the line when there is.
  if (t.style > 0 && u.def->travel[size_t(t.style) - 1].motion == Motion::Swing && (tickCount + u.id) % 6 == 0) {
    const TravelStyle& line = u.def->travel[size_t(t.style) - 1];
    if (left > line.minTrip * u.scale.span) {
      const Trip kept = t;
      const bool can = findAnchor(u, line, u.pos + Vec3{0, u.height * .9f + 3 * u.scale.span, 0});
      t = kept;
      if (can) { endTrip(u, 0); return; }
    }
  }
  const Vec3 dir = u.scale.usesPaths ? weave(u, normalize(flat(t.aim - u.pos)), std::min(12 * u.scale.span, left + 1), 11 * u.scale.span) : normalize(flat(t.aim - u.pos));
  push(u, dir * std::min(top, left * 5 + 3), s.accel * u.scale.pace * kTick);
  u.vel.y = 0;
  t.heading = dirYaw(u.vel);
  if (u.act == Act::None) faceTowards(u, u.pos + u.vel, 2);
  const float v = length(u.vel), look = v * .14f + u.radius() + .3f;
  const Vec3 on = normalize(u.vel), ahead = u.pos + on * look;
  // How high is whatever is in the way?
  float over = 0;
  if (u.scale.usesPaths) {
    if (const float h = world.voxels.topBelow(ahead.x, 63, ahead.z) - u.pos.y; h > u.scale.stepUp) over = h;
    for (auto& p : world.props) {
      const PropDef& d = propDef(p.type);
      if (!p.alive || !d.blocks || distXZ(p.pos, ahead) > d.radius + u.radius() + .2f || std::fabs(p.pos.y - u.pos.y) > 2) continue;
      if (d.height < 3) over = std::max(over, d.height);
      else { const Vec3 side{on.z, 0, -on.x}; u.vel += side * ((dot(p.pos - u.pos, side) > 0 ? -1.f : 1.f) * v * .35f); }   // round a tree
    }
  }
  const float floor = world.floorHeight(u.pos.x + u.vel.x * kTick, u.pos.y, u.pos.z + u.vel.z * kTick, u.scale.stepUp);
  const float vault = 2.6f * u.scale.span;
  if (over > vault) { if (over > reachUp) { endTrip(u, 2.5f); return; } if (roofed(u, u.pos + on * (u.radius() + .7f))) { t.heading = dirYaw(on); t.phase = Trip::OnWall; t.phaseTime = 0; return; } }
  else if (over > 0) { spring(std::sqrt(2 * kGravity * (over + .7f)), 1); return; }
  if (u.pos.y - floor > u.scale.stepUp + .2f) {   // off an edge
    const float drop = u.pos.y - floor, up = 5 * u.scale.pace;
    spring(up, 1);
    t.spinRate = kTau * float(std::max(1, int(std::sqrt(drop) * .5f))) / ((up + std::sqrt(up * up + 2 * kGravity * drop)) / kGravity);
    return;
  }
  if (t.phaseTime > 1.1f && left > 8 * u.scale.span) { spring(7.5f * u.scale.pace, 1); return; }   // because they can
  takeStride(u, v * kTick);
  u.pos.x += u.vel.x * kTick; u.pos.z += u.vel.z * kTick;
  u.pos.y = floor;
  if (!u.scale.usesPaths) treadThrough(u);
  if (world.waterDepth(u.pos.x, u.pos.z) > u.height * .6f) endTrip(u, 2);
}

// ---------------------------------------------------------------- swinging
// Looks for the best thing to hang from: high, ahead, to the other side than last time, and strong
// enough. What a line must bear grows with the body. If nothing is strong enough a heavy body uses
// what there is, and it will come away.
bool Game::findAnchor(Unit& u, const TravelStyle& s, Vec3 hand) {
  Trip& t = u.trip;
  const float most = s.range * std::max(u.scale.span, .5f), load = 10 * std::cbrt(u.scale.mass / 85), yaw = dirYaw(t.aim - u.pos);
  float best = 0;
  auto offer = [&](Vec3 p, bool weak, int prop, bool left) {
    const float up = p.y - hand.y, along = dot(flat(p - hand), yawDir(yaw)), len = length(p - hand);
    if (up < 2.5f * u.scale.span || len > most || along < 0) return;
    const float score = 20 + std::min(up, 14.f) + std::min(along, 14.f) * .7f - (weak ? 16.f : 0.f) - (left == t.leftHand ? 2.f : 0.f) - len * .15f;
    if (score <= best) return;
    best = score;
    t.anchor = p; t.anchorProp = prop; t.tearing = weak; t.line = len;
  };
  for (float a : {.3f, .65f, 1.0f, 1.35f}) for (float side : {-1.f, 1.f}) for (float pitch : {.45f, .8f, 1.1f}) {
    const Vec3 d = yawDir(yaw + a * side) * std::cos(pitch) + Vec3{0, std::sin(pitch), 0};
    const RayHit h = world.voxels.raycast(hand, d, most);
    if (!h.hit) continue;
    // The line bites a little way in, past glass and plaster.
    Vec3 at = h.pos + d * .1f;
    float strong = material(h.mat).strength;
    for (float in : {.35f, .6f}) { const Vec3 q = h.pos + d * in; if (const float k = material(world.voxels.at(q)).strength; k > strong) { strong = k; at = q; } }
    if (world.voxels.solid(at)) offer(at, strong < load, -1, side > 0);
  }
  for (size_t i = 0; i < world.props.size(); i++) {
    const Prop& p = world.props[i];
    const PropDef& d = propDef(p.type);
    if (!p.alive || d.height < 4 || distXZ(p.pos, hand) > most) continue;
    offer(p.pos + Vec3{0, d.height * p.scale * .92f, 0}, d.mass < u.scale.mass, int(i), dot(p.pos - hand, Vec3{std::cos(yaw), 0, -std::sin(yaw)}) > 0);
  }
  return best > 0;
}

void Game::travelSwing(Unit& u, const TravelStyle& s) {
  Trip& t = u.trip;
  // Meeting a wall: kick off it and on down the street. Only when that keeps failing is it climbed.
  const Vec3 before = u.vel;
  auto meetWall = [&] {
    t.spin = t.prevSpin = t.spinRate = 0;
    t.phaseTime = 0;
    if (t.route.size() < 2 || ++t.kicks > 3) { t.kicks = 0; t.phase = Trip::OnWall; return; }
    const Vec3 in = normalize(flat(before)), to = normalize(flat(t.aim - u.pos));
    const float most = s.speed * u.scale.pace;
    // Whichever way off the wall is open and nearest to the way it wants to go.
    Vec3 out = in * -1.f;
    float best = -9;
    for (int i = 0; i < 8; i++) {
      const Vec3 d = yawDir(dirYaw(to) + float(i) * kTau / 8);
      if (world.voxels.raycast(u.pos + Vec3{0, u.height * .5f, 0}, d, 3.5f * u.scale.span + u.radius()).hit) continue;
      if (const float k = dot(d, to) - .3f * std::max(0.f, dot(d, in)); k > best) { best = k; out = d; }
    }
    u.vel = out * (most * .65f) + Vec3{0, 7.5f * u.scale.pace, 0};
    t.heading = dirYaw(out);
    t.phase = Trip::Airborne;
    t.spinRate = kTau / .6f;
    emit({Fx::Impact, u.chest() + in * u.radius(), in * -1.f, std::max(u.scale.ratio, .4f) * .6f, rgb(0xc8c0b0)});
  };
  const float top = s.speed * u.scale.pace * std::clamp(vitals(u).speed, .25f, 1.f), hop = 12 * u.scale.pace, left = distXZ(u.pos, t.goal);
  const bool near = t.ending || left < std::max(t.closeEnough + 2, 9 * u.scale.span);
  auto loose = [&](float up) { t.phase = Trip::Airborne; t.phaseTime = 0; u.vel.y += up; };
  if (t.phase == Trip::Ready) {
    u.vel = normalize(flat(t.aim - u.pos)) * std::max(t.speed, top * .5f);
    loose(hop);
  }
  if (t.phase == Trip::OnWall) { climbWall(u, s); if (u.move == Move::Travel) t.bounds = 0; return; }
  if (t.phase == Trip::OnLine) {
    const bool holds = t.anchorProp >= 0 ? world.props[size_t(t.anchorProp)].alive : world.voxels.solid(t.anchor);
    if (!holds) {   // somebody shot the wall out from under the line
      emit({Fx::Note, u.chest() + Vec3{0, u.height, 0}, {}, 1, rgb(0xffe080), "LINE LOST", u.id});
      loose(0);
      t.phaseTime = -.25f;
    } else if (t.tearing && t.phaseTime > .4f) {   // too heavy: the wall comes with it
      if (t.anchorProp >= 0) damageProp(size_t(t.anchorProp), 1e9f, u.id);
      else {
        const float r = .5f + u.radius() * .8f;
        BlastResult b = world.gust(t.anchor, r, 20 * std::cbrt(u.scale.mass / 85));
        Fx f{Fx::WallBreak, t.anchor, normalize(u.pos - t.anchor) * 12, r}; f.unit = u.id;
        f.voxels = std::move(b.sample); f.count = b.removed;
        emit(std::move(f));
        noise(t.anchor, 30, u.id);
      }
      loose(0);
    }
  }
  if (t.phase == Trip::OnLine) {
    const float grip = u.height * .9f;
    const Vec3 dir = weave(u, normalize(flat(t.aim - u.pos)), 14 * u.scale.span);
    u.vel.y -= kGravity * kTick;
    if (dot(u.vel, dir) < top) u.vel += dir * (s.accel * u.scale.pace * kTick);
    if (const float v = length(flat(u.vel)); v > 1) {   // it steers with its body, round the corner instead of round the anchor
      const float yaw = dirYaw(u.vel), to = yaw + std::clamp(wrapAngle(dirYaw(dir) - yaw), -3 * kTick, 3 * kTick);
      const Vec3 h = yawDir(to) * v;
      u.vel = {h.x, u.vel.y, h.z};
    }
    // Reel in until the bottom of the arc clears the street.
    const float low = world.floorHeight(u.pos.x, u.pos.y, u.pos.z) + grip + .9f * u.scale.span;
    t.line = approach(t.line, std::clamp(t.anchor.y - low, 2 * u.scale.span, t.line), kLineReel * u.scale.pace * kTick);
    const Vec3 r = u.pos + Vec3{0, grip, 0} + u.vel * kTick - t.anchor;
    if (const float l = length(r); l > t.line) {
      const Vec3 n = r * (1 / l);
      const float had = length(u.vel), out = dot(u.vel, n);
      if (out > 0) {  // the line turns the speed rather than eating it
        u.vel -= n * out;
        if (const float now = length(u.vel); now > 1) u.vel *= std::min(had * .985f / now, 1.6f);
      }
      u.vel -= n * std::min((l - t.line) * 9, 20.f * u.scale.pace);
    }
    if (const float v = length(u.vel), most = top * 1.25f; v > most) u.vel *= most / v;
    const Vec3 hand = u.pos + Vec3{0, grip, 0};
    const float past = dot(flat(hand - t.anchor), dir);
    const int touch = fly(u);
    if (length(flat(u.vel)) > 2) t.heading = dirYaw(u.vel);
    if (u.act == Act::None) faceTowards(u, u.pos + yawDir(t.heading), 2);
    if (touch & Wall) meetWall();
    else if (touch & Floor) {
      const float v = length(u.vel), h = length(flat(u.vel)), up = hop * .7f;
      const float keep = std::sqrt(std::max(v * v * .85f * .85f - up * up, 0.f));
      if (h > .5f && keep > h) u.vel = flat(u.vel) * (keep / h) + Vec3{0, up, 0};
      else u.vel.y = up;
      loose(0);
    }
    else if (near || (t.phaseTime > .35f && (dot(u.vel, dir) < .25f * length(u.vel) || hand.y > t.anchor.y - .25f * t.line)) || (past > t.line * .5f && u.vel.y > 0) || (u.vel.y > 0 && length(u.vel) < 7 * u.scale.pace && t.phaseTime > .3f) || t.phaseTime > 2.2f) {
      if (!near) { t.spin = t.prevSpin = 0; t.spinRate = u.vel.y > 8 && t.bounds == 0 ? kTau / .8f : 0; }
      // Let go low and fast: what would have been height is kept as speed down the street.
      if (const float most = 8.5f * u.scale.pace; u.vel.y > most) {
        const float v = length(u.vel), h = length(flat(u.vel)), keep = std::sqrt(std::max(v * v - most * most, 0.f));
        if (h > .5f) u.vel = flat(u.vel) * (std::min(keep, h * 1.5f) / h) + Vec3{0, most, 0};
      }
      loose(near ? 0 : 1.5f * u.scale.pace);
    }
    return;
  }
  // Between lines. High above the street with nothing to hang from, dive for it.
  fallTowards(u, s);
  if (u.vel.y < 4 && t.phaseTime > .25f && u.pos.y > world.floorHeight(u.pos.x, u.pos.y, u.pos.z) + 9 * u.scale.span) u.vel.y -= kGravity * .8f * kTick;
  if (t.phaseTime > .8f) { t.spin = t.prevSpin = 0; t.spinRate = 0; }
  const int touch = fly(u);
  if (touch & Wet) { endTrip(u, 2); return; }
  if (touch & Wall) { meetWall(); return; }
  if (touch & Floor) {
    touchDown(u, s, -u.vel.y);
    u.vel.y = 0;
    t.spin = t.prevSpin = t.spinRate = 0;
    if (near || ++t.bounds > kMaxBounds) { endTrip(u, near ? 0 : 3); return; }
    loose(hop);
    return;
  }
  if (!near && t.phaseTime > .12f && u.vel.y < 6 && (tickCount + u.id) % 3 == 0 && findAnchor(u, s, u.pos + Vec3{0, u.height * .9f, 0})) {
    t.phase = Trip::OnLine; t.phaseTime = 0; t.bounds = 0; t.kicks = 0;
    t.spin = t.prevSpin = t.spinRate = 0;
    t.leftHand = dot(t.anchor - u.pos, Vec3{std::cos(t.heading), 0, -std::sin(t.heading)}) > 0;
    emit({Fx::Spark, t.anchor, normalize(u.pos - t.anchor), 1, s.color});
  }
}

// ---------------------------------------------------------------- surfing
void Game::travelSurf(Unit& u, const TravelStyle& s) {
  Trip& t = u.trip;
  const bool wet = world.waterDepth(u.pos.x, u.pos.z) > .3f;
  const float left = std::max(0.f, distXZ(u.pos, t.goal) - t.closeEnough), accel = s.accel * u.scale.pace;
  const float top = s.speed * u.scale.pace * std::clamp(vitals(u).speed, .25f, 1.f) * (wet ? 1.3f : 1.f);   // at home on water
  if (t.phase != Trip::Running) { t.phase = Trip::Running; t.speed = std::max(t.speed, top * .35f); }
  const Vec3 to = weave(u, normalize(flat(t.aim - u.pos)), std::min(t.speed * 1.1f, left + 1));
  // The board points where it carves, and the body follows the board.
  const float off = wrapAngle(dirYaw(to) - t.heading), rate = s.turn / std::max(1.f, std::sqrt(u.scale.span)), turned = std::clamp(off, -rate * kTick, rate * kTick);
  t.heading = wrapAngle(t.heading + turned);
  const float want = std::min(top * std::max(.4f, std::cos(off)), t.ending ? 0.f : std::sqrt(1.4f * accel * left) + 2);
  t.speed = approach(t.speed, want, accel * (want < t.speed ? 1.4f : 1.f) * kTick);
  // The crest lifts over whatever is coming.
  float crest = std::max(world.floorHeight(u.pos.x, u.pos.y, u.pos.z, u.scale.stepUp), world.openHeight(u.pos.x, u.pos.z));
  const Vec3 on = yawDir(t.heading);
  for (float k : {.15f, .35f, .6f, .9f, 1.2f}) if (const float x = t.speed * k; x < left + 1) crest = std::max(crest, topAt(u.pos + on * x));
  const float ride = s.height * u.scale.span * clamp01(.25f + left / (12 * u.scale.span)), up = crest + ride - u.pos.y;
  u.vel = on * t.speed + Vec3{0, std::clamp(up * 6, -18.f * u.scale.pace, 30.f * u.scale.pace), 0};
  const int touch = fly(u);
  if (touch & Wall) { u.pos.y += 20 * u.scale.pace * kTick; t.speed *= .8f; }
  if (u.act == Act::None) u.yaw = t.heading;
  u.bank = lerp(u.bank, std::clamp(-turned / kTick * t.speed * .03f, -.8f, .8f), .25f);
  u.pitch = lerp(u.pitch, std::clamp(-u.vel.y * .03f, -.5f, .5f), .2f);
  if (left < 1 || (t.ending && t.speed < 5)) endTrip(u, 0);
}

// ---------------------------------------------------------------- teleporting
void Game::travelTeleport(Unit& u, const TravelStyle& s) {
  Trip& t = u.trip;
  const float slow = std::sqrt(std::max(1.f, u.scale.span));
  u.vel = {};
  if (t.phase == Trip::Ready) { if (t.phaseTime > .09f * slow) { emit({Fx::Show, u.chest(), {}, u.scale.ratio, s.color, s.start, u.id}); t.phase = Trip::Gone; t.phaseTime = 0; } return; }
  if (t.phase == Trip::Landing) {
    if (t.phaseTime < .1f * slow) return;
    if (t.ending || distXZ(u.pos, t.goal) <= t.closeEnough + 1) { endTrip(u, 0); return; }
    t.phase = Trip::Ready; t.phaseTime = 0;
    return;
  }
  if (t.phaseTime < .06f) return;
  const Vec3 dir = normalize(flat(t.goal - u.pos));
  const float left = std::max(0.f, distXZ(u.pos, t.goal) - t.closeEnough * .8f), hop = s.range * std::max(u.scale.span, .35f);
  const bool last = left <= hop;
  Vec3 at = u.pos + dir * std::min(left, hop);
  for (float k : {.8f, .6f, .4f}) { if (world.waterDepth(at.x, at.z) < u.height * .5f) break; at = u.pos + dir * (std::min(left, hop) * k); }
  if (last && u.scale.usesPaths) at = world.nav.nearestWalkable(at, std::min(u.radius(), .5f));
  const float ground = world.groundHeight(at.x, at.z);
  // Rooftops on the way, the floor of the goal at the end.
  at.y = !u.scale.usesPaths ? ground : last ? world.floorHeight(at.x, std::max(t.goal.y, ground), at.z, .6f) : std::max(ground, world.voxels.topBelow(at.x, 63, at.z));
  const Vec3 was = u.chest();
  u.pos = u.prevPos = at;   // not a movement: nothing in between notices, and no wind blows
  u.yaw = u.prevYaw = t.heading = dirYaw(dir);
  if (s.start == "lightning") emit({Fx::Lightning, was, u.chest(), .5f, s.color, "", u.id});
  emit({Fx::Show, u.chest(), {}, u.scale.ratio, s.color, s.land, u.id});
  emit({Fx::Ring, u.pos, {}, 2.4f * u.scale.ratio, s.color});
  // The air it lands in has to go somewhere, and so do the walls.
  BlastResult r = world.carve(u.pos + Vec3{0, .05f, 0}, u.radius() * 1.1f, u.height, 400);
  if (r.removed) { Fx f{Fx::WallBreak, u.chest(), {}, u.scale.ratio}; f.unit = u.id; f.voxels = std::move(r.sample); f.count = r.removed; emit(std::move(f)); }
  for (auto& o : units)
    if (o.active && !o.down && hostile(u.team, o.team) && length(o.pos - u.pos) < u.radius() * 1.6f + o.radius() + .4f)
      launch(o, normalize(flat(o.pos - u.pos) + Vec3{.01f, 0, 0}) * std::min(5 * std::sqrt(u.scale.ratio) * o.scale.knockScale, 22.f) + Vec3{0, 4, 0});
  t.phase = Trip::Landing;
  t.phaseTime = 0;
}

// ---------------------------------------------------------------- super speed
void Game::travelSprint(Unit& u, const TravelStyle& s) {
  Trip& t = u.trip;
  const float top = s.speed * u.scale.pace * std::clamp(vitals(u).speed, .25f, 1.f), accel = s.accel, brake = s.accel / std::sqrt(std::max(u.scale.span, .5f));
  const float skims = 16 * u.scale.pace;   // fast enough to run on water
  if (u.scale.usesPaths && (t.phase == Trip::Ready || distXZ(t.goal, t.to) > std::max(2.f, distXZ(u.pos, t.goal) * .15f) || t.stall > .4f) && pathsThisTick_ < 6 && t.aimIn % 4 == 0) {
    // Straight there if nothing solid is in the way, water or not. Otherwise through the streets.
    t.to = t.goal; t.routeAt = 0; t.stall = 0;
    const Vec3 way = flat(t.goal - u.pos);
    bool open = true;
    for (float x = 0, d = length(way); x < d && open; x += .5f) { const Vec3 p = u.pos + way * (x / d); open = world.nav.walkable(p, .1f) || world.waterDepth(p.x, p.z) > .1f; }
    if (open) t.route = {t.goal}; else if (!findRoute(u, t.goal, t.route)) { endTrip(u, 3); return; }
  } else if (!u.scale.usesPaths) { t.route = {t.goal}; t.routeAt = 0; }
  if (t.phase == Trip::Ready && t.route.empty()) return;
  t.phase = Trip::Running;
  float left = -t.closeEnough;
  Vec3 from = u.pos;
  for (size_t i = t.routeAt; i < t.route.size(); i++) { left += distXZ(from, t.route[i]); from = t.route[i]; }
  float want = t.ending ? 0 : std::min(top, std::sqrt(2 * brake * std::max(left, 0.f)) + 1);
  if (t.routeAt + 1 < t.route.size()) {   // ease off for a sharp corner
    const Vec3 a = normalize(flat(t.route[t.routeAt] - u.pos)), b = normalize(flat(t.route[t.routeAt + 1] - t.route[t.routeAt]));
    const float through = top * lerp(.4f, 1, clamp01(dot(a, b)));
    want = std::min(want, std::sqrt(through * through + 2 * brake * distXZ(u.pos, t.route[t.routeAt])));
  }
  t.speed = approach(t.speed, want, (want > t.speed ? accel : brake) * kTick);
  float go = t.speed * kTick;
  const Vec3 was = u.pos;
  while (go > 1e-3f && t.routeAt < t.route.size()) {
    const Vec3 to = flat(t.route[t.routeAt] - u.pos);
    const float d = length(to);
    if (d < .05f) { t.routeAt++; continue; }
    const float step = std::min({go, d, std::max(.4f, u.radius())});
    Vec3 next = u.pos + to * (step / d);
    const auto shut = [&](Vec3 p) { return u.scale.usesPaths && !world.nav.walkable(p, .05f) && world.nav.walkable(u.pos, .05f) && world.waterDepth(p.x, p.z) < .1f; };
    if (shut(next)) {   // clipped a corner: slide along it. Flat against it, the street has changed: look again
      const Vec3 nx{next.x, next.y, u.pos.z}, nz{u.pos.x, next.y, next.z};
      if (!shut(nx) && std::fabs(to.x) > .05f) next = nx; else if (!shut(nz) && std::fabs(to.z) > .05f) next = nz;
      else { if (++t.bounds > 4) { endTrip(u, 3); return; } t.to = {}; t.speed *= .5f; break; }
    }
    float floor = world.floorHeight(next.x, u.pos.y, next.z, u.scale.stepUp);
    if (const float w = world.waterSurface(u.pos.x, u.pos.z); w - floor > u.height * .3f && world.waterDepth(u.pos.x, u.pos.z) > .02f && t.speed > skims) floor = w;
    next.y = std::max(floor, u.pos.y - 14 * u.scale.pace * kTick);
    if (next.y < u.pos.y - u.height * 2) next.y = floor;
    u.pos = next;
    t.heading = dirYaw(to);
    go -= step;
    if (d - step < .05f) t.routeAt++;
  }
  u.vel = (u.pos - was) * (1 / kTick);
  u.vel.y = 0;
  if (!u.scale.usesPaths) { const float v = length(u.vel); treadThrough(u); if (v > 1) t.speed *= lerp(1, length(u.vel) / v, .35f); }   // walls slow it, a little
  if (u.act == Act::None) u.yaw = wrapAngle(u.yaw + std::clamp(wrapAngle(t.heading - u.yaw), -.5f, .5f));
  takeStride(u, length(u.vel) * kTick);
  if (world.waterDepth(u.pos.x, u.pos.z) > u.height * .6f && u.pos.y < world.waterSurface(u.pos.x, u.pos.z) - .1f && u.scale.usesPaths) { endTrip(u, 1); return; }
  if (t.ending ? t.speed < u.def->speed : left < .6f || t.routeAt >= t.route.size()) endTrip(u, distXZ(u.pos, t.goal) > t.closeEnough + 1.5f ? 3.f : 0.f);   // no way in: walking knows how to make a door
}

// ---------------------------------------------------------------- jets
// Thrust against weight. The engines can only push so hard, so a change of mind at speed is a wide
// arc, and arriving means turning round to brake.
void Game::travelJet(Unit& u, const TravelStyle& s) {
  Trip& t = u.trip;
  const Vitals& v = vitals(u);
  const float top = s.speed * u.scale.pace * std::clamp(std::min(v.speed, std::max(v.flySpeed, v.speed)), .25f, 1.f), push = s.accel * u.scale.pace;
  const float left = std::max(0.f, distXZ(u.pos, t.goal) - t.closeEnough), fuel = s.rule.empty() ? 1 : rules->fuel(u.combat);
  const float floor = std::max(world.floorHeight(u.pos.x, u.pos.y, u.pos.z), world.openHeight(u.pos.x, u.pos.z)), above = u.pos.y - floor;
  if (t.phase == Trip::Ready) {
    t.thrust = clamp01(t.phaseTime / .12f);   // light them, then go
    u.vel *= .8f;
    if (t.phaseTime < .12f) return;
    t.phase = Trip::Airborne; t.phaseTime = 0;
    u.vel.y = 15 * u.scale.pace;
    touchDown(u, s, 12);
  }
  const bool dry = world.waterDepth(u.pos.x, u.pos.z) < u.height * .5f;
  if (t.phase == Trip::Airborne && (t.ending || left < 1.5f || (fuel < .12f && dry))) {
    if (u.def->flies) { endTrip(u, fuel < .12f ? 4.f : 0.f); return; }
    t.phase = Trip::Landing; t.phaseTime = 0;
  } else if (t.phase == Trip::Landing && !t.ending && left > 12 && fuel > .2f) t.phase = Trip::Airborne;
  Vec3 wish;
  if (t.phase == Trip::Landing) {
    wish = normalize(flat(t.goal - u.pos)) * (t.ending || fuel < .12f ? 0.f : std::min(left * 2, 8.f));
    wish.y = -std::min(1.5f + above * 2.4f, 16.f) * u.scale.pace;
  } else {
    const Vec3 dir = weave(u, normalize(flat(t.goal - u.pos)), std::min(length(flat(u.vel)) + 4, left + 1));
    wish = dir * std::min(top, std::sqrt(1.3f * push * left));
    float clear = floor;
    for (float k : {.25f, .5f, .8f, 1.2f}) { const Vec3 p = flat(u.vel) * k; if (length(p) < left + 2) clear = std::max(clear, topAt(u.pos + p) + 1.5f * u.scale.span); }
    const float cruise = std::max(floor + std::min(s.height * u.scale.span, left * .3f + 1.5f), clear);
    wish.y = std::clamp((cruise - u.pos.y) * 2.8f, -14.f * u.scale.pace, 20.f * u.scale.pace);
  }
  Vec3 a = (wish - u.vel) * 4.5f;
  const float along = length(flat(a)), lift = std::clamp(a.y, -kGravity * 1.2f, push * 1.6f);
  if (along > push) { const float k = push / along; a.x *= k; a.z *= k; }
  a.y = lift;
  u.vel += a * kTick;
  t.thrust = lerp(t.thrust, clamp01(.3f + length(Vec3{a.x, a.y + kGravity, a.z}) / (push + kGravity)), .4f);
  const int touch = fly(u);
  if (touch & Wall) { u.vel = {u.vel.x * .4f, std::max(u.vel.y, 10.f), u.vel.z * .4f}; }
  const float now = length(flat(u.vel)), was = t.heading;
  if (now > 2) t.heading = wrapAngle(t.heading + std::clamp(wrapAngle(dirYaw(u.vel) - t.heading), -s.turn * 2 * kTick, s.turn * 2 * kTick));
  if (u.act == Act::None) faceTowards(u, u.pos + yawDir(t.heading), 1.5f);
  // Lean into the push: forward to speed up, back on the brakes.
  const Vec3 nose = yawDir(u.yaw);
  u.pitch = lerp(u.pitch, std::clamp(now / top * .95f + dot(a, nose) / push * .45f, -.7f, 1.35f), .2f);
  u.bank = lerp(u.bank, std::clamp(-wrapAngle(t.heading - was) / kTick * now * .04f, -.9f, .9f), .2f);
  if (above < 5 * u.scale.span && tickCount % 4 == 0) emit({Fx::Gust, {u.pos.x, floor, u.pos.z}, {0, 1, 0}, 2.5f * u.scale.ratio, {}, {}, u.id});
  if (touch & Wet) { endTrip(u, 2); return; }
  if (t.phase == Trip::Landing && (touch & Floor)) { touchDown(u, s, 8); endTrip(u, fuel < .2f ? 5.f : 0.f); }
  else if (touch & Floor) u.vel.y = std::max(u.vel.y, 4.f);
}

// ---------------------------------------------------------------- hovering (Magneto / M. Bison style)
void Game::travelHover(Unit& u, const TravelStyle& s) {
  Trip& t = u.trip;
  const float top = s.speed * u.scale.pace * std::clamp(vitals(u).speed, .25f, 1.f);
  const float accel = s.accel * u.scale.pace;
  const Vec3 to = flat(t.goal - u.pos);
  const float left = std::max(0.f, length(to) - t.closeEnough);
  t.phase = Trip::Airborne;
  const float off = wrapAngle(dirYaw(to) - t.heading);
  const float rate = s.turn / std::max(1.f, std::sqrt(u.scale.span));
  const float turned = std::clamp(off, -rate * kTick, rate * kTick);
  t.heading = wrapAngle(t.heading + turned);
  const float want = std::min(top * std::max(.45f, std::cos(off)), t.ending ? 0.f : std::sqrt(1.8f * accel * left) + 1.5f);
  t.speed = approach(t.speed, want, accel * (want < t.speed ? 1.5f : 1.f) * kTick);

  // Float steadily above ground, water, and upcoming obstacles with a subtle levitation bob.
  float crest = std::max(world.floorHeight(u.pos.x, u.pos.y, u.pos.z, u.scale.stepUp), world.openHeight(u.pos.x, u.pos.z));
  const Vec3 on = yawDir(t.heading);
  for (float k : {.15f, .35f, .6f, .9f}) if (const float x = t.speed * k; x < left + 1.5f) crest = std::max(crest, topAt(u.pos + on * x));
  const float bob = std::sin(time * 3.6f + float(u.id)) * .22f * u.scale.span;
  const float ride = s.height * u.scale.span * clamp01(.35f + left / (10 * u.scale.span)) + bob;
  const float up = crest + ride - u.pos.y;
  u.vel = on * t.speed + Vec3{0, std::clamp(up * 5.5f, -14.f * u.scale.pace, 22.f * u.scale.pace), 0};
  const int touch = fly(u);
  if (touch & Wall) { u.pos.y += 16 * u.scale.pace * kTick; t.speed *= .85f; }
  if (u.act == Act::None) u.yaw = t.heading;
  // Commanding upright posture: slight bank on turns, very gentle forward lean.
  u.bank = lerp(u.bank, std::clamp(-turned / kTick * t.speed * .018f, -.32f, .32f), .22f);
  u.pitch = lerp(u.pitch, std::clamp(t.speed / std::max(top, 1.f) * .16f, -.12f, .22f), .2f);
  if (left < 1.f || (t.ending && t.speed < 4.f)) endTrip(u, 0);
}

// ---------------------------------------------------------------- burrowing / digging
void Game::travelBurrow(Unit& u, const TravelStyle& s) {
  Trip& t = u.trip;
  const float top = s.speed * u.scale.pace * std::clamp(vitals(u).speed, .25f, 1.f);
  const float accel = s.accel * u.scale.pace;
  // Phase 1: dive into the earth.
  if (t.phase == Trip::Ready) {
    u.vel *= .7f;
    if (t.phaseTime == kTick) {
      emit({Fx::Ring, u.pos, {}, 1.8f * u.scale.ratio, s.color});
      emit({Fx::Footfall, u.pos, {}, 2.2f * u.scale.ratio, s.color, {}, u.id});
    }
    if (t.phaseTime < .20f) return;
    t.phase = Trip::Gone;
    t.phaseTime = 0;
    return;
  }
  // Phase 3: burst back up out of the earth.
  if (t.phase == Trip::Landing) {
    u.vel = {};
    if (t.phaseTime >= .18f) endTrip(u, t.bounds ? 3.f : 0.f);   // after surfacing at a river, long enough to wade in
    return;
  }
  // Phase 2: tunnel underground (body hidden, churning mound drawn on the surface).
  const Vec3 to = flat(t.aim - u.pos);
  const float distAim = length(to);
  const float left = std::max(0.f, distXZ(u.pos, t.goal) - t.closeEnough);
  const bool arrive = t.ending || left < 1.2f || (distAim < .6f && left < 2.f);
  if (arrive) {
    u.pos.y = world.floorHeight(u.pos.x, u.pos.y, u.pos.z, u.scale.stepUp);
    u.vel = {};
    emit({Fx::Ring, u.pos, {}, 2.4f * u.scale.ratio, s.color});
    emit({Fx::Footfall, u.pos, {}, 3.f * u.scale.ratio, s.color, {}, u.id});
    // Erupting from below jolts adjacent enemies.
    for (auto& o : units)
      if (o.active && !o.down && hostile(u.team, o.team) && distXZ(o.pos, u.pos) < u.radius() * 1.8f + o.radius() + .8f)
        launch(o, normalize(flat(o.pos - u.pos) + Vec3{.01f, 0, 0}) * std::min(5.5f * std::sqrt(u.scale.ratio) * o.scale.knockScale, 18.f) + Vec3{0, 5.f, 0});
    t.phase = Trip::Landing;
    t.phaseTime = 0;
    return;
  }
  const Vec3 dir = distAim > .05f ? to * (1.f / distAim) : yawDir(t.heading);
  t.heading = dirYaw(dir);
  t.speed = approach(t.speed, std::min(top, std::sqrt(2.f * accel * std::max(left, .5f)) + 3.f), accel * kTick);
  const Vec3 next = u.pos + dir * (t.speed * kTick);
  if (world.waterDepth(next.x, next.z) > u.height * .6f) {
    // Cannot tunnel under deep water: surface, and go on foot for a while.
    u.pos.y = world.floorHeight(u.pos.x, u.pos.y, u.pos.z, u.scale.stepUp);
    t.phase = Trip::Landing;
    t.phaseTime = 0;
    t.bounds = 1;
    return;
  }
  const Vec3 was = u.pos;
  u.pos = next;
  u.pos.y = world.groundHeight(u.pos.x, u.pos.z);
  u.vel = (u.pos - was) * (1.f / kTick);
  u.yaw = t.heading;
  if (tickCount % 6 == 0) emit({Fx::Footfall, u.pos, {}, 1.2f * u.scale.ratio, s.color, {}, u.id});
}

// ---------------------------------------------------------------- spin roll (rolling hedgehog style)
void Game::travelRoll(Unit& u, const TravelStyle& s) {
  Trip& t = u.trip;
  const float top = s.speed * u.scale.pace * std::clamp(vitals(u).speed, .25f, 1.f);
  const float accel = s.accel, brake = s.accel / std::sqrt(std::max(u.scale.span, .5f));
  const float skims = 18 * u.scale.pace;
  if (u.scale.usesPaths && (t.phase == Trip::Ready || distXZ(t.goal, t.to) > std::max(2.f, distXZ(u.pos, t.goal) * .15f) || t.stall > .4f) && pathsThisTick_ < 6 && t.aimIn % 4 == 0) {
    t.to = t.goal; t.routeAt = 0; t.stall = 0;
    const Vec3 way = flat(t.goal - u.pos);
    bool open = true;
    for (float x = 0, d = length(way); x < d && open; x += .5f) { const Vec3 p = u.pos + way * (x / d); open = world.nav.walkable(p, .1f) || world.waterDepth(p.x, p.z) > .1f; }
    if (open) t.route = {t.goal}; else if (!findRoute(u, t.goal, t.route)) { endTrip(u, 3); return; }
  } else if (!u.scale.usesPaths) { t.route = {t.goal}; t.routeAt = 0; }
  if (t.phase == Trip::Ready && t.route.empty()) return;
  t.phase = Trip::Running;
  float left = -t.closeEnough;
  Vec3 from = u.pos;
  for (size_t i = t.routeAt; i < t.route.size(); i++) { left += distXZ(from, t.route[i]); from = t.route[i]; }
  float want = t.ending ? 0 : std::min(top, std::sqrt(2 * brake * std::max(left, 0.f)) + 1.5f);
  if (t.routeAt + 1 < t.route.size()) {
    const Vec3 a = normalize(flat(t.route[t.routeAt] - u.pos)), b = normalize(flat(t.route[t.routeAt + 1] - t.route[t.routeAt]));
    const float through = top * lerp(.45f, 1, clamp01(dot(a, b)));
    want = std::min(want, std::sqrt(through * through + 2 * brake * distXZ(u.pos, t.route[t.routeAt])));
  }
  t.speed = approach(t.speed, want, (want > t.speed ? accel : brake) * kTick);
  float go = t.speed * kTick;
  const Vec3 was = u.pos;
  while (go > 1e-3f && t.routeAt < t.route.size()) {
    const Vec3 to = flat(t.route[t.routeAt] - u.pos);
    const float d = length(to);
    if (d < .05f) { t.routeAt++; continue; }
    const float step = std::min({go, d, std::max(.4f, u.radius())});
    Vec3 next = u.pos + to * (step / d);
    const auto shut = [&](Vec3 p) { return u.scale.usesPaths && !world.nav.walkable(p, .05f) && world.nav.walkable(u.pos, .05f) && world.waterDepth(p.x, p.z) < .1f; };
    if (shut(next)) {
      const Vec3 nx{next.x, next.y, u.pos.z}, nz{u.pos.x, next.y, next.z};
      if (!shut(nx) && std::fabs(to.x) > .05f) next = nx; else if (!shut(nz) && std::fabs(to.z) > .05f) next = nz;
      else { if (++t.bounds > 4) { endTrip(u, 3); return; } t.to = {}; t.speed *= .5f; break; }
    }
    float floor = world.floorHeight(next.x, u.pos.y, next.z, u.scale.stepUp);
    if (const float w = world.waterSurface(u.pos.x, u.pos.z); w - floor > u.height * .3f && world.waterDepth(u.pos.x, u.pos.z) > .02f && t.speed > skims) floor = w;
    next.y = std::max(floor, u.pos.y - 14 * u.scale.pace * kTick);
    if (next.y < u.pos.y - u.height * 2) next.y = floor;
    u.pos = next;
    t.heading = dirYaw(to);
    go -= step;
    if (d - step < .05f) t.routeAt++;
  }
  u.vel = (u.pos - was) * (1.f / kTick);
  u.vel.y = 0;
  // Spin head-over-heels proportionally to ground speed.
  t.spinRate = std::max(10.f, t.speed * 1.15f / std::max(u.scale.ratio, .3f));
  t.spin += t.spinRate * kTick;
  if (u.act == Act::None) u.yaw = wrapAngle(u.yaw + std::clamp(wrapAngle(t.heading - u.yaw), -.6f, .6f));
  // Bowling through enemies at high speed bumps them aside.
  if (t.speed > 16 * u.scale.pace && tickCount % 3 == 0) {
    for (auto& o : units)
      if (o.active && !o.down && hostile(u.team, o.team) && distXZ(o.pos, u.pos) < u.radius() + o.radius() + .45f && std::fabs(o.pos.y - u.pos.y) < u.height)
        launch(o, normalize(flat(o.pos - u.pos) + yawDir(t.heading) * .5f) * std::min(7.f * std::sqrt(u.scale.ratio) * o.scale.knockScale, 20.f) + Vec3{0, 4.f, 0});
  }
  if (world.waterDepth(u.pos.x, u.pos.z) > u.height * .6f && u.pos.y < world.waterSurface(u.pos.x, u.pos.z) - .1f && u.scale.usesPaths) { endTrip(u, 1); return; }
  if (t.ending ? t.speed < u.def->speed : left < .6f || t.routeAt >= t.route.size()) endTrip(u, distXZ(u.pos, t.goal) > t.closeEnough + 1.5f ? 3.f : 0.f);
}

}  // namespace neo
