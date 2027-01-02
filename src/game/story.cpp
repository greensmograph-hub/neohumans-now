// Plays the story mission, a chapter at a time. Game::stage is the chapter, so a saved game only has to
// remember that number, the story's seed and which chapters went well: each sets up its own people.
#include <cstdio>
#include "game/game.h"

namespace neo {
namespace {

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
std::vector<std::string> names(const std::string& s) {
  std::vector<std::string> out;
  for (auto& w : split(s, ' ')) if (!w.empty()) out.push_back(w);
  return out;
}
constexpr float kInterlude = 5;   // seconds between one chapter won and the next

}  // namespace

StoryChapter readChapter(const DataBlock& b, std::vector<std::string>& errors) {
  StoryChapter c;
  c.id = b.id;
  auto bad = [&](const std::string& what) { errors.push_back(b.where + ": " + what); };
  for (auto& [whole, value] : b.values) {
    const auto part = split(value, '|');
    // wave_clean, say_rough, help_clean:lieutenant and so on.
    std::string key = whole;
    StoryChapter::When when;
    for (const char* how : {"_clean", "_rough"}) if (const size_t at = whole.find(how); at != std::string::npos) {
      key = whole.substr(0, at); when.clean = how[1] == 'c';
      if (const size_t colon = whole.find(':', at); colon != std::string::npos) when.part = whole.substr(colon + 1);
    }
    if (key == "title") c.title = value;
    else if (key == "part") c.part = value;
    else if (key == "objective") c.objective = value;
    else if (key == "fail") c.fail = value;
    else if (key == "goal") {
      if (value == "clear") c.goal = StoryChapter::Clear; else if (value == "destroy") c.goal = StoryChapter::Destroy;
      else if (value == "hold") c.goal = StoryChapter::Hold; else if (value == "stop") c.goal = StoryChapter::Stop; else bad("unknown goal '" + value + "'");
    } else if (key == "start") { if (!spot(value, c.start)) bad("start needs x, z"); }
    else if (key == "at") { if (!spot(value, c.at)) bad("at needs x, z"); }
    else if (key == "radius") c.radius = b.num(key);
    else if (key == "seconds") c.seconds = b.num(key);
    else if (key == "breach") c.breach = b.num(key);
    else if (key == "left") c.left = b.integer(key);
    else if (key == "march") { if (part.size() != 2 || !spot(part[1], c.marchFrom)) bad("march needs unit | x, z"); else c.march = part[0]; }
    else if (key == "targets") {
      for (auto& t : names(value)) {
        if (t == "relay") c.targets.push_back(PropType::Relay); else if (t == "generator") c.targets.push_back(PropType::Generator);
        else if (t == "power_cell") c.targets.push_back(PropType::PowerCell); else if (t == "terminal") c.targets.push_back(PropType::Terminal);
        else bad("unknown target '" + t + "'");
      }
    } else if (key == "group") {
      StoryChapter::Group g;
      if (part.size() != 2 || !spot(part[0], g.at)) bad("group needs x, z | units");
      else { g.who = names(part[1]); g.when = when; c.groups.push_back(g); }
    } else if (key == "parked") {
      StoryChapter::Group g;
      if (part.size() != 2 || !spot(part[0], g.at)) bad("parked needs x, z | machines");
      else { g.who = names(part[1]); c.parked.push_back(g); }
    } else if (key == "patrol") {
      StoryChapter::Group g;
      Vec3 to;
      if (part.size() != 3 || !spot(part[0], g.at) || !spot(part[1], to)) bad("patrol needs x, z | x, z | units");
      else { g.route = {g.at, to}; g.who = names(part[2]); g.when = when; c.groups.push_back(g); }
    } else if (key == "wave" || key == "help") {
      StoryChapter::Wave w;
      if (part.size() != 3 || !spot(part[1], w.at)) bad("wave needs seconds | x, z | units");
      else { w.after = float(std::atof(part[0].c_str())); w.who = names(part[2]); w.when = when; w.friends = key == "help"; c.waves.push_back(w); }
    } else if (key == "say") {
      if (part.size() != 2) bad("say needs seconds | words"); else c.lines.push_back({float(std::atof(part[0].c_str())), part[1], when});
    } else if (key == "civilians") {
      StoryChapter::Crowd w;
      if (part.size() != 2 || !spot(part[0], w.at)) bad("civilians needs x, z | how many"); else { w.count = std::atoi(part[1].c_str()); c.crowds.push_back(w); }
    } else bad("unknown key '" + key + "'");
  }
  // Written in any order, played by the clock.
  std::stable_sort(c.waves.begin(), c.waves.end(), [](auto& a, auto& b) { return a.after < b.after; });
  std::stable_sort(c.lines.begin(), c.lines.end(), [](auto& a, auto& b) { return a.after < b.after; });
  if (c.groups.empty() && c.waves.empty() && c.march.empty()) bad("a chapter needs enemies");
  return c;
}

void Game::startStory(const std::vector<std::string>& heroes, int chapter, float playedAlready, uint32_t clean) {
  story_ = true;
  storyClean = clean;
  chapter = std::clamp(chapter, 0, std::max(0, int(defs.story.size()) - 1));
  storyTime = playedAlready;
  const Vec3 start = defs.story.empty() ? Vec3{} : defs.story[size_t(chapter)].start;
  const std::vector<std::string> usual{"skylance", "big_monday", "quickstep", "madame_static"}, &team = heroes.empty() ? usual : heroes;
  for (int i = 0; i < int(team.size()); i++) spawn(team[size_t(i)], Team::Heroes, start + Vec3{float(i % 2) * 5 - 2.5f, 0, float(i / 2) * 3}, kPi);
  openChapter(chapter);
}

// A new chapter finds the team rested: patched up, back on their feet, powers ready.
void Game::restHeroes() {
  // Whoever was in a machine is put back in it afterwards, and it is patched up as well.
  std::vector<std::pair<UnitId, UnitId>> seats;
  for (auto& m : units) if (m.active && !m.down && m.machine() && m.team == Team::Heroes) {
    for (UnitId r : m.riders) if (!units[size_t(r)].minion) seats.push_back({r, m.id});
    m.vel = {};
    everyoneOut(m);
    rules->restore(m.combat);
  }
  for (auto& u : units) {
    if (!u.active || u.team != Team::Heroes || u.minion) continue;
    letGo(u);
    rules->renew(u.combat, {u.def->rules, int(u.team), u.pos});
    u.vitals = rules->vitals(u.combat);
    applyCareer(u);
    u.down = false; u.dazed = 0; u.pending = nullptr; u.act = Act::None; u.target = -1;
    u.orders.clear(); u.path.clear();
    setHeight(u, u.def->height);
  }
  for (auto& [who, in] : seats) climbIn(units[size_t(who)], units[size_t(in)]);
}

// The crew of a machine counts from the start, for when they get out.
void Game::countFoe(UnitId id) {
  chapterFoes_.push_back(id);
  for (UnitId r : units[size_t(id)].riders) chapterFoes_.push_back(r);
}

void Game::openChapter(int n) {
  stage = n; stageTime = 0;
  chapterFoes_.clear(); targets.clear(); markers.clear();
  // The fallen of earlier chapters cost time every tick, so those nobody is standing near go.
  for (auto& u : units) if (u.active && u.down && u.team != Team::Heroes)
    if (std::none_of(units.begin(), units.end(), [&](const Unit& h) { return h.team == Team::Heroes && distXZ(h.pos, u.pos) < 45; })) u.active = false;
  waveAt_ = lineAt_ = 0; breach_ = waveTime_ = 0; doneFor_ = -1; quarry = -1;
  radio.clear(); radioAge = 0; progress.clear();
  if (n >= int(defs.story.size())) return;
  // What happens this time depends on how it went before.
  now_ = defs.story[size_t(n)];
  fell_ = false;
  auto off = [&](const StoryChapter::When& w) {
    if (w.clean < 0) return false;
    int k = n - 1;
    if (!w.part.empty()) for (k = 0; k < int(defs.story.size()) && defs.story[size_t(k)].part != w.part;) k++;
    return (k >= 0 && k < n && (storyClean >> k & 1)) != (w.clean == 1);
  };
  auto cut = [&](auto& v) { v.erase(std::remove_if(v.begin(), v.end(), [&](auto& x) { return off(x.when); }), v.end()); };
  cut(now_.groups); cut(now_.waves); cut(now_.lines);
  const StoryChapter& c = now_;
  wakeCity(c.at, true);
  muster();
  talkIn_ = 9; challenge_ = -1;
  objective = c.objective;
  emit({Fx::Message, {}, {}, 1, {}, "#" + std::to_string(n + 1) + "  " + c.title});
  for (auto& g : c.groups) {
    const float yaw = rng.range(0.f, kTau);
    for (int i = 0; i < int(g.who.size()); i++) {
      const Vec3 off{float(i % 3) * 2.2f - 2.2f, 0, float(i / 3) * 2.2f};
      const UnitId id = spawn(g.who[size_t(i)], Team::Villains, g.at + off, yaw + rng.range(-.6f, .6f));
      if (Unit* u = unit(id)) { for (auto& r : g.route) u->patrol.push_back(r + off); countFoe(id); }
    }
  }
  for (auto& g : c.parked) for (size_t i = 0; i < g.who.size(); i++) spawn(g.who[i], Team::Civilians, g.at + Vec3{0, 0, float(i) * 7}, 0);
  if (!c.march.empty()) {
    const UnitDef* d = defs.find(c.march);
    const Team side = d && d->body.rfind("creature:", 0) == 0 ? Team::Monsters : Team::Villains;
    quarry = spawn(c.march, side, c.marchFrom, dirYaw(c.at - c.marchFrom));
    if (Unit* u = unit(quarry)) {
      u->marching = true; u->march = c.at; u->alert = Alert::Fighting;
      countFoe(quarry);
      emit({Fx::Roar, u->chest(), {}, u->scale.ratio, {}, {}, u->id});
    }
  }
  for (size_t i = 0; i < world.props.size(); i++) {
    const Prop& p = world.props[i];
    if (p.alive && std::find(c.targets.begin(), c.targets.end(), p.type) != c.targets.end() && distXZ(p.pos, c.at) <= c.radius) targets.push_back(int(i));
  }
  targetCount_ = int(targets.size());
  for (auto& crowd : c.crowds) for (int i = 0; i < crowd.count; i++) {
    const Vec3 p = crowd.at + Vec3{rng.range(-9.f, 9.f), 0, rng.range(-3.f, 3.f)};
    const UnitId id = spawn(rng.chance(.5f) ? "civilian_m" : "civilian_f", Team::Civilians, p, rng.range(0.f, kTau));
    if (Unit* u = unit(id)) u->sinceSeen = 99;
  }
}

void Game::tickStory() {
  if (defs.story.empty() || stage >= int(defs.story.size())) return;
  const StoryChapter& c = now_;
  storyTime += kTick;
  radioAge += kTick;
  for (auto& u : units) fell_ |= u.team == Team::Heroes && !u.minion && u.down;
  if (!standing()) { lose("Your whole team is down."); return; }

  if (doneFor_ >= 0) {   // won: a moment to look at what is left, then on
    if ((doneFor_ += kTick) >= kInterlude) { restHeroes(); openChapter(stage + 1); }
    return;
  }

  // Those who have broken and run are beaten too, so that nobody has to hunt the last one down.
  std::vector<const Unit*> foes;
  auto count = [&] {
    foes.clear();
    for (UnitId id : chapterFoes_) if (const Unit* u = unit(id); u && !u->down && hostile(Team::Heroes, u->team) && !(u->vitals.fleeing && !u->def->boss)) foes.push_back(u);
  };
  count();
  // The next wave does not keep a team waiting that has nobody left to fight.
  waveTime_ += kTick;
  if (waveAt_ < c.waves.size() && foes.empty()) waveTime_ = std::max(waveTime_, c.waves[waveAt_].after - 4);

  while (lineAt_ < c.lines.size() && waveTime_ >= c.lines[lineAt_].after) { radio = c.lines[lineAt_++].text; radioAge = 0; }
  while (waveAt_ < c.waves.size() && waveTime_ >= c.waves[waveAt_].after) {
    const StoryChapter::Wave& w = c.waves[waveAt_++];
    if (w.friends) {   // they fall in behind the first hero who can stand
      UnitId lead = -1;
      for (auto& u : units) if (lead < 0 && u.active && !u.down && u.team == Team::Heroes && !u.minion) lead = u.id;
      for (int i = 0; i < int(w.who.size()); i++) if (Unit* u = unit(spawn(w.who[size_t(i)], Team::Heroes, w.at + Vec3{float(i % 3) * 2.2f - 2.2f, 0, float(i / 3) * 2.2f}, 0))) { u->minion = true; u->leader = lead; u->rank = i; }
      continue;
    }
    for (int i = 0; i < int(w.who.size()); i++) {
      const UnitId id = spawn(w.who[size_t(i)], Team::Villains, w.at + Vec3{float(i % 3) * 2.2f - 2.2f, 0, float(i / 3) * 2.2f}, dirYaw(c.at - w.at));
      if (Unit* u = unit(id)) {
        countFoe(id);
        u->alert = Alert::Fighting;
        if (c.goal == StoryChapter::Hold) { u->marching = true; u->march = c.at; }
        else u->target = nearestEnemy(*u, 500, false);
      }
    }
    if (const UnitId last = chapterFoes_.empty() ? -1 : chapterFoes_.back(); last >= 0) emit({Fx::Alerted, w.at + Vec3{0, 3, 0}, {}, 1, {}, "!", last});
  }

  count();

  char buf[96] = "";
  markers.clear();
  bool done = false;
  switch (c.goal) {
    case StoryChapter::Clear: {
      done = waveAt_ == c.waves.size() && int(foes.size()) <= c.left;
      const int over = std::max(0, int(foes.size()) - c.left);
      if (over || waveAt_ == c.waves.size()) std::snprintf(buf, sizeof buf, "%d to go%s", over, waveAt_ < c.waves.size() ? ", and more coming" : "");
      else std::snprintf(buf, sizeof buf, "More are on the way");
      // One marker for each knot of them, so that the next fight is easy to find.
      for (const Unit* f : foes) if (std::none_of(markers.begin(), markers.end(), [&](const Marker& m) { return distXZ(m.at, f->pos) < 18; })) markers.push_back({f->pos});
      break;
    }
    case StoryChapter::Destroy: {
      targets.erase(std::remove_if(targets.begin(), targets.end(), [&](int i) { return !world.props[size_t(i)].alive; }), targets.end());
      for (int i : targets) markers.push_back({world.props[size_t(i)].pos});
      done = targets.empty() && waveAt_ == c.waves.size() && int(foes.size()) <= c.left;
      // The screen puts the player's own key in place of {smash}.
      if (!targets.empty()) std::snprintf(buf, sizeof buf, "Wrecked %d of %d: press {smash}, then click one", targetCount_ - int(targets.size()), targetCount_);
      else {
        for (const Unit* f : foes) markers.push_back({f->pos});
        std::snprintf(buf, sizeof buf, "All wrecked. Clear the yard: %d to go", std::max(0, int(foes.size()) - c.left));
      }
      break;
    }
    case StoryChapter::Hold: {
      int inside = 0;
      bool held = false;
      for (const Unit* f : foes) inside += distXZ(f->pos, c.at) < c.radius;
      for (auto& u : units) held |= u.active && !u.down && u.team == Team::Heroes && distXZ(u.pos, c.at) < c.radius + 4;
      breach_ = inside && !held ? breach_ + kTick : std::max(0.f, breach_ - kTick * .5f);
      markers.push_back({c.at, c.radius, true});
      if (breach_ >= c.breach) { lose(c.fail); return; }
      const int left = std::max(0, int(std::ceil(c.seconds - stageTime)));
      if (inside && !held) std::snprintf(buf, sizeof buf, "OVERRUN! Get back there: %d s", int(std::ceil(c.breach - breach_)));
      else std::snprintf(buf, sizeof buf, "Help arrives in %d:%02d", left / 60, left % 60);
      done = stageTime >= c.seconds || (waveAt_ == c.waves.size() && foes.empty());
      break;
    }
    case StoryChapter::Stop: {
      // Stopped the car? Then whoever was at the wheel goes on, on foot.
      if (const Unit& car = units[size_t(std::max(quarry, 0))]; quarry >= 0 && car.machine() && (car.down || car.riders.empty() || car.team == Team::Heroes)) if (Unit* d = car.lastDriver >= 0 ? unit(car.lastDriver) : nullptr; d && !d->down && hostile(Team::Heroes, d->team)) {
        quarry = d->id;
        d->marching = true; d->march = c.at; d->alert = Alert::Fighting;
      }
      const Unit* q = unit(quarry);
      const bool standing = q && !q->down;
      done = !standing && waveAt_ == c.waves.size() && int(foes.size()) <= c.left;
      if (standing) {
        const float to = distXZ(q->pos, c.at) - c.radius;
        markers = {{q->pos, q->radius() + 2}, {c.at, c.radius, true}};
        if (to <= 0) { lose(c.fail); return; }
        std::snprintf(buf, sizeof buf, "%s is %d m from its target", q->def->name.c_str(), int(to));
      } else {
        for (const Unit* f : foes) markers.push_back({f->pos});
        const int over = std::max(0, int(foes.size()) - c.left);
        if (over || waveAt_ == c.waves.size()) std::snprintf(buf, sizeof buf, "Mop up: %d to go", over); else std::snprintf(buf, sizeof buf, "More are on the way");
      }
      break;
    }
  }
  progress = buf;
  if (!done) return;
  if (!fell_) storyClean |= 1u << stage;
  markers.clear(); targets.clear(); progress.clear(); quarry = -1;
  if (stage + 1 >= int(defs.story.size())) {
    stage++;
    outcome = Outcome::Won;
    objective = "The city is safe";
    emit({Fx::Message, {}, {}, 1, {}, "VICTORY!"});
    return;
  }
  doneFor_ = 0;
  settle(true);
  objective = "Chapter clear";
  emit({Fx::Message, {}, {}, 1, {}, "CHAPTER CLEAR"});
}

void Game::lose(const std::string& why) {
  outcome = Outcome::Lost;
  progress.clear(); markers.clear();
  defeat = why;
  objective = why;
  emit({Fx::Message, {}, {}, 1, {}, "THE CITY FALLS"});
}

}  // namespace neo
