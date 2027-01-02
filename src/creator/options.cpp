#include "creator/options.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace neo {
namespace {
const char* const kTabNames[] = {"General", "Mouse & Camera", "Controls", "Difficulty"};
}  // namespace

void Options::heading(Rows& rows, const std::string& s) {
  rows.push_back({16, [this, s](Rect r) {
    ui_.text(r.x, r.y + 5, s, ink::Gold);
    const float tw = float(s.size()) * 6 + 4;
    if (r.w > tw) ui_.rect({r.x + tw, r.y + 9, r.w - tw, .5f}, ink::Edge);
  }});
}

void Options::flagRow(Rows& rows, const std::string& label, bool& v, const char* tip) {
  rows.push_back({16, [this, label, &v, tip](Rect r) {
    if (tip && ui_.hover(r)) ui_.tip(tip);
    const Rect box{r.x + r.w - 42, r.y + 2, 40, 12};
    ui_.textIn({r.x + 2, r.y, r.w - 48, r.h}, label);
    if (ui_.button(box, v ? "On" : "Off", v)) v = !v;
  }});
}

void Options::sliderRow(Rows& rows, const std::string& label, float& v, float lo, float hi, float rest, const char* tip) {
  rows.push_back({16, [this, label, &v, lo, hi, rest, tip](Rect r) {
    if (tip && ui_.hover(r)) ui_.tip(tip);
    ui_.slider({r.x + 2, r.y + 1, r.w - 4, 13}, label, v, lo, hi, rest);
  }});
}

void Options::generalRows(Rows& rows) {
  heading(rows, "Display");
  rows.push_back({16, [this](Rect r) {
    const std::string cur = client_.autoQuality() ? "Automatic" : kQuality[client_.quality()].name;
    if (ui_.hover(r)) ui_.tip("Picture quality level. Automatic adjusts to keep frame rate smooth.");
    const int hit = ui_.chooser({r.x + 2, r.y + 1, r.w - 4, 13}, "Picture quality", cur);
    if (hit) {
      const int n = kQualities + 1;
      const int idx = client_.autoQuality() ? 0 : client_.quality() + 1;
      const int next = (idx + (hit < 0 ? -1 : 1) + n) % n;
      if (next == 0) client_.setQuality(client_.quality(), true);
      else client_.setQuality(next - 1, false);
    }
  }});
  rows.push_back({16, [this](Rect r) {
    ui_.textIn({r.x + 2, r.y, r.w - 76, r.h}, "Window mode");
    if (ui_.button({r.x + r.w - 72, r.y + 2, 70, 12}, "Fullscreen")) wantFullscreen = true;
  }});
  flagRow(rows, "Show FPS & performance", client_.showPerf, "Shows frame rate, simulation time, and audio voice count (F3 / P).");

  heading(rows, "Audio");
  rows.push_back({16, [this](Rect r) {
    float vol = client_.audio().volume();
    if (ui_.hover(r)) ui_.tip("Master volume for sound effects and ambient audio ([ and ] in battle).");
    if (ui_.slider({r.x + 2, r.y + 1, r.w - 4, 13}, "Master volume", vol, 0.f, 1.f, 0.85f)) {
      client_.audio().setMuted(false);
      client_.audio().setVolume(vol);
    }
  }});
  rows.push_back({16, [this](Rect r) {
    const bool m = client_.audio().muted();
    if (ui_.hover(r)) ui_.tip("Mute all game audio (U in battle).");
    ui_.textIn({r.x + 2, r.y, r.w - 48, r.h}, "Mute sound");
    if (ui_.button({r.x + r.w - 42, r.y + 2, 40, 12}, m ? "Yes" : "No", m)) client_.setMuted(!m);
  }});

  heading(rows, "Gameplay");
  rows.push_back({16, [this](Rect r) {
    float spd = client_.speed();
    if (ui_.hover(r)) ui_.tip("Battle simulation speed from 30% to 150% (, and . in battle).");
    if (ui_.slider({r.x + 2, r.y + 1, r.w - 4, 13}, "Game speed", spd, 0.3f, 1.5f, 1.0f)) client_.setSpeed(spd);
  }});
  rows.push_back({16, [this](Rect r) {
    static const char* const names[] = {"Quiet", "Normal", "Busy"};
    if (ui_.hover(r)) ui_.tip("How many people and cars are in the streets, from the next battle on. Quiet is easiest on the computer.");
    if (const int hit = ui_.chooser({r.x + 2, r.y + 1, r.w - 4, 13}, "City life", names[std::clamp(client_.cityLife, 1, 3) - 1])) client_.cityLife = (client_.cityLife - 1 + (hit < 0 ? 2 : 1)) % 3 + 1;
  }});

  heading(rows, "Team Formations (live)");
  sliderRow(rows, "Stay close max radius (m)", client_.formationConfig.stayCloseMax, 3.0f, 20.0f, 7.5f, "Max distance (metres) a hero can drift from the team/fight before regrouping in Stay Close.");
  sliderRow(rows, "Spread out min radius (m)", client_.formationConfig.spreadOutMin, 3.0f, 24.0f, 8.5f, "Minimum spacing (metres) heroes keep apart from each other in Spread Out to avoid splash.");
}

