// The hero creator's files and rules, without a window.
#include "check.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>
#include "client/parts.h"
#include "core/random.h"
#include "creator/hero.h"
#include "gfx/morph.h"
using namespace neo;
namespace fs = std::filesystem;

namespace {
struct World {
  nh::combat::Database db;
  Catalog catalog;
  MorphSet shapes;
  World() {
    const std::string root = NEO_SOURCE_DIR;
    std::string error;
    db.addFolder(root + "/combat/data");
    db.addFile(root + "/assets/data/battle.def");
    CHECK(db.link());
    CHECK(catalog.load(root + "/assets/data/creator.txt", error));
    CHECK(shapes.load(root + "/assets/bodies/human.morph", error));
    if (!error.empty()) std::printf("  %s\n", error.c_str());
  }
  Rulebook book() { return {db, catalog}; }
};
World& world() { static World w; return w; }
fs::path scratch(const char* name) { const fs::path p = fs::temp_directory_path() / "neo_creator_test" / name; fs::remove_all(p); return p; }
const fs::path kStarters = fs::path(NEO_SOURCE_DIR) / "assets" / "heroes";
}  // namespace

TEST(ready_made_heroes_can_all_fight) {
  Rulebook r = world().book();
  Roster roster;
  roster.load(r, scratch("none"), kStarters);
  for (auto& p : roster.problems()) std::printf("  %s\n", p.c_str());
  CHECK(roster.problems().empty());
  CHECK(roster.entries().size() >= 8);
  for (auto& e : roster.entries()) {
    const auto l = check(r, e.hero);
    if (!l.ok() || l.spent * 10 < l.budget * 7) std::printf("  %s: %d of %d, %s\n", e.id.c_str(), l.spent, l.budget, l.problems.empty() ? "" : l.problems[0].c_str());
    CHECK(l.ok());
    Defs defs;
    std::string error;
    const std::string id = enlist(r, defs, e.hero, error);
    if (id.empty()) std::printf("  %s\n", error.c_str());
    CHECK(!id.empty() && defs.find(id));
    if (defs.find(id)) CHECK(r.combat.units.find(defs.find(id)->rules) != nh::combat::kNone);
    if (defs.find(id)) CHECK(std::fabs(defs.find(id)->height - heroHeight(e.hero)) < .01f);
  }
}

TEST(ways_of_travel_in_the_creator_work_in_battle) {
  World& w = world();
  Rulebook r = w.book();
  std::vector<std::string> e;
  Defs defs = loadDefs(std::string(NEO_SOURCE_DIR) + "/assets/data", e);
  CHECK(e.empty());
  for (auto& t : r.catalog.travels) {
    for (auto& s : t.list("engine")) CHECK(s == "run" || s == "fly" || defs.styles.count(s));
    Hero h = newHero(r);
    h.build.id = "t_" + t.id; h.build.name = "Test"; h.build.budget = 400; h.travel = t.id;
    const auto traits = t.list("traits");
    if (!traits.empty()) h.build.traits.push_back(r.combat.traits.find(traits[0]));
    std::string error;
    const UnitDef* u = defs.find(enlist(r, defs, h, error));
    if (!u) std::printf("  %s: %s\n", t.id.c_str(), error.c_str());
    CHECK(u);
    if (!u || u->travel.empty()) { CHECK(t.id == "run" || t.id == "fly"); continue; }
    // The rules must agree that this hero can do it.
    const auto& rule = u->travel[0].rule;
    const auto id = r.combat.travels.find(rule);
    const auto& body = r.combat.units[r.combat.units.find(u->rules)];
    CHECK(id != nh::combat::kNone && ((body.flags | body.baked) & r.combat.travels[id].needs));
  }
}

