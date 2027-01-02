#include "creator/home.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include "client/animation.h"

namespace neo {
namespace {
constexpr float kStageY = 400;
constexpr float kTop = 20, kBottom = 20;
constexpr float kSplashW = 196, kMenuW = 244, kSandboxW = 216;
}  // namespace

Home::Home(Renderer& r, Client& client, Creator& creator) : r_(r), client_(client), creator_(creator), ui_(r) {
  dice_ = uint32_t(std::chrono::steady_clock::now().time_since_epoch().count());
}

void Home::open() {
  view_ = View::Splash;
  startOver_ = false;
  leftScroll_ = rightScroll_ = 0;
  message_.clear();
  messageAge_ = 99;
  for (auto& s : slots_) s.fresh = true;
}

std::vector<const Hero*> Home::activeHeroes() const {
  std::vector<const Hero*> out;
  const Roster& roster = creator_.roster();
  for (const auto& id : roster.team) {
    if (const auto* e = roster.find(id)) {
      out.push_back(id == creator_.hero().build.id ? &creator_.hero() : &e->hero);
      if (out.size() >= 4) break;
    }
  }
  if (out.empty()) out.push_back(&creator_.hero());
  return out;
}

void Home::drawStage(float dt, int fbW, int fbH) {
  const auto squad = activeHeroes();
  const Rulebook book{client_.combatData(), client_.looks().catalog()};
  float maxH = 1.8f;
  for (const Hero* h : squad) maxH = std::max(maxH, heroHeight(*h));
  const float H = std::clamp(maxH, 1.4f, 6.f);

  const float s = ui_.scale(), px = std::max(1.f, std::round(float(fbH) / 360));
  const float freeH = (ui_.height() - kBottom) * s / px;
  cam_.yaw = 0;
  cam_.pitch = .16f;
  const float span = squad.size() > 1 ? 1.8f : 1.35f;
  cam_.pixelsPerMetre = freeH / (span * H) * zoom_;
  // Shift the 3D squad cleanly into the open space to the right of the active menu panel.
  const float leftUsed = view_ == View::Splash ? (kSplashW + 18.f) : (kMenuW + 8.f);
  const float rightUsed = (view_ == View::BattleRoom && client_.battleMode == BattleMode::Sandbox) ? (kSandboxW + 8.f) : 0.f;
  const float aside = (rightUsed - leftUsed) * .5f * s / px / cam_.pixelsPerMetre;
  cam_.focus = Vec3{aside, kStageY + H * .48f, 0};
  r_.setFlash({});
  r_.begin(cam_, fbW, fbH, time_);

  const int count = int(squad.size());
  Color themeTorso = rgb(0x3a4c60), themeAccent = rgb(0xe8b848);
  for (int i = 0; i < count; i++) {
    const Hero& h = *squad[size_t(i)];
    ShowcaseSlot& slot = slots_[i];
    const std::string rig = rigOf(book, h);
    std::string key = rig;
    for (auto& kv : h.look.values) key += "\n" + kv.first + "=" + kv.second;
    for (auto g : h.build.gear) key += "\n" + std::to_string(g);
    if (key != slot.key) {
      slot.look = client_.looks().closeUp(r_, rig, wornLook(book, h));
      slot.key = key;
      slot.fresh = true;
    }
    if (i == 0) {
      themeTorso = slot.look.costume.torso;
      themeAccent = slot.look.costume.accent;
    }

    const float spread = std::max(.95f, H * .52f);
    const float ox = count == 1 ? 0.f : (float(i) - float(count - 1) * .5f) * spread;
    const float oz = -std::fabs(float(i) - float(count - 1) * .5f) * (.45f * spread);
    const float angle = yaw_ - ox * .12f;

    UnitDef def;
    Unit u;
    u.id = i + 1;
    u.def = &def;
    u.height = std::min(heroHeight(h), 6.f);
    u.scale = scaleFor(u.height);
    u.prevYaw = u.yaw = angle;
    u.pos = u.prevPos = {ox, kStageY, oz};
    u.alert = (i == 0 || i == 2) ? Alert::Fighting : Alert::Calm;

    const Pose want = targetPose(u, time_ + float(i) * .7f);
    if (slot.fresh) slot.pose = want;
    else blendPose(slot.pose, want, dt, u.scale.ratio);

    const Rig& g = *slot.look.rig;
    Mat4 bones[kBones];
    poseToMatrices(slot.pose, g.joints, g.body >= 0 ? g.align : nullptr, rootTransform(u, 1, g.baseHeight), bones);
    const std::string aura = h.look.str("aura");
    FigureLight light;
    if (!aura.empty() && aura != "none") light.glow = auraTint(aura);
    drawFigure(r_, slot.look, bones, light, time_, float(i + 1));
    if (!aura.empty() && aura != "none") drawAura(r_, aura, u.pos, u.height, u.radius(), cam_.right, cam_.up, time_, float(i + 1));
    if (slot.look.cape) {
      CapeMotion m;
      m.vel = {}; m.behind = yawDir(angle) * -1.f; m.feet = u.pos; m.scale = u.height / 1.8f;
      m.time = time_; m.dt = dt; m.seed = float(i + 1); m.fresh = slot.fresh;
      drawCape(r_, slot.look, bones, slot.cape, m);
    }
    slot.fresh = false;
  }

  // Studio floor tiles + comic-cover rays behind the squad.
  const float half = std::max(cam_.halfW * 1.4f, H * 2.2f), tile = half > 16 ? 2.f : 1.f;
  const int n = std::min(int(half / tile) + 2, 22);
  std::vector<Vertex3> v;
  const Color a = mix(themeTorso, rgb(0x3a444c), .86f), b = mix(themeTorso, rgb(0x2c353c), .88f);
  for (int z = -n; z < n; z++) for (int x = -n; x < n; x++) {
    const Color c = (x + z) & 1 ? a : b;
    const Vec3 p{float(x) * tile, kStageY, float(z) * tile};
    for (Vec3 o : {Vec3{0, 0, 0}, Vec3{tile, 0, 0}, Vec3{tile, 0, tile}, Vec3{0, 0, 0}, Vec3{tile, 0, tile}, Vec3{0, 0, tile}}) v.push_back({p + o, c});
  }
  const Vec3 mid{0, kStageY + H * .55f, -float(n) * tile * .95f};
  const float far = std::max(cam_.halfW, cam_.halfH) * 3 + H;
  for (int i = 0; i < 24; i++) {
    const float t0 = (float(i) + time_ * .09f) * kTau / 24, t1 = t0 + kTau / 24;
    v.push_back({mid, mix(themeAccent, rgb(0x46525c), .72f)});
    const Color c = mix(i & 1 ? themeTorso : themeAccent, rgb(0x263038), .76f);
    for (float t : {t0, t1}) v.push_back({mid + Vec3{std::cos(t), std::sin(t), 0} * far, c});
  }
  r_.solid(v.data(), int(v.size()));
  r_.end();
}

void Home::learnRows(Rows& rows) {
  rows.push_back({16, [this](Rect r) {
    ui_.text(r.x, r.y + 5, "Learn to play", ink::Gold);
    const float tw = 13 * 6 + 4;
    if (r.w > tw) ui_.rect({r.x + tw, r.y + 9, r.w - tw, .5f}, ink::Edge);
  }});
  rows.push_back({18, [this](Rect r) {
    struct Part { const char* id; const char* name; const char* tip; };
    static constexpr Part parts[] = {
        {"basics", "Basics", "New here? Camera, moving, fighting and helping each other up, in a few minutes."},
        {"powers", "Powers", "Powers, throwing cars, breaking walls and driving."},
        {"campaign", "Campaign", "A guide on the campaign map. Goes along with your campaign or starts a calm one."},
    };
    const float w = (r.w - 8) / 3;
    bool first = true;
    for (size_t i = 0; i < 3; i++) {
      const Rect b{r.x + float(i) * (w + 4), r.y + 1, w, 15};
      const bool done = client_.trained.count(parts[i].id) > 0, lit = !done && first;
      if (!done) first = false;
      if (ui_.hover(b)) ui_.tip(std::string(parts[i].tip) + (done ? " Done." : ""));
      if (ui_.button(b, parts[i].name, lit)) wantLesson = parts[i].id;
    }
  }});
}

void Home::drawSplash(float W, float H) {
  const bool inFight = client_.hasBattle() && !client_.game().inSkirmish();
  const float btnH = 22, gap = 6;
  const int count = (inFight ? 1 : 0) + 5;
  const float cardH = float(count) * btnH + float(count - 1) * gap + 68.f;
  const float cx = 18.f;
  const float cy = std::max(18.f, (H - kBottom - cardH) * .46f);
  const Rect card{cx, cy, kSplashW, cardH};
  ui_.panel(card);

  // Title header inside the splash card.
  const std::string title = "NEOHUMANS";
  ui_.text(card.x + (card.w - float(title.size()) * 12.f) * .5f, card.y + 12, title, ink::Gold, 2.f);
  ui_.textIn({card.x, card.y + 30, card.w, 10}, "v" NEO_VERSION, ink::Dim, 0);
  ui_.rect({card.x + 12, card.y + 44, card.w - 24, .5f}, ink::Edge);

  float y = card.y + 52;
  const float bx = card.x + 12, bw = card.w - 24;
  auto mainBtn = [&](const char* lbl, bool primary, const char* tip) {
    const Rect b{bx, y, bw, btnH};
    y += btnH + gap;
    if (tip && ui_.hover(b)) ui_.tip(tip);
    return ui_.button(b, lbl, primary);
  };

  if (inFight && mainBtn("Back to the Fight", true, "Return to your battle currently in progress.")) wantReturn = true;
  if (mainBtn("Campaign", !inFight, "Campaign (City, Region, World), Tutorials, Team, and Saves.")) {
    view_ = View::Campaign;
    leftScroll_ = 0;
  }
  if (mainBtn("Battle Room", false, "Rumble Room: Skirmish, Action waves, Iron Man survival, Race time trials, and Sandbox.")) {
    view_ = View::BattleRoom;
    leftScroll_ = rightScroll_ = 0;
  }
  if (mainBtn("Registry", false, "Create, customize, and manage all Heroes and Creatures.")) {
    view_ = View::Registry;
    leftScroll_ = 0;
  }
  if (mainBtn("Options", false, "Display, audio, mouse, controls, difficulty, formations, saves, and Speed Test (F10).")) wantOptions = true;
  if (mainBtn("Quit", false, "Exit Neohumans to desktop.")) wantQuit = true;
}

void Home::drawSubHeader(float W, const char* title) {
  ui_.rect({0, 0, W, 17}, ink::Back);
  const Rect back{4, 2, 48, 13};
  if (ui_.hover(back)) ui_.tip("Return to the main title screen (Esc).");
  if (ui_.button(back, "< Back")) { view_ = View::Splash; startOver_ = false; }
  ui_.text(60, 5, title, ink::Gold);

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
}

void Home::campaignRows(Rows& rows) {
  auto heading = [&](const std::string& s) {
    rows.push_back({16, [this, s](Rect r) {
      ui_.text(r.x, r.y + 5, s, ink::Gold);
      const float tw = float(s.size()) * 6 + 4;
      if (r.w > tw) ui_.rect({r.x + tw, r.y + 9, r.w - tw, .5f}, ink::Edge);
    }});
  };

  heading("Campaign");
  if (campaignNight > 0) {
    rows.push_back({24, [this](Rect r) {
      const Rect b{r.x, r.y + 1, r.w, 20};
      if (ui_.hover(b)) ui_.tip("Resume your current campaign on Night " + std::to_string(campaignNight) + ".");
      if (ui_.button(b, "Continue Campaign (Night " + std::to_string(campaignNight) + ")", true)) {
        std::string err;
        if (creator_.enlistTeam(err)) wantCampaign = true;
        else say(err, true);
      }
    }});
  }
  rows.push_back({24, [this](Rect r) {
    const Rect b{r.x, r.y + 1, r.w, 20};
    if (ui_.hover(b)) ui_.tip("Open the campaign setup wizard: pick scale (City, Region, World), preset, lead (Heroes or Army), and mood.");
    if (ui_.button(b, "New Campaign", campaignNight == 0)) {
      std::string err;
      if (creator_.enlistTeam(err)) wantNewCampaign = true;
      else say(err, true);
    }
  }});
  rows.push_back({22, [this](Rect r) {
    const Rect b{r.x, r.y + 1, r.w, 18};
    if (ui_.hover(b)) ui_.tip("Load, manage, rename, copy, or delete campaign saves.");
    if (ui_.button(b, "Load Save")) wantSaves = true;
  }});
  rows.push_back({20, [this](Rect r) {
    const Rect b{r.x, r.y + 1, r.w, 16};
    if (ui_.hover(b)) ui_.tip("Organize your campaign squad, inspect careers, levels, perks, injuries, and bonds.");
    if (ui_.button(b, "Organize Team")) wantTeam = true;
  }});
  rows.push_back({20, [this](Rect r) {
    const Rect b{r.x, r.y + 1, r.w, 16};
    if (ui_.hover(b)) ui_.tip("Return to the main title screen (Esc).");
    if (ui_.button(b, "Back")) { view_ = View::Splash; startOver_ = false; }
  }});

  learnRows(rows);
}

void Home::registryRows(Rows& rows) {
  auto heading = [&](const std::string& s) {
    rows.push_back({16, [this, s](Rect r) {
      ui_.text(r.x, r.y + 5, s, ink::Gold);
      const float tw = float(s.size()) * 6 + 4;
      if (r.w > tw) ui_.rect({r.x + tw, r.y + 9, r.w - tw, .5f}, ink::Edge);
    }});
  };

  int ownHeroes = 0, starterHeroes = 0;
  for (const auto& e : creator_.roster().entries()) {
    if (e.starter) starterHeroes++; else ownHeroes++;
  }
  heading("Heroes");
  rows.push_back({12, [this, ownHeroes, starterHeroes](Rect r) {
    ui_.textIn(r, std::to_string(ownHeroes) + " custom  |  " + std::to_string(starterHeroes) + " ready-made", ink::Dim);
  }});
  rows.push_back({24, [this](Rect r) {
    const Rect b{r.x, r.y + 1, r.w, 20};
    if (ui_.hover(b)) ui_.tip("Create, edit, customize costumes, powers, traversal styles, and pick your active squad.");
    if (ui_.button(b, "Hero Studio", true)) wantHeroes = true;
  }});

  const int beastCount = int(client_.bestiary().all().size());
  heading("Creatures");
  rows.push_back({12, [this, beastCount](Rect r) {
    ui_.textIn(r, std::to_string(beastCount) + " creatures in bestiary", ink::Dim);
  }});
  rows.push_back({24, [this](Rect r) {
    const Rect b{r.x, r.y + 1, r.w, 20};
    if (ui_.hover(b)) ui_.tip("Sculpt, mutate, and test custom monsters and kaiju.");
    if (ui_.button(b, "Creature Lair")) wantLair = true;
  }});
}

void Home::battleRoomRows(Rows& rows) {
  auto heading = [&](const std::string& s) {
    rows.push_back({16, [this, s](Rect r) {
      ui_.text(r.x, r.y + 5, s, ink::Gold);
      const float tw = float(s.size()) * 6 + 4;
      if (r.w > tw) ui_.rect({r.x + tw, r.y + 9, r.w - tw, .5f}, ink::Edge);
    }});
  };

  heading("Battle Mode");
  struct ModeOpt { BattleMode mode; const char* name; const char* desc; };
  static constexpr ModeOpt modes[] = {
      {BattleMode::Skirmish, "Skirmish", "Staged scenario on the selected map (bank job, bay fleet, or wilds ambush)."},
      {BattleMode::Action,   "Action",   "Escalating enemy waves. Full HP & Energy restore after every cleared wave."},
      {BattleMode::IronMan,  "Iron Man", "Hardcore escalating waves. NO HP or Energy recovery between waves."},
      {BattleMode::Race,     "Race",     "Time trial: capture 5 guarded checkpoints across the map for Gold/Silver/Bronze."},
      {BattleMode::Sandbox,  "Sandbox",  "Custom battle & free roam: pick exact enemy spawns & map seed on the right."},
  };
  // Row 1: Skirmish, Action, Iron Man
  rows.push_back({17, [this](Rect r) {
    const float w = (r.w - 8) / 3;
    for (int i = 0; i < 3; i++) {
      const Rect b{r.x + float(i) * (w + 4), r.y + 1, w, 14};
      if (ui_.hover(b)) ui_.tip(modes[i].desc);
      if (ui_.button(b, modes[i].name, client_.battleMode == modes[i].mode)) {
        client_.battleMode = modes[i].mode;
        client_.customBattle = (client_.battleMode == BattleMode::Sandbox);
      }
    }
  }});
  // Row 2: Race, Sandbox
  rows.push_back({17, [this](Rect r) {
    const float w = (r.w - 4) / 2;
    for (int i = 3; i < 5; i++) {
      const Rect b{r.x + float(i - 3) * (w + 4), r.y + 1, w, 14};
      if (ui_.hover(b)) ui_.tip(modes[i].desc);
      if (ui_.button(b, modes[i].name, client_.battleMode == modes[i].mode)) {
        client_.battleMode = modes[i].mode;
        client_.customBattle = (client_.battleMode == BattleMode::Sandbox);
      }
    }
  }});
  // Brief 1-line rules hint for the active mode.
  const char* activeDesc = modes[0].desc;
  for (const auto& m : modes) if (m.mode == client_.battleMode) activeDesc = m.desc;
  rows.push_back({24, [this, activeDesc](Rect r) {
    ui_.paragraph(r, activeDesc, ink::Dim);
  }});

  if (client_.battleMode == BattleMode::Action || client_.battleMode == BattleMode::IronMan || client_.battleMode == BattleMode::Race) {
    heading("Enemy Force");
    static constexpr const char* themes[] = {"Mixed", "Syndicate", "Mecha", "Bosses", "Creatures"};
    rows.push_back({17, [this](Rect r) {
      const float w = (r.w - 8) / 3;
      for (int i = 0; i < 3; i++) {
        const Rect b{r.x + float(i) * (w + 4), r.y + 1, w, 14};
        if (ui_.button(b, themes[i], client_.battleTheme == i)) client_.battleTheme = i;
      }
    }});
    rows.push_back({17, [this](Rect r) {
      const float w = (r.w - 4) / 2;
      for (int i = 3; i < 5; i++) {
        const Rect b{r.x + float(i - 3) * (w + 4), r.y + 1, w, 14};
        if (ui_.button(b, themes[i], client_.battleTheme == i)) client_.battleTheme = i;
      }
    }});
  }

  heading("Map & Environment");
  struct Place { const char* name; bool bay; Biome biome; const char* tip; };
  static constexpr Place places[] = {
      {"City", false, Biome::City, "Downtown city blocks."}, {"Bay", true, Biome::City, "Harbour, gunboats, and bay waters."},
      {"Forest", false, Biome::Forest, "Wooded hills and clearings."}, {"Desert", false, Biome::Desert, "Open dunes and mesas."},
      {"Peaks", false, Biome::Mountains, "High mountain snow."}, {"Coast", false, Biome::Coast, "Rocky shore by the sea."}};
  for (size_t i = 0; i < std::size(places); i += 3) rows.push_back({17, [this, i](Rect r) {
    const float w = (r.w - 8) / 3;
    for (size_t k = i; k < i + 3; k++) {
      const Place& p = places[k];
      const Rect b{r.x + float(k - i) * (w + 4), r.y + 1, w, 14};
      if (ui_.hover(b)) ui_.tip(p.tip);
      if (ui_.button(b, p.name, client_.harbour == p.bay && client_.map.biome == p.biome)) { client_.harbour = p.bay; client_.map.biome = p.biome; }
    }
  }});
  rows.push_back({17, [this](Rect r) {
    const bool wild = client_.map.biome != Biome::City;
    if (ui_.button({r.x, r.y + 1, r.w, 14}, "City street along the edge", wild && client_.map.cityEdge, wild)) client_.map.cityEdge = !client_.map.cityEdge;
  }});

  heading("Setting & Team");
  auto pairRow = [&](const char* label, const char* tip, auto draw) {
    rows.push_back({17, [this, label, tip, draw](Rect r) {
      if (tip && ui_.hover({r.x, r.y, 44, r.h})) ui_.tip(tip);
      ui_.textIn({r.x, r.y + 3, 42, 11}, label, ink::Dim);
      const float x0 = r.x + 44, w = (r.w - 48) * .5f;
      draw(Rect{x0, r.y + 1, w, 14}, Rect{x0 + w + 4, r.y + 1, w, 14});
    }});
  };
  pairRow("Foes", "Who lives there: human city, or a non-human habitat.", [this](Rect a, Rect b) {
    const Habitats& all = client_.unitDefs().habitats;
    const auto now = all.find(client_.map.habitat);
    const bool other = now != all.end(), can = !client_.harbour;
    if (ui_.hover(a)) ui_.tip(!can ? "The bay battle is always in the human city." : other ? "Home of " + now->second.people + ". " + now->second.text : "Click to cycle habitats.");
    if (ui_.button(a, other ? now->second.name : std::string("Human"), other && can, can)) { const auto next = other ? std::next(now) : all.begin(); client_.map.habitat = next == all.end() ? "" : next->first; }
    if (ui_.hover(b)) ui_.tip("Built by them, or a human place they have taken over.");
    if (ui_.button(b, client_.map.home ? "Built" : "Taken over", false, other && can)) client_.map.home = !client_.map.home;
  });
  pairRow("Team", "Your own heroes, or six ready-made movers.", [this](Rect a, Rect b) {
    if (ui_.hover(a)) ui_.tip("Fight with the heroes ticked in your Hero Studio roster.");
    if (ui_.hover(b)) ui_.tip("Six ready heroes showcasing every traversal style.");
    if (ui_.button(a, "My Team", !travelTeam_)) travelTeam_ = false;
    if (ui_.button(b, "Movement Six", travelTeam_)) travelTeam_ = true;
  });

  heading("Active Squad");
  const auto squad = activeHeroes();
  for (const Hero* h : squad) {
    const std::string nm = h->build.name.empty() ? "Unnamed" : h->build.name;
    const std::string alias = h->build.alias;
    const Color cA = h->look.color("torso", rgb(0x808080)), cB = h->look.color("accent", rgb(0xf0c040));
    rows.push_back({14, [this, nm, alias, cA, cB](Rect r) {
      ui_.rect({r.x + 2, r.y + 2, 5, 10}, cA);
      ui_.rect({r.x + 7, r.y + 2, 3, 10}, cB);
      ui_.textIn({r.x + 14, r.y + 2, r.w - 16, 10}, alias.empty() ? nm : nm + " (" + alias + ")", ink::Text);
    }});
  }
  rows.push_back({17, [this](Rect r) {
    const float w = (r.w - 4) / 2;
    const Rect a{r.x, r.y + 1, w, 14}, b{r.x + w + 4, r.y + 1, w, 14};
    if (ui_.hover(a)) ui_.tip("Organize your Battle Room squad and inspect careers.");
    if (ui_.button(a, "Organize Team")) wantTeam = true;
    if (ui_.hover(b)) ui_.tip("Pick or edit heroes in Hero Studio.");
    if (ui_.button(b, "Edit Squad")) wantHeroes = true;
  }});
}

void Home::customSandboxRows(Rows& rows) {
  auto heading = [&](const std::string& s) {
    rows.push_back({16, [this, s](Rect r) {
      ui_.text(r.x, r.y + 5, s, ink::Gold);
      const float tw = float(s.size()) * 6 + 4;
      if (r.w > tw) ui_.rect({r.x + tw, r.y + 9, r.w - tw, .5f}, ink::Edge);
    }});
  };

  heading("Custom Sandbox");
  rows.push_back({16, [this](Rect r) {
    const float nw = 34;
    const Rect step{r.x, r.y + 1, r.w - nw - 3, 13}, rnd{r.x + r.w - nw, r.y + 1, nw, 13};
    const int hit = ui_.stepper(step, "Map seed", std::to_string(client_.customSeed), client_.customSeed > 1, client_.customSeed < 9999);
    if (hit) client_.customSeed = uint32_t(int(client_.customSeed) + hit);
    if (ui_.hover(rnd)) ui_.tip("Pick a random map seed.");
    if (ui_.button(rnd, "New")) client_.customSeed = uint32_t((++dice_ * 2654435761u) % 9998u + 1u);
  }});
  int total = 0;
  for (const auto& s : client_.customSpawns) total += s.count;
  rows.push_back({16, [this, total](Rect r) {
    const float w = (r.w - 4) / 2;
    if (ui_.button({r.x, r.y + 1, w, 13}, "Clear (" + std::to_string(total) + ")", false, total > 0)) client_.customSpawns.clear();
    if (ui_.button({r.x + w + 4, r.y + 1, w, 13}, "Quick squad")) {
      client_.customSpawns.clear();
      client_.setCustomSpawn("thug", 4); client_.setCustomSpawn("gunner", 3); client_.setCustomSpawn("enforcer", 1);
    }
  }});
  auto groupHead = [&](const char* title) {
    rows.push_back({13, [this, title](Rect q) { ui_.text(q.x, q.y + 3, title, ink::Gold); }});
  };
  auto unitRow = [&](const std::string& id) {
    const UnitDef* d = client_.unitDefs().find(id);
    if (!d) return;
    const std::string label = d->name.empty() ? id : d->name;
    const std::string role = d->role;
    rows.push_back({14, [this, id, label, role](Rect q) {
      const int n = client_.customSpawnCount(id);
      if (n > 0) ui_.rect(q, rgb(0x283228));
      if (!role.empty() && ui_.hover({q.x, q.y, q.w - 50, q.h})) ui_.tip(role);
      const int hit = ui_.stepper(q, label, std::to_string(n), n > 0, n < 50);
      if (hit) client_.setCustomSpawn(id, std::clamp(n + hit, 0, 50));
    }});
  };
  groupHead("Syndicate");
  for (const char* id : {"thug", "gunner", "rocketeer", "grenadier", "hornet", "enforcer", "clockwork_man"}) unitRow(id);
  groupHead("Vehicles & mecha");
  for (const char* id : {"gun_truck", "bullion_van", "tank", "helicopter", "strider"}) unitRow(id);
  groupHead("Bosses");
  for (const char* id : {"scrapjack", "old_brine", "nobody_home", "iron_commuter", "foreclosure", "overtime"}) unitRow(id);
  groupHead("Water");
  for (const char* id : {"gunboat", "brass_pike", "mother_eel"}) unitRow(id);
  bool anyBeast = false;
  for (const auto& [id, d] : client_.unitDefs().units) {
    if (id.rfind("beast:", 0) == 0) {
      if (!anyBeast) { groupHead("Creatures"); anyBeast = true; }
      unitRow(id);
    }
  }
}

void Home::frame(float dt, int fbW, int fbH) {
  dt = std::min(dt, .1f);
  time_ += dt;
  messageAge_ += dt;
  ui_.begin(fbW, fbH, dt);
  drawStage(dt, fbW, fbH);

  for (auto& e : ui_.keys) {
    if (e.key == Key::F11) wantFullscreen = true;
    else if (e.key == client_.controls.key[int(Action::Options)]) wantOptions = true;
    else if (e.key == Key::Escape && view_ != View::Splash) { view_ = View::Splash; startOver_ = false; }
  }

  const float W = ui_.width(), H = ui_.height();
  Rect dragZone{0, 0, W, H - kBottom};

  if (view_ == View::Splash) {
    drawSplash(W, H);
    dragZone = {kSplashW + 22.f, 0, W - kSplashW - 22.f, H - kBottom};
  } else if (view_ == View::Campaign) {
    drawSubHeader(W, "CAMPAIGN");
    const Rect left{4, kTop, kMenuW, H - kTop - kBottom - 2};
    ui_.panel(left);
    Rows rows;
    campaignRows(rows);
    ui_.column({left.x + 6, left.y + 5, left.w - 10, left.h - 10}, leftScroll_, rows);
    dragZone = {left.x + left.w, kTop, W - left.x - left.w, left.h};
  } else if (view_ == View::Registry) {
    drawSubHeader(W, "REGISTRY");
    const Rect left{4, kTop, kMenuW, H - kTop - kBottom - 2};
    ui_.panel(left);
    Rows rows;
    registryRows(rows);
    ui_.column({left.x + 6, left.y + 5, left.w - 10, left.h - 10}, leftScroll_, rows);
    dragZone = {left.x + left.w, kTop, W - left.x - left.w, left.h};
  } else {
    drawSubHeader(W, "BATTLE ROOM");
    const Rect left{4, kTop, kMenuW, H - kTop - kBottom - 2};
    ui_.panel(left);
    const float ctaH = 26;
    Rows rows;
    battleRoomRows(rows);
    ui_.column({left.x + 6, left.y + 5, left.w - 10, left.h - ctaH - 12}, leftScroll_, rows);
    const Rect go{left.x + 6, left.y + left.h - ctaH - 4, left.w - 12, ctaH};
    const char* cta = client_.battleMode == BattleMode::Action ? "START ACTION"
        : client_.battleMode == BattleMode::IronMan ? "START IRON MAN"
        : client_.battleMode == BattleMode::Race ? "START RACE"
        : client_.battleMode == BattleMode::Sandbox ? "START SANDBOX"
        : "START SKIRMISH";
    if (ui_.hover(go)) ui_.tip("Enter the Battle Room with the selected mode, map, and squad.");
    if (ui_.button(go, cta, true)) {
      std::string err;
      creator_.setTravelTeam(travelTeam_);
      if (creator_.enlistTeam(err)) {
        client_.story.on = false;
        client_.customBattle = (client_.battleMode == BattleMode::Sandbox);
        wantBattle = true;
      } else {
        say(err, true);
      }
    }
    if (client_.battleMode == BattleMode::Sandbox) {
      const Rect right{W - kSandboxW - 4, kTop, kSandboxW, H - kTop - kBottom - 2};
      ui_.panel(right);
      Rows srows;
      customSandboxRows(srows);
      ui_.column({right.x + 6, right.y + 5, right.w - 10, right.h - 10}, rightScroll_, srows);
      dragZone = {left.x + left.w, kTop, right.x - left.x - left.w, left.h};
    } else {
      dragZone = {left.x + left.w, kTop, W - left.x - left.w, left.h};
    }
  }

  // Bottom status bar.
  const Rect bot{0, H - kBottom, W, kBottom};
  ui_.rect(bot, ink::Back);
  if (messageAge_ < 4 && !message_.empty()) ui_.textIn({8, bot.y + 4, W - 16, 12}, message_, messageBad_ ? ink::Bad : ink::Good);
  else ui_.textIn({8, bot.y + 4, W - 16, 12}, view_ == View::Splash ? "Drag the stage to rotate your squad, scroll to zoom. Press F10 for Options." : "Esc to return to main menu. Drag the stage to rotate your squad.", ink::Dim);

  // Drag/zoom on the open 3D showcase area.
  Vec2 moved;
  float wheel;
  bool pressed;
  ui_.dragArea(dragZone, moved, wheel, pressed);
  yaw_ = wrapAngle(yaw_ + moved.x * .02f);
  if (wheel != 0) zoom_ = std::clamp(zoom_ * std::pow(1.12f, std::clamp(wheel, -4.f, 4.f)), .5f, 2.5f);

  ui_.end();
  r_.flushUi();
}

}  // namespace neo
