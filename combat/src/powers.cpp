// Using powers: who may, what it costs, how it travels, and how the AI picks.
#include <algorithm>

#include "combat/world.h"

namespace nh::combat {

static bool jumps(const PowerDef& p) {
    for (auto& e : p.effects) if (e.op == Op::Blink) return true;
    return false;
}

int World::powerSlot(const Unit& u, DefId p) const {
    auto& v = def(u).powers;
    for (size_t i = 0; i < v.size() && i < size_t(kMaxPowers); ++i) if (v[i] == p) return int(i);
    return -1;
}
const std::vector<DefId>& World::powersOf(UnitId id) const {
    static const std::vector<DefId> none;
    const Unit* u = find(id);
    return u ? def(*u).powers : none;
}
float World::cooldownLeft(UnitId id, DefId p) const {
    const Unit* u = find(id);
    int s = u ? powerSlot(*u, p) : -1;
    if (s < 0) return 0;
    uint32_t c = cooldowns_[slot(*u) * kMaxPowers + uint32_t(s)];
    return c > tick_ ? float(c - tick_) / float(tps_) : 0;
}
// How far the user's sources exceed what the power asks. Linked allies lift
// the whole team's ceiling: 1, 3, 7 helpers add 1, 2, 3 levels.
float World::powerLevel(UnitId id, DefId p) const {
    const Unit* u = find(id);
    if (!u || p >= db_.powers.size()) return -99;
    const PowerDef& d = db_.powers[p];
    int lv = d.needs.empty() ? int(u->xpRank) : 99;
    for (auto& n : d.needs) lv = std::min(lv, st(*u)[sourceStat(n.first)] - n.second);
    for (int k = u->linkCount + 1; k > 1; k >>= 1) ++lv;
    return float(lv);
}
float World::powerCost(UnitId id, DefId p) const {
    const Unit* u = find(id);
    if (!u) return 0;
    const PowerDef& d = db_.powers[p];
    float c = d.exertion * db_.rules.power_exertion / (1 + 0.35f * std::max(0.0f, powerLevel(id, p)));
    c *= 1 - 0.1f * float(climate_.flux);
    return std::max(0.0f, c + float(std::max(0, st(*u)[Stat::Strain]))) / float(u->linkCount + 1);
}
bool World::ready(const Unit& u, DefId p) const {
    const PowerDef& d = db_.powers[p];
    int s = powerSlot(u, p);
    if (s < 0 || !canAct(u) || (u.flags & bit(Flag::NoPowers)) || u.linkLeader) return false;
    if (cooldowns_[slot(u) * kMaxPowers + uint32_t(s)] > tick_ || u.exertion >= 100) return false;
    if (d.needFlags && !(u.flags & d.needFlags)) return false;
    if (d.charges > u.charges) return false;
    return true;
}
// Takes the price of a power. Returns its level, kRefused or kSwitchedOff.
float World::pay(Unit& u, DefId p, int spend) {
    if (u.dirty) refresh(u);
    if (!ready(u, p)) return kRefused;
    const PowerDef& d = db_.powers[p];
    // A toggle switches off for free.
    if (d.sustain > 0) {
        bool off = false;
        for (int32_t prev = -1, i = u.firstStatus; i >= 0;) {
            int32_t nx = statuses_[i].next;
            bool mine = false;
            if (statuses_[i].toggle) for (auto& e : d.effects) mine |= e.op == Op::ApplyStatus && e.ref == statuses_[i].def;
            if (mine) { removeStatusAt(u, prev, i, false); off = true; }
            else prev = i;
            i = nx;
        }
        if (off) return kSwitchedOff;
    }
    spend = std::clamp(spend, 0, int(u.charges) - d.charges);
    float level = powerLevel(u.id, p);
    // One missing level can be forced with a surge charge.
    if (level < 0 && level + 1 >= 0 && spend == 0 && u.charges > d.charges) spend = 1;
    level += float(spend);
    if (level < 0) return kRefused;
    float cost = powerCost(u.id, p);
    u.charges = uint8_t(u.charges - spend - d.charges);
    u.exertion = std::min(db_.rules.exertion_max, u.exertion + cost);
    if (u.linkCount)
        forNear(u.pos, 60, [&](Unit& h) { if (h.linkLeader == u.id) h.exertion = std::min(db_.rules.exertion_max, h.exertion + cost); });
    u.lastAct = tick_;
    return level;
}
bool World::beginCast(Unit& u, DefId p, UnitId target, Vec3 pos, int spend) {
    float level = pay(u, p, spend);
    if (level == kSwitchedOff) return true;
    if (level < 0) return false;
    const PowerDef& d = db_.powers[p];
    u.casting = p;
    u.castTarget = target;
    u.castPos = pos;
    u.castLevel = level;
    if (target != u.id && (pos.x != u.pos.x || pos.y != u.pos.y)) u.facing = std::atan2(pos.y - u.pos.y, pos.x - u.pos.x);
    u.busyUntil = tick_ + uint32_t(d.cast * float(tps_) * 100 / float(std::max(25, 100 + st(u)[Stat::CastHaste])));
    emit(EventType::CastStart, u.id, target, d.cast, pos, p, d.element);
    if (u.busyUntil <= tick_) release(u);  // instant powers land now, not next tick
    return true;
}
bool World::orderPower(UnitId id, DefId p, UnitId target, Vec3 pos, int spend) {
    Unit* u = find(id);
    if (!u || p >= db_.powers.size()) return false;
    if (u->dirty) refresh(*u);
    if (!ready(*u, p)) return false;
    float lv = powerLevel(id, p);
    if (lv < 0 && !(lv >= -1 && u->charges > db_.powers[p].charges)) return false;
    const PowerDef& d = db_.powers[p];
    bool jump = jumps(d);  // goes to a place, not a person
    if (!jump && (d.target == Targeting::Self || d.delivery == Delivery::Self)) target = id;
    Unit* t = find(target);
    if (t) pos = t->pos;
    if (jump) { target = 0; t = nullptr; }
    if (t && t->id != id && !wants(d, u, u->team, *t)) return false;
    bool near = !jump && (d.delivery == Delivery::Self || d.delivery == Delivery::Nova || d.delivery == Delivery::Battlefield);
    float gap = std::sqrt(dist2dSq(u->pos, pos)) - u->radius - (t ? t->radius : 0);
    if (tick_ >= u->busyUntil && u->casting == kNone && (near || gap <= d.range.at(std::max(0.0f, lv)))) return beginCast(*u, p, target, pos, spend);
    u->queued = p;
    u->queuedTarget = near && target != id ? 0 : target;
    u->queuedPos = near ? u->pos : pos;
    u->queuedCharges = spend;
    u->wish = pos;
    return true;
}
void World::release(Unit& u) {
    DefId p = u.casting;
    u.casting = kNone;
    const PowerDef& d = db_.powers[p];
    int s = powerSlot(u, p);
    if (s >= 0) cooldowns_[slot(u) * kMaxPowers + uint32_t(s)] = tick_ + uint32_t(d.cooldown * float(tps_));
    Unit* t = find(u.castTarget);
    Vec3 pos = t ? t->pos : u.castPos;
    emit(EventType::CastDone, u.id, u.castTarget, u.castLevel, pos, p, d.element, d.radius.at(u.castLevel));
    u.nextAttack = std::max(u.nextAttack, tick_ + uint32_t(tps_ / 5));
    UnitId id = u.id;
    if (d.target == Targeting::Enemy) reveal(u);
    deliver(u, p, u.castTarget, pos, u.castLevel);
    Unit* me = find(id);
    if (me && usable(*me) && (me->triggerMask & 1u << int(Trigger::Cast))) fire(Trigger::Cast, *me, 0, me->pos);
}

// Attacking gives you away.
void World::reveal(Unit& u) {
    for (int32_t prev = -1, i = u.firstStatus; i >= 0;) {
        int32_t nx = statuses_[i].next;
        if (db_.statuses[statuses_[i].def].breaksOnAct) { removeStatusAt(u, prev, i, false); emit(EventType::Reveal, u.id, 0, 0, u.pos); }
        else prev = i;
        i = nx;
    }
}

bool World::wants(const PowerDef& p, const Unit* u, uint8_t team, const Unit& t) const {
    bool foe = u ? hostileTo(*u, t) : hostile(team, t.team);
    switch (p.target) {
    case Targeting::Enemy: return t.life == Life::Active && (foe || p.friendlyFire) && !(u && t.id == u->id);
    case Targeting::Ally: return t.life == Life::Active && !foe && t.team == team;
    case Targeting::Any: return t.life == Life::Active;
    case Targeting::Self: return u && t.id == u->id;
    case Targeting::Fallen: return t.life == Life::Downed && !hostile(team, t.homeTeam);
    }
    return false;
}

static bool placed(Op op) { return op == Op::Summon || op == Op::Raise || op == Op::MakeField || op == Op::Structure || op == Op::BeginScene; }

// Everything a power does to one victim.
void World::hitWith(Unit* u, const PowerDef& p, UnitId target, Vec3 pos, float level, uint8_t team, float scale) {
    UnitId uid = u ? u->id : 0;
    for (auto& e : p.effects) {
        if (e.onSelf || placed(e.op) || e.op == Op::Blink) continue;
        Unit* src = find(uid);
        if (p.sustain > 0 && e.op == Op::ApplyStatus) { if (Unit* t = find(target)) addStatus(*t, e.ref, -1, level, uid, true); continue; }
        apply(e, src, target, pos, level, team, scale);
    }
}
// A power arriving at a place: area victims, fields, rubble.
void World::land(Unit* u, uint8_t team, DefId pid, UnitId target, Vec3 pos, float level) {
    const PowerDef& p = db_.powers[pid];
    UnitId uid = u ? u->id : 0;
    float r = p.radius.at(level);
    if (r > 0 && p.delivery != Delivery::Chain) {
        std::vector<UnitId> ids;
        forNear(pos, r, [&](Unit& t) { if (wants(p, u, team, t)) ids.push_back(t.id); });
        for (UnitId t : ids) hitWith(find(uid), p, t, pos, level, team);
    } else if (target) hitWith(u, p, target, pos, level, team);
    bool wrecks = false;
    for (auto& e : p.effects) {
        if (e.onSelf || !placed(e.op)) continue;
        wrecks |= e.op == Op::Structure;
        apply(e, find(uid), target, pos, level, team);
    }
    reactFields(find(uid), pos, std::max(r, 0.5f), p.element, level);
    if (!wrecks && p.ai == AiUse::Attack && p.element != Element::Mind && p.element != Element::Poison)
        for (auto& e : p.effects)
            if (e.op == Op::Damage) { emit(EventType::Structure, uid, 0, e.amount.at(level) * db_.rules.structure_scale, pos, pid, p.element, std::max(0.6f, r)); break; }
}

void World::selfEffects(Unit& u, const PowerDef& p, float level) {
    for (auto& e : p.effects) {
        if (!e.onSelf || e.op == Op::Blink || (contact_ && e.op == Op::Structure)) continue;
        if (p.sustain > 0 && e.op == Op::ApplyStatus) addStatus(u, e.ref, -1, level, u.id, true);
        else if (placed(e.op)) { Effect x = e; x.onSelf = false; apply(x, &u, u.id, u.pos, level, u.team); }
        else apply(e, &u, u.id, u.pos, level, u.team);
    }
}
// A melee roll for hand-delivered powers.
bool World::swingAt(Unit& u, Unit& v, const PowerDef& p, DefId pid) {
    if (!hostileTo(u, v)) return true;
    int a = st(u)[Stat::Fight] + p.aim + 3 - fatigued(u, 20) + (contact_ && contact_->surprise ? 6 : 0);
    int d = evadeScore(v) + std::max(0, st(u)[Stat::Size] - st(v)[Stat::Size] - 2);
    if (a + rng_.swing() > d + rng_.swing()) return true;
    emit(EventType::Miss, u.id, v.id, 0, v.pos, pid);
    return false;
}

void World::deliver(Unit& u, DefId pid, UnitId target, Vec3 pos, float level) {
    const PowerDef& p = db_.powers[pid];
    UnitId uid = u.id;
    uint8_t team = u.team;
    float r = p.radius.at(level);
    int count = std::max(1, int(p.count.at(level)));
    Unit* t = find(target);
    // Blinks and self effects first, so a dive-bomb lands where you end up.
    for (auto& e : p.effects) if (e.op == Op::Blink) apply(e, &u, uid, pos, level, team);
    selfEffects(u, p, level);
    switch (p.delivery) {
    case Delivery::Self: land(&u, team, pid, uid, u.pos, level); break;
    case Delivery::Touch: case Delivery::Strike:
        for (int i = 0; i < count; ++i) {
            t = find(target);
            if (!t || t->life == Life::Dead) break;
            if (t->life == Life::Active && !swingAt(u, *t, p, pid)) continue;
            land(find(uid), team, pid, target, t->pos, level);
        }
        break;
    case Delivery::Charge: {
        // Rush the target, flattening anyone in the lane.
        Vec3 from = u.pos, d = pos - from;
        float l = std::max(0.01f, d.len2d()), stop = std::max(0.0f, l - u.radius - (t ? t->radius : 0) - 0.3f);
        Vec3 to{from.x + d.x / l * stop, from.y + d.y / l * stop, t && u.airborne ? t->pos.z : u.pos.z};
        std::vector<UnitId> ids;
        float half = u.radius + 0.6f;
        for (float s = half; s < stop; s += half * 1.5f)
            forNear({from.x + d.x / l * s, from.y + d.y / l * s, from.z}, half, [&](Unit& v) {
                if (v.id != target && wants(p, &u, team, v) && std::find(ids.begin(), ids.end(), v.id) == ids.end()) ids.push_back(v.id);
            });
        emit(EventType::Teleport, uid, target, 1, to, pid, p.element, 0, from);
        u.pos = to;
        u.wish = to;
        for (UnitId v : ids) hitWith(find(uid), p, v, from, level, team);
        if (t && swingAt(u, *t, p, pid)) land(find(uid), team, pid, target, t->pos, level);
        else if (!t) land(find(uid), team, pid, 0, pos, level);
        break;
    }
    case Delivery::Bolt:
        for (int i = 0; i < count; ++i) {
            Vec3 from = u.pos, to = pos;
            from.z += u.height * 0.75f;
            UnitId aimed = 0;
            if (t) {
                to.z += t->height * 0.6f;
                bool hit = !hostileTo(u, *t) || rangedRoll(u, *t, p.aim + 4, std::sqrt(dist2dSq(u.pos, t->pos)), r > 0);
                if (hit) aimed = target;
                else {
                    float off = 1 + std::sqrt(dist2dSq(u.pos, t->pos)) * 0.06f;
                    to.x += (rng_.unit() - 0.5f) * 2 * off;
                    to.y += (rng_.unit() - 0.5f) * 2 * off;
                }
            }
            emit(EventType::Projectile, uid, aimed, float(i), from, pid, p.element, p.speed, to);
            Projectile shot;
            shot.pos = from;
            shot.target = to;
            shot.source = uid;
            shot.aimed = aimed;
            shot.power = pid;
            shot.level = level;
            shot.speed = p.speed;
            shot.team = team;
            launch(shot);
        }
        break;
    case Delivery::Beam: {
        Vec3 d = pos - u.pos;
        float l = std::max(0.01f, d.len2d()), range = std::max(l, p.range.at(level)), half = std::max(0.5f, r);
        struct Hit { float at; UnitId id; };
        std::vector<Hit> hits;
        float top = t ? t->pos.z : pos.z;
        for (float s = 0; s < range; s += 4)
            forNear({u.pos.x + d.x / l * (s + 2), u.pos.y + d.y / l * (s + 2), 0}, 3 + half, [&](Unit& v) {
                if (!wants(p, &u, team, v)) return;
                Vec3 o = v.pos - u.pos;
                float along = (o.x * d.x + o.y * d.y) / l, side = std::fabs(o.x * d.y - o.y * d.x) / l;
                float z = u.pos.z + (top - u.pos.z) * along / l;
                if (along < 0 || along > range || side > half + v.radius || v.pos.z > z + 3 || v.pos.z + v.height < z - 1) return;
                for (auto& h : hits) if (h.id == v.id) return;
                hits.push_back({along, v.id});
            });
        std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.at < b.at; });
        int left = count;
        Vec3 end = pos;
        for (auto& h : hits) {
            Unit* v = find(h.id);
            if (!v || left <= 0) break;
            if (!rangedRoll(u, *v, p.aim + 6, h.at, false)) { emit(EventType::Miss, uid, v->id, 0, v->pos, pid); continue; }
            end = v->pos;
            --left;
            hitWith(find(uid), p, h.id, v->pos, level, team);
        }
        for (auto& e : p.effects) if (!e.onSelf && placed(e.op)) apply(e, find(uid), target, end, level, team);
        reactFields(find(uid), end, 1, p.element, level);
        if (p.ai == AiUse::Attack) emit(EventType::Structure, uid, 0, p.effects.empty() ? 0 : p.effects[0].amount.at(level) * db_.rules.structure_scale, end, pid, p.element, half);
        break;
    }
    case Delivery::Cone: {
        float range = p.range.at(level), cosHalf = std::cos(p.arc * 0.5f * 0.0174533f);
        Vec3 d = pos - u.pos;
        float l = std::max(0.01f, d.len2d());
        std::vector<UnitId> ids;
        forNear(u.pos, range, [&](Unit& v) {
            if (!wants(p, &u, team, v)) return;
            Vec3 o = v.pos - u.pos;
            float q = o.len2d();
            if (q < u.radius + v.radius + 0.5f || (o.x * d.x + o.y * d.y) / (q * l) >= cosHalf) ids.push_back(v.id);
        });
        for (UnitId v : ids) hitWith(find(uid), p, v, u.pos, level, team);
        Vec3 mid{u.pos.x + d.x / l * range * 0.5f, u.pos.y + d.y / l * range * 0.5f, u.pos.z};
        for (auto& e : p.effects) if (!e.onSelf && placed(e.op)) apply(e, find(uid), target, mid, level, team);
        reactFields(find(uid), mid, range * 0.5f, p.element, level);
        if (p.ai == AiUse::Attack && !p.effects.empty()) emit(EventType::Structure, uid, 0, p.effects[0].amount.at(level) * db_.rules.structure_scale, mid, pid, p.element, range * 0.4f);
        break;
    }
    case Delivery::Burst: land(&u, team, pid, target, pos, level); break;
    case Delivery::Nova: land(&u, team, pid, uid, u.pos, level); break;
    case Delivery::Chain: {
        std::vector<UnitId> done;
        UnitId cur = target;
        Vec3 at = pos;
        for (int i = 0; i < count && cur; ++i) {
            Unit* v = find(cur);
            if (!v) break;
            at = v->pos;
            done.push_back(cur);
            emit(EventType::Projectile, i ? done[size_t(i) - 1] : uid, cur, float(i), at, pid, p.element, 0, at);
            hitWith(find(uid), p, cur, at, level, team);
            cur = 0;
            float best = 1e9f;
            Unit* me = find(uid);
            forNear(at, std::max(4.0f, r), [&](Unit& n) {
                if (!me || !wants(p, me, team, n) || std::find(done.begin(), done.end(), n.id) != done.end()) return;
                float q = dist2dSq(n.pos, at);
                if (q < best) { best = q; cur = n.id; }
            });
        }
        reactFields(find(uid), at, 1, p.element, level);
        break;
    }
    case Delivery::Rain:
        for (int i = 0; i < count; ++i) {
            float a = rng_.unit() * 6.2831853f, q = std::sqrt(rng_.unit()) * r;
            Vec3 at{pos.x + std::cos(a) * q, pos.y + std::sin(a) * q, pos.z};
            at.z = std::max(at.z, env_->groundHeight(at.x, at.y));
            emit(EventType::Projectile, uid, 0, float(i), {at.x, at.y, at.z + 40}, pid, p.element, 80, at);
            std::vector<UnitId> ids;
            forNear(at, 3, [&](Unit& v) { if (find(uid) && wants(p, find(uid), team, v)) ids.push_back(v.id); });
            for (UnitId v : ids) hitWith(find(uid), p, v, at, level, team);
            for (auto& e : p.effects) if (!e.onSelf && placed(e.op) && e.op != Op::Summon) apply(e, find(uid), 0, at, level, team);
            reactFields(find(uid), at, 3, p.element, level);
            if (!p.effects.empty() && p.ai == AiUse::Attack) emit(EventType::Structure, uid, 0, p.effects[0].amount.at(level) * db_.rules.structure_scale, at, pid, p.element, 2.5f);
        }
        break;
    case Delivery::Battlefield: {
        std::vector<UnitId> ids;
        bool perUnit = false;
        for (auto& e : p.effects) perUnit |= !e.onSelf && !placed(e.op);
        if (perUnit) for (auto& v : units_) if (v.life == Life::Active && wants(p, &u, team, v)) ids.push_back(v.id);
        for (UnitId v : ids) hitWith(find(uid), p, v, pos, level, team);
        for (auto& e : p.effects) if (!e.onSelf && placed(e.op)) apply(e, find(uid), target, pos, level, team);
        break;
    }
    }
}

