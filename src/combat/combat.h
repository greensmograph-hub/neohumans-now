// The boundary between the engine and the combat rules (top-level combat/ folder).
//
// The engine owns where things are: positions, movement, line of sight, flying bodies, broken
// walls. The rules own what a hit means: health, exertion, cooldowns, damage, statuses, nerve.
// The engine finds who is touched and asks the rules; the rules answer with events for the engine
// to act out. Only rules.cpp knows both sides, including that the rules measure z upwards.
#pragma once
#include <memory>
#include <string>
#include <vector>
#include "core/datafile.h"

namespace nh::combat { class Database; }

namespace neo {

using CombatId = int;

// How a power works in the world. The engine has one piece of code per shape (game/powers.cpp).
enum class PowerShape {
  Strike,    // hit one target in reach, with force
  Bolt,      // a projectile that travels, then bursts
  Beam,      // a piercing line that cuts through walls
  Chain,     // jumps from one target to the next
  Cone,      // everything in front of the user
  Burst,     // everything around the user
  Storm,     // repeated blasts on a far spot
  Dash,      // rush to a spot, hitting everyone on the way
  LeapSlam,  // jump to a spot and burst on landing
  Hurl,      // pick up the nearest car, lamp post or person and throw it
  Ward,      // help nearby friends; with no radius, one friend
};

// How a power or weapon moves and looks. What it does to someone is in the rules, under `rule`.
struct PowerDef {
  std::string id, name, hint;
  std::string rule;        // a power or weapon in combat/data or assets/data/battle.def
  PowerShape shape = PowerShape::Strike;
  float range = 2, radius = 1;
  float cooldown = 1, cost = 0;   // from the rules
  float push = 1;          // scales the knockback the rules ask for
  float force = 0;         // strength against walls, compared with Material::strength
  float speed = 40;        // of the projectile, dash or leap
  float windup = .12f;     // seconds before it takes effect
  float spread = 0;        // aiming error, radians
  int count = 1;           // shots per use, strikes in a storm, or links in a chain
  bool torpedo = false;    // runs under water, and only there
  float arc = 0;           // 0 flies straight; more lobs
  // How a round flies, see game/flight.cpp. Angles in radians.
  float burstGap = 0;      // seconds between the rounds of one use; 0 sends them all at once
  float homing = 0, curve = 0;   // turn per second, towards the target and always the same way
  float fuse = 0;          // seconds it lies there before it goes off
  float minRange = 0;
  int pierce = 0, bounces = 0;   // people it passes through, ricochets
  bool returns = false, indirect = false, topAttack = false;  // comes back to the hand; lobbed over walls; dives on the target
  std::string look;        // the kind of round: bullet pellets shell rocket missile grenade bomb torpedo laser flame bolt dart net blade disc rope
  bool heavy = false;      // the user glows while winding up
  bool fallen = false;     // a ward for friends who are down
  Color color = rgb(0xffc060);
  std::string fx;          // how it looks: a [look] in assets/data/effects_powers.txt; "a, b" is b when there is no a
  std::string shout;       // comic lettering on a solid hit
};

struct Fighter {
  std::string rules;       // a unit in the rules' data
  int team = 0;
  Vec3 pos;
};

struct Vitals {
  float health = 0, maxHealth = 1, energy = 0, maxEnergy = 100;
  float bleedOut = 0, bleedOutMax = 30.f;  // seconds left to revive a downed unit before KO
  float speed = 1, flySpeed = 1;    // compared with a fresh, unhurt self
  float size = 1;                   // height compared with the usual
  int team = 0;                     // changes when someone is mind controlled
  bool down = false, stunned = false, shielded = false, burning = false, fleeing = false;
};

// Something picked up, as the rules see it. material is in combat/data/materials.def.
struct Lump { float tonnes = 0, metres = 1; std::string material = "rock"; };
struct Grip {
  bool can = false;
  float load = 0;          // share of the most they can lift
  float throwSpeed = 0;    // metres a second
};

struct CombatEvent {
  enum Type { Damage, Heal, Status, Down, Revived, Knockback, Miss, Fall, Summoned, Message, Reaction, Cue, TravelCut } type;
  CombatId target = -1, source = -1;
  float amount = 0;        // damage or healing
  Vec3 vec;                // Knockback and Fall: velocity. Summoned and Reaction: where.
  std::string text;        // Status, Miss, Message: what to show. Summoned: the unit in the rules' data. Reaction: its id. Cue: an effect to show on the target, such as event_reload.
  bool bad = false;        // Status: harmful
};

// Burning oil, gas, holy ground and so on.
struct FieldView { Vec3 pos; float radius; std::string id; };

class CombatRules {
 public:
  virtual ~CombatRules() = default;
  virtual CombatId add(const Fighter& f) = 0;
  virtual void renew(CombatId id, const Fighter& f) = 0;   // the same body as new: healed, rested, on its feet
  virtual Vitals vitals(CombatId id) const = 0;
  virtual std::vector<std::string> conditions(CombatId id) const = 0;   // names of statuses and injuries
  virtual std::vector<std::string> statuses(CombatId id) const = 0;     // ids, which the effects are named after
  virtual std::vector<std::string> injuries(CombatId id) const = 0;     // ids of lasting harm
  virtual std::string statusName(const std::string& status) const = 0;
  virtual bool canSuffer(CombatId id, const std::string& injury) const = 0;
  // Puts a status or injury on someone standing, or takes it off. seconds 0 is as long as it says; stacks add up.
  virtual bool give(CombatId id, const std::string& status, float seconds = 0, int stacks = 1) = 0;
  virtual void take(CombatId id, const std::string& status) = 0;
  virtual void restore(CombatId id) = 0;                                // full health, after a give that changed how much that is
  virtual bool revive(CombatId id, CombatId by = -1, float healthShare = .35f) = 0;
  virtual void setBleedOutScale(float scale) = 0;
  virtual int worth(CombatId id) const = 0;                             // what beating them is worth
  virtual std::vector<FieldView> fields() const = 0;
  virtual std::vector<std::string> scenes() const = 0;                  // ids of what hangs over the whole battlefield

