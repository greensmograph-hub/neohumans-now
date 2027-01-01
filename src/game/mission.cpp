// The first playable battle: a bank job that escalates from thugs to a mecha to a kaiju.
#include "game/game.h"
#include "world/terrain.h"

namespace neo {

void Game::startMission(const std::vector<std::string>& heroes) {
  const float sx = Layout::streetX[1], sz = 138;
  const std::vector<std::string> usual{"skylance", "big_monday", "quickstep", "madame_static"}, &team = heroes.empty() ? usual : heroes;
  for (int i = 0; i < int(team.size()); i++) spawn(team[size_t(i)], Team::Heroes, {sx - 3 + float(i % 2) * 6, 0, sz + float(i / 2) * 3}, kPi);

  const Vec3 bank{150, 0, 112};
  auto group = [&](Vec3 c, std::initializer_list<const char*> who, float yaw) {
    int i = 0;
    for (const char* id : who) { spawn(id, Team::Villains, c + Vec3{float(i % 3) * 2.2f - 2.2f, 0, float(i / 3) * 2.2f}, yaw + rng.range(-.6f, .6f)); i++; }
  };
  auto patrol = [&](std::initializer_list<const char*> who, std::vector<Vec3> route) {
    int i = 0;
    for (const char* id : who) {
      UnitId u = spawn(id, Team::Villains, route[0] + Vec3{float(i % 2) * 1.6f, 0, float(i / 2) * 1.6f}, 0);
      if (Unit* p = unit(u)) for (auto& r : route) p->patrol.push_back(r + Vec3{float(i % 2) * 1.6f, 0, float(i / 2) * 1.6f});
      i++;
    }
  };
  // One patrol walks the street to the heroes' north, the others hold the bank.
  patrol({"thug", "thug", "gunner"}, {{Layout::streetX[1] - 1, 0, 100}, {Layout::streetX[1] - 1, 0, 76}});
  patrol({"thug", "gunner", "thug", "thug"}, {{96, 0, Layout::streetZ[2]}, {118, 0, Layout::streetZ[2]}});
  patrol({"gunner", "gunner", "thug", "rocketeer"}, {{Layout::streetX[2], 0, 104}, {Layout::streetX[2], 0, 72}});
  group(bank + Vec3{-8, 0, 0}, {"grenadier", "thug", "rocketeer", "thug", "thug", "gunner", "thug"}, 0);
  group(bank + Vec3{8, 0, 0}, {"gunner", "thug", "gunner", "enforcer", "thug", "thug", "gunner"}, 0);
  group(bank + Vec3{0, 0, -6}, {"enforcer", "rocketeer", "thug", "enforcer", "gunner", "hornet"}, 0);

  for (int i = 0; i < 26; i++) {
    const int s = rng.range(0, 3);
    Vec3 p{rng.range(30.f, 220.f), 0, Layout::streetZ[s] + (rng.chance(.5f) ? 5.7f : -5.7f)};
    if (distXZ(p, bank) < 26) continue;
    const float yaw = rng.range(0.f, kTau);
    UnitId id = spawn(rng.chance(.5f) ? "civilian_m" : "civilian_f", Team::Civilians, p, yaw);
    if (Unit* u = unit(id)) u->sinceSeen = 99;
  }
  objective = "Stop the Clockwork Syndicate at the bank";
  emit({Fx::Message, {}, {}, 1, {}, "THE BANK JOB"});
}

void Game::tickMission() {
  if (outcome != Outcome::Playing || objective.empty()) return;
  stageTime += kTick;
  if (story_) { tickStory(); return; }
  if (harbour_) { tickHarbour(); return; }
  if (wilds_) { tickWilds(); return; }
  int heroes = 0, villains = 0, monsters = 0;
  for (auto& u : units) if (u.active && !u.down) { heroes += u.team == Team::Heroes; villains += u.team == Team::Villains; monsters += u.team == Team::Monsters; }
  if (!heroes) { outcome = Outcome::Lost; emit({Fx::Message, {}, {}, 1, {}, "THE CITY FALLS"}); return; }
  auto wake = [&](UnitId id) { if (Unit* u = unit(id)) { u->alert = Alert::Fighting; u->target = nearestEnemy(*u, 500, false); } };
  if (stage == 0 && villains <= 4) {
    stage = 1; stageTime = 0;
    // It was waiting in the warehouse, and it does not use the door.
    UnitId id = spawn("scrapjack", Team::Villains, {190, 0, 80}, -kPi / 2);
    wake(id);
    static const char* const crew[] = {"thug", "gunner", "enforcer", "rocketeer", "thug", "grenadier", "enforcer", "hornet"};
    for (int i = 0; i < 8; i++) wake(spawn(crew[i % 8], Team::Villains, {172 + float(i / 6) * 2.5f, 0, 94 + float(i % 6) * 2.4f}, -kPi / 2));
    objective = "Scrap the Syndicate's war machine";
    emit({Fx::Message, {}, {}, 1, {}, "SCRAPJACK IS LOOSE"});
  } else if (stage == 1 && villains == 0) {
    stage = 2; stageTime = 0;
    objective = "Something is stirring in the river...";
    emit({Fx::Message, {}, {}, 1, {}, "THE GROUND SHAKES"});
  } else if (stage == 2 && stageTime > 9) {
    stage = 3; stageTime = 0;
    Vec3 mid;
    for (auto& u : units) if (u.team == Team::Heroes && !u.down) { mid = u.pos; break; }
    const float x = std::clamp(mid.x, 40.f, 210.f);
    UnitId id = spawn("old_brine", Team::Monsters, {x, 0, riverCentre(x, world.seed)}, kPi);
    wake(id);
    emit({Fx::Splash, {x, kWaterLevel, riverCentre(x, world.seed)}, {}, 12});
    emit({Fx::Roar, {x, 20, riverCentre(x, world.seed)}, {}, 14, {}, {}, id});
    objective = "Bring down Old Brine before it levels the city";
    emit({Fx::Message, {}, {}, 1, {}, "OLD BRINE RISES"});
  } else if (stage == 3 && monsters == 0) {
    stage = 4;
    outcome = Outcome::Won;
    objective = "The city is safe";
    emit({Fx::Message, {}, {}, 1, {}, "VICTORY!"});
  }
}

}  // namespace neo
