#include "game/game.h"

namespace neo {

Game::Game(const Defs& d, std::unique_ptr<CombatRules> r, uint32_t seed, MapSpec map) : defs(d), rules(std::move(r)), rng(seed), chatter_(seed ^ 0x5eedu) {
  world.generate(seed, map, &d.habitats);
  units.reserve(kMaxUnits);  // references to units stay valid while others spawn
}

UnitId Game::spawn(const std::string& defId, Team team, Vec3 pos, float yaw, CombatId combat) {
  const UnitDef* d = defs.find(defId);
  if (auto i = summoned_.find(defId); !d && i != summoned_.end()) d = &i->second;
  if (!d || units.size() >= kMaxUnits) return -1;
  Unit u;
  u.id = UnitId(units.size());
  u.def = d;
  u.team = team;
  setHeight(u, d->height);
  if (d->aquatic) pos = world.navWater.nearestWalkable(pos, std::min(u.radius(), 3.f), 40);
  else if (u.scale.usesPaths && !d->flies) pos = world.nav.nearestWalkable(pos, u.radius());
  pos.y = world.floorHeight(pos.x, kCityLevel + .5f, pos.z);
  if (world.waterDepth(pos.x, pos.z) > u.height * d->draught && d->swims) { pos.y = std::max(pos.y, world.waterSurface(pos.x, pos.z) - u.height * d->draught); u.move = Move::Water; }
  u.pos = u.prevPos = u.home = pos;
  u.yaw = u.prevYaw = u.homeYaw = yaw;
  u.think = rng.unit() * .4f;
  u.combat = combat >= 0 ? combat : rules->add({d->rules, int(team), pos});
  u.vitals = rules->vitals(u.combat);
  units.push_back(std::move(u));
  Unit& made = units.back();
  if (team == Team::Heroes) applyCareer(made);
  else if (hostile(Team::Heroes, team)) harden(made);
  if (d->civilian && team == Team::Civilians && world.peopled()) { made.citizen.role = Civic::Walker; made.citizen.aside = rng.range(-.55f, .55f); }
  if (d->seats > 0) {   // the other side brings its own drivers; anything else stands there empty
    if (hostile(Team::Heroes, team)) for (auto& who : d->crew) if (Unit* c = unit(spawn(who, team, pos, yaw))) climbIn(*c, made);
    if (made.riders.empty()) { made.team = Team::Civilians; rules->setTeam(made.combat, int(made.team)); }
  }
  return made.id;
}

void Game::setHeight(Unit& u, float h) {
  u.height = h;
  u.scale = scaleFor(h, u.def->density);
  if (u.def->beam > 0) u.scale.radius = u.def->beam * .5f * h / u.def->height;
  u.scale.treadForce = std::max(u.scale.treadForce, u.def->crush);
}

const PowerDef* Game::slotPower(const Unit& u, int slot) const {
  if (slot < 0 || slot >= kPowerSlots) return nullptr;
  if (u.def->powers.empty()) return rules->arsenal(u.combat, slot);
  return slot < int(u.def->powers.size()) ? rules->power(u.def->powers[size_t(slot)]) : nullptr;
}
const PowerDef* Game::basicPower(const Unit& u) const { if (const Object* o = held(u)) return &o->swing; return u.def->basic.empty() ? rules->arsenal(u.combat, -1) : rules->power(u.def->basic); }

void Game::tellRules() {
  for (auto& u : units) {
    if (!u.active || u.down) continue;
    // Afloat, the whole depth counts. On foot it is how far the water reaches up the body, so a bridge keeps you dry.
    const float water = world.waterDepth(u.pos.x, u.pos.z);
    const float depth = u.move == Move::Water || water <= 0 ? water : std::clamp(world.waterSurface(u.pos.x, u.pos.z) - u.pos.y, 0.f, water);
    const bool travelAir = u.move == Move::Travel && (u.def->travel[size_t(u.trip.style)].motion == Motion::Jet || u.def->travel[size_t(u.trip.style)].motion == Motion::Hover);
    rules->place(u.combat, u.pos, u.yaw, u.move == Move::Air || (u.def->flies && u.move == Move::Dash) || travelAir, underWater(u), depth);
  }
  rules->tick();
  for (auto& u : units) {
    if (!u.active) continue;
    u.vitals = rules->vitals(u.combat);
    if (const float h = u.def->height * u.vitals.size; !u.down && std::fabs(h - u.height) > .01f) setHeight(u, approach(u.height, h, std::max(u.def->height, h) * 2.5f * kTick));
    if (Team(u.vitals.team) != u.team) { u.team = Team(u.vitals.team); u.orders.clear(); u.path.clear(); u.target = -1; u.alert = Alert::Fighting; u.lastSeen = u.pos; if (u.team != Team::Police && u.team != Team::Hunters) u.citizen.role = Civic::None; }
  }
}

void Game::command(const Command& c) {
  if (c.type == Command::Did) { did(c.word); return; }
  if (c.type == Command::Choose) { choose(c.word, c.order.prop); return; }
  if (c.type == Command::PackUp) { packUp(); return; }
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
  if (c.type == Command::CallIn) { callIn(size_t(c.order.power), c.order.pos); return; }
  for (UnitId id : c.units) {
    if (c.type == Command::GetOut) {   // the machine, or one of those in it
      if (id < 0 || id >= int(units.size())) continue;
      if (Unit& u = units[size_t(id)]; u.aboard >= 0) stepOut(u); else if (u.active && !u.down) everyoneOut(u);
      continue;
    }
    if (c.type == Command::PickPerk && id >= 0 && id < int(units.size()) && units[size_t(id)].aboard >= 0) { pickPerk(units[size_t(id)], c.order.power); continue; }
    Unit* u = unit(id);
    if (!u || (u->down && c.type != Command::PickPerk)) continue;
    switch (c.type) {
      case Command::Stop: u->orders.clear(); u->path.clear(); u->pending = nullptr; u->held = false; u->target = -1; if (u->minion) { u->posted = true; u->home = u->pos; } break;
      case Command::Hold: u->orders.clear(); u->path.clear(); u->held = true; break;
      case Command::Crouch: if (u->move == Move::Water) { u->diving = u->crouched = c.on && u->def->dive > 0; break; } u->crouched = c.on && u->scale.usesPaths; break;
      case Command::Land: if (u->move == Move::Air) { u->orders.clear(); u->pathGoal = u->pos; u->held = false; u->crouched = true; } break;
      case Command::PutDown: letGo(*u); break;
      case Command::Follow: if (!u->minion) break; u->orders.clear(); u->path.clear(); u->posted = u->held = u->placed = false; u->target = -1; if (unit(c.order.target)) u->leader = c.order.target; break;
      case Command::PickPerk: pickPerk(*u, c.order.power); break;
      case Command::GetOut: case Command::CallIn: case Command::Did: case Command::Choose: case Command::PackUp: break;   // above
      case Command::Give: {
        Order o = c.order;
        if (o.type == Order::Attack) did("attack", id); else if (o.type == Order::TravelTo) did("cross", id);
        if (spread) {
          float gap = std::max(1.6f, u->radius() * 2.6f);
          if (u->team == Team::Heroes) {
            if (formation == Formation::StayClose) gap = std::max(1.2f, std::min(u->radius() * 1.9f, formationConfig.stayCloseMax * .35f));
            else if (formation == Formation::SpreadOut) gap = std::max(formationConfig.spreadOutMin, u->radius() * 3.f);
          }
          const int wide = n > 10 ? 8 : 4;   // squads go in a broad line
          int row = k / wide, col = k % wide;
          o.pos += side * ((float(col) - float(std::min(n, wide) - 1) * .5f) * gap) - fwd * (float(row) * gap);
        }
        if (u->minion && o.type != Order::UsePower && o.type != Order::Attack) { u->posted = true; u->home = o.pos; }
        k++;
        // A power used now goes in front of what they were doing, which carries on afterwards.
        const bool aside = !c.queue && o.type == Order::UsePower;
        if (!c.queue) {
          if (!aside) u->orders.clear();
          else if (!u->orders.empty() && u->orders.front().type == Order::UsePower) u->orders.pop_front();
          u->path.clear(); u->stuck = 0; u->repathIn = 0; if (!u->pending || u->pendingIn > .1f) u->pending = nullptr;
        } else if (o.type == Order::Attack) {
          if (u->orders.empty() && u->target >= 0 && u->target != o.target) {
            if (const Unit* cur = unit(u->target); cur && !cur->down && hostile(u->team, cur->team)) {
              Order first;
              first.type = Order::Attack;
              first.target = u->target;
              u->orders.push_back(first);
            }
          }
          if (!u->orders.empty() && u->orders.back().type == Order::Attack && u->orders.back().target == o.target) break;
        }
        if (aside) u->orders.push_front(o);
        else { u->held = false; u->orders.push_back(o); }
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
  pathsThisTick_ = wakesThisTick_ = 0;
  tellRules();
  for (size_t i = 0; i < units.size(); i++) {
    Unit& u = units[i];
    if (!u.active) continue;
    u.prevPos = u.pos; u.prevYaw = u.yaw; u.prevPitch = u.pitch; u.prevBank = u.bank;
    u.moveTime += kTick;
    u.hitFlash = std::max(0.f, u.hitFlash - kTick * 6);
    u.sinceHit += kTick;
    u.travelRest = std::max(0.f, u.travelRest - kTick);
    if (u.act != Act::None && (u.actTime += kTick) > u.actLength) u.act = Act::None;
    if (u.down && u.vitals.bleedOut > 0 && u.team == Team::Heroes) {
      const Unit* helper = nullptr;
      bool medic = false;
      for (const auto& o : units) {
        if (!o.active || o.down || o.team != Team::Heroes || o.id == u.id || o.machine() || o.dazed > 0 || o.move == Move::Thrown) continue;
        if (distXZ(o.pos, u.pos) < 2.8f) { helper = &o; if (o.def->id == "field_medic") { medic = true; break; } }
      }
      if (helper) {
        u.reviveProgress += kTick * (medic ? 2.f : 1.f);
        if (u.reviveProgress >= 2.5f) {
          rules->revive(u.combat, helper->combat, .35f);
          u.reviveProgress = 0;
        }
      } else {
        u.reviveProgress = std::max(0.f, u.reviveProgress - kTick * .5f);
      }
    } else if (u.reviveProgress > 0) {
      u.reviveProgress = 0;
    }
    if (!u.down) { perceive(u); u.low = false; think(u); }
    if (u.pending && !u.down && (u.pendingIn -= kTick) <= 0) releasePower(u);
    moveUnit(u);
    disturb(u);
    disturbWater(u);
  }
  tickMachines();
  world.water.tick();
  separate();
  tickStorms();
  tickVolleys();
  tickProjectiles();
  tickObjects();
  while (!propQueue_.empty()) { auto q = std::exchange(propQueue_, {}); for (auto& [i, by] : q) damageProp(i, 1e9f, by); }
  for (auto& p : world.updateStructures()) startFall(std::move(p));
  tickFalling();
  applyCombatEvents();
  const Outcome before = outcome;
  tickMission();
  if (before == Outcome::Playing && outcome != before) settle(outcome == Outcome::Won);
  tickCity();
  tickTeam();
}

uint64_t Game::checksum() const {
  uint64_t h = world.voxels.checksum();
  auto add = [&](float v) { h = (h ^ uint64_t(int64_t(std::lround(v * 1000)))) * 1099511628211ull; };
  for (auto& u : units) { add(u.pos.x); add(u.pos.y); add(u.pos.z); add(u.yaw); add(u.vitals.health); }
  return h ^ world.water.checksum();
}

}  // namespace neo
