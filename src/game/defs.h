// Character definitions, read from assets/data/units.txt.
#pragma once
#include <map>
#include <string>
#include <vector>
#include "core/datafile.h"
#include "game/travel.h"

namespace neo {

struct UnitDef {
  std::string id, name, role;
  std::string body = "average_m";   // a MakeHuman body, or a voxel rig: mecha, kaiju
  float height = 1.8f, density = 1;
  bool hero = false, boss = false, civilian = false;
  std::vector<TravelStyle> travel;  // ways of covering distance, best first; see travel.h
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
  // Who they are to the combat rules: a unit in combat/data or assets/data/battle.def.
  std::string rules;
  // Entries in powers.txt. Left out, the weapons and powers of the rules unit are used.
  std::string basic;                        // the attack used when not told otherwise
  std::vector<std::string> powers;          // up to four, on Q W E R
  int count = 1;
  DataBlock look;                           // costume keys, read by the client
};

struct Defs {
  std::map<std::string, UnitDef> units;
  std::map<std::string, TravelStyle> styles;
  const UnitDef* find(const std::string& id) const { auto i = units.find(id); return i == units.end() ? nullptr : &i->second; }
};
// travel.txt first: units name the styles in it.
Defs loadDefs(const std::vector<DataBlock>& data, std::vector<std::string>& errors);
Defs loadDefs(const std::string& folder, std::vector<std::string>& errors);

}  // namespace neo
