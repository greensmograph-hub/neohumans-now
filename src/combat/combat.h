// The boundary between the engine and the combat rules.
//
// The engine owns where things are: positions, movement, line of sight, flying bodies, broken
// walls. The rules own what a hit means: health, energy, cooldowns, damage, statuses. The engine
// finds who is hit and asks the rules; the rules answer with events for the engine to act out.
//
// PlaceholderRules is a stand-in. The Dominions-style rules (top-level combat/ folder) replace it
// through an adapter that implements CombatRules; nothing in game/ or client/ has to change.
#pragma once
#include <memory>
#include <string>
#include <vector>
#include "core/datafile.h"

namespace neo {

using CombatId = int;

// How a power works in the world. The engine has one piece of code per shape (game/powers.cpp).
enum class PowerShape {
  Strike,    // hit one target in reach, with force
  Bolt,      // a projectile that travels, then bursts
  Beam,      // a piercing line that cuts through walls
  Cone,      // everything in front of the user
  Burst,     // everything around the user
  Storm,     // repeated blasts on a far spot
  Dash,      // rush to a spot, hitting everyone on the way
  LeapSlam,  // jump to a spot and burst on landing
  Hurl,      // pick up the nearest car, lamp post or person and throw it
  Ward,      // protect yourself and nearby friends
};

struct PowerDef {
  std::string id, name, hint;
  PowerShape shape = PowerShape::Strike;
  float damage = 10, range = 2, radius = 1, cooldown = 1, cost = 0;
  float knockback = 0;     // metres per second given to a person-sized target
  float force = 0;         // strength against walls, compared with Material::strength
  float speed = 40;        // of the projectile, dash or leap
  float windup = .12f;     // seconds before it takes effect
  float spread = 0;        // aiming error, radians
  int count = 1;           // shots per use, or strikes in a storm
  bool torpedo = false;    // runs under water, and only there
  float arc = 0;           // 0 flies straight; more lobs
  std::string status;      // burn, stun, slow, shield
  float statusTime = 0;
  Color color = rgb(0xffc060);
  std::string fx;          // how it looks: fire, energy, lightning, bullet, rocket, wind, ice
  std::string shout;       // comic lettering on a solid hit
};

struct CombatStats { float health = 100, energy = 100, armor = 0, regen = 0, energyRegen = 12, mass = 80; std::vector<std::string> powers; };

struct Vitals {
  float health = 0, maxHealth = 1, energy = 0, maxEnergy = 1;
  bool down = false, stunned = false, shielded = false, burning = false, slowed = false;
};

struct CombatEvent {
  enum Type { Damage, Heal, Status, Down, Knockback } type;
  CombatId target = -1, source = -1;
  float amount = 0;        // damage, healing, or knockback speed
  Vec3 dir;                // knockback direction
  std::string status;
};

class CombatRules {
 public:
  virtual ~CombatRules() = default;
  virtual CombatId add(const CombatStats& s) = 0;
  virtual void remove(CombatId id) = 0;
  virtual Vitals vitals(CombatId id) const = 0;

  virtual const PowerDef* power(const std::string& id) const = 0;
  virtual float cooldownLeft(CombatId id, const std::string& power) const = 0;
  virtual bool canUse(CombatId id, const PowerDef& p) const = 0;
  virtual void spend(CombatId id, const PowerDef& p) = 0;       // pays the cost and starts the cooldown

  // The engine found that this power touched this target. strength is 0..1 (falls off with distance).
  virtual void hit(CombatId source, CombatId target, const PowerDef& p, Vec3 dir, float strength, bool ambush) = 0;
  // Harm from the world itself: being thrown into a wall, a falling building, a car blast.
  virtual void worldDamage(CombatId target, CombatId source, float amount) = 0;
  virtual void ward(CombatId source, CombatId target, const PowerDef& p) = 0;

  virtual void tick(float dt) = 0;
  virtual std::vector<CombatEvent> takeEvents() = 0;
};

std::unique_ptr<CombatRules> makePlaceholderRules(const std::vector<DataBlock>& powerData, uint64_t seed, std::vector<std::string>& errors);

}  // namespace neo
