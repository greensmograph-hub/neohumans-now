// Cars, tanks, aircraft and walking machines: see src/game/machines.cpp.
#include "game_fixture.h"
#include "world/terrain.h"

namespace {
struct Stage {
  std::unique_ptr<Game> g = newGame(3);
  Vec3 at;
  Stage() {
    // A clear stretch of road, with the parked cars towed away.
    at = {Layout::streetX[1], 0, 138};
    for (size_t i = 0; i < g->world.props.size(); i++) if (distXZ(g->world.props[i].pos, at) < 60) g->world.killProp(i);
  }
  UnitId put(const char* who, Team t, Vec3 off, float yaw = 0) { Vec3 p = at + off; p.y = g->world.groundHeight(p.x, p.z); return g->spawn(who, t, p, yaw); }
  Unit& u(UnitId id) { return g->units[size_t(id)]; }
};
Order board(UnitId m) { Order o; o.type = Order::Board; o.target = m; return o; }
Order attack(UnitId m) { Order o; o.type = Order::Attack; o.target = m; return o; }
Order grab(UnitId m) { Order o; o.type = Order::Grab; o.target = m; return o; }
}  // namespace

TEST(a_driver_gets_in_drives_and_gets_out) {
  Stage s;
  const UnitId h = s.put("quickstep", Team::Heroes, {3, 0, 0}), car = s.put("sedan", Team::Civilians, {});
  CHECK(s.u(car).empty() && s.u(car).team == Team::Civilians);
  order(*s.g, h, board(car));
  run(*s.g, 1);
  CHECK(s.u(h).aboard == car && !s.u(h).active && s.u(h).here());
  CHECK(s.u(car).team == Team::Heroes);
  const Vec3 to = s.at + Vec3{0, 0, -45};
  order(*s.g, car, moveTo(to));
  float top = 0;
  for (int i = 0; i < 150; i++) { s.g->tick(); s.g->takeFx(); top = std::max(top, length(s.u(car).vel)); }
  CHECK(top > 12);
  CHECK(distXZ(s.u(car).pos, to) < 4);
  CHECK(length(s.u(car).vel) < 1);
  CHECK(distXZ(s.u(h).pos, s.u(car).pos) < .1f);
  Command c; c.type = Command::GetOut; c.units = {car};
  s.g->command(c);
  CHECK(s.u(h).active && s.u(h).aboard < 0 && distXZ(s.u(h).pos, s.u(car).pos) > 1);
  CHECK(s.u(car).empty() && s.u(car).team == Team::Civilians);
}

TEST(a_car_turns_in_an_arc_and_a_tank_on_the_spot) {
  Stage s;
  for (const char* what : {"sedan", "tank"}) {
    const UnitId m = s.put(what, Team::Civilians, {}), h = s.put("quickstep", Team::Heroes, {3, 0, 0});
    order(*s.g, h, board(m));
    run(*s.g, 1);
    CHECK(s.u(h).aboard == m);
    const Vec3 from = s.u(m).pos;
    const float yaw = s.u(m).yaw;
    order(*s.g, m, moveTo(from + Vec3{0, 0, -20}));   // straight behind it
    float swept = 0, far = 0;
    for (int i = 0; i < 240; i++) { s.g->tick(); s.g->takeFx(); swept = std::max(swept, std::fabs(wrapAngle(s.u(m).yaw - yaw))); if (swept < 2) far = std::max(far, distXZ(from, s.u(m).pos)); }
    CHECK(distXZ(s.u(m).pos, from + Vec3{0, 0, -20}) < 6);
    if (std::string(what) == "tank") CHECK(far < 2); else CHECK(far > 1);
    s.u(m).active = s.u(h).active = false;
  }
}

TEST(a_parked_car_can_be_taken) {
  Stage s;
  Prop p; p.type = PropType::Van; p.pos = s.at; p.yaw = .3f; p.hp = propDef(p.type).hp; p.tint = rgb(0x2050a0);
  s.g->world.addProp(p);
  const int i = int(s.g->world.props.size()) - 1;
  const UnitId h = s.put("quickstep", Team::Heroes, {4, 0, 0});
  Order o; o.type = Order::Board; o.prop = i;
  order(*s.g, h, o);
  run(*s.g, 1.5f);
  CHECK(!s.g->world.props[size_t(i)].alive);
  const Unit* m = s.g->machineOf(s.u(h));
  CHECK(m && m->def->id == "van" && distXZ(m->pos, s.at) < 1.5f);
  if (m) CHECK(m->tint.b == 0xa0);
}

