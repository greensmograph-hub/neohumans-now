// Everything between the player and the simulation: camera, mouse and keys, drawing, interface.
// Reads Game freely; changes it only through Game::command().
#pragma once
#include <cmath>
#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include "audio/audio.h"
#include "beast/nature.h"
#include "combat/data.h"
#include "motor/nature.h"
#include "client/beasts.h"
#include "client/effects.h"
#include "client/figure.h"
#include "client/looks.h"
#include "game/game.h"
#include "gfx/renderer.h"

namespace neo {

struct Popup { Vec3 pos; std::string text; Color color; float size, age = 0, life = .8f; bool comic = false; float tilt = 0; Vec2 drift; };
struct UnitView { Pose pose; bool fresh = true; Vec3 cape[6]; float alertAge = 9; std::string alertMark; float trail = 0, horn = 0; float shownHealth = 1;
  struct Crumb { Vec3 pos; float age; };
  std::vector<Crumb> wakeline; std::string wakeFx; Color wakeColor;   // travel_look.cpp: where it has just been
  BeastMotion beast; BeastAct beastAct = BeastAct::None; float windup = .1f;   // creatures.cpp
};

// One hero for each way of crossing the city. The menu can send them in as a team.
inline const std::vector<std::string>& movers() { static const std::vector<std::string> v{"guywire", "eight_rail", "slipface", "second_stage", "overpass", "return_post"}; return v; }

enum class Action : int {
  Power1 = 0, Power2, Power3, Power4,
  AttackMove, ForceFire, GrabThrow, PutDown,
  Stop, Hold, CrouchLand, SightCones,
  Pause, NextHero, SelectAll, CenterHero, ToggleMap,
  CamLeft, CamRight, CamUp, CamDown,
  RotateLeft, RotateRight,
  SpeedDown, SpeedUp,
  Mute, VolDown, VolUp,
  Help, Options,
  Minions, CallMinions, LevelUp, Board,
  Count
};

struct ControlConfig {
  bool edgeScroll = true;
  bool invertZoom = false;
  bool invertPan = false;
  bool swapMouseButtons = false;
  float scrollSpeed = 1.0f;
  float panSpeed = 1.0f;
  float zoomSpeed = 1.0f;
  std::array<Key, int(Action::Count)> key{};

  ControlConfig() { resetDefaults(); }
  void resetMouse() {
    edgeScroll = true;
    invertZoom = false;
    invertPan = false;
    swapMouseButtons = false;
    scrollSpeed = 1.0f;
    panSpeed = 1.0f;
    zoomSpeed = 1.0f;
  }
  void resetKeys() {
    key[int(Action::Power1)] = Key::Q;
    key[int(Action::Power2)] = Key::W;
    key[int(Action::Power3)] = Key::E;
    key[int(Action::Power4)] = Key::R;
    key[int(Action::AttackMove)] = Key::A;
    key[int(Action::ForceFire)] = Key::F;
    key[int(Action::GrabThrow)] = Key::T;
    key[int(Action::PutDown)] = Key::B;
    key[int(Action::Stop)] = Key::S;
    key[int(Action::Hold)] = Key::D;
    key[int(Action::CrouchLand)] = Key::C;
    key[int(Action::SightCones)] = Key::V;
    key[int(Action::Pause)] = Key::Space;
    key[int(Action::NextHero)] = Key::Tab;
    key[int(Action::SelectAll)] = Key::Equals;
    key[int(Action::CenterHero)] = Key::G;
    key[int(Action::ToggleMap)] = Key::M;
    key[int(Action::CamLeft)] = Key::Left;
    key[int(Action::CamRight)] = Key::Right;
    key[int(Action::CamUp)] = Key::Up;
    key[int(Action::CamDown)] = Key::Down;
    key[int(Action::RotateLeft)] = Key::Z;
    key[int(Action::RotateRight)] = Key::X;
    key[int(Action::SpeedDown)] = Key::Comma;
    key[int(Action::SpeedUp)] = Key::Period;
    key[int(Action::Mute)] = Key::U;
    key[int(Action::VolDown)] = Key::LBracket;
    key[int(Action::VolUp)] = Key::RBracket;
    key[int(Action::Help)] = Key::H;
    key[int(Action::Options)] = Key::F10;
    key[int(Action::Minions)] = Key::K;
    key[int(Action::CallMinions)] = Key::J;
    key[int(Action::LevelUp)] = Key::L;
    key[int(Action::Board)] = Key::N;
  }
  void resetDefaults() { resetMouse(); resetKeys(); }
};

const char* keyName(Key k);
Key keyFromName(const std::string& name);
const char* actionId(Action a);
const char* actionLabel(Action a);

class Client {
 public:
  // assets: the folder holding bodies/ and data/.
  bool init(Renderer& r, const std::string& assets, std::string& error);
  // heroes: unit ids to play as; empty for the usual four. They are kept for the next battle too.
  void newBattle(uint32_t seed, const std::vector<std::string>& heroes = {});
  // Loaded by init(). The hero creator adds finished heroes to both before a battle starts.
  nh::combat::Database& combatData() { return combatData_; }
  Defs& unitDefs() { return defs_; }
  Looks& looks() { return looks_; }
  Bestiary& bestiary() { return bestiary_; }
  // Makes a creature ready for battle, or brings an earlier version up to date. Returns its unit id.
  std::string enlistCreature(const Beast& b);

