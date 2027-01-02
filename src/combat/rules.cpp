// Connects the engine to the rules in the top-level combat/ folder.
//
// The rules run with movement, shooting and targeting switched off: this file tells them where
// everybody is, hands over one contact at a time, and turns what they report into CombatEvents.
#include <algorithm>
#include <map>
#include <utility>
#include "combat/combat.h"
#include "combat/world.h"

namespace neo {
namespace {

namespace nh = ::nh::combat;
using nh::Flag;
using nh::Stat;

Color elementColor(nh::Element e) {
  switch (e) {
    case nh::Element::Fire: return rgb(0xff8030);
    case nh::Element::Cold: return rgb(0xa0e8ff);
    case nh::Element::Shock: return rgb(0xa0c8ff);
    case nh::Element::Poison: return rgb(0x90e050);
    case nh::Element::Acid: return rgb(0xc8f040);
    case nh::Element::Sonic: return rgb(0xe0f0ff);
    case nh::Element::Mind: return rgb(0xf080d0);
    case nh::Element::Radiant: return rgb(0xffe890);
    case nh::Element::Entropy: return rgb(0x9060c0);
    case nh::Element::Cosmic: return rgb(0xb070ff);
    default: return rgb(0xffc060);
  }
}
const char* elementLook(nh::Element e) {
  switch (e) {
    case nh::Element::Fire: return "fire";
    case nh::Element::Cold: return "ice";
    case nh::Element::Shock: return "lightning";
    case nh::Element::Sonic: return "wind";
    case nh::Element::Mind: return "psychic";
    case nh::Element::Radiant: return "radiant";
    case nh::Element::Entropy: return "grave";
    case nh::Element::Cosmic: return "cosmic";
    default: return nh::isPhysical(e) ? "" : "energy";
  }
}

// The ground under whoever is being placed. Height comes with the position itself.
class Ground final : public nh::Environment {
 public:
  float depth = 0;
  float waterDepth(float, float) const override { return depth; }
  float groundHeight(float, float) const override { return -1000; }
};

// A PowerDef and what it stands for in the rules.
struct Link {
  PowerDef look;
  nh::DefId power = nh::kNone, weapon = nh::kNone;
};

class Rules final : public CombatRules {
 public:
  Rules(const nh::Database& db, const std::vector<DataBlock>& looks, uint64_t seed, std::vector<std::string>& errors) : db_(db), world_(db, config(seed), &ground_) {
    for (int a = 0; a < 32; a++) for (int b = a + 1; b < 32; b++) world_.setHostile(a, b, a != kCivilians && b != kCivilians && !(b == kPolice && a == kHeroes) && !(a == kPolice && b == kHunters));   // as hostile() in game/game.h
    for (auto& b : looks) readLook(b, errors);
  }

  CombatId add(const Fighter& f) override {
    nh::DefId d = db_.units.find(f.rules);
    if (d == nh::kNone) d = 0;
    return adopt(world_.spawn(d, f.team, out(f.pos)));
  }

  void renew(CombatId id, const Fighter& f) override {
    const nh::UnitId old = bodies_[size_t(id)].unit;
    ids_.erase(old);
    world_.remove(old);
    const CombatId made = add(f);
    bodies_[size_t(id)] = std::move(bodies_[size_t(made)]);
    bodies_.pop_back();
    ids_[bodies_[size_t(id)].unit] = id;
  }