TEST(size_decides_who_fits) {
  Stage s;
  const UnitId car = s.put("sedan", Team::Civilians, {}), bike = s.put("motorcycle", Team::Civilians, {0, 0, 8}), jack = s.put("scrapjack", Team::Villains, {0, 0, 30}), big = s.put("big_monday", Team::Heroes, {3, 0, 0});
  CHECK(!s.g->mayBoard(s.u(jack), *s.u(car).def));
  CHECK(!s.g->mayBoard(s.u(bike), *s.u(car).def));
  CHECK(s.g->mayBoard(s.u(big), *s.u(car).def));
  CHECK(s.g->mayBoard(s.u(big), *s.u(bike).def));
}

TEST(seats_fill_up_and_the_next_one_drives) {
  Stage s;
  const UnitId bike = s.put("motorcycle", Team::Civilians, {});
  const UnitId a = s.put("quickstep", Team::Heroes, {2, 0, 0}), b = s.put("guywire", Team::Heroes, {-2, 0, 0}), c = s.put("skylance", Team::Heroes, {2, 0, 3});
  for (UnitId h : {a, b, c}) { order(*s.g, h, board(bike)); run(*s.g, 1.2f); }
  CHECK(s.u(bike).riders.size() == 2 && s.u(c).aboard < 0);
  Command out; out.type = Command::GetOut; out.units = {a};
  s.g->command(out);
  CHECK(s.u(a).active && s.u(bike).riders.size() == 1 && s.u(bike).riders[0] == b && s.u(bike).team == Team::Heroes);
}

TEST(a_hero_takes_a_truck_from_its_crew) {
  int won = 0;
  for (int k = 0; k < 4; k++) {
    Stage s;
    s.g->rng = Rng(uint64_t(k) + 1);
    const UnitId truck = s.put("gun_truck", Team::Villains, {}), h = s.put("big_monday", Team::Heroes, {5, 0, float(k)});
    CHECK(s.u(truck).riders.size() == 2 && s.u(truck).team == Team::Villains);
    const auto crew = s.u(truck).riders;
    order(*s.g, h, board(truck));
    bool clung = false;
    for (int i = 0; i < 300 && s.u(h).aboard < 0; i++) { s.g->tick(); s.g->takeFx(); clung |= s.u(h).clinging == truck; }
    CHECK(clung);
    if (s.u(h).aboard != truck) continue;
    won++;
    CHECK(s.u(truck).team == Team::Heroes);
    for (UnitId r : crew) CHECK(s.u(r).aboard < 0 && s.u(r).active);
  }
  CHECK(won >= 3);
}

TEST(a_wreck_throws_its_crew_out) {
  Stage s;
  const UnitId truck = s.put("gun_truck", Team::Villains, {});
  const auto crew = s.u(truck).riders;
  s.g->rules->worldDamage(s.u(truck).combat, -1, 5000);
  run(*s.g, .2f);
  CHECK(s.u(truck).down && s.u(truck).riders.empty());
  for (UnitId r : crew) CHECK(s.u(r).active && s.u(r).aboard < 0 && !s.u(r).down && s.u(r).team == Team::Villains);
  run(*s.g, 2);
  for (UnitId r : crew) CHECK(s.g->world.inBounds(s.u(r).pos));
}

TEST(running_people_over_hurts_enemies_and_not_friends) {
  Stage s;
  const UnitId car = s.put("sedan", Team::Civilians, {}, kPi), h = s.put("quickstep", Team::Heroes, {3, 0, 0});
  order(*s.g, h, board(car));
  run(*s.g, 1);
  const UnitId foe = s.put("thug", Team::Villains, {0, 0, -28}), mate = s.put("guywire", Team::Heroes, {0, 0, -14});
  const float before = s.g->rules->vitals(s.u(mate).combat).health, was = s.g->rules->vitals(s.u(foe).combat).health;
  s.u(foe).def = s.g->defs.find("thug");
  order(*s.g, car, attack(foe));
  run(*s.g, 4);
  CHECK(s.u(foe).down || s.g->rules->vitals(s.u(foe).combat).health < was);
  CHECK(s.g->rules->vitals(s.u(mate).combat).health >= before);
}