// ---------------------------------------------------------------- contact
// Powers whose whole effect is on the person using them.
static bool onlySelf(const PowerDef& p) { return p.target == Targeting::Self || (p.delivery == Delivery::Self && p.radius.base <= 0 && p.radius.per <= 0); }

bool World::canUsePower(UnitId id, DefId p) const {
    const Unit* u = find(id);
    if (!u || p >= db_.powers.size()) return false;
    stats(id);  // freshens the numbers if they are stale
    float lv = powerLevel(id, p);
    return ready(*u, p) && (lv >= 0 || (lv >= -1 && u->charges > db_.powers[p].charges));
}
float World::payForPower(UnitId id, DefId p, int spend) {
    Unit* u = find(id);
    if (!u || p >= db_.powers.size()) return kRefused;
    float level = pay(*u, p, spend);
    if (level < 0) return level;
    const PowerDef& d = db_.powers[p];
    cooldowns_[slot(*u) * kMaxPowers + uint32_t(powerSlot(*u, p))] = tick_ + uint32_t(d.cooldown * float(tps_));
    emit(EventType::CastDone, id, 0, level, u->pos, p, d.element, d.radius.at(level));
    if (d.target == Targeting::Enemy) reveal(*u);
    Contact c{u->pos, 1, false};
    contact_ = &c;
    selfEffects(*u, d, level);
    if (onlySelf(d)) hitWith(find(id), d, id, u->pos, level, u->team);
    contact_ = nullptr;
    u = find(id);
    if (u && usable(*u) && (u->triggerMask & 1u << int(Trigger::Cast))) fire(Trigger::Cast, *u, 0, u->pos);
    return level;
}
bool World::powerHits(UnitId who, DefId pid, UnitId target, Vec3 from, float level, float scale, bool surprise) {
    Unit *u = find(who), *t = find(target);
    if (!u || !t || pid >= db_.powers.size() || scale <= 0) return false;
    const PowerDef& p = db_.powers[pid];
    if (who == target && onlySelf(p)) return false;  // payForPower did it
    if (!wants(p, u, u->team, *t)) return false;
    if (u->dirty) refresh(*u);
    if (t->dirty) refresh(*t);
    Contact c{from, scale, surprise};
    contact_ = &c;
    bool hit = true;
    switch (p.delivery) {
    case Delivery::Touch: case Delivery::Strike: case Delivery::Charge: hit = swingAt(*u, *t, p, pid); break;
    case Delivery::Bolt: case Delivery::Beam:
        // Nobody sidesteps a blast that is already going off around them.
        if (p.delivery == Delivery::Bolt && p.radius.at(level) > 0) break;
        hit = !hostileTo(*u, *t) || rangedRoll(*u, *t, p.aim + (p.delivery == Delivery::Bolt ? 4 : 6), 0, false);
        if (!hit) emit(EventType::Miss, who, target, 0, t->pos, pid);
        break;
    default: break;
    }
    if (hit) hitWith(u, p, target, t->pos, level, u->team, scale);
    contact_ = nullptr;
    return hit;
}
void World::powerLands(UnitId who, DefId pid, Vec3 pos, float level) {
    Unit* u = find(who);
    if (pid >= db_.powers.size()) return;
    const PowerDef& p = db_.powers[pid];
    uint8_t team = u ? u->team : uint8_t(31);
    for (auto& e : p.effects) if (!e.onSelf && placed(e.op) && e.op != Op::Structure) apply(e, find(who), 0, pos, level, team);
    reactFields(find(who), pos, std::max(p.radius.at(level), 0.5f), p.element, level);
}

