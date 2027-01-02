// The living city: people, traffic, police, rescues, and what it all does to the team's name.
#include "game_fixture.h"

// A free roam with nobody to fight.
static std::unique_ptr<Game> quietCity(uint32_t seed = 7, int life = 2) { auto g = newGame(seed); g->cityLife = life; g->startCustom({"big_monday"}, {}); return g; }
static int count(const Game& g, Civic role) { int n = 0; for (auto& u : g.units) n += u.active && !u.down && u.citizen.role == role; return n; }
static Unit* firstOf(Game& g, Civic role) { for (auto& u : g.units) if (u.active && !u.down && u.citizen.role == role) return &u; return nullptr; }
static void fell(Game& g, Unit& u) { g.rules->worldDamage(u.combat, -1, 1e5f); run(g, .5f); }

TEST(the_city_file_is_complete) {
  const CityRules& c = defs().city;
  CHECK(c.standings.size() >= 4 && c.standings[0].from == 0);
  for (const char* d : {"rescue", "officer", "boss", "won", "lost", "hurt", "officer_hurt", "car", "damage"}) CHECK(c.deeds.count(d));
  for (const char* w : {"panic", "help", "trapped", "thanks", "cheer", "fear", "car", "bail", "police", "hunt", "arrest"}) CHECK(c.lines.count(w) && !c.lines.at(w).empty());
  CHECK(c.standing(0).hunt && !c.standing(kFreshReputation).hunt && !c.standing(kFreshReputation).fear && c.standing(100).cheer);
  bool won = false, lost = false;   // there is always something to print
  for (auto& h : c.headlines) if (h.damage <= 0 && !h.saved && !h.hurt) { won |= !h.lost; lost |= !h.won; }
  CHECK(won && lost);
  CHECK(dollars(.3f) == "$300K" && dollars(1.44f) == "$1.4M" && dollars(23) == "$23M");
}

TEST(both_sides_of_the_rules_agree_on_who_fights_whom) {
  CHECK(!hostile(Team::Heroes, Team::Police) && !hostile(Team::Police, Team::Heroes) && !hostile(Team::Police, Team::Hunters));
  CHECK(hostile(Team::Heroes, Team::Hunters) && hostile(Team::Police, Team::Villains) && hostile(Team::Hunters, Team::Villains));
}

TEST(people_walk_the_pavements) {
  auto g = quietCity();
  CHECK(count(*g, Civic::Walker) > 20);
  std::vector<Vec3> from;
  for (auto& u : g->units) from.push_back(u.pos);
  float onRoad = 0, all = 0;
  for (int s = 0; s < 40; s++) { run(*g, 1); for (auto& u : g->units) if (u.active && u.citizen.role == Civic::Walker) { all++; onRoad += g->world.groundType(u.pos.x, u.pos.z) == Ground::Asphalt; } }
  int moved = 0, walkers = 0;
  for (size_t i = 0; i < from.size(); i++) if (g->units[i].active && g->units[i].citizen.role == Civic::Walker) { walkers++; moved += distXZ(from[i], g->units[i].pos) > 8; }
  std::printf("  %d of %d went somewhere, %.0f%% of the time on the road\n", moved, walkers, double(100 * onRoad / all));
  CHECK(moved > walkers * 3 / 4 && onRoad < all * .3f);
}

TEST(traffic_keeps_moving_and_keeps_off_people) {
  auto g = quietCity(7, 3);
  const int cars = count(*g, Civic::Traffic);
  CHECK(cars >= 15);
  std::map<UnitId, float> gone;   // only those that were there from the start
  std::map<UnitId, Vec3> last;
  int offRoad = 0, samples = 0;
  for (int t = 0; t < 30 * 90; t++) {
    g->tick(); g->takeFx();
    for (auto& u : g->units) if (u.active && u.citizen.role == Civic::Traffic) {
      if (last.count(u.id)) gone[u.id] += distXZ(last[u.id], u.pos); else if (t) continue;
      last[u.id] = u.pos;
      if (t % 30) continue;
      samples++;
      const Ground k = g->world.groundType(u.pos.x, u.pos.z);
      offRoad += k == Ground::Sidewalk || k == Ground::Plaza || k == Ground::Grass;
    }
  }
  int moving = 0;
  float least = 1e9f, sum = 0;
  for (auto& [id, d] : gone) { moving += d > 150; least = std::min(least, d); sum += d; }
  int hurt = 0;
  for (auto& u : g->units) hurt += u.active && u.down;
  std::printf("  %d cars, %d left, %d went over 150 m in 90 s (least %.0f, mean %.0f), %d of %d off the road, %d hurt\n", cars, count(*g, Civic::Traffic), moving, double(least), double(sum / float(gone.size())), offRoad, samples, hurt);
  CHECK(moving > int(gone.size()) * 3 / 4 && offRoad < samples / 50 && hurt == 0);
  CHECK(count(*g, Civic::Traffic) >= cars - 3);
}

TEST(people_run_from_a_blast_and_drivers_leave_their_cars) {
  auto g = quietCity(7, 3);
  run(*g, 2);
  Unit* w = firstOf(*g, Civic::Walker);
  const UnitId id = w->id;
  const Vec3 at = w->pos + Vec3{9, 0, 0};
  g->explode(at, 3, 30, {nullptr, -1, Team::Civilians, true, 5});
  const float before = distXZ(g->units[size_t(id)].pos, at);
  run(*g, 1);
  CHECK(g->units[size_t(id)].citizen.panic > 0);
  run(*g, 4);
  CHECK(distXZ(g->units[size_t(id)].pos, at) > before + 8);
  const int cars = count(*g, Civic::Traffic);
  for (int i = 0; i < 6; i++) {
    Unit* c = nullptr;
    for (auto& u : g->units) if (u.active && u.citizen.role == Civic::Traffic && u.citizen.panic <= 0) { c = &u; break; }
    if (!c) break;
    g->explode(c->pos + yawDir(c->yaw) * 12.f, 3, 30, {nullptr, -1, Team::Civilians, true, 5});
    run(*g, .5f);
  }
  CHECK(count(*g, Civic::Traffic) < cars);
}

