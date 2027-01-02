// The campaign: its data fits together, the same seed gives the same nights, a save goes on as if nothing
// had happened, and its battles can be won, lost and counted.
#include "campaign/brief.h"
#include "game_fixture.h"

static const CampaignRules& city() {
  static const CampaignRules r = [] { std::vector<std::string> e; auto r = readCampaign(loadData(kData + "campaign.txt", e), e); for (auto& x : e) std::printf("  %s\n", x.c_str()); CHECK(e.empty()); return r; }();
  return r;
}
static std::vector<HeroState> four() {
  std::vector<HeroState> t;
  for (const char* id : {"skylance", "big_monday", "quickstep", "madame_static"}) { HeroState h; h.unit = id; h.quick = id[0] == 's' || id[0] == 'q'; t.push_back(h); }
  return t;
}
static Campaign started(uint32_t seed = 3, int rivals = 4, int daring = 1) { Campaign c(city()); c.begin(seed, rivals, daring, four()); return c; }
static bool over(const Campaign& c) { return c.s.phase == Phase::Won || c.s.phase == Phase::Lost; }
static void night(Campaign& c) { for (auto& h : c.s.heroes) h.level = 1 + std::min(8, c.s.night / 3); planNight(c); c.endNight(); while (c.s.phase == Phase::Battle) c.settle(); }
static std::string now(const Campaign& c) { return saveCampaign(c.s, c.rules); }
static bool reload(Campaign& c, const std::string& text) { std::vector<std::string> e; return loadCampaign(c.rules, parseData(text, "save", e), c.s); }

