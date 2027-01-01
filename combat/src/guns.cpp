// Gun handling, guided missiles and their countermeasures, travel styles, and
// what size, speed and strength do to everything in the way.
#include <algorithm>

#include "combat/world.h"

namespace nh::combat {

// ---------------------------------------------------------------- magazines
World::Mount* World::mount(const Unit& u, DefId w) const {
    auto& v = def(u).weapons;
    for (size_t i = 0; i < v.size(); ++i)
        if (v[i] == w) return const_cast<Mount*>(&mounts_[slot(u) * kMaxGuns + std::min(i, size_t(kMaxGuns - 1))]);
    return nullptr;
}
void World::startReload(Unit& u, DefId wid, Mount& m) {
    const WeaponDef& w = db_.weapons[wid];
    float secs = w.reload * 100 / float(std::max(25, 100 + st(u)[Stat::ReloadHaste]));
    m.rounds = 0xFFFF;
    m.reloading = true;
    m.ready = std::max(m.ready, tick_ + uint32_t(secs * float(tps_)));
    emit(EventType::Reload, u.id, 0, secs, u.pos, wid);
}
int World::trigger(Unit& u, DefId wid) {
    const WeaponDef& w = db_.weapons[wid];
    Mount* m = mount(u, wid);
    int n = w.shots;
    if (m) {
        if (tick_ < m->ready) return 0;
        m->reloading = false;
        m->ready = tick_ + uint32_t(std::max(1.0f, w.rate * float(tps_) * 100 / float(std::max(20, 100 + st(u)[Stat::Haste]))));
        if (w.magazine > 0) {
            int left = m->rounds == 0xFFFF ? w.magazine : m->rounds;
            n = std::min(n, left);
            m->rounds = uint16_t(left - n);
            if (left == n) startReload(u, wid, *m);
        }
        if (w.jam > 0 && rng_.pct(w.jam)) {
            m->ready = std::max(m->ready, tick_ + uint32_t(db_.rules.jam_seconds * float(tps_)));
            emit(EventType::Jam, u.id, 0, db_.rules.jam_seconds, u.pos, wid);
        }
    }
    if (!w.quiet) reveal(u);
    return n;
}
bool World::canFire(UnitId id, DefId wid) const {
    const Unit* u = find(id);
    if (!u || wid >= db_.weapons.size()) return false;
    stats(id);
    const WeaponDef& w = db_.weapons[wid];
    if (!canAct(*u) || ((u->flags & bit(Flag::Disarmed)) && w.hands > 0) || (u->medium == Medium::Submerged && !w.underwater)) return false;
    const Mount* m = mount(*u, wid);
    return !m || tick_ >= m->ready;
}
int World::fired(UnitId id, DefId wid) {
    if (!canFire(id, wid)) return 0;
    Unit& u = *find(id);
    const WeaponDef& w = db_.weapons[wid];
    int n = trigger(u, wid);
    u.exertion = std::min(db_.rules.exertion_max, u.exertion + float(std::max(0, st(u)[Stat::Strain]) + w.strain));
    u.lastAct = tick_;
    // Out of hand until caught() says otherwise, or ten seconds have gone.
    if (w.returns) if (Mount* m = mount(u, wid)) m->ready = tick_ + uint32_t(10 * tps_);
    return n;
}
void World::caught(UnitId id, DefId wid, bool lost) {
    Unit* u = find(id);
    if (!u || wid >= db_.weapons.size()) return;
    Mount* m = mount(*u, wid);
    if (!m) return;
    m->ready = tick_ + uint32_t(tps_ / 6);
    if (lost) startReload(*u, wid, *m);  // digs out a spare
}
void World::reload(UnitId id) {
    Unit* u = find(id);
    if (!u || !canAct(*u)) return;
    for (DefId w : def(*u).weapons) {
        if (db_.weapons[w].magazine <= 0) continue;
        Mount* m = mount(*u, w);
        if (m->rounds != 0xFFFF && m->rounds < db_.weapons[w].magazine) startReload(*u, w, *m);
    }
}
GunState World::gun(UnitId id, DefId wid) const {
    GunState g;
    const Unit* u = find(id);
    const Mount* m = u && wid < db_.weapons.size() ? mount(*u, wid) : nullptr;
    if (!m) return g;
    g.magazine = db_.weapons[wid].magazine;
    g.readyIn = tick_ < m->ready ? float(m->ready - tick_) / float(tps_) : 0;
    g.reloading = m->reloading && g.readyIn > 0;
    g.rounds = g.reloading ? 0 : m->rounds == 0xFFFF ? g.magazine : m->rounds;
    return g;
}

// ---------------------------------------------------------------- aim
float World::scatter(UnitId id, DefId wid, int round) const {
    const Unit* u = find(id);
    if (!u || wid >= db_.weapons.size()) return 0;
    const WeaponDef& w = db_.weapons[wid];
    const StatBlock& s = stats(id);
    float kick = std::max(0.0f, w.recoil * float(round) - float(s[Stat::Steady]));
    float off = 10 - float(s[Stat::Aim] + w.aim - fatigued(*u, 20)) + kick + (u->moving ? 2.0f : 0.0f);
    return std::max(0.0f, w.spread + w.spread * 0.12f * off + kick * 0.15f);
}
float World::aimAt(UnitId id, DefId wid, UnitId target) {
    Unit *u = find(id), *t = find(target);
    if (!u || !t || wid >= db_.weapons.size()) return 0;
    const WeaponDef& w = db_.weapons[wid];
    if (w.lock <= 0) return 1;
    if (u->lockTarget != target || tick_ - u->lockSeen > uint32_t(tps_ * 5)) {
        u->lockTarget = target;
        u->lockSince = tick_;
        emit(EventType::LockOn, id, target, w.lock, t->pos, wid);
    }
    u->lockSeen = tick_;
    return std::min(1.0f, float(tick_ - u->lockSince) / (w.lock * float(tps_)));
}
// Twenty rifles on one thug is an execution. Twenty rifles on a headliner is a
// set piece: each shot already in the air this round makes the next one worse.
int World::crossfire(Unit& t) const {
    int quick = (t.flags & bit(Flag::Speedster)) ? 4 : 0;  // they can see them coming
    if (!(t.flags & (bit(Flag::Hero) | bit(Flag::Villain))) || (t.flags & (bit(Flag::Kaiju) | bit(Flag::Vehicle)))) return quick;
    int d = quick + int(std::min(db_.rules.crossfire_cap, db_.rules.crossfire * float(t.volley)));
    if (t.volley < 250) ++t.volley;
    return d;
}
bool World::worthy(const Unit& t) const {
    return t.airborne || st(t)[Stat::Size] >= 5 || (t.flags & (bit(Flag::Hero) | bit(Flag::Villain) | bit(Flag::Kaiju) | bit(Flag::Vehicle)));
}
// Being shot at keeps heads down, unless you have no head to lose, no fear, or
// no reason to mind: bullets that cannot hurt you are only rain.
void World::press(Unit& t, const WeaponDef& w, float share) {
    if (t.life != Life::Active || (t.flags & (bit(Flag::Mindless) | bit(Flag::Fearless) | bit(Flag::Berserk) | bit(Flag::Kaiju) | bit(Flag::Vehicle)))) return;
    const StatBlock& s = st(t);
    int tough = std::max(s[Stat::Invuln], s[Stat::Armor] + s[Stat::Hide]);
    if ((w.armour == Armour::Full ? tough : tough / 2) >= w.damage + 8) return;
    float was = t.pressure;
    t.pressure = std::min(200.0f, was + w.suppress * share * 12 / float(std::max(6, s[Stat::Resolve])));
    if (was < db_.rules.pressure_shaken && t.pressure >= db_.rules.pressure_shaken) addStatus(t, sSuppressed_, 1.3f, 0, 0, false);
    if (was < db_.rules.pressure_pinned && t.pressure >= db_.rules.pressure_pinned && (t.flags & bit(Flag::Minion))) addStatus(t, sPinned_, 1.3f, 0, 0, false);
}
void World::nearMiss(UnitId target, DefId wid, UnitId) {
    Unit* t = find(target);
    if (t && wid < db_.weapons.size() && db_.weapons[wid].suppress > 0) press(*t, db_.weapons[wid], 0.5f);
}

// ---------------------------------------------------------------- missiles
bool World::decoyed(UnitId id) {
    Unit* t = find(id);
    if (!t || !t->flares || !canAct(*t)) return false;
    --t->flares;
    if (!rng_.pct(db_.rules.decoy_chance)) return false;
    emit(EventType::Decoy, id, 0, float(t->flares), t->pos);
    return true;
}
bool World::tryIntercept(Vec3 at, int team, DefId wid) {
    if (wid >= db_.weapons.size() || !db_.weapons[wid].interceptable()) return false;
    for (size_t i = 0; i < guards_.size(); ++i) {
        Unit& u = units_[guards_[i]];
        if (!canAct(u) || !hostile(team, u.team)) continue;
        DefId g = def(u).interceptor;
        if (g == kNone) continue;
        const WeaponDef& w = db_.weapons[g];
        Vec3 d = at - u.pos;
        if (d.x * d.x + d.y * d.y + d.z * d.z > w.range * w.range || !trigger(u, g)) continue;
        bool hit = st(u)[Stat::Aim] + w.aim + rng_.swing() > int(db_.rules.intercept_base + db_.weapons[wid].speed / 25) + rng_.swing();
        emit(EventType::Shot, u.id, 0, hit ? 1.0f : 0.0f, u.pos, g, w.element, w.speed, at);
        if (!hit) continue;
        emit(EventType::Intercept, u.id, 0, 0, at, wid);
        return true;
    }
    return false;
}
// Steers a guided missile for one step. True when it goes off.
bool World::guide(Projectile& s, float dt) {
    const WeaponDef& w = db_.weapons[s.weapon];
    Unit* t = find(s.aimed);
    if (t && t->life != Life::Active) { s.aimed = 0; t = nullptr; }
    float step = s.speed * dt;
    if (t) {
        Vec3 d = t->pos - s.pos;
        d.z += t->height * 0.5f;
        float l = std::max(0.01f, std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z));
        if (!s.tricked && l < s.speed * 0.7f) {
            s.tricked = true;
            if (decoyed(t->id)) { s.aimed = 0; return false; }
        }
        // Close enough, or about to fly past.
        if (l <= step + t->radius + std::max(0.5f, w.blast * 0.4f)) { s.pos = s.target = s.pos + d * (std::max(0.0f, l - t->radius) / l); return true; }
        d = d * (1 / l);
        float c = std::clamp(s.dir.x * d.x + s.dir.y * d.y + s.dir.z * d.z, -1.0f, 1.0f);
        float turn = w.homing * 0.0174533f * dt, ang = std::acos(c);
        if (ang <= turn) s.dir = d;
        else {  // swing the nose round by `turn`
            Vec3 side = d - s.dir * c;
            float q = std::sqrt(side.x * side.x + side.y * side.y + side.z * side.z);
            side = q > 1e-4f ? side * (1 / q) : Vec3{-s.dir.y, s.dir.x, 0};
            s.dir = s.dir * std::cos(turn) + side * std::sin(turn);
        }
    }
    s.pos = s.target = s.pos + s.dir * step;
    return tick_ >= s.dies || env_->solid(s.pos) || s.pos.z < env_->groundHeight(s.pos.x, s.pos.y);
}

