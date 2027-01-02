// The campaign: its data fits together, the same seed gives the same nights, a save goes on as if nothing
// had happened, and its battles can be won, lost and counted.
#include <set>
#include "beast/beast.h"
#include "campaign/brief.h"
#include "creator/saves.h"
#include "game_fixture.h"

static const std::vector<CampaignRules>& scales() {
  static const std::vector<CampaignRules> r = [] { std::vector<std::string> e; auto r = readCampaigns(kData, e); for (auto& x : e) std::printf("  %s\n", x.c_str()); CHECK(e.empty()); return r; }();
  return r;
}
static CampaignRules cast(const CampaignRules& r, uint32_t seed = 3, int rivals = 4) { std::vector<std::string> e; auto c = castRules(r, seed, rivals, e); for (auto& x : e) std::printf("  %s\n", x.c_str()); CHECK(e.empty()); return c; }
static const CampaignRules& city() { return scales()[0]; }
static std::vector<HeroState> four() {
  std::vector<HeroState> t;
  for (const char* id : {"skylance", "big_monday", "quickstep", "madame_static"}) { HeroState h; h.unit = id; h.quick = id[0] == 's' || id[0] == 'q'; t.push_back(h); }
  return t;
}
static Campaign started(uint32_t seed = 3, int rivals = 4, int daring = 1, const CampaignRules& rules = city()) { Campaign c(rules); c.begin(seed, rivals, daring, four()); return c; }
static bool over(const Campaign& c) { return c.s.phase == Phase::Won || c.s.phase == Phase::Lost; }
static void night(Campaign& c) { for (auto& h : c.s.heroes) h.level = 1 + std::min(8, c.s.night / 3); planNight(c); c.endNight(); while (c.s.phase == Phase::Battle) c.settle(); }
static std::string now(const Campaign& c) { return saveCampaign(c.s, c.rules); }
static bool reload(Campaign& c, const std::string& text) { std::vector<std::string> e; return loadCampaign(c.rules, parseData(text, "save", e), c); }

