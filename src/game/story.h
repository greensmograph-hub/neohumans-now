// The story: a chain of chapters, each a place, who is there and what has to happen. Read from
// assets/data/story.txt; game/story.cpp plays it.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "core/datafile.h"
#include "core/math.h"

namespace neo {

enum class PropType : uint8_t;   // world/world.h

struct StoryChapter {
  enum Goal { Clear, Destroy, Hold, Stop };
  struct Group { Vec3 at; std::vector<std::string> who; std::vector<Vec3> route; };   // route: a patrol
  struct Wave { float after = 0; Vec3 at; std::vector<std::string> who; };
  struct Line { float after = 0; std::string text; };
  struct Crowd { Vec3 at; int count = 0; };
  std::string id, title, objective, fail;   // fail: what the defeat screen says
  Goal goal = Clear;
  Vec3 start, at;                           // where the heroes begin when loaded here; the place that matters
  float radius = 12, seconds = 0, breach = 20;
  int left = 0;                             // how many of this chapter's enemies may still stand
  std::string march;                        // Stop: the unit that walks to `at`
  Vec3 marchFrom;
  std::vector<PropType> targets;            // Destroy: what has to go, within radius of `at`
  std::vector<Group> groups, parked;        // parked: empty machines
  std::vector<Wave> waves;
  std::vector<Line> lines;
  std::vector<Crowd> crowds;
};

StoryChapter readChapter(const DataBlock& b, std::vector<std::string>& errors);

}  // namespace neo