void Options::mouseRows(Rows& rows) {
  auto& c = client_.controls;
  heading(rows, "Mouse buttons");
  flagRow(rows, "Swap Left / Right mouse", c.swapMouseButtons, "Off: Left selects, Right moves/attacks. On: Right selects, Left moves/attacks.");

  heading(rows, "Camera movement");
  flagRow(rows, "Screen-edge scrolling", c.edgeScroll, "Move the camera when the mouse touches the edge of the window.");
  sliderRow(rows, "Camera scroll speed", c.scrollSpeed, 0.4f, 2.5f, 1.0f, "Speed of arrow keys and screen-edge scrolling.");
  sliderRow(rows, "Middle-drag pan speed", c.panSpeed, 0.4f, 2.5f, 1.0f, "Sensitivity when dragging the map with the middle mouse button.");
  flagRow(rows, "Invert pan drag", c.invertPan, "Reverses the direction of middle-mouse camera dragging.");

  heading(rows, "Zoom");
  sliderRow(rows, "Scroll wheel zoom speed", c.zoomSpeed, 0.5f, 2.5f, 1.0f, "How quickly the mouse wheel zooms in and out.");
  flagRow(rows, "Invert zoom wheel", c.invertZoom, "Reverses scroll wheel zoom in/out direction.");
}

void Options::controlRows(Rows& rows) {
  auto addGroup = [&](const char* title, std::initializer_list<Action> actions) {
    heading(rows, title);
    for (Action a : actions) {
      rows.push_back({16, [this, a](Rect r) {
        const int idx = int(a);
        const bool waiting = rebind_ == idx;
        if (waiting) ui_.rect(r, rgb(0x3c3422));
        ui_.textIn({r.x + 2, r.y, r.w - 78, r.h}, actionLabel(a), waiting ? ink::Gold : ink::Text);
        const Rect btn{r.x + r.w - 74, r.y + 1, 72, 13};
        if (ui_.hover(btn)) ui_.tip(waiting ? "Press any key (Esc cancels)." : "Click to rebind this control.");
        const std::string text = waiting ? "Press key..." : keyName(client_.controls.key[idx]);
        if (ui_.button(btn, text, waiting)) rebind_ = waiting ? -1 : idx;
      }});
    }
  };

  addGroup("Powers & Combat", {Action::Power1, Action::Power2, Action::Power3, Action::Power4, Action::AttackMove, Action::ForceFire, Action::GrabThrow, Action::PutDown});
  addGroup("Unit Orders", {Action::Stop, Action::Hold, Action::CrouchLand, Action::SightCones, Action::NextHero, Action::SelectAll, Action::CenterHero, Action::Minions, Action::CallMinions, Action::LevelUp});
  addGroup("Camera & View", {Action::CamLeft, Action::CamRight, Action::CamUp, Action::CamDown, Action::RotateLeft, Action::RotateRight, Action::ToggleMap});
  addGroup("Time, Audio & Menus", {Action::Pause, Action::SpeedDown, Action::SpeedUp, Action::Mute, Action::VolDown, Action::VolUp, Action::Help, Action::Options});
}

