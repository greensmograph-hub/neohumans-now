#include "creator/home.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <random>
#include <set>
#include "client/animation.h"

namespace neo {
namespace {
constexpr float kStageY = 400;
constexpr float kTop = 20, kBottom = 20;
constexpr float kSplashW = 196, kMenuW = 244, kSandboxW = 228;

using NhDb = nh::combat::Database;
using NhElem = nh::combat::Element;
using NhStat = nh::combat::Stat;
using NhFlag = nh::combat::Flag;
using NhOp = nh::combat::Op;
using NhDefId = nh::combat::DefId;

struct SideProfile {
  int count = 0;
  float totalValue = 0;
  float totalHp = 0;
  float armorSum = 0;
  float offenseSum = 0;
  float mobilitySum = 0;
  float maxRange = 0;
  float willSum = 0;
  int ranged = 0, flyers = 0, healers = 0, cleansers = 0, antiArmour = 0, control = 0;
  int dealsElem[int(NhElem::Count)]{};
  float resistSum[int(NhElem::Count)]{};
  std::map<std::string, int> inflicts;
  std::set<NhDefId> statusIds, fieldIds;
  int flagCounts[4]{};  // 0: Machine/Construct, 1: Mindless, 2: Fearless, 3: Undead

  void scanEffect(const NhDb& db, const nh::combat::Effect& e) {
    if (e.op == NhOp::Damage || e.op == NhOp::Drain) {
      if (int(e.element) < int(NhElem::Count)) dealsElem[int(e.element)]++;
      if (e.armour == nh::combat::Armour::Ignore || e.armour == nh::combat::Armour::Half || e.pen > 0) antiArmour++;
    } else if (e.op == NhOp::ApplyStatus && e.ref != nh::combat::kNone && e.ref < db.statuses.size()) {
      const auto& st = db.statuses[e.ref];
      if (!st.boon && !st.name.empty()) {
        inflicts[st.name]++;
        statusIds.insert(e.ref);
        control++;
      }
    } else if (e.op == NhOp::MakeField && e.ref != nh::combat::kNone && e.ref < db.fields.size()) {
      fieldIds.insert(e.ref);
      for (const auto& fe : db.fields[e.ref].effects) scanEffect(db, fe);
    } else if (e.op == NhOp::Heal || e.op == NhOp::Repair || e.op == NhOp::Revive) {
      healers++;
    } else if (e.op == NhOp::Cleanse) {
      cleansers++;
    } else if (e.op == NhOp::Knock || e.op == NhOp::Launch || e.op == NhOp::Pull || e.op == NhOp::Throw) {
      inflicts["Knockback"]++;
      control++;
    } else if (e.op == NhOp::Fear || e.op == NhOp::Frighten) {
      inflicts["Fear"]++;
      control++;
    }
  }

  void addFlags(nh::combat::Flags f) {
    if (f & (nh::combat::bit(NhFlag::Machine) | nh::combat::bit(NhFlag::Construct) | nh::combat::bit(NhFlag::Vehicle))) flagCounts[0]++;
    if (f & nh::combat::bit(NhFlag::Mindless)) flagCounts[1]++;
    if (f & nh::combat::bit(NhFlag::Fearless)) flagCounts[2]++;
    if (f & nh::combat::bit(NhFlag::Undead)) flagCounts[3]++;
  }

