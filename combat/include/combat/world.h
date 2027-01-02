// The running battle. Headless: no rendering, files, clocks or threads.
#pragma once
#include <string>
#include <vector>

#include "combat/data.h"

namespace nh::combat {

// The engine implements this. The defaults describe an endless flat field.
class Environment {
public:
    virtual ~Environment() = default;
    virtual float groundHeight(float, float) const { return 0; }
    virtual float waterDepth(float, float) const { return 0; }
    virtual bool solid(Vec3) const { return false; }              // building or terrain at a point
    virtual bool lineOfSight(Vec3, Vec3) const { return true; }
};

enum class EventType : uint8_t {
    Spawn, Attack, Shot, Hit, Miss, Blocked, Negated, Heal, StatusOn, StatusOff, Injury, CastStart, CastDone,
    CastFail, Projectile, ProjectileHit, Knockback, Impact, Structure, FieldOn, FieldOff, SceneOn, SceneOff,
    Downed, Died, Revived, Routed, Rallied, Surrendered, Exhausted, Reaction, Transform, Teleport, Board, Exit,
    Spotted, Reveal,
    Falling,  // a flyer lost the sky; `vel` is the velocity it falls with
    Reload, Jam,      // `value` is the seconds it takes
    LockOn,           // source is locking a missile on target; `value` is the seconds left
    Decoy,            // a missile took the bait
    Intercept,        // source shot a rocket or missile down at `pos`
    PropBroke,        // what source was holding gave way
    Travel,           // `value` 1 starts, 2 finished, 0 cut short; `ref` is the travel style
};
const char* name(EventType);
// `ref` is a power, status, weapon, field, scene or unit id depending on type.
// Knockback carries the launch velocity in `vel`; Structure carries force in
// `value` and radius in `radius`.
struct Event {
    EventType type;
    Element element = Element::Blunt;
    DefId ref = kNone;
    UnitId source = 0, target = 0;
    float value = 0, radius = 0;
    Vec3 pos, vel;
    uint32_t shot = 0;  // projectile number, for Projectile, Shot and ProjectileHit
};

// Where a unit is fighting. Each has its own rules; see docs/RULES.md.
enum class Medium : uint8_t { Ground, Air, Surface, Submerged };
enum class Life : uint8_t { Empty, Active, Downed, Dead, Aboard, Surrendered };
enum class Order : uint8_t { Idle, Move, AttackMove, Attack, Follow, Hold };
enum class Stance : uint8_t { Free, HoldGround, HoldFire };

constexpr int kMaxPowers = 16;

// Anything in the world that can be picked up: a rock, a tree, half a house.
struct Prop { float tonnes = 0, metres = 1; DefId material = kNone; };
// What someone can do with it.
struct Grip {
    bool can = false, oneHanded = false;
    float load = 0;        // share of their limit
    float speedPct = 0;    // how much holding it slows them
    float throwSpeed = 0;  // m/s
    float exertion = 0;    // to throw or swing it
};
// What moving at some speed means for a body of this size. See docs/RULES.md.
struct Motion {
    float tonnes = 0;
    float stopDistance = 0;  // metres
    float exertion = 0;      // per second
};

struct Unit {
    UnitId id = 0;
    DefId def = kNone;
    Life life = Life::Empty;
    uint8_t team = 0, homeTeam = 0;
    Order order = Order::Idle;
    Stance stance = Stance::Free;
    bool manualPowers = false;  // true: only casts what the player orders
    bool airborne = false;      // flying under its own power
    bool diving = false;        // wants to be under water
    bool wantsAir = false;      // takes off again as soon as it can
    Medium medium = Medium::Ground;
    bool tumbling = false;      // knocked through the air
    bool routed = false;
    bool dirty = true;
    bool lowHealthFired = false;
    uint8_t harassed = 0;       // attacks faced this round
    uint8_t volley = 0;         // and shots
    int8_t moraleMod = 0;
    uint8_t afterimages = 0;
    uint8_t charges = 0;
    uint8_t xpRank = 0;
    Flags flags = 0;
    uint32_t triggerMask = 0;
    Vec3 pos, vel;
    Vec3 motion;                // velocity over the last step, m/s
    Vec3 wish;                  // where it wants to be; the engine steers there
    bool moving = false;
    float facing = 0;           // radians
    float height = 1.8f, radius = 0.4f;  // live size: changes when it grows or shrinks
    float hp = 1, exertion = 0, speed = 0;
    UnitId target = 0, leader = 0, owner = 0, bonded = 0;
    UnitId vehicle = 0, pilot = 0, nextCrew = 0;
    UnitId linkLeader = 0;
    uint16_t linkCount = 0;
    Vec3 goal;
    uint32_t nextAttack = 0, busyUntil = 0, stateUntil = 0, expires = 0, lastHurt = 0;
    int32_t firstStatus = -1;
    int32_t squad = -1;
    DefId casting = kNone, queued = kNone, originalDef = kNone;
    UnitId castTarget = 0, queuedTarget = 0;
    Vec3 castPos, queuedPos;
    uint32_t formUntil = 0, nextTrample = 0, lastAct = 0, passUntil = 0;
    uint8_t summons = 0;        // living creatures it has called
    int queuedCharges = 0;
    float castLevel = 0;
    float pressure = 0;         // incoming fire: see docs/RULES.md
    UnitId lockTarget = 0;
    uint32_t lockSince = 0, lockSeen = 0;
    uint8_t flares = 0;
    DefId travel = kNone;
    float fuel = 1;             // share of a tank left, for thrusters
    Prop held;
    bool heldCovers = true;
    float xp = 0;
    int kills = 0;
};

struct ActiveStatus {
    DefId def = kNone;
    uint8_t stacks = 1;
    float level = 0;
    UnitId source = 0;
    uint32_t ends = 0;  // tick; 0xFFFFFFFF is permanent
    int32_t next = -1;
    bool toggle = false;
};

struct Projectile {
    Vec3 pos, target;
    UnitId source = 0, aimed = 0;
    DefId power = kNone, weapon = kNone;
    float level = 0, speed = 40;
    uint8_t team = 0;
    uint32_t id = 0;
    Vec3 dir;            // guided missiles: where it is heading
    uint32_t dies = 0;   // and when it runs out of fuel
    bool tricked = false;
    Prop prop;           // a thrown object
};
struct FieldPatch { DefId def = kNone; Vec3 pos; float radius = 0, level = 0; UnitId source = 0; uint8_t team = 0; uint32_t ends = 0; };
struct Scene { DefId def = kNone; UnitId source = 0; uint8_t team = 0; float level = 0; uint32_t ends = 0; };
struct Squad { UnitId leader = 0, spotted = 0; int start = 0, alive = 0, lastCheck = 0; bool hit = false, shaken = false, routed = false; uint32_t routedAt = 0; float resolve = 10; };

// The mood of the district: sliders that tilt every rule a little, from -5 to 5.
struct Climate {
    int heat = 0;  // hot strengthens fire and tires people; cold strengthens cold
    int flux = 0;  // high: powers cost less and resist less; low: the reverse
    int hope = 0;  // shifts everyone's Resolve on heroes' side up, villains' down
};

// What a gun is up to, for the interface.
struct GunState { int rounds = 0, magazine = 0; float readyIn = 0; bool reloading = false; };

struct Forecast { float hitChance = 0, damage = 0, koChance = 0; };

class World {
public:
    struct Config {
        uint64_t seed = 1;
        float extent = 512;             // half-size of the map in metres
        bool moveUnits = true;          // false: the engine owns movement and calls setPosition
        bool flingBodies = true;        // false: the engine acts out Knockback and calls reportImpact
        bool flyShots = true;           // false: the engine flies projectiles and calls resolveShot
        bool emitEvents = true;
        int heroTeam = 0;
        int ticksPerSecond = 30;        // call step() this often; decisions stay spread out
        int maxUnits = 16384;           // fixed up front; spawn returns 0 when full
    };
    World(const World&) = delete;
    World& operator=(const World&) = delete;
    World(const Database& db, Config cfg, const Environment* env = nullptr);

