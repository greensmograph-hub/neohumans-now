// What the player's institution builds on the map, and what it turns into by that.
#include "campaign/brief.h"
#include "game_fixture.h"

static const std::vector<CampaignRules>& maps() {
  static const std::vector<CampaignRules> r = [] { std::vector<std::string> e; auto r = readCampaigns(kData, e); for (auto& x : e) std::printf("  %s\n", x.c_str()); CHECK(e.empty()); return r; }();
  return r;
}
static Campaign begun(uint32_t seed = 3, const CampaignRules& rules = maps()[0]) {
  std::vector<HeroState> t;
  for (const char* id : {"skylance", "big_monday", "quickstep", "madame_static"}) { HeroState h; h.unit = id; t.push_back(h); }
  Campaign c(rules);
  c.begin(seed, 4, 1, t);
  c.s.factions[kPlayer].funds = 900;
  return c;
}
static void calm(Campaign& c) { for (auto& f : c.s.factions) f.asleep = 99; for (auto& t : c.s.threats) t.stage = ThreatState::Gone; }
static void pass(Campaign& c, int nights = 1) { for (int i = 0; i < nights; i++) { calm(c); c.s.happening.clear(); c.endNight(); while (c.s.phase == Phase::Battle) c.settle(); } }
static std::vector<int> give(Campaign& c, size_t n) {   // that many more districts, believing and guarded
  std::vector<int> got;
  for (size_t i = 0; i < c.s.districts.size() && got.size() < n; i++) if (int(i) != c.home()) { auto& d = c.s.districts[i]; d.owner = d.believer = kPlayer; d.influence = 8; d.squads = {"watch_patrol", "watch_patrol"}; d.unrest = d.damage = 0; d.scars.clear(); got.push_back(int(i)); }
  return got;
}
static void stands(Campaign& c, int at, const char* work) { CHECK(c.plan(work, at)); c.s.districts[size_t(at)].raised = 99; pass(c); CHECK(c.has(at, work)); }

