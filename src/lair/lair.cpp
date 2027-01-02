#include "lair/lair.h"
#include <chrono>
#include <cctype>
#include <cstdio>
#include <fstream>
#include "client/figure.h"

namespace neo {
namespace fs = std::filesystem;
namespace {
const char* const kPageNames[] = {"Creatures", "Quick", "Body", "Limbs", "Head", "Parts", "Skin", "Fighting"};
const char* const kPoses[] = {"Idle", "Walk", "Run", "Fly", "Swim", "Hit", "Roar", "Fall"};
constexpr float kStageY = 400;       // far above any city, and out of its camera's reach
constexpr float kLeft = 200, kRight = 176, kTop = 20, kBottom = 36;

bool safeId(const std::string& s) { return !s.empty() && s.size() <= 48 && s.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") == std::string::npos; }
bool readSmall(const fs::path& p, std::string& out) {
  std::error_code e;
  if (fs::file_size(p, e) > 64 * 1024 || e) return false;
  std::ifstream f(p, std::ios::binary);
  out.assign(std::istreambuf_iterator<char>(f), {});
  return bool(f) || f.eof();
}
// Through a second file, so that a crash or a full disk never leaves half a creature.
bool writeWhole(const fs::path& p, const std::string& text) {
  std::error_code e;
  fs::create_directories(p.parent_path(), e);
  fs::path part = p;
  part += ".part";
  { std::ofstream f(part, std::ios::binary); f << text; f.flush(); if (!f) return false; }
  fs::rename(part, p, e);
  return !e;
}
std::string idFrom(const std::string& name) {
  std::string base;
  for (char c : name) { c = char(std::tolower(static_cast<unsigned char>(c))); if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) base += c; else if (!base.empty() && base.back() != '_') base += '_'; }
  while (!base.empty() && base.back() == '_') base.pop_back();
  return "my_" + (base.empty() ? std::string("creature") : base.substr(0, 40));   // the prefix also keeps clear of names Windows reserves
}
}  // namespace

Lair::Lair(Renderer& r, Client& client, const fs::path& folder) : r_(r), client_(client), ui_(r), folder_(folder) {
  std::error_code e;
  std::vector<fs::path> files;
  for (fs::directory_iterator i(folder, e), end; !e && i != end; i.increment(e)) if (i->path().extension() == ".beast") files.push_back(i->path());
  std::sort(files.begin(), files.end());
  for (auto& f : files) {
    const auto wide = f.stem().u8string();
    const std::string stem(wide.begin(), wide.end());
    std::string text;
    std::vector<std::string> errors;
    if (!safeId(stem) || !readSmall(f, text)) { problem_ = "A creature file could not be read."; continue; }
    auto list = readBeasts(parseData(text, stem, errors), errors, client.bestiary().all());
    if (list.size() != 1 || !errors.empty()) { problem_ = errors.empty() ? stem + ": not one creature" : errors[0]; continue; }
    list[0].id = stem;          // the file's name decides, so a copied file is a new creature
    client.enlistCreature(list[0]);
    own_.insert(stem);
  }
  if (!problem_.empty()) say(problem_, true);
  dice_ = uint32_t(std::chrono::steady_clock::now().time_since_epoch().count());
  if (!client.bestiary().all().empty()) edit(client.bestiary().find("wolf") ? *client.bestiary().find("wolf") : client.bestiary().all()[0]);
}

void Lair::edit(Beast b) {
  tidy(b);
  beast_ = std::move(b);
  now_ = saved_ = writeBeast(beast_);
  past_.clear(); future_.clear();
  point_ = int(beast_.spine.size()) / 2; limb_ = part_ = 0; knob_ = -1; picked_ = nullptr; erase_.clear();
  fresh_ = true;
  rebuild();
}
bool Lair::show(const std::string& id) { const Beast* b = client_.bestiary().find(id); if (b) edit(*b); return b; }
void Lair::open(const std::string& page) {
  for (int i = 0; i < kPages; i++) {
    std::string a = kPageNames[i], b = page;
    for (auto* s : {&a, &b}) for (char& c : *s) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (a == b) page_ = Page(i);
  }
  picked_ = nullptr;
}
void Lair::rebuild() {
  const std::string text = writeBeast(beast_);
  if (text == built_) return;
  built_ = text;
  kind_.recipe = beast_;
  tidy(kind_.recipe);
  buildKind(r_, kind_);
  nature_ = natureOf(client_.combatData(), kind_.recipe, kind_.shape);
}

// ---- undo, saving, going to battle ----
void Lair::remember() {
  tidy(beast_);
  const std::string t = writeBeast(beast_);
  if (t == now_) return;
  past_.push_back(now_);
  if (past_.size() > 200) past_.pop_front();
  future_.clear();
  now_ = t;
}
void Lair::undo(bool redo) {
  auto &from = redo ? future_ : past_, &to = redo ? past_ : future_;
  if (from.empty()) return;
  to.push_back(now_);
  now_ = from.back();
  from.pop_back();
  std::vector<std::string> errors;
  auto list = readBeasts(parseData(now_, "undo", errors), errors);
  if (!list.empty()) beast_ = list[0];
  picked_ = nullptr;
}
void Lair::save() {
  // '#' starts a comment in the file, and a name made of nothing would not show in the list.
  for (char& c : beast_.name) if (c == '#' || c == '[' || c == ']') c = ' ';
  beast_.name = trim(beast_.name);
  if (beast_.name.empty()) { say("Give the creature a name first.", true); return; }
  if (!own_.count(beast_.id)) {
    const std::string base = idFrom(beast_.name);
    std::string id = base;
    std::error_code e;
    for (int n = 2; client_.bestiary().find(id) || fs::exists(folder_ / (id + ".beast"), e); n++) id = base + "_" + std::to_string(n);
    beast_.id = id;
  }
  remember();
  if (!writeWhole(folder_ / (beast_.id + ".beast"), writeBeast(beast_))) { say("Could not write to " + folder_.string(), true); return; }
  own_.insert(beast_.id);
  client_.enlistCreature(beast_);
  saved_ = now_;
  say(beast_.name + " is saved.");
}
void Lair::remove(const std::string& id) {
  std::error_code e;
  if (!own_.count(id) || !fs::remove(folder_ / (id + ".beast"), e) || e) { say("That file could not be deleted.", true); return; }
  own_.erase(id);
  client_.bestiary().drop(id);
  client_.unitDefs().units.erase("beast:" + id);
  say("Deleted.");
  if (beast_.id == id) { beast_.id.clear(); saved_.clear(); }
}
void Lair::fight(bool as) {
  remember();
  Beast b = beast_;
  if (now_ != saved_ || !client_.bestiary().find(b.id)) b.id = "draft";   // tried out without being saved
  unit = client_.enlistCreature(b);
  playAs = as;
  wantBattle = true;
}

// ---- the stage ----
Vec3 Lair::toWorld(Vec3 p) const { const float s = knob_ >= 0 ? pullScale_ : shownScale_; const Vec3 q = rotate(rotY(yaw_), p * s); return q + Vec3{0, kStageY + air_, 0}; }

Vec3 Lair::pull(Vec3 from) const {
  const float s = pullScale_;
  const Vec3 at = toWorld(from), side = rotate(rotY(yaw_), {1, 0, 0}), ahead = rotate(rotY(yaw_), {0, 0, 1});
  Vec3 o, dir;
  r_.pickRay({ui_.mouse().x * ui_.scale(), ui_.mouse().y * ui_.scale()}, o, dir);
  // Move in the plane of the body's side, or across it when seen from the front.
  const Vec3 n = std::fabs(dot(side, dir)) > .45f ? side : ahead;
  const Vec3 hit = o + dir * (dot(at - o, n) / dot(dir, n));
  const Vec3 q = rotate(rotY(-yaw_), hit - Vec3{0, kStageY + air_, 0}) * (1 / s);
  return n.x == side.x && n.z == side.z ? Vec3{from.x, q.y, q.z} : Vec3{q.x, q.y, from.z};
}

void Lair::handles() {
  struct Knob { Vec3 at; Color c; std::function<void(Vec3)> move; std::function<void()> pick; std::string tip; };
  std::vector<Knob> knobs;
  const SpineCurve curve(beast_.spine);
  if (pose_ != 0) { knob_ = -1; return; }
  if (page_ == BodyPage) {
    for (int i = 0; i < int(beast_.spine.size()); i++) {
      SpinePoint& p = beast_.spine[size_t(i)];
      knobs.push_back({{0, p.y, p.z}, i == point_ ? ink::Gold : ink::Text, [&p](Vec3 q) { p.y = std::max(q.y, .01f); p.z = q.z; }, [this, i] { point_ = i; }, "Pull to bend the spine. The wheel makes it thicker."});
    }
    SpinePoint& p = beast_.spine[size_t(std::clamp(point_, 0, int(beast_.spine.size()) - 1))];
    knobs.push_back({{0, p.y + p.r, p.z}, ink::Good, [&p](Vec3 q) { p.r = std::max(std::fabs(q.y - p.y), .01f); }, [] {}, "Pull for thickness"});
  } else if (page_ == Limbs) {
    for (int i = 0; i < int(beast_.limbs.size()); i++) {
      const LimbRig* rig = nullptr;
      for (auto& l : kind_.shape.skeleton.limbs) if (l.recipe == i && !rig) rig = &l;
      if (!rig) continue;
      Limb& l = beast_.limbs[size_t(i)];
      const Vec3 root = rig->joints.front(), tip = rig->joints.back();
      knobs.push_back({root, i == limb_ ? ink::Gold : ink::Text, [&l, curve](Vec3 q) {
        float best = 1e9f;
        for (int k = 0; k <= 60; k++) { const float t = float(k) / 60; const Vec3 c = curve.centre(t); const float d = std::hypot(c.y - q.y, c.z - q.z); if (d < best) { best = d; l.at = t; } }
        const SpinePoint c = curve.at(l.at);
        l.side = clamp01((q.y - (c.y - c.r)) / std::max(2 * c.r, .01f));
      }, [this, i] { limb_ = i; }, "Pull to move the limb along the body"});
      if (i == limb_) knobs.push_back({tip, ink::Good, [&l, root](Vec3 q) {
        if (l.kind == LimbKind::Leg) { l.fwd = q.z - root.z; l.out = q.x - root.x; }
        else { const Vec3 d = q - root; l.length = std::max(length(d), .02f); l.out = d.x; l.up = d.y; l.fwd = d.z; }
      }, [] {}, l.kind == LimbKind::Leg ? "Pull to place the foot" : "Pull for length and direction"});
    }
  }
  const float s = ui_.scale();
  if (!ui_.buttonDown()) knob_ = -1;
  int near = -1;
  for (int i = int(knobs.size()); i-- > 0;) {
    const Vec2 p = r_.project(toWorld(knobs[size_t(i)].at));
    const Rect box{p.x / s - 4, p.y / s - 4, 8, 8};
    if (box.x < kLeft + 4 || box.x > ui_.width() - kRight - 8) continue;
    const bool over = ui_.hover(box);
    if (over && near < 0) { near = i; ui_.tip(knobs[size_t(i)].tip); }
    if (ui_.pressedIn(box) && knob_ < 0) { knob_ = i; pullScale_ = shownScale_; knobs[size_t(i)].pick(); }
    const bool hot = over || knob_ == i;
    ui_.rect(box.inset(hot ? 0 : 1.5f), rgb(0x10161a, 230)); ui_.rect(box.inset(hot ? 1.5f : 2.5f), hot ? rgb(0xffffff) : knobs[size_t(i)].c);
  }
  if (knob_ >= 0 && knob_ < int(knobs.size()) && !ui_.pressedIn({0, 0, 1e9f, 1e9f})) knobs[size_t(knob_)].move(pull(knobs[size_t(knob_)].at));
}

void Lair::drawStage(float dt, int fbW, int fbH) {
  const Skeleton& sk = kind_.shape.skeleton;
  const float want = knob_ >= 0 ? pullScale_ : kind_.scale(kind_.recipe.size);
  const float k = fresh_ || knob_ >= 0 ? 1 : 1 - std::exp(-dt * 12);
  shownScale_ = fresh_ ? want : shownScale_ * std::pow(want / shownScale_, k);
  const float S = shownScale_, H = sk.height * S, long_ = sk.length * S;
  float wing = 0;
  for (auto& l : beast_.limbs) if (l.kind == LimbKind::Wing || l.kind == LimbKind::Tentacle) wing = std::max(wing, l.length * S * (l.kind == LimbKind::Wing ? 2.f : 1.f));

  const float legM = std::max(sk.legs ? sk.legLength : sk.length * .25f, .01f) * S;
  BeastDoing d;
  d.yaw = yaw_; d.scale = S; d.seed = 1; d.time = time_; d.dt = dt;
  const float beat = std::fmod(time_, 1.6f), long1 = std::max(.7f, .7f * std::pow(std::max(H, .3f) / 2, .3f));
  float lift = 0, move = 0;
  switch (pose_) {
    case 1: move = std::min(std::sqrt(9.81f * legM * .25f), nature_.speed); if (!sk.legs) move = nature_.speed * .4f; break;
    case 2: move = nature_.waterOnly ? 0 : nature_.speed; break;
    case 3: if (nature_.flies) { d.mode = BeastMode::Air; move = nature_.flySpeed * .35f; lift = H * .35f; } break;
    case 4: d.mode = BeastMode::Water; move = nature_.swimSpeed * .7f; lift = H * .15f; break;
    case 5: if (!nature_.weapons.empty() && beat < long1) { d.act = nature_.weapons[size_t(time_ / 1.6f) % nature_.weapons.size()].act; d.actAt = beat / long1; d.combo = int(time_ / 1.6f); } d.alert = true; break;
    case 6: if (beat < long1 * 1.3f) { d.act = BeastAct::Roar; d.actAt = beat / (long1 * 1.3f); } break;
    case 7: d.down = std::fmod(time_, 3.2f) > .5f; break;
    default: break;
  }
  air_ = lerp(air_, lift, fresh_ ? 1 : 1 - std::exp(-dt * 5));
  d.vel = yawDir(yaw_) * move;
  d.pos = {0, kStageY + air_, 0};

  const float across = pose_ == 3 ? wing : std::min(wing, long_ * 1.1f);
  const float span = std::max({H * 1.5f + air_, long_ * .95f, across * .9f});
  if (knob_ < 0) span_ = fresh_ ? span : lerp(span_, span, 1 - std::exp(-dt * 8));
  const float s = ui_.scale(), px = std::max(1.f, std::round(float(fbH) / 360));
  const float freeH = (ui_.height() - kTop - kBottom) * s / px, freeW = (ui_.width() - kLeft - kRight) * s / px;
  cam_.yaw = 0; cam_.pitch = .24f;
  cam_.pixelsPerMetre = std::min(freeH, freeW) / span_ * zoom_ * .95f;
  const float aside = (kRight - kLeft) * .5f * s / px / cam_.pixelsPerMetre, down = (kBottom - kTop) * .5f * s / px / cam_.pixelsPerMetre;
  // Turn about the middle of the body, not about wherever the recipe has its zero.
  const float mid = (sk.reachFront - sk.reachBack) * .5f * S;
  const Vec3 off = yawDir(yaw_) * mid;
  cam_.focus = Vec3{aside + off.x, kStageY + H * .48f + air_ * .6f - down, 0};
  r_.setFlash({});
  r_.begin(cam_, fbW, fbH, time_);
  if (fresh_) motion_.reset();
  drawBeast(r_, kind_, motion_, d, {});

  // Floor tiles a metre wide, or ten for giants and ten centimetres for rats, so the floor tells the size.
  const float half = std::max(cam_.halfW * 1.3f, span_), tile = half > 60 ? 50.f : half > 12 ? 10.f : half > 1.2f ? 1.f : .1f;
  const int n = std::min(int(half / tile) + 2, 24);
  std::vector<Vertex3> v;
  const Color a = mix(beast_.paint.base, rgb(0x3c463f), .88f), b = mix(beast_.paint.base, rgb(0x2d3631), .90f);
  for (int z = -n; z < n; z++) for (int x = -n; x < n; x++) {
    const Color c = (x + z) & 1 ? a : b;
    const Vec3 p{float(x) * tile, kStageY, float(z) * tile};
    for (Vec3 o : {Vec3{0, 0, 0}, Vec3{tile, 0, 0}, Vec3{tile, 0, tile}, Vec3{0, 0, 0}, Vec3{tile, 0, tile}, Vec3{0, 0, tile}}) v.push_back({p + o, c});
  }
  // A dim glow behind, brightest near the creature.
  const Vec3 back{off.x, kStageY + H * .5f, -float(n) * tile * .95f};
  const float far = std::max(cam_.halfW, cam_.halfH) * 3 + H;
  for (int i = 0; i < 24; i++) {
    const float t0 = float(i) * kTau / 24, t1 = t0 + kTau / 24;
    v.push_back({back, mix(beast_.paint.belly, rgb(0x46524e), .72f)});
    for (float t : {t0, t1}) v.push_back({back + Vec3{std::cos(t), std::sin(t), 0} * far, rgb(0x141a1c)});
  }
  r_.solid(v.data(), int(v.size()));

  if (company_) {
    // Behind the creature and to one side, but never under the panels.
    const float seen = freeW * .5f / cam_.pixelsPerMetre, body = long_ * .5f * std::fabs(std::sin(yaw_)) + sk.halfWidth * S;
    const float beside = std::min(body * .75f + .5f, seen - .45f), behind = long_ * .5f * std::fabs(std::cos(yaw_)) + sk.halfWidth * S + .5f;
    if (const UnitDef* u = client_.unitDefs().find("civilian_m")) {
      const Look& l = client_.looks().forUnit(r_, *u);
      Unit c;
      c.id = 2; c.def = u; c.height = u->height; c.scale = scaleFor(c.height); c.yaw = c.prevYaw = -.5f;
      c.pos = c.prevPos = {off.x - beside, kStageY, off.z - behind}; c.yaw = c.prevYaw = .5f;
      Mat4 cb[kBones];
      poseToMatrices(targetPose(c, time_), l.rig->joints, l.rig->align, rootTransform(c, 1, l.rig->baseHeight), cb);
      drawFigure(r_, l, cb, {}, time_, 2);
    }
    if (H > 4) {
      ModelInstance m;
      m.model = client_.looks().prop(PropType::Sedan);
      m.xform = makeTransform({off.x + std::min(body * .6f + 1.5f, seen - 2.2f), kStageY, off.z - behind - 1.5f}, rotY(.9f));
      m.tintA = rgb(0xa03028); m.tintB = rgb(0xd0ccc0);
      r_.model(m);
    }
  }
  r_.end();
  fresh_ = false;
}

// ---- the frame ----
void Lair::frame(float dt, int fbW, int fbH) {
  dt = std::min(dt, .1f);
  time_ += dt; messageAge_ += dt;
  ui_.begin(fbW, fbH, dt);
  rebuild();
  drawStage(dt, fbW, fbH);
  for (auto& e : ui_.keys) {
    if (e.key == Key::F11) wantFullscreen = true;
    else if (e.key == client_.controls.key[int(Action::Options)]) wantOptions = true;
    else if (e.ctrl && e.key == Key::Z) undo(e.shift);
    else if (e.ctrl && e.key == Key::Y) undo(true);
    else if (e.ctrl && e.key == Key::S) save();
    else if (e.key == Key::Tab) { page_ = Page((int(page_) + (e.shift ? kPages - 1 : 1)) % kPages); picked_ = nullptr; }
    else if (e.key == Key::Escape) picked_ = nullptr;
    else if (!e.ctrl) quickKey(e.key);
  }
  const float W = ui_.width(), H = ui_.height();
  ui_.rect({0, 0, W, 17}, ink::Back);
  float x = 4;
  {
    const Rect hb{x, 2, 34, 13};
    if (ui_.hover(hb)) ui_.tip("Back to Play / Main Menu");
    if (ui_.button(hb, "Play")) wantHome = true;
    x += 38;
  }
  for (int i = 0; i < kPages; i++) {
    const float w = float(std::string(kPageNames[i]).size()) * 6 + 9;
    if (ui_.button({x, 2, w, 13}, kPageNames[i], page_ == i)) { page_ = Page(i); picked_ = nullptr; }
    x += w + 2;
  }
  float rx = W - 4;
  auto rbtn = [&](const char* lbl, float w, const char* tip) {
    rx -= w;
    const Rect b{rx, 2, w, 13};
    rx -= 3;
    if (tip && ui_.hover(b)) ui_.tip(tip);
    return ui_.button(b, lbl);
  };
  if (rbtn("Options", 48, "Options & Settings (F10)")) wantOptions = true;
  if (rbtn("Saves", 38, "Manage Save Games")) wantSaves = true;
  if (rbtn("Heroes", 46, "Switch to Hero Studio")) wantHeroes = true;

  const Rect left{4, kTop, kLeft - 4, H - kTop - kBottom - 2}, right{W - kRight, kTop, kRight - 4, H - kTop - kBottom - 2};
  const float px = left.x + left.w + 4, room = right.x - 4 - px, bw = std::floor((room - 7 * 2) / 8);
  handles();

  ui_.panel(left);
  Rows rows;
  pageRows(rows);
  ui_.column({left.x + 6, left.y + 5, left.w - 10, left.h - 10}, scroll_[page_], rows);
  ui_.panel(right);
  sidePanel(right.inset(6));

  if (bw > 24) for (int i = 0; i < 8; i++) {
    const bool can = i != 3 || nature_.flies;
    if (ui_.button({px + float(i) * (bw + 2), kTop, bw, 12}, kPoses[i], pose_ == i, can)) pose_ = i;
  }
  if (ui_.button({px, kTop + 15, 56, 12}, "To scale", company_)) company_ = !company_;
  char size[32];
  if (beast_.size < 1) std::snprintf(size, sizeof size, "%.0f cm tall", double(beast_.size * 100)); else std::snprintf(size, sizeof size, "%.1f m tall", double(beast_.size));
  ui_.textIn({right.x - 84, kTop + 15, 80, 12}, size, ink::Text, 1);
  bottomBar({0, H - kBottom, W, kBottom});

  if (knob_ < 0) {
    Vec2 moved;
    float wheel;
    bool pressed;
    const Rect stage{left.x + left.w, kTop, right.x - left.x - left.w, left.h};
    // Over a knob of the spine the wheel changes thickness; anywhere else it zooms.
    bool fat = false;
    if (page_ == BodyPage && pose_ == 0 && point_ < int(beast_.spine.size())) {
      const SpinePoint& p = beast_.spine[size_t(point_)];
      const Vec2 at = r_.project(toWorld({0, p.y, p.z}));
      fat = Rect{at.x / ui_.scale() - 7, at.y / ui_.scale() - 7, 14, 14}.has(ui_.mouse().x, ui_.mouse().y);
    }
    ui_.dragArea(stage, moved, wheel, pressed);
    yaw_ = wrapAngle(yaw_ + moved.x * .02f);
    if (wheel != 0 && fat) beast_.spine[size_t(point_)].r *= std::pow(1.08f, std::clamp(wheel, -4.f, 4.f));
    else if (wheel != 0) zoom_ = std::clamp(zoom_ * std::pow(1.12f, std::clamp(wheel, -4.f, 4.f)), .35f, 5.f);
  }
  if (!ui_.held() && !ui_.typing() && knob_ < 0) remember();
  ui_.end();
  r_.flushUi();
}

void Lair::replace(Beast b) {
  remember();
  beast_ = std::move(b);
  picked_ = nullptr;
  point_ = limb_ = part_ = 0;
}

void Lair::rollGroup(BeastGroup g) { replace(reroll(beast_, g, ++dice_, client_.bestiary().all())); }

void Lair::neighbour(int by) {
  // In the order of the list on the first page: the player's own, then the game's.
  std::vector<const Beast*> all;
  for (bool mine : {true, false}) for (auto& b : client_.bestiary().all()) if ((own_.count(b.id) > 0) == mine && b.id != "draft") all.push_back(&b);
  if (all.empty()) return;
  const int n = int(all.size());
  int at = by > 0 ? -1 : n;
  for (int i = 0; i < n; i++) if (all[size_t(i)]->id == beast_.id) at = i;
  if (now_ != saved_ && !past_.empty()) say("The last creature was not saved.");
  edit(Beast(*all[size_t(((at + by) % n + n) % n)]));
}

void Lair::quickKey(Key k) {
  const int n = int(traits_.size());
  switch (k) {
    case Key::LBracket: neighbour(-1); break;
    case Key::RBracket: neighbour(1); break;
    case Key::Space: pose_ = pose_ == 1 ? 0 : 1; break;
    case Key::R:
      if (page_ >= BodyPage) rollGroup(BeastGroup(page_ - BodyPage));
      else if (page_ == Quick && trait_ < n) rollGroup(traits_[size_t(trait_)].group);
      break;
    case Key::Up: case Key::Down: if (page_ == Quick && n) { trait_ = (trait_ + (k == Key::Up ? n - 1 : 1)) % n; traitMoved_ = true; } break;
    case Key::Left: case Key::Right: if (page_ == Quick && trait_ < n) stepTrait(traits_[size_t(trait_)], beast_, k == Key::Left ? -1 : 1); break;
    default: break;
  }
}

void Lair::bottomBar(Rect r) {
  ui_.rect(r, ink::Back);
  const Rect line{r.x + 6, r.y + 20, r.w - 200, 12};
  if (messageAge_ < 4) ui_.textIn(line, message_, messageBad_ ? ink::Bad : ink::Good);
  else ui_.textIn(line, page_ == BodyPage || page_ == Limbs ? "Pull the knobs on the body. Drag elsewhere to turn it, wheel to zoom." : now_ != saved_ ? "Not saved yet." : "Drag to turn the creature, wheel to zoom.", ink::Dim);
  float x = r.x + 6;
  auto press = [&](const char* name, float w, bool on, bool enabled, const char* tip) { const Rect b{x, r.y + 4, w, 13}; x += w + 3; if (ui_.hover(b)) ui_.tip(tip); return ui_.button(b, name, on, enabled); };
  if (press("Undo", 32, false, !past_.empty(), "Ctrl+Z")) undo(false);
  if (press("Redo", 32, false, !future_.empty(), "Ctrl+Y")) undo(true);
  if (press("Mutate", 44, false, true, "A relative of this creature. Press again for stranger ones.")) { Beast b = mutate(beast_, ++dice_, .5f); replace(std::move(b)); }
  if (press("Random", 44, false, true, "A whole new creature.")) { Beast b = randomBeast(++dice_, client_.bestiary().all()); b.id.clear(); replace(std::move(b)); saved_.clear(); }
  if (page_ >= BodyPage && press("This page", 62, false, true, "R. New dice for this page only. The rest stays as it is.")) rollGroup(BeastGroup(page_ - BodyPage));
  if (press("Save", 36, now_ != saved_, true, "Ctrl+S. A creature that came with the game is saved as a copy.")) save();
  const Rect play{r.x + r.w - 88, r.y + 4, 82, 27}, foe{r.x + r.w - 190, r.y + 4, 82, 13}, many{foe.x, r.y + 18, 98, 13};
  if (ui_.hover(play)) ui_.tip("Takes this creature into the city, with three heroes at its side.");
  if (ui_.button(play, "PLAY AS IT", true)) fight(true);
  if (ui_.hover(foe)) ui_.tip("Lets it loose on your heroes.");
  if (ui_.button({foe.x, foe.y, 98, 13}, "FIGHT IT")) fight(false);
  howMany += ui_.stepper(many, "Count", std::to_string(howMany), howMany > 1, howMany < 24);
}

}  // namespace neo