    // --- setup
    UnitId spawn(DefId unit, int team, Vec3 pos, int squad = -1, UnitId leader = 0);
    int makeSquad(UnitId leader = 0);
    int spawnSquad(DefId unit, int count, int team, Vec3 center, UnitId leader = 0);
    void remove(UnitId);
    void setHostile(int teamA, int teamB, bool hostile);
    bool hostile(int a, int b) const { return a != b && (hostile_[a & 31] >> (b & 31) & 1); }
    void setClimate(Climate c);
    const Climate& climate() const { return climate_; }

    // --- time
    void step();
    uint32_t tick() const { return tick_; }

    // --- orders
    void orderMove(UnitId, Vec3, bool attackMove = false);
    void orderAttack(UnitId, UnitId target);
    void orderFollow(UnitId, UnitId leader);
    void orderStop(UnitId);
    void setStance(UnitId, Stance);
    void setManualPowers(UnitId, bool);
    // Queues a power; the unit walks into range if it must. False if it can't.
    bool orderPower(UnitId, DefId power, UnitId target, Vec3 pos, int spendCharges = 0);
    bool setFlying(UnitId, bool);
    bool setHiding(UnitId, bool);
    bool setDiving(UnitId, bool);  // go under, if it can breathe there
    bool board(UnitId who, UnitId vehicle);
    void leaveVehicle(UnitId who);
    // One heave at the hatch. Above 0 the pilot is losing; the caller decides how many it takes.
    int wrest(UnitId who, UnitId vehicle);
    void setTeam(UnitId, int team);  // for good: an empty machine belongs to nobody
    bool hurlObject(UnitId who, UnitId target, Vec3 pos, float massTonnes);  // some rock
    bool hurl(UnitId who, const Prop&, UnitId target, Vec3 pos);

