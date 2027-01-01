#include <cstdio>
#include "client/client.h"
#include "world/terrain.h"

namespace neo {

bool Client::init(Renderer& r, const std::string& assets, std::string& error) {
  r_ = &r;
  std::vector<std::string> errors;
  powerData_ = loadData(assets + "/data/powers.txt", errors);
  defs_ = loadDefs(loadData(assets + "/data/units.txt", errors), errors);
  fx_.load(loadData(assets + "/data/effects.txt", errors), errors);
  audio_.load(loadData(assets + "/data/sounds.txt", errors), assets, errors);
  std::string probe;
  const std::string rules = readFile(assets + "/combat/00_rules.def", probe) ? assets + "/combat" : assets + "/../combat/data";
  combatData_.addFolder(rules);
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
  views_.clear();
  popups_.clear();
  fx_.clear();
  audio_.stopAll();
  battleHeat_ = 0;
  game_ = std::make_unique<Game>(defs_, makePlaceholderRules(powerData_, seed, errors), seed);
  game_->startMission(heroes_);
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

void Client::startAudio() {
  std::string err;
  if (!audio_.start(err)) std::fprintf(stderr, "Audio disabled: %s\n", err.c_str());
}

SpatialParams Client::spatialFor(Vec3 pos, Vec3 vel) const {
  SpatialParams sp;
  sp.vel = vel;
  if (!game_) return sp;
  const VoxelWorld& vox = game_->world.voxels;

  // 1. Voxel line-of-sight occlusion toward the zoom-elevated camera listening point,
  //    scaled by estimated obstacle thickness (thin wall vs. concrete skyscraper).
  const float camAlt = AudioEngine::listenerAltitude(zoom_);
  const Vec3 src = pos + Vec3{0, 1.5f, 0};
  const Vec3 ear = cam_.focus + cam_.back * (camAlt * 1.15f) + Vec3{0, camAlt * 0.35f, 0};
  const Vec3 toEar = ear - src;
  const float dist = length(toEar);
  if (dist > 3.f) {
    const Vec3 dir = toEar * (1.f / dist);
    const RayHit h1 = vox.raycast(src, dir, dist - 2.f);
    if (h1.hit) {
      const RayHit h2 = vox.raycast(ear, dir * -1.f, dist - 2.f);
      const float thickness = h2.hit ? std::max(0.5f, dist - h1.dist - h2.dist) : 4.f;
      sp.occlusion = std::clamp(0.35f + thickness * 0.07f, 0.35f, 0.92f);
    }
  }

  // 2. Urban canyon enclosure: 4 short horizontal probes around the source.
  static const Vec3 dirs[4] = {{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}};
  const Vec3 probe = pos + Vec3{0, 3.f, 0};
  float enc = 0.f;
  for (const Vec3& d : dirs) {
    const RayHit h = vox.raycast(probe, d, 18.f);
    if (h.hit) enc += 0.25f * (1.f - h.dist / 18.f);
  }
  sp.enclosure = clamp01(enc * 1.25f);
  return sp;
}

void Client::updateAmbient(float dt) {
  if (!game_) return;
  const World& w = game_->world;
  AmbientState st;
  st.altitude = clamp01((10.f - zoom_) / 7.5f);
  st.paused = paused ? 1.f : 0.f;

  // 5-point sample around camera focus for river water & downtown building density.
  static const float ox[5] = {0.f, 14.f, -14.f, 0.f, 0.f};
  static const float oz[5] = {0.f, 0.f, 0.f, 14.f, -14.f};
  float water = 0.f, urban = 0.f;
  for (int i = 0; i < 5; i++) {
    const float sx = cam_.focus.x + ox[i], sz = cam_.focus.z + oz[i];
    const float gh = w.groundHeight(sx, sz);
    if (gh < kWaterLevel + 0.8f) water += 0.2f;
    else if (w.voxels.topBelow(sx, 60.f, sz) > gh + 2.5f) urban += 0.2f;
  }
  st.water = water;
  st.urban = urban;

  // Live battle tension from nearby fighting units, kaiju presence, and recent blasts.
  battleHeat_ = std::max(0.f, battleHeat_ - dt * 0.18f);
  float combat = 0.f;
  for (const auto& u : game_->units) {
    if (!u.active || u.down) continue;
    const float d = distXZ(u.pos, cam_.focus);
    if (d > 85.f) continue;
    const float prox = 1.f - d / 85.f;
    if (u.def->boss) combat += 0.45f * prox;
    else if (u.alert == Alert::Fighting) combat += 0.06f * prox;
  }
  st.battle = clamp01(std::max(battleHeat_, combat));
  audio_.setAmbient(st);
}

void Client::frame(float dt, int fbW, int fbH) {
  dt = std::min(dt, .1f);
  w_ = fbW; h_ = fbH;
  const double t0 = timeSeconds();
  audio_.setListener(cam_.focus, cam_.right, zoom_);
  if (!paused) step(dt);
  takeFx();
  updateAmbient(dt);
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
      case Fx::Explosion: {
        const std::string& kind = f.text.empty() || f.text == "bullet" ? "fire" : f.text;
        fx_.play(kind, f.pos, f.size, {0, 1, 0}, f.color);
        fx_.ring(f.pos + Vec3{0, .1f, 0}, f.size * 1.7f, mix(f.color, rgb(0xffffff), .4f), .32f);
        const std::string& sfx = audio_.hasSound(kind) ? kind : "fire";
        audio_.play(sfx, f.pos, std::clamp(0.55f + f.size * 0.16f, 0.5f, 1.5f), std::clamp(1.18f - f.size * 0.055f, 0.58f, 1.15f), spatialFor(f.pos));
        battleHeat_ = std::min(1.f, battleHeat_ + 0.18f * near);
        if (f.size > 4 && near > .3f) { hitStop_ = .05f; flash_ = {1, .95f, .8f, .16f * near}; }
        break;
      }
      case Fx::Impact:
        fx_.play(f.size > 1.4f ? "thud" : "impact", f.pos, f.size, length(f.to) > .1f ? f.to : Vec3{0, 1, 0}, f.color);
        audio_.play(f.size > 1.4f ? "thud" : "impact", f.pos, std::clamp(0.5f + f.size * 0.28f, 0.45f, 1.4f), std::clamp(1.15f - f.size * 0.12f, 0.6f, 1.15f), spatialFor(f.pos));
        if (f.size > 1.4f) { fx_.play("impact", f.pos, f.size, f.to, f.color); shake_ = std::max(shake_, .25f * near); hitStop_ = std::max(hitStop_, .03f * near); }
        break;
      case Fx::WallBreak:
        fx_.debris(f.voxels, f.pos, f.to);
        audio_.play("wall_break", f.pos, std::clamp(0.45f + f.size * 0.08f, 0.4f, 1.3f), std::clamp(1.12f - f.size * 0.03f, 0.7f, 1.15f), spatialFor(f.pos));
        battleHeat_ = std::min(1.f, battleHeat_ + 0.08f * near);
        shake_ = std::max(shake_, std::min(.05f * f.size, .4f) * near);
        break;
      case Fx::Collapse:
        fx_.play("collapse", f.pos, std::min(f.size, 5.f));
        audio_.play("collapse", f.pos, std::clamp(0.75f + f.size * 0.12f, 0.7f, 1.5f), std::clamp(1.08f - f.size * 0.05f, 0.62f, 1.08f), spatialFor(f.pos));
        battleHeat_ = std::min(1.f, battleHeat_ + 0.35f * near);
        shake_ = std::max(shake_, .5f * near);
        break;
      case Fx::CollapseDust: {
        for (int i = 0; i < 3; i++) { const float a = float(i) * 2.1f + time_ * 5; fx_.play("collapse", {f.pos.x + std::sin(a) * f.to.x * .5f, f.pos.y + .5f, f.pos.z + std::cos(a) * f.to.z * .5f}, 1.2f); }
        fx_.debris(f.voxels, f.pos, {0, 2, 0});
        audio_.play("collapse", f.pos, std::clamp(0.55f + f.size * 0.04f, 0.5f, 1.35f), 0.9f, spatialFor(f.pos));
        shake_ = std::max(shake_, std::min(f.size * .03f, .6f) * near);
        break;
      }
      case Fx::Muzzle: {
        fx_.play(f.text == "bullet" || f.text == "rocket" ? "muzzle" : "spark", f.pos, f.size, f.to, f.color);
        const char* sfx = f.text == "bullet" ? "muzzle_bullet" : f.text == "rocket" ? "muzzle_rocket" : f.text == "lightning" ? "muzzle_lightning" : "muzzle_energy";
        audio_.play(sfx, f.pos, std::clamp(0.75f + f.size * 0.1f, 0.6f, 1.25f), 1.f, spatialFor(f.pos));
        break;
      }
      case Fx::BeamLine: {
        fx_.beam(f.pos, f.to, f.size * .8f, f.color, .38f);
        fx_.play("energy", f.to, 2, {0, 1, 0}, f.color);
        const Vec3 mid = lerp(f.pos, f.to, 0.35f);
        audio_.play("beam", mid, std::clamp(0.8f + f.size * 0.25f, 0.7f, 1.5f), std::clamp(1.15f - f.size * 0.12f, 0.55f, 1.15f), spatialFor(mid));
        battleHeat_ = std::min(1.f, battleHeat_ + 0.22f * near);
        shake_ = std::max(shake_, .35f * near);
        hitStop_ = .04f;
        break;
      }
      case Fx::Lightning: {
        fx_.lightning(f.pos, f.to, f.color, .2f);
        const Vec3 mid = lerp(f.pos, f.to, 0.5f);
        audio_.play("lightning", mid, 0.95f, 1.f, spatialFor(mid));
        battleHeat_ = std::min(1.f, battleHeat_ + 0.10f * near);
        if (near > .2f) flash_ = {.8f, .88f, 1, .07f * near};
        break;
      }
      case Fx::Slash:
        fx_.slash(f.pos, f.to, f.size, f.color);
        audio_.play("slash", f.pos, std::clamp(0.65f + f.size * 0.15f, 0.5f, 1.2f), std::clamp(1.15f - f.size * 0.08f, 0.65f, 1.2f), spatialFor(f.pos));
        break;
      case Fx::Wave:
        fx_.ring(f.pos + Vec3{0, .2f, 0}, f.size, f.color, .38f, f.to);
        fx_.play("wind", f.pos, std::min(f.size * .4f, 4.f), {0, 1, 0}, f.color);
        audio_.play(f.text == "lightning" ? "lightning" : "wind", f.pos, std::clamp(0.75f + f.size * 0.04f, 0.65f, 1.35f), std::clamp(1.1f - f.size * 0.02f, 0.65f, 1.1f), spatialFor(f.pos));
        if (f.text == "lightning") for (int i = 0; i < 7; i++) fx_.lightning(f.pos + Vec3{0, 1.2f, 0}, f.pos + yawDir((length(f.to) > .1f ? dirYaw(f.to) : 0) + (float(i) - 3) * .28f) * f.size + Vec3{0, .8f, 0}, f.color, .25f);
        shake_ = std::max(shake_, .4f * near);
        break;
      case Fx::Ring: fx_.ring(f.pos + Vec3{0, .15f, 0}, f.size, f.color, .5f); break;
      case Fx::Footfall:
        fx_.play("footfall", f.pos, f.size * .5f);
        audio_.play("footfall", f.pos, std::clamp(0.35f + f.size * 0.1f, 0.3f, 1.4f), std::clamp(1.25f - f.size * 0.06f, 0.45f, 1.2f), spatialFor(f.pos));
        shake_ = std::max(shake_, std::min(.04f * f.size, .55f) * near);
        break;
      case Fx::Splash:
        fx_.play("splash", f.pos, f.size);
        audio_.play("splash", f.pos, std::clamp(0.6f + f.size * 0.18f, 0.5f, 1.35f), std::clamp(1.12f - f.size * 0.06f, 0.6f, 1.15f), spatialFor(f.pos));
        break;
      case Fx::Shout: if (popups_.size() < 24) { Popup p{f.pos, f.text, f.color, f.size}; p.comic = true; p.life = .85f; p.tilt = (hash2f(int(f.pos.x * 9), int(time_ * 60)) - .3f) * .9f; popups_.push_back(p); } break;
      case Fx::Damage: if (f.size >= 3 && popups_.size() < 40) { Popup p{f.pos, std::to_string(int(f.size + .5f)), f.color, f.size > 30 ? 1.5f : 1.f}; p.life = .6f; p.drift = {(hash2f(int(f.size * 17), int(time_ * 90)) - .5f) * 40, -46}; popups_.push_back(p); } break;
      case Fx::Heal:
        fx_.play("heal", f.pos, 2, {0, 1, 0}, f.color);
        audio_.play("heal", f.pos, 0.9f, 1.f, spatialFor(f.pos));
        break;
      case Fx::Down:
        if (const Unit* u = game_->unit(f.unit); u && u->team == Team::Heroes) { message(f.text + " IS DOWN"); audio_.playUi("down", 1.0f); }
        else audio_.play("thud", f.pos, 0.85f, 0.8f, spatialFor(f.pos));
        break;
      case Fx::Dashed: {
        fx_.play("whoosh", f.pos, f.size * 1.4f);
        fx_.ring(f.pos + Vec3{0, .1f, 0}, f.size * 1.6f, f.color, .25f);
        const Unit* u = game_->unit(f.unit);
        audio_.play("whoosh", f.pos, std::clamp(0.75f + f.size * 0.15f, 0.65f, 1.25f), 1.f, spatialFor(f.pos, u ? u->vel : Vec3{}));
        break;
      }
      case Fx::Launch:
        if (f.size > 10) audio_.play("launch", f.pos, std::clamp(f.size * 0.045f, 0.5f, 1.25f), 1.f, spatialFor(f.pos, f.to * f.size));
        if (f.size > 14) hitStop_ = std::max(hitStop_, .035f * near);
        break;
      case Fx::Shield:
        views_[f.unit].shield = f.size;
        audio_.play("shield", f.pos, 0.85f, 1.f, spatialFor(f.pos));
        break;
      case Fx::Spark:
        fx_.play("spark", f.pos, 1, length(f.to) > .1f ? f.to : Vec3{0, 1, 0}, f.color);
        audio_.play("spark", f.pos, 0.75f, 1.f, spatialFor(f.pos));
        break;
      case Fx::PropGone: {
        const PropType t = PropType(f.unit);
        const bool green = t == PropType::Tree || t == PropType::Pine || t == PropType::Palm || t == PropType::Bush;
        std::vector<RemovedVoxel> bits;
        const int n = green ? 26 : propDef(t).mass > 500 ? 34 : 12;
        for (int i = 0; i < n; i++) { const float a = hash2f(i, int(f.pos.x * 8)) * kTau, h = hash2f(i, int(f.pos.z * 8), 3); bits.push_back({f.pos + Vec3{std::cos(a) * .8f, .3f + h * f.size, std::sin(a) * .8f}, uint8_t(green ? (h > .35f ? (i % 2 ? mat::Leaf : mat::LeafDark) : mat::Trunk) : i % 3 ? mat::MetalDark : mat::Steel)}); }
        fx_.debris(bits, f.pos, f.to * .3f);
        if (!green && propDef(t).mass > 500) {
          fx_.play("fire", f.pos + Vec3{0, .8f, 0}, 2.2f);
          audio_.play("prop_car_boom", f.pos, 1.1f, 1.f, spatialFor(f.pos));
          battleHeat_ = std::min(1.f, battleHeat_ + 0.15f * near);
        } else {
          audio_.play(green ? "prop_wood" : "prop_metal", f.pos, 0.9f, 1.f, spatialFor(f.pos));
        }
        break;
      }
      case Fx::Roar:
        shake_ = std::max(shake_, std::min(.1f * f.size, .9f));
        fx_.ring(f.pos, f.size * 1.6f, rgb(0xffffff), .6f);
        audio_.play("roar", f.pos, std::clamp(0.95f + f.size * 0.05f, 0.9f, 1.5f), std::clamp(1.1f - f.size * 0.025f, 0.65f, 1.05f), spatialFor(f.pos));
        battleHeat_ = std::min(1.f, battleHeat_ + 0.45f * near);
        break;
      case Fx::Message:
        message(f.text);
        audio_.playUi("ui_banner", 0.9f);
        break;
      case Fx::Alerted:
        views_[f.unit].alertMark = f.text;
        views_[f.unit].alertAge = 0;
        audio_.play(f.text == "!" ? "alert_spotted" : "alert_curious", f.pos, 0.9f, 1.f, spatialFor(f.pos));
        break;
    }
  }
  shake_ = std::max(shake_, fx_.takeShake() * .8f);
}

