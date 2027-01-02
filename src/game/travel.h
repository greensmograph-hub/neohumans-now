// Ways of crossing the city in style. A [style id] in assets/data/travel.txt picks a motion below and
// its numbers; `travel = swing, flip` in units.txt says who has it, best first. A character uses them
// by itself whenever it has far to go. The motions are in travel.cpp, one function each.
#pragma once
#include <string>
#include <vector>
#include "core/math.h"

namespace neo {

enum class Motion : uint8_t {
  Leap,      // bound after bound, from roof to roof
  Flip,      // free running: vaults cars, runs up walls, somersaults off the top
  Swing,     // a line to a wall, a lamp post or a tree, and a real pendulum
  Surf,      // rides a moving crest or board over ground, water and roofs, in carving turns
  Teleport,  // gone here, there
  Sprint,    // super speed on foot, over water too
  Jet,       // thrust against weight: lifts, leans, drifts wide, burns fuel
  Hover,     // upright psychic/magnetic levitation gliding smoothly above ground and water
  Burrow,    // dives underground, tunnels beneath the surface, and bursts back up
  Roll,      // curls into a high-speed spinning ball along streets and terrain
};

struct TravelStyle {
  std::string id, name, rule;   // rule: a [travel] in combat/data, which has the cost and who may
  Motion motion = Motion::Leap;
  // For a person. ScaleRules::pace and span turn them into the numbers for any other size.
  float speed = 30, accel = 40;
  float range = 24;             // one bound, one blink, or the longest line
  float minTrip = 14;           // nearer than this it just walks
  float height = 2;             // how high it rides, flies or arcs
  float turn = 3;               // radians a second when steering is part of it
  bool burst = false;           // also used to close the last few metres on a target
  Color color = rgb(0xd8d0c0);
  std::string fx;               // trail: streak, spark, water, ice, light, flame
  std::string start, land;      // effects to play; the name of an [effect]
};

// One journey in progress.
struct Trip {
  enum Phase : uint8_t { Ready, Airborne, OnLine, OnWall, Running, Gone, Landing };
  Phase phase = Ready;
  float phaseTime = 0;
  int style = -1;               // index into UnitDef::travel; -1 is not travelling
  bool wanted = false;          // an order asked for it this tick
  bool ending = false;          // come down as soon as it can
  bool airborne = false;
  Vec3 goal, aim;               // aim is where it heads now: the goal, or a dry way round to it
  float closeEnough = 0;
  int aimIn = 0;
  std::vector<Vec3> route;
  size_t routeAt = 0;
  int kicks = 0;                // off walls since the last line
  float best = 1e9f, stall = 0; // nearest it has been to the goal, and seconds since
  float heading = 0, speed = 0;
  // A line.
  Vec3 anchor;
  int anchorProp = -1;
  float line = 0;
  bool leftHand = false, tearing = false;
  int bounds = 0;               // landings since it last held one
  // Arcs and somersaults.
  Vec3 from, to;
  float arc = 0, length = 1;
  float spin = 0, prevSpin = 0, spinRate = 0;   // radians, head over heels
  float thrust = 0;             // 0 to 1, for the flames
};

}  // namespace neo