    // --- engine feedback
    void setPosition(UnitId, Vec3, float facing);
    void reportImpact(UnitId, float metresPerSecond, bool stopped = true);
    // A projectile the engine flew has arrived: who it met (0 for nobody) and where.
    void resolveShot(uint32_t shot, Vec3 at, UnitId met);
    void damageFromWorld(UnitId, float amount, Element, UnitId blame = 0);
    void addField(DefId field, Vec3 pos, float radius, float seconds, UnitId source = 0);

    // --- contact: for an engine that works out for itself who a punch, beam or
    // blast touches. Each call judges one contact: no targeting, movement,
    // projectiles or Structure events of ours. All of them work whatever the
    // unit's stance, and between steps.
    static constexpr float kRefused = -1, kSwitchedOff = -2;
    bool canUsePower(UnitId, DefId power) const;
    // Pays for a power and starts its cooldown. Effects on the user happen here,
    // so powers that only touch their user are finished. Returns the level to
    // pass on, kRefused, or kSwitchedOff when it turned a running toggle off.
    float payForPower(UnitId, DefId power, int spendCharges = 0);
    // True if it landed; false if it was dodged or does not apply to them. One
    // call is one blow or bolt of the power's `count`. Knockback goes away from
    // `from`. `scale` is blast falloff, 0 to 1. `surprise` is a sneak attack.
    bool powerHits(UnitId who, DefId power, UnitId target, Vec3 from, float level, float scale = 1, bool surprise = false);
    void powerLands(UnitId who, DefId power, Vec3 pos, float level);  // once a cast: fields, summons, scenes
    // Melee: one use of the weapon, exertion included. Ranged: one round or one
    // blast victim; the trigger pull itself is paid for by fired().
    bool weaponHits(UnitId who, DefId weapon, UnitId target, Vec3 from, float scale = 1, bool surprise = false);
    void weaponLands(UnitId who, DefId weapon, Vec3 pos);  // once a round: fires and pools it leaves

    // --- guns, for an engine that pulls the trigger itself
    bool canFire(UnitId, DefId weapon) const;
    // One pull of the trigger: uses ammunition, tires the shooter, starts the
    // wait or the reload. Returns how many rounds to send off, 0 if it cannot.
    int fired(UnitId, DefId weapon);
    void reload(UnitId);                       // tops up every gun
    void caught(UnitId, DefId weapon, bool lost);  // a returning weapon is back, or gone
    // Degrees this round strays by, from 0 up, given the shooter and the recoil.
    float scatter(UnitId, DefId weapon, int round = 0) const;
    // Call each step the target stays in sight. 1 is locked on, or needs no lock.
    float aimAt(UnitId, DefId weapon, UnitId target);
    void nearMiss(UnitId target, DefId weapon, UnitId shooter = 0);  // it passed close by
    bool decoyed(UnitId target);               // ask once as a missile closes in: true, it chases a flare
    bool tryIntercept(Vec3 at, int team, DefId weapon);  // ask now and then as one flies: true, it is shot down
    GunState gun(UnitId, DefId weapon) const;