  // Vehicles and robots (motors.cpp). enlistMachine gives the unit's id, machine:ID.
  std::string enlistMachine(const Machine& m);
  void dropMachineDesign(const std::string& id);
  const std::vector<Machine>& machineDesigns() const { return designs_; }
  const MachineNature* machineNature(const std::string& id) const;
  // Design ids that the player's squads are painted and shaped as, for the truck, tank and gunship of a
  // campaign. Their rules stay those of the army's own, so that a battle plays as it did.
  std::string issued[3];
  // Puts count of a unit into the battle beside the heroes, or against them. With drive, the first of
  // them starts at the wheel.
  void deploy(const std::string& unit, int count, bool ally, bool drive);
  // Lets creatures loose near the heroes, or in the river if they cannot leave water. After newBattle().
  void unleash(const std::string& unit, int count);

  void input(const InputState& in, float dt, int fbW, int fbH, float uiScale);   // controls.cpp
  void frame(float dt, int fbW, int fbH);                         // steps the game and draws it
  void setDemo(bool on) { demo_ = on; }
  // No enemies: the heroes cross the city back and forth and the camera stays with one of them.
  void tour(uint32_t seed, const std::vector<std::string>& heroes, int follow);
  void startAudio();
  void setMuted(bool on) { audio_.setMuted(on); }
  AudioEngine& audio() { return audio_; }

  void drawPortrait(const Unit& u, float x, float y, float size);   // in framebuffer pixels

