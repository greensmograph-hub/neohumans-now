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

  // Machines stand about for whoever wants them, and the Syndicate came in one.
  spawn("long_bonnet", Team::Civilians, {sx + 4, 0, sz + 13}, kPi);
  spawn("sunday", Team::Civilians, {sx - 5, 0, 120}, kPi / 2);
  spawn("police_cruiser", Team::Civilians, {132, 0, 109}, kPi / 2);
  group({108, 0, Layout::streetZ[2]}, {"gun_truck"}, -kPi / 2);

  for (int i = 0; i < 26; i++) {
    const int s = rng.range(0, 3);
    Vec3 p{rng.range(30.f, 220.f), 0, Layout::streetZ[s] + (rng.chance(.5f) ? 5.7f : -5.7f)};
    if (distXZ(p, bank) < 26) continue;
    const float yaw = rng.range(0.f, kTau);
    UnitId id = spawn(rng.chance(.5f) ? "civilian_m" : "civilian_f", Team::Civilians, p, yaw);
    if (Unit* u = unit(id)) u->sinceSeen = 99;
  }
  muster();
  objective = "Stop the Clockwork Syndicate at the bank";
  emit({Fx::Message, {}, {}, 1, {}, "THE BANK JOB"});
}

void Game::tickMission() {
  if (outcome != Outcome::Playing || objective.empty()) return;
  stageTime += kTick;
  if (story_) { tickStory(); return; }
  if (custom_) { tickCustom(); return; }
  if (harbour_) { tickHarbour(); return; }
  if (wilds_) { tickWilds(); return; }
  int heroes = 0, villains = 0, monsters = 0;
  for (auto& u : units) if (u.active && !u.down) { heroes += u.team == Team::Heroes && !u.minion; villains += u.team == Team::Villains; monsters += u.team == Team::Monsters; }
  if (!heroes) { outcome = Outcome::Lost; emit({Fx::Message, {}, {}, 1, {}, "THE CITY FALLS"}); return; }
  auto wake = [&](UnitId id) { if (Unit* u = unit(id)) { u->alert = Alert::Fighting; u->target = nearestEnemy(*u, 500, false); } };
  if (stage == 0 && villains <= 4) {
    stage = 1; stageTime = 0;
    // It was waiting in the warehouse, and it does not use the door.
    UnitId id = spawn("scrapjack", Team::Villains, {190, 0, 80}, -kPi / 2);
    wake(id);
    static const char* const crew[] = {"thug", "gunner", "enforcer", "rocketeer", "thug", "grenadier", "clockwork_man", "clockwork_man"};
    for (int i = 0; i < 8; i++) wake(spawn(crew[i % 8], Team::Villains, {172 + float(i / 6) * 2.5f, 0, 94 + float(i % 6) * 2.4f}, -kPi / 2));
    wake(spawn("strider", Team::Villains, {178, 0, 108}, -kPi / 2));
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

void Game::startCustom(const std::vector<std::string>& heroes, const std::vector<SpawnEntry>& enemies, bool harbour) {
  custom_ = true;
  customHadEnemies_ = false;

  Vec3 heroOrigin{Layout::streetX[1], 0, 138};
  float heroYaw = kPi;
  Vec3 enemyOrigin{Layout::streetX[1], 0, 104};

  if (harbour) {
    heroOrigin = {166, 0, 168};
    heroYaw = kPi / 2;
    enemyOrigin = {196, 0, 168};
  } else if (world.map.biome != Biome::City) {
    if (const Spawn* h = world.findSpawn("heroes")) heroOrigin = h->pos;
    const Spawn* camp = world.findSpawn("camp");
    const Vec3 delta = camp ? Vec3{camp->pos.x - heroOrigin.x, 0, camp->pos.z - heroOrigin.z} : Vec3{0, 0, -34};
    const float d = length(delta);
    const Vec3 dir = d > 1.f ? delta * (1.f / d) : Vec3{0, 0, -1};
    heroYaw = std::atan2(dir.x, dir.z);
    enemyOrigin = heroOrigin + dir * std::clamp(d * 0.45f, 26.f, 40.f);
  }

  const std::vector<std::string> usual{"skylance", "big_monday", "quickstep", "madame_static"}, &team = heroes.empty() ? usual : heroes;
  const Vec3 fwd = normalize(Vec3{enemyOrigin.x - heroOrigin.x, 0, enemyOrigin.z - heroOrigin.z});
  const Vec3 side{fwd.z, 0, -fwd.x};
  for (int i = 0; i < int(team.size()); i++) {
    const Vec3 off = side * ((float(i % 2) - 0.5f) * 5.f) - fwd * (float(i / 2) * 3.f);
    spawn(team[size_t(i)], Team::Heroes, heroOrigin + off, heroYaw);
  }

  muster();

  auto findWaterNear = [&](Vec3 nearPos, float minDepth) {
    Vec3 bestPos = nearPos;
    float bestCost = 1e9f;
    for (float z = 8; z < kWorldSize - 8; z += 4) {
      for (float x = 8; x < kWorldSize - 8; x += 4) {
        const float deep = world.waterDepth(x, z);
        if (deep <= minDepth) continue;
        const float cost = distXZ(nearPos, {x, 0, z}) - std::min(deep, 6.f) * 10.f;
        if (cost < bestCost) { bestCost = cost; bestPos = {x, 0, z}; }
      }
    }
    return bestPos;
  };

  int groupIdx = 0;
  for (const auto& entry : enemies) {
    if (entry.count <= 0) continue;
    const UnitDef* d = defs.find(entry.unit);
    if (!d) continue;
    const bool water = d->aquatic || d->hull;
    Vec3 base = water
        ? findWaterNear(harbour ? Vec3{kBayX, 0, kBayZ} : enemyOrigin, 1.2f)
        : enemyOrigin + side * (float((groupIdx % 3) - 1) * 9.f) + fwd * (float(groupIdx / 3) * 9.f);
    base.x = std::clamp(base.x, 12.f, kWorldSize - 12.f);
    base.z = std::clamp(base.z, 12.f, kWorldSize - 12.f);

    const float step = std::clamp(std::max(d->height * 0.75f, d->length * 0.65f), 2.2f, 14.f);
    const int across = std::max(1, int(std::ceil(std::sqrt(float(entry.count) * 1.5f))));
    for (int i = 0; i < entry.count; i++) {
      Vec3 p = base + side * ((float(i % across) - float(across - 1) * 0.5f) * step) + fwd * (float(i / across) * step);
      p.x = std::clamp(p.x, 8.f, kWorldSize - 8.f);
      p.z = std::clamp(p.z, 8.f, kWorldSize - 8.f);
      const float yaw = std::atan2(heroOrigin.x - p.x, heroOrigin.z - p.z);
      if (spawn(entry.unit, Team::Villains, p, yaw) >= 0) customHadEnemies_ = true;
    }
    groupIdx++;
  }

  if (customHadEnemies_) {
    objective = "Defeat all test enemies";
    emit({Fx::Message, {}, {}, 1, {}, "CUSTOM BATTLE"});
  } else {
    objective = "Sandbox: free roam";
    emit({Fx::Message, {}, {}, 1, {}, "SANDBOX"});
  }
}

void Game::tickCustom() {
  int heroes = 0, enemies = 0;
  for (auto& u : units) {
    if (!u.active || u.down) continue;
    if (u.team == Team::Heroes) heroes += !u.minion;
    else if (hostile(Team::Heroes, u.team)) enemies++;
  }
  if (!heroes) { outcome = Outcome::Lost; emit({Fx::Message, {}, {}, 1, {}, "DEFEAT"}); return; }
  if (customHadEnemies_ && enemies == 0) {
    outcome = Outcome::Won;
    objective = "All test enemies defeated";
    emit({Fx::Message, {}, {}, 1, {}, "VICTORY!"});
  }
}

}  // namespace neo