  void addUnitDef(const NhDb& db, const nh::combat::UnitDef& u, int copies = 1) {
    for (int c = 0; c < copies; c++) {
      count++;
      totalValue += float(std::max(1, u.value));
      const float hpBase = float(std::max(10, u.stats[NhStat::Hp]));
      const float hpMult = 1.f + float(u.stats[NhStat::HpPct]) * 0.01f;
      totalHp += std::max(10.f, hpBase * hpMult);
      armorSum += float(u.stats[NhStat::Armor] + u.stats[NhStat::Hide] + u.stats[NhStat::Invuln] * 2 + u.stats[NhStat::Ward] + u.stats[NhStat::Soak]);
      const float atk = float(u.stats[NhStat::Might] + u.stats[NhStat::Fight] + u.stats[NhStat::Aim] + u.stats[NhStat::PowerDamage] * 2 + u.stats[NhStat::GunDamage] * 2) * 0.25f + float(u.punch);
      offenseSum += std::max(5.f, atk);
      const bool flies = (u.baked & (nh::combat::bit(NhFlag::Flyer) | nh::combat::bit(NhFlag::Hover))) != 0;
      if (flies) flyers++;
      const float spd = std::max(float(u.stats[NhStat::Speed]), flies ? float(u.stats[NhStat::FlySpeed]) : 0.f);
      mobilitySum += std::max(4.f, spd);
      if (u.ranged || u.bestRange > 4.f) { ranged++; maxRange = std::max(maxRange, u.bestRange > 0 ? u.bestRange : 18.f); }
      if (u.antiArmour) antiArmour++;
      willSum += float(u.stats[NhStat::Will] + u.stats[NhStat::Resolve] + u.stats[NhStat::StatusResist] / 5);
      for (int e = 0; e < int(NhElem::Count); e++) resistSum[e] += float(u.stats[nh::combat::resistStat(NhElem(e))]);
      addFlags(u.baked);
      if (c == 0) {
        for (NhDefId wid : u.weapons) {
          if (wid >= db.weapons.size()) continue;
          const auto& w = db.weapons[wid];
          if (w.damage > 0) dealsElem[int(w.element)]++;
          if (w.range > 0) maxRange = std::max(maxRange, w.range);
          if (w.knock > 0) { inflicts["Knockback"]++; control++; }
          if (w.suppress > 0) { inflicts["Suppressed"]++; control++; }
          for (const auto& ef : w.effects) scanEffect(db, ef);
        }
        for (NhDefId pid : u.powers) {
          if (pid >= db.powers.size()) continue;
          const auto& p = db.powers[pid];
          if (p.range.base > 0) { ranged++; maxRange = std::max(maxRange, p.range.base); }
          for (const auto& ef : p.effects) scanEffect(db, ef);
        }
      }
    }
  }

  void addHero(const NhDb& db, const Hero& h) {
    // Build a temporary baked UnitDef from the Hero's live Build so Studio edits reflect immediately.
    nh::combat::UnitDef u;
    u.id = h.build.id;
    u.name = h.build.name;
    u.base.set(NhStat::Hp, 100);
    u.base.set(NhStat::Might, 10);
    u.base.set(NhStat::Fight, 10);
    u.base.set(NhStat::Evade, 10);
    u.base.set(NhStat::Aim, 10);
    u.base.set(NhStat::Will, 10);
    u.base.set(NhStat::Resolve, 10);
    u.base.set(NhStat::Speed, 10);
    u.base.set(NhStat::Size, h.build.size);
    for (int i = 0; i < nh::combat::kStatCount; i++) u.base.add(NhStat(i), h.build.stats[i]);
    for (int i = 0; i < int(nh::combat::Source::Count); i++) u.base.add(nh::combat::sourceStat(nh::combat::Source(i)), h.build.sources[i]);
    u.traits = h.build.traits;
    u.gear = h.build.gear;
    const auto ledger = nh::combat::audit(db, h.build);
    u.value = std::max(10, ledger.spent > 0 ? ledger.spent : h.build.budget);
    db.bake(u);
    addUnitDef(db, u, 1);
    // Also scan tweaked powers (with custom element swaps, knockback, and rider statuses!).
    bool hasRangedPow = false;
    for (const auto& pick : h.build.powers) {
      if (pick.power == nh::combat::kNone || pick.power >= db.powers.size()) continue;
      const auto p = nh::combat::tweaked(db, pick);
      if (p.range.base > 4.f) { hasRangedPow = true; maxRange = std::max(maxRange, p.range.base); }
      for (const auto& ef : p.effects) scanEffect(db, ef);
    }
    if (hasRangedPow && !u.ranged) ranged++;
  }

