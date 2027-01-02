// The story mission: a chain of chapters, each a place, who is there and what has to happen. Made up by
// src/saga from the [scene] blocks of assets/data/saga.txt; game/story.cpp plays it.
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
  // Some things happen only when the chapter before, or the one named, went well (1) or badly (0).
  struct When { int clean = -1; std::string part; };
  struct Group { Vec3 at; std::vector<std::string> who; std::vector<Vec3> route; When when; };   // route: a patrol
  struct Wave { float after = 0; Vec3 at; std::vector<std::string> who; When when; bool friends = false; };
  struct Line { float after = 0; std::string text; When when; };
  struct Crowd { Vec3 at; int count = 0; };
  std::string id, part, title, objective, fail;   // fail: what the defeat screen says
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
