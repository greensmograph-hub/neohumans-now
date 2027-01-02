// Character definitions, read from assets/data/units.txt.
#pragma once
#include <map>
#include <string>
#include <vector>
#include "core/datafile.h"
#include "world/habitat.h"
#include "game/city.h"
#include "game/lesson.h"
#include "game/story.h"
#include "game/team.h"
#include "game/travel.h"

namespace neo {

// How a machine gets along the ground. Legs is everybody else, walking machines included.
enum class Drive : uint8_t { Legs, Wheels, Tracks };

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
  // Water. See game/water.cpp.
  bool swims = true;                        // false sinks
  bool aquatic = false;                     // cannot come ashore
  bool hull = false;                        // a vessel: aquatic, and its rudder needs way on
  bool waterRun = false;                    // fast enough to cross water on foot
  float swimSpeed = 3, swimAccel = 0, swimTurn = 0;   // 0 picks something that suits the speed
  float draught = .78f;                     // share of the height under water at rest
  float dive = 4;                           // how far under it can go, in metres; 0 for never
  float length = 0, beam = 0;               // for long bodies; 0 means as wide as the height suggests
  int spine = 0;                            // joints of a serpent's trailing body
  // Machines. See game/machines.cpp.
  int seats = 0;                            // above 0 it does nothing until somebody gets in
  std::vector<std::string> crew;            // who is in it when the other side brings it
  Drive drive = Drive::Legs;
  float builder = 1;                        // a minion who knows the trade puts up this much more
  float turnCircle = 5;                     // metres, for wheels
  float grip = 42;                          // how fast a sideways slide is caught, metres a second each second
  float crush = 0;                          // walls weaker than this give way to it at any speed
  bool rigid = false;                       // a machine of one piece: it does not walk, so nothing of it swings
  bool open = false;                        // whoever is in it can be seen, and may be taller than it
  Vec3 seat;                                // where the driver sits, from the ground under the middle
  int parked = -1;                          // the PropType that turns into this when somebody gets in
  // Senses.
  float sight = 26, sightAngle = 1.9f;      // radians, full width of the cone when calm
  // Who they are to the combat rules: a unit in combat/data or assets/data/battle.def.
  std::string rules;
  // Entries in powers.txt. Left out, the weapons and powers of the rules unit are used.
  std::string basic;                        // the attack used when not told otherwise
  std::vector<std::string> powers;          // up to four, on Q W E R
  std::string personality;                  // in team.txt; for heroes
  int count = 1;
  DataBlock look;                           // costume keys, read by the client
};

struct Defs {
  std::map<std::string, UnitDef> units;
  std::map<std::string, TravelStyle> styles;
  TeamRules team;                    // team.txt
  std::vector<DataBlock> book;       // saga.txt: what stories are made from
  std::vector<StoryChapter> story;   // the story mission as castStory() last made it up, in order
  std::string storyName;
  uint32_t storySeed = 0;
  std::vector<Lesson> lessons;       // lessons.txt, in order
  CityRules city;                    // city.txt
  Habitats habitats;                 // habitats.txt, for World::generate()
  const UnitDef* find(const std::string& id) const { auto i = units.find(id); return i == units.end() ? nullptr : &i->second; }
};
// travel.txt first: units name the styles in it.
Defs loadDefs(const std::vector<DataBlock>& data, std::vector<std::string>& errors);
Defs loadDefs(const std::string& folder, std::vector<std::string>& errors);
// Makes up the story mission: who the villains are, what they want, and every chapter. The same seed is the
// same story, so a save only has to remember that. loadDefs() begins with one.
bool castStory(Defs& defs, uint32_t seed, std::vector<std::string>& errors);
// One more unit, from a [unit] block: those the story writer makes up come in this way.
void addUnit(Defs& d, const DataBlock& b, std::vector<std::string>& errors);

}  // namespace neo