  float avgArmor() const { return count > 0 ? armorSum / float(count) : 0.f; }
  float avgOffense() const { return count > 0 ? offenseSum / float(count) : 0.f; }
  float avgMobility() const { return count > 0 ? mobilitySum / float(count) : 0.f; }
  float avgWill() const { return count > 0 ? willSum / float(count) : 0.f; }
  float avgResist(NhElem e) const { return count > 0 ? resistSum[int(e)] / float(count) : 0.f; }
};

std::string elemLabel(NhElem e) {
  std::string s = nh::combat::name(e);
  if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] = char(s[0] - 'a' + 'A');
  return s;
}

std::vector<SpawnEntry> expectedEnemies(Client& client) {
  if (client.battleMode == BattleMode::Sandbox) return client.customSpawns;
  if (client.battleMode == BattleMode::Skirmish) {
    if (client.harbour) return {{"gunboat", 2}, {"brass_pike", 1}, {"mother_eel", 1}, {"gunner", 3}};
    if (client.map.biome != Biome::City) return {{"thug", 4}, {"gunner", 3}, {"enforcer", 2}, {"rocketeer", 1}, {"strider", 1}};
    return {{"thug", 6}, {"gunner", 5}, {"enforcer", 3}, {"rocketeer", 2}, {"grenadier", 1}, {"hornet", 1}, {"gun_truck", 1}, {"scrapjack", 1}};
  }
  // Action, Iron Man, Race: representative force for the selected Enemy Force theme.
  if (client.battleTheme == 1) return {{"thug", 4}, {"gunner", 3}, {"grenadier", 1}, {"enforcer", 2}, {"clockwork_man", 1}, {"scrapjack", 1}};
  if (client.battleTheme == 2) return {{"clockwork_man", 3}, {"hornet", 2}, {"gun_truck", 1}, {"strider", 2}, {"tank", 1}, {"scrapjack", 1}};
  if (client.battleTheme == 3) return {{"enforcer", 2}, {"scrapjack", 1}, {"foreclosure", 1}, {"overtime", 1}, {"old_brine", 1}};
  if (client.battleTheme == 4) {
    std::vector<SpawnEntry> out;
    for (const auto& [id, d] : client.unitDefs().units) {
      if (id.rfind("beast:", 0) == 0 && !d.aquatic) {
        out.push_back({id, d.boss ? 1 : 2});
        if (out.size() >= 6) break;
      }
    }
    if (!out.empty()) return out;
  }
  return {{"thug", 4}, {"gunner", 3}, {"rocketeer", 1}, {"enforcer", 2}, {"clockwork_man", 1}, {"strider", 1}, {"scrapjack", 1}};
}
}  // namespace

Home::Home(Renderer& r, Client& client, Creator& creator) : r_(r), client_(client), creator_(creator), ui_(r) {
  dice_ = uint32_t(std::chrono::steady_clock::now().time_since_epoch().count());
}