TEST(the_hurt_are_helped_up_and_the_city_remembers) {
  auto g = quietCity();
  Unit* w = firstOf(*g, Civic::Walker);
  const UnitId id = w->id;
  fell(*g, *w);
  CHECK(g->units[size_t(id)].down && g->tally.hurt == 0);
  run(*g, 3);
  CHECK(g->units[size_t(id)].down);
  const float rep = g->record.reputation;
  order(*g, 0, moveTo(g->units[size_t(id)].pos));
  for (int i = 0; i < 60 && g->units[size_t(id)].down; i++) run(*g, 1);
  CHECK(!g->units[size_t(id)].down && g->units[size_t(id)].vitals.health > 0);
  CHECK(g->tally.saved == 1 && g->record.saved == 1 && g->record.reputation > rep);
  const TeamRecord back = [&] { std::vector<std::string> e; return loadTeam(defs().team, parseData(saveTeam(g->record), "t", e)); }();
  CHECK(back.saved == 1 && std::fabs(back.reputation - g->record.reputation) < .01f);
}

TEST(only_the_teams_own_damage_is_held_against_it) {
  auto g = quietCity();
  const Building& b = g->world.buildings[0];
  const Vec3 wall{float(b.lo.x) * kVoxel, kCityLevel + 3, float(b.lo.z + b.hi.z) * .5f * kVoxel};
  const float rep = g->record.reputation;
  for (int i = 0; i < 6; i++) { g->explode(wall + Vec3{0, 0, float(i) * 2 - 5}, 5, 120, {nullptr, -1, Team::Villains, true, 0}); run(*g, .3f); }
  CHECK(g->tally.all > .2f && g->tally.damage == 0 && g->record.reputation == rep);
  const Building& c = g->world.buildings[1];
  const Vec3 other{float(c.lo.x) * kVoxel, kCityLevel + 3, float(c.lo.z + c.hi.z) * .5f * kVoxel};
  for (int i = 0; i < 12; i++) { g->explode(other + Vec3{float(i), 0, 0}, 6, 200, {nullptr, 0, Team::Heroes, true, 0}); run(*g, .3f); }
  std::printf("  %s by the team of %s, reputation %.1f\n", dollars(g->tally.damage).c_str(), dollars(g->tally.all).c_str(), double(g->record.reputation));
  CHECK(g->tally.damage > 1 && g->record.reputation < rep);
}

TEST(police_come_to_a_long_fight_and_turn_on_a_menace) {
  for (const bool menace : {false, true}) {
    auto g = newGame();
    g->record.reputation = menace ? 5.f : 90.f;
    g->startCustom({"big_monday"}, {{"enforcer", 1}});
    UnitId foe = -1;
    for (auto& u : g->units) if (u.team == Team::Villains) foe = u.id;
    for (int s = 0; s < 75; s++) {   // a fight that nobody wins
      g->units[size_t(foe)].sinceHit = 0;
      g->rules->restore(g->units[size_t(foe)].combat); g->rules->restore(g->units[0].combat);
      run(*g, 1);
      if (firstOf(*g, Civic::Officer)) break;
    }
    int officers = 0;
    for (auto& u : g->units) if (u.citizen.role == Civic::Officer) { officers++; CHECK(u.team == (menace ? Team::Hunters : Team::Police)); }
    CHECK(officers >= 2);
    CHECK(firstOf(*g, Civic::Officer));   // out of the car
    if (menace) { g->record.reputation = 60; run(*g, 1); for (auto& u : g->units) if (u.citizen.role == Civic::Officer && !u.down) CHECK(u.team == Team::Police); }
  }
}

TEST(a_driver_gives_up_the_car_to_a_hero) {
  auto g = newGame();
  g->startCustom({"quickstep"}, {});
  run(*g, 1);
  Unit* car = firstOf(*g, Civic::Traffic);
  const UnitId id = car->id, driver = car->riders[0];
  Order o; o.type = Order::Board; o.target = id;
  order(*g, 0, o);
  for (int i = 0; i < 60 && g->units[0].aboard < 0; i++) { run(*g, 1); if (g->units[0].orders.empty() && g->units[0].aboard < 0 && g->unit(id)) order(*g, 0, o); }
  CHECK(g->units[0].aboard == id && g->units[size_t(id)].team == Team::Heroes && g->units[size_t(id)].citizen.role == Civic::None);
  CHECK(g->units[size_t(driver)].active && g->units[size_t(driver)].aboard < 0 && !g->units[size_t(driver)].down);
}

TEST(a_battle_ends_with_a_front_page) {
  auto g = newGame();
  g->startMission();
  for (auto& u : g->units) if (u.active && u.team == Team::Heroes) g->rules->worldDamage(u.combat, -1, 1e5f);
  run(*g, 1);
  CHECK(g->outcome == Outcome::Lost && !g->headline.empty() && g->headline.find('{') == std::string::npos);
  CHECK(g->record.reputation < kFreshReputation);
}

TEST(city_life_repeats_exactly) {
  uint64_t sum[2];
  for (int i = 0; i < 2; i++) { auto g = newGame(11); g->startMission(); float next = 0; for (int t = 0; t < 30 * 25; t++) { autoplay(*g, next); g->tick(); g->takeFx(); } sum[i] = g->checksum(); }
  CHECK(sum[0] == sum[1]);
}
