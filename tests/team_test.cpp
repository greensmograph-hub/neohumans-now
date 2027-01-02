// The team between battles: levels, perks, injuries, friendships, and the minions in the fight.
#include "game_fixture.h"

static std::unique_ptr<Game> teamGame(uint32_t seed = 7) { auto g = newGame(seed); g->record.crew = "watch"; return g; }
static void strike(Game& g, UnitId id) { g.rules->worldDamage(g.unit(id)->combat, -1, 1e5f); }
// Ends the chapter by felling everyone in it.
static void clearChapter(Game& g) {
  const int chapter = g.stage;
  for (int s = 0; s < 240 && g.stage == chapter && g.outcome == Outcome::Playing && !g.settled; s++) {
    for (auto& u : g.units) if (u.active && !u.down && hostile(Team::Heroes, u.team)) strike(g, u.id);
    run(g, 1);
  }
}

TEST(the_team_file_fits_the_combat_rules) {
  const TeamRules& t = defs().team;
  CHECK(t.perks.size() >= 12 && t.personalities.size() >= 6 && t.crews.size() >= 4 && !t.talks.empty());
  CHECK(t.crew("none") && t.crew("watch") && t.crew(TeamRecord{}.crew));
  auto g = newGame();
  const UnitId id = g->spawn("big_monday", Team::Heroes, {90, 0, 100});
  auto known = [&](const std::string& s) { const bool ok = g->rules->statusName(s) != s; if (!ok) std::printf("  no status %s\n", s.c_str()); return ok; };
  for (auto& p : t.perks) CHECK((p.rule.empty() || known(p.rule)) && !p.text.empty());
  for (auto& p : t.personalities) { CHECK((p.rule.empty() || known(p.rule)) && (p.alone.empty() || known(p.alone))); for (const char* when : {"start", "kill", "hurt", "down", "boss", "level", "win", "idle"}) CHECK(p.lines.count(when) && !p.lines.at(when).empty()); }
  for (const char* s : {"veteran", "seasoned", "bond_1", "bond_2", "bond_3", "avenging_friend"}) CHECK(known(s));
  bool any = false;
  for (auto& [wound, w] : t.wounds) { CHECK(known(wound)); any |= w.common && g->rules->canSuffer(g->unit(id)->combat, wound); }
  CHECK(any);
  for (auto& [who, d] : defs().units) if (!d.personality.empty()) CHECK(t.personality(d.personality));
}

TEST(perks_are_offered_once_and_in_their_time) {
  const TeamRules& t = defs().team;
  Career c;
  CHECK(levelOf(c) == 1 && perkOffer(t, "skylance", c).empty());
  c.xp = xpForLevel(kTopLevel) + 999;
  CHECK(levelOf(c) == kTopLevel && perksToPick(c) == kTopLevel - 1);
  while (perksToPick(c)) {
    const auto offer = perkOffer(t, "skylance", c);
    CHECK(offer.size() == 3 && offer == perkOffer(t, "skylance", c));
    if (offer.empty()) return;
    for (auto* p : offer) CHECK(p->needs <= int(c.perks.size()) + 2 && std::find(c.perks.begin(), c.perks.end(), p->id) == c.perks.end());
    c.perks.push_back(offer[0]->id);
  }
}

static std::vector<DataBlock> blocks(const std::string& text) { std::vector<std::string> e; return parseData(text, "test", e); }
TEST(a_record_survives_saving_and_bad_files) {
  const TeamRules& t = defs().team;
  TeamRecord r;
  r.won = 6; r.crew = "medics";
  Career& c = r.careers["hero:my_hero_2"];
  c.xp = 500; c.battles = 4; c.takedowns = 31; c.falls = 2; c.perks = {"tough", "focus"}; c.hurts = {{"limp", 2}, {"concussion", 1}};
  r.together[bondKey("skylance", "hero:my_hero_2")] = 7;
  const TeamRecord b = loadTeam(t, blocks(saveTeam(r)));
  const Career& k = b.of("hero:my_hero_2");
  CHECK(b.won == 6 && b.crew == "medics" && std::fabs(k.xp - 500) < .1f && k.battles == 4 && k.takedowns == 31 && k.falls == 2);
  CHECK(k.perks == c.perks && k.hurts.size() == 2 && k.hurts[0].id == "limp" && k.hurts[0].battles == 2);
  CHECK(bondLevel(b, "hero:my_hero_2", "skylance") == 2);
  const TeamRecord bad = loadTeam(t, blocks("[team record]\ncrew = loaders\nwon = -4\n[career x]\nxp = -50\nperks = tough, tough, nonsense\ninjuries = limp, limp 99, what 3\n"));
  CHECK(bad.crew == "watch" && bad.won == 0 && bad.of("x").xp == 0 && bad.of("x").perks.empty() && bad.of("x").hurts.size() <= 1);
}

