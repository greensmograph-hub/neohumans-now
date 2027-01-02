// Hits, harm and everything an effect can do.
#include <algorithm>
#include <cstdio>

#include "combat/world.h"

namespace nh::combat {
namespace {
constexpr uint32_t kForever = 0xFFFFFFFFu;
constexpr int kMaxDepth = 4;  // effects that set off effects stop here
const int kXpSteps[] = {60, 180, 450, 1000, 2200};
bool helps(Op op) {
    return op == Op::Heal || op == Op::Repair || op == Op::Refresh || op == Op::Charge || op == Op::Cleanse || op == Op::Rally || op == Op::Revive || op == Op::Link || op == Op::Mirror;
}
}  // namespace

// ---------------------------------------------------------------- statuses
bool World::hasStatus(UnitId id, DefId s) const {
    const Unit* u = find(id);
    if (!u) return false;
    for (int32_t i = u->firstStatus; i >= 0; i = statuses_[i].next)
        if (statuses_[i].def == s) return true;
    return false;
}
std::vector<ActiveStatus> World::statusesOf(UnitId id) const {
    std::vector<ActiveStatus> v;
    if (const Unit* u = find(id))
        for (int32_t i = u->firstStatus; i >= 0; i = statuses_[i].next) v.push_back(statuses_[i]);
    return v;
}
bool World::addStatus(Unit& t, DefId s, float seconds, float level, UnitId src, bool toggle) {
    if (s >= db_.statuses.size()) return false;
    const StatusDef& d = db_.statuses[s];
    if (t.flags & d.immuneFlags) return false;
    if (d.only && !(t.flags & d.only)) return false;
    for (int32_t i = t.firstStatus; i >= 0; i = statuses_[i].next)
        if (d.tags & db_.statuses[statuses_[i].def].immuneTags) return false;
    // Opposites cancel: soaking someone puts out the fire.
    for (DefId c : d.cancels) removeStatus(t.id, c);
    if (seconds == 0) seconds = d.seconds;
    uint32_t ends = seconds < 0 ? kForever : tick_ + std::max(1u, uint32_t(seconds * float(tps_)));
    t.dirty = true;
    for (int32_t i = t.firstStatus; i >= 0; i = statuses_[i].next)
        if (statuses_[i].def == s) {
            auto& a = statuses_[i];
            a.ends = std::max(a.ends, ends);
            a.level = std::max(a.level, level);
            if (a.stacks < d.maxStacks) ++a.stacks;
            return true;
        }
    int32_t n;
    if (!freeStatuses_.empty()) { n = freeStatuses_.back(); freeStatuses_.pop_back(); }
    else { n = int32_t(statuses_.size()); statuses_.emplace_back(); }
    statuses_[n] = {s, 1, level, src, ends, t.firstStatus, toggle};
    t.firstStatus = n;
    t.flags |= d.grants;
    t.triggerMask |= d.triggerMask;
    if (d.grants & bit(Flag::Charmed)) {
        if (Unit* m = find(src)) t.team = m->team;
        t.target = 0;
        t.routed = false;
        t.order = Order::Idle;
    }
    if ((d.grants & bit(Flag::NoAct)) && t.casting != kNone) {
        emit(EventType::CastFail, t.id, t.castTarget, 0, t.pos, t.casting);
        t.casting = kNone;
    }
    if (!d.quiet) emit(d.injury ? EventType::Injury : EventType::StatusOn, src, t.id, seconds, t.pos, s);
    return true;
}
void World::removeStatusAt(Unit& u, int32_t prev, int32_t at, bool expired) {
    DefId s = statuses_[at].def;
    const StatusDef& d = db_.statuses[s];
    float level = statuses_[at].level;
    UnitId src = statuses_[at].source;
    if (prev < 0) u.firstStatus = statuses_[at].next;
    else statuses_[prev].next = statuses_[at].next;
    freeStatuses_.push_back(at);
    statuses_[at].next = -1;
    u.dirty = true;
    emit(EventType::StatusOff, src, u.id, 0, u.pos, s);
    if (d.grants & bit(Flag::Charmed)) { u.team = u.homeTeam; u.target = 0; u.flags &= ~bit(Flag::Charmed); }
    if (expired && (d.triggerMask & 1u << int(Trigger::Expire)) && depth_ < kMaxDepth && u.life == Life::Active) {
        ++depth_;
        for (auto& t : d.triggers)
            if (t.when == Trigger::Expire) {
                Unit* by = find(src) ? find(src) : &u;
                apply(t.effect, by, t.effect.area ? 0 : u.id, u.pos, level, by->team);
            }
        --depth_;
    }
}
void World::removeStatus(UnitId id, DefId s) {
    Unit* u = find(id);
    if (!u) return;
    for (int32_t prev = -1, i = u->firstStatus; i >= 0; prev = i, i = statuses_[i].next)
        if (statuses_[i].def == s) { removeStatusAt(*u, prev, i, false); return; }
}
void World::clearStatuses(Unit& u) {
    while (u.firstStatus >= 0) {
        int32_t i = u.firstStatus;
        u.firstStatus = statuses_[i].next;
        statuses_[i].next = -1;
        freeStatuses_.push_back(i);
    }
    u.dirty = true;
}
bool World::applyStatus(UnitId t, DefId s, float seconds, float level, UnitId src) {
    Unit* u = find(t);
    return u && u->life == Life::Active && addStatus(*u, s, seconds, level, src, false);
}

void World::restore(UnitId id) {
    Unit* u = find(id);
    if (!u || u->life != Life::Active) return;
    refresh(*u);
    u->hp = float(st(*u)[Stat::Hp]);
}

float World::bleedOutLeft(UnitId id) const {
    const Unit* u = get(id);
    if (!u || u->life != Life::Downed || u->stateUntil <= tick_) return 0.0f;
    return float(u->stateUntil - tick_) / float(tps_);
}

bool World::revive(UnitId target, UnitId by, float healthShare) {
    Unit* t = find(target);
    if (!t || t->life != Life::Downed) return false;
    t->life = Life::Active;
    t->dirty = true;
    refresh(*t);
    const float maxHp = float(st(*t)[Stat::Hp]);
    t->hp = std::clamp(maxHp * healthShare, 1.0f, maxHp);
    t->exertion = 50;
    teamLost_[t->homeTeam] -= maxHp;
    emit(EventType::Revived, by, t->id, t->hp, t->pos);
    return true;
}

// ---------------------------------------------------------------- scores
int World::attackScore(const Unit& u, int weapon) const { return st(u)[Stat::Fight] + weapon - fatigued(u, 20) + (u.flags & bit(Flag::Berserk) ? st(u)[Stat::Fury] : 0); }
int World::evadeScore(const Unit& u) const {
    if (u.flags & (bit(Flag::Helpless) | bit(Flag::NoAct))) return 0;
    int e = st(u)[Stat::Evade] - fatigued(u, 20);
    if (u.routed) e -= 4;
    return std::max(0, e);
}
// How fast the attacker is bearing down on the target, m/s.
float World::closing(const Unit& a, const Unit& t) const {
    Vec3 d = t.pos - a.pos, v = a.motion - t.motion;
    float l = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
    return l < 0.01f ? 0 : std::max(0.0f, (v.x * d.x + v.y * d.y + v.z * d.z) / l);
}
bool World::reachable(const Unit& a, const Unit& t, float reach) const {
    if (a.airborne) return t.medium != Medium::Submerged;  // flyers swoop
    return t.pos.z <= a.pos.z + a.height + reach && a.pos.z <= t.pos.z + t.height + reach;
}
// Where a blow lands depends on who can reach what: street thugs hack at a
// giant's shins, a flying hero goes for the jaw.
int World::pickZone(const Unit& a, const Unit& t, bool melee) {
    const BodyDef& b = db_.bodies[def(t).body];
    float lo = -1e9f, hi = 1e9f;
    if (melee && !a.airborne) {
        lo = (a.pos.z - 1.0f - t.pos.z) / t.height;
        hi = (a.pos.z + a.height * 1.1f + 0.5f - t.pos.z) / t.height;
    }
    int total = 0;
    for (auto& z : b.zones) if (z.low <= hi && z.high >= lo) total += z.weight;
    if (!total) return 0;
    int r = rng_.below(total);
    for (size_t i = 0; i < b.zones.size(); ++i) {
        auto& z = b.zones[i];
        if (z.low <= hi && z.high >= lo && (r -= z.weight) < 0) return int(i);
    }
    return 0;
}
float World::protection(const Unit& t, int zone, const Unit* from, bool top) const {
    const StatBlock& s = st(t);
    const BodyDef& b = db_.bodies[def(t).body];
    float worn;
    if (zone < 0) worn = 0.9f * float(s[Stat::Armor]) + 0.1f * float(s[Stat::HeadArmor]);
    else worn = float(b.zones[size_t(zone)].kind == ZoneKind::Head ? s[Stat::HeadArmor] : s[Stat::Armor]);
    if (top) worn *= std::min(b.front, std::min(b.side, b.rear));
    else if (from && (b.front != 1 || b.side != 1 || b.rear != 1)) {
        float c = std::cos(std::atan2(from->pos.y - t.pos.y, from->pos.x - t.pos.x) - t.facing);
        worn *= c > 0.6f ? b.front : c < -0.6f ? b.rear : b.side;
    }
    float hide = float(std::max(0, s[Stat::Hide]));
    worn = std::max(0.0f, worn);
    // Worn armour over tough skin overlaps: diminishing returns toward the cap.
    return worn + hide - std::min(worn, db_.rules.armour_cap) * std::min(hide, db_.rules.armour_cap) / db_.rules.armour_cap;
}

// ---------------------------------------------------------------- one blow
float World::strike(Unit* a, Unit& t, Blow b, float level) {
    if (t.life != Life::Active || (t.flags & bit(Flag::Protected)) || b.amount <= 0) return 0;
    UnitId tid = t.id, aid = a ? a->id : 0;
    const StatBlock& s = st(t);
    b.scale *= react(a, t, b.element, level);
    // Water has its own rules: fire drowns, current and sound carry.
    if (t.medium >= Medium::Surface) {
        bool deep = t.medium == Medium::Submerged;
        if (b.element == Element::Fire) b.scale *= deep ? 0.2f : 0.7f;
        else if (b.element == Element::Sonic) b.scale *= 1.25f;
        else if (b.element == Element::Shock && !b.flat && depth_ < 2 && t.life == Life::Active) {
            ++depth_;
            std::vector<UnitId> ids;
            forNear(t.pos, db_.rules.conduct_radius, [&](Unit& v) { if (v.id != tid && v.id != aid && v.medium >= Medium::Surface) ids.push_back(v.id); });
            for (UnitId id : ids) if (Unit* v = find(id)) {
                Blow c = b;
                c.amount *= 0.5f;
                c.zone = -1;
                c.area = true;
                c.melee = false;
                strike(a, *v, c, level);
            }
            --depth_;
        }
    }
    if (t.life != Life::Active) return 0;
    int res = s[resistStat(b.element)];
    bool phys = isPhysical(b.element);
    if (!phys) b.amount -= float(res);  // energy resistance blunts the blow first
    float prot = 0;
    if (b.armour != Armour::Ignore) {
        prot = protection(t, b.zone, a, b.top) + b.ward;
        if (!b.magic) prot = std::max(prot, float(s[Stat::Invuln]));
        if (b.armour == Armour::Half) prot *= 0.5f;
        else if (b.element == Element::Pierce) prot *= 0.85f;
        prot = std::max(0.0f, prot - b.pen);
    }
    int swingA = 0, swingD = 0;
    if (!b.flat) {
        swingA = rng_.swing();
        swingD = rng_.swing();
        int gap = (t.flags & (bit(Flag::Helpless) | bit(Flag::NoAct))) ? 4 : t.exertion >= 50 ? 3 : 2;
        if (b.crit || swingD <= gap) { prot *= 0.75f; b.crit = true; }
    }
    float dmg = b.amount + float(swingA) - prot - float(swingD);
    if (dmg > 0) {
        ZoneKind k = b.zone >= 0 ? db_.bodies[def(t).body].zones[size_t(b.zone)].kind : ZoneKind::Torso;
        if (b.element == Element::Blunt && k == ZoneKind::Head) dmg *= db_.rules.hit_zone_head;
        if (b.element == Element::Slash) dmg *= 1.25f;
        dmg *= b.scale;
        dmg *= phys ? std::clamp(1 - float(res) * 0.01f, 0.0f, 3.0f) : std::clamp(1 - float(res) * 0.01f * db_.rules.energy_pct, 0.0f, 3.0f);
        // A blow to a limb can ruin the limb, not the whole body.
        if (k == ZoneKind::Arms || k == ZoneKind::Tail || k == ZoneKind::Wings) dmg = std::min(dmg, float(s[Stat::Hp]) * 0.5f);
    }
    if (explain_) {
        char buf[256];
        std::snprintf(buf, sizeof buf, "%s %s: power %.0f + luck %d vs protection %.0f + luck %d = %.0f%s", def(t).name.c_str(), name(b.element), double(b.amount), swingA, double(prot), swingD, double(std::max(0.0f, dmg)), b.crit ? " (found a gap in the armour)" : "");
        why_ += (why_.empty() ? "" : "\n") + std::string(buf);
    }
    if (b.ward > 0 && t.held.material != kNone && t.heldCovers && !b.flat && b.amount + float(swingA) > db_.materials[t.held.material].toughness * std::cbrt(std::max(0.02f, t.held.tonnes))) {
        Prop p = t.held;
        drop(tid);
        emit(EventType::PropBroke, tid, aid, p.tonnes, t.pos, p.material);
    }
    if (dmg < 0.5f) {
        emit(EventType::Blocked, aid, tid, 0, t.pos, kNone, b.element);
        return 0;
    }
    // Ways to not be there, in order.
    auto dodge = [&](int why) { emit(EventType::Negated, aid, tid, float(why), t.pos, kNone, b.element); return 0.0f; };
    if (!b.flat && !b.area && t.afterimages && (!a || !(a->flags & bit(Flag::TrueSight))) && rng_.below(t.afterimages + 1)) { --t.afterimages; return dodge(1); }
    if (!b.flat && !b.magic && rng_.pct(float(s[Stat::Phase]))) return dodge(2);
    if (dmg >= t.hp && rng_.pct(float(s[Stat::Luck]))) return dodge(3);
    if (int soak = s[Stat::Soak]) dmg = std::max(1.0f, dmg - float(soak));
    if ((t.flags & bit(Flag::Reflect)) && a && a->id != tid && depth_ < 2 && !b.flat) {
        if (st(*a)[Stat::Will] + rng_.swing() < 12 + rng_.swing()) {
            ++depth_;
            takeDamage(*a, dmg, b.element, &t, -1, false);
            --depth_;
            return dodge(4);
        }
    }
    takeDamage(t, dmg, b.element, a, b.zone, b.melee);
    if (a && aid != tid && usable(*a))
        if (int ls = st(*a)[Stat::Lifesteal]; ls > 0 && b.melee && !(t.flags & (bit(Flag::Machine) | bit(Flag::Construct))))
            a->hp = std::min(float(st(*a)[Stat::Hp]), a->hp + dmg * float(ls) * 0.01f);
    return dmg;
}

void World::takeDamage(Unit& t, float amount, Element e, Unit* from, int zone, bool melee) {
    if (t.life != Life::Active) return;
    UnitId tid = t.id, fid = from ? from->id : 0;
    float maxHp = float(st(t)[Stat::Hp]);
    t.hp -= amount;
    t.lastHurt = tick_;
    if (t.squad >= 0) squads_[t.squad].hit = true;
    emit(EventType::Hit, fid, tid, amount, t.pos, kNone, e, zone >= 0 ? db_.bodies[def(t).body].zones[size_t(zone)].high * t.height : t.height * 0.5f);
    for (int32_t prev = -1, i = t.firstStatus; i >= 0;) {  // pain wakes sleepers and reveals the hidden
        int32_t nx = statuses_[i].next;
        if (db_.statuses[statuses_[i].def].breaksOnHurt) removeStatusAt(t, prev, i, false);
        else prev = i;
        i = nx;
    }
    if (t.hp <= 0) { fall(t, from); return; }
    if (e == Element::Shock && rng_.pct(db_.rules.stun_base + 50 * amount / maxHp)) addStatus(t, sStun_, 1, 0, fid, false);
    if (!flat_) injure(t, zone, amount / maxHp, e);
    if (t.triggerMask & 1u << int(Trigger::Hurt)) fire(Trigger::Hurt, t, fid, t.pos);
    if (t.life != Life::Active) return;
    if (!t.lowHealthFired && t.hp < maxHp * 0.5f) {
        t.lowHealthFired = true;
        if (t.triggerMask & 1u << int(Trigger::LowHealth)) fire(Trigger::LowHealth, t, fid, t.pos);
    }
    if (t.life == Life::Active && st(t)[Stat::Fury] > 0 && !(t.flags & bit(Flag::Berserk)) && melee && st(t)[Stat::Resolve] + rng_.swing() >= 12 + rng_.swing()) addStatus(t, sBerserk_, 8, 0, 0, false);
}

void World::injure(Unit& t, int zone, float fraction, Element e, DefId forced) {
    if (forced != kNone) { addStatus(t, forced, -1, 0, 0, false); return; }
    float chance = fraction * 100 * db_.rules.injury_scale * float(std::max(0, 100 - st(t)[Stat::Toughness])) * 0.01f;
    for (; chance > 0; chance -= 100) {
        if (!rng_.pct(chance)) return;
        uint16_t kind = zone < 0 ? uint16_t(1u << int(ZoneKind::Torso) | 1u << int(ZoneKind::Hull)) : uint16_t(1u << int(db_.bodies[def(t).body].zones[size_t(zone)].kind));
        int total = 0;
        auto fits = [&](const StatusDef& d) {
            return (d.zones & kind) && (!d.only || (t.flags & d.only)) && !(t.flags & d.immuneFlags) && fraction >= d.minFraction && (!d.needsSlash || e == Element::Slash);
        };
        for (DefId i : db_.injuries) if (fits(db_.statuses[i])) total += db_.statuses[i].weight;
        if (!total) return;
        int r = rng_.below(total);
        for (DefId i : db_.injuries)
            if (fits(db_.statuses[i]) && (r -= db_.statuses[i].weight) < 0) { addStatus(t, i, 0, 0, 0, false); break; }
    }
}

// ---------------------------------------------------------------- falling in battle
void World::fall(Unit& t, Unit* killer) {
    if (t.life != Life::Active) return;
    const UnitDef& d = def(t);
    UnitId tid = t.id, kid = killer ? killer->id : 0;
    if (d.secondForm != kNone && d.secondForm != t.def) {  // "You haven't seen my true form."
        changeForm(t, d.secondForm, 0);
        t.originalDef = t.def;
        t.hp = float(st(t)[Stat::Hp]);
        t.exertion = 0;
        t.lowHealthFired = false;
        return;
    }
    Vec3 pos = t.pos;
    bool headliner = (t.flags & (bit(Flag::Hero) | bit(Flag::Villain))) && !(t.flags & (bit(Flag::Kaiju) | bit(Flag::Vehicle)));
    t.life = Life::Downed;
    t.hp = 0;
    t.casting = t.queued = kNone;
    t.target = 0;
    t.routed = false;
    teamLost_[t.homeTeam] += float(st(t)[Stat::Hp]);
    if (t.travel != kNone) endTravel(tid, true);
    loseSky(t);
    forgetLink(t);
    t.linkCount = 0;
    if (t.triggerMask & 1u << int(Trigger::Down)) fire(Trigger::Down, t, kid, pos);
    if (t.flags & bit(Flag::Charmed)) t.team = t.homeTeam;
    // Keep scars, drop everything else.
    for (int32_t prev = -1, i = t.firstStatus; i >= 0;) {
        int32_t nx = statuses_[i].next;
        if (const StatusDef& s = db_.statuses[statuses_[i].def]; !s.injury && !s.lasting) removeStatusAt(t, prev, i, false);
        else prev = i;
        i = nx;
    }
    if (headliner) {
        t.stateUntil = tick_ + uint32_t(db_.rules.bleed_out_seconds * bleedOutScale_ * float(tps_));
        emit(EventType::Downed, kid, tid, 0, pos);
    } else die(t, killer);
    if (d.onDeathField != kNone) addField(d.onDeathField, pos, std::max(db_.fields[d.onDeathField].radius, t.radius), 0, 0);
    // The victor: momentum keeps big characters moving through a crowd.
    if (killer && kid != tid && killer->life == Life::Active) {
        ++killer->kills;
        killer->xp += float(d.value) * db_.rules.melee_xp;
        while (killer->xpRank < 5 && killer->xp >= float(kXpSteps[killer->xpRank])) { ++killer->xpRank; killer->dirty = true; }
        if (killer->flags & (bit(Flag::Hero) | bit(Flag::Villain) | bit(Flag::Kaiju))) {
            killer->exertion = std::max(0.0f, killer->exertion - db_.rules.takedown_refresh);
            uint32_t cut = uint32_t(db_.rules.takedown_haste * float(tps_));
            uint32_t* cd = &cooldowns_[slot(*killer) * kMaxPowers];
            for (int i = 0; i < kMaxPowers; ++i) cd[i] = cd[i] > tick_ + cut ? cd[i] - cut : std::min(cd[i], tick_);
        }
        if (killer->triggerMask & 1u << int(Trigger::Kill)) fire(Trigger::Kill, *killer, tid, pos);
    }
    // Friends who take it personally.
    std::vector<UnitId> mourners;
    uint32_t mask = 1u << int(Trigger::AllyDown);
    if (Unit* b = find(t.bonded)) if (b->life == Life::Active) { if (b->triggerMask & mask) mourners.push_back(b->id); }
    forNear(pos, db_.rules.ally_down_radius, [&](Unit& f) { if ((f.triggerMask & mask) && f.id != t.bonded && !hostile(f.team, t.homeTeam) && f.team == t.homeTeam) mourners.push_back(f.id); });
    for (UnitId m : mourners) if (Unit* f = find(m)) if (f->life == Life::Active) fire(Trigger::AllyDown, *f, tid, pos);
}
void World::die(Unit& t, Unit* killer) {
    if (t.life == Life::Dead || t.life == Life::Empty) return;
    eject(t);
    t.life = Life::Dead;
    t.hp = 0;
    t.casting = t.queued = kNone;
    t.airborne = false;
    clearStatuses(t);
    forgetLink(t);
    if (Unit* o = find(t.owner)) { if (o->summons) --o->summons; t.owner = 0; }
    t.stateUntil = tick_ + uint32_t(db_.rules.corpse_seconds * float(tps_));
    emit(EventType::Died, killer ? killer->id : 0, t.id, 0, t.pos, t.def);
}
void World::changeForm(Unit& u, DefId form, float seconds) {
    if (form >= db_.units.size() || form == u.def) { u.formUntil = 0; return; }
    float frac = std::max(0.05f, u.hp / std::max(1.0f, float(st(u)[Stat::Hp])));
    emit(EventType::Transform, u.id, 0, seconds, u.pos, form);
    u.def = form;
    u.casting = u.queued = kNone;
    u.formUntil = seconds > 0 ? tick_ + uint32_t(seconds * float(tps_)) : 0;
    std::fill_n(cooldowns_.begin() + slot(u) * kMaxPowers, kMaxPowers, tick_);
    std::fill_n(mounts_.begin() + slot(u) * kMaxGuns, kMaxGuns, Mount{});
    st(u).set(Stat::Hp, 0);  // tells refresh this is a new body
    refresh(u);
    u.hp = frac * float(st(u)[Stat::Hp]);
}

// ---------------------------------------------------------------- triggers
void World::fire(Trigger when, Unit& u, UnitId other, Vec3 pos) {
    if (depth_ >= kMaxDepth) return;
    ++depth_;
    UnitId id = u.id;
    struct Call { const Effect* e; float level; UnitId source; };
    Call calls[24];
    int n = 0;
    for (auto& t : def(u).triggers) if (t.when == when && n < 24) calls[n++] = {&t.effect, 0, 0};
    for (int32_t i = u.firstStatus; i >= 0; i = statuses_[i].next) {
        const StatusDef& d = db_.statuses[statuses_[i].def];
        if (!(d.triggerMask & 1u << int(when))) continue;
        for (auto& t : d.triggers)
            if (t.when == when) for (int k = 0; k < statuses_[i].stacks && n < 24; ++k) calls[n++] = {&t.effect, statuses_[i].level, statuses_[i].source};
    }
    for (auto& sc : scenes_)
        if (sceneCovers(sc, u)) for (auto& t : db_.scenes[sc.def].triggers) if (t.when == when && n < 24) calls[n++] = {&t.effect, sc.level, sc.source};
    for (int i = 0; i < n; ++i) {
        Unit* me = find(id);
        if (!me) break;
        Effect e = *calls[i].e;
        bool last = when == Trigger::Down && e.area;  // a parting blast goes off where you fell
        bool self = e.onSelf || !other || last;
        e.onSelf = false;
        // Harm you suffer from a status is credited to whoever put it on you.
        Unit* src = me;
        if (self && calls[i].source && !helps(e.op)) if (Unit* s = find(calls[i].source)) src = s;
        apply(e, src, last ? 0 : self ? id : other, pos, calls[i].level, src->team);
    }
    --depth_;
}

// ---------------------------------------------------------------- saves and reactions
bool World::saves(Unit* src, Unit& t, const Effect& e, float level) {
    if (e.save == Save::None) return false;
    const StatBlock& s = st(t);
    if (src && !hostileTo(*src, t) && src->team == t.team) return false;
    bool helpless = t.flags & (bit(Flag::Helpless) | bit(Flag::NoAct));
    int d = 0;
    switch (e.save) {
    case Save::Will: d = s[Stat::Will] - ((t.flags & bit(Flag::Asleep)) ? 2 : 0); break;
    case Save::Evade: d = helpless ? -10 : evadeScore(t); break;
    case Save::Might: d = s[Stat::Might] + (s[Stat::Size] - 3) * 2; break;
    case Save::Resolve: d = s[Stat::Resolve] + t.moraleMod; break;
    default: break;
    }
    if (e.op == Op::ApplyStatus && !db_.statuses[e.ref].boon && rng_.pct(float(s[Stat::StatusResist]))) return true;
    int a = int(db_.rules.penetration_base + level * 0.5f) + e.pen + (src ? st(*src)[Stat::Penetration] + climate_.flux / 2 : 0);
    return a + rng_.swing() < d + rng_.swing();
}
float World::react(Unit* src, Unit& t, Element e, float level) {
    auto& list = db_.reactionsByElement[int(e)];
    if (list.empty() || t.firstStatus < 0 || depth_ >= kMaxDepth) return 1;
    float mult = 1;
    UnitId id = t.id;
    for (DefId r : list) {
        const ReactionDef& d = db_.reactions[r];
        if (d.status == kNone || !hasStatus(id, d.status)) continue;
        mult *= d.mult;
        if (d.consume) removeStatus(id, d.status);
        emit(EventType::Reaction, src ? src->id : 0, id, d.mult, t.pos, r, e);
        ++depth_;
        for (auto& x : d.effects) apply(x, src, id, t.pos, level, src ? src->team : uint8_t(31));
        --depth_;
        if (t.life != Life::Active) break;
    }
    return mult;
}
void World::reactFields(Unit* src, Vec3 pos, float radius, Element e, float level) {
    auto& list = db_.reactionsByElement[int(e)];
    if (list.empty() || fields_.empty() || depth_ >= kMaxDepth) return;
    for (size_t i = 0; i < fields_.size(); ++i) {
        float r = fields_[i].radius + radius;
        if (tick_ >= fields_[i].ends || dist2dSq(fields_[i].pos, pos) > r * r) continue;
        for (DefId rd : list) {
            const ReactionDef& d = db_.reactions[rd];
            if (d.field != fields_[i].def) continue;
            FieldPatch f = fields_[i];
            if (d.consume) fields_[i].ends = tick_;
            emit(EventType::Reaction, src ? src->id : 0, 0, d.mult, f.pos, rd, e, f.radius);
            ++depth_;
            if (d.becomes != kNone) addField(d.becomes, f.pos, f.radius, 0, src ? src->id : 0);
            std::vector<UnitId> ids;
            forNear(f.pos, f.radius, [&](Unit& u) { ids.push_back(u.id); });
            for (auto& x : d.effects) {
                if (x.op == Op::MakeField || x.op == Op::Structure) apply(x, src, 0, f.pos, level, src ? src->team : uint8_t(31));
                else for (UnitId u : ids) apply(x, src, u, f.pos, level, src ? src->team : uint8_t(31));
            }
            --depth_;
            break;
        }
    }
}

// ---------------------------------------------------------------- effects
void World::runEffects(const std::vector<Effect>& es, UnitId s, UnitId t, Vec3 pos, float level) {
    for (auto& e : es) { Unit* src = find(s); apply(e, src, t, pos, level, src ? src->team : uint8_t(31)); }
}
void World::apply(const Effect& e, Unit* src, UnitId target, Vec3 pos, float level, uint8_t team, float scale) {
    if (e.chance < 100 && !rng_.pct(e.chance)) return;
    if (e.onSelf) target = src ? src->id : 0;
    UnitId sid = src ? src->id : 0;
    switch (e.op) {
    case Op::Summon: {
        int n = std::max(1, int(e.amount.at(level)));
        for (int i = 0; i < n; ++i) {
            if (src && src->summons >= 24) return;
            float a = rng_.unit() * 6.2831853f, r = 1.5f + rng_.unit() * (1.5f + float(n) * 0.3f);
            UnitId id = spawn(e.ref, e.hostile ? 30 : team, {pos.x + std::cos(a) * r, pos.y + std::sin(a) * r, pos.z});
            Unit* u = find(id);
            if (!u) return;
            if (e.seconds.at(level) > 0) u->expires = tick_ + uint32_t(e.seconds.at(level) * float(tps_));
            if (src && !e.hostile) {
                u->owner = u->leader = src->id;
                ++src->summons;
                u->order = Order::Follow;
            }
        }
        return;
    }
    case Op::Raise: {
        int n = std::max(1, int(e.amount.at(level)));
        float r = std::max(4.0f, e.radius.at(level));
        for (uint32_t i = 0; i < units_.size() && n > 0; ++i) {
            Unit& c = units_[i];
            if (c.life != Life::Dead || dist2dSq(c.pos, pos) > r * r || (def(c).baked & (bit(Flag::Machine) | bit(Flag::Spirit) | bit(Flag::Undead)))) continue;
            Vec3 at = c.pos;
            release(i);
            UnitId id = spawn(e.ref, team, at);
            if (Unit* u = find(id)) {
                if (src && src->summons < 255) { u->owner = u->leader = sid; ++src->summons; u->order = Order::Follow; }
                if (e.seconds.at(level) > 0) u->expires = tick_ + uint32_t(e.seconds.at(level) * float(tps_));
            }
            --n;
        }
        return;
    }
    case Op::MakeField: addField(e.ref, pos, e.radius.at(level), e.seconds.at(level), sid); return;
    case Op::Structure: emit(EventType::Structure, sid, 0, e.amount.at(level), pos, kNone, e.element, std::max(1.0f, e.radius.at(level))); return;
    case Op::BeginScene: beginScene(e.ref, sid, team, level, e.seconds.at(level)); return;
    case Op::Blink:
        if (src) {
            emit(EventType::Teleport, sid, 0, 0, pos, kNone, Element::Blunt, 0, src->pos);
            src->pos = {pos.x, pos.y, std::max(pos.z, env_->groundHeight(pos.x, pos.y))};
            src->wish = src->goal = src->pos;
            src->motion = {};
        }
        return;
    case Op::CastPower: if (src && depth_ < kMaxDepth) { ++depth_; deliver(*src, e.ref, target, pos, level); --depth_; } return;
    default: break;
    }
    if (e.area) {
        Unit* t = find(target);
        Vec3 c = t ? t->pos : pos;
        bool good = helps(e.op) || (e.op == Op::ApplyStatus && db_.statuses[e.ref].boon);
        std::vector<UnitId> ids;
        forNear(c, e.radius.at(level), [&](Unit& u) { if (good != hostile(team, u.team) && (good || u.id != sid)) ids.push_back(u.id); });
        for (UnitId id : ids) if (Unit* u = find(id)) applyTo(e, find(sid), *u, c, level, scale);
        return;
    }
    if (Unit* t = find(target)) applyTo(e, src, *t, pos, level, scale);
}

void World::applyTo(const Effect& e, Unit* src, Unit& t, Vec3 pos, float level, float scale) {
    // The punch that finishes someone still sends them flying.
    bool shove = e.op == Op::Knock || e.op == Op::Launch || e.op == Op::Pull || e.op == Op::Throw;
    bool reviveHeal = (e.op == Op::Revive || e.op == Op::Heal || e.op == Op::Repair) && t.life == Life::Downed;
    if (t.life != Life::Active && !reviveHeal && !(shove && (t.life == Life::Downed || t.life == Life::Dead))) return;
    if (e.only && !(t.flags & e.only)) return;
    if (t.flags & e.without) return;
    UnitId sid = src ? src->id : 0;
    if (t.life == Life::Active && saves(src, t, e, level)) {
        if (e.half) scale *= 0.5f;
        else { emit(EventType::Negated, sid, t.id, 5, t.pos, e.ref, e.element); return; }
    }
    float v = e.amount.at(level) * scale;
    const StatBlock& s = st(t);
    bool machine = t.flags & (bit(Flag::Machine) | bit(Flag::Construct));
    // Shoves go away from the user, or from wherever the engine says it came from.
    Vec3 away = contact_ && !depth_ ? contact_->from : src ? src->pos : pos;
    switch (e.op) {
    case Op::Damage: case Op::Drain: {
        Blow b;
        b.amount = e.amount.at(level);
        if (src && !flat_) b.amount *= 1 + float(st(*src)[Stat::PowerDamage]) * 0.01f;
        b.element = e.element;
        b.armour = e.armour;
        b.magic = true;
        b.area = true;
        b.scale = scale;
        b.crit = contact_ && contact_->surprise && !depth_;
        b.flat = flat_;
        float dealt = strike(src, t, b, level);
        if (e.op == Op::Drain && dealt > 0 && !machine)
            if (Unit* a = find(sid)) if (a->life == Life::Active) {
                a->hp = std::min(float(st(*a)[Stat::Hp]), a->hp + dealt * 0.5f);
                a->exertion = std::max(0.0f, a->exertion - dealt);
            }
        break;
    }
    case Op::Heal: case Op::Repair:
        if ((e.op == Op::Heal) == machine || (t.flags & bit(Flag::Unhealing))) break;
        if (t.life == Life::Downed) {
            t.life = Life::Active;
            t.dirty = true;
            refresh(t);
            const float maxHp = float(st(t)[Stat::Hp]);
            t.hp = std::clamp(v, std::max(1.0f, maxHp * 0.25f), maxHp);
            t.exertion = 50;
            teamLost_[t.homeTeam] -= maxHp;
            emit(EventType::Revived, sid, t.id, t.hp, t.pos);
            break;
        }
        if (t.hp >= float(s[Stat::Hp])) break;
        v = std::min(v, float(s[Stat::Hp]) - t.hp);
        t.hp += v;
        if (t.hp > float(s[Stat::Hp]) * 0.6f) t.lowHealthFired = false;
        emit(EventType::Heal, sid, t.id, v, t.pos);
        break;
    case Op::Refresh: t.exertion = std::max(0.0f, t.exertion - v); break;
    case Op::Exert: if (!(t.flags & bit(Flag::Mindless))) t.exertion = std::min(db_.rules.exertion_max, t.exertion + v); break;
    case Op::Charge: t.charges = uint8_t(std::clamp(int(t.charges) + int(v), 0, std::max(1, s[Stat::ChargesMax]))); break;
    case Op::ApplyStatus: addStatus(t, e.ref, e.seconds.at(level), level, sid, false); break;
    case Op::Cleanse: case Op::Strip:
        for (int32_t prev = -1, i = t.firstStatus; i >= 0;) {
            int32_t nx = statuses_[i].next;
            const StatusDef& d = db_.statuses[statuses_[i].def];
            bool hit = e.op == Op::Strip ? d.boon : !d.boon && (e.tags ? (d.tags & e.tags) != 0 : !d.injury);
            if (hit && !d.lasting && statuses_[i].def != sSpent_) removeStatusAt(t, prev, i, false);
            else prev = i;
            i = nx;
        }
        break;
    case Op::Knock: knock(t, e.onSelf ? pos : away, v, 0.45f, sid); break;
    case Op::Launch: knock(t, t.pos, v, 1.0f, sid); break;
    case Op::Pull: knock(t, away, -v, 0.25f, sid); break;
    case Op::Throw: knock(t, away, v, 0.6f, sid); break;
    case Op::Fear: case Op::Frighten:
        if (t.flags & (bit(Flag::Mindless) | bit(Flag::Fearless) | bit(Flag::Berserk))) break;
        t.moraleMod = int8_t(std::max(-10, int(t.moraleMod) - std::max(1, int(v) / (e.op == Op::Fear ? 3 : 1))));
        if (e.op == Op::Fear) {
            if (t.squad >= 0) moraleCheck(t.squad, 10 + int(v) / 2);
            else soloMorale(t, 10 + int(v) / 2);
        }
        break;
    case Op::Rally:
        t.moraleMod = int8_t(std::min(10, int(t.moraleMod) + int(v)));
        if (t.routed) {
            t.routed = false;
            if (t.squad >= 0) { squads_[t.squad].routed = false; squads_[t.squad].lastCheck = squads_[t.squad].alive; }
            emit(EventType::Rallied, t.id, sid, 0, t.pos);
        }
        break;
    case Op::Transform: changeForm(t, e.ref, e.seconds.at(level)); break;
    case Op::Revive:
        if (t.life != Life::Downed) break;
        t.life = Life::Active;
        t.dirty = true;
        refresh(t);
        t.hp = std::max(1.0f, float(st(t)[Stat::Hp]) * v * 0.01f);
        t.exertion = 50;
        t.tumbling = false;
        teamLost_[t.homeTeam] -= float(st(t)[Stat::Hp]);
        emit(EventType::Revived, sid, t.id, t.hp, t.pos);
        break;
    case Op::Injure: injure(t, e.ref == kNone ? rng_.below(int(db_.bodies[def(t).body].zones.size())) : -1, 1, Element::Blunt, e.ref); break;
    case Op::Link:
        if (src && t.id != sid && !t.linkLeader && !t.linkCount && !src->linkLeader) { t.linkLeader = sid; ++src->linkCount; }
        break;
    case Op::Interrupt:
        if (t.casting != kNone) { emit(EventType::CastFail, t.id, t.castTarget, 0, t.pos, t.casting); t.casting = kNone; t.busyUntil = tick_ + uint32_t(tps_ / 2); }
        break;
    case Op::Mirror: t.afterimages = uint8_t(std::min(20, int(t.afterimages) + std::max(1, int(v)))); break;
    default: break;
    }
}

// Force 10 sends an average person flying at about 10 m/s. Mass grows with the
// cube of height, so the same punch barely nudges a giant.
void World::knock(Unit& t, Vec3 from, float force, float up, UnitId by) {
    if (t.life == Life::Empty || t.life == Life::Aboard || (t.flags & bit(Flag::Anchored))) return;
    const StatBlock& s = st(t);
    float mag = std::fabs(force) * db_.rules.knock_scale / std::max(0.35f, std::pow(bodyScale(s[Stat::Size]), 1.6f)) - float(s[Stat::Stability]) * 0.5f;
    if (mag < db_.rules.knock_min) return;
    mag = std::min(mag, db_.rules.knock_max);
    Vec3 d = t.pos - from;
    float l = d.len2d();
    if (l < 0.01f) { float a = rng_.unit() * 6.2831853f; d = {std::cos(a), std::sin(a), 0}; l = 1; if (up >= 1) d = {0, 0, 0}; }
    float sign = force < 0 ? -1.0f : 1.0f;
    if (force < 0) mag = std::min(mag, l * 1.5f + 2);
    Vec3 v{d.x / l * mag * sign, d.y / l * mag * sign, mag * up};
    if (t.travel != kNone) endTravel(t.id, true);
    emit(EventType::Knockback, by, t.id, mag, t.pos, kNone, Element::Blunt, 0, v);
    t.airborne = false;
    if (cfg_.flingBodies) { t.vel = t.tumbling ? v : v + t.motion * 0.5f; t.tumbling = true; }
    if (t.life == Life::Active && mag >= db_.rules.knock_min * 1.5f) addStatus(t, sKnockdown_, 0.6f + mag * 0.05f, 0, by, false);
}
void World::reportImpact(UnitId id, float speed, bool) {
    Unit* t = find(id);
    if (!t) return;
    emit(EventType::Impact, 0, id, speed, t->pos);
    // Something big coming down is everybody's problem.
    int size = st(*t)[Stat::Size];
    if (float(size) >= db_.rules.crash_size && speed > 10) {
        float r = t->radius * 1.5f + 1;
        emit(EventType::Structure, id, 0, speed * float(size) * db_.rules.structure_scale, t->pos, kNone, Element::Blunt, r);
        std::vector<UnitId> ids;
        forNear(t->pos, r, [&](Unit& v) { if (v.id != id && !v.airborne) ids.push_back(v.id); });
        for (UnitId v : ids) if (Unit* x = find(v)) {
            Blow b;
            b.amount = speed * 0.5f + float(size) * 2;
            b.armour = Armour::Half;
            b.area = true;
            strike(nullptr, *x, b, 0);
            if ((x = find(v))) knock(*x, t->pos, speed * 0.5f, 0.5f, 0);
        }
    }
    if (t->life != Life::Active || speed < 5) return;
    Blow b;
    b.amount = speed * db_.rules.impact_damage;
    b.armour = Armour::Half;
    b.element = Element::Blunt;
    strike(nullptr, *t, b, 0);
}
void World::damageFromWorld(UnitId id, float amount, Element e, UnitId blame) {
    Unit* t = find(id);
    if (!t) return;
    Blow b;
    b.amount = amount;
    b.element = e;
    b.area = true;
    strike(find(blame), *t, b, 0);
}

// ---------------------------------------------------------------- weapons
bool World::meleeAttack(Unit& a, Unit& t0, DefId wid) {
    const WeaponDef& w = db_.weapons[wid];
    UnitId aid = a.id, tid = t0.id;
    const Contact* c = contact_;
    bool landed = false;
    if (!c) emit(EventType::Attack, aid, tid, 0, a.pos, wid, w.element);
    if (explain_) why_.clear();
    Unit* t = &t0;
    bool sneak = (c && c->surprise) || (a.flags & bit(Flag::Hidden)) || (t->flags & bit(Flag::Asleep));
    // Longer reach can keep an attacker at bay.
    const UnitDef& td = def(*t);
    if (!sneak && canAct(*t) && t->target && td.meleeReach > w.reach + 0.4f && std::abs(st(a)[Stat::Size] - st(*t)[Stat::Size]) <= 2) {
        int margin = attackScore(*t, 0) - t->harassed + rng_.swing() - (evadeScore(a) + rng_.swing());
        if (margin >= 0) {
            ++t->harassed;
            if (st(a)[Stat::Resolve] + a.moraleMod + rng_.swing() <= 10 + margin + rng_.swing() && !(a.flags & (bit(Flag::Fearless) | bit(Flag::Berserk) | bit(Flag::Mindless)))) {
                emit(EventType::Miss, aid, tid, 2, t->pos, wid);
                return false;
            }
        }
    }
    // Some foes you have to steel yourself to hit at all.
    int daunt = st(*t)[Stat::Daunt];
    if (daunt > 0 && !(a.flags & (bit(Flag::Fearless) | bit(Flag::Berserk) | bit(Flag::Mindless))) && st(a)[Stat::Resolve] + a.moraleMod + rng_.swing() < 8 + daunt + rng_.swing()) {
        emit(EventType::Miss, aid, tid, 3, t->pos, wid);
        return false;
    }
    const StatBlock& as = st(a);
    int sizeGap = as[Stat::Size] - st(*t)[Stat::Size];
    for (int shot = 0; shot < w.shots; ++shot) {
        t = find(tid);
        if (!t || t->life != Life::Active || !usable(a)) return landed;
        int atk = attackScore(a, w.fight) + (sneak ? 6 : 0);
        if (!(a.flags & bit(Flag::TrueSight))) atk -= st(*t)[Stat::Blur] + ((t->flags & bit(Flag::Hidden)) ? 8 : 0);
        if (t->airborne && !a.airborne) atk -= 2;
        int ev = evadeScore(*t);
        int gang = std::max(0, int(t->harassed) - st(*t)[Stat::CrowdSense]);
        ev -= int(float(gang) * db_.rules.gang_up);
        // Small targets slip past big fists; big targets are hard to miss.
        if (sizeGap > 2) ev += int(float(sizeGap - 2) * db_.rules.small_dodge);
        if (sizeGap < -2) ev -= std::min(5, -sizeGap - 2);
        if (t->harassed < 250) ++t->harassed;
        int swA = rng_.swing(), swD = rng_.swing();
        int margin = atk + swA - (ev + swD);
        if (explain_) why_ += "Attack " + std::to_string(atk) + " + luck " + std::to_string(swA) + " vs evasion " + std::to_string(ev) + " + luck " + std::to_string(swD) + (margin > 0 ? ": hit" : ": miss");
        if (margin <= 0) {
            emit(EventType::Miss, aid, tid, 0, t->pos, wid);
            if (t->triggerMask & 1u << int(Trigger::Dodge)) fire(Trigger::Dodge, *t, aid, t->pos);
            continue;
        }
        landed = true;
        Blow b;
        b.melee = true;
        if (c) b.scale = c->scale;
        b.zone = pickZone(a, *t, true);
        b.element = w.element;
        b.armour = w.armour;
        b.magic = a.flags & bit(Flag::MagicStrikes);
        b.crit = sneak;
        b.amount = float(as[Stat::Might]) * w.mightScale + float(w.damage) + (sneak ? 6.0f : 0.0f) + ((a.flags & bit(Flag::Berserk)) ? float(as[Stat::Fury]) : 0.0f);
        // Momentum: a dive or a running start hits like one.
        float rush = std::min(db_.rules.momentum_cap, std::max(0.0f, closing(a, *t) - db_.rules.momentum_free));
        b.amount += rush * db_.rules.momentum_damage * std::clamp(bodyScale(sizeGap + 3), 0.4f, 4.0f);  // and so does sheer weight
        int parry = canAct(*t) && !sneak ? st(*t)[Stat::Parry] : 0;
        if (margin <= parry) b.ward = float(st(*t)[Stat::Ward]);
        float power = b.amount;
        float dealt = strike(&a, *t, b, 0);
        t = find(tid);
        if (dealt > 0) for (auto& e : w.effects) apply(e, find(aid), tid, t ? t->pos : a.pos, 0, a.team);
        if (t) {
            // Super-strength: whatever the armour did not need goes into the throw.
            float force = w.knock + (w.element == Element::Blunt ? std::max(0.0f, power - float(st(*t)[Stat::Might]) - 12) * 0.5f : 0) + rush * 0.4f;
            if (dealt > 0 || force > 12) knock(*t, c ? c->from : a.pos, force * b.scale, 0.45f, aid);
        }
        if (dealt > 0 && (a.triggerMask & 1u << int(Trigger::Strike)) && usable(a)) fire(Trigger::Strike, a, tid, a.pos);
        t = find(tid);
        if (t && t->life == Life::Active && (t->triggerMask & 1u << int(Trigger::Struck))) fire(Trigger::Struck, *t, aid, t->pos);
        if (c) continue;  // the engine finds the others and breaks the walls
        // Giants do not punch one person, they punch a crowd.
        if (sizeGap >= 4 && usable(a)) {
            std::vector<UnitId> ids;
            Vec3 mid = t ? t->pos : a.pos;
            forNear(mid, a.height * 0.12f, [&](Unit& v) { if (v.id != tid && v.id != aid && hostileTo(a, v) && as[Stat::Size] - st(v)[Stat::Size] >= 4 && std::fabs(v.pos.z - mid.z) < a.height * 0.2f) ids.push_back(v.id); });
            for (UnitId id : ids) {
                Unit* v = find(id);
                if (!v || rng_.below(6) + rng_.below(6) + rng_.below(6) + 3 <= evadeScore(*v)) continue;
                Blow s = b;
                s.zone = -1;
                s.area = true;
                s.amount = power * 0.6f;
                strike(&a, *v, s, 0);
                if ((v = find(id))) knock(*v, a.pos, power * 0.3f, 0.5f, aid);
            }
            emit(EventType::Structure, aid, 0, power * db_.rules.structure_scale, mid, wid, w.element, a.height * 0.12f);
        } else if (w.structure > 0) emit(EventType::Structure, aid, 0, w.structure, t ? t->pos : a.pos, wid, w.element, 1);
    }
    return landed;
}

bool World::rangedRoll(Unit& a, Unit& t, int aim, float distance, bool) {
    const StatBlock& s = st(t);
    int atk = st(a)[Stat::Aim] + aim - fatigued(a, 20) - (a.moving ? 2 : 0);
    if (!(a.flags & bit(Flag::TrueSight))) atk -= s[Stat::Blur];
    bool helpless = t.flags & (bit(Flag::Helpless) | bit(Flag::NoAct));
    if (contact_) {  // the round really flew there: only skill against reflexes is left
        int d = 6 + (helpless ? 0 : std::max(0, evadeScore(t) - 10) / 2 + s[Stat::Parry] + crossfire(t));
        return atk + (contact_->surprise ? 6 : 0) + rng_.swing() > d + rng_.swing();
    }
    int d = 6 + int(distance / db_.rules.missile_step) - (s[Stat::Size] - 3) * 2;
    // Fast movers outrun the gunner's aim: +1 for every 12 m/s across the sights.
    if (!helpless) d += crossfire(t) + (t.moving ? 1 : 0) + std::min(6, int(t.motion.len2d() / db_.rules.speed_dodge)) + (t.airborne ? 1 : 0) + std::max(0, evadeScore(t) - 10) / 2 + s[Stat::Parry];
    return atk + rng_.swing() > d + rng_.swing();
}
void World::rangedAttack(Unit& a, Unit& t, DefId wid) {
    const WeaponDef& w = db_.weapons[wid];
    int rounds = trigger(a, wid);
    int steady = st(a)[Stat::Steady];
    UnitId tid = t.id;
    for (int i = 0; i < rounds; ++i) {
        if (!usable(a)) return;
        float dist = std::sqrt(dist2dSq(a.pos, t.pos));
        UnitId aimed = tid;
        Vec3 at = t.pos;
        at.z += t.height * 0.6f;
        // A guided missile has only its flight to worry about.
        bool hit = w.homing > 0 || rangedRoll(a, t, w.aim - std::max(0, int(w.recoil * float(i)) - steady), dist, w.blast > 0);
        if (!hit) {
            if (w.suppress > 0) press(t, w, 0.7f);
            float off = 1 + dist * 0.08f;
            at.x += (rng_.unit() - 0.5f) * off * 2;
            at.y += (rng_.unit() - 0.5f) * off * 2;
            // Stray rounds still go somewhere.
            if (w.blast <= 0 && rng_.pct(20)) {
                UnitId other = 0;
                forNear(at, 1.0f, [&](Unit& v) { if (v.id != aimed && v.id != a.id && !other && hostile(a.team, v.team)) other = v.id; });
                if (other) { aimed = other; hit = true; }
            }
        }
        emit(EventType::Shot, a.id, aimed, hit ? 1.0f : 0.0f, a.pos, wid, w.element, w.speed, at);
        if (!w.instant()) {
            Projectile p;
            p.pos = a.pos;
            p.pos.z += a.height * 0.75f;
            p.target = at;
            p.source = a.id;
            p.aimed = hit ? aimed : 0;
            p.weapon = wid;
            p.speed = w.speed;
            p.team = a.team;
            Vec3 d = at - p.pos;
            p.dir = d * (1 / std::max(0.01f, std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z)));
            p.dies = tick_ + uint32_t(w.range * 1.5f / w.speed * float(tps_)) + 1;
            launch(p);
        } else landWeapon(&a, a.team, wid, hit ? aimed : 0, at, 0, hit);
        if (w.returns) {
            Mount* m = mount(a, wid);
            if (m) m->ready = std::max(m->ready, tick_ + uint32_t(2 * dist / std::max(5.0f, w.speed) * float(tps_)));
        }
    }
}
// Where a round goes after its first victim: on through them, or off at an
// angle to the next one, or past them again on its way home.
void World::ricochet(UnitId aid, uint8_t team, DefId wid, UnitId first, Vec3 pos, float bonus) {
    const WeaponDef& w = db_.weapons[wid];
    if (!w.pierce && !w.bounces && !w.returns) return;
    UnitId done[12] = {first};
    int n = 1;
    float scale = 1;
    Vec3 at = pos;
    auto fresh = [&](const Unit& v) {
        if (v.id == aid || !hostile(team, v.team)) return false;
        for (int i = 0; i < n; ++i) if (done[i] == v.id) return false;
        return true;
    };
    if (Unit* a = find(aid); a && w.pierce) {
        Vec3 d = pos - a->pos;
        float l = std::max(0.1f, d.len2d());
        for (float s = 1; s < 14 && n <= w.pierce && n < 12; s += 1.5f) {
            UnitId next = 0;
            forNear({pos.x + d.x / l * s, pos.y + d.y / l * s, pos.z}, 0.5f, [&](Unit& v) { if (!next && fresh(v) && std::fabs(v.pos.z - pos.z) < v.height + 1) next = v.id; });
            if (next) { done[n++] = next; scale *= 0.75f; shotHurts(find(aid), team, wid, next, pos, bonus, scale); }
        }
    }
    for (int i = 0; i < w.bounces && n < 12; ++i) {
        UnitId next = 0;
        float best = 1e9f;
        forNear(at, 10, [&](Unit& v) { float q = dist2dSq(at, v.pos); if (q < best && fresh(v)) { best = q; next = v.id; } });
        Unit* v = find(next);
        if (!v) break;
        emit(EventType::Shot, aid, next, 1, at, wid, w.element, w.speed, v->pos);
        Vec3 from = at;
        at = v->pos;
        done[n++] = next;
        scale *= 0.8f;
        shotHurts(find(aid), team, wid, next, from, bonus, scale);
    }
    if (w.returns) if (Unit *a = find(aid), *v = find(first); a && v && v->life == Life::Active && rangedRoll(*a, *v, w.aim - 2, 0, false)) shotHurts(a, team, wid, first, pos + (pos - a->pos), bonus, 0.6f);
}
// One round, or one blast, against one victim.
float World::shotHurts(Unit* a, uint8_t team, DefId wid, UnitId id, Vec3 from, float bonus, float scale) {
    const WeaponDef& w = db_.weapons[wid];
    Unit* t = find(id);
    if (!t || t->life != Life::Active) return 0;
    UnitId aid = a ? a->id : 0;
    Blow b;
    b.pen = a && w.range > 0 ? float(st(*a)[Stat::ArmorPierce]) : 0;
    b.top = w.topAttack;
    b.amount = float(w.damage) + bonus + (a ? float(st(*a)[Stat::GunDamage]) : 0) + (a ? float(st(*a)[Stat::Might]) * w.mightScale : 0);
    b.element = w.element;
    b.armour = w.armour;
    b.magic = a && (a->flags & bit(Flag::MagicStrikes));
    b.crit = (a && (a->flags & bit(Flag::Hidden))) || (contact_ && contact_->surprise);
    b.scale = scale;
    b.zone = w.blast > 0 || !a ? -1 : pickZone(*a, *t, false);
    if (a && w.falloff > 0) b.scale *= 1 - w.falloff * std::min(1.0f, std::sqrt(dist2dSq(a->pos, t->pos)) / w.range);
    if (w.precise && rng_.pct(35)) {  // the head, or the weak seam
        b.crit = true;
        auto& zones = db_.bodies[def(*t).body].zones;
        for (size_t i = 0; i < zones.size(); ++i) if (zones[i].kind == ZoneKind::Head || zones[i].kind == ZoneKind::Sensors) b.zone = int(i);
    }
    if (w.suppress > 0) press(*t, w, 1);
    b.area = w.blast > 0;
    float dealt = strike(a, *t, b, 0);
    if (dealt > 0) for (auto& e : w.effects) if (e.op != Op::MakeField) apply(e, find(aid), id, from, 0, team);
    if ((t = find(id)) && w.knock > 0) knock(*t, from, w.knock * scale, 0.5f, aid);
    if (dealt > 0) if (Unit* s = find(aid)) if (usable(*s) && (s->triggerMask & 1u << int(Trigger::Strike))) fire(Trigger::Strike, *s, id, s->pos);
    if (dealt > 0) if (Unit* s = find(aid)) if (usable(*s) && (s->triggerMask & 1u << int(Trigger::Shoot))) fire(Trigger::Shoot, *s, id, s->pos);
    return dealt;
}
void World::landWeapon(Unit* a, uint8_t team, DefId wid, UnitId aimed, Vec3 pos, float bonus, bool hit) {
    const WeaponDef& w = db_.weapons[wid];
    UnitId aid = a ? a->id : 0;
    if (w.blast > 0) {
        std::vector<UnitId> ids;
        forNear(pos, w.blast, [&](Unit& t) { if (std::fabs(t.pos.z - pos.z) < w.blast + t.height) ids.push_back(t.id); });
        for (UnitId id : ids) if (id != aid) shotHurts(find(aid), team, wid, id, pos, bonus, id == aimed ? 1.0f : 0.7f);
        reactFields(find(aid), pos, w.blast, w.element, 0);
    } else if (hit && aimed) {
        shotHurts(a, team, wid, aimed, pos, bonus, 1);
        ricochet(aid, team, wid, aimed, pos, bonus);
    }
    for (auto& e : w.effects) if (e.op == Op::MakeField) apply(e, find(aid), 0, pos, 0, team);
    // A bullet that found someone did not find the wall.
    if (w.structure > 0 && (w.blast > 0 || !hit)) emit(EventType::Structure, aid, 0, w.structure, pos, wid, w.element, std::max(0.5f, w.blast));
}
bool World::weaponHits(UnitId who, DefId wid, UnitId target, Vec3 from, float scale, bool surprise) {
    Unit *a = find(who), *t = find(target);
    if (!a || !t || wid >= db_.weapons.size() || t->life != Life::Active || scale <= 0) return false;
    const WeaponDef& w = db_.weapons[wid];
    if (a->dirty) refresh(*a);
    if (t->dirty) refresh(*t);
    Contact c{from, scale, surprise};
    contact_ = &c;
    bool hit;
    if (w.range > 0) {
        hit = w.blast > 0 || rangedRoll(*a, *t, w.aim, 0, false);
        if (hit) shotHurts(a, a->team, wid, target, from, 0, scale);
        else {
            if (w.suppress > 0) press(*t, w, 0.7f);
            emit(EventType::Miss, who, target, 0, t->pos, wid);
        }
    } else {
        hit = canAct(*a) && meleeAttack(*a, *t, wid);
        if ((a = find(who))) {
            a->exertion = std::min(db_.rules.exertion_max, a->exertion + float(std::max(0, st(*a)[Stat::Strain]) + w.strain));
            a->lastAct = tick_;
            reveal(*a);
        }
    }
    contact_ = nullptr;
    return hit;
}
void World::weaponLands(UnitId who, DefId wid, Vec3 pos) {
    if (wid >= db_.weapons.size()) return;
    const WeaponDef& w = db_.weapons[wid];
    Unit* a = find(who);
    for (auto& e : w.effects) if (e.op == Op::MakeField) apply(e, find(who), 0, pos, 0, a ? a->team : uint8_t(31));
    if (w.blast > 0) reactFields(find(who), pos, w.blast, w.element, 0);
}
Forecast World::forecastAttack(UnitId aid, UnitId tid) const {
    Forecast f;
    const Unit *a = find(aid), *t = find(tid);
    if (!a || !t) return f;
    const UnitDef& d = def(*a);
    if (d.weapons.empty()) return f;
    const WeaponDef& w = db_.weapons[d.weapons[0]];
    const StatBlock &as = st(*a), &ts = st(*t);
    Rng r(uint64_t(aid) * 31 + tid);
    float atk, ev;
    if (w.range > 0) {
        atk = float(as[Stat::Aim] + w.aim - ts[Stat::Blur] - int(a->exertion) / 20);
        ev = 6 + std::sqrt(dist2dSq(a->pos, t->pos)) / db_.rules.missile_step - float(ts[Stat::Size] - 3) * 2 + float(ts[Stat::Parry] + std::max(0, evadeScore(*t) - 10) / 2);
    } else {
        atk = float(attackScore(*a, w.fight) - ts[Stat::Blur]);
        ev = float(evadeScore(*t));
        int gap = as[Stat::Size] - ts[Stat::Size];
        if (gap > 2) ev += float(gap - 2) * db_.rules.small_dodge;
        if (gap < -2) ev -= float(std::min(5, -gap - 2));
    }
    float prot = protection(*t, -1, a) * (w.armour == Armour::Half ? 0.5f : w.armour == Armour::Ignore ? 0.0f : 1.0f);
    float power = float(as[Stat::Might]) * w.mightScale + float(w.damage);
    int res = ts[resistStat(w.element)];
    const int n = 400;
    int hits = 0, kos = 0;
    float sum = 0;
    for (int i = 0; i < n; ++i) {
        if (atk + float(r.swing()) <= ev + float(r.swing())) continue;
        ++hits;
        float x = (power + float(r.swing()) - prot - float(r.swing()) - (isPhysical(w.element) ? 0.0f : float(res))) * std::max(0.0f, 1 - float(res) * 0.01f * (isPhysical(w.element) ? 1.0f : db_.rules.energy_pct));
        if (x <= 0) continue;
        sum += x;
        kos += x >= t->hp;
    }
    f.hitChance = float(hits) / float(n);
    f.damage = hits ? sum / float(hits) : 0;
    f.koChance = float(kos) / float(n);
    return f;
}
}  // namespace nh::combat
