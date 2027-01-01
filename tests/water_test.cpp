#include "check.h"
#include <chrono>
#include <cstdlib>
#include "combat/data.h"
#include "game/game.h"
#include "world/terrain.h"
using namespace neo;

static const std::string kData = std::string(NEO_SOURCE_DIR) + "/assets/data/";
static std::unique_ptr<Game> newGame(uint32_t seed = 7) {
  std::vector<std::string> e;
  static Defs defs = loadDefs(loadData(kData + "units.txt", e), e);
  static nh::combat::Database db;
  if (!db.units.size()) { db.addFolder(std::string(NEO_SOURCE_DIR) + "/combat/data"); db.addFile(kData + "battle.def"); CHECK(db.link()); }
  auto g = std::make_unique<Game>(defs, makeRules(db, loadData(kData + "powers.txt", e), seed, e), seed);
  CHECK(e.empty());
  return g;
}
static void run(Game& g, float seconds) { for (int i = 0; i < int(seconds / kTick); i++) { g.tick(); g.takeFx(); } }
static void send(Game& g, UnitId id, Vec3 to, Order::Type type = Order::Move) { Command c; c.units = {id}; c.order.type = type; c.order.pos = to; g.command(c); }
static void dive(Game& g, UnitId id, bool on) { Command c; c.units = {id}; c.type = Command::Crouch; c.on = on; g.command(c); }
static const Vec3 kBay{kBayX, 0, kBayZ};
static const bool verbose = std::getenv("NEO_VERBOSE") != nullptr;

static WaterSim basin(float depth) {  // a 64 m tank with high walls, clear of the soaking rim
  WaterSim w;
  w.init(192, 5);
  for (int z = 0; z < 192; z++) for (int x = 0; x < 192; x++) w.setBed(x, z, x < 32 || z < 32 || x >= 160 || z >= 160 ? 50.f : 5 - depth);
  w.fill();
  return w;
}

