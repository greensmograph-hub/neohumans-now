// Places that are not human (assets/data/habitats.txt): each has to work as a battle map on any seed, and
// the human city has to stay what it was.
#include "check.h"
#include <set>
#include "client/street_props.h"
#include "core/datafile.h"
#include "world/dwellings.h"
#include "world/habitat.h"
#include "world/terrain.h"
#include "world/world.h"
using namespace neo;

static const Habitats& peoples() {
  static std::vector<std::string> errors;
  static const Habitats all = loadHabitats(std::string(NEO_SOURCE_DIR) + "/assets/data/habitats.txt", errors);
  for (auto& e : errors) std::printf("  %s\n", e.c_str());
  CHECK(errors.empty());
  return all;
}
static int loose(World& w, const Building& b) { int n = 0; for (auto& p : findLoose(w.voxels, b.lo, b.hi, b.support)) n += p.voxels; return n; }

TEST(habitats_say_what_is_wrong_with_them) {
  CHECK(peoples().size() >= 5);
  std::vector<std::string> e;
  Habitats out;
  for (auto& b : parseData("[habitat odd]\nfloor = custard\ngrow = triffid 2\ngreat = castle\nhomes = lodge\nlamp = brazier\n", "x", e)) readHabitat(b, out, e);
  const auto said = [&](const char* what) { return std::any_of(e.begin(), e.end(), [&](auto& s) { return s.find(what) != std::string::npos; }); };
  CHECK(said("custard") && said("triffid") && said("castle"));
}
TEST(habitat_things_have_a_shape) {
  for (int i = int(PropType::JungleTree); i < int(PropType::Count); i++) {
    const PropType t = PropType(i);
    const Volume v = habitatProp(t);
    bool top = false, bottom = false;
    for (int z = 0; z < v.nz; z++) for (int x = 0; x < v.nx; x++) { top |= v.get(x, v.ny - 1, z) != 0; bottom |= v.get(x, 0, z) != 0; }
    const bool fits = std::fabs(float(v.ny) * propVoxel(t) - propDef(t).height) < .01f;
    if (!top || !bottom || !fits) std::printf("  %s: %d blocks of %.3f for %.2f m\n", propDef(t).name, v.ny, double(propVoxel(t)), double(propDef(t).height));
    CHECK(top && bottom && fits);
  }
}
// Both battles that can be fought there run along the streets' lines, so they must be open from end to end.
static void checkTown(uint32_t seed, const std::string& id, bool home) {
  World w;
  w.generate(seed, {Biome::City, false, id, home}, &peoples());
  const int before = failures;
  CHECK(w.habitat() && w.peopled() == !home);
  std::vector<Vec3> path;
  const Vec3 start{Layout::streetX[1], kCityLevel, 138};
  for (int i = 0; i < 5; i++) for (int j = 1; j < 3; j++) {   // where skirmishes start, and where they come from
    const Vec3 p{Layout::streetX[i], kCityLevel, Layout::streetZ[j]};
    CHECK(w.nav.findPath(start, p, .6f, path, 200000) && distXZ(path.back(), p) < 3);
    CHECK(w.waterDepth(p.x, p.z) <= 0);
  }
  for (auto& b : w.buildings) if (const int n = loose(w, b); n > b.voxels / 20) { std::printf("  %s: %d of %d hang loose\n", b.kind.c_str(), n, b.voxels); CHECK(false); }
  CHECK(w.props.size() > 250 && w.props.size() < 3500 && w.voxels.memoryBytes() < 64u << 20);
  for (auto& p : w.props) if (propDef(p.type).blocks && p.type >= PropType::JungleTree && w.voxels.solid(p.pos + Vec3{0, 1, 0})) { std::printf("  %s in a wall at %.1f %.1f %.1f\n", propDef(p.type).name, double(p.pos.x), double(p.pos.y), double(p.pos.z)); CHECK(false); break; }
  if (home) {   // enough to rebuild later on, and none of it human
    int big = 0;
    for (auto& b : w.buildings) { if (b.lo.z * kVoxel < Layout::cityZ1) CHECK(isDwelling(b.kind)); big += b.hi.x - b.lo.x >= 31 && b.hi.z - b.lo.z >= 31; }
    CHECK(big >= 8);
  }
  if (failures != before) std::printf("  ^ %s %u %s: %zu buildings, %zu props\n", id.c_str(), seed, home ? "home" : "held", w.buildings.size(), w.props.size());
}
TEST(habitat_homes_work_on_any_seed) { for (auto& [id, h] : peoples()) for (uint32_t s = 1; s <= 8; s++) checkTown(s, id, true); }
TEST(habitat_held_streets_work_on_any_seed) { for (auto& [id, h] : peoples()) for (uint32_t s = 1; s <= 3; s++) checkTown(s, id, false); }
TEST(habitat_held_streets_keep_every_building_in_its_place) {
  World plain;
  plain.generate(7);
  for (auto& [id, h] : peoples()) {
    World w;
    w.generate(7, {Biome::City, false, id, false}, &peoples());
    CHECK(w.buildings.size() == plain.buildings.size() && w.groundTypes() != plain.groundTypes());
    for (size_t i = 0; i < std::min(w.buildings.size(), plain.buildings.size()); i++) { auto &a = w.buildings[i], &b = plain.buildings[i]; if (a.kind != b.kind || a.lo.x != b.lo.x || a.lo.z != b.lo.z || a.hi.y != b.hi.y || a.voxels != b.voxels) { CHECK(false); break; } }
  }
}
TEST(habitat_wilds_can_be_crossed) {
  for (auto& [id, h] : peoples()) for (Biome b : {Biome::Forest, Biome::Desert, Biome::Mountains, Biome::Coast}) for (bool home : {true, false}) {
    World w;
    w.generate(uint32_t(b) * 3 + home, {b, false, id, home}, &peoples());
    const Vec3 start = w.findSpawn("heroes")->pos, camp = w.findSpawn("camp")->pos;
    std::vector<Vec3> path;
    const bool ok = w.nav.findPath(start, camp, .6f, path, 200000) && distXZ(path.back(), camp) < 4 && w.props.size() < 3500;
    if (!ok) std::printf("  %s %s %s: %zu props\n", id.c_str(), biomeName(b), home ? "home" : "held", w.props.size());
    CHECK(ok);
  }
}
TEST(habitats_are_the_same_for_the_same_seed) {
  for (auto& [id, h] : peoples()) for (bool home : {true, false}) {
    World x, y;
    x.generate(7, {Biome::City, false, id, home}, &peoples()); y.generate(7, {Biome::City, false, id, home}, &peoples());
    CHECK(x.voxels.checksum() == y.voxels.checksum() && x.heights() == y.heights() && x.groundTypes() == y.groundTypes() && x.props.size() == y.props.size());
  }
}
