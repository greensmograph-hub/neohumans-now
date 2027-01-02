// Plays campaigns with no window and says how they went.
//   campaigns map FIRST COUNT          whole campaigns, every battle settled by dice: who wins, and when
//   campaigns battles FIRST COUNT      a handful of nights each, every battle of the heroes fought for real
// WAY=future, kin or rule: builds that way, instead of for everybody.
//   campaigns villains FIRST COUNT     four heroes against the villains made up for each seed, with their guard: lieutenant,
//                                      mastermind and, in the world, what comes last. GRADE=n hardens them
//   campaigns story FIRST COUNT        the comic of whole campaigns, as it came out
//   campaigns squads ID [COUNT]        the same against OURS="squad squad ..." with no heroes
// WAY=army in the environment: led without heroes, see [way] in army.txt.
// PRESET=hero_war and the like: that kind of campaign. NIGHTS=n: how long one goes on at most (90).
// JOBS=1: heroes take every job with a fight in it.
// SCALE=region or SCALE=world in the environment: that campaign instead of the city.
//   campaigns troop ID [COUNT]         four heroes against two of one squad, to see that squad at work
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include "beast/nature.h"
#include "beast/shape.h"
#include "campaign/brief.h"
#include "combat/data.h"
#include "game/game.h"

using namespace neo;

