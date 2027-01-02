#include <cstdio>
#include "client/client.h"
#include "world/terrain.h"

namespace neo {

bool Client::init(Renderer& r, const std::string& assets, std::string& error) {
  r_ = &r;
  std::vector<std::string> errors;
  powerData_ = loadData(assets + "/data/powers.txt", errors);
  defs_ = loadDefs(assets + "/data", errors);
  fx_.load(Effects::read(assets + "/data", errors), errors);
  audio_.load(loadData(assets + "/data/sounds.txt", errors), assets, errors);
  std::string probe;
  const std::string rules = readFile(assets + "/combat/00_rules.def", probe) ? assets + "/combat" : assets + "/../combat/data";
  combatData_.addFolder(rules);
  combatData_.addFile(assets + "/data/battle.def");
  combatData_.addFile(assets + "/data/beasts.def");
  bestiary_.load(loadData(assets + "/data/beasts.txt", errors), errors);
  if (!combatData_.link()) errors.insert(errors.end(), combatData_.errors().begin(), combatData_.errors().end());
  enlistAll();
  for (const Machine& m : readMachines(loadData(assets + "/data/machines.txt", errors), errors)) enlistMachine(m);
  if (!looks_.load(r, assets, error)) return false;
  if (!errors.empty()) { error = errors[0]; return false; }
  return true;
}

void Client::newBattle(uint32_t seed, const std::vector<std::string>& heroes) {
  if (!heroes.empty()) heroes_ = heroes;
  part_ = std::exchange(next_, "");
  std::vector<std::string> errors;
  if (story.on && !skirmish && part_.empty()) castStory(seed);
  for (auto& p : pieceModels_) r_->removeModel(p.second);
  pieceModels_.clear();
  for (auto& p : chunkModels_) r_->removeModel(p.second);
  chunkModels_.clear();
  views_.clear();
  popups_.clear();
  fx_.clear();
  fieldFx_.clear();
  audio_.stopAll();
  battleHeat_ = 0;
  std::vector<DataBlock> powers = powerData_;
  powers.insert(powers.end(), beastLooks_.begin(), beastLooks_.end());
  game_.reset();                              // it holds on to the units it was made with
  Defs& units = dressArmies();
  game_ = std::make_unique<Game>(units, makeRules(combatData_, powers, seed, errors), seed, !part_.empty() ? MapSpec{} : skirmish ? map : harbour || story.on ? MapSpec{} : map);
  game_->difficulty = difficulty;
  game_->formationConfig = formationConfig;
  game_->rules->setBleedOutScale(difficulty.bleedOutScale);
  tour_ = false;
  perkFor_ = -1; pauseMenu_ = false; picked_.clear(); settledSeen_ = 0; picksSeen_ = 0; reportAge_ = 99;
  counts_ = !plain && part_.empty();
  if (counts_) { game_->record = record; game_->record.careers.erase("hero:"); }
  game_->cityLife = !part_.empty() ? 0 : plain ? 2 : cityLife;
  standingSeen_.clear(); shownName_ = -1;
  if (!part_.empty()) game_->startTraining(part_);
  else if (skirmish) game_->startSkirmish(*skirmish);
  else if (story.on) game_->startStory(heroes_, story.chapter, story.time, story.clean);
  else if (battleMode == BattleMode::Action || battleMode == BattleMode::IronMan || battleMode == BattleMode::Race) {
    BattleRoomConfig cfg = battleParams;
    cfg.mode = battleMode;
    cfg.theme = battleTheme;
    cfg.harbour = harbour;
    cfg.customSpawns = customSpawns;
    game_->startBattleRoom(heroes_, cfg);
  }
  else if (battleMode == BattleMode::Sandbox || customBattle) game_->startCustom(heroes_, customSpawns, harbour);
  else if (harbour) game_->startHarbour(heroes_);
  else if (!game_->world.peopled()) game_->startWilds(heroes_);
  else game_->startMission(heroes_);
  World& w = game_->world;
  r_->setTerrain(w.heights(), kTerrainN, kTerrainStep, w.groundTypes(), kGroundN, kWaterLevel);
  r_->syncVoxels(w.voxels, 1 << 30);
  selected_.clear();
  for (auto& g : groups_) g.clear();
  for (auto& u : game_->units) if (u.team == Team::Heroes && !u.minion) { selected_.push_back(u.id); groups_[selected_.size()] = {u.id}; }
  active_ = 0;
  squadKey_ = int(selected_.size()) + 1;
  if (selected_.empty()) selected_ = minions();
  const auto ours = std::find_if(game_->units.begin(), game_->units.end(), [](const Unit& u) { return u.active && u.team == Team::Heroes; });
  const Vec3 first = ours == game_->units.end() ? game_->units[0].pos : ours->pos;
  focusOn({first.x, focusHeight(first.x, first.z), first.z + (game_->world.map.biome == Biome::City ? -6.f : 6.f)});
  if (pickedWork_.clear(); game_->rebuilding() && !game_->lots.empty()) { const Building& b = w.buildings[size_t(game_->lots[0])]; const float x = (float(b.lo.x + b.hi.x) * .25f * kVoxel + first.x * .5f), z = (float(b.lo.z + b.hi.z) * .25f * kVoxel + first.z * .5f); focusOn({x, focusHeight(x, z), z}); }
  accumulator_ = 0;
  miniAge_ = 99;
  quality_.restart();
  paused = false;
}

void Client::castStory(uint32_t seed) {
  std::vector<std::string> errors;
  neo::castStory(defs_, seed, errors);
  for (auto& e : errors) std::fprintf(stderr, "%s\n", e.c_str());
}

bool Client::checkpoint() {
  if (!story.on || skirmish || !game_ || !game_->inStory() || demo_) return false;
  const Game& g = *game_;
  if (g.outcome == Outcome::Won) { if (saved.chapter < 0) return false; saved.chapter = -1; return true; }
  if (saved.chapter == g.stage && saved.seed == g.world.seed) return false;
  saved = {false, g.stage, g.storyTime, g.world.seed, g.storyClean};
  return true;
}

void Client::playAgain() {
  const Game& g = *game_;
  if (g.inTraining()) { finishLesson(true); return; }
  if (skirmish) { wantMap = true; return; }
  if (!story.on) { newBattle(g.world.seed + 1); return; }
  const bool won = g.outcome == Outcome::Won;
  story.chapter = won ? 0 : g.stage;
  story.time = won ? 0 : g.storyTime;
  story.clean = won ? 0 : g.storyClean;
  if (won) story.seed = nextStory(g.world.seed);
  newBattle(story.seed);   // won: another one, with other villains
}

void Client::setQuality(int level, bool automatic) {
  quality_.set(std::clamp(level, 0, kQualities - 1));
  autoQuality_ = automatic;
  const Quality& q = kQuality[quality_.level()];
  r_->setQuality(q);
  fx_.setBudget(q.particles, q.smoke);
}

void Client::tune(float frame, float cpu) {
  if (autoQuality_ && !paused && quality_.frame(frame, cpu, r_->stats().gpuMs)) setQuality(quality_.level(), true);
}

// Slow motion on a big blow reads as power. On every blow of a brawl it only makes the game slow, so
// there is a small allowance that fills up again with time.
void Client::holdBreath(float seconds) {
  seconds = std::min(seconds, hitStop_ + breath_);
  if (seconds <= hitStop_) return;
  breath_ -= seconds - std::max(hitStop_, 0.f);
  hitStop_ = seconds;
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
  if (game_) { game_->difficulty = difficulty; game_->formationConfig = formationConfig; game_->rules->setBleedOutScale(difficulty.bleedOutScale); }
  const double t0 = timeSeconds();
  audio_.setListener(cam_.focus, cam_.right, zoom_);
  if (!paused) step(dt);
  takeFx();
  watchTeam(paused ? 0 : dt);
  watchLesson();
  updateAmbient(dt);
  const double t1 = timeSeconds();
  drawWorld(paused ? 1.f : clamp01(accumulator_ / kTick), paused ? 0 : dt * speed_);   // effects and poses keep the battle's pace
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
  breath_ = std::min(breath_ + dt * .05f, .12f);
  float scale = 1;
  if (hitStop_ > 0) { hitStop_ -= dt; scale = .12f; }
  accumulator_ += dt * scale * speed_;
  int n = 0;
  while (accumulator_ >= kTick && n < 4) { if (tour_) tourThink(); else if (demo_) demoThink(); game_->tick(); accumulator_ -= kTick; n++; }
  if (n == 4) accumulator_ = 0;  // too slow to keep up: run slower rather than spiral
  followSeats();
  selected_.erase(std::remove_if(selected_.begin(), selected_.end(), [&](UnitId id) { const Unit* u = game_->unit(id); return !u || u->down; }), selected_.end());
  if (active_ >= int(selected_.size())) active_ = 0;
}

void Client::changeSpeed(float by) {
  setSpeed(speed_ + by);
  message("GAME SPEED " + std::to_string(int(std::lround(speed_ * 100))) + "%");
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

// One of each machine along the street, for looking at. Heroes get into every other one.
void Client::stageMachines() {
  newBattle(game_->world.seed);
  Game& g = *game_;
  for (auto& u : g.units) u.active = false;
  selected_.clear();
  float z = 104;
  int n = 0;
  for (const char* id : {"sedan", "motorcycle", "long_bonnet", "police_cruiser", "van", "pickup", "gun_truck", "bullion_van", "tank", "helicopter", "strider", "sunday"}) {
    const UnitDef* d = g.defs.find(id);
    if (!d) continue;
    const bool right = n % 2;
    const Vec3 at{right ? 82.f : 73.f, kCityLevel + .5f, z};
    const UnitId m = g.spawn(id, Team::Civilians, at, right ? .5f : -.4f);
    if (right) z += std::max(7.f, d->length + 3);
    if (++n % 2) continue;
    const UnitId who = g.spawn(n % 4 ? "quickstep" : "madame_static", Team::Heroes, at + Vec3{2.5f, 0, 0}, 0);
    Order o;
    o.type = Order::Board; o.target = m; o.pos = at;
    give({who}, o);
  }
}

void Client::undercutTallest() {
  const auto& all = game_->world.buildings;
  auto it = std::max_element(all.begin(), all.end(), [](const Building& a, const Building& b) { return a.hi.y - a.lo.y < b.hi.y - b.lo.y; });
  if (it != all.end()) game_->world.undercut(*it);
}

void Client::skip(float seconds) {
  for (float t = 0; t < seconds; t += kTick) {
    if (tour_) tourThink(); else if (demo_) demoThink();
    game_->tick();
    for (auto& f : game_->takeFx()) if (f.type == Fx::Message) message(f.text);
  }
  time_ += seconds;
  cam_.focus = wantFocus_;
}

static void applyPowerTheme(const Unit* u, std::string& fxName, Color& col) {
  if (!u || !u->def) return;
  const std::string th = u->def->look.str("power_fx");
  if (th.empty() || th == "as_power") return;
  if (th == "fire") { fxName = "fire"; col = rgb(0xff7828); }
  else if (th == "ice") { fxName = "ice"; col = rgb(0x98e8ff); }
  else if (th == "lightning") { fxName = "lightning"; col = rgb(0x98c8ff); }
  else if (th == "toxic") { fxName = "poison"; col = rgb(0x88f048); }
  else if (th == "void") { fxName = "grave"; col = rgb(0x9848e0); }
  else if (th == "ki") { fxName = "radiant"; col = rgb(0xffe060); }
  else if (th == "psychic") { fxName = "psychic"; col = rgb(0xf078d8); }
  else if (th == "cosmic") { fxName = "cosmic"; col = rgb(0xb870ff); }
  else if (th == "sonic") { fxName = "wind"; col = rgb(0xd8f4ff); }
  else if (th == "tech") { fxName = "energy"; col = rgb(0x60d8ff); }
}

static std::string themeTag(const std::string& fxName) {
  const size_t c = fxName.find(',');
  std::string s = c == std::string::npos ? fxName : fxName.substr(c + 1);
  while (!s.empty() && s.front() == ' ') s.erase(s.begin());
  return s;
}

void Client::takeFx() {
  for (auto& f : game_->takeFx()) {
    const float near = clamp01(1.4f - distXZ(f.pos, cam_.focus) / 60);
    const Unit* fxUnit = game_->unit(f.unit);
    switch (f.type) {
      case Fx::Explosion: {
        std::string fxName = f.text;
        Color col = f.color;
        applyPowerTheme(fxUnit, fxName, col);
        if (fxName.empty() || fxName == "fire") fx_.play(f.size > 4 ? "fire_big" : "fire", f.pos, f.size);
        else fx_.power(fxName, Moment::Area, f.pos, f.size, {0, 1, 0}, col);
        const std::string tag = themeTag(fxName);
        const std::string kind = (tag.empty() || tag == "bullet") ? "fire"
            : (tag == "cold" || tag == "frost" || tag == "ice") ? "ice"
            : (tag == "poison" || tag == "acid") ? "splash"
            : (tag == "grave" || tag == "psychic" || tag == "cosmic") ? "mystic_cast"
            : (tag == "radiant" || tag == "energy") ? "energy"
            : tag;
        const std::string& sfx = audio_.hasSound(kind) ? kind : "fire";
        audio_.play(sfx, f.pos, std::clamp(0.55f + f.size * 0.16f, 0.5f, 1.5f), std::clamp(1.18f - f.size * 0.055f, 0.58f, 1.15f), spatialFor(f.pos));
        battleHeat_ = std::min(1.f, battleHeat_ + 0.18f * near);
        if (f.size > 4 && near > .3f) holdBreath(.05f);
        break;
      }
      case Fx::Impact: {
        std::string fxName = f.text;
        Color col = f.color;
        applyPowerTheme(fxUnit, fxName, col);
        const Vec3 dir = length(f.to) > .1f ? f.to : Vec3{0, 1, 0};
        if (!fxName.empty()) fx_.power(fxName, Moment::Hit, f.pos, std::min(f.size, 7.f), dir, col);
        else fx_.play(f.size > 1.4f ? "impact_heavy" : "impact", f.pos, std::min(f.size, 7.f), dir, col);
        const std::string tag = themeTag(fxName);
        const bool attackHit = !f.text.empty() || length(f.to) > .1f;
        const char* impSfx = (tag == "fire") ? "fire_hit"
            : (tag == "ice" || tag == "cold" || tag == "frost") ? "ice"
            : (tag == "lightning") ? "lightning"
            : (tag == "poison" || tag == "acid") ? "splash"
            : (tag == "grave" || tag == "psychic" || tag == "cosmic") ? "mystic_cast"
            : (tag == "energy") ? "circuit_zap"
            : !attackHit ? "thud"
            : (f.size > 1.4f ? "heavy_hit" : "impact");
        audio_.play(impSfx, f.pos, std::clamp(0.5f + f.size * 0.28f, 0.45f, 1.4f), std::clamp(1.15f - f.size * 0.12f, 0.6f, 1.15f), spatialFor(f.pos));
        if (f.size > 1.4f) { shake_ = std::max(shake_, .25f * near); holdBreath(.03f * near); }
        break;
      }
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
        std::string fxName = f.text;
        Color col = f.color;
        applyPowerTheme(fxUnit, fxName, col);
        fx_.power(fxName, Moment::Cast, f.pos, f.size, f.to, col);
        const std::string tag = themeTag(fxName);
        const char* sfx = tag == "bullet" ? "muzzle_bullet"
            : tag == "rocket" ? "muzzle_rocket"
            : tag == "lightning" ? "muzzle_lightning"
            : tag == "fire" ? "fire_whoosh"
            : (tag == "ice" || tag == "cold" || tag == "frost") ? "ice"
            : (tag == "grave" || tag == "psychic" || tag == "cosmic") ? "mystic_cast"
            : tag == "wind" ? "whoosh"
            : tag == "energy" ? "circuit_zap"
            : "muzzle_energy";
        audio_.play(sfx, f.pos, std::clamp(0.75f + f.size * 0.1f, 0.6f, 1.25f), 1.f, spatialFor(f.pos));
        break;
      }
      case Fx::BeamLine: {
        std::string fxName = f.text;
        Color col = f.color;
        applyPowerTheme(fxUnit, fxName, col);
        fx_.powerBeam(fxName, f.pos, f.to, f.size * .8f, col);
        const Vec3 mid = lerp(f.pos, f.to, 0.35f);
        const std::string tag = themeTag(fxName);
        const char* bSfx = tag == "fire" ? "fire_whoosh" : tag == "ice" ? "ice" : tag == "lightning" ? "lightning" : (tag == "grave" || tag == "psychic" || tag == "cosmic") ? "mystic_cast" : "beam";
        audio_.play(bSfx, mid, std::clamp(0.8f + f.size * 0.25f, 0.7f, 1.5f), std::clamp(1.15f - f.size * 0.12f, 0.55f, 1.15f), spatialFor(mid));
        battleHeat_ = std::min(1.f, battleHeat_ + 0.22f * near);
        shake_ = std::max(shake_, .35f * near);
        holdBreath(.04f);
        break;
      }
      case Fx::Lightning: {
        // One link of a chain, or one strike of a storm coming down. A storm's own look brings its own sky.
        const Vec3 mid = lerp(f.pos, f.to, 0.5f);
        audio_.play("lightning", mid, 0.95f, 1.f, spatialFor(mid));
        battleHeat_ = std::min(1.f, battleHeat_ + 0.10f * near);
        if (!f.text.empty() && f.pos.y - f.to.y < 15) { fx_.powerBeam(f.text, f.pos, f.to, .5f, f.color); break; }
        if (!f.text.empty() && fx_.beamOf(f.text) != "lightning") break;
        fx_.beam("lightning", f.pos, f.to, .16f, f.color);
        if (near > .2f) flash_ = {.8f, .88f, 1, .07f * near};
        break;
      }
      case Fx::Slash: {
        std::string fxName = f.text;
        Color col = f.color;
        applyPowerTheme(fxUnit, fxName, col);
        fx_.power(fxName, Moment::Slash, f.pos, f.size, f.to, col);
        const std::string tag = themeTag(fxName);
        const char* sSfx = tag == "fire" ? "fire_whoosh" : tag == "ice" ? "ice" : tag == "lightning" ? "lightning" : (tag == "grave" || tag == "psychic" || tag == "cosmic") ? "mystic_cast" : "slash";
        audio_.play(sSfx, f.pos, std::clamp(0.65f + f.size * 0.15f, 0.5f, 1.2f), std::clamp(1.15f - f.size * 0.08f, 0.65f, 1.2f), spatialFor(f.pos));
        break;
      }
      case Fx::Wave: {
        std::string fxName = f.text;
        Color col = f.color;
        applyPowerTheme(fxUnit, fxName, col);
        if (fxName.empty()) { fx_.ring(f.pos + Vec3{0, .2f, 0}, f.size, col, .38f, f.to); fx_.play("wind", f.pos, std::min(f.size, 14.f), f.to, col); }
        else fx_.power(fxName, Moment::Wave, f.pos, f.size, f.to, col);
        const std::string tag = themeTag(fxName);
        const char* wSfx = tag == "lightning" ? "lightning" : tag == "fire" ? "fire_whoosh" : tag == "ice" ? "ice" : (tag == "poison" || tag == "acid") ? "splash" : (tag == "grave" || tag == "psychic" || tag == "cosmic") ? "mystic_cast" : "wind";
        audio_.play(wSfx, f.pos, std::clamp(0.75f + f.size * 0.04f, 0.65f, 1.35f), std::clamp(1.1f - f.size * 0.02f, 0.65f, 1.1f), spatialFor(f.pos));
        shake_ = std::max(shake_, .4f * near);
        break;
      }
      case Fx::Ring:
        if (f.unit >= 0 && !f.text.empty() && f.text != "wind") fx_.power(f.text, Moment::Wave, f.pos, std::min(f.size, 30.f), {}, f.color);
        else fx_.ring(f.pos + Vec3{0, .15f, 0}, f.size, f.color, .5f);
        break;
      case Fx::Show:
        fx_.play(f.text, f.pos, f.size, {0, 1, 0}, f.color);
        if (f.text.find("blink") != std::string::npos || f.text.find("tele") != std::string::npos) audio_.play("teleport", f.pos, 0.9f, 1.f, spatialFor(f.pos));
        else if (audio_.hasSound(f.text)) audio_.play(f.text, f.pos, std::clamp(f.size, 0.5f, 1.3f), 1.f, spatialFor(f.pos));
        break;
      case Fx::LevelUp:
        fx_.ring(f.pos + Vec3{0, .15f, 0}, 2.5f * f.size, f.color, .7f);
        fx_.play("heal", f.pos, f.size, {0, 1, 0}, f.color);
        audio_.play("heal", f.pos, 1.f, 1.1f, spatialFor(f.pos));
        break;
      case Fx::Footfall: {
        fx_.play("footfall", f.pos, f.size * .5f);
        const Unit* u = game_->unit(f.unit);
        const bool mech = u && (u->def->body == "mecha" || u->machine() || u->def->look.flag("mechanical"));
        const char* stepSfx = !mech ? "footfall" : (f.size > 3.5f ? "heavy_mech_step" : "mech_step");
        audio_.play(stepSfx, f.pos, std::clamp(0.35f + f.size * 0.1f, 0.3f, 1.4f), std::clamp(1.25f - f.size * 0.06f, 0.45f, 1.2f), spatialFor(f.pos));
        shake_ = std::max(shake_, std::min(.04f * f.size, .55f) * near);
        break;
      }
      case Fx::Splash:
        fx_.play("sea_splash", f.pos, f.size * 1.3f);
        audio_.play("splash", f.pos, std::clamp(0.6f + f.size * 0.18f, 0.5f, 1.35f), std::clamp(1.12f - f.size * 0.06f, 0.6f, 1.15f), spatialFor(f.pos));
        if (f.size > 5) shake_ = std::max(shake_, .3f * near);
        break;
      case Fx::Spray: fx_.play("bow_spray", f.pos, f.size, normalize(f.to) + Vec3{0, .8f, 0}); break;
      case Fx::Gust:
        fx_.play("gust", f.pos, std::min(f.size * .4f, 5.f), f.to);
        audio_.play("wind", f.pos, std::clamp(0.35f + f.size * 0.06f, 0.3f, 0.9f), 1.15f, spatialFor(f.pos));
        break;
      case Fx::Shout: if (popups_.size() < 24) { Popup p{f.pos, f.text, f.color, f.size}; p.comic = true; p.life = .85f; p.tilt = (hash2f(int(f.pos.x * 9), int(time_ * 60)) - .3f) * .9f; popups_.push_back(p); } break;
      case Fx::Damage: if (const Unit* hit = game_->unit(f.unit); f.size >= 3 && !(hit && hit->team == Team::Civilians && f.size > 900) && popups_.size() < 40) { Popup p{f.pos, std::to_string(int(f.size + .5f)), f.color, f.size > 30 ? 1.5f : 1.f}; p.life = .6f; p.drift = {(hash2f(int(f.size * 17), int(time_ * 90)) - .5f) * 40, -46}; popups_.push_back(p); } break;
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
      case Fx::Heal:
        fx_.play("heal", f.pos, 2, {0, 1, 0}, f.color);
        audio_.play("heal", f.pos, 0.9f, 1.f, spatialFor(f.pos));
        break;
      case Fx::Down:
        fx_.play("down", f.pos, f.size);
        if (const Unit* u = game_->unit(f.unit); u && u->team == Team::Heroes) { message(f.text + (u->machine() ? " IS WRECKED" : " IS DOWN")); audio_.playUi("down", 1.0f); }
        else if (const Unit* u2 = game_->unit(f.unit); u2 && u2->team == Team::Monsters) audio_.play("beast_down", f.pos, 1.15f, 0.9f, spatialFor(f.pos));
        else audio_.play("thud", f.pos, 0.85f, 0.8f, spatialFor(f.pos));
        break;
      case Fx::Dashed: {
        if (f.text.empty()) fx_.play("dash", f.pos, f.size * 1.4f, {0, 1, 0}, f.color); else fx_.power(f.text, Moment::Dash, f.pos, f.size * 1.4f, {0, 1, 0}, f.color);
        const Unit* u = game_->unit(f.unit);
        audio_.play("whoosh", f.pos, std::clamp(0.75f + f.size * 0.15f, 0.65f, 1.25f), 1.f, spatialFor(f.pos, u ? u->vel : Vec3{}));
        break;
      }
      case Fx::Launch:
        if (f.size > 10) audio_.play("launch", f.pos, std::clamp(f.size * 0.045f, 0.5f, 1.25f), 1.f, spatialFor(f.pos, f.to * f.size));
        if (f.size > 14) holdBreath(.035f * near);
        break;
      case Fx::Shield:
        if (!f.text.empty()) fx_.power(f.text, Moment::Hit, f.pos + Vec3{0, 1, 0}, 1.4f, {0, 1, 0}, f.color);
        audio_.play("shield", f.pos, 0.85f, 1.f, spatialFor(f.pos));
        break;
      case Fx::Cue:
        if (fx_.has(f.text)) fx_.play(f.text, f.pos, std::clamp(f.size, .7f, 8.f));
        if (audio_.hasSound(f.text)) audio_.play(f.text, f.pos, std::clamp(0.65f + f.size * 0.1f, 0.5f, 1.3f), 1.f, spatialFor(f.pos));
        break;
      case Fx::Reaction: if (fx_.has("react_" + f.text)) fx_.play("react_" + f.text, f.pos, std::clamp(f.size, 1.f, 8.f)); break;
      case Fx::Spark:
        if (!f.text.empty()) fx_.power(f.text, Moment::Hit, f.pos, 1, f.to, f.color);
        else fx_.play("spark", f.pos, 1, length(f.to) > .1f ? f.to : Vec3{0, 1, 0}, f.color);
        audio_.play("spark", f.pos, 0.75f, 1.f, spatialFor(f.pos));
        break;
      case Fx::PropGone: {
        const PropType t = PropType(f.unit);
        const std::string made = propDef(t).material;
        const bool green = t == PropType::Tree || t == PropType::Pine || t == PropType::Palm || t == PropType::Bush || made == "timber";
        const bool rock = t == PropType::Rock || made == "rock";
        const bool woodCrate = t == PropType::FreightCrate || t == PropType::Pallets || t == PropType::CableReel;
        std::vector<RemovedVoxel> bits;
        const int n = green ? 26 : propDef(t).mass > 500 ? 34 : 12;
        for (int i = 0; i < n; i++) {
          const float a = hash2f(i, int(f.pos.x * 8)) * kTau, h = hash2f(i, int(f.pos.z * 8), 3);
          uint8_t m = green ? (h > .35f ? (i % 2 ? mat::Leaf : mat::LeafDark) : mat::Trunk)
                            : rock ? (f.color.r > f.color.b + 60 ? mat::Sandstone : mat::Stone)
                                   : (i % 3 ? mat::MetalDark : mat::Steel);
          if (woodCrate) m = i % 2 ? mat::WoodDark : mat::WoodLight;
          else if (t == PropType::Fountain) m = i % 2 ? mat::Concrete : mat::Trim;
          else if (t == PropType::Planter) m = i % 2 ? mat::BrickTan : mat::Leaf;
          else if (t == PropType::CallBox) m = i % 2 ? mat::Glass : mat::Red;
          bits.push_back({f.pos + Vec3{std::cos(a) * .8f, .3f + h * f.size, std::sin(a) * .8f}, m});
        }
        fx_.debris(bits, f.pos, f.to * .3f);
        const char* broke = woodCrate || t == PropType::Bench ? "break_wood" : green ? "break_tree" : t == PropType::Hydrant || t == PropType::Fountain ? "break_hydrant" : t == PropType::Lamp || t == PropType::TrafficLight || t == PropType::LightTower || t == PropType::PowerCell || t == PropType::Generator || t == PropType::Relay ? "break_power" : rock ? "crater" : propDef(t).mass > 500 ? "break_car" : "break_metal";
        fx_.play(broke, f.pos + Vec3{0, green ? f.size * .5f : .8f, 0}, green ? std::min(f.size * .4f, 3.f) : t == PropType::Hydrant ? 1.f : 2.2f);
        const SpatialParams sp = spatialFor(f.pos);
        if (t == PropType::PowerCell) {
          audio_.play("energy", f.pos, 1.25f, 0.85f, sp);
          audio_.play("spark", f.pos, 1.0f, 1.0f, sp);
          battleHeat_ = std::min(1.f, battleHeat_ + 0.22f * near);
        } else if (t == PropType::Generator) {
          audio_.play("prop_car_boom", f.pos, 1.05f, 1.05f, sp);
          audio_.play("malfunction", f.pos, 0.95f, 1.0f, sp);
          battleHeat_ = std::min(1.f, battleHeat_ + 0.16f * near);
        } else if (t == PropType::GasRack) {
          audio_.play("fire", f.pos, 1.15f, 1.0f, sp);
          battleHeat_ = std::min(1.f, battleHeat_ + 0.18f * near);
        } else if (t == PropType::Fountain) {
          audio_.play("wall_break", f.pos, 1.15f, 0.85f, sp);
          audio_.play("splash", f.pos, 1.1f, 0.95f, sp);
        } else if (t == PropType::LightTower || t == PropType::Terminal || t == PropType::Relay) {
          audio_.play("prop_metal", f.pos, 0.95f, 1.0f, sp);
          audio_.play("malfunction", f.pos, 0.90f, 1.05f, sp);
        } else if (!green && !rock && propDef(t).mass > 500) {
          audio_.play("prop_car_boom", f.pos, 1.1f, 1.f, sp);
          battleHeat_ = std::min(1.f, battleHeat_ + 0.15f * near);
        } else {
          audio_.play(green || woodCrate ? "prop_wood" : rock ? "wall_break" : "prop_metal", f.pos, 0.9f, 1.f, sp);
        }
        break;
      }
      case Fx::Roar:
        shake_ = std::max(shake_, std::min(.1f * f.size, .9f));
        fx_.play("roar", f.pos, std::min(f.size, 9.f));
        fx_.ring(f.pos, std::min(f.size * 1.6f, 40.f), rgb(0xffffff), .6f);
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
  if (const Color c = fx_.takeFlash(); float(c.a) / 255 > flash_.w) flash_ = {float(c.r) / 255, float(c.g) / 255, float(c.b) / 255, float(c.a) / 255};
}

void Client::groundRing(Vec3 c, float radius, float width, Color col) {
  const World& w = game_->world;
  const int n = std::clamp(int(radius * 8), 18, 56);
  std::vector<Vertex3> v;
  auto at = [&](float a, float q) { Vec3 p = c + yawDir(a) * q; p.y = std::max(w.openHeight(p.x, p.z), c.y) + .08f; return p; };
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
  if (g.rebuilding()) drawSiteMarks();
  for (auto& m : g.markers) {   // where the story wants the player
    if (g.rebuilding() && m.guard) continue;
    const Color c = m.guard ? rgb(0x70e8ff) : rgb(0xffc040);
    const float beat = std::fmod(time_, 1.4f) / 1.4f, wide = std::max(.16f, 1.2f / zoom_);
    groundRing({m.at.x, w.openHeight(m.at.x, m.at.z), m.at.z}, m.radius, wide, withAlpha(c, .75f));
    if (!m.guard) groundRing({m.at.x, w.openHeight(m.at.x, m.at.z), m.at.z}, m.radius * (1 + beat * .8f), wide, withAlpha(c, .6f * (1 - beat)));
  }
  // Pulsing ground beacon around downed heroes who can still be revived.
  for (auto& u : g.units) {
    if (!u.active || !u.down || u.team != Team::Heroes || u.vitals.bleedOut <= 0) continue;
    const bool saving = u.reviveProgress > 0;
    const float rate = saving ? 1.1f : (u.vitals.bleedOut < 8.f ? .7f : 1.2f);
    const float beat = std::fmod(time_, rate) / rate;
    const Color c = saving ? rgb(0x60ff88) : rgb(0xff3428);
    const Vec3 gp{u.pos.x, w.openHeight(u.pos.x, u.pos.z), u.pos.z};
    groundRing(gp, u.radius() + .7f, .16f, withAlpha(c, .85f));
    groundRing(gp, u.radius() + .7f + beat * 1.9f, .14f, withAlpha(c, .7f * (1 - beat)));
  }
  for (UnitId id : selected_) {
    const Unit* u = g.unit(id);
    if (!u) continue;
    Vec3 p = lerp(u->prevPos, u->pos, alpha);
    if (u->move == Move::Air || u->move == Move::Leap || u->move == Move::Travel) {  // show the spot below a flyer
      const float floor = std::max(w.floorHeight(p.x, p.y, p.z), w.openHeight(p.x, p.z));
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
        a.y = w.openHeight(a.x, a.z) + .1f; b.y = w.openHeight(b.x, b.z) + .1f;
        v.insert(v.end(), {{a - s, c}, {a + s, c}, {b + s, c}, {a - s, c}, {b + s, c}, {b - s, c}});
      }
      r_->overlay(v.data(), int(v.size()));
      if (t && !t->down && (o.type == Order::Attack || o.type == Order::UsePower)) {
        groundRing(t->pos, t->radius() + .45f, .12f, withAlpha(rgb(0xff6048), .75f));
      }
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

void Client::drawUnit(const Unit& u, UnitView& v, float alpha, float dt) {
  const Object* inHand = game_->held(u);
  if (travelHidden(u) || u.gripped >= 0) {
    if (travelHidden(u) && u.move == Move::Travel && u.def->travel[size_t(u.trip.style)].motion == Motion::Burrow) {
      Look dummy;
      drawTravel(u, v, dummy, nullptr, alpha, dt);
    }
    v.fresh = true;
    return;
  }   // gripped: drawn with whoever has it, or as it flies
  const Vitals vit = game_->vitals(u);
  const bool bleedingHero = u.down && u.team == Team::Heroes && vit.bleedOut > 0;
  Color glow = rgb(0, 0);
  if (vit.stunned) glow = withAlpha(rgb(0x90c8ff), .5f);
  if (vit.burning) glow = withAlpha(rgb(0xff8030), .55f);
  if (vit.shielded) glow = withAlpha(rgb(0x70c8ff), .6f + .2f * std::sin(time_ * 8));
  if (u.pending && u.pending->heavy) glow = withAlpha(u.pending->color, .8f);
  if (bleedingHero) {
    const float pulse = .5f + .5f * std::sin(time_ * (vit.bleedOut < 8.f ? 12.f : 5.5f));
    glow = u.reviveProgress > 0 ? withAlpha(rgb(0x48ff80), .45f + .35f * pulse) : withAlpha(rgb(0xff241c), .42f + .46f * pulse);
  }
  const std::string aura = u.def->look.str("aura");
  if (!u.down && !aura.empty() && aura != "none" && glow.a == 0) glow = auraTint(aura);
  const bool chosen = std::find(selected_.begin(), selected_.end(), u.id) != selected_.end();
  const Color sil = bleedingHero ? withAlpha(u.reviveProgress > 0 ? rgb(0x60ff90) : rgb(0xff382c), .85f) : u.down ? rgb(0, 0) : u.team == Team::Heroes ? withAlpha(chosen ? rgb(0xffe070) : rgb(0x70d8ff), 1) : !hostile(Team::Heroes, u.team) ? rgb(0, 0) : withAlpha(rgb(0xff5040), u.alert == Alert::Fighting ? 1.f : 0.f);
  // Small bodies flash hard. A big one is hit so often that it would stay white.
  const float flash = u.hitFlash * .7f / std::sqrt(std::max(std::max(u.height, u.def->length * .3f) / 1.8f, 1.f));

  // Heroes keep a bright edge whatever goes on around them. So does the enemy under the mouse.
  const bool crowd = u.minion && game_->squads.size() > 1 && u.id != hover_;   // a ring and a health bar are enough for a whole army
  const Outline edge = bleedingHero ? Outline::Target : u.down || crowd ? Outline::None : u.team == Team::Heroes ? chosen ? Outline::Chosen : Outline::Friend : u.id == hover_ ? Outline::Target : Outline::None;

  const BeastKind* creature = creatureOf(*u.def);
  Color streak = rgb(0xffe0a0);
  if (creature) { drawCreature(u, v, *creature, {glow, sil, flash, edge}, alpha, dt); streak = creature->recipe.paint.base; if (inHand) { const Vec3 bite = v.beast.mouth() + (inHand->club ? Vec3{} : yawDir(u.yaw) * (inHand->box.z * .4f) - Vec3{0, inHand->box.y * .5f, 0});   // in its jaws
      drawObject(*inHand, heldTransform(u, *inHand, bite, bite, u.prevYaw + wrapAngle(u.yaw - u.prevYaw) * alpha)); } }
  else {
    Look painted;
    if (u.machine() && (u.down || u.tint.a)) painted = paintOf(u);
    const Look& l = painted.rig ? painted : looks_.forUnit(*r_, *u.def);
    const Rig& g = *l.rig;
    const Pose want = targetPose(u, game_->time, inHand);
    if (v.fresh || u.drives() || u.def->rigid || (u.machine() && u.def->flies)) v.pose = want; else blendPose(v.pose, want, dt, u.scale.ratio);
    const Mat4 root = rootTransform(u, alpha, g.baseHeight);
    Mat4 bones[kBones];
    poseToMatrices(v.pose, g.joints, g.body >= 0 ? g.align : nullptr, root, bones);
    FigureLight light;
    light.glow = glow; light.flash = flash; light.silhouette = sil; light.outline = edge;
    light.wingBeat = u.move == Move::Air ? .5f + length(u.vel) * .03f : 0;
    light.tailSwing = u.act == Act::Slam ? std::sin(u.actTime * 9) * .3f : 0;
    light.handsFull = inHand != nullptr;
    drawFigure(*r_, l, bones, light, time_, float(u.id));
    if (u.machine()) { drawRiders(u, l, bones, flash); driveBy(u, v, dt); }
    if (inHand) drawObject(*inHand, heldTransform(u, *inHand, transform(bones[HandL], g.joints[HandL]), transform(bones[HandR], g.joints[HandR]), u.prevYaw + wrapAngle(u.yaw - u.prevYaw) * alpha));
    if (l.cape) {
      CapeMotion m;
      m.vel = u.vel; m.behind = yawDir(u.yaw) * -1.f; m.feet = u.pos; m.scale = u.height / 1.8f; m.time = time_; m.dt = dt; m.seed = float(u.id);
      m.loose = u.move == Move::Thrown || u.move == Move::Air; m.fresh = v.fresh; m.outline = edge;
      drawCape(*r_, l, bones, v.cape, m);
    }
    streak = l.costume.accent;
    if (!u.spine.empty()) drawSpine(u, l, alpha, flash);
    drawTravel(u, v, l, bones, alpha, dt);
  }
  v.fresh = false;
  // Streaks behind anything moving at superhero speed.
  const float speed = length(u.vel);
  if (dt > 0 && speed > 17 && !u.down && !(u.move == Move::Travel && !v.wakeFx.empty()) && (v.trail -= dt) <= 0) {
    v.trail = .02f;
    const bool energy = u.def->flies || u.move == Move::Dash;
    fx_.trail(u.chest() - u.vel * .02f, energy ? .34f : .28f, energy ? streak : rgb(0xb0a898), !energy);
  }
  // What the rules say is happening to this body.
  const Vec3 feet = lerp(u.prevPos, u.pos, alpha);
  if (!u.down && !aura.empty() && aura != "none") drawAura(*r_, aura, feet, u.height, u.radius(), cam_.right, cam_.up, time_, float(u.id));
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

// Stone is mottled with a darker shade of itself; on everything else the second colour is plain trim.
static Color propTrim(PropType t, Color tint) { return t == PropType::Rock || t == PropType::Boulder ? mix(tint, rgb(0x1c1814), .24f) : rgb(0xd0ccc0); }

void Client::drawObject(const Object& o, const Mat4& at) {
  if (o.machine >= 0) { drawCarried(game_->units[size_t(o.machine)], at); return; }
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
  m.tintA = o.tint; m.tintB = propTrim(o.type, o.tint);
  r_->model(m);
}

// The camera rides over the land in the country. The city is level, so there it keeps still.
float Client::focusHeight(float x, float z) const { const World& w = game_->world; return w.map.biome == Biome::City ? kCityLevel : w.broadHeight(x, z); }

void Client::drawWorld(float alpha, float dt) {
  World& w = game_->world;
  // Map changes since the last frame.
  if (auto d = w.takeHeightDirty(); !d.empty()) r_->updateHeights(w.heights(), d.z0, d.z1);
  if (auto d = w.takeGroundDirty(); !d.empty()) r_->updateGround(w.groundTypes(), d.x0, d.z0, d.x1, d.z1);
  r_->syncVoxels(w.voxels, 12);
  syncWater();

  // Camera.
  const float k = 1 - std::exp(-dt / speed_ * 16), real = dt > 0 ? k : .25f;
  zoom_ = lerp(zoom_, wantZoom_, real);
  const Unit* star = tour_ ? game_->unit(follow_) : nullptr;
  if (star) wantFocus_ = lerp(star->prevPos, star->pos, alpha) + Vec3{0, star->height * .5f, 0};
  cam_.focus = lerp(cam_.focus, wantFocus_, star ? std::min(real * 2.5f, 1.f) : real);
  cam_.yaw += wrapAngle(wantYaw_ - cam_.yaw) * real;
  cam_.pixelsPerMetre = zoom_;
  cam_.pitch = lerp(1.12f, .76f, smoothstep(2.5f, 7, zoom_));   // more like a map when far out
  shake_ = std::max(0.f, shake_ - dt * 1.9f);
  Camera c = cam_;
  const float s = shake_ * shake_ * 1.6f + shake_ * .25f;
  c.focus += Vec3{std::sin(time_ * 71) * s, std::sin(time_ * 83) * s * .6f, std::cos(time_ * 77) * s};
  if (const Habitat* h = w.habitat()) r_->daylight({h->sun, h->sky, h->bounce, h->water});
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
    else if (p.type == PropType::Tree || p.type == PropType::Palm || p.type == PropType::Birch) q = rotX(.012f * std::sin(time_ * 1.3f + p.pos.x)) * q;
    m.xform = makeTransform(p.pos + Vec3{0, p.lean != 0 ? std::min(d.box.x * .3f, .8f) * p.scale : 0, 0}, q, {p.scale, p.scale, p.scale});
    m.tintA = p.tint; m.tintB = propTrim(p.type, p.tint);
    if (p.type == PropType::TrafficLight) signalTint(p, m);
    m.fixed = true;
    r_->model(m);
  }
  for (auto& u : game_->units) {
    if (!u.active) continue;
    UnitView& v = views_[u.id];
    v.alertAge += dt;
    const BeastKind* creature = creatureOf(*u.def);   // may be far longer than tall
    if (!r_->visible(u.chest(), u.height + std::max(u.def->length, creature ? creature->shape.skeleton.length * creature->scale(u.height) : 0.f))) { v.fresh = true; continue; }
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
      m.tintA = b.tint; m.tintB = propTrim(b.propType, b.tint);
      r_->model(m);
      if (dt > 0) fx_.trail(p, .5f, rgb(0xa09888), true);
      continue;
    }
    std::string bFx = b.power->fx;
    Color bCol = b.power->color;
    applyPowerTheme(game_->unit(b.owner), bFx, bCol);
    fx_.powerBolt(bFx, p, b.vel, b.power->radius, bCol, dt);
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

void Client::tour(uint32_t seed, const std::vector<std::string>& heroes, int follow) {
  const bool was = plain;
  plain = true;
  newBattle(seed, heroes);
  plain = was;
  for (auto& u : game_->units) if (u.team != Team::Heroes && u.team != Team::Civilians) u.active = false;
  game_->objective.clear();   // nothing to win
  banner_.clear();
  tour_ = true;
  follow_ = follow;
  if (const Unit* u = game_->unit(follow_)) selected_ = {u->id};
}

void Client::tourThink() {
  Game& g = *game_;
  static constexpr float stops[][2] = {{190, 64}, {124, 16}, {72, 64}, {124, 112}, {210, 158}, {72, 160}};
  for (auto& u : g.units) {
    if (u.team != Team::Heroes || u.down || !u.orders.empty()) continue;
    Command c;
    c.units = {u.id};
    c.order.type = Order::TravelTo;
    for (auto& s : stops) { c.order.pos = {s[0] + float(u.id) * 2, kCityLevel, s[1]}; g.command(c); c.queue = true; }
  }
}

// Plays the battle by itself, for screenshots and watching, and keeps the camera on the action.
void Client::demoThink() {
  Game& g = *game_;
  if (!autoplay(g, demoNext_)) return;
  Vec3 mid;
  int n = 0;
  for (auto& u : g.units) if (u.active && u.team == Team::Heroes && !u.down && !u.minion) { mid += u.pos; n++; }
  if (!n) for (auto& u : g.units) if (u.active && u.minion && !u.down) { mid += u.pos; n++; }   // or the squads
  if (!n) return;
  // Watch the hero nearest the action rather than an empty spot between them all.
  mid = mid * (1 / float(n));
  Vec3 look = mid;
  float bd = 1e9f;
  for (auto& u : g.units) if (u.team == Team::Heroes && !u.down) for (auto& o : g.units) if (o.active && !o.down && hostile(u.team, o.team)) { const float d = distXZ(u.pos, o.pos) + distXZ(u.pos, mid) * .5f - (o.def->boss ? 20.f : 0.f); if (d < bd) { bd = d; look = lerp(u.pos, o.pos, .4f); } }
  wantFocus_ = lerp(wantFocus_, look, .3f);
}

}  // namespace neo