  Vitals vitals(CombatId id) const override {
    Vitals v;
    const Body& b = bodies_[size_t(id)];
    const nh::Unit* u = world_.get(b.unit);
    v.maxHealth = b.maxHealth;
    v.bleedOutMax = db_.rules.bleed_out_seconds * world_.bleedOutScale();
    v.team = b.team;
    if (!u || (u->life != nh::Life::Active && u->life != nh::Life::Aboard)) {
      v.down = true;
      if (u && u->life == nh::Life::Downed) v.bleedOut = world_.bleedOutLeft(b.unit);
      return v;
    }
    const nh::StatBlock &now = world_.stats(b.unit), &fresh = db_.units[u->originalDef].stats;
    v.health = std::max(u->hp, 0.f);
    v.maxHealth = std::max(float(now[Stat::Hp]), 1.f);
    v.energy = std::clamp(100 - u->exertion, 0.f, 100.f);
    const bool stuck = u->flags & nh::bit(Flag::NoMove);
    auto pace = [&](Stat s) { return stuck ? 0 : std::max(.1f, float(now[s]) * float(std::max(10, 100 + now[Stat::SpeedPct])) / std::max(1.f, float(fresh[s]) * float(std::max(10, 100 + fresh[Stat::SpeedPct])))); };
    v.speed = pace(Stat::Speed);
    v.flySpeed = pace(Stat::FlySpeed);
    v.size = u->height / db_.units[u->originalDef].height;
    v.team = u->team;
    v.stunned = u->flags & nh::bit(Flag::NoAct);
    v.fleeing = u->routed;
    for (auto& s : world_.statusesOf(b.unit)) { v.burning |= s.def == burning_; v.shielded |= std::find(shields_.begin(), shields_.end(), s.def) != shields_.end(); }
    return v;
  }
  std::vector<std::string> conditions(CombatId id) const override {
    std::vector<std::string> names;
    for (auto& s : world_.statusesOf(bodies_[size_t(id)].unit)) names.push_back(db_.statuses[s.def].name);
    return names;
  }
  std::vector<std::string> statuses(CombatId id) const override {
    std::vector<std::string> ids;
    for (auto& s : world_.statusesOf(bodies_[size_t(id)].unit)) ids.push_back(db_.statuses[s.def].id);
    return ids;
  }
  std::vector<std::string> injuries(CombatId id) const override {
    std::vector<std::string> ids;
    for (auto& s : world_.statusesOf(bodies_[size_t(id)].unit)) if (db_.statuses[s.def].injury) ids.push_back(db_.statuses[s.def].id);
    return ids;
  }
  std::string statusName(const std::string& s) const override { const nh::DefId d = db_.statuses.find(s); return d == nh::kNone ? s : db_.statuses[d].name; }
  bool canSuffer(CombatId id, const std::string& injury) const override {
    const nh::DefId d = db_.statuses.find(injury);
    const nh::Unit* u = world_.get(unitOf(id));
    if (d == nh::kNone || !u) return false;
    const nh::Flags f = db_.units[u->originalDef].baked;
    return !(f & db_.statuses[d].immuneFlags) && (!db_.statuses[d].only || (f & db_.statuses[d].only));
  }
  bool give(CombatId id, const std::string& status, float seconds, int stacks) override {
    const nh::DefId d = db_.statuses.find(status);
    bool on = d != nh::kNone;
    for (int i = 0; i < stacks && on; i++) on = world_.applyStatus(unitOf(id), d, seconds);
    collect();
    return on;
  }
  void take(CombatId id, const std::string& status) override { if (const nh::DefId d = db_.statuses.find(status); d != nh::kNone) { world_.removeStatus(unitOf(id), d); collect(); } }
  void restore(CombatId id) override { world_.restore(unitOf(id)); }
  bool revive(CombatId id, CombatId by, float healthShare) override {
    const bool ok = world_.revive(unitOf(id), by >= 0 ? unitOf(by) : 0, healthShare);
    if (ok) collect();
    return ok;
  }
  void setBleedOutScale(float scale) override { world_.setBleedOutScale(scale); }
  int worth(CombatId id) const override { const nh::Unit* u = world_.get(unitOf(id)); return u ? db_.units[u->originalDef].value : 0; }
  std::vector<std::string> scenes() const override {
    std::vector<std::string> ids;
    for (auto& s : world_.scenes()) ids.push_back(db_.scenes[s.def].id);
    return ids;
  }
  std::vector<FieldView> fields() const override {
    std::vector<FieldView> v;
    for (auto& f : world_.fields()) v.push_back({in(f.pos), f.radius, db_.fields[f.def].id});
    return v;
  }

