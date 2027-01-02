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
constexpr float kTop = 20, kBottom = 20, kLeft = 212, kRight = 214;
}  // namespace

Home::Home(Renderer& r, Client& client, Creator& creator) : r_(r), client_(client), creator_(creator), ui_(r) {
  dice_ = uint32_t(std::chrono::steady_clock::now().time_since_epoch().count());
}

void Home::open() {
  startOver_ = false;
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
  const float freeH = (ui_.height() - kTop - kBottom) * s / px;
  cam_.yaw = 0;
  cam_.pitch = .16f;
  const float span = squad.size() > 1 ? 1.85f : 1.35f;
  cam_.pixelsPerMetre = freeH / (span * H) * zoom_;
  const float aside = (kRight - kLeft) * .5f * s / px / cam_.pixelsPerMetre;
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

    // Heroic V-formation across the stage.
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

void Home::startStory(bool goOn) {
  std::string error;
  if (!creator_.enlistTeam(error)) { say(error, true); return; }
  startOver_ = false;
  client_.story = {true, 0, 0, Client::nextStory(std::random_device{}())};
  if (goOn) client_.story = {true, client_.saved.chapter, client_.saved.time, client_.saved.seed, client_.saved.clean};
  else client_.saved.chapter = -1;
  wantBattle = true;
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

void Home::leftRows(Rows& rows) {
  auto heading = [&](const std::string& s) {
    rows.push_back({16, [this, s](Rect r) {
      ui_.text(r.x, r.y + 5, s, ink::Gold);
      const float tw = float(s.size()) * 6 + 4;
      if (r.w > tw) ui_.rect({r.x + tw, r.y + 9, r.w - tw, .5f}, ink::Edge);
    }});
  };

  const bool learned = client_.trained.count("basics") && client_.trained.count("powers") && client_.trained.count("campaign");
  if (!learned) learnRows(rows);

  if (client_.hasBattle() && !client_.game().inSkirmish()) {
    rows.push_back({20, [this](Rect r) {
      if (ui_.button({r.x, r.y + 1, r.w, 16}, "Back to the fight", true)) wantReturn = true;
    }});
  }

  heading("Campaign");
  rows.push_back({22, [this](Rect r) {
    const Rect b{r.x, r.y + 1, r.w, 18};
    if (ui_.hover(b)) ui_.tip("City, Region, or World: build your headquarters, lead heroes or armies, and take down the villain ladder.");
    if (ui_.button(b, campaignNight ? "Continue Campaign: Night " + std::to_string(campaignNight) : "New Campaign", true)) {
      std::string err;
      if (creator_.enlistTeam(err)) wantCampaign = true;
      else say(err, true);
    }
  }});

  const auto& chapters = client_.unitDefs().story;
  const int at = client_.saved.chapter;
  heading(at >= 0 ? "Story: " + client_.unitDefs().storyName : "Comic Story");
  if (at >= 0 && at < int(chapters.size())) {
    rows.push_back({19, [this, at](Rect r) {
      const Rect b{r.x, r.y + 1, r.w, 16};
      if (ui_.hover(b)) ui_.tip("Continue from the start of this comic issue with your active squad.");
      if (ui_.button(b, "Continue: #" + std::to_string(at + 1) + " " + client_.unitDefs().story[size_t(at)].title)) startStory(true);
    }});
  }
  rows.push_back({18, [this, at](Rect r) {
    const float w = (r.w - 4) / 2;
    const Rect b{r.x, r.y + 1, w, 15}, s{r.x + w + 4, r.y + 1, w, 15};
    if (ui_.hover(b)) ui_.tip("An 8-issue procedural comic story with fresh villains and plot every run.");
    if (ui_.button(b, startOver_ ? "Sure? Replace" : "New Story")) { if (at > 0 && !startOver_) startOver_ = true; else startStory(false); }
    if (ui_.hover(s)) ui_.tip("Manage multiple save slots: save, load, rename, copy, or delete.");
    if (ui_.button(s, "Manage Saves")) wantSaves = true;
  }});

  heading("Studios & Tools");
  rows.push_back({18, [this](Rect r) {
    const float w = (r.w - 4) / 2;
    const Rect a{r.x, r.y + 1, w, 15}, b{r.x + w + 4, r.y + 1, w, 15};
    if (ui_.hover(a)) ui_.tip("Create, customize, and pick heroes for your squad.");
    if (ui_.button(a, "Hero Studio")) wantHeroes = true;
    if (ui_.hover(b)) ui_.tip("View hero levels, perks, injuries, bonds, and reputation.");
    if (ui_.button(b, "Team & Careers")) wantTeam = true;
  }});
  rows.push_back({18, [this](Rect r) {
    const float w = (r.w - 4) / 2;
    const Rect a{r.x, r.y + 1, w, 15}, b{r.x + w + 4, r.y + 1, w, 15};
    if (ui_.hover(a)) ui_.tip("Sculpt and fight custom monsters and kaiju.");
    if (ui_.button(a, "Creature Lair")) wantLair = true;
    if (ui_.hover(b)) ui_.tip("Display, audio, controls, difficulty, formation radii, and Speed Test (F10).");
    if (ui_.button(b, "Options")) wantOptions = true;
  }});

  if (learned) learnRows(rows);

  rows.push_back({8, nullptr});
  rows.push_back({18, [this](Rect r) {
    if (ui_.button({r.x, r.y + 1, r.w, 15}, "Quit to Desktop")) wantQuit = true;
  }});
}

void Home::rightRows(Rows& rows) {
  auto heading = [&](const std::string& s) {
    rows.push_back({16, [this, s](Rect r) {
      ui_.text(r.x, r.y + 5, s, ink::Gold);
      const float tw = float(s.size()) * 6 + 4;
      if (r.w > tw) ui_.rect({r.x + tw, r.y + 9, r.w - tw, .5f}, ink::Edge);
    }});
  };

  heading("Quick Battle");
  struct Place { const char* name; bool bay; Biome biome; const char* tip; };
  static constexpr Place places[] = {
      {"City", false, Biome::City, "A bank job downtown."}, {"Bay", true, Biome::City, "Gunboats, a submarine, and what they woke up."},
      {"Forest", false, Biome::Forest, "A camp in the woods."}, {"Desert", false, Biome::Desert, "A camp among the dunes."},
      {"Peaks", false, Biome::Mountains, "A camp high in the snow."}, {"Coast", false, Biome::Coast, "A camp by the sea."}};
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
  rows.push_back({17, [this](Rect r) {
    const Habitats& all = client_.unitDefs().habitats;
    const auto now = all.find(client_.map.habitat);
    const bool other = now != all.end(), can = !client_.harbour;
    const float w = (r.w - 4) * .5f;
    const Rect who{r.x, r.y + 1, w, 14}, how{r.x + w + 4, r.y + 1, w, 14};
    if (ui_.hover(who)) ui_.tip(!can ? "The bay battle is always in the human city." : other ? "Home of " + now->second.people + ". " + now->second.text : "Who lives there. Click to cycle.");
    if (ui_.button(who, other ? now->second.name : std::string("Human"), other && can, can)) { const auto next = other ? std::next(now) : all.begin(); client_.map.habitat = next == all.end() ? "" : next->first; }
    if (ui_.hover(how)) ui_.tip("Built by them, or a human place they have taken over.");
    if (ui_.button(how, client_.map.home ? "Built by them" : "Taken over", false, other && can)) client_.map.home = !client_.map.home;
  }});

  rows.push_back({17, [this](Rect r) {
    const float w = (r.w - 4) / 2;
    const Rect stg{r.x, r.y + 1, w, 14}, cst{r.x + w + 4, r.y + 1, w, 14};
    if (ui_.hover(stg)) ui_.tip("The default staged mission (bank job, bay fleet, or wilds ambush).");
    if (ui_.hover(cst)) ui_.tip("Sandbox test mode: pick your own map seed and enemy spawns below.");
    if (ui_.button(stg, "Staged", !client_.customBattle)) client_.customBattle = false;
    if (ui_.button(cst, "Custom Test", client_.customBattle)) client_.customBattle = true;
  }});

  rows.push_back({17, [this](Rect r) {
    const float w = (r.w - 4) / 2;
    const Rect mine{r.x, r.y + 1, w, 14}, show{r.x + w + 4, r.y + 1, w, 14};
    if (ui_.hover(mine)) ui_.tip("Fight with the heroes ticked in your Hero Studio roster.");
    if (ui_.hover(show)) ui_.tip("Six ready heroes showcasing every traversal style.");
    if (ui_.button(mine, "My Team", !travelTeam_)) travelTeam_ = false;
    if (ui_.button(show, "Movement Six", travelTeam_)) travelTeam_ = true;
  }});

  // Active squad summary.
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
  rows.push_back({16, [this](Rect r) {
    if (ui_.button({r.x, r.y + 1, r.w, 13}, "Edit Squad in Hero Studio")) wantHeroes = true;
  }});

  // Inline custom sandbox spawn picker when Custom Test is active.
  if (client_.customBattle) {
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
  }

  const float W = ui_.width(), H = ui_.height();

  // Unified top navigation bar.
  ui_.rect({0, 0, W, 17}, ink::Back);
  float x = 4;
  auto navBtn = [&](const char* name, float w, bool on, const char* tip) {
    const Rect b{x, 2, w, 13};
    x += w + 3;
    if (tip && ui_.hover(b)) ui_.tip(tip);
    return ui_.button(b, name, on);
  };
  navBtn("Play", 36, true, "Main menu: Campaign, Story, Tutorials, and Quick Battle");
  if (navBtn("Hero Studio", 72, false, "Create, customize, and select heroes for your squad")) wantHeroes = true;
  if (navBtn("Team", 38, false, "Hero levels, perks, injuries, friendships, and city standing")) wantTeam = true;
  if (navBtn("Creatures", 62, false, "Creature Lair: sculpt and fight custom monsters and kaiju")) wantLair = true;

  float rx = W - 4;
  auto rightNav = [&](const char* name, float w, const char* tip) {
    rx -= w;
    const Rect b{rx, 2, w, 13};
    rx -= 3;
    if (tip && ui_.hover(b)) ui_.tip(tip);
    return ui_.button(b, name, false);
  };
  if (rightNav("Options", 52, "Display, audio, controls, difficulty, formations, and Speed Test (F10)")) wantOptions = true;
  if (rightNav("Saves", 42, "Manage multiple save slots: save, load, rename, copy, or delete")) wantSaves = true;

  // Title banner over the center stage.
  const float stageL = kLeft + 4, stageR = W - kRight - 4, stageW = stageR - stageL;
  if (stageW > 90) {
    const std::string title = "NEOHUMANS";
    const float tw = float(title.size()) * 12.f;
    ui_.text(stageL + (stageW - tw) * .5f, kTop + 4, title, ink::Gold, 2.f);
    ui_.textIn({stageL, kTop + 22, stageW, 11}, "v" NEO_VERSION, ink::Dim, 0);
  }

  // Left panel: Modes & Progression.
  const Rect left{4, kTop, kLeft - 4, H - kTop - kBottom - 2};
  ui_.panel(left);
  Rows lrows;
  leftRows(lrows);
  ui_.column({left.x + 6, left.y + 5, left.w - 10, left.h - 10}, leftScroll_, lrows);

  // Right panel: Quick Battle & Custom Sandbox + pinned START BATTLE button.
  const Rect right{W - kRight, kTop, kRight - 4, H - kTop - kBottom - 2};
  ui_.panel(right);
  const float ctaH = 26;
  Rows rrows;
  rightRows(rrows);
  ui_.column({right.x + 6, right.y + 5, right.w - 10, right.h - ctaH - 12}, rightScroll_, rrows);
  const Rect go{right.x + 6, right.y + right.h - ctaH - 4, right.w - 12, ctaH};
  if (ui_.hover(go)) ui_.tip(client_.customBattle ? "Launch your custom sandbox battle with the map and spawns above." : "Launch a quick battle with the selected map and squad.");
  if (ui_.button(go, client_.customBattle ? "START CUSTOM BATTLE" : "START BATTLE", true)) {
    std::string err;
    creator_.setTravelTeam(travelTeam_);
    if (creator_.enlistTeam(err)) {
      client_.story.on = false;
      wantBattle = true;
    } else {
      say(err, true);
    }
  }

  // Bottom status bar.
  const Rect bot{0, H - kBottom, W, kBottom};
  ui_.rect(bot, ink::Back);
  if (messageAge_ < 4 && !message_.empty()) ui_.textIn({8, bot.y + 4, W - 16, 12}, message_, messageBad_ ? ink::Bad : ink::Good);
  else ui_.textIn({8, bot.y + 4, W - 16, 12}, "Drag the center stage to rotate your squad, scroll to zoom. Press F10 for Options.", ink::Dim);

  // Drag/zoom on the center 3D showcase.
  Vec2 moved;
  float wheel;
  bool pressed;
  ui_.dragArea({left.x + left.w, kTop, right.x - left.x - left.w, left.h}, moved, wheel, pressed);
  yaw_ = wrapAngle(yaw_ + moved.x * .02f);
  if (wheel != 0) zoom_ = std::clamp(zoom_ * std::pow(1.12f, std::clamp(wheel, -4.f, 4.f)), .5f, 2.5f);

  ui_.end();
  r_.flushUi();
}

}  // namespace neo
