#include "combat/data.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>

namespace nh::combat {

// ---------------------------------------------------------------- names
const char* name(Element e) {
    static const char* n[] = {
#define X(a, s) s,
        NH_ELEMENTS(X)
#undef X
    };
    return e < Element::Count ? n[int(e)] : "?";
}
const char* name(Source e) {
    static const char* n[] = {
#define X(a, s) s,
        NH_SOURCES(X)
#undef X
    };
    return e < Source::Count ? n[int(e)] : "?";
}
const char* name(Flag f) {
    static const char* n[] = {
#define X(a, s) s,
        NH_FLAGS(X)
#undef X
    };
    return f < Flag::Count ? n[int(f)] : "?";
}
static const std::vector<std::string>& statNames() {
    static const std::vector<std::string> names = [] {
        std::vector<std::string> v = {
#define X(a, n, l) n,
            NH_STATS(X)
#undef X
        };
        for (int i = 0; i < int(Element::Count); ++i) v.push_back(std::string("resist_") + name(Element(i)));
        for (int i = 0; i < int(Source::Count); ++i) v.push_back(name(Source(i)));
        return v;
    }();
    return names;
}
static const std::vector<std::string>& statLabels() {
    static const std::vector<std::string> names = [] {
        std::vector<std::string> v = {
#define X(a, n, l) l,
            NH_STATS(X)
#undef X
        };
        for (int i = 0; i < int(Element::Count); ++i) {
            std::string e = name(Element(i));
            e[0] = char(std::toupper(e[0]));
            v.push_back(e + " resistance");
        }
        for (int i = 0; i < int(Source::Count); ++i) {
            std::string e = name(Source(i));
            e[0] = char(std::toupper(e[0]));
            v.push_back(e + " source");
        }
        return v;
    }();
    return names;
}
const char* name(Stat s) { return statNames()[int(s)].c_str(); }
const char* label(Stat s) { return statLabels()[int(s)].c_str(); }

// ---------------------------------------------------------------- text helpers
namespace {
std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::string cur;
    std::istringstream in(s);
    while (std::getline(in, cur, sep)) {
        cur = trim(cur);
        if (!cur.empty()) out.push_back(cur);
    }
    return out;
}
std::vector<std::string> words(const std::string& s) {
    std::vector<std::string> out;
    std::istringstream in(s);
    std::string w;
    while (in >> w) out.push_back(w);
    return out;
}
template <class EnumT>
bool lookup(const std::string& s, EnumT& out) {
    for (int i = 0; i < int(EnumT::Count); ++i)
        if (s == name(EnumT(i))) { out = EnumT(i); return true; }
    return false;
}
bool lookupStat(const std::string& s, Stat& out) {
    static const std::unordered_map<std::string, Stat> m = [] {
        std::unordered_map<std::string, Stat> r;
        for (int i = 0; i < kStatCount; ++i) r[statNames()[i]] = Stat(i);
        return r;
    }();
    auto it = m.find(s);
    if (it == m.end()) return false;
    out = it->second;
    return true;
}
bool number(const std::string& s, float& out) {
    char* end = nullptr;
    out = std::strtof(s.c_str(), &end);
    return end != s.c_str() && *end == 0;
}
// "14", "14+2L", "2L", "6-0.5L"
bool scaled(const std::string& s, Scaled& out) {
    const char* p = s.c_str();
    char* end = nullptr;
    float a = std::strtof(p, &end);
    if (end == p) return false;
    if (*end == 'L' && end[1] == 0) { out = {0, a}; return true; }
    if (*end == 0) { out = {a, 0}; return true; }
    p = end;
    float b = std::strtof(p, &end);
    if (end == p || *end != 'L' || end[1] != 0) return false;
    out = {a, b};
    return true;
}
const char* kOps[] = {
#define X(a, n) n,
    NH_OPS(X)
#undef X
};
const char* kTriggers[] = {
#define X(a, n) n,
    NH_TRIGGERS(X)
#undef X
};
template <class T>
bool pick(const std::string& s, std::initializer_list<const char*> names, T& out) {
    int i = 0;
    for (auto n : names) {
        if (s == n) { out = T(i); return true; }
        ++i;
    }
    return false;
}
const std::initializer_list<const char*> kZones = {"head", "torso", "arms", "legs", "wings", "tail", "hull", "drive", "sensors", "turret"};
const std::initializer_list<const char*> kSlots = {"hand", "head", "body", "back", "trinket"};
}  // namespace

void Database::fail(const std::string& file, int line, const std::string& msg) {
    errors_.push_back(file + ":" + std::to_string(line) + ": " + msg);
}

uint32_t Database::tag(const std::string& w) {
    for (size_t i = 0; i < tagNames.size(); ++i)
        if (tagNames[i] == w) return 1u << i;
    if (tagNames.size() >= 32) { errors_.push_back("too many different tags (32 at most): " + w); return 0; }
    tagNames.push_back(w);
    return 1u << (tagNames.size() - 1);
}