  Game& game() { return *game_; }
  bool hasBattle() const { return game_ != nullptr; }
  void leaveBattle() { game_.reset(); story.on = false; }   // for good, and nothing of it is kept
  Camera& camera() { return cam_; }
  bool showPerf = false, showHelp = true, showHud = true, paused = false;
  bool wantFullscreen = false, wantHeroes = false, wantOptions = false, wantSaves = false;   // for main.cpp to act on
  ControlConfig controls;
  DifficultyConfig difficulty;
  FormationConfig formationConfig;
  std::string keyOf(Action a) const { return keyName(controls.key[int(a)]); }   // for hints on the screen
  // One part of the tutorial: basics or powers (game/training.cpp). Counts for nothing.
  void train(const std::string& part);
  std::set<std::string> trained;       // parts finished, campaign included; main.cpp keeps them in a file
  bool trainedChanged = false;
  void learned(const std::string& part) { if (trained.insert(part).second) trainedChanged = true; }
  bool wantMapLesson = false;          // on to the third part, which src/warmap teaches
  std::string words(std::string text) const;   // puts the player's own keys in place of {pause} and so on
  bool harbour = false;      // which battle newBattle() sets up: the bank job, or the one in the bay
  MapSpec map;               // where newBattle() fights if it is not in the bay
  // The story, which newBattle() plays instead while on. main.cpp keeps `saved` in a file.
  struct StoryRun { bool on = false; int chapter = 0; float time = 0; uint32_t seed = 7; uint32_t clean = 0; };   // clean: Game::storyClean
  StoryRun story, saved{false, -1};   // saved.chapter is -1 when there is nothing to go on with
  static uint32_t nextStory(uint32_t seed) { return 1 + hash2(int(seed), 11, 77) % 999999u; }
  bool checkpoint();                  // true when `saved` has changed: a chapter began, or the story is over
  void castStory(uint32_t seed);      // so that unitDefs().story is the one with this seed
  void playAgain();                   // after a battle: the lost chapter once more, or a new battle
  // Levels, perks, injuries, friendships and the crew (game/team.h). main.cpp keeps it in a file, and
  // writes it when recordChanged. plain: the same team every time, for the speed test and the tour.
  TeamRecord record;
  bool recordChanged = false, plain = false;
  int cityLife = 2;             // how busy the streets are: 1 quiet, 2 normal, 3 busy
  // A battle of the campaign, which newBattle() plays instead while there is one. Enter goes back to the map.
  std::unique_ptr<Skirmish> skirmish;
  bool wantMap = false;
  bool customBattle = false; // test mode: generate the chosen map with customSpawns instead of story stages
  BattleMode battleMode = BattleMode::Skirmish;
  int battleTheme = 0;       // 0: Mixed, 1: Syndicate, 2: Mecha, 3: Bosses, 4: Creatures
  BattleRoomConfig battleParams;  // wave escalation curve tuners for Action / Iron Man
  uint32_t customSeed = 7;   // seed used when customBattle is active
  std::vector<SpawnEntry> customSpawns;
  int customSpawnCount(const std::string& id) const {
    for (auto& s : customSpawns) if (s.unit == id) return s.count;
    return 0;
  }
  void setCustomSpawn(const std::string& id, int count) {
    for (auto it = customSpawns.begin(); it != customSpawns.end(); ++it) {
      if (it->unit == id) { if (count <= 0) customSpawns.erase(it); else it->count = count; return; }
    }
    if (count > 0) customSpawns.push_back({id, count});
  }
  float tickMs = 0, drawMs = 0, frameMs = 0;
  // How much to spend on the picture: a level from gfx/quality.h, and whether it may change by itself.
  void setQuality(int level, bool automatic);
  int quality() const { return quality_.level(); }
  bool autoQuality() const { return autoQuality_; }
  void tune(float frameMs, float cpuMs);   // after every frame of a battle
  float focusHeight(float x, float z) const;   // what the camera looks at there
  void focusOn(Vec3 p) { cam_.focus = wantFocus_ = p; }
  void setYaw(float y) { cam_.yaw = wantYaw_ = y; }
  void undercutTallest();
  void stageLifting();
  void stageMachines();
  // How fast the battle runs: 1 is as designed. The player's own pace, kept between .3 and 1.5 in tenths.
  void setSpeed(float s) { speed_ = std::clamp(std::round(s * 10) / 10, .3f, 1.5f); }
  float speed() const { return speed_; }
  void skip(float seconds);  // plays on without drawing
  void setZoom(float z) { zoom_ = wantZoom_ = z; }
  void give(const std::vector<UnitId>& who, const Order& o) { Command c; c.units = who; c.order = o; game_->command(c); }
  void select(std::vector<UnitId> ids) { selected_ = std::move(ids); active_ = 0; }

