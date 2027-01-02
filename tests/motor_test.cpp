// Vehicles and robots built from parts: see src/motor.
#include "combat/data.h"
#include "game_fixture.h"
#include "motor/nature.h"
#include "world/terrain.h"

namespace {
const std::string kAssets = std::string(NEO_SOURCE_DIR) + "/assets/data/";
std::vector<Machine> stock() {
  std::vector<std::string> e;
  auto v = readMachines(loadData(kAssets + "machines.txt", e), e);
  for (auto& x : e) std::printf("  %s\n", x.c_str());
  CHECK(e.empty());
  return v;
}
nh::combat::Database rules() {
  nh::combat::Database db;
  db.addFolder(std::string(NEO_SOURCE_DIR) + "/combat/data"); db.addFile(kAssets + "battle.def");
  CHECK(db.link());
  return db;
}
}  // namespace

TEST(every_random_design_can_be_built_and_read_back) {
  for (uint32_t seed = 1; seed <= 300; seed++) {
    const Machine m = randomMachine(seed);
    const MachineModel model = buildMachine(m);
    CHECK(!model.parts.empty());
    CHECK(model.height > .3f && model.height < 20 && model.length > .3f && model.kg >= 40);
    for (auto& p : model.parts) CHECK(p.v.nx > 0 && p.v.nx <= 254 && p.v.ny <= 254 && p.v.nz <= 254);
    Machine id = m; id.id = "x";
    std::vector<std::string> e;
    const auto back = readMachines(parseData(writeMachine(id), "t", e), e);
    CHECK(e.empty() && back.size() == 1 && writeMachine(back[0]) == writeMachine(id));
    const Machine other = mutateMachine(m, seed + 1);
    CHECK(buildMachine(other).kg >= 40);
  }
}

TEST(a_bigger_and_better_armored_machine_is_harder_to_stop) {
  Machine small = randomMachine(3, int(Chassis::Walker)), big = small;
  small.size = 2; small.armor = 0; big.size = 10; big.armor = 3;
  const MachineNature a = natureOf(small, buildMachine(small)), b = natureOf(big, buildMachine(big));
  CHECK(b.hp > a.hp * 2 && b.might > a.might && b.kg > a.kg * 20 && b.armor > a.armor);
}

TEST(every_design_of_the_game_goes_into_battle) {
  auto db = rules();
  std::vector<std::string> errors;
  Defs defs = loadDefs(std::string(NEO_SOURCE_DIR) + "/assets/data", errors);
  for (const Machine& m : stock()) {
    const MachineModel model = buildMachine(m);
    const MachineNature n = natureOf(m, model);
    const std::string id = enlistMachine(db, defs, m, model, n);
    const UnitDef* d = defs.find(id);
    CHECK(d && d->seats == (m.robot ? 0 : n.seats));
    const auto r = db.units.find(d->rules);
    CHECK(r != nh::combat::kNone);
    CHECK(db.units[r].weapons.size() == (n.gun.empty() ? 0u : 1u));
    CHECK(db.units[r].powers.size() == n.powers.size());
    CHECK(enlistMachine(db, defs, m, model, n) == id);
  }
}

// Each design of the game, run by whoever runs it: it gets somewhere when told, and it can hurt somebody.
TEST(every_design_moves_and_fights) {
  for (const Machine& m : stock()) {
    static auto db = rules();
    std::vector<std::string> errors;
    static Defs defs = loadDefs(std::string(NEO_SOURCE_DIR) + "/assets/data", errors);
    const std::string id = enlistMachine(db, defs, m, buildMachine(m), natureOf(m, buildMachine(m)));
    const auto powers = loadData(kAssets + "powers.txt", errors);
    Game g(defs, makeRules(db, powers, 5, errors), 5);
    const Vec3 at{Layout::streetX[1], 0, 150};
    for (size_t i = 0; i < g.world.props.size(); i++) if (distXZ(g.world.props[i].pos, at - Vec3{0, 0, 30}) < 70) g.world.killProp(i);
    auto put = [&](const std::string& who, Team t, Vec3 p) { p.y = g.world.groundHeight(p.x, p.z); return g.spawn(who, t, p, kPi); };
    const UnitId it = put(id, Team::Heroes, at);
    if (!m.robot) { const UnitId who = put("quickstep", Team::Heroes, at + Vec3{3, 0, 0}); CHECK(g.putAboard(who, it)); }
    const Vec3 to = at + Vec3{0, 0, -30};
    order(g, it, moveTo(to));
    float near = 1e9f;
    for (int i = 0; i < 300; i++) { g.tick(); g.takeFx(); near = std::min(near, distXZ(g.units[size_t(it)].pos, to)); }
    const UnitId foe = put("enforcer", Team::Villains, at + Vec3{0, 0, -48});
    const float before = g.units[size_t(foe)].vitals.health;
    Order o; o.type = Order::Attack; o.target = foe;
    order(g, it, o);
    float after = before;
    for (int i = 0; i < 600; i++) { g.tick(); g.takeFx(); const Unit& f = g.units[size_t(foe)]; after = std::min(after, f.down ? 0.f : f.vitals.health); }
    std::printf("  %-14s to %4.1f m, enemy %3.0f to %3.0f\n", m.id.c_str(), double(near), double(before), double(after));
    CHECK(near < 14);
    CHECK(after < before);
  }
}
