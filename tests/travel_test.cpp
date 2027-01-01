#include <cstdlib>
#include "game_fixture.h"
#include "voxel/materials.h"
#include "world/terrain.h"

namespace {
// One body, one style, no cost: only the movement is under test.
struct Rig {
  std::unique_ptr<Game> g = newGame();
  UnitDef def;
  UnitId id;
  Rig(const char* style, float height, Vec3 at, const char* second = nullptr) {
    id = g->spawn("big_monday", Team::Heroes, at);
    def = *u().def;
    def.density = 1;
    def.travel = {defs().styles.at(style)};
    if (second) def.travel.push_back(defs().styles.at(second));
    for (auto& s : def.travel) s.rule.clear();
    def.height = height;
    u().def = &def;
    g->setHeight(u(), height);
  }
  Unit& u() { return *g->unit(id); }
  void tick() { g->tick(); u().height = def.height; }
};
struct Result { float time = -1, travelled = 0, fastest = 0, highest = 0, jump = 0; int broken = 0, splashes = 0; };
Result cross(Rig& r, Vec3 to, float limit) {
  Result o;
  order(*r.g, r.id, moveTo(to));
  for (float t = 0; t < limit; t += kTick) {
    const Vec3 was = r.u().pos;
    r.tick();
    const Unit& u = r.u();
    if (!std::isfinite(u.pos.x + u.pos.y + u.pos.z) || u.pos.y < 0 || u.pos.y > 120) { CHECK(false); return o; }
    const float moved = length(u.pos - was);
    if (u.move == Move::Travel) o.travelled += kTick;
    o.fastest = std::max(o.fastest, moved / kTick);
    o.jump = std::max(o.jump, moved);
    o.highest = std::max(o.highest, u.pos.y - kCityLevel);
    for (auto& f : r.g->takeFx()) { if (f.type == Fx::WallBreak) o.broken += f.count; o.splashes += f.type == Fx::Splash; }
    if (u.orders.empty() && u.move == Move::Ground) { o.time = t; break; }
  }
  return o;
}
const Vec3 kStart{76, 0, 138}, kFar{200, 0, 64};
}  // namespace

TEST(every_style_crosses_the_city_at_every_size) {
  const bool verbose = std::getenv("NEO_VERBOSE") != nullptr;
  const char* only = std::getenv("NEO_STYLE");
  for (auto& [name, s] : defs().styles) if (!only || name == only) for (float h : {.03f, .4f, 1.8f, 7.f, 24.f}) {
    Rig r(name.c_str(), h, kStart);
    const Result o = cross(r, kFar, 90);
    if (verbose) std::printf("  %-12s %5.2f m: %5.1f s, %3.0f%% in style, up to %3.0f m/s and %2.0f m high, %d blocks\n", name.c_str(), double(h), double(o.time), double(100 * o.travelled / std::max(o.time, .1f)), double(o.fastest), double(o.highest), o.broken);
    if (o.time < 0 || distXZ(r.u().pos, kFar) > 2 + r.u().radius()) { CHECK(false); std::printf("  %s at %.2f m did not arrive\n", name.c_str(), double(h)); }
  }
}