TEST(wings_go_up_one_at_a_time_and_help) {
  Campaign c = begun();
  const int lockers = c.lockers();
  CHECK(c.raise("quarters") && !c.raise("infirmary"));
  int nights = 0;
  while (c.house().wings.empty() && nights < 20) { pass(c); nights++; }
  CHECK(nights >= 3 && nights <= 9 && c.lockers() == lockers + 2);
  CHECK(!c.whyNotStudy(*c.rules.project("quick_walls")).size() && !c.whyNotStudy(*c.rules.project("deep_roots")).empty());   // that one needs a laboratory
  c.house().wings.push_back("lab");
  CHECK(c.whyNotStudy(*c.rules.project("deep_roots")).empty());
}
TEST(research_unlocks_buildings) {
  Campaign c = begun();
  const int at = give(c, 1)[0];
  CHECK(!c.plan("maker_hall", at));
  c.s.done.push_back("maker_plans");
  CHECK(c.plan("maker_hall", at));
}
TEST(what_is_built_gives_a_name_and_tearing_down_takes_it_away) {
  struct { const char* work; const char* stand; } ways[] = {{"sun_hall", "future"}, {"safehouse", "kin"}, {"watch_posts", "rule"}};
  for (auto& w : ways) {
    Campaign c = begun();
    const auto at = give(c, 4);
    for (int i = 0; i < 2; i++) stands(c, at[size_t(i)], w.work);
    CHECK(c.house().stand.empty());
    stands(c, at[2], w.work);
    CHECK(c.house().stand == w.stand && c.house().path == w.stand && c.standing());
    if (std::string(w.stand) == "rule") CHECK(c.standing()->feared && briefRebuild(c, at[2]).fight.feared);
    for (int i = 0; i < 2; i++) { c.s.districts[size_t(at[size_t(i)])].owner = kPlayer; CHECK(c.tearDown(at[size_t(i)], 0)); }
    CHECK(c.house().stand.empty());
  }
}
TEST(two_ways_at_once_have_a_name_of_their_own) {
  Campaign c = begun();
  const auto at = give(c, 6);
  for (int i = 0; i < 6; i++) { const char* w = i % 2 ? "watch_posts" : "sun_hall"; auto& d = c.s.districts[size_t(at[size_t(i)])]; d.owner = d.believer = kPlayer; d.squads = {"watch_patrol", "watch_patrol"}; stands(c, at[size_t(i)], w); }
  CHECK(c.house().stand == "machine_state" && c.house().path == "rule");
}
TEST(a_founding_belief_is_a_small_push_in_the_first_nights) {
  Campaign c = begun();
  CHECK(c.found(Path::Kin) && !c.found(Path::Rule) && c.house().sway[int(Path::Kin)] == 1 && c.house().stand.empty());
  Campaign d = begun();
  pass(d, 3);
  CHECK(!d.found(Path::Kin));
}
TEST(ruling_by_force_ends_in_an_uprising) {
  int risings = 0;
  for (uint32_t seed = 1; seed <= 8; seed++) {
    Campaign c = begun(seed);
    give(c, 4);
    c.house().sway[int(Path::Rule)] = 6; c.house().stand = c.house().path = "rule";
    for (int i = 0; i < 6; i++) { calm(c); c.s.happening.clear(); c.endNight(); while (c.s.phase == Phase::Battle) { if (c.s.battle.attacker == kNobody) { risings++; CHECK(c.who(c.s.battle) == "The resistance" && brief(c).fight.feared); } c.settle(); } for (auto& n : c.s.news) risings += n.text.find("esistance") != std::string::npos; }
  }
  std::printf("  %d in 48 nights\n", risings);
  CHECK(risings >= 2 && risings <= 30);
}
TEST(fighting_leaves_damage_that_heroes_mend) {
  Campaign c = begun();
  const int at = give(c, 1)[0];
  auto& d = c.s.districts[size_t(at)];
  d.damage = 70;
  const float before = c.incomeOf(at);
  c.s.heroes[0].at = c.s.heroes[1].at = at;
  CHECK(c.setTask(0, Task::Rebuild) && c.setTask(1, Task::Rebuild));
  pass(c);
  CHECK(d.damage < 40 && c.incomeOf(at) > before);
  pass(c, 3);
  CHECK(d.damage == 0 && c.s.heroes[0].task == Task::Guard);
}
TEST(an_institution_goes_through_a_save) {
  Campaign c = begun();
  const int at = give(c, 2)[1];
  c.raise("quarters"); c.found(Path::Future); c.plan("sun_hall", at);
  c.s.districts[size_t(at)].scars = {{12, 40}, {30, 9}}; c.s.districts[size_t(at)].damage = 33;
  c.house(2).wings = {"lab"}; c.house(2).sway[1] = 4; c.house(2).stand = c.house(2).path = "kin";
  const std::string text = saveCampaign(c.s, c.rules);
  std::vector<std::string> e;
  Campaign d(c.rules);
  if (!loadCampaign(d.rules, parseData(text, "save", e), d)) { std::printf("%s", text.substr(0, 1500).c_str()); CHECK(false); return; }
  CHECK(loadCampaign(d.rules, parseData(text, "save", e), d) && saveCampaign(d.s, d.rules) == text);
  CHECK(d.house().wing == "quarters" && d.house().belief == "future" && d.house(2).sway[1] == 4 && d.s.districts[size_t(at)].scars.size() == 2);
}
TEST(another_institution_builds_as_well) {
  Campaign c = begun(5);
  c.rules.factions[2].house = true; c.rules.factions[2].belief = Path::Kin;
  give(c, 3);
  for (auto& d : c.s.districts) if (d.owner == kPlayer && &d != &c.s.districts[size_t(c.home())]) d.owner = 2;
  for (auto& d : c.s.districts) if (d.owner == 2) { d.believer = 2; d.influence = 8; }
  c.s.factions[2].in = true;
  if (c.home(2) >= 0) c.s.districts[size_t(c.home(2))].owner = 2;
  for (int i = 0; i < 20; i++) { c.s.factions[2].funds = 200; pass(c); }
  int works = 0;
  for (auto& d : c.s.districts) works += d.owner == 2 && std::any_of(d.lots.begin(), d.lots.end(), [](auto& w) { return !w.empty(); });
  std::printf("  %d wings, %d works, leaning %d\n", int(c.house(2).wings.size()), works, c.house(2).sway[1]);
  CHECK(!c.house(2).wings.empty() && works > 0 && c.house(2).sway[1] > 0 && c.apart(kPlayer, 2) > 0 && c.house().sway[1] == 0);
}
// ------------------------------------------------------------------ what the people want
static int askingFor(Campaign& c, const std::vector<int>& at, int need) { for (int i : at) if (c.ask(i) == need) return i; return -1; }
TEST(every_need_can_be_met_by_somebody_for_everybody) {
  for (auto& r : maps()) {
    CHECK(int(r.needs.size()) == kNeeds);
    for (int n = 0; n < kNeeds; n++) CHECK(std::any_of(r.works.begin(), r.works.end(), [&](const Work& w) { return w.path == Path::None && w.study.empty() && w.gives[n] >= 3; }));
  }
}
TEST(people_ask_and_the_right_building_settles_it) {
  for (int need = 0; need < kNeeds; need++) {
    int at = -1;
    for (uint32_t seed = 1; seed < 40 && at < 0; seed++) {
      Campaign c = begun(seed);
      if ((at = askingFor(c, give(c, 8), need)) < 0) continue;
      CHECK(!c.plea(at).empty());
      const Work* fit = nullptr;
      const Work* not_it = nullptr;
      for (auto& w : c.rules.works) if (w.path == Path::None) { if (c.answers(w, at)) fit = &w; else not_it = &w; }
      CHECK(fit && not_it);
      Campaign other = c;
      stands(c, at, fit->id.c_str()); stands(other, at, not_it->id.c_str());
      CHECK(c.ask(at) != need && other.ask(at) == need);
    }
    CHECK(at >= 0);
  }
}
TEST(nobody_listening_has_a_price) {
  Campaign c = begun();
  const auto at = give(c, 8);
  int asks = -1, fine = -1;
  for (int i : at) (c.ask(i) >= 0 ? asks : fine) = i;
  CHECK(asks >= 0);
  const int a = c.ask(asks), people = c.s.districts[size_t(asks)].people;
  const float pays = c.wear(asks);
  pass(c, kPatience + 4);
  const DistrictState& d = c.s.districts[size_t(asks)];
  CHECK(d.waited > kPatience);
  CHECK(c.rules.needs[size_t(a)].income == 0 || c.wear(asks) < pays);
  CHECK(c.rules.needs[size_t(a)].people == 0 || d.people < people);
}
TEST(buildings_reach_next_door_both_ways) {
  Campaign c = begun();
  const int a = give(c, 1)[0];
  const int b = c.rules.links[size_t(a)][0];
  c.s.districts[size_t(b)].owner = kPlayer;
  const int power = c.gets(b, 1), health = c.gets(b, 2), homes = c.gets(a, 0);
  c.s.districts[size_t(a)].lots = {"power_station", "technoprison"};
  CHECK(c.gets(b, 1) == power + 2 && c.gets(b, 2) == health - 1 && c.gets(a, 0) == homes - 2);
  c.s.districts[size_t(b)].owner = 2;   // not for the other side
  CHECK(c.gets(b, 1) == power && c.upkeep(kPlayer) > 0);
}
TEST(lots_survive_saving_and_a_battle_makes_one) {
  Campaign c = begun();
  const int at = give(c, 1)[0];
  DistrictState& d = c.s.districts[size_t(at)];
  d.lots = {"homes", ""}; d.people = 71; d.waited = 3;
  c.clearLot(at, 17);
  CHECK(d.lots.size() == 3 && c.freeLot(at) == 1);
  Campaign back(maps()[0]);
  std::vector<std::string> errors;
  CHECK(loadCampaign(maps()[0], parseData(saveCampaign(c.s, c.rules), "save", errors), back));
  const DistrictState& e = back.s.districts[size_t(at)];
  CHECK(e.lots == d.lots && e.ground == d.ground && e.people == 71 && e.waited == 3);
  CHECK(briefRebuild(back, at).fight.lots.size() == 3 && briefRebuild(back, at).fight.lots[2].building == 17);
  CHECK(c.tearDown(at, 0) && c.freeLot(at) == 0);
}