    // --- size and speed
    Motion motionOf(UnitId, float metresPerSecond) const;
    // A body meets another at speed: bowled over, run down or flattened.
    bool rushHits(UnitId who, UnitId target, Vec3 velocity);

    // --- picking things up
    Grip grip(UnitId, const Prop&) const;
    // With `covers` it blocks blows until it breaks. Pass false if the engine
    // works out for itself what the object stops; then it only slows them down.
    bool hold(UnitId, const Prop&, bool covers = true);
    void drop(UnitId);
    // One contact with something swung or thrown.
    bool propHits(UnitId who, const Prop&, UnitId target, Vec3 from, float speed, bool thrown, float scale = 1, bool surprise = false);
    void propLands(UnitId who, const Prop&, Vec3 pos);  // once, where it breaks

    // --- travel: swinging, leaping, flipping, surfing, teleporting
    bool canTravel(UnitId, DefId travel) const;
    // `to` matters only for jumps, and only when this library moves units.
    bool startTravel(UnitId, DefId travel, Vec3 to = {});
    void endTravel(UnitId, bool cutShort = false);

    // --- queries
    const Unit* get(UnitId) const;
    const StatBlock& stats(UnitId) const;
    const std::vector<Unit>& units() const { return units_; }
    const std::vector<Event>& events() const { return events_; }  // since the last clearEvents()
    void clearEvents() { events_.clear(); }
    const std::vector<Projectile>& projectiles() const { return shots_; }
    const std::vector<FieldPatch>& fields() const { return fields_; }
    const std::vector<Scene>& scenes() const { return scenes_; }
    const std::vector<Squad>& squads() const { return squads_; }
    bool canSee(UnitId observer, UnitId target) const;
    bool hasStatus(UnitId, DefId) const;
    std::vector<ActiveStatus> statusesOf(UnitId) const;
    const std::vector<DefId>& powersOf(UnitId) const;
    float cooldownLeft(UnitId, DefId power) const;  // seconds
    float bleedOutLeft(UnitId) const;               // seconds until a downed unit is out for good; 0 if not downed
    void setBleedOutScale(float s) { bleedOutScale_ = s > 0.1f ? s : 0.1f; }
    float bleedOutScale() const { return bleedOutScale_; }
    float powerLevel(UnitId, DefId power) const;    // < 0: source too weak
    float powerCost(UnitId, DefId power) const;     // exertion it would add
    Forecast forecastAttack(UnitId attacker, UnitId target) const;
    int alive(int team) const;
    void unitsInRadius(Vec3 pos, float radius, std::vector<UnitId>& out) const;
    uint64_t hash() const;  // for determinism and netcode checks
    std::string explainLastHit() const { return why_; }
    void keepExplanations(bool on) { explain_ = on; }

    // --- direct effects, for scripts and missions
    bool applyStatus(UnitId target, DefId status, float seconds, float level = 0, UnitId source = 0);
    void removeStatus(UnitId target, DefId status);
    void restore(UnitId);          // works out their statistics afresh and heals them whole
    bool revive(UnitId target, UnitId by = 0, float healthShare = 0.35f);  // brings a downed unit back before bleed-out
    void runEffects(const std::vector<Effect>&, UnitId source, UnitId target, Vec3 pos, float level);
    void beginScene(DefId scene, UnitId source, int team, float level, float seconds);

private:
    struct Blow {
        float amount = 0;
        Element element = Element::Blunt;
        Armour armour = Armour::Full;
        bool melee = false, magic = false, area = false, crit = false, flat = false;
        float ward = 0, scale = 1, pen = 0;
        bool top = false;
        int zone = -1;
    };
    const Database& db_;
    Config cfg_;
    Environment defaultEnv_;
    const Environment* env_;
    Rng rng_;
    uint32_t tick_ = 0;
    int roundTicks_ = 30, tps_ = 30, think_ = 9;
    int depth_ = 0;
    bool flat_ = false;   // damage over time skips the swings
    struct Contact { Vec3 from; float scale; bool surprise; };
    const Contact* contact_ = nullptr;  // set while the engine reports a contact
    float dark_ = 0;
    std::vector<uint32_t> big_;  // units too wide for the grid
    std::vector<uint32_t> guards_;  // units with point defence
    bool explain_ = false;
    mutable std::string why_;
    Climate climate_;
    std::vector<Unit> units_;
    std::vector<StatBlock> stats_;
    std::vector<uint32_t> cooldowns_;  // kMaxPowers per unit
    static constexpr int kMaxGuns = 6;
    struct Mount { uint32_t ready = 0; uint16_t rounds = 0xFFFF; bool reloading = false; };  // 0xFFFF: full
    std::vector<Mount> mounts_;        // kMaxGuns per unit
    std::vector<uint32_t> free_;
    std::vector<ActiveStatus> statuses_;
    std::vector<int32_t> freeStatuses_;
    std::vector<Projectile> shots_;
    std::vector<FieldPatch> fields_;
    std::vector<Scene> scenes_;
    std::vector<Squad> squads_;
    std::vector<Event> events_;
    uint32_t hostile_[32];
    float teamStart_[32] = {}, teamLost_[32] = {};
    // uniform grid
    float cell_ = 4;
    int gridW_ = 1, blockW_ = 1;
    std::vector<uint32_t> cellStart_, cellItems_, cellOf_;
    std::vector<uint32_t> blockTeams_;  // which teams are present, per 8x8 cells
    DefId sStun_, sKnockdown_, sHiding_, sSpent_, sBerserk_, sDrowning_, sStagger_, sSuppressed_, sPinned_, wObject_;

