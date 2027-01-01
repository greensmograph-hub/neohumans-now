// Character creator rules: pricing, legality, compiling, random characters and
// saving. No UI here; a UI edits a Build and shows the Ledger.
#include "combat/hero.h"

#include <algorithm>
#include <cstdlib>
#include <sstream>

namespace nh::combat {
namespace {
struct StatPrice { Stat stat; int baseline; int perPoint10; int min, max; };  // price is in tenths of a point
const StatPrice kPrices[] = {
    {Stat::Hp, 230, 2, -100, 127},       {Stat::Might, 15, 15, -5, 40},     {Stat::Fight, 14, 25, -4, 14},
    {Stat::Evade, 13, 25, -6, 14},     {Stat::Armor, 2, 15, -2, 25},      {Stat::HeadArmor, 1, 5, -1, 25},
    {Stat::Hide, 3, 20, -3, 25},       {Stat::Resolve, 15, 8, -6, 15},    {Stat::Will, 13, 15, -5, 14},
    {Stat::Aim, 12, 18, -4, 14},       {Stat::Speed, 70, 2, -30, 127},    {Stat::Recover, 2, 25, -2, 12},
    {Stat::Perceive, 12, 6, -6, 15},   {Stat::Stealth, 10, 6, -6, 15},    {Stat::Lead, 10, 6, -10, 30},
};
const StatPrice* priceOf(Stat s) {
    for (auto& p : kPrices) if (p.stat == s) return &p;
    return nullptr;
}
std::string title(const char* s) {
    std::string r = s;
    if (!r.empty()) r[0] = char(std::toupper(r[0]));
    return r;
}
}  // namespace

int statCost(Stat s, int n) {
    const StatPrice* p = priceOf(s);
    if (!p || !n) return 0;
    if (n < 0) return -((-n * p->perPoint10) / 20);  // weaknesses pay back half
    // The last third of the range costs half as much again: peaks are dear.
    int soft = p->max * 2 / 3, over = std::max(0, n - soft);
    return (n * p->perPoint10 + over * p->perPoint10 / 2 + 9) / 10;
}
int sourceCost(int level) { return level <= 0 ? 0 : 3 * level + level * (level - 1) / 2; }  // 3, 7, 12, 18, 25...

int pickCost(const Database& db, const PowerPick& k) {
    if (k.power >= db.powers.size()) return 0;
    int base = db.powerCost(db.powers[k.power]);
    int c = base + k.force * 3 + k.reach + k.spread * 2 + k.ease * 2 + k.tempo * 2 + k.impact * 2;
    if (k.element != Element::Count) c += 1;
    if (k.rider != kNone) c += 4;
    return std::max(1, c);
}

PowerDef tweaked(const Database& db, const PowerPick& k) {
    PowerDef p = db.powers[k.power];
    if (!k.nickname.empty()) p.name = k.nickname;
    auto scale = [](Scaled& s, float f) { s.base *= f; s.per *= f; };
    float force = 1 + 0.2f * k.force, reach = 1 + 0.25f * k.reach, spread = 1 + 0.25f * k.spread;
    scale(p.range, reach);
    scale(p.radius, spread);
    if (p.delivery == Delivery::Cone) p.arc *= spread;
    p.exertion *= std::max(0.3f, 1 - 0.15f * k.ease);
    p.cooldown *= std::max(0.3f, 1 - 0.15f * k.tempo);
    int hit = -1;
    for (size_t i = 0; i < p.effects.size(); ++i) {
        Effect& e = p.effects[i];
        if (e.op == Op::Damage || e.op == Op::Drain || e.op == Op::Heal || e.op == Op::Repair || e.op == Op::Structure) scale(e.amount, force);
        if (e.op == Op::Damage || e.op == Op::Drain) {
            if (hit < 0) hit = int(i);
            if (k.element != Element::Count) e.element = k.element;
        }
    }
    if (k.element != Element::Count && hit >= 0) p.element = k.element;
    Effect x;
    x.save = Save::None;
    if (k.impact > 0) {
        x.op = Op::Knock;
        x.amount = {4.0f + 4.0f * k.impact, 0};
        p.effects.push_back(x);
    }
    if (k.rider != kNone) {
        x = Effect{};
        x.op = Op::ApplyStatus;
        x.ref = k.rider;
        x.chance = 35;
        x.seconds = {3, 0};
        x.save = Save::Will;
        p.effects.push_back(x);
    }
    return p;
}

Ledger audit(const Database& db, const Build& b) {
    Ledger l;
    l.budget = b.budget;
    auto bad = [&](const std::string& s) { l.problems.push_back(s); };
    if (b.name.empty()) bad("Give the character a name.");
    DefId body = db.bodies.find(b.body);
    if (body == kNone) bad("Pick a body type.");
    if (b.size < -2 || b.size > 7) bad("A playable character can be size -2 (insect) to 7 (giant).");
    l.spent += std::abs(b.size - 3) * 6;
    for (int i = 0; i < kStatCount; ++i) {
        if (!b.stats[i]) continue;
        Stat s = Stat(i);
        const StatPrice* p = priceOf(s);
        if (!p) { bad(std::string(label(s)) + " cannot be bought directly; look for a trait."); continue; }
        if (b.stats[i] < p->min || b.stats[i] > p->max) bad(std::string(label(s)) + " can change by " + std::to_string(p->min) + " to +" + std::to_string(p->max) + ".");
        l.spent += statCost(s, b.stats[i]);
    }
    int src[int(Source::Count)] = {};
    for (int i = 0; i < int(Source::Count); ++i) {
        src[i] = b.sources[i];
        if (src[i] < 0 || src[i] > 8) bad(title(name(Source(i))) + " must be 0 to 8.");
        l.spent += sourceCost(src[i]);
    }
    Flags flags = body != kNone ? bit(b.villain ? Flag::Villain : Flag::Hero) : 0;
    int flaws = 0;
    for (size_t i = 0; i < b.traits.size(); ++i) {
        DefId t = b.traits[i];
        if (t >= db.traits.size()) { bad("Unknown trait."); continue; }
        auto& d = db.traits[t];
        flags |= d.grants;
        if (d.cost < 0) flaws -= d.cost;
        l.spent += d.cost;
        if (std::count(b.traits.begin(), b.traits.end(), t) > 1 && std::find(b.traits.begin(), b.traits.end(), t) == b.traits.begin() + long(i)) bad(d.name + " is picked twice.");
        for (size_t j = i + 1; j < b.traits.size(); ++j)
            if (b.traits[j] < db.traits.size()) {
                auto& o = db.traits[b.traits[j]];
                if (std::count(d.excludes.begin(), d.excludes.end(), b.traits[j]) || std::count(o.excludes.begin(), o.excludes.end(), t)) bad(d.name + " and " + o.name + " do not go together.");
            }
        for (auto& n : d.needs) if (src[int(n.first)] < n.second) bad(d.name + " needs " + title(name(n.first)) + " " + std::to_string(n.second) + ".");
        for (auto& m : d.mods) if (int(m.first) >= int(Stat::SourceFirst)) src[int(m.first) - int(Stat::SourceFirst)] += m.second;
    }
    if (flaws > 30) bad("Flaws can pay back 30 points at most.");
    int used[5] = {}, hands = 0;
    for (DefId g : b.gear) {
        if (g >= db.gear.size()) { bad("Unknown gear."); continue; }
        auto& d = db.gear[g];
        l.spent += d.cost;
        flags |= d.grants;
        if (d.slot == Slot::Hand) hands += d.weapon != kNone ? std::max(1, db.weapons[d.weapon].hands) : 1;
        else ++used[int(d.slot)];
        for (auto& m : d.mods) if (int(m.first) >= int(Stat::SourceFirst)) src[int(m.first) - int(Stat::SourceFirst)] += m.second;
    }
    if (body != kNone) {
        static const char* sn[] = {"hand", "head", "body", "back", "trinket"};
        auto& bd = db.bodies[body];
        if (hands > bd.slots[0]) bad("Not enough hands for that gear.");
        for (int i = 1; i < 5; ++i) if (used[i] > bd.slots[i]) bad(std::string("Too much gear in the ") + sn[i] + " slot.");
    }
    if (b.powers.size() > 12) bad("A character can have 12 powers at most.");
    for (size_t i = 0; i < b.powers.size(); ++i) {
        auto& k = b.powers[i];
        if (k.power >= db.powers.size()) { bad("Unknown power."); continue; }
        auto& p = db.powers[k.power];
        l.spent += pickCost(db, k);
        for (auto& n : p.needs) if (src[int(n.first)] < n.second) bad(p.name + " needs " + title(name(n.first)) + " " + std::to_string(n.second) + ".");
        if (p.needFlags && !(flags & p.needFlags)) bad(p.name + " does not suit this character.");
        for (int v : {int(k.force), int(k.reach), int(k.spread), int(k.ease), int(k.tempo)}) if (v < -2 || v > 3) { bad(p.name + ": each tweak goes from -2 to +3."); break; }
        if (k.impact < 0 || k.impact > 3) bad(p.name + ": impact goes from 0 to +3.");
        if (k.rider != kNone && (k.rider >= db.statuses.size() || db.statuses[k.rider].boon || db.statuses[k.rider].injury || (db.statuses[k.rider].grants & (bit(Flag::Charmed) | bit(Flag::Helpless))))) bad(p.name + ": that added effect is too strong to attach.");
        for (size_t j = i + 1; j < b.powers.size(); ++j) if (b.powers[j].power == k.power) bad(p.name + " is picked twice.");
    }
    if (l.spent > l.budget) bad("Over budget by " + std::to_string(l.spent - l.budget) + " points.");
    return l;
}

DefId compile(Database& db, const Build& b) {
    if (!audit(db, b).ok()) return kNone;
    UnitDef u;
    u.id = b.id.empty() ? "custom_" + std::to_string(db.units.size()) : b.id;
    while (db.units.find(u.id) != kNone) u.id += "_";
    u.name = b.name;
    u.title = b.alias;
    u.lore = b.lore;
    u.model = b.look.costume;
    u.body = db.bodies.find(b.body);
    u.flags = bit(b.villain ? Flag::Villain : Flag::Hero);
    for (auto& p : kPrices) u.base.set(p.stat, p.baseline + b.stats[int(p.stat)]);
    u.base.set(Stat::HeadArmor, std::max(u.base[Stat::HeadArmor], u.base[Stat::Armor] - 2));
    int grow = b.size - 3;
    u.base.set(Stat::Size, b.size);
    if (grow) {
        u.base.add(Stat::Might, grow * 4);
        u.base.add(Stat::Hide, grow * 2);
        u.base.add(Stat::Evade, -grow);
        u.base.add(Stat::Stealth, -grow * 3);
        u.base.set(Stat::Hp, std::max(20, u.base[Stat::Hp] * (100 + std::max(-60, grow * 30)) / 100));
    }
    u.base.set(Stat::FlySpeed, u.base[Stat::Speed] * 3);
    u.base.set(Stat::SwimSpeed, 30);
    u.base.set(Stat::ChargesMax, 3);
    for (int i = 0; i < int(Source::Count); ++i) u.base.set(sourceStat(Source(i)), b.sources[i]);
    u.height = b.look.heightMetres * bodyScale(b.size);
    u.radius = (0.3f + 0.25f * b.look.bulk) * bodyScale(b.size);
    u.sight = 60;
    u.traits = b.traits;
    u.gear = b.gear;
    DefId fists = db.weapons.find(b.size >= 5 ? "giant_fists" : "hero_fists");
    if (fists != kNone) u.weapons.push_back(fists);
    for (auto& k : b.powers) {
        bool plain = k.nickname.empty() && k.element == Element::Count && k.rider == kNone && !k.force && !k.reach && !k.spread && !k.ease && !k.tempo && !k.impact;
        if (plain) { u.powers.push_back(k.power); continue; }
        PowerDef p = tweaked(db, k);
        p.id = u.id + "." + db.powers[k.power].id;
        u.powers.push_back(db.powers.add(p));
    }
    DefId help = db.powers.find("help_up");
    if (help != kNone) u.powers.push_back(help);
    u.value = std::max(20, b.budget);
    return db.addUnit(std::move(u));
}

// ---------------------------------------------------------------- random characters
Build randomBuild(const Database& db, uint64_t seed, int budget, bool villain) {
    Rng r(seed ^ 0xC0B17ull);
    Build b;
    b.budget = budget;
    b.villain = villain;
    auto word = [&](const char* list, const char* fallback) -> std::string {
        auto it = db.wordLists.find(list);
        return it == db.wordLists.end() || it->second.empty() ? fallback : it->second[size_t(r.below(int(it->second.size())))];
    };
    enum Role { Bruiser, Blaster, Trickster, Guardian, Speedster, RoleCount };
    Role role = Role(r.below(RoleCount));
    int main = r.below(int(Source::Count)), side = r.below(int(Source::Count));
    std::string theme = name(Source(main));
    b.name = word((theme + "_names").c_str(), "Nova") + " " + word(villain ? "villain_titles" : "hero_titles", villain ? "Tyrant" : "Guardian");
    b.alias = word("first_names", "Alex") + " " + word("last_names", "Stone");
    b.origin = word("origins", "accident");
    b.lore = b.alias + ". " + word(villain ? "villain_hooks" : "hero_hooks", "Still learning what these powers are for.");
    b.id = "rnd_" + std::to_string(seed) + (villain ? "v" : "h");
    b.size = r.below(12) == 0 ? 4 + r.below(3) : r.below(20) == 0 ? 0 : 3;
    // Spends only what keeps the build legal, so the result always compiles.
    auto tryDo = [&](auto change) {
        Build was = b;
        change();
        if (audit(db, b).ok()) return true;
        b = was;
        return false;
    };
    int level = std::clamp(budget / 30, 1, 6);
    for (int i = 0; i < level; ++i) tryDo([&] { ++b.sources[main]; });
    if (side != main) for (int i = 0; i < level / 2; ++i) tryDo([&] { ++b.sources[side]; });
    static const std::vector<std::pair<Stat, int>> plan[RoleCount] = {
        {{Stat::Might, 6}, {Stat::Hp, 20}, {Stat::Hide, 3}, {Stat::Fight, 2}},
        {{Stat::Aim, 3}, {Stat::Recover, 2}, {Stat::Evade, 2}},
        {{Stat::Will, 2}, {Stat::Evade, 2}, {Stat::Stealth, 3}, {Stat::Recover, 1}},
        {{Stat::Armor, 4}, {Stat::Hp, 15}, {Stat::Resolve, 3}, {Stat::Lead, 5}},
        {{Stat::Speed, 40}, {Stat::Evade, 3}, {Stat::Fight, 2}},
    };
    auto addPower = [&] {
        for (int tries = 0; tries < 60; ++tries) {
            DefId p = DefId(r.below(int(db.powers.size())));
            auto& d = db.powers[p];
            if (d.needs.empty() || d.needs[0].first != Source(main)) { if (d.needs.empty() || d.needs[0].first != Source(side)) continue; }
            if (d.id.find('.') != std::string::npos || d.ai == AiUse::Never) continue;
            bool melee = d.delivery == Delivery::Strike || d.delivery == Delivery::Charge || d.delivery == Delivery::Touch;
            if (role == Blaster && melee) continue;
            if (b.powers.empty() && d.ai != AiUse::Attack) continue;
            if (tryDo([&] {
                    PowerPick k;
                    k.power = p;
                    if (r.below(3) == 0) k.force = 1;
                    if (r.below(4) == 0) k.spread = 1;
                    if (r.below(4) == 0) k.tempo = 1;
                    if (role == Bruiser && d.ai == AiUse::Attack && r.below(2)) k.impact = 1;
                    b.powers.push_back(k);
                })) return;
        }
    };
    addPower();
    if (b.powers.empty())  // nothing came up by luck: take the first attack that fits
        for (size_t p = 0; p < db.powers.size() && b.powers.empty(); ++p)
            if (db.powers[DefId(p)].ai == AiUse::Attack && db.powers[DefId(p)].id.find('.') == std::string::npos)
                tryDo([&] { PowerPick k; k.power = DefId(p); b.powers.push_back(k); });
    addPower();
    for (int pass = 0; pass < 40; ++pass) {
        int what = r.below(10);
        if (what < 5) {
            auto& s = plan[role][size_t(r.below(int(plan[role].size())))];
            tryDo([&] { b.stats[int(s.first)] = int8_t(std::min(120, b.stats[int(s.first)] + s.second)); });
        } else if (what < 7 && b.powers.size() < 8) addPower();
        else if (what < 9 && b.traits.size() < 5 && db.traits.size()) {
            DefId t = DefId(r.below(int(db.traits.size())));
            if (db.traits[t].cost != 0 && !db.traits[t].only) tryDo([&] { b.traits.push_back(t); });
        } else if (b.gear.size() < 2 && db.gear.size()) {
            DefId g = DefId(r.below(int(db.gear.size())));
            if (db.gear[g].cost > 0) tryDo([&] { b.gear.push_back(g); });
        }
    }
    static const uint32_t glow[] = {0xFF6A20, 0xA0D0FF, 0x2080C0, 0x907050, 0x8040FF, 0x60FF90, 0x40A030, 0xE060E0, 0xB01020, 0xFFE080, 0x50D0D0, 0xFF80C0};
    Look& k = b.look;
    k.heightMetres = 1.55f + r.unit() * 0.5f;
    k.bulk = role == Bruiser ? 0.8f : r.unit() * 0.6f;
    k.muscle = role == Bruiser || role == Guardian ? 0.9f : 0.4f + r.unit() * 0.4f;
    k.masculine = r.unit();
    k.age = 0.2f + r.unit() * 0.5f;
    k.glow = glow[main];
    k.primary = villain ? (r.next() & 0x5F5F5F) : (r.next() | 0x404040) & 0xFFFFFF;
    k.secondary = r.next() & 0xFFFFFF;
    k.trim = glow[side];
    static const uint32_t skins[] = {0xF3D6C0, 0xE0B595, 0xC58C6B, 0xA86E4B, 0x7D4E32, 0x54321F, 0x3A2216, 0x8FA3B8};
    static const uint32_t hairs[] = {0x15100D, 0x30201A, 0x5A3A22, 0x9A6B35, 0xD8B878, 0x8A3018, 0xB8B8B8, 0x3060A0};
    k.skin = skins[r.below(r.below(10) ? 7 : 8)];
    k.hair = hairs[r.below(8)];
    k.costume = word("costumes", "tights");
    k.mask = word("masks", "domino");
    k.cape = word("capes", "none");
    k.hairStyle = word("hair", "short");
    k.emblem = theme;
    k.aura = theme;
    return b;
}

// ---------------------------------------------------------------- save and load
std::string save(const Database& db, const Build& b) {
    std::ostringstream o;
    auto hex = [](uint32_t c) { std::ostringstream h; h << std::hex << c; return h.str(); };
    o << "hero 1\nid=" << b.id << "\nname=" << b.name << "\nalias=" << b.alias << "\norigin=" << b.origin << "\nlore=" << b.lore << "\nbody=" << b.body
      << "\nvillain=" << b.villain << "\nbudget=" << b.budget << "\nsize=" << b.size << "\n";
    for (int i = 0; i < kStatCount; ++i) if (b.stats[i]) o << "stat=" << name(Stat(i)) << " " << int(b.stats[i]) << "\n";
    for (int i = 0; i < int(Source::Count); ++i) if (b.sources[i]) o << "source=" << name(Source(i)) << " " << int(b.sources[i]) << "\n";
    for (DefId t : b.traits) o << "trait=" << db.traits[t].id << "\n";
    for (DefId g : b.gear) o << "gear=" << db.gear[g].id << "\n";
    for (auto& k : b.powers)
        o << "power=" << db.powers[k.power].id << " " << (k.element == Element::Count ? "-" : name(k.element)) << " " << int(k.force) << " " << int(k.reach) << " " << int(k.spread) << " "
          << int(k.ease) << " " << int(k.tempo) << " " << int(k.impact) << " " << (k.rider == kNone ? "-" : db.statuses[k.rider].id) << " " << k.nickname << "\n";
    const Look& l = b.look;
    o << "shape=" << l.heightMetres << " " << l.bulk << " " << l.muscle << " " << l.age << " " << l.curves << " " << l.masculine << "\n";
    o << "colors=" << hex(l.skin) << " " << hex(l.hair) << " " << hex(l.eyes) << " " << hex(l.primary) << " " << hex(l.secondary) << " " << hex(l.trim) << " " << hex(l.glow) << "\n";
    o << "costume=" << l.costume << "\nmask=" << l.mask << "\ncape=" << l.cape << "\nhair=" << l.hairStyle << "\nemblem=" << l.emblem << "\naura=" << l.aura << "\n";
    return o.str();
}
bool load(const Database& db, const std::string& text, Build& b, std::string* error) {
    std::istringstream in(text);
    std::string line;
    auto fail = [&](const std::string& m) { if (error) *error = m; return false; };
    if (!std::getline(in, line) || line.rfind("hero 1", 0) != 0) return fail("This is not a saved character.");
    b = Build{};
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq), v = line.substr(eq + 1), w;
        std::istringstream s(v);
        int n = 0;
        if (k == "id") b.id = v;
        else if (k == "name") b.name = v;
        else if (k == "alias") b.alias = v;
        else if (k == "origin") b.origin = v;
        else if (k == "lore") b.lore = v;
        else if (k == "body") b.body = v;
        else if (k == "villain") b.villain = v == "1";
        else if (k == "budget") b.budget = std::atoi(v.c_str());
        else if (k == "size") b.size = std::atoi(v.c_str());
        else if (k == "stat") {
            s >> w >> n;
            for (int i = 0; i < kStatCount; ++i) if (w == name(Stat(i))) b.stats[i] = int8_t(std::clamp(n, -127, 127));
        } else if (k == "source") {
            s >> w >> n;
            for (int i = 0; i < int(Source::Count); ++i) if (w == name(Source(i))) b.sources[i] = int8_t(std::clamp(n, -1, 99));
        } else if (k == "trait") {
            DefId d = db.traits.find(v);
            if (d == kNone) return fail("This character uses a trait that no longer exists: " + v);
            b.traits.push_back(d);
        } else if (k == "gear") {
            DefId d = db.gear.find(v);
            if (d == kNone) return fail("This character uses gear that no longer exists: " + v);
            b.gear.push_back(d);
        } else if (k == "power") {
            PowerPick p;
            std::string el, rider;
            int a[6] = {};
            s >> w >> el;
            for (int& x : a) { s >> x; x = std::clamp(x, -100, 100); }
            s >> rider;
            std::getline(s, p.nickname);
            if (!p.nickname.empty()) p.nickname.erase(0, 1);
            p.power = db.powers.find(w);
            if (p.power == kNone) return fail("This character uses a power that no longer exists: " + w);
            for (int i = 0; i < int(Element::Count); ++i) if (el == name(Element(i))) p.element = Element(i);
            p.force = int8_t(a[0]); p.reach = int8_t(a[1]); p.spread = int8_t(a[2]); p.ease = int8_t(a[3]); p.tempo = int8_t(a[4]); p.impact = int8_t(a[5]);
            if (rider != "-" && !rider.empty()) p.rider = db.statuses.find(rider);
            b.powers.push_back(p);
        } else if (k == "shape") s >> b.look.heightMetres >> b.look.bulk >> b.look.muscle >> b.look.age >> b.look.curves >> b.look.masculine;
        else if (k == "colors") s >> std::hex >> b.look.skin >> b.look.hair >> b.look.eyes >> b.look.primary >> b.look.secondary >> b.look.trim >> b.look.glow;
        else if (k == "costume") b.look.costume = v;
        else if (k == "mask") b.look.mask = v;
        else if (k == "cape") b.look.cape = v;
        else if (k == "hair") b.look.hairStyle = v;
        else if (k == "emblem") b.look.emblem = v;
        else if (k == "aura") b.look.aura = v;
    }
    b.look.heightMetres = std::clamp(b.look.heightMetres, 1.0f, 2.5f);
    return true;
}
}  // namespace nh::combat