// ---------------------------------------------------------------- travel
bool World::canTravel(UnitId id, DefId tr) const {
    const Unit* u = find(id);
    if (!u || tr >= db_.travels.size()) return false;
    stats(id);
    const TravelDef& d = db_.travels[tr];
    return canAct(*u) && u->travel == kNone && !(u->flags & bit(Flag::NoMove)) && (!d.needs || (u->flags & d.needs)) && u->exertion + d.exertion < 100 && (d.fuel <= 0 || u->fuel > 0.1f);
}
bool World::startTravel(UnitId id, DefId tr, Vec3 to) {
    if (!canTravel(id, tr)) return false;
    Unit& u = *find(id);
    const TravelDef& d = db_.travels[tr];
    u.exertion += d.exertion * std::pow(std::max(1.0f, bodyScale(st(u)[Stat::Size])), 0.35f);
    u.lastAct = tick_;
    u.travel = tr;
    refresh(u);
    if (d.grants & bit(Flag::Flyer)) u.airborne = !(u.flags & bit(Flag::NoFly));
    u.dirty = true;
    emit(EventType::Travel, id, 0, 1, u.pos, tr);
    for (auto& e : d.start) apply(e, find(id), id, u.pos, 0, u.team);
    if (d.jump && cfg_.moveUnits && usable(u)) {
        Vec3 off = to - u.pos;
        float l = off.len2d();
        if (d.range > 0 && l > d.range) to = u.pos + off * (d.range / l);
        emit(EventType::Teleport, id, 0, 0, to, tr, Element::Blunt, 0, u.pos);
        u.pos = {to.x, to.y, std::max(to.z, env_->groundHeight(to.x, to.y))};
        u.wish = u.goal = u.pos;
        u.motion = {};
        endTravel(id);
    }
    return true;
}
void World::travelTick(Unit& u) {
    const TravelDef& d = db_.travels[u.travel];
    if (d.fuel > 0) {
        u.fuel = std::max(0.0f, u.fuel - 0.25f / d.fuel);
        if (u.fuel <= 0) {
            UnitId id = u.id;
            endTravel(id, true);
            if (d.dry != kNone) addStatus(u, d.dry, 0, 0, 0, false);
            return;
        }
    }
    float v = u.motion.len2d();
    if (d.trail.empty() || v < 2) return;
    // Exhaust, ice, sparks: whatever pours off the back.
    float r = d.trailRadius * bodyScale(st(u)[Stat::Size]);
    Vec3 at = u.pos - u.motion * ((u.radius + r) / v);
    UnitId id = u.id;
    std::vector<UnitId> ids;
    forNear(at, r, [&](Unit& t) { if (t.id != id && std::fabs(t.pos.z - at.z) < r + t.height) ids.push_back(t.id); });
    for (auto& e : d.trail) {
        if (e.op == Op::MakeField) { apply(e, find(id), 0, at, 0, u.team); continue; }
        for (UnitId t : ids) {
            Unit* x = find(t);
            if (!x || x->life != Life::Active) continue;
            if (e.op == Op::Knock) knock(*x, u.pos, e.amount.base * std::sqrt(bodyScale(st(u)[Stat::Size])), 0.3f, id);
            else apply(e, find(id), t, at, 0, u.team);
        }
    }
}
void World::endTravel(UnitId id, bool cutShort) {
    Unit* u = find(id);
    if (!u || u->travel == kNone) return;
    DefId tr = u->travel;
    u->travel = kNone;
    refresh(*u);
    if (u->airborne && !(u->flags & bit(Flag::Flyer))) {  // only the engines kept them up
        if (cutShort) loseSky(*u);
        u->airborne = false;
    }
    u->dirty = true;
    emit(EventType::Travel, id, 0, cutShort ? 0.0f : 2.0f, u->pos, tr);
    if (cutShort || !usable(*u)) return;
    // A landing shakes as much ground as there is body coming down.
    float k = bodyScale(st(*u)[Stat::Size]);
    for (Effect e : db_.travels[tr].finish) {
        if (!(u = find(id))) return;
        if (e.area || e.op == Op::Structure) { e.radius.base *= k; e.amount.base *= std::sqrt(k); }
        apply(e, u, id, u->pos, 0, u->team);
    }
}

