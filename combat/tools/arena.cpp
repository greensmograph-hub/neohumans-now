// combat_arena: check data, read tooltips, stage battles and time them.
//   combat_arena check
//   combat_arena show <unit|power|weapon> <id>
//   combat_arena fight <idxN[,idxN...]> <idxN[,...]> [seed] [runs]
//   combat_arena random <seed> [budget] [villain]
//   combat_arena bench [units per side]
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <sstream>

#include "combat/combat.h"
using namespace nh::combat;

static std::vector<std::pair<DefId, int>> roster(const Database& db, const std::string& s) {
    std::vector<std::pair<DefId, int>> out;
    std::stringstream in(s);
    std::string p;
    while (std::getline(in, p, ',')) {
        int n = 1;
        size_t x = p.rfind('x');
        if (x != std::string::npos && x + 1 < p.size() && std::isdigit(static_cast<unsigned char>(p[x + 1]))) { n = std::atoi(p.c_str() + x + 1); p = p.substr(0, x); }
        DefId d = db.units.find(p);
        if (d == kNone) { std::fprintf(stderr, "no unit called %s\n", p.c_str()); std::exit(1); }
        out.push_back({d, n});
    }
    return out;
}
// Sends anyone with nothing to do after the nearest enemy.
static void hunt(World& w) {
    for (auto& u : w.units()) {
        if (u.life != Life::Active || u.target || u.order != Order::Idle || u.routed) continue;
        const Unit* best = nullptr;
        for (auto& t : w.units()) if (t.life == Life::Active && !t.routed && w.hostile(u.team, t.team) && (!best || dist2dSq(u.pos, t.pos) < dist2dSq(u.pos, best->pos))) best = &t;
        if (best) w.orderMove(u.id, best->pos, true);
    }
}
static void deploy(World& w, const std::vector<std::pair<DefId, int>>& r, int team, float x) {
    float y = 0;
    for (auto& e : r) {
        if (e.second > 1) w.spawnSquad(e.first, e.second, team, {x, y, 0});
        else w.spawn(e.first, team, {x, y, 0});
        y += 6 + 1.5f * std::sqrt(float(e.second));
    }
    for (auto& u : w.units()) if (u.team == team && u.life == Life::Active) w.orderMove(u.id, {0, 0, 0}, true);
}

