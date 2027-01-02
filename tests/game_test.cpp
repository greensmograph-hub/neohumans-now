#include "game_fixture.h"
#include <cstdlib>
#include "world/terrain.h"

TEST(scale_follows_from_height) {
  const ScaleRules person = scaleFor(1.8f), mecha = scaleFor(7), kaiju = scaleFor(24);
  CHECK(person.usesPaths && !mecha.usesPaths && person.treadForce == 0);
  CHECK(person.mass < mecha.mass && mecha.mass < kaiju.mass);
  CHECK(person.knockScale > mecha.knockScale && mecha.knockScale > kaiju.knockScale);
  CHECK(kaiju.trample > 1.8f && kaiju.stepUp > mecha.stepUp);
}
TEST(every_unit_has_real_powers) {
  auto g = newGame();
  for (auto& [name, d] : defs().units) {
    CHECK(d.basic.empty() || g->rules->power(d.basic));
    CHECK(g->rules->nameOf(d.rules) != d.rules);
    for (auto& p : d.powers) if (!g->rules->power(p)) { CHECK(false); std::printf("  %s has no such power: %s\n", name.c_str(), p.c_str()); }
  }
}
TEST(heroes_go_where_they_are_sent_and_queue) {
  auto g = newGame();
  const UnitId id = g->spawn("big_monday", Team::Heroes, {76, 0, 138});
  order(*g, id, moveTo({76, 0, 128}));
  order(*g, id, moveTo({90, 0, 128}), true);
  run(*g, .4f);
  CHECK(length(g->unit(id)->vel) > 3);          // no slow start
  run(*g, 8);
  CHECK(distXZ(g->unit(id)->pos, {90, 0, 128}) < 2 && g->unit(id)->orders.empty());
}
TEST(flyers_carry_momentum_and_bank) {
  auto g = newGame();
  const UnitId id = g->spawn("skylance", Team::Heroes, {76, 0, 138});
  Order o = moveTo({76, 0, 40}); o.type = Order::TravelTo;
  order(*g, id, o);
  run(*g, 1.5f);
  Unit* u = g->unit(id);
  const float fast = length(u->vel);
  CHECK(u->move == Move::Air && fast > 12);
  o.pos = {150, 0, 90};
  order(*g, id, o);
  g->tick();
  CHECK(length(u->vel) > fast * .6f);           // does not stop dead to turn
  float bank = 0;
  for (int i = 0; i < 20; i++) { g->tick(); bank = std::max(bank, std::fabs(u->bank)); }
  CHECK(bank > .15f);
  run(*g, 8);
  CHECK(distXZ(u->pos, o.pos) < 5);
}
TEST(giants_walk_through_walls) {
  auto g = newGame();
  const Building* b = nullptr;
  for (auto& k : g->world.buildings) if (k.kind != "bank" && (!b || k.hi.y < b->hi.y)) b = &k;
  const Vec3 mid = Vec3{float(b->lo.x + b->hi.x), 0, float(b->lo.z + b->hi.z)} * (kVoxel * .5f);
  const float half = float(b->hi.z - b->lo.z) * kVoxel * .5f;
  const uint64_t before = g->world.voxels.checksum();
  const UnitId id = g->spawn("old_brine", Team::Heroes, mid + Vec3{0, 0, half + 14});
  order(*g, id, moveTo(mid - Vec3{0, 0, half + 8}));
  run(*g, 8);
  CHECK(g->world.voxels.checksum() != before);
  CHECK(g->unit(id)->pos.z < mid.z);
}
TEST(growing_changes_the_rules_at_once) {
  auto g = newGame();
  const UnitId id = g->spawn("big_monday", Team::Heroes, {76, 0, 138});
  CHECK(g->unit(id)->scale.usesPaths);
  g->setHeight(*g->unit(id), 9);
  CHECK(!g->unit(id)->scale.usesPaths && g->unit(id)->scale.trample > 1.8f);
}
TEST(a_hard_throw_hurts_and_breaks_walls) {
  auto g = newGame();
  const Building* b = nullptr;
  for (auto& k : g->world.buildings) if (k.kind != "bank") { b = &k; break; }
  const float z = float(b->lo.z + b->hi.z) * kVoxel * .5f;
  const UnitId id = g->spawn("thug", Team::Villains, {float(b->lo.x) * kVoxel - 4, 0, z});
  const float health = g->vitals(*g->unit(id)).health;
  const uint64_t before = g->world.voxels.checksum();
  g->launch(*g->unit(id), {38, 4, 0});
  run(*g, 2);
  CHECK(g->vitals(*g->unit(id)).health < health);
  CHECK(g->world.voxels.checksum() != before);
}
TEST(nobody_is_juggled_in_the_air_for_ever) {
  auto g = newGame();
  const UnitId id = g->spawn("big_monday", Team::Heroes, {76, 0, 138});
  for (int i = 0; i < 8; i++) g->spawn("gunner", Team::Villains, {76 + 12 * std::cos(float(i) * .785f), 0, 138 + 12 * std::sin(float(i) * .785f)});
  for (auto& u : g->units) if (u.team == Team::Villains) { u.alert = Alert::Fighting; u.target = id; }
  run(*g, .5f);
  g->launch(*g->unit(id), {0, 9, 0});
  float up = 0, most = 0;
  while (up < 10 && g->unit(id)->move == Move::Thrown) { g->tick(); up += kTick; most = std::max(most, float(g->unit(id)->juggles)); }
  CHECK(most > 0 && up < 5);
}
TEST(swimmers_float_and_come_ashore) {
  auto g = newGame();
  float z = 0;
  for (float t = 160; t < 250; t += 1) if (g->world.waterDepth(140, t) > g->world.waterDepth(140, z)) z = t;
  const UnitId id = g->spawn("big_monday", Team::Heroes, {140, 0, z});
  run(*g, 2);
  CHECK(g->unit(id)->move == Move::Water && g->unit(id)->pos.y > g->world.groundHeight(140, z) + .2f);
  order(*g, id, moveTo({140, 0, 160}));
  run(*g, 12);
  CHECK(g->unit(id)->move == Move::Ground && g->unit(id)->pos.z < 168);
}

