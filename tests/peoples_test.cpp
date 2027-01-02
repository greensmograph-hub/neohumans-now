// Peoples that are not human: the land they change, the brood, the queen, the sea, and that all of it can be played.
#include "campaign/brief.h"
#include "game_fixture.h"

namespace {
const std::vector<CampaignRules>& maps() { static const std::vector<CampaignRules> r = [] { std::vector<std::string> e; auto r = readCampaigns(kData, e); CHECK(e.empty()); return r; }(); return r; }
Campaign started(uint32_t seed, size_t scale = 0, int rivals = 5) {
  std::vector<HeroState> t;
  for (const char* id : {"skylance", "big_monday", "quickstep", "madame_static"}) { HeroState h; h.unit = id; h.level = 4; t.push_back(h); }
  Campaign c(maps()[scale]);
  c.begin(seed, rivals, 1, t);
  return c;
}
// A campaign that this people is in, and which faction it is.
std::pair<Campaign, int> with(const std::string& people, size_t scale = 0) {
  for (uint32_t seed = 1; seed < 300; seed++) {
    Campaign c = started(seed, scale);
    for (size_t f = 1; f < c.s.factions.size(); f++) if (c.s.factions[f].in && c.rules.factions[f].people == people && !c.rules.factions[f].hidden && c.homeOf(int(f)) >= 0) return {c, int(f)};
  }
  std::printf("  nobody is %s\n", people.c_str());
  CHECK(false);
  return {started(1), 1};
}
}  // namespace

TEST(every_people_turns_up_and_has_its_numbers) {
  CHECK(maps()[0].peoples.size() >= 4);
  for (auto& p : maps()[0].peoples) { auto [c, f] = with(p.id); CHECK(c.people(f) && c.people(f)->id == p.id && !c.rules.factions[size_t(f)].habitat.empty()); }
  // Not in every campaign, or nobody would be surprised.
  for (size_t scale = 0; scale < maps().size(); scale++) {
    int some = 0;
    for (uint32_t seed = 1; seed <= 20; seed++) { Campaign c = started(seed, scale); bool any = false; for (size_t f = 1; f < c.s.factions.size(); f++) any = any || (c.s.factions[f].in && c.people(int(f))); some += any; }
    CHECK(some > 5);
  }
}
TEST(a_people_marks_its_land_and_the_mark_fades) {
  auto [c, f] = with("clan");
  const int home = c.homeOf(f);
  Rng r{4};
  const float before = c.nature(f, home);
  for (int i = 0; i < 60; i++) c.grow(r);
  auto& d = c.s.districts[size_t(home)];
  CHECK(d.mark == kDeepest && d.marker == f && c.nature(f, home) > before);
  CHECK(heldBy(c, home) == c.rules.factions[size_t(f)].habitat);
  // Somebody else moves in: still overgrown, worth less, and better from night to night.
  d.owner = kPlayer;
  const float poor = c.yield(home);
  CHECK(poor < 1 && heldBy(c, home) == c.rules.factions[size_t(f)].habitat);
  for (int i = 0; i < 60; i++) c.grow(r);
  CHECK(!d.mark && d.marker == kNobody && c.yield(home) > poor);
}
TEST(a_hive_falls_apart_without_its_queen_until_there_is_another) {
  auto [c, f] = with("swarm");
  const Troop* queen = nullptr;
  for (auto& t : c.rules.troops) if (t.queen && t.faction == c.rules.factions[size_t(f)].id) queen = &t;
  CHECK(queen);
  if (!queen) return;
  const int home = c.homeOf(f);
  auto& here = c.s.districts[size_t(home)].squads;
  CHECK(std::count(here.begin(), here.end(), queen->id) == 1);
  Rng r{2};
  c.grow(r);
  CHECK(!c.s.factions[size_t(f)].mourning);
  const float whole = c.nature(f, home);
  here.erase(std::remove(here.begin(), here.end(), queen->id), here.end());
  c.grow(r);
  CHECK(c.s.factions[size_t(f)].mourning > 0 && c.nature(f, home) < whole * .8f);
  for (int i = 0; i < c.people(f)->heir; i++) c.grow(r);
  CHECK(!c.s.factions[size_t(f)].mourning && std::count(here.begin(), here.end(), queen->id) == 1);
}
TEST(a_people_breeds_and_stops_when_the_nest_is_full) {
  auto [c, f] = with("clan");
  auto& here = c.s.districts[size_t(c.homeOf(f))].squads;
  here.clear();
  Rng r{9};
  const float funds = c.s.factions[size_t(f)].funds;
  for (int i = 0; i < 200; i++) c.grow(r);
  CHECK(!here.empty() && int(here.size()) <= c.people(f)->nest + kDeepest / 2 && c.s.factions[size_t(f)].funds == funds);
}
TEST(sea_folk_reach_every_shore) {
  auto [c, f] = with("deep", 2);
  std::vector<int> shores;
  for (size_t i = 0; i < c.s.districts.size(); i++) if (c.coast(int(i))) shores.push_back(int(i));
  CHECK(shores.size() >= 3);
  for (int a : shores) { const auto d = c.doors(a, f); for (int b : shores) CHECK(a == b || std::find(d.begin(), d.end(), b) != d.end()); }
  CHECK(c.doors(shores[0], kPlayer) == c.rules.links[size_t(shores[0])]);
  for (size_t i = 0; i < c.s.districts.size(); i++) if (!c.coast(int(i))) CHECK(c.nature(f, shores[0]) > c.nature(f, int(i)));
}
TEST(a_campaign_with_peoples_is_saved_whole) {
  for (const char* p : {"clan", "swarm", "collective", "deep"}) {
    auto [c, f] = with(p);
    for (int i = 0; i < 10 && c.s.phase != Phase::Lost && c.s.phase != Phase::Won; i++) { planNight(c); c.endNight(); while (c.s.phase == Phase::Battle) c.settle(); }
    c.s.factions[size_t(f)].mourning = 3;
    std::vector<std::string> e;
    Campaign b(c.rules);
    CHECK(loadCampaign(c.rules, parseData(saveCampaign(c.s, c.rules), "save", e), b));
    CHECK(saveCampaign(b.s, b.rules) == saveCampaign(c.s, c.rules) && b.people(f) && b.people(f)->id == p && b.s.factions[size_t(f)].mourning == 3);
  }
}
