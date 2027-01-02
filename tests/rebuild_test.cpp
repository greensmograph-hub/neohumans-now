// Rebuilding: damage stays, the heroes can put it right in the street, and what they build changes who they are.
#include "campaign/brief.h"
#include "game_fixture.h"
#include "world/works.h"

static const std::vector<CampaignRules>& maps() {
  static const std::vector<CampaignRules> r = [] { std::vector<std::string> e; return readCampaigns(kData, e); }();
  return r;
}
static Campaign begun(uint32_t seed = 3, const CampaignRules& rules = maps()[0]) {
  std::vector<HeroState> t;
  for (const char* id : {"skylance", "big_monday", "quickstep", "madame_static"}) { HeroState h; h.unit = id; t.push_back(h); }
  Campaign c(rules);
  c.begin(seed, 4, 1, t);
  return c;
}
static std::unique_ptr<Game> street(const Briefing& b) {
  auto g = newGame(b.seed, b.map);
  g->startSkirmish(b.fight);
  return g;
}
static void work(Game& g, float most) { float next = 0; while (g.time < most && g.outcome == Outcome::Playing) { autoplay(g, next); g.tick(); g.takeFx(); } }

TEST(every_work_can_be_drawn) {
  for (auto& r : maps()) for (auto& w : r.works) for (int size : {18, 40, 70}) {
    const Volume v = makeWork(w.shape, size, size + 6, 0, 7);
    int n = 0;
    for (uint8_t m : v.v) n += m != 0;
    if (v.ny < 12 || n < size * size) { std::printf("  %s at %d: %d high, %d voxels\n", w.id.c_str(), size, v.ny, n); CHECK(false); }
  }
}
TEST(no_two_buildings_look_alike) {
  // Seen from above and from the front, at least a fifth of what shows is different, also where two wings stand on the same old fire station.
  std::vector<std::pair<std::string, Volume>> all;
  auto add = [&](const std::string& shape) { for (int size : {16, 24, 60}) CHECK(makeWork(shape, size, size, 0, 3).ny > 12); all.push_back({shape, makeWork(shape, 40, 40, 0, 3)}); };
  for (auto& w : maps()[0].works) add(w.shape);
  for (auto& w : maps()[0].wings) add("hq " + w.id);
  auto seen = [](const Volume& v) {
    std::vector<int> out;
    for (int z = 0; z < 40; z++) for (int x = 0; x < 40; x++) { int y = v.ny - 1; while (y > 0 && !v.v[v.idx(x, y, z)]) y--; out.push_back(y / 3 * 256 + v.v[v.idx(x, y, z)]); }
    for (int y = 0; y < 60; y++) for (int x = 0; x < 40; x++) { int m = 0; for (int z = 39; z >= 0 && !m && y < v.ny; z--) m = v.v[v.idx(x, y, z)]; out.push_back(m); }
    return out;
  };
  for (size_t a = 0; a < all.size(); a++) for (size_t b = a + 1; b < all.size(); b++) {
    const auto p = seen(all[a].second), q = seen(all[b].second);
    size_t other = 0;
    for (size_t i = 0; i < p.size(); i++) other += p[i] != q[i];
    if (other * 5 < p.size()) { std::printf("  %s and %s: only %d%%\n", all[a].first.c_str(), all[b].first.c_str(), int(other * 100 / p.size())); CHECK(false); }
  }
}
TEST(a_broken_district_is_rebuilt_by_hand) {
  for (const char* where : {"downtown", "the_mile"}) {
    Campaign c = begun();
    const int at = std::max(0, maps()[0].district(where));
    DistrictState& d = c.s.districts[size_t(at)];
    d.owner = d.believer = kPlayer; d.damage = 40; d.unrest = 0;
    for (auto& h : c.s.heroes) h.at = at;
    c.s.factions[kPlayer].funds = 200;
    CHECK(!c.whyNotRebuild(at));
    Briefing b = briefRebuild(c, at);
    CHECK(b.fight.rebuild && b.fight.heroes.size() == 4 && !b.fight.offers.empty());
    b.fight.theirs.clear();
    auto g = street(b);
    const size_t broken = g->sites.size();
    CHECK(broken >= 1 && !g->lots.empty() && g->mayChoose());
    for (auto& s : g->sites) CHECK(!s.whole() && !s.todo[1].empty());
    work(*g, 400);
    std::printf("  %s: %d sites and a new building in %.0f s\n", where, int(broken), double(g->time));
    const Rebuilt r = debriefRebuild(g->skirmishResult());
    CHECK(g->outcome == Outcome::Won && r.mended > .99f && r.raised > .99f && !r.chosen.empty() && r.held);
    if (!r.scars.empty()) std::printf("  still broken: %s\n", writeScars(r.scars).c_str());
    CHECK(r.scars.empty());
    c.rebuilt(at, r);
    CHECK(d.damage == 0 && r.lot >= 0 && d.lots[size_t(r.lot)] == r.chosen);
  }
}
TEST(packing_up_early_keeps_what_was_done) {
  Campaign c = begun();
  const int at = maps()[0].district("downtown");
  DistrictState& d = c.s.districts[size_t(at)];
  d.owner = d.believer = kPlayer; d.damage = 60;
  for (auto& h : c.s.heroes) h.at = at;
  Briefing b = briefRebuild(c, at);
  b.fight.theirs.clear();
  auto g = street(b);
  work(*g, 30);
  Command stop; stop.type = Command::PackUp;
  g->command(stop);
  run(*g, .2f);
  const Rebuilt r = debriefRebuild(g->skirmishResult());
  std::printf("  mended %.2f in 30 s\n", double(r.mended));
  CHECK(g->outcome == Outcome::Won && r.mended > .05f && r.mended < .95f);
  c.rebuilt(at, r);
  CHECK(d.damage > 0 && d.damage < 60);
}
TEST(trouble_turns_up_at_the_building_site) {
  Campaign c = begun();
  const int at = maps()[0].district("downtown");
  DistrictState& d = c.s.districts[size_t(at)];
  d.owner = d.believer = kPlayer; d.damage = 80;
  for (auto& h : c.s.heroes) h.at = at;
  Briefing b = briefRebuild(c, at);
  b.fight.theirs = {{"Shakedown", {"thug", "thug", "gunner", "thug"}}};
  auto g = street(b);
  work(*g, 42);
  int foes = 0;
  for (auto& u : g->units) foes += u.active && !u.down && u.team == Team::Villains;
  CHECK(foes >= 1);
  work(*g, 500);
  CHECK(g->outcome == Outcome::Won);
}
TEST(damage_is_the_same_every_time_and_grows_with_a_battle) {
  Campaign c = begun();
  const int at = maps()[0].district("downtown");
  DistrictState& d = c.s.districts[size_t(at)];
  d.owner = kPlayer; d.damage = 40;
  for (auto& h : c.s.heroes) h.at = at;
  Briefing b = briefRebuild(c, at);
  auto one = street(b), two = street(b);
  const auto scars = one->skirmishResult().scars;
  CHECK(!scars.empty() && scars == two->skirmishResult().scars);
  // Those scars, put back, are those scars.
  b.fight.scars = scars;
  CHECK(street(b)->skirmishResult().scars == scars);
}
TEST(places_that_are_not_human_are_rebuilt_too) {
  Campaign c = begun();
  const int at = maps()[0].district("downtown");
  DistrictState& d = c.s.districts[size_t(at)];
  d.owner = d.believer = kPlayer; d.damage = 40; d.unrest = 0;
  for (auto& h : c.s.heroes) h.at = at;
  for (const char* id : {"jungle", "hive", "machine", "reef", "grave"}) {
    c.rules.districts[size_t(at)].habitat = id;
    c.s.battle = {}; c.s.battle.at = at;
    Briefing b = briefRebuild(c, at);
    const Briefing fight = brief(c);   // the same place, whatever they come for
    CHECK(b.map.habitat == id && b.map.home && fight.map.habitat == id && fight.map.home && fight.seed == b.seed);
    b.fight.theirs.clear();
    auto g = street(b);
    CHECK(!g->sites.empty() && g->lots.size() == b.fight.lots.size());
    for (auto& s : g->sites) CHECK(s.name != "Our building" || s.fresh);
    work(*g, 400);
    const Rebuilt r = debriefRebuild(g->skirmishResult());
    if (r.mended < .99f || r.raised < .99f) std::printf("  %s: mended %.2f, raised %.2f in %.0f s\n", id, double(r.mended), double(r.raised), double(g->time));
    CHECK(g->outcome == Outcome::Won && r.mended > .99f && r.raised > .99f);
  }
}
// Damage is kept by a building's number, so a district must keep its buildings whoever holds it.
TEST(a_district_keeps_its_buildings_when_it_changes_hands) {
  Campaign c = begun();
  const int at = maps()[0].district("downtown");
  DistrictState& d = c.s.districts[size_t(at)];
  d.owner = kPlayer;
  const Briefing ours = briefRebuild(c, at);
  auto g = newGame(ours.seed, ours.map);
  CHECK(ours.map.habitat.empty());
  int peoples = 0;
  for (size_t f = 1; f < c.rules.factions.size(); f++) {
    if (c.rules.factions[f].habitat.empty()) continue;
    d.owner = d.marker = int(f); d.mark = 2;   // long enough to show
    const Briefing b = briefRebuild(c, at);
    CHECK(b.seed == ours.seed && !b.map.habitat.empty() && !b.map.home);
    auto o = newGame(b.seed, b.map);
    bool same = o->world.buildings.size() == g->world.buildings.size();
    for (size_t i = 0; same && i < g->world.buildings.size(); i++) { const Building &x = g->world.buildings[i], &y = o->world.buildings[i]; same = x.lo.x == y.lo.x && x.lo.z == y.lo.z && x.hi.x == y.hi.x && x.hi.z == y.hi.z; }
    CHECK(same);
    peoples++;
  }
  CHECK(peoples >= 2);
}
