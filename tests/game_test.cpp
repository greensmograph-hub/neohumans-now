#include "check.h"
#include <cstdlib>
#include "game/game.h"
using namespace neo;

static const std::string kData = std::string(NEO_SOURCE_DIR) + "/assets/data/";
static const Defs& defs() {
  static Defs d = [] { std::vector<std::string> e; Defs r = loadDefs(loadData(kData + "units.txt", e), e); CHECK(e.empty()); return r; }();
  return d;
}
static std::unique_ptr<Game> newGame(uint32_t seed = 7) {
  std::vector<std::string> e;
  auto rules = makePlaceholderRules(loadData(kData + "powers.txt", e), seed, e);
  CHECK(e.empty());
  return std::make_unique<Game>(defs(), std::move(rules), seed);
}
static void run(Game& g, float seconds) { for (int i = 0; i < int(seconds / kTick); i++) { g.tick(); g.takeFx(); } }
static void order(Game& g, UnitId id, Order o, bool queue = false) { Command c; c.units = {id}; c.order = o; c.queue = queue; g.command(c); }
static Order moveTo(Vec3 p) { Order o; o.pos = p; return o; }

TEST(scale_follows_from_height) {
  const ScaleRules person = scaleFor(1.8f), mecha = scaleFor(7), kaiju = scaleFor(24);
  CHECK(person.usesPaths && !mecha.usesPaths && person.treadForce == 0);
  CHECK(person.mass < mecha.mass && mecha.mass < kaiju.mass);
  CHECK(person.knockScale > mecha.knockScale && mecha.knockScale > kaiju.knockScale);
  CHECK(kaiju.trample > 1.8f && kaiju.stepUp > mecha.stepUp);
}
TEST(every_unit_has_real_powers) {
  auto g = newGame();
  for (auto& [name, d] : defs().units) {
    CHECK(d.basic.empty() || g->rules->power(d.basic));
    for (auto& p : d.powers) if (!g->rules->power(p)) { CHECK(false); std::printf("  %s has no such power: %s\n", name.c_str(), p.c_str()); }
  }
}
TEST(heroes_go_where_they_are_sent_and_queue) {
  auto g = newGame();
  const UnitId id = g->spawn("big_monday", Team::Heroes, {76, 0, 138});
  order(*g, id, moveTo({76, 0, 128}));
  order(*g, id, moveTo({90, 0, 128}), true);
  run(*g, .4f);
  CHECK(length(g->unit(id)->vel) > 3);          // no slow start
  run(*g, 8);
  CHECK(distXZ(g->unit(id)->pos, {90, 0, 128}) < 2 && g->unit(id)->orders.empty());
}
TEST(flyers_carry_momentum_and_bank) {
  auto g = newGame();
  const UnitId id = g->spawn("skylance", Team::Heroes, {76, 0, 138});
  Order o = moveTo({76, 0, 40}); o.type = Order::TravelTo;
  order(*g, id, o);
  run(*g, 1.5f);
  Unit* u = g->unit(id);
  const float fast = length(u->vel);
  CHECK(u->move == Move::Air && fast > 12);
  o.pos = {150, 0, 90};
  order(*g, id, o);
  g->tick();
  CHECK(length(u->vel) > fast * .6f);           // does not stop dead to turn
  float bank = 0;
  for (int i = 0; i < 20; i++) { g->tick(); bank = std::max(bank, std::fabs(u->bank)); }
  CHECK(bank > .15f);
  run(*g, 8);
  CHECK(distXZ(u->pos, o.pos) < 5);
}
TEST(giants_walk_through_walls) {
  auto g = newGame();
  const Building* b = nullptr;
  for (auto& k : g->world.buildings) if (k.kind != "bank" && (!b || k.hi.y < b->hi.y)) b = &k;
  const Vec3 mid = Vec3{float(b->lo.x + b->hi.x), 0, float(b->lo.z + b->hi.z)} * (kVoxel * .5f);
  const float half = float(b->hi.z - b->lo.z) * kVoxel * .5f;
  const uint64_t before = g->world.voxels.checksum();
  const UnitId id = g->spawn("old_brine", Team::Heroes, mid + Vec3{0, 0, half + 14});
  order(*g, id, moveTo(mid - Vec3{0, 0, half + 8}));
  run(*g, 8);
  CHECK(g->world.voxels.checksum() != before);
  CHECK(g->unit(id)->pos.z < mid.z);
}
TEST(growing_changes_the_rules_at_once) {
  auto g = newGame();
  const UnitId id = g->spawn("big_monday", Team::Heroes, {76, 0, 138});
  CHECK(g->unit(id)->scale.usesPaths);
  g->setHeight(*g->unit(id), 9);
  CHECK(!g->unit(id)->scale.usesPaths && g->unit(id)->scale.trample > 1.8f);
}
TEST(a_hard_throw_hurts_and_breaks_walls) {
  auto g = newGame();
  const Building* b = nullptr;
  for (auto& k : g->world.buildings) if (k.kind != "bank") { b = &k; break; }
  const float z = float(b->lo.z + b->hi.z) * kVoxel * .5f;
  const UnitId id = g->spawn("thug", Team::Villains, {float(b->lo.x) * kVoxel - 4, 0, z});
  const float health = g->vitals(*g->unit(id)).health;
  const uint64_t before = g->world.voxels.checksum();
  g->launch(*g->unit(id), {38, 4, 0});
  run(*g, 2);
  CHECK(g->vitals(*g->unit(id)).health < health);
  CHECK(g->world.voxels.checksum() != before);
}
TEST(swimmers_float_and_come_ashore) {
  auto g = newGame();
  float z = 0;
  for (float t = 160; t < 250; t += 1) if (g->world.waterDepth(140, t) > g->world.waterDepth(140, z)) z = t;
  const UnitId id = g->spawn("big_monday", Team::Heroes, {140, 0, z});
  run(*g, 2);
  CHECK(g->unit(id)->move == Move::Water && g->unit(id)->pos.y > g->world.groundHeight(140, z) + .2f);
  order(*g, id, moveTo({140, 0, 160}));
  run(*g, 12);
  CHECK(g->unit(id)->move == Move::Ground && g->unit(id)->pos.z < 168);
}

