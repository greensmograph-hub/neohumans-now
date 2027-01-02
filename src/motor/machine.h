// Vehicles and robots from parts. A design is a short recipe: a frame, a body, a size, what is mounted on
// it and its paint. The voxel model, the weight, the speed, the armor and the weapons all follow from it,
// the way a creature's body follows from its recipe (src/beast). See docs/MACHINES.md.
#pragma once
#include <string>
#include <vector>
#include "core/datafile.h"
#include "core/math.h"

namespace neo {

enum class Chassis : uint8_t { Wheels, Bike, Tracks, Skimmer, Copter, Jet, Walker, Count };

struct Machine {
  std::string id, name, text;
  Chassis chassis = Chassis::Wheels;
  int body = 1;                 // bodyNames()
  float size = 4.5f;            // metres: the length of a vehicle, the height of a walker
  float wide = 1, tall = 1;     // proportions, .7 to 1.5
  int axles = 2;                // 2 to 4, wheeled only
  int armor = 1;                // 0 to 3
  int gun = 0;                  // gunNames(): the main weapon
  int mount = 0;                // mountNames(): a second weapon
  int gadget = 0;               // gadgetNames()
  int head = 0, arms = 0;       // walkers
  bool robot = false;           // drives itself: no seats, no crew
  unsigned extras = 0;          // a bit for each of extraNames()
  int glow = 0;                 // glowNames()
  Color paint = rgb(0x2a4a7a), trim = rgb(0xe8b030);
};

const std::vector<std::string>& chassisNames();
const std::vector<std::string>& bodyNames(Chassis c);
const std::vector<std::string>& gunNames(Chassis c);
const std::vector<std::string>& mountNames();
const std::vector<std::string>& gadgetNames();
const std::vector<std::string>& headNames();
const std::vector<std::string>& armNames();
const std::vector<std::string>& extraNames();
const std::vector<std::string>& glowNames();
void sizeRange(Chassis c, float& lo, float& hi);
void tidy(Machine& m);          // brings every number into range, so files from other people are safe to load

std::string writeMachine(const Machine& m);                  // a [machine id] block
std::vector<Machine> readMachines(const std::vector<DataBlock>& data, std::vector<std::string>& errors);

Machine randomMachine(uint32_t seed, int chassis = -1);      // -1: any frame
Machine mutateMachine(Machine m, uint32_t seed);

}  // namespace neo