  // Those with no [power] block of their own have a plain look, made from their element.
  const PowerDef* power(const std::string& id) const override {
    if (auto i = looks_.find(id); i != looks_.end()) return &i->second.look;
    const nh::DefId p = db_.powers.find(id);
    return p == nh::kNone ? nullptr : const_cast<Rules*>(this)->lookForPower(p);
  }
  const PowerDef* arsenal(CombatId id, int slot) const override { const Body& b = bodies_[size_t(id)]; return slot < 0 ? b.basic : slot < int(b.powers.size()) ? b.powers[size_t(slot)] : nullptr; }
  std::string nameOf(const std::string& unit) const override { const nh::DefId d = db_.units.find(unit); return d == nh::kNone ? unit : db_.units[d].name; }
  float heightOf(const std::string& unit) const override { const nh::DefId d = db_.units.find(unit); return d == nh::kNone ? 1.8f : db_.units[d].height; }

  float cooldownLeft(CombatId id, const PowerDef& p) const override {
    const Link& l = link(p);
    const Body& b = bodies_[size_t(id)];
    if (l.power != nh::kNone) return world_.cooldownLeft(b.unit, l.power);
    if (shoots(l)) return world_.gun(b.unit, l.weapon).readyIn;
    auto i = b.weaponReady.find(l.weapon);
    return i == b.weaponReady.end() || i->second <= world_.tick() ? 0 : float(i->second - world_.tick()) / kTicks;
  }
  bool canUse(CombatId id, const PowerDef& p) const override {
    const Link& l = link(p);
    const nh::UnitId u = bodies_[size_t(id)].unit;
    if (l.power != nh::kNone) return world_.canUsePower(u, l.power);
    if (shoots(l)) return world_.canFire(u, l.weapon);
    const nh::Unit* x = world_.get(u);
    return x && x->life == nh::Life::Active && !(x->flags & nh::bit(Flag::NoAct)) && cooldownLeft(id, p) <= 0;
  }
  int spend(CombatId id, const PowerDef& p) override {
    if (!canUse(id, p)) return 0;
    const Link& l = link(p);
    Body& b = bodies_[size_t(id)];
    if (l.power != nh::kNone) { const float level = world_.payForPower(b.unit, l.power); collect(); return level != -1 ? p.count : 0; }  // -2: switched itself off
    if (shoots(l)) { const int rounds = world_.fired(b.unit, l.weapon); collect(); return rounds; }
    const float haste = float(std::max(20, 100 + world_.stats(b.unit)[Stat::Haste])) * .01f;
    b.weaponReady[l.weapon] = world_.tick() + uint32_t(std::max(1.f, p.cooldown / haste * kTicks));
    return p.count;
  }
  float scatter(CombatId id, const PowerDef& p, int round) const override {
    const Link& l = link(p);
    return shoots(l) ? world_.scatter(unitOf(id), l.weapon, round) * kPi / 180 : p.spread;
  }
  bool locked(CombatId id, const PowerDef& p, CombatId target) override {
    const Link& l = link(p);
    if (!shoots(l) || db_.weapons[l.weapon].lock <= 0) return true;
    const float k = world_.aimAt(unitOf(id), l.weapon, unitOf(target));
    collect();
    return k >= 1;
  }
  void nearMiss(CombatId target, CombatId src, const PowerDef& p) override { if (const Link& l = link(p); shoots(l)) { world_.nearMiss(unitOf(target), l.weapon, unitOf(src)); collect(); } }
  bool decoyed(CombatId target) override { const bool yes = world_.decoyed(unitOf(target)); collect(); return yes; }
  bool shotDown(const PowerDef& p, int team, Vec3 at) override {
    const Link& l = link(p);
    if (!shoots(l)) return false;
    const bool yes = world_.tryIntercept(out(at), team, l.weapon);
    collect();
    return yes;
  }
  void caught(CombatId id, const PowerDef& p, bool lost) override { if (const Link& l = link(p); shoots(l)) { world_.caught(unitOf(id), l.weapon, lost); collect(); } }
  void rush(CombatId src, CombatId dst, Vec3 v) override { world_.rushHits(unitOf(src), unitOf(dst), {v.x, v.z, v.y}); collect(); }

