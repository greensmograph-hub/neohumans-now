// Mouse and keyboard. Selection, groups and the minimap work as in Command & Conquer; sneaking,
// sight cones and per-hero skills as in Commandos; pausing to give orders as in Freedom Force.
#include "client/client.h"

namespace neo {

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
    const float d = length(m - (feet + ab * t)) - body;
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
  const Unit* t = game_->unit(o.target);
  const bool friendly = o.type == Order::Move || o.type == Order::TravelTo;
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
  const Unit* t = game_->unit(o.target);
  pings_.push_back({t ? t->pos : o.pos, p->color, 0});
  audio_.playUi("ui_power");
}

void Client::keyDown(const InputEvent& e) {
  auto group = [&](int n) {
    if (e.ctrl) { groups_[n] = selected_; return; }
    std::vector<UnitId> alive;
    for (UnitId id : groups_[n]) if (Unit* u = game_->unit(id); u && !u->down) alive.push_back(id);
    if (alive.empty()) return;
    if (e.shift) { for (UnitId id : alive) if (std::find(selected_.begin(), selected_.end(), id) == selected_.end()) selected_.push_back(id); return; }
    if (alive == selected_) wantFocus_ = game_->unit(alive[0])->pos;  // second press jumps there
    selected_ = alive;
    active_ = 0;
  };
  auto simple = [&](Command::Type t, bool on = true) { Command c; c.type = t; c.units = selected_; c.on = on; game_->command(c); };
  switch (e.key) {
    case Key::Q: castPower(0, e.shift); break;
    case Key::W: castPower(1, e.shift); break;
    case Key::E: castPower(2, e.shift); break;
    case Key::R: castPower(3, e.shift); break;
    case Key::A: if (e.ctrl) { selected_.clear(); for (auto& u : game_->units) if (u.team == Team::Heroes && !u.down) selected_.push_back(u.id); active_ = 0; } else mode_ = Mode::AttackMove; break;
    case Key::F: mode_ = Mode::ForceFire; break;
    case Key::T: grabOrThrow(e.shift); break;
    case Key::B: simple(Command::PutDown); break;
    case Key::S: simple(Command::Stop); break;
    case Key::D: simple(Command::Hold); break;
    case Key::C: {
      bool any = false;
      for (UnitId id : selected_) if (Unit* u = game_->unit(id)) any |= !u->crouched;
      for (UnitId id : selected_) if (Unit* u = game_->unit(id)) { Command c; c.units = {id}; c.type = u->move == Move::Air ? Command::Land : Command::Crouch; c.on = any; game_->command(c); }
      break;
    }
    case Key::V: showSight_ = !showSight_; break;
    case Key::Tab: if (!selected_.empty()) active_ = (active_ + 1) % int(selected_.size()); break;
    case Key::Space: paused = !paused; audio_.playUi("ui_pause", 1.f, paused ? 0.9f : 1.15f); break;
    case Key::U: {
      const bool m = !audio_.muted();
      audio_.setMuted(m);
      message(m ? "SOUND MUTED" : "SOUND ON");
      if (!m) audio_.playUi("ui_select");
      break;
    }
    case Key::LBracket: {
      const float v = std::max(0.f, std::round((audio_.volume() - 0.1f) * 10.f) / 10.f);
      audio_.setMuted(false);
      audio_.setVolume(v);
      message("VOLUME " + std::to_string(int(v * 100 + 0.5f)) + "%");
      audio_.playUi("ui_select");
      break;
    }
    case Key::RBracket: {
      const float v = std::min(1.f, std::round((audio_.volume() + 0.1f) * 10.f) / 10.f);
      audio_.setMuted(false);
      audio_.setVolume(v);
      message("VOLUME " + std::to_string(int(v * 100 + 0.5f)) + "%");
      audio_.playUi("ui_select");
      break;
    }
    case Key::Z: wantYaw_ -= kPi / 4; break;
    case Key::X: wantYaw_ += kPi / 4; break;
    case Key::G: if (Unit* u = lead()) wantFocus_ = u->pos; break;
    case Key::M: wantZoom_ = wantZoom_ < 4 ? 10.f : 2.1f; break;
    case Key::Minus: wantZoom_ = std::max(wantZoom_ / 1.25f, 1.9f); break;
    case Key::Equals: wantZoom_ = std::min(wantZoom_ * 1.25f, 30.f); break;
    case Key::Escape: if (showHelp) showHelp = false; else if (mode_ != Mode::Normal) mode_ = Mode::Normal; else selected_.clear(); break;
    case Key::F1: case Key::H: showHelp = !showHelp; break;
    case Key::F3: case Key::P: showPerf = !showPerf; break;
    case Key::F4: {   // automatic, then from the best picture to the fastest
      const int next = autoQuality_ ? kQualities - 1 : quality() - 1;
      setQuality(next < 0 ? kQualities - 1 : next, next < 0);
      message(next < 0 ? "PICTURE: AUTOMATIC" : std::string("PICTURE: ") + kQuality[next].name);
      break;
    }
    case Key::Comma: changeSpeed(-.1f); break;
    case Key::Period: changeSpeed(.1f); break;
    case Key::F2: wantHeroes = true; break;
    case Key::F11: wantFullscreen = true; break;
    case Key::Enter: if (game_->outcome != Outcome::Playing) newBattle(game_->world.seed + 1); break;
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
  } else {
    UnitId id = unitAt(e.x, e.y, false, true);   // a hero in a crowd wins over whoever stands in front
    const Unit* u = game_->unit(id);
    if (u && u->team == Team::Heroes) {
      got = {id};
      if (e.clicks >= 2) { got.clear(); for (auto& o : game_->units) if (o.active && !o.down && o.team == Team::Heroes && (o.def == u->def || u->def->hero) && r_->visible(o.pos, 0)) got.push_back(o.id); }
    }
  }
  if (e.shift) {
    for (UnitId id : got) { auto i = std::find(selected_.begin(), selected_.end(), id); if (i == selected_.end()) selected_.push_back(id); else if (!dragging_) selected_.erase(i); }
  } else if (!got.empty()) { selected_ = got; active_ = 0; audio_.playUi("ui_select"); }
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
  if (enemy >= 0) { o.type = Order::Attack; o.target = enemy; give(o, e.shift); return; }
  if (!onGround) return;
  const bool twice = time_ - lastRight_ < .32f && length(lastRightAt_ - Vec2{e.x, e.y}) < 14 * ui_;
  lastRight_ = time_;
  lastRightAt_ = {e.x, e.y};
  o.pos = g;
  if (twice) o.type = Order::TravelTo;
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
      case InputEvent::KeyDown: if (showHelp && e.key != Key::H && e.key != Key::F1 && e.key != Key::Escape) showHelp = false; keyDown(e); break;
      case InputEvent::MouseDown:
        if (showHelp) { showHelp = false; break; }
        if (e.button == MouseButton::Middle) { panning_ = true; dragFrom_ = {e.x, e.y}; break; }
        if (uiClick(e.x, e.y, e.button == MouseButton::Right)) break;
        if (e.button == MouseButton::Right) { rightDown(e); break; }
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
      case InputEvent::MouseUp:
        if (e.button == MouseButton::Middle) panning_ = false;
        if (e.button == MouseButton::Left) { if (leftHeld_) leftUp(e); leftHeld_ = dragging_ = minimapHeld_ = false; }
        break;
      case InputEvent::MouseMove:
        if (panning_) {
          const float s = 1 / (zoom_ * float(std::max(r_->stats().pixelScale, 1)));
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
        wantZoom_ = std::clamp(wantZoom_ * std::pow(1.14f, std::clamp(e.y, -4.f, 4.f)), 1.9f, 30.f);
        if (ok) { before.y = wantFocus_.y; wantFocus_ = before + (wantFocus_ - before) * (old / wantZoom_); }
        break;
      }
      case InputEvent::KeyUp: break;
    }
  }
  // Scrolling by arrow keys and by pushing the edge of the screen.
  float x = 0, y = 0;
  if (in.down[int(Key::Left)]) x -= 1;
  if (in.down[int(Key::Right)]) x += 1;
  if (in.down[int(Key::Up)]) y += 1;
  if (in.down[int(Key::Down)]) y -= 1;
  const float edge = 3 * ui_;
  if (in.focused && in.mouseInside && !leftHeld_ && !panning_ && (mx_ > 0 || my_ > 0)) { if (mx_ < edge) x -= 1; if (mx_ > float(fbW) - edge) x += 1; if (my_ < edge) y += 1; if (my_ > float(fbH) - edge) y -= 1; }
  if (x != 0 || y != 0) {
    const Vec3 fwd = normalize(Vec3{-cam_.back.x, 0, -cam_.back.z});
    wantFocus_ += (cam_.right * x + fwd * y) * (dt * 420 / std::max(zoom_, 3.f));
  }
  clampCamera();
  hover_ = unitAt(mx_, my_, true);
  const Unit* a = lead();
  hoverProp_ = a && hover_ < 0 && !strategic() && !game_->held(*a) ? propUnder(mx_, my_) : -1;
  if (hoverProp_ >= 0 && !game_->canLift(*a, game_->world.props[size_t(hoverProp_)])) hoverProp_ = -1;
}

}  // namespace neo
