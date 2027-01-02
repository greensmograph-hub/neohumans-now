// Writes the story. For every new campaign and story mission it casts street gangs, the lieutenant who
// runs them and the mastermind above, from the words in assets/data/saga.txt, and hands them over as the
// same kind of text blocks that the rest of the game's data is made of: units, factions, squads, chapters.
// So nothing else has to know that they were made up a moment ago, and a save can simply write them down.
// Same book, same seed, same story. docs/STORY.md
#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>
#include "core/datafile.h"
#include "core/random.h"

namespace neo {

using Words = std::map<std::string, std::string>;

// Fills in the gaps of a text: {name} from `words`, <list> from the book, <a/b> by chance. A capital in the
// name, as in {Gang}, asks for a capital; all capitals, as in {LT}, for all capitals.
class Writer {
 public:
  Writer(const std::vector<DataBlock>& book, uint64_t seed) : book_(book), rng(seed) {}
  std::string fill(const std::string& text, const Words& words);
  const DataBlock* block(const std::string& type, const std::string& id) const;
  std::vector<const DataBlock*> all(const std::string& type) const;
  const DataBlock& any(const std::string& type);                    // one of that type, a new one while there are any
  std::string one(const DataBlock& b, const std::string& key);      // one of the lines with that key; "" for none
  std::string choice(const std::string& list);                      // one of "a | b | c"
 private:
  const std::vector<DataBlock>& book_;
  std::set<std::string> used_;
 public:
  Rng rng;
};

// One issue of the comic: its title, what the boxes say, and whose face is on the cover ("" for none).
struct Issue { std::string title, face; std::vector<std::string> text; };
Issue writeIssue(Writer& w, const std::string& kind, const Words& words);

// What a campaign needs to be cast.
struct Casting {
  uint32_t seed = 1;
  int rivals = 4, chains = 1;                        // no chains: gangs, but nobody behind them
  int teams = -1, hirelings = -1;                    // hero institutions and neutrals among the rivals; -1 for as many as fit
  int nations = -1;                                  // peoples that are not human among the outfits; -1 for a chance of them
  std::map<std::string, std::string> lands;          // the kind of map of each district, so that a people can settle where it belongs
  bool finale = false;
  std::vector<std::string> outfits;                  // ids of the factions that are always the same
  std::vector<std::vector<std::string>> homes;       // for each chain, districts where its gangs may start
  Words words;                                       // at least city
};
// [unit], [faction], [troop], [villain], [chain], [threat], [happening] and [cast], for the campaign to read after its own.
std::vector<DataBlock> castCampaign(const std::vector<DataBlock>& book, const Casting& c);

// The story mission: [unit]s, its name in a [series], then [chapter]s in order, from the [scene]s of the book.
std::vector<DataBlock> castMission(const std::vector<DataBlock>& book, uint32_t seed);

std::string saveBlock(const DataBlock& b, const std::string& prefix);   // as text; prefix goes before the type

}  // namespace neo