  void hit(CombatId src, CombatId dst, const PowerDef& p, Vec3 from, float strength, bool surprise) override {
    const Link& l = link(p);
    const nh::UnitId a = unitOf(src), t = unitOf(dst);
    if (l.power != nh::kNone && a == t && db_.powers[l.power].delivery == nh::Delivery::Self) return;  // paying for it did it
    if (l.power != nh::kNone) world_.powerHits(a, l.power, t, out(from), std::max(0.f, world_.powerLevel(a, l.power)), strength, surprise);
    else if (l.weapon != nh::kNone) world_.weaponHits(a, l.weapon, t, out(from), strength, surprise);
    collect(p.push);
  }
  void landed(CombatId src, const PowerDef& p, Vec3 at) override {
    const Link& l = link(p);
    const nh::UnitId a = unitOf(src);
    if (l.power != nh::kNone) world_.powerLands(a, l.power, out(at), std::max(0.f, world_.powerLevel(a, l.power)));
    else if (l.weapon != nh::kNone) world_.weaponLands(a, l.weapon, out(at));
    collect();
  }
  void worldDamage(CombatId dst, CombatId src, float amount) override { world_.damageFromWorld(unitOf(dst), amount, nh::Element::Blunt, unitOf(src)); collect(); }

  Grip grip(CombatId id, const Lump& l) const override { const nh::Grip g = world_.grip(unitOf(id), prop(l)); return {g.can, g.load, g.throwSpeed}; }
  bool hold(CombatId id, const Lump& l) override { const bool ok = world_.hold(unitOf(id), prop(l), false); collect(); return ok; }
  void drop(CombatId id) override { world_.drop(unitOf(id)); }
  void lumpHits(CombatId src, CombatId dst, const Lump& l, Vec3 from, float speed, bool thrown, float strength, bool surprise) override { world_.propHits(unitOf(src), prop(l), unitOf(dst), out(from), speed, thrown, strength, surprise); collect(); }
  void lumpLands(CombatId src, const Lump& l, Vec3 at) override { world_.propLands(unitOf(src), prop(l), out(at)); collect(); }
  bool board(CombatId who, CombatId machine) override {
    const nh::Unit* m = world_.get(unitOf(machine));
    if (!m) return false;
    world_.setPosition(unitOf(who), m->pos, m->facing);   // the engine has seen to it that they are close enough
    const bool ok = world_.board(unitOf(who), unitOf(machine));
    collect();
    return ok;
  }
  void leave(CombatId who) override { world_.leaveVehicle(unitOf(who)); collect(); }
  int wrest(CombatId who, CombatId machine) override { return world_.wrest(unitOf(who), unitOf(machine)); }
  void setTeam(CombatId id, int team) override { world_.setTeam(unitOf(id), team); }
  bool startTravel(CombatId id, const std::string& travel) override {
    const nh::DefId t = db_.travels.find(travel);
    const bool ok = t != nh::kNone && world_.startTravel(unitOf(id), t);
    collect();
    return ok;
  }
  void endTravel(CombatId id, bool cut) override { world_.endTravel(unitOf(id), cut); collect(); }
  float fuel(CombatId id) const override { const nh::Unit* u = world_.get(unitOf(id)); return u ? u->fuel : 0; }

