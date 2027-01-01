#include "check.h"
#include <filesystem>
#include "client/effects.h"
#include "combat/data.h"
using namespace neo;
static const std::string kRoot = NEO_SOURCE_DIR;

static Effects library(std::vector<std::string>& errors) {
  Effects fx;
  fx.load(Effects::read(kRoot + "/assets/data", errors), errors);
  return fx;
}

TEST(effects_data_has_no_mistakes) {
  std::vector<std::string> errors;
  const Effects fx = library(errors);
  for (auto& e : errors) std::printf("  %s\n", e.c_str());
  CHECK(errors.empty());
  CHECK(fx.effectNames().size() > 300 && fx.lookNames().size() > 170);
}
TEST(effects_cover_everything_in_the_rules) {
  std::vector<std::string> errors;
  const Effects fx = library(errors);
  nh::combat::Database db;
  db.addFolder(kRoot + "/combat/data");
  CHECK(db.link());
  auto need = [&](bool there, const std::string& what) { if (!there) std::printf("  nothing to show for %s\n", what.c_str()); CHECK(there); };
  for (size_t i = 0; i < db.powers.size(); i++) need(fx.hasLook(db.powers[nh::combat::DefId(i)].id), "power " + db.powers[nh::combat::DefId(i)].id);
  for (size_t i = 0; i < db.fields.size(); i++) need(fx.has("field_" + db.fields[nh::combat::DefId(i)].id), "field " + db.fields[nh::combat::DefId(i)].id);
  for (size_t i = 0; i < db.scenes.size(); i++) need(fx.has("scene_" + db.scenes[nh::combat::DefId(i)].id), "scene " + db.scenes[nh::combat::DefId(i)].id);
  for (size_t i = 0; i < db.reactions.size(); i++) need(fx.has("react_" + db.reactions[nh::combat::DefId(i)].id), "reaction " + db.reactions[nh::combat::DefId(i)].id);
  for (size_t i = 0; i < db.weapons.size(); i++) need(fx.hasLook("weapon_" + db.weapons[nh::combat::DefId(i)].look), "weapon look " + db.weapons[nh::combat::DefId(i)].look);
  for (size_t i = 0; i < db.travels.size(); i++) need(fx.has("travel_" + db.travels[nh::combat::DefId(i)].id) || fx.has("travel_" + db.travels[nh::combat::DefId(i)].id + "_start"), "travel style " + db.travels[nh::combat::DefId(i)].id);
  for (size_t i = 0; i < db.statuses.size(); i++) if (const auto& d = db.statuses[nh::combat::DefId(i)]; !d.injury) need(fx.has("status_" + d.id), "status " + d.id);
  for (auto& b : loadData(kRoot + "/assets/data/powers.txt", errors)) if (const std::string look = b.str("fx"); !look.empty()) need(fx.hasLook(look), b.where + " (fx = " + look + ")");
  need(fx.hasLook("no_such_power, fire") && !fx.hasLook("no_such_power"), "a second choice of look");
}
TEST(effects_stay_within_their_budget) {
  std::vector<std::string> errors;
  Effects fx = library(errors);
  World w;
  w.generate(7);
  const Vec3 c{128, kCityLevel, 128};
  const auto names = fx.effectNames();
  size_t most = 0;
  for (int pass = 0; pass < 4; pass++) for (size_t i = 0; i < names.size(); i++) {
    fx.play(names[i], c, i % 7 ? 3.f : 40.f, {0, 0, i % 3 ? 1.f : 0.f});   // no direction at all must be fine too
    if (i % 16 == 0) fx.update(1 / 60.f, w);
    most = std::max(most, fx.count());
  }
  CHECK(most > 1000 && most <= Effects::kMaxParticles && fx.finite());
  for (int i = 0; i < 1200; i++) fx.update(1 / 30.f, w);
  CHECK(fx.count() == 0);   // everything one-off ends by itself
}
TEST(fields_last_until_stopped) {
  std::vector<std::string> errors;
  Effects fx = library(errors);
  World w;
  w.generate(7);
  const int id = fx.field("field_flames", {128, kCityLevel, 128}, 4, 600);
  for (int i = 0; i < 300; i++) fx.update(1 / 30.f, w);
  CHECK(id > 0 && fx.count() > 0);
  fx.stopField(id);
  for (int i = 0; i < 300; i++) fx.update(1 / 30.f, w);
  CHECK(fx.count() == 0);
}
