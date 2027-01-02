// Ground navigation. A grid of half-metre cells with a clearance value, plus A* over it.
// The world fills in which cells are blocked; units of any size ask for a path with their radius.
#pragma once
#include <vector>
#include "core/math.h"

namespace neo {

constexpr float kNavCell = 0.5f;

class NavGrid {
 public:
  void init(int w, int h);
  int width() const { return w_; }
  int height() const { return h_; }
  IVec2 cell(Vec3 p) const { return {int(std::floor(p.x / kNavCell)), int(std::floor(p.z / kNavCell))}; }
  Vec3 centre(IVec2 c) const { return {(float(c.x) + .5f) * kNavCell, 0, (float(c.y) + .5f) * kNavCell}; }
  bool inside(IVec2 c) const { return c.x >= 0 && c.y >= 0 && c.x < w_ && c.y < h_; }

  // cost: 0 blocked, 1 normal, higher is slower going.
  void setCost(IVec2 c, uint8_t cost) { if (inside(c)) cost_[index(c)] = cost; }
  uint8_t cost(IVec2 c) const { return inside(c) ? cost_[index(c)] : uint8_t(0); }
  // Call after changing costs in [lo,hi]; refreshes clearance around it.
  void refresh(IVec2 lo, IVec2 hi);

  bool walkable(IVec2 c, float radius) const { return inside(c) && float(clear_[index(c)]) * kNavCell >= radius + .01f && cost_[index(c)] <= worst_; }
  bool walkable(Vec3 p, float radius) const { return walkable(cell(p), radius); }
  // Nearest walkable cell centre within maxDist, or the point itself if there is none.
  Vec3 nearestWalkable(Vec3 p, float radius, float maxDist = 8) const;
  bool lineClear(Vec3 a, Vec3 b, float radius) const;
  // Smoothed waypoints from a to b, excluding a. Goes as close as it can if b is out of reach.
  // Returns false only if there is nowhere to go.
  bool findPath(Vec3 a, Vec3 b, float radius, std::vector<Vec3>& out, int maxNodes = 15000);
  // The same for what cannot go everywhere: cells that cost more than worst are as good as walls.
  bool findPath(Vec3 a, Vec3 b, float radius, std::vector<Vec3>& out, int maxNodes, uint8_t worst) { worst_ = worst; const bool found = findPath(a, b, radius, out, maxNodes); worst_ = 255; return found; }
  int visited() const { return visited_; }   // cells the last findPath looked at: what it cost

 private:
  size_t index(IVec2 c) const { return size_t(c.x) + size_t(w_) * size_t(c.y); }
  bool shutIn(IVec2 goal, IVec2 start, float radius);
  static constexpr int kMaxClear = 7;
  int w_ = 0, h_ = 0;
  std::vector<uint8_t> cost_, clear_;
  struct Node { float g; int parent; uint32_t stamp; bool closed; };
  std::vector<Node> nodes_;
  std::vector<std::pair<float, int>> open_;
  std::vector<uint32_t> seen_;
  std::vector<int> flood_;
  uint32_t stamp_ = 0;
  int visited_ = 0;
  uint8_t worst_ = 255;
};

}  // namespace neo