// ---------------------------------------------------------------- size and speed
// Weight grows with the cube of height and grip does not, so a fast person is a
// blur and a fast giant is a disaster.
Motion World::motionOf(UnitId id, float v) const {
    Motion m;
    const Unit* u = find(id);
    if (!u) return m;
    float k = bodyScale(stats(id)[Stat::Size]), heavy = (u->flags & bit(Flag::Machine)) ? 2.0f : 1.0f;
    m.tonnes = 0.08f * k * k * k * heavy;
    m.stopDistance = v * v * std::sqrt(k) / (2 * db_.rules.brake);
    m.exertion = std::max(0.0f, v - db_.rules.sprint_free) * 0.05f * std::sqrt(k);
    return m;
}
bool World::rushHits(UnitId who, UnitId target, Vec3 vel) {
    Unit *u = find(who), *t = find(target);
    if (!u || !t || u == t || t->life != Life::Active) return false;
    if (t->dirty) refresh(*t);
    float v = vel.len2d(), k = bodyScale(stats(who)[Stat::Size] - st(*t)[Stat::Size] + 3);  // weight against weight
    if (v < 3) return false;
    if (!(t->flags & (bit(Flag::Helpless) | bit(Flag::NoAct))) && evadeScore(*t) + rng_.swing() > 10 + int(v / 6) + int(2 * std::log2(std::max(1.0f, k))) + rng_.swing()) {
        emit(EventType::Miss, who, target, 4, t->pos);
        return false;
    }
    Blow b;
    b.melee = true;
    b.armour = Armour::Half;
    b.amount = v * db_.rules.momentum_damage * std::clamp(k, 0.4f, 6.0f) + 4;
    strike(u, *t, b, 0);
    if ((t = find(target))) knock(*t, t->pos - vel, v * 0.6f * std::clamp(k, 0.3f, 4.0f), 0.35f, who);
    return true;
}
// Runners this library moves knock down whoever they run into.
void World::bowl(Unit& u) {
    std::vector<UnitId> ids;
    forNear(u.pos, u.radius, [&](Unit& t) { if (t.id != u.id && !t.airborne && !t.tumbling && hostileTo(u, t) && tick_ >= t.nextTrample) ids.push_back(t.id); });
    for (UnitId id : ids) {
        if (Unit* t = find(id)) t->nextTrample = tick_ + uint32_t(tps_ / 2);
        rushHits(u.id, id, u.motion);
        if (!usable(u)) return;
    }
}

