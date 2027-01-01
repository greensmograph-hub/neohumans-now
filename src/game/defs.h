// Character definitions, read from assets/data/units.txt.
#pragma once
#include <map>
#include <string>
#include <vector>
#include "core/datafile.h"

namespace neo {

enum class Travel { Run, Fly, Leap, Dash };   // what a double right-click does

struct UnitDef {
  std::string id, name, role;
  std::string body = "average_m";   // a MakeHuman body, or a voxel rig: mecha, kaiju
  float height = 1.8f, density = 1;
  bool hero = false, boss = false, civilian = false;
  Travel travel = Travel::Run;
  // Ground.
  float speed = 5, accel = 40, turn = 14;
  // Air. A flyer that cannot hover keeps moving and circles, like a plane.
  bool flies = false, hover = true;
  float flySpeed = 22, flyAccel = 26, flyTurn = 2.6f, cruise = 9;
  // Water.
  bool swims = true;
  float swimSpeed = 3;
  // Senses.
  float sight = 26, sightAngle = 1.9f;      // radians, full width of the cone when calm
  // Handed to the combat rules.
  std::string rules;                        // a unit in combat/data; its stats and powers replace the numbers below
  float health = 100, energy = 100, armor = 0, regen = 0;
  std::string basic;                        // the attack used when not told otherwise
  std::vector<std::string> powers;          // up to four, on Q W E R
  int count = 1;
  DataBlock look;                           // costume keys, read by the client
};

struct Defs {
  std::map<std::string, UnitDef> units;
  const UnitDef* find(const std::string& id) const { auto i = units.find(id); return i == units.end() ? nullptr : &i->second; }
};
Defs loadDefs(const std::vector<DataBlock>& data, std::vector<std::string>& errors);

}  // namespace neo
