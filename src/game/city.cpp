// The living city: people on the pavements, traffic that keeps to its lanes and lights, police who
// come when it gets loud, and the bill. All of them are ordinary units with a Citizen role; this file
// only decides what they want. What they say and what a deed is worth is in assets/data/city.txt.
#include <cstdio>
#include "game/game.h"
#include "world/terrain.h"

namespace neo {
namespace {
constexpr int kAcross = 5, kDown = 4, kCorners = kAcross * kDown * 4;
constexpr float kLane = 1.3f, kTurnIn = 7.3f;      // from the middle of the road; where a bend begins, from the middle of the crossing
constexpr float kStopLine = 7.6f, kCruise = 9, kHurry = 15, kBend = 5;
constexpr float kPavement = 6.2f;                  // from the middle of the road
constexpr float kWalk = 1.45f, kRun = 5.6f;
constexpr int kMostSpawned = 320, kMostCalls = 3;  // over a battle; the fallen keep their place in Game::units
constexpr float kLeftLying = 75;                   // seconds until somebody else sees to them
const Vec3 kWay[4] = {{1, 0, 0}, {0, 0, 1}, {-1, 0, 0}, {0, 0, -1}};
Vec3 rightOf(Vec3 f) { return {-f.z, 0, f.x}; }
Vec3 crossing(int i, int j) { return {Layout::streetX[i], kCityLevel, Layout::streetZ[j]}; }
bool roadOn(int i, int j, int heading) {           // is there another crossing that way
  const int x = i + int(kWay[heading].x), z = j + int(kWay[heading].z);
  return x >= 0 && x < kAcross && z >= 0 && z < kDown;
}
std::vector<std::string> choices(const std::string& s) {
  std::vector<std::string> out;
  for (size_t at = 0, c; at <= s.size(); at = c + 1) { c = std::min(s.find('|', at), s.size()); if (auto w = trim(s.substr(at, c - at)); !w.empty()) out.push_back(w); }
  return out;
}
struct Wanted { int walkers, cars; };
Wanted wanted(int life) { static const Wanted w[] = {{0, 0}, {20, 6}, {44, 14}, {70, 22}}; return w[std::clamp(life, 0, 3)]; }
}  // namespace

// ------------------------------------------------------------------ what there is to have

const Standing& CityRules::standing(float reputation) const {
  static const Standing none;
  const Standing* best = standings.empty() ? &none : &standings[0];
  for (auto& s : standings) if (reputation >= s.from) best = &s;
  return *best;
}

bool CityRules::read(const DataBlock& b, std::vector<std::string>& errors) {
  auto check = [&](std::initializer_list<const char*> known) {
    for (auto& [key, v] : b.values) if (std::none_of(known.begin(), known.end(), [&](const char* k) { return key == k; })) errors.push_back(b.where + ": unknown key '" + key + "'");
  };
  if (b.type == "standing") {
    check({"name", "text", "from", "wait", "cars", "crew", "riot", "hunt", "fear", "cheer"});
    Standing s;
    s.id = b.id; s.name = b.str("name", b.id); s.text = b.str("text");
    s.from = b.num("from"); s.wait = b.num("wait", 25);
    s.cars = b.integer("cars", 1); s.crew = b.integer("crew");
    s.riot = b.flag("riot"); s.hunt = b.flag("hunt"); s.fear = b.flag("fear"); s.cheer = b.flag("cheer");
    standings.push_back(std::move(s));
    std::stable_sort(standings.begin(), standings.end(), [](auto& x, auto& y) { return x.from < y.from; });
  } else if (b.type == "deed") {
    check({"points", "text"});
    deeds[b.id] = {b.str("text", b.id), b.num("points")};
  } else if (b.type == "crowd") {
    check({"lines"});
    lines[b.id] = choices(b.str("lines"));
  } else if (b.type == "headline") {
    check({"won", "lost", "damage", "saved", "hurt", "text"});
    Headline h;
    h.id = b.id; h.won = b.flag("won"); h.lost = b.flag("lost"); h.damage = b.num("damage");
    h.saved = b.integer("saved"); h.hurt = b.integer("hurt"); h.text = choices(b.str("text"));
    if (h.text.empty()) errors.push_back(b.where + ": a headline needs text"); else headlines.push_back(std::move(h));
  } else return false;
  return true;
}

std::string dollars(float millions) {
  char s[32];
  if (millions < 1) std::snprintf(s, sizeof s, "$%dK", int(millions * 100 + .5f) * 10);
  else if (millions < 10) std::snprintf(s, sizeof s, "$%.1fM", double(millions));
  else std::snprintf(s, sizeof s, "$%dM", int(millions + .5f));
  return s;
}

Signal signalAt(int i, int j, float time) {
  const float t = std::fmod(time + ((i + j) % 2 ? 10.f : 0.f), 20.f);
  return t < 8.5f ? Signal::EastWest : t < 10 ? Signal::EastWestAmber : t < 18.5f ? Signal::NorthSouth : Signal::NorthSouthAmber;
}

Vec3 Game::cornerAt(int c) {
  const Vec3 mid = crossing(c / 4 % kAcross, c / 4 / kAcross);
  return mid + Vec3{c & 1 ? kPavement : -kPavement, 0, c & 2 ? kPavement : -kPavement};
}

// ------------------------------------------------------------------ filling the streets

void Game::retire(Unit& u) {
  u.active = false;
  u.citizen = {};
  u.citizen.retired = true;
}

// Somebody who left the map comes back elsewhere, if there is one like that; else somebody new.
UnitId Game::enter(const UnitDef& d, Vec3 pos, float yaw) {
  for (auto& u : units) {
    if (!u.citizen.retired || u.active || u.def != &d) continue;
    u.active = true;
    u.citizen = {};
    if (d.civilian) { u.citizen.role = Civic::Walker; u.citizen.aside = rng.range(-.55f, .55f); }
    rules->renew(u.combat, {d.rules, int(Team::Civilians), pos});
    u.vitals = rules->vitals(u.combat);
    u.team = Team::Civilians;
    u.pos = {pos.x, world.floorHeight(pos.x, kCityLevel + .5f, pos.z), pos.z};
    u.prevPos = u.home = u.pos;
    u.yaw = u.prevYaw = yaw;
    u.vel = u.wheel = {};
    u.move = Move::Ground;
    u.stuck = u.dazed = 0;
    u.lastHitBy = u.lastDriver = -1;
    u.sinceHit = u.sinceSeen = 99;
    u.path.clear(); u.orders.clear();
    return u.id;
  }
  if (citySpawned_ >= kMostSpawned) return -1;
  const UnitId id = spawn(d.id, Team::Civilians, pos, yaw);
  if (Unit* u = unit(id)) { u->sinceSeen = 99; citySpawned_++; }
  return id;
}

UnitId Game::spawnWalker(Vec3 clear, float gap) {
  if (walkers_.empty()) return -1;
  for (int tries = 0; tries < 12; tries++) {
    const int c = rng.range(0, kCorners - 1), axis = rng.range(0, 1);
    const float along = rng.range(0.f, 38.f);
    Vec3 p = cornerAt(c);
    (axis ? p.x : p.z) += (c & (axis ? 1 : 2) ? along : -along);
    if (!world.inBounds(p, 8) || distXZ(p, clear) < gap || !world.nav.walkable(p, .4f) || world.groundHeight(p.x, p.z) < kCityLevel - .6f) continue;
    if (std::any_of(units.begin(), units.end(), [&](const Unit& u) { return u.active && !u.down && (distXZ(u.pos, p) < 2 || (hostile(Team::Heroes, u.team) && distXZ(u.pos, p) < 14)); })) continue;
    const float yaw = rng.range(-kPi, kPi);
    return enter(*walkers_[size_t(rng.range(0, int(walkers_.size()) - 1))], p, yaw);
  }
  return -1;
}

UnitId Game::spawnCar(Vec3 clear, float gap) {
  if (motors_.empty() || walkers_.empty()) return -1;
  for (int tries = 0; tries < 12; tries++) {
    const int i = rng.range(0, kAcross - 1), j = rng.range(0, kDown - 1), heading = rng.range(0, 3);
    if (!roadOn(i, j, (heading + 2) % 4)) continue;   // it has to be coming from somewhere
    const Vec3 f = kWay[heading], p = crossing(i, j) - f * rng.range(15.f, 36.f) + rightOf(f) * kLane;
    if (distXZ(p, clear) < gap || !world.nav.walkable(p, .9f)) continue;
    if (std::any_of(units.begin(), units.end(), [&](const Unit& u) { return u.active && distXZ(u.pos, p) < (u.machine() ? 11 : 5); })) continue;
    const UnitDef& d = *motors_[size_t(rng.range(0, int(motors_.size()) - 1))];
    const UnitDef& who = *walkers_[size_t(rng.range(0, int(walkers_.size()) - 1))];
    const UnitId at = enter(who, p, 0), id = at < 0 ? -1 : enter(d, p, dirYaw(f));
    if (id < 0) { if (at >= 0) retire(units[size_t(at)]); return -1; }
    Unit& car = units[size_t(id)];
    units[size_t(at)].sinceSeen = 99;
    climbIn(units[size_t(at)], car);
    static const Color paint[] = {rgb(0xc8ccd0), rgb(0x2a2e34), rgb(0xb03028), rgb(0x2c5a9c), rgb(0xe0b030), rgb(0x3c7a50), rgb(0xe8e4d8), rgb(0x7a4a8c), rgb(0xd87030)};
    car.tint = paint[rng.range(0, 8)];
    car.pos = car.prevPos = {p.x, car.pos.y, p.z};
    car.sinceSeen = 99;
    car.citizen.role = Civic::Traffic;
    car.citizen.heading = car.citizen.next = heading;
    car.citizen.ci = i; car.citizen.cj = j;
    car.vel = f * 5.f;
    return id;
  }
  return -1;
}

// Called when a battle or a chapter begins.
void Game::wakeCity(Vec3 scene, bool trouble) {
  tally = {};
  tally.before = record.reputation;
  headline.clear();
  calls_ = 0; heat_ = 0;
  cityOn_ = world.map.biome == Biome::City;
  if (!cityOn_) return;
  walkers_.clear(); motors_.clear();
  for (auto& [id, d] : defs.units) {
    if (d.civilian) walkers_.push_back(&d);
    else if (d.parked >= 0 && d.seats > 0) motors_.push_back(&d);
  }
  const Wanted w = wanted(cityLife);
  int people = 0, cars = 0;
  for (auto& u : units) if (u.active && !u.down) { people += u.citizen.role == Civic::Walker; cars += u.citizen.role == Civic::Traffic; }
  for (; people < w.walkers; people++) spawnWalker(scene, 14);
  for (; cars < w.cars; cars++) spawnCar(scene, 24);
  if (trouble && cityLife > 0) for (int i = 0; i < 1 + cityLife; i++) caught_.push_back({scene + yawDir(rng.range(-kPi, kPi)) * rng.range(9.f, 20.f), time, false});
}

// ------------------------------------------------------------------ on foot

bool Game::thinkCitizen(Unit& u) {
  switch (u.citizen.role) {
    case Civic::None: return false;
    case Civic::Walker: thinkWalker(u); return true;
    case Civic::Traffic: thinkCar(u); return true;
    case Civic::Officer: thinkOfficer(u); return true;
    case Civic::Patrol: thinkPatrol(u); return true;
  }
  return false;
}

// Straight there; round things only when something is in the way, since finding a way is dear. True once there.
bool Game::strollTo(Unit& u, Vec3 to, float speed) {
  Citizen& c = u.citizen;
  const float d = distXZ(u.pos, to);
  if (d < 1) { c.detour = 0; return true; }
  if (u.stuck > .35f && c.detour <= 0) { c.detour = 3; u.stuck = 0; u.path.clear(); u.repathIn = 0; }
  if (c.detour > 0) {
    c.detour -= kTick;
    if (u.path.empty() && pathsThisTick_ >= 3) { moveGround(u, {}); return false; }   // the heroes' ways come first
    u.crouched = speed < 3;
    const bool there = steerTo(u, to, .8f);
    u.crouched = false;
    if (c.detour <= 0) u.path.clear();
    return there;
  }
  moveGround(u, normalize(Vec3{to.x - u.pos.x, 0, to.z - u.pos.z}) * std::min(speed, u.def->speed * 1.15f));
  return false;
}

// The corner to walk to after this one. away: whichever is furthest from the danger.
int Game::nextCorner(Unit& u, bool away) {
  const int at = u.citizen.corner;
  auto good = [&](int c) { const Vec3 p = cornerAt(c); return world.inBounds(p, 8) && world.nav.walkable(p, .3f); };
  if (at < 0 || away) {   // one in line with where it stands, along the pavement
    int best = -1;
    float least = 1e9f;
    for (int c = 0; c < kCorners; c++) {
      if (!good(c)) continue;
      const Vec3 p = cornerAt(c);
      const float d = distXZ(p, u.pos), off = std::min(std::fabs(p.x - u.pos.x), std::fabs(p.z - u.pos.z));
      if (d > 60 || (away && d < 3)) continue;
      float cost = d + (off > 2 ? 25.f + off * 2 : 0.f);
      if (away) {
        cost -= distXZ(p, u.citizen.danger) * 1.6f;
        if (dot(p - u.pos, u.citizen.danger - u.pos) > 0 && distXZ(u.pos, u.citizen.danger) < d + 4) cost += 60;   // not past it
      }
      if (cost < least) { least = cost; best = c; }
    }
    return best;
  }
  const int i = at / 4 % kAcross, j = at / 4 / kAcross;
  int to[4], n = 0;
  auto add = [&](int c) { if (good(c)) to[n++] = c; };
  add(at ^ 1);
  add(at ^ 2);
  if (at & 1 ? i + 1 < kAcross : i > 0) add((at ^ 1) + (at & 1 ? 4 : -4));
  if (at & 2 ? j + 1 < kDown : j > 0) add((at ^ 2) + (at & 2 ? 4 * kAcross : -4 * kAcross));
  return n ? to[rng.range(0, n - 1)] : at;
}

void Game::thinkWalker(Unit& u) {
  Citizen& c = u.citizen;
  u.target = -1;
  u.alert = Alert::Calm;
  if (!u.orders.empty()) u.orders.clear();
  if (u.move == Move::Water) { const Vec3 shore = world.nav.nearestWalkable(u.pos, .3f, 30); moveWater(u, normalize(Vec3{shore.x - u.pos.x, 0, shore.z - u.pos.z}) * u.def->swimSpeed); return; }
  if (u.move != Move::Ground || u.dazed > 0 || u.vitals.stunned) return;
  c.cheer = std::max(0.f, c.cheer - kTick);
  const bool was = c.panic > 0;
  c.panic = std::max(0.f, c.panic - kTick);
  // Something went off, or somebody is swinging a pipe wrench nearby.
  bool scare = u.sinceSeen < .25f && distXZ(u.pos, u.lastSeen) < 34;
  Vec3 from = u.lastSeen;
  if (!scare && (tickCount + u.id) % 12 == 0) {
    const Standing& s = standingNow();
    for (auto& o : units) {
      if (!o.active || o.down) continue;
      const float d = distXZ(o.pos, u.pos);
      if (hostile(Team::Heroes, o.team) && o.team != Team::Hunters && d < (o.alert == Alert::Fighting ? 15 : 7) + o.radius()) { scare = true; from = o.pos; break; }
      if (o.team != Team::Heroes || o.minion || !cityOn_) continue;
      if (s.fear && d < 9) { scare = true; from = o.pos; heard(u, "fear", .5f); break; }
      if (s.cheer && d < 15 && c.panic <= 0 && c.cheer <= 0 && o.sinceHit > 3 && rng.chance(.12f)) { c.cheer = 3.5f; c.danger = o.pos; heard(u, "cheer", .6f); }
    }
  }
  if (scare) {
    c.danger = from;
    c.cheer = 0;
    if (c.panic < 2) { c.corner = nextCorner(u, true); u.path.clear(); c.detour = 0; if (!was) heard(u, "panic", .25f); }
    c.panic = std::max(c.panic, 7.f);
    c.wait = 0;
  } else if (was && c.panic <= 0) c.wait = rng.range(1.f, 5.f);   // stops to look back
  if (c.panic <= 0) {
    if (c.cheer > 0 || c.wait > 0) {
      c.wait = std::max(0.f, c.wait - kTick);
      moveGround(u, {});
      if (c.cheer > 0 || length(c.danger) > 0) faceTowards(u, c.danger, .6f);
      return;
    }
    c.danger = {};
  }
  if (c.corner < 0 && (c.corner = nextCorner(u, false)) < 0) { moveGround(u, {}); return; }
  const Vec3 corner = cornerAt(c.corner), to = corner + Vec3{c.aside, 0, -c.aside};
  if (!strollTo(u, to, c.panic > 0 ? kRun : kWalk * (1 + .25f * c.aside))) return;
  const int before = c.corner;
  const int then = nextCorner(u, c.panic > 0);
  if (c.panic <= 0 && then / 4 == before / 4 && then != before) {   // over the road: waits for the lights
    const Signal s = signalAt(before / 4 % kAcross, before / 4 / kAcross, time);
    if (s != ((then ^ before) == 1 ? Signal::EastWest : Signal::NorthSouth)) { c.wait = .6f; return; }
  }
  c.corner = then;
  if (c.panic <= 0 && rng.chance(.15f)) c.wait = rng.range(1.f, 4.f);
}

// ------------------------------------------------------------------ traffic

// Metres of road with nothing on it, in front of the bonnet.
float Game::roomAhead(const Unit& u, Vec3 f, float look, UnitId& who) {
  const Vec3 side{f.z, 0, -f.x};
  who = -1;
  const float front = u.def->length * .5f, half = u.def->beam * .5f;
  float room = look;
  for (auto& o : units) {
    if (!o.active || o.id == u.id || o.clinging >= 0 || o.pos.y > u.pos.y + 3) continue;
    if (std::fabs(o.pos.x - u.pos.x) + std::fabs(o.pos.z - u.pos.z) > look * 1.5f + 14) continue;
    const Vec3 p = o.machine() ? o.nearest(u.pos + f * front) : o.pos, d{p.x - u.pos.x, 0, p.z - u.pos.z};
    const float ahead = dot(d, f), r = o.machine() ? o.def->beam * .5f : o.radius();
    if (ahead < front * .5f || std::fabs(dot(d, side)) > half + r + .25f) continue;
    // Waited long enough for each other: the one that came first goes.
    if (u.citizen.push > 0 && o.citizen.role == Civic::Traffic && dot(yawDir(o.yaw), f) < .8f) continue;
    if (const float gap = ahead - front - r; gap < room) { room = gap; who = o.id; }
  }
  const float y = u.pos.y;
  for (float a = .8f; a < room; a += .8f) {
    const Vec3 p = u.pos + f * (front + a);
    if (world.nav.walkable(p, .45f) && std::fabs(world.groundHeight(p.x, p.z) - y) < 1.2f) continue;
    room = a - .8f;
    who = -1;
    break;
  }
  return std::max(room, 0.f);
}

void Game::bailOut(Unit& u) {
  if (u.riders.empty()) return;
  Unit& who = units[size_t(u.riders[0])];
  const Vec3 danger = u.citizen.danger;
  u.citizen = {};
  u.citizen.left = kTick;
  everyoneOut(u);
  who.citizen.danger = danger;
  who.citizen.panic = 8;
  who.citizen.corner = -1;
  who.lastSeen = danger;
  heard(who, "bail", .5f);
}

void Game::thinkCar(Unit& u) {
  Citizen& c = u.citizen;
  u.target = -1;
  u.alert = Alert::Calm;
  u.orders.clear();
  if (u.move != Move::Ground || u.dazed > 0) return;
  if (std::exchange(u.held, false)) { u.wheel = {}; return; }   // somebody is running up to it: see boardStep
  c.panic = std::max(0.f, c.panic - kTick);
  if (u.sinceHit < .2f && u.vitals.health < u.vitals.maxHealth * .8f) { c.danger = u.pos; bailOut(u); return; }
  if (u.sinceSeen < .25f && distXZ(u.pos, u.lastSeen) < 30 && c.panic <= 0) {
    c.danger = u.lastSeen;
    c.panic = 6;
    if (dot(yawDir(u.yaw), normalize(Vec3{c.danger.x - u.pos.x, 0, c.danger.z - u.pos.z})) > .1f && rng.chance(.45f)) { bailOut(u); return; }
  }

  const Vec3 mid = crossing(c.ci, c.cj), f = kWay[c.heading], r = rightOf(f);
  const float ahead = dot(u.pos - mid, f), across = dot(u.pos - mid, r), half = u.def->length * .5f;
  auto arrive = [&](int heading) {
    c.heading = heading;
    c.ci += int(kWay[heading].x); c.cj += int(kWay[heading].z);
    c.turning = false;
    int way[3], n = 0;   // straight on counts twice
    for (int h : {heading, heading, (heading + 1) % 4, (heading + 3) % 4}) if (n < 3 && roadOn(c.ci, c.cj, h)) way[n++] = h;
    c.next = n ? way[rng.range(0, n - 1)] : (heading + 2) % 4;
  };
  float want = c.panic > 0 ? kHurry : kCruise;
  Vec3 aim;
  const bool straight = c.next == c.heading;
  if (straight && !roadOn(c.ci, c.cj, c.heading)) { c.ci -= int(f.x); c.cj -= int(f.z); arrive(c.heading); return; }   // fresh from spawning
  if (!straight && ahead >= -kTurnIn) c.turning = true;
  if (c.turning) {
    const bool right = c.next == (c.heading + 1) % 4;
    const float radius = right ? kTurnIn - kLane : kTurnIn + kLane, s = right ? 1.f : -1.f;
    const float at = std::atan2(ahead + kTurnIn, kTurnIn - across * s);
    if (at > 1.35f) { arrive(c.next); return; }
    const float to = std::min(at + 3.2f / radius, kPi * .5f);
    aim = mid + f * (-kTurnIn + radius * std::sin(to)) + r * (s * (kTurnIn - radius * std::cos(to)));
    want = std::min(want, kBend);
  } else {
    if (straight && ahead > 4) { arrive(c.heading); return; }
    aim = mid + f * (ahead + 5 + length(u.vel) * .3f) + r * (c.detour > 0 ? -kLane - .2f : kLane);
    if (!straight) { const float left = std::max(0.f, -kTurnIn - ahead); want = std::min(want, std::sqrt(kBend * kBend + 2 * 6 * left)); }
  }
  // Lights. Too late to stop is too late.
  const float line = -(kStopLine + half) - ahead, speed = length(u.vel);
  bool red = false;
  if (!c.turning && line > -.8f && line < 32 && c.panic <= 0) {
    const Signal s = signalAt(c.ci, c.cj, time);
    const bool ew = c.heading % 2 == 0;
    const bool go = s == (ew ? Signal::EastWest : Signal::NorthSouth), amber = s == (ew ? Signal::EastWestAmber : Signal::NorthSouthAmber);
    red = !go && !(amber && line < speed * speed / 14);
    if (red) want = std::min(want, std::sqrt(2 * 6 * std::max(0.f, line - .2f)));
  }
  const Vec3 way = normalize(Vec3{aim.x - u.pos.x, 0, aim.z - u.pos.z});
  const float look = c.turning ? 6 : 6 + speed * 1.2f;
  UnitId who;
  const float room = roomAhead(u, way, look, who);
  if (speed > 1) c.detour = std::max(0.f, c.detour - kTick);
  const Unit* blocks = unit(who);
  const bool queue = blocks && blocks->citizen.role == Civic::Traffic;
  c.push = std::max(0.f, c.push - kTick);
  if (queue && c.wait > 4 && who > u.id && dot(yawDir(blocks->yaw), yawDir(u.yaw)) < .8f) c.push = 3;
  // Round what is not going to move, if nobody is coming the other way.
  if (!c.turning && c.wait > 2 && !queue && c.detour <= 0 && ahead < -18) {
    Unit there = u;
    there.pos = u.pos - r * (2 * kLane + .2f);
    UnitId other;
    if (roomAhead(there, f, 22, other) >= 22) { c.detour = 2.2f; c.wait = 0; }
  }
  if (room < look) want = std::min(want, std::sqrt(2 * 6 * std::max(0.f, room - 1.6f)));
  if (want < .5f) want = 0;
  c.wait = red || want > 1 ? 0 : c.wait + kTick;
  if (c.wait > 10) {   // going nowhere. Out of sight it starts again somewhere else; in sight they walk
    bool seen = false;
    for (auto& h : units) seen |= h.active && h.team == Team::Heroes && !h.minion && distXZ(h.pos, u.pos) < 60;
    if (seen && queue && c.wait < 40) { u.wheel = {}; return; }
    if (seen) { c.danger = u.pos + f * 8.f; bailOut(u); return; }
    for (UnitId id : std::vector<UnitId>(u.riders)) { stepOut(units[size_t(id)]); retire(units[size_t(id)]); }
    retire(u);
    return;
  }
  u.wheel = way * want;
}

// ------------------------------------------------------------------ the police

void Game::callPolice(Vec3 scene) {
  const Standing& s = standingNow();
  // In from the edge of town that is nearest, but not on top of it.
  int bi = 0, bj = 0;
  float best = 1e9f;
  for (int j = 0; j < kDown; j++) for (int i = 0; i < kAcross; i++) {
    if (i > 0 && i < kAcross - 1 && j > 0) continue;
    const float d = distXZ(crossing(i, j), scene);
    if (d > 60 && d < best && world.nav.walkable(crossing(i, j), 1)) { best = d; bi = i; bj = j; }
  }
  const Team side = s.hunt ? Team::Hunters : Team::Police;
  const Vec3 from = crossing(bi, bj);
  const float yaw = dirYaw(scene - from);
  for (int n = 0; n < s.cars && citySpawned_ + 3 <= kMostSpawned; n++) {
    const UnitId id = spawn("police_cruiser", Team::Civilians, from + Vec3{bi == 0 ? float(n) * 7 : float(n) * -7, 0, 0}, yaw);
    if (id < 0) return;
    Unit& car = units[size_t(id)];
    for (int k = 0; k < 2; k++) {
      const UnitId who = spawn(s.riot && k ? "police_riot" : "police_officer", side, car.pos, yaw);
      if (who < 0) break;
      units[size_t(who)].citizen.role = Civic::Officer;
      climbIn(units[size_t(who)], car);
    }
    car.citizen.role = Civic::Patrol;
    car.citizen.danger = scene;
    citySpawned_ += 3;
  }
  emit({Fx::Note, from + Vec3{0, 3, 0}, {}, 1, rgb(0x80b0ff), s.hunt ? "The police are coming for you" : "Police on the way"});
}

void Game::thinkPatrol(Unit& u) {
  Citizen& c = u.citizen;
  u.orders.clear();
  u.target = -1;
  u.alert = Alert::Calm;
  if (u.move != Move::Ground || u.dazed > 0) return;
  if (std::exchange(u.held, false)) { u.wheel = {}; return; }
  const UnitId foe = (tickCount + u.id) % 10 == 0 ? nearestEnemy(u, 20, false) : -1;
  c.wait = length(u.vel) < 1.5f ? c.wait + kTick : std::max(0.f, c.wait - kTick);
  if (foe < 0 && c.wait < 4 && !(u.sinceHit < .2f && u.vitals.health < u.vitals.maxHealth * .6f) && !driveTo(u, c.danger, 14)) return;
  u.wheel = {};
  if (length(u.vel) > 4 && c.wait < 4) { c.danger = u.pos; return; }   // stops first
  const Vec3 scene = c.danger;
  const auto crew = u.riders;
  everyoneOut(u);
  for (UnitId r : crew) { Unit& o = units[size_t(r)]; o.citizen.danger = scene; o.home = u.pos; }
  if (!crew.empty()) heard(units[size_t(crew[0])], u.team == Team::Hunters || standingNow().hunt ? "hunt" : "police", 1);
}

void Game::thinkOfficer(Unit& u) {
  Citizen& c = u.citizen;
  u.orders.clear();
  if (u.move != Move::Ground) return;
  if (u.dazed > 0 || u.vitals.stunned) return;
  if ((tickCount + u.id) % 10 == 0) {
    const Unit* t = unit(u.target);
    if (!t || t->down || !hostile(u.team, t->team) || distXZ(t->pos, u.pos) > 20) u.target = nearestEnemy(u, 45, false);
  }
  Unit* t = unit(u.target);
  if (t && (t->down || !hostile(u.team, t->team))) t = nullptr;
  if (t && u.team == Team::Police && t->vitals.fleeing && !t->def->boss && !t->machine() && t->height < 2.6f) {   // he has had enough: take him in
    if (distXZ(t->pos, u.pos) < 2.2f) {
      shout(t->chest() + Vec3{0, 1.6f, 0}, "ARRESTED!", rgb(0x80b0ff), 1);
      heard(u, "arrest", .7f);
      rules->worldDamage(t->combat, u.combat, 999);
      u.target = -1;
    } else steerTo(u, t->pos, 1.5f);
    return;
  }
  if (t && !u.vitals.fleeing) {
    u.alert = Alert::Fighting;
    c.danger = t->pos;
    if (!u.pending) engage(u, t->id);
    return;
  }
  u.alert = Alert::Calm;
  u.target = -1;
  // Nobody to fight: sees to whoever is hurt, then keeps an eye on the place.
  if ((tickCount + u.id) % 20 == 0) {
    u.fetch = -1;
    float near = 35;
    for (auto& o : units) if (o.active && o.down && (o.citizen.role == Civic::Walker || o.citizen.role == Civic::Officer) && distXZ(o.pos, u.pos) < near) { near = distXZ(o.pos, u.pos); u.fetch = o.id; }
  }
  if (const Unit* o = unit(u.fetch); o && o->down) { steerTo(u, o->pos, 1); return; }
  u.fetch = -1;
  const Vec3 post = c.danger + yawDir(float(u.id) * 2.4f) * 5.f;
  if (length(c.danger) > 0 && distXZ(u.pos, post) > 4 && u.stuck < 1) steerTo(u, post, 2); else moveGround(u, {});
}

// ------------------------------------------------------------------ hurt, and helped

// A blast near somebody who has nothing to do with it.
void Game::bystander(Unit& u, Vec3 from, float k, UnitId by) {
  if (u.sinceHit < 1.5f || k < .3f || u.move != Move::Ground) return;
  u.sinceHit = 0;
  u.hitFlash = 1;
  u.citizen.danger = u.lastSeen = from;
  u.citizen.panic = 8;
  u.citizen.corner = -1;
  const bool team = teamDid(by);
  const Unit* src = unit(by);
  if (rng.chance((team ? .35f : .8f) * k)) { u.lastHitBy = by; rules->worldDamage(u.combat, src ? src->combat : -1, 999); }
  const Vec3 away = normalize(Vec3{u.pos.x - from.x + .01f, 0, u.pos.z - from.z});
  launch(u, away * (5 * k + 2) + Vec3{0, 4, 0});
}

void Game::citizenDown(Unit& u) {
  Citizen& c = u.citizen;
  c.care = c.since = 0;
  c.panic = c.cheer = 0;
  if (!cityOn_ || (c.role != Civic::Walker && c.role != Civic::Officer) || !teamDid(u.lastHitBy)) return;
  if (c.role == Civic::Walker) tally.hurt++;
  deed(c.role == Civic::Walker ? "hurt" : "officer_hurt");
}

// Whoever stands by them for a moment gets them up again.
void Game::tendHurt(Unit& u) {
  Citizen& c = u.citizen;
  c.since += kTick;
  const Unit* by = nullptr;
  float near = 2.2f;
  for (auto& o : units) {
    if (!o.active || o.down || o.machine() || o.vitals.fleeing || (o.team != Team::Heroes && o.citizen.role != Civic::Officer) || std::fabs(o.pos.y - u.pos.y) > 3) continue;
    const float d = distXZ(o.pos, u.pos) - o.radius();
    if (d < near && length(o.vel) < 4) { near = d; by = &o; }
  }
  if (!by || u.move != Move::Ground) {
    c.care = std::max(0.f, c.care - kTick);
    if ((tickCount + u.id) % 90 == 0) heard(u, c.trapped ? "trapped" : "help", .7f);
    if (c.since < kLeftLying || u.move != Move::Ground) return;
    for (auto& o : units) if (o.active && !o.down && (o.team == Team::Heroes || hostile(Team::Heroes, o.team)) && distXZ(o.pos, u.pos) < 30) return;
    u.active = false;   // somebody came for them
    return;
  }
  if ((c.care += kTick) < (c.trapped ? kDigOut : kCareFor)) return;
  rules->renew(u.combat, {u.def->rules, int(u.team), u.pos});
  u.vitals = rules->vitals(u.combat);
  u.down = false; u.dazed = 0; u.target = -1; u.lastHitBy = -1;
  c.trapped = false; c.care = 0;
  startAct(u, Act::GetUp, .4f, u.pos);
  emit({Fx::Heal, u.chest(), {}, 1, rgb(0x80ff90), {}, u.id});
  if (c.role == Civic::Walker) { c.corner = -1; c.wait = 1.5f; c.danger = by->pos; heard(u, "thanks", 1); }
  if (by->team != Team::Heroes) return;
  deed(c.role == Civic::Walker ? "rescue" : "officer");
  if (c.role == Civic::Walker) { tally.saved++; record.saved++; }
  if (by->def->hero && !custom_) learn(units[size_t(by->id)], 5);
}

// ------------------------------------------------------------------ what people think

bool Game::teamDid(UnitId by) const {
  if (by < 0 || by >= int(units.size())) return false;
  const Unit* u = driver(&units[size_t(by)]);
  if (u->empty() && u->lastDriver >= 0) u = &units[size_t(u->lastDriver)];
  return u->team == Team::Heroes;
}

void Game::deed(const std::string& what, float times) {
  const auto i = defs.city.deeds.find(what);
  if (i == defs.city.deeds.end() || !cityOn_) return;
  float& now = record.reputation;
  float points = i->second.points * times;
  points *= std::min(1.f, (points > 0 ? 100 - now : now) / 40);   // hard to be loved by everybody, or by nobody
  now = std::clamp(now + points, 0.f, 100.f);
  for (auto& e : tally.recent) if (e.text == i->second.text && e.age < 6) { e.points += points; e.times++; e.age = 0; return; }
  tally.recent.push_back({i->second.text, points, 0, 1});
  if (tally.recent.size() > 4) tally.recent.erase(tally.recent.begin());
}

void Game::bill(Vec3 at, float millions, UnitId by) {
  if (!cityOn_ || millions <= 0 || outcome != Outcome::Playing) return;
  tally.all += millions;
  if (by >= 0) {
    breakers_.resize(world.buildings.size(), -1);
    const Vec3 v = at * (1 / kVoxel);
    for (size_t i = 0; i < world.buildings.size(); i++) {
      const Building& b = world.buildings[i];
      if (v.x >= float(b.lo.x) - 2 && v.z >= float(b.lo.z) - 2 && v.x <= float(b.hi.x) + 3 && v.z <= float(b.hi.z) + 3) { breakers_[i] = by; break; }
    }
  }
  if (!teamDid(by)) return;
  tally.damage += millions;
  const float owed = std::floor(tally.damage - tally.billed);
  if (owed >= 1) { tally.billed += owed; deed("damage", owed); }
}

// Passers-by talk a little, from the same dice as the heroes' chatter, so that it never changes a battle.
void Game::heard(const Unit& u, const char* when, float chance) {
  const auto i = defs.city.lines.find(when);
  if (i == defs.city.lines.end() || i->second.empty() || time < crowdQuiet_ || !chatter_.chance(chance)) return;
  if (speech.size() > 3 || std::any_of(speech.begin(), speech.end(), [&](const Speech& s) { return s.who == u.id; })) return;
  speech.push_back({u.id, i->second[size_t(chatter_.range(0, int(i->second.size()) - 1))], 0});
  crowdQuiet_ = time + 1.6f;
}

void Game::printHeadline(bool won) {
  if (!cityOn_) return;
  deed(won ? "won" : "lost");
  for (auto& h : defs.city.headlines) {
    if ((h.won && !won) || (h.lost && won) || tally.damage < h.damage || tally.saved < h.saved || tally.hurt < h.hurt) continue;
    headline = h.text[size_t(chatter_.range(0, int(h.text.size()) - 1))];
    for (auto& [key, with] : {std::pair<std::string, std::string>{"{damage}", dollars(tally.damage)}, {"{saved}", std::to_string(tally.saved)}, {"{hurt}", std::to_string(tally.hurt)}})
      for (size_t at; (at = headline.find(key)) != std::string::npos;) headline.replace(at, key.size(), with);
    return;
  }
}

void Game::tickCity() {
  for (auto& e : tally.recent) e.age += kTick;
  tally.recent.erase(std::remove_if(tally.recent.begin(), tally.recent.end(), [](auto& e) { return e.age > 7; }), tally.recent.end());
  if (!cityOn_) return;
  for (size_t i = 0; i < units.size(); i++) if (units[i].active && units[i].down && (units[i].citizen.role == Civic::Walker || units[i].citizen.role == Civic::Officer)) tendHurt(units[i]);
  // People caught under what came down.
  for (size_t i = 0; i < caught_.size(); i++) {
    if (caught_[i].at > time) continue;
    const bool rubble = caught_[i].rubble;
    const Vec3 p = world.nav.nearestWalkable(caught_[i].pos, .5f, 14);
    caught_.erase(caught_.begin() + long(i--));
    if (walkers_.empty() || citySpawned_ >= kMostSpawned || !world.nav.walkable(p, .4f)) continue;
    const float yaw = rng.range(-kPi, kPi);
    Unit* u = unit(spawn(walkers_[size_t(rng.range(0, int(walkers_.size()) - 1))]->id, Team::Civilians, p, yaw));
    if (!u) continue;
    citySpawned_++;
    u->sinceSeen = 99;
    u->citizen.trapped = rubble;
    rules->worldDamage(u->combat, -1, 999);
  }
  if (tickCount % 15 || outcome != Outcome::Playing || cityLife <= 0) return;

  const Standing& s = standingNow();
  // The officers on the street change their minds with everybody else.
  for (auto& u : units) {
    if (!u.here() || u.down) continue;
    const bool officer = u.citizen.role == Civic::Officer || (u.citizen.role == Civic::Patrol && !u.riders.empty());
    const Team side = s.hunt ? Team::Hunters : Team::Police;
    if (!officer || u.team == side) continue;
    u.team = side;
    u.target = -1;
    rules->setTeam(u.combat, int(side));
  }
  for (auto& u : units) if (u.active && u.citizen.role == Civic::Traffic && u.riders.empty()) { u.citizen = {}; u.citizen.left = kTick; }
  // Cars left standing are towed once nobody is about.
  for (auto& u : units) {
    if (!u.active || u.citizen.left <= 0 || !u.empty() || u.down || u.gripped >= 0) continue;
    if ((u.citizen.left += .5f) > 30 && std::none_of(units.begin(), units.end(), [&](const Unit& h) { return h.active && h.team == Team::Heroes && distXZ(h.pos, u.pos) < 45; })) retire(u);
  }
  bool fight = false;
  for (auto& u : units) if (u.active && !u.down && u.sinceHit < 2 && hostile(Team::Heroes, u.team) && u.team != Team::Hunters) { fight = true; scene_ = u.pos; }
  if (fight) heat_ += .5f;
  if (heat_ >= s.wait && calls_ < kMostCalls) { calls_++; heat_ = -s.wait; callPolice(world.nav.nearestWalkable(scene_, 1, 12)); }

  // New faces come in where nobody is looking.
  if ((refill_ -= .5f) > 0) return;
  refill_ = 2;
  const Wanted w = wanted(cityLife);
  int people = 0, cars = 0;
  Vec3 mid;
  int heroes = 0;
  for (auto& u : units) {
    if (!u.active || u.down) continue;
    people += u.citizen.role == Civic::Walker; cars += u.citizen.role == Civic::Traffic;
    if (u.team == Team::Heroes && !u.minion) { mid += u.pos; heroes++; }
  }
  if (!heroes) return;
  mid = mid * (1 / float(heroes));
  if (people < w.walkers * 3 / 4) spawnWalker(mid, 55);
  // A long story gathers a crowd. Those far from everything go home.
  for (auto& u : units) {
    if (people <= w.walkers * 5 / 4) break;
    if (!u.active || u.down || u.citizen.role != Civic::Walker || distXZ(u.pos, mid) < 60) continue;
    retire(u);
    people--;
  }
  if (cars < w.cars) spawnCar(mid, 70);
}

}  // namespace neo