TEST(the_menu_keeps_its_choices_when_a_battle_ends) {
  TeamRecord menu, battle;
  battle.careers["skylance"].xp = menu.careers["skylance"].xp = xpForLevel(3);
  menu.careers["skylance"].perks = {"tough"}; menu.crew = "none";
  battle.careers["skylance"].perks = {"focus"}; battle.careers["skylance"].xp = xpForLevel(4); battle.won = 3;
  battle.careers["hero:"].xp = 50;
  absorb(menu, battle);
  CHECK(menu.crew == "none" && menu.won == 3 && levelOf(menu.careers["skylance"]) == 4 && !menu.careers.count("hero:"));
  CHECK((menu.careers["skylance"].perks == std::vector<std::string>{"tough", "focus"}));
}

TEST(a_career_shows_in_the_fight) {
  auto raw = newGame(), old = newGame(), hurt = newGame();
  old->record.careers["big_monday"].xp = xpForLevel(8);
  hurt->record.careers["big_monday"].hurts = {{"deep_wound", 2}};
  const Vec3 at{90, 0, 100};
  auto health = [&](Game& g) { const Vitals v = g.vitals(*g.unit(g.spawn("big_monday", Team::Heroes, at))); CHECK(v.health > v.maxHealth * .99f); return v.maxHealth; };
  const float a = health(*raw), b = health(*old), c = health(*hurt);
  CHECK(b > a * 1.2f && c < a * .95f);
  // Nobody else is touched by it.
  CHECK(old->rules->injuries(old->units[0].combat).empty() && hurt->rules->injuries(hurt->units[0].combat).size() == 1);
}

TEST(taking_people_down_teaches) {
  auto g = newGame();
  const UnitId hero = g->spawn("skylance", Team::Heroes, {90, 0, 100}), mate = g->spawn("quickstep", Team::Heroes, {94, 0, 100});
  for (int i = 0; i < 12; i++) {
    const UnitId foe = g->spawn("thug", Team::Villains, {96, 0, 110});
    g->unit(foe)->lastHitBy = hero;
    g->rules->worldDamage(g->unit(foe)->combat, g->unit(hero)->combat, 1e5f);
    run(*g, .2f);
  }
  CHECK(g->record.of("skylance").xp > g->record.of("quickstep").xp && g->record.of("quickstep").xp > 0);
  CHECK(g->record.of("skylance").takedowns > 0);
  CHECK(mate >= 0);
}

TEST(a_won_chapter_leaves_its_marks) {
  auto g = teamGame();
  g->record.careers["quickstep"].hurts = {{"limp", 1}};
  g->record.careers["resting"].hurts = {{"limp", 3}};
  g->startStory({}, 0);
  run(*g, 1);
  // Big Monday goes down where no teammate is near enough to pick them up, and wakes up with something.
  for (auto& u : g->units) if (u.team == Team::Heroes && u.id != 1) CHECK(distXZ(u.pos, g->unit(1)->pos = {90, 0, 100}) > 10);
  strike(*g, 1);
  run(*g, .5f);
  CHECK(g->unit(1)->down);
  clearChapter(*g);
  CHECK(g->settled == 1 && g->record.won == 1);
  CHECK(g->record.of("big_monday").hurts.size() == 1 && g->record.of("big_monday").falls == 1);
  CHECK(g->record.of("quickstep").hurts.empty());
  CHECK(!g->record.of("resting").hurts.empty() && g->record.of("resting").hurts[0].battles == 1);
  CHECK(g->record.together[bondKey("skylance", "big_monday")] == 1 && !g->report.empty());
}

