// The story: every chapter can be started on its own, as a saved game does, and can be won and lost.
#include "game_fixture.h"

static void playTo(Game& g, float until, bool helped) {
  float next = 0;
  const int chapter = g.stage;
  while (g.time < until && g.outcome == Outcome::Playing && g.stage == chapter) {
    autoplay(g, next);
    // Only whether it can be finished is asked here, so the team does not get hurt.
    if (helped && g.tickCount % 30 == 0) for (auto& u : g.units) if (u.team == Team::Heroes) g.rules->renew(u.combat, {u.def->rules, int(u.team), u.pos});
    g.tick();
    g.takeFx();
  }
}
TEST(story_is_read_whole) {
  CHECK(defs().story.size() == 8);
  for (auto& c : defs().story) CHECK(!c.title.empty() && !c.objective.empty() && !c.lines.empty() && c.start.x > 0);
}
TEST(every_story_chapter_can_be_won_from_a_save) {
  for (int n = 0; n < int(defs().story.size()); n++) {
    auto g = newGame(7);
    g->startStory({}, n, 100);
    CHECK(g->stage == n && g->storyTime >= 100);
    playTo(*g, 420, true);
    if (g->stage != n + 1) std::printf("  chapter %d: stuck at %s (%s)\n", n + 1, g->objective.c_str(), g->progress.c_str());
    CHECK(g->stage == n + 1);
  }
}
TEST(a_new_chapter_finds_the_team_on_its_feet) {
  auto g = newGame(7);
  g->startStory({}, 1);
  const UnitId hurt = 0;
  g->rules->worldDamage(g->unit(hurt)->combat, -1, 1e5f);
  g->tick(); g->tick();
  CHECK(g->unit(hurt)->down);
  playTo(*g, 300, false);
  CHECK(g->stage == 2);
  if (g->stage == 2) { const Unit& u = *g->unit(hurt); CHECK(!u.down && u.vitals.health >= u.vitals.maxHealth * .99f); order(*g, hurt, moveTo(u.pos + Vec3{0, 0, 12})); const Vec3 was = u.pos; run(*g, 2); CHECK(distXZ(g->unit(hurt)->pos, was) > 3); }
}
TEST(doing_nothing_loses_the_last_chapter) {
  auto g = newGame(7);
  g->startStory({}, 7);
  for (auto& u : g->units) if (u.team == Team::Heroes) { u.pos = u.prevPos = u.home = {240, kCityLevel, 20}; Command c; c.type = Command::Hold; c.units = {u.id}; g->command(c); }
  run(*g, 150);
  CHECK(g->outcome == Outcome::Lost && !g->defeat.empty());
}
