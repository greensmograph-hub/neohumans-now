// Shape of the land. The city sits on a level shelf; noise hills, a river and woods surround it.
#pragma once
#include "world/world.h"
namespace neo {
struct Layout {
  // Streets run along these centre lines. Blocks fill the gaps.
  static constexpr float kStreet = 9.f, kWalk = 2.5f;       // carriageway width, pavement width
  static constexpr float streetX[5] = {20, 72, 124, 176, 228};
  static constexpr float streetZ[4] = {16, 64, 112, 160};
  static constexpr float cityZ1 = 170;                      // city ends here, then the river
  static constexpr float bridgeX = 124;
};
float riverCentre(float x, uint32_t seed);
// Wild maps: where the city's last street runs, and where the trail into the country leaves it.
constexpr float kEdgeStreetZ = 24, kTrailX = 124;
constexpr float kBayX = 200, kBayZ = 214;   // middle of the bay
}
