#include "check.h"
#include "gfx/body.h"
#include "world/terrain.h"
using namespace neo;

TEST(city_is_the_same_for_the_same_seed) {
  World a, b, c;
  a.generate(7); b.generate(7); c.generate(8);
  CHECK(a.voxels.checksum() == b.voxels.checksum() && a.heights() == b.heights() && a.groundTypes() == b.groundTypes() && a.props.size() == b.props.size());
  CHECK(a.voxels.checksum() != c.voxels.checksum());
}
TEST(city_holds_together_and_has_everything) {
  for (uint32_t seed : {1u, 7u, 42u}) {
    World w;
    w.generate(seed);
    CHECK(w.buildings.size() > 15 && w.props.size() > 200);
    CHECK(w.waterDepth(90, riverCentre(90, seed)) > 4);
    int standing = 0;
    for (auto& b : w.buildings) { std::vector<LoosePiece> l = findLoose(w.voxels, b.lo, b.hi, b.support); int lost = 0; for (auto& p : l) lost += p.voxels; standing += lost < b.voxels / 20; }
    CHECK(standing == int(w.buildings.size()));  // nothing falls down by itself
    CHECK(w.voxels.memoryBytes() < 64u << 20);
  }
}
TEST(a_building_falls_when_its_ground_floor_goes) {
  World w;
  w.generate(7);
  size_t tall = 0;
  for (size_t i = 0; i < w.buildings.size(); i++) if (w.buildings[i].hi.y - w.buildings[i].lo.y > w.buildings[tall].hi.y - w.buildings[tall].lo.y) tall = i;
  const Building b = w.buildings[tall];
  for (float x = float(b.lo.x) * kVoxel; x <= float(b.hi.x) * kVoxel + 2; x += 3)
    for (float z = float(b.lo.z) * kVoxel; z <= float(b.hi.z) * kVoxel + 2; z += 3) w.blast({x, kCityLevel + 1.5f, z}, 4, 900);
  int fell = 0;
  for (int i = 0; i < 60; i++) for (auto& p : w.updateStructures()) fell += p.voxels;
  CHECK(fell > b.voxels / 3);
}

TEST(bodies_have_all_their_skin) {
  for (const char* name : {"heroic_m", "heroic_f", "brute", "average_m", "average_f"}) {
    BodyMesh m;
    std::string error;
    CHECK(loadBody(std::string(NEO_SOURCE_DIR) + "/assets/bodies/" + name + ".body", m, error));
    float area = 0;
    auto at = [&](size_t i) { const BodyVertex& v = m.vertices[m.indices[i]]; return Vec3{v.x, v.y, v.z}; };
    for (size_t i = 0; i + 2 < m.indices.size(); i += 3) area += length(cross(at(i + 1) - at(i), at(i + 2) - at(i))) * .5f;
    CHECK(area > 1 && area < 4);   // square metres; a real person has about 1.8
  }
}