TEST(creator_data_names_things_that_exist) {
  World& w = world();
  const Catalog& c = w.catalog;
  static const std::map<std::string, std::string> lists = {{"mask_style", "mask"}, {"pattern", "pattern"}, {"leg_pattern", "pattern"}, {"arm_pattern", "pattern"}, {"cut", "cut"}, {"belt", "belt"}, {"backing", "backing"}, {"glove_style", "glove_style"},
      {"boot_style", "boot_style"}, {"skirt_style", "skirt_style"}, {"cape_style", "cape_style"}, {"brow", "brow"}, {"beard", "beard"}, {"marks", "marks"},
      {"finish_torso", "finish"}, {"finish_legs", "finish"}, {"finish_gloves", "finish"}, {"finish_boots", "finish"}, {"finish_mask", "finish"}, {"finish_skirt", "finish"}};
  auto known = [&](const DataBlock& b) {
    for (auto& kv : b.values) {
      std::vector<std::string> names;
      if (auto i = lists.find(kv.first); i != lists.end()) names = c.names(i->second);
      else for (const char* slot : {"hair_style", "headgear", "ears", "shoulders_part", "back_part", "weapon", "offhand", "tail_part"}) if (kv.first == slot) names = Parts::names(slot);
      if (names.empty()) continue;
      const bool ok = std::find(names.begin(), names.end(), kv.second) != names.end();
      if (!ok) std::printf("  %s: no %s called '%s'\n", b.where.c_str(), kv.first.c_str(), kv.second.c_str());
      CHECK(ok);
    }
  };
  for (auto& o : c.outfits) known(o);
  for (auto& o : c.worn) known(o);
  Roster roster;
  roster.load(w.book(), scratch("none"), kStarters);
  for (auto& e : roster.entries()) { DataBlock l = e.hero.look; l.where = e.id; known(l); }
  for (int i = 0; i < int(nh::combat::Source::Count); i++) CHECK(findBlock(c.themes, nh::combat::name(nh::combat::Source(i))));
  for (auto& t : c.themes) {
    CHECK(t.list("colors").size() == 3);
    for (auto& o : t.list("outfits")) CHECK(findBlock(c.outfits, o));
    for (auto& e : t.list("emblems")) CHECK(std::any_of(c.emblems.begin(), c.emblems.end(), [&](auto& k) { return k.name == e; }));
  }
  for (auto& f : c.forms) CHECK(w.db.bodies.find(f.str("rules")) != nh::combat::kNone);
  for (auto& b : c.bodies) for (auto& kv : b.values) if (kv.first != "name" && kv.first != "detail") {
    static const std::set<std::string> macros = {"sex", "age", "muscle", "weight", "proportion", "bust"};
    CHECK(macros.count(kv.first) || std::any_of(w.shapes.sliders().begin(), w.shapes.sliders().end(), [&](auto& s) { return s.name == kv.first; }));
  }
}

TEST(random_heroes_are_legal_and_repeat) {
  Rulebook r = world().book();
  for (uint32_t seed = 0; seed < 60; seed++) for (auto& level : r.catalog.levels) {
    const Hero h = randomHero(r, seed, level.integer("points"), seed & 1);
    CHECK(check(r, h).ok());
    if (seed < 4) CHECK(saveHero(r, h) == saveHero(r, randomHero(r, seed, level.integer("points"), seed & 1)));
  }
}

TEST(heroes_survive_saving) {
  Rulebook r = world().book();
  const fs::path dir = scratch("saving");
  Roster roster;
  roster.load(r, dir, kStarters);
  std::string error;
  Hero h = randomHero(r, 5, 150, false);
  h.build.name = "Aux!";                       // a name that Windows will not have as a file
  h.build.powers[0].nickname = "My = \"own\" name";
  setValue(h.look, "shape.nose_width", "0.25");
  CHECK(roster.save(r, h, error));
  CHECK(h.build.id == "the_aux");
  Hero second = h;
  second.build.id.clear();
  CHECK(roster.save(r, second, error) && second.build.id == "the_aux_2");
  Hero mine = roster.find("starter_haymarket")->hero;
  CHECK(roster.save(r, mine, error) && mine.build.id == "haymarket");   // a changed starter becomes your own
  roster.team = {"haymarket", "the_aux"};
  roster.saveTeam();

  Roster again;
  again.load(r, dir, kStarters);
  CHECK(again.problems().empty());
  CHECK(again.find("the_aux") && saveHero(r, again.find("the_aux")->hero) == saveHero(r, h));
  CHECK(again.find("starter_haymarket"));
  CHECK(again.team == roster.team);
  CHECK(!again.remove("starter_haymarket"));
  CHECK(again.remove("the_aux") && !fs::exists(dir / "the_aux.hero"));
  CHECK(again.team == std::vector<std::string>{"haymarket"});
  fs::remove_all(dir);
}

TEST(broken_hero_files_do_no_harm) {
  Rulebook r = world().book();
  std::string error;
  Hero h;
  const std::string good = saveHero(r, randomHero(r, 8, 150, false));
  CHECK(!loadHero(r, "", h, error) && !loadHero(r, "hello", h, error) && !loadHero(r, std::string(200000, 'x'), h, error));
  // A file cannot set what the points pay for.
  CHECK(loadHero(r, good + "budget=99999\nx.look.speed=900\nx.look.like=big_monday\nx.look.rules=kaiju\nx.look.shape.muscle=nan\nshape=nan 1 1 1 1 1\nx.body=../../etc\nid=../../etc/passwd\nx.travel=warp\nx.look.emblem=zz\n", h, error));
  CHECK(!h.look.find("speed") && !h.look.find("like") && !h.look.find("rules"));
  CHECK(h.build.budget <= 320 && h.build.id.empty() && world().catalog.body(h.body) && h.travel == "run");
  CHECK(heroHeight(h) > .05f && heroHeight(h) < 20);
  // Cut short anywhere, or with bytes changed, it loads or is refused; either way it must not crash.
  neo::Rng rng(4);
  for (int i = 0; i < 400; i++) {
    std::string t = good.substr(0, size_t(rng.range(0, int(good.size()))));
    for (int k = 0; k < 6 && !t.empty(); k++) t[size_t(rng.range(0, int(t.size()) - 1))] = char(rng.range(0, 255));
    Hero x;
    if (!loadHero(r, t, x, error)) continue;
    check(r, x);
    Defs defs;
    if (check(r, x).ok()) enlist(r, defs, x, error);
  }
}

