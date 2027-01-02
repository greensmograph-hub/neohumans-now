// The laboratory: nothing without the wing and the research, samples from the field, what comes out of the
// bench, collars, and all of it kept in a save.
#include <cmath>
#include "campaign/campaign.h"
#include "creator/hero.h"
#include "game_fixture.h"

static const std::vector<CampaignRules>& scales() {
  static const std::vector<CampaignRules> r = [] { std::vector<std::string> e; auto r = readCampaigns(kData, e); for (auto& x : e) std::printf("  %s\n", x.c_str()); CHECK(e.empty()); return r; }();
  return r;
}
static Campaign started(size_t scale = 0, uint32_t seed = 3) {
  std::vector<HeroState> four;
  for (const char* id : {"skylance", "big_monday", "quickstep", "madame_static"}) { HeroState h; h.unit = id; four.push_back(h); }
  Campaign c(scales()[scale]);
  c.begin(seed, 4, 1, four);
  return c;
}
static void equipped(Campaign& c) {
  c.s.factions[kPlayer].house.wings = {"infirmary", "lab"};
  c.s.done = {"gene_reading", "growth_vats", "cold_storage", "control_collars"};
  c.s.factions[kPlayer].funds = c.s.factions[kPlayer].sparks = 500;
}
static void finish(Campaign& c) { for (int i = 0; i < 6 && c.s.vat.left > 0; i++) { c.endNight(); while (c.s.phase == Phase::Battle) c.settle(); } }

TEST(lab_needs_its_wing_and_its_research) {
  Campaign c = started();
  c.s.samples = {"wild_blood"};
  CHECK(c.whyNotBrew(c.s.samples, false, false) != nullptr && !c.labStands());
  c.gain("villain", 0);
  CHECK(c.s.samples.size() == 1);   // nowhere to keep one
  c.s.factions[kPlayer].house.wings = {"infirmary", "lab"};
  c.s.factions[kPlayer].funds = c.s.factions[kPlayer].sparks = 500;
  CHECK(c.whyNotBrew({"wild_blood"}, false, false) != nullptr);
  c.s.done = {"gene_reading"};
  CHECK(c.whyNotBrew({"wild_blood"}, false, false) == nullptr);
  CHECK(c.whyNotBrew({"wild_blood"}, true, false) != nullptr);   // no vats yet
  CHECK(c.whyNotBrew({"villain_cells"}, false, false) != nullptr);   // not in any jar
  CHECK(c.whyNotBrew({"wild_blood", "wild_blood"}, false, false) != nullptr);
  c.gain("villain", 0);
  CHECK(c.sampleCount("villain_cells") == 1);
  for (int i = 0; i < 20; i++) c.gain("villain", i);
  CHECK(int(c.s.samples.size()) == c.sampleRoom());
  CHECK(c.stability({"villain_cells", "wild_blood"}, false, false) < c.stability({"wild_blood"}, false, false));
  CHECK(c.stability({"wild_blood"}, false, true) < c.stability({"wild_blood"}, false, false));
}

TEST(lab_makes_neohumans_that_can_join_and_some_go_wrong) {
  int woke = 0, walked = 0;
  for (uint32_t seed = 1; seed <= 30; seed++) {
    Campaign c = started(0, seed);
    equipped(c);
    c.s.samples = {"villain_cells", "giant_marrow"};
    CHECK(c.brew(c.s.samples, false, seed % 2 == 0) && c.s.samples.empty() && c.s.vat.left == 3);
    finish(c);
    CHECK(c.s.vat.left == 0);
    if (c.s.subjects.empty()) { walked++; continue; }
    woke++;
    HeroState h; h.unit = "hero:made"; h.name = "Made";
    const size_t had = c.s.heroes.size();
    CHECK(c.adopt(0, h) && c.s.heroes.size() == had + 1 && c.s.subjects.empty());
  }
  CHECK(woke > 5 && walked > 2);
}

TEST(lab_grows_collared_squads_that_can_slip_away) {
  int grown = 0, slipped = 0;
  for (uint32_t seed = 1; seed <= 30; seed++) {
    Campaign c = started(0, seed);
    equipped(c);
    c.s.samples = {"wild_blood"};
    CHECK(c.brew(c.s.samples, true, false));
    finish(c);
    bool kept = false;
    for (auto& d : c.s.districts) for (auto& q : d.squads) kept |= d.owner == kPlayer && Campaign::collared(q) && c.rules.troop(q);
    grown += kept;
    for (int n = 0; kept && n < 60 && c.s.phase == Phase::Orders; n++) {
      c.endNight(); while (c.s.phase == Phase::Battle) c.settle();
      for (auto& x : c.s.news) if (x.text.find("slipped its collar") != std::string::npos) { slipped++; kept = false; }
    }
  }
  std::printf("  %d %d\n", grown, slipped);
  CHECK(grown > 15 && slipped > 0);
}

TEST(lab_giants_are_tracked_taken_alive_and_only_once) {
  Campaign c = started();
  equipped(c);
  CHECK(c.hunt() && c.s.missions.size() == 1 && c.whyNotHunt() != nullptr);
  const MissionState m = c.s.missions[0];
  for (int i = 0; i < 4; i++) c.s.heroes[size_t(i)].level = 9;
  c.s.heroes.resize(4);
  for (int h = 0; h < 4; h++) CHECK(c.setTask(h, Task::Mission, m.at));
  bool caught = false;
  c.endNight();
  while (c.s.phase == Phase::Battle) { Result r; r.won = true; r.theirsLeft.assign(c.s.battle.theirs.size(), false); r.oursLeft.assign(c.s.battle.ours.size(), true); c.finish(r); }
  for (auto& d : c.s.districts) for (auto& q : d.squads) caught |= q.rfind("wild_", 0) == 0 && Campaign::collared(q);
  CHECK(caught && c.huntNext() != m.id);
}

TEST(lab_is_kept_in_a_save) {
  Campaign c = started(2);
  equipped(c);
  c.s.samples = {"wild_blood", "fallen_shard", "wild_blood"};
  CHECK(c.brew({"wild_blood"}, false, true));
  c.s.subjects.push_back({{"fallen_shard"}, 12345, true});
  c.s.districts[size_t(c.homeOf(kPlayer))].squads.push_back("lab_brute+collared");
  CHECK(!c.rules.threats.empty() && c.rules.troop("caged_" + c.rules.threats[0].id));
  const std::string saved = saveCampaign(c.s, c.rules);
  Campaign d(scales()[2]);
  std::vector<std::string> e;
  CHECK(loadCampaign(scales()[2], parseData(saved, "save", e), d));
  CHECK(saveCampaign(d.s, d.rules) == saved && d.s.vat.left == 3 && d.s.vat.forced && d.s.subjects.size() == 1);
}