void Home::open(bool keepView) {
  if (!keepView) view_ = View::Splash;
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
  const bool rightOpen = view_ == View::BattleRoom && (client_.battleMode == BattleMode::Sandbox || showMatchup_);
  const float rightUsed = rightOpen ? (kSandboxW + 8.f) : 0.f;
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
      slot.look = client_.looks().preview(r_, rig, wornLook(book, h));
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
  if (mainBtn("Roster", false, "Heroes, creatures, vehicles and robots.")) {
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

  heading("Machines");
  rows.push_back({12, [this](Rect r) {
    ui_.icon("car", r.x + 6, r.y + 6, rgb(0x60b8e8));
    ui_.icon("bot", r.x + 20, r.y + 6, rgb(0x90d860));
    ui_.textIn({r.x + 30, r.y, r.w - 30, r.h}, std::to_string(client_.machineDesigns().size()) + " vehicles and robots", ink::Dim);
  }});
  rows.push_back({24, [this](Rect r) {
    const Rect b{r.x, r.y + 1, r.w, 20};
    if (ui_.hover(b)) ui_.tip("Build vehicles and robots from parts, then drive them or fight them.");
    if (ui_.button(b, "Garage")) wantGarage = true;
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
    if (client_.battleMode == BattleMode::Action || client_.battleMode == BattleMode::IronMan) {
      rows.push_back({17, [this](Rect r) {
        const Rect b{r.x, r.y + 1, r.w, 14};
        if (ui_.hover(b)) ui_.tip("Adjust wave starting point, enemy count scaling, boss cadence, and Kaiju unlock wave.");
        if (ui_.button(b, showWaveAdv_ ? "- Advanced Escalation" : "+ Advanced Escalation", showWaveAdv_)) showWaveAdv_ = !showWaveAdv_;
      }});
      if (showWaveAdv_) {
        rows.push_back({15, [this](Rect r) {
          auto& bp = client_.battleParams;
          if (ui_.hover({r.x, r.y, r.w - 50, r.h})) ui_.tip("Which wave to begin on (1..15).");
          const int hit = ui_.stepper(r, "Start wave", std::to_string(bp.startWave), bp.startWave > 1, bp.startWave < 15);
          if (hit) bp.startWave = std::clamp(bp.startWave + hit, 1, 15);
        }});
        rows.push_back({16, [this](Rect r) {
          auto& bp = client_.battleParams;
          if (ui_.hover(r)) ui_.tip("Enemy count multiplier per wave (0.5x to 2.5x). Right-click to reset.");
          ui_.slider(r, "Wave size", bp.waveScale, 0.5f, 2.5f, 1.0f);
        }});
        rows.push_back({15, [this](Rect r) {
          auto& bp = client_.battleParams;
          if (ui_.hover({r.x, r.y, r.w - 50, r.h})) ui_.tip("Spawn a boss every N waves (0 = Off).");
          const std::string val = bp.bossEvery == 0 ? "Off" : ("Every " + std::to_string(bp.bossEvery));
          const int hit = ui_.stepper(r, "Boss cadence", val, bp.bossEvery > 0, bp.bossEvery < 6);
          if (hit) bp.bossEvery = std::clamp(bp.bossEvery + hit, 0, 6);
        }});
        rows.push_back({15, [this](Rect r) {
          auto& bp = client_.battleParams;
          if (ui_.hover({r.x, r.y, r.w - 50, r.h})) ui_.tip("Wave when Supervillain bosses unlock (2..12).");
          const int hit = ui_.stepper(r, "Boss tier wave", "Wave " + std::to_string(bp.midBossWave), bp.midBossWave > 2, bp.midBossWave < 12);
          if (hit) bp.midBossWave = std::clamp(bp.midBossWave + hit, 2, 12);
        }});
        rows.push_back({15, [this](Rect r) {
          auto& bp = client_.battleParams;
          if (ui_.hover({r.x, r.y, r.w - 50, r.h})) ui_.tip("Wave when Kaiju / Apex threats unlock (0 = Never, or 3..15).");
          const std::string val = bp.apexWave == 0 ? "Never" : ("Wave " + std::to_string(bp.apexWave));
          const int hit = ui_.stepper(r, "Kaiju / Apex", val, bp.apexWave > 0, bp.apexWave < 15);
          if (hit) {
            if (bp.apexWave == 0 && hit > 0) bp.apexWave = 3;
            else if (bp.apexWave == 3 && hit < 0) bp.apexWave = 0;
            else bp.apexWave = std::clamp(bp.apexWave + hit, 0, 15);
          }
        }});
        rows.push_back({16, [this](Rect r) {
          auto& bp = client_.battleParams;
          const float w = (r.w - 4) / 2;
          const Rect a{r.x, r.y + 1, w, 14}, b{r.x + w + 4, r.y + 1, w, 14};
          if (ui_.hover(a)) ui_.tip("Scale enemy counts down when bringing fewer than 4 heroes.");
          if (ui_.button(a, bp.scaleToSquad ? "Squad Scale: On" : "Squad Scale: Off", bp.scaleToSquad)) bp.scaleToSquad = !bp.scaleToSquad;
          if (ui_.hover(b)) ui_.tip("Reset all escalation parameters to their balanced defaults.");
          if (ui_.button(b, "Reset Curve")) bp.resetWaveCurve();
        }});
      }
    }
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
  if (client_.battleMode != BattleMode::Sandbox) {
    rows.push_back({17, [this](Rect r) {
      const Rect b{r.x, r.y + 1, r.w, 14};
      if (ui_.hover(b)) ui_.tip("Show or hide the live Team Comparison dataviz panel on the right.");
      if (ui_.button(b, showMatchup_ ? "Hide Matchup Analysis" : "Show Matchup Analysis", showMatchup_)) showMatchup_ = !showMatchup_;
    }});
  }
}

void Home::matchupRows(Rows& rows) {
  const NhDb& db = client_.combatData();
  SideProfile ours, theirs;

  // Analyze Your Squad (either Movement Six or your active Hero Studio squad).
  if (travelTeam_) {
    for (const auto& id : movers()) {
      if (const UnitDef* d = client_.unitDefs().find(id)) {
        const NhDefId cid = db.units.find(d->rules);
        if (cid != nh::combat::kNone) ours.addUnitDef(db, db.units[cid], 1);
      }
    }
  } else {
    for (const Hero* h : activeHeroes()) ours.addHero(db, *h);
  }

  // Analyze Enemy Force.
  const auto foes = expectedEnemies(client_);
  for (const auto& e : foes) {
    if (e.count <= 0) continue;
    if (const UnitDef* d = client_.unitDefs().find(e.unit)) {
      const NhDefId cid = db.units.find(d->rules);
      if (cid != nh::combat::kNone) theirs.addUnitDef(db, db.units[cid], e.count);
    }
  }

  auto heading = [&](const std::string& s) {
    rows.push_back({15, [this, s](Rect r) {
      ui_.text(r.x, r.y + 4, s, ink::Gold);
      const float tw = float(s.size()) * 6 + 4;
      if (r.w > tw) ui_.rect({r.x + tw, r.y + 8, r.w - tw, .5f}, ink::Edge);
    }});
  };

  const Color cUs = rgb(0x58c4f0), cFoe = rgb(0xe86c54);

  // 1. Power Balance Tug-of-War Bar.
  heading("Power Balance");
  const float sumVal = ours.totalValue + theirs.totalValue;
  const float ourShare = theirs.count == 0 ? 1.f : (sumVal > 0 ? ours.totalValue / sumVal : .5f);
  const std::string verdict = theirs.count == 0 ? "FREE ROAM"
      : ourShare >= .60f ? "FAVORED"
      : ourShare <= .40f ? "OUTGUNNED"
      : "EVEN MATCH";
  const Color vCol = theirs.count == 0 ? ink::Dim : ourShare >= .60f ? ink::Good : ourShare <= .40f ? ink::Bad : ink::Gold;

  rows.push_back({13, [this, oursCount = ours.count, foeCount = theirs.count, verdict, vCol, cUs, cFoe](Rect r) {
    ui_.textIn({r.x, r.y + 2, 72, 10}, "YOU (" + std::to_string(oursCount) + ")", cUs);
    ui_.textIn({r.x + 68, r.y + 2, r.w - 136, 10}, verdict, vCol, 0);
    ui_.textIn({r.x + r.w - 72, r.y + 2, 72, 10}, "FOES (" + std::to_string(foeCount) + ")", cFoe, 1);
  }});
  rows.push_back({12, [this, ourShare, oursVal = int(ours.totalValue), foeVal = int(theirs.totalValue), cUs, cFoe](Rect r) {
    const Rect bar{r.x, r.y + 2, r.w, 7};
    if (ui_.hover(bar)) ui_.tip("Total Battle Worth — Your Squad: " + std::to_string(oursVal) + " pts vs Enemy Force: " + std::to_string(foeVal) + " pts.");
    ui_.rect(bar, rgb(0x1a2228));
    const float split = bar.w * std::clamp(ourShare, 0.04f, 0.96f);
    ui_.rect({bar.x, bar.y, split, bar.h}, cUs);
    if (foeVal > 0) ui_.rect({bar.x + split, bar.y, bar.w - split, bar.h}, cFoe);
    ui_.rect({bar.x + bar.w * .5f - .5f, bar.y - 1, 1.f, bar.h + 2}, ink::Text);
  }});

  // 2. Head-to-Head Mirrored Stat Bars.
  heading("Head-to-Head");
  auto statBar = [&](const char* lbl, float a, float b, const char* tip) {
    rows.push_back({14, [this, lbl, a, b, tip, cUs, cFoe](Rect r) {
      if (ui_.hover(r)) {
        char buf[128];
        std::snprintf(buf, sizeof buf, "%s — Your Squad: %.0f  vs  Enemy Force: %.0f", tip, a, b);
        ui_.tip(buf);
      }
      const float lw = 52.f;
      ui_.textIn({r.x, r.y + 3, lw, 9}, lbl, ink::Dim);
      const Rect area{r.x + lw + 2, r.y + 3, r.w - lw - 4, 7};
      const float mid = area.x + area.w * .5f;
      const float half = area.w * .5f - 1.f;
      const float peak = std::max({1.f, a, b});
      ui_.rect(area, rgb(0x1a2228));
      const float wa = std::min(half, half * (a / peak));
      const float wb = std::min(half, half * (b / peak));
      if (wa > .5f) ui_.rect({mid - wa, area.y + 1, wa, area.h - 2}, a >= b ? ink::Good : cUs);
      if (wb > .5f) ui_.rect({mid, area.y + 1, wb, area.h - 2}, b > a ? cFoe : rgb(0xb87848));
      ui_.rect({mid - .5f, area.y, 1.f, area.h}, ink::Edge);
    }});
  };
  statBar("Total HP", ours.totalHp, theirs.totalHp, "Combined health pool");
  statBar("Armour", ours.avgArmor(), theirs.avgArmor(), "Average armour, hide, invulnerability & wards");
  statBar("Offense", ours.avgOffense(), theirs.avgOffense(), "Average attack power & weapon/power punch");
  statBar("Mobility", ours.avgMobility(), theirs.avgMobility(), "Average movement/flight speed");
  statBar("Range", ours.maxRange, theirs.maxRange, "Longest ranged attack reach (metres)");
  statBar("Will/Res", ours.avgWill(), theirs.avgWill(), "Average Willpower, Resolve & Status Resistance");

  // 3. Elemental Advantages & Weaknesses.
  heading("Elements & Matchup");
  if (theirs.count == 0) {
    rows.push_back({14, [this](Rect r) { ui_.textIn(r, "Add enemies in Spawns to compare.", ink::Dim); }});
  } else {
    std::vector<std::pair<std::string, std::string>> exploits, resisted, threats;
    for (int i = 0; i < int(NhElem::Count); i++) {
      const NhElem e = NhElem(i);
      const float ourRes = ours.avgResist(e), foeRes = theirs.avgResist(e);
      if (ours.dealsElem[i] > 0) {
        if (foeRes <= -5.f) {
          exploits.push_back({"+ " + elemLabel(e) + " (foe " + std::to_string(int(std::round(foeRes))) + ")",
                              "Your team deals " + elemLabel(e) + " damage and enemies are vulnerable (avg resist " + std::to_string(int(std::round(foeRes))) + ")."});
        } else if (foeRes >= 18.f) {
          resisted.push_back({"! " + elemLabel(e) + " (foe +" + std::to_string(int(std::round(foeRes))) + ")",
                              "Enemies heavily resist " + elemLabel(e) + " (avg resist +" + std::to_string(int(std::round(foeRes))) + "). Consider swapping elements!"});
        }
      }
      if (theirs.dealsElem[i] > 0 && ourRes <= 0.f) {
        threats.push_back({"! Incoming " + elemLabel(e) + (ourRes < 0 ? " (you " + std::to_string(int(std::round(ourRes))) + ")" : " (unshielded)"),
                           "Enemies deal " + elemLabel(e) + " damage and your squad averages " + std::to_string(int(std::round(ourRes))) + " resistance."});
      }
    }
    auto showList = [&](const std::vector<std::pair<std::string, std::string>>& items, Color col, int limit) {
      for (int i = 0; i < int(items.size()) && i < limit; i++) {
        const auto txt = items[size_t(i)].first;
        const auto tip = items[size_t(i)].second;
        rows.push_back({12, [this, txt, tip, col](Rect r) {
          if (ui_.hover(r)) ui_.tip(tip);
          ui_.textIn({r.x + 2, r.y + 1, r.w - 4, 10}, txt, col);
        }});
      }
    };
    showList(exploits, ink::Good, 3);
    showList(resisted, ink::Gold, 3);
    showList(threats, ink::Bad, 3);
    if (exploits.empty() && resisted.empty() && threats.empty()) {
      rows.push_back({12, [this](Rect r) { ui_.textIn(r, "Neutral elemental matchup.", ink::Dim); }});
    }
  }

  // 4. Conditions & Immunities.
  heading("Conditions & Control");
  auto joinTop = [](const std::map<std::string, int>& m, int maxN) {
    std::string out;
    int n = 0;
    for (const auto& [k, v] : m) {
      if (n >= maxN) break;
      if (!out.empty()) out += ", ";
      out += k;
      n++;
    }
    return out.empty() ? std::string("None") : out;
  };
  const std::string ourConds = joinTop(ours.inflicts, 5);
  const std::string foeConds = joinTop(theirs.inflicts, 5);
  rows.push_back({13, [this, ourConds, cUs](Rect r) {
    if (ui_.hover(r)) ui_.tip("Conditions & crowd control your squad inflicts: " + ourConds);
    ui_.textIn({r.x, r.y + 1, 36, 10}, "Yours:", cUs);
    ui_.textIn({r.x + 38, r.y + 1, r.w - 38, 10}, ourConds, ink::Text);
  }});
  rows.push_back({13, [this, foeConds, cFoe](Rect r) {
    if (ui_.hover(r)) ui_.tip("Conditions & crowd control enemies inflict: " + foeConds);
    ui_.textIn({r.x, r.y + 1, 36, 10}, "Foes:", cFoe);
    ui_.textIn({r.x + 38, r.y + 1, r.w - 38, 10}, foeConds, ink::Text);
  }});
  if (theirs.count > 0) {
    std::string imm;
    if (theirs.flagCounts[0] * 2 >= theirs.count) imm += "Machines/Vehicles ";
    if (theirs.flagCounts[1] * 2 >= theirs.count) imm += "Mindless ";
    if (theirs.flagCounts[2] * 2 >= theirs.count) imm += "Fearless ";
    if (!imm.empty()) {
      rows.push_back({13, [this, imm](Rect r) {
        if (ui_.hover(r)) ui_.tip("Many enemies carry these traits — mind, poison, bleed, or fear powers may be ignored!");
        ui_.textIn({r.x + 2, r.y + 1, r.w - 4, 10}, "Foe traits: " + imm, ink::Gold);
      }});
    }
  }

  // 5. Elemental Chemistry Combos & Tactical Notes.
  heading("Combos & Gaps");
  int combos = 0;
  for (size_t i = 0; i < db.reactions.size() && combos < 3; i++) {
    const auto& rx = db.reactions[NhDefId(i)];
    if (ours.dealsElem[int(rx.element)] <= 0) continue;
    const bool hasPrimer = (rx.status != nh::combat::kNone && ours.statusIds.count(rx.status) > 0)
        || (rx.field != nh::combat::kNone && ours.fieldIds.count(rx.field) > 0);
    if (!hasPrimer) continue;
    std::string primerName = rx.status != nh::combat::kNone && rx.status < db.statuses.size() ? db.statuses[rx.status].name
        : rx.field != nh::combat::kNone && rx.field < db.fields.size() ? db.fields[rx.field].name : rx.id;
    const std::string line = "COMBO: " + primerName + " + " + elemLabel(rx.element);
    const std::string tip = rx.text.empty() ? "Elemental reaction triggered by combining these powers!" : rx.text;
    rows.push_back({13, [this, line, tip](Rect r) {
      if (ui_.hover(r)) ui_.tip(tip);
      ui_.textIn({r.x + 2, r.y + 1, r.w - 4, 10}, line, ink::Good);
    }});
    combos++;
  }

  std::vector<std::pair<std::string, Color>> notes;
  if (ours.ranged == 0) notes.push_back({"- No ranged attacks (flyers hard to hit)", ink::Gold});
  if (ours.antiArmour == 0 && theirs.avgArmor() >= 12.f) notes.push_back({"- Low armour pierce vs heavy foes", ink::Bad});
  if (ours.healers == 0 && client_.battleMode == BattleMode::IronMan) notes.push_back({"- No healing for Iron Man waves!", ink::Bad});
  if (ours.flyers == 0 && client_.battleMode == BattleMode::Race) notes.push_back({"- No flyers (try Movement Six for Race)", ink::Gold});
  if (ours.healers > 0 || ours.cleansers > 0) {
    notes.push_back({std::string("+ Support: ") + (ours.healers > 0 ? "Heal " : "") + (ours.cleansers > 0 ? "Cleanse" : ""), ink::Good});
  }
  if (combos == 0 && notes.empty()) {
    notes.push_back({"Balanced squad — ready to deploy.", ink::Dim});
  }
  for (size_t i = 0; i < notes.size() && i < 4; i++) {
    const auto txt = notes[i].first;
    const Color col = notes[i].second;
    rows.push_back({12, [this, txt, col](Rect r) { ui_.textIn({r.x + 2, r.y + 1, r.w - 4, 10}, txt, col); }});
  }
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
  groupHead("Garage");
  for (const Machine& m : client_.machineDesigns()) unitRow("machine:" + m.id);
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
    drawSubHeader(W, "ROSTER");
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
    const bool isSandbox = client_.battleMode == BattleMode::Sandbox;
    if (isSandbox || showMatchup_) {
      const Rect right{W - kSandboxW - 4, kTop, kSandboxW, H - kTop - kBottom - 2};
      ui_.panel(right);
      float topOff = 5.f;
      if (isSandbox) {
        const float tw = (right.w - 16.f) * .5f;
        const Rect t0{right.x + 6, right.y + 5, tw, 14}, t1{right.x + 10 + tw, right.y + 5, tw, 14};
        if (ui_.hover(t0)) ui_.tip("Compare Your Squad vs your Custom Sandbox spawns.");
        if (ui_.hover(t1)) ui_.tip("Pick exact enemy spawns and map seed.");
        if (ui_.button(t0, "Matchup", sandboxTab_ == 0)) { sandboxTab_ = 0; rightScroll_ = 0; }
        if (ui_.button(t1, "Spawns", sandboxTab_ == 1)) { sandboxTab_ = 1; rightScroll_ = 0; }
        topOff = 23.f;
      }
      Rows srows;
      if (isSandbox && sandboxTab_ == 1) customSandboxRows(srows);
      else matchupRows(srows);
      ui_.column({right.x + 6, right.y + topOff, right.w - 10, right.h - topOff - 5}, rightScroll_, srows);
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