// Call right after emitting the event that announces the shot.
uint32_t World::launch(Projectile s) {
    s.id = nextShot_++;
    if (cfg_.emitEvents && !events_.empty()) events_.back().shot = s.id;
    shots_.push_back(s);
    return s.id;
}
void World::finishShot(const Projectile& s) {
    emit(EventType::ProjectileHit, s.source, s.aimed, 0, s.target, s.power != kNone ? s.power : s.weapon);
    if (cfg_.emitEvents && !events_.empty()) events_.back().shot = s.id;
    Unit* src = find(s.source);
    if (s.prop.material != kNone) { landProp(s); return; }
    if (s.power != kNone) {
        Vec3 at = s.target;
        if (Unit* t = find(s.aimed)) at = t->pos;
        land(src, s.team, s.power, s.aimed, at, s.level);
    } else landWeapon(src, s.team, s.weapon, s.aimed, s.target, s.level, s.aimed != 0);
}
void World::resolveShot(uint32_t id, Vec3 at, UnitId met) {
    for (size_t i = 0; i < shots_.size(); ++i)
        if (shots_[i].id == id) {
            Projectile s = shots_[i];
            shots_[i] = shots_.back();
            shots_.pop_back();
            s.target = at;
            s.aimed = met;
            finishShot(s);
            return;
        }
}
void World::stepShots(float dt) {
    if (!cfg_.flyShots) return;
    for (size_t i = 0; i < shots_.size();) {
        Projectile& s = shots_[i];
        if (s.weapon != kNone && s.power == kNone) {
            bool gone = !guards_.empty() && (tick_ + s.id) % 3 == 0 && tryIntercept(s.pos, s.team, s.weapon);
            bool guided = db_.weapons[s.weapon].homing > 0;
            if (gone || (guided && guide(s, dt))) {
                Projectile done = s;
                shots_[i] = shots_.back();
                shots_.pop_back();
                if (!gone) finishShot(done);
                continue;
            }
            if (guided) { ++i; continue; }
        }
        if (Unit* t = find(s.aimed)) { s.target = t->pos; s.target.z += t->height * 0.6f; }
        Vec3 d = s.target - s.pos;
        float l = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z), step = s.speed * dt;
        bool wall = false;
        if (l > step) {
            Vec3 next = s.pos + d * (step / l);
            wall = env_->solid(next);
            if (!wall) { s.pos = next; ++i; continue; }
            s.target = next;
        }
        Projectile done = s;
        shots_[i] = shots_.back();
        shots_.pop_back();
        if (wall) done.aimed = 0;  // cover works
        finishShot(done);
    }
}