void Options::difficultyRows(Rows& rows) {
  auto& d = client_.difficulty;
  heading(rows, "Presets");
  rows.push_back({18, [this, &d](Rect r) {
    struct Preset { const char* name; float hd, ht, ed, et, kb, ds, bo, xp; const char* tip; };
    static constexpr Preset kPresets[] = {
        {"Easy",     1.35f, 1.50f, 0.70f, 0.75f, 1.15f, 1.0f, 1.50f, 1.25f, "Stronger heroes, softer enemies, longer 45s revive window."},
        {"Standard", 1.00f, 1.00f, 1.00f, 1.00f, 1.00f, 1.0f, 1.00f, 1.00f, "Default balanced tuning across all parameters."},
        {"Heroic",   0.90f, 0.85f, 1.30f, 1.30f, 1.00f, 1.1f, 0.75f, 1.25f, "Harder-hitting, tougher enemies with a tighter 22s revive timer."},
        {"Brutal",   0.80f, 0.70f, 1.65f, 1.60f, 1.15f, 1.25f, 0.50f, 1.50f, "Lethal combat and 15s bleed-out for maximum challenge."},
    };
    const float w = (r.w - 12) / 4.f;
    for (int i = 0; i < 4; i++) {
      const Preset& p = kPresets[i];
      const Rect b{r.x + float(i) * (w + 4), r.y + 2, w, 14};
      const bool on = std::fabs(d.heroDamage - p.hd) < .03f && std::fabs(d.heroToughness - p.ht) < .03f &&
                      std::fabs(d.enemyDamage - p.ed) < .03f && std::fabs(d.enemyToughness - p.et) < .03f;
      if (ui_.hover(b)) ui_.tip(p.tip);
      if (ui_.button(b, p.name, on)) {
        d.heroDamage = p.hd; d.heroToughness = p.ht;
        d.enemyDamage = p.ed; d.enemyToughness = p.et;
        d.knockback = p.kb; d.destruction = p.ds;
        d.bleedOutScale = p.bo; d.xpScale = p.xp;
      }
    }
  }});

  heading(rows, "Combat balance (live)");
  sliderRow(rows, "Hero damage", d.heroDamage, 0.25f, 3.0f, 1.0f, "Scales damage dealt by heroes and allied minions (default 1.0).");
  sliderRow(rows, "Hero toughness", d.heroToughness, 0.50f, 3.0f, 1.0f, "Higher values reduce damage taken by heroes (2.0 = half damage).");
  sliderRow(rows, "Enemy damage", d.enemyDamage, 0.25f, 3.0f, 1.0f, "Scales damage dealt by villains and monsters (default 1.0).");
  sliderRow(rows, "Enemy toughness", d.enemyToughness, 0.50f, 3.0f, 1.0f, "Higher values make enemies harder to take down (2.0 = half damage taken).");

  heading(rows, "Physics, recovery & progression");
  sliderRow(rows, "Knockback force", d.knockback, 0.25f, 2.5f, 1.0f, "Scales how far hits and blasts launch characters.");
  sliderRow(rows, "Destruction force", d.destruction, 0.25f, 2.5f, 1.0f, "Scales how easily explosions smash walls, buildings and props.");
  sliderRow(rows, "Downed timer", d.bleedOutScale, 0.35f, 3.0f, 1.0f, "Multiplies the 30s bleed-out countdown before a downed hero is out (0.5 = 15s, 2.0 = 60s).");
  sliderRow(rows, "XP gain", d.xpScale, 0.50f, 3.0f, 1.0f, "Scales how quickly heroes earn experience and level up.");
}

