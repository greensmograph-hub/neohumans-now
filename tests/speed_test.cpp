// The picture-quality rule, the speed test's sums, and giving a power without losing an order.
#include "app/benchmark.h"
#include "game_fixture.h"
#include "gfx/quality.h"

TEST(quality_steps_down_when_drawing_is_too_slow) {
  AutoQuality q;
  for (int i = 0; i < 400 && q.level() > 0; i++) q.frame(40, 8, 38);
  CHECK(q.level() == 0);
}
TEST(quality_leaves_a_slow_screen_alone) {
  AutoQuality q;
  for (int i = 0; i < 1000; i++) q.frame(20, 4, 5);   // 50 Hz and mostly idle
  CHECK(q.level() == kQualities - 1);
}
TEST(quality_does_not_flicker) {
  AutoQuality q;
  for (int i = 0; i < 200 && q.level() == kQualities - 1; i++) q.frame(30, 5, 20);
  CHECK(q.level() == kQualities - 2);
  for (int i = 0; i < 2000; i++) q.frame(16, 4, 4);   // half a minute of easy going
  CHECK(q.level() == kQualities - 2);
}
TEST(speed_test_reports_average_and_slowest) {
  std::vector<float> f(99, 10.f);
  f.push_back(100);
  const SpeedResult r = measure(f);
  CHECK(r.fps > 91 && r.fps < 92 && r.slowest > 9.9f && r.slowest < 10.1f);
}
TEST(a_power_does_not_lose_the_order) {
  auto g = newGame();
  const UnitId id = g->spawn("skylance", Team::Heroes, {76, 0, 138});
  order(*g, id, moveTo({76, 0, 40}));
  Order p; p.type = Order::UsePower; p.power = 0; p.pos = {76, 1, 120};
  order(*g, id, p);
  const Unit* u = g->unit(id);
  CHECK(u->orders.size() == 2 && u->orders.front().type == Order::UsePower && u->orders.back().type == Order::Move);
  run(*g, 3);
  CHECK(g->unit(id)->orders.empty() || g->unit(id)->orders.front().type == Order::Move);
}
