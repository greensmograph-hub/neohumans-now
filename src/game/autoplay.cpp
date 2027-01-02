// A simple player for the heroes, for demos and for tests that need a whole battle fought.
#include "game/game.h"

namespace neo {

void autoArmy(Game& g);   // army.cpp

bool autoplay(Game& g, float& next) {
  if (g.time < next) return false;
  next = g.time + .35f;
  autoArmy(g);
  for (auto& u : g.units) {
    if (!u.active || u.team != Team::Heroes || u.down || u.minion) continue;
    if (u.def->hero && perksToPick(g.record.of(u.def->id))) { Command pick; pick.type = Command::PickPerk; pick.units = {u.id}; pick.order.power = 0; g.command(pick); }
    const Unit* best = nullptr;
    float bd = 1e9f;
    for (auto& o : g.units) if (o.active && !o.down && hostile(u.team, o.team) && o.team != Team::Hunters) { const float d = distXZ(o.pos, u.pos); if (d < bd) { bd = d; best = &o; } }
    // Nobody in their face: helps up whoever lies near.
    if (bd > 32 && g.quarry < 0) {   // somebody who has to be stopped comes first
      const Unit* hurt = nullptr;
      float hd = 30;
      for (auto& o : g.units) if (o.active && o.down && o.citizen.role == Civic::Walker && distXZ(o.pos, u.pos) < hd) { hd = distXZ(o.pos, u.pos); hurt = &o; }
      if (hurt) { if (u.orders.empty() || u.orders.front().type != Order::Move) { Command go; go.units = {u.id}; go.order.pos = hurt->pos; g.command(go); } continue; }
    }
    // In the story, go where the chapter wants them when nobody is in their face.
    if (g.inStory() && !g.markers.empty() && (!best || bd > 30)) {
      Command go;
      go.units = {u.id};
      Vec3 to = g.markers[0].at;
      for (auto& m : g.markers) if (!m.guard && distXZ(m.at, u.pos) < distXZ(to, u.pos)) to = m.at;
      if (!g.targets.empty() && distXZ(to, u.pos) < 16) {
        int prop = g.targets[0];
        for (int i : g.targets) if (distXZ(g.world.props[size_t(i)].pos, u.pos) < distXZ(g.world.props[size_t(prop)].pos, u.pos)) prop = i;
        go.order.type = Order::AttackGround; go.order.prop = prop; go.order.pos = g.world.props[size_t(prop)].pos;
      } else { go.order.type = distXZ(to, u.pos) > 45 ? Order::TravelTo : Order::AttackMove; go.order.pos = to; }
      if (u.orders.empty() || u.orders.front().type != go.order.type || distXZ(u.orders.front().pos, go.order.pos) > 6) g.command(go);
      continue;
    }
    // Nobody to fight: to work.
    if (g.rebuilding() && (!best || bd > 25)) {
      if (g.mayChoose()) for (auto& o : g.skirmish()->offers) if (o.why.empty()) { Command pick; pick.type = Command::Choose; pick.word = o.id; g.command(pick); break; }
      int site = -1;
      for (size_t i = 0; i < g.sites.size(); i++) if (!g.sites[i].whole() && (site < 0 || distXZ(g.sites[i].middle(), u.pos) < distXZ(g.sites[size_t(site)].middle(), u.pos))) site = int(i);
      if (site >= 0 && (u.orders.empty() || u.orders.front().type != Order::Mend)) { Command go; go.units = {u.id}; go.order.type = Order::Mend; go.order.prop = site; go.order.pos = g.sites[size_t(site)].middle(); g.command(go); }
      if (site >= 0) continue;
    }
    if (!best) continue;
    Command c;
    c.units = {u.id};
    c.order.target = best->id;
    c.order.pos = best->pos;
    c.order.type = Order::Attack;
    // Strong ones use what the street offers.
    const int lift = g.held(u) || g.time < u.nextGrab || bd < 9 ? -1 : g.nearestLiftable(u, 3.5f + u.radius(), .5f);
    if (!u.orders.empty() && u.orders.front().type == Order::Grab) continue;
    if (lift >= 0) { u.nextGrab = g.time + 25; c.order.type = Order::Grab; c.order.prop = lift; c.order.target = -1; c.order.pos = g.world.props[size_t(lift)].pos; g.command(c); continue; }
    if (const Object* o = g.held(u); o && bd > 3 && bd < g.throwRange(*o)) { c.order.type = Order::Throw; g.command(c); continue; }
    for (int s = 0; s < kPowerSlots; s++) {
      const PowerDef* p = g.slotPower(u, s);
      if (!p || !g.rules->canUse(u.combat, *p) || bd > p->range + 2 || (p->shape == PowerShape::Ward && g.vitals(u).health > g.vitals(u).maxHealth * .7f)) continue;
      if (g.rng.chance(.5f)) { c.order.type = Order::UsePower; c.order.power = s; c.order.target = best->id; break; }
    }
    if (c.order.type == Order::Attack && !u.orders.empty() && u.orders.front().type == Order::Attack && u.orders.front().target == best->id) continue;
    if (!u.orders.empty() && u.orders.front().type == Order::UsePower) continue;
    g.command(c);
  }
  return true;
}

}  // namespace neo
