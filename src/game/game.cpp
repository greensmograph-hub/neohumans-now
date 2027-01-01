#include "game/game.h"

namespace neo {

Game::Game(const Defs& d, std::unique_ptr<CombatRules> r, uint32_t seed) : defs(d), rules(std::move(r)), rng(seed) {
  world.generate(seed);
  units.reserve(512);  // references to units stay valid while others spawn
}

UnitId Game::spawn(const std::string& defId, Team team, Vec3 pos, float yaw) {
  const UnitDef* d = defs.find(defId);
  if (!d || units.size() >= 512) return -1;
  Unit u;
  u.id = UnitId(units.size());
  u.def = d;
  u.team = team;
  setHeight(u, d->height);
  CombatStats s;
  s.health = d->health; s.energy = d->energy; s.armor = d->armor; s.regen = d->regen; s.mass = u.scale.mass; s.powers = d->powers;
  u.combat = rules->add(s);
  if (d->aquatic) pos = world.navWater.nearestWalkable(pos, std::min(u.radius(), 3.f), 40);
  else if (u.scale.usesPaths && !d->flies) pos = world.nav.nearestWalkable(pos, u.radius());
  pos.y = world.floorHeight(pos.x, kCityLevel + .5f, pos.z);
  if (world.waterDepth(pos.x, pos.z) > u.height * d->draught && d->swims) { pos.y = std::max(pos.y, world.waterSurface(pos.x, pos.z) - u.height * d->draught); u.move = Move::Water; }
  u.pos = u.prevPos = u.home = pos;
  u.yaw = u.prevYaw = u.homeYaw = yaw;
  u.think = rng.unit() * .4f;
  units.push_back(std::move(u));
  return units.back().id;
}

void Game::setHeight(Unit& u, float h) {
  u.height = h;
  u.scale = scaleFor(h, u.def->density);
  if (u.def->beam > 0) u.scale.radius = u.def->beam * .5f * h / u.def->height;
}

const PowerDef* Game::slotPower(const Unit& u, int slot) const { return slot >= 0 && slot < int(u.def->powers.size()) ? rules->power(u.def->powers[size_t(slot)]) : nullptr; }

void Game::command(const Command& c) {
  // Spread a group order out so that everyone does not aim for one spot.
  const int n = int(c.units.size());
  const bool spread = c.type == Command::Give && n > 1 && (c.order.type == Order::Move || c.order.type == Order::AttackMove || c.order.type == Order::TravelTo);
  Vec3 mid;
  int alive = 0;
  for (UnitId id : c.units) if (Unit* u = unit(id)) { mid += u->pos; alive++; }
  if (alive) mid = mid * (1 / float(alive));
  Vec3 fwd = normalize(Vec3{c.order.pos.x - mid.x, 0, c.order.pos.z - mid.z});
  Vec3 side{fwd.z, 0, -fwd.x};
  int k = 0;
  for (UnitId id : c.units) {
    Unit* u = unit(id);
    if (!u || u->down) continue;
    switch (c.type) {
      case Command::Stop: u->orders.clear(); u->path.clear(); u->pending = nullptr; u->held = false; u->target = -1; break;
      case Command::Hold: u->orders.clear(); u->path.clear(); u->held = true; break;
      case Command::Crouch: if (u->move == Move::Water) { u->diving = u->crouched = c.on && u->def->dive > 0; break; } u->crouched = c.on && u->scale.usesPaths; break;
      case Command::Land: if (u->move == Move::Air) { u->orders.clear(); u->pathGoal = u->pos; u->held = false; u->crouched = true; } break;
      case Command::Give: {
        Order o = c.order;
        if (spread) { float gap = std::max(1.6f, u->radius() * 2.6f); int row = k / 4, col = k % 4; o.pos += side * ((float(col) - float(std::min(n, 4) - 1) * .5f) * gap) - fwd * (float(row) * gap); }
        k++;
        if (!c.queue) { u->orders.clear(); u->path.clear(); u->stuck = 0; if (!u->pending || u->pendingIn > .1f) u->pending = nullptr; }
        u->held = false;
        u->orders.push_back(o);
        // Act in this very tick rather than waiting for the next thought.
        if (!c.queue && o.type != Order::UsePower) faceTowards(*u, o.pos, 2);
        break;
      }
    }
  }
}

void Game::tick() {
  tickCount++;
  time += kTick;
  pathsThisTick_ = 0;
  rules->tick(kTick);
  for (size_t i = 0; i < units.size(); i++) {
    Unit& u = units[i];
    if (!u.active) continue;
    u.prevPos = u.pos; u.prevYaw = u.yaw; u.prevPitch = u.pitch; u.prevBank = u.bank;
    u.moveTime += kTick;
    u.hitFlash = std::max(0.f, u.hitFlash - kTick * 6);
    u.sinceHit += kTick;
    if (u.act != Act::None && (u.actTime += kTick) > u.actLength) u.act = Act::None;
    if (!u.down) { perceive(u); think(u); }
    if (u.pending && !u.down && (u.pendingIn -= kTick) <= 0) releasePower(u);
    moveUnit(u);
    disturbWater(u);
  }
  world.water.tick();
  separate();
  tickStorms();
  tickProjectiles();
  while (!propQueue_.empty()) { auto q = std::exchange(propQueue_, {}); for (auto& [i, by] : q) damageProp(i, 1e9f, by); }
  for (auto& p : world.updateStructures()) {
    FallingPiece f;
    f.id = nextPiece_++;
    f.pos = f.prevPos = Vec3{float(p.origin.x), float(p.origin.y), float(p.origin.z)} * kVoxel;
    const float cx = f.pos.x + float(p.volume.nx) * kVoxel * .5f, cz = f.pos.z + float(p.volume.nz) * kVoxel * .5f;
    f.bottom = world.groundHeight(cx, cz);
    if (p.voxels > 400) emit({Fx::Collapse, {cx, f.pos.y, cz}, {}, std::sqrt(float(p.voxels)) * .1f});
    f.piece = std::move(p);
    falling.push_back(std::move(f));
  }
  tickFalling();
  applyCombatEvents();
  tickMission();
}

uint64_t Game::checksum() const {
  uint64_t h = world.voxels.checksum();
  auto add = [&](float v) { h = (h ^ uint64_t(int64_t(std::lround(v * 1000)))) * 1099511628211ull; };
  for (auto& u : units) { add(u.pos.x); add(u.pos.y); add(u.pos.z); add(u.yaw); add(rules->vitals(u.combat).health); }
  return h ^ world.water.checksum();
}

}  // namespace neo