// ---------------------------------------------------------------- raw text
void Database::addText(const std::string& text, const std::string& file) {
    std::istringstream in(text);
    std::string line;
    int n = 0;
    RawSection* cur = nullptr;
    while (std::getline(in, line)) {
        ++n;
        // '#' starts a comment at line start or after a space
        for (size_t i = 0; i < line.size(); ++i)
            if (line[i] == '#' && (i == 0 || line[i - 1] == ' ' || line[i - 1] == '\t')) { line.resize(i); break; }
        line = trim(line);
        if (line.empty()) continue;
        if (line[0] == '[') {
            if (line.back() != ']') { fail(file, n, "section header is missing its ']'"); continue; }
            std::string head = line.substr(1, line.size() - 2), parent;
            size_t colon = head.find(':');
            if (colon != std::string::npos) { parent = trim(head.substr(colon + 1)); head = head.substr(0, colon); }
            auto w = words(head);
            if (w.empty() || w.size() > 2 || (w.size() == 1 && w[0] != "rules")) { fail(file, n, "expected [kind id] or [kind id : parent]"); cur = nullptr; continue; }
            raw_.push_back({w[0], w.size() > 1 ? w[1] : "", parent, file, n, {}});
            cur = &raw_.back();
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos || !cur) { fail(file, n, "expected key = value inside a section"); continue; }
        cur->lines.push_back({trim(line.substr(0, eq)), trim(line.substr(eq + 1)), file, n});
    }
}
bool Database::addFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) { errors_.push_back("cannot open " + path); return false; }
    std::stringstream ss;
    ss << f.rdbuf();
    addText(ss.str(), std::filesystem::path(path).filename().string());
    return true;
}
bool Database::addFolder(const std::string& path) {
    std::error_code ec;
    std::vector<std::string> files;
    for (auto& e : std::filesystem::directory_iterator(path, ec))
        if (e.path().extension() == ".def") files.push_back(e.path().string());
    if (ec || files.empty()) { errors_.push_back("no .def files in " + path); return false; }
    std::sort(files.begin(), files.end());
    bool ok = true;
    for (auto& f : files) ok &= addFile(f);
    return ok;
}

// ---------------------------------------------------------------- linking
struct Linker {
    Database& db;
    using Line = Database::RawLine;
    using Section = Database::RawSection;

    void bad(const Line& l, const std::string& m) { db.fail(l.file, l.line, m); }

    template <class T>
    DefId ref(const Line& l, const Table<T>& t, const std::string& id, const char* kind) {
        DefId d = t.find(id);
        if (d == kNone) bad(l, std::string("no ") + kind + " called '" + id + "'");
        return d;
    }
    template <class T>
    void refs(const Line& l, const Table<T>& t, const char* kind, std::vector<DefId>& out) {
        for (auto& w : split(l.value, ',')) {
            DefId d = ref(l, t, w, kind);
            if (d != kNone) out.push_back(d);
        }
    }
    float num(const Line& l) {
        float f = 0;
        if (!number(l.value, f)) bad(l, "'" + l.value + "' is not a number");
        return f;
    }
    Scaled scl(const Line& l) {
        Scaled s;
        if (!scaled(l.value, s)) bad(l, "'" + l.value + "' should look like 14 or 14+2L");
        return s;
    }
    bool yes(const Line& l) {
        if (l.value == "yes") return true;
        if (l.value != "no") bad(l, "expected yes or no");
        return false;
    }
    Flags flags(const Line& l, const std::string& v) {
        Flags f = 0;
        for (auto& w : split(v, ',')) {
            Flag x;
            if (lookup(w, x)) f |= bit(x);
            else bad(l, "no flag called '" + w + "'");
        }
        return f;
    }
    void sources(const Line& l, std::vector<std::pair<Source, int8_t>>& out) {
        for (auto& p : split(l.value, ',')) {
            auto w = words(p);
            Source s;
            float n = 1;
            if (w.empty() || !lookup(w[0], s) || (w.size() > 1 && !number(w[1], n))) bad(l, "expected a power source and level, like 'blaze 2'");
            else out.push_back({s, int8_t(n)});
        }
    }
    void mods(const Line& l, std::vector<std::pair<Stat, int16_t>>& out) {
        for (auto& p : split(l.value, ',')) {
            auto w = words(p);
            Stat s;
            float n = 0;
            if (w.size() != 2 || !number(w[1], n)) { bad(l, "expected 'stat +n' in '" + p + "'"); continue; }
            if (w[0] == "resist_all" || w[0] == "resist_physical" || w[0] == "resist_energy") {
                for (int i = 0; i < int(Element::Count); ++i) {
                    bool phys = isPhysical(Element(i));
                    if ((w[0] == "resist_physical" && !phys) || (w[0] == "resist_energy" && phys)) continue;
                    out.push_back({resistStat(Element(i)), int16_t(n)});
                }
            } else if (lookupStat(w[0], s)) out.push_back({s, int16_t(n)});
            else bad(l, "no stat called '" + w[0] + "'");
        }
    }
    void effect(const Line& l, const std::string& text, std::vector<Effect>& out) {
        Effect e;
        if (db.parseEffect(l, text, e)) out.push_back(e);
    }
    Element element(const Line& l) {
        Element e = Element::Blunt;
        if (!lookup(l.value, e)) bad(l, "no element called '" + l.value + "'");
        return e;
    }
    Armour armour(const Line& l) {
        Armour a = Armour::Full;
        if (!pick(l.value, {"full", "half", "ignore"}, a)) bad(l, "expected full, half or ignore");
        return a;
    }
    Side side(const Line& l, const std::string& v) {
        Side s = Side::Enemy;
        if (!pick(v, {"enemy", "ally", "any"}, s)) bad(l, "expected enemy, ally or any");
        return s;
    }

