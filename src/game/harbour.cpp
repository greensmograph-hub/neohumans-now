// A battle on and under the water: gunboats, a submarine, and what they woke up.
#include "game/game.h"
#include "world/terrain.h"

namespace neo {

void Game::startHarbour(const std::vector<std::string>& heroes) {
  harbour_ = true;
  const Vec3 west{160, 0, riverCentre(160, world.seed)};
  spawn("low_tide", Team::Heroes, west + Vec3{2, 0, 2}, kPi / 2);
  spawn("harbor_patrol", Team::Heroes, west + Vec3{0, 0, -3}, kPi / 2);
  const std::vector<std::string> usual{"skylance", "quickstep"}, &team = heroes.empty() ? usual : heroes;
  for (size_t i = 0; i < team.size(); i++) spawn(team[i], Team::Heroes, {166 + float(i % 2) * 4, 0, 168 + float(i / 2) * 3}, kPi / 2);

  const Vec3 bay{kBayX, 0, kBayZ};
  for (int i = 0; i < 3; i++) {
    const float a = float(i) * kTau / 3;
    UnitId id = spawn("gunboat", Team::Villains, bay + yawDir(a) * 20, a + kPi / 2);
    if (Unit* u = unit(id)) for (int k = 1; k <= 4; k++) u->patrol.push_back(bay + Vec3{std::sin(a + float(k) * kPi / 2) * 27, 0, std::cos(a + float(k) * kPi / 2) * 17});
  }
  spawn("brass_pike", Team::Villains, bay + Vec3{12, 0, 0}, -kPi / 2);
  wakeCity({166, 0, 168}, false);
  muster();
  objective = "Sink the Syndicate's harbor fleet";
  emit({Fx::Message, {}, {}, 1, {}, "TROUBLE IN THE BAY"});
}

void Game::tickHarbour() {
  int heroes = 0, villains = 0, monsters = 0;
  for (auto& u : units) if (u.active && !u.down) { heroes += u.team == Team::Heroes && !u.minion; villains += u.team == Team::Villains; monsters += u.team == Team::Monsters; }
  if (!heroes) { outcome = Outcome::Lost; emit({Fx::Message, {}, {}, 1, {}, "THE BAY IS LOST"}); return; }
  if (stage == 0 && villains == 0) {
    stage = 1; stageTime = 0;
    objective = "Something under the bay has woken up...";
    emit({Fx::Message, {}, {}, 1, {}, "THE WATER GOES DARK"});
  } else if (stage == 1 && stageTime > 4) {
    stage = 2; stageTime = 0;
    const Vec3 at{kBayX, 0, kBayZ};
    const UnitId id = spawn("mother_eel", Team::Monsters, at, -kPi / 2);
    if (Unit* u = unit(id)) { u->pos.y = u->prevPos.y = world.groundHeight(u->pos.x, u->pos.z); u->leaping = .9f; u->alert = Alert::Fighting; u->target = nearestEnemy(*u, 500, false); }
    blastWater({at.x, kWaterLevel, at.z}, 8, 90);
    emit({Fx::Roar, {at.x, kWaterLevel, at.z}, {}, 7, {}, {}, id});
    objective = "Drive Mother Eel from the bay";
    emit({Fx::Message, {}, {}, 1, {}, "MOTHER EEL"});
  } else if (stage == 2 && monsters == 0) {
    stage = 3;
    outcome = Outcome::Won;
    objective = "The bay is safe";
    emit({Fx::Message, {}, {}, 1, {}, "VICTORY!"});
  }
}

}  // namespace neo
