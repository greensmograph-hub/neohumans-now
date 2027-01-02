// The first playable battle: a bank job that escalates from thugs to a mecha to a kaiju.
#include "game/game.h"
#include <cstdio>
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

  wakeCity(bank, true);
  muster();
  objective = "Stop the Clockwork Syndicate at the bank";
  emit({Fx::Message, {}, {}, 1, {}, "THE BANK JOB"});
}

void Game::tickMission() {
  if (outcome != Outcome::Playing || objective.empty()) return;
  stageTime += kTick;
  if (story_) { tickStory(); return; }
  if (training_) { tickTraining(); return; }
  if (skirmish_) { tickSkirmish(); return; }
  if (battleRoom_) { tickBattleRoom(); return; }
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

  wakeCity(heroOrigin, false);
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
    else if (hostile(Team::Heroes, u.team) && u.citizen.role == Civic::None) enemies++;
  }
  if (!heroes) { outcome = Outcome::Lost; emit({Fx::Message, {}, {}, 1, {}, "DEFEAT"}); return; }
  if (customHadEnemies_ && enemies == 0) {
    outcome = Outcome::Won;
    objective = "All test enemies defeated";
    emit({Fx::Message, {}, {}, 1, {}, "VICTORY!"});
  }
}

void Game::startBattleRoom(const std::vector<std::string>& heroes, const BattleRoomConfig& cfg) {
  if (cfg.mode == BattleMode::Sandbox) {
    startCustom(heroes, cfg.customSpawns, cfg.harbour);
    return;
  }

  battleRoom_ = true;
  brCfg_ = cfg;
  brWave_ = 0;
  brKills_ = 0;
  brWaveTotal_ = 0;
  brRaceAt_ = 0;
  brBetween_ = 0;
  brElapsed_ = 0;
  brCheckpoints_.clear();
  markers.clear();
  progress.clear();
  defeat.clear();

  Vec3 heroOrigin{Layout::streetX[1], 0, 138};
  float heroYaw = kPi;
  if (cfg.harbour) {
    heroOrigin = {166, 0, 168};
    heroYaw = kPi / 2;
  } else if (world.map.biome != Biome::City) {
    if (const Spawn* h = world.findSpawn("heroes")) heroOrigin = h->pos;
    if (const Spawn* camp = world.findSpawn("camp")) {
      const Vec3 d{camp->pos.x - heroOrigin.x, 0, camp->pos.z - heroOrigin.z};
      if (length(d) > 1.f) heroYaw = std::atan2(d.x, d.z);
    }
  }
  brOrigin_ = heroOrigin;

  const std::vector<std::string> usual{"skylance", "big_monday", "quickstep", "madame_static"}, &team = heroes.empty() ? usual : heroes;
  const Vec3 fwd = yawDir(heroYaw), side{fwd.z, 0, -fwd.x};
  for (int i = 0; i < int(team.size()); i++) {
    const Vec3 off = side * ((float(i % 2) - 0.5f) * 5.f) - fwd * (float(i / 2) * 3.f);
    spawn(team[size_t(i)], Team::Heroes, heroOrigin + off, heroYaw);
  }

  wakeCity(heroOrigin, false);
  muster();

  if (cfg.mode == BattleMode::Race) {
    placeRaceCheckpoints();
    objective = "Race: capture all " + std::to_string(brCheckpoints_.size()) + " checkpoints";
    emit({Fx::Message, {}, {}, 1, {}, "BATTLE ROOM: RACE"});
  } else {
    brWave_ = std::max(0, cfg.startWave - 1);
    spawnBattleWave();
    emit({Fx::Message, {}, {}, 1, {}, (cfg.mode == BattleMode::IronMan ? "IRON MAN — WAVE " : "ACTION — WAVE ") + std::to_string(brWave_)});
  }
}

