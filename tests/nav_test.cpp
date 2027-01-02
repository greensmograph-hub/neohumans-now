#include "check.h"
#include "nav/nav_grid.h"
using namespace neo;

static NavGrid walled(int gapLo, int gapHi) {  // a wall at x = 20 with a gap
  NavGrid g;
  g.init(40, 40);
  for (int y = 0; y < 40; y++) for (int x = 0; x < 40; x++) g.setCost({x, y}, uint8_t(x == 20 && (y < gapLo || y > gapHi) ? 0 : 1));
  g.refresh({0, 0}, {39, 39});
  return g;
}
TEST(path_goes_through_the_gap) {
  NavGrid g = walled(30, 33);
  std::vector<Vec3> p;
  CHECK(g.findPath({2, 0, 2}, {18, 0, 2}, .35f, p));
  CHECK(!p.empty() && length(p.back() - Vec3{18, 0, 2}) < 1);
  bool south = false;
  for (auto& v : p) south = south || v.z > 14;
  CHECK(south);
}
TEST(wide_bodies_do_not_fit_narrow_gaps) {
  NavGrid g = walled(30, 31);
  std::vector<Vec3> p;
  g.findPath({2, 0, 2}, {18, 0, 2}, 1.4f, p);
  CHECK(p.empty() || p.back().x < 10.5f);
}
TEST(line_clear_sees_walls) {
  NavGrid g = walled(30, 33);
  CHECK(!g.lineClear({2, 0, 2}, {18, 0, 2}, .35f));
  CHECK(g.lineClear({2, 0, 2}, {2, 0, 18}, .35f));
}
