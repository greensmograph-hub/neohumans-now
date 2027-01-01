#include "check.h"
#include <cstdlib>
#include "combat/data.h"
#include "core/datafile.h"
#include "game/game.h"
#include "world/formations.h"
using namespace neo;

static const Biome kWild[] = {Biome::Forest, Biome::Desert, Biome::Mountains, Biome::Coast};
static const bool verbose = std::getenv("NEO_VERBOSE") != nullptr;

TEST(wilds_are_the_same_for_the_same_seed) {
  for (Biome b : kWild) {
    World x, y, z;
    x.generate(7, {b}); y.generate(7, {b}); z.generate(8, {b});
    CHECK(x.voxels.checksum() == y.voxels.checksum() && x.heights() == y.heights() && x.groundTypes() == y.groundTypes() && x.props.size() == y.props.size());
    CHECK(x.heights() != z.heights() && x.voxels.checksum() != z.voxels.checksum());
  }
}
// Whatever the seed, a battle has to work: every place can be reached on foot, rocks stand up by
// themselves, and nothing costs more than a weak laptop can carry.
static void checkMap(uint32_t seed, MapSpec m) {
  World w;
  w.generate(seed, m);
  const int before = failures;
  const Vec3 start = w.findSpawn("heroes")->pos, camp = w.findSpawn("camp")->pos, lair = w.findSpawn("lair")->pos;
  std::vector<Vec3> path;
  CHECK(w.nav.findPath(start, camp, .6f, path, 200000) && distXZ(path.back(), camp) < 4);
  float deepest = 0;
  for (auto& s : w.spawns) if (s.tag == "trail") {   // it fords rivers, so nobody has to swim
    deepest = std::max(deepest, w.waterDepth(s.pos.x, s.pos.z));
    CHECK(w.nav.walkable(s.pos, .6f));
  }
  CHECK(deepest < 1);
  const float water = w.waterDepth(lair.x, lair.z);
  CHECK(m.biome == Biome::Desert ? water <= 0 && distXZ(w.nav.nearestWalkable(lair, 2, 8), lair) < 8 && w.nav.findPath(lair, camp, 2, path, 200000) && distXZ(path.back(), camp) < 12 : water > 4);   // under water, or dry and with a way out
  CHECK(w.props.size() > 250 && w.props.size() < 3500);
  int rocks = 0;
  float top = 0;
  for (auto& b : w.buildings) {
    rocks += b.kind == "crag" || b.kind == "pillar" || b.kind == "arch" || b.kind == "stack";
    int lost = 0;
    for (auto& p : findLoose(w.voxels, b.lo, b.hi, b.support)) lost += p.voxels;
    CHECK(lost < b.voxels / 20);
  }
  for (float h : w.heights()) { top = std::max(top, h); if (!(h > -10 && h <= 50)) { CHECK(false); break; } }
  CHECK(rocks >= 5);
  CHECK(w.voxels.memoryBytes() < 64u << 20);
  if (verbose || failures != before) std::printf("  %s %u%s: %zu props, %d rocks, top %.0f m, trail %.1f m under, %.1f MB\n", biomeName(m.biome), seed, m.cityEdge ? " by the city" : "", w.props.size(), rocks, double(top), double(deepest), double(w.voxels.memoryBytes()) / 1e6);
}
TEST(wilds_work_on_any_seed) { for (Biome b : kWild) for (uint32_t s = 1; s <= 12; s++) checkMap(s, {b}); }
TEST(wilds_meet_the_city) {
  for (Biome b : kWild) for (uint32_t s : {7u, 42u}) {
    checkMap(s, {b, true});
    World w;
    w.generate(s, {b, true});
    int homes = 0;
    for (auto& x : w.buildings) homes += x.kind == "house" || x.kind == "shop";
    CHECK(homes > 20 && w.groundType(60, 24.5f) != Ground::Lush && std::fabs(w.groundHeight(60, 24) - kCityLevel) < .1f);
  }
}
TEST(wild_rock_comes_down) {
  World w;
  w.generate(7, {Biome::Desert});
  for (size_t i = 0; i < w.buildings.size(); i++) if (w.buildings[i].kind == "pillar" && w.buildings[i].hi.y - w.buildings[i].lo.y > 50) {
    const Building b = w.buildings[i];
    const Vec3 foot{float(b.lo.x + b.hi.x) * .5f * kVoxel, float(b.lo.y + kSunk) * kVoxel + 1.5f, float(b.lo.z + b.hi.z) * .5f * kVoxel};
    w.blast(foot, 4, 900);
    int fell = 0;
    for (int k = 0; k < 20; k++) for (auto& p : w.updateStructures()) fell += p.voxels;
    CHECK(fell > b.voxels / 4);
    return;
  }
  CHECK(false);
}

static void battle(Biome b) {
  std::vector<std::string> e;
  const std::string data = std::string(NEO_SOURCE_DIR) + "/assets/data/";
  nh::combat::Database db;
  db.addFolder(std::string(NEO_SOURCE_DIR) + "/combat/data");
  db.addFile(data + "battle.def");
  CHECK(db.link());
  const Defs defs = loadDefs(loadData(data + "units.txt", e), e);
  Game g(defs, makeRules(db, loadData(data + "powers.txt", e), 7, e), 7, {b});
  CHECK(e.empty());
  g.startWilds();
  float next = 0;
  while (g.time < 400 && g.outcome == Outcome::Playing) {
    autoplay(g, next);
    g.tick();
    g.takeFx();
    for (auto& u : g.units) if (!(u.pos.y > -50 && u.pos.y < 200 && std::isfinite(u.pos.x))) { CHECK(false); return; }
  }
  if (verbose) std::printf("  %s: outcome %d, stage %d at %.0f s\n", biomeName(b), int(g.outcome), g.stage, double(g.time));
  CHECK(g.outcome != Outcome::Playing && g.stage >= 3);
}
TEST(forest_battle_reaches_the_end) { battle(Biome::Forest); }
TEST(desert_battle_reaches_the_end) { battle(Biome::Desert); }
TEST(mountain_battle_reaches_the_end) { battle(Biome::Mountains); }
TEST(coast_battle_reaches_the_end) { battle(Biome::Coast); }