TEST(a_teammate_close_by_picks_up_the_fallen) {
  auto g = newGame();
  const UnitId hero = g->spawn("big_monday", Team::Heroes, {90, 0, 100}), mate = g->spawn("skylance", Team::Heroes, {110, 0, 100});
  strike(*g, hero);
  run(*g, 4);
  CHECK(g->unit(hero)->down);              // nobody near
  g->unit(mate)->pos = g->unit(hero)->pos + Vec3{1.5f, 0, 0};
  run(*g, 4);
  CHECK(!g->unit(hero)->down && g->vitals(*g->unit(hero)).health > 0);
}

TEST(the_team_keeps_the_formation_it_was_given) {
  for (const char* who : {"quickstep", "skylance"}) {   // on foot, and from the air
    auto g = newGame();
    const UnitId hero = g->spawn("big_monday", Team::Heroes, {90, 0, 100}), mate = g->spawn(who, Team::Heroes, {110, 0, 100});
    strike(*g, hero);
    run(*g, 6);
    CHECK(g->unit(hero)->down);
    g->autoRescue = true;
    run(*g, 14);
    CHECK(!g->unit(hero)->down && !g->unit(mate)->down);
  }
  auto g = newGame();
  const UnitId a = g->spawn("big_monday", Team::Heroes, {76, 0, 100}), b = g->spawn("skylance", Team::Heroes, {76, 0, 130});
  auto apart = [&] { return distXZ(g->unit(a)->pos, g->unit(b)->pos); };
  g->formation = Formation::StayClose;
  run(*g, 8);
  CHECK(apart() < 18);
  g->formation = Formation::SpreadOut;
  g->unit(b)->pos = g->unit(a)->pos + Vec3{1, 0, 0};
  run(*g, 6);
  CHECK(apart() > 7);
  g->formation = Formation::Grounded;
  run(*g, 4);
  order(*g, b, moveTo({76, 0, 60}));
  run(*g, 3);
  CHECK(g->unit(b)->move != Move::Air && g->unit(b)->pos.y < kCityLevel + 3);
}

TEST(losing_costs_no_more_than_the_battle) {
  auto g = teamGame();
  g->record.careers["skylance"].hurts = {{"limp", 2}};
  g->startStory({}, 0);
  run(*g, .5f);
  for (auto& u : g->units) if (u.team == Team::Heroes && !u.minion) strike(*g, u.id);
  run(*g, 2);
  CHECK(g->outcome == Outcome::Lost);      // although the minions still stand
  CHECK(std::any_of(g->units.begin(), g->units.end(), [](auto& u) { return u.minion && !u.down; }));
  CHECK(g->settled == 1 && g->record.won == 0 && g->record.of("big_monday").hurts.empty());
  CHECK(g->record.of("skylance").hurts.size() == 1 && g->record.of("skylance").hurts[0].battles == 2);
}

TEST(minions_follow_stay_and_come_back) {
  auto g = teamGame();
  g->startCustom({"big_monday"}, {}, false);
  std::vector<UnitId> crew;
  for (auto& u : g->units) if (u.minion) crew.push_back(u.id);
  CHECK(crew.size() >= 4);
  if (crew.empty()) return;
  const Vec3 from = g->unit(0)->pos, to = g->world.nav.nearestWalkable(from + Vec3{0, 0, from.z > 128 ? -40.f : 40.f}, 1);
  auto far = [&](Vec3 p) { float d = 0; for (UnitId id : crew) d = std::max(d, distXZ(g->unit(id)->pos, p)); return d; };
  order(*g, 0, moveTo(to));
  run(*g, 16);
  CHECK(distXZ(g->unit(0)->pos, to) < 4 && far(g->unit(0)->pos) < 16);
  Command go; go.units = crew; go.order = moveTo(from);
  g->command(go);
  run(*g, 16);
  CHECK(far(from) < 12);
  Command back; back.type = Command::Follow; back.units = crew; back.order.target = 0;
  g->command(back);
  run(*g, 16);
  CHECK(far(g->unit(0)->pos) < 16);
}

TEST(the_same_team_fights_the_same_battle) {
  uint64_t sum[2];
  for (auto& s : sum) {
    auto g = teamGame(3);
    g->record.careers["skylance"].xp = 300;
    g->startMission();
    float next = 0;
    while (g->time < 25) { autoplay(*g, next); g->tick(); g->takeFx(); }
    CHECK(!g->record.of("skylance").perks.empty());
    s = g->checksum();
  }
  CHECK(sum[0] == sum[1]);
}
