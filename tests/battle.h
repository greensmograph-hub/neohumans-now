// A battle with no window, for tests.
#pragma once
#include "check.h"
#include "combat/data.h"
#include "game/game.h"
#include "world/terrain.h"
using namespace neo;

inline const std::string kData = std::string(NEO_SOURCE_DIR) + "/assets/data/";
inline const Defs& defs() {
  static Defs d = [] { std::vector<std::string> e; Defs r = loadDefs(loadData(kData + "units.txt", e), e); CHECK(e.empty()); return r; }();
  return d;
}
inline std::unique_ptr<Game> newGame(uint32_t seed = 7) {
  std::vector<std::string> e;
  static nh::combat::Database db;
  if (!db.units.size()) {
    db.addFolder(std::string(NEO_SOURCE_DIR) + "/combat/data");
    db.addFile(kData + "battle.def");
    CHECK(db.link());
    for (auto& x : db.errors()) std::printf("  %s\n", x.c_str());
  }
  auto rules = makeRules(db, loadData(kData + "powers.txt", e), seed, e);
  for (auto& x : e) std::printf("  %s\n", x.c_str());
  CHECK(e.empty());
  return std::make_unique<Game>(defs(), std::move(rules), seed);
}
inline void run(Game& g, float seconds) { for (int i = 0; i < int(seconds / kTick); i++) { g.tick(); g.takeFx(); } }
inline void order(Game& g, UnitId id, Order o, bool queue = false) { Command c; c.units = {id}; c.order = o; c.queue = queue; g.command(c); }
inline Order moveTo(Vec3 p) { Order o; o.pos = p; return o; }