  void place(CombatId id, Vec3 pos, float yaw, bool flying, bool diving, float depth) override {
    const nh::UnitId n = bodies_[size_t(id)].unit;
    const nh::Unit* u = world_.get(n);
    if (!u || u->life != nh::Life::Active) return;
    ground_.depth = depth;
    if (u->airborne != flying) world_.setFlying(n, flying);
    if (u->diving != diving) world_.setDiving(n, diving);
    const Vec3 f = yawDir(yaw);
    world_.setPosition(n, out(pos), std::atan2(f.z, f.x));
    ground_.depth = 0;
  }
  void tick() override { world_.step(); collect(); }
  std::vector<CombatEvent> takeEvents() override { return std::exchange(events_, {}); }

 private:
  static constexpr int kTicks = 30, kHeroes = 0, kCivilians = 3, kPolice = 4, kHunters = 5;
  struct Body {
    nh::UnitId unit = 0;
    int team = 0;
    float maxHealth = 1;
    const PowerDef* basic = nullptr;
    std::vector<const PowerDef*> powers;
    std::map<nh::DefId, uint32_t> weaponReady;
  };

  static nh::World::Config config(uint64_t seed) {
    nh::World::Config c;
    c.seed = seed; c.extent = 200; c.moveUnits = c.flingBodies = c.flyShots = false; c.ticksPerSecond = kTicks; c.maxUnits = 1024;
    return c;
  }
  // The rules measure z upwards, with the middle of the map at zero.
  static nh::Vec3 out(Vec3 p) { return {p.x - 128, p.z - 128, p.y}; }
  static Vec3 in(nh::Vec3 p) { return {p.x + 128, p.z, p.y + 128}; }
  static Vec3 direction(nh::Vec3 v) { return {v.x, v.z, v.y}; }

  nh::Prop prop(const Lump& l) const { return {l.tonnes, l.metres, db_.materials.find(l.material)}; }
  nh::UnitId unitOf(CombatId id) const { return id < 0 ? 0 : bodies_[size_t(id)].unit; }
  CombatId bodyOf(nh::UnitId u) const { auto i = ids_.find(u); return i == ids_.end() ? -1 : i->second; }
  const Link& link(const PowerDef& p) const { return looks_.at(p.id); }
  bool shoots(const Link& l) const { return l.weapon != nh::kNone && db_.weapons[l.weapon].range > 0; }

  CombatId adopt(nh::UnitId u) {
    const CombatId id = CombatId(bodies_.size());
    Body b;
    b.unit = u;
    if (const nh::Unit* x = world_.get(u)) {
      const nh::UnitDef& d = db_.units[x->def];
      b.team = x->team;
      b.maxHealth = std::max(float(world_.stats(u)[Stat::Hp]), 1.f);
      // Prefer a ranged weapon as the basic attack: it also works up close.
      nh::DefId w = nh::kNone;
      for (nh::DefId i : d.weapons) if (w == nh::kNone || (db_.weapons[i].range > 0 && db_.weapons[w].range <= 0)) w = i;
      if (w != nh::kNone) b.basic = lookForWeapon(w, d.height);
      for (nh::DefId p : world_.powersOf(u)) if (db_.powers[p].ai != nh::AiUse::Never) b.powers.push_back(lookForPower(p));
      world_.setStance(u, nh::Stance::HoldFire);
      world_.setManualPowers(u, true);
    }
    bodies_.push_back(std::move(b));
    ids_[u] = id;
    return id;
  }

