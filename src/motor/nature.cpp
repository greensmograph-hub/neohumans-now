#include "motor/nature.h"
#include <algorithm>
#include <cmath>
#include "combat/data.h"

namespace neo {
namespace nh = ::nh::combat;
using nh::Stat;

MachineNature natureOf(const Machine& m, const MachineModel& model) {
  MachineNature n;
  const Chassis c = m.chassis;
  const float t = std::max(model.kg, 40.f) / 1000;
  n.kg = model.kg;
  n.armor = (c == Chassis::Jet || c == Chassis::Copter ? 5 : c == Chassis::Bike ? 2 : c == Chassis::Tracks ? 8 : 4) + m.armor * 5;
  n.hp = std::clamp(int((20 + 78 * std::pow(t, .55f)) * (1 + .22f * float(m.armor))), 30, 3000);
  n.might = std::clamp(int(22 + 9 * std::log10(t)), 8, 80);
  n.size = model.height < 1.4f ? 3 : model.height < 2.1f ? 5 : model.height < 7 ? 6 : model.height < 12 ? 8 : 9;
  n.evade = c == Chassis::Bike ? 13 : c == Chassis::Jet ? 11 : std::clamp(int(9 - 2 * std::log10(t)), 4, 11);
  static constexpr float pace[] = {24, 29, 11, 3, 3, 3, 8};
  const float heavy = std::clamp(1.12f - .14f * std::log10(std::max(t, .2f)) - .07f * float(m.armor), .55f, 1.2f);
  n.speed = pace[int(c)] * heavy;
  if (c == Chassis::Walker) n.speed *= std::clamp(std::sqrt(m.size / 5), .7f, 1.5f);
  n.flies = c == Chassis::Skimmer || c == Chassis::Copter || c == Chassis::Jet;
  n.flySpeed = n.flies ? (c == Chassis::Skimmer ? 19.f : c == Chassis::Copter ? 24.f : 36.f) * heavy : 0;
  n.hover = c != Chassis::Jet;
  n.open = c == Chassis::Bike || (c == Chassis::Wheels || c == Chassis::Skimmer ? m.body == 5 : c == Chassis::Walker && m.body == 3);
  if (!m.robot) {
    static constexpr int road[] = {2, 4, 6, 3, 4, 3};
    n.seats = c == Chassis::Bike ? 2 : c == Chassis::Tracks ? 3 : c == Chassis::Copter ? 3 : c == Chassis::Jet || c == Chassis::Walker ? 1 : road[std::clamp(m.body, 0, 5)];
  }
  static const char* const guns[] = {"", "mounted_gun", "autocannon", "tank_shell", "rocket_launcher", "flamethrower", "laser_rifle", "plasma_rifle", "arc_gun", "freeze_gun", "sonic_cannon"};
  n.gun = guns[std::clamp(m.gun, 0, 10)];
  if (c == Chassis::Walker && !m.gun) n.gun = m.arms == 1 ? "claws" : m.arms == 3 ? "energy_blade" : "frame_fist";
  static const char* const mounts[] = {"", "pod_rockets", "static_bolt", "ice_shards", "sunburst"};
  static const char* const gadgets[] = {"", "ram", "smoke_screen", "stand_clear", "patch_up"};
  if (m.mount) n.powers.push_back(mounts[std::clamp(m.mount, 0, 4)]);
  if (m.gadget) n.powers.push_back(gadgets[std::clamp(m.gadget, 0, 4)]);
  n.cost = std::max(1, n.hp / 14 + (n.gun.empty() ? 0 : m.gun == 3 || m.gun == 4 ? 10 : 6) + int(n.powers.size()) * 4 + (n.flies ? 6 : 0));
  return n;
}

std::string enlistMachine(nh::Database& db, Defs& defs, const Machine& m, const MachineModel& model, const MachineNature& n) {
  const std::string base = "machine_" + m.id;
  nh::UnitDef u;
  // A crewed one starts from the game's own machines; a robot from a plain construct with nobody to wait for.
  if (const nh::DefId from = db.units.find(m.chassis == Chassis::Walker ? "battle_frame" : "road_machine"); from != nh::kNone) u = db.units[from];
  u.id = base;
  for (int i = 2; db.units.find(u.id) != nh::kNone; i++) u.id = base + "_v" + std::to_string(i);
  u.name = m.name; u.lore = m.text;
  u.weapons.clear(); u.powers.clear(); u.traits.clear();
  auto set = [&](Stat s, int v) { u.base.set(s, v); };
  set(Stat::Hp, n.hp); set(Stat::Might, n.might); set(Stat::Armor, n.armor); set(Stat::HeadArmor, n.armor); set(Stat::Size, n.size);
  set(Stat::Evade, n.evade); set(Stat::Speed, std::max(1, int(n.speed * 10))); set(Stat::FlySpeed, int(n.flySpeed * 10));
  set(Stat::Resolve, 14); set(Stat::Fight, m.chassis == Chassis::Walker ? 13 : 10); set(Stat::Aim, 11);
  u.body = db.bodies.find(m.chassis == Chassis::Walker ? "mecha" : m.chassis == Chassis::Tracks ? "tank" : n.flies ? "aircraft" : "car");
  if (u.body == nh::kNone) u.body = db.bodies.find("car");
  if (m.robot) u.flags = nh::bit(nh::Flag::Machine) | nh::bit(nh::Flag::Fearless);
  if (n.flies) u.flags |= nh::bit(nh::Flag::Flyer); else u.flags &= ~nh::bit(nh::Flag::Flyer);
  if (model.kg > 2500) u.flags |= nh::bit(nh::Flag::Trample);
  u.height = model.height; u.radius = std::clamp(model.beam * .45f, .3f, 5.f); u.sight = 60;
  u.crew = n.seats;
  u.value = n.cost * 4;
  if (const nh::DefId w = db.weapons.find(n.gun); w != nh::kNone) u.weapons.push_back(w);
  for (auto& id : n.powers) if (const nh::DefId from = db.powers.find(id); from != nh::kNone) {
    nh::PowerDef p = db.powers[from];
    p.needs.clear();       // it is built in: there is nothing to have learned
    p.id = base + "." + id;
    const nh::DefId old = db.powers.find(p.id);
    if (old != nh::kNone) { db.powers[old] = p; u.powers.push_back(old); } else u.powers.push_back(db.powers.add(std::move(p)));
  }
  const nh::DefId rules = db.addUnit(std::move(u));

  UnitDef d;
  d.id = "machine:" + m.id; d.name = m.name; d.role = m.robot ? "Robot" : "Vehicle"; d.body = "machine:" + m.id;
  d.rules = db.units[rules].id;
  d.height = model.height;
  d.density = model.kg / (85 * std::pow(std::max(model.height, .3f) / 1.8f, 3.f));
  d.length = model.length; d.beam = model.beam;
  d.boss = model.height >= 12;
  d.speed = n.speed; d.sight = 40;
  d.seats = n.seats; d.open = n.open; d.seat = model.seat;
  if (n.seats) d.crew = {"gunner"};      // who is in it when the other side brings it
  d.rigid = m.chassis != Chassis::Walker;
  switch (m.chassis) {
    case Chassis::Wheels: d.drive = Drive::Wheels; d.accel = n.speed * .65f; d.turn = 2.9f; d.turnCircle = std::max(2.5f, model.length); d.grip = 38; break;
    case Chassis::Bike: d.drive = Drive::Wheels; d.accel = n.speed * .85f; d.turn = 4; d.turnCircle = 2.6f; d.grip = 46; d.open = true; break;
    case Chassis::Tracks: d.drive = Drive::Tracks; d.accel = n.speed; d.turn = 1.4f; d.grip = 60; d.crush = 48; break;
    case Chassis::Walker: d.accel = 24; d.turn = std::clamp(9 - model.height * .6f, 2.5f, 8.f); break;
    default:
      d.flies = true; d.hover = n.hover; d.speed = 3; d.flySpeed = n.flySpeed; d.flyAccel = n.flySpeed * .7f;
      d.flyTurn = m.chassis == Chassis::Jet ? 1.6f : 2.3f; d.turn = 2.8f; d.accel = 12;
      d.cruise = m.chassis == Chassis::Skimmer ? 1.4f : m.chassis == Chassis::Jet ? 16.f : 11.f;
      break;
  }
  d.look.type = "unit"; d.look.id = d.id;
  auto col = [](Color c) { char b[8]; std::snprintf(b, sizeof b, "#%02x%02x%02x", c.r, c.g, c.b); return std::string(b); };
  d.look.values = {{"torso", col(m.paint)}, {"accent", col(m.trim)}};
  defs.units[d.id] = d;
  return d.id;
}

}  // namespace neo
