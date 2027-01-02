// Designed vehicles and robots (src/motor): made into rigs that the rest of the client draws like any other
// machine, and into units. Also the faction's own vehicles in a campaign battle.
#include <algorithm>
#include <cstdio>
#include "client/client.h"

namespace neo {

void Looks::setRig(Renderer& r, const std::string& name, const MachineModel& m, float standsFor) {
  Rig& g = rigs_[name];
  for (auto& p : g.parts) r.removeModel(p.model);
  g.parts.clear();
  g.baseHeight = standsFor > 0 ? standsFor : m.height;
  static constexpr Bone bones[] = {Pelvis, Chest, Head, ArmR, Chest, Head, ArmL, ForearmL, HandL, ArmR, ForearmR, HandR, ThighL, ShinL, FootL, ThighR, ShinR, FootR, Spine};
  static_assert(std::size(bones) == size_t(Slot::Count));
  for (auto& j : g.joints) j = {};
  for (int s = 0; s < int(Slot::Count); s++) {
    const Slot slot = Slot(s);
    // Slots that share a bone: only the one with a part, or a walker's limbs, place it.
    const bool used = std::any_of(m.parts.begin(), m.parts.end(), [&](const MachinePart& p) { return p.slot == slot; });
    if (used || length(m.joint[s]) > 0) g.joints[bones[s]] = m.joint[s];
  }
  for (const MachinePart& p : m.parts) g.parts.push_back({bones[int(p.slot)], r.addModel(p.v, m.voxel, p.origin), {}});
}

std::string Client::enlistMachine(const Machine& recipe) {
  Machine m = recipe;
  tidy(m);
  const MachineModel model = buildMachine(m);
  const MachineNature n = natureOf(m, model);
  const auto at = std::find_if(designs_.begin(), designs_.end(), [&](const Machine& d) { return d.id == m.id; });
  if (at == designs_.end()) designs_.push_back(m); else *at = m;
  machineNatures_[m.id] = n;
  looks_.setRig(*r_, "machine:" + m.id, model);
  const std::string id = neo::enlistMachine(combatData_, defs_, m, model, n);
  looks_.forget(id);
  return id;
}

void Client::dropMachineDesign(const std::string& id) {
  designs_.erase(std::remove_if(designs_.begin(), designs_.end(), [&](const Machine& m) { return m.id == id; }), designs_.end());
  machineNatures_.erase(id);
  defs_.units.erase("machine:" + id);
  for (auto& s : issued) if (s == id) s.clear();
}

const MachineNature* Client::machineNature(const std::string& id) const {
  const auto i = machineNatures_.find(id);
  return i == machineNatures_.end() ? nullptr : &i->second;
}

// Swaps looks only, in the copy of the units that one battle gets. Nothing about how it plays changes.
Defs& Client::dressArmies() {
  for (auto& id : dressed_) looks_.forget(id);
  dressed_.clear();
  if (!skirmish) return defs_;
  Defs& defs = battleDefs_ = defs_;
  auto dress = [&](const char* unit, const Machine& design) {
    const auto u = defs.units.find(unit);
    if (u == defs.units.end()) return;
    const std::string rig = std::string("dress:") + unit;
    // As long as what it stands in for, however tall that makes it: the unit's height sets the scale of the drawing.
    const MachineModel model = buildMachine(design);
    const float long_ = u->second.length > 0 ? u->second.length : model.length;
    looks_.setRig(*r_, rig, model, u->second.height * model.length / long_);
    u->second.body = rig;
    auto col = [](Color c) { char b[8]; std::snprintf(b, sizeof b, "#%02x%02x%02x", c.r, c.g, c.b); return std::string(b); };
    setValue(u->second.look, "torso", col(design.paint));
    setValue(u->second.look, "accent", col(design.trim));
    looks_.forget(unit);
    dressed_.push_back(unit);
  };
  static const char* const ours[] = {"army_truck", "army_tank", "army_gunship"};
  for (int i = 0; i < 3; i++) for (const Machine& m : designs_) if (m.id == issued[i]) dress(ours[i], m);
  if (!skirmish->maker) return defs;
  // Theirs: a design of each kind from the number of whoever they are, at the size of what it stands in for.
  struct Theirs { const char* unit; Chassis chassis; float size; };
  static constexpr Theirs kinds[] = {{"gun_truck", Chassis::Wheels, 5.6f}, {"tank", Chassis::Tracks, 6.8f}};
  for (size_t k = 0; k < std::size(kinds); k++) {
    Machine m = randomMachine(skirmish->maker * 31 + uint32_t(k), int(kinds[k].chassis));
    m.size = kinds[k].size;
    m.tall = 1;
    m.gun = k ? 3 : 1;
    if (const UnitDef* was = defs.find(kinds[k].unit)) { m.paint = was->look.color("torso", m.paint); m.trim = was->look.color("accent", m.trim); }
    dress(kinds[k].unit, m);
  }
  return defs;
}

void Client::deploy(const std::string& unit, int count, bool ally, bool drive) {
  const UnitDef* d = game_ ? game_->defs.find(unit) : nullptr;
  if (!d || game_->units.empty()) return;
  Vec3 hero = game_->units[0].pos;
  UnitId lead = -1;
  for (auto& u : game_->units) if (u.active && u.team == Team::Heroes && !u.minion) { lead = u.id; hero = u.pos; break; }
  const float room = std::max(d->length, d->height * .6f) + 2.5f, away = ally ? 0 : std::min(22 + room, 50.f);
  const UnitDef* gunner = game_->defs.find("gunner");
  for (int i = 0; i < count; i++) {
    const float side = (i % 2 ? -1.f : 1.f) * float((i + 1) / 2) * room;
    Vec3 p = hero + Vec3{ally ? side + room : side, 0, -away - float(i / 6) * room};
    p = game_->world.nav.nearestWalkable(p, std::min(std::max(d->beam * .5f, .5f), 3.f));
    const bool crewed = d->seats > 0;
    const UnitId m = game_->spawn(unit, ally ? (crewed ? Team::Civilians : Team::Heroes) : (crewed ? Team::Civilians : Team::Villains), p, 0);
    if (m < 0) break;
    if (!ally && !crewed) { if (Unit* u = game_->unit(m)) { u->alert = Alert::Fighting; u->target = lead; } }
    if (!crewed) continue;
    if (!ally && gunner) {
      const UnitId who = game_->spawn(gunner->id, Team::Villains, p, 0);
      game_->putAboard(who, m);
      if (Unit* u = game_->unit(m)) { u->alert = Alert::Fighting; u->target = lead; }
    } else if (ally && drive && i == 0 && lead >= 0 && game_->putAboard(lead, m)) {
      selected_ = {m};
      active_ = 0;
      for (auto& group : groups_) for (auto& id : group) if (id == lead) id = m;
    }
  }
}

}  // namespace neo