  void readLook(const DataBlock& b, std::vector<std::string>& errors) {
    static const std::pair<const char*, PowerShape> shapes[] = {
        {"strike", PowerShape::Strike}, {"bolt", PowerShape::Bolt}, {"beam", PowerShape::Beam}, {"chain", PowerShape::Chain}, {"cone", PowerShape::Cone}, {"burst", PowerShape::Burst},
        {"storm", PowerShape::Storm}, {"dash", PowerShape::Dash}, {"leapslam", PowerShape::LeapSlam}, {"hurl", PowerShape::Hurl}, {"ward", PowerShape::Ward}};
    if (b.type != "power") { errors.push_back(b.where + ": unknown block type '" + b.type + "'"); return; }
    Link l;
    const std::string rule = b.str("rule", b.id);
    l.power = db_.powers.find(rule);
    if (l.power == nh::kNone) l.weapon = db_.weapons.find(rule);
    if (l.power != nh::kNone) l.look = describePower(l.power);
    else if (l.weapon != nh::kNone) l.look = describeWeapon(l.weapon, 1.8f);
    else errors.push_back(b.where + ": no power or weapon called '" + rule + "' in the combat rules");
    PowerDef& p = l.look;
    p.id = b.id; p.rule = rule;
    p.name = b.str("name", p.name);
    p.hint = b.str("hint", p.hint);
    if (const std::string* s = b.find("shape")) {
      bool known = false;
      for (auto& [n, v] : shapes) if (*s == n) { p.shape = v; known = true; }
      if (!known) errors.push_back(b.where + ": unknown shape '" + *s + "'");
    }
    p.range = b.num("range", p.range); p.radius = b.num("radius", p.radius); p.push = b.num("push", p.push); p.force = b.num("force", p.force);
    p.speed = b.num("speed", p.speed); p.windup = b.num("windup", p.windup); p.spread = b.num("spread", p.spread); p.count = b.integer("count", p.count); p.arc = b.num("arc", p.arc);
    p.burstGap = b.num("burst_gap", p.burstGap); p.homing = b.num("homing", p.homing * 180 / kPi) * kPi / 180; p.curve = b.num("curve", p.curve * 180 / kPi) * kPi / 180; p.fuse = b.num("fuse", p.fuse);
    p.pierce = b.integer("pierce", p.pierce); p.bounces = b.integer("bounces", p.bounces); p.returns = b.flag("returns", p.returns); p.look = b.str("look", p.look);
    p.heavy = b.flag("heavy", p.heavy); p.torpedo = b.flag("torpedo", p.torpedo); p.color = b.color("color", p.color); p.fx = b.str("fx", p.fx); p.shout = b.str("shout");
    looks_[p.id] = l;
  }

