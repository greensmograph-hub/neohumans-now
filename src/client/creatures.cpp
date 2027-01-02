// Creatures in the battle: getting them ready, and turning what the simulation says a unit is doing into
// what its body does.
#include "client/client.h"

namespace neo {

void Client::enlistAll() { const std::vector<Beast> all = bestiary_.all(); for (auto& b : all) enlistCreature(b); }

std::string Client::enlistCreature(const Beast& b) {
  bestiary_.put(b);
  const BeastKind* k = bestiary_.kind(*r_, b.id);
  const BeastNature n = natureOf(combatData_, k->recipe, k->shape);
  natures_[b.id] = n;
  return enlistBeast(combatData_, defs_, beastLooks_, b, n);
}

void Client::unleash(const std::string& unit, int count) {
  const UnitDef* d = defs_.find(unit);
  const BeastKind* k = d ? creatureOf(*d) : nullptr;
  if (!k || !game_ || game_->units.empty()) return;
  Vec3 c = game_->units[0].pos;
  const float room = std::max(k->shape.skeleton.length * k->scale(d->height), 1.2f) * .8f, away = std::min(16 + room * 1.5f, 60.f);
  if (natures_[k->recipe.id].waterOnly) {     // the nearest water deep enough to swim in, whatever the map
    const Vec3 from = c;
    float best = 1e9f;
    for (float z = 4; z < kWorldSize; z += 4) for (float x = 4; x < kWorldSize; x += 4) {
      const float deep = game_->world.waterDepth(x, z), cost = distXZ(from, {x, 0, z}) - std::min(deep, 6.f) * 12;   // deep is worth a detour
      if (deep > 1.2f && cost < best) { best = cost; c = {x, 0, z}; }
    }
  } else c.z -= away;
  const int across = std::max(1, int(std::ceil(std::sqrt(float(count) * 2))));
  for (int i = 0; i < count; i++) {
    Vec3 p = c + Vec3{(float(i % across) - float(across - 1) * .5f) * room * 1.3f, 0, -float(i / across) * room * 1.6f};
    if (d->height < 5 && !natures_[k->recipe.id].waterOnly) p = game_->world.nav.nearestWalkable(p, .4f);
    if (Unit* u = game_->unit(game_->spawn(unit, Team::Monsters, p, 0))) { u->alert = Alert::Fighting; u->target = 0; }
  }
}

const BeastKind* Client::creatureOf(const UnitDef& d) {
  static const std::string tag = "creature:";
  return d.body.rfind(tag, 0) == 0 ? bestiary_.kind(*r_, d.body.substr(tag.size())) : nullptr;
}

void Client::drawCreature(const Unit& u, UnitView& v, const BeastKind& k, const BeastLight& l, float alpha, float dt) {
  BeastDoing d;
  d.pos = lerp(u.prevPos, u.pos, alpha);
  d.vel = u.vel;
  d.yaw = u.prevYaw + wrapAngle(u.yaw - u.prevYaw) * alpha;
  d.bank = lerp(u.prevBank, u.bank, alpha);
  d.pitch = lerp(u.prevPitch, u.pitch, alpha) * .5f;   // people fly head first, animals level
  d.scale = k.scale(u.height);
  static constexpr BeastMode modes[] = {BeastMode::Ground, BeastMode::Air, BeastMode::Water, BeastMode::Thrown, BeastMode::Leap, BeastMode::Dash, BeastMode::Ground};
  d.mode = u.move == Move::Travel && u.trip.airborne ? BeastMode::Leap : modes[size_t(u.move)];
  if (d.mode == BeastMode::Water || d.mode == BeastMode::Thrown) d.pitch = 0;
  if (u.move == Move::Thrown && u.hardThrown) d.tumble = u.moveTime * 7 / std::sqrt(std::max(u.scale.ratio, .5f));
  d.leap = u.move == Move::Travel ? clamp01(u.trip.phaseTime / std::max(u.trip.length, .01f)) : clamp01(u.leapTime / std::max(u.leapLength, .01f));
  d.down = u.down || u.dazed > .25f;
  d.crouched = u.crouched || u.low; d.alert = u.alert == Alert::Fighting;
  d.time = time_; d.dt = dt; d.seed = float(u.id);
  d.combo = u.combo;

  // What sort of blow is on its way. Remembered, because the unit forgets once it has landed.
  const BeastNature& n = natures_[k.recipe.id];
  const PowerDef* p = u.pending ? u.pending : u.move == Move::Dash || u.move == Move::Leap ? u.moving : nullptr;
  if (p) {
    v.beastAct = actFor(n, p->rule);
    if (v.beastAct == BeastAct::None) switch (p->shape) {
      case PowerShape::Strike: v.beastAct = n.weapons.empty() ? BeastAct::Bite : n.weapons[0].act; break;
      case PowerShape::Burst: case PowerShape::LeapSlam: v.beastAct = BeastAct::Slam; break;
      case PowerShape::Hurl: v.beastAct = BeastAct::Claw; break;
      case PowerShape::Dash: v.beastAct = BeastAct::Gore; break;
      case PowerShape::Ward: v.beastAct = BeastAct::Roar; break;
      default: v.beastAct = BeastAct::Breath; break;
    }
    v.windup = std::max(p->windup, .05f);
  }
  if (u.move == Move::Dash && u.moving) { d.act = v.beastAct; d.actAt = .3f; }
  else if (u.act != Act::None && u.act != Act::GetUp) {
    d.act = v.beastAct;
    const float rest = std::max(u.actLength - v.windup, .05f);
    d.actAt = u.actTime < v.windup ? .28f * u.actTime / v.windup : .28f + .72f * (u.actTime - v.windup) / rest;   // the blow lands at .28
  }
  const World& w = game_->world;
  d.ctx = &w;
  d.ground = [](const void* c, float x, float y, float z) { return static_cast<const World*>(c)->floorHeight(x, y, z); };
  if (v.fresh) v.beast.reset();
  drawBeast(*r_, k, v.beast, d, l);
}

}  // namespace neo