TEST(campaign_data_fits_together) {
  const auto& r = city();
  CHECK(r.factions.size() == 6 && r.districts.size() == 19 && r.factions[0].id == "watch");
  int marks = 0;
  for (size_t i = 0; i < r.districts.size(); i++) {
    marks += !r.districts[i].landmark.empty();
    for (int n : r.links[i]) CHECK(std::find(r.links[size_t(n)].begin(), r.links[size_t(n)].end(), int(i)) != r.links[size_t(n)].end());
  }
  CHECK(marks > r.landmarksToWin);
  std::vector<int> met{0};
  for (size_t k = 0; k < met.size(); k++) for (int n : r.links[size_t(met[k])]) if (std::find(met.begin(), met.end(), n) == met.end()) met.push_back(n);
  CHECK(met.size() == r.districts.size());
  for (auto& t : r.troops) for (auto& u : t.units) if (u.rfind("beast:", 0) != 0 && !defs().find(u)) { std::printf("  %s: no unit %s\n", t.id.c_str(), u.c_str()); CHECK(false); }
}
TEST(campaigns_repeat_and_reach_an_end) {
  for (int daring = 0; daring < 3; daring++) for (uint32_t seed = 1; seed <= 15; seed++) {
    Campaign a = started(seed, 3 + daring, daring), b = started(seed, 3 + daring, daring);
    while (a.s.night < 300 && !over(a)) {
      night(a); night(b);
      for (auto& d : a.s.districts) CHECK(d.squads.size() <= size_t(kMostSquads) && d.unrest >= 0 && d.unrest <= 100 && d.influence >= 0 && d.influence <= kMostInfluence && d.fort <= kMostFort);
      for (auto& h : a.s.heroes) CHECK(h.at >= 0 && h.at < int(a.s.districts.size()) && h.away >= 0);
      for (auto& f : a.s.factions) CHECK(f.funds >= 0 && f.sparks >= 0);
    }
    if (!over(a)) std::printf("  seed %u, mood %d: still going on night %d\n", seed, daring, a.s.night);
    CHECK(over(a) && !a.s.ending.empty());
    CHECK(now(a) == now(b));
  }
}
TEST(a_saved_campaign_goes_on_as_if_nothing_had_happened) {
  for (uint32_t seed : {5u, 900001u, 4000000007u}) {
    Campaign a = started(seed);
    a.s.heroes[0].unit = "hero:my_own";
    for (int i = 0; i < 6 && !over(a); i++) {
      Campaign b(city());
      CHECK(reload(b, now(a)) && now(b) == now(a));
      // Also in the middle of a night, with a battle waiting.
      planNight(a); planNight(b);
      a.endNight(); b.endNight();
      while (a.s.phase == Phase::Battle) { CHECK(reload(b, now(a)) && b.s.phase == Phase::Battle && b.s.battle.theirs == a.s.battle.theirs); a.settle(); b.settle(); }
      CHECK(now(a) == now(b));
    }
  }
}
TEST(a_damaged_campaign_is_turned_down_or_harmless) {
  Campaign a = started(8);
  for (int i = 0; i < 5; i++) night(a);
  const std::string good = now(a);
  Rng r(4);
  for (int i = 0; i < 400; i++) {
    std::string bad = good;
    for (int k = 0; k < 1 + i % 6; k++) { const size_t at = size_t(r.range(0, int(bad.size()) - 1)); if (i % 3 == 0) bad.erase(at, size_t(r.range(1, 60))); else bad[at] = char(i % 3 == 1 ? r.range(48, 57) : r.range(32, 126)); }
    Campaign b(city());
    if (!reload(b, bad)) continue;
    for (int n = 0; n < 2 && !over(b); n++) night(b);
  }
  Campaign c(city());
  CHECK(!reload(c, "") && !reload(c, "[campaign long_night]\n"));
}
TEST(heroes_go_through_their_own_districts_or_next_door) {
  Campaign c = started();
  const int home = city().district("watch_house"), next = city().district("harbor"), two = city().district("breakwater"), far = city().district("coldwater");
  CHECK(c.s.heroes[1].at == home && c.setTask(1, Task::Move, next) && !c.setTask(1, Task::Move, two) && !c.setTask(0, Task::Move, far));
  CHECK(c.setTask(0, Task::Move, two));   // the quick go two
  c.s.districts[size_t(next)].owner = c.s.districts[size_t(two)].owner = kPlayer;
  CHECK(c.setTask(1, Task::Move, two));   // by your own districts there is no end to it
}
TEST(nobody_home_means_no_fight) {
  Campaign c = started();
  const int to = city().district("harbor");
  c.s.districts[size_t(to)].squads.clear();
  for (int h = 0; h < 4; h++) c.setTask(h, Task::Move, to);
  c.endNight();
  CHECK(c.s.districts[size_t(to)].owner == kPlayer && c.s.heroes[2].at == to);
}
TEST(money_projects_and_truces) {
  Campaign c = started();
  const int home = city().district("watch_house");
  const float before = c.s.factions[0].funds;
  CHECK(c.hire("watch_patrol", home) && c.s.factions[0].funds == before - 10);
  CHECK(!c.hire("officers", home) && !c.hire("shakedown", home) && !c.hire("watch_patrol", city().district("harbor")));
  CHECK(c.study("good_neighbors") && !c.study("city_contract"));
  c.s.work = 100;
  c.endNight(); while (c.s.phase == Phase::Battle) c.settle();
  CHECK(c.has("calm") == 4);
  c.s.happening.clear();
  c.s.factions[0].funds = 500; c.s.factions[0].sparks = 50;
  CHECK(c.hire("officers", home));
  int f = 1;
  while (!c.s.factions[size_t(f)].in) f++;
  CHECK(c.makeTruce(f) && !c.makeTruce(f) && c.s.factions[size_t(f)].truce > 0);
  CHECK(c.operate("overnight_walls", home) == false && c.operate("broadcast", home) && !c.operate("broadcast", home));
  const size_t n = c.s.heroes.size();
  HeroState h; h.unit = "guywire";
  CHECK(c.recruit(h) && !c.recruit(h) && c.s.heroes.size() == n + 1);
}
TEST(seven_landmarks_win_and_no_district_loses) {
  Campaign c = started();
  for (size_t i = 0, n = 0; i < c.s.districts.size(); i++) if (!city().districts[i].landmark.empty() && n++ < 9) { c.s.districts[i].owner = c.s.districts[i].believer = kPlayer; c.s.districts[i].influence = 1; c.s.districts[i].squads.assign(8, "dock_crew"); }
  CHECK(c.landmarks(kPlayer) == 0);   // they have to believe in you first
  for (auto& d : c.s.districts) if (d.owner == kPlayer) d.influence = 6;
  c.endNight(); while (c.s.phase == Phase::Battle) c.settle();
  CHECK(c.s.phase == Phase::Won);
  Campaign d = started();
  for (auto& x : d.s.districts) if (x.owner == kPlayer) { x.owner = kNobody; }
  d.endNight(); while (d.s.phase == Phase::Battle) d.settle();
  CHECK(d.s.phase == Phase::Lost);
}

