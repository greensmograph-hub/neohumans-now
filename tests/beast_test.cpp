#include "check.h"
#include <algorithm>
#include <cmath>
#include "beast/nature.h"
#include "beast/quick.h"
#include "combat/data.h"
#include "game/game.h"
#include "world/terrain.h"
using namespace neo;

static const std::string kData = std::string(NEO_SOURCE_DIR) + "/assets/data/";
static const std::vector<Beast>& stock() {
  static const std::vector<Beast> all = [] { std::vector<std::string> e; auto v = readBeasts(loadData(kData + "beasts.txt", e), e); for (auto& x : e) std::printf("  %s\n", x.c_str()); CHECK(e.empty()); return v; }();
  return all;
}
static const Beast& named(const std::string& id) { for (auto& b : stock()) if (b.id == id) return b; static const Beast none; CHECK(false); return none; }
static nh::combat::Database& rules() {
  static nh::combat::Database db;
  if (!db.units.size()) {
    db.addFolder(std::string(NEO_SOURCE_DIR) + "/combat/data"); db.addFile(kData + "battle.def"); db.addFile(kData + "beasts.def");
    CHECK(db.link());
    for (auto& x : db.errors()) std::printf("  %s\n", x.c_str());
  }
  return db;
}
static bool sound(Vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

// Everything the renderer takes for granted about a mesh.
static bool wellMade(const BeastShape& s) {
  const size_t bones = s.skeleton.bones.size();
  bool ok = bones > 0 && bones <= size_t(kMaxSkinBones) && s.skeleton.height > 0 && s.volume > 0;
  for (size_t i = 0; i < bones; i++) ok &= sound(s.skeleton.bones[i].pos) && s.skeleton.bones[i].parent < int(bones) && s.skeleton.bones[i].parent != int(i);
  for (auto& m : s.mesh) {
    ok &= !m.indices.empty() && m.indices.size() % 3 == 0 && m.vertices.size() < 65536;
    for (auto& v : m.vertices) ok &= sound(v.pos) && v.bone0 < bones && v.bone1 < bones;
    for (auto i : m.indices) ok &= i < m.vertices.size();
  }
  return ok;
}

TEST(beasts_read_back_as_written) {
  CHECK(stock().size() >= 30);
  for (auto& b : stock()) {
    std::vector<std::string> e;
    const std::string text = writeBeast(b);
    const auto again = readBeasts(parseData(text, b.id, e), e);
    CHECK(e.empty() && again.size() == 1);
    if (again.size() == 1) CHECK(writeBeast(again[0]) == text);
  }
  std::vector<std::string> e;
  readBeasts(parseData("[beast x]\nspine = 0 1 .2, 1 1 .2\nlimb = leg lenght=2\n", "t", e), e);
  CHECK(!e.empty());   // a misspelled word is reported
}
TEST(beast_bodies_are_sound) {
  for (auto& b : stock()) {
    const BeastShape s = buildShape(b);
    if (!wellMade(s)) { CHECK(false); std::printf("  %s\n", b.id.c_str()); }
    CHECK(s.mesh[1].indices.size() * 2 < s.mesh[0].indices.size());
    CHECK(s.mesh[0].indices.size() / 3 < 9000);
    // Triangles face outwards, as the normals do. The renderer leaves out those that face away.
    int right = 0, all = 0;
    for (size_t i = 0; i + 2 < s.mesh[0].indices.size(); i += 3) {
      const SkinVertex *v[3];
      for (size_t k = 0; k < 3; k++) v[k] = &s.mesh[0].vertices[s.mesh[0].indices[i + k]];
      const Vec3 n = cross(v[1]->pos - v[0]->pos, v[2]->pos - v[0]->pos), m{float(v[0]->nx + v[1]->nx + v[2]->nx), float(v[0]->ny + v[1]->ny + v[2]->ny), float(v[0]->nz + v[1]->nz + v[2]->nz)};
      if (length(n) < 1e-9f) continue;
      all++; right += dot(n, m) > 0;
    }
    if (float(right) < .93f * float(all)) { CHECK(false); std::printf("  %s: %d of %d triangles face outwards\n", b.id.c_str(), right, all); }
  }
}
TEST(any_recipe_makes_a_body) {
  for (uint32_t i = 0; i < 60; i++) { const Beast b = randomBeast(i, stock()); if (!wellMade(buildShape(b))) { CHECK(false); std::printf("  random %u\n", i); } }
  Beast wild = named("spider");
  for (uint32_t i = 0; i < 25; i++) wild = mutate(wild, i, 2);   // a long way from home
  CHECK(wellMade(buildShape(wild)));
  Beast b = named("wolf");
  for (auto& p : b.spine) p = {0, 0, 0, 0};
  b.limbs[0].thick = NAN; b.limbs[0].length = 1e9f; b.head.count = 99;
  CHECK(wellMade(buildShape(b)));
}
TEST(beasts_move_without_breaking) {
  for (const char* id : {"wolf", "eagle", "python", "spider", "shark", "kraken", "hydra", "old_brine"}) {
    const Beast& b = named(id);
    const BeastShape s = buildShape(b);
    BeastMotion m;
    const float k = b.size / s.skeleton.height, size = std::max(s.skeleton.length * k, b.size);
    bool ok = true;
    for (int i = 0; i < 300; i++) {
      BeastDoing d;
      d.scale = k; d.time = float(i) / 30; d.dt = 1 / 30.f; d.yaw = d.time; d.vel = yawDir(d.yaw) * float(i % 20);
      d.mode = BeastMode(i / 25 % 6); d.act = BeastAct(i / 10 % 10); d.actAt = float(i % 10) / 10; d.leap = float(i % 25) / 25; d.down = i > 270;
      m.step(b, s.skeleton, d);
      for (size_t n = 0; n < m.bones().size(); n++) { const Vec3 p = transform(m.bones()[n], s.skeleton.bones[n].pos); ok &= sound(p) && length(p) < size * 4; }
    }
    if (!ok) { CHECK(false); std::printf("  %s\n", id); }
  }
  // Feet stay where they are put: a standing foot slides back under a walking wolf exactly as fast as it goes.
  const Beast& b = named("wolf");
  const BeastShape s = buildShape(b);
  BeastMotion m;
  const int foot = s.skeleton.limbs[0].foot;
  int planted = 0;
  Vec3 before;
  for (int i = 0; i < 240; i++) {
    BeastDoing d;
    d.scale = b.size / s.skeleton.height; d.time = float(i) / 60; d.dt = 1 / 60.f; d.vel = {0, 0, 1.2f}; d.pos = {0, 0, d.time * 1.2f};
    m.step(b, s.skeleton, d);
    const Vec3 p = transform(m.bones()[size_t(foot)], s.skeleton.bones[size_t(foot)].pos);
    if (i > 120) planted += length(p - before) < .006f;
    before = p;
  }
  CHECK(planted > 50);   // down for more than half of each stride
}
TEST(nature_follows_from_the_body) {
  auto of = [](Beast b) { return natureOf(rules(), b, buildShape(b)); };
  const BeastNature rat = of(named("rat")), wolf = of(named("wolf")), elephant = of(named("elephant")), brine = of(named("old_brine"));
  CHECK(rat.mass < 5 && wolf.mass > 20 && wolf.mass < 150 && elephant.mass > 2500 && elephant.mass < 15000 && brine.mass > 3e5f);
  CHECK(rat.might < wolf.might && wolf.might < elephant.might && elephant.might < brine.might);
  CHECK(rat.hp < wolf.hp && wolf.hp < elephant.hp && elephant.hp < brine.hp && rat.evade > brine.evade);
  CHECK(of(named("eagle")).flies && !wolf.flies && of(named("shark")).waterOnly && of(named("mantis")).hover);
  // The same wolf at the height of a house.
  Beast big = named("wolf");
  big.size = 8;
  const BeastNature giant = of(big);
  CHECK(giant.might > wolf.might * 2 && giant.size > wolf.size && giant.weapons[0].reach > wolf.weapons[0].reach * 4);
  // Parts decide how it fights.
  Beast horned = named("wolf");
  BeastPart h; h.kind = PartKind::NoseHorn; h.size = .4f;
  horned.parts.push_back(h);
  bool charges = false;
  for (auto& p : of(horned).powers) charges |= p.from == "beast_charge";
  CHECK(charges);
  for (auto& b : stock()) for (auto& g : b.gifts) if (g != "venom" && rules().traits.find(g) == nh::combat::kNone && rules().powers.find(g) == nh::combat::kNone) { CHECK(false); std::printf("  %s: no gift called %s\n", b.id.c_str(), g.c_str()); }
}
TEST(beasts_fight_by_the_rules) {
  std::vector<std::string> e;
  Defs defs = loadDefs(kData, e);
  std::vector<DataBlock> looks = loadData(kData + "powers.txt", e);
  for (auto& b : stock()) enlistBeast(rules(), defs, looks, b, natureOf(rules(), b, buildShape(b)));
  const size_t weapons = rules().weapons.size(), blocks = looks.size();
  enlistBeast(rules(), defs, looks, named("wolf"), natureOf(rules(), named("wolf"), buildShape(named("wolf"))));
  CHECK(rules().weapons.size() == weapons && looks.size() == blocks);   // a new version takes the place of the old one
  auto battle = [&](uint32_t seed) {
    auto g = std::make_unique<Game>(defs, makeRules(rules(), looks, seed, e), seed);
    const Vec3 c{Layout::streetX[1], 0, 138};
    int i = 0;
    for (auto& b : stock()) { const UnitId id = g->spawn("beast:" + b.id, i % 2 ? Team::Heroes : Team::Monsters, c + Vec3{float(i % 6) * 5 - 12, 0, float(i / 6) * 6 - 15}); Unit* u = g->unit(id); CHECK(u && g->basicPower(*u)); if (u) u->alert = Alert::Fighting; i++; }
    for (int t = 0; t < 30 * 8; t++) { g->tick(); g->takeFx(); }
    return g;
  };
  auto a = battle(3);
  for (auto& x : e) std::printf("  %s\n", x.c_str());
  CHECK(e.empty());
  int hurt = 0;
  for (auto& u : a->units) { CHECK(sound(u.pos)); hurt += a->vitals(u).health < a->vitals(u).maxHealth; }
  CHECK(hurt > 10);
  CHECK(a->checksum() == battle(3)->checksum());
}
TEST(leaping_beasts_cross_the_map_in_bounds) {
  std::vector<std::string> e;
  Defs defs = loadDefs(kData, e);
  std::vector<DataBlock> looks = loadData(kData + "powers.txt", e);
  auto time = [&](const char* gift) {
    Beast b = named("wolf");
    b.id = std::string("runner_") + gift; b.gifts = {gift};
    const std::string unit = enlistBeast(rules(), defs, looks, b, natureOf(rules(), b, buildShape(b)));
    auto g = std::make_unique<Game>(defs, makeRules(rules(), looks, 5, e), 5);
    const Vec3 from{Layout::streetX[1], 0, 130}, to{Layout::streetX[1], 0, 60};
    const UnitId id = g->spawn(unit, Team::Heroes, from);
    Command c; c.units = {id}; c.order.pos = to;
    g->command(c);
    bool flew = false;
    int t = 0;
    for (; t < 30 * 20 && distXZ(g->unit(id)->pos, to) > 4; t++) { g->tick(); g->takeFx(); flew |= g->unit(id)->move == Move::Travel && g->unit(id)->trip.airborne; }
    CHECK(flew == (std::string(gift) == "leaper"));
    return t;
  };
  const int running = time("danger_sense"), leaping = time("leaper");
  CHECK(running < 30 * 20 && leaping < running);
}
TEST(quick_choices_say_what_they_set) {
  const auto traits = quickTraits(stock());
  for (const char* id : {"wolf", "void_walker", "night_choir", "crimson_ashwing"}) for (auto& t : traits) for (int i = 0; i < int(t.options.size()); i++) {
    Beast b = named(id);
    t.set(b, i);
    tidy(b);
    const int now = t.now(b);
    // Choices about hands, feet or reach mean nothing to a body without them, and two stock creatures may share a coat.
    const bool idle = (t.name == "Hands" || t.name == "Reach") && std::none_of(b.limbs.begin(), b.limbs.end(), [](const Limb& l) { return l.kind == LimbKind::Arm; });
    const bool full = b.limbs.size() == 8;
    if (now != i && !idle && !full && t.name != "Colors") { CHECK(false); std::printf("  %s: %s = %s reads back as %d\n", id, t.name.c_str(), t.options[size_t(i)].c_str(), now); }
    if (t.group != BeastGroup::Skin && t.group != BeastGroup::Fighting && !wellMade(buildShape(b))) { CHECK(false); std::printf("  %s: %s = %s\n", id, t.name.c_str(), t.options[size_t(i)].c_str()); }
  }
}
TEST(new_dice_for_one_group_leave_the_rest) {
  for (auto& b : stock()) for (int g = 0; g < int(BeastGroup::Count); g++) {
    Beast tidied = b;
    tidy(tidied);
    const uint32_t seed = uint32_t(g) * 31 + 5;
    Beast n = reroll(tidied, BeastGroup(g), seed, stock());
    CHECK(writeBeast(n) == writeBeast(reroll(tidied, BeastGroup(g), seed, stock())));
    if (!wellMade(buildShape(n))) { CHECK(false); std::printf("  %s group %d\n", b.id.c_str(), g); }
    switch (BeastGroup(g)) {
      case BeastGroup::Body: CHECK(n.size != tidied.size); n.spine = tidied.spine; n.size = tidied.size; break;
      case BeastGroup::Limbs: n.limbs = tidied.limbs; break;
      case BeastGroup::Head: n.head = tidied.head; break;
      case BeastGroup::Parts: n.parts = tidied.parts; break;
      case BeastGroup::Skin: n.paint = tidied.paint; break;
      default: n.gifts = tidied.gifts; n.temper = tidied.temper; break;
    }
    if (writeBeast(n) != writeBeast(tidied)) { CHECK(false); std::printf("  %s: group %d changed something else\n", b.id.c_str(), g); }
  }
}