    Unit* find(UnitId id);
    const Unit* find(UnitId id) const;
    uint32_t slot(const Unit& u) const { return uint32_t(&u - units_.data()); }
    StatBlock& st(const Unit& u) { return stats_[slot(u)]; }
    const StatBlock& st(const Unit& u) const { return stats_[slot(u)]; }
    const UnitDef& def(const Unit& u) const { return db_.units[u.def]; }
    void emit(EventType t, UnitId s, UnitId target, float value, Vec3 pos, DefId ref = kNone, Element e = Element::Blunt, float radius = 0, Vec3 vel = {});
    bool usable(const Unit& u) const { return u.life == Life::Active; }
    bool canAct(const Unit& u) const;
    bool hostileTo(const Unit& a, const Unit& b) const;
    // Calls f(Unit&) for every standing unit whose edge is within r of p.
    template <class F> void forNear(Vec3 p, float r, F&& f) {
        int c0 = cellX(p.x - r - 2), c1 = cellX(p.x + r + 2), r0 = cellX(p.y - r - 2), r1 = cellX(p.y + r + 2);
        for (int y = r0; y <= r1; ++y)
            for (int x = c0; x <= c1; ++x) {
                uint32_t c = uint32_t(y * gridW_ + x);
                for (uint32_t i = cellStart_[c]; i < cellStart_[c + 1]; ++i) visit(units_[cellItems_[i]], p, r, f);
            }
        for (size_t i = 0; i < big_.size(); ++i) visit(units_[big_[i]], p, r, f);
    }
    template <class F> void visit(Unit& u, Vec3 p, float r, F&& f) {
        if (u.life != Life::Active) return;
        float reach = r + u.radius;
        if (dist2dSq(u.pos, p) <= reach * reach) f(u);
    }
    int cellX(float v) const { int c = int((v + cfg_.extent) / cell_); return c < 0 ? 0 : c >= gridW_ ? gridW_ - 1 : c; }

    void rebuildGrid();
    void refresh(Unit& u);
    void doRound(Unit& u);
    void think(Unit& u);
    void act(Unit& u);
    void move(Unit& u, float dt);
    void tumble(Unit& u, float dt);
    void stepShots(float dt);
    void stepFields();
    void stepScenes();
    bool sceneCovers(const Scene& s, const Unit& u) const;
    void stepSquads();
    void moraleCheck(int squad, int difficulty);
    void soloMorale(Unit& u, int difficulty);
    void rout(Unit& u);
    UnitId pickTarget(const Unit& u);
    bool visibleTo(const Unit& o, const Unit& t) const;
    void forgetLink(Unit& u);
    void release(uint32_t index);
    void engage(Unit& u);
    bool inReach(const Unit& u, const Unit& t, const WeaponDef& w) const;
    bool smoke(Vec3 a, Vec3 b) const;
    void trample(Unit& u);
    void fly(Unit& u, float dt);
    void loseSky(Unit& u);
    void updateMedium(Unit& u);
    void finishShot(const Projectile& s);
    uint32_t launch(Projectile s);
    float closing(const Unit& a, const Unit& t) const;
    bool waterBlocks(const Unit& a, const Unit& t, const WeaponDef& w) const;
    uint32_t nextShot_ = 1;

