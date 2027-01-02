// The team between battles: levels, perks, injuries, friendships and the crew that follows them.
// What there is to have is in assets/data/team.txt; a TeamRecord is what one player's team has.
// game/team.cpp plays it. Knows no files: the client reads and writes the text.
#pragma once
#include <map>
#include <string>
#include <vector>
#include "core/datafile.h"

namespace neo {

struct Perk { std::string id, name, text, rule; int needs = 2, crew = 0, heal = 0; float xp = 1; };
struct Wound { std::string id, text, becomes; int battles = 2; bool common = false; };
using Lines = std::map<std::string, std::vector<std::string>>;   // by occasion: start, kill, hurt...
struct Personality { std::string id, name, text, rule, alone; float eager = 13, guard = 0, retreat = 0, xp = 1; Lines lines; };
struct Talk { std::string id; int bond = 0; std::vector<std::pair<std::string, std::string>> lines; };   // who, what
struct Crew { std::string id, name, text; std::vector<std::string> units; int won = 0; };

struct TeamRules {
  std::vector<Perk> perks;                  // in the order of the file, which the offers depend on
  std::map<std::string, Wound> wounds;
  std::vector<Personality> personalities;
  std::map<std::string, Lines> voices;      // by unit
  std::vector<Talk> talks;
  std::vector<Crew> crews;
  const Perk* perk(const std::string& id) const { for (auto& p : perks) if (p.id == id) return &p; return nullptr; }
  const Personality* personality(const std::string& id) const { for (auto& p : personalities) if (p.id == id) return &p; return nullptr; }
  const Crew* crew(const std::string& id) const { for (auto& c : crews) if (c.id == id) return &c; return nullptr; }
  bool read(const DataBlock& b, std::vector<std::string>& errors);   // false: not a block of this kind
};

// One hero's history, by unit id.
struct Career {
  struct Hurt { std::string id; int battles = 1; };   // battles: won ones until it has healed
  float xp = 0;
  std::vector<std::string> perks;
  std::vector<Hurt> hurts;
  int battles = 0, takedowns = 0, falls = 0;
};
struct TeamRecord {
  std::map<std::string, Career> careers;
  std::map<std::string, int> together;      // battles won side by side, by bondKey
  std::string crew = "watch";
  int won = 0;
  float reputation = 50;                    // 0 to 100, what the city thinks of them (city.h)
  int saved = 0;                            // people helped, over all battles
  const Career& of(const std::string& unit) const { static const Career fresh; auto i = careers.find(unit); return i == careers.end() ? fresh : i->second; }
};

constexpr int kTopLevel = 10;
constexpr size_t kMostHurts = 2;            // nobody carries more from one battle to the next
float xpForLevel(int level);                // in all, to be at this level
int levelOf(const Career& c);
int perksToPick(const Career& c);
std::vector<const Perk*> perkOffer(const TeamRules& r, const std::string& unit, const Career& c);   // up to three, always the same for one hero and choice

std::string bondKey(const std::string& a, const std::string& b);
int bondLevel(const TeamRecord& t, const std::string& a, const std::string& b);   // 0 to 3
const char* bondName(int level);

std::string saveTeam(const TeamRecord& t);
TeamRecord loadTeam(const TeamRules& r, const std::vector<DataBlock>& data);      // what it does not know, it leaves out
// Takes over what a battle has changed, keeping the perks and the crew picked in the menu meanwhile.
void absorb(TeamRecord& into, const TeamRecord& battle);

}  // namespace neo
