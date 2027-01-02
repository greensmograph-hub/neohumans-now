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
  int place = 0;                             // which part of the map; any number
};
struct SkirmishResult {
  bool won = false;
  std::vector<bool> oursLeft, theirsLeft, heroDown;   // a squad is left when half of it still stands
  int saved = 0;
  float damage = 0, brute = 0;               // brute: what is left of it
};

}  // namespace neo
