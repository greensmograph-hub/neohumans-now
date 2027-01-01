// Turns data into sentences, so tooltips can never drift from the rules.
#include <cstdio>

#include "combat/data.h"

namespace nh::combat {
namespace {
std::string num(float f) {
    char b[32];
    std::snprintf(b, sizeof b, f == int(f) ? "%.0f" : "%.1f", double(f));
    return b;
}
std::string flagList(Flags f) {
    std::string s;
    for (int i = 0; i < int(Flag::Count); ++i)
        if (f & bit(Flag(i))) { if (!s.empty()) s += " or "; s += name(Flag(i)); }
    for (char& c : s) if (c == '_') c = ' ';
    return s;
}
std::string nameOf(const std::string& n, const std::string& id) { return n.empty() ? id : n; }
}  // namespace

std::string describe(const Database& db, const Effect& e, float L) {
    std::string a = num(e.amount.at(L)), s;
    switch (e.op) {
    case Op::Damage: s = a + " " + name(e.element) + " damage"; break;
    case Op::Drain: s = a + " " + name(e.element) + " damage, healing the user"; break;
    case Op::Heal: s = "heals " + a; break;
    case Op::Repair: s = "repairs " + a; break;
    case Op::Refresh: s = "removes " + a + " exertion"; break;
    case Op::Exert: s = "adds " + a + " exertion"; break;
    case Op::Charge: s = "gives " + a + " surge charge"; break;
    case Op::ApplyStatus: s = nameOf(db.statuses[e.ref].name, db.statuses[e.ref].id); break;
    case Op::Cleanse: s = "clears harmful effects"; break;
    case Op::Strip: s = "strips protective effects"; break;
    case Op::Knock: s = "knocks back (force " + a + ")"; break;
    case Op::Launch: s = "launches upward (force " + a + ")"; break;
    case Op::Pull: s = "pulls in (force " + a + ")"; break;
    case Op::Throw: s = "hurls the target (force " + a + ")"; break;
    case Op::Blink: s = "teleports the user there"; break;
    case Op::Summon: s = "calls " + a + " " + nameOf(db.units[e.ref].name, db.units[e.ref].id); break;
    case Op::Raise: s = "raises up to " + a + " fallen as " + nameOf(db.units[e.ref].name, db.units[e.ref].id); break;
    case Op::MakeField: s = "leaves " + nameOf(db.fields[e.ref].name, db.fields[e.ref].id); break;
    case Op::Fear: s = "forces a nerve check (fear " + a + ")"; break;
    case Op::Frighten: s = "lowers resolve by " + a; break;
    case Op::Rally: s = "raises resolve by " + a + " and rallies the routed"; break;
    case Op::Transform: s = "transforms into " + nameOf(db.units[e.ref].name, db.units[e.ref].id); break;
    case Op::Revive: s = "gets the fallen back up at " + a + "% health"; break;
    case Op::Structure: s = "hits buildings with force " + a; break;
    case Op::Injure: s = "inflicts " + (e.ref == kNone ? std::string("a lasting injury") : db.statuses[e.ref].name); break;
    case Op::BeginScene: s = "changes the whole battlefield: " + nameOf(db.scenes[e.ref].name, db.scenes[e.ref].id); break;
    case Op::CastPower: s = "sets off " + nameOf(db.powers[e.ref].name, db.powers[e.ref].id); break;
    case Op::Link: s = "links powers with the target"; break;
    case Op::Interrupt: s = "interrupts"; break;
    case Op::Mirror: s = "creates " + a + " afterimages"; break;
    default: break;
    }
    if (e.armour == Armour::Half && (e.op == Op::Damage || e.op == Op::Drain)) s += " (halves armour)";
    if (e.armour == Armour::Ignore && (e.op == Op::Damage || e.op == Op::Drain)) s += " (ignores armour)";
    if (e.seconds.at(L) > 0) s += " for " + num(e.seconds.at(L)) + "s";
    if (e.area && e.radius.at(L) > 0) s += " within " + num(e.radius.at(L)) + "m";
    if (e.chance < 100) s += ", " + std::to_string(int(e.chance)) + "% chance";
    if (e.save != Save::None) {
        static const char* sv[] = {"", "Willpower", "Evasion", "Might", "Resolve"};
        s += std::string(", ") + sv[int(e.save)] + (e.half ? " halves" : " resists");
    }
    if (e.onSelf) s += " (self)";
    if (e.only) s += ", only against " + flagList(e.only);
    if (e.without) s += ", not against " + flagList(e.without);
    return s;
}

std::string describe(const Database& db, const PowerDef& p, float L) {
    static const char* how[] = {"Affects the user", "Touch", "Melee strike", "Bolt", "Beam", "Cone", "Area blast", "Chain", "Burst around the user", "Barrage", "Charge", "Whole battlefield"};
    std::string s = p.text.empty() ? "" : p.text + "\n";
    s += how[int(p.delivery)];
    if (p.delivery != Delivery::Self && p.delivery != Delivery::Nova && p.delivery != Delivery::Battlefield) s += ", range " + num(p.range.at(L)) + "m";
    if (p.radius.at(L) > 0) s += ", radius " + num(p.radius.at(L)) + "m";
    if (p.count.at(L) > 1) s += ", x" + std::to_string(int(p.count.at(L)));
    s += ". Exertion " + num(p.exertion / (1 + (L > 0 ? L : 0)));
    if (p.sustain > 0) s += ", then " + num(p.sustain) + " a round while on";
    s += ", ready every " + num(p.cooldown) + "s.";
    if (!p.needs.empty()) {
        s += " Needs";
        for (auto& n : p.needs) s += std::string(" ") + name(n.first) + " " + std::to_string(n.second);
        s += ".";
    }
    for (auto& e : p.effects) s += "\n- " + describe(db, e, L);
    return s;
}

std::string describe(const Database& db, const WeaponDef& w) {
    std::string s = num(float(w.damage)) + " " + name(w.element) + (w.mightScale > 0 ? " damage plus Might" : " damage");
    if (w.shots > 1) s += " x" + std::to_string(w.shots);
    if (w.armour != Armour::Full) s += w.armour == Armour::Half ? ", halves armour" : ", ignores armour";
    s += w.range > 0 ? ", range " + num(w.range) + "m" : ", reach " + num(w.reach) + "m";
    if (w.minRange > 0) s += " (not under " + num(w.minRange) + "m)";
    if (w.blast > 0) s += ", blast " + num(w.blast) + "m";
    s += ", every " + num(w.rate) + "s.";
    if (w.magazine) s += " " + std::to_string(w.magazine) + " rounds, " + num(w.reload) + "s to reload.";
    if (w.lock > 0) s += " Locks on in " + num(w.lock) + "s.";
    if (w.homing > 0) s += " Guided.";
    if (w.topAttack) s += " Strikes the thinnest armour.";
    if (w.falloff > 0) s += " Fades with distance.";
    if (w.suppress >= 15) s += " Pins people down.";
    if (w.pierce) s += " Goes through people.";
    if (w.bounces) s += " Ricochets " + std::to_string(w.bounces) + (w.bounces > 1 ? " times." : " time.");
    if (w.returns) s += " Comes back.";
    if (w.quiet) s += " Silent.";
    if (w.indirect) s += " Fires over walls.";
    if (w.intercepts) s += " Shoots down rockets and missiles.";
    if (w.underwater) s += " Works under water.";
    if (!w.antiAir && w.range > 0) s += " Cannot hit flyers.";
    if (!w.antiGround) s += " Only hits flyers.";
    for (auto& e : w.effects) s += "\n- " + describe(db, e);
    return s;
}

std::string describeKit(const Database& db, const Kit& k) {
    static const char* when[] = {"On hitting", "When struck", "When hurt", "On a takedown", "When downed", "When an ally falls", "Each round", "On arrival", "At low health", "On using a power", "On dodging", "When it ends", "On landing", "On shooting someone"};
    std::string s = k.text;
    for (auto& m : k.mods) s += std::string("\n- ") + label(m.first) + (m.second >= 0 ? " +" : " ") + std::to_string(m.second);
    if (k.grants) s += "\n- " + flagList(k.grants);
    for (auto& t : k.triggers) s += std::string("\n- ") + when[int(t.when)] + ": " + describe(db, t.effect);
    for (auto& a : k.auras) s += "\n- Aura " + num(a.radius) + "m: " + describe(db, a.effect);
    for (DefId p : k.powers) s += "\n- Power: " + db.powers[p].name;
    return s;
}
}  // namespace nh::combat
