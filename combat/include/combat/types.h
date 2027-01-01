// Basic vocabulary of the combat simulation: stats, flags, elements, power
// sources. Every list here is an X-macro, so adding a line adds the enum value,
// the name used in .def data files, and the label shown to players.
#pragma once
#include <cmath>
#include <cstdint>

namespace nh::combat {

struct Vec3 {
    float x = 0, y = 0, z = 0;
    Vec3 operator+(Vec3 o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(Vec3 o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    float len2d() const { return std::sqrt(x * x + y * y); }
};
inline float dist2dSq(Vec3 a, Vec3 b) { float x = a.x - b.x, y = a.y - b.y; return x * x + y * y; }

// ---- Damage elements. The first three are physical: their resistance is a
// percentage. The rest are energies: resistance is points (see docs/RULES.md).
#define NH_ELEMENTS(X) \
    X(Slash, "slash") X(Pierce, "pierce") X(Blunt, "blunt") \
    X(Fire, "fire") X(Cold, "cold") X(Shock, "shock") X(Poison, "poison") X(Acid, "acid") \
    X(Sonic, "sonic") X(Mind, "mind") X(Radiant, "radiant") X(Entropy, "entropy") X(Cosmic, "cosmic")
enum class Element : uint8_t {
#define X(a, n) a,
    NH_ELEMENTS(X)
#undef X
    Count
};
inline bool isPhysical(Element e) { return e <= Element::Blunt; }

// ---- Power sources: what a character's powers are fuelled by.
#define NH_SOURCES(X) \
    X(Blaze, "blaze") X(Storm, "storm") X(Tide, "tide") X(Stone, "stone") \
    X(Cosmos, "cosmos") X(Grave, "grave") X(Wild, "wild") X(Mirage, "mirage") \
    X(Blood, "blood") X(Beacon, "beacon") X(Machine, "machine") X(Psyche, "psyche")
enum class Source : uint8_t {
#define X(a, n) a,
    NH_SOURCES(X)
#undef X
    Count
};

// ---- Stats. 10 is a trained adult human in every 1-30 stat.
#define NH_STATS(X) \
    X(Hp, "hp", "Health") \
    X(HpPct, "hp_pct", "Health %") \
    X(Might, "might", "Might") \
    X(Fight, "fight", "Fighting") \
    X(Evade, "evade", "Evasion") \
    X(Parry, "parry", "Parry") \
    X(Ward, "ward", "Shield strength") \
    X(Armor, "armor", "Body armour") \
    X(HeadArmor, "head_armor", "Head armour") \
    X(Hide, "hide", "Natural toughness") \
    X(Invuln, "invuln", "Invulnerability") \
    X(Resolve, "resolve", "Resolve") \
    X(Will, "will", "Willpower") \
    X(Aim, "aim", "Aim") \
    X(Speed, "speed", "Ground speed") \
    X(FlySpeed, "fly_speed", "Flight speed") \
    X(SwimSpeed, "swim_speed", "Swim speed") \
    X(SpeedPct, "speed_pct", "Movement %") \
    X(Strain, "strain", "Strain") \
    X(Recover, "recover", "Recovery") \
    X(Regen, "regen", "Regeneration %") \
    X(Size, "size", "Size") \
    X(Stability, "stability", "Stability") \
    X(Haste, "haste", "Attack speed %") \
    X(CastHaste, "cast_haste", "Power speed %") \
    X(Penetration, "penetration", "Power penetration") \
    X(PowerDamage, "power_damage", "Power damage") \
    X(Daunt, "daunt", "Daunting presence") \
    X(Dread, "dread", "Dread aura") \
    X(Luck, "luck", "Plot armour %") \
    X(Phase, "phase", "Phasing %") \
    X(Afterimages, "afterimages", "Afterimages") \
    X(Soak, "soak", "Flat damage soak") \
    X(Blur, "blur", "Blur") \
    X(Stealth, "stealth", "Stealth") \
    X(Perceive, "perceive", "Perception") \
    X(CrowdSense, "crowd_sense", "Crowd sense") \
    X(Toughness, "toughness", "Injury resistance %") \
    X(Lead, "lead", "Leadership") \
    X(Fury, "fury", "Fury") \
    X(Lifesteal, "lifesteal", "Life drain %") \
    X(ChargesMax, "charges", "Surge charges") \
    X(StatusResist, "status_resist", "Status resistance %") \
    X(GunDamage, "gun_damage", "Ranged damage") \
    X(ArmorPierce, "armor_pierce", "Armour piercing shots") \
    X(ReloadHaste, "reload_haste", "Reload speed %") \
    X(Steady, "steady", "Recoil control") \
    X(Flares, "flares", "Missile decoys")

enum class Stat : uint8_t {
#define X(a, n, l) a,
    NH_STATS(X)
#undef X
    ResistFirst,  // one per Element, named resist_<element>
    SourceFirst = ResistFirst + uint8_t(Element::Count),  // one per Source, named by the source
    Count = SourceFirst + uint8_t(Source::Count)
};
constexpr int kStatCount = int(Stat::Count);
constexpr Stat resistStat(Element e) { return Stat(int(Stat::ResistFirst) + int(e)); }
constexpr Stat sourceStat(Source s) { return Stat(int(Stat::SourceFirst) + int(s)); }

struct StatBlock {
    int16_t v[kStatCount] = {};
    int operator[](Stat s) const { return v[int(s)]; }
    void add(Stat s, int n) {
        int r = v[int(s)] + n;
        v[int(s)] = int16_t(r > 32000 ? 32000 : r < -32000 ? -32000 : r);
    }
    void set(Stat s, int n) { v[int(s)] = int16_t(n); }
};

// ---- Flags: what a unit is, and what it can or cannot do right now.
#define NH_FLAGS(X) \
    X(Hero, "hero") X(Villain, "villain") X(Minion, "minion") X(Civilian, "civilian") \
    X(Kaiju, "kaiju") X(Animal, "animal") X(Undead, "undead") X(Machine, "machine") \
    X(Construct, "construct") X(Spirit, "spirit") X(Otherworldly, "otherworldly") X(Vehicle, "vehicle") \
    X(Flyer, "flyer") X(Swimmer, "swimmer") X(Gills, "gills") X(Hover, "hover") \
    X(Mindless, "mindless") X(Fearless, "fearless") X(Trample, "trample") X(NeedsPilot, "needs_pilot") \
    X(TrueSight, "true_sight") X(MagicStrikes, "power_strikes") X(Anchored, "anchored") \
    X(NoAct, "no_act") X(NoMove, "no_move") X(NoPowers, "no_powers") X(NoFly, "no_fly") \
    X(Asleep, "asleep") X(Berserk, "berserk") X(Confused, "confused") X(Hidden, "hidden") \
    X(Blind, "blind") X(Charmed, "charmed") X(Helpless, "helpless") X(Protected, "protected") \
    X(Disarmed, "disarmed") X(Reflect, "reflect") X(Unhealing, "unhealing") \
    X(Untargetable, "untargetable") X(Inspiring, "inspiring") X(StormProof, "storm_proof") \
    X(Winged, "winged") X(Submersible, "submersible") \
    X(Swinger, "swinger") X(Leaper, "leaper") X(Acrobat, "acrobat") X(Surfer, "surfer") X(Teleporter, "teleporter") \
    X(Speedster, "speedster") X(Thruster, "thruster")
enum class Flag : uint8_t {
#define X(a, n) a,
    NH_FLAGS(X)
#undef X
    Count
};
using Flags = uint64_t;
constexpr Flags bit(Flag f) { return Flags(1) << int(f); }
static_assert(int(Flag::Count) <= 64, "flags must fit 64 bits");

const char* name(Element);
const char* name(Source);
const char* name(Stat);
const char* label(Stat);
const char* name(Flag);

// Small, fast, deterministic random generator.
struct Rng {
    uint64_t s = 0x9E3779B97F4A7C15ull;
    explicit Rng(uint64_t seed = 1) { s = seed * 0x9E3779B97F4A7C15ull + 0x1234567ull; if (!s) s = 1; }
    uint32_t next() {
        s ^= s >> 12; s ^= s << 25; s ^= s >> 27;
        return uint32_t((s * 0x2545F4914F6CDD1Dull) >> 32);
    }
    int below(int n) { return n <= 0 ? 0 : int((uint64_t(next()) * uint64_t(n)) >> 32); }
    float unit() { return float(next() >> 8) * (1.0f / 16777216.0f); }
    bool pct(float p) { return p >= 100 || (p > 0 && unit() * 100.0f < p); }
    // The "swing": two open-ended d6. A six counts five and rolls again, so a
    // nobody always has a sliver of a chance against a titan.
    int swing() {
        int total = 0;
        for (int i = 0; i < 2; ++i) {
            int d = below(6) + 1;
            while (d == 6) { total += 5; d = below(6) + 1; }
            total += d;
        }
        return total;
    }
};

// Scale. Size 3 is a person. Each step is about half as tall again, which
// carries the same rules from an insect-sized hero (-2) to a skyscraper (12).
inline float bodyScale(int size) { return std::pow(1.55f, float(size - 3)); }

using UnitId = uint32_t;  // 0 is "nobody"
using DefId = uint16_t;
constexpr DefId kNone = 0xFFFF;

}  // namespace nh::combat
