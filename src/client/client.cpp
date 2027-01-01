#include "client/client.h"
#include "world/terrain.h"

namespace neo {

bool Client::init(Renderer& r, const std::string& assets, std::string& error) {
  r_ = &r;
  std::vector<std::string> errors;
  powerData_ = loadData(assets + "/data/powers.txt", errors);
  defs_ = loadDefs(loadData(assets + "/data/units.txt", errors), errors);
  fx_.load(Effects::read(assets + "/data", errors), errors);
  std::string probe;
  const std::string rules = readFile(assets + "/combat/00_rules.def", probe) ? assets + "/combat" : assets + "/../combat/data";
  combatData_.addFolder(rules);
  combatData_.addFile(assets + "/data/battle.def");
  if (!combatData_.link()) errors.insert(errors.end(), combatData_.errors().begin(), combatData_.errors().end());
  if (!looks_.load(r, assets, error)) return false;
  if (!errors.empty()) { error = errors[0]; return false; }
  return true;
}

void Client::newBattle(uint32_t seed, const std::vector<std::string>& heroes) {
  if (!heroes.empty()) heroes_ = heroes;
  std::vector<std::string> errors;
  for (auto& p : pieceModels_) r_->removeModel(p.second);
  pieceModels_.clear();
  for (auto& p : chunkModels_) r_->removeModel(p.second);
  chunkModels_.clear();
  views_.clear();
  popups_.clear();
  fx_.clear();
  fieldFx_.clear();
  game_ = std::make_unique<Game>(defs_, makeRules(combatData_, powerData_, seed, errors), seed);
  if (harbour) game_->startHarbour(); else game_->startMission(heroes_);
  World& w = game_->world;
  r_->setTerrain(w.heights(), kTerrainN, kTerrainStep, w.groundTypes(), kGroundN, kWaterLevel);
  r_->syncVoxels(w.voxels, 1 << 30);
  selected_.clear();
  for (auto& g : groups_) g.clear();
  for (auto& u : game_->units) if (u.team == Team::Heroes) { selected_.push_back(u.id); groups_[selected_.size()] = {u.id}; }
  active_ = 0;
  focusOn(game_->units[0].pos + Vec3{0, 0, -6});
  accumulator_ = 0;
  miniAge_ = 99;
  paused = false;
}

void Client::frame(float dt, int fbW, int fbH) {
  dt = std::min(dt, .1f);
  w_ = fbW; h_ = fbH;
  const double t0 = timeSeconds();
  if (!paused) step(dt);
  takeFx();
  const double t1 = timeSeconds();
  drawWorld(paused ? 1.f : clamp01(accumulator_ / kTick), paused ? 0 : dt);
  if (showHud) drawHud();
  r_->flushUi();
  const double t2 = timeSeconds();
  tickMs = lerp(tickMs, float(t1 - t0) * 1000, .08f);
  drawMs = lerp(drawMs, float(t2 - t1) * 1000, .08f);
  frameMs = lerp(frameMs, dt * 1000, .08f);
}

void Client::step(float dt) {
  time_ += dt;
  // Hit-stop: the world holds its breath for a few frames on a big blow. Presentation only.
  float scale = 1;
  if (hitStop_ > 0) { hitStop_ -= dt; scale = .12f; }
  accumulator_ += dt * scale;
  int n = 0;
  while (accumulator_ >= kTick && n < 4) { if (demo_) demoThink(); game_->tick(); accumulator_ -= kTick; n++; }
  if (n == 4) accumulator_ = 0;  // too slow to keep up: run slower rather than spiral
  selected_.erase(std::remove_if(selected_.begin(), selected_.end(), [&](UnitId id) { const Unit* u = game_->unit(id); return !u || u->down; }), selected_.end());
  if (active_ >= int(selected_.size())) active_ = 0;
}

// An empty street with one of each way of holding things, for looking at poses.
void Client::stageLifting() {
  newBattle(game_->world.seed);
  Game& g = *game_;
  for (auto& u : g.units) u.active = false;
  const float x = 76, z = 138;
  struct Show { const char* who; PropType what; float dx, dz; bool brace; };
  for (const Show& s : {Show{"big_monday", PropType::Sedan, 0, 0, false}, {"big_monday", PropType::Tree, 4.5f, 2, false}, {"big_monday", PropType::Van, -4.5f, 2, true},
                        {"enforcer", PropType::Lamp, 2.5f, 6, false}, {"thug", PropType::TrashCan, -1, 5, false}, {"scrapjack", PropType::Pickup, 2, -9, false}}) {
    const Vec3 at{x + s.dx, kCityLevel + .5f, z + s.dz};
    const UnitId id = g.spawn(s.who, Team::Heroes, at, 0);
    Prop p;
    p.type = s.what; p.pos = at + Vec3{0, 0, 2}; p.tint = rgb(0xb83a2a); p.hp = propDef(s.what).hp;
    g.world.addProp(p);
    Order o;
    o.type = Order::Grab; o.prop = int(g.world.props.size()) - 1; o.pos = p.pos;
    give({id}, o);
    if (Unit* u = g.unit(id); s.brace && u) { for (int i = 0; i < 3; i++) g.tick(); Command c; c.type = Command::Hold; c.units = {id}; g.command(c); }
  }
  for (auto& b : g.world.buildings) {
    const Vec3 lo = Vec3{float(b.lo.x), 0, float(b.lo.z)} * kVoxel, hi = Vec3{float(b.hi.x), 0, float(b.hi.z)} * kVoxel, mid = (lo + hi) * .5f;
    if (b.kind != "house") continue;
    const UnitId id = g.spawn("old_brine", Team::Heroes, {mid.x, 0, hi.z + 8}, kPi);
    Order o;
    o.type = Order::Grab; o.pos = {mid.x, g.world.voxels.topBelow(mid.x, 60, mid.z), mid.z};
    give({id}, o);
    break;
  }
}

void Client::undercutTallest() {
  const auto& all = game_->world.buildings;
  auto it = std::max_element(all.begin(), all.end(), [](const Building& a, const Building& b) { return a.hi.y - a.lo.y < b.hi.y - b.lo.y; });
  if (it != all.end()) game_->world.undercut(*it);
}

void Client::skip(float seconds) {
  for (float t = 0; t < seconds; t += kTick) {
    if (demo_) demoThink();
    game_->tick();
    for (auto& f : game_->takeFx()) if (f.type == Fx::Message) message(f.text);
  }
  time_ += seconds;
  cam_.focus = wantFocus_;
}

void Client::takeFx() {
  for (auto& f : game_->takeFx()) {
    const float near = clamp01(1.4f - distXZ(f.pos, cam_.focus) / 60);
    switch (f.type) {
      case Fx::Explosion:
        if (f.text.empty() || f.text == "fire") fx_.play(f.size > 4 ? "fire_big" : "fire", f.pos, f.size);
        else fx_.power(f.text, Moment::Area, f.pos, f.size, {0, 1, 0}, f.color);
        if (f.size > 4 && near > .3f) hitStop_ = .05f;
        break;
      case Fx::Impact: {
        const Vec3 dir = length(f.to) > .1f ? f.to : Vec3{0, 1, 0};
        if (!f.text.empty()) fx_.power(f.text, Moment::Hit, f.pos, f.size, dir, f.color);
        else fx_.play(f.size > 1.4f ? "impact_heavy" : "impact", f.pos, f.size, dir, f.color);
        if (f.size > 1.4f) { shake_ = std::max(shake_, .25f * near); hitStop_ = std::max(hitStop_, .03f * near); }
        break;
      }
      case Fx::WallBreak: fx_.debris(f.voxels, f.pos, f.to); shake_ = std::max(shake_, std::min(.05f * f.size, .4f) * near); break;
      case Fx::Collapse: fx_.play("collapse", f.pos, std::min(f.size, 5.f)); shake_ = std::max(shake_, .5f * near); break;
      case Fx::CollapseDust: {
        for (int i = 0; i < 3; i++) { const float a = float(i) * 2.1f + time_ * 5; fx_.play("collapse", {f.pos.x + std::sin(a) * f.to.x * .5f, f.pos.y + .5f, f.pos.z + std::cos(a) * f.to.z * .5f}, 1.2f); }
        fx_.debris(f.voxels, f.pos, {0, 2, 0});
        shake_ = std::max(shake_, std::min(f.size * .03f, .6f) * near);
        break;
      }
      case Fx::Muzzle: fx_.power(f.text, Moment::Cast, f.pos, f.size, f.to, f.color); break;
      case Fx::BeamLine: fx_.powerBeam(f.text, f.pos, f.to, f.size * .8f, f.color); shake_ = std::max(shake_, .35f * near); hitStop_ = .04f; break;
      case Fx::Lightning:
        // One link of a chain, or one strike of a storm coming down. A storm's own look brings its own sky.
        if (!f.text.empty() && f.pos.y - f.to.y < 15) { fx_.powerBeam(f.text, f.pos, f.to, .5f, f.color); break; }
        if (!f.text.empty() && fx_.beamOf(f.text) != "lightning") break;
        fx_.beam("lightning", f.pos, f.to, .16f, f.color);
        if (near > .2f) flash_ = {.8f, .88f, 1, .07f * near};
        break;
      case Fx::Slash: fx_.power(f.text, Moment::Slash, f.pos, f.size, f.to, f.color); break;
      case Fx::Wave:
        if (f.text.empty()) { fx_.ring(f.pos + Vec3{0, .2f, 0}, f.size, f.color, .38f, f.to); fx_.play("wind", f.pos, f.size, f.to, f.color); }
        else fx_.power(f.text, Moment::Wave, f.pos, f.size, f.to, f.color);
        shake_ = std::max(shake_, .4f * near);
        break;
      case Fx::Ring:
        if (f.unit >= 0 && !f.text.empty() && f.text != "wind") fx_.power(f.text, Moment::Wave, f.pos, std::min(f.size, 30.f), {}, f.color);
        else fx_.ring(f.pos + Vec3{0, .15f, 0}, f.size, f.color, .5f);
        break;
      case Fx::Footfall: fx_.play("footfall", f.pos, f.size * .5f); shake_ = std::max(shake_, std::min(.04f * f.size, .55f) * near); break;
      case Fx::Splash: fx_.play("sea_splash", f.pos, f.size * 1.3f); if (f.size > 5) shake_ = std::max(shake_, .3f * near); break;
      case Fx::Spray: fx_.play("bow_spray", f.pos, f.size, normalize(f.to) + Vec3{0, .8f, 0}); break;
      case Fx::Gust: fx_.play("gust", f.pos, std::min(f.size * .4f, 5.f), f.to); break;
      case Fx::Shout: if (popups_.size() < 24) { Popup p{f.pos, f.text, f.color, f.size}; p.comic = true; p.life = .85f; p.tilt = (hash2f(int(f.pos.x * 9), int(time_ * 60)) - .3f) * .9f; popups_.push_back(p); } break;
      case Fx::Damage: if (f.size >= 3 && popups_.size() < 40) { Popup p{f.pos, std::to_string(int(f.size + .5f)), f.color, f.size > 30 ? 1.5f : 1.f}; p.life = .6f; p.drift = {(hash2f(int(f.size * 17), int(time_ * 90)) - .5f) * 40, -46}; popups_.push_back(p); } break;
      case Fx::Miss: case Fx::Status: case Fx::Note: {
        // Small words over heads: always for the team and bosses, otherwise only the important ones.
        const Unit* who = game_->unit(f.unit);
        if (popups_.size() >= 30 || !who || (f.type != Fx::Note && who->team != Team::Heroes && !who->def->boss)) break;
        if (f.type == Fx::Miss && hash2f(f.unit, int(time_ * 60)) < .6f) break;
        Popup p{f.pos, f.text, f.color, f.type == Fx::Note ? 1.1f : .9f};
        p.life = f.type == Fx::Note ? 1.1f : .7f; p.drift = {0, -50};
        popups_.push_back(p);
        break;
      }
      case Fx::Heal: fx_.play("heal", f.pos, 2, {0, 1, 0}, f.color); break;
      case Fx::Down: fx_.play("down", f.pos, f.size); if (const Unit* u = game_->unit(f.unit); u && u->team == Team::Heroes) message(f.text + " IS DOWN"); break;
      case Fx::Dashed: if (f.text.empty()) fx_.play("dash", f.pos, f.size * 1.4f, {0, 1, 0}, f.color); else fx_.power(f.text, Moment::Dash, f.pos, f.size * 1.4f, {0, 1, 0}, f.color); break;
      case Fx::Launch: if (f.size > 14) hitStop_ = std::max(hitStop_, .035f * near); break;
      case Fx::Shield: if (!f.text.empty()) fx_.power(f.text, Moment::Hit, f.pos + Vec3{0, 1, 0}, 1.4f, {0, 1, 0}, f.color); break;
      case Fx::Cue: if (fx_.has(f.text)) fx_.play(f.text, f.pos, std::clamp(f.size, .7f, 8.f)); break;
      case Fx::Reaction: if (fx_.has("react_" + f.text)) fx_.play("react_" + f.text, f.pos, std::clamp(f.size, 1.f, 8.f)); break;
      case Fx::Spark:
        if (!f.text.empty()) fx_.power(f.text, Moment::Hit, f.pos, 1, f.to, f.color);
        else fx_.play("spark", f.pos, 1, length(f.to) > .1f ? f.to : Vec3{0, 1, 0}, f.color);
        break;
      case Fx::PropGone: {
        const PropType t = PropType(f.unit);
        const bool green = t == PropType::Tree || t == PropType::Pine || t == PropType::Palm || t == PropType::Bush;
        std::vector<RemovedVoxel> bits;
        const int n = green ? 26 : propDef(t).mass > 500 ? 34 : 12;
        for (int i = 0; i < n; i++) { const float a = hash2f(i, int(f.pos.x * 8)) * kTau, h = hash2f(i, int(f.pos.z * 8), 3); bits.push_back({f.pos + Vec3{std::cos(a) * .8f, .3f + h * f.size, std::sin(a) * .8f}, uint8_t(green ? (h > .35f ? (i % 2 ? mat::Leaf : mat::LeafDark) : mat::Trunk) : i % 3 ? mat::MetalDark : mat::Steel)}); }
        fx_.debris(bits, f.pos, f.to * .3f);
        const bool rock = std::string(propDef(t).material) == "rock";
        if (rock) for (auto& b : bits) b.mat = mat::Rubble;
        const char* broke = green ? "break_tree" : t == PropType::Hydrant ? "break_hydrant" : t == PropType::Lamp ? "break_power" : t == PropType::Bench ? "break_wood" : t == PropType::Rock ? "crater" : propDef(t).mass > 500 ? "break_car" : "break_metal";
        fx_.play(broke, f.pos + Vec3{0, green ? f.size * .5f : .8f, 0}, green ? std::min(f.size * .4f, 3.f) : t == PropType::Hydrant ? 1.f : 2.2f);
        break;
      }
      case Fx::Roar: shake_ = std::max(shake_, std::min(.1f * f.size, .9f)); fx_.play("roar", f.pos, f.size); fx_.ring(f.pos, f.size * 1.6f, rgb(0xffffff), .6f); break;
      case Fx::Message: message(f.text); break;
      case Fx::Alerted: views_[f.unit].alertMark = f.text; views_[f.unit].alertAge = 0; break;
    }
  }
  shake_ = std::max(shake_, fx_.takeShake() * .8f);
  if (const Color c = fx_.takeFlash(); float(c.a) / 255 > flash_.w) flash_ = {float(c.r) / 255, float(c.g) / 255, float(c.b) / 255, float(c.a) / 255};
}

void Client::groundRing(Vec3 c, float radius, float width, Color col) {
  const World& w = game_->world;
  const int n = std::clamp(int(radius * 8), 18, 56);
  std::vector<Vertex3> v;
  auto at = [&](float a, float q) { Vec3 p = c + yawDir(a) * q; p.y = std::max({w.groundHeight(p.x, p.z), w.waterSurface(p.x, p.z), c.y}) + .08f; return p; };
  for (int i = 0; i < n; i++) {
    const float a = kTau * float(i) / float(n), b = kTau * float(i + 1) / float(n);
    Vec3 p0 = at(a, radius - width), p1 = at(b, radius - width), q0 = at(a, radius), q1 = at(b, radius);
    v.insert(v.end(), {{p0, col}, {q0, col}, {q1, col}, {p0, col}, {q1, col}, {p1, col}});
  }
  r_->overlay(v.data(), int(v.size()));
}

void Client::drawGroundMarks(float alpha) {
  const Game& g = *game_;
  const World& w = g.world;
  for (UnitId id : selected_) {
    const Unit* u = g.unit(id);
    if (!u) continue;
    Vec3 p = lerp(u->prevPos, u->pos, alpha);
    if (u->move == Move::Air || u->move == Move::Leap) {  // show the spot below a flyer
      const float floor = std::max(w.floorHeight(p.x, p.y, p.z), w.waterSurface(p.x, p.z));
      std::vector<Vertex3> stalk;
      const Color c = withAlpha(rgb(0xffe080), .35f);
      const Vec3 s = cam_.right * .05f, a{p.x, floor, p.z};
      stalk = {{a - s, c}, {a + s, c}, {p + s, c}, {a - s, c}, {p + s, c}, {p - s, c}};
      r_->overlay(stalk.data(), 6);
      p.y = floor;
    }
    if (g.underWater(*u)) { drawDiverMark(*u, p, withAlpha(rgb(0x90f0ff), .7f)); p.y = w.waterSurface(p.x, p.z); }
    else if (u->move == Move::Water) p.y = w.waterSurface(p.x, p.z);
    const bool act = id == (active_ < int(selected_.size()) ? selected_[size_t(active_)] : -1);
    groundRing(p, u->radius() + .45f, .14f, withAlpha(act ? rgb(0xffd860) : rgb(0xd8e8e0), .85f));
    Vec3 from = p;  // queued orders
    for (auto& o : u->orders) {
      const Unit* t = g.unit(o.target);
      Vec3 to = t ? t->pos : o.pos;
      const Color c = withAlpha(o.type == Order::Move || o.type == Order::TravelTo ? rgb(0x80ffb0) : rgb(0xff8060), .5f);
      Vec3 d = to - from, s = normalize(Vec3{d.z, 0, -d.x}) * .06f;
      const int n = std::clamp(int(length(d) / 1.5f), 1, 60);
      std::vector<Vertex3> v;
      for (int i = 0; i < n; i++) {
        Vec3 a = lerp(from, to, float(i) / float(n)), b = lerp(from, to, (float(i) + .5f) / float(n));
        a.y = w.waterSurface(a.x, a.z) + .1f; b.y = w.waterSurface(b.x, b.z) + .1f;
        v.insert(v.end(), {{a - s, c}, {a + s, c}, {b + s, c}, {a - s, c}, {b + s, c}, {b - s, c}});
      }
      r_->overlay(v.data(), int(v.size()));
      from = to;
    }
  }
  if (const Unit* h = g.unit(hover_); h && !h->down) groundRing(h->pos, h->radius() + .5f, .1f, withAlpha(hostile(Team::Heroes, h->team) ? rgb(0xff5040) : rgb(0xffffff), .8f));
  if (hoverProp_ >= 0 && hoverProp_ < int(w.props.size()) && w.props[size_t(hoverProp_)].alive) { const Prop& p = w.props[size_t(hoverProp_)]; groundRing(p.pos, std::max(propDef(p.type).radius, .5f) * p.scale + .5f, .12f, withAlpha(rgb(0xffe080), .7f)); }
  for (auto& p : pings_) { const float t = p.age / .45f; groundRing(p.pos, 1.3f * (1 - t) + .2f, .16f, withAlpha(p.c, 1 - t)); }

  // Cones of sight, cut off by walls.
  for (auto& u : g.units) {
    if (!u.active || u.down || u.team != Team::Villains || u.def->boss || u.alert == Alert::Fighting) continue;
    if (!showSight_ && u.id != hover_) continue;
    if (!r_->visible(u.pos, u.def->sight)) continue;
    const float range = u.def->sight * (u.alert == Alert::Calm ? .8f : 1.f), half = u.def->sightAngle * .5f;
    const Color in = withAlpha(u.alert == Alert::Calm ? rgb(0x70e070) : rgb(0xffc040), .30f), edge = withAlpha(in, .10f);
    const Vec3 eye = u.pos + Vec3{0, u.height * .9f, 0};
    constexpr int kRays = 22;
    Vec3 tip[kRays + 1];
    for (int i = 0; i <= kRays; i++) {
      const Vec3 d = yawDir(u.yaw - half + 2 * half * float(i) / kRays);
      RayHit h = w.voxels.raycast(eye - Vec3{0, .5f, 0}, d, range);
      tip[i] = u.pos + d * (h.hit ? h.dist : range);
      tip[i].y = w.groundHeight(tip[i].x, tip[i].z) + .1f;
    }
    std::vector<Vertex3> v;
    for (int i = 0; i < kRays; i++) v.insert(v.end(), {{u.pos + Vec3{0, .1f, 0}, in}, {tip[i], edge}, {tip[i + 1], edge}});
    r_->overlay(v.data(), int(v.size()));
  }
}

void Client::drawCape(const Unit& u, UnitView& v, const Look& l, const Mat4* bones, float dt) {
  const float s = u.height / 1.8f, seg = .24f * s;
  const Vec3 j = l.rig->joints[Chest];
  const Vec3 root = transform(bones[Chest], j + Vec3{0, l.rig->baseHeight * .115f, -.11f});
  const Vec3 side = normalize(transform(bones[Chest], j + Vec3{1, 0, 0}) - transform(bones[Chest], j));
  const Vec3 behind = yawDir(u.yaw) * -1.f;
  if (v.fresh) for (int i = 0; i < 6; i++) v.cape[i] = root + Vec3{0, -seg * float(i), 0} + behind * .1f;
  v.cape[0] = root;
  const float speed = length(u.vel);
  for (int i = 1; i < 6; i++) {
    const float flap = std::sin(time_ * (5 + speed * .5f) - float(i) * 1.1f + float(u.id)) * (.3f + speed * .06f);
    v.cape[i] += (Vec3{0, -7, 0} + behind * 1.3f + side * (flap * .5f) + Vec3{0, flap * std::min(speed * .1f, 1.f), 0}) * std::min(dt * (1.2f + float(i) * .2f), .1f);
    Vec3 d = v.cape[i] - v.cape[i - 1];
    v.cape[i] = v.cape[i - 1] + normalize(d) * seg;
    // Keep it behind the legs.
    const float front = dot(v.cape[i] - u.pos, behind);
    if (front < .16f * s && u.move != Move::Thrown && u.move != Move::Air) v.cape[i] += behind * (.16f * s - front);
  }
  Vertex3 t[5 * 6];
  int n = 0;
  for (int i = 0; i < 5; i++) {
    const float w0 = (.19f + .045f * float(i)) * s, w1 = (.19f + .045f * float(i + 1)) * s;
    const Color c = i == 4 ? mix(l.capeColor, rgb(0), .25f) : l.capeColor;
    const Vec3 a = v.cape[i] - side * w0, b = v.cape[i] + side * w0, c2 = v.cape[i + 1] + side * w1, d = v.cape[i + 1] - side * w1;
    for (Vec3 p : {a, b, c2, a, c2, d}) t[n++] = {p, c};
  }
  r_->solid(t, n);
}

void Client::drawUnit(const Unit& u, UnitView& v, float alpha, float dt) {
  const Look& l = looks_.forUnit(*r_, *u.def);
  const Rig& g = *l.rig;
  const Object* inHand = game_->held(u);
  const Pose want = targetPose(u, game_->time, inHand);
  if (v.fresh) v.pose = want; else blendPose(v.pose, want, dt, u.scale.ratio);
  const Mat4 root = rootTransform(u, alpha, g.baseHeight);
  Mat4 bones[kBones];
  poseToMatrices(v.pose, g.joints, g.body >= 0 ? g.align : nullptr, root, bones);

  const Vitals vit = game_->vitals(u);
  Color glow = rgb(0, 0);
  if (vit.stunned) glow = withAlpha(rgb(0x90c8ff), .5f);
  if (vit.burning) glow = withAlpha(rgb(0xff8030), .55f);
  if (vit.shielded) glow = withAlpha(rgb(0x70c8ff), .6f + .2f * std::sin(time_ * 8));
  if (u.pending && u.pending->heavy) glow = withAlpha(u.pending->color, .8f);
  const bool chosen = std::find(selected_.begin(), selected_.end(), u.id) != selected_.end();
  const Color sil = u.down ? rgb(0, 0) : u.team == Team::Heroes ? withAlpha(chosen ? rgb(0xffe070) : rgb(0x70d8ff), 1) : u.team == Team::Civilians ? rgb(0, 0) : withAlpha(rgb(0xff5040), u.alert == Alert::Fighting ? 1.f : 0.f);
  // Small bodies flash hard. A big one is hit so often that it would stay white.
  const float flash = u.hitFlash * .7f / std::sqrt(std::max(std::max(u.height, u.def->length * .3f) / 1.8f, 1.f));

  if (g.body >= 0) {
    BodyInstance b;
    b.body = g.body; b.bones = bones; b.costume = &l.costume; b.glow = glow; b.flash = flash; b.silhouette = sil;
    r_->body(b);
  }
  auto part = [&](const RigPart& p) {
    ModelInstance m;
    m.model = p.model;
    const Quat a = g.body >= 0 ? g.align[p.bone] : Quat{};
    // Bone matrices act on rest-pose points; parts are modelled in the neutral pose, so undo the alignment.
    m.xform = bones[p.bone] * makeTransform(g.joints[p.bone], Quat{-a.x, -a.y, -a.z, a.w}) * translation(p.at);
    m.tintA = l.partA; m.tintB = l.partB;
    m.flash = flash;
    m.emissive = float(glow.a) / 255.f * .35f;
    r_->model(m);
  };
  for (auto& p : g.parts) part(p);
  for (auto& p : l.extras) if (!inHand || p.bone != HandR) part(p);   // hands full
  if (inHand) drawObject(*inHand, heldTransform(u, *inHand, transform(bones[HandL], g.joints[HandL]), transform(bones[HandR], g.joints[HandR]), u.prevYaw + wrapAngle(u.yaw - u.prevYaw) * alpha));
  if (!g.tail.empty()) {
    Mat4 at = bones[Pelvis] * makeTransform(g.joints[Pelvis] + Vec3{0, -.6f, -2.2f}, rotX(-.35f));
    for (size_t i = 0; i < g.tail.size(); i++) {
      const float sway = std::sin(time_ * 1.5f - float(i) * .7f) * .22f + (u.act == Act::Slam ? std::sin(u.actTime * 9) * .3f : 0);
      at = at * makeTransform({0, 0, i ? -g.tailStep : 0}, rotY(sway) * rotX(i < 3 ? -.10f : .16f));
      ModelInstance m;
      m.model = g.tail[i]; m.xform = at; m.tintA = l.partA; m.tintB = l.partB; m.flash = flash;
      r_->model(m);
    }
  }
  if (!u.spine.empty()) drawSpine(u, l, alpha, flash);
  if (l.cape) drawCape(u, v, l, bones, dt);
  v.fresh = false;
  // Streaks behind anything moving at superhero speed.
  const float speed = length(u.vel);
  if (dt > 0 && speed > 17 && !u.down && (v.trail -= dt) <= 0) {
    v.trail = .02f;
    const bool energy = u.def->flies || u.move == Move::Dash;
    fx_.trail(u.chest() - u.vel * .02f, energy ? .34f : .28f, energy ? l.costume.accent : rgb(0xb0a898), !energy);
  }
  // What the rules say is happening to this body.
  const Vec3 feet = lerp(u.prevPos, u.pos, alpha);
  if (!u.down && dt > 0) {
    int shown = 0;
    for (auto& s : game_->rules->statuses(u.combat)) if (shown < 4 && fx_.has("status_" + s)) { fx_.sustain("status_" + s, feet, u.height, dt); shown++; }
  }
}

void Client::drawConditions(float dt) {
  for (auto& f : fieldFx_) f.seen = false;
  for (auto& f : game_->rules->fields()) {
    auto known = std::find_if(fieldFx_.begin(), fieldFx_.end(), [&](const FieldFx& x) { return !x.seen && x.id == f.id && length(x.pos - f.pos) < .5f; });
    if (known == fieldFx_.end()) known = fieldFx_.insert(known, {f.id, f.pos, fx_.field("field_" + f.id, f.pos, f.radius, 600), false});
    known->seen = true;
  }
  for (auto& f : fieldFx_) if (!f.seen) fx_.stopField(f.fx);
  fieldFx_.erase(std::remove_if(fieldFx_.begin(), fieldFx_.end(), [](const FieldFx& f) { return !f.seen; }), fieldFx_.end());
  if (dt > 0) for (auto& s : game_->rules->scenes()) fx_.sustain("scene_" + s, cam_.focus, 22, dt);
}

void Client::drawObject(const Object& o, const Mat4& at) {
  ModelInstance m;
  if (o.chunk) {
    auto it = chunkModels_.find(o.id);
    if (it == chunkModels_.end()) it = chunkModels_.emplace(o.id, r_->addModel(o.volume, kVoxel, {float(o.volume.nx) * .5f, 0, float(o.volume.nz) * .5f})).first;
    m.model = it->second;
    m.xform = at;
  } else {
    m.model = looks_.prop(o.type);
    m.xform = at * makeTransform({}, {}, {o.scale, o.scale, o.scale});
  }
  m.tintA = o.tint; m.tintB = rgb(0xd0ccc0);
  r_->model(m);
}

void Client::drawWorld(float alpha, float dt) {
  World& w = game_->world;
  // Map changes since the last frame.
  if (auto d = w.takeHeightDirty(); !d.empty()) r_->updateHeights(w.heights(), d.z0, d.z1);
  if (auto d = w.takeGroundDirty(); !d.empty()) r_->updateGround(w.groundTypes(), d.x0, d.z0, d.x1, d.z1);
  r_->syncVoxels(w.voxels, 32);
  syncWater();

  // Camera.
  const float k = 1 - std::exp(-dt * 16), real = dt > 0 ? k : .25f;
  zoom_ = lerp(zoom_, wantZoom_, real);
  cam_.focus = lerp(cam_.focus, wantFocus_, real);
  cam_.yaw += wrapAngle(wantYaw_ - cam_.yaw) * real;
  cam_.pixelsPerMetre = zoom_;
  cam_.pitch = lerp(1.12f, .76f, smoothstep(2.5f, 7, zoom_));   // more like a map when far out
  shake_ = std::max(0.f, shake_ - dt * 1.9f);
  Camera c = cam_;
  const float s = shake_ * shake_ * 1.6f + shake_ * .25f;
  c.focus += Vec3{std::sin(time_ * 71) * s, std::sin(time_ * 83) * s * .6f, std::cos(time_ * 77) * s};
  r_->begin(c, w_, h_, time_);
  cam_.right = c.right; cam_.up = c.up; cam_.back = c.back; cam_.halfW = c.halfW; cam_.halfH = c.halfH;

  int standing = 0;
  for (auto& p : w.props) standing += p.alive;
  if (std::exchange(propsStanding_, standing) != standing) r_->sceneryChanged();
  for (auto& p : w.props) {
    if (!p.alive) continue;
    const PropDef& d = propDef(p.type);
    if (!r_->sceneryVisible(p.pos + Vec3{0, d.height * .5f, 0}, d.height * .6f + d.radius)) continue;
    ModelInstance m;
    m.model = looks_.prop(p.type);
    Quat q = rotY(p.yaw);
    if (p.lean != 0) q = q * rotX(p.lean);
    else if (p.type == PropType::Tree || p.type == PropType::Palm) q = rotX(.012f * std::sin(time_ * 1.3f + p.pos.x)) * q;
    m.xform = makeTransform(p.pos + Vec3{0, p.lean != 0 ? std::min(d.box.x * .3f, .8f) * p.scale : 0, 0}, q, {p.scale, p.scale, p.scale});
    m.tintA = p.tint; m.tintB = rgb(0xd0ccc0);
    m.fixed = true;
    r_->model(m);
  }
  for (auto& u : game_->units) {
    if (!u.active) continue;
    UnitView& v = views_[u.id];
    v.alertAge += dt;
    if (!r_->visible(u.chest(), u.height + u.def->length)) { v.fresh = true; continue; }
    drawUnit(u, v, alpha, dt);
    if (u.team == Team::Heroes && !u.down && !strategic()) r_->reveal(lerp(u.prevPos, u.pos, alpha) + Vec3{0, u.height * .5f, 0}, 2.2f + u.height);
  }
  for (auto& b : game_->projectiles) {
    const Vec3 p = lerp(b.prev, b.pos, alpha);
    if (b.prop >= 0) {
      ModelInstance m;
      m.model = looks_.prop(b.propType);
      const PropDef& d = propDef(b.propType);
      m.xform = makeTransform(p, axisAngle({.8f, .5f, .2f}, game_->time * b.spin)) * translation({0, -d.height * .4f, 0});
      m.tintA = b.tint; m.tintB = rgb(0xd0ccc0);
      r_->model(m);
      if (dt > 0) fx_.trail(p, .5f, rgb(0xa09888), true);
      continue;
    }
    fx_.powerBolt(b.power->fx, p, b.vel, b.power->radius, b.power->color, dt);
  }

  for (auto& o : game_->objects) {
    if (o->dead || o->holder >= 0) continue;
    drawObject(*o, thrownTransform(*o, alpha));
    if (dt > 0 && length(o->vel) > 8) fx_.trail(lerp(o->prevPos, o->pos, alpha), std::min(.3f + o->radius * .5f, 2.f), rgb(0xa09888), true);
  }
  for (auto it = chunkModels_.begin(); it != chunkModels_.end();) {
    bool there = false;
    for (auto& o : game_->objects) there |= o->id == it->first;
    if (there) ++it; else { r_->removeModel(it->second); it = chunkModels_.erase(it); }
  }

  // Falling masonry. Each piece gets a mesh of its own while it lasts.
  std::set<int> alive;
  for (auto& f : game_->falling) {
    alive.insert(f.id);
    auto it = pieceModels_.find(f.id);
    if (it == pieceModels_.end()) it = pieceModels_.emplace(f.id, r_->addModel(f.piece.volume, kVoxel, {})).first;
    ModelInstance m;
    m.model = it->second;
    m.xform = f.placed(lerp(f.prevPos, f.pos, alpha), lerp(f.prevTilt, f.tilt, alpha));
    r_->model(m);
  }
  for (auto it = pieceModels_.begin(); it != pieceModels_.end();) if (!alive.count(it->first)) { r_->removeModel(it->second); it = pieceModels_.erase(it); } else ++it;

  drawGroundMarks(alpha);
  drawConditions(dt);
  drawSea(dt);
  if (dt > 0) fx_.update(dt, w);
  fx_.draw(*r_, cam_, w);
  for (auto& p : pings_) p.age += dt > 0 ? dt : .016f;
  pings_.erase(std::remove_if(pings_.begin(), pings_.end(), [](const Ping& p) { return p.age > .45f; }), pings_.end());
  if (flash_.w > .004f) { r_->setFlash({uint8_t(flash_.x * 255), uint8_t(flash_.y * 255), uint8_t(flash_.z * 255), uint8_t(flash_.w * 255)}); flash_.w *= .78f; }
  r_->end();
}

// Plays the battle by itself, for screenshots and watching, and keeps the camera on the action.
void Client::demoThink() {
  Game& g = *game_;
  if (!autoplay(g, demoNext_)) return;
  Vec3 mid;
  int n = 0;
  for (auto& u : g.units) if (u.team == Team::Heroes && !u.down) { mid += u.pos; n++; }
  if (!n) return;
  // Watch the hero nearest the action rather than an empty spot between them all.
  mid = mid * (1 / float(n));
  Vec3 look = mid;
  float bd = 1e9f;
  for (auto& u : g.units) if (u.team == Team::Heroes && !u.down) for (auto& o : g.units) if (o.active && !o.down && hostile(u.team, o.team)) { const float d = distXZ(u.pos, o.pos) + distXZ(u.pos, mid) * .5f - (o.def->boss ? 20.f : 0.f); if (d < bd) { bd = d; look = lerp(u.pos, o.pos, .4f); } }
  wantFocus_ = lerp(wantFocus_, look, .3f);
}

}  // namespace neo