int main(int argc, char** argv) {
    Database db;
    db.addFolder(NH_DATA_DIR);
    if (!db.link()) {
        for (auto& e : db.errors()) std::fprintf(stderr, "%s\n", e.c_str());
        return 1;
    }
    std::string cmd = argc > 1 ? argv[1] : "check";
    if (cmd == "check") {
        std::printf("data ok: %zu powers, %zu statuses (%zu injuries), %zu traits, %zu gear, %zu weapons, %zu fields, %zu reactions, %zu scenes, %zu units\n", db.powers.size(), db.statuses.size(), db.injuries.size(), db.traits.size(), db.gear.size(), db.weapons.size(), db.fields.size(), db.reactions.size(), db.scenes.size(), db.units.size());
        return 0;
    }
    if (cmd == "show" && argc > 3) {
        if (!std::strcmp(argv[2], "power")) {
            DefId p = db.powers.find(argv[3]);
            if (p == kNone) return 1;
            std::printf("%s\n%s\n", db.powers[p].name.c_str(), describe(db, db.powers[p], 0).c_str());
        } else if (!std::strcmp(argv[2], "weapon")) {
            DefId w = db.weapons.find(argv[3]);
            if (w == kNone) return 1;
            std::printf("%s\n%s\n", db.weapons[w].name.c_str(), describe(db, db.weapons[w]).c_str());
        } else {
            DefId d = db.units.find(argv[3]);
            if (d == kNone) return 1;
            auto& u = db.units[d];
            std::printf("%s - %s\n%s\n", u.name.c_str(), u.title.c_str(), u.lore.c_str());
            for (int i = 0; i < kStatCount; ++i) if (u.stats[Stat(i)]) std::printf("  %-22s %d\n", label(Stat(i)), u.stats[Stat(i)]);
            for (DefId t : u.traits) std::printf("* %s %s\n", db.traits[t].name.c_str(), describeKit(db, db.traits[t]).c_str());
            for (DefId p : u.powers) std::printf("> %s: %s\n", db.powers[p].name.c_str(), describe(db, db.powers[p]).c_str());
        }
        return 0;
    }
    if (cmd == "random" && argc > 2) {
        Build b = randomBuild(db, std::strtoull(argv[2], nullptr, 10), argc > 3 ? std::atoi(argv[3]) : 150, argc > 4);
        Ledger l = audit(db, b);
        std::printf("%s(spent %d of %d)\n", save(db, b).c_str(), l.spent, l.budget);
        return l.ok() ? 0 : 1;
    }
    if (cmd == "fight" && argc > 3) {
        auto a = roster(db, argv[2]), b = roster(db, argv[3]);
        uint64_t seed = argc > 4 ? std::strtoull(argv[4], nullptr, 10) : 1;
        int runs = argc > 5 ? std::atoi(argv[5]) : 1, wins[3] = {};
        float secs = 0, first = 0;
        std::map<std::string, int> tally;
        for (int r = 0; r < runs; ++r) {
            World::Config c;
            c.seed = seed + uint64_t(r);
            c.extent = 300;
            World w(db, c);
            deploy(w, a, 0, -25);
            deploy(w, b, 1, 25);
            float hit = 0;
            while (w.tick() < 30 * 240 && w.alive(0) && w.alive(1)) {
                w.step();
                for (auto& e : w.events()) {
                    if (e.type == EventType::Hit && hit == 0) hit = float(w.tick()) / 30;
                    if (e.type == EventType::CastDone) ++tally["power  " + db.powers[e.ref].name];
                    else if (e.type == EventType::Reaction) ++tally["react  " + db.reactions[e.ref].id];
                    else if (e.type == EventType::Injury) ++tally["injury " + db.statuses[e.ref].name];
                    else if (e.type == EventType::Negated || e.type == EventType::Knockback || e.type == EventType::Hit || e.type == EventType::Miss || e.type == EventType::Blocked || e.type == EventType::Downed || e.type == EventType::Died || e.type == EventType::Revived || e.type == EventType::Routed || e.type == EventType::Rallied || e.type == EventType::Surrendered || e.type == EventType::Exhausted || e.type == EventType::Impact) ++tally[std::string("event  ") + name(e.type)];
                }
                w.clearEvents();
                if (w.tick() % 30 == 0) hunt(w);
            }
            int A = w.alive(0), B = w.alive(1);
            ++wins[A && !B ? 0 : B && !A ? 1 : 2];
            secs += float(w.tick()) / 30 - hit;
            first += hit;
            if (runs == 1) for (auto& u : w.units()) if (u.life == Life::Active && u.team < 2) std::printf("standing: %s hp %.0f/%d exertion %.0f kills %d\n", db.units[u.def].name.c_str(), double(u.hp), w.stats(u.id)[Stat::Hp], double(u.exertion), u.kills);
        }
        std::printf("left wins %d, right wins %d, undecided %d; first blow at %.1fs, then %.1fs of fighting on average\n", wins[0], wins[1], wins[2], double(first / float(runs)), double(secs / float(runs)));
        for (auto& t : tally) std::printf("  %-34s %.1f\n", t.first.c_str(), double(t.second) / runs);
        return 0;
    }
    if (cmd == "bench") {
        int n = argc > 2 ? std::atoi(argv[2]) : 1000;
        World::Config c;
        World w(db, c);
        const char* kinds[] = {"thug", "thug_gunner", "soldier", "shambler", "contractor", "city_wolf", "machine_gunner", "soldier_rocket"};
        for (int t = 0; t < 2; ++t) {
            for (int i = 0; i * 25 < n; ++i) {
                int s = w.spawnSquad(db.units.find(kinds[(i + t) % 8]), 25, t, {t ? 45.0f + float(i % 4) * 14 : -45.0f - float(i % 4) * 14, float(i / 4) * 12 - float(n) / 16, 0});
                (void)s;
            }
            for (const char* h : {"halcyon", "long_haul", "paper_saint"}) w.spawn(db.units.find(h), t, {t ? 35.0f : -35.0f, 0, 0});
        }
        for (auto& u : w.units()) w.orderMove(u.id, {0, u.pos.y, 0}, true);
        std::vector<double> ms;
        int start = w.alive(0) + w.alive(1);
        for (int i = 0; i < 900; ++i) {
            auto t0 = std::chrono::steady_clock::now();
            w.step();
            ms.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
            w.clearEvents();
            if (i % 150 == 149) std::printf("  %2ds: %d fighting\n", (i + 1) / 30, w.alive(0) + w.alive(1));
        }
        double sum = 0;
        for (double m : ms) sum += m;
        std::sort(ms.begin(), ms.end());
        std::printf("%d units, 30s of battle at 30 steps/s: average %.3f ms a step, 99%% under %.3f ms, worst %.3f ms (budget 33 ms)\n", start, sum / double(ms.size()), ms[ms.size() * 99 / 100], ms.back());
        return 0;
    }
    std::fprintf(stderr, "see the top of tools/arena.cpp for usage\n");
    return 1;
}