  virtual const PowerDef* power(const std::string& id) const = 0;       // from powers.txt
  // What a unit without its own list in units.txt uses; slot -1 is the basic attack.
  virtual const PowerDef* arsenal(CombatId id, int slot) const = 0;
  virtual std::string nameOf(const std::string& rulesUnit) const = 0;
  virtual float heightOf(const std::string& rulesUnit) const = 0;

  virtual float cooldownLeft(CombatId id, const PowerDef& p) const = 0;
  virtual bool canUse(CombatId id, const PowerDef& p) const = 0;
  virtual int spend(CombatId id, const PowerDef& p) = 0;                // pays the cost and starts the cooldown; how many rounds to send, 0 if it cannot

  // Shooting. Powers need no lock, stray by their own spread and cannot be decoyed or shot down.
  virtual float scatter(CombatId id, const PowerDef& p, int round) const = 0;    // radians this round may stray
  virtual bool locked(CombatId id, const PowerDef& p, CombatId target) = 0;      // ask every step while aiming
  virtual void nearMiss(CombatId target, CombatId source, const PowerDef& p) = 0;
  virtual bool decoyed(CombatId target) = 0;                                     // ask once as a missile closes in
  virtual bool shotDown(const PowerDef& p, int team, Vec3 at) = 0;               // ask now and then as it flies
  virtual void caught(CombatId id, const PowerDef& p, bool lost) = 0;            // a returning weapon is back, or gone

  // The engine found that this power touched this target. from is where the blow came from,
  // strength falls off with distance, and surprise means the target had not noticed.
  virtual void hit(CombatId source, CombatId target, const PowerDef& p, Vec3 from, float strength, bool surprise) = 0;
  // Once per use, where it landed: fires, gas, summoned creatures.
  virtual void landed(CombatId source, const PowerDef& p, Vec3 at) = 0;
  virtual void rush(CombatId source, CombatId target, Vec3 velocity) = 0;        // one body runs into another
  // Harm from the world itself: a falling building, a car blast, a fall.
  virtual void worldDamage(CombatId target, CombatId source, float amount) = 0;

  // Picking things up. Holding something slows the holder through Vitals::speed. What a held object
  // stops and how it wears is the engine's business (game/carry.cpp).
  virtual Grip grip(CombatId id, const Lump& l) const = 0;
  virtual bool hold(CombatId id, const Lump& l) = 0;
  virtual void drop(CombatId id) = 0;
  // One contact with something swung (or thrown, at speed).
  virtual void lumpHits(CombatId source, CombatId target, const Lump& l, Vec3 from, float speed, bool thrown, float strength, bool surprise) = 0;
  virtual void lumpLands(CombatId source, const Lump& l, Vec3 at) = 0;  // once, where it breaks: burning petrol and so on
  // Machines: units with seats. The first aboard drives, and lends the machine their skill and nerve;
  // an empty one does nothing. Who is where, and how they got there, is game/machines.cpp.
  virtual bool board(CombatId who, CombatId machine) = 0;
  virtual void leave(CombatId who) = 0;
  virtual int wrest(CombatId who, CombatId machine) = 0;                // one heave at the hatch; above 0 the thief is winning
  virtual void setTeam(CombatId id, int team) = 0;
  // Ways of getting about: [travel] in the rules' data. Once per journey; a TravelCut event means a
  // blow, a hold, exhaustion or an empty tank ended it.
  virtual bool startTravel(CombatId id, const std::string& travel) = 0;
  virtual void endTravel(CombatId id, bool cutShort) = 0;
  virtual float fuel(CombatId id) const = 0;     // share of a tank left, for thrusters

  // Where the body is now. Call once a tick, before tick().
  virtual void place(CombatId id, Vec3 pos, float yaw, bool flying, bool diving, float waterDepth) = 0;
  virtual void tick() = 0;
  virtual std::vector<CombatEvent> takeEvents() = 0;
};

// db must outlive the rules. looks is assets/data/powers.txt.
std::unique_ptr<CombatRules> makeRules(const nh::combat::Database& db, const std::vector<DataBlock>& looks, uint64_t seed, std::vector<std::string>& errors);

}  // namespace neo
