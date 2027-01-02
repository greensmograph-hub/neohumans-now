// Picking up, swinging, throwing and hiding behind things.
#include <cstdlib>
#include "game_fixture.h"
#include "world/terrain.h"

static const bool kVerbose = std::getenv("NEO_VERBOSE") != nullptr;
static const Vec3 kOpen{Layout::streetX[1], 0, 138};   // the middle of a street
static size_t put(Game& g, PropType t, Vec3 at) { Prop p; p.type = t; p.pos = at; p.pos.y = kCityLevel + .5f; p.hp = propDef(t).hp; g.world.addProp(p); return g.world.props.size() - 1; }
static void clearStreet(Game& g, Vec3 c, float r) { for (size_t i = 0; i < g.world.props.size(); i++) if (distXZ(g.world.props[i].pos, c) < r) g.world.killProp(i); }
static Order grab(const Game& g, size_t prop) { Order o; o.type = Order::Grab; o.prop = int(prop); o.pos = g.world.props[prop].pos; return o; }
static Order fling(Vec3 at, UnitId t = -1) { Order o; o.type = Order::Throw; o.pos = at; o.target = t; return o; }

TEST(strength_and_size_decide_who_lifts_what) {
  auto g = newGame();
  auto can = [&](const char* who, PropType t) { const UnitId id = g->spawn(who, Team::Heroes, kOpen); Prop p; p.type = t; return g->canLift(*g->unit(id), p); };
  CHECK(can("thug", PropType::TrashCan) && can("thug", PropType::Bench) && !can("thug", PropType::Sedan) && !can("thug", PropType::Lamp));
  CHECK(can("enforcer", PropType::Lamp) && !can("enforcer", PropType::Van));
  CHECK(can("big_monday", PropType::Van) && can("big_monday", PropType::Tree) && can("big_monday", PropType::Rock));
  CHECK(can("old_brine", PropType::Van) && !can("big_monday", PropType::Bush));
}
TEST(a_car_is_picked_up_carried_and_thrown) {
  auto g = newGame();
  clearStreet(*g, kOpen, 40);
  const UnitId id = g->spawn("big_monday", Team::Heroes, kOpen);
  const size_t car = put(*g, PropType::Van, kOpen + Vec3{0, 0, -8});
  order(*g, id, grab(*g, car));
  run(*g, 2);
  Unit& u = *g->unit(id);
  CHECK(g->held(u) && !g->world.props[car].alive);
  CHECK(u.vitals.speed < .99f && u.vitals.speed > .4f);   // heavy, but not a crawl
  const UnitId foe = g->spawn("enforcer", Team::Villains, kOpen + Vec3{0, 0, -24});
  const float health = g->vitals(*g->unit(foe)).health;
  order(*g, id, fling({}, foe));
  run(*g, 2);
  CHECK(!g->held(u) && u.holding < 0 && g->objects.empty());
  CHECK(g->vitals(*g->unit(foe)).health < health * .8f || g->unit(foe)->down);
  run(*g, .5f);
  CHECK(u.vitals.speed > .9f);
}
TEST(too_heavy_stays_where_it_is) {
  auto g = newGame();
  const UnitId id = g->spawn("thug", Team::Heroes, kOpen);
  const size_t car = put(*g, PropType::Sedan, kOpen + Vec3{0, 0, -5});
  order(*g, id, grab(*g, car));
  run(*g, 2);
  CHECK(!g->held(*g->unit(id)) && g->world.props[car].alive && g->unit(id)->orders.empty());
}
TEST(a_rock_can_be_put_down_and_used_again) {
  auto g = newGame();
  clearStreet(*g, kOpen, 40);
  const UnitId id = g->spawn("big_monday", Team::Heroes, kOpen);
  for (int i = 0; i < 2; i++) {
    const size_t rock = i ? g->world.props.size() - 1 : put(*g, PropType::Rock, kOpen + Vec3{0, 0, -4});
    CHECK(g->world.props[rock].type == PropType::Rock && g->world.props[rock].alive);
    order(*g, id, grab(*g, rock));
    run(*g, 1.5f);
    CHECK(g->held(*g->unit(id)));
    Command c; c.type = Command::PutDown; c.units = {id};
    g->command(c);
    run(*g, 1);
    CHECK(!g->held(*g->unit(id)) && g->objects.empty());
  }
}
TEST(a_tree_sweeps_everyone_in_front) {
  auto g = newGame();
  clearStreet(*g, kOpen, 40);
  const UnitId id = g->spawn("big_monday", Team::Heroes, kOpen);
  const size_t tree = put(*g, PropType::Tree, kOpen + Vec3{0, 0, 3});
  order(*g, id, grab(*g, tree));
  run(*g, 1);
  CHECK(g->held(*g->unit(id)) && g->held(*g->unit(id))->club);
  std::vector<UnitId> foes;
  for (int i = -1; i <= 1; i++) foes.push_back(g->spawn("thug", Team::Villains, kOpen + Vec3{float(i) * 2, 0, -5}));
  Order o; o.type = Order::Attack; o.target = foes[1];
  order(*g, id, o);
  std::vector<bool> flew(3);
  for (int i = 0; i < 60; i++) { g->tick(); g->takeFx(); for (size_t k = 0; k < 3; k++) flew[k] = flew[k] || g->unit(foes[k])->down || g->unit(foes[k])->hardThrown; }
  CHECK(int(flew[0]) + int(flew[1]) + int(flew[2]) >= 2);
}
TEST(a_piece_of_wall_comes_out_and_the_hole_stays) {
  auto g = newGame();
  const Building* b = nullptr;
  for (auto& k : g->world.buildings) if (k.kind != "bank") { b = &k; break; }
  const Vec3 side{float(b->lo.x) * kVoxel - 2, 0, float(b->lo.z + b->hi.z) * kVoxel * .5f};
  const UnitId id = g->spawn("big_monday", Team::Heroes, side);
  const uint64_t before = g->world.voxels.checksum();
  Order o; o.type = Order::Grab; o.pos = side + Vec3{6, kCityLevel + 1, 0};
  order(*g, id, o);
  run(*g, 2);
  const Object* k = g->held(*g->unit(id));
  CHECK(k && k->chunk && k->lump.tonnes > .1f && k->lump.tonnes < 16);
  CHECK(g->world.voxels.checksum() != before);
  if (k && kVerbose) std::printf("  Big Monday tore out %.1f t of %s\n", double(k->lump.tonnes), k->lump.material.c_str());
}
TEST(a_kaiju_takes_the_top_of_a_building_and_throws_it) {
  auto g = newGame();
  float most = 0;
  for (auto& b : g->world.buildings) {
    const Vec3 lo = Vec3{float(b.lo.x), 0, float(b.lo.z)} * kVoxel, hi = Vec3{float(b.hi.x), 0, float(b.hi.z)} * kVoxel;
    if (float(b.hi.y - b.lo.y) * kVoxel < 9 || b.kind == "bank" || std::max(hi.x - lo.x, hi.z - lo.z) > 30) continue;
    const UnitId id = g->spawn("old_brine", Team::Heroes, {(lo.x + hi.x) * .5f, 0, hi.z + 7});
    Unit& u = *g->unit(id);
    Order o; o.type = Order::Grab; o.pos = {(lo.x + hi.x) * .5f, 0, (lo.z + hi.z) * .5f};
    o.pos.y = g->world.voxels.topBelow(o.pos.x, 60, o.pos.z);   // where a click on the roof lands
    order(*g, id, o);
    run(*g, 2.5f);
    const Object* k = g->held(u);
    CHECK(k && k->chunk);
    if (!k) break;
    most = k->lump.tonnes;
    if (kVerbose) std::printf("  Old Brine took %.0f t, %.0f x %.0f x %.0f m, off a %s\n", double(most), double(k->box.x), double(k->box.y), double(k->box.z), b.kind.c_str());
    const uint64_t before = g->world.voxels.checksum();
    order(*g, id, fling(u.pos + Vec3{u.pos.x > 128 ? -50.f : 50.f, 0, 0}));
    run(*g, 5);
    CHECK(!g->held(u) && g->objects.empty() && g->world.voxels.checksum() != before);
    break;
  }
  CHECK(most > 25);
}
TEST(a_raised_car_and_a_parked_van_stop_shots) {
  enum Kind { Open, BehindFriend, BehindVan };
  auto hurt = [](Kind kind) {
    auto g = newGame();
    clearStreet(*g, kOpen, 60);
    const UnitId id = g->spawn("big_monday", Team::Heroes, kOpen + Vec3{0, 0, kind == BehindFriend ? 0 : 25.f}), pal = g->spawn("madame_static", Team::Heroes, kOpen + Vec3{0, 0, 1.8f});
    if (kind == BehindFriend) {
      order(*g, id, grab(*g, put(*g, PropType::Van, kOpen + Vec3{0, 0, 3})));
      run(*g, 1);
      Command c; c.type = Command::Hold; c.units = {id};
      g->command(c);
    } else if (kind == BehindVan) { Prop p; p.type = PropType::Van; p.yaw = kPi / 2; p.pos = kOpen + Vec3{0, kCityLevel + .5f, 0}; p.hp = 1000; g->world.addProp(p); }
    const UnitId foe = g->spawn("gunner", Team::Villains, kOpen + Vec3{0, 0, -18});
    const float before = g->vitals(*g->unit(pal)).health;
    float least = before;
    int blocked = 0;
    for (int i = 0; i < 240; i++) {
      for (auto [who, z] : {std::pair{id, kind == BehindFriend ? 0.f : 25.f}, {pal, 1.8f}, {foe, -18.f}}) {
        Unit& u = *g->unit(who);
        u.pos.x = kOpen.x; u.pos.z = kOpen.z + z;
        if (who != foe) { u.held = true; u.orders.clear(); u.target = -1; }
      }
      g->unit(foe)->target = pal; g->unit(foe)->alert = Alert::Fighting;
      g->tick();
      least = std::min(least, g->vitals(*g->unit(pal)).health);
      for (auto& x : g->takeFx()) blocked += x.type == Fx::Miss && x.text == "BLOCKED";
    }
    if (kVerbose) std::printf("  case %d: lost %.0f health, %d shots blocked by the raised van\n", int(kind), double(before - least), blocked);
    if (kind == BehindFriend) CHECK(blocked > 1);
    return before - least;
  };
  const float open = hurt(Open);
  CHECK(open > 3);
  CHECK(hurt(BehindFriend) <= 0);
  CHECK(hurt(BehindVan) <= 0);
}
TEST(shrinking_or_falling_drops_the_load) {
  auto g = newGame();
  clearStreet(*g, kOpen, 40);
  const UnitId id = g->spawn("big_monday", Team::Heroes, kOpen);
  order(*g, id, grab(*g, put(*g, PropType::Sedan, kOpen + Vec3{0, 0, -4})));
  run(*g, 1);
  CHECK(g->held(*g->unit(id)));
  g->launch(*g->unit(id), {0, 8, 20});
  run(*g, .2f);
  CHECK(!g->held(*g->unit(id)) && g->unit(id)->holding < 0);
}
// Soldiers, on either side, go behind what is near when somebody shoots at them. Fists do not send them there.
TEST(soldiers_take_cover_from_guns) {
  for (const Team side : {Team::Heroes, Team::Villains}) for (const bool guns : {true, false}) {
    const Team other = side == Team::Heroes ? Team::Villains : Team::Heroes;
    auto g = newGame();
    clearStreet(*g, kOpen, 40);
    const size_t van = put(*g, PropType::Van, kOpen + Vec3{3, 0, 0});
    g->world.props[van].hp = 5000;
    const UnitId a = g->spawn("army_rifle", side, kOpen + Vec3{0, 0, -5}, 0), b = g->spawn(guns ? "army_rifle" : "thug", other, kOpen + Vec3{3, 0, 14}, kPi);
    for (UnitId id : {a, b}) { Unit* u = g->unit(id); u->minion = u->posted = u->team == Team::Heroes; u->alert = Alert::Fighting; }
    bool low = false, hidden = false;
    for (int i = 0; i < 8 * 30 && !g->unit(a)->down && !g->unit(b)->down; i++) { g->tick(); g->takeFx(); const Unit& u = *g->unit(a); if (u.low) { low = true; hidden |= bool(g->coverFor(g->unit(b)->chest(), u)); } }
    CHECK(low == guns && hidden == guns);
  }
}
// Where there is nothing, they do not stand in a heap.
TEST(soldiers_make_room_for_each_other) {
  auto g = newGame();
  clearStreet(*g, kOpen, 40);
  std::vector<UnitId> ids;
  for (int i = 0; i < 6; i++) { ids.push_back(g->spawn("army_rifle", Team::Heroes, kOpen + Vec3{float(i % 2) * .5f, 0, float(i / 2) * .5f}, 0)); Unit* u = g->unit(ids.back()); u->minion = u->posted = true; }
  const UnitId foe = g->spawn("army_rifle", Team::Villains, kOpen + Vec3{0, 0, 16}, kPi);
  g->unit(foe)->alert = Alert::Fighting;
  auto width = [&] { float lo = 1e9f, hi = -1e9f; for (UnitId id : ids) { lo = std::min(lo, g->unit(id)->pos.x); hi = std::max(hi, g->unit(id)->pos.x); } return hi - lo; };
  const float before = width();
  for (int i = 0; i < 4 * 30; i++) { g->rules->restore(g->unit(foe)->combat); g->tick(); g->takeFx(); }
  CHECK(width() > before + 3);
}
