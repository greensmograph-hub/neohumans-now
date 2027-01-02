#include "creator/creator.h"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cmath>

namespace neo {
namespace {
const char* const kPageNames[] = {"Heroes", "Team", "Origin", "Body", "Face", "Costume", "Parts", "Colors", "Emblem", "Powers", "Traits", "Gear", "Stats"};
const char* const kPoses[] = {"Stand", "Ready", "Run", "Fly", "Punch", "Blast", "Cast", "Leap"};
constexpr float kStageY = 400;       // far above any city, and out of its camera's reach
constexpr float kLeft = 200, kRight = 176, kTop = 20, kBottom = 36, kPoseRows = 28;
}  // namespace

Creator::Creator(Renderer& r, Client& client, const std::filesystem::path& heroes, const std::filesystem::path& starters) : r_(r), client_(client), ui_(r) {
  roster_.load(book(), heroes, starters);
  if (!roster_.problems().empty()) say(roster_.problems()[0], true);
  dice_ = uint32_t(std::chrono::steady_clock::now().time_since_epoch().count());
  edit(roster_.entries().empty() ? newHero(book()) : roster_.entries()[0].hero);
}

void Creator::edit(Hero h) {
  hero_ = std::move(h);
  now_ = saved_ = saveHero(book(), hero_);
  past_.clear(); future_.clear();
  ledger_ = check(book(), hero_);
  picked_ = -1; looked_ = nh::combat::kNone;
  colorKey_.clear(); listKey_.clear();
  shown_.clear();
  fresh_ = true;
}
void Creator::open(const std::string& page) {
  for (int i = 0; i < kPages; i++) {
    std::string a = kPageNames[i], b = page;
    for (auto* s : {&a, &b}) for (char& c : *s) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (a == b) page_ = Page(i);
  }
  colorKey_.clear(); listKey_.clear(); sideScroll_ = 0;
}
bool Creator::human() const { const DataBlock* f = findBlock(client_.looks().catalog().forms, hero_.form); return !f || !f->find("rig"); }

// ---- undo, saving, going to battle ----
void Creator::remember() {
  const std::string t = saveHero(book(), hero_);
  if (t == now_) return;
  past_.push_back(now_);
  if (past_.size() > 200) past_.pop_front();
  future_.clear();
  now_ = t;
}
void Creator::restore(const std::string& text) {
  std::string error;
  Hero h;
  if (!loadHero(book(), text, h, error)) { say(error, true); return; }
  hero_ = std::move(h);
  now_ = text;
  picked_ = std::min(picked_, int(hero_.build.powers.size()) - 1);
}
void Creator::undo(bool redo) {
  auto &from = redo ? future_ : past_, &to = redo ? past_ : future_;
  if (from.empty()) return;
  to.push_back(now_);
  const std::string t = from.back();
  from.pop_back();
  restore(t);
}
void Creator::save() {
  std::string error;
  if (trim(hero_.build.name).empty()) { say("Give the hero a name first.", true); open("origin"); return; }
  if (!roster_.save(book(), hero_, error)) { say(error, true); return; }
  now_ = saved_ = saveHero(book(), hero_);
  say(ledger_.ok() ? hero_.build.name + " is saved." : "Saved as a draft. Fix the points before battle.");
}
bool Creator::enlistTeam(std::string& error) {
  battleTeam.clear();
  if (travelTeam_) { battleTeam = movers(); return true; }
  auto add = [&](const Hero& h) {
    const std::string id = enlist(book(), client_.unitDefs(), h, error);
    if (id.empty()) return false;
    client_.looks().forget(id);
    battleTeam.push_back(id);
    return true;
  };
  if (roster_.team.empty() && !add(hero_)) return false;
  for (auto& id : roster_.team) {
    const auto* e = roster_.find(id);
    if (e && !add(id == hero_.build.id ? hero_ : e->hero)) return false;
  }
  for (const char* friendly : {"skylance", "big_monday", "quickstep", "madame_static"}) if (battleTeam.size() < 4 && client_.unitDefs().find(friendly)) battleTeam.push_back(friendly);
  return true;
}

std::vector<std::string> Creator::enlistAll() {
  std::vector<std::string> out;
  for (bool starter : {false, true}) for (auto& e : roster_.entries()) if (e.starter == starter) {
    std::string error;
    const std::string id = enlist(book(), client_.unitDefs(), e.hero, error);
    if (id.empty()) continue;   // unfinished
    client_.looks().forget(id);
    out.push_back(id);
  }
  for (const char* id : {"skylance", "big_monday", "quickstep", "madame_static"}) out.push_back(id);
  out.insert(out.end(), movers().begin(), movers().end());
  return out;
}

// ---- the stage ----
void Creator::drawStage(float dt, int fbW, int fbH) {
  // The Team page shows whoever is picked there, who may be one of the game's own.
  const Hero* own = page_ == TeamPage ? ownHero(mate_) : &hero_;
  const UnitDef* mate = own ? nullptr : client_.unitDefs().find(mate_);
  if (!own) own = &hero_;
  const float tall = std::max(mate ? mate->height : heroHeight(*own), .02f);
  shownHeight_ *= std::pow(tall / shownHeight_, 1 - std::exp(-dt * 9));
  if (fresh_) shownHeight_ = tall;
  const float H = shownHeight_;

  // Look at what the page is about.
  float at = .49f, span = 1.25f;
  if (page_ == Face) { at = .915f; span = .30f; } else if (page_ == EmblemPage) { at = .76f; span = .5f; }
  const float k = fresh_ ? 1 : 1 - std::exp(-dt * 8);
  focusAt_ = lerp(focusAt_, at, k); focusSpan_ = lerp(focusSpan_, span, k);
  const float s = ui_.scale(), px = std::max(1.f, std::round(float(fbH) / 360));
  const float freeH = (ui_.height() - kTop - kPoseRows - kBottom) * s / px;
  cam_.yaw = 0; cam_.pitch = .17f;
  cam_.pixelsPerMetre = freeH / (focusSpan_ * H) * zoom_;
  const float aside = (kRight - kLeft) * .5f * s / px / cam_.pixelsPerMetre, down = (kBottom - kTop - kPoseRows) * .5f * s / px / cam_.pixelsPerMetre;
  cam_.focus = Vec3{aside, kStageY + H * focusAt_ - down, 0};
  r_.setFlash({});
  r_.begin(cam_, fbW, fbH, time_);

  // A unit that only exists here, so the battle's own animations can be tried on.
  UnitDef def;
  Unit u;
  u.id = 1; u.def = &def; u.height = H; u.scale = scaleFor(H); u.prevYaw = u.yaw = yaw_;
  u.pos = u.prevPos = {0, kStageY, 0};
  const float natural = 7 * std::sqrt(u.scale.ratio), beat = std::fmod(time_, 1.5f);
  auto doing = [&](Act a, float len) { u.act = beat < len ? a : Act::None; u.actTime = beat; u.actLength = len; u.combo = int(time_ / 1.5f); u.alert = Alert::Fighting; };
  switch (pose_) {
    case 1: u.alert = Alert::Fighting; break;
    case 2: u.vel = yawDir(yaw_) * natural; phase_ += dt * natural / u.scale.stride * 1.1f; u.stridePhase = phase_; break;
    case 3: u.move = Move::Air; def.flies = true; u.vel = yawDir(yaw_) * (def.flySpeed * .15f); u.pos.y = u.prevPos.y = kStageY + H * (.10f + .02f * std::sin(time_ * 2)); break;
    case 4: doing(Act::Strike, .6f); break;
    case 5: doing(Act::Beam, 1.1f); break;
    case 6: doing(Act::Cast, 1.0f); break;
    case 7: { u.move = Move::Leap; u.leapLength = 1.5f; u.leapTime = beat; const float t = beat / 1.5f; u.pos.y = u.prevPos.y = kStageY + H * 1.1f * 4 * t * (1 - t) * .35f; break; }
    default: break;
  }
  const Pose want = targetPose(u, time_);
  if (fresh_) poseNow_ = want; else blendPose(poseNow_, want, dt, u.scale.ratio);

  const std::string rig = mate ? mate->body : rigOf(book(), *own);
  std::string key = rig;
  for (auto& kv : mate ? mate->look.values : own->look.values) key += "\n" + kv.first + "=" + kv.second;
  if (!mate) for (auto i : own->build.gear) key += "\n" + std::to_string(i);
  if (key != shown_) { look_ = client_.looks().closeUp(r_, rig, mate ? mate->look : wornLook(book(), *own)); shown_ = key; }
  const Rig& g = *look_.rig;
  Mat4 bones[kBones];
  poseToMatrices(poseNow_, g.joints, g.body >= 0 ? g.align : nullptr, rootTransform(u, 1, g.baseHeight), bones);
  const std::string aura = (mate ? mate->look : own->look).str("aura");
  FigureLight light;
  light.wingBeat = pose_ == 3 ? .7f : 0;
  if (!aura.empty() && aura != "none") light.glow = auraTint(aura);
  drawFigure(r_, look_, bones, light, time_, 1);
  if (!aura.empty() && aura != "none") drawAura(r_, aura, u.pos, H, u.radius(), cam_.right, cam_.up, time_, 1);
  if (look_.cape) {
    CapeMotion m;
    m.vel = u.vel; m.behind = yawDir(yaw_) * -1.f; m.feet = u.pos; m.scale = H / 1.8f; m.time = time_; m.dt = dt; m.seed = 1;
    m.loose = pose_ == 3 || pose_ == 7; m.fresh = fresh_;
    drawCape(r_, look_, bones, cape_, m);
  }

  // Floor tiles a metre wide, or ten for giants, so the floor itself tells the size.
  const float half = std::max(cam_.halfW * 1.3f, H * 1.5f), tile = half > 60 ? 50.f : half > 12 ? 10.f : half > 1.2f ? 1.f : .1f;
  const int n = std::min(int(half / tile) + 2, 24);
  std::vector<Vertex3> v;
  const Color a = mix(look_.costume.torso, rgb(0x3a444c), .86f), b = mix(look_.costume.torso, rgb(0x2c353c), .88f);
  for (int z = -n; z < n; z++) for (int x = -n; x < n; x++) {
    const Color c = (x + z) & 1 ? a : b;
    const Vec3 p{float(x) * tile, kStageY, float(z) * tile};
    for (Vec3 o : {Vec3{0, 0, 0}, Vec3{tile, 0, 0}, Vec3{tile, 0, tile}, Vec3{0, 0, 0}, Vec3{tile, 0, tile}, Vec3{0, 0, tile}}) v.push_back({p + o, c});
  }
  // Rays behind the hero in the costume's colors, like a comic cover.
  const Vec3 mid{0, kStageY + H * .55f, -float(n) * tile * .95f};
  const float far = std::max(cam_.halfW, cam_.halfH) * 3 + H;
  for (int i = 0; i < 24; i++) {
    const float t0 = (float(i) + time_ * .12f) * kTau / 24, t1 = t0 + kTau / 24;
    v.push_back({mid, mix(look_.costume.accent, rgb(0x46525c), .7f)});
    const Color c = mix(i & 1 ? look_.costume.torso : look_.costume.accent, rgb(0x2a333a), .74f);
    for (float t : {t0, t1}) v.push_back({mid + Vec3{std::cos(t), std::sin(t), 0} * far, c});
  }
  r_.solid(v.data(), int(v.size()));

  // Someone ordinary, and something to compare a giant with.
  if (company_ && page_ != Face && page_ != EmblemPage) {
    const float beside = H * .36f + .32f;
    if (const UnitDef* d = client_.unitDefs().find("civilian_m")) {
      const Look& l = client_.looks().forUnit(r_, *d);
      Unit c;
      c.id = 2; c.def = d; c.height = d->height; c.scale = scaleFor(c.height); c.yaw = c.prevYaw = -.5f;
      c.pos = c.prevPos = {H < 1 ? beside * .9f : beside, kStageY, -.3f - H * .1f};
      Mat4 cb[kBones];
      poseToMatrices(targetPose(c, time_), l.rig->joints, l.rig->align, rootTransform(c, 1, l.rig->baseHeight), cb);
      drawFigure(r_, l, cb, {}, time_, 2);
    }
    if (H > 4) {
      ModelInstance m;
      m.model = client_.looks().prop(PropType::Sedan);
      m.xform = makeTransform({-beside - 1.2f, kStageY, 0}, rotY(.5f));
      m.tintA = rgb(0xa03028); m.tintB = rgb(0xd0ccc0);
      r_.model(m);
    }
  }
  r_.end();
  fresh_ = false;
}

// ---- the frame ----
void Creator::frame(float dt, int fbW, int fbH) {
  dt = std::min(dt, .1f);
  time_ += dt; messageAge_ += dt;
  ui_.begin(fbW, fbH, dt);
  drawStage(dt, fbW, fbH);
  for (auto& e : ui_.keys) {
    if (e.key == Key::F11) wantFullscreen = true;
    else if (e.key == client_.controls.key[int(Action::Options)]) wantOptions = true;
    else if (e.ctrl && e.key == Key::Z) undo(e.shift);
    else if (e.ctrl && e.key == Key::Y) undo(true);
    else if (e.ctrl && e.key == Key::S) save();
    else if (e.key == Key::Tab) { page_ = Page((int(page_) + (e.shift ? kPages - 1 : 1)) % kPages); colorKey_.clear(); listKey_.clear(); }
    else if (e.key == Key::Escape) { colorKey_.clear(); listKey_.clear(); }
  }
  const float W = ui_.width(), H = ui_.height();

  // Tabs.
  ui_.rect({0, 0, W, 17}, ink::Back);
  float x = 4;
  {
    const Rect homeBtn{x, 2, 34, 13};
    if (ui_.hover(homeBtn)) ui_.tip("Back to Play / Main Menu (Campaign, Story, Tutorials, Quick Battle)");
    if (ui_.button(homeBtn, "Play")) wantHome = true;
    x += 38;
  }
  for (int i = 0; i < kPages; i++) {
    const float w = float(std::string(kPageNames[i]).size()) * 6 + 6;
    // Three groups, set apart: your people, how they look, what they can do.
    if (i == Origin || i == Powers) { ui_.rect({x + 1, 3, .5f, 11}, ink::Gold); x += 5; }
    if (ui_.button({x, 2, w, 13}, kPageNames[i], page_ == i)) { page_ = Page(i); colorKey_.clear(); listKey_.clear(); sideScroll_ = 0; }
    x += w + 2;
  }
  if (ui_.button({W - 65, 2, 61, 13}, "Creatures")) wantLair = true;

  const Rect left{4, kTop, kLeft - 4, H - kTop - kBottom - 2}, right{W - kRight, kTop, kRight - 4, H - kTop - kBottom - 2};
  ui_.panel(left);
  Rows rows;
  pageRows(rows);
  ui_.column({left.x + 6, left.y + 5, left.w - 10, left.h - 10}, scroll_[page_], rows);
  ui_.panel(right);
  sidePanel(right.inset(6));

  // Poses, over the stage.
  float px = left.x + left.w + 4;
  const float top = kTop, room = right.x - 4 - px;
  const int across = room > 8 * 40 ? 8 : 4;
  const float bw = std::min(std::floor((room + 2) / float(across)) - 2, 60.f);
  for (int i = 0; i < 8; i++) if (ui_.button({px + float(i % across) * (bw + 2), top + float(i / across) * 14, bw, 12}, kPoses[i], pose_ == i)) pose_ = i;
  const float under = top + (across == 8 ? 15.f : 29.f);
  if (page_ != Face && page_ != EmblemPage && ui_.button({px, under, 60, 12}, "Company", company_)) company_ = !company_;
  char size[32];
  const UnitDef* theirs = page_ == TeamPage && !ownHero(mate_) ? client_.unitDefs().find(mate_) : nullptr;
  const float tall = theirs ? theirs->height : heroHeight(page_ == TeamPage && ownHero(mate_) ? *ownHero(mate_) : hero_);
  if (tall < 1) std::snprintf(size, sizeof size, "%.0f cm", double(tall * 100)); else std::snprintf(size, sizeof size, "%.2f m", double(tall));
  ui_.textIn({right.x - 64, under, 60, 12}, size, ink::Text, 1);

  bottomBar({0, H - kBottom, W, kBottom});

  // Whatever is left of the mouse turns and zooms the hero.
  Vec2 moved;
  float wheel;
  bool pressed;
  ui_.dragArea({left.x + left.w, kTop, right.x - left.x - left.w, left.h}, moved, wheel, pressed);
  yaw_ = wrapAngle(yaw_ + moved.x * .02f);
  if (wheel != 0) zoom_ = std::clamp(zoom_ * std::pow(1.12f, std::clamp(wheel, -4.f, 4.f)), .35f, 5.f);

  if (!ui_.held() && !ui_.typing()) remember();
  ledger_ = check(book(), hero_);
  ui_.end();
  r_.flushUi();
}

void Creator::bottomBar(Rect r) {
  ui_.rect(r, ink::Back);
  const bool over = ledger_.spent > ledger_.budget;
  // Points.
  const Rect bar{r.x + 6, r.y + 5, 150, 11};
  ui_.rect(bar, ink::Field);
  ui_.rect({bar.x, bar.y, bar.w * clamp01(float(ledger_.spent) / float(std::max(ledger_.budget, 1))), bar.h}, over ? rgb(0x8c3424) : rgb(0x6a5420));
  ui_.frame(bar, ink::Edge);
  ui_.textIn({bar.x + 4, bar.y, bar.w, bar.h}, "Points " + std::to_string(ledger_.spent) + " of " + std::to_string(ledger_.budget), over ? rgb(0xffc0b0) : ink::Text);
  // The newest message for a while, then whatever is wrong with the hero.
  const Rect line{r.x + 6, r.y + 20, r.w - 12, 12};
  if (messageAge_ < 4) ui_.textIn(line, message_, messageBad_ ? ink::Bad : ink::Good);
  else if (!ledger_.problems.empty()) ui_.textIn(line, ledger_.problems[0] + (ledger_.problems.size() > 1 ? "  (and " + std::to_string(ledger_.problems.size() - 1) + " more)" : ""), ink::Bad);
  else ui_.textIn(line, now_ != saved_ ? "Ready. Not saved yet." : "Ready for battle. Drag to turn the hero, wheel to zoom.", ink::Dim);

  float x = bar.x + bar.w + 8;
  auto press = [&](const char* name, float w, bool on, bool enabled, const char* tip) { const Rect b{x, r.y + 4, w, 13}; x += w + 3; if (ui_.hover(b)) ui_.tip(tip); return ui_.button(b, name, on, enabled); };
  if (press("Undo", 32, false, !past_.empty(), "Ctrl+Z")) undo(false);
  if (press("Redo", 32, false, !future_.empty(), "Ctrl+Y")) undo(true);
  if (press("Random look", 76, false, human(), "New clothes, colors and face. Powers stay.")) { randomLook(book(), hero_, ++dice_); fresh_ = true; }
  if (press("Random hero", 76, false, true, "A whole new hero within the same points.")) {
    const int budget = hero_.build.budget;
    const bool villain = hero_.build.villain;
    Hero h = randomHero(book(), ++dice_, budget, villain);
    hero_ = std::move(h);
    picked_ = -1; fresh_ = true;
  }
  if (press("Save Hero", 62, now_ != saved_, true, "Ctrl+S: save this hero to your roster")) save();
  if (press("Saves", 38, false, true, "Save, load, rename, copy, or delete campaign & team saves")) wantSaves = true;
  if (press("Options", 48, false, true, "Display, audio, mouse, difficulty, and save settings (F10)")) wantOptions = true;
  const Rect go{r.x + r.w - 88, r.y + 4, 82, 27};
  // Down here because the tabs fill the top row.
  ui_.textIn({go.x - 48, r.y + 20, 42, 11}, "v" NEO_VERSION, ink::Dim, 1);
  const size_t n = roster_.team.size();
  if (ui_.hover(go)) ui_.tip(n ? "Takes the heroes ticked on the Heroes page into battle. Skylance and friends fill any empty places." : "Takes this hero into battle with three friends.");
  if (ui_.button(go, "INTO BATTLE", true)) {
    std::string error;
    remember();
    if (enlistTeam(error)) { client_.story.on = false; wantBattle = true; } else say(error, true);
  }
}

}  // namespace neo