// ---------------------------------------------------------------- AI
float World::scorePower(Unit& u, const PowerDef& p, UnitId& target, Vec3& pos) {
    float level = std::max(0.0f, powerLevel(u.id, db_.powers.find(p.id)));
    float range = p.range.at(level), r = p.radius.at(level);
    Unit* t = find(u.target);
    bool jump = jumps(p), near = !jump && (p.delivery == Delivery::Nova || p.delivery == Delivery::Self || p.delivery == Delivery::Battlefield);
    auto crowd = [&](Vec3 c, float rad) {
        int foes = 0, friends = 0;
        forNear(c, rad, [&](Unit& v) { if (hostileTo(u, v)) ++foes; else if (v.team == u.team && v.id != u.id) ++friends; });
        return float(foes) - (p.friendlyFire ? float(friends) * 1.5f : 0.0f);
    };
    switch (p.ai) {
    case AiUse::Attack: case AiUse::Control: {
        if (!t) return 0;
        float gap = std::sqrt(dist2dSq(u.pos, t->pos)) - u.radius - t->radius;
        if (near ? gap > std::max(1.0f, r) : gap > range) return 0;
        if ((p.delivery == Delivery::Touch || p.delivery == Delivery::Strike) && !reachable(u, *t, range)) return 0;
        target = jump ? 0 : t->id;
        pos = t->pos;
        float hits = 1;
        if (p.delivery == Delivery::Nova) hits = crowd(jump ? pos : u.pos, r);
        else if (p.delivery == Delivery::Cone) hits = std::max(1.0f, crowd(u.pos, range) * p.arc / 360.0f);
        else if (p.delivery == Delivery::Chain || p.delivery == Delivery::Beam) hits = std::min(p.count.at(level), std::max(1.0f, crowd(t->pos, 6)));
        else if (p.delivery == Delivery::Battlefield) hits = 8;
        else if (r > 0) hits = crowd(t->pos, r);
        if (hits < 1) return 0;
        if (p.ai == AiUse::Control) {
            for (auto& e : p.effects)
                if (e.op == Op::ApplyStatus && !e.onSelf && (hasStatus(t->id, e.ref) || (t->flags & db_.statuses[e.ref].immuneFlags) || (e.only && !(t->flags & e.only)) || (t->flags & e.without))) return 0;
            return 12 * std::min(hits, 6.0f) * (def(*t).value >= 25 || hits >= 3 ? 1.5f : 0.5f);
        }
        float dmg = 0;
        for (auto& e : p.effects)
            if ((e.op == Op::Damage || e.op == Op::Drain) && !e.onSelf && !(e.only && !(t->flags & e.only)) && !(t->flags & e.without)) {
                int res = st(*t)[resistStat(e.element)];
                float x = e.amount.at(level) - (isPhysical(e.element) ? float(st(*t)[Stat::Armor]) * 0.5f : float(res));
                dmg += std::max(0.0f, x);
            }
        return std::min(dmg, t->hp * 1.5f) * std::min(hits, 12.0f);
    }
    case AiUse::Heal: {
        float worst = p.target == Targeting::Fallen ? 2.0f : 0.65f, score = 0;
        bool fix = false, heal = false;
        for (auto& e : p.effects) { fix |= e.op == Op::Repair; heal |= e.op == Op::Heal; }
        if (p.target == Targeting::Fallen) {
            for (auto& v : units_)
                if (wants(p, &u, u.team, v) && dist2dSq(v.pos, u.pos) < (range + 15) * (range + 15)) { target = v.id; pos = v.pos; return 90; }
            return 0;
        }
        auto look = [&](Unit& v) {
            if (!wants(p, &u, u.team, v) || (v.flags & bit(Flag::Unhealing))) return;
            bool machine = v.flags & (bit(Flag::Machine) | bit(Flag::Construct));
            if (machine ? !fix : !heal) return;
            float f = v.hp / float(std::max(1, st(v)[Stat::Hp]));
            if (f < worst) { worst = f; target = v.id; pos = v.pos; score = (1 - f) * 80 * (v.flags & (bit(Flag::Hero) | bit(Flag::Villain)) ? 1.5f : 1.0f); }
        };
        if (p.target == Targeting::Self || p.delivery == Delivery::Self) look(u);
        else forNear(u.pos, std::max(range, r), look);
        return score;
    }
    case AiUse::Buff: {
        if (!t) return 0;
        target = u.id;
        pos = u.pos;
        for (auto& e : p.effects) {
            if (e.op == Op::ApplyStatus && hasStatus(u.id, e.ref)) return 0;
            if (e.op == Op::Transform && (u.def == e.ref || u.hp > float(st(u)[Stat::Hp]) * 0.6f)) return 0;
            if (e.op == Op::Refresh && u.exertion < 50) return 0;
            if (e.op == Op::Link) {
                UnitId mate = 0;
                forNear(u.pos, range, [&](Unit& v) { if (!mate && v.id != u.id && v.team == u.team && !v.linkLeader && !v.linkCount && (v.flags & bit(Flag::Minion)) && !def(v).powers.empty()) mate = v.id; });
                if (!mate || u.linkLeader || u.linkCount >= 7) return 0;
                target = mate;
            }
        }
        if (p.sustain > 0 && u.exertion > 40) return 0;
        return p.target == Targeting::Ally && p.radius.base > 0 ? 45.0f : 30.0f;
    }
    case AiUse::Summon:
        if (!t || u.summons >= 6) return 0;
        target = 0;
        pos = u.pos;
        for (auto& e : p.effects)
            if (e.op == Op::Raise) {
                int dead = 0;
                for (auto& v : units_) dead += v.life == Life::Dead && dist2dSq(v.pos, u.pos) < range * range;
                if (!dead) return 0;
            }
        return 50;
    case AiUse::Escape: {
        if (!t) return 0;
        float gap = std::sqrt(dist2dSq(u.pos, t->pos));
        bool hurt = u.hp < float(st(u)[Stat::Hp]) * 0.35f, brawler = def(u).meleeReach > 0 && !def(u).ranged;
        if (hurt && gap < 8) {
            Vec3 d = u.pos - t->pos;
            float l = std::max(0.1f, d.len2d());
            pos = {u.pos.x + d.x / l * range * 0.9f, u.pos.y + d.y / l * range * 0.9f, u.pos.z};
            target = 0;
            return 60;
        }
        if (brawler && gap > 10 && gap < range) { target = 0; pos = t->pos; pos.x += 1.2f; return 40; }  // or close in
        return 0;
    }
    default: return 0;
    }
}
bool World::choosePower(Unit& u) {
    const UnitDef& d = def(u);
    if ((u.flags & bit(Flag::NoPowers)) || u.linkLeader || u.exertion >= 80) return false;
    bool fighting = u.target != 0;
    DefId best = kNone;
    float top = 6;
    UnitId target = 0;
    Vec3 pos;
    for (size_t i = 0; i < d.powers.size() && i < size_t(kMaxPowers); ++i) {
        DefId p = d.powers[i];
        const PowerDef& pd = db_.powers[p];
        if (pd.ai == AiUse::Never || (!fighting && pd.ai != AiUse::Heal) || !ready(u, p) || powerLevel(u.id, p) < 0) continue;
        float cost = powerCost(u.id, p);
        if (u.exertion + cost > 110) continue;
        UnitId t = 0;
        Vec3 at = u.pos;
        float s = scorePower(u, pd, t, at);
        if (s <= 0) continue;
        // Tired fighters get choosy; a little whimsy keeps fights from repeating.
        s *= (1.2f - u.exertion * 0.008f) * (0.8f + rng_.unit() * 0.4f);
        s /= 1 + cost * 0.01f;
        if (s > top) { top = s; best = p; target = t; pos = at; }
    }
    if (best == kNone) return false;
    const PowerDef& pd = db_.powers[best];
    float gap = std::sqrt(dist2dSq(u.pos, pos));
    if (pd.target == Targeting::Fallen && gap > pd.range.at(0) + 1) { u.queued = best; u.queuedTarget = target; u.queuedPos = pos; u.queuedCharges = 0; return false; }
    // Spend a surge charge on a worthy target.
    int spend = 0;
    if (Unit* t = find(target)) if (u.charges > pd.charges && (t->flags & (bit(Flag::Hero) | bit(Flag::Villain) | bit(Flag::Kaiju))) && hostileTo(u, *t)) spend = 1;
    return beginCast(u, best, target, pos, spend);
}
}  // namespace nh::combat