TEST(water_keeps_its_volume_and_settles) {
  WaterSim w = basin(4);
  const double before = w.volume();
  w.displace({48, 0, 48}, 5, 120);
  float high = 0;
  for (int i = 0; i < 90; i++) { w.tick(); high = std::max(high, w.surface(62, 48)); }
  CHECK(high > 5.05f);                                        // the ring reached a spot 14 m away
  for (int i = 0; i < 1800; i++) w.tick();
  CHECK(std::fabs(w.volume() - before) < before * .002);
  CHECK(std::fabs(w.surface(40, 40) - 5) < .03f);
  CHECK(w.movingTiles() == 0);                                // and it went back to sleep
}
TEST(water_runs_downhill_into_a_hole) {
  WaterSim w = basin(3);
  for (int z = 90; z < 102; z++) for (int x = 156; x < 176; x++) w.setBed(x, z, 1);   // through the wall, into a pit behind it
  CHECK(w.depth(85, 48) == 0);
  const double before = w.volume();
  for (int i = 0; i < 600; i++) w.tick();
  CHECK(w.depth(85, 48) > 2);
  CHECK(std::fabs(w.volume() - before) < before * .002);
}
TEST(calm_water_costs_nothing) {
  World w;
  w.generate(7);
  CHECK(w.water.movingTiles() == 0 && w.waterDepth(kBayX, kBayZ) > 10);
  w.water.tick();
  CHECK(w.water.movingTiles() == 0);
}
TEST(a_boat_has_way_on) {
  auto g = newGame();
  const UnitId id = g->spawn("gunboat", Team::Heroes, kBay + Vec3{-22, 0, 0}, kPi / 2);
  Unit* u = g->unit(id);
  run(*g, 1);
  const float top = u->def->swimSpeed;
  send(*g, id, kBay + Vec3{26, 0, 0});
  run(*g, .5f);
  CHECK(length(xz(u->vel)) < top * .5f);                       // slow to gather speed
  run(*g, 2.5f);
  const float fast = length(xz(u->vel));
  CHECK(fast > top * .7f);
  Command stop; stop.type = Command::Stop; stop.units = {id};
  g->command(stop);
  run(*g, 1);
  CHECK(length(xz(u->vel)) > fast * .35f);                     // and slow to lose it
  send(*g, id, kBay + Vec3{-20, 0, 6});
  float bank = 0;
  for (int i = 0; i < 90; i++) { g->tick(); bank = std::max(bank, std::fabs(u->bank)); }
  CHECK(bank > .05f);
  run(*g, 20);
  if (verbose) std::printf("  ended %.1f m off, bank %.2f\n", double(distXZ(u->pos, kBay + Vec3{-20, 0, 6})), double(bank));
  CHECK(distXZ(u->pos, kBay + Vec3{-20, 0, 6}) < 5);
  send(*g, id, {kBayX, 0, 120});                               // told to go to town, it stays afloat
  run(*g, 20);
  CHECK(u->move == Move::Water && g->world.waterDepth(u->pos.x, u->pos.z) > .8f);
}
TEST(boats_leave_a_wake) {
  auto g = newGame();
  const UnitId id = g->spawn("harbor_patrol", Team::Heroes, kBay + Vec3{-25, 0, 0}, kPi / 2);
  send(*g, id, kBay + Vec3{28, 0, 0});
  float high = -9, low = 9;
  for (int i = 0; i < 120; i++) { g->tick(); for (float s = -8; s <= 8; s++) { const Vec3 p = g->unit(id)->pos + Vec3{-8, 0, s}; if (g->world.waterDepth(p.x, p.z) < 2) continue; const float h = g->world.waterSurface(p.x, p.z) - kWaterLevel; high = std::max(high, h); low = std::min(low, h); } }
  if (verbose) std::printf("  wake %.2f to %.2f m\n", double(low), double(high));
  CHECK(high > .08f && low < -.05f && high < 2.5f);
}
TEST(submarines_dive_and_surface) {
  auto g = newGame();
  const UnitId id = g->spawn("brass_pike", Team::Heroes, kBay);
  Unit* u = g->unit(id);
  run(*g, 2);
  CHECK(!g->underWater(*u));
  dive(*g, id, true);
  run(*g, 6);
  CHECK(g->underWater(*u) && g->world.waterSurface(u->pos.x, u->pos.z) - (u->pos.y + u->height) > 4);
  CHECK(u->pos.y > g->world.groundHeight(u->pos.x, u->pos.z));
  dive(*g, id, false);
  run(*g, 8);
  CHECK(!g->underWater(*u));
}
TEST(swimmers_hide_dive_and_leap) {
  auto g = newGame();
  const UnitId id = g->spawn("low_tide", Team::Heroes, kBay), guard = g->spawn("gunboat", Team::Villains, kBay + Vec3{18, 0, 0});
  Unit *u = g->unit(id), *v = g->unit(guard);
  run(*g, .3f);
  v->alert = Alert::Fighting;
  CHECK(g->canSee(*v, *u));
  dive(*g, id, true);
  for (int i = 0; i < 75; i++) { v->target = -1; g->tick(); }
  CHECK(g->underWater(*u) && !g->canSee(*v, *u));
  v->active = false;
  dive(*g, id, false);
  send(*g, id, kBay + Vec3{-30, 0, 0}, Order::TravelTo);
  float top = -99;
  for (int i = 0; i < 120; i++) { g->tick(); top = std::max(top, u->pos.y); }
  if (verbose) std::printf("  feet rose %.2f m above the water\n", double(top - kWaterLevel));
  CHECK(top > kWaterLevel + .2f);
}
TEST(people_float_drift_and_wade_ashore) {
  auto g = newGame();
  const UnitId id = g->spawn("thug", Team::Heroes, kBay);
  const Unit* u = g->unit(id);
  run(*g, 3);
  CHECK(u->move == Move::Water && u->pos.y + u->height > kWaterLevel && u->pos.y < kWaterLevel - .8f);
  // The combat rules drown those who cannot swim if they are far out; swimmers and anyone near the bank get ashore.
  const UnitId hero = g->spawn("big_monday", Team::Heroes, kBay + Vec3{3, 0, 0});
  const UnitId near = g->spawn("thug", Team::Heroes, {kBayX - 20, 0, 186});
  for (UnitId i : {hero, near}) send(*g, i, {kBayX - 20, 0, 160});
  run(*g, 30);
  CHECK(g->unit(id)->down);
  for (UnitId i : {hero, near}) { const Unit& w = *g->unit(i); CHECK(!w.down && w.move == Move::Ground && w.pos.z < 176); if (verbose) std::printf("  ashore at z %.0f, health %.0f\n", double(w.pos.z), double(w.vitals.health)); }
}