void Options::frame(float dt, int fbW, int fbH) {
  dt = std::min(dt, .1f);
  time_ += dt;
  ui_.begin(fbW, fbH, dt);

  // Dark studio backdrop.
  Camera cam;
  cam.focus = {0, 0, 0};
  r_.setFlash({});
  r_.begin(cam, fbW, fbH, time_);
  r_.end();

  // Handle key presses (either rebinding or Esc/F11).
  for (auto& e : ui_.keys) {
    if (rebind_ >= 0) {
      if (e.key == Key::Escape) { rebind_ = -1; continue; }
      if (e.key == Key::F2 || e.key == Key::F11) continue;
      if (e.key != Key::None) {
        auto& keys = client_.controls.key;
        const Key prev = keys[rebind_];
        for (int i = 0; i < int(Action::Count); i++) if (i != rebind_ && keys[i] == e.key) keys[i] = prev;
        keys[rebind_] = e.key;
        rebind_ = -1;
      }
      continue;
    }
    if (e.key == Key::Escape || e.key == client_.controls.key[int(Action::Options)]) wantClose = true;
    else if (e.key == Key::F11) wantFullscreen = true;
  }

  const float W = ui_.width(), H = ui_.height();
  ui_.rect({0, 0, W, H}, rgb(0x0c1116, 235));

  const float pw = std::min(380.f, W - 24.f), ph = std::min(316.f, H - 24.f);
  const Rect box{(W - pw) * .5f, (H - ph) * .5f, pw, ph};
  ui_.panel(box);

  // Header & tabs.
  ui_.text(box.x + 10, box.y + 8, "OPTIONS", ink::Gold);
  const float tw = (pw - 24) / float(kTabs);
  for (int i = 0; i < kTabs; i++) {
    const Rect tb{box.x + 10 + float(i) * (tw + 2), box.y + 22, tw, 14};
    if (ui_.button(tb, kTabNames[i], int(tab_) == i)) { tab_ = Tab(i); scroll_ = 0; rebind_ = -1; }
  }

  // Body.
  Rows rows;
  if (tab_ == General) generalRows(rows);
  else if (tab_ == Mouse) mouseRows(rows);
  else if (tab_ == Controls) controlRows(rows);
  else difficultyRows(rows);
  ui_.column({box.x + 10, box.y + 42, pw - 20, ph - 72}, scroll_, rows);

  // Footer.
  const float fy = box.y + ph - 24;
  ui_.rect({box.x + 8, fy - 4, pw - 16, .5f}, ink::Edge);
  const Rect resetBtn{box.x + 10, fy, 92, 15};
  if (ui_.hover(resetBtn)) ui_.tip(tab_ == General ? "Reset volume, speed and quality to defaults." : tab_ == Mouse ? "Reset all mouse and camera settings." : tab_ == Controls ? "Reset all keybindings to defaults." : "Reset all difficulty tuners to 1.0.");
  if (ui_.button(resetBtn, "Reset defaults")) {
    rebind_ = -1;
    if (tab_ == General) {
      client_.setQuality(kQualities - 1, true);
      client_.setSpeed(1.0f);
      client_.setMuted(false);
      client_.audio().setVolume(0.85f);
      client_.showPerf = false;
      client_.cityLife = 2;
      client_.formationConfig.reset();
    } else if (tab_ == Mouse) {
      client_.controls.resetMouse();
    } else if (tab_ == Controls) {
      client_.controls.resetKeys();
    } else {
      client_.difficulty.reset();
    }
  }

  if (rebind_ >= 0) ui_.textIn({box.x + 108, fy + 2, pw - 196, 12}, "Press any key (Esc cancels)", ink::Gold, 0);
  if (ui_.button({box.x + pw - 78, fy, 68, 15}, "Done", true)) { rebind_ = -1; wantClose = true; }

  ui_.end();
  r_.flushUi();
}

}  // namespace neo
