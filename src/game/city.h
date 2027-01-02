// The living city: passers-by, traffic, police, and what people think of the team.
// What there is to have is in assets/data/city.txt; game/city.cpp plays it.
#pragma once
#include <map>
#include <string>
#include <vector>
#include "core/datafile.h"
#include "core/math.h"

namespace neo {

// A step of the reputation, and what follows from being on it.
struct Standing { std::string id, name, text; float from = 0, wait = 25; int cars = 1, crew = 0; bool riot = false, hunt = false, fear = false, cheer = false; };
struct Deed { std::string text; float points = 0; };
struct Headline { std::string id; bool won = false, lost = false; float damage = 0; int saved = 0, hurt = 0; std::vector<std::string> text; };

struct CityRules {
  std::vector<Standing> standings;                        // from the lowest
  std::map<std::string, Deed> deeds;
  std::map<std::string, std::vector<std::string>> lines;  // by occasion: panic, help, thanks...
  std::vector<Headline> headlines;                        // the first that fits is printed
  const Standing& standing(float reputation) const;
  bool read(const DataBlock& b, std::vector<std::string>& errors);   // false: not a block of this kind
};

constexpr float kFreshReputation = 50;
constexpr float kCareFor = .9f, kDigOut = 2;   // seconds of standing by somebody hurt, or under rubble

// What a unit is doing as part of the city. None is everybody in the fight.
enum class Civic : uint8_t { None, Walker, Traffic, Officer, Patrol };   // Traffic: a car with its driver in it. Patrol: a police car on a call
struct Citizen {
  Civic role = Civic::None;
  int corner = -1;              // the pavement corner it is walking to, see cornerAt()
  float aside = 0;              // how far off the middle of the pavement it keeps
  float wait = 0;               // seconds of standing about; for a car, of not being able to move
  float panic = 0;              // seconds of running still to go
  float cheer = 0;
  float detour = 0;             // seconds of looking for a way round something; for a car, of using the other lane
  Vec3 danger;
  bool hunted = false;          // police: after the heroes
  // Down and hurt: helped up by whoever stands next to them for a moment.
  bool trapped = false;
  float care = 0, since = 0;
  // Cars. Headings are 0 to 3: east, south, west, north.
  int heading = 0, next = 0, ci = 0, cj = 0;   // where it is going, the turn after that, and the crossing in front
  bool turning = false;
  float push = 0;               // seconds of going first, after two cars have waited for each other
  float left = 0;               // seconds since its driver ran for it
  bool retired = false;         // off the map, and free to come back
};

// What one battle did to the city, for the screen and the front page.
struct CityTally {
  int saved = 0, hurt = 0;            // hurt: by the team
  float damage = 0, all = 0;          // millions of dollars: by the team, and by everybody
  struct Entry { std::string text; float points = 0, age = 0; int times = 1; };
  std::vector<Entry> recent;          // the last few deeds
  float before = kFreshReputation;    // reputation when it began
  float billed = 0;                   // how much of the damage has been held against the team
};
std::string dollars(float millions);  // "$1.4M", "$300K"

enum class Signal : uint8_t { EastWest, EastWestAmber, NorthSouth, NorthSouthAmber };
Signal signalAt(int i, int j, float time);

}  // namespace neo