TEST(campaign_data_fits_together) {
  CHECK(scales().size() == 3 && city().id == "city" && city().districts.size() == 19);
  std::vector<std::string> e;
  std::vector<std::string> beasts;
  for (auto& b : readBeasts(loadData(std::string(kData) + "beasts.txt", e), e)) beasts.push_back("beast:" + b.id);
  for (auto& scale : scales()) for (uint32_t seed = 1; seed <= 12; seed++) {
    const CampaignRules r = cast(scale, seed, 2 + int(seed % 4));
    Defs d = defs();
    CHECK(enlist(d, r, e) && e.empty());
    auto known = [&](const std::string& u) { return d.find(u) || std::find(beasts.begin(), beasts.end(), u) != beasts.end(); };
    CHECK(r.factions[0].id == "watch" && r.threats.size() == size_t(r.finale) && r.chainsIn.size() == size_t(r.chains));
    int marks = 0;
    for (size_t i = 0; i < r.districts.size(); i++) {
      marks += !r.districts[i].landmark.empty();
      for (int n : r.links[i]) CHECK(std::find(r.links[size_t(n)].begin(), r.links[size_t(n)].end(), int(i)) != r.links[size_t(n)].end());
    }
    CHECK(marks > r.landmarksToWin);
    std::vector<int> met{0};
    for (size_t k = 0; k < met.size(); k++) for (int n : r.links[size_t(met[k])]) if (std::find(met.begin(), met.end(), n) == met.end()) met.push_back(n);
    CHECK(met.size() == r.districts.size());
    for (auto& f : r.factions) CHECK(f.hidden || r.district(f.home) >= 0);
    for (auto& t : r.threats) { if (!known(t.unit)) { std::printf("  %s: no unit %s\n", t.id.c_str(), t.unit.c_str()); CHECK(false); } }
    for (auto& t : r.troops) for (auto& u : t.units) if (!known(u)) { std::printf("  %s: no unit %s\n", t.id.c_str(), u.c_str()); CHECK(false); }
  }
}
TEST(bigger_campaigns_are_harder_and_have_bigger_threats) {
  int before = 1000;
  for (size_t i = 0; i < scales().size(); i++) {
    const auto& r = scales()[i];
    int won = 0;
    for (uint32_t seed = 1; seed <= 24; seed++) { Campaign c = started(seed, 4, 1, r); while (c.s.night < 60 && !over(c)) night(c); won += c.s.phase == Phase::Won; }
    if (won > before) std::printf("  %s: won %d, the smaller one %d\n", r.id.c_str(), won, before);
    CHECK(won > 0 && won <= before);
    if (i) { const auto& less = scales()[i - 1]; CHECK(r.grade > less.grade && r.landmarksToWin > less.landmarksToWin && r.chains >= less.chains); }
    before = won;
  }
  CHECK(scales().back().finale && scales().back().chains == 2 && !city().finale);
}
// Nobody skips a step: gangs, lieutenant, mastermind, and only then what comes last.
TEST(the_ladder_is_climbed_one_step_at_a_time) {
  int turned = 0, won = 0;
  for (uint32_t seed = 1; seed <= 12; seed++) {
    Campaign c = started(seed, 4, 0, scales().back());
    std::vector<int> stage(c.s.chains.size(), 0);
    while (c.s.night < 150 && !over(c)) {
      night(c);
      bool all = true;
      for (size_t k = 0; k < stage.size(); k++) {
        const int now = c.s.chains[k].stage;
        CHECK(now >= stage[k] && now <= stage[k] + 1);
        stage[k] = now;
        all = all && now == ChainState::Broken;
        turned += c.s.chains[k].turned;
      }
      CHECK(all || c.s.threats[0].stage == ThreatState::Asleep);
    }
    won += c.s.phase == Phase::Won;
    // A comic: numbered from one, each with a cover line, and a last issue.
    for (size_t i = 0; i < c.s.issues.size(); i++) {
      auto& x = c.s.issues[i];
      CHECK(x.number == int(i) + 1 && !x.what.title.empty() && !x.what.text.empty());
      for (auto& t : x.what.text) { if (t.find_first_of("{}<>") != std::string::npos) std::printf("  a gap left in: %s\n", t.c_str()); CHECK(t.find_first_of("{}<>") == std::string::npos); }
    }
    CHECK(c.s.phase != Phase::Won || c.s.issues.size() > 8);
  }
  CHECK(turned > 0 && won >= 11);   // one in forty is lost, whoever plays it
}
TEST(every_campaign_has_villains_of_its_own) {
  std::set<std::string> plots, bosses, lieutenants;
  for (uint32_t seed = 1; seed <= 20; seed++) {
    const CampaignRules r = cast(city(), seed);
    const Chain& k = r.chainsIn[0];
    plots.insert(k.plot); bosses.insert(r.villain(k.mastermind)->name); lieutenants.insert(r.villain(k.lieutenant)->name);
    CHECK(!k.gangs.empty() && saveCampaign(started(seed).s, started(seed).rules) == saveCampaign(started(seed).s, started(seed).rules));
  }
  std::printf("  of 20: %zu plots, %zu masterminds, %zu lieutenants\n", plots.size(), bosses.size(), lieutenants.size());
  CHECK(plots.size() >= 5 && bosses.size() >= 15 && lieutenants.size() >= 12);
}
// Whoever only ever sits at home still gets the whole story, on their own doorstep.
TEST(villains_left_alone_come_to_the_player) {
  // Somebody who never does anything can lose the city first; nobody may be left sitting there for ever.
  int visits = 0;
  for (uint32_t seed = 1; seed <= 12; seed++) {
    Campaign c = started(seed, 3, 0);
    c.s.chains[0].clues = 99;
    bool came = false;
    for (int i = 0; i < 40 && !came && !over(c); i++) {
      for (auto& d : c.s.districts) if (d.owner == kPlayer) { d.squads.assign(8, "officers"); d.unrest = 0; }
      c.endNight(); while (c.s.phase == Phase::Battle) c.settle();
      const int home = c.homeOf(kPlayer);
      for (auto& a : c.s.pending) for (auto& q : a.squads) if (const Troop* t = c.rules.troop(q); t && !t->villain.empty()) { CHECK(a.to == home); came = true; }
    }
    CHECK(came || over(c));
    visits += came;
  }
  CHECK(visits >= 8);
}
TEST(a_tyrant_faces_the_people_last) {
  Campaign c = started(5);
  c.house().path = "rule";
  for (auto& x : c.s.chains) x.stage = ChainState::Broken;
  for (auto& f : c.s.factions) if (&f != &c.s.factions[0]) { f.in = false; f.chain = -1; }
  c.endNight(); while (c.s.phase == Phase::Battle) c.settle();
  CHECK(c.s.phase == Phase::Orders && c.s.pending.size() == 1 && c.s.pending[0].to == c.homeOf(kPlayer));
  c.s.districts[size_t(c.homeOf(kPlayer))].squads.assign(8, "officers");
  c.endNight(); while (c.s.phase == Phase::Battle) c.settle();
  CHECK(c.s.phase == Phase::Won);
}
TEST(a_campaign_gets_by_without_heroes) {
  for (auto& r : scales()) { Campaign c(r); c.begin(4, 4, 1, {}); for (int i = 0; i < 25 && !over(c); i++) night(c); CHECK(c.s.night > 2 && !c.s.issues.empty()); CHECK(reload(c, now(c))); }
}
TEST(a_team_goes_on_to_the_next_scale) {
  Campaign c = started();
  c.rules = scales()[1];
  c.begin(9, 4, 1, four(), 20);
  Campaign d = started(9, 4, 1, scales()[1]);
  CHECK(c.s.districts.size() == scales()[1].districts.size() && c.s.heroes.size() == 4 && c.s.factions[0].sparks == d.s.factions[0].sparks + 20);
  Campaign other(city());
  CHECK(!reload(other, now(c)));   // a save belongs to its own scale
}
TEST(campaigns_repeat_and_reach_an_end) {
  for (auto& rules : scales()) for (int daring = 0; daring < 3; daring++) for (uint32_t seed = 1; seed <= 8; seed++) {
    Campaign a = started(seed, 3 + daring, daring, rules), b = started(seed, 3 + daring, daring, rules);
    while (a.s.night < 300 && !over(a)) {
      night(a); night(b);
      for (auto& d : a.s.districts) CHECK(d.squads.size() <= size_t(kMostSquads) && d.unrest >= 0 && d.unrest <= 100 && d.influence >= 0 && d.influence <= kMostInfluence && d.fort <= kMostFort);
      for (auto& h : a.s.heroes) CHECK(h.at >= 0 && h.at < int(a.s.districts.size()) && h.away >= 0);
      for (auto& f : a.s.factions) CHECK(f.funds >= 0 && f.sparks >= 0);
    }
    if (!over(a)) std::printf("  %s, seed %u, mood %d: still going on night %d\n", rules.id.c_str(), seed, daring, a.s.night);
    CHECK(over(a) && !a.s.ending.empty());
    CHECK(now(a) == now(b));
  }
}
TEST(a_saved_campaign_goes_on_as_if_nothing_had_happened) {
  for (auto& rules : scales()) for (uint32_t seed : {5u, 900001u, 4000000007u}) {
    Campaign a = started(seed, 4, 1, rules);
    a.s.heroes[0].unit = "hero:my_own";
    for (int i = 0; i < 14 && !over(a); i++) {
      Campaign b(rules);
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
  const CampaignRules& rules = scales().back();
  Campaign a = started(8, 4, 1, rules);
  for (int i = 0; i < 8; i++) night(a);
  const std::string good = now(a);
  Rng r(4);
  for (int i = 0; i < 400; i++) {
    std::string bad = good;
    for (int k = 0; k < 1 + i % 6; k++) { const size_t at = size_t(r.range(0, int(bad.size()) - 1)); if (i % 3 == 0) bad.erase(at, size_t(r.range(1, 60))); else bad[at] = char(i % 3 == 1 ? r.range(48, 57) : r.range(32, 126)); }
    Campaign b(rules);
    if (!reload(b, bad)) continue;
    for (int n = 0; n < 2 && !over(b); n++) night(b);
  }
  Campaign c(city());
  CHECK(!reload(c, "") && !reload(c, "[campaign long_night]\n"));
}
// Campaigns of before the villains had a ladder have a different cast, so they are turned down and kept.
TEST(a_campaign_from_before_the_ladder_is_turned_down) {
  Campaign a = started(12);
  for (int i = 0; i < 4; i++) night(a);
  std::string old = now(a);
  for (size_t i; (i = old.find("[ladder")) != std::string::npos || (i = old.find("[made_")) != std::string::npos;) { const size_t j = old.find("\n[", i + 1); old.erase(i, j == std::string::npos ? old.size() - i : j + 1 - i); }
  Campaign b(city());
  CHECK(!reload(b, old));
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
TEST(landmarks_draw_the_mastermind_out_and_no_district_loses) {
  Campaign c = started();
  for (auto& d : c.s.districts) if (d.owner == kPlayer) d.owner = d.believer = kNobody;
  for (size_t i = 0, n = 0; i < c.s.districts.size(); i++) if (!city().districts[i].landmark.empty() && n++ < 6) { c.s.districts[i].owner = c.s.districts[i].believer = kPlayer; c.s.districts[i].influence = 1; c.s.districts[i].squads.assign(8, "dock_crew"); }
  CHECK(c.landmarks(kPlayer) == 0);   // they have to believe in you first
  for (auto& d : c.s.districts) if (d.owner == kPlayer) d.influence = 6;
  CHECK(c.landmarks(kPlayer) == city().landmarksToWin);
  c.s.chains[0].stage = ChainState::Gap; c.s.chains[0].since = -1;
  c.endNight(); while (c.s.phase == Phase::Battle) c.settle();
  CHECK(c.s.chains[0].stage == ChainState::Mastermind);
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
TEST(a_wounded_giant_starts_wounded) {
  Skirmish s = small(true);
  s.theirs.clear(); s.brute = "old_brine_woken"; s.bruteName = "Old Brine"; s.bruteHealth = .4f;
  auto g = newGame(11);
  g->startSkirmish(s);
  const float k = g->skirmishResult().brute;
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

TEST(a_people_shows_where_it_lives_and_what_it_took) {
  Campaign c = started();
  const auto at = [&](const char* d, const char* owner) { const int i = city().district(d); c.s.districts[size_t(i)].owner = owner ? c.rules.faction(owner) : kNobody; c.s.battle = {}; c.s.battle.at = i; return brief(c).map; };
  c.rules.cast = {"thicket", "choir", "syndicate"};
  CHECK(at("hartwood", "thicket").habitat == "jungle" && at("hartwood", "thicket").home);
  CHECK(at("hartwood", "watch").habitat == "jungle" && at("hartwood", "choir").habitat == "jungle");   // theirs for good
  CHECK(at("downtown", "thicket").habitat == "jungle" && !at("downtown", "thicket").home);
  CHECK(at("downtown", "syndicate").habitat.empty() && at("downtown", "watch").habitat.empty() && at("downtown", nullptr).habitat.empty());
  c.rules.cast = {"choir", "syndicate"};   // not in this campaign, so the park is only a park
  CHECK(at("hartwood", nullptr).habitat.empty());
  // Whatever the campaigns name has to exist.
  std::vector<std::string> e;
  const Defs d = loadDefs(kData, e);
  for (auto& r : scales()) { for (auto& f : r.factions) CHECK(f.habitat.empty() || d.habitats.count(f.habitat)); for (auto& x : r.districts) CHECK(x.habitat.empty() || d.habitats.count(x.habitat)); }
}
TEST(skirmishes_can_be_won_in_any_habitat) {
  for (const char* id : {"jungle", "hive", "machine", "reef", "grave"}) for (bool home : {true, false}) {
    Skirmish s = small(false);
    s.place = home ? 4 : 7;
    auto g = newGame(11, {Biome::City, false, id, home});
    g->startSkirmish(s);
    float next = 0;
    while (g->time < 200 && g->outcome == Outcome::Playing) { autoplay(*g, next); g->tick(); g->takeFx(); }
    if (g->outcome != Outcome::Won) std::printf("  %s %s: %d after %.0f s\n", id, home ? "home" : "held", int(g->outcome), double(g->time));
    CHECK(g->outcome == Outcome::Won);
  }
}

TEST(a_save_slot_takes_the_campaign_along) {
  const auto folder = std::filesystem::temp_directory_path() / "neo_slot_test";
  std::filesystem::remove_all(folder);
  Client client;
  SaveManager saves(folder);
  Campaign c = started(5, 4, 1, scales()[1]);
  for (int i = 0; i < 4; i++) night(c);
  client.record.careers["skylance"].xp = 321;
  saves.campaign.text = [&] { return now(c); };
  saves.campaign.title = [] { return std::string("The Long Coast, night 5"); };
  saves.campaign.restore = [&](const std::vector<DataBlock>& d) { return loadCampaign(c.rules, d, c); };
  std::string id, copy, error;
  CHECK(saves.saveNew("Before the storm", client, {"skylance"}, id, error));
  const std::string then = now(c);
  for (int i = 0; i < 3; i++) night(c);
  client.record.careers["skylance"].xp = 999;
  CHECK(now(c) != then);
  // Copying and renaming go line by line, so they must leave the campaign alone.
  CHECK(saves.duplicate(id, copy, error) && saves.rename(copy, "Another name", error));
  std::vector<std::string> team;
  SaveSlot slot;
  CHECK(saves.load(copy, client, team, slot, error));
  CHECK(slot.campaignBack == SaveSlot::Campaign::Restored && slot.name == "Another name" && slot.campaign == "The Long Coast, night 5");
  CHECK(now(c) == then && client.record.careers["skylance"].xp == 321 && team == std::vector<std::string>{"skylance"});
  // One this version cannot read, and one with none in it, leave the campaign as it is.
  c.rules = scales()[0];
  c.begin(7, 3, 0, four());
  const std::string other = now(c);
  CHECK(saves.load(id, client, team, slot, error) && slot.campaignBack == SaveSlot::Campaign::Unreadable && now(c) == other);
  saves.campaign.text = nullptr;
  CHECK(saves.saveNew("No map", client, {}, id, error) && saves.load(id, client, team, slot, error));
  CHECK(slot.campaignBack == SaveSlot::Campaign::None && slot.campaign.empty() && now(c) == other);
  std::filesystem::remove_all(folder);
}
