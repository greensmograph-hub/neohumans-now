// Everything the .def files can define, and the Database that loads them.
#pragma once
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "combat/types.h"

namespace nh::combat {

// A number that grows with power level: "14+2L" in data.
struct Scaled {
    float base = 0, per = 0;
    float at(float level) const { return base + per * level; }
};

#define NH_OPS(X) \
    X(Damage, "damage") X(Drain, "drain") X(Heal, "heal") X(Repair, "repair") \
    X(Refresh, "refresh") X(Exert, "exert") X(Charge, "charge") X(ApplyStatus, "status") \
    X(Cleanse, "cleanse") X(Strip, "strip") X(Knock, "knock") X(Launch, "launch") X(Pull, "pull") \
    X(Throw, "throw") X(Blink, "blink") X(Summon, "summon") X(Raise, "raise") X(MakeField, "field") \
    X(Fear, "fear") X(Frighten, "frighten") X(Rally, "rally") X(Transform, "transform") \
    X(Revive, "revive") X(Structure, "structure") X(Injure, "injure") X(BeginScene, "scene") \
    X(CastPower, "power") X(Link, "link") X(Interrupt, "interrupt") X(Mirror, "afterimages")
enum class Op : uint8_t {
#define X(a, n) a,
    NH_OPS(X)
#undef X
    Count
};

// How a target may shrug an effect off.
enum class Save : uint8_t { None, Will, Evade, Might, Resolve };
enum class Armour : uint8_t { Full, Half, Ignore };

struct Effect {
    Op op = Op::Damage;
    Element element = Element::Blunt;
    Armour armour = Armour::Full;
    Save save = Save::None;
    bool half = false;    // a successful save halves damage instead of stopping it
    bool onSelf = false;  // lands on the user instead of the target
    bool hostile = false; // summons turn on everyone
    bool area = false;    // hits everyone within radius of the target
    int8_t pen = 0;
    uint8_t chance = 100;
    DefId ref = kNone;
    Scaled amount, radius, seconds;  // seconds.base < 0 means permanent
    Flags only = 0, without = 0;     // target filters
    uint32_t tags = 0;
};

#define NH_TRIGGERS(X) \
    X(Strike, "strike") X(Struck, "struck") X(Hurt, "hurt") X(Kill, "kill") X(Down, "down") \
    X(AllyDown, "ally_down") X(Round, "round") X(Spawn, "spawn") X(LowHealth, "low_health") \
    X(Cast, "cast") X(Dodge, "dodge") X(Expire, "expire") X(Land, "land") X(Shoot, "shoot")
enum class Trigger : uint8_t {
#define X(a, n) a,
    NH_TRIGGERS(X)
#undef X
    Count
};
struct Triggered { Trigger when; Effect effect; };
enum class Side : uint8_t { Enemy, Ally, Any };
struct Aura { float radius = 0; Side side = Side::Enemy; Effect effect; };

// A Kit is the universal building block. Traits, statuses, injuries, gear and
// scenes are all Kits with a few extra fields, so anything one of them can do,
// all of them can do.
struct Kit {
    std::string id, name, text;
    std::vector<std::pair<Stat, int16_t>> mods;  // per stack
    Flags grants = 0, removes = 0;
    std::vector<Triggered> triggers;
    std::vector<Aura> auras;
    std::vector<DefId> powers;
    uint32_t tags = 0;
    uint32_t triggerMask = 0;
};

struct StatusDef : Kit {
    float seconds = 6;
    int maxStacks = 1;
    bool boon = false;
    bool injury = false;
    bool lasting = false;        // part of who they are: a fall or a strip does not take it away, and nobody is told
    bool quiet = false;          // comes and goes without an event
    bool breaksOnHurt = false;   // sleep, hiding
    bool breaksOnAct = false;    // hiding
    std::vector<DefId> cancels;  // statuses removed when this lands
    uint32_t immuneTags = 0;
    Flags immuneFlags = 0;       // targets that cannot have it at all
    // injuries only
    uint16_t zones = 0;          // bitmask of ZoneKind
    int weight = 10;
    Flags only = 0;
    bool needsSlash = false;
    float minFraction = 0;       // hit must take at least this share of health
};

struct TraitDef : Kit {
    int cost = 0;  // creator points; negative is a flaw that pays you back
    std::vector<DefId> excludes;
    std::vector<std::pair<Source, int8_t>> needs;
    Flags only = 0;
};

struct WeaponDef {
    std::string id, name;
    int damage = 0, fight = 0, evade = 0, parry = 0, aim = 0, hands = 1;
    Element element = Element::Blunt;
    Armour armour = Armour::Full;
    float mightScale = -1;  // share of Might added to damage; default 1 in melee, 0 at range
    float reach = 1;        // metres, melee
    float range = 0;        // metres; > 0 makes it ranged
    float rate = 1;         // seconds between attacks
    int shots = 1;          // attacks per use
    float knock = 0;
    float blast = 0;        // radius of splash
    float structure = 0;    // force against buildings
    float speed = 0;        // projectile speed, 0 = instant
    int strain = 0;
    bool antiAir = true, antiGround = true;
    bool underwater = false;      // ranged: works through water (torpedoes, harpoons)
    // Handling.
    int magazine = 0;       // rounds before a reload; 0 never runs dry
    float reload = 2;       // seconds
    float recoil = 0;       // Aim lost with each further round of a burst
    float jam = 0;          // percent chance per trigger pull
    float suppress = 0;     // pressure each round puts on whoever it is aimed at
    float falloff = 0;      // share of damage lost at full range (shotguns)
    float minRange = 0;     // metres; mortars cannot hit their own feet
    float lock = 0;         // seconds to lock on before it will fire
    bool quiet = false;     // does not give away a hidden shooter
    bool precise = false;   // goes for the head or a seam in the armour
    bool topAttack = false; // comes down on the thinnest armour
    bool indirect = false;  // lobs over walls; needs no line of sight
    bool heavy = false;     // the AI saves it for targets worth the round
    bool intercepts = false;  // point defence: shoots down rockets and missiles
    // Flight, for whoever flies the round. Angles in degrees.
    float spread = 0;       // scatter of a steady shooter
    float burstGap = 0;     // seconds between rounds of a burst
    float gravity = 0;      // 0 flies straight, 1 falls like a stone
    float homing = 0;       // turn per second
    float curve = 0;        // sideways bend per second
    float fuse = 0;         // seconds it lies there first
    int pierce = 0;         // bodies it passes through
    int bounces = 0;        // ricochets, to walls or the next person along
    bool returns = false;   // comes back to the thrower's hand
    std::string look = "bullet";  // bullet pellets shell rocket missile grenade bomb torpedo laser flame bolt dart net blade disc rope
    // Rounds this fast arrive within the step when this library flies them.
    bool instant() const { return speed <= 0 || speed >= 250; }
    bool interceptable() const { return speed > 0 && (look == "rocket" || look == "missile" || look == "bomb"); }
    std::vector<Effect> effects;  // on a damaging hit
};

enum class Slot : uint8_t { Hand, Head, Body, Back, Trinket };
struct GearDef : Kit {
    Slot slot = Slot::Trinket;
    DefId weapon = kNone;
    int cost = 0;
};

enum class Delivery : uint8_t { Self, Touch, Strike, Bolt, Beam, Cone, Burst, Chain, Nova, Rain, Charge, Battlefield };
enum class Targeting : uint8_t { Enemy, Ally, Any, Self, Fallen };
enum class AiUse : uint8_t { Auto, Attack, Control, Heal, Buff, Summon, Escape, Never };
struct PowerDef {
    std::string id, name, text, verb;
    std::vector<std::pair<Source, int8_t>> needs;
    float exertion = 10, cast = 0.5f, cooldown = 4;
    Delivery delivery = Delivery::Bolt;
    Targeting target = Targeting::Enemy;
    Scaled range{30, 0}, radius{0, 0}, count{1, 0};
    float speed = 40, arc = 60;
    int aim = 0;
    bool friendlyFire = false;
    float sustain = 0;  // > 0 makes it a toggle, costing this much exertion per round
    AiUse ai = AiUse::Auto;
    int cost = 0;       // creator points; 0 = computed
    int charges = 0;
    Flags needFlags = 0;
    std::vector<Effect> effects;
    Element element = Element::Blunt;  // from its first damaging effect, for UI and AI
};

enum class ZoneKind : uint8_t { Head, Torso, Arms, Legs, Wings, Tail, Hull, Drive, Sensors, Turret, Count };
struct Zone { std::string name; float low = 0, high = 1; int weight = 10; ZoneKind kind = ZoneKind::Torso; };
struct BodyDef {
    std::string id;
    std::vector<Zone> zones;
    float front = 1, side = 1, rear = 1;  // armour multiplier by facing
    int slots[5] = {2, 1, 1, 1, 2};       // per Slot
    bool rigid = false;                   // tanks turn to face, they do not parry
};

struct FieldDef {
    std::string id, name;
    float radius = 3, seconds = 10;
    Flags filter = 0;
    std::vector<Effect> effects;  // each second, to everyone inside
    bool blocksSight = false, rises = false;
    float spread = 0;             // percent chance per second to spawn a neighbour
    uint32_t tags = 0;
};

// Elemental chemistry. When `element` meets a unit carrying `status`, or a
// ground `field`, something extra happens.
struct ReactionDef {
    std::string id, text;
    DefId status = kNone, field = kNone, becomes = kNone;
    Element element = Element::Fire;
    float mult = 1;
    bool consume = true;
    std::vector<Effect> effects;
};

struct SceneDef : Kit {
    float seconds = 60;
    Side side = Side::Any;      // who the kit applies to, relative to the caster
    Flags only = 0, without = 0;
    bool upheld = true;         // ends when the caster falls
    bool groundsFlyers = false; // unless storm_proof
    float strikes = 0;          // random strikes per round
    float strikeRadius = 3;
    std::vector<Effect> strikeEffects;
    float dark = 0;             // 0-1, shrinks sight
};

struct UnitDef {
    std::string id, name, title, lore, model;
    StatBlock base;
    Flags flags = 0;
    DefId body = kNone;
    float height = 1.8f, radius = 0.4f;
    float sight = 40;
    float standOff = 0;  // preferred fighting distance for casters, metres
    std::vector<DefId> traits, weapons, powers, gear;
    DefId secondForm = kNone, pilot = kNone, onDeathField = kNone;
    int crew = 0;
    int value = 10;  // rough battle worth; drives XP, AI and encounter budgets
    std::vector<std::string> barks;
    // baked by Database::bake
    StatBlock stats;
    Flags baked = 0;
    uint32_t triggerMask = 0;
    std::vector<Triggered> triggers;
    std::vector<Aura> auras;
    bool ranged = false;
    int guns = 0;           // how many ranged weapons
    int punch = 0;          // the best a weapon of its can do against armour
    bool antiArmour = false;
    DefId interceptor = kNone;
    float meleeReach = 1, bestRange = 0;
};

// A way of getting about beyond walking. The engine owns the motion; this is
// who can do it, what it costs, and what it means in a fight. The kit applies
// for as long as it lasts.
struct TravelDef : Kit {
    Flags needs = 0;
    float exertion = 0;   // to start
    float upkeep = 0;     // per round
    float range = 0;      // metres, for a single bound or jump; 0 = keeps going
    bool jump = false;    // is there at once
    float fuel = 0;       // seconds a full tank lasts; 0 = needs none
    float refuel = 0.2f;  // seconds of fuel won back per second when not in use
    DefId dry = kNone;    // status when it runs out in use
    std::vector<Effect> start, finish;  // `finish` only if it was not cut short
    std::vector<Effect> trail;          // four times a second, to whatever is close behind
    float trailRadius = 2;
};

// What a thing you can pick up is made of.
struct MaterialDef {
    std::string id, name;
    Element element = Element::Blunt;
    int damage = 0;        // on top of weight and muscle
    float toughness = 40;  // how hard a blow it survives, for something a tonne in weight
    std::vector<Effect> effects;  // to whoever it hits
    std::vector<Effect> burst;    // where it breaks or lands: fuel goes up, glass flies
};

// Tunable global numbers, all settable from [rules] in data.
#define NH_RULES(X) \
    X(round_seconds, 1.0f) X(fear_base, 8.0f) X(squad_bonus, 5.0f) X(squad_loss_check, 0.3f) \
    X(army_rout, 0.75f) X(rally_seconds, 6.0f) X(gang_up, 1.0f) X(exertion_max, 200.0f) \
    X(rest_recovery, 12.0f) X(act_recovery, 5.0f) X(out_recovery, 20.0f) X(armour_cap, 40.0f) \
    X(energy_pct, 2.0f) X(knock_scale, 1.0f) X(knock_min, 3.0f) X(knock_max, 45.0f) X(gravity, 12.0f) \
    X(impact_damage, 0.9f) X(bleed_out_seconds, 30.0f) X(corpse_seconds, 45.0f) X(injury_scale, 1.0f) \
    X(stun_base, 5.0f) X(hit_zone_head, 1.25f) X(melee_xp, 1.0f) X(ally_down_radius, 20.0f) \
    X(penetration_base, 11.0f) X(missile_step, 7.0f) X(structure_scale, 0.5f) X(hero_rout, 0.0f) \
    X(surrender, 1.0f) \
    X(takedown_refresh, 8.0f) X(takedown_haste, 0.5f) X(small_dodge, 1.0f) X(power_exertion, 1.0f) \
    X(momentum_free, 7.0f) X(momentum_damage, 0.5f) X(momentum_cap, 40.0f) X(speed_dodge, 12.0f) \
    X(out_of_element, 4.0f) X(crash_size, 4.0f) X(conduct_radius, 6.0f) \
    X(pressure_shaken, 50.0f) X(pressure_pinned, 110.0f) X(pressure_relief, 45.0f) X(jam_seconds, 1.5f) \
    X(decoy_chance, 65.0f) X(intercept_base, 12.0f) X(crossfire, 0.35f) X(crossfire_cap, 10.0f) \
    X(brake, 60.0f) X(sprint_free, 20.0f) X(lift_scale, 0.12f)
struct Rules {
#define X(n, v) float n = v;
    NH_RULES(X)
#undef X
};

template <class T>
struct Table {
    std::vector<T> items;
    std::unordered_map<std::string, DefId> index;
    DefId find(const std::string& id) const {
        auto it = index.find(id);
        return it == index.end() ? kNone : it->second;
    }
    const T& operator[](DefId i) const { return items[i]; }
    T& operator[](DefId i) { return items[i]; }
    size_t size() const { return items.size(); }
    DefId add(T t) {
        DefId i = DefId(items.size());
        index[t.id] = i;
        items.push_back(std::move(t));
        return i;
    }
};

class Database {
public:
    Table<PowerDef> powers;
    Table<StatusDef> statuses;  // injuries live here too
    Table<TraitDef> traits;
    Table<WeaponDef> weapons;
    Table<GearDef> gear;
    Table<BodyDef> bodies;
    Table<FieldDef> fields;
    Table<ReactionDef> reactions;
    Table<SceneDef> scenes;
    Table<TravelDef> travels;
    Table<MaterialDef> materials;
    Table<UnitDef> units;
    Rules rules;
    std::vector<std::string> tagNames;
    std::unordered_map<std::string, std::vector<std::string>> wordLists;  // [words x] lists
    std::vector<DefId> injuries;
    std::vector<DefId> reactionsByElement[int(Element::Count)];

