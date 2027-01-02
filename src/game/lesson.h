// The tutorial: short lessons, each a page of words and a list of things to do before the next one.
// Read from assets/data/lessons.txt. game/training.cpp plays the parts fought on the street; the part
// called "campaign" is shown on the map by src/warmap.
#pragma once
#include <string>
#include <utility>
#include <vector>
#include "core/datafile.h"
#include "core/math.h"

namespace neo {

struct Lesson {
  struct Task { std::string what, label; int need = 1; };   // need 0: all of the lesson's enemies
  struct Group { Vec3 at; std::vector<std::string> who; };
  std::string id, part, title, text;
  std::string point;                    // what to light up on the screen: cards, powers, speed or map
  std::vector<Task> tasks;              // none: a page to read
  Vec3 start, at;                       // start: where the heroes begin a part. at: the place to go to
  bool place = false;                   // whether there is one
  float radius = 6;
  std::vector<Group> groups, parked;    // enemies, and empty machines
  std::string hurt;                     // the hero who is down when it begins
};

Lesson readLesson(const DataBlock& b, std::vector<std::string>& errors);

// How far somebody is with one lesson.
struct LessonState {
  const Lesson* lesson = nullptr;
  std::vector<int> got;                 // by task
  void open(const Lesson& l) { lesson = &l; got.assign(l.tasks.size(), 0); }
  bool did(const std::string& what, int times = 1);   // true when it was asked for and still missing
  void reached(const std::string& what, int n);       // for what is counted afresh every time; keeps the most
  bool wants(const std::string& what) const;          // asked for and not done yet
  bool done() const;                                  // never for a page to read: that takes "next"
};

}  // namespace neo
