// Last Ship Out: the planet goes a district at a time, people board a ship, and it has to leave in time.
#include "campaign/brief.h"
#include "game_fixture.h"

namespace {
const std::vector<CampaignRules>& maps() { static const std::vector<CampaignRules> r = [] { std::vector<std::string> e; auto r = readCampaigns(kData, e); CHECK(e.empty()); return r; }(); return r; }
Campaign escape(uint32_t seed = 3, size_t scale = 0, int daring = 1) {
  std::vector<HeroState> t;
  for (const char* id : {"skylance", "big_monday", "quickstep", "madame_static"}) { HeroState h; h.unit = id; h.level = 4; t.push_back(h); }
  Campaign c(maps()[scale]);
  c.begin(seed, 2, daring, t, 0, "", "exodus");
  return c;
}
bool over(const Campaign& c) { return c.s.phase == Phase::Won || c.s.phase == Phase::Lost; }
void night(Campaign& c) { c.endNight(); while (c.s.phase == Phase::Battle) c.settle(); }
int gone(const Campaign& c) { int n = 0; for (auto& d : c.s.districts) n += d.gone; return n; }
// Everybody still there can be reached from the yard, and nothing leads into a hole.
void whole(const Campaign& c) {
  std::vector<int> met{c.rules.district(c.rules.factions[kPlayer].home)};
  for (size_t k = 0; k < met.size(); k++) for (int n : c.rules.links[size_t(met[k])]) { CHECK(!c.s.districts[size_t(n)].gone); if (std::find(met.begin(), met.end(), n) == met.end()) met.push_back(n); }
  CHECK(met.size() + size_t(gone(c)) == c.s.districts.size());
}
}  // namespace

TEST(the_world_ends_a_district_at_a_time) {
  for (size_t scale = 0; scale < maps().size(); scale++) {
    Campaign c = escape(5, scale);
    CHECK(c.escaping() && c.rules.ark.size() == 3 && c.souls() > 100 && c.s.chains.empty() && c.nightsLeft() == c.rules.preset.countdown);
    const int yard = c.rules.district(c.rules.factions[kPlayer].home);
    const float all = c.souls();
    int before = 0;
    while (!over(c) && c.s.night <= c.rules.preset.countdown) {
      std::vector<int> next;
      for (size_t i = 0; i < c.s.districts.size(); i++) if (c.s.districts[i].cracking) next.push_back(int(i));
      // Nobody is sent anywhere, and the yard is kept, so that the night runs its course.
      c.s.districts[size_t(yard)].owner = kPlayer;
      night(c);
      for (int at : next) { const DistrictState& d = c.s.districts[size_t(at)]; CHECK(d.gone && d.owner == kNobody && d.squads.empty()); for (auto& h : c.s.heroes) CHECK(h.at != at); }
      CHECK(!c.s.districts[size_t(yard)].gone && gone(c) >= before);
      before = gone(c);
      whole(c);
      CHECK(std::abs(c.souls() - all) < .5f);   // nobody comes from nowhere, and nobody is forgotten
    }
    // As many as the nights that passed call for, whoever was left to see it.
    const float part = float(c.s.night - c.rules.preset.firstCollapse) / float(c.rules.preset.countdown - c.rules.preset.firstCollapse);
    CHECK(gone(c) >= int(float(c.s.districts.size() / 2) * std::clamp(part, 0.f, 1.f)) - 1);
  }
}
TEST(a_ship_is_built_part_by_part_and_leaves_with_whoever_is_aboard) {
  Campaign c = escape();
  auto& me = c.s.factions[kPlayer];
  me.funds = me.sparks = 0;
  CHECK(c.whyNoArk() && !c.buildArk() && c.whyNoLaunch() && !c.launch());
  const int yard = c.home();
  float aboard = 0;
  while (c.s.ark < 3 && !over(c)) {
    c.s.districts[size_t(yard)].owner = kPlayer;
    me.funds = me.sparks = 500;
    if (c.s.arkLeft < 0) { for (auto& d : c.s.districts) if (!d.gone && d.owner == kNobody) { d.owner = d.believer = kPlayer; d.influence = 7; } c.buildArk(); }
    night(c);
    CHECK(c.s.aboard >= aboard);
    if (!c.s.ark) CHECK(c.s.aboard == 0);
    aboard = c.s.aboard;
  }
  CHECK(c.s.ark == 3 && aboard > 0 && !over(c));
  c.s.districts[size_t(yard)].owner = kPlayer;
  c.s.aboard = 0;
  CHECK(c.whyNoLaunch() && !c.launch());
  c.s.aboard = c.souls() * 3;
  CHECK(c.launch() && c.s.phase == Phase::Won && !c.s.ending.empty());
}
TEST(time_runs_out_without_a_ship) {
  Campaign c = escape(2);
  c.s.night = c.rules.preset.countdown;
  c.s.districts[size_t(c.home())].owner = kPlayer;
  night(c);
  CHECK(c.s.phase == Phase::Lost && !c.s.ending.empty() && !c.nightsLeft());
}
TEST(an_escape_is_saved_whole_and_can_go_both_ways) {
  int won = 0, lost = 0;
  for (uint32_t seed = 1; seed <= 24; seed++) {
    Campaign c = escape(seed, 0, 1);
    for (int i = 0; i < 60 && !over(c); i++) {
      planNight(c);
      if (!over(c)) night(c);
      if (i == 20) {
        std::vector<std::string> e;
        Campaign b(c.rules);
        CHECK(loadCampaign(maps()[0], parseData(saveCampaign(c.s, c.rules), "save", e), b));
        CHECK(saveCampaign(b.s, b.rules) == saveCampaign(c.s, c.rules) && b.rules.links == c.rules.links);
      }
    }
    CHECK(over(c));
    won += c.s.phase == Phase::Won; lost += c.s.phase == Phase::Lost;
  }
  if (won < 6 || lost < 3) std::printf("  escape: won %d, lost %d\n", won, lost);
  CHECK(won >= 6 && lost >= 3);
}