struct Battle { Outcome outcome; int stage; float time; uint64_t sum; int heroes; float stageAt[5] = {}; double worstMs = 0; };
static Battle fight(uint32_t seed, float limit) {
  auto g = newGame(seed);
  g->startMission();
  float next = 0;
  Battle b{};
  while (g->time < limit && g->outcome == Outcome::Playing) {
    autoplay(*g, next);
    g->tick();
    g->takeFx();
    if (g->stage != b.stage) { b.stage = g->stage; b.stageAt[b.stage] = g->time; }
    for (auto& u : g->units) if (!(u.pos.y > -50 && u.pos.y < 200 && std::isfinite(u.pos.x))) { CHECK(false); return b; }
  }
  b.outcome = g->outcome; b.time = g->time; b.sum = g->checksum();
  for (auto& u : g->units) b.heroes += u.team == Team::Heroes && !u.down;
  return b;
}
TEST(same_seed_same_battle) {
  const Battle a = fight(7, 25), b = fight(7, 25);
  CHECK(a.sum == b.sum && a.stage == b.stage);
}
TEST(whole_battles_reach_the_end) {
  const bool verbose = std::getenv("NEO_VERBOSE") != nullptr;
  for (uint32_t seed : {1u, 7u, 42u}) {
    const Battle b = fight(seed, 400);
    if (verbose) std::printf("  seed %u: outcome %d stage %d at %.0f s, %d heroes up; stages at %.0f %.0f %.0f %.0f\n", seed, int(b.outcome), b.stage, double(b.time), b.heroes, double(b.stageAt[1]), double(b.stageAt[2]), double(b.stageAt[3]), double(b.stageAt[4]));
    CHECK(b.outcome != Outcome::Playing);
  }
}

TEST(utility_site_chain_reaction) {
  auto g=newGame();
  auto find=[&](PropType t) {
    for (auto& p:g->world.props) if (p.type==t) return &p;
    return static_cast<Prop*>(nullptr);
  };
  auto cell=find(PropType::PowerCell), generator=find(PropType::Generator), lift=find(PropType::Forklift);
  CHECK(cell && generator && lift);
  if (!cell || !generator || !lift) return;
  CHECK(distXZ(cell->pos,generator->pos)>2);
  g->explode(cell->pos,1.f,60.f,{});
  g->tick();
  CHECK(!cell->alive && !generator->alive && lift->alive);
}