    bool kitLine(const Line& l, Kit& k) {
        if (l.key == "name") k.name = l.value;
        else if (l.key == "text") k.text = l.value;
        else if (l.key == "mods") mods(l, k.mods);
        else if (l.key == "flags") k.grants |= flags(l, l.value);
        else if (l.key == "removes") k.removes |= flags(l, l.value);
        else if (l.key == "powers") refs(l, db.powers, "power", k.powers);
        else if (l.key == "tags") { for (auto& w : split(l.value, ',')) k.tags |= db.tag(w); }
        else if (l.key == "aura") {
            // aura = 8 enemy status chilled for=3
            std::istringstream in(l.value);
            std::string r, s, rest;
            in >> r >> s;
            std::getline(in, rest);
            Aura a;
            if (!number(r, a.radius)) { bad(l, "an aura starts with its radius, like '8 enemy status chilled'"); return true; }
            a.side = side(l, s);
            if (db.parseEffect(l, trim(rest), a.effect)) k.auras.push_back(a);
        } else if (l.key.rfind("on_", 0) == 0) {
            std::string w = l.key.substr(3);
            for (int i = 0; i < int(Trigger::Count); ++i)
                if (w == kTriggers[i]) {
                    Triggered t;
                    t.when = Trigger(i);
                    if (db.parseEffect(l, l.value, t.effect)) { k.triggers.push_back(t); k.triggerMask |= 1u << i; }
                    return true;
                }
            bad(l, "no trigger called '" + w + "'");
        } else return false;
        return true;
    }

    template <class T, class Fn>
    void each(const char* kind, Table<T>& table, Fn fn) {
        for (auto& s : db.raw_)
            if (s.kind == kind) {
                DefId d = table.find(s.id);
                if (d == kNone) continue;
                for (auto& l : s.lines)
                    if (!fn(table[d], l)) bad(l, std::string("a ") + kind + " has no setting called '" + l.key + "'");
            }
    }
};

bool Database::parseEffect(const RawLine& l, const std::string& text, Effect& e) {
    Linker k{*this};
    auto w = words(text);
    std::vector<std::string> pos;
    e = Effect{};
    bool ok = true, hasArea = false;
    auto err = [&](const std::string& m) { k.bad(l, m + " in '" + text + "'"); ok = false; };
    float f = 0;
    for (auto& t : w) {
        size_t eq = t.find('=');
        if (eq == std::string::npos) {
            if (t == "ap") e.armour = Armour::Half;
            else if (t == "an") e.armour = Armour::Ignore;
            else if (t == "half") e.half = true;
            else if (t == "hostile") e.hostile = true;
            else if (t == "self") e.onSelf = true;
            else pos.push_back(t);
            continue;
        }
        std::string key = t.substr(0, eq), v = t.substr(eq + 1);
        if (key == "chance") { if (number(v, f)) e.chance = uint8_t(f); else err("bad chance"); }
        else if (key == "pen") { if (number(v, f)) e.pen = int8_t(f); else err("bad pen"); }
        else if (key == "for") { if (v == "forever") e.seconds = {-1, 0}; else if (!scaled(v, e.seconds)) err("bad duration"); }
        else if (key == "radius") { if (!scaled(v, e.radius)) err("bad radius"); hasArea = true; }
        else if (key == "save") { if (!pick(v, {"none", "will", "evade", "might", "resolve"}, e.save)) err("save must be will, evade, might or resolve"); }
        else if (key == "only") e.only |= k.flags(l, v);
        else if (key == "not") e.without |= k.flags(l, v);
        else err("unknown option '" + key + "'");
    }
    if (pos.empty()) { err("missing an action"); return false; }
    int op = -1;
    for (int i = 0; i < int(Op::Count); ++i)
        if (pos[0] == kOps[i]) op = i;
    if (op < 0) { err("no action called '" + pos[0] + "'"); return false; }
    e.op = Op(op);
    auto amount = [&](size_t i) { if (pos.size() <= i || !scaled(pos[i], e.amount)) err("missing an amount"); };
    auto maybe = [&](size_t i, float def) { if (pos.size() <= i) e.amount = {def, 0}; else amount(i); };
    auto id = [&](size_t i) { return pos.size() > i ? pos[i] : std::string(); };
    switch (e.op) {
    case Op::Damage: case Op::Drain:
        amount(1);
        if (!lookup(id(2), e.element)) err("missing a damage element");
        // venom, psychic blasts and entropy bypass plate by nature
        if (e.armour == Armour::Full && (e.element == Element::Poison || e.element == Element::Mind || e.element == Element::Entropy)) e.armour = Armour::Ignore;
        e.area = hasArea;
        break;
    case Op::ApplyStatus: e.ref = k.ref(l, statuses, id(1), "status"); e.area = hasArea; break;
    case Op::Cleanse: if (id(1) != "all") for (auto& t : split(id(1), ',')) e.tags |= tag(t); break;
    case Op::Summon: case Op::Raise: e.ref = k.ref(l, units, id(1), "unit"); maybe(2, 1); break;
    case Op::MakeField: e.ref = k.ref(l, fields, id(1), "field"); break;
    case Op::Transform: e.ref = k.ref(l, units, id(1), "unit"); break;
    case Op::Injure: if (pos.size() > 1) e.ref = k.ref(l, statuses, id(1), "injury"); break;
    case Op::BeginScene: e.ref = k.ref(l, scenes, id(1), "scene"); break;
    case Op::CastPower: e.ref = k.ref(l, powers, id(1), "power"); break;
    case Op::Strip: case Op::Interrupt: case Op::Link: case Op::Blink: break;
    case Op::Structure: amount(1); break;
    default: amount(1); e.area = hasArea; break;
    }
    return ok;
}

