// The battle loop: spawning, orders, upkeep, movement, squads and senses.
#include "combat/world.h"

#include <algorithm>
#include <cstring>

namespace nh::combat {

namespace {
constexpr int kIndexBits = 18;
constexpr uint32_t kIndexMask = (1u << kIndexBits) - 1;
constexpr uint32_t kForever = 0xFFFFFFFFu;
constexpr float kBig = 2.0f;
constexpr int kBlock = 8;
}  // namespace

const char* name(EventType t) {
    static const char* n[] = {"spawn", "attack", "shot", "hit", "miss", "blocked", "negated", "heal", "status_on", "status_off", "injury", "cast_start", "cast_done", "cast_fail", "projectile", "projectile_hit", "knockback", "impact", "structure", "field_on", "field_off", "scene_on", "scene_off", "downed", "died", "revived", "routed", "rallied", "surrendered", "exhausted", "reaction", "transform", "teleport", "board", "exit", "spotted", "reveal", "falling", "reload", "jam", "lock_on", "decoy", "intercept", "prop_broke", "travel"};
    return n[int(t)];
}

World::World(const Database& db, Config cfg, const Environment* env) : db_(db), cfg_(cfg), env_(env ? env : &defaultEnv_), rng_(cfg.seed) {
    for (int i = 0; i < 32; ++i) hostile_[i] = ~(1u << i);
    tps_ = std::clamp(cfg_.ticksPerSecond, 5, 120);
    think_ = std::max(1, tps_ * 3 / 10);
    roundTicks_ = std::max(2, int(db.rules.round_seconds * tps_));
    gridW_ = std::max(1, int(cfg_.extent * 2 / cell_) + 1);
    blockW_ = gridW_ / kBlock + 1;
    cellStart_.assign(size_t(gridW_) * gridW_ + 2, 0);
    blockTeams_.assign(size_t(blockW_) * blockW_, 0);
    cfg_.maxUnits = std::min(cfg_.maxUnits, int(kIndexMask));
    // Reserved up front so references stay valid when powers summon units.
    units_.reserve(size_t(cfg_.maxUnits));
    stats_.reserve(size_t(cfg_.maxUnits));
    sStun_ = db.statuses.find("stunned");
    sKnockdown_ = db.statuses.find("knocked_down");
    sHiding_ = db.statuses.find("hiding");
    sSpent_ = db.statuses.find("spent");
    sBerserk_ = db.statuses.find("berserk");
    sDrowning_ = db.statuses.find("drowning");
    sStagger_ = db.statuses.find("staggered");
    sSuppressed_ = db.statuses.find("suppressed");
    sPinned_ = db.statuses.find("pinned_down");
    wObject_ = db.weapons.find("thrown_object");
}

// ---------------------------------------------------------------- lookup
Unit* World::find(UnitId id) {
    uint32_t i = id & kIndexMask;
    if (!id || i >= units_.size() || units_[i].id != id || units_[i].life == Life::Empty) return nullptr;
    return &units_[i];
}
const Unit* World::find(UnitId id) const { return const_cast<World*>(this)->find(id); }
const Unit* World::get(UnitId id) const { return find(id); }
const StatBlock& World::stats(UnitId id) const {
    static const StatBlock none;
    const Unit* u = find(id);
    if (!u) return none;
    if (u->dirty) const_cast<World*>(this)->refresh(*const_cast<Unit*>(u));
    return st(*u);
}
void World::emit(EventType t, UnitId s, UnitId target, float value, Vec3 pos, DefId ref, Element e, float radius, Vec3 vel) {
    if (!cfg_.emitEvents || events_.size() >= 65536) return;
    events_.push_back({t, e, ref, s, target, value, radius, pos, vel, 0});
}
void World::setHostile(int a, int b, bool h) {
    if (h) { hostile_[a & 31] |= 1u << (b & 31); hostile_[b & 31] |= 1u << (a & 31); }
    else { hostile_[a & 31] &= ~(1u << (b & 31)); hostile_[b & 31] &= ~(1u << (a & 31)); }
}
void World::setClimate(Climate c) {
    climate_ = c;
    for (auto& u : units_) u.dirty = true;
}
int World::alive(int team) const {
    int n = 0;
    for (auto& u : units_) n += u.life == Life::Active && u.team == team && !u.routed;
    return n;
}
void World::unitsInRadius(Vec3 p, float r, std::vector<UnitId>& out) const {
    out.clear();
    const_cast<World*>(this)->forNear(p, r, [&](Unit& u) { out.push_back(u.id); });
}

// ---------------------------------------------------------------- spawning
UnitId World::spawn(DefId d, int team, Vec3 pos, int squad, UnitId leader) {
    if (d >= db_.units.size()) return 0;
    uint32_t i;
    uint32_t gen = 1;
    if (!free_.empty()) {
        i = free_.back();
        free_.pop_back();
        gen = ((units_[i].id >> kIndexBits) + 1) & 0x3FFF;
        if (!gen) gen = 1;
    } else {
        if (int(units_.size()) >= cfg_.maxUnits) return 0;
        i = uint32_t(units_.size());
        units_.emplace_back();
        stats_.emplace_back();
        cooldowns_.resize(cooldowns_.size() + kMaxPowers, 0);
        mounts_.resize(mounts_.size() + kMaxGuns);
    }
    const UnitDef& ud = db_.units[d];
    Unit& u = units_[i];
    u = Unit{};
    u.id = gen << kIndexBits | i;
    u.def = u.originalDef = d;
    u.life = Life::Active;
    u.team = u.homeTeam = uint8_t(team & 31);
    u.pos = pos;
    u.pos.z = std::max(pos.z, env_->groundHeight(pos.x, pos.y));
    u.squad = squad;
    u.leader = leader;
    std::fill_n(cooldowns_.begin() + i * kMaxPowers, kMaxPowers, 0u);
    std::fill_n(mounts_.begin() + i * kMaxGuns, kMaxGuns, Mount{});
    refresh(u);
    u.hp = float(st(u)[Stat::Hp]);
    u.charges = uint8_t(std::min(255, std::max(0, st(u)[Stat::ChargesMax])));
    u.afterimages = uint8_t(std::min(20, std::max(0, st(u)[Stat::Afterimages])));
    u.flares = uint8_t(std::clamp(st(u)[Stat::Flares], 0, 200));
    u.wantsAir = ud.baked & bit(Flag::Flyer);
    u.airborne = u.wantsAir && ((ud.baked & bit(Flag::NeedsPilot)) ? ud.pilot != kNone : !(u.flags & bit(Flag::NoFly)));
    u.diving = u.flags & (bit(Flag::Gills) | bit(Flag::Submersible));
    if (u.airborne) u.pos.z = std::max(u.pos.z, env_->groundHeight(pos.x, pos.y) + ((u.flags & bit(Flag::Winged)) ? 30.0f : 8.0f));
    u.wish = u.goal = u.pos;
    u.nextAttack = tick_ + uint32_t(rng_.below(roundTicks_));
    teamStart_[u.team] += u.hp;
    if (squad >= 0 && squad < int(squads_.size())) {
        Squad& s = squads_[squad];
        ++s.start; ++s.alive; s.lastCheck = s.alive;
    }
    emit(EventType::Spawn, u.id, 0, 0, u.pos, d);
    UnitId id = u.id;
    if (ud.pilot != kNone && ud.crew > 0) {
        UnitId p = spawn(ud.pilot, team, pos);
        if (p) board(p, id);
        if (u.wantsAir && !(u.flags & bit(Flag::NoFly))) u.airborne = true;
    }
    if (u.triggerMask & 1u << int(Trigger::Spawn)) fire(Trigger::Spawn, u, 0, u.pos);
    return id;
}
int World::makeSquad(UnitId leader) {
    Squad s;
    s.leader = leader;
    squads_.push_back(s);
    return int(squads_.size()) - 1;
}
int World::spawnSquad(DefId d, int count, int team, Vec3 c, UnitId leader) {
    int s = makeSquad(leader);
    if (d >= db_.units.size()) return s;
    float gap = db_.units[d].radius * 2 + 0.8f;
    int w = std::max(1, int(std::ceil(std::sqrt(float(count)))));
    for (int i = 0; i < count; ++i) {
        Vec3 p{c.x + (float(i % w) - float(w - 1) * 0.5f) * gap, c.y + (float(i / w) - float(w - 1) * 0.5f) * gap, c.z};
        spawn(d, team, p, s, leader);
    }
    return s;
}
void World::release(uint32_t i) {
    Unit& u = units_[i];
    clearStatuses(u);
    forgetLink(u);
    if (Unit* o = find(u.owner)) if (o->summons) --o->summons;
    u.life = Life::Empty;
    u.firstStatus = -1;
    free_.push_back(i);
}
void World::remove(UnitId id) {
    Unit* u = find(id);
    if (!u) return;
    if (u->life == Life::Aboard) leaveVehicle(id);
    eject(*u);
    release(slot(*u));
}
void World::forgetLink(Unit& u) {
    if (Unit* l = find(u.linkLeader)) if (l->linkCount) --l->linkCount;
    u.linkLeader = 0;
}

// ---------------------------------------------------------------- derived numbers
bool World::sceneCovers(const Scene& sc, const Unit& u) const {
    const SceneDef& k = db_.scenes[sc.def];
    Flags f = def(u).baked;
    if ((k.only && !(f & k.only)) || (f & k.without)) return false;
    return k.side == Side::Any || hostile(sc.team, u.team) == (k.side == Side::Enemy);
}
void World::refresh(Unit& u) {
    u.dirty = false;
    const UnitDef& d = def(u);
    StatBlock& s = st(u);
    float oldMax = float(s[Stat::Hp]);
    bool fresh = oldMax <= 0;
    s = d.stats;
    Flags f = d.baked, drop = 0;
    u.triggerMask = d.triggerMask;
    auto fold = [&](const Kit& k, int stacks) {
        for (auto& m : k.mods) s.add(m.first, m.second * stacks);
        f |= k.grants;
        drop |= k.removes;
        u.triggerMask |= k.triggerMask;
    };
    for (int32_t i = u.firstStatus; i >= 0; i = statuses_[i].next) fold(db_.statuses[statuses_[i].def], statuses_[i].stacks);
    if (u.travel != kNone) fold(db_.travels[u.travel], 1);
    for (auto& sc : scenes_) {
        if (!sceneCovers(sc, u)) continue;
        const SceneDef& k = db_.scenes[sc.def];
        fold(k, 1);
        if (k.groundsFlyers && !(d.baked & bit(Flag::StormProof))) f |= bit(Flag::NoFly);
    }
    f &= ~drop;
    // Scale: anything that changes size gets the strength, bulk, hide, stride
    // and clumsiness that go with it, so a growth power is just "size +3".
    if (int grow = s[Stat::Size] - d.stats[Stat::Size]) {
        s.add(Stat::Might, grow * 4);
        s.add(Stat::Hide, grow * 2);
        s.add(Stat::Evade, -grow);
        s.add(Stat::Stealth, -grow * 3);
        s.add(Stat::Hp, s[Stat::Hp] * std::max(-60, grow * 30) / 100);
        s.add(Stat::SpeedPct, grow * 10);
    }
    if (u.held.material != kNone) {  // a car door makes a fair shield
        if (u.heldCovers) {
            s.add(Stat::Parry, 2 + int(std::min(4.0f, u.held.metres)));
            s.add(Stat::Ward, int(db_.materials[u.held.material].toughness * 0.3f));
        }
        s.add(Stat::SpeedPct, int(grip(u.id, u.held).speedPct));
    }
    // District mood.
    if (climate_.heat > 0 && s[resistStat(Element::Fire)] < 10) s.add(Stat::Strain, (climate_.heat + 1) / 2);
    if (climate_.heat < 0 && s[resistStat(Element::Cold)] < 10) s.add(Stat::SpeedPct, 4 * climate_.heat);
    s.add(Stat::Will, -climate_.flux / 2);
    s.add(Stat::Resolve, u.team == cfg_.heroTeam ? climate_.hope : -climate_.hope);
    // Experience.
    if (u.xpRank) {
        for (Stat x : {Stat::Fight, Stat::Evade, Stat::Aim, Stat::Resolve}) s.add(x, u.xpRank);
        s.add(Stat::Hp, s[Stat::Hp] * u.xpRank / 20);
    }
    // A pilot lends skill, nerve and power sources to the machine.
    if (Unit* p = find(u.pilot)) {
        if (p->dirty) refresh(*p);
        const StatBlock& ps = st(*p);
        s.add(Stat::Fight, ps[Stat::Fight] - 10);
        s.add(Stat::Aim, ps[Stat::Aim] - 10);
        s.add(Stat::Evade, (ps[Stat::Evade] - 10) / 2);
        s.set(Stat::Will, std::max(s[Stat::Will], ps[Stat::Will]));
        s.set(Stat::Resolve, std::max(s[Stat::Resolve], ps[Stat::Resolve]));
        for (int i = 0; i < int(Source::Count); ++i) s.set(sourceStat(Source(i)), std::max(s[sourceStat(Source(i))], ps[sourceStat(Source(i))]));
        f |= p->flags & bit(Flag::Inspiring);
    } else if (f & bit(Flag::NeedsPilot)) f |= bit(Flag::NoAct) | bit(Flag::NoMove) | bit(Flag::Helpless) | bit(Flag::NoFly);
    if (f & bit(Flag::Asleep)) f |= bit(Flag::NoAct) | bit(Flag::NoMove) | bit(Flag::Helpless);
    if (f & bit(Flag::Blind)) { s.add(Stat::Fight, -6); s.add(Stat::Evade, -6); s.add(Stat::Aim, -12); }
    if (int pct = s[Stat::HpPct]) s.set(Stat::Hp, s[Stat::Hp] * std::max(20, 100 + pct) / 100);
    if (s[Stat::Hp] < 1) s.set(Stat::Hp, 1);
    if (!fresh && oldMax != float(s[Stat::Hp])) u.hp = u.hp * float(s[Stat::Hp]) / oldMax;
    u.flags = f;
    if (u.airborne && (f & bit(Flag::NoFly))) {
        loseSky(u);
    }
    updateMedium(u);
    // Growing and shrinking change the body itself, not just a number.
    float k = bodyScale(s[Stat::Size]) / bodyScale(d.stats[Stat::Size]);
    u.height = d.height * k;
    u.radius = d.radius * k;
    // Speed depends on the medium.
    float v = float(s[Stat::Speed]);
    bool aquatic = f & (bit(Flag::Swimmer) | bit(Flag::Gills) | bit(Flag::Submersible));
    if (u.medium == Medium::Air) v = float(std::max(10, s[Stat::FlySpeed]));
    else if (u.medium != Medium::Ground) {
        v = float(aquatic ? std::max(20, s[Stat::SwimSpeed]) : 8);
        if (!aquatic) {  // thrashing about out of your element
            s.add(Stat::Fight, -int(db_.rules.out_of_element));
            s.add(Stat::Evade, -int(db_.rules.out_of_element));
        } else if (u.medium == Medium::Submerged) {
            s.add(Stat::Evade, 2);
            s.add(Stat::Stealth, 6);
        }
    } else if ((f & bit(Flag::Gills)) && s[Stat::Speed] < 30) {  // beached
        s.add(Stat::Fight, -int(db_.rules.out_of_element));
        s.add(Stat::Evade, -int(db_.rules.out_of_element));
    }
    u.speed = (f & bit(Flag::NoMove)) ? 0 : std::max(0.0f, v * 0.1f * float(std::max(10, 100 + s[Stat::SpeedPct])) * 0.01f);
}
bool World::canAct(const Unit& u) const { return u.life == Life::Active && !(u.flags & bit(Flag::NoAct)) && !u.tumbling; }
bool World::hostileTo(const Unit& a, const Unit& b) const {
    if (a.id == b.id) return false;
    if (a.flags & bit(Flag::Confused)) return true;
    return hostile(a.team, b.team);
}

// Losing flight does not stop you: you keep your speed all the way down.
void World::loseSky(Unit& u) {
    if (!u.airborne) return;
    u.airborne = false;
    if (u.pos.z <= env_->groundHeight(u.pos.x, u.pos.y) + 0.5f) return;
    emit(EventType::Falling, u.id, 0, u.motion.len2d(), u.pos, kNone, Element::Blunt, 0, u.motion);
    if (cfg_.flingBodies) { u.vel = u.motion; u.tumbling = true; }
}
void World::updateMedium(Unit& u) {
    Medium was = u.medium;
    float depth = env_->waterDepth(u.pos.x, u.pos.y);
    if (u.airborne || (u.flags & bit(Flag::Hover))) u.medium = u.airborne ? Medium::Air : Medium::Ground;
    else if (depth <= u.height * 0.6f) u.medium = Medium::Ground;  // wading: the bigger you are, the deeper that is
    else u.medium = u.diving && depth > u.height && (u.flags & (bit(Flag::Gills) | bit(Flag::Submersible))) ? Medium::Submerged : Medium::Surface;
    if (u.medium != was) u.dirty = true;
}

// ---------------------------------------------------------------- senses
bool World::smoke(Vec3 a, Vec3 b) const {
    for (auto& f : fields_) {
        if (!db_.fields[f.def].blocksSight) continue;
        Vec3 d = b - a, c = f.pos - a;
        float l2 = d.x * d.x + d.y * d.y;
        float t = l2 > 0 ? std::clamp((c.x * d.x + c.y * d.y) / l2, 0.0f, 1.0f) : 0;
        if (dist2dSq(a + d * t, f.pos) < f.radius * f.radius) return true;
    }
    return false;
}
bool World::visibleTo(const Unit& o, const Unit& t) const {
    if (t.flags & bit(Flag::Untargetable)) return false;
    float d2 = dist2dSq(o.pos, t.pos);
    if ((o.flags & bit(Flag::Blind)) && d2 > 9) return false;
    if (!(t.flags & bit(Flag::Hidden)) || (o.flags & bit(Flag::TrueSight))) return true;
    float r = std::clamp(8.0f + float(st(o)[Stat::Perceive] - st(t)[Stat::Stealth]) * 0.8f, 1.5f, 40.0f);
    // Guards watch a 120 degree cone; sneaking up from behind works.
    float ang = std::atan2(t.pos.y - o.pos.y, t.pos.x - o.pos.x) - o.facing;
    if (std::cos(ang) < 0.5f) r *= 0.35f;
    if (t.moving) r *= 1.4f;
    return d2 <= r * r;
}
bool World::canSee(UnitId a, UnitId b) const {
    const Unit *o = find(a), *t = find(b);
    if (!o || !t) return false;
    float s = def(*o).sight * (1 - dark_) + t->radius;
    if (dist2dSq(o->pos, t->pos) > s * s || !visibleTo(*o, *t)) return false;
    Vec3 e = o->pos, f = t->pos;
    e.z += o->height * 0.9f;
    f.z += t->height * 0.6f;
    return ((o->flags & bit(Flag::TrueSight)) || !smoke(e, f)) && env_->lineOfSight(e, f);
}

// ---------------------------------------------------------------- grid
void World::rebuildGrid() {
    size_t cells = size_t(gridW_) * gridW_;
    std::fill(cellStart_.begin(), cellStart_.end(), 0u);
    std::fill(blockTeams_.begin(), blockTeams_.end(), 0u);
    cellOf_.resize(units_.size());
    big_.clear();
    guards_.clear();
    uint32_t n = 0;
    for (uint32_t i = 0; i < units_.size(); ++i) {
        const Unit& u = units_[i];
        cellOf_[i] = kForever;
        if (u.life != Life::Active) continue;
        int cx = cellX(u.pos.x), cy = cellX(u.pos.y);
        blockTeams_[size_t(cy / kBlock) * blockW_ + cx / kBlock] |= 1u << u.team;
        if (def(u).interceptor != kNone) guards_.push_back(i);
        if (u.radius > kBig) { big_.push_back(i); continue; }
        cellOf_[i] = uint32_t(cy * gridW_ + cx);
        ++cellStart_[cellOf_[i] + 1];
        ++n;
    }
    for (size_t c = 0; c < cells; ++c) cellStart_[c + 1] += cellStart_[c];
    cellItems_.resize(n);
    // Fill backwards from each cell's end, then the starts are right again.
    for (uint32_t i = uint32_t(units_.size()); i-- > 0;)
        if (cellOf_[i] != kForever) cellItems_[--cellStart_[cellOf_[i] + 1]] = i;
    // cellStart_[c+1] now holds the start of cell c: shift down by one.
    for (size_t c = 0; c < cells; ++c) cellStart_[c] = cellStart_[c + 1];
    cellStart_[cells] = n;
}

UnitId World::pickTarget(const Unit& u) {
    const UnitDef& d = def(u);
    float sight = d.sight * (1 - dark_);
    if (u.stance == Stance::HoldFire) return 0;
    uint32_t foes = (u.flags & bit(Flag::Confused)) ? ~0u : hostile_[u.team];
    // Coarse pass: is anyone hostile even in the neighbourhood?
    int bx0 = cellX(u.pos.x - sight) / kBlock, bx1 = cellX(u.pos.x + sight) / kBlock;
    int by0 = cellX(u.pos.y - sight) / kBlock, by1 = cellX(u.pos.y + sight) / kBlock;
    uint32_t present = 0;
    for (int y = by0; y <= by1; ++y)
        for (int x = bx0; x <= bx1; ++x) present |= blockTeams_[size_t(y) * blockW_ + x];
    if (!(present & foes)) return 0;
    bool antiAir = false, antiGround = false;
    for (DefId w : d.weapons)
        if (db_.weapons[w].range > 0) { antiAir |= db_.weapons[w].antiAir; antiGround |= db_.weapons[w].antiGround; }
    bool powers = !d.powers.empty();
    UnitId best = 0;
    float bestScore = 1e9f;
    auto consider = [&](Unit& t) {
        if (!(foes >> t.team & 1) || t.id == u.id) return;
        float score = std::sqrt(dist2dSq(u.pos, t.pos)) - t.radius + float(t.harassed);
        if (t.routed) score += 15;
        if (t.flags & bit(Flag::Helpless)) score += 4;
        if (score >= bestScore) return;
        // Rifles leave tanks to the people who brought rockets, and they to them.
        const StatBlock& ts = st(t);
        if (d.antiArmour && ts[Stat::Size] >= 5) score -= 12;
        else if (ts[Stat::Armor] + ts[Stat::Hide] > d.punch + 6) score += 15;
        if (score >= bestScore || !visibleTo(u, t)) return;
        bool shoot = t.airborne ? antiAir : antiGround;
        if (!powers && !shoot && !(d.meleeReach > 0 && reachable(u, t, d.meleeReach))) return;
        bestScore = score;
        best = t.id;
    };
    for (float r : {8.0f, 20.0f}) {
        if (r >= sight) break;
        forNear(u.pos, r, consider);
        if (best) return best;
    }
    // Squad mates share what they spot, so a crowd pays for one wide search.
    if (u.squad >= 0 && !(u.flags & bit(Flag::Confused))) {
        Squad& s = squads_[u.squad];
        Unit* t = find(s.spotted);
        if (t && t->life == Life::Active && hostileTo(u, *t) && dist2dSq(u.pos, t->pos) < sight * sight) {
            consider(*t);
            if (best) return best;
        }
    }
    forNear(u.pos, sight, consider);
    if (best && u.squad >= 0) squads_[u.squad].spotted = best;
    return best;
}

// ---------------------------------------------------------------- orders
void World::orderMove(UnitId id, Vec3 p, bool attackMove) {
    if (Unit* u = find(id)) { u->order = attackMove ? Order::AttackMove : Order::Move; u->goal = u->wish = p; u->queued = kNone; if (!attackMove) u->target = 0; }
}
void World::orderAttack(UnitId id, UnitId t) {
    if (Unit* u = find(id)) if (find(t)) { u->order = Order::Attack; u->target = t; u->queued = kNone; }
}
void World::orderFollow(UnitId id, UnitId l) {
    if (Unit* u = find(id)) { u->order = Order::Follow; u->leader = l; u->queued = kNone; }
}
void World::orderStop(UnitId id) {
    if (Unit* u = find(id)) { u->order = Order::Idle; u->goal = u->wish = u->pos; u->target = 0; u->queued = kNone; }
}
void World::setStance(UnitId id, Stance s) {
    if (Unit* u = find(id)) { u->stance = s; if (s == Stance::HoldFire) u->target = 0; }
}
void World::setManualPowers(UnitId id, bool m) { if (Unit* u = find(id)) u->manualPowers = m; }
bool World::setFlying(UnitId id, bool on) {
    Unit* u = find(id);
    if (!u || u->life != Life::Active) return false;
    if (u->dirty) refresh(*u);
    if (on && (!(u->flags & bit(Flag::Flyer)) || (u->flags & bit(Flag::NoFly)))) return false;
    u->airborne = u->wantsAir = on;
    u->dirty = true;
    return true;
}
bool World::setHiding(UnitId id, bool on) {
    Unit* u = find(id);
    if (!u || u->life != Life::Active) return false;
    if (!on) { removeStatus(id, sHiding_); return true; }
    bool seen = false;
    forNear(u->pos, 40, [&](Unit& o) { if (!seen && hostileTo(o, *u) && canAct(o) && canSee(o.id, id)) seen = true; });
    return !seen && addStatus(*u, sHiding_, -1, 0, id, false);
}
bool World::setDiving(UnitId id, bool on) {
    Unit* u = find(id);
    if (!u || u->life != Life::Active || (on && !(u->flags & (bit(Flag::Gills) | bit(Flag::Submersible))))) return false;
    u->diving = on;
    u->dirty = true;
    return true;
}
bool World::board(UnitId who, UnitId vid) {
    Unit *u = find(who), *v = find(vid);
    if (!u || !v || u == v || u->life != Life::Active || v->life != Life::Active || (u->flags & bit(Flag::Vehicle))) return false;
    int cap = def(*v).crew, n = 0;
    for (Unit* c = find(v->pilot); c; c = find(c->nextCrew)) ++n;
    float gap = std::sqrt(dist2dSq(u->pos, v->pos)) - v->radius;
    if (n >= cap || gap > 4 || (n > 0 && v->team != u->team)) return false;
    u->life = Life::Aboard;
    u->vehicle = vid;
    u->nextCrew = 0;
    u->casting = u->queued = kNone;
    u->target = 0;
    if (!v->pilot) { v->pilot = who; v->team = u->team; }
    else {
        Unit* c = find(v->pilot);
        while (find(c->nextCrew)) c = find(c->nextCrew);
        c->nextCrew = who;
    }
    v->dirty = true;
    refresh(*v);
    emit(EventType::Board, who, vid, 0, v->pos);
    return true;
}
void World::leaveVehicle(UnitId who) {
    Unit* u = find(who);
    if (!u || u->life != Life::Aboard) return;
    if (Unit* v = find(u->vehicle)) {
        if (v->pilot == who) v->pilot = u->nextCrew;
        else
            for (Unit* c = find(v->pilot); c; c = find(c->nextCrew))
                if (c->nextCrew == who) { c->nextCrew = u->nextCrew; break; }
        float a = rng_.unit() * 6.2831853f, r = v->radius + u->radius + 0.5f;
        u->pos = {v->pos.x + std::cos(a) * r, v->pos.y + std::sin(a) * r, 0};
        u->pos.z = v->airborne ? v->pos.z : env_->groundHeight(u->pos.x, u->pos.y);
        v->dirty = true;
        emit(EventType::Exit, who, v->id, 0, u->pos);
    }
    u->life = Life::Active;
    u->motion = {};
    u->vehicle = u->nextCrew = 0;
    u->wish = u->goal = u->pos;
    u->order = Order::Idle;
    if (u->pos.z > env_->groundHeight(u->pos.x, u->pos.y) + 1) {
        if (u->flags & bit(Flag::Flyer)) u->airborne = true;
        else if (cfg_.flingBodies) u->tumbling = true;
    }
}
int World::wrest(UnitId who, UnitId vid) {
    Unit *u = find(who), *v = find(vid);
    if (!u || !v || !canAct(*u) || v->life != Life::Active) return -99;
    Unit* p = find(v->pilot);
    if (!p) return 99;
    int crew = 0;
    for (Unit* c = find(p->nextCrew); c; c = find(c->nextCrew)) ++crew;
    const StatBlock &a = st(*u), &b = st(*p);
    // Strength opens the door, skill wins the seat, and a thick hull is hard to get into.
    int attack = a[Stat::Fight] + a[Stat::Might] - fatigued(*u, 20) + rng_.swing();
    int defence = b[Stat::Fight] + b[Stat::Might] + 2 * crew + def(*v).stats[Stat::Armor] / 4 + rng_.swing();
    return attack - defence;
}
void World::setTeam(UnitId id, int team) {
    Unit* u = find(id);
    if (!u) return;
    u->team = u->homeTeam = uint8_t(team & 31);
    u->target = 0;
    u->dirty = true;
}
void World::eject(Unit& v) {
    while (Unit* c = find(v.pilot)) {
        UnitId id = c->id;
        leaveVehicle(id);
        if (v.pilot == id) break;
    }
}
void World::setPosition(UnitId id, Vec3 p, float facing) {
    if (Unit* u = find(id)) {
        Vec3 v = (p - u->pos) * float(tps_);  // call once a tick
        float q = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
        u->motion = q > 600 ? Vec3{} : v;  // a teleport is not speed
        u->moving = dist2dSq(u->pos, p) > 1e-4f;
        u->pos = p;
        u->facing = facing;
        updateMedium(*u);
    }
}
void World::addField(DefId f, Vec3 pos, float radius, float seconds, UnitId source) {
    if (f >= db_.fields.size()) return;
    const FieldDef& d = db_.fields[f];
    if (radius <= 0) radius = d.radius;
    if (seconds <= 0) seconds = d.seconds;
    for (auto& p : fields_)  // overlapping patches of one kind merge
        if (p.def == f && dist2dSq(p.pos, pos) < radius * radius * 0.25f) {
            p.radius = std::max(p.radius, radius);
            p.ends = std::max(p.ends, tick_ + uint32_t(seconds * tps_));
            return;
        }
    if (fields_.size() >= 256) return;
    Unit* s = find(source);
    fields_.push_back({f, pos, radius, 0, source, s ? s->team : uint8_t(31), tick_ + uint32_t(seconds * tps_)});
    emit(EventType::FieldOn, source, 0, seconds, pos, f, Element::Blunt, radius);
}
void World::beginScene(DefId s, UnitId source, int team, float level, float seconds) {
    if (s >= db_.scenes.size()) return;
    if (seconds <= 0) seconds = db_.scenes[s].seconds;
    uint32_t ends = tick_ + uint32_t(seconds * tps_);
    for (auto& x : scenes_)
        if (x.def == s && x.team == team) { x.ends = std::max(x.ends, ends); return; }
    scenes_.push_back({s, source, uint8_t(team), level, ends});
    dark_ = std::max(dark_, db_.scenes[s].dark);
    for (auto& u : units_) u.dirty = true;
    emit(EventType::SceneOn, source, 0, seconds, {}, s);
}

// ---------------------------------------------------------------- upkeep
void World::doRound(Unit& u) {
    StatBlock& s = st(u);
    u.harassed = u.volley = 0;
    if (u.moraleMod < 0) ++u.moraleMod;
    else if (u.moraleMod > 0) --u.moraleMod;
    bool spent = hasStatus(u.id, sSpent_);
    bool resting = tick_ - u.lastAct > uint32_t(roundTicks_);
    float rec = (spent ? db_.rules.out_recovery : resting ? db_.rules.rest_recovery : db_.rules.act_recovery) + float(s[Stat::Recover]);
    u.exertion = std::max(0.0f, u.exertion - std::max(0.0f, rec));
    if (spent && u.exertion < 75) removeStatus(u.id, sSpent_);
    if (s[Stat::Regen] > 0 && !(u.flags & bit(Flag::Unhealing)) && u.hp < float(s[Stat::Hp]))
        u.hp = std::min(float(s[Stat::Hp]), u.hp + std::max(1.0f, float(s[Stat::Hp] * s[Stat::Regen]) * 0.01f));
    if (u.pressure > 0) {  // heads come up again when the shooting stops
        u.pressure = std::max(0.0f, u.pressure - db_.rules.pressure_relief);
        if (u.pressure >= db_.rules.pressure_shaken) addStatus(u, sSuppressed_, 1.3f, 0, 0, false);
        if (u.pressure >= db_.rules.pressure_pinned && (u.flags & bit(Flag::Minion))) addStatus(u, sPinned_, 1.3f, 0, 0, false);
    }
    if (u.flares < s[Stat::Flares] && rng_.pct(8)) ++u.flares;
    // Legs pay for speed, and the more there is to move the more they pay.
    if (u.moving && !u.airborne && !(u.flags & (bit(Flag::Vehicle) | bit(Flag::Mindless)))) u.exertion += motionOf(u.id, u.motion.len2d()).exertion;
    if (!u.target && def(u).guns && tick_ - u.lastAct > uint32_t(2 * roundTicks_)) reload(u.id);
    if (u.fuel < 1 && (u.travel == kNone || db_.travels[u.travel].fuel <= 0))
        for (auto& tr : db_.travels.items) if (tr.fuel > 0) { u.fuel = std::min(1.0f, u.fuel + tr.refuel * db_.rules.round_seconds / tr.fuel); break; }
    if (u.travel != kNone) {
        u.exertion += db_.travels[u.travel].upkeep * std::pow(std::max(1.0f, bodyScale(s[Stat::Size])), 0.35f);
        if (u.exertion >= 100 || (u.flags & (bit(Flag::NoMove) | bit(Flag::NoAct)))) endTravel(u.id, true);
    }
    if (u.medium >= Medium::Surface && !(u.flags & (bit(Flag::Gills) | bit(Flag::Swimmer) | bit(Flag::Submersible) | bit(Flag::Undead) | bit(Flag::Construct)))) addStatus(u, sDrowning_, 3, 0, 0, false);
    u.dirty = true;  // medium, climate and scenes may have shifted
    refresh(u);
    // Toggled powers cost stamina to keep up.
    for (int32_t i = u.firstStatus; i >= 0; i = statuses_[i].next)
        if (statuses_[i].toggle)
            for (DefId p : def(u).powers)
                if (db_.powers[p].sustain > 0)
                    for (auto& e : db_.powers[p].effects)
                        if (e.op == Op::ApplyStatus && e.ref == statuses_[i].def) { u.exertion += db_.powers[p].sustain; break; }
    if (u.exertion >= 90)
        for (int32_t prev = -1, i = u.firstStatus; i >= 0;) {
            int32_t nx = statuses_[i].next;
            if (statuses_[i].toggle) removeStatusAt(u, prev, i, false);
            else prev = i;
            i = nx;
        }
    if (u.triggerMask & 1u << int(Trigger::Round)) {
        bool was = flat_;
        flat_ = true;
        fire(Trigger::Round, u, 0, u.pos);
        flat_ = was;
        if (!usable(u)) return;
    }
    // Auras.
    auto aura = [&](const Aura& a, float level) {
        std::vector<UnitId> ids;
        bool harm = a.effect.op == Op::ApplyStatus && !db_.statuses[a.effect.ref].boon;
        forNear(u.pos, a.radius, [&](Unit& t) {
            if (t.id == u.id && (a.side != Side::Ally || harm)) return;
            bool foe = hostileTo(u, t);
            if (a.side == Side::Any || foe == (a.side == Side::Enemy)) ids.push_back(t.id);
        });
        bool was = flat_;
        flat_ = true;
        for (UnitId t : ids) apply(a.effect, &u, t, u.pos, level, u.team);
        flat_ = was;
    };
    for (auto& a : def(u).auras) aura(a, 0);
    for (int32_t i = u.firstStatus; i >= 0; i = statuses_[i].next) {
        DefId sd = statuses_[i].def;
        if (db_.statuses[sd].auras.empty()) continue;
        float lv = statuses_[i].level;
        for (auto& a : db_.statuses[sd].auras) aura(a, lv);
        if (i >= int32_t(statuses_.size()) || statuses_[i].def != sd) break;  // it ended while acting
    }
    // Dread: the monstrous and the famous shake nerves just by standing there.
    int dread = s[Stat::Dread];
    if (dread > 0) {
        std::vector<int> hit;
        std::vector<UnitId> solo;
        forNear(u.pos, 5 + float(dread), [&](Unit& t) {
            if (!hostileTo(u, t) || (t.flags & (bit(Flag::Mindless) | bit(Flag::Fearless) | bit(Flag::Berserk)))) return;
            t.moraleMod = int8_t(std::max(int(t.moraleMod) - 1, -std::min(dread, 10)));
            if (t.squad < 0) solo.push_back(t.id);
            else if (std::find(hit.begin(), hit.end(), t.squad) == hit.end()) hit.push_back(t.squad);
        });
        for (int q : hit) moraleCheck(q, 10 + dread / 5);
        for (UnitId t : solo) if (Unit* x = find(t)) soloMorale(*x, 8 + dread / 5);
    }
    // Mindless creations fall apart without whoever made them.
    if ((u.flags & bit(Flag::Mindless)) && u.owner) {
        Unit* o = find(u.owner);
        if ((!o || o->life != Life::Active) && rng_.pct(33)) die(u, nullptr);
    }
}

void World::moraleCheck(int q, int difficulty) {
    Squad& s = squads_[q];
    if (s.routed || s.alive <= 0 || s.resolve >= 30) return;
    float bonus = db_.rules.squad_bonus * float(s.alive) / float(std::max(1, s.start));
    if (Unit* l = find(s.leader))
        if (l->life == Life::Active) bonus += float(st(*l)[Stat::Lead]) * 0.2f + ((l->flags & bit(Flag::Inspiring)) ? 1.0f : 0.0f);
    s.lastCheck = s.alive;
    s.hit = false;
    if (s.resolve + bonus + float(rng_.swing()) >= float(difficulty + rng_.swing())) return;
    s.routed = true;
    s.routedAt = tick_;
    for (auto& u : units_)
        if (u.life == Life::Active && u.squad == q) rout(u);
}
void World::rout(Unit& u) {
    if (u.routed || (u.flags & (bit(Flag::Fearless) | bit(Flag::Mindless) | bit(Flag::Berserk) | bit(Flag::Charmed)))) return;
    u.routed = true;
    u.target = 0;
    u.casting = u.queued = kNone;
    emit(EventType::Routed, u.id, 0, 0, u.pos);
}
void World::soloMorale(Unit& u, int difficulty) {
    int r = st(u)[Stat::Resolve] + u.moraleMod;
    if (r >= 30 || (u.flags & (bit(Flag::Fearless) | bit(Flag::Mindless) | bit(Flag::Berserk)))) return;
    if (r + 5 + rng_.swing() >= difficulty + rng_.swing()) return;
    // Headliners get rattled; they do not run unless the rules say so.
    if ((u.flags & (bit(Flag::Hero) | bit(Flag::Villain) | bit(Flag::Kaiju))) && db_.rules.hero_rout <= 0) addStatus(u, sStagger_, 2, 0, 0, false);
    else rout(u);
}
void World::stepSquads() {
    for (auto& s : squads_) { s.alive = 0; s.resolve = 0; }
    for (auto& u : units_) {
        if (u.life != Life::Active || u.squad < 0) continue;
        Squad& s = squads_[u.squad];
        ++s.alive;
        s.resolve += float(st(u)[Stat::Resolve] + u.moraleMod);
    }
    for (size_t q = 0; q < squads_.size(); ++q) {
        Squad& s = squads_[q];
        if (!s.alive) continue;
        s.resolve /= float(s.alive);
        if (!s.routed) {
            if (float(s.alive) <= float(s.lastCheck) * (1 - db_.rules.squad_loss_check)) moraleCheck(int(q), int(db_.rules.fear_base));
            else if (s.alive <= 4 && s.start > 4 && s.hit) moraleCheck(int(q), int(db_.rules.fear_base));
            s.hit = false;
        } else if (tick_ - s.routedAt > uint32_t(db_.rules.rally_seconds * tps_)) {
            s.routedAt = tick_;
            Unit* l = find(s.leader);
            // A leader pulls them together; without one, they might still find their nerve.
            bool led = l && l->life == Life::Active;
            float nerve = s.resolve + (led ? float(st(*l)[Stat::Lead]) * 0.2f : 0.0f);
            if (nerve + float(rng_.swing()) < (led ? 10.0f : 13.0f) + float(rng_.swing())) continue;
            s.routed = false;
            s.lastCheck = s.alive;
            for (auto& u : units_)
                if (u.life == Life::Active && u.squad == int(q) && u.routed) { u.routed = false; u.order = Order::Idle; emit(EventType::Rallied, u.id, led ? l->id : 0, 0, u.pos); }
        }
    }
    // When an army is broken, whoever is left runs.
    for (int t = 0; t < 32; ++t) {
        if (teamStart_[t] < 200 || teamLost_[t] < teamStart_[t] * db_.rules.army_rout) continue;
        for (auto& u : units_)
            if (u.life == Life::Active && u.team == t && !(u.flags & (bit(Flag::Hero) | bit(Flag::Villain) | bit(Flag::Kaiju)))) rout(u);
    }
}
void World::stepScenes() {
    for (size_t i = 0; i < scenes_.size();) {
        Scene sc = scenes_[i];
        const SceneDef& d = db_.scenes[sc.def];
        Unit* src = find(sc.source);
        if (tick_ >= sc.ends || (d.upheld && sc.source && (!src || src->life != Life::Active))) {
            scenes_.erase(scenes_.begin() + long(i));
            dark_ = 0;
            for (auto& x : scenes_) dark_ = std::max(dark_, db_.scenes[x.def].dark);
            for (auto& u : units_) u.dirty = true;
            emit(EventType::SceneOff, sc.source, 0, 0, {}, sc.def);
            continue;
        }
        for (float n = d.strikes; n > 0 && !units_.empty(); n -= 1) {
            if (!rng_.pct(n * 100)) break;
            // A few tries to find a random victim on the right side.
            for (int k = 0; k < 12; ++k) {
                Unit& t = units_[size_t(rng_.below(int(units_.size())))];
                if (t.life != Life::Active) continue;
                bool foe = hostile(sc.team, t.team);
                if ((d.side == Side::Enemy && !foe) || (d.side == Side::Ally && foe)) continue;
                Vec3 p = t.pos;
                p.x += (rng_.unit() - 0.5f) * 8;
                p.y += (rng_.unit() - 0.5f) * 8;
                std::vector<UnitId> ids;
                forNear(p, d.strikeRadius, [&](Unit& v) { ids.push_back(v.id); });
                for (auto& e : d.strikeEffects) {
                    if (e.op == Op::MakeField || e.op == Op::Structure || e.op == Op::Summon) apply(e, src, 0, p, sc.level, sc.team);
                    else for (UnitId v : ids) apply(e, src, v, p, sc.level, sc.team);
                }
                break;
            }
        }
        ++i;
    }
}
void World::stepFields() {
    bool was = flat_;
    flat_ = true;
    for (size_t i = 0; i < fields_.size(); ++i) {
        FieldPatch f = fields_[i];
        if (tick_ >= f.ends) continue;
        const FieldDef& d = db_.fields[f.def];
        if (!d.effects.empty()) {
            std::vector<UnitId> ids;
            forNear(f.pos, f.radius, [&](Unit& u) { if (d.rises || u.pos.z < f.pos.z + 3) ids.push_back(u.id); });
            for (UnitId id : ids)
                for (auto& e : d.effects) apply(e, find(f.source), id, f.pos, f.level, f.team);
        }
        if (d.spread > 0 && rng_.pct(d.spread)) {
            float a = rng_.unit() * 6.2831853f;
            addField(f.def, {f.pos.x + std::cos(a) * f.radius * 1.2f, f.pos.y + std::sin(a) * f.radius * 1.2f, f.pos.z}, f.radius * 0.8f, d.seconds * 0.6f, f.source);
        }
    }
    flat_ = was;
    for (size_t i = 0; i < fields_.size();) {
        if (tick_ >= fields_[i].ends) {
            emit(EventType::FieldOff, 0, 0, 0, fields_[i].pos, fields_[i].def);
            fields_[i] = fields_.back();
            fields_.pop_back();
        } else ++i;
    }
}

// ---------------------------------------------------------------- decisions
void World::think(Unit& u) {
    // Expiring effects.
    for (int32_t prev = -1, i = u.firstStatus; i >= 0;) {
        int32_t nx = statuses_[i].next;
        if (tick_ >= statuses_[i].ends) { removeStatusAt(u, prev, i, true); if (u.life != Life::Active) return; prev = -1; i = u.firstStatus; }
        else { prev = i; i = nx; }
    }
    if (u.expires && tick_ >= u.expires) { die(u, nullptr); return; }
    if (u.formUntil && tick_ >= u.formUntil) changeForm(u, u.originalDef, 0);
    if (u.dirty) refresh(u);
    u.wish = u.pos;
    if (!canAct(u)) return;
    const UnitDef& d = def(u);
    if (u.wantsAir && !u.airborne && (u.flags & bit(Flag::Flyer)) && !(u.flags & bit(Flag::NoFly))) { u.airborne = true; u.dirty = true; }

    if (u.routed) {
        Vec3 away{u.pos.x, u.pos.y, 0};
        float best = 1e9f;
        const Unit* near = nullptr;
        forNear(u.pos, 25, [&](Unit& t) {
            if (!hostile(u.team, t.team)) return;
            float q = dist2dSq(u.pos, t.pos);
            if (q < best) { best = q; near = &t; }
        });
        Vec3 dir = near ? u.pos - near->pos : away;
        float l = std::max(0.01f, dir.len2d());
        u.wish = {u.pos.x + dir.x / l * 30, u.pos.y + dir.y / l * 30, u.pos.z};
        // Comics are kind: a cornered crook throws down the gun.
        if (near && best < 9 && (u.flags & bit(Flag::Minion)) && (near->flags & bit(Flag::Hero)) && db_.rules.surrender > 0 && rng_.pct(30)) {
            u.life = Life::Surrendered;
            teamLost_[u.homeTeam] += float(st(u)[Stat::Hp]);
            emit(EventType::Surrendered, u.id, near->id, 0, u.pos);
        }
        if (std::fabs(u.pos.x) > cfg_.extent - 2 || std::fabs(u.pos.y) > cfg_.extent - 2) { teamLost_[u.homeTeam] += float(st(u)[Stat::Hp]); release(slot(u)); }
        return;
    }

    bool berserk = u.flags & bit(Flag::Berserk);
    Unit* t = find(u.target);
    auto valid = [&](Unit* x) { return x && x->life == Life::Active && x != &u && (u.order == Order::Attack || hostileTo(u, *x)) && visibleTo(u, *x); };
    if (!valid(t)) {
        t = nullptr;
        u.target = 0;
        if (u.order == Order::Attack) u.order = Order::Idle;
    }
    bool stuck = t && inReach(u, *t, db_.weapons[d.weapons.empty() ? 0 : d.weapons[0]]);
    if (u.order != Order::Attack && (!t || (!stuck && !(u.target && rng_.below(3))))) {
        UnitId was = u.target;
        u.target = pickTarget(u);
        t = find(u.target);
        if (t && !was) emit(EventType::Spotted, u.id, u.target, 0, u.pos);
    }
    if (u.queued == kNone && u.casting == kNone && tick_ >= u.busyUntil && !u.manualPowers && !d.powers.empty() && u.stance != Stance::HoldFire && choosePower(u)) return;

    // Where to stand.
    Unit* leader = u.order == Order::Follow ? find(u.leader) : nullptr;
    bool chase = t && (berserk || (u.order != Order::Move && u.order != Order::Hold && u.stance == Stance::Free));
    if (leader && t && !berserk && dist2dSq(leader->pos, t->pos) > 20 * 20) chase = false;
    if (u.queued != kNone) {
        Unit* q = find(u.queuedTarget);
        u.wish = q ? q->pos : u.queuedPos;
    } else if (chase) {
        float gap = std::sqrt(dist2dSq(u.pos, t->pos)) - t->radius - u.radius;
        float want = d.ranged ? d.bestRange * 0.85f : std::max(0.2f, d.meleeReach * 0.8f);
        // Casters hang back while they have the breath to cast.
        bool caster = d.standOff > 0 && !berserk && !(u.flags & bit(Flag::NoPowers)) && u.exertion < 80;
        if (caster) want = d.standOff;
        bool clear = gap <= want && (!d.ranged || (!d.weapons.empty() && db_.weapons[d.weapons[0]].indirect) || env_->lineOfSight(u.pos + Vec3{0, 0, u.height * 0.8f}, t->pos + Vec3{0, 0, t->height * 0.6f}));
        if (!clear) u.wish = t->pos;
        else if (u.airborne && !d.ranged && !caster) u.wish.z = t->pos.z + t->height * 0.6f;
    } else if (u.order == Order::Move || u.order == Order::AttackMove) {
        if (dist2dSq(u.pos, u.goal) < 1.5f) u.order = Order::Idle;
        else u.wish = u.goal;
    } else if (leader) {
        float a = float(u.id % 12) * 0.5236f, r = 3.0f + float(u.id % 3) * 1.5f + leader->radius;
        Vec3 spot{leader->pos.x + std::cos(a) * r, leader->pos.y + std::sin(a) * r, leader->pos.z};
        if (dist2dSq(u.pos, spot) > 4) u.wish = spot;
    }
}

// Ordinary shots die a few metres into the water.
bool World::waterBlocks(const Unit& a, const Unit& t, const WeaponDef& w) const {
    if (w.underwater || (a.medium != Medium::Submerged && t.medium != Medium::Submerged)) return false;
    if (a.medium == Medium::Submerged && t.medium == Medium::Submerged) return dist2dSq(a.pos, t.pos) > 100;
    return true;
}
bool World::inReach(const Unit& u, const Unit& t, const WeaponDef& w) const {
    float gap = std::sqrt(dist2dSq(u.pos, t.pos)) - t.radius - u.radius;
    if (w.range > 0) return gap <= w.range && gap >= w.minRange && (t.airborne ? w.antiAir : w.antiGround) && !waterBlocks(u, t, w);
    return gap <= w.reach && reachable(u, t, w.reach);
}

void World::engage(Unit& u) {
    Unit* t = find(u.target);
    if (!t || t->life != Life::Active) { u.target = 0; return; }
    const UnitDef& d = def(u);
    u.facing = std::atan2(t->pos.y - u.pos.y, t->pos.x - u.pos.x);
    if ((u.flags & bit(Flag::Charmed)) == 0 && u.order != Order::Attack && !hostileTo(u, *t)) { u.target = 0; return; }
    bool disarmed = u.flags & bit(Flag::Disarmed);
    float rate = 0;
    int strain = 0;
    bool bears = false, fired = false;
    uint32_t soon = kForever;
    // Melee with everything that reaches; otherwise shoot with everything that bears.
    for (int pass = 0; pass < 2 && rate == 0; ++pass) {
        for (size_t i = 0; i < d.weapons.size(); ++i) {
            const WeaponDef& w = db_.weapons[d.weapons[i]];
            if ((w.range > 0) != (pass == 1)) continue;
            if (disarmed && w.hands > 0 && w.damage > 0 && i == 0 && d.weapons.size() > 1) continue;
            if (!inReach(u, *t, w)) continue;
            if (pass == 1 && !w.indirect && !env_->lineOfSight(u.pos + Vec3{0, 0, u.height * 0.8f}, t->pos + Vec3{0, 0, t->height * 0.6f})) continue;
            if (pass == 1) {  // every gun keeps its own time
                if (w.heavy && d.guns > 1 && u.order != Order::Attack && !worthy(*t)) continue;
                bears = true;
                Mount& m = *mount(u, d.weapons[i]);
                if (tick_ < m.ready) { soon = std::min(soon, m.ready); continue; }
                if (aimAt(u.id, d.weapons[i], t->id) < 1) { soon = tick_ + 1; continue; }
                fired = true;
                rangedAttack(u, *t, d.weapons[i]);
                soon = std::min(soon, m.ready);
            } else {
                meleeAttack(u, *t, d.weapons[i]);
                rate = std::max(rate, w.rate);
            }
            strain += w.strain;
            if (!usable(u)) return;
            if (!find(u.target) || t->life != Life::Active) break;
        }
    }
    if (bears) u.nextAttack = std::max(tick_ + 1, soon);
    if (rate == 0 && !fired) return;
    const StatBlock& s = st(u);
    u.exertion = std::min(db_.rules.exertion_max, u.exertion + float(std::max(0, s[Stat::Strain]) + strain));
    u.lastAct = tick_;
    if (rate > 0) u.nextAttack = tick_ + uint32_t(std::max(1.0f, rate * tps_ * 100.0f / float(std::max(20, 100 + s[Stat::Haste]))));
    if (rate > 0) reveal(u);  // guns see to that themselves: some are silenced
}

void World::act(Unit& u) {
    if (u.exertion >= 100 && !(u.flags & bit(Flag::Mindless)) && !hasStatus(u.id, sSpent_)) {
        addStatus(u, sSpent_, -1, 0, 0, false);
        emit(EventType::Exhausted, u.id, 0, u.exertion, u.pos);
    }
    if (u.dirty) refresh(u);
    if (!canAct(u)) {
        if (u.casting != kNone) { emit(EventType::CastFail, u.id, u.castTarget, 0, u.pos, u.casting); u.casting = kNone; }
        return;
    }
    if (u.casting != kNone) {
        if (tick_ >= u.busyUntil) release(u);
        return;
    }
    if (tick_ < u.busyUntil || u.routed) return;
    if (u.queued != kNone) {
        DefId p = u.queued;
        Unit* t = find(u.queuedTarget);
        Vec3 at = t ? t->pos : u.queuedPos;
        float lv = powerLevel(u.id, p) + float(u.queuedCharges);
        float gap = std::sqrt(dist2dSq(u.pos, at)) - u.radius - (t ? t->radius : 0);
        if (u.queuedTarget && (!t || t->life != (db_.powers[p].target == Targeting::Fallen ? Life::Downed : Life::Active))) u.queued = kNone;
        else if (gap <= db_.powers[p].range.at(std::max(0.0f, lv)) || (u.queuedTarget == u.id)) {
            if (!beginCast(u, p, u.queuedTarget, at, u.queuedCharges)) emit(EventType::CastFail, u.id, u.queuedTarget, 1, u.pos, p);
            u.queued = kNone;
            u.wish = u.pos;
        }
        return;
    }
    if (u.target && tick_ >= u.nextAttack && u.stance != Stance::HoldFire) engage(u);
}

// ---------------------------------------------------------------- movement
// Flyers have weight: they build speed, bank round and overshoot. Winged craft
// cannot stop in the air, so they make attack runs and circle back.
void World::fly(Unit& u, float dt) {
    bool winged = u.flags & bit(Flag::Winged);
    Vec3 to = u.wish - u.pos;
    float l = to.len2d(), top = u.speed;
    Vec3 want{0, 0, 0};
    if (winged) {
        float now = u.motion.len2d();
        Vec3 heading = now > 1 ? u.motion * (1 / now) : Vec3{std::cos(u.facing), std::sin(u.facing), 0};
        if (l < top * 0.5f && tick_ >= u.passUntil) u.passUntil = tick_ + uint32_t(tps_ * 2);
        Vec3 aim = tick_ < u.passUntil || l < 1 ? heading : Vec3{to.x / l, to.y / l, 0};
        want = aim * top;
    } else if (l > 0.3f) want = Vec3{to.x / l, to.y / l, 0} * std::min(top, l * 2.5f);
    Vec3 dv{want.x - u.motion.x, want.y - u.motion.y, 0};
    float n = dv.len2d(), most = top * (winged ? 0.7f : 2.2f) * dt;
    if (n > most) dv = dv * (most / n);
    Vec3 v{u.motion.x + dv.x, u.motion.y + dv.y, 0};
    if (winged) {
        float q = v.len2d();
        if (q > 0.1f && q < top * 0.5f) v = v * (top * 0.5f / q);
    }
    float lim = cfg_.extent - 0.5f;
    Vec3 next{std::clamp(u.pos.x + v.x * dt, -lim, lim), std::clamp(u.pos.y + v.y * dt, -lim, lim), u.pos.z};
    if (env_->solid(next)) { next.x = u.pos.x; next.y = u.pos.y; next.z += 6 * dt; v = {}; }  // climb over
    float ground = env_->groundHeight(next.x, next.y) + env_->waterDepth(next.x, next.y);
    float cruise = ground + (winged ? 30.0f : std::max(8.0f, u.height * 1.2f));
    float z = !winged && l < 10 && u.wish.z > ground - 50 && u.target ? std::clamp(u.wish.z, ground, cruise + 40) : cruise;
    float rate = std::max(5.0f, top * 0.6f) * dt;
    float dz = std::clamp(z - next.z, -rate, rate);
    next.z += dz;
    u.moving = v.len2d() > 0.5f;
    if (u.moving) u.facing = std::atan2(v.y, v.x);
    u.pos = next;
    u.motion = {v.x, v.y, dz / dt};
}
void World::move(Unit& u, float dt) {
    if (!cfg_.moveUnits) return;
    if (u.airborne) {
        if (u.flags & (bit(Flag::NoMove) | bit(Flag::NoAct))) u.wish = u.pos;
        fly(u, dt);
        return;
    }
    Vec3 was = u.pos;
    u.moving = false;
    bool free = u.speed > 0 && u.casting == kNone && !(u.flags & (bit(Flag::NoMove) | bit(Flag::NoAct)));
    Vec3 dir = u.wish - u.pos;
    float l = dir.len2d();
    if (free && l > 0.3f) {
        float step = std::min(u.speed * dt, l);
        Vec3 next{u.pos.x + dir.x / l * step, u.pos.y + dir.y / l * step, u.pos.z};
        // Keep a little elbow room: lean away from one neighbour a tick.
        uint32_t c = uint32_t(cellX(u.pos.y) * gridW_ + cellX(u.pos.x));
        uint32_t n = cellStart_[c + 1] - cellStart_[c];
        if (n > 1) {
            const Unit& o = units_[cellItems_[cellStart_[c] + (tick_ + slot(u)) % n]];
            if (o.id != u.id && o.life == Life::Active) {
                Vec3 off = u.pos - o.pos;
                float q = off.len2d(), room = u.radius + o.radius + 0.1f;
                if (q < room && q > 1e-3f) { next.x += off.x / q * step * 0.8f; next.y += off.y / q * step * 0.8f; }
            }
        }
        float lim = cfg_.extent - 0.5f;
        next.x = std::clamp(next.x, -lim, lim);
        next.y = std::clamp(next.y, -lim, lim);
        if (!env_->solid({next.x, next.y, env_->groundHeight(next.x, next.y) + u.height * 0.5f})) {
            u.pos.x = next.x;
            u.pos.y = next.y;
            u.moving = true;
            u.facing = std::atan2(dir.y, dir.x);
        }
    }
    updateMedium(u);
    float ground = env_->groundHeight(u.pos.x, u.pos.y);
    float depth = u.medium >= Medium::Surface ? env_->waterDepth(u.pos.x, u.pos.y) : 0;
    u.pos.z = ground + (u.medium == Medium::Surface ? depth - u.height * 0.8f : u.medium == Medium::Submerged ? std::max(0.0f, std::min(depth - u.height - 4, depth * 0.5f)) : 0);
    u.motion = (u.pos - was) * (1 / dt);
    u.motion.z = 0;  // stepping off a kerb or a pier is not a launch
}
void World::trample(Unit& u) {
    int size = st(u)[Stat::Size];
    std::vector<UnitId> ids;
    forNear(u.pos, u.radius, [&](Unit& t) {
        if (t.id != u.id && !t.airborne && hostileTo(u, t) && st(t)[Stat::Size] <= size - 2 && tick_ >= t.nextTrample) ids.push_back(t.id);
    });
    for (UnitId id : ids) {
        Unit* t = find(id);
        if (!t || t->life != Life::Active) continue;
        t->nextTrample = tick_ + uint32_t(tps_);
        int roll = rng_.below(6) + rng_.below(6) + rng_.below(6) + 3;
        bool dodge = !(t->flags & (bit(Flag::Helpless) | bit(Flag::NoAct))) && evadeScore(*t) >= roll;
        Blow b;
        b.amount = dodge ? 0.5f : 7.0f + float(size * 2);
        b.armour = dodge ? Armour::Ignore : Armour::Half;
        b.flat = dodge;
        b.melee = true;
        float dealt = strike(&u, *t, b, 0);
        if (!dodge && dealt > 0 && (t = find(id))) knock(*t, u.pos, float(size) * 2, 0.3f, u.id);
    }
    if (size >= 7 && tick_ % uint32_t(std::max(1, tps_ / 3)) == 0) emit(EventType::Structure, u.id, 0, float(size * size) * 0.6f, u.pos, kNone, Element::Blunt, u.radius);
}
void World::tumble(Unit& u, float dt) {
    u.motion = u.vel;
    u.vel.z -= db_.rules.gravity * dt;
    Vec3 next = u.pos + u.vel * dt;
    float ground = env_->groundHeight(next.x, next.y);
    float flat = u.vel.len2d();
    if (flat > 2 && env_->solid({next.x, next.y, std::max(next.z, ground) + u.height * 0.5f})) {
        int size = st(u)[Stat::Size];
        emit(EventType::Structure, u.id, 0, flat * float(size) * db_.rules.structure_scale, next, kNone, Element::Blunt, u.radius + 0.5f);
        reportImpact(u.id, flat);
        u.vel.x *= -0.2f;
        u.vel.y *= -0.2f;
        next.x = u.pos.x;
        next.y = u.pos.y;
    } else if (flat > 6) {
        // Bowling: a flying body knocks over whoever it meets.
        UnitId id = u.id;
        std::vector<UnitId> ids;
        int size = st(u)[Stat::Size];
        forNear(next, u.radius, [&](Unit& t) { if (t.id != id && !t.tumbling && st(t)[Stat::Size] <= size + 1 && std::fabs(t.pos.z - next.z) < 2.5f) ids.push_back(t.id); });
        for (UnitId t : ids) {
            Unit* x = find(t);
            if (!x || x->life != Life::Active) continue;
            Blow b;
            b.amount = flat * db_.rules.impact_damage;
            b.armour = Armour::Half;
            strike(nullptr, *x, b, 0);
            if ((x = find(t))) knock(*x, u.pos, flat * 0.6f, 0.3f, 0);
            u.vel.x *= 0.7f;
            u.vel.y *= 0.7f;
        }
    }
    if (next.z <= ground) {
        float down = -u.vel.z;
        next.z = ground;
        bool splash = env_->waterDepth(next.x, next.y) > u.height * 0.6f;
        float hit = std::sqrt(down * down + flat * flat * 0.25f);
        if (hit > 7) reportImpact(u.id, splash ? hit * 0.4f : hit, true);
        u.vel.z = down > 7 ? down * 0.25f : 0;
        u.vel.x *= 0.55f;
        u.vel.y *= 0.55f;
        if (u.vel.len2d() < 1.5f && u.vel.z < 1) {
            u.vel = {};
            u.tumbling = false;
            if (usable(u) && (u.triggerMask & 1u << int(Trigger::Land))) fire(Trigger::Land, u, 0, next);
            if ((u.flags & bit(Flag::Flyer)) && !(u.flags & bit(Flag::NoFly)) && usable(u)) u.airborne = true;
        }
    }
    float lim = cfg_.extent - 0.5f;
    next.x = std::clamp(next.x, -lim, lim);
    next.y = std::clamp(next.y, -lim, lim);
    u.pos = next;
    u.wish = next;
}

// ---------------------------------------------------------------- the tick
void World::step() {
    ++tick_;
    const float dt = 1.0f / float(tps_);
    rebuildGrid();
    stepShots(dt);
    if (tick_ % uint32_t(tps_) == 0) stepFields();
    if (tick_ % uint32_t(std::max(1, tps_ / 2)) == 0) stepSquads();
    if (tick_ % uint32_t(roundTicks_) == 0) stepScenes();
    // Work is spread out: each unit thinks twice a second and does its
    // upkeep once a round, on its own tick.
    for (uint32_t i = 0; i < units_.size(); ++i) {
        Unit& u = units_[i];
        switch (u.life) {
        case Life::Empty: case Life::Aboard: continue;
        case Life::Downed: case Life::Dead:
            if (u.tumbling) tumble(u, dt);
            if (tick_ >= u.stateUntil) {
                if (u.life == Life::Downed) die(u, nullptr);
                else release(i);
            }
            continue;
        case Life::Surrendered: continue;
        case Life::Active: break;
        }
        if (u.tumbling) { tumble(u, dt); if (!usable(u)) continue; }
        if ((tick_ + i) % uint32_t(roundTicks_) == 0) { doRound(u); if (!usable(u)) continue; }
        if ((tick_ + i) % think_ == 0) { think(u); if (!usable(u)) continue; }
        act(u);
        if (!usable(u) || u.tumbling) continue;
        move(u, dt);
        if (u.travel != kNone && (tick_ + i) % uint32_t(std::max(1, tps_ / 4)) == 0) { travelTick(u); if (!usable(u)) continue; }
        if (u.moving && (tick_ + i) % uint32_t(std::max(1, tps_ / 6)) == 0 && cfg_.moveUnits && !u.airborne && dist2dSq(u.motion, {}) > db_.rules.sprint_free * db_.rules.sprint_free) bowl(u);
        if (!usable(u)) continue;
        if (u.moving && (u.flags & bit(Flag::Trample)) && (tick_ + i) % uint32_t(std::max(1, tps_ / 10)) == 0) trample(u);
    }
}

uint64_t World::hash() const {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](const void* p, size_t n) {
        auto b = static_cast<const unsigned char*>(p);
        for (size_t i = 0; i < n; ++i) h = (h ^ b[i]) * 1099511628211ull;
    };
    for (auto& u : units_) {
        if (u.life == Life::Empty) continue;
        mix(&u.id, 4); mix(&u.life, 1); mix(&u.pos, sizeof u.pos); mix(&u.hp, 4); mix(&u.exertion, 4); mix(&u.target, 4);
    }
    mix(&rng_.s, 8);
    return h;
}
}  // namespace nh::combat