  // A power nobody has written a look for still gets a sensible one.
  PowerDef describePower(nh::DefId id) const {
    const nh::PowerDef& d = db_.powers[id];
    PowerDef p;
    p.id = p.rule = d.id; p.name = d.name; p.hint = d.text.empty() ? nh::describe(db_, d) : d.text;
    p.range = d.range.at(0); p.radius = d.radius.at(0); p.speed = std::max(d.speed, 20.f); p.windup = std::min(d.cast, .6f);
    p.count = std::max(1, int(d.count.at(0))); p.cooldown = d.cooldown; p.cost = d.exertion * db_.rules.power_exertion;
    p.color = elementColor(d.element); p.fx = d.id + ", " + elementLook(d.element); p.heavy = d.exertion >= 12;
    bool blink = false;
    for (auto& e : d.effects) {
      blink |= e.op == nh::Op::Blink;
      if (e.op == nh::Op::Structure) p.force = std::max(p.force, std::min(20 + e.amount.at(0) * .5f, 180.f));
      if (e.op == nh::Op::Damage && !e.onSelf && d.element != nh::Element::Mind && d.element != nh::Element::Poison) p.force = std::max(p.force, e.amount.at(0));
    }
    const bool friendly = d.target == nh::Targeting::Ally || d.target == nh::Targeting::Self || d.target == nh::Targeting::Fallen;
    p.fallen = d.target == nh::Targeting::Fallen;
    switch (d.delivery) {
      case nh::Delivery::Self: case nh::Delivery::Touch: case nh::Delivery::Strike: p.shape = friendly ? PowerShape::Ward : PowerShape::Strike; if (friendly) p.radius = 0; break;
      case nh::Delivery::Bolt: p.shape = PowerShape::Bolt; if (p.count > 2) p.spread = .12f; break;
      case nh::Delivery::Beam: p.shape = PowerShape::Beam; p.radius = std::max(p.radius, .6f); break;
      case nh::Delivery::Chain: p.shape = PowerShape::Chain; break;
      case nh::Delivery::Cone: p.shape = PowerShape::Cone; p.radius = p.range; break;
      case nh::Delivery::Burst: p.shape = PowerShape::Bolt; p.count = 1; p.arc = 14; break;
      case nh::Delivery::Rain: p.shape = PowerShape::Storm; p.radius = std::max(p.radius, 4.f); p.count = std::max(p.count, 6); break;
      case nh::Delivery::Charge: p.shape = PowerShape::Dash; p.speed = 55; p.radius = std::max(p.radius, 1.6f); break;
      case nh::Delivery::Battlefield: p.radius = 90; [[fallthrough]];
      case nh::Delivery::Nova: p.shape = friendly ? PowerShape::Ward : PowerShape::Burst; p.range = p.radius; break;
    }
    if (blink) { p.shape = PowerShape::LeapSlam; p.speed = 60; p.radius = std::max(d.radius.at(0), 1.f); p.range = std::max(d.range.at(0), 12.f); }
    return p;
  }
  PowerDef describeWeapon(nh::DefId id, float height) const {
    const nh::WeaponDef& w = db_.weapons[id];
    PowerDef p;
    p.id = p.rule = w.id; p.name = w.name; p.cooldown = w.rate; p.force = w.structure;
    p.color = elementColor(w.element); p.fx = elementLook(w.element);
    p.torpedo = w.underwater;
    p.windup = std::min(.25f * w.rate, .3f) * std::min(std::sqrt(height / 1.8f), 1.6f);
    if (w.range > 0) {
      // Real rounds are too quick to see. These are as fast as a comic can draw them. Ranges are
      // halved to fit the city, so guided missiles fly slower and turn tighter to match.
      p.burstGap = w.burstGap; p.homing = w.homing * 2 * kPi / 180; p.curve = w.curve * kPi / 180; p.fuse = w.fuse; p.pierce = w.pierce; p.bounces = w.bounces;
      p.returns = w.returns; p.indirect = w.indirect; p.topAttack = w.topAttack; p.arc = w.gravity * 20; p.minRange = w.minRange * .5f; p.look = w.look;
    }
    if (w.range > 0) { p.shape = PowerShape::Bolt; p.range = w.range * .5f; p.radius = w.blast; p.count = w.shots; p.speed = w.speed > 0 && w.speed < 180 ? w.speed : 180; if (w.homing > 0) p.speed = std::min(p.speed, 45.f); p.spread = .04f; if (w.look != "bolt" || p.fx.empty()) p.fx = "weapon_" + w.look; }
    else { p.shape = PowerShape::Strike; p.range = w.reach; p.radius = std::max(1.f, height * .15f); }
    return p;
  }
  const PowerDef* lookForPower(nh::DefId id) {
    const std::string& name = db_.powers[id].id;
    for (auto& l : looks_) if (l.second.power == id) return &l.second.look;
    return &(looks_[name] = {describePower(id), id, nh::kNone}).look;
  }
  const PowerDef* lookForWeapon(nh::DefId id, float height) {
    for (auto& l : looks_) if (l.second.weapon == id) return &l.second.look;
    const std::string name = "weapon " + db_.weapons[id].id;
    Link l{describeWeapon(id, height), nh::kNone, id};
    l.look.id = name;
    return &(looks_[name] = l).look;
  }

