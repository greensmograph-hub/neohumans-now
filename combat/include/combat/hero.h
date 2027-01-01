// The character creator's rules: a build is a plain recipe, compiled into a
// UnitDef the world can spawn. The UI only has to edit a Build.
#pragma once
#include <string>
#include <vector>

#include "combat/data.h"

namespace nh::combat {

// A personal twist on a power. Every tweak has a price.
struct PowerPick {
    DefId power = kNone;
    std::string nickname;                 // the player's own name for it
    Element element = Element::Count;     // swap its damage element
    int8_t force = 0;    // -2..3: damage and healing, 20% a step
    int8_t reach = 0;    // -2..3: range, 25% a step
    int8_t spread = 0;   // -2..3: area, 25% a step
    int8_t ease = 0;     // -2..3: exertion, 15% a step
    int8_t tempo = 0;    // -2..3: cooldown, 15% a step
    int8_t impact = 0;   // 0..3: added knockback
    DefId rider = kNone; // one extra status on hit
};

struct Look {  // passed straight through to the renderer and MakeHuman export
    float heightMetres = 1.8f;
    float bulk = 0.5f, muscle = 0.5f, age = 0.35f, curves = 0.5f, masculine = 0.5f;
    uint32_t skin = 0xC58C6Bu, hair = 0x30201Au, eyes = 0x406080u;
    uint32_t primary = 0xC02020u, secondary = 0x2040A0u, trim = 0xF0C030u, glow = 0xFFFFFFu;
    std::string costume = "tights", mask = "domino", cape = "none", hairStyle = "short", emblem = "star", aura = "none";
};

struct Build {
    std::string id, name, alias, origin, lore, body = "humanoid";
    bool villain = false;
    int budget = 100;      // creator points
    int size = 3;
    int8_t stats[kStatCount] = {};       // bought points on top of the baseline
    int8_t sources[int(Source::Count)] = {};
    std::vector<DefId> traits, gear;
    std::vector<PowerPick> powers;
    Look look;
};

struct Ledger {
    int spent = 0, budget = 0;
    std::vector<std::string> problems;  // plain sentences for the UI
    bool ok() const { return problems.empty() && spent <= budget; }
};

Ledger audit(const Database&, const Build&);
// Price of raising a stat by n points above the baseline.
int statCost(Stat, int points);
int sourceCost(int level);
int pickCost(const Database&, const PowerPick&);
PowerDef tweaked(const Database&, const PowerPick&);

// Adds the character (and its personal versions of powers) to the database.
// Returns kNone if the build has problems. Compile before creating a World,
// or between steps: ids already in use stay valid.
DefId compile(Database&, const Build&);

// A legal random character. Same seed, same character.
Build randomBuild(const Database&, uint64_t seed, int budget, bool villain);

std::string save(const Database&, const Build&);
bool load(const Database&, const std::string& text, Build& out, std::string* error = nullptr);

}  // namespace nh::combat
