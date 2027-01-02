// Plays whole battles with no window and says how they went: who wins, how long each stage lasts,
// how long bosses stand, and what a tick costs. Run it before and after changing numbers.
//   balance MAP FIRST_SEED COUNT [LEVEL] [CREW] [BOND]     MAP: city, story, bay, forest, desert, mountains or coast
// LEVEL, CREW and BOND say what the team brings: 1 none 0 is a new team with nobody behind it.
// With IDLE=1 set nobody gives orders, and CHAPTER=8 starts the story there.
// One process per map keeps it quick. Under 48 seeds, luck alone moves the win rate by several wins.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include "combat/data.h"
#include "game/game.h"

using namespace neo;

int main(int argc, char** argv) {
  const std::string where = argc > 1 ? argv[1] : "city";
  const int first = argc > 2 ? std::atoi(argv[2]) : 1, count = argc > 3 ? std::atoi(argv[3]) : 12;
  const bool bay = where == "bay", story = where == "story";
  MapSpec map;
  if (!bay && !story && !biomeFromName(where, map.biome)) { std::fprintf(stderr, "no such map: %s\n", where.c_str()); return 2; }
  const std::string root = NEO_SOURCE_DIR;
  std::vector<std::string> errors;
  Defs defs = loadDefs(root + "/assets/data", errors);
  const auto powers = loadData(root + "/assets/data/powers.txt", errors);
  nh::combat::Database rules;
  rules.addFolder(root + "/combat/data");
  rules.addFile(root + "/assets/data/battle.def");
  if (!rules.link()) errors.insert(errors.end(), rules.errors().begin(), rules.errors().end());
  if (!errors.empty()) { std::fprintf(stderr, "%s\n", errors[0].c_str()); return 1; }

  TeamRecord record{{}, {}, argc > 5 ? argv[5] : "none"};
  const int level = argc > 4 ? std::atoi(argv[4]) : 1, bond = argc > 6 ? std::atoi(argv[6]) : 0;
  const std::vector<std::string> usual{"skylance", "big_monday", "quickstep", "madame_static"};
  for (auto& who : usual) {
    Career& c = record.careers[who];
    c.xp = xpForLevel(level);
    while (perksToPick(c)) c.perks.push_back(perkOffer(defs.team, who, c)[size_t(level + int(c.perks.size())) % 3]->id);
    for (auto& other : usual) if (who < other) record.together[bondKey(who, other)] = bond;
  }
  const bool idle = std::getenv("IDLE");       // nobody gives orders
  const int from = std::getenv("CHAPTER") ? std::atoi(std::getenv("CHAPTER")) - 1 : 0;
  double standingAt = 0, lowest = 100, highest = 0, saved = 0, hurtBy = 0, mine = 0, all = 0;   // the city, per battle or chapter
  int settled = 0;
  double reached = 0, hurts = 0, helpers = 0, helpersUp = 0;

  int won = 0, lost = 0, standing = 0, team = 0;
  double stageTime[8] = {}, length = 0, bossTime = 0;
  int stageSeen[8] = {}, lostAt[8] = {}, fellAt[8] = {}, bosses = 0;
  std::map<std::string, int> fell;
  std::vector<float> ticks;
  for (int s = first; s < first + count; s++) {
    if (story && !castStory(defs, uint32_t(s), errors)) { for (auto& e : errors) std::printf("%s\n", e.c_str()); return 1; }
    Game g(defs, makeRules(rules, powers, uint32_t(s), errors), uint32_t(s), map);
    g.record = record;
    if (story) g.startStory({}, from); else if (bay) g.startHarbour(); else if (map.biome != Biome::City) g.startWilds(); else g.startMission();
    float next = 0, since = 0;
    int stage = 0, chapters = 0;
    std::set<UnitId> gone;
    std::map<UnitId, float> bossFrom;
    while (g.time < (story ? 1500 : 420) && g.outcome == Outcome::Playing) {
      if (!idle) autoplay(g, next);
      const auto t0 = std::chrono::steady_clock::now();
      g.tick();
      ticks.push_back(std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count());
      g.takeFx();
      if (g.settled != chapters) { chapters = g.settled; settled++; saved += g.tally.saved; hurtBy += g.tally.hurt; mine += double(g.tally.damage); all += double(g.tally.all); }
      for (auto& u : g.units) if (u.team == Team::Heroes && !u.minion && u.down && gone.insert(u.id).second) { fellAt[std::min(g.stage, 7)]++; fell[u.def->id]++; }
      for (auto& u : g.units) if (u.active && u.def->boss) {
        if (!bossFrom.count(u.id)) bossFrom[u.id] = g.time;
        if (u.down && bossFrom[u.id] >= 0) { bossTime += double(g.time - bossFrom[u.id]); bosses++; bossFrom[u.id] = -1; }
      }
      if (g.stage != stage && stage < 8) { stageTime[stage] += double(g.time - since); stageSeen[stage]++; stage = g.stage; since = g.time; }
    }
    for (auto& u : g.units) if (u.active && u.crew) { helpers++; helpersUp += !u.down; }
    won += g.outcome == Outcome::Won;
    lost += g.outcome == Outcome::Lost;
    if (g.outcome == Outcome::Lost) lostAt[std::min(g.stage, 7)]++;
    length += double(g.time);
    standingAt += double(g.record.reputation); lowest = std::min(lowest, double(g.record.reputation)); highest = std::max(highest, double(g.record.reputation));
    for (auto& u : g.units) if (u.team == Team::Heroes && !u.minion) { team++; standing += !u.down; const Career& c = g.record.of(u.def->id); reached += levelOf(c); hurts += double(c.hurts.size()); }
  }
  std::sort(ticks.begin(), ticks.end());
  auto at = [&](double q) { return double(ticks[size_t(q * double(ticks.size() - 1))]); };
  std::printf("%-9s %d battles: %d won, %d lost, %d unfinished; %.0f s long, %.0f%% of heroes standing; boss lasts %.0f s; stages", where.c_str(), count, won, lost, count - won - lost,
              length / count, 100. * standing / std::max(team, 1), bosses ? bossTime / bosses : 0.);
  for (int i = 0; i < 8; i++) if (stageSeen[i]) std::printf(" %.0f", stageTime[i] / stageSeen[i]);
  std::printf(" s; tick %.2f ms usual, %.2f 99%%, %.2f 99.9%%, %.1f worst\n", at(.5), at(.99), at(.999), at(1));
  std::printf("          level %.1f at the end, %.2f injuries each, %.0f%% of minions standing\n", reached / std::max(team, 1), hurts / std::max(team, 1), 100 * helpersUp / std::max(helpers, 1.));
  const double n = std::max(settled, 1);
  std::printf("          reputation %.0f at the end (%.0f to %.0f); each time %.1f saved, %.1f hurt, $%.1fM of $%.1fM broken by the team\n", standingAt / count, lowest, highest, saved / n, hurtBy / n, mine / n, all / n);
  std::printf("          heroes fell in stages %d %d %d %d %d %d %d %d, battles lost in %d %d %d %d %d %d %d %d;", fellAt[0], fellAt[1], fellAt[2], fellAt[3], fellAt[4], fellAt[5], fellAt[6], fellAt[7], lostAt[0], lostAt[1], lostAt[2], lostAt[3], lostAt[4], lostAt[5], lostAt[6], lostAt[7]);
  for (auto& [who, n] : fell) std::printf(" %s %d", who.c_str(), n);
  std::printf("\n");
  return 0;
}
