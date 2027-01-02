// Campaign presets, and everybody who is not on a villain's ladder: what they think of the player, what they
// sell, who comes to help, and the jobs heroes are sent on.
#include "campaign/brief.h"
#include "game_fixture.h"

namespace {
const CampaignRules& city() { static const CampaignRules r = [] { std::vector<std::string> e; auto r = readCampaigns(kData, e); CHECK(e.empty()); return r[0]; }(); return r; }
Campaign started(const std::string& preset, uint32_t seed = 3, int rivals = 4) {
  std::vector<HeroState> t;
  for (const char* id : {"skylance", "big_monday", "quickstep", "madame_static"}) { HeroState h; h.unit = id; h.level = 4; t.push_back(h); }
  Campaign c(city());
  c.begin(seed, rivals, 1, t, 0, "", preset);
  return c;
}
int first(const Campaign& c, const std::string& role) { for (size_t f = 1; f < c.s.factions.size(); f++) if (c.s.factions[f].in && c.rules.factions[f].role == role) return int(f); return -1; }
bool over(const Campaign& c) { return c.s.phase == Phase::Won || c.s.phase == Phase::Lost; }
void night(Campaign& c) { planNight(c); c.endNight(); while (c.s.phase == Phase::Battle) c.settle(); }
bool told(const Campaign& c, const std::string& beat) { return std::find(c.s.beats.begin(), c.s.beats.end(), beat) != c.s.beats.end(); }
Campaign again(const Campaign& c) { std::vector<std::string> e; Campaign b(c.rules); CHECK(loadCampaign(c.rules, parseData(saveCampaign(c.s, c.rules), "save", e), b)); return b; }
}  // namespace