    // resolve.cpp
    int fatigued(const Unit& u, int perPoint) const { return int(u.exertion) / perPoint; }
    int attackScore(const Unit& u, int weapon) const;
    int evadeScore(const Unit& u) const;
    bool meleeAttack(Unit& a, Unit& t, DefId weapon);
    void rangedAttack(Unit& a, Unit& t, DefId weapon);
    bool rangedRoll(Unit& a, Unit& t, int aim, float distance, bool area);
    int pickZone(const Unit& a, const Unit& t, bool melee);
    bool reachable(const Unit& a, const Unit& t, float reach) const;
    float protection(const Unit& t, int zone, const Unit* from, bool top = false) const;
    float strike(Unit* a, Unit& t, Blow b, float level);
    void takeDamage(Unit& t, float amount, Element e, Unit* from, int zone, bool melee);
    void fall(Unit& t, Unit* killer);
    void die(Unit& t, Unit* killer);
    void injure(Unit& t, int zone, float fraction, Element e, DefId forced = kNone);
    void fire(Trigger when, Unit& u, UnitId other, Vec3 pos);
    bool saves(Unit* src, Unit& t, const Effect& e, float level);
    void apply(const Effect& e, Unit* src, UnitId target, Vec3 pos, float level, uint8_t team, float scale = 1);
    void applyTo(const Effect& e, Unit* src, Unit& t, Vec3 pos, float level, float scale);
    void knock(Unit& t, Vec3 from, float force, float up, UnitId by);
    float react(Unit* src, Unit& t, Element e, float level);
    void reactFields(Unit* src, Vec3 pos, float radius, Element e, float level);
    void removeStatusAt(Unit& u, int32_t prev, int32_t at, bool expired);
    void clearStatuses(Unit& u);
    bool addStatus(Unit& t, DefId s, float seconds, float level, UnitId src, bool toggle);
    void eject(Unit& vehicle);
    void changeForm(Unit& u, DefId form, float seconds);

    void bowl(Unit& u);
    void travelTick(Unit& u);
    void landProp(const Projectile& s);
    float propPower(const Unit& u, const Prop& p) const;
    void ricochet(UnitId a, uint8_t team, DefId w, UnitId first, Vec3 pos, float bonus);
    Mount* mount(const Unit& u, DefId w) const;
    int trigger(Unit& u, DefId w);
    void startReload(Unit& u, DefId w, Mount& m);
    void press(Unit& t, const WeaponDef& w, float share);
    bool worthy(const Unit& t) const;
    int crossfire(Unit& t) const;
    bool guide(Projectile& s, float dt);
    float shotHurts(Unit* a, uint8_t team, DefId w, UnitId target, Vec3 from, float bonus, float scale);
    void landWeapon(Unit* a, uint8_t team, DefId w, UnitId aimed, Vec3 pos, float bonus, bool hit);
    bool enemyOf(uint8_t team, const Unit& t) const { return hostile(team, t.team); }

    // powers.cpp
    int powerSlot(const Unit& u, DefId p) const;
    bool ready(const Unit& u, DefId p) const;
    float pay(Unit& u, DefId p, int charges);
    void reveal(Unit& u);
    bool swingAt(Unit& u, Unit& v, const PowerDef& p, DefId pid);
    void selfEffects(Unit& u, const PowerDef& p, float level);
    bool beginCast(Unit& u, DefId p, UnitId target, Vec3 pos, int charges);
    void release(Unit& u);
    void deliver(Unit& u, DefId p, UnitId target, Vec3 pos, float level);
    void land(Unit* u, uint8_t team, DefId p, UnitId target, Vec3 pos, float level);
    void hitWith(Unit* u, const PowerDef& p, UnitId target, Vec3 pos, float level, uint8_t team, float scale = 1);
    bool wants(const PowerDef& p, const Unit* u, uint8_t team, const Unit& t) const;
    bool choosePower(Unit& u);
    float scorePower(Unit& u, const PowerDef& p, UnitId& target, Vec3& pos);
    float bleedOutScale_ = 1.0f;
};

}  // namespace nh::combat
