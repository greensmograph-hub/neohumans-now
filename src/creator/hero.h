// A player's own hero: the recipe the combat rules price and check, plus a body, a look and a way of
// getting about. Kept as one small text file each. No drawing in here.
#pragma once
#include <filesystem>
#include <string>
#include <vector>
#include "client/catalog.h"
#include "combat/hero.h"
#include "game/defs.h"

namespace neo {

struct Hero {
  nh::combat::Build build;
  std::string form = "human", body = "heroic_m", travel = "run", personality = "steady";   // personality: in team.txt
  DataBlock look;              // costume keys, and "shape." keys for the body
};

// What the hero's choices are checked against.
struct Rulebook { nh::combat::Database& combat; const Catalog& catalog; };

std::string saveHero(const Rulebook& r, const Hero& h);
bool loadHero(const Rulebook& r, const std::string& text, Hero& out, std::string& error);

Hero newHero(const Rulebook& r);
Hero randomHero(const Rulebook& r, uint32_t seed, int budget, bool villain);
// Random clothes and colors to suit the hero's strongest power source.
void randomLook(const Rulebook& r, Hero& h, uint32_t seed);
void wearOutfit(Hero& h, const DataBlock& outfit);    // swaps the cut of the costume, keeps the colors

const DataBlock* findBlock(const std::vector<DataBlock>& in, const std::string& id);
bool travelExists(const Rulebook& r, const DataBlock& travel);   // whether these rules have anything that grants it
bool canTravel(const Rulebook& r, const Hero& h, const DataBlock& travel);
// The combat rules' problems, and the creator's own.
nh::combat::Ledger check(const Rulebook& r, const Hero& h);
float heroHeight(const Hero& h);                      // metres, size included
std::string rigOf(const Rulebook& r, const Hero& h);  // the body or voxel rig to draw
DataBlock wornLook(const Rulebook& r, const Hero& h); // the look, with the gear it carries

// Adds the hero to the combat rules and to the game's units, ready to spawn. Returns the unit id,
// or "" if the hero breaks a rule.
std::string enlist(const Rulebook& r, Defs& defs, const Hero& h, std::string& error);

// The folder of saved heroes.
class Roster {
 public:
  struct Entry { std::string id; Hero hero; bool starter = false; };
  // Starters come with the game and cannot be changed, only copied.
  void load(const Rulebook& r, const std::filesystem::path& folder, const std::filesystem::path& starters);
  bool save(const Rulebook& r, Hero& h, std::string& error);   // gives a new hero its id
  bool remove(const std::string& id);
  const Entry* find(const std::string& id) const;
  const std::vector<Entry>& entries() const { return entries_; }
  const std::vector<std::string>& problems() const { return problems_; }   // files that could not be read
  std::vector<std::string> team;                                // ids picked for battle, kept in the folder
  void saveTeam() const;
 private:
  std::filesystem::path folder_;
  std::vector<Entry> entries_;
  std::vector<std::string> problems_;
};

}  // namespace neo