TEST(presets_switch_the_ladder_and_the_goal) {
  CHECK(city().presets.size() >= 3);
  for (auto& p : city().presets) for (uint32_t seed = 1; seed <= 6; seed++) {
    Campaign c = started(p.id, seed);
    CHECK(c.rules.preset.id == p.id && !c.s.issues.empty());
    if (p.chains >= 0) CHECK(int(c.s.chains.size()) == p.chains);
    int teams = 0;
    for (size_t f = 1; f < c.s.factions.size(); f++) teams += c.team(int(f)) && c.s.factions[f].in;
    if (p.teams >= 0) CHECK(teams == p.teams);
    for (int i = 0; i < 12 && !over(c); i++) night(c);
    Campaign b = again(c);
    CHECK(b.rules.preset.id == p.id && saveCampaign(b.s, b.rules) == saveCampaign(c.s, c.rules));
    if (p.goal == Preset::None) CHECK(!over(c));
  }
}
TEST(a_hero_war_ends_when_every_team_is_a_friend) {
  Campaign c = started("hero_war");
  CHECK(!over(c));
  for (size_t f = 1; f < c.s.factions.size(); f++) if (c.team(int(f))) c.s.factions[f].regard = 95;
  for (int i = 0; i < 3 && !over(c); i++) { c.endNight(); while (c.s.phase == Phase::Battle) c.settle(); }
  CHECK(c.s.phase == Phase::Won && !c.s.ending.empty());
}
TEST(teams_fall_out_over_beliefs_and_unite_against_a_tyrant) {
  Campaign c = started("hero_war");
  for (auto& f : c.s.factions) f.regard = 0;
  c.house().sway[size_t(Path::Kin)] = 8;
  for (size_t f = 1; f < c.s.factions.size(); f++) if (c.team(int(f))) c.s.factions[f].house.sway[size_t(c.rules.factions[f].belief == Path::None ? Path::Future : c.rules.factions[f].belief)] = 8;
  Rng r{5};
  for (int i = 0; i < 20; i++) c.meet(r);
  float same = -200, other = 200;
  for (size_t f = 1; f < c.s.factions.size(); f++) if (c.team(int(f))) (c.rules.factions[f].belief == Path::Kin ? same : other) = c.s.factions[f].regard;
  CHECK(other < 0);
  if (same > -200) CHECK(same > other + 20);
  c.house().path = "rule";
  for (int i = 0; i < 20; i++) c.meet(r);
  for (size_t f = 1; f < c.s.factions.size(); f++) if (c.team(int(f))) CHECK(c.s.factions[f].hostile() && !c.peace(int(f)));
  CHECK(told(c, "coalition"));
}
TEST(deals_are_paid_for_end_and_are_remembered) {
  Campaign c = started("sandbox", 3, 6);
  int f = -1;
  const Deal* d = nullptr;
  auto lends = [](const Deal& x) { return x.nights && !x.nightly.empty() && std::any_of(x.effects.begin(), x.effects.end(), [](auto& e) { return e.first == "lend"; }); };
  for (uint32_t seed = 3; !d && seed < 30; seed++) { c = started("sandbox", seed, 6); for (size_t i = 1; i < c.s.factions.size(); i++) if (c.s.factions[i].in) for (auto& id : c.rules.factions[i].deals) if (const Deal* x = c.rules.deal(id); lends(*x)) { f = int(i); d = x; } }
  CHECK(d);
  if (!d) return;
  auto& me = c.s.factions[kPlayer];
  c.s.factions[size_t(f)].regard = 45;
  me.funds = me.sparks = 0;
  const bool costs = std::any_of(d->effects.begin(), d->effects.end(), [](auto& e) { return e.second < 0; });
  if (costs) CHECK(!c.strike(f, d->id));
  me.funds = me.sparks = 200;
  const size_t squads = c.s.districts[size_t(c.home())].squads.size();
  CHECK(c.strike(f, d->id) && c.dealWith(f) && c.peace(f) && !c.strike(f, d->id));
  CHECK(c.s.districts[size_t(c.home())].squads.size() > squads);
  const float before = c.s.factions[size_t(f)].regard;
  Campaign kept = again(c);
  Rng r{1};
  kept.s.night += d->nights; kept.meet(r);
  CHECK(!kept.dealWith(f) && kept.s.factions[size_t(f)].regard > before);
  CHECK(kept.s.districts[size_t(kept.home())].squads.size() == squads);
  // Nothing left to pay with.
  c.s.factions[kPlayer].funds = c.s.factions[kPlayer].sparks = 0;
  c.meet(r);
  CHECK(!c.dealWith(f) && c.s.factions[size_t(f)].regard < before - 15 && c.s.factions[size_t(f)].grudge > 0);
}
TEST(bought_squads_stay_when_the_borrowed_ones_go) {
  const Deal* sells = city().deal("recruits");
  const Deal* rents = city().deal("squads");
  CHECK(sells && rents);
  Campaign c = started("sandbox", 3, 6);
  const int f = c.rules.faction("strake");
  if (!c.s.factions[size_t(f)].in) { c.s.factions[size_t(f)].in = true; c.s.factions[size_t(f)].chain = -1; }
  const int base = c.homeOf(f) >= 0 ? c.homeOf(f) : c.rules.district(c.rules.factions[size_t(f)].home);
  std::string id;
  for (auto& t : c.rules.troops) if (t.faction == "strake" && !t.champion) id = t.id;
  c.s.districts[size_t(base)].owner = f;
  c.s.districts[size_t(base)].squads = {id};
  c.s.factions[size_t(f)].regard = 40; c.s.factions[kPlayer].funds = 500;
  CHECK(!c.strike(f, "recruits"));   // they keep the last ones
  c.s.districts[size_t(base)].squads.assign(4, id);
  CHECK(c.strike(f, "recruits") && c.boughtFrom(f) == 2 && !c.dealWith(f) && c.s.districts[size_t(base)].squads.size() <= 2);
  CHECK(c.strike(f, "squads") && c.boughtFrom(f) == 4);
  Campaign b = again(c);
  Rng r{1};
  b.s.night += rents->nights; b.meet(r);
  CHECK(!b.dealWith(f) && b.boughtFrom(f) == 2);
}
TEST(a_friend_can_be_asked_to_join_for_good) {
  Campaign c = started("hero_war");
  const int f = first(c, "team");
  CHECK(f > 0 && !c.annex(f));
  c.s.factions[size_t(f)].regard = 80; c.s.factions[kPlayer].funds = 500;
  CHECK(!c.annex(f));   // not twice their size yet
  for (size_t i = 0, n = 0; i < c.s.districts.size() && n < 4; i++) if (c.s.districts[i].owner < 0) { c.s.districts[i].owner = kPlayer; n++; }
  const int all = c.districtsOf(kPlayer) + c.districtsOf(f);
  CHECK(c.annex(f) && c.districtsOf(kPlayer) == all && c.districtsOf(f) == 0 && !c.s.factions[size_t(f)].in);
}
TEST(friends_next_door_join_a_battle_and_go_home) {
  Campaign c = started("hero_war");
  const int f = first(c, "team");
  const int at = c.homeOf(f);
  c.s.factions[size_t(f)].regard = 60;
  std::string hero;
  for (auto& t : c.rules.troops) if (t.faction == c.rules.factions[size_t(f)].id && t.champion) hero = t.id;
  CHECK(!hero.empty());
  c.s.districts[size_t(at)].squads = {hero};
  const int next = c.rules.links[size_t(at)][0];
  std::string who;
  const auto come = c.friendsAt(next, 8, who);
  CHECK(come == std::vector<std::string>{hero} && !who.empty());
  c.s.factions[size_t(f)].regard = 0;
  CHECK(c.friendsAt(next, 8, who).empty());
}
TEST(heroes_go_on_jobs_and_come_back) {
  for (auto& m : city().missions) for (bool win : {true, false}) {
    Campaign c = started("sandbox");
    std::vector<std::string> foes;
    if (m.foes != "none") for (auto& t : c.rules.troops) if (foes.empty() && c.rules.faction(t.faction) > 0 && !t.champion) foes = {t.id, t.id};
    c.s.missions = {{m.id, 4, c.s.night, foes}};
    CHECK(again(c).s.missions.size() == 1);
    for (int h = 0; h < 4; h++) CHECK(c.setTask(h, Task::Mission, 4));
    const int home = c.home();
    c.endNight();
    bool fought = false;
    while (c.s.phase == Phase::Battle) {
      if (c.s.battle.mission != m.id) { c.settle(); continue; }
      fought = true;
      const Briefing b = brief(c);
      CHECK(b.fight.title == m.title && b.fight.theirs.size() == 2 && !b.fight.defending && b.fight.heroes.size() == 4);
      Result x;
      x.won = win; x.oursLeft.assign(c.s.battle.ours.size(), true); x.theirsLeft.assign(2, !win); x.heroDown.assign(4, false);
      c.finish(x);
    }
    CHECK(fought == !foes.empty() && c.missionAt(4) == nullptr);
    CHECK(c.s.districts[4].owner != kPlayer);   // nobody took anything
    for (auto& h : c.s.heroes) CHECK(h.at == home && h.task != Task::Mission);
  }
}
TEST(a_flashpoint_moves_the_team_it_is_about) {
  Campaign c = started("hero_war");
  int seen = 0;
  for (auto& h : c.rules.happenings) if (!h.team.empty()) for (size_t i = 0; i < h.choices.size(); i++) {
    CHECK(h.text.find('{') == std::string::npos && h.choices.size() >= 2);
    Campaign b = again(c);
    const int f = b.rules.faction(h.team);
    CHECK(f > 0);
    b.s.happening = h.id;
    const float was = b.s.factions[size_t(f)].regard;
    b.answer(i);
    float n = 0;
    for (auto& [k, v] : h.choices[i].effects) if (k == "regard:" + h.team) n += v;
    CHECK(n == 0 || (b.s.factions[size_t(f)].regard - was) * n > 0);
    seen++;
  }
  CHECK(seen >= 9);
}
TEST(heroes_of_another_team_come_for_yours) {
  Campaign c = started("hero_war");
  const int f = first(c, "team");
  std::string hero;
  for (auto& t : c.rules.troops) if (t.faction == c.rules.factions[size_t(f)].id && t.champion) hero = t.id;
  c.s.districts[size_t(c.homeOf(f))].squads.push_back(hero);
  c.duel(f);
  CHECK(!c.s.pending.empty() && c.s.pending.back().to == c.home() && c.s.pending.back().squads[0] == hero);
  c.endNight();
  while (c.s.phase == Phase::Battle) { Result x; x.won = true; x.oursLeft.assign(c.s.battle.ours.size(), true); x.theirsLeft.assign(c.s.battle.theirs.size(), false); x.heroDown.assign(c.s.battle.heroes.size(), false); c.finish(x); }
  bool back = false;   // beaten is not dead
  for (auto& d : c.s.districts) if (d.owner == f) back = back || std::find(d.squads.begin(), d.squads.end(), hero) != d.squads.end();
  CHECK(back);
}
TEST(the_players_side_goes_by_its_own_name) {
  Campaign c(city());
  Side as{"The Night [Shift] #9 = {x}", " ", rgb(0xd04848)};
  c.begin(7, 4, 1, {}, 0, "", "sandbox", as);
  CHECK(c.nameOf(kPlayer) == "The Night Shift 9  x" && c.rules.us == "the Night Shift 9  x" && c.rules.base == "Beacon House");
  c.begin(7, 4, 1, {}, 0, "", "sandbox", {"Team Daybreak", "The Old Pool", rgb(0xd04848)});
  CHECK(c.rules.us == "Team Daybreak" && c.rules.districts[size_t(c.home())].name == "The Old Pool" && c.rules.factions[kPlayer].color.r == 0xd0);
  for (auto& x : c.s.issues) for (auto& t : x.what.text) CHECK(t.find('{') == std::string::npos);
  for (auto& m : c.rules.missions) CHECK(m.good.find('{') == std::string::npos);
  const Campaign b = again(c);
  CHECK(b.nameOf(kPlayer) == "Team Daybreak" && b.rules.base == "The Old Pool" && b.rules.factions[kPlayer].color.r == 0xd0);
  c.begin(8, 4, 1, {});   // the next one starts from nothing
  CHECK(c.nameOf(kPlayer) == "The Beacon Institute");
}
TEST(a_campaign_from_before_presets_goes_on) {
  Campaign c = started("supervillain", 5);
  for (int i = 0; i < 4; i++) night(c);
  std::string text = saveCampaign(c.s, c.rules), old;
  bool side = false;
  for (size_t at = 0, e; at < text.size(); at = e + 1) {
    e = std::min(text.find('\n', at), text.size());
    const std::string line = text.substr(at, e - at);
    if (!line.empty() && line[0] == '[') side = line.rfind("[made_side", 0) == 0;
    if (side || line.rfind("preset = ", 0) == 0 || line.rfind("regard = ", 0) == 0 || line.rfind("until = ", 0) == 0 || line.rfind("flashed = ", 0) == 0) continue;
    old += line + "\n";
  }
  std::vector<std::string> e;
  Campaign b(city());
  CHECK(loadCampaign(city(), parseData(old, "save", e), b) && b.nameOf(kPlayer) == "The Beacon Institute" && b.rules.preset.id == "supervillain");
}