TEST(swingers_hang_from_real_things_and_keep_their_speed) {
  Rig r("swing", 1.8f, kStart);
  order(*r.g, r.id, moveTo(kFar));
  int lines = 0, held = 0;
  float atRelease = 0;
  bool was = false;
  for (int i = 0; i < 300 && !r.u().orders.empty(); i++) {
    const float before = length(r.u().vel);
    r.tick();
    const Trip& t = r.u().trip;
    const bool on = r.u().move == Move::Travel && t.phase == Trip::OnLine;
    if (on) {
      held++;
      CHECK(t.anchorProp >= 0 ? r.g->world.props[size_t(t.anchorProp)].alive : r.g->world.voxels.solid(t.anchor));
      CHECK(length(r.u().pos + Vec3{0, 1.6f, 0} - t.anchor) < t.line + 2.5f);
    }
    if (on && !was) lines++;
    if (!on && was && r.u().trip.phase == Trip::Airborne && r.u().trip.kicks == 0) {   // a kick off a wall does cost speed
       atRelease = length(r.u().vel); CHECK(atRelease > before * .7f); }
    was = on;
  }
  CHECK(lines >= 2 && held > 20 && atRelease > 10);
}
TEST(a_line_is_lost_when_its_wall_goes) {
  Rig r("swing", 1.8f, kStart);
  order(*r.g, r.id, moveTo(kFar));
  for (int i = 0; i < 300 && !(r.u().trip.phase == Trip::OnLine && r.u().trip.anchorProp < 0); i++) r.tick();
  CHECK(r.u().trip.phase == Trip::OnLine);
  const Vec3 v = r.u().vel;
  r.g->world.blast(r.u().trip.anchor, 2, 400);
  r.tick();
  CHECK(r.u().trip.phase != Trip::OnLine);
  CHECK(length(r.u().vel - v) < 6);   // keeps what it had
  for (int i = 0; i < 900 && !r.u().orders.empty(); i++) r.tick();
  CHECK(distXZ(r.u().pos, kFar) < 2);
}
TEST(heavy_bodies_pull_their_anchor_down) {
  const auto broke = [](float density) {
    Rig r("swing", 2.4f, kStart);
    r.def.density = density;
    r.g->setHeight(r.u(), 2.4f);
    order(*r.g, r.id, moveTo(kFar));
    bool tore = false;
    for (int i = 0; i < 900 && !r.u().orders.empty(); i++) { r.tick(); tore |= r.u().move == Move::Travel && r.u().trip.phase == Trip::OnLine && r.u().trip.tearing; }
    return tore;
  };
  CHECK(!broke(1));
  CHECK(broke(120));
}
TEST(every_style_gets_over_the_river) {
  const Vec3 bank{76, 0, 160}, far{84, 0, 232};
  for (auto& [name, s] : defs().styles) for (float h : {1.8f, 9.f}) {
    Rig r(name.c_str(), h, bank);
    const Result o = cross(r, far, 60);
    if (std::getenv("NEO_VERBOSE")) std::printf("  %-12s %4.1f m: %5.1f s\n", name.c_str(), double(h), double(o.time));
    if (o.time < 0) { CHECK(false); std::printf("  %s at %.1f m is stuck at %.0f, %.0f\n", name.c_str(), double(h), double(r.u().pos.x), double(r.u().pos.z)); }
  }
}
TEST(speed_shapes_the_street_by_size) {
  Rig person("super_speed", 1.8f, kStart), giant("super_speed", 24, kStart);
  const Result a = cross(person, {76, 0, 30}, 20), b = cross(giant, {76, 0, 30}, 20);
  CHECK(a.fastest > 35 && b.fastest > a.fastest * 1.5f);
  CHECK(b.broken > 2000 && a.broken < b.broken / 20);
}
TEST(teleporting_is_not_wind) {
  Rig r("blink", 1.8f, kStart);
  order(*r.g, r.id, moveTo(kFar));
  for (int i = 0; i < 120; i++) { r.tick(); for (auto& f : r.g->takeFx()) CHECK(f.type != Fx::Gust && f.type != Fx::WallBreak); }
}
TEST(jets_drift_wide_when_told_to_turn) {
  Rig r("suit_jets", 1.8f, {76, 0, 138});
  order(*r.g, r.id, moveTo({76, 0, 20}));
  for (int i = 0; i < 50; i++) r.tick();
  CHECK(r.u().vel.z < -25);
  order(*r.g, r.id, moveTo({220, 0, r.u().pos.z}));
  const float z = r.u().pos.z;
  for (int i = 0; i < 30; i++) r.tick();
  CHECK(r.u().pos.z < z - 8 && r.u().vel.x > 12);
}
TEST(stop_and_blows_end_a_journey) {
  for (auto& [name, s] : defs().styles) {
    Rig r(name.c_str(), 1.8f, kStart);
    order(*r.g, r.id, moveTo(kFar));
    for (int i = 0; i < 25; i++) r.tick();
    Command c; c.type = Command::Stop; c.units = {r.id};
    r.g->command(c);
    const Vec3 at = r.u().pos;
    for (int i = 0; i < 150; i++) r.tick();
    CHECK(r.u().move == Move::Ground);
    CHECK(distXZ(r.u().pos, at) < 45);
    if (r.u().move != Move::Ground) std::printf("  %s does not stop\n", name.c_str());
    order(*r.g, r.id, moveTo(kFar));
    for (int i = 0; i < 4; i++) r.tick();
    r.g->launch(r.u(), {10, 10, 0});
    CHECK(r.u().move == Move::Thrown && r.u().trip.style < 0);
    run(*r.g, 20);
    if (distXZ(r.u().pos, kFar) > 3) { CHECK(false); std::printf("  %s gave up after a blow\n", name.c_str()); }
  }
}
TEST(the_movers_travel_under_the_real_rules) {
  for (auto& [id, d] : defs().units) {
    if (d.travel.empty()) continue;
    auto g = newGame();
    const UnitId u = g->spawn(id, Team::Heroes, kStart);
    bool cut = false;
    order(*g, u, moveTo(kFar));
    bool went = false;
    for (int i = 0; i < 900 && !g->unit(u)->orders.empty(); i++) { g->tick(); went |= g->unit(u)->move == Move::Travel; }
    if (!went || distXZ(g->unit(u)->pos, kFar) > 3 + g->unit(u)->radius()) { CHECK(false); std::printf("  %s: %s\n", id.c_str(), went ? "did not arrive" : "never set off"); }
    CHECK(!cut);
  }
}
TEST(journeys_repeat_exactly) {
  uint64_t sums[2];
  for (auto& sum : sums) {
    auto g = newGame(3);
    std::vector<UnitId> all;
    for (const char* id : {"guywire", "eight_rail", "slipface", "second_stage", "overpass", "return_post"}) { all.push_back(g->spawn(id, Team::Heroes, kStart)); order(*g, all.back(), moveTo({190, 0, 30})); }
    run(*g, 12);
    sum = g->checksum();
  }
  CHECK(sums[0] == sums[1]);
}
TEST(random_errands_never_strand_anyone) {
  auto g = newGame(11);
  Rng rng(5);
  std::vector<UnitId> all;
  for (const char* id : {"guywire", "eight_rail", "slipface", "second_stage", "overpass", "return_post", "quickstep", "madame_static", "big_monday"}) all.push_back(g->spawn(id, Team::Heroes, kStart));
  std::vector<int> late(all.size());
  int done = 0;
  for (int i = 0; i < int(90 / kTick); i++) {
    for (size_t k = 0; k < all.size(); k++) {
      const Unit& u = *g->unit(all[k]);
      late[k]++;
      if (!u.orders.empty() && late[k] > 40 * 30) { CHECK(false); std::printf("  %s stuck: move %d at %.0f %.0f %.0f bound for %.0f %.0f\n", u.def->id.c_str(), int(u.move), double(u.pos.x), double(u.pos.y), double(u.pos.z), double(u.orders[0].pos.x), double(u.orders[0].pos.z)); return; }
      if (u.orders.empty()) { order(*g, all[k], moveTo(g->world.nav.nearestWalkable({rng.range(12.f, 244.f), 0, rng.range(10.f, 168.f)}, .5f, 20))); late[k] = 0; done++; }
    }
    g->tick(); g->takeFx();
  }
  if (std::getenv("NEO_VERBOSE")) std::printf("  %d errands\n", done);
  CHECK(done > 60);
}

TEST(a_swinger_swings_where_there_are_towers) {
  auto g = newGame();
  for (auto& u : g->units) u.active = false;
  const UnitId id = g->spawn("guywire", Team::Heroes, {190, kCityLevel, 64});
  for (Vec3 p : {Vec3{72, kCityLevel, 64}, Vec3{124, kCityLevel, 112}, Vec3{210, kCityLevel, 158}}) { Order o = moveTo(p); o.type = Order::TravelTo; order(*g, id, o, true); }
  int line = 0, all = 0;
  for (int i = 0; i < 40 * 30 && !g->unit(id)->orders.empty(); i++) { g->tick(); g->takeFx(); const Unit& u = *g->unit(id); all++; line += u.move == Move::Travel && u.trip.phase == Trip::OnLine; }
  std::printf("  on the line %d of %d ticks\n", line, all);
  CHECK(g->unit(id)->orders.empty());
  CHECK(line > all / 4);
}
