// One battle with both sides given: who is there, who holds the place, and how hardened they are.
// The campaign asks for these and wants to know afterwards who is left. game/skirmish.cpp plays it.
#pragma once
#include <string>
#include <vector>

namespace neo {

struct Skirmish {
  struct Squad { std::string name; std::vector<std::string> who; int grade = 0; };   // grade: how hardened these are
  std::string title, objective, won, lost;   // lost: what the defeat screen says
  std::vector<std::string> heroes;
  std::vector<Squad> ours, theirs;
  bool defending = false;                    // they come to us
  int fort = 0;                              // whoever defends fights from strong positions: 0 to 2
  int grade = 0;                             // how hardened they are
  std::string brute, bruteName;              // one huge thing that is on nobody's side: its unit, and what to call it
  float bruteHealth = 1;                     // the share of its health it still has
  uint32_t maker = 0;                        // not 0: the other side's vehicles are of its own making, the same for the same number
  int place = 0;                             // which part of the map; any number
  // How the streets look, and the peaceful kind of visit: game/rebuild.cpp.
  std::vector<std::pair<int, int>> scars;    // buildings by number, and the share of each that is gone, in %
  int ruin = 0;                              // 0 to 100: how broken it is altogether, where no battle left any scars
  struct Lot { std::string shape; int building = -1; };   // building: by number, where a battle cleared one away
  std::vector<Lot> lots;                     // what the institution has built here, for world/works.h; "lot" where nothing stands
  bool feared = false;                       // the city is against the heroes, whatever it thought of them before
  bool rebuild = false;                      // nobody to beat: `theirs` turn up later, to spoil it
  std::string going;                         // the shape of what is going up, its name, and how far it has got
  std::string goingName;
  float raised = 0;
  int goingLot = 0;
  struct Offer { std::string id, name, text, path, shape, why; float cost = 0; bool asked = false; };   // asked: the people here want just that. why: not to be had, and why not
  std::vector<Offer> offers;                 // what could go up, when nothing does
};
struct SkirmishResult {
  bool won = false;
  std::vector<bool> oursLeft, theirsLeft, heroDown;   // a squad is left when half of it still stands
  int saved = 0;
  float damage = 0, brute = 0;               // brute: what is left of it
  std::vector<std::pair<int, int>> scars;    // how the streets look now
  float mended = 0, raised = 0;              // after rebuilding: shares of the damage, and of the new building
  std::string chosen;                        // the offer taken
  int lot = -1;                              // and where it goes
};

}  // namespace neo
