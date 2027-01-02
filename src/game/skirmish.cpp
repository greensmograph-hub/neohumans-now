// Plays a Skirmish: take a place from those who hold it, or hold it against those who come.
// Places come from the map, so it works in the city and in open country, on any seed.
#include <cstdio>
#include "game/game.h"
#include "world/terrain.h"

namespace neo {

void Game::startSkirmish(const Skirmish& s) {
  skirmish_ = std::make_unique<Skirmish>(s);
  // The place itself, where the team starts, and where the others come from.
  const bool city = world.map.biome == Biome::City;
  Vec3 here, there;
  if (city) {
    const int n = std::abs(s.place), i = 1 + n % 3, j = 1 + n / 3 % 2;
    here = {Layout::streetX[i], 0, Layout::streetZ[j]};
    const int ti = (n / 6) % 2 ? i - 1 : i + 1, tj = (n / 12) % 2 && j > 1 ? j - 1 : j + 1;
    there = {Layout::streetX[ti], 0, Layout::streetZ[tj]};
  } else { here = world.findSpawn("camp")->pos; there = world.findSpawn("heroes")->pos; }
  const Vec3 start = s.defending ? here : there, from = s.defending ? there : here;
  const Vec3 ahead = normalize(Vec3{from.x - start.x, 0, from.z - start.z}), side{ahead.z, 0, -ahead.x};
  const float yaw = dirYaw(ahead);
  scene0_ = here; entry_ = there;
  dressStreets(s);
  for (size_t i = 0; i < s.heroes.size(); i++) spawn(s.heroes[i], Team::Heroes, start + side * (float(i % 3) * 4 - 4) + ahead * (4 - float(i / 3) * 4), yaw);
  wakeCity(here, !s.rebuild);
  muster();
  UnitId lead = -1;
  for (auto& u : units) if (lead < 0 && u.team == Team::Heroes && !u.minion) lead = u.id;
  ourSquads_.assign(s.ours.size(), {}); theirSquads_.assign(s.theirs.size(), {});
  challenge_ = std::max(0, s.grade + (s.defending ? 0 : s.fort));
  int rank = 8;   // behind the crew
  for (size_t q = 0; q < s.ours.size(); q++) for (size_t i = 0; i < s.ours[q].who.size(); i++) {
    // Those who hold a place stand round it; those who came along walk behind.
    const float turn = float(q) * kTau / float(s.ours.size()) + float(i) * .22f;
    const Vec3 at = s.defending ? here + yawDir(turn) * (10 + float(i % 2) * 2) : start - ahead * (9 + float(q / 2) * 5 + float(i / 4) * 2) + side * ((q % 2 ? 4.f : -10.f) + float(i % 4) * 2);
    const UnitId id = spawn(s.ours[q].who[i], Team::Heroes, at, s.defending ? turn : yaw);
    Unit* u = unit(id);
    if (!u) continue;
    u->minion = true; u->leader = lead; u->rank = rank++; u->posted = s.defending && !s.rebuild;
    if (s.defending && s.fort > 0) { rules->give(u->combat, "seasoned", 0, s.fort * 2); rules->restore(u->combat); u->vitals = rules->vitals(u->combat); }
    ourSquads_[q].push_back(id);
  }
  // Every squad comes in two halves. The first halves hold the place, or are the first to attack it; the
  // others follow, whoever leads a squad among them.
  std::vector<Group> late;
  for (size_t q = 0; q < s.theirs.size(); q++) {
    const auto& who = s.theirs[q].who;
    const UnitDef* chief = who.empty() ? nullptr : defs.find(who[0]);
    const bool led = chief && chief->boss;
    Group one{q, {}}, two{q, {}};
    for (size_t i = 0; i < who.size(); i++) (led ? i > 0 && i * 2 <= who.size() : i * 2 < who.size()) ? one.who.push_back(who[i]) : two.who.push_back(who[i]);
    if (!one.who.empty()) groups_.push_back(one);
    if (!two.who.empty()) late.push_back(two);
  }
  if (!s.defending && !s.rebuild) {
    for (size_t k = 0; k < groups_.size(); k++) {
      const float turn = yaw + kPi + .6f + float(k) * kTau / 5;
      const Vec3 at = k == 0 ? here : here + yawDir(turn) * (k < 6 ? city ? 30.f : 26.f : 15.f);
      sendGroup(groups_[k], at, false);
      if (k == 4) for (UnitId id : theirSquads_[groups_[k].squad]) if (Unit* u = unit(id)) u->patrol = {u->pos, u->pos - ahead * 24.f};
    }
    groups_.clear();
  }
  groups_.insert(groups_.end(), late.begin(), late.end());
  if (!s.brute.empty()) {
    const Spawn* lair = city ? nullptr : world.findSpawn("lair");
    brute_ = spawn(s.brute, Team::Monsters, lair ? lair->pos : from, yaw + kPi);
    if (Unit* u = unit(brute_)) {
      if (s.bruteHealth < 1) { rules->worldDamage(u->combat, -1, u->vitals.maxHealth * (1 - s.bruteHealth)); u->vitals = rules->vitals(u->combat); }
      u->alert = Alert::Fighting; u->marching = true; u->march = s.defending ? here : start;
      emit({Fx::Roar, u->chest(), {}, u->scale.ratio, {}, {}, u->id});
    }
  }
  objective = s.objective;
  if (s.rebuild) startRebuild();
  emit({Fx::Message, {}, {}, 1, {}, s.title});
}

void Game::sendGroup(const Group& g, Vec3 at, bool coming) {
  const auto& who = g.who;
  const size_t q = g.squad;
  const float yaw = coming ? dirYaw(scene0_ - at) : rng.range(0.f, kTau);
  for (int i = 0; i < int(who.size()); i++) {
    const UnitId id = spawn(who[size_t(i)], Team::Villains, at + Vec3{float(i % 3) * 2.2f - 2.2f, 0, float(i / 3) * 2.2f}, yaw + rng.range(-.5f, .5f));
    Unit* u = unit(id);
    if (!u) continue;
    theirSquads_[q].push_back(id);
    for (UnitId r : units[size_t(id)].riders) theirSquads_[q].push_back(r);
    if (coming) { u->alert = Alert::Fighting; u->marching = true; u->march = scene0_; }
  }
  if (!coming || who.empty()) return;
  if (!theirSquads_[q].empty()) emit({Fx::Alerted, at + Vec3{0, 3, 0}, {}, 1, {}, "!", theirSquads_[q].back()});
  if (const UnitDef* d = defs.find(who[0]); d && d->boss) {
    std::string name = d->name;
    for (char& c : name) if (c >= 'a' && c <= 'z') c = char(c - 32);
    emit({Fx::Message, {}, {}, 1, {}, name});
  }
}

void Game::tickSkirmish() {
  if (skirmish_->rebuild) { tickRebuild(); return; }
  const Skirmish& s = *skirmish_;
  auto end = [&](bool won) {
    outcome = won ? Outcome::Won : Outcome::Lost;
    progress.clear(); markers.clear();
    objective = won ? s.won : s.lost;
    if (!won) defeat = s.lost;
    emit({Fx::Message, {}, {}, 1, {}, won ? "VICTORY!" : "DRIVEN BACK"});
  };
  if (!standing()) { end(false); return; }
  // Those who have run are beaten too, so that nobody has to hunt the last one down.
  auto fights = [&](UnitId id) { const Unit* u = unit(id); return u && !u->down && hostile(Team::Heroes, u->team) && !(u->vitals.fleeing && !u->def->boss); };
  std::vector<const Unit*> foes;
  for (auto& q : theirSquads_) for (UnitId id : q) if (fights(id)) foes.push_back(&units[size_t(id)]);
  const int coming = int(groups_.size() - nextGroup_);
  if (coming) {
    // They come two squads at a time, sooner when there is nobody left to fight.
    nextIn_ -= kTick * (foes.size() < 3 ? 4.f : 1.f);
    if (nextIn_ <= 0 && foes.size() < 24) {
      const Vec3 dir = normalize(Vec3{entry_.x - scene0_.x, 0, entry_.z - scene0_.z}), across{dir.z, 0, -dir.x};
      for (int k = 0; k < 2 && nextGroup_ < groups_.size(); k++) {
        Vec3 at = s.defending ? entry_ + across * (k ? -7.f : 7.f) : scene0_ - dir * 42.f + across * (k ? -12.f : 12.f);
        at.x = std::clamp(at.x, 10.f, kWorldSize - 10); at.z = std::clamp(at.z, 10.f, kWorldSize - 10);
        sendGroup(groups_[nextGroup_++], at, true);
      }
      nextIn_ = 22;
    }
  }
  if (tickCount % 5) return;
  // Nobody who came for a fight stands about: once there, they look for one.
  for (auto& u : units) if (u.marching && hostile(Team::Heroes, u.team) && (distXZ(u.pos, u.march) < 5 + u.radius() || u.stuck > 3)) u.marching = false;
  if (tickCount % 60 == 0) for (auto& u : units) if (u.active && !u.down && hostile(Team::Heroes, u.team) && u.alert == Alert::Fighting && !u.marching && !unit(u.target) && u.citizen.role == Civic::None) u.target = nearestEnemy(u, 500, false);
  const Unit* brute = brute_ >= 0 ? unit(brute_) : nullptr;
  if (brute && brute->down) brute = nullptr;
  markers.clear();
  if (brute) markers.push_back({brute->pos, brute->radius() + 2});
  for (const Unit* f : foes) if (std::none_of(markers.begin(), markers.end(), [&](const Marker& m) { return distXZ(m.at, f->pos) < 18; })) markers.push_back({f->pos});
  if (s.defending) markers.push_back({scene0_, 14, true});
  char buf[96];
  if (brute) std::snprintf(buf, sizeof buf, "%s: %d%% left in it", s.bruteName.c_str(), std::max(1, int(100 * brute->vitals.health / brute->vitals.maxHealth)));
  else if (coming) std::snprintf(buf, sizeof buf, "%d to go, and more coming", int(foes.size()));
  else std::snprintf(buf, sizeof buf, "%d to go", int(foes.size()));
  progress = buf;
  if (!brute && !coming && foes.empty()) end(true);
}

SkirmishResult Game::skirmishResult() const {
  SkirmishResult r;
  if (!skirmish_) return r;
  r.won = outcome == Outcome::Won;
  auto left = [&](const std::vector<UnitId>& ids) { int up = 0; for (UnitId id : ids) { const Unit& u = units[size_t(id)]; up += u.here() && !u.down; } return ids.empty() || up * 2 >= int(ids.size()); };
  for (auto& q : ourSquads_) r.oursLeft.push_back(left(q));
  for (size_t q = 0; q < theirSquads_.size(); q++) {
    bool waiting = false;   // those who had not come yet are still there
    for (size_t k = nextGroup_; k < groups_.size(); k++) waiting |= groups_[k].squad == q;
    r.theirsLeft.push_back(!r.won && (waiting || left(theirSquads_[q])));
  }
  for (auto& id : skirmish_->heroes) {
    bool down = false;
    for (auto& u : units) if (!u.minion && u.team == Team::Heroes && u.def->id == id) down = u.down;
    r.heroDown.push_back(down);
  }
  r.saved = tally.saved; r.damage = tally.damage;
  r.scars = scarsNow(); r.chosen = chosen; r.lot = chosenLot;
  float all = 0, undone = 0;
  for (auto& x : sites) if (x.fresh) r.raised = x.share(); else { all += float(x.lost); undone += float(x.lost) * (1 - x.share()); }
  if (all > 0) r.mended = 1 - undone / all;
  if (const Unit* u = brute_ >= 0 ? &units[size_t(brute_)] : nullptr) r.brute = u->down ? 0 : u->vitals.health / std::max(1.f, u->vitals.maxHealth);
  return r;
}

}  // namespace neo