TEST(a_strong_hero_throws_a_truck_with_the_crew_in_it) {
  Stage s;
  const UnitId truck = s.put("gun_truck", Team::Villains, {}), bike = s.put("motorcycle", Team::Civilians, {0, 0, -14}), big = s.put("big_monday", Team::Heroes, {4, 0, 0}), tank = s.put("tank", Team::Civilians, {0, 0, 25});
  CHECK(s.g->canLift(s.u(big), s.u(truck)) && s.g->canLift(s.u(big), s.u(bike)) && !s.g->canLift(s.u(big), s.u(tank)));
  order(*s.g, big, grab(truck));
  run(*s.g, .8f);
  CHECK(s.u(truck).gripped >= 0 && s.g->held(s.u(big)) && s.u(truck).riders.size() == 2);
  const float was = s.g->rules->vitals(s.u(truck).combat).health;
  Order t; t.type = Order::Throw; t.pos = s.at + Vec3{0, 0, -30};
  order(*s.g, big, t);
  run(*s.g, 3);
  CHECK(s.u(truck).gripped < 0);
  CHECK(distXZ(s.u(truck).pos, s.at) > 10);
  CHECK(s.g->rules->vitals(s.u(truck).combat).health < was);
  CHECK(!s.g->held(s.u(big)));
}

TEST(a_mecha_walks_fights_and_ejects) {
  Stage s;
  const UnitId sunday = s.put("sunday", Team::Civilians, {}), h = s.put("quickstep", Team::Heroes, {3, 0, 0});
  order(*s.g, h, board(sunday));
  run(*s.g, 1.5f);
  CHECK(s.u(h).aboard == sunday);
  const UnitId foe = s.put("enforcer", Team::Villains, {0, 0, -18});
  order(*s.g, sunday, attack(foe));
  run(*s.g, 6);
  CHECK(s.u(foe).down || s.g->rules->vitals(s.u(foe).combat).health < s.g->rules->vitals(s.u(foe).combat).maxHealth);
  s.g->rules->worldDamage(s.u(sunday).combat, -1, 9000);
  run(*s.g, .2f);
  CHECK(s.u(sunday).down && s.u(h).active && !s.u(h).down);
}

TEST(the_helicopter_flies_and_shoots) {
  Stage s;
  const UnitId heli = s.put("helicopter", Team::Villains, {0, 0, -35}), h = s.put("big_monday", Team::Heroes, {});
  const float was = s.g->rules->vitals(s.u(h).combat).health;
  s.u(heli).alert = Alert::Fighting; s.u(heli).target = h;
  float low = was;
  for (int i = 0; i < 180; i++) { s.g->tick(); s.g->takeFx(); low = std::min(low, s.u(h).vitals.health); }
  CHECK(s.u(heli).move == Move::Air && s.u(heli).pos.y > s.g->world.groundHeight(s.u(heli).pos.x, s.u(heli).pos.z) + 5);
  CHECK(low < was);
}

TEST(a_battle_with_machines_repeats_exactly) {
  uint64_t sum[2];
  for (int k = 0; k < 2; k++) {
    Stage s;
    const UnitId car = s.put("long_bonnet", Team::Civilians, {}), h = s.put("quickstep", Team::Heroes, {3, 0, 0});
    s.put("gun_truck", Team::Villains, {0, 0, -40}); s.put("tank", Team::Villains, {0, 0, -60}); s.put("strider", Team::Villains, {4, 0, -30});
    order(*s.g, h, board(car));
    Order a; a.type = Order::AttackMove; a.pos = s.at + Vec3{0, 0, -50};
    run(*s.g, 1);
    order(*s.g, car, a);
    run(*s.g, 12);
    sum[k] = s.g->checksum();
  }
  CHECK(sum[0] == sum[1]);
}