static Skirmish small(bool defending) {
  Skirmish s;
  s.title = "TEST"; s.objective = "Win"; s.won = "Won"; s.lost = "Lost"; s.defending = defending;
  s.heroes = {"skylance", "big_monday", "quickstep", "madame_static"};
  s.ours = {{"Patrol", {"watch_member", "watch_member", "watch_member", "watch_member"}}};
  s.theirs = {{"Shakedown", {"thug", "thug", "gunner", "thug"}}, {"Security", {"strake_contractor", "strake_contractor", "strake_cryo"}}};
  return s;
}
TEST(skirmishes_can_be_won_both_ways) {
  for (bool defending : {false, true}) for (int place : {0, 9}) {
    Skirmish s = small(defending);
    s.place = place;
    auto g = newGame(11);
    g->startSkirmish(s);
    CHECK(g->inSkirmish() && g->skirmishResult().theirsLeft == std::vector<bool>({true, true}));
    float next = 0;
    while (g->time < 200 && g->outcome == Outcome::Playing) { autoplay(*g, next); g->tick(); g->takeFx(); }
    const auto r = g->skirmishResult();
    CHECK(g->outcome == Outcome::Won && r.won && r.theirsLeft == std::vector<bool>({false, false}) && r.oursLeft.size() == 1 && r.heroDown.size() == 4);
  }
}
TEST(a_lost_skirmish_says_who_is_left) {
  Skirmish s = small(false);
  s.ours.clear();
  auto g = newGame(11);
  g->startSkirmish(s);
  for (auto& u : g->units) if (u.team == Team::Heroes && !u.minion) g->rules->worldDamage(u.combat, -1, 1e6f);
  run(*g, 1);
  const auto r = g->skirmishResult();
  CHECK(g->outcome == Outcome::Lost && !r.won && r.theirsLeft == std::vector<bool>({true, true}) && r.heroDown == std::vector<bool>({true, true, true, true}));
}
TEST(a_wounded_kaiju_starts_wounded) {
  Skirmish s = small(true);
  s.theirs.clear(); s.kaiju = .4f;
  auto g = newGame(11);
  g->startSkirmish(s);
  const float k = g->skirmishResult().kaiju;
  if (k < .3f || k > .5f) std::printf("  starts at %.2f\n", double(k));
  CHECK(k > .3f && k < .5f);
}
TEST(a_battle_on_the_map_becomes_one_on_the_ground) {
  Campaign c = started();
  const int to = city().district("downtown");
  for (int h = 0; h < 4; h++) c.setTask(h, Task::Move, to);
  c.endNight();
  CHECK(c.s.phase == Phase::Battle && c.s.battle.at == to);
  const Briefing b = brief(c), again = brief(c);
  CHECK(b.fight.heroes.size() == 4 && b.fight.theirs.size() == c.s.battle.theirs.size() && !b.fight.defending && b.map.biome == Biome::City && b.seed == again.seed);
  SkirmishResult r;
  r.won = true; r.theirsLeft.assign(b.fight.theirs.size(), false); r.heroDown = {false, true, false, false};
  c.finish(debrief(r));
  while (c.s.phase == Phase::Battle) c.settle();
  CHECK(c.s.won >= 1 && c.s.heroes[1].away >= 0);
  CHECK(std::any_of(c.s.news.begin(), c.s.news.end(), [](auto& n) { return n.text.find("You took Downtown") == 0; }));
}
