// A battle in open country: clear the Syndicate's camp, break the ambush round it, then face what they were out there for.
// The places come from the map (World::findSpawn), so it works in every biome and on any seed.
#include "game/game.h"

namespace neo {

void Game::startWilds(const std::vector<std::string>& heroes) {
  wilds_ = true;
  const Vec3 start = world.findSpawn("heroes")->pos, camp = world.findSpawn("camp")->pos;
  const std::vector<std::string> usual{"skylance", "big_monday", "quickstep", "madame_static"}, &team = heroes.empty() ? usual : heroes;
  for (int i = 0; i < int(team.size()); i++) spawn(team[size_t(i)], Team::Heroes, start + Vec3{float(i % 2) * 5 - 2.5f, 0, float(i / 2) * 3}, 0);

  auto squad = [&](Vec3 c, std::initializer_list<const char*> who, const std::vector<Vec3>& route) {
    int i = 0;
    for (const char* id : who) {
      const Vec3 off{float(i % 3) * 2.2f - 2.2f, 0, float(i / 3) * 2.2f};
      const float yaw = kPi + rng.range(-.7f, .7f);
      const UnitId u = spawn(id, Team::Villains, c + off, yaw);
      if (Unit* p = unit(u)) for (auto& r : route) p->patrol.push_back(r + off);
      i++;
    }
  };
  squad(camp + Vec3{-5, 0, -3}, {"gunner", "thug", "rocketeer", "thug", "enforcer", "gunner"}, {});
  squad(camp + Vec3{4, 0, 0}, {"gunner", "thug", "gunner", "enforcer", "thug", "rocketeer"}, {});
  squad(camp + Vec3{0, 0, 4}, {"enforcer", "thug", "gunner"}, {});
  // Two patrols walk the trail between the camp and the heroes.
  std::vector<Vec3> trail;
  for (auto& p : world.spawns) if (p.tag == "trail") trail.push_back(p.pos);
  auto along = [&](float share) { return trail[size_t(share * float(trail.size() - 1))]; };
  squad(along(.45f), {"thug", "gunner", "thug"}, {along(.45f), along(.62f)});
  squad(along(.72f), {"gunner", "thug", "rocketeer", "thug"}, {along(.72f), along(.55f)});

  muster();
  objective = "Clear the Syndicate's camp at the end of the trail";
  static const char* const titles[] = {"", "INTO THE WOODS", "HEAT HAZE", "THIN AIR", "HIGH TIDE"};
  const Habitat* lived = world.habitat();
  emit({Fx::Message, {}, {}, 1, {}, lived && world.map.home ? lived->title : titles[int(world.map.biome)]});
}

void Game::tickWilds() {
  int heroes = 0, villains = 0, monsters = 0;
  for (auto& u : units) if (u.active && !u.down) { heroes += u.team == Team::Heroes && !u.minion; villains += u.team == Team::Villains; monsters += u.team == Team::Monsters; }
  if (!heroes) { outcome = Outcome::Lost; emit({Fx::Message, {}, {}, 1, {}, world.map.biome == Biome::City ? "DRIVEN OFF" : "LOST IN THE WILD"}); return; }
  const Vec3 lair = world.findSpawn("lair")->pos;
  const bool machine = world.map.biome == Biome::Desert;   // nothing that size hides in an oasis
  auto wake = [&](UnitId id) { if (Unit* u = unit(id)) { u->alert = Alert::Fighting; u->target = nearestEnemy(*u, 500, false); } };
  if (stage == 0 && villains <= 4) {
    // The camp was bait. The rest come out of the country all round it.
    stage = 1; stageTime = 0;
    const Vec3 camp = world.findSpawn("camp")->pos;
    static const char* const crew[] = {"thug", "gunner", "enforcer", "rocketeer", "thug"};
    for (int i = 0; i < 15; i++) {
      const float a = float(i / 5) * kTau / 3 + .5f + float(i % 5) * .09f;
      Vec3 at = camp + yawDir(a) * 31;
      for (int k = 0; k < 8 && world.waterDepth(at.x, at.z) > .5f; k++) at = lerp(at, camp, .15f);
      wake(spawn(crew[i % 5], Team::Villains, at, a + kPi));
    }
    objective = "Break the ambush";
    emit({Fx::Message, {}, {}, 1, {}, "AMBUSH!"});
  } else if (stage == 1 && villains <= 2) {
    stage = 2; stageTime = 0;
    objective = machine ? "The dunes are moving..." : "Something is stirring in the water...";
    emit({Fx::Message, {}, {}, 1, {}, "THE GROUND SHAKES"});
  } else if (stage == 2 && stageTime > 5) {
    stage = 3; stageTime = 0;
    const UnitId id = spawn(machine ? "scrapjack" : "old_brine", machine ? Team::Villains : Team::Monsters, lair, kPi);
    wake(id);
    if (machine) {   // it does not go out without its crew
      static const char* const guard[] = {"enforcer", "rocketeer", "gunner", "hornet", "enforcer", "rocketeer", "gunner", "thug", "thug", "hornet"};
      for (int i = 0; i < 10; i++) wake(spawn(guard[i], Team::Villains, lair + Vec3{float(i % 5) * 3 - 6, 0, float(i / 5) * 3 - 8}, kPi));
    }
    if (!machine) emit({Fx::Splash, {lair.x, kWaterLevel, lair.z}, {}, 12});
    emit({Fx::Roar, lair + Vec3{0, machine ? 5.f : 14.f, 0}, {}, machine ? 7.f : 14.f, {}, {}, id});
    objective = machine ? "Scrap the Syndicate's war machine" : "Bring down Old Brine";
    emit({Fx::Message, {}, {}, 1, {}, machine ? "SCRAPJACK IS LOOSE" : "OLD BRINE RISES"});
  } else if (stage == 3 && monsters == 0 && villains == 0) {
    stage = 4;
    outcome = Outcome::Won;
    objective = "The wild is quiet again";
    emit({Fx::Message, {}, {}, 1, {}, "VICTORY!"});
  }
}

}  // namespace neo
