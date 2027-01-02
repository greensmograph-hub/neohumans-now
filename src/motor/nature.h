// What a design is good for, and how it gets into a battle: into the combat rules and the game's units,
// the way a creature does (beast/nature.h). Nobody writes stats.
#pragma once
#include <string>
#include <vector>
#include "game/defs.h"
#include "motor/build.h"

namespace nh::combat { class Database; }

namespace neo {

struct MachineNature {
  int hp = 100, armor = 6, might = 20, size = 5, evade = 7, seats = 0;
  float speed = 12, flySpeed = 0, kg = 1000;
  bool flies = false, hover = true, open = false;
  std::string gun;                       // a weapon in the combat rules; empty for none
  std::vector<std::string> powers;       // up to four
  int cost = 10;                         // a rough worth, for the screen
};
MachineNature natureOf(const Machine& m, const MachineModel& model);
// Adds it to the rules and the units, or brings an earlier version up to date. Returns the unit's id,
// machine:ID. Its body is machine:ID as well, which the client draws from the model.
std::string enlistMachine(nh::combat::Database& db, Defs& defs, const Machine& m, const MachineModel& model, const MachineNature& n);

}  // namespace neo
