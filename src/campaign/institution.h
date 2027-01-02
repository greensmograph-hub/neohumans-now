// The player's institution: headquarters, works in the districts, damage and mending, and the three ways it
// can go. The blocks are in assets/data/institution.txt; institution.cpp has the rules. Part of Campaign.
#pragma once
#include <string>
#include <utility>
#include <vector>
#include "core/datafile.h"

namespace neo {

using Effect = std::pair<std::string, float>;      // such as {"funds", 20}; the keys are in campaign.txt

enum class Path : uint8_t { Future, Kin, Rule, None };
constexpr int kPaths = 3;
const char* pathId(Path p);                        // "future", "kin", "rule" or ""
Path pathFrom(const std::string& id);

// Something that stands in a district, one in each.
// What people need, in the order of the file. See needs.cpp.
constexpr int kNeeds = 5;
struct Need {
  std::string id, name, word, text, crisis;        // text: what being short of it does
  std::vector<std::string> ask;
  float income = 0;
  int unrest = 0, people = 0, doubt = 0;
  std::string crew;                                // the job of a work crew that helps with it
  int squads = 0;                                  // and so many squads do as well; 0 for never
};
struct Work {
  std::string id, name, text, shape;
  Path path = Path::None;
  int points = 0, needs = 0;                       // towards its path; points that path must have already
  float cost = 20;
  std::vector<Effect> effects, here;
  int gives[kNeeds] = {}, near[kNeeds] = {};       // of each need, in its own district and in those next door
  float upkeep = 0;
  std::string study;                               // the project that has to be finished first
  std::string captives;                            // the squad that whoever is beaten may turn into
};
struct Wing {
  std::string id, name, text;
  Path path = Path::None;
  int points = 0, needs = 0, after = 0;            // after: wings that have to stand first
  float cost = 20;
  std::vector<Effect> effects;
};
struct Stand {
  Path path = Path::None, also = Path::None;       // what the story goes by, and the other half of a mixture
  std::string id, name, word, text, cost;
  std::vector<Effect> effects;
  int neglect = 0, doubt = 0, envy = 0, uprising = 0;
  bool control = false, feared = false;
};

// What of a district's streets is broken, as a battle left it: buildings by number, and the share gone in %.
struct Scar { int building = 0, lost = 0; };
std::string writeScars(const std::vector<Scar>& s);
std::vector<Scar> readScars(const std::vector<std::string>& s);

// What came of going down to rebuild.
struct Rebuilt {
  std::vector<Scar> scars;
  float mended = 0;                                // the share of the damage put right, 0 to 1
  float raised = 0;                                // how far the new building has got, 0 to 1
  int lot = -1;                                    // where
  std::string chosen;                              // a work picked on the spot, or nothing
  std::vector<bool> heroDown;
  int saved = 0;
  bool held = true;                                // false when they were driven off
};

}  // namespace neo
