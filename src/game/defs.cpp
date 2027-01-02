#include <cstdlib>
#include "game/defs.h"
#include "saga/saga.h"
#include "world/world.h"

namespace neo {

static TravelStyle readStyle(const DataBlock& b, std::vector<std::string>& errors) {
  static const std::pair<const char*, Motion> motions[] = {{"leap", Motion::Leap}, {"flip", Motion::Flip}, {"swing", Motion::Swing}, {"surf", Motion::Surf},
                                                           {"teleport", Motion::Teleport}, {"sprint", Motion::Sprint}, {"jet", Motion::Jet},
                                                           {"hover", Motion::Hover}, {"burrow", Motion::Burrow}, {"roll", Motion::Roll}};
  TravelStyle s;
  s.id = b.id;
  s.name = b.str("name", b.id);
  const std::string m = b.str("motion");
  bool known = false;
  for (auto& [n, v] : motions) if (m == n) { s.motion = v; known = true; }
  if (!known) errors.push_back(b.where + ": unknown motion '" + m + "'");
  s.rule = b.str("rule");
  s.speed = b.num("speed", s.speed); s.accel = b.num("accel", s.accel); s.range = b.num("range", s.range); s.minTrip = b.num("min_trip", s.minTrip);
  s.height = b.num("height", s.height); s.turn = b.num("turn", s.turn); s.burst = b.flag("burst"); s.color = b.color("color", s.color);
  s.fx = b.str("fx"); s.start = b.str("start"); s.land = b.str("land");
  if (s.speed <= 0 || s.accel <= 0 || s.range <= 0) errors.push_back(b.where + ": speed, accel and range must be above 0");
  return s;
}

Defs loadDefs(const std::string& folder, std::vector<std::string>& errors) {
  auto data = loadData(folder + "/travel.txt", errors);
  for (auto& b : loadData(folder + "/units.txt", errors)) data.push_back(b);
  for (const char* more : {"/lessons.txt", "/team.txt", "/city.txt", "/habitats.txt"}) for (auto& b : loadData(folder + more, errors)) data.push_back(b);
  Defs d = loadDefs(data, errors);
  d.book = loadData(folder + "/saga.txt", errors);
  castStory(d, 7, errors);
  return d;
}

void addUnit(Defs& d, const DataBlock& b, std::vector<std::string>& errors) {
  UnitDef u;
  if (const std::string* base = b.find("like")) {  // start from another unit
    if (auto* o = d.find(*base)) u = *o; else errors.push_back(b.where + ": unit '" + *base + "' is not defined yet");
  }
  u.id = b.id;
  u.name = b.str("name", u.name.empty() ? b.id : u.name);
  u.role = b.str("role", u.role);
  u.body = b.str("body", u.body);
  u.height = b.num("height", u.height); u.density = b.num("density", u.density);
  u.hero = b.flag("hero", u.hero); u.boss = b.flag("boss", u.boss); u.civilian = b.flag("civilian", u.civilian);
  if (b.find("travel")) {
    u.travel.clear();
    for (auto& t : b.list("travel")) {
      if (t == "run" || t == "fly") continue;   // on foot, or by its own wings
      if (auto i = d.styles.find(t); i != d.styles.end()) u.travel.push_back(i->second); else errors.push_back(b.where + ": unknown travel style '" + t + "'");
    }
  }
  u.speed = b.num("speed", u.speed); u.accel = b.num("accel", u.accel); u.turn = b.num("turn", u.turn);
  u.flies = b.flag("flies", u.flies); u.hover = b.flag("hover", u.hover);
  u.flySpeed = b.num("fly_speed", u.flySpeed); u.flyAccel = b.num("fly_accel", u.flyAccel); u.flyTurn = b.num("fly_turn", u.flyTurn); u.cruise = b.num("cruise", u.cruise);
  u.swims = b.flag("swims", u.swims); u.swimSpeed = b.num("swim_speed", u.swimSpeed);
  u.hull = b.flag("hull", u.hull); u.aquatic = b.flag("aquatic", u.aquatic) || u.hull; u.waterRun = b.flag("water_run", u.waterRun);
  u.swimAccel = b.num("swim_accel", u.swimAccel > 0 ? u.swimAccel : u.swimSpeed * 1.6f); u.swimTurn = b.num("swim_turn", u.swimTurn > 0 ? u.swimTurn : 5);
  u.draught = std::clamp(b.num("draught", u.draught), .1f, .95f); u.dive = b.num("dive", u.dive);
  u.length = b.num("length", u.length); u.beam = b.num("beam", u.beam); u.spine = b.integer("spine", u.spine);
  u.seats = b.integer("seats", u.seats);
  if (b.find("crew")) u.crew = b.list("crew");
  if (const std::string* how = b.find("drive")) {
    if (*how == "wheels") u.drive = Drive::Wheels; else if (*how == "tracks") u.drive = Drive::Tracks; else if (*how == "legs") u.drive = Drive::Legs;
    else errors.push_back(b.where + ": drive is wheels, tracks or legs");
  }
  u.builder = b.num("builder", u.builder);
  u.turnCircle = b.num("turn_circle", u.turnCircle); u.grip = b.num("grip", u.grip); u.crush = b.num("crush", u.crush); u.open = b.flag("open", u.open);
  if (const auto at = b.list("seat"); at.size() == 3) u.seat = {float(std::atof(at[0].c_str())), float(std::atof(at[1].c_str())), float(std::atof(at[2].c_str()))};
  if (const std::string* what = b.find("parked")) {
    u.parked = -1;
    for (int i = 0; i < int(PropType::Count); i++) if (*what == propDef(PropType(i)).name) u.parked = i;
    if (u.parked < 0 && !what->empty()) errors.push_back(b.where + ": there is no prop called '" + *what + "'");
  }
  if (u.seats > 0) u.swims = false;
  if (u.drive != Drive::Legs && (u.seats <= 0 || u.length <= 0 || u.beam <= 0)) errors.push_back(b.where + ": wheels and tracks need seats, a length and a beam");
  u.sight = b.num("sight", u.sight); u.sightAngle = b.num("sight_angle", u.sightAngle);
  u.rules = b.str("rules", u.rules);
  u.basic = b.str("basic", u.basic);
  u.personality = b.str("personality", u.personality);
  if (b.find("powers")) u.powers = b.list("powers");
  if (u.powers.size() > 4) { errors.push_back(b.where + ": at most four powers"); u.powers.resize(4); }
  DataBlock look = u.look;
  for (auto& kv : b.values) { bool found = false; for (auto& o : look.values) if (o.first == kv.first) { o.second = kv.second; found = true; } if (!found) look.values.push_back(kv); }
  look.id = b.id;
  u.look = look;
  if (u.height <= 0 || u.rules.empty()) errors.push_back(b.where + ": a unit needs a height above 0 and a rules unit");
  d.units[u.id] = u;
}

Defs loadDefs(const std::vector<DataBlock>& data, std::vector<std::string>& errors) {
  Defs d;
  for (auto& b : data) {
    if (b.type == "unit") { addUnit(d, b, errors); continue; }
    if (b.type == "style") { d.styles[b.id] = readStyle(b, errors); continue; }
    if (b.type == "lesson") { d.lessons.push_back(readLesson(b, errors)); continue; }
    if (d.team.read(b, errors) || d.city.read(b, errors) || readHabitat(b, d.habitats, errors)) continue;
    errors.push_back(b.where + ": unknown block type '" + b.type + "'");
  }
  for (auto& [id, u] : d.units) {
    if (int(u.crew.size()) > u.seats) errors.push_back("unit " + id + ": more crew than seats");
    for (auto& c : u.crew) if (const UnitDef* who = d.find(c); !who || who->seats > 0) errors.push_back("unit " + id + ": crew '" + c + "' is not somebody who can drive");
  }
  for (auto& l : d.lessons) {
    for (auto* list : {&l.groups, &l.parked}) for (auto& g : *list) for (auto& id : g.who) if (!d.find(id)) errors.push_back("lesson " + l.id + ": there is no unit '" + id + "'");
    if (!l.hurt.empty() && !d.find(l.hurt)) errors.push_back("lesson " + l.id + ": there is no unit '" + l.hurt + "'");
  }
  // A single hero made in the creator is read without the rest, so this asks only a whole set of data.
  if (!d.team.personalities.empty()) {
    for (auto& [id, u] : d.units) if (!u.personality.empty() && !d.team.personality(u.personality)) errors.push_back("unit " + id + ": there is no personality '" + u.personality + "'");
    for (auto& c : d.team.crews) for (auto& id : c.units) if (!d.find(id)) errors.push_back("crew " + c.id + ": there is no unit '" + id + "'");
    for (auto& [id, w] : d.team.wounds) if (!w.becomes.empty() && !d.team.wounds.count(w.becomes)) errors.push_back("wound " + id + ": there is no wound '" + w.becomes + "'");
    for (auto& t : d.team.talks) for (auto& l : t.lines) if (l.first.rfind("hero:", 0) != 0 && !d.find(l.first)) errors.push_back("talk " + t.id + ": there is no unit '" + l.first + "'");
  }
  return d;
}

bool castStory(Defs& d, uint32_t seed, std::vector<std::string>& errors) {
  if (d.storySeed == seed && !d.story.empty()) return true;
  const size_t before = errors.size();
  std::vector<StoryChapter> made;
  std::string name;
  for (auto& b : castMission(d.book, seed)) {
    if (b.type == "unit") { if (!d.find(b.id)) addUnit(d, b, errors); }
    else if (b.type == "series") name = b.str("name");
    else made.push_back(readChapter(b, errors));
  }
  for (auto& c : made) {
    std::vector<std::string> who = c.march.empty() ? std::vector<std::string>{} : std::vector<std::string>{c.march};
    for (auto* list : {&c.groups, &c.parked}) for (auto& g : *list) who.insert(who.end(), g.who.begin(), g.who.end());
    for (auto& w : c.waves) who.insert(who.end(), w.who.begin(), w.who.end());
    for (auto& id : who) if (!d.find(id)) errors.push_back("scene " + c.id + ": there is no unit '" + id + "'");
  }
  d.story = std::move(made); d.storyName = name; d.storySeed = seed;
  return errors.size() == before;
}

}  // namespace neo