 private:
  nh::combat::Database combatData_;
  std::vector<std::string> heroes_;
  struct FieldFx { std::string id; Vec3 pos; int fx; bool seen; };
  std::vector<FieldFx> fieldFx_;
  // client.cpp
  void enlistAll();                                  // creatures.cpp
  void step(float dt);
  void changeSpeed(float by);
  void holdBreath(float seconds);
  void drawConditions(float dt);   // fields on the ground and what hangs over the whole battlefield
  void takeFx();
  SpatialParams spatialFor(Vec3 pos, Vec3 vel = {}) const;
  void updateAmbient(float dt);
  void drawWorld(float alpha, float dt);
  void drawUnit(const Unit& u, UnitView& v, float alpha, float dt);
  void drawObject(const Object& o, const Mat4& at);
  void drawTravel(const Unit& u, UnitView& v, const Look& l, const Mat4* bones, float alpha, float dt);   // travel_look.cpp
  void drawCreature(const Unit& u, UnitView& v, const BeastKind& k, const BeastLight& l, float alpha, float dt);   // creatures.cpp
  const BeastKind* creatureOf(const UnitDef& d);      // null for everyone else
  void drawGroundMarks(float alpha);
  void groundRing(Vec3 c, float radius, float width, Color col);
  void demoThink();
  void tourThink();
  bool tour_ = false;
  int follow_ = 0;
  void message(const std::string& s) { banner_ = s; bannerAge_ = 0; }

  // sea.cpp
  void syncWater();
  void drawSea(float dt);
  void drawDiverMark(const Unit& u, Vec3 at, Color c);
  void drawSpine(const Unit& u, const Look& l, float alpha, float flash);

  // machines.cpp
  Look paintOf(const Unit& u);
  void drawRiders(const Unit& m, const Look& l, const Mat4 bones[kBones], float flash);
  void drawCarried(const Unit& m, const Mat4& at);
  UnitId machineAt(float x, float y) const;
  bool rideUnder(float x, float y, Order& o) const;
  void boardOrLeave(bool queue);
  void followSeats();
  bool rideHint_ = false;    // the mouse is on something the selected could get into

  // controls.cpp
  void keyDown(const InputEvent& e);
  void leftUp(const InputEvent& e);
  void rightDown(const InputEvent& e);
  void castPower(int slot, bool queue);
  UnitId unitAt(float x, float y, bool enemiesOnly, bool heroesOnly = false) const;
  int propAt(Vec3 p) const;
  int propUnder(float x, float y) const;   // by its picture on screen, so a tall tree can be clicked anywhere
  void grabOrThrow(bool queue);
  bool groundAt(float x, float y, Vec3& out) const;
  void give(Order o, bool queue);
  void clampCamera();
  bool uiClick(float x, float y, bool right);
  Unit* lead();

  // team_hud.cpp
  void watchTeam(float dt);
  bool mayPick(const Unit& u) const;
  void openPerks(UnitId id = -1);
  void closePerks();
  void choosePerk(int which);
  std::vector<UnitId> minions() const;
  void selectMinions();
  void callMinions();
  void drawSpeech();
  void drawCardExtras(const Unit& t, float x, float y, float w);
  void drawMinionCard(float x, float y, float w, float h);
  // army_hud.cpp: the squads of a campaign battle
  int squadOf(UnitId id) const;
  std::vector<UnitId> squadUnits(int q) const;
  void pickSquad(int q, bool add);
  void drawSquads(float bottom);
  int squadKey_ = 1;         // the number key of the first
  float drawReport(float x, float y, size_t most);
  float reportWidth() const;
  void drawChapterNews();
  // training.cpp
  void did(const char* what);                // tells the lesson
  void watchLesson();
  void drawSites();    // build_hud.cpp, all three
  void drawOffers();
  void drawSiteMarks();
  int siteHover_ = -1, lotHover_ = -1;
  std::string pickedWork_;              // the building that waits for a lot
  void putHere(const std::string& work, int lot);
  void drawLesson();
  void finishLesson(bool all);
  void pointAt(const char* what, float x, float y, float w, float h);   // lights it up when the lesson is about it
  std::string part_, next_;                  // of the tutorial being played, and about to be
  float panned_ = 0;
  Vec3 lastFocus_;
  float lastZoom_ = 0;
  int lessonSeen_ = -1;
  // city_hud.cpp
  void drawCity();
  void drawHurt();
  void drawCityDots(float x, float y, float k);
  void driveBy(const Unit& u, UnitView& v, float dt);
  void signalTint(const Prop& p, ModelInstance& m) const;
  float drawFrontPage(float x, float y, float w, bool draw);
  void drawPerkChoice();
  std::string standingSeen_;    // city_hud.cpp
  float shownName_ = -1;
  bool counts_ = true;       // whether this battle goes into the record
  UnitId perkFor_ = -1;      // whose perk is being chosen
  bool pausedBefore_ = false;
  std::map<UnitId, size_t> picked_;   // how many perks each had when one was last chosen
  int settledSeen_ = 0;
  size_t picksSeen_ = 0;
  float reportAge_ = 99;