  void collect(float push = 1) {
    using T = nh::EventType;
    if (world_.events().empty()) return;
    const std::vector<nh::Event> all = world_.events();
    world_.clearEvents();
    for (auto& e : all) {
      CombatEvent c{CombatEvent::Message, bodyOf(e.target), bodyOf(e.source), e.value, {}, {}, false};
      if (const char* cue = e.type == T::LockOn ? "event_lock_on" : e.type == T::Decoy ? "event_decoy" : e.type == T::Jam ? "event_jam" : e.type == T::Reload ? "event_reload" : nullptr) {
        c.type = CombatEvent::Cue; c.text = cue;
        if (e.type != T::LockOn) c.target = c.source;
        if (c.target >= 0) events_.push_back(c);
        continue;
      }
      const bool self = e.type == T::Routed || e.type == T::Rallied || e.type == T::Surrendered || e.type == T::Exhausted || e.type == T::Falling || e.type == T::Travel;
      if (self) c.target = c.source;
      if (e.type == T::Spawn) {
        if (!spawning(e.source)) continue;
        adopt(e.source);
        c.type = CombatEvent::Summoned; c.target = bodyOf(e.source); c.vec = in(e.pos); c.text = db_.units[e.ref].id;
        events_.push_back(c);
        continue;
      }
      if (e.type == T::Reaction) {
        c.type = CombatEvent::Reaction; c.vec = in(e.pos); c.text = db_.reactions[e.ref].id; c.amount = std::max(e.radius, 1.f);
        events_.push_back(c);
        continue;
      }
      if (c.target < 0) continue;
      switch (e.type) {
        case T::Hit: c.type = CombatEvent::Damage; break;
        case T::Heal: c.type = CombatEvent::Heal; break;
        case T::Miss: c.type = CombatEvent::Miss; c.text = "MISS"; break;
        case T::Blocked: c.type = CombatEvent::Miss; c.text = "TINK"; break;
        case T::Negated: c.type = CombatEvent::Miss; c.text = e.value == 3 ? "LUCKY!" : e.value == 4 ? "REFLECTED" : e.value == 5 ? "RESISTED" : "DODGE"; break;
        case T::StatusOn: c.type = CombatEvent::Status; c.text = db_.statuses[e.ref].name; c.bad = !db_.statuses[e.ref].boon; break;
        case T::Injury: c.text = db_.statuses[e.ref].name; break;
        case T::Exhausted: c.text = "Exhausted"; break;
        case T::Routed: c.text = "Flees!"; break;
        case T::Rallied: c.text = "Rallies!"; break;
        case T::Surrendered: c.type = CombatEvent::Down; c.text = "I give up!"; break;
        case T::Downed: case T::Died: c.type = CombatEvent::Down; break;
        case T::Revived: c.type = CombatEvent::Revived; break;
        case T::Travel: if (e.value > 0) continue; c.type = CombatEvent::TravelCut; break;
        case T::Falling: c.type = CombatEvent::Fall; c.vec = direction(e.vel); break;
        case T::Knockback: c.type = CombatEvent::Knockback; c.vec = direction(e.vel) * push; break;
        default: continue;
      }
      events_.push_back(std::move(c));
    }
  }
  bool spawning(nh::UnitId u) const { return world_.get(u) && !ids_.count(u); }

  const nh::Database& db_;
  Ground ground_;
  nh::World world_;
  const nh::DefId burning_ = db_.statuses.find("burning");
  const std::vector<nh::DefId> shields_ = [this] { std::vector<nh::DefId> v; for (const char* s : {"force_field", "bubble", "fire_shield", "frost_shield", "shock_shield", "stone_skin", "iron_skin", "guarded"}) v.push_back(db_.statuses.find(s)); return v; }();
  std::vector<Body> bodies_;
  std::map<nh::UnitId, CombatId> ids_;
  std::map<std::string, Link> looks_;      // a map, so that pointers into it stay good
  std::vector<CombatEvent> events_;
};

}  // namespace

std::unique_ptr<CombatRules> makeRules(const nh::Database& db, const std::vector<DataBlock>& looks, uint64_t seed, std::vector<std::string>& errors) { return std::make_unique<Rules>(db, looks, seed, errors); }

}  // namespace neo