TEST(size_times_speed_decides_the_damage_done_in_passing) {
  // The same street run by four bodies. Nothing but size and speed differs.
  auto runDown = [](float height, float speed) {
    auto g = newGame();
    const float x = Layout::streetX[2] - 6.2f;   // along the pavement, past the shop windows
    const UnitId id = g->spawn("old_brine", Team::Heroes, {x, 0, 140});
    Unit& u = *g->unit(id);
    UnitDef d = *u.def; d.height = height; d.speed = speed; d.accel = 400;
    u.def = &d;
    g->setHeight(u, height);
    const uint64_t before = g->world.voxels.checksum();
    int removed = 0;
    order(*g, id, moveTo({x, 0, 60}));
    for (int i = 0; i < 90; i++) { g->tick(); for (auto& f : g->takeFx()) if (f.type == Fx::WallBreak) removed += f.count; }
    if (!removed) CHECK(g->world.voxels.checksum() == before);
    return removed;
  };
  CHECK(runDown(1.8f, 15) == 0);                        // a runner
  const int kaiju = runDown(24, 9), speedster = runDown(1.8f, 75), both = runDown(24, 75);
  CHECK(speedster > 0);                                 // burst windows
  CHECK(both > kaiju * 2 && both > speedster * 20);     // a giant with super speed
  if (std::getenv("NEO_VERBOSE")) std::printf("  blocks broken: kaiju %d, speedster %d, kaiju with super speed %d\n", kaiju, speedster, both);
}

TEST(undercut_tower_falls_over_onto_its_neighbour) {
  auto g = newGame(7);
  size_t tower = 0;
  auto tall = [&](size_t i) { return g->world.buildings[i].hi.y - g->world.buildings[i].lo.y; };
  for (size_t i = 0; i < g->world.buildings.size(); i++) if (tall(i) > tall(tower)) tower = i;
  auto blocks = [&](size_t i) {
    const auto& b = g->world.buildings[i];
    long n = 0;
    for (int y = b.lo.y + 8; y <= b.hi.y; y++) for (int z = b.lo.z; z <= b.hi.z; z++) for (int x = b.lo.x; x <= b.hi.x; x++) n += g->world.voxels.get(x, y, z) != 0;
    return n;
  };
  std::vector<long> before;
  for (size_t i = 0; i < g->world.buildings.size(); i++) before.push_back(blocks(i));
  g->world.undercut(g->world.buildings[tower]);
  bool toppled = false;
  for (int i = 0; i < 450; i++) { g->tick(); g->takeFx(); for (auto& f : g->falling) toppled |= f.topples; }
  CHECK(toppled);
  CHECK(blocks(tower) < before[tower] / 4);
  CHECK(g->falling.empty());
  int hurt = 0;
  for (size_t i = 0; i < before.size(); i++) hurt += i != tower && blocks(i) < before[i] * 9 / 10;
  CHECK(hurt > 0);
}

