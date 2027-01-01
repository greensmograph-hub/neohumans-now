// Water that moves: a shallow-water simulation on half-metre cells. Waves, wakes, flooding and
// draining all come from one rule, that water runs downhill. Bodies push it, blasts throw it
// aside, and a hole dug in the bank lets the river out.
//
// Cheap because calm water sleeps: the map is cut into 8 m tiles and only tiles where something is
// happening, plus their neighbours, are worked on.
#pragma once
#include <utility>
#include <vector>
#include "core/math.h"

namespace neo {

constexpr float kWaterCell = .5f;

// The small swell on open water. It is too slight to simulate, so bodies and the picture (the same
// formula is in gfx/water_pass.cpp) simply add it on top.
inline float waterSwell(float x, float z, float t) { return .05f * std::sin(x * .35f + t * 1.7f) + .04f * std::sin(z * .27f - x * .11f + t * 1.3f); }

class WaterSim {
 public:
  struct Spring { Vec3 at; float rate, left; };
  static constexpr int kTile = 16;      // cells along a tile
  static constexpr float kDry = .012f;  // thinner than this does not count as water

  void init(int n, float restLevel);
  // What the water lies on. Raising it pushes the water up and aside; lowering it lets water in.
  void setBed(int x, int z, float h);
  void fill();                          // floods everything below the rest level, and goes calm
  void tick();

  float depth(float x, float z) const;
  float surface(float x, float z) const;   // the bed's height where it is dry
  Vec2 flow(float x, float z) const;       // metres per second
  float restLevel() const { return rest_; }

  // A body of this radius and draught moves through at this velocity and drags the water with it.
  void push(Vec3 at, float radius, float draught, Vec3 velocity);
  // Throws this much water (cubic metres) from the middle out into a ring.
  void displace(Vec3 at, float radius, float volume);
  void addWater(Vec3 at, float radius, float volume);
  void addFoam(Vec3 at, float radius, float amount);
  // A burst main: runs by itself until it is done.
  void addSpring(Vec3 at, float perSecond, float seconds) { springs_.push_back({at, perSecond, seconds}); }

  const std::vector<Spring>& springs() const { return springs_; }

  // For the renderer. Two floats a cell: surface height (kNoWater if none near) and foam.
  static constexpr float kNoWater = -1000;
  enum Tile : uint8_t { Dry, Calm, Moving };
  int size() const { return n_; }
  int tiles() const { return t_; }
  uint8_t tile(int tx, int tz) const;
  bool takeChanged(int tx, int tz) { return std::exchange(changed_[size_t(tx + tz * t_)], uint8_t(0)) != 0; }
  void copyTile(int tx, int tz, float* out, int stride) const;  // stride: floats from one row to the next
  int movingTiles() const { return moving_; }
  double volume() const;
  uint64_t checksum() const;

 private:
  size_t at(int x, int z) const { return size_t(x) + size_t(n_) * size_t(z); }
  void wake(int x0, int z0, int x1, int z1);
  template <class F> void disc(Vec3 c, float radius, F f);

  int n_ = 0, t_ = 0, moving_ = 0;
  float rest_ = 0;
  // Velocities and flows live on the faces between a cell and the next one in x or z.
  std::vector<float> bed_, depth_, vx_, vz_, qx_, qz_, foam_;
  std::vector<uint8_t> awake_, work_, changed_;
  std::vector<int> list_;
  std::vector<Spring> springs_;
};

}  // namespace neo
