// Squads, their equipment and the workers: on the map, in a battle, and through a campaign without heroes.
#include "campaign/brief.h"
#include "game_fixture.h"

static const CampaignRules& rulesNow() {
  static const std::vector<CampaignRules> r = [] { std::vector<std::string> e; auto r = readCampaigns(kData, e); for (auto& x : e) std::printf("  %s\n", x.c_str()); CHECK(e.empty()); return r; }();
  return r[0];
}
static Campaign army(uint32_t seed = 3, int daring = 1) { Campaign c(rulesNow()); c.begin(seed, 4, daring, {}, 0, "army"); return c; }
static std::string written(const Campaign& c) { return saveCampaign(c.s, c.rules); }

TEST(every_kit_makes_a_squad_that_can_fight) {
  const CampaignRules& r = rulesNow();
  CHECK(!r.kits.empty() && r.way("army"));
  for (auto& t : r.troops) for (auto& k : r.kits) {
    const int f = r.faction(t.faction);
    if (!r.fits(k, t.id, f)) continue;
    const Troop* with = r.troop(r.withKit(t.id, k));
    CHECK(with && with->strength > t.strength && with->name != t.name);
    for (auto& u : with->units) if (!defs().find(u) && u.find("beast:") != 0) { std::printf("  %s: no unit %s\n", with->id.c_str(), u.c_str()); CHECK(false); }
  }
  // One of each slot, always written in the same order; a new one takes the place of the old.
  const std::string both = r.withKit(r.withKit("watch_patrol", *r.kit("truck")), *r.kit("rifles"));
  CHECK(both == "watch_patrol+rifles+truck" && r.withKit(both, *r.kit("nets")) == "watch_patrol+nets+truck");
  CHECK(!r.troop("watch_patrol+nonsense") && !r.troop("+rifles") && !r.troop("watch_patrol+truck+rifles") && !r.troop("watch_patrol+"));
  CHECK(!r.fits(*r.kit("tank"), "armor_section", kPlayer) && !r.fits(*r.kit("rifles"), "shakedown", r.faction("syndicate")));
}
TEST(every_faction_has_workers_and_arms_its_squads) {
  Campaign c = army(5, 2);
  for (size_t i = 0; i < c.s.districts.size(); i++) if (c.s.districts[i].owner >= 0) CHECK(c.s.districts[i].crews > 0);
  int armed = 0, crews = 0;
  for (uint32_t seed = 1; seed < 8; seed++) { Campaign d = army(seed, 0); for (int n = 0; n < 16 && d.s.phase == Phase::Orders; n++) { planNight(d); d.endNight(); while (d.s.phase == Phase::Battle) d.settle(); }
    for (auto& x : d.s.districts) if (x.owner > kPlayer) { crews += x.crews; for (auto& q : x.squads) armed += q.find('+') != std::string::npos; } }
  if (armed <= 3 || crews <= 3) std::printf("  %d armed, %d crews\n", armed, crews);
  CHECK(armed > 3 && crews > 3);
}
TEST(squads_march_without_a_hero) {
  Campaign c = army();
  const int home = c.homeOf(kPlayer), next = rulesNow().links[size_t(home)][0];
  CHECK(c.s.heroes.empty() && c.s.districts[size_t(home)].squads.size() == 6);
  int far = -1;
  const auto can = c.marchReach(home, false);
  for (size_t i = 0; i < c.s.districts.size(); i++) if (int(i) != home && std::find(can.begin(), can.end(), int(i)) == can.end()) far = int(i);
  CHECK(!c.march(home, {0}, far) && !c.march(next, {0}, home) && !c.march(home, {99}, next) && !c.march(home, {}, next));
  CHECK(c.march(home, {0, 1, 2}, next) && c.bound(home) == std::vector<int>({next, next, next, -1, -1, -1}));
  CHECK(c.dismiss(home, 1) && c.bound(home) == std::vector<int>({next, next, -1, -1, -1}));
  CHECK(c.march(home, {0}, home) && c.bound(home)[0] == next);   // of two alike it does not matter which one stays
  CHECK(std::count(c.s.marches[0].squads.begin(), c.s.marches[0].squads.end(), "field_agents") == 1);
  // A save in between keeps them on their way.
  Campaign b(rulesNow());
  std::vector<std::string> e;
  CHECK(loadCampaign(rulesNow(), parseData(written(c), "save", e), b) && written(b) == written(c) && b.s.marches.size() == 1);
  c.s.districts[size_t(next)].squads = {"looters"};
  c.endNight();
  CHECK(c.s.phase == Phase::Battle && c.s.battle.heroes.empty() && c.s.battle.ours.size() == 1 && c.s.battle.at == next);   // it waits for the player all the same
}
TEST(equipment_and_workers_cost_and_need_things) {
  Campaign c = army();
  const int home = c.homeOf(kPlayer);
  DistrictState& d = c.s.districts[size_t(home)];
  d.unrest = 0;
  c.s.factions[0].funds = 200;
  const CampaignRules& r = rulesNow();
  CHECK(!c.giveKit("tank", home, 0) && !c.giveKit("elite", home, 0) && c.giveKit("nets", home, 0) && d.squads[0] == "field_agents+nets" && c.s.factions[0].funds < 200);
  c.s.done.push_back("hangar");
  CHECK(c.giveKit("tank", home, 0) && r.troop(d.squads[0])->upkeep == 3);
  const float before = c.income(kPlayer);
  c.setJob(home, Job::Earn);
  while (!c.whyNotCrew(home)) CHECK(c.hireCrew(home));
  CHECK(d.crews == kMostCrews && c.income(kPlayer) > before);
  c.setJob(home, Job::DigIn);
  CHECK(c.income(kPlayer) < before && c.crewWork(home, Job::DigIn) == kMostCrews);
}
TEST(a_campaign_without_heroes_repeats_and_can_go_both_ways) {
  int won = 0, lost = 0;
  for (uint32_t seed = 1; seed <= 24; seed++) {
    Campaign a = army(seed, seed % 2), b = army(seed, seed % 2);
    while (a.s.night < 90 && a.s.phase == Phase::Orders) for (Campaign* c : {&a, &b}) { planNight(*c); c->endNight(); while (c->s.phase == Phase::Battle) c->settle(); }
    CHECK(written(a) == written(b) && a.s.heroes.empty());
    won += a.s.phase == Phase::Won; lost += a.s.phase == Phase::Lost;
  }
  if (won < 6 || !lost) std::printf("  won %d, lost %d of 24\n", won, lost);
  CHECK(won >= 6 && lost > 0);
}