void Client::groundRing(Vec3 c, float radius, float width, Color col) {
  const World& w = game_->world;
  const int n = std::clamp(int(radius * 8), 18, 56);
  std::vector<Vertex3> v;
  auto at = [&](float a, float q) { Vec3 p = c + yawDir(a) * q; p.y = std::max(w.groundHeight(p.x, p.z), c.y) + .08f; return p; };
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
      const float floor = std::max(w.floorHeight(p.x, p.y, p.z), kWaterLevel);
      std::vector<Vertex3> stalk;
      const Color c = withAlpha(rgb(0xffe080), .35f);
      const Vec3 s = cam_.right * .05f, a{p.x, floor, p.z};
      stalk = {{a - s, c}, {a + s, c}, {p + s, c}, {a - s, c}, {p + s, c}, {p - s, c}};
      r_->overlay(stalk.data(), 6);
      p.y = floor;
    }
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
        a.y = w.groundHeight(a.x, a.z) + .1f; b.y = w.groundHeight(b.x, b.z) + .1f;
        v.insert(v.end(), {{a - s, c}, {a + s, c}, {b + s, c}, {a - s, c}, {b + s, c}, {b - s, c}});
      }
      r_->overlay(v.data(), int(v.size()));
      from = to;
    }
  }
  if (const Unit* h = g.unit(hover_); h && !h->down) groundRing(h->pos, h->radius() + .5f, .1f, withAlpha(hostile(Team::Heroes, h->team) ? rgb(0xff5040) : rgb(0xffffff), .8f));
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

