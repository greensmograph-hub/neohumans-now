// What a body is good for. Weight, strength, speed and ways of attacking all follow from the recipe and
// its real size, so a wolf built at the height of a house fights like something the height of a house.
#pragma once
#include <string>
#include <vector>
#include "beast/motion.h"
#include "game/defs.h"

namespace nh::combat { class Database; }

namespace neo {

struct BeastNature {
  float length = 0, beam = 0;             // metres
  float mass = 1;                     // kilograms
  int might = 10, hp = 10, size = 3, hide = 0, fight = 10, evade = 8, resolve = 12;   // in the terms of the combat rules
  float speed = 5, flySpeed = 0, swimSpeed = 2;   // metres a second
  bool flies = false, hover = false, waterOnly = false, gills = false;
  // One way of attacking: a template in assets/data/beasts.def, fitted to this body.
  struct Attack { std::string from, name; BeastAct act = BeastAct::Bite; float reach = 1, blow = 1; bool weapon = true; };
  std::vector<Attack> weapons;        // natural weapons, strongest first
  std::vector<Attack> powers;         // up to four
  std::vector<std::string> traits;    // ids in the combat rules
};
BeastNature natureOf(const nh::combat::Database& db, const Beast& b, const BeastShape& s);

// Adds a creature to the combat rules and to the units of the game, or brings an earlier version up to
// date. looks gets a block for each of its powers, for makeRules(). Returns the unit's id, beast:ID.
std::string enlistBeast(nh::combat::Database& db, Defs& defs, std::vector<DataBlock>& looks, const Beast& b, const BeastNature& n);
// Which movement goes with one of a creature's powers.
BeastAct actFor(const BeastNature& n, const std::string& rule);

}  // namespace neo
