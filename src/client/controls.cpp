// Mouse and keyboard. Selection, groups and the minimap work as in Command & Conquer; sneaking,
// sight cones and per-hero skills as in Commandos; pausing to give orders as in Freedom Force.
#include <cctype>
#include "client/client.h"

namespace neo {

const char* keyName(Key k) {
  switch (k) {
    case Key::A: return "A"; case Key::B: return "B"; case Key::C: return "C"; case Key::D: return "D";
    case Key::E: return "E"; case Key::F: return "F"; case Key::G: return "G"; case Key::H: return "H";
    case Key::I: return "I"; case Key::J: return "J"; case Key::K: return "K"; case Key::L: return "L";
    case Key::M: return "M"; case Key::N: return "N"; case Key::O: return "O"; case Key::P: return "P";
    case Key::Q: return "Q"; case Key::R: return "R"; case Key::S: return "S"; case Key::T: return "T";
    case Key::U: return "U"; case Key::V: return "V"; case Key::W: return "W"; case Key::X: return "X";
    case Key::Y: return "Y"; case Key::Z: return "Z";
    case Key::Num0: return "0"; case Key::Num1: return "1"; case Key::Num2: return "2"; case Key::Num3: return "3";
    case Key::Num4: return "4"; case Key::Num5: return "5"; case Key::Num6: return "6"; case Key::Num7: return "7";
    case Key::Num8: return "8"; case Key::Num9: return "9";
    case Key::Space: return "Space"; case Key::Tab: return "Tab"; case Key::Enter: return "Enter";
    case Key::Escape: return "Esc"; case Key::Left: return "Left"; case Key::Right: return "Right";
    case Key::Up: return "Up"; case Key::Down: return "Down";
    case Key::LBracket: return "["; case Key::RBracket: return "]";
    case Key::Minus: return "-"; case Key::Equals: return "=";
    case Key::Comma: return ","; case Key::Period: return ".";
    case Key::Backspace: return "Back"; case Key::Quote: return "'";
    case Key::F1: return "F1"; case Key::F2: return "F2"; case Key::F3: return "F3"; case Key::F4: return "F4";
    case Key::F5: return "F5"; case Key::F6: return "F6"; case Key::F7: return "F7"; case Key::F8: return "F8";
    case Key::F9: return "F9"; case Key::F10: return "F10"; case Key::F11: return "F11"; case Key::F12: return "F12";
    case Key::CapsLock: return "Caps"; case Key::Shift: return "Shift"; case Key::Ctrl: return "Ctrl"; case Key::Alt: return "Alt"; case Key::Cmd: return "Cmd";
    default: return "None";
  }
}

Key keyFromName(const std::string& name) {
  std::string low = name;
  for (char& c : low) c = char(std::tolower(static_cast<unsigned char>(c)));
  for (int i = 1; i < int(Key::Count); i++) {
    std::string kn = keyName(Key(i));
    for (char& c : kn) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (kn == low) return Key(i);
  }
  return Key::None;
}

const char* actionId(Action a) {
  static constexpr const char* kIds[] = {
      "power_1", "power_2", "power_3", "power_4",
      "attack_move", "force_fire", "grab_throw", "put_down",
      "stop", "hold", "crouch_land", "sight_cones",
      "pause", "next_hero", "select_all", "center_hero", "toggle_map",
      "cam_left", "cam_right", "cam_up", "cam_down",
      "rotate_left", "rotate_right",
      "speed_down", "speed_up",
      "mute", "vol_down", "vol_up",
      "help", "options",
      "minions", "call_minions", "level_up", "board"};
  return kIds[int(a)];
}

const char* actionLabel(Action a) {
  static constexpr const char* kLabels[] = {
      "Power 1", "Power 2", "Power 3", "Power 4",
      "Attack-move", "Smash / Force fire", "Grab / Throw", "Put down",
      "Stop", "Hold position", "Sneak / Land / Dive", "Enemy sight cones",
      "Pause", "Next hero", "Select entire team", "Center on hero", "Toggle map zoom",
      "Camera left", "Camera right", "Camera up", "Camera down",
      "Rotate camera left", "Rotate camera right",
      "Slower speed", "Faster speed",
      "Mute sound", "Volume down", "Volume up",
      "Toggle help", "Options menu",
      "Select minions", "Call minions back", "Choose a perk", "Get in / Get out"};
  return kLabels[int(a)];
}

Unit* Client::lead() { return active_ < int(selected_.size()) ? game_->unit(selected_[size_t(active_)]) : nullptr; }

bool Client::groundAt(float x, float y, Vec3& out) const {
  Vec3 o, d;
  r_->pickRay({x, y}, o, d);
  const World& w = game_->world;
  RayHit h = w.raycast(o, d, 400);
  if (h.hit) out = h.pos;
  // The water hides its bed, so a click there means the surface.
  const float level = h.hit ? w.waterSurface(out.x, out.z) : 0;
  if (h.hit && out.y < level && d.y < -.01f) out += d * ((level - out.y) / d.y);
  return h.hit;
}

UnitId Client::unitAt(float x, float y, bool enemiesOnly, bool heroesOnly) const {
  UnitId best = -1;
  float bd = 1e9f;
  for (auto& u : game_->units) {
    if (!u.active || u.down || (enemiesOnly && !hostile(Team::Heroes, u.team)) || (heroesOnly && u.team != Team::Heroes)) continue;
    const Vec2 feet = r_->project(u.pos), head = r_->project(u.pos + Vec3{0, u.height, 0});
    // Distance to the body's line on screen, with a generous margin for small figures.
    const Vec2 m{x, y}, ab = head - feet;
    const float t = clamp01(dot(m - feet, ab) / std::max(dot(ab, ab), 1.f));
    const float body = u.radius() * zoom_ * float(r_->stats().pixelScale);
    float d = length(m - (feet + ab * t)) - body;
    if (u.drives()) {   // anywhere along it
      const Vec3 half = yawDir(u.yaw) * (u.def->length * .35f), mid = u.pos + Vec3{0, u.height * .5f, 0};
      const Vec2 a = r_->project(mid - half), along = r_->project(mid + half) - a;
      d = std::min(d, length(m - (a + along * clamp01(dot(m - a, along) / std::max(dot(along, along), 1.f)))) - body);
    }
    if (d < 7 * ui_ && d < bd) { bd = d; best = u.id; }
  }
  return best;
}

int Client::propAt(Vec3 p) const {
  int best = -1;
  float bd = 2.2f;
  const auto& props = game_->world.props;
  for (size_t i = 0; i < props.size(); i++) if (props[i].alive && propDef(props[i].type).hp > 10) { const float d = distXZ(props[i].pos, p) - propDef(props[i].type).radius * .5f; if (d < bd) { bd = d; best = int(i); } }
  return best;
}

int Client::propUnder(float x, float y) const {
  int best = -1;
  float bd = 1e9f;
  const auto& props = game_->world.props;
  for (size_t i = 0; i < props.size(); i++) {
    const Prop& p = props[i];
    const PropDef& d = propDef(p.type);
    if (!p.alive || !d.throwable || distXZ(p.pos, cam_.focus) > 90) continue;
    const Vec2 m{x, y}, a = r_->project(p.pos), b = r_->project(p.pos + (p.lean != 0 ? yawDir(p.yaw) : Vec3{0, 1, 0}) * (d.box.y * p.scale)), ab = b - a;
    const float t = clamp01(dot(m - a, ab) / std::max(dot(ab, ab), 1.f)), wide = std::max(d.box.x, d.box.z) * .35f * p.scale * zoom_ * float(r_->stats().pixelScale);
    const float away = length(m - (a + ab * t));
    if (away < wide + 3 * ui_ && away - wide < bd) { bd = away - wide; best = int(i); }
  }
  return best;
}

// T: whoever has their hands full throws at the mouse. Otherwise the active hero, or whoever in the
// group is strong enough, picks up what is under it: a prop, a lump of wall, or the street itself.
void Client::grabOrThrow(bool queue) {
  Unit* who = lead();
  if (!who) return;
  if (!game_->held(*who)) for (UnitId id : selected_) if (Unit* u = game_->unit(id); u && game_->held(*u)) { who = u; break; }
  Order o;
  Vec3 g;
  const bool ground = groundAt(mx_, my_, g);
  if (game_->held(*who)) {
    o.type = Order::Throw;
    o.target = unitAt(mx_, my_, true);
    if (o.target < 0 && !ground) return;
    o.pos = g;
  } else {
    o.type = Order::Grab;
    if (const UnitId m = machineAt(mx_, my_); m >= 0 && m != who->id) {   // a whole machine, whoever is in it
      o.target = m; o.pos = game_->units[size_t(m)].pos;
      if (!game_->canLift(*who, game_->units[size_t(m)])) for (UnitId id : selected_) if (Unit* u = game_->unit(id); u && !game_->held(*u) && game_->canLift(*u, game_->units[size_t(m)])) { who = u; break; }
      Command c;
      c.units = {who->id}; c.order = o; c.queue = queue;
      game_->command(c);
      pings_.push_back({o.pos, rgb(0xffe080), 0});
      return;
    }
    o.prop = propUnder(mx_, my_);
    if (o.prop < 0 && !ground) return;
    o.pos = o.prop >= 0 ? game_->world.props[size_t(o.prop)].pos : g;
    if (o.prop >= 0 && !game_->canLift(*who, game_->world.props[size_t(o.prop)]))
      for (UnitId id : selected_) if (Unit* u = game_->unit(id); u && !game_->held(*u) && game_->canLift(*u, game_->world.props[size_t(o.prop)])) { who = u; break; }
  }
  Command c;
  c.units = {who->id}; c.order = o; c.queue = queue;
  game_->command(c);
  const Unit* t = game_->unit(o.target);
  pings_.push_back({t ? t->pos : o.pos, rgb(0xffe080), 0});
}

void Client::give(Order o, bool queue) {
  if (selected_.empty()) return;
  Command c;
  c.units = selected_;
  c.order = o;
  c.queue = queue;
  game_->command(c);
  if (paused) did("plan");
  const Unit* t = game_->unit(o.target);
  const bool friendly = o.type == Order::Move || o.type == Order::Board || o.type == Order::TravelTo;
  pings_.push_back({t ? t->pos : o.pos, friendly ? rgb(0x80ffb0) : rgb(0xff6048), 0});
  audio_.playUi(friendly ? "ui_order_move" : "ui_order_attack");
}

void Client::castPower(int slot, bool queue) {
  Unit* u = lead();
  const PowerDef* p = u ? game_->slotPower(*u, slot) : nullptr;
  if (!p) return;
  // Say why nothing happens, and leave their orders alone.
  const float wait = game_->rules->cooldownLeft(u->combat, *p);
  if (!queue && (wait > .4f || !game_->rules->canUse(u->combat, *p))) {
    message(p->name + std::string(wait > .4f ? " IS NOT READY" : game_->vitals(*u).energy < p->cost ? ": NOT ENOUGH ENERGY" : " CAN'T BE USED NOW"));
    return;
  }
  Order o;
  o.type = Order::UsePower;
  o.power = slot;
  o.target = unitAt(mx_, my_, true);
  if (o.target < 0 && !groundAt(mx_, my_, o.pos)) return;
  if (o.target < 0) o.pos.y += .6f;
  Command c;
  c.units = {u->id};
  c.order = o;
  c.queue = queue;
  game_->command(c);
  if (paused) did("plan");
  const Unit* t = game_->unit(o.target);
  pings_.push_back({t ? t->pos : o.pos, p->color, 0});
  audio_.playUi("ui_power");
}

void Client::openPauseMenu() {
  if (pauseMenu_) return;
  pausedBeforeMenu_ = paused;
  paused = true;
  pauseMenu_ = true;
  showHelp = false;
  audio_.playUi("ui_select");
}

void Client::closePauseMenu() {
  if (!pauseMenu_) return;
  pauseMenu_ = false;
  paused = pausedBeforeMenu_;
  audio_.playUi("ui_select");
}

void Client::keyDown(const InputEvent& e) {
  if (pauseMenu_) {
    if (e.key == Key::Escape) closePauseMenu();
    else if (e.key == Key::F11) wantFullscreen = true;
    else if (e.key != Key::None && e.key == controls.key[int(Action::Options)]) { closePauseMenu(); wantOptions = true; }
    return;
  }
  auto group = [&](int n) {
    if (e.ctrl) { groups_[n] = selected_; return; }
    if (groups_[n].empty() && n >= squadKey_) { pickSquad(n - squadKey_, e.shift); return; }
    std::vector<UnitId> alive;
    for (UnitId id : groups_[n]) {
      if (const Unit& who = game_->units[size_t(id)]; who.aboard >= 0) id = who.aboard;   // the one they are driving
      if (const Unit* u = game_->unit(id); u && !u->down && !u->empty() && std::find(alive.begin(), alive.end(), id) == alive.end()) alive.push_back(id);
    }
    if (alive.empty()) return;
    if (e.shift) { for (UnitId id : alive) if (std::find(selected_.begin(), selected_.end(), id) == selected_.end()) selected_.push_back(id); return; }
    if (alive == selected_) wantFocus_ = game_->unit(alive[0])->pos;  // second press jumps there
    selected_ = alive;
    active_ = 0;
    if (alive.size() == 1) did("pick");
  };
  auto simple = [&](Command::Type t, bool on = true) { Command c; c.type = t; c.units = selected_; c.on = on; game_->command(c); };
  auto is = [&](Action a) { return e.key != Key::None && e.key == controls.key[int(a)]; };

  if (perkFor_ >= 0) {
    if (e.key >= Key::Num1 && e.key <= Key::Num3) choosePerk(int(e.key) - int(Key::Num1));
    else if (e.key == Key::Escape || is(Action::LevelUp)) closePerks();
    return;
  }
  if (e.key == Key::Enter && game_->outcome != Outcome::Playing) { playAgain(); return; }
  if (e.key == Key::Enter && game_->inTraining() && game_->lesson.got.empty()) { did("next"); return; }
  const bool queue = e.shift && e.key != Key::Shift;
  if (is(Action::SelectAll) || (e.ctrl && e.key == Key::A)) {
    selected_.clear();
    for (auto& u : game_->units) if (u.active && u.team == Team::Heroes && !u.down && !u.minion) selected_.push_back(u.id);
    if (selected_.empty()) selected_ = minions();
    active_ = 0;
    did("all");
    if (!selected_.empty()) audio_.playUi("ui_select");
    return;
  }
  if (is(Action::Power1)) { castPower(0, queue); return; }
  if (is(Action::Power2)) { castPower(1, queue); return; }
  if (is(Action::Power3)) { castPower(2, queue); return; }
  if (is(Action::Power4)) { castPower(3, queue); return; }
  if (is(Action::AttackMove)) { mode_ = Mode::AttackMove; return; }
  if (is(Action::ForceFire)) { mode_ = Mode::ForceFire; return; }
  if (is(Action::GrabThrow)) { grabOrThrow(queue); return; }
  if (is(Action::Board)) { boardOrLeave(queue); return; }
  if (is(Action::PutDown)) { simple(Command::PutDown); return; }
  if (is(Action::Stop)) { simple(Command::Stop); return; }
  if (is(Action::Hold)) { simple(Command::Hold); return; }
  if (is(Action::CrouchLand)) {
    bool any = false;
    for (UnitId id : selected_) if (Unit* u = game_->unit(id)) any |= !u->crouched;
    for (UnitId id : selected_) if (Unit* u = game_->unit(id)) { Command c; c.units = {id}; c.type = u->move == Move::Air ? Command::Land : Command::Crouch; c.on = any; game_->command(c); }
    return;
  }
  if (is(Action::SightCones)) { showSight_ = !showSight_; return; }
  if (is(Action::NextHero)) { if (!selected_.empty()) active_ = (active_ + 1) % int(selected_.size()); return; }
  if (is(Action::Pause)) { paused = !paused; did(paused ? "pause" : "go"); audio_.playUi("ui_pause", 1.f, paused ? 0.9f : 1.15f); return; }
  if (is(Action::Mute)) {
    const bool m = !audio_.muted();
    audio_.setMuted(m);
    message(m ? "SOUND MUTED" : "SOUND ON");
    if (!m) audio_.playUi("ui_select");
    return;
  }
  if (is(Action::VolDown)) {
    const float v = std::max(0.f, std::round((audio_.volume() - 0.1f) * 10.f) / 10.f);
    audio_.setMuted(false);
    audio_.setVolume(v);
    message("VOLUME " + std::to_string(int(v * 100 + 0.5f)) + "%");
    audio_.playUi("ui_select");
    return;
  }
  if (is(Action::VolUp)) {
    const float v = std::min(1.f, std::round((audio_.volume() + 0.1f) * 10.f) / 10.f);
    audio_.setMuted(false);
    audio_.setVolume(v);
    message("VOLUME " + std::to_string(int(v * 100 + 0.5f)) + "%");
    audio_.playUi("ui_select");
    return;
  }
  if (is(Action::RotateLeft)) { wantYaw_ -= kPi / 4; return; }
  if (is(Action::RotateRight)) { wantYaw_ += kPi / 4; return; }
  if (is(Action::CenterHero)) { if (Unit* u = lead()) wantFocus_ = u->pos; return; }
  if (is(Action::ToggleMap)) { wantZoom_ = wantZoom_ < 4 ? 10.f : 2.1f; return; }
  if (is(Action::SpeedDown)) { changeSpeed(-.1f); return; }
  if (is(Action::SpeedUp)) { changeSpeed(.1f); return; }
  if (is(Action::Minions)) { selectMinions(); return; }
  if (is(Action::CallMinions)) { callMinions(); return; }
  if (is(Action::LevelUp)) { openPerks(); return; }
  if (is(Action::Help)) { showHelp = !showHelp; return; }
  if (is(Action::Options)) { wantOptions = true; return; }

  switch (e.key) {
    case Key::Minus: wantZoom_ = std::max(wantZoom_ / 1.25f, 1.9f); break;
    case Key::Equals: wantZoom_ = std::min(wantZoom_ * 1.25f, 30.f); break;
    case Key::Escape:
      if (showHelp) showHelp = false;
      else if (mode_ != Mode::Normal) mode_ = Mode::Normal;
      else if (!selected_.empty()) selected_.clear();
      else openPauseMenu();
      break;
    case Key::F1: showHelp = !showHelp; break;
    case Key::F3: case Key::P: showPerf = !showPerf; break;
    case Key::F4: {   // automatic, then from the best picture to the fastest
      const int next = autoQuality_ ? kQualities - 1 : quality() - 1;
      setQuality(next < 0 ? kQualities - 1 : next, next < 0);
      message(next < 0 ? "PICTURE: AUTOMATIC" : std::string("PICTURE: ") + kQuality[next].name);
      break;
    }
    case Key::F2: (skirmish ? wantMap : wantHeroes) = true; break;
    case Key::F11: wantFullscreen = true; break;
    case Key::Enter: if (game_->outcome != Outcome::Playing) playAgain(); break;
    default: if (e.key >= Key::Num0 && e.key <= Key::Num9) group(int(e.key) - int(Key::Num0)); break;
  }
}

bool Client::uiClick(float x, float y, bool right) {
  if (x >= miniX_ && y >= miniY_ && x < miniX_ + miniS_ && y < miniY_ + miniS_ && miniS_ > 0) {
    const Vec3 p{(x - miniX_) / miniS_ * kWorldSize, kCityLevel, (y - miniY_) / miniS_ * kWorldSize};
    if (right) { Order o; o.pos = p; give(o, false); }
    else { wantFocus_ = p; minimapHeld_ = true; }
    return true;
  }
  for (size_t i = buttons_.size(); i-- > 0;) {
    const Button b = buttons_[i];
    if (x >= b.x && y >= b.y && x < b.x + b.w && y < b.y + b.h) { if (b.press) b.press(right); return true; }
  }
  return false;
}

void Client::leftUp(const InputEvent& e) {
  const float x0 = std::min(dragFrom_.x, e.x), x1 = std::max(dragFrom_.x, e.x), y0 = std::min(dragFrom_.y, e.y), y1 = std::max(dragFrom_.y, e.y);
  std::vector<UnitId> got;
  if (dragging_) {
    for (auto& u : game_->units) if (u.active && !u.down && u.team == Team::Heroes) { const Vec2 p = r_->project(u.chest()); if (p.x >= x0 && p.x <= x1 && p.y >= y0 && p.y <= y1) got.push_back(u.id); }
    // A box round a fight means the heroes in it. Only a box with no hero in it takes minions.
    auto minion = [&](UnitId id) { return game_->unit(id)->minion; };
    if (!std::all_of(got.begin(), got.end(), minion)) got.erase(std::remove_if(got.begin(), got.end(), minion), got.end());
  } else {
    UnitId id = unitAt(e.x, e.y, false, true);   // a hero in a crowd wins over whoever stands in front
    const Unit* u = game_->unit(id);
    if (u && u->team == Team::Heroes) {
      got = {id};
      if (const int q = squadOf(id); e.clicks >= 2 && q >= 0) got = squadUnits(q);
      else if (e.clicks >= 2) { got.clear(); for (auto& o : game_->units) if (o.active && !o.down && o.team == Team::Heroes && o.minion == u->minion && r_->visible(o.pos, 0)) got.push_back(o.id); }
    }
  }
  if (e.shift) {
    for (UnitId id : got) { auto i = std::find(selected_.begin(), selected_.end(), id); if (i == selected_.end()) selected_.push_back(id); else if (!dragging_) selected_.erase(i); }
  } else if (!got.empty()) { selected_ = got; active_ = 0; audio_.playUi("ui_select"); }
  if (!got.empty()) did(selected_.size() == 1 ? "pick" : selected_.size() >= 4 ? "all" : "some");
}

void Client::rightDown(const InputEvent& e) {
  if (mode_ != Mode::Normal) { mode_ = Mode::Normal; return; }
  Order o;
  Vec3 g;
  const bool onGround = groundAt(e.x, e.y, g);
  const UnitId enemy = unitAt(e.x, e.y, true);
  if (e.ctrl) {  // force fire
    if (!onGround) return;
    o.type = Order::AttackGround; o.pos = g; o.prop = enemy < 0 ? propAt(g) : -1;
    give(o, e.shift);
    return;
  }
  // An empty machine is for getting into. One with an enemy in it is for fighting.
  if (const UnitId m = enemy < 0 ? machineAt(e.x, e.y) : -1; m >= 0 && std::find(selected_.begin(), selected_.end(), m) == selected_.end()) { o.type = Order::Board; o.target = m; o.pos = game_->units[size_t(m)].pos; give(o, e.shift); return; }
  if (enemy >= 0) { o.type = Order::Attack; o.target = enemy; give(o, e.shift); return; }
  if (!onGround) return;
  for (const auto& u : game_->units) {
    if (u.active && u.down && u.team == Team::Heroes && u.vitals.bleedOut > 0 && distXZ(u.pos, g) < 1.8f) { g = u.pos; break; }
  }
  const bool twice = time_ - lastRight_ < .32f && length(lastRightAt_ - Vec2{e.x, e.y}) < 14 * ui_;
  lastRight_ = time_;
  lastRightAt_ = {e.x, e.y};
  o.pos = g;
  if (const int site = game_->rebuilding() ? game_->siteAt(g) : -1; site >= 0) { o.type = Order::Mend; o.prop = site; o.pos = game_->sites[size_t(site)].middle(); }
  else if (twice) o.type = Order::TravelTo;
  give(o, e.shift);
}

void Client::clampCamera() {
  wantFocus_.x = std::clamp(wantFocus_.x, 6.f, kWorldSize - 6);
  wantFocus_.z = std::clamp(wantFocus_.z, 6.f, kWorldSize - 6);
  wantFocus_.y = focusHeight(wantFocus_.x, wantFocus_.z);
}

void Client::input(const InputState& in, float dt, int fbW, int fbH, float uiScale) {
  w_ = fbW; h_ = fbH; ui_ = uiScale;
  if (paused) time_ += dt;  // double clicks and blinking still need a clock
  for (auto& e : in.events) {
    if (e.type != InputEvent::Wheel && e.type != InputEvent::KeyDown && e.type != InputEvent::KeyUp) { mx_ = e.x; my_ = e.y; }
    switch (e.type) {
      case InputEvent::KeyDown: if (showHelp && e.key != controls.key[int(Action::Help)] && e.key != Key::F1 && e.key != Key::Escape) showHelp = false; keyDown(e); break;
      case InputEvent::MouseDown: {
        if (pauseMenu_) { uiClick(e.x, e.y, false); break; }
        if (showHelp) { showHelp = false; break; }
        if (e.button == MouseButton::Middle) { panning_ = true; dragFrom_ = {e.x, e.y}; break; }
        const MouseButton orderBtn = controls.swapMouseButtons ? MouseButton::Left : MouseButton::Right;
        if (uiClick(e.x, e.y, e.button == orderBtn)) break;
        if (!pickedWork_.empty()) {
          Vec3 p;
          if (const int lot = e.button != orderBtn && groundAt(e.x, e.y, p) ? game_->lotAt(p) : -1; lot >= 0) putHere(pickedWork_, lot); else pickedWork_.clear();
          break;
        }
        if (e.button == orderBtn) { rightDown(e); break; }
        if (mode_ != Mode::Normal) {
          Order o;
          o.target = unitAt(e.x, e.y, true);
          if (o.target >= 0) { o.type = Order::Attack; give(o, e.shift); }
          else if (groundAt(e.x, e.y, o.pos)) { o.type = mode_ == Mode::ForceFire ? Order::AttackGround : Order::AttackMove; if (mode_ == Mode::ForceFire) o.prop = propAt(o.pos); give(o, e.shift); }
          if (!e.shift) mode_ = Mode::Normal;
          break;
        }
        leftHeld_ = true; dragging_ = false; dragFrom_ = {e.x, e.y};
        break;
      }
      case InputEvent::MouseUp: {
        const MouseButton selectBtn = controls.swapMouseButtons ? MouseButton::Right : MouseButton::Left;
        if (e.button == MouseButton::Middle) panning_ = false;
        if (e.button == selectBtn) { if (leftHeld_) leftUp(e); leftHeld_ = dragging_ = minimapHeld_ = false; }
        break;
      }
      case InputEvent::MouseMove:
        if (panning_) {
          const float dir = controls.invertPan ? -1.f : 1.f;
          const float s = dir * controls.panSpeed / (zoom_ * float(std::max(r_->stats().pixelScale, 1)));
          const Vec3 fwd = normalize(Vec3{-cam_.back.x, 0, -cam_.back.z});
          wantFocus_ -= cam_.right * ((e.x - dragFrom_.x) * s) - fwd * ((e.y - dragFrom_.y) * s / std::sin(cam_.pitch));
          dragFrom_ = {e.x, e.y};
        } else if (minimapHeld_) uiClick(std::clamp(e.x, miniX_, miniX_ + miniS_ - 1), std::clamp(e.y, miniY_, miniY_ + miniS_ - 1), false);
        else if (leftHeld_ && length(Vec2{e.x, e.y} - dragFrom_) > 5 * ui_) dragging_ = true;
        break;
      case InputEvent::Wheel: {
        // Zoom about the cursor, so scrolling out and back in elsewhere is the quickest way across the map.
        Vec3 before;
        const bool ok = groundAt(mx_, my_, before);
        const float old = wantZoom_;
        const float wheelDir = controls.invertZoom ? -1.f : 1.f;
        const float step = std::clamp(e.y, -4.f, 4.f) * wheelDir * controls.zoomSpeed;
        wantZoom_ = std::clamp(wantZoom_ * std::pow(1.14f, step), 1.9f, 30.f);
        if (ok) { before.y = wantFocus_.y; wantFocus_ = before + (wantFocus_ - before) * (old / wantZoom_); }
        break;
      }
      case InputEvent::KeyUp: break;
    }
  }
  // Scrolling by camera keys and by pushing the edge of the screen.
  if (pauseMenu_) return;
  float x = 0, y = 0;
  if (in.down[int(controls.key[int(Action::CamLeft)])]) x -= 1;
  if (in.down[int(controls.key[int(Action::CamRight)])]) x += 1;
  if (in.down[int(controls.key[int(Action::CamUp)])]) y += 1;
  if (in.down[int(controls.key[int(Action::CamDown)])]) y -= 1;
  const float edge = 3 * ui_;
  if (controls.edgeScroll && in.focused && in.mouseInside && !leftHeld_ && !panning_ && (mx_ > 0 || my_ > 0)) { if (mx_ < edge) x -= 1; if (mx_ > float(fbW) - edge) x += 1; if (my_ < edge) y += 1; if (my_ > float(fbH) - edge) y -= 1; }
  if (x != 0 || y != 0) {
    const Vec3 fwd = normalize(Vec3{-cam_.back.x, 0, -cam_.back.z});
    wantFocus_ += (cam_.right * x + fwd * y) * (dt * 420 * controls.scrollSpeed / std::max(zoom_, 3.f));
  }
  clampCamera();
  hover_ = unitAt(mx_, my_, true);
  { Vec3 p; siteHover_ = game_->rebuilding() && hover_ < 0 && groundAt(mx_, my_, p) ? game_->siteAt(p) : -1; lotHover_ = !pickedWork_.empty() && groundAt(mx_, my_, p) ? game_->lotAt(p) : -1; }
  const Unit* a = lead();
  Order ride;
  rideHint_ = a && !a->machine() && !strategic() && rideUnder(mx_, my_, ride) && (ride.prop >= 0 || game_->units[size_t(ride.target)].riders.empty() || game_->freeSeats(game_->units[size_t(ride.target)]) > 0 || hostile(Team::Heroes, game_->units[size_t(ride.target)].team));
  hoverProp_ = a && hover_ < 0 && !strategic() && !game_->held(*a) ? propUnder(mx_, my_) : -1;
  if (hoverProp_ >= 0 && !game_->canLift(*a, game_->world.props[size_t(hoverProp_)])) hoverProp_ = -1;
}

}  // namespace neo