TEST(speedsters_cross_water_on_foot) {
  auto g = newGame();
  const UnitId id = g->spawn("quickstep", Team::Heroes, kBay + Vec3{-24, 0, 0});
  Unit* u = g->unit(id);
  run(*g, 1);
  CHECK(u->move == Move::Water);
  send(*g, id, kBay + Vec3{24, 0, 0});
  bool swam = false;
  float over = 0;
  for (int i = 0; i < 90 && u->pos.x < kBayX + 18; i++) { g->tick(); swam |= u->move == Move::Water; if (u->move == Move::Ground && g->world.waterDepth(u->pos.x, u->pos.z) > 3) over += kTick; }
  CHECK(!swam && over > .3f);
}
TEST(a_giant_makes_waves) {
  auto g = newGame();
  const UnitId id = g->spawn("old_brine", Team::Heroes, {60, 0, riverCentre(60, 7)});
  send(*g, id, {100, 0, riverCentre(100, 7)});
  float high = 0;
  int tiles = 0;
  for (int i = 0; i < 150; i++) { g->tick(); tiles = std::max(tiles, g->world.water.movingTiles()); for (float x = 20; x < 110; x += 3) if (g->world.waterDepth(x, riverCentre(x, 7)) > 2) high = std::max(high, g->world.waterSurface(x, riverCentre(x, 7)) - kWaterLevel); }
  if (verbose) std::printf("  wave %.2f m, %d tiles\n", double(high), tiles);
  CHECK(high > .3f && high < 6);
  if (high >= 6) std::printf("  a wave of %.1f m\n", double(high));
}
TEST(torpedoes_run_under_water_and_bullets_do_not) {
  auto g = newGame();
  const UnitId sub = g->spawn("brass_pike", Team::Villains, kBay + Vec3{-14, 0, 0}, kPi / 2), boat = g->spawn("harbor_patrol", Team::Heroes, kBay + Vec3{16, 0, 0});
  const float before = g->vitals(*g->unit(boat)).health;
  Command hold; hold.type = Command::Hold; hold.units = {boat};
  g->command(hold);
  g->unit(sub)->alert = Alert::Fighting;
  g->unit(sub)->target = boat;
  bool seen = false, high = false;
  for (int i = 0; i < 240; i++) { g->tick(); for (auto& p : g->projectiles) if (p.power->torpedo) { seen = true; high |= p.pos.y > kWaterLevel + 1.5f; } }
  CHECK(seen && !high);
  CHECK(g->vitals(*g->unit(boat)).health < before);
}
TEST(a_burst_hydrant_floods_the_street) {
  auto g = newGame();
  g->world.water.addSpring({76, 8, 130}, .45f, 16);
  run(*g, 10);
  float wet = 0;
  for (float z = 120; z < 140; z += .5f) for (float x = 66; x < 86; x += .5f) wet += g->world.waterDepth(x, z) > 0 ? .25f : 0;
  if (verbose) std::printf("  %.0f square metres wet\n", double(wet));
  CHECK(wet > 15);
}

static uint64_t harbour(uint32_t seed, float limit, bool print) {
  auto g = newGame(seed);
  g->startHarbour();
  float next = 0, stageAt[4] = {};
  int stage = 0, tiles = 0;
  double water = 0;
  while (g->time < limit && g->outcome == Outcome::Playing) {
    autoplay(*g, next);
    g->tick();
    g->takeFx();
    tiles = std::max(tiles, g->world.water.movingTiles());
    if (print) { const auto t = std::chrono::steady_clock::now(); World& w = g->world; WaterSim copy = w.water; const auto t1 = std::chrono::steady_clock::now(); copy.tick(); water = std::max(water, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count()); (void)t; }
    if (g->stage != stage) { stage = g->stage; stageAt[stage] = g->time; }
    for (auto& u : g->units) if (!(u.pos.y > -50 && u.pos.y < 200 && std::isfinite(u.pos.x))) { CHECK(false); return 0; }
  }
  if (print) {
    std::printf("  seed %u: outcome %d stage %d at %.0f s (%.0f %.0f %.0f), %d tiles at most, %.2f ms worst water\n", seed, int(g->outcome), g->stage, double(g->time), double(stageAt[1]), double(stageAt[2]), double(stageAt[3]), tiles, water);
    for (auto& u : g->units) std::printf("    %s %.0f%s\n", u.def->name.c_str(), double(g->vitals(u).health), u.down ? " down" : "");
  }
  if (limit > 100) CHECK(g->outcome != Outcome::Playing);
  return g->checksum();
}
TEST(harbour_battle_repeats_exactly) { CHECK(harbour(7, 20, false) == harbour(7, 20, false)); }
TEST(harbour_battle_reaches_the_end) { for (uint32_t s : {1u, 7u, 42u}) harbour(s, 300, verbose); }