// A shooter from the rules' own arsenal and somebody sturdy to aim at, across an empty street.
struct Range {
  std::unique_ptr<Game> g = newGame();
  UnitId shooter, target;
  int shots = 0, hits = 0, turnedBack = 0;
  float highest = 0;
  Range(const char* rules, float distance) {
    static std::map<std::string, UnitDef> keep;
    UnitDef& d = keep[rules];
    d.id = d.rules = rules; d.name = rules;
    shooter = target = -1;
    target = g->spawn("old_brine", Team::Monsters, {76, 0, 100});
    shooter = g->spawn("gunner", Team::Heroes, {76, 0, 100 + distance}, 0);
    Unit& s = *g->unit(shooter);
    s.def = &d; s.held = true;
    s.combat = g->rules->add({rules, int(Team::Heroes), s.pos});
    Unit& t = *g->unit(target);
    static UnitDef still = *t.def;
    still = *t.def; still.id = "still"; still.powers = {"none"}; still.speed = 0; still.height = 2.4f; still.basic = "bat"; still.sight = 0;
    t.def = &still; g->setHeight(t, 2.4f);
    t.nextGrab = 1e9f;   // and does not throw the street back
    Order o; o.type = Order::Attack; o.target = target;
    order(*g, shooter, o);
  }
  void run(float seconds) {
    for (float t = 0; t < seconds; t += kTick) {
      g->tick();
      for (auto& b : g->projectiles) { turnedBack += b.returning; highest = std::max(highest, b.pos.y); }
      for (auto& f : g->takeFx()) { shots += f.type == Fx::Muzzle; hits += f.type == Fx::Damage && f.unit == target; }
    }
  }
};
TEST(rounds_fly_as_their_weapons_say) {
  const bool verbose = std::getenv("NEO_VERBOSE") != nullptr;
  auto shoot = [&](const char* who, float distance, float seconds) {
    Range r(who, distance);
    r.run(seconds);
    if (verbose) std::printf("  %-14s %d shots, %d hits, up to %.0f m, %d ticks on the way back\n", who, r.shots, r.hits, double(r.highest - kCityLevel), r.turnedBack);
    CHECK(r.shots > 0);
    CHECK(r.hits > 0);
    return r.highest - kCityLevel;
  };
  CHECK(shoot("syndicate_gunner", 15, 5) < 8);
  shoot("grenadier", 15, 8);
  CHECK(shoot("mortar_crew", 30, 10) > 8);      // over the roofs
  CHECK(shoot("tank_hunter", 25, 10) > 3);      // climbs, then dives
  shoot("disc_jockey", 12, 6);
  Range r("return_post", 10);
  r.run(6);
  if (verbose) std::printf("  boomerang      %d throws, %d hits, %d ticks on the way back\n", r.shots, r.hits, r.turnedBack);
  CHECK(r.hits > 0 && r.turnedBack > 5 && r.shots > 3);   // comes home, so it can be thrown again
}

struct Battle { Outcome outcome; int stage; float time; uint64_t sum; int heroes; float stageAt[5] = {}; double worstMs = 0; };
static Battle fight(uint32_t seed, float limit) {
  auto g = newGame(seed);
  g->startMission();
  float next = 0;
  Battle b{};
  while (g->time < limit && g->outcome == Outcome::Playing) {
    autoplay(*g, next);
    g->tick();
    g->takeFx();
    if (g->stage != b.stage) { b.stage = g->stage; b.stageAt[b.stage] = g->time; }
    for (auto& u : g->units) if (!(u.pos.y > -50 && u.pos.y < 200 && std::isfinite(u.pos.x))) { CHECK(false); return b; }
  }
  b.outcome = g->outcome; b.time = g->time; b.sum = g->checksum();
  for (auto& u : g->units) b.heroes += u.team == Team::Heroes && !u.down;
  return b;
}
TEST(same_seed_same_battle) {
  const Battle a = fight(7, 25), b = fight(7, 25);
  CHECK(a.sum == b.sum && a.stage == b.stage);
}
TEST(whole_battles_reach_the_end) {
  const bool verbose = std::getenv("NEO_VERBOSE") != nullptr;
  for (uint32_t seed : {1u, 7u, 42u}) {
    const Battle b = fight(seed, 400);
    if (verbose) std::printf("  seed %u: outcome %d stage %d at %.0f s, %d heroes up; stages at %.0f %.0f %.0f %.0f\n", seed, int(b.outcome), b.stage, double(b.time), b.heroes, double(b.stageAt[1]), double(b.stageAt[2]), double(b.stageAt[3]), double(b.stageAt[4]));
    CHECK(b.outcome != Outcome::Playing);
  }
}

TEST(utility_site_chain_reaction) {
  auto g=newGame();
  auto find=[&](PropType t) {
    for (auto& p:g->world.props) if (p.type==t) return &p;
    return static_cast<Prop*>(nullptr);
  };
  auto cell=find(PropType::PowerCell), generator=find(PropType::Generator), lift=find(PropType::Forklift);
  CHECK(cell && generator && lift);
  if (!cell || !generator || !lift) return;
  CHECK(distXZ(cell->pos,generator->pos)>2);
  g->explode(cell->pos,1.f,60.f,{});
  g->tick();
  CHECK(!cell->alive && !generator->alive && lift->alive);
}
TEST(custom_battles_spawn_what_was_picked) {
  auto g = newGame();
  g->startCustom({"skylance"}, {{"thug", 3}, {"gunner", 2}, {"no_such_unit", 4}});
  int heroes = 0, villains = 0;
  for (auto& u : g->units) { heroes += u.team == Team::Heroes; villains += u.team == Team::Villains; }   // the rest live here
  CHECK(heroes == 1 && villains == 5);
  run(*g, .5f);
  CHECK(g->outcome == Outcome::Playing);
  for (auto& u : g->units) if (u.team == Team::Villains) u.down = true;
  run(*g, .2f);
  CHECK(g->outcome == Outcome::Won);

  auto empty = newGame();                       // a sandbox with nobody in it is not a victory
  empty->startCustom({"skylance"}, {});
  run(*empty, 1);
  CHECK(empty->outcome == Outcome::Playing);
}