void Client::drawUnit(const Unit& u, UnitView& v, float alpha, float dt) {
  const Look& l = looks_.forUnit(*r_, *u.def);
  const Rig& g = *l.rig;
  const Pose want = targetPose(u, game_->time);
  if (v.fresh) v.pose = want; else blendPose(v.pose, want, dt, u.scale.ratio);
  const Mat4 root = rootTransform(u, alpha, g.baseHeight);
  Mat4 bones[kBones];
  poseToMatrices(v.pose, g.joints, g.body >= 0 ? g.align : nullptr, root, bones);

  const Vitals vit = game_->vitals(u);
  Color glow = rgb(0, 0);
  if (vit.stunned) glow = withAlpha(rgb(0x90c8ff), .5f);
  if (vit.burning) glow = withAlpha(rgb(0xff8030), .55f);
  if (vit.shielded) glow = withAlpha(rgb(0x70c8ff), .6f + .2f * std::sin(time_ * 8));
  if (u.pending && u.pending->damage > 20) glow = withAlpha(u.pending->color, .8f);
  const bool chosen = std::find(selected_.begin(), selected_.end(), u.id) != selected_.end();
  const Color sil = u.down ? rgb(0, 0) : u.team == Team::Heroes ? withAlpha(chosen ? rgb(0xffe070) : rgb(0x70d8ff), 1) : u.team == Team::Civilians ? rgb(0, 0) : withAlpha(rgb(0xff5040), u.alert == Alert::Fighting ? 1.f : 0.f);
  const float flash = u.hitFlash * .7f;

  FigureLight light;
  light.glow = glow; light.flash = flash; light.silhouette = sil;
  light.wingBeat = u.move == Move::Air ? .5f + length(u.vel) * .03f : 0;
  light.tailSwing = u.act == Act::Slam ? std::sin(u.actTime * 9) * .3f : 0;
  drawFigure(*r_, l, bones, light, time_, float(u.id));
  if (l.cape) {
    CapeMotion m;
    m.vel = u.vel; m.behind = yawDir(u.yaw) * -1.f; m.feet = u.pos; m.scale = u.height / 1.8f; m.time = time_; m.dt = dt; m.seed = float(u.id);
    m.loose = u.move == Move::Thrown || u.move == Move::Air; m.fresh = v.fresh;
    drawCape(*r_, l, bones, v.cape, m);
  }
  v.fresh = false;
  v.shield -= dt;
  // Streaks behind anything moving at superhero speed.
  const float speed = length(u.vel);
  if (dt > 0 && speed > 17 && !u.down && (v.trail -= dt) <= 0) {
    v.trail = .02f;
    const bool energy = u.def->flies || u.move == Move::Dash;
    fx_.trail(u.chest() - u.vel * .02f, energy ? .34f : .28f, energy ? l.costume.accent : rgb(0xb0a898), !energy);
  }
  if (vit.burning && dt > 0 && hash2f(int(time_ * 60), u.id) < .3f) fx_.play("muzzle", u.chest(), 1, {0, 1, 0});
}