// ---------------------------------------------------------------- picking things up
// Might 10 lifts 120 kg, 20 a small car, 40 a loaded truck. Giants have the
// frame for more: the same muscle on a kaiju lifts a building.
Grip World::grip(UnitId id, const Prop& p) const {
    Grip g;
    const Unit* u = find(id);
    if (!u || p.tonnes <= 0) return g;
    const StatBlock& s = stats(id);
    float m = float(std::max(1, s[Stat::Might])) * 0.1f, k = std::max(1.0f, bodyScale(s[Stat::Size]));
    k = std::pow(k, 0.6f);
    g.load = p.tonnes / (m * m * m * db_.rules.lift_scale * k);
    g.can = g.load <= 1 && !(u->flags & (bit(Flag::Disarmed) | bit(Flag::NoAct)));
    if (!g.can) return g;
    g.oneHanded = g.load < 0.3f && p.metres < u->height * 1.5f;
    g.speedPct = -60 * g.load;
    g.throwSpeed = (16 + 26 * (1 - g.load)) * std::sqrt(k);
    g.exertion = 3 + 14 * g.load;
    return g;
}
bool World::hold(UnitId id, const Prop& p, bool covers) {
    Unit* u = find(id);
    if (!u || !canAct(*u) || p.material >= db_.materials.size() || !grip(id, p).can) return false;
    u->held = p;
    u->heldCovers = covers;
    u->dirty = true;
    return true;
}
void World::drop(UnitId id) {
    if (Unit* u = find(id)) { u->held = {}; u->dirty = true; }
}
float World::propPower(const Unit& u, const Prop& p) const {
    return 6 + float(st(u)[Stat::Might]) * 0.5f + 8 * std::cbrt(p.tonnes) + float(db_.materials[p.material].damage);
}
bool World::propHits(UnitId who, const Prop& p, UnitId target, Vec3 from, float speed, bool thrown, float scale, bool surprise) {
    Unit *u = find(who), *t = find(target);
    if (!u || !t || p.material >= db_.materials.size() || t->life != Life::Active || scale <= 0) return false;
    if (u->dirty) refresh(*u);
    if (t->dirty) refresh(*t);
    const MaterialDef& m = db_.materials[p.material];
    Contact c{from, scale, surprise};
    contact_ = &c;
    // The bigger it is, the less use there is in ducking.
    int wide = int(p.metres);
    bool hit = thrown ? rangedRoll(*u, *t, 2 + wide, 0, false) : attackScore(*u, std::min(6, wide) - 1) + (surprise ? 6 : 0) + rng_.swing() > evadeScore(*t) + rng_.swing();
    if (hit) {
        Blow b;
        b.amount = propPower(*u, p) * (thrown ? std::clamp(speed / 28, 0.5f, 1.5f) : 1);
        b.element = m.element;
        b.melee = !thrown;
        b.area = thrown && p.metres > 2;
        b.crit = surprise;
        b.scale = scale;
        b.zone = b.area ? -1 : pickZone(*u, *t, !thrown);
        float power = b.amount;
        if (strike(u, *t, b, 0) > 0) for (auto& e : m.effects) apply(e, find(who), target, from, 0, u->team);
        if ((t = find(target))) knock(*t, from, (8 + power * 0.3f) * scale, 0.45f, who);
    } else emit(EventType::Miss, who, target, 0, t->pos);
    contact_ = nullptr;
    if (!thrown && (u = find(who))) {
        u->exertion = std::min(db_.rules.exertion_max, u->exertion + grip(who, p).exertion);
        u->lastAct = tick_;
        reveal(*u);
    }
    return hit;
}
void World::propLands(UnitId who, const Prop& p, Vec3 pos) {
    if (p.material >= db_.materials.size()) return;
    for (auto& e : db_.materials[p.material].burst) { Unit* u = find(who); apply(e, u, 0, pos, 0, u ? u->team : uint8_t(31)); }
}
bool World::hurl(UnitId who, const Prop& p, UnitId target, Vec3 pos) {
    Unit* u = find(who);
    if (!u || !canAct(*u) || p.material >= db_.materials.size()) return false;
    Grip g = grip(who, p);
    if (!g.can) return false;
    if (u->held.material != kNone) drop(who);
    Unit* t = find(target);
    if (t) pos = t->pos;
    Projectile s;
    s.pos = u->pos;
    s.pos.z += u->height;
    s.target = pos;
    s.source = who;
    s.aimed = t ? target : 0;
    s.weapon = wObject_;
    s.speed = g.throwSpeed;
    s.team = u->team;
    s.prop = p;
    u->exertion = std::min(db_.rules.exertion_max, u->exertion + g.exertion);
    u->lastAct = tick_;
    u->busyUntil = tick_ + uint32_t(tps_ / 2);
    emit(EventType::Projectile, who, target, p.tonnes, s.pos, wObject_, db_.materials[p.material].element, s.speed, pos);
    launch(s);
    return true;
}
bool World::hurlObject(UnitId who, UnitId target, Vec3 pos, float tonnes) {
    return tonnes > 0 && hurl(who, {tonnes, 0.9f * std::cbrt(tonnes), db_.materials.find("rock")}, target, pos);
}
// A thrown thing comes down on everyone under it.
void World::landProp(const Projectile& s) {
    float r = std::max(0.6f, s.prop.metres * 0.5f);
    Unit* u = find(s.source);
    std::vector<UnitId> ids;
    forNear(s.target, r, [&](Unit& t) { if (t.id != s.source && std::fabs(t.pos.z - s.target.z) < r + t.height) ids.push_back(t.id); });
    for (UnitId id : ids) propHits(s.source, s.prop, id, s.pos, s.speed, true, id == s.aimed ? 1.0f : 0.7f);
    propLands(s.source, s.prop, s.target);
    emit(EventType::Structure, s.source, 0, (u ? propPower(*u, s.prop) : 30.0f) * 1.2f, s.target, s.prop.material, db_.materials[s.prop.material].element, r);
}
}  // namespace nh::combat