TEST(streetwear_mix_and_match) {
  Rulebook r = world().book();
  Hero h = newHero(r);
  const std::string torso = h.look.str("torso");
  const auto& right = Parts::names("weapon");
  const auto& left = Parts::names("offhand");
  std::set<std::string> props, hats;
  for (auto& o : r.catalog.outfits) {
    if (o.str("collection") != "streetwear") continue;
    wearOutfit(h, o);
    CHECK(h.look.str("torso") == torso);
    hats.insert(h.look.str("headgear"));
    for (auto slot : {"weapon", "offhand"}) {
      auto prop = h.look.str(slot);
      if (prop == "none") continue;
      CHECK(std::count(right.begin(), right.end(), prop) == 1);
      CHECK(std::count(left.begin(), left.end(), prop) == 1);
      props.insert(prop);
    }
  }
  CHECK(hats.size() >= 8 && props.size() >= 9);
}
TEST(changing_outfit_keeps_the_person) {
  Rulebook r = world().book();
  Hero h = newHero(r);
  setValue(h.look, "shape.jaw", "0.5");
  for (auto& o : r.catalog.outfits) wearOutfit(h, o);
  CHECK(h.look.str("shape.jaw") == "0.5" && h.look.str("skin") == newHero(r).look.str("skin") && h.look.str("torso") == newHero(r).look.str("torso"));
  CHECK(h.look.str("skirt_length").empty());      // nothing is left over from the outfits before
}

TEST(bodies_hold_together_at_every_extreme) {
  const MorphSet& m = world().shapes;
  for (int side : {-1, 1}) for (size_t i = 0; i < m.sliders().size(); i++) {
    BodyShape s = m.read({});
    s.sliders[i] = float(side);
    const BodyMesh b = m.build(s, Detail::Battle);
    CHECK(b.height > 1.2f && b.height < 2.4f);
    for (auto& v : b.vertices) CHECK(std::isfinite(v.x + v.y + v.z) && v.y > -.05f);
  }
  CHECK(m.build(m.read({}), Detail::Crowd).indices.size() / 3 < 700 && m.build(m.read({}), Detail::Battle).indices.size() / 3 < 1200);
}
TEST(bodies_have_all_their_skin) {
  const MorphSet& m = world().shapes;
  for (auto& b : world().catalog.bodies) for (Detail d : {Detail::Crowd, Detail::Battle, Detail::Close}) {
    const BodyMesh mesh = m.build(m.read(b), d);
    float area = 0;
    auto at = [&](size_t i) { const BodyVertex& v = mesh.vertices[mesh.indices[i]]; return Vec3{v.x, v.y, v.z}; };
    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) area += length(cross(at(i + 1) - at(i), at(i + 2) - at(i))) * .5f;
    if (!(area > 1 && area < 4)) std::printf("  %s, detail %d: %.2f m2\n", b.id.c_str(), int(d), double(area));
    CHECK(area > 1 && area < 4);   // square metres; a real person has about 1.8
  }
}

// What a machine hero is made of shows, costs points and works: the suit flies, the arm is drawn, the mecha is tall.
TEST(machine_people_can_be_made_in_the_creator) {
  Rulebook r = world().book();
  Roster roster;
  roster.load(r, scratch("none"), kStarters);
  auto unitOf = [&](const char* id, Defs& defs) -> const UnitDef* {
    const auto* e = roster.find(id);
    std::string error;
    if (!e) { std::printf("  no %s\n", id); return nullptr; }
    const UnitDef* d = defs.find(enlist(r, defs, e->hero, error));
    if (!d) std::printf("  %s: %s\n", id, error.c_str());
    return d;
  };
  Defs defs;
  auto rules = [&](const UnitDef& d) -> const nh::combat::UnitDef& { return r.combat.units[r.combat.units.find(d.rules)]; };
  using namespace nh::combat;
  const neo::UnitDef *suit = unitOf("starter_last_call", defs), *cyborg = unitOf("starter_spare_parts", defs), *android = unitOf("starter_ampersand", defs), *mecha = unitOf("starter_tall_order", defs);
  CHECK(suit && cyborg && android && mecha);
  if (!suit || !cyborg || !android || !mecha) return;
  CHECK(suit->flies && (rules(*suit).baked & bit(Flag::Flyer)));
  CHECK(!(rules(*cyborg).baked & bit(Flag::Machine)) && cyborg->look.str("shoulders_part") == "machine arm");
  CHECK((rules(*android).baked & bit(Flag::Machine)) && (rules(*mecha).baked & bit(Flag::Machine)));
  CHECK(mecha->body == "champion" && mecha->height > 3.5f);
}