void Client::drawWorld(float alpha, float dt) {
  World& w = game_->world;
  // Map changes since the last frame.
  if (auto d = w.takeHeightDirty(); !d.empty()) r_->updateHeights(w.heights(), d.z0, d.z1);
  if (auto d = w.takeGroundDirty(); !d.empty()) r_->updateGround(w.groundTypes(), d.x0, d.z0, d.x1, d.z1);
  r_->syncVoxels(w.voxels, 32);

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
    if (p.type == PropType::Tree || p.type == PropType::Palm) q = rotX(.012f * std::sin(time_ * 1.3f + p.pos.x)) * q;
    m.xform = makeTransform(p.pos, q, {p.scale, p.scale, p.scale});
    m.tintA = p.tint; m.tintB = rgb(0xd0ccc0);
    m.fixed = true;
    r_->model(m);
  }
  for (auto& u : game_->units) {
    if (!u.active) continue;
    UnitView& v = views_[u.id];
    v.alertAge += dt;
    if (!r_->visible(u.chest(), u.height)) { v.fresh = true; continue; }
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
    const std::string& fx = b.power->fx;
    const Vec3 dir = normalize(b.vel);
    const float len = fx == "bullet" ? 1.6f : fx == "rocket" ? .9f : 1.5f, wid = fx == "bullet" ? .09f : b.power->radius > 3 ? .8f : .3f;
    const Vec3 a = p - dir * len, side = normalize(cross(dir, cam_.back));
    const Color core = withAlpha(rgb(0xffffff), 1), halo = withAlpha(b.power->color, .8f), none = withAlpha(b.power->color, 0);
    Vertex3 t[] = {{a, none}, {p - side * wid, halo}, {p + side * wid, halo}, {p - side * wid, halo}, {p + dir * wid, halo}, {p + side * wid, halo},
                   {a + dir * (len * .4f), none}, {p - side * (wid * .45f), core}, {p + side * (wid * .45f), core}};
    r_->glow(t, 9);
    if (fx != "bullet") r_->light({p, 5, toVec3(b.power->color) * .9f});
    if (dt > 0 && fx == "rocket") fx_.trail(a, .22f, rgb(0xb8b2a8), true);
    if (dt > 0 && fx == "energy") fx_.trail(a, wid * .8f, b.power->color, false);
  }

  // Falling masonry. Each piece gets a mesh of its own while it lasts.
  std::set<int> alive;
  for (auto& f : game_->falling) {
    alive.insert(f.id);
    auto it = pieceModels_.find(f.id);
    if (it == pieceModels_.end()) it = pieceModels_.emplace(f.id, r_->addModel(f.piece.volume, kVoxel, {})).first;
    const Volume& v = f.piece.volume;
    const Vec3 p = lerp(f.prevPos, f.pos, alpha), t = normalize(f.piece.tipDirection);
    const float a = lerp(f.prevTilt, f.tilt, alpha);
    const Vec3 pivot{float(v.nx) * kVoxel * .5f, 0, float(v.nz) * kVoxel * .5f};
    ModelInstance m;
    m.model = it->second;
    m.xform = makeTransform(p + pivot, axisAngle(length(t) > .1f ? Vec3{t.z, 0, -t.x} : Vec3{1, 0, 0}, a)) * translation(pivot * -1.f);
    r_->model(m);
  }
  for (auto it = pieceModels_.begin(); it != pieceModels_.end();) if (!alive.count(it->first)) { r_->removeModel(it->second); it = pieceModels_.erase(it); } else ++it;

  drawGroundMarks(alpha);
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
