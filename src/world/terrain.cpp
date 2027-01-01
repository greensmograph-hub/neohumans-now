#include "world/terrain.h"

namespace neo {

float riverCentre(float x, uint32_t seed) { return 192 + (fbm(x * .014f, 3.7f, 3, seed + 11) - .5f) * 26; }

void generateTerrain(World& w) {
  const uint32_t s = w.seed;
  for (int iz = 0; iz < kTerrainN; iz++)
    for (int ix = 0; ix < kTerrainN; ix++) {
      const float x = float(ix) * kTerrainStep, z = float(iz) * kTerrainStep;
      // Ridged noise gives crests, plain noise gives the rolling parts.
      const float roll = fbm(x * .018f, z * .018f, 4, s);
      const float ridge = 1 - std::fabs(fbm(x * .012f + 40, z * .012f, 4, s + 50) * 2 - 1);
      const float wild = kCityLevel + 1.5f + roll * 7 + std::max(0.f, ridge - .6f) * 26;
      const float past = smoothstep(Layout::cityZ1, Layout::cityZ1 + 40, z);
      float h = lerp(kCityLevel, wild, past);
      const float dr = std::fabs(z - riverCentre(x, s)) - 7 - 3 * fbm(x * .05f, z * .05f, 2, s + 9);
      h = lerp(1.4f, h, smoothstep(-6, 7, dr));  // five metres deep: room for swimmers, boats and worse
      // At its eastern end the river opens into a bay, deep enough to lose a submarine in.
      const float bay = (length(Vec2{(x - kBayX) / 47, (z - kBayZ) / 34}) - 1) * 34 + 5 * (fbm(x * .04f, z * .04f, 2, s + 15) - .5f);
      h = lerp(-6.5f, h, smoothstep(-24, 3, bay));
      const float bridge = smoothstep(9, 6.5f, std::fabs(x - Layout::bridgeX)) * smoothstep(225, 212, z);
      if (z > Layout::cityZ1 - 8) h = lerp(h, kCityLevel, bridge);
      w.setHeight(ix, iz, h);
    }
  auto& ground = const_cast<std::vector<uint8_t>&>(w.groundTypes());
  for (int gz = 0; gz < kGroundN; gz++)
    for (int gx = 0; gx < kGroundN; gx++) {
      const float x = (float(gx) + .5f) / 8, z = (float(gz) + .5f) / 8;
      const float h = w.groundHeight(x, z);
      const float patch = fbm(x * .11f, z * .11f, 3, s + 77) + (hash2f(gx, gz, s) - .5f) * .06f;
      Ground g = patch > .56f ? Ground::DryGrass : patch < .36f ? Ground::Dirt : Ground::Grass;
      if (z < Layout::cityZ1 && g == Ground::Dirt && patch > .31f) g = Ground::Grass;
      if (h < kWaterLevel + .45f + patch * .5f && z > Layout::cityZ1 - 10) g = Ground::Sand;
      if (z > Layout::cityZ1 && w.groundNormal(x, z).y < .84f) g = Ground::Rock;
      ground[size_t(gx) + size_t(kGroundN) * size_t(gz)] = uint8_t(g);
    }
}

}  // namespace neo
