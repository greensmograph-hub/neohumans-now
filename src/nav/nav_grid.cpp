#include "nav/nav_grid.h"
#include <functional>

namespace neo {

void NavGrid::init(int w, int h) {
  w_ = w; h_ = h;
  cost_.assign(size_t(w) * size_t(h), 1);
  clear_.assign(cost_.size(), kMaxClear);
  nodes_.assign(cost_.size(), Node{0, -1, 0, false});
  seen_.assign(cost_.size(), 0);
}

// Clearance is the distance in cells to the nearest blocked cell (Chebyshev), capped.
void NavGrid::refresh(IVec2 lo, IVec2 hi) {
  const int x0 = std::max(lo.x - kMaxClear, 0), y0 = std::max(lo.y - kMaxClear, 0);
  const int x1 = std::min(hi.x + kMaxClear, w_ - 1), y1 = std::min(hi.y + kMaxClear, h_ - 1);
  auto at = [&](int x, int y) -> int { return x < 0 || y < 0 || x >= w_ || y >= h_ ? 0 : clear_[size_t(x) + size_t(w_) * size_t(y)]; };
  for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) clear_[size_t(x) + size_t(w_) * size_t(y)] = cost_[size_t(x) + size_t(w_) * size_t(y)] ? kMaxClear : 0;
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) {
      uint8_t& c = clear_[size_t(x) + size_t(w_) * size_t(y)];
      c = uint8_t(std::min({int(c), at(x - 1, y) + 1, at(x, y - 1) + 1, at(x - 1, y - 1) + 1, at(x + 1, y - 1) + 1}));
    }
  for (int y = y1; y >= y0; y--)
    for (int x = x1; x >= x0; x--) {
      uint8_t& c = clear_[size_t(x) + size_t(w_) * size_t(y)];
      c = uint8_t(std::min({int(c), at(x + 1, y) + 1, at(x, y + 1) + 1, at(x + 1, y + 1) + 1, at(x - 1, y + 1) + 1}));
    }
}

Vec3 NavGrid::nearestWalkable(Vec3 p, float radius, float maxDist) const {
  IVec2 c = cell(p);
  if (walkable(c, radius)) return p;
  for (int r = 1; r <= int(maxDist / kNavCell); r++) {
    float best = 1e9f;
    Vec3 found;
    for (int dy = -r; dy <= r; dy++)
      for (int dx = -r; dx <= r; dx += (dy == -r || dy == r) ? 1 : 2 * r) {
        IVec2 n{c.x + dx, c.y + dy};
        if (!walkable(n, radius)) continue;
        float d = distXZ(centre(n), p);
        if (d < best) { best = d; found = centre(n); }
      }
    if (best < 1e9f) { found.y = p.y; return found; }
  }
  return p;
}

bool NavGrid::lineClear(Vec3 a, Vec3 b, float radius) const {
  float d = distXZ(a, b);
  int n = std::max(1, int(d / (kNavCell * .5f)));
  for (int i = 0; i <= n; i++) if (!walkable(lerp(a, b, float(i) / float(n)), radius)) return false;
  return true;
}

// Whether the goal lies in a small pocket that the start is not in: a walled yard, a roofless shell.
bool NavGrid::shutIn(IVec2 goal, IVec2 start, float radius) {
  constexpr size_t kPocket = 3000;
  const uint32_t mark = ++stamp_;
  const int from = int(index(start));
  std::vector<int>& cells = flood_;
  cells.assign(1, int(index(goal)));
  seen_[size_t(cells[0])] = mark;
  for (size_t at = 0; at < cells.size(); at++) {
    if (cells[at] == from || cells.size() > kPocket) return false;
    const IVec2 c{cells[at] % w_, cells[at] / w_};
    for (IVec2 m : {IVec2{c.x + 1, c.y}, IVec2{c.x - 1, c.y}, IVec2{c.x, c.y + 1}, IVec2{c.x, c.y - 1}}) {
      if (!walkable(m, radius)) continue;
      const int k = int(index(m));
      if (seen_[size_t(k)] != mark) { seen_[size_t(k)] = mark; cells.push_back(k); }
    }
  }
  return true;
}

bool NavGrid::findPath(Vec3 a, Vec3 b, float radius, std::vector<Vec3>& out, int maxNodes) {
  out.clear();
  visited_ = 0;
  a = nearestWalkable(a, radius, 4);
  Vec3 goalPos = nearestWalkable(b, radius, 12);
  IVec2 s = cell(a), g = cell(goalPos);
  if (!inside(s) || !inside(g)) return false;
  if (lineClear(a, goalPos, radius)) { out.push_back(goalPos); return true; }

  const uint32_t stamp = ++stamp_;
  open_.clear();
  auto h = [&](IVec2 c) { float dx = float(std::abs(c.x - g.x)), dy = float(std::abs(c.y - g.y)); return std::max(dx, dy) + .4142f * std::min(dx, dy); };
  int start = int(index(s)), goal = int(index(g));
  nodes_[size_t(start)] = {0, -1, stamp, false};
  open_.push_back({h(s), start});
  int best = start, visited = 0;
  float bestH = h(s);
  while (!open_.empty() && visited < maxNodes) {
    std::pop_heap(open_.begin(), open_.end(), std::greater<>());
    int i = open_.back().second;
    open_.pop_back();
    Node& n = nodes_[size_t(i)];
    if (n.closed) continue;
    n.closed = true;
    visited++;
    // A goal that cannot be reached would have the whole map searched, again and again. Find out early,
    // and then settle for the nearest place found so far.
    if (visited == 2500 && shutIn(g, s, radius)) maxNodes = 3500;
    IVec2 c{i % w_, i / w_};
    if (float hh = h(c); hh < bestH) { bestH = hh; best = i; }
    if (i == goal) { best = i; break; }
    const float base = n.g;
    for (int dy = -1; dy <= 1; dy++)
      for (int dx = -1; dx <= 1; dx++) {
        if (!dx && !dy) continue;
        IVec2 m{c.x + dx, c.y + dy};
        if (!walkable(m, radius)) continue;
        if (dx && dy && (!walkable(IVec2{c.x + dx, c.y}, radius) || !walkable(IVec2{c.x, c.y + dy}, radius))) continue;
        int k = int(index(m));
        float gg = base + (dx && dy ? 1.4142f : 1.f) * float(cost_[size_t(k)]);
        Node& t = nodes_[size_t(k)];
        if (t.stamp == stamp && (t.closed || t.g <= gg)) continue;
        t = {gg, i, stamp, false};
        open_.push_back({gg + h(m) * 1.3f, k});
        std::push_heap(open_.begin(), open_.end(), std::greater<>());
      }
  }
  visited_ = visited;
  std::vector<Vec3> raw;
  for (int i = best; i >= 0; i = nodes_[size_t(i)].parent) raw.push_back(centre({i % w_, i / w_}));
  std::reverse(raw.begin(), raw.end());
  if (best == goal) raw.back() = goalPos;
  // Pull the string tight.
  Vec3 from = a;
  for (size_t i = 0; i < raw.size();) {
    size_t far = i;
    for (size_t k = i + 1; k < raw.size() && k < i + 48; k++) if (lineClear(from, raw[k], radius)) far = k; else if (k > far + 10) break;
    out.push_back(raw[far]);
    from = raw[far];
    i = far + 1;
  }
  return best != start;
}

}  // namespace neo