    // Queue text, then link() once everything is queued. Files may refer to
    // each other in any order. Problems are collected, never thrown.
    void addText(const std::string& text, const std::string& fileName);
    bool addFile(const std::string& path);
    bool addFolder(const std::string& path);  // every *.def, sorted by name
    bool link();
    const std::vector<std::string>& errors() const { return errors_; }

    // Adds a finished character at runtime (see hero.h) and bakes its stats.
    DefId addUnit(UnitDef def);
    void bake(UnitDef& def) const;
    int powerCost(const PowerDef& p) const;
    uint32_t tag(const std::string& word);

    struct RawLine { std::string key, value, file; int line; };
    struct RawSection { std::string kind, id, parent, file; int line; std::vector<RawLine> lines; };

private:
    std::vector<RawSection> raw_;
    std::vector<std::string> errors_;
    void fail(const std::string& file, int line, const std::string& msg);
    bool parseEffect(const RawLine& l, const std::string& text, Effect& out);
    friend struct Linker;
};

// Plain-language text for tooltips.
std::string describe(const Database&, const Effect&, float level = 0);
std::string describe(const Database&, const PowerDef&, float level = 0);
std::string describe(const Database&, const WeaponDef&);
std::string describeKit(const Database&, const Kit&);

}  // namespace nh::combat
