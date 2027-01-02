// The tutorial on the street: plays the lessons of one part of assets/data/lessons.txt in order.
// Game::stage is the lesson within the part. What only the screen can know (the camera was moved, a hero
// was picked) arrives as Command::Did; everything else is noticed here or where it happens, by did().
#include <algorithm>
#include <cstdio>
#include "game/game.h"

namespace neo {
namespace {
constexpr float kPraise = 1.8f;   // seconds between one lesson done and the next
constexpr int kMostAgain = 6;     // times that enemies come back while there is still something to try on them

std::vector<std::string> split(const std::string& s, char by) {
  std::vector<std::string> out;
  for (size_t at = 0, c; at <= s.size(); at = c + 1) { c = std::min(s.find(by, at), s.size()); out.push_back(trim(s.substr(at, c - at))); }
  return out;
}
bool spot(const std::string& s, Vec3& out) {
  float x = 0, z = 0;
  if (std::sscanf(s.c_str(), "%f , %f", &x, &z) != 2) return false;
  out = {x, kCityLevel, z};
  return true;
}
// What can be asked for, and who notices it.
const char* const kStreet[] = {"pan", "zoom", "pick", "all", "pause", "plan", "go",                                   // the client
                               "attack", "cross", "power", "caster", "lift", "throw", "board", "break",              // where it happens
                               "reach", "beat", "rescue"};                                                          // tickTraining
const char* const kMap[] = {"look", "hire", "project", "send", "night", "battle"};                                   // src/warmap
}  // namespace

Lesson readLesson(const DataBlock& b, std::vector<std::string>& errors) {
  Lesson l;
  l.id = b.id;
  auto bad = [&](const std::string& what) { errors.push_back(b.where + ": " + what); };
  for (auto& [key, value] : b.values) {
    const auto part = split(value, '|');
    if (key == "part") l.part = value;
    else if (key == "title") l.title = value;
    else if (key == "text") l.text += (l.text.empty() ? "" : " ") + value;
    else if (key == "point") l.point = value;
    else if (key == "hurt") l.hurt = value;
    else if (key == "radius") l.radius = b.num(key);
    else if (key == "start") { if (!spot(value, l.start)) bad("start needs x, z"); }
    else if (key == "at") { l.place = spot(value, l.at); if (!l.place) bad("at needs x, z"); }
    else if (key == "task") {
      if (part.size() != 3) { bad("task needs what | how many | words"); continue; }
      l.tasks.push_back({part[0], part[2], std::atoi(part[1].c_str())});
    } else if (key == "group" || key == "parked") {
      Lesson::Group g;
      if (part.size() != 2 || !spot(part[0], g.at)) { bad(key + " needs x, z | units"); continue; }
      for (auto& w : split(part[1], ' ')) if (!w.empty()) g.who.push_back(w);
      (key == "group" ? l.groups : l.parked).push_back(g);
    } else bad("unknown key '" + key + "'");
  }
  if (l.part.empty() || l.title.empty() || l.text.empty()) bad("a lesson needs a part, a title and a text");
  auto known = [&](auto& list, const std::string& what) { return std::any_of(std::begin(list), std::end(list), [&](const char* k) { return what == k; }); };
  for (auto& t : l.tasks) {
    if (!(l.part == "campaign" ? known(kMap, t.what) : known(kStreet, t.what))) bad("unknown task '" + t.what + "'");
    if (t.what == "reach" && !l.place) bad("reach needs a place: at = x, z");
    if (t.what == "beat" && l.groups.empty()) bad("beat needs a group");
    if (t.what == "rescue" && l.hurt.empty()) bad("rescue needs somebody hurt");
    if (t.need < 1 && t.what != "beat") bad("task " + t.what + " needs a number above 0");
  }
  return l;
}

bool LessonState::did(const std::string& what, int times) {
  bool counted = false;
  for (size_t i = 0; i < got.size(); i++) if (const auto& t = lesson->tasks[i]; t.what == what && got[i] < t.need) { got[i] = std::min(t.need, got[i] + times); counted = true; }
  return counted;
}
void LessonState::reached(const std::string& what, int n) { for (size_t i = 0; i < got.size(); i++) if (lesson->tasks[i].what == what) got[i] = std::max(got[i], std::min(n, lesson->tasks[i].need)); }
bool LessonState::wants(const std::string& what) const { for (size_t i = 0; i < got.size(); i++) if (lesson->tasks[i].what == what && got[i] < lesson->tasks[i].need) return true; return false; }
bool LessonState::done() const {
  if (got.empty()) return false;
  for (size_t i = 0; i < got.size(); i++) if (got[i] < lesson->tasks[i].need) return false;
  return true;
}

void Game::startTraining(const std::string& part) {
  training_ = true;
  for (auto& l : defs.lessons) if (l.part == part) course_.push_back(l);
  if (course_.empty()) return;
  const char* const team[] = {"skylance", "big_monday", "quickstep", "madame_static"};
  for (int i = 0; i < 4; i++) spawn(team[i], Team::Heroes, course_[0].start + Vec3{float(i % 2) * 5 - 2.5f, 0, float(i / 2) * 3}, kPi);
  talkIn_ = 0;   // nobody talks over the teacher
  // "beat | 0" is everybody the lesson brings.
  for (auto& l : course_) { int n = 0; for (auto& g : l.groups) n += int(g.who.size()); for (auto& t : l.tasks) if (t.need < 1) t.need = n; }
  openLesson(0);
}

void Game::openLesson(int n) {
  stage = n; stageTime = 0;
  doneFor_ = -1; again_ = 0; patient_ = -1;
  casters_.clear(); markers.clear(); progress.clear();
  const Lesson& l = course_[size_t(n)];
  lesson.open(l);
  objective = l.title;
  // Nobody is left over from the last lesson, and everybody is fit for this one.
  for (UnitId id : chapterFoes_) if (Unit& u = units[size_t(id)]; u.team != Team::Heroes) u.active = false;
  chapterFoes_.clear();
  if (std::any_of(units.begin(), units.end(), [](const Unit& u) { return u.team == Team::Heroes && u.def->hero && (u.down || u.vitals.health < u.vitals.maxHealth * .99f || u.vitals.energy < u.vitals.maxEnergy * .6f); })) restHeroes();
  bringFoes(l);
  for (auto& g : l.parked) for (size_t i = 0; i < g.who.size(); i++) spawn(g.who[i], Team::Civilians, g.at + Vec3{0, 0, float(i) * 7}, 0);
  if (!l.hurt.empty()) for (auto& u : units) if (u.active && u.team == Team::Heroes && u.def->id == l.hurt) {
    patient_ = u.id;
    u.pos = u.prevPos = u.home = world.nav.nearestWalkable(l.at, u.radius());   // away from the others, or they would help at once
    u.move = Move::Ground; u.vel = {};
    rules->place(u.combat, u.pos, u.yaw, false, false, 0);
    rules->worldDamage(u.combat, -1, 1e5f);
  }
}

void Game::bringFoes(const Lesson& l) {
  for (auto& g : l.groups) for (size_t i = 0; i < g.who.size(); i++) {
    const UnitId id = spawn(g.who[i], Team::Villains, g.at + Vec3{float(i % 3) * 2.2f - 2.2f, 0, float(i / 3) * 2.2f}, rng.range(0.f, kTau));
    if (id >= 0) chapterFoes_.push_back(id);
  }
}

void Game::did(const std::string& what, UnitId who) {
  if (!training_ || outcome != Outcome::Playing || course_.empty() || doneFor_ >= 0) return;
  if (who >= 0 && (who >= int(units.size()) || units[size_t(who)].team != Team::Heroes)) return;
  if (what == "next") { doneFor_ = kPraise; return; }   // read, or skipped
  lesson.did(what);
  if (what == "power" && std::find(casters_.begin(), casters_.end(), who) == casters_.end()) { casters_.push_back(who); lesson.did("caster"); }
}

void Game::tickTraining() {
  if (course_.empty()) return;
  if (doneFor_ >= 0) {
    if ((doneFor_ += kTick) < kPraise) return;
    if (stage + 1 < int(course_.size())) { openLesson(stage + 1); return; }
    markers.clear();
    outcome = Outcome::Won;
    objective = "Well done";
    return;
  }
  if (!standing()) {
    emit({Fx::Message, {}, {}, 1, {}, "ONCE MORE"});
    const auto had = lesson.got;
    openLesson(stage);
    if (lesson.lesson->hurt.empty()) lesson.got = had;
    return;
  }
  const Lesson& l = *lesson.lesson;
  // Lying there for too long would be the end of them. Here it is not.
  if (Unit* p = unit(patient_)) {
    if (stageTime > 1 && !p->down) did("rescue");
    else if (p->down && p->vitals.bleedOut <= 1 && stageTime > 1) { rules->renew(p->combat, {p->def->rules, int(p->team), p->pos}); rules->worldDamage(p->combat, -1, 1e5f); stageTime = 0; }
  }
  int here = 0, beaten = 0;
  for (auto& u : units) here += u.active && !u.down && u.team == Team::Heroes && distXZ(u.pos, l.at) < l.radius;
  if (l.place) lesson.reached("reach", here);
  std::vector<const Unit*> foes;
  for (UnitId id : chapterFoes_) { const Unit& u = units[size_t(id)]; if (!u.active || u.down || u.vitals.fleeing || u.team != Team::Villains) beaten++; else foes.push_back(&u); }
  lesson.reached("beat", beaten);
  if (lesson.done()) { doneFor_ = 0; markers.clear(); return; }
  // Some are beaten before the player has tried what the lesson is about. More come, for a while.
  if (foes.empty() && !l.groups.empty()) {
    if ((waveTime_ += kTick) > 2.5f && again_ < kMostAgain) { waveTime_ = 0; again_++; chapterFoes_.clear(); bringFoes(l); }
  } else waveTime_ = 0;

  markers.clear();
  if (l.place && (lesson.wants("reach") || lesson.wants("cross"))) markers.push_back({l.at, l.radius});
  for (const Unit* f : foes) if (std::none_of(markers.begin(), markers.end(), [&](const Marker& m) { return distXZ(m.at, f->pos) < 18; })) markers.push_back({f->pos});
  if (lesson.wants("rescue")) if (const Unit* p = unit(patient_)) markers.push_back({p->pos, 2.8f, true});
  if (lesson.wants("board")) for (auto& u : units) if (u.active && u.empty() && !u.down && u.citizen.role == Civic::None) { markers.push_back({u.pos, 4, true}); break; }
  if (lesson.wants("lift")) for (auto& u : units) if (u.active && !u.down && u.team == Team::Heroes && u.def->id == "big_monday" && !held(u)) {
    if (const int i = nearestLiftable(u, 30, .8f); i >= 0) markers.push_back({world.props[size_t(i)].pos, 3.2f, true});
  }
}

}  // namespace neo
