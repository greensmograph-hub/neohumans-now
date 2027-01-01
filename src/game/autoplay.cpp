// A simple player for the heroes, for demos and for tests that need a whole battle fought.
#include "game/game.h"

namespace neo {

bool autoplay(Game& g, float& next) {
  if (g.time < next) return false;
  next = g.time + .35f;
  for (auto& u : g.units) {
    if (u.team != Team::Heroes || u.down) continue;
    const Unit* best = nullptr;
    float bd = 1e9f;
    for (auto& o : g.units) if (o.active && !o.down && hostile(u.team, o.team)) { const float d = distXZ(o.pos, u.pos); if (d < bd) { bd = d; best = &o; } }
    if (!best) continue;
    Command c;
    c.units = {u.id};
    c.order.target = best->id;
    c.order.pos = best->pos;
    c.order.type = bd > 30 && u.def->travel != Travel::Run && u.def->travel != Travel::Fly ? Order::TravelTo : Order::Attack;
    if (c.order.type == Order::TravelTo) c.order.target = -1;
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
