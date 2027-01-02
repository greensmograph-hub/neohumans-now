// The tutorial: every lesson can be done by doing what it says, skipped, and survived.
#include "game_fixture.h"
#include <set>

static void tell(Game& g, const std::string& word) { Command c; c.type = Command::Did; c.word = word; g.command(c); }
static std::vector<UnitId> heroes(const Game& g) { std::vector<UnitId> v; for (auto& u : g.units) if (u.active && !u.down && u.team == Team::Heroes && u.def->hero) v.push_back(u.id); return v; }
static const Unit* foeNear(const Game& g, const Unit& u) {
  const Unit* best = nullptr;
  for (auto& o : g.units) if (o.active && !o.down && o.team == Team::Villains && (!best || distXZ(o.pos, u.pos) < distXZ(best->pos, u.pos))) best = &o;
  return best;
}
// One thing a player would do next, asked for about once a second.
static void follow(Game& g, float& next) {
  const Lesson& l = *g.lesson.lesson;
  if (l.tasks.empty()) { tell(g, "next"); return; }
  for (size_t i = 0; i < l.tasks.size(); i++) {
    const std::string& t = l.tasks[i].what;
    if (g.lesson.got[i] >= l.tasks[i].need) continue;
    auto all = heroes(g);
    if (all.empty()) return;
    Command c;
    c.units = all;
    if (t == "cross" || t == "reach") { c.order.type = l.tasks[0].what == "cross" ? Order::TravelTo : Order::Move; c.order.pos = l.at; if (g.unit(all[0])->orders.empty()) g.command(c); }
    else if (t == "attack" || t == "beat") { float now = 0; (void)next; autoplay(g, now); }
    else if (t == "power" || t == "caster") {
      for (UnitId id : all) if (const Unit* f = foeNear(g, *g.unit(id)); f && g.unit(id)->orders.empty()) for (int s = 0; s < kPowerSlots; s++) {
        const PowerDef* p = g.slotPower(*g.unit(id), s);
        if (!p || p->shape == PowerShape::Ward || !g.rules->canUse(g.unit(id)->combat, *p)) continue;
        Order o; o.type = Order::UsePower; o.power = s; o.target = f->id; o.pos = f->pos;
        order(g, id, o);
        break;
      }
    } else if (t == "lift" || t == "throw") {
      for (UnitId id : all) { const Unit& u = *g.unit(id); if (u.def->id != "big_monday" || !u.orders.empty()) continue;
        Order o;
        if (g.held(u)) { const Unit* f = foeNear(g, u); if (!f) return; o.type = Order::Throw; o.target = f->id; o.pos = f->pos; }
        else { o.type = Order::Grab; o.prop = g.nearestLiftable(u, 30, .8f); CHECK(o.prop >= 0); if (o.prop < 0) return; o.pos = g.world.props[size_t(o.prop)].pos; }
        order(g, id, o);
      }
    } else if (t == "break") {
      const Unit& u = *g.unit(all[1]);
      if (!u.orders.empty()) return;
      for (float a = 0; a < kTau; a += .3f) if (const RayHit h = g.world.voxels.raycast(u.chest(), yawDir(a), 60); h.hit) { Order o; o.type = Order::AttackGround; o.pos = h.pos; order(g, u.id, o); break; }
    } else if (t == "board") {
      for (auto& m : g.units) if (m.active && m.empty() && g.unit(all[0])->orders.empty()) { Order o; o.type = Order::Board; o.target = m.id; o.pos = m.pos; order(g, all[0], o); break; }
    } else if (t == "rescue") {
      for (auto& u : g.units) if (u.active && u.down && u.def->hero) { Order o; o.type = Order::TravelTo; o.pos = u.pos; if (g.unit(all[0])->orders.empty()) order(g, all[0], o); }
    } else tell(g, t);
    return;
  }
}

TEST(lessons_are_read_whole) {
  std::set<std::string> parts;
  for (auto& l : defs().lessons) parts.insert(l.part);
  CHECK(parts == (std::set<std::string>{"basics", "powers", "campaign"}));
}
TEST(every_street_lesson_can_be_done_as_it_says) {
  for (const char* part : {"basics", "powers"}) {
    auto g = newGame(7);
    g->startTraining(part);
    CHECK(g->inTraining() && heroes(*g).size() == 4);
    float next = 0, since = 0;
    int stage = 0;
    for (int i = 0; i < 30 * 900 && g->outcome == Outcome::Playing; i++) {
      if (i % 30 == 0) follow(*g, next);
      g->tick(); g->takeFx();
      since = g->stage == stage ? since + kTick : 0;
      if (g->stage != stage) { std::printf("  %s: %d done at %.0f s\n", part, stage + 1, double(g->time)); stage = g->stage; }
      if (since > 120) { std::printf("  %s: stuck on %s\n", part, g->objective.c_str()); break; }
    }
    CHECK(g->outcome == Outcome::Won);
    CHECK(g->settled == 0);   // practice: no levels, no injuries, no front page
  }
}
TEST(lessons_do_not_finish_by_themselves) {
  auto g = newGame(7);
  g->startTraining("powers");
  run(*g, 90);   // the crooks may come and be beaten, but no power was used
  CHECK(g->stage == 0 && g->outcome == Outcome::Playing);
  CHECK(heroes(*g).size() == 4);
}
TEST(lessons_can_be_skipped_to_the_end) {
  for (const char* part : {"basics", "powers"}) {
    auto g = newGame(7);
    g->startTraining(part);
    for (int i = 0; i < 40 && g->outcome == Outcome::Playing; i++) { tell(*g, "next"); run(*g, 2); }
    CHECK(g->outcome == Outcome::Won);
  }
}
TEST(nobody_bleeds_out_in_a_lesson) {
  auto g = newGame(7);
  g->startTraining("basics");
  for (int i = 0; i < 40 && !g->lesson.wants("rescue"); i++) { tell(*g, "next"); run(*g, 2); }
  CHECK(g->lesson.wants("rescue"));
  for (UnitId id : heroes(*g)) { Command c; c.type = Command::Hold; c.units = {id}; g->command(c); }
  run(*g, 100);
  CHECK(g->lesson.wants("rescue") && g->outcome == Outcome::Playing);
  for (auto& u : g->units) if (u.def->id == "quickstep") CHECK(u.down && u.vitals.bleedOut > 0);
}
TEST(a_beaten_team_tries_the_lesson_again) {
  auto g = newGame(7);
  g->startTraining("powers");
  run(*g, 1);
  for (UnitId id : heroes(*g)) g->rules->worldDamage(g->unit(id)->combat, -1, 1e5f);
  run(*g, 1);
  CHECK(g->outcome == Outcome::Playing && g->stage == 0 && heroes(*g).size() == 4);
}
