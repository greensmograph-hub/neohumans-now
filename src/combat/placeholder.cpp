// Deliberately simple stand-in rules: health, energy, cooldowns, four statuses.
#include <map>
#include <utility>
#include "combat/combat.h"
#include "core/random.h"

namespace neo {
namespace {

struct Fighter {
  CombatStats s;
  float hp = 0, en = 0;
  float burn = 0, stun = 0, slow = 0, shield = 0;
  CombatId burnSource = -1;
  std::map<std::string, float> cooldowns;
  bool down = false, used = true;
};

class Placeholder final : public CombatRules {
 public:
  Placeholder(const std::vector<DataBlock>& data, uint64_t seed, std::vector<std::string>& errors) : rng_(seed) {
    static const std::pair<const char*, PowerShape> shapes[] = {
        {"strike", PowerShape::Strike}, {"bolt", PowerShape::Bolt}, {"beam", PowerShape::Beam}, {"cone", PowerShape::Cone}, {"burst", PowerShape::Burst},
        {"storm", PowerShape::Storm}, {"dash", PowerShape::Dash}, {"leapslam", PowerShape::LeapSlam}, {"hurl", PowerShape::Hurl}, {"ward", PowerShape::Ward}};
    for (auto& b : data) {
      if (b.type != "power") continue;
      PowerDef p;
      p.id = b.id;
      p.name = b.str("name", b.id);
      p.hint = b.str("hint");
      bool known = false;
      for (auto& [n, s] : shapes) if (b.str("shape") == n) { p.shape = s; known = true; }
      if (!known) errors.push_back(b.where + ": unknown shape '" + b.str("shape") + "'");
      p.damage = b.num("damage", p.damage); p.range = b.num("range", p.range); p.radius = b.num("radius", p.radius);
      p.cooldown = b.num("cooldown", p.cooldown); p.cost = b.num("cost", p.cost); p.knockback = b.num("knockback", p.knockback);
      p.force = b.num("force", p.force); p.speed = b.num("speed", p.speed); p.windup = b.num("windup", p.windup); p.spread = b.num("spread", p.spread);
      p.count = b.integer("count", p.count); p.arc = b.num("arc", p.arc); p.torpedo = b.flag("torpedo"); p.status = b.str("status"); p.statusTime = b.num("status_time", 0);
      p.color = b.color("color", p.color); p.fx = b.str("fx"); p.shout = b.str("shout");
      powers_[p.id] = p;
    }
  }
  CombatId add(const CombatStats& s) override { Fighter f; f.s = s; f.hp = s.health; f.en = s.energy; all_.push_back(f); return CombatId(all_.size() - 1); }
  void remove(CombatId id) override { at(id).used = false; }
  Vitals vitals(CombatId id) const override {
    const Fighter& f = all_[size_t(id)];
    return {std::max(f.hp, 0.f), f.s.health, f.en, f.s.energy, f.down, f.stun > 0, f.shield > 0, f.burn > 0, f.slow > 0};
  }
  const PowerDef* power(const std::string& id) const override { auto i = powers_.find(id); return i == powers_.end() ? nullptr : &i->second; }
  float cooldownLeft(CombatId id, const std::string& p) const override { auto& c = all_[size_t(id)].cooldowns; auto i = c.find(p); return i == c.end() ? 0 : std::max(i->second, 0.f); }
  bool canUse(CombatId id, const PowerDef& p) const override { const Fighter& f = all_[size_t(id)]; return !f.down && f.stun <= 0 && f.en >= p.cost && cooldownLeft(id, p.id) <= 0; }
  void spend(CombatId id, const PowerDef& p) override { at(id).en -= p.cost; at(id).cooldowns[p.id] = p.cooldown; }

  void hit(CombatId src, CombatId dst, const PowerDef& p, Vec3 dir, float strength, bool ambush) override {
    Fighter& t = at(dst);
    if (t.down) return;
    // An open-ended roll, so now and then a hit lands far harder than it should.
    float roll = rng_.range(.8f, 1.2f);
    for (int i = 0; i < 3 && rng_.chance(.08f); i++) roll += .5f;
    if (ambush) roll *= 2.5f;
    damage(t, dst, src, p.damage * strength * roll);
    if (p.status == "burn") { t.burn = std::max(t.burn, p.statusTime); t.burnSource = src; }
    if (p.status == "stun") t.stun = std::max(t.stun, p.statusTime * strength / std::max(1.f, std::cbrt(t.s.mass / 90)));
    if (p.status == "slow") t.slow = std::max(t.slow, p.statusTime);
    if (!p.status.empty() && p.status != "shield") events_.push_back({CombatEvent::Status, dst, src, p.statusTime, {}, p.status});
    if (p.knockback > 0) events_.push_back({CombatEvent::Knockback, dst, src, p.knockback * (.5f + .5f * strength) * (t.shield > 0 ? .4f : 1), dir, {}});
  }
  void worldDamage(CombatId dst, CombatId src, float amount) override { if (!at(dst).down) damage(at(dst), dst, src, amount); }
  void ward(CombatId src, CombatId dst, const PowerDef& p) override {
    Fighter& t = at(dst);
    if (t.down) return;
    t.shield = p.statusTime;
    t.hp = std::min(t.s.health, t.hp + p.damage);
    events_.push_back({CombatEvent::Heal, dst, src, p.damage, {}, {}});
    events_.push_back({CombatEvent::Status, dst, src, p.statusTime, {}, "shield"});
  }
  void tick(float dt) override {
    for (size_t i = 0; i < all_.size(); i++) {
      Fighter& f = all_[i];
      if (!f.used || f.down) continue;
      f.en = std::min(f.s.energy, f.en + f.s.energyRegen * dt);
      f.hp = std::min(f.s.health, f.hp + f.s.regen * dt);
      f.stun -= dt; f.slow -= dt; f.shield -= dt;
      for (auto& c : f.cooldowns) c.second -= dt;
      if (f.burn > 0) { f.burn -= dt; f.hp -= 7 * dt; if (f.hp <= 0) knockOut(f, CombatId(i), f.burnSource); }
    }
  }
  std::vector<CombatEvent> takeEvents() override { return std::exchange(events_, {}); }

 private:
  Fighter& at(CombatId id) { return all_[size_t(id)]; }
  void damage(Fighter& t, CombatId dst, CombatId src, float a) {
    if (t.shield > 0) a *= .3f;
    a = std::max(a - t.s.armor, a * .15f);
    t.hp -= a;
    events_.push_back({CombatEvent::Damage, dst, src, a, {}, {}});
    if (t.hp <= 0) knockOut(t, dst, src);
  }
  void knockOut(Fighter& t, CombatId dst, CombatId src) { if (!t.down) { t.down = true; t.hp = 0; events_.push_back({CombatEvent::Down, dst, src, 0, {}, {}}); } }

  std::vector<Fighter> all_;
  std::map<std::string, PowerDef> powers_;
  std::vector<CombatEvent> events_;
  Rng rng_;
};

}  // namespace

std::unique_ptr<CombatRules> makePlaceholderRules(const std::vector<DataBlock>& d, uint64_t seed, std::vector<std::string>& e) { return std::make_unique<Placeholder>(d, seed, e); }

}  // namespace neo