  // hud.cpp
  void drawHud();
  void openPauseMenu();
  void closePauseMenu();
  void drawPauseMenu();
  bool pauseMenu_ = false;
  bool pausedBeforeMenu_ = false;
  void panel(float x, float y, float w, float h, bool accent = false);
  void label(float x, float y, const std::string& s, Color c, float scale = 1);
  void drawUnitTags();
  void drawIcons();
  void drawMinimap(float x, float y, float size);
  void refreshMinimap(bool all);
  bool strategic() const { return zoom_ < 4.2f; }

  Renderer* r_ = nullptr;
  Defs defs_;
  std::vector<DataBlock> powerData_;
  std::unique_ptr<Game> game_;
  Looks looks_;
  Bestiary bestiary_;
  std::map<std::string, BeastNature> natures_;
  std::vector<DataBlock> beastLooks_;
  Defs& dressArmies();                                // motors.cpp: the units for the battle about to start
  Defs battleDefs_;                                   // a copy for a campaign battle, where looks are swapped
  std::vector<Machine> designs_;
  std::map<std::string, MachineNature> machineNatures_;
  std::vector<std::string> dressed_;                  // units whose look was swapped for the last battle
  Effects fx_;
  AudioEngine audio_;
  std::map<UnitId, UnitView> views_;
  std::map<int, ModelId> pieceModels_, chunkModels_;   // falling masonry; lumps of map being carried or thrown
  std::vector<Popup> popups_;

  Camera cam_;
  Vec3 wantFocus_;
  int propsStanding_ = -1;
  float zoom_ = 10, wantZoom_ = 10, wantYaw_ = kPi * .25f;
  float shake_ = 0, time_ = 0, accumulator_ = 0, hitStop_ = 0, breath_ = .12f, battleHeat_ = 0;
  float speed_ = 1;
  AutoQuality quality_;
  bool autoQuality_ = true;
  Vec4 flash_;
  int w_ = 1280, h_ = 720;
  float ui_ = 2;             // pixels per interface unit

  std::vector<UnitId> selected_;
  int active_ = 0;           // whose powers Q W E R use, as an index into selected_
  std::vector<UnitId> groups_[10];
  float mx_ = 0, my_ = 0;
  Vec2 dragFrom_;
  bool dragging_ = false, panning_ = false, leftHeld_ = false, minimapHeld_ = false;
  enum class Mode { Normal, AttackMove, ForceFire } mode_ = Mode::Normal;
  bool showSight_ = false;
  float lastRight_ = -9;
  Vec2 lastRightAt_;
  UnitId lastCard_ = -1;
  float lastCardTime_ = -9;
  struct Ping { Vec3 pos; Color c; float age; };
  std::vector<Ping> pings_;
  UnitId hover_ = -1;
  int hoverProp_ = -1;       // something the active hero could pick up

  struct Button { float x, y, w, h; std::function<void(bool)> press; };
  std::vector<Button> buttons_;
  float miniX_ = 0, miniY_ = 0, miniS_ = 0;
  float miniAge_ = 99;
  int miniRow_ = 0;
  std::vector<Color> mini_;

  std::string banner_;
  float bannerAge_ = 99;
  std::string heard_;        // the last radio line, to sound each one once
  bool demo_ = false;
  float demoNext_ = 0;
  Vec3 eyeDrift_;
};

}  // namespace neo