void Game::spawnBattleWave() {
  brWave_++;
  brWaveTotal_ = 0;

  // Center waves around the living heroes so action stays tight.
  Vec3 centre = brOrigin_;
  int nHeroes = 0;
  Vec3 sum{};
  for (auto& u : units) {
    if (u.active && !u.down && u.team == Team::Heroes && !u.minion) { sum = sum + u.pos; nHeroes++; }
  }
  if (nHeroes > 0) centre = sum * (1.f / float(nHeroes));

  // Build tiered enemy pools (light, heavy, miniBoss, boss, apex) based on wave & theme.
  std::vector<std::string> light, heavy, miniBoss, midBoss, apexBoss;
  auto addIf = [&](std::vector<std::string>& out, std::initializer_list<const char*> ids) {
    for (const char* id : ids) if (defs.find(id)) out.emplace_back(id);
  };
  if (brCfg_.theme == 1) {  // Syndicate
    addIf(light, {"thug", "gunner", "grenadier", "rocketeer"});
    addIf(heavy, {"enforcer", "hornet", "clockwork_man"});
    if (brWave_ >= 5) addIf(heavy, {"gun_truck"});
    addIf(miniBoss, {"enforcer", "clockwork_man", "gun_truck"});
    addIf(midBoss, {"foreclosure", "overtime", "iron_commuter"});
    addIf(apexBoss, {"scrapjack", "foreclosure", "overtime"});
  } else if (brCfg_.theme == 2) {  // Vehicles & Mecha
    addIf(light, {"clockwork_man", "hornet"});
    if (brWave_ >= 3) addIf(light, {"gun_truck"});
    addIf(heavy, {"strider", "bullion_van"});
    if (brWave_ >= 5) addIf(heavy, {"tank", "helicopter"});
    addIf(miniBoss, {"strider", "gun_truck"});
    addIf(midBoss, {"iron_commuter", "nobody_home", "tank"});
    addIf(apexBoss, {"scrapjack", "nobody_home"});
  } else if (brCfg_.theme == 3) {  // Bosses & Kaiju
    addIf(light, {"enforcer", "clockwork_man"});
    addIf(heavy, {"strider", "clockwork_man", "hornet"});
    addIf(miniBoss, {"foreclosure", "overtime", "iron_commuter"});
    addIf(midBoss, {"scrapjack", "nobody_home", "foreclosure", "overtime"});
    addIf(apexBoss, {"old_brine", "scrapjack", "nobody_home"});
  } else if (brCfg_.theme == 4) {  // Creatures
    for (const auto& [id, d] : defs.units) {
      if (id.rfind("beast:", 0) == 0 && !d.aquatic) {
        if (d.boss || d.height >= 4.5f) apexBoss.push_back(id);
        else if (d.height >= 2.6f) { heavy.push_back(id); miniBoss.push_back(id); midBoss.push_back(id); }
        else light.push_back(id);
      }
    }
    if (light.empty()) addIf(light, {"thug", "gunner", "hornet"});
    if (heavy.empty()) heavy = light;
    if (miniBoss.empty()) miniBoss = heavy;
    if (midBoss.empty()) midBoss = miniBoss;
    if (apexBoss.empty()) addIf(apexBoss, {"scrapjack", "old_brine"});
  } else {  // 0: Mixed (smooth progressive escalation)
    addIf(light, {"thug", "gunner", "grenadier", "rocketeer"});
    if (brWave_ >= 3) addIf(light, {"hornet"});
    addIf(heavy, {"enforcer", "clockwork_man"});
    if (brWave_ >= 4) addIf(heavy, {"gun_truck", "strider"});
    if (brWave_ >= 7) addIf(heavy, {"tank", "helicopter"});
    addIf(miniBoss, {"enforcer", "clockwork_man", "strider"});
    addIf(midBoss, {"foreclosure", "overtime", "iron_commuter", "nobody_home"});
    addIf(apexBoss, {"scrapjack", "old_brine"});
  }

  // Pick spawn direction on walkable ground 34..54m from the squad.
  auto pickSpot = [&](float angle, float dist) {
    Vec3 p{centre.x + std::sin(angle) * dist, 0, centre.z + std::cos(angle) * dist};
    p.x = std::clamp(p.x, 16.f, kWorldSize - 16.f);
    p.z = std::clamp(p.z, 16.f, kWorldSize - 16.f);
    for (int tries = 0; tries < 8; tries++) {
      if (world.waterDepth(p.x, p.z) < 0.8f) break;
      angle += 0.78f;
      p = {std::clamp(centre.x + std::sin(angle) * dist, 16.f, kWorldSize - 16.f), 0,
           std::clamp(centre.z + std::cos(angle) * dist, 16.f, kWorldSize - 16.f)};
    }
    return openGround(p);
  };

  // Scale wave size smoothly with wave number, user waveScale, and optional squad-size scaling.
  const float squadScale = brCfg_.scaleToSquad ? std::clamp(0.30f + 0.175f * float(std::max(1, nHeroes)), 0.48f, 1.2f) : 1.0f;
  const int rawCount = std::min(3 + brWave_ * 2, 18);
  const int totalCount = std::clamp(int(std::round(float(rawCount) * squadScale * brCfg_.waveScale)), 2, 36);
  const int heavyCount = brWave_ >= 3 ? std::min(1 + (brWave_ - 2) / 2, std::max(1, totalCount / 3)) : 0;
  const float baseAngle = rng.range(0.f, kTau);

  auto bring = [&](const std::string& id, Vec3 at) {
    const UnitDef* d = defs.find(id);
    if (!d) return;
    if (d->aquatic && world.waterDepth(at.x, at.z) < 1.f) {
      at = {std::clamp(centre.x, 40.f, 210.f), 0, riverCentre(std::clamp(centre.x, 40.f, 210.f), world.seed)};
    }
    const float yaw = std::atan2(centre.x - at.x, centre.z - at.z);
    const UnitId uid = spawn(id, Team::Villains, at, yaw);
    if (Unit* u = unit(uid)) {
      u->marching = true;
      u->march = centre;
      u->alert = Alert::Fighting;
      u->target = nearestEnemy(*u, 500, false);
      brWaveTotal_++;
    }
  };

  // Spread enemies across 3..5 distinct flanks around the squad at varied distances and angles.
  const int groups = std::clamp(3 + brWave_ / 3, 3, 5);
  float flankAngles[5]{};
  for (int g = 0; g < groups; g++) {
    flankAngles[g] = baseAngle + float(g) * (kTau / float(groups)) + rng.range(-.45f, .45f);
  }
  for (int i = 0; i < totalCount; i++) {
    const int g = int(rng.next() % uint32_t(groups));
    const float ang = flankAngles[g] + rng.range(-.35f, .35f);
    const float dist = rng.range(28.f, 64.f);
    const Vec3 spot = pickSpot(ang, dist);
    const Vec3 jitter{rng.range(-9.f, 9.f), 0, rng.range(-9.f, 9.f)};
    const auto& pool = (i < heavyCount && !heavy.empty()) ? heavy : light;
    if (!pool.empty()) {
      const std::string& id = pool[size_t(rng.next() % pool.size())];
      bring(id, openGround({std::clamp(spot.x + jitter.x, 12.f, kWorldSize - 12.f), 0, std::clamp(spot.z + jitter.z, 12.f, kWorldSize - 12.f)}));
    }
  }

  // Tiered boss schedule driven by BattleRoomConfig escalation parameters.
  const std::vector<std::string>* bossPool = nullptr;
  int numBosses = 0;
  const bool apexUnlocked = brCfg_.apexWave > 0 && brWave_ >= brCfg_.apexWave;
  const bool midUnlocked = brWave_ >= brCfg_.midBossWave;
  if (brCfg_.theme == 3) {
    const bool themeApex = brCfg_.apexWave > 0 && brWave_ >= std::max(2, brCfg_.apexWave - 3);
    bossPool = themeApex ? &apexBoss : brWave_ >= std::max(2, brCfg_.midBossWave - 3) ? &midBoss : &miniBoss;
    numBosses = (brWave_ >= 8 && nHeroes >= 3) ? 2 : 1;
  } else if (brCfg_.bossEvery > 0 && brWave_ % brCfg_.bossEvery == 0) {
    if (apexUnlocked) { bossPool = &apexBoss; numBosses = (brWave_ >= brCfg_.apexWave + 3 && nHeroes >= 3) ? 2 : 1; }
    else if (midUnlocked) { bossPool = &midBoss; numBosses = 1; }
    else { bossPool = &miniBoss; numBosses = 1; }
  }
  if (bossPool && !bossPool->empty()) {
    for (int b = 0; b < numBosses; b++) {
      const std::string& id = (*bossPool)[size_t(rng.next() % bossPool->size())];
      const Vec3 spot = pickSpot(rng.range(0.f, kTau), rng.range(42.f, 66.f));
      bring(id, spot);
    }
  }

  objective = std::string(brCfg_.mode == BattleMode::IronMan ? "Iron Man" : "Action") + " — Wave " + std::to_string(brWave_);
}