bool Database::link() {
    Linker k{*this};
    // Inheritance: a child starts with its parent's lines. Single-value keys
    // are simply set again; list keys add up; "!key =" clears what was inherited.
    std::unordered_map<std::string, size_t> where;
    for (size_t i = 0; i < raw_.size(); ++i) {
        auto& s = raw_[i];
        if (s.kind == "rules" || s.kind == "words") continue;
        if (!where.emplace(s.kind + " " + s.id, i).second) fail(s.file, s.line, "there is already a " + s.kind + " called '" + s.id + "'");
    }
    std::vector<int> state(raw_.size(), 0);
    std::function<void(size_t)> inherit = [&](size_t i) {
        auto& s = raw_[i];
        if (state[i] == 2) return;
        if (state[i] == 1) { fail(s.file, s.line, "'" + s.id + "' inherits from itself"); return; }
        state[i] = 1;
        if (!s.parent.empty()) {
            auto it = where.find(s.kind + " " + s.parent);
            if (it == where.end()) fail(s.file, s.line, "no " + s.kind + " called '" + s.parent + "' to inherit from");
            else {
                inherit(it->second);
                auto lines = raw_[it->second].lines;
                for (auto& l : s.lines) {
                    if (l.key[0] == '!') {
                        std::string key = l.key.substr(1);
                        lines.erase(std::remove_if(lines.begin(), lines.end(), [&](const RawLine& r) { return r.key == key; }), lines.end());
                    } else lines.push_back(l);
                }
                s.lines = lines;
            }
        }
        state[i] = 2;
    };
    for (size_t i = 0; i < raw_.size(); ++i) inherit(i);

#define DECLARE(KIND, TABLE, TYPE) else if (s.kind == KIND) { if (TABLE.find(s.id) == kNone) { TYPE t; t.id = s.id; TABLE.add(t); } }
    for (auto& s : raw_) {
        if (s.kind == "rules") {
            for (auto& l : s.lines) {
                bool found = false;
#define X(n, v) if (l.key == #n) { rules.n = k.num(l); found = true; }
                NH_RULES(X)
#undef X
                if (!found) k.bad(l, "no rule called '" + l.key + "'");
            }
        } else if (s.kind == "words") {
            for (auto& l : s.lines)
                for (auto& w : split(l.value, ',')) wordLists[s.id].push_back(w);
        }
        DECLARE("power", powers, PowerDef)
        DECLARE("status", statuses, StatusDef)
        DECLARE("injury", statuses, StatusDef)
        DECLARE("trait", traits, TraitDef)
        DECLARE("weapon", weapons, WeaponDef)
        DECLARE("gear", gear, GearDef)
        DECLARE("body", bodies, BodyDef)
        DECLARE("field", fields, FieldDef)
        DECLARE("reaction", reactions, ReactionDef)
        DECLARE("scene", scenes, SceneDef)
        DECLARE("travel", travels, TravelDef)
        DECLARE("material", materials, MaterialDef)
        DECLARE("unit", units, UnitDef)
        else fail(s.file, s.line, "no kind of section called '" + s.kind + "'");
    }
#undef DECLARE

    auto statusLine = [&](StatusDef& d, const RawLine& l) {
        if (k.kitLine(l, d)) return true;
        if (l.key == "seconds") d.seconds = l.value == "forever" ? -1 : k.num(l);
        else if (l.key == "stacks") d.maxStacks = int(k.num(l));
        else if (l.key == "boon") d.boon = k.yes(l);
        else if (l.key == "lasting") d.lasting = d.quiet = k.yes(l);
        else if (l.key == "quiet") d.quiet = k.yes(l);
        else if (l.key == "breaks_on_hurt") d.breaksOnHurt = k.yes(l);
        else if (l.key == "breaks_on_act") d.breaksOnAct = k.yes(l);
        else if (l.key == "cancels") k.refs(l, statuses, "status", d.cancels);
        else if (l.key == "immune") d.immuneFlags |= k.flags(l, l.value);
        else if (l.key == "blocks") { for (auto& w : split(l.value, ',')) d.immuneTags |= tag(w); }
        else if (l.key == "zones") {
            for (auto& w : split(l.value, ',')) {
                ZoneKind z;
                if (pick(w, kZones, z)) d.zones |= uint16_t(1u << int(z));
                else k.bad(l, "no body zone called '" + w + "'");
            }
        } else if (l.key == "weight") d.weight = int(k.num(l));
        else if (l.key == "only") d.only |= k.flags(l, l.value);
        else if (l.key == "needs_slash") d.needsSlash = k.yes(l);
        else if (l.key == "min_wound") d.minFraction = k.num(l);
        else return false;
        return true;
    };
    k.each("status", statuses, statusLine);
    k.each("injury", statuses, statusLine);
    for (auto& s : raw_)
        if (s.kind == "injury") {
            DefId d = statuses.find(s.id);
            statuses[d].injury = true;
            injuries.push_back(d);
        }

    k.each("power", powers, [&](PowerDef& d, const RawLine& l) {
        if (l.key == "name") d.name = l.value;
        else if (l.key == "text") d.text = l.value;
        else if (l.key == "verb") d.verb = l.value;
        else if (l.key == "source") { d.needs.clear(); k.sources(l, d.needs); }
        else if (l.key == "exertion") d.exertion = k.num(l);
        else if (l.key == "cast") d.cast = k.num(l);
        else if (l.key == "cooldown") d.cooldown = k.num(l);
        else if (l.key == "delivery") { if (!pick(l.value, {"self", "touch", "strike", "bolt", "beam", "cone", "burst", "chain", "nova", "rain", "charge", "battlefield"}, d.delivery)) k.bad(l, "no delivery called '" + l.value + "'"); }
        else if (l.key == "target") { if (!pick(l.value, {"enemy", "ally", "any", "self", "fallen"}, d.target)) k.bad(l, "target must be enemy, ally, any, self or fallen"); }
        else if (l.key == "range") d.range = k.scl(l);
        else if (l.key == "radius") d.radius = k.scl(l);
        else if (l.key == "count") d.count = k.scl(l);
        else if (l.key == "speed") d.speed = k.num(l);
        else if (l.key == "arc") d.arc = k.num(l);
        else if (l.key == "aim") d.aim = int(k.num(l));
        else if (l.key == "friendly_fire") d.friendlyFire = k.yes(l);
        else if (l.key == "sustain") d.sustain = k.num(l);
        else if (l.key == "cost") d.cost = int(k.num(l));
        else if (l.key == "charges") d.charges = int(k.num(l));
        else if (l.key == "needs") d.needFlags |= k.flags(l, l.value);
        else if (l.key == "ai") { if (!pick(l.value, {"auto", "attack", "control", "heal", "buff", "summon", "escape", "never"}, d.ai)) k.bad(l, "no ai hint called '" + l.value + "'"); }
        else if (l.key == "effect") k.effect(l, l.value, d.effects);
        else return false;
        return true;
    });
    for (auto& p : powers.items) {
        for (auto& e : p.effects)
            if (e.op == Op::Damage || e.op == Op::Drain) { p.element = e.element; break; }
        if (p.ai == AiUse::Auto) {
            p.ai = p.target == Targeting::Enemy ? AiUse::Control : AiUse::Buff;
            for (auto& e : p.effects) {
                if ((e.op == Op::Damage || e.op == Op::Drain) && !e.onSelf) { p.ai = AiUse::Attack; break; }
                if (e.op == Op::Heal || e.op == Op::Repair || e.op == Op::Revive) { p.ai = AiUse::Heal; break; }
                if (e.op == Op::Summon || e.op == Op::Raise) { p.ai = AiUse::Summon; break; }
                if (e.op == Op::Blink) { p.ai = AiUse::Escape; break; }
            }
        }
    }

    k.each("trait", traits, [&](TraitDef& d, const RawLine& l) {
        if (k.kitLine(l, d)) return true;
        if (l.key == "cost") d.cost = int(k.num(l));
        else if (l.key == "excludes") k.refs(l, traits, "trait", d.excludes);
        else if (l.key == "source") k.sources(l, d.needs);
        else if (l.key == "only") d.only |= k.flags(l, l.value);
        else return false;
        return true;
    });
    k.each("gear", gear, [&](GearDef& d, const RawLine& l) {
        if (k.kitLine(l, d)) return true;
        if (l.key == "slot") { if (!pick(l.value, kSlots, d.slot)) k.bad(l, "slot must be hand, head, body, back or trinket"); }
        else if (l.key == "weapon") d.weapon = k.ref(l, weapons, l.value, "weapon");
        else if (l.key == "cost") d.cost = int(k.num(l));
        else return false;
        return true;
    });
    k.each("weapon", weapons, [&](WeaponDef& d, const RawLine& l) {
        if (l.key == "name") d.name = l.value;
        else if (l.key == "damage") d.damage = int(k.num(l));
        else if (l.key == "fight") d.fight = int(k.num(l));
        else if (l.key == "evade") d.evade = int(k.num(l));
        else if (l.key == "parry") d.parry = int(k.num(l));
        else if (l.key == "aim") d.aim = int(k.num(l));
        else if (l.key == "hands") d.hands = int(k.num(l));
        else if (l.key == "element") d.element = k.element(l);
        else if (l.key == "armour") d.armour = k.armour(l);
        else if (l.key == "might_scale") d.mightScale = k.num(l);
        else if (l.key == "reach") d.reach = k.num(l);
        else if (l.key == "range") d.range = k.num(l);
        else if (l.key == "rate") d.rate = k.num(l);
        else if (l.key == "shots") d.shots = int(k.num(l));
        else if (l.key == "knock") d.knock = k.num(l);
        else if (l.key == "blast") d.blast = k.num(l);
        else if (l.key == "structure") d.structure = k.num(l);
        else if (l.key == "speed") d.speed = k.num(l);
        else if (l.key == "strain") d.strain = int(k.num(l));
        else if (l.key == "anti_air") d.antiAir = k.yes(l);
        else if (l.key == "anti_ground") d.antiGround = k.yes(l);
        else if (l.key == "underwater") d.underwater = k.yes(l);
        else if (l.key == "magazine") d.magazine = int(k.num(l));
        else if (l.key == "reload") d.reload = k.num(l);
        else if (l.key == "recoil") d.recoil = k.num(l);
        else if (l.key == "jam") d.jam = k.num(l);
        else if (l.key == "suppress") d.suppress = k.num(l);
        else if (l.key == "falloff") d.falloff = k.num(l);
        else if (l.key == "min_range") d.minRange = k.num(l);
        else if (l.key == "lock") d.lock = k.num(l);
        else if (l.key == "quiet") d.quiet = k.yes(l);
        else if (l.key == "precise") d.precise = k.yes(l);
        else if (l.key == "top_attack") d.topAttack = k.yes(l);
        else if (l.key == "indirect") d.indirect = k.yes(l);
        else if (l.key == "heavy") d.heavy = k.yes(l);
        else if (l.key == "intercepts") d.intercepts = k.yes(l);
        else if (l.key == "spread") d.spread = k.num(l);
        else if (l.key == "burst_gap") d.burstGap = k.num(l);
        else if (l.key == "gravity") d.gravity = k.num(l);
        else if (l.key == "homing") d.homing = k.num(l);
        else if (l.key == "curve") d.curve = k.num(l);
        else if (l.key == "fuse") d.fuse = k.num(l);
        else if (l.key == "pierce") d.pierce = int(k.num(l));
        else if (l.key == "bounces") d.bounces = int(k.num(l));
        else if (l.key == "returns") d.returns = k.yes(l);
        else if (l.key == "look") {
            static const char* looks[] = {"bullet", "pellets", "shell", "rocket", "missile", "grenade", "bomb", "torpedo", "laser", "flame", "bolt", "dart", "net", "blade", "disc", "rope"};
            d.look = l.value;
            if (std::find(std::begin(looks), std::end(looks), l.value) == std::end(looks)) k.bad(l, "no look called '" + l.value + "'");
        }
        else if (l.key == "effect") k.effect(l, l.value, d.effects);
        else return false;
        return true;
    });
    k.each("material", materials, [&](MaterialDef& d, const RawLine& l) {
        if (l.key == "name") d.name = l.value;
        else if (l.key == "element") d.element = k.element(l);
        else if (l.key == "damage") d.damage = int(k.num(l));
        else if (l.key == "toughness") d.toughness = k.num(l);
        else if (l.key == "effect") k.effect(l, l.value, d.effects);
        else if (l.key == "burst") k.effect(l, l.value, d.burst);
        else return false;
        return true;
    });
    k.each("travel", travels, [&](TravelDef& d, const RawLine& l) {
        if (k.kitLine(l, d)) return true;
        if (l.key == "needs") d.needs |= k.flags(l, l.value);
        else if (l.key == "exertion") d.exertion = k.num(l);
        else if (l.key == "upkeep") d.upkeep = k.num(l);
        else if (l.key == "range") d.range = k.num(l);
        else if (l.key == "jump") d.jump = k.yes(l);
        else if (l.key == "fuel") d.fuel = k.num(l);
        else if (l.key == "refuel") d.refuel = k.num(l);
        else if (l.key == "dry") d.dry = k.ref(l, statuses, l.value, "status");
        else if (l.key == "trail") k.effect(l, l.value, d.trail);
        else if (l.key == "trail_radius") d.trailRadius = k.num(l);
        else if (l.key == "start") k.effect(l, l.value, d.start);
        else if (l.key == "finish") k.effect(l, l.value, d.finish);
        else return false;
        return true;
    });
    k.each("body", bodies, [&](BodyDef& d, const RawLine& l) {
        if (l.key == "zone") {
            // zone = head 0.87 1.0 10 [kind]
            auto w = words(l.value);
            Zone z;
            float wt = 0;
            if (w.size() < 4 || !number(w[1], z.low) || !number(w[2], z.high) || !number(w[3], wt)) { k.bad(l, "a zone is 'name low high weight [kind]'"); return true; }
            z.name = w[0];
            z.weight = int(wt);
            if (!pick(w.size() > 4 ? w[4] : w[0], kZones, z.kind)) k.bad(l, "no body zone kind called '" + (w.size() > 4 ? w[4] : w[0]) + "'");
            d.zones.push_back(z);
        } else if (l.key == "armour_front") d.front = k.num(l);
        else if (l.key == "armour_side") d.side = k.num(l);
        else if (l.key == "armour_rear") d.rear = k.num(l);
        else if (l.key == "rigid") d.rigid = k.yes(l);
        else if (l.key == "slots") {
            auto w = words(l.value);
            for (size_t i = 0; i < 5; ++i) {
                float f = 0;
                if (i >= w.size() || !number(w[i], f)) { k.bad(l, "slots are five numbers: hand head body back trinket"); break; }
                d.slots[i] = int(f);
            }
        } else return false;
        return true;
    });
    k.each("field", fields, [&](FieldDef& d, const RawLine& l) {
        if (l.key == "name") d.name = l.value;
        else if (l.key == "radius") d.radius = k.num(l);
        else if (l.key == "seconds") d.seconds = k.num(l);
        else if (l.key == "effect") k.effect(l, l.value, d.effects);
        else if (l.key == "blocks_sight") d.blocksSight = k.yes(l);
        else if (l.key == "rises") d.rises = k.yes(l);
        else if (l.key == "spread") d.spread = k.num(l);
        else if (l.key == "tags") { for (auto& w : split(l.value, ',')) d.tags |= tag(w); }
        else return false;
        return true;
    });
    k.each("reaction", reactions, [&](ReactionDef& d, const RawLine& l) {
        if (l.key == "text") d.text = l.value;
        else if (l.key == "status") d.status = k.ref(l, statuses, l.value, "status");
        else if (l.key == "field") d.field = k.ref(l, fields, l.value, "field");
        else if (l.key == "becomes") d.becomes = k.ref(l, fields, l.value, "field");
        else if (l.key == "element") d.element = k.element(l);
        else if (l.key == "mult") d.mult = k.num(l);
        else if (l.key == "consume") d.consume = k.yes(l);
        else if (l.key == "effect") k.effect(l, l.value, d.effects);
        else return false;
        return true;
    });
    for (size_t i = 0; i < reactions.size(); ++i) reactionsByElement[int(reactions[DefId(i)].element)].push_back(DefId(i));
    k.each("scene", scenes, [&](SceneDef& d, const RawLine& l) {
        if (k.kitLine(l, d)) return true;
        if (l.key == "seconds") d.seconds = k.num(l);
        else if (l.key == "side") d.side = k.side(l, l.value);
        else if (l.key == "only") d.only |= k.flags(l, l.value);
        else if (l.key == "not") d.without |= k.flags(l, l.value);
        else if (l.key == "upheld") d.upheld = k.yes(l);
        else if (l.key == "grounds_flyers") d.groundsFlyers = k.yes(l);
        else if (l.key == "strikes") d.strikes = k.num(l);
        else if (l.key == "strike_radius") d.strikeRadius = k.num(l);
        else if (l.key == "strike") k.effect(l, l.value, d.strikeEffects);
        else if (l.key == "dark") d.dark = k.num(l);
        else return false;
        return true;
    });
    k.each("unit", units, [&](UnitDef& d, const RawLine& l) {
        Stat s;
        if (lookupStat(l.key, s)) { d.base.set(s, int(k.num(l))); return true; }
        if (l.key == "name") d.name = l.value;
        else if (l.key == "title") d.title = l.value;
        else if (l.key == "lore") d.lore = l.value;
        else if (l.key == "model") d.model = l.value;
        else if (l.key == "flags") d.flags |= k.flags(l, l.value);
        else if (l.key == "body") d.body = k.ref(l, bodies, l.value, "body");
        else if (l.key == "height") d.height = k.num(l);
        else if (l.key == "radius") d.radius = k.num(l);
        else if (l.key == "sight") d.sight = k.num(l);
        else if (l.key == "stand_off") d.standOff = k.num(l);
        else if (l.key == "mods") {
            std::vector<std::pair<Stat, int16_t>> m;
            k.mods(l, m);
            for (auto& p : m) d.base.add(p.first, p.second);
        } else if (l.key == "traits") k.refs(l, traits, "trait", d.traits);
        else if (l.key == "weapons") k.refs(l, weapons, "weapon", d.weapons);
        else if (l.key == "powers") k.refs(l, powers, "power", d.powers);
        else if (l.key == "gear") k.refs(l, gear, "gear", d.gear);
        else if (l.key == "second_form") d.secondForm = k.ref(l, units, l.value, "unit");
        else if (l.key == "pilot") d.pilot = k.ref(l, units, l.value, "unit");
        else if (l.key == "wreck_field") d.onDeathField = k.ref(l, fields, l.value, "field");
        else if (l.key == "crew") d.crew = int(k.num(l));
        else if (l.key == "value") d.value = int(k.num(l));
        else if (l.key == "bark") d.barks.push_back(l.value);
        else return false;
        return true;
    });
    for (auto& w : weapons.items)
        if (w.mightScale < 0) w.mightScale = w.range > 0 ? 0.0f : 1.0f;
    for (auto& b : bodies.items)
        if (b.zones.empty()) errors_.push_back("body '" + b.id + "' has no zones");
    if (!bodies.size()) errors_.push_back("no bodies defined");
    for (const char* need : {"stunned", "knocked_down", "hiding", "spent", "berserk", "drowning", "staggered", "suppressed", "pinned_down"})
        if (statuses.find(need) == kNone) errors_.push_back(std::string("the rules need a status called '") + need + "'");
    for (auto& u : units.items) {
        if (u.body == kNone) u.body = 0;
        if (!errors_.empty()) continue;
        bake(u);
        if (u.powers.size() > 16) errors_.push_back("unit '" + u.id + "' has more than 16 powers");
        if (u.stats[Stat::Hp] <= 0) errors_.push_back("unit '" + u.id + "' has no health");
    }
    raw_.clear();
    return errors_.empty();
}

