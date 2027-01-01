// Self-contained tests: no framework, just CHECK. Each test stages a small
// situation and asks whether the rules did what docs/RULES.md promises.
#include <cstdio>
#include <functional>
#include <string>

#include "combat/combat.h"
using namespace nh::combat;

static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::printf("  FAILED %s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

static Database& db() {
    static Database d;
    static bool once = [] { d.addFolder(NH_DATA_DIR); bool ok = d.link(); for (auto& e : d.errors()) std::printf("%s\n", e.c_str()); return ok; }();
    CHECK(once);
    return d;
}
static DefId U(const char* s) { DefId d = db().units.find(s); if (d == kNone) { std::printf("no unit %s\n", s); ++failures; } return d; }
static DefId S(const char* s) { DefId d = db().statuses.find(s); if (d == kNone) { std::printf("no status %s\n", s); ++failures; } return d; }
static DefId P(const char* s) { DefId d = db().powers.find(s); if (d == kNone) { std::printf("no power %s\n", s); ++failures; } return d; }

struct Sea : Environment {  // dry land west of x=0, deep water east of it
    float groundHeight(float x, float) const override { return x > 0 ? -60.0f : 0.0f; }
    float waterDepth(float x, float) const override { return x > 0 ? 60.0f : 0.0f; }
};
struct Wall : Environment {
    bool solid(Vec3 p) const override { return p.x > 10 && p.x < 14 && p.z < 30; }
};
static World::Config cfg(uint64_t seed = 1) { World::Config c; c.seed = seed; c.extent = 200; return c; }
static void run(World& w, float seconds) { for (int i = 0; i < int(seconds * 30); ++i) w.step(); }
static int count(const World& w, EventType t) { int n = 0; for (auto& e : w.events()) n += e.type == t; return n; }
static void still(World& w, UnitId u) { w.setStance(u, Stance::HoldFire); w.setManualPowers(u, true); }

static void badDataIsExplained() {
    Database d;
    d.addText("[power x]\nname = X\neffect = damage lots fire\ncolour = red\n[unit y : nobody]\nhp = 5\n", "bad.def");
    CHECK(!d.link());
    std::string all;
    for (auto& e : d.errors()) all += e + "\n";
    CHECK(all.find("bad.def:3") != std::string::npos);
    CHECK(all.find("bad.def:4") != std::string::npos);
    CHECK(all.find("bad.def:5") != std::string::npos);
}
static void swingIsOpenEnded() {
    Rng r(7);
    double sum = 0;
    int big = 0, beat = 0;
    const int n = 200000;
    for (int i = 0; i < n; ++i) { int s = r.swing(); sum += s; big += s >= 20; beat += r.swing() > r.swing(); }
    CHECK(sum / n > 7.8 && sum / n < 8.6);  // two open-ended d6
    CHECK(big > n / 500 && big < n / 20);
    CHECK(beat > n * 43 / 100 && beat < n * 48 / 100);  // ties favour the defender
}
static void sameSeedSameBattle() {
    uint64_t h[2];
    for (int i = 0; i < 2; ++i) {
        World w(db(), cfg(42));
        w.spawnSquad(U("thug"), 20, 1, {20, 0, 0});
        w.spawn(U("halcyon"), 0, {-10, 0, 0});
        w.spawn(U("madame_ossuary"), 1, {25, 0, 0});
        run(w, 15);
        h[i] = w.hash();
    }
    CHECK(h[0] == h[1]);
}
static void thugsDropHeroesDuel() {
    int seconds = 0;
    for (uint64_t s = 1; s <= 10; ++s) {
        World w(db(), cfg(s));
        UnitId h = w.spawn(U("night_ledger"), 0, {0, 0, 0});
        w.spawnSquad(U("thug"), 10, 1, {12, 0, 0});
        int t = 0;
        while (w.alive(1) && t < 60 * 30) { w.step(); ++t; }
        CHECK(w.get(h)->life == Life::Active);
        seconds += t / 30;
    }
    CHECK(seconds / 10 <= 15);
}
static void scaleDecidesWhatYouCanReach() {
    World w(db(), cfg());
    UnitId k = w.spawn(U("old_king_ruin"), 1, {0, 0, 0});
    still(w, k);
    w.spawnSquad(U("soldier"), 12, 0, {-14, 0, 0});
    for (auto& u : w.units()) if (u.team == 0) w.orderAttack(u.id, k);
    run(w, 10);
    // Small arms barely tickle it.
    CHECK(w.get(k)->hp > float(w.stats(k)[Stat::Hp]) * 0.97f);
    // A flyer with real power hurts it.
    UnitId h = w.spawn(U("halcyon"), 0, {-20, 0, 0});
    float before = w.get(k)->hp;
    w.orderPower(h, P("static_bolt"), k, {});
    run(w, 6);
    CHECK(w.get(k)->hp < before);
}
static void growingIsReal() {
    World w(db(), cfg());
    UnitId h = w.spawn(U("mother_thicket"), 0, {0, 0, 0});
    still(w, h);
    w.step();
    float tall = w.get(h)->height;
    int might = w.stats(h)[Stat::Might];
    CHECK(w.orderPower(h, P("giant_growth"), h, {}));
    run(w, 1);
    CHECK(w.get(h)->height > tall * 4);
    CHECK(w.stats(h)[Stat::Might] > might + 10);
    run(w, 40);
    CHECK(std::fabs(w.get(h)->height - tall) < 0.01f);
    CHECK(w.stats(h)[Stat::Might] == might);
    CHECK(w.get(h)->hp <= float(w.stats(h)[Stat::Hp]) + 0.5f);
}
static void instantPowersLandInTheOrder() {
    World w(db(), cfg());
    UnitId h = w.spawn(U("halcyon"), 0, {0, 0, 0});
    still(w, h);
    w.step();
    w.clearEvents();
    CHECK(w.orderPower(h, P("bolt_step"), 0, {20, 0, 0}) == false);  // she does not have it
    CHECK(w.orderPower(h, P("live_wire"), h, {}) == false);
    UnitId q = w.spawn(U("quickstep"), 0, {0, 5, 0});
    w.clearEvents();
    UnitId t = w.spawn(U("bruiser"), 1, {12, 5, 0});
    still(w, t);
    CHECK(w.orderPower(q, P("shoulder_charge"), t, {}));
    CHECK(count(w, EventType::CastDone) == 1);  // no step() in between
    CHECK(w.get(q)->pos.x > 8);
}
static void elementsReact() {
    World w(db(), cfg());
    UnitId t = w.spawn(U("slagheap"), 1, {10, 0, 0});
    still(w, t);
    w.addField(db().fields.find("oil_slick"), {10, 0, 0}, 5, 20);
    run(w, 2);
    CHECK(w.hasStatus(t, S("oiled")));
    UnitId h = w.spawn(U("cinder_king"), 0, {-5, 0, 0});
    w.clearEvents();
    w.orderPower(h, P("sunburst"), t, {});
    run(w, 1.2f);
    CHECK(count(w, EventType::Reaction) >= 1);
    bool flames = false;
    for (auto& f : w.fields()) flames |= f.def == db().fields.find("flames");
    CHECK(flames);
}
static void waterHasItsOwnRules() {
    Sea sea;
    World w(db(), cfg(), &sea);
    UnitId thug = w.spawn(U("thug"), 1, {30, 0, 0}), fish = w.spawn(U("deepwater"), 0, {30, 60, 0});
    still(w, thug);
    still(w, fish);
    run(w, 1);
    CHECK(w.get(thug)->medium == Medium::Surface);
    CHECK(w.get(fish)->medium == Medium::Submerged);
    run(w, 9);
    CHECK(!w.get(thug) || w.get(thug)->life != Life::Active);  // drowned
    CHECK(w.get(fish)->hp > 200);
    // Rifles cannot reach a submarine; a submarine can reach a boat.
    UnitId sub = w.spawn(U("attack_submarine"), 0, {60, 0, 0}), boat = w.spawn(U("patrol_boat"), 1, {100, 0, 0});
    w.setStance(boat, Stance::HoldGround);
    run(w, 20);
    CHECK(w.get(sub)->hp == float(w.stats(sub)[Stat::Hp]));
    CHECK(!w.get(boat) || w.get(boat)->hp < float(w.stats(boat)[Stat::Hp]));
}
static void currentSpreadsThroughWater() {
    Sea sea;
    World w(db(), cfg(3), &sea);
    UnitId a = w.spawn(U("deepwater"), 1, {30, 0, 0}), b = w.spawn(U("deepwater"), 1, {33, 0, 0});
    still(w, a);
    still(w, b);
    run(w, 1);
    for (int i = 0; i < 5; ++i) w.damageFromWorld(a, 60, Element::Shock);
    CHECK(w.get(b)->hp < float(w.stats(b)[Stat::Hp]));
}
static void flyersFallAndCrash() {
    World w(db(), cfg());
    UnitId heli = w.spawn(U("attack_helicopter"), 1, {0, 0, 40});
    w.orderMove(heli, {150, 0, 0});
    run(w, 2);
    CHECK(w.get(heli)->airborne);
    CHECK(w.get(heli)->motion.x > 20);
    w.clearEvents();
    float x = w.get(heli)->pos.x, hp = w.get(heli)->hp;
    w.applyStatus(heli, S("pinned_gravity"), 10);
    run(w, 6);
    CHECK(count(w, EventType::Falling) == 1);
    CHECK(count(w, EventType::Impact) >= 1);
    CHECK(!w.get(heli) || w.get(heli)->life != Life::Active || w.get(heli)->hp < hp);
    CHECK(w.get(heli)->pos.x > x + 10);  // carried on by its own speed
}
static void wingedCraftNeverHover() {
    World w(db(), cfg());
    UnitId jet = w.spawn(U("fighter_jet"), 0, {-100, 0, 40});
    UnitId t = w.spawn(U("battle_tank"), 1, {50, 0, 0});
    still(w, t);
    run(w, 2);
    float slowest = 1e9f;
    CHECK(w.get(jet)->airborne);
    for (int i = 0; i < 300; ++i) { w.step(); if (w.get(jet) && w.get(jet)->airborne) slowest = std::min(slowest, w.get(jet)->motion.len2d()); }
    CHECK(slowest > 40);
}
static void bodiesGoThroughWalls() {
    Wall wall;
    World w(db(), cfg(), &wall);
    UnitId t = w.spawn(U("bruiser"), 1, {6, 0, 0});
    still(w, t);
    UnitId h = w.spawn(U("long_haul"), 0, {4, 0, 0});
    w.clearEvents();
    run(w, 3);
    (void)h;
    bool flew = false, wrecked = false;
    for (auto& e : w.events()) {
        flew |= e.type == EventType::Knockback && e.target == t;
        wrecked |= e.type == EventType::Structure && e.source == t;
    }
    CHECK(flew);
    CHECK(wrecked);
}
static void machinesNeedPilots() {
    World w(db(), cfg());
    UnitId tank = w.spawn(U("battle_tank"), 1, {0, 0, 0});
    UnitId pilot = w.get(tank)->pilot;
    CHECK(pilot && w.get(pilot)->life == Life::Aboard);
    w.leaveVehicle(pilot);
    w.step();
    CHECK(w.stats(tank)[Stat::Hp] > 0);
    CHECK(w.get(tank)->flags & bit(Flag::NoAct));
    UnitId thief = w.spawn(U("night_ledger"), 0, {4, 0, 0});
    still(w, thief);
    CHECK(w.board(thief, tank));
    CHECK(w.get(tank)->team == 0);
    CHECK(!(w.get(tank)->flags & bit(Flag::NoAct)));
    w.damageFromWorld(tank, 2000, Element::Blunt);
    CHECK(w.get(thief)->life == Life::Active);  // thrown clear
}
static void controlEnds() {
    World w(db(), cfg());
    UnitId t = w.spawn(U("bruiser"), 1, {5, 0, 0}), v = w.spawn(U("the_actuary"), 0, {0, 0, 0});
    still(w, t);
    still(w, v);
    CHECK(w.applyStatus(t, S("dominated"), 2, 0, v));
    CHECK(w.get(t)->team == 0);
    run(w, 3);
    CHECK(w.get(t)->team == 1);
}
static void headlinersGetBackUp() {
    World w(db(), cfg());
    UnitId a = w.spawn(U("halcyon"), 0, {0, 0, 0}), b = w.spawn(U("paper_saint"), 0, {3, 0, 0});
    w.damageFromWorld(a, 5000, Element::Blunt);
    CHECK(w.get(a)->life == Life::Downed);
    run(w, 6);
    (void)b;
    CHECK(w.get(a)->life == Life::Active);
}
static void secondForm() {
    World w(db(), cfg());
    UnitId v = w.spawn(U("mister_lull"), 1, {0, 0, 0});
    still(w, v);
    w.damageFromWorld(v, 5000, Element::Blunt);
    CHECK(w.get(v)->life == Life::Active);
    CHECK(w.get(v)->def == U("lull_unmasked"));
    CHECK(w.get(v)->hp > 400);
    w.damageFromWorld(v, 5000, Element::Blunt);
    CHECK(w.get(v)->life != Life::Active);
}
static void togglesAndBreath() {
    World w(db(), cfg());
    UnitId v = w.spawn(U("cinder_king"), 1, {0, 0, 0});
    still(w, v);
    w.step();
    CHECK(w.orderPower(v, P("cloak_of_flame"), v, {}));
    CHECK(w.hasStatus(v, S("fire_shield")));
    run(w, 3);
    CHECK(w.hasStatus(v, S("fire_shield")));
    CHECK(w.orderPower(v, P("cloak_of_flame"), v, {}));
    CHECK(!w.hasStatus(v, S("fire_shield")));
    // Blowing everything at once leaves you winded, but only for a moment.
    Effect e;
    e.op = Op::Exert;
    e.amount = {150, 0};
    w.runEffects({e}, 0, v, {}, 0);
    run(w, 0.2f);
    CHECK(w.hasStatus(v, S("spent")));
    run(w, 6);
    CHECK(!w.hasStatus(v, S("spent")));
}
static void linkedMindsRaiseTheCeiling() {
    World w(db(), cfg());
    UnitId v = w.spawn(U("the_actuary"), 1, {0, 0, 0});
    still(w, v);
    float lv = w.powerLevel(v, P("mind_spike")), cost = w.powerCost(v, P("mind_spike"));
    for (int i = 0; i < 3; ++i) {
        UnitId a = w.spawn(U("choir_adept"), 1, {3, float(i) * 2, 0});
        still(w, a);
        Effect e;
        e.op = Op::Link;
        w.runEffects({e}, v, a, {}, 0);
    }
    CHECK(w.powerLevel(v, P("mind_spike")) == lv + 2);
    CHECK(w.powerCost(v, P("mind_spike")) < cost);
}
static void hidingWorksFromBehind() {
    World w(db(), cfg());
    UnitId g = w.spawn(U("soldier"), 1, {0, 0, 0}), h = w.spawn(U("night_ledger"), 0, {-15, 0, 0});
    still(w, g);
    still(w, h);
    w.setPosition(g, {0, 0, 0}, 0);  // facing away, +x
    CHECK(w.canSee(g, h));
    CHECK(w.applyStatus(h, S("hiding"), -1));
    CHECK(!w.canSee(g, h));
}
static void engineCanOwnMovementAndShots() {
    World::Config c = cfg();
    c.moveUnits = c.flingBodies = c.flyShots = false;
    World w(db(), c);
    UnitId h = w.spawn(U("cinder_king"), 0, {0, 0, 0}), t = w.spawn(U("slagheap"), 1, {20, 0, 0});
    still(w, h);
    still(w, t);
    w.step();
    w.clearEvents();
    CHECK(w.orderPower(h, P("cinder_lance"), t, {}));
    run(w, 1);
    uint32_t shot = 0;
    for (auto& e : w.events()) if (e.type == EventType::Projectile) shot = e.shot;
    CHECK(shot != 0);
    CHECK(w.get(t)->hp == float(w.stats(t)[Stat::Hp]));
    CHECK(w.get(h)->pos.x == 0);
    w.resolveShot(shot, {20, 0, 1}, t);
    CHECK(count(w, EventType::ProjectileHit) == 1);
    CHECK(w.hasStatus(t, S("burning")));
}
// The contact calls: the engine decides who is touched, the rules what it means.
struct Ring {
    World w;
    UnitId a, t;
    static World::Config own() { World::Config c = cfg(5); c.moveUnits = c.flingBodies = c.flyShots = false; return c; }
    Ring(const char* who, const char* whom) : w(db(), own()), a(w.spawn(U(who), 0, {0, 0, 0})), t(w.spawn(U(whom), 1, {3, 0, 0})) {
        still(w, a);
        still(w, t);
        w.step();
        w.clearEvents();
    }
};
static void canUsePowerSaysNo() {
    Ring r("cinder_king", "slagheap");
    CHECK(r.w.canUsePower(r.a, P("cinder_lance")));
    CHECK(!r.w.canUsePower(r.a, P("mind_spike")));
    CHECK(r.w.payForPower(r.a, P("cinder_lance")) >= 0);
    CHECK(!r.w.canUsePower(r.a, P("cinder_lance")));  // cooling down
    CHECK(r.w.applyStatus(r.a, S("stunned"), 1));
    CHECK(!r.w.canUsePower(r.a, P("sunburst")));
}
static void payForPowerChargesAndDoesNotDeliver() {
    Ring r("cinder_king", "slagheap");
    float before = r.w.get(r.a)->exertion, hp = r.w.get(r.t)->hp;
    CHECK(r.w.payForPower(r.a, P("cinder_lance")) >= 0);
    CHECK(r.w.get(r.a)->exertion > before);
    CHECK(r.w.cooldownLeft(r.a, P("cinder_lance")) > 0);
    CHECK(r.w.payForPower(r.a, P("cinder_lance")) == World::kRefused);
    CHECK(r.w.get(r.t)->hp == hp && r.w.projectiles().empty());
    CHECK(count(r.w, EventType::Structure) == 0);
    CHECK(r.w.payForPower(r.a, P("cloak_of_flame")) >= 0);
    CHECK(r.w.hasStatus(r.a, S("fire_shield")));
    CHECK(!r.w.powerHits(r.a, P("cloak_of_flame"), r.a, {}, 0));
    run(r.w, 3);
    CHECK(r.w.payForPower(r.a, P("cloak_of_flame")) == World::kSwitchedOff);
    CHECK(!r.w.hasStatus(r.a, S("fire_shield")));
}
static void powerHitsOneVictimAwayFromTheBlast() {
    Ring r("cinder_king", "slagheap");
    UnitId by = r.w.spawn(U("thug"), 1, {3, 1, 0});
    float other = r.w.get(by)->hp, full = 0, edge = 0;
    for (int i = 0; i < 30; ++i) {
        for (float scale : {1.0f, 0.3f}) {
            Ring q("cinder_king", "slagheap");
            q.w.damageFromWorld(q.t, float(i), Element::Mind);  // shuffles the dice
            float hp = q.w.get(q.t)->hp;
            q.w.powerHits(q.a, P("sunburst"), q.t, {5, 0, 0}, 2, scale);
            (scale == 1 ? full : edge) += hp - q.w.get(q.t)->hp;
            for (auto& e : q.w.events()) if (e.type == EventType::Knockback) CHECK(e.vel.x < 0);
        }
    }
    CHECK(full > edge && edge > 0);
    r.w.powerHits(r.a, P("sunburst"), r.t, {5, 0, 0}, 2);
    CHECK(r.w.get(by)->hp == other);
    CHECK(!r.w.powerHits(r.a, P("sunburst"), r.a, {}, 2));
}
static void powerLandsOnceWithoutBreakingWalls() {
    Ring r("cinder_king", "slagheap");
    r.w.addField(db().fields.find("oil_slick"), {10, 0, 0}, 4, 20);
    r.w.powerLands(r.a, P("sunburst"), {10, 0, 0}, 0);
    bool flames = false;
    for (auto& f : r.w.fields()) flames |= f.def == db().fields.find("flames");
    CHECK(flames);
    CHECK(count(r.w, EventType::Hit) == 0);
}
static void weaponHitsOneContact() {
    DefId fist = db().weapons.find("giant_fists"), rifle = db().weapons.find("rifle");
    int landed = 0, sneaky = 0, open = 0, shots = 0;
    for (int i = 0; i < 60; ++i) {
        Ring r("slagheap", "riot_cop");
        for (int k = 0; k < i; ++k) r.w.damageFromWorld(r.a, 1, Element::Mind);
        r.w.clearEvents();
        float tired = r.w.get(r.a)->exertion;
        landed += r.w.weaponHits(r.a, fist, r.t, {6, 0, 0}, 1, false);
        CHECK(r.w.get(r.a)->exertion >= tired);
        for (auto& e : r.w.events()) {
            CHECK(e.type != EventType::Structure && e.type != EventType::Shot);
            if (e.type == EventType::Knockback) CHECK(e.vel.x < 0);
        }
        for (bool ambush : {false, true}) {
            Ring q("slagheap", "night_ledger");
            for (int k = 0; k < i; ++k) q.w.damageFromWorld(q.a, 1, Element::Mind);
            (ambush ? sneaky : open) += q.w.weaponHits(q.a, fist, q.t, {0, 0, 0}, 1, ambush);
        }
        Ring s("soldier", "thug");
        for (int k = 0; k < i; ++k) s.w.damageFromWorld(s.a, 0.1f, Element::Mind);
        shots += s.w.weaponHits(s.a, rifle, s.t, {0, 0, 0});
        CHECK(s.w.projectiles().empty());
    }
    CHECK(landed > 30 && landed <= 60);
    CHECK(sneaky > open + 5);
    CHECK(shots > 35 && shots < 60);
}
static void weaponLandsLeavesFire() {
    Ring r("soldier_rocket", "thug");
    for (int i = 0; i < 40; ++i) r.w.weaponLands(r.a, db().weapons.find("rocket_launcher"), {20, 0, 0});
    CHECK(!r.w.fields().empty());
}
static void buildsAreAudited() {
    Build b;
    b.name = "Test";
    b.budget = 30;
    PowerPick p;
    p.power = P("nova_heart");
    b.powers.push_back(p);
    Ledger l = audit(db(), b);
    CHECK(!l.ok());
    CHECK(compile(db(), b) == kNone);
    b.sources[int(Source::Blaze)] = 5;
    b.budget = 200;
    b.powers[0].nickname = "Last Word";
    b.powers[0].element = Element::Cosmic;
    b.powers[0].force = 2;
    l = audit(db(), b);
    for (auto& s : l.problems) std::printf("  %s\n", s.c_str());
    CHECK(l.ok());
    DefId d = compile(db(), b);
    CHECK(d != kNone);
    if (d == kNone) return;
    auto& made = db().powers[db().units[d].powers[0]];
    CHECK(made.name == "Last Word" && made.effects[0].element == Element::Cosmic && made.effects[0].amount.base > 80);
    Build back;
    CHECK(load(db(), save(db(), b), back));
    CHECK(save(db(), back) == save(db(), b));
    std::string err;
    CHECK(!load(db(), "nonsense", back, &err) && !err.empty());
}
static void randomCharactersAreLegalAndFight() {
    for (uint64_t s = 1; s <= 150; ++s) {
        Build b = randomBuild(db(), s, 80 + int(s % 8) * 25, s % 2);
        CHECK(audit(db(), b).ok());
        CHECK(!b.powers.empty());
        CHECK(compile(db(), b) != kNone);
    }
}
// Throw everything at everything. Mostly useful under -fsanitize=address,undefined.
static void everythingFightsEverything() {
    Sea sea;
    for (uint64_t seed = 1; seed <= 12; ++seed) {
        World w(db(), cfg(seed), seed % 3 == 0 ? &sea : nullptr);
        Rng r(seed);
        for (int i = 0; i < 140; ++i) w.spawn(DefId(r.below(int(db().units.size()))), r.below(3), {float(r.below(120) - 60), float(r.below(120) - 60), 0});
        Climate c;
        c.heat = r.below(7) - 3;
        c.flux = r.below(7) - 3;
        w.setClimate(c);
        for (int i = 0; i < 1500; ++i) {
            w.step();
            if (i % 50 == 0) {  // wild orders
                auto& us = w.units();
                const Unit &a = us[size_t(r.below(int(us.size())))], &b = us[size_t(r.below(int(us.size())))];
                auto& ps = w.powersOf(a.id);
                if (!ps.empty()) w.orderPower(a.id, ps[size_t(r.below(int(ps.size())))], b.id, b.pos, r.below(3));
                w.hurlObject(a.id, b.id, b.pos, 0.5f);
                if (r.below(4) == 0) w.board(a.id, b.id);
                if (r.below(20) == 0) w.remove(b.id);
            }
            if (i % 100 == 0) w.clearEvents();
        }
        for (auto& u : w.units()) if (!(std::fabs(u.pos.z) < 5000) || !(std::fabs(u.pos.x) < 1000) || u.hp != u.hp) std::printf("  %s life %d pos %f %f %f hp %f\n", db().units[u.def].id.c_str(), int(u.life), double(u.pos.x), double(u.pos.y), double(u.pos.z), double(u.hp));
        for (auto& u : w.units()) CHECK(u.pos.x == u.pos.x && u.hp == u.hp && std::fabs(u.pos.x) < 1000 && std::fabs(u.pos.z) < 5000);
    }
}
static void everyPowerDescribesItself() {
    for (auto& p : db().powers.items) {
        std::string s = describe(db(), p);
        CHECK(s.size() > 30);
        CHECK(!p.name.empty());
    }
    for (auto& t : db().traits.items) CHECK(!describeKit(db(), t).empty());
}

int main() {
    struct { const char* name; void (*fn)(); } all[] = {
#define T(f) {#f, f}
        T(badDataIsExplained), T(swingIsOpenEnded), T(sameSeedSameBattle), T(thugsDropHeroesDuel), T(scaleDecidesWhatYouCanReach), T(growingIsReal),
        T(instantPowersLandInTheOrder), T(elementsReact), T(waterHasItsOwnRules), T(currentSpreadsThroughWater), T(flyersFallAndCrash), T(wingedCraftNeverHover),
        T(bodiesGoThroughWalls), T(machinesNeedPilots), T(controlEnds), T(headlinersGetBackUp), T(secondForm), T(togglesAndBreath), T(linkedMindsRaiseTheCeiling),
        T(hidingWorksFromBehind), T(engineCanOwnMovementAndShots), T(canUsePowerSaysNo), T(payForPowerChargesAndDoesNotDeliver), T(powerHitsOneVictimAwayFromTheBlast),
        T(powerLandsOnceWithoutBreakingWalls), T(weaponHitsOneContact), T(weaponLandsLeavesFire), T(buildsAreAudited), T(randomCharactersAreLegalAndFight), T(everyPowerDescribesItself), T(everythingFightsEverything),
#undef T
    };
    for (auto& t : all) {
        int before = failures;
        t.fn();
        std::printf("%s %s\n", failures == before ? "ok  " : "FAIL", t.name);
    }
    std::printf(failures ? "%d checks failed\n" : "all passed\n", failures);
    return failures != 0;
}