void Game::placeRaceCheckpoints() {
  brCheckpoints_.clear();
  Vec3 cur = brOrigin_;
  const float rot = rng.range(0.f, kTau);
  const float angles[5] = {0.4f, 1.55f, 2.75f, 4.05f, 5.25f};
  for (int i = 0; i < 5; i++) {
    Vec3 best = cur;
    for (int tries = 0; tries < 12; tries++) {
      const float a = rot + angles[i] + float(tries) * 0.45f + rng.range(-.35f, .35f);
      const float dist = rng.range(48.f, 78.f);
      Vec3 cand{std::clamp(cur.x + std::sin(a) * dist, 24.f, kWorldSize - 24.f), 0,
                std::clamp(cur.z + std::cos(a) * dist, 24.f, kWorldSize - 24.f)};
      if (world.waterDepth(cand.x, cand.z) < 0.8f && distXZ(cand, cur) >= 36.f) {
        best = openGround(cand);
        break;
      }
    }
    brCheckpoints_.push_back(best);
    cur = best;
  }

  // Spawn thematic guards around checkpoints 2..5 so combat + speed both matter.
  std::vector<std::string> guards;
  if (brCfg_.theme == 2) guards = {"clockwork_man", "hornet", "strider"};
  else if (brCfg_.theme == 3) guards = {"enforcer", "clockwork_man", "scrapjack"};
  else if (brCfg_.theme == 4) {
    for (const auto& [id, d] : defs.units) if (id.rfind("beast:", 0) == 0 && !d.aquatic) guards.push_back(id);
  }
  if (guards.empty()) guards = {"thug", "gunner", "enforcer", "hornet"};

  for (size_t i = 1; i < brCheckpoints_.size(); i++) {
    const int count = 2 + int(i);
    for (int k = 0; k < count; k++) {
      const std::string& id = guards[size_t(rng.next() % guards.size())];
      if (!defs.find(id)) continue;
      const float a = float(k) * (kTau / float(count));
      Vec3 p{std::clamp(brCheckpoints_[i].x + std::sin(a) * 5.5f, 12.f, kWorldSize - 12.f), 0,
             std::clamp(brCheckpoints_[i].z + std::cos(a) * 5.5f, 12.f, kWorldSize - 12.f)};
      spawn(id, Team::Villains, openGround(p), a + kPi);
    }
  }

  if (!brCheckpoints_.empty()) markers = {{brCheckpoints_[0], 6.f, false}};
}