// Folds traits and gear into the numbers the simulation reads.
void Database::bake(UnitDef& u) const {
    u.stats = u.base;
    u.baked = u.flags;
    u.triggers.clear();
    u.auras.clear();
    u.triggerMask = 0;
    auto fold = [&](const Kit& k) {
        for (auto& m : k.mods) u.stats.add(m.first, m.second);
        u.baked = (u.baked | k.grants) & ~k.removes;
        u.triggers.insert(u.triggers.end(), k.triggers.begin(), k.triggers.end());
        u.auras.insert(u.auras.end(), k.auras.begin(), k.auras.end());
        for (DefId p : k.powers)
            if (std::find(u.powers.begin(), u.powers.end(), p) == u.powers.end()) u.powers.push_back(p);
    };
    for (DefId t : u.traits) fold(traits[t]);
    for (DefId g : u.gear) {
        fold(gear[g]);
        DefId w = gear[g].weapon;
        if (w != kNone && std::find(u.weapons.begin(), u.weapons.end(), w) == u.weapons.end()) u.weapons.insert(u.weapons.begin(), w);
    }
    u.ranged = u.antiArmour = false;
    u.guns = u.punch = 0;
    u.interceptor = kNone;
    u.meleeReach = 0;
    u.bestRange = 0;
    for (DefId w : u.weapons) {
        auto& wd = weapons[w];
        u.stats.add(Stat::Evade, wd.evade);
        u.stats.add(Stat::Parry, wd.parry);
        u.punch = std::max(u.punch, wd.damage * (wd.armour == Armour::Full ? 1 : 2) + int(float(u.stats[Stat::Might]) * wd.mightScale));
        if (wd.intercepts) u.interceptor = w;
        if (wd.range > 0) { ++u.guns; u.antiArmour |= wd.damage >= 36 && wd.armour != Armour::Full; u.ranged = true; u.bestRange = std::max(u.bestRange, wd.range); }
        else u.meleeReach = std::max(u.meleeReach, wd.reach);
    }
    for (auto& t : u.triggers) u.triggerMask |= 1u << int(t.when);
}

DefId Database::addUnit(UnitDef def) {
    bake(def);
    return units.add(std::move(def));
}

// A rough worth for powers that do not state a creator price.
int Database::powerCost(const PowerDef& p) const {
    if (p.cost > 0) return p.cost;
    int levels = 0;
    for (auto& n : p.needs) levels += n.second;
    return 3 + levels * 2;
}

}  // namespace nh::combat