static Skirmish squads(int n, bool defending) {
  Skirmish s;
  s.title = "TEST"; s.objective = "Win"; s.won = "Won"; s.lost = "Lost"; s.defending = defending;
  for (int i = 0; i < n; i++) s.ours.push_back(i == 0 ? Skirmish::Squad{"Armor", {"army_tank", "army_rifle", "army_rifle", "army_rocket"}, 2} : Skirmish::Squad{"Agents", {"army_rifle", "army_rifle", "army_net", "field_medic", "army_rifle"}, 2});
  s.theirs = {{"Shakedown", {"thug", "thug", "gunner", "thug"}}, {"Security", {"strake_contractor", "strake_contractor", "strake_cryo"}}};
  return s;
}
TEST(squads_win_a_battle_with_no_heroes) {
  for (bool defending : {false, true}) {
    auto g = newGame(11);
    g->startSkirmish(squads(4, defending));
    CHECK(g->standing() == 0 && g->squads.size() == 4);
    const Unit& tank = g->units[size_t(g->squads[0].ids[0])];
    CHECK(tank.machine() && tank.team == Team::Heroes && tank.minion && tank.riders.size() == 2);
    float next = 0;
    while (g->time < 240 && g->outcome == Outcome::Playing) { autoplay(*g, next); g->tick(); g->takeFx(); }
    const auto r = g->skirmishResult();
    CHECK(g->outcome == Outcome::Won && r.oursLeft.size() == 4 && std::count(r.oursLeft.begin(), r.oursLeft.end(), true) > 0);
  }
}
TEST(squads_down_the_road_come_when_called) {
  auto g = newGame(11);
  g->startSkirmish(squads(7, false));
  CHECK(!g->squads[4].waiting && g->squads[5].waiting && g->squads[6].waiting && g->squads[5].ids.empty());
  Command c;
  c.type = Command::CallIn; c.order.power = 5;
  g->command(c);
  CHECK(!g->squads[5].waiting && g->squads[5].ids.size() == 5);
  c.order.power = 6;
  g->command(c);
  CHECK(g->squads[6].waiting);   // one at a time
  c.order.power = -1; g->command(c); c.order.power = 99; g->command(c);
  // With everybody down, the last ones come by themselves; when they are down too, it is lost.
  auto fell = [&] { for (auto& q : g->squads) for (UnitId id : q.ids) if (const Unit& u = g->units[size_t(id)]; u.here() && !u.down) g->rules->worldDamage(u.combat, -1, 1e6f); };
  fell(); run(*g, 1);
  CHECK(!g->squads[6].waiting && g->outcome == Outcome::Playing);
  for (int i = 0; i < 4; i++) { fell(); run(*g, 2); }
  CHECK(g->outcome == Outcome::Lost);
}
TEST(anything_can_change_sides) {
  auto g = newGame(11);
  Skirmish s = squads(1, true);
  s.theirs.clear(); s.brute = "old_brine_woken"; s.bruteName = "Old Brine";
  g->startSkirmish(s);
  UnitId giant = -1;
  for (auto& u : g->units) if (u.team == Team::Monsters) giant = u.id;
  const UnitId tank = g->squads[0].ids[0];
  g->changeSides(giant, Team::Heroes);
  CHECK(g->unit(giant)->team == Team::Heroes && g->unit(giant)->minion);
  Command c;
  c.units = {giant}; c.order.pos = g->unit(giant)->pos + Vec3{12, 0, 0};
  const Vec3 from = g->unit(giant)->pos;
  g->command(c);
  run(*g, 3);
  CHECK(distXZ(g->unit(giant)->pos, from) > 2);
  g->changeSides(tank, Team::Villains);
  const Unit& t = g->units[size_t(tank)];
  CHECK(t.team == Team::Villains && !t.minion && g->units[size_t(t.riders[0])].team == Team::Villains);
}
TEST(workers_and_squads_rebuild_without_heroes) {
  Campaign c = army();
  const int at = c.home();
  DistrictState& d = c.s.districts[size_t(at)];
  d.damage = 40; d.crews = 2; c.s.factions[kPlayer].funds = 200;
  CHECK(c.s.heroes.empty() && !c.whyNotRebuild(at));
  Briefing b = briefRebuild(c, at);
  b.fight.theirs.clear();
  auto g = newGame(b.seed, b.map);
  g->startSkirmish(b.fight);
  float next = 0;
  while (g->time < 400 && g->outcome == Outcome::Playing) { autoplay(*g, next); g->tick(); g->takeFx(); }
  const Rebuilt r = debriefRebuild(g->skirmishResult());
  std::printf("  %.0f s, mended %.2f, raised %.2f\n", double(g->time), double(r.mended), double(r.raised));
  CHECK(g->outcome == Outcome::Won && r.mended > .99f && r.held);
  c.rebuilt(at, r);
  CHECK(d.damage == 0);
}
TEST(crews_mend_and_serve_their_district) {
  Campaign c = army();
  const int at = c.home();
  DistrictState& d = c.s.districts[size_t(at)];
  d.crews = 0;
  int jobs = -1;
  for (size_t i = 0; i < c.rules.needs.size(); i++) if (c.rules.needs[i].crew == "earn") jobs = int(i);
  CHECK(jobs >= 0);
  const int before = c.gets(at, jobs);
  d.crews = 2; c.setJob(at, Job::Earn);
  CHECK(c.gets(at, jobs) == before + 2);
  Campaign without = c;
  c.setJob(at, Job::Build);
  for (Campaign* x : {&c, &without}) { x->s.districts[size_t(at)].damage = 50; x->endNight(); }
  CHECK(c.s.districts[size_t(at)].damage < without.s.districts[size_t(at)].damage);
}
TEST(a_squad_can_change_its_faction) {
  Campaign c = army();
  int who = 1;
  while (who + 1 < int(c.s.factions.size()) && c.homeOf(who) < 0) who++;
  const int from = c.homeOf(who), home = c.home();
  CHECK(from >= 0);
  if (from < 0) return;
  c.s.districts[size_t(from)].squads = {"officers", "watch_patrol"};
  c.s.districts[size_t(home)].squads.clear();
  CHECK(c.handOver(from, 0, kPlayer) && c.s.districts[size_t(home)].squads == std::vector<std::string>{"officers"} && c.s.districts[size_t(from)].squads.size() == 1);
  CHECK(!c.handOver(home, 5, who));
}