int main(int argc, char** argv) {
  const std::string what = argc > 1 ? argv[1] : "map", root = NEO_SOURCE_DIR, data = root + "/assets/data/";
  std::vector<std::string> errors;
  Defs defs = loadDefs(root + "/assets/data", errors);
  auto powers = loadData(data + "powers.txt", errors);
  nh::combat::Database db;
  db.addFolder(root + "/combat/data");
  db.addFile(data + "battle.def");
  db.addFile(data + "beasts.def");
  if (!db.link()) errors.insert(errors.end(), db.errors().begin(), db.errors().end());
  for (auto& x : readBeasts(loadData(data + "beasts.txt", errors), errors)) { const BeastShape sh = buildShape(x); enlistBeast(db, defs, powers, x, natureOf(db, x, sh)); }
  // SCALE=region in the environment plays that one instead of the city.
  const auto scales = readCampaigns(root + "/assets/data", errors);
  const char* wanted = std::getenv("SCALE");
  const std::string way = std::getenv("WAY") ? std::getenv("WAY") : "";
  const auto found = std::find_if(scales.begin(), scales.end(), [&](auto& r) { return r.id == (wanted ? wanted : "city"); });
  if (found == scales.end()) { std::fprintf(stderr, "no such scale\n"); return 2; }
  CampaignRules rules = castRules(*found, argc > 2 && what != "troop" && what != "squads" ? uint32_t(std::atoi(argv[2])) : 1, 4, errors);
  enlist(defs, rules, errors);
  for (auto& t : rules.threats) if (!defs.find(t.unit)) errors.push_back(t.id + ": no unit " + t.unit);
  for (auto& t : rules.troops) for (auto& u : t.units) if (!defs.find(u)) errors.push_back(t.id + ": no unit " + u);
  if (!errors.empty()) { for (auto& e : errors) std::fprintf(stderr, "%s\n", e.c_str()); return 1; }

  const std::vector<std::string> usual{"skylance", "big_monday", "quickstep", "madame_static"};
  TeamRecord record{{}, {}, "watch"};
  double worst = 0, sum = 0; long ticks = 0;
  // Returns how it went; the record goes on from battle to battle.
  auto fight = [&](const Briefing& b, float& length) {
    Game g(defs, makeRules(db, powers, b.seed, errors), b.seed, b.map);
    g.record = record;
    g.startSkirmish(b.fight);
    float next = 0;
    while (g.time < 420 && g.outcome == Outcome::Playing) {
      autoplay(g, next);
      const auto t0 = std::chrono::steady_clock::now();
      g.tick(); g.takeFx();
      const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
      worst = std::max(worst, ms); sum += ms; ticks++;
    }
    if (std::getenv("SHOW")) for (auto& u : g.units) if (u.citizen.role == Civic::None && u.team != Team::Civilians) std::printf("   %-18s %-9s %s%s%s health %.0f%% at %.0f %.0f\n", u.def->id.c_str(), u.team == Team::Heroes ? "ours" : "theirs", u.active ? "" : "gone ", u.down ? "down " : "", u.vitals.fleeing ? "fled " : "", double(100 * u.vitals.health / u.vitals.maxHealth), double(u.pos.x), double(u.pos.z));
    record = g.record;
    length = g.time;
    SkirmishResult r = g.skirmishResult();
    if (g.outcome == Outcome::Playing) { std::printf("   STUCK: %s, %s\n", b.fight.title.c_str(), g.progress.c_str()); if (std::getenv("DUMP")) for (auto& u : g.units) if (u.active && !u.down && u.citizen.role == Civic::None) { const PowerDef* p = g.basicPower(u); std::printf("      > %d %s team %d move %d act %d dazed %.1f stunned %d held %d posted %d stuck %.1f speed %.1f vel %.1f energy %.0f power %s can %d sinceHit %.0f near %d\n", u.id, u.def->id.c_str(), int(u.team), int(u.move), int(u.act), double(u.dazed), int(u.vitals.stunned), u.held, u.posted, double(u.stuck), double(u.vitals.speed), double(neo::length(u.vel)), double(u.vitals.energy), p ? p->name.c_str() : "none", p ? int(g.rules->canUse(u.combat, *p)) : -1, double(u.sinceHit), int(g.units.size())); } for (auto& u : g.units) if (u.active && !u.down && hostile(Team::Heroes, u.team)) std::printf("      %s at %.0f %.0f %.1f%s%s, target %d\n", u.def->id.c_str(), double(u.pos.x), double(u.pos.z), double(u.pos.y), u.marching ? " marching" : "", u.vitals.fleeing ? " fled" : "", u.target); for (auto& u : g.units) if (u.active && u.team == Team::Heroes && !u.down) std::printf("      hero %s at %.0f %.0f %.1f%s, order %d, target %d%s, health %.0f%%\n", u.def->id.c_str(), double(u.pos.x), double(u.pos.z), double(u.pos.y), u.down ? " down" : "", u.orders.empty() ? -1 : int(u.orders.front().type), u.target, u.vitals.fleeing ? " fled" : "", double(100 * u.vitals.health / u.vitals.maxHealth)); }
    return r;
  };
  auto count = [](const std::vector<bool>& v) { int n = 0; for (bool b : v) n += b; return n; };
  auto levels = [&](Campaign& c) { for (auto& h : c.s.heroes) h.level = levelOf(record.of(h.unit)); };
  auto team = [&] { std::vector<HeroState> t; for (auto& u : usual) { HeroState h; h.unit = u; h.quick = defs.find(u)->flies || u == "quickstep"; t.push_back(h); } return t; };

  const bool led = rules.way(way) != nullptr;
  if (what == "troop" || what == "squads") {
    const Troop* t = rules.troop(argc > 2 ? argv[2] : "");
    if (!t) { for (auto& x : rules.troops) std::printf("%s\n", x.id.c_str()); return 2; }
    for (int s = 1; s <= (argc > 3 ? std::atoi(argv[3]) : 3); s++) {
      Briefing b;
      b.seed = uint32_t(s); b.fight.title = t->name; b.fight.objective = "x"; b.fight.heroes = usual; b.fight.place = s;
      b.fight.theirs.assign(t->champion ? 1 : 2, {t->name, t->units, t->grade});
      if (what == "squads") {
        b.fight.heroes.clear();
        const std::string ids = std::getenv("OURS") ? std::getenv("OURS") : "field_agents field_agents field_agents field_agents";
        for (size_t at = 0, e; at < ids.size(); at = e + 1) { e = std::min(ids.find(' ', at), ids.size()); if (const Troop* q = rules.troop(ids.substr(at, e - at))) b.fight.ours.push_back({q->name, q->units, q->grade + 1}); else std::printf("no squad %s\n", ids.substr(at, e - at).c_str()); }
      }
      record = {{}, {}, "none"};
      float len = 0;
      const auto r = fight(b, len);
      std::printf("%s: %s in %.0f s, %d heroes down, %d of %d squads left\n", t->id.c_str(), r.won ? "won" : "lost", double(len), count(r.heroDown), count(r.oursLeft), int(r.oursLeft.size()));
    }
    std::printf("tick %.2f ms average, %.1f ms worst\n", sum / double(std::max(ticks, 1L)), worst);
    return 0;
  }
  if (what == "nations") {   // the squads of every people that is not human, against the usual four
    const int from = argc > 2 ? std::atoi(argv[2]) : 1;
    for (int s = from; s < from + (argc > 3 ? std::atoi(argv[3]) : 4); s++) {
      rules = castRules(*found, uint32_t(s), 5, errors);
      enlist(defs, rules, errors);
      for (auto& e : errors) std::printf("%s\n", e.c_str());
      for (auto& f : rules.factions) if (!f.people.empty() && !f.hidden) for (auto& t : rules.troops) if (t.faction == f.id) {
        Briefing b;
        b.seed = uint32_t(s); b.fight.title = t.name; b.fight.objective = "x"; b.fight.heroes = usual; b.fight.place = s;
        for (int k = 0; k < (t.champion ? 1 : 3); k++) b.fight.theirs.push_back({t.name, t.units});
        record = {{}, {}, "none"};
        for (auto& u : b.fight.heroes) record.careers[u].xp = 300;
        float len = 0;
        const auto r = fight(b, len);
        std::printf("seed %d, %-11s %-22s strength %2.0f  %s in %3.0f s, %d heroes down\n", s, f.people.c_str(), t.name.c_str(), double(t.strength), r.won ? "won " : "LOST", double(len), count(r.heroDown));
        std::fflush(stdout);
      }
    }
    return 0;
  }
  if (what == "villains") {
    const int grade = std::getenv("GRADE") ? std::atoi(std::getenv("GRADE")) : 0, from = argc > 2 ? std::atoi(argv[2]) : 1;
    for (int s = from; s < from + (argc > 3 ? std::atoi(argv[3]) : 4); s++) {
      rules = castRules(*found, uint32_t(s), 4, errors);
      enlist(defs, rules, errors);
      for (auto& e : errors) std::printf("%s\n", e.c_str());
      auto one = [&](const std::string& name, const Troop* t, const std::string& army, const Threat* big, int level) {
        Briefing b;
        b.seed = uint32_t(s); b.fight.title = name; b.fight.objective = "x"; b.fight.heroes = usual; b.fight.place = s; b.fight.grade = grade;
        if (big) { b.fight.brute = big->unit; b.fight.bruteName = big->name; for (const char* id : {"guywire", "eight_rail"}) b.fight.heroes.push_back(id); }
        else { b.fight.theirs.push_back({t->name, t->units}); for (auto& g : rules.troops) if (g.faction == army && !g.champion) for (int k = 0; k < 2; k++) b.fight.theirs.push_back({g.name, g.units}); }
        record = {{}, {}, "none"};
        for (auto& u : b.fight.heroes) record.careers[u].xp = level;
        float len = 0;
        const auto r = fight(b, len);
        std::printf("seed %d, %-26s %s in %3.0f s, %d heroes down%s\n", s, name.c_str(), r.won ? "won " : "LOST", double(len), count(r.heroDown), big ? (", " + std::to_string(int(r.brute * 100)) + "% left").c_str() : "");
        std::fflush(stdout);
      };
      for (auto& k : rules.chainsIn) { one(rules.villain(k.lieutenant)->name + " (" + rules.troop(k.lieutenant)->units[0] + ")", rules.troop(k.lieutenant), k.army, nullptr, 300); one(rules.villain(k.mastermind)->name, rules.troop(k.mastermind), k.army, nullptr, 900); }
      for (auto& t : rules.threats) one(t.name, nullptr, "", &t, 1500);
    }
    return 0;
  }
  const int first = argc > 2 ? std::atoi(argv[2]) : 1, n = argc > 3 ? std::atoi(argv[3]) : 50;
  const int most = std::getenv("NIGHTS") ? std::atoi(std::getenv("NIGHTS")) : 90;
  const bool real = what == "battles", tell = what == "story";
  for (int daring = 0; daring < 3; daring++) {
    if (real && std::getenv("DARING") && std::atoi(std::getenv("DARING")) != daring) continue;
    int won = 0, lost = 0, kaiju = 0, battles = 0, battlesWon = 0, falls = 0, works = 0, wings = 0; std::map<std::string, int> names; double nights = 0, length = 0;
    std::map<std::string, int> winners;
    int stages[5]{};
    for (int s = first; s < first + n; s++) {
      record = {{}, {}, "watch"};
      Campaign c(rules);
      c.begin(uint32_t(s), 3 + daring, daring, led ? std::vector<HeroState>{} : team(), 0, led ? way : "", std::getenv("PRESET") ? std::getenv("PRESET") : "");
      if (real && !enlist(defs, c.rules, errors)) { for (auto& e : errors) std::printf("%s\n", e.c_str()); return 1; }
      if (tell) for (auto& h : c.s.heroes) h.name = defs.find(h.unit)->name;
      while (c.s.night < most && (c.s.phase == Phase::Orders || c.s.phase == Phase::Battle)) {
        if (real) levels(c); else for (auto& h : c.s.heroes) h.level = 1 + std::min(8, c.s.night / 3);
        planNight(c, pathFrom(way));
        if (std::getenv("TRACE")) { int own = 0, q = 0, go = 0, crews = 0; float might = 0; for (auto& d : c.s.districts) if (d.owner == kPlayer) { own++; q += int(d.squads.size()); crews += d.crews; might += c.strength(d.squads, kPlayer, -1); } for (auto& m : c.s.marches) go += int(m.squads.size()); std::printf("  night %d: %d places, %d landmarks, %d squads of strength %.0f, %d marching, %d crews, funds %.0f %+.1f, next %s\n", c.s.night, own, c.landmarks(kPlayer), q, double(might), go, crews, double(c.s.factions[0].funds), double(c.income(kPlayer)), c.s.project.c_str()); }
        if (std::getenv("JOBS")) for (auto& m : c.s.missions) if (!m.squads.empty()) { for (int h = 0; h < int(c.s.heroes.size()); h++) c.setTask(h, Task::Mission, m.at); break; }
        c.endNight();
        while (c.s.phase == Phase::Battle) {
          battles++;
          if (!real) { if (std::getenv("TRACE")) { const Battle& b = c.s.battle; std::printf("     %s %s, %zu against %zu, odds %.0f%%\n", b.defending() ? "hold" : "take", c.rules.districts[size_t(b.at)].name.c_str(), b.ours.size(), b.theirs.size(), double(c.odds(b)) * 100); } c.settle(); continue; }
          const Briefing b = brief(c);
          const float odds = c.odds(c.s.battle);
          float len = 0;
          const auto r = fight(b, len);
          battlesWon += r.won; length += double(len); falls += count(r.heroDown);
          std::printf("  night %d %-20s %s odds %3.0f%%  %s in %3.0f s  ours %d of %zu, theirs %d of %zu, heroes down %d, grade %d%s\n", c.s.night, b.fight.title.c_str(), b.fight.defending ? "hold" : "take", double(odds) * 100, r.won ? "won " : "LOST", double(len), count(r.oursLeft), r.oursLeft.size(), count(r.theirsLeft), r.theirsLeft.size(), count(r.heroDown), b.fight.grade, b.fight.brute.empty() ? "" : " THREAT");
          std::fflush(stdout);
          c.finish(debrief(r));
        }
      }
      for (auto& d : c.s.districts) if (d.owner == kPlayer) for (auto& w : d.lots) works += !w.empty();
      wings += int(c.house().wings.size()); names[c.house().stand.empty() ? "no name" : c.house().stand]++;
      if (tell) { std::printf("\n======== seed %d, mood %d: %s\n", s, daring, c.s.ending.c_str()); for (auto& x : c.s.issues) { std::printf("#%d, night %d: %s [%s]\n", x.number, x.night, x.what.title.c_str(), x.what.face.c_str()); for (auto& l : x.what.text) std::printf("    %s\n", l.c_str()); } }
      for (auto& k : c.s.chains) stages[size_t(k.stage)]++;
      won += c.s.phase == Phase::Won; lost += c.s.phase == Phase::Lost; nights += c.s.night; for (auto& t : c.s.threats) kaiju += t.stage == ThreatState::Gone;
      if (c.s.phase == Phase::Lost) for (size_t k = 0; k < c.s.chains.size(); k++) if (c.landmarksOf(int(k)) >= rules.takeover) winners["a ladder"]++;
      if (c.s.phase == Phase::Lost) for (size_t f = 1; f < c.s.factions.size(); f++) if (c.landmarks(int(f)) >= rules.takeover) winners["an outfit"]++;
    }
    std::printf("daring %d: won %d, lost %d of %d; %.1f nights, %.1f battles, threats beaten %d", daring, won, lost, n, nights / n, double(battles) / n, kaiju);
    std::printf("; ladders ended hidden %d, lieutenant %d, gap %d, mastermind %d, broken %d", stages[0], stages[1], stages[2], stages[3], stages[4]);
    if (real) std::printf("; battles won %d of %d, %.0f s each, %.1f falls", battlesWon, battles, length / std::max(1, battles), double(falls) / std::max(1, battles));
    std::printf("; %.1f works, %.1f wings", double(works) / n, double(wings) / n);
    for (auto& [who, k] : names) std::printf(", %s %d", who.c_str(), k);
    for (auto& [who, k] : winners) std::printf("; %s won %d", who.c_str(), k);
    std::puts("");
  }
  if (ticks) std::printf("tick %.2f ms average, %.1f ms worst\n", sum / double(ticks), worst);
}