void Game::tickBattleRoom() {
  brElapsed_ += kTick;
  int heroes = 0, enemies = 0;
  for (auto& u : units) {
    if (!u.active || u.down) continue;
    if (u.team == Team::Heroes) heroes += !u.minion;
    else if (hostile(Team::Heroes, u.team) && u.citizen.role == Civic::None) enemies++;
  }

  if (!heroes) {
    outcome = Outcome::Lost;
    if (brCfg_.mode == BattleMode::Race) {
      defeat = "Fallen at Checkpoint " + std::to_string(brRaceAt_ + 1) + " / " + std::to_string(brCheckpoints_.size());
      emit({Fx::Message, {}, {}, 1, {}, "RACE FAILED"});
    } else {
      const int totalKo = brKills_ + std::max(0, brWaveTotal_ - enemies);
      defeat = "Reached Wave " + std::to_string(brWave_) + " (" + std::to_string(totalKo) + " foes defeated)";
      emit({Fx::Message, {}, {}, 1, {}, brCfg_.mode == BattleMode::IronMan ? "IRON MAN OVER" : "ACTION OVER"});
    }
    return;
  }

  if (brCfg_.mode == BattleMode::Race) {
    const int sec = int(brElapsed_);
    char buf[64];
    std::snprintf(buf, sizeof buf, "Checkpoint %d / %d   Time %d:%02d",
                  brRaceAt_ + 1, int(brCheckpoints_.size()), sec / 60, sec % 60);
    progress = buf;

    if (brRaceAt_ < int(brCheckpoints_.size())) {
      const Vec3 target = brCheckpoints_[size_t(brRaceAt_)];
      bool reached = false;
      for (auto& u : units) {
        if (u.active && !u.down && u.team == Team::Heroes && !u.minion && distXZ(u.pos, target) <= 6.5f) {
          reached = true;
          break;
        }
      }
      if (reached) {
        emit({Fx::Ring, target + Vec3{0, 1.f, 0}, {}, 6.f, rgb(0xffd040)});
        brRaceAt_++;
        if (brRaceAt_ >= int(brCheckpoints_.size())) {
          markers.clear();
          outcome = Outcome::Won;
          const char* medal = sec <= 65 ? "GOLD MEDAL" : sec <= 110 ? "SILVER MEDAL" : sec <= 165 ? "BRONZE MEDAL" : "FINISHED";
          char res[96];
          std::snprintf(res, sizeof res, "%s — %d:%02d", medal, sec / 60, sec % 60);
          defeat = res;
          objective = std::string("Race complete: ") + res;
          progress = res;
          emit({Fx::Message, {}, {}, 1, {}, medal});
        } else {
          markers = {{brCheckpoints_[size_t(brRaceAt_)], 6.f, false}};
          emit({Fx::Message, {}, {}, 1, {}, "CHECKPOINT " + std::to_string(brRaceAt_) + " / " + std::to_string(brCheckpoints_.size())});
        }
      }
    }
    return;
  }

  // Action & Iron Man wave survival loop.
  if (brBetween_ > 0) {
    brBetween_ -= kTick;
    char buf[64];
    std::snprintf(buf, sizeof buf, "Next wave in %d...   Total KO: %d", std::max(1, int(std::ceil(brBetween_))), brKills_);
    progress = buf;
    if (brBetween_ <= 0) {
      spawnBattleWave();
      emit({Fx::Message, {}, {}, 1, {}, (brCfg_.mode == BattleMode::IronMan ? "IRON MAN — WAVE " : "ACTION — WAVE ") + std::to_string(brWave_)});
    }
    return;
  }

  if (enemies == 0) {
    brKills_ += brWaveTotal_;
    brWaveTotal_ = 0;
    if (brCfg_.mode == BattleMode::Action) {
      restHeroes();
      emit({Fx::Message, {}, {}, 1, {}, "WAVE " + std::to_string(brWave_) + " CLEARED — FULL RESTORE"});
    } else {
      emit({Fx::Message, {}, {}, 1, {}, "WAVE " + std::to_string(brWave_) + " CLEARED — IRON MAN"});
    }
    brBetween_ = 3.5f;
    return;
  }

  // Keep wave enemies continuously marching toward the nearest standing hero so none stall behind buildings.
  if (tickCount % 30 == 0) {
    for (auto& u : units) {
      if (!u.active || u.down || !hostile(Team::Heroes, u.team) || u.citizen.role != Civic::None) continue;
      const UnitId h = nearestEnemy(u, 500, false);
      if (h >= 0) {
        u.marching = true;
        u.march = units[size_t(h)].pos;
        u.alert = Alert::Fighting;
        u.sinceSeen = 0;
      }
    }
  }

  const int totalKo = brKills_ + std::max(0, brWaveTotal_ - enemies);
  progress = "Wave " + std::to_string(brWave_) + "  |  " + std::to_string(enemies) + " left  |  KO: " + std::to_string(totalKo);
}

}  // namespace neo
