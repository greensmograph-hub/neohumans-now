// The battle itself, with no graphics or input in it. Advances in fixed steps of kTick.
// The only way in is command(); the only ways out are the public state and takeFx().
// Same seed and same commands give the same battle.
#pragma once
#include <algorithm>
#include <array>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "combat/combat.h"
#include "game/city.h"
#include "game/defs.h"
#include "game/scale.h"
#include "game/skirmish.h"
#include "game/team.h"
#include "world/world.h"

namespace neo {

constexpr float kTick = 1.f / 30.f;
constexpr int kPowerSlots = 4;
constexpr size_t kMaxUnits = 1000;  // over a whole battle, the fallen included; the rules hold 1024
constexpr float kGravity = 20.f;   // a little more than real, so landings are snappy

using UnitId = int;
// Police are on the heroes' side without being under their orders. Hunters are police who are after them.
enum class Team : uint8_t { Heroes, Villains, Monsters, Civilians, Police, Hunters };
inline bool hostile(Team a, Team b) {   // src/combat/rules.cpp has the same table
  if (a == b || a == Team::Civilians || b == Team::Civilians) return false;
  return a == Team::Police ? b != Team::Heroes && b != Team::Hunters : b == Team::Police ? a != Team::Heroes && a != Team::Hunters : true;
}

struct Order {
  enum Type { Move, AttackMove, Attack, AttackGround, UsePower, TravelTo, Patrol, Grab, Throw, Board, Mend } type = Move;   // Mend: work on building site number `prop`.   // Board: get into the machine `target`, or the parked car `prop`
  Vec3 pos;
  UnitId target = -1;
  int prop = -1;
  int power = -1;     // slot on Q W E R
};

struct Command {
  enum Type { Give, Stop, Hold, Crouch, Land, PutDown, Follow, PickPerk, GetOut, CallIn, Did, Choose, PackUp } type = Give;   // Choose: what goes up, an offer named by word. PackUp: done rebuilding for tonight. Did: tells the tutorial about something only the screen knows, named by word. Follow: minions, after order.target. PickPerk: number order.power of perkOffer(). GetOut: everyone out of these machines. CallIn: squad number order.power comes to order.pos
  std::vector<UnitId> units;
  Order order;
  bool queue = false;  // add after the current orders
  std::string word;
  bool on = true;
};

// How the body is moving right now. Each mode has one function in movement.cpp.
enum class Move : uint8_t { Ground, Air, Water, Thrown, Leap, Dash, Travel };   // Travel: see travel.h
// What the body is doing, for the animation.
enum class Act : uint8_t { None, Strike, Shoot, Beam, Cast, Slam, Hurl, GetUp, Lift, Swing };
enum class Alert : uint8_t { Calm, Curious, Fighting };

constexpr int kNoCover = -1, kSpread = -2;

struct Unit {
  UnitId id = -1;
  const UnitDef* def = nullptr;
  CombatId combat = -1;
  Vitals vitals;                // as of this tick
  Team team = Team::Villains;
  bool active = true, down = false, held = false, crouched = false;
  float height = 1.8f;          // live: characters may grow and shrink
  ScaleRules scale{};

  Vec3 pos, prevPos, vel;
  float yaw = 0, prevYaw = 0, pitch = 0, bank = 0, prevPitch = 0, prevBank = 0;
  Move move = Move::Ground;
  float moveTime = 0;           // seconds in this mode
  bool hardThrown = false;      // thrown by a blow, rather than stepping off a ledge
  int juggles = 0;              // blows taken since leaving the ground; each lifts less than the last
  float dazed = 0;              // lying on the ground
  float reviveProgress = 0;     // seconds an ally has spent stabilizing this downed unit (revives at 2.5s)
  // In water (water.cpp).
  bool diving = false;          // wants to be under
  float sinking = 0;            // a wreck going down, 0 to 1
  float leaping = 0, wet = 0, splashIn = 0;
  int swamAt = -1;
  std::vector<Vec3> spine, prevSpine;   // where a serpent's body trails, head first

  float stridePhase = 0;        // in paces
  UnitId carrier = -1;
  int holding = -1;             // id of an Object in both hands
  float nextGrab = 0;           // when an enemy next looks round for something to throw

  std::deque<Order> orders;
  std::vector<Vec3> path;
  size_t pathAt = 0;
  Vec3 pathGoal;
  int repathIn = 0;
  float stuck = 0;
  float wake = 0;               // metres covered since it last disturbed the surroundings
  float barge = 0;              // seconds left of going straight through whatever is in the way
  Vec3 home;
  float homeYaw = 0;

  Act act = Act::None;
  float actTime = 0, actLength = 0;
  Vec3 actTarget;
  int combo = 0;
  // A power between button press and effect.
  const PowerDef* pending = nullptr;
  int pendingRounds = 1;
  float pendingIn = 0;
  Vec3 pendingPos;
  UnitId pendingTarget = -1;
  Trip trip;                           // while move is Travel
  float travelRest = 0;                // seconds before it may set off in style again
  const PowerDef* moving = nullptr;    // the power behind a dash or leap
  Vec3 leapFrom, leapTo;
  float leapTime = 0, leapLength = 1;
  std::vector<UnitId> dashHit;

  Alert alert = Alert::Calm;
  float suspicion = 0;
  Vec3 lastSeen;
  UnitId target = -1;
  float think = 0, sinceSeen = 0;
  float hitFlash = 0, sinceHit = 99;
  UnitId lastHitBy = -1;
  UnitId wall = -1;
  int patrolStep = 0;
  std::vector<Vec3> patrol;
  // Behind something (cover.cpp). low: keeping down there, this tick.
  bool low = false;
  int coverProp = kNoCover;     // the prop it is behind, or kSpread for elbow room
  Vec3 coverAt;
  float coverIn = 0;
  bool marching = false;        // heading for `march`, fighting only what gets in the way
  Vec3 march;

  // The team (team.cpp).
  bool minion = false;          // follows a hero and fights by itself; the battle is not lost while one hero stands
  bool crew = false;            // one of the crew picked before the battle, rather than called up in it
  UnitId leader = -1;
  int rank = 0;                 // place in the block behind the leader
  bool posted = false, placed = false;   // posted: sent somewhere by the player, and stays there
  bool wary = false; Vec3 fear;  // minions: a monster is near their leader, and where
  float nextRetreat = 0;
  bool complained = false, announced = false;
  std::vector<std::string> scars;        // injuries as they were when it went down

  // Machines, and those aboard them (machines.cpp).
  UnitId aboard = -1;                    // in this machine. `active` is false meanwhile: they are not on the map
  std::vector<UnitId> riders;            // who is in this one; the first drives
  Vec3 wheel;                            // where the driver wants to go, and how fast; asked for anew every tick
  float reversing = 0, turret = 0, prevTurret = 0;
  UnitId clinging = -1;                  // on the outside of this machine, working on the hatch
  float grapple = 0; int heaves = 0;     // until the next heave; how many went well
  UnitId fetch = -1;                     // an empty machine it is running for
  int gripped = -1;                      // id of the Object it is, in somebody's hands or in the air
  Team lastTeam = Team::Civilians;       // whose it was before it was left
  UnitId lastDriver = -1;
  Color tint{0, 0, 0, 0};                        // paint, for what was a parked car
  Citizen citizen;                       // city.cpp: who is not in the fight, and the police
  bool machine() const { return def->seats > 0; }
  bool empty() const { return def->seats > 0 && riders.empty(); }
  bool drives() const { return def->drive != Drive::Legs; }
  bool here() const { return active || aboard >= 0; }   // in the battle, if perhaps not to be seen

  Vec3 chest() const { return {pos.x, pos.y + height * .62f, pos.z}; }
  float radius() const { return scale.radius; }
  Vec3 nearest(Vec3 p) const;   // the point on the middle of the body closest to p; long bodies are long
};

struct Projectile {
  Vec3 pos, vel, prev;
  const PowerDef* power = nullptr;
  UnitId owner = -1;
  Team team{};
  float life = 3, gravity = 0;
  int prop = -1;            // a thrown prop rather than an energy bolt
  PropType propType{};
  Color tint;
  float spin = 0, mass = 0;
  bool dead = false;
  // What flight.cpp keeps track of.
  UnitId target = -1;
  int age = 0;              // ticks since it left, or since it turned back
  int piercing = 0, bounces = 0;
  float resting = -1;       // seconds since a fused round first touched something; -1 before that
  bool returning = false, tricked = false, whizzed = false;
  std::array<UnitId, 8> met{-1, -1, -1, -1, -1, -1, -1, -1};
  int meetings = 0;
  bool hasMet(UnitId id) const { return std::find(met.begin(), met.end(), id) != met.end(); }
};

// The rest of a burst, still to leave the barrel.
struct Volley { UnitId owner = -1; const PowerDef* power = nullptr; UnitId target = -1; Vec3 at; int round = 0, rounds = 0; float next = 0; };

struct FallingPiece {
  int id = 0;
  LoosePiece piece;
  Vec3 pos, prevPos;        // of the volume's corner
  float speed = 0, tilt = 0, prevTilt = 0;
  float bottom = 0;         // height of the ground below
  float sunk = 0;
  // A tall piece that lost one side goes over like a tree instead of sinking into its own footprint.
  bool topples = false;
  float spin = 0;           // radians a second
  Vec3 hinge;               // what tilt turns about, from the volume's corner
  Vec3 lean() const { return length(piece.tipDirection) > .02f ? normalize(piece.tipDirection) : Vec3{0, 0, 1}; }
  Mat4 placed(Vec3 at, float angle) const;
  UnitId cause = -1;
};

// Something somebody is holding or has thrown: a car, a tree, half a house. See carry.cpp.
struct Object {
  int id = 0;
  bool chunk = false;           // a piece of the map, with its own blocks, rather than a prop
  UnitId machine = -1;          // a whole machine, perhaps with people in it, rather than a prop
  PropType type{};
  Volume volume;
  float scale = 1;
  Color tint{};
  Lump lump;                    // weight, length and material, for the rules
  Vec3 box;                     // width, height, length in metres
  float hp = 1, radius = .5f;   // radius: how wide a hole it makes
  bool club = false;            // long and thin: held by one end and swung like a bat
  PowerDef swing, hurl;         // the holder's attacks with it
  // Held.
  UnitId holder = -1;
  float since = 0;              // seconds since it was picked up
  Vec3 from;                    // where it was then
  float fromYaw = 0, fromLean = 0;
  // In flight.
  const PowerDef* power = nullptr;   // thrown by a power with its own damage, such as Car Toss
  UnitId owner = -1;
  Team team{};
  bool gentle = false;          // put down, not thrown
  Vec3 pos, prevPos, vel;
  float yaw = 0, tumble = 0, prevTumble = 0, spin = 0, life = 6;
  std::vector<UnitId> hit;
  bool dead = false;
};
// What a shot would strike before reaching someone: a raised object, or a prop on the ground.
struct Cover { Object* object = nullptr; int prop = -1; Vec3 at; explicit operator bool() const { return object || prop >= 0; } };

// A building being put right, or a new one going up (rebuild.cpp). The work comes in three parts, and some
// people are better at each: clearing is for the strong, raising for those who fly, power for those who command it.
enum class Trade : uint8_t { Clear, Raise, Power, Done };
struct BuildSite {
  int building = -1;
  std::string name;
  bool fresh = false;                        // a new building rather than one put back as it was
  IVec3 lo, hi;                              // voxel bounds of everything to be done
  struct Brick { uint16_t x, y, z; uint8_t mat; };
  std::vector<Brick> todo[3];                // by trade, in the order they are done
  size_t at[3] = {0, 0, 0};
  float worth[3] = {0, 0, 0}, done[3] = {0, 0, 0};   // seconds of one pair of hands: to do, and done
  int lost = 0;                              // the share that was gone when it began, in %
  int hands = 0;                             // who is working on it now
  Trade trade() const { for (int i = 0; i < 3; i++) if (done[i] < worth[i]) return Trade(i); return Trade::Done; }
  bool whole() const { return trade() == Trade::Done; }
  float share() const { const float all = worth[0] + worth[1] + worth[2]; return all > 0 ? (done[0] + done[1] + done[2]) / all : 1; }
  Vec3 middle() const { return Vec3{float(lo.x + hi.x + 1), float(lo.y) * 2, float(lo.z + hi.z + 1)} * (.5f * kVoxel); }
};

struct Storm { const PowerDef* power = nullptr; Vec3 pos; UnitId owner = -1; int left = 0; float next = 0; };

// Things that happened, for the client to show and sound out. The simulation never reads these.
struct Fx {
  enum Type { Explosion, Impact, WallBreak, Collapse, CollapseDust, Muzzle, BeamLine, Lightning, Slash, Wave, Ring, Footfall, Splash, Spray, Shout, Damage, Heal, Down, Dashed, Launch, Shield, Spark, PropGone, Roar, Message, Alerted, Miss, Status, Note, Gust, Reaction, Cue, Show, LevelUp } type;   // Show: play the effect called text
  Vec3 pos, to;
  float size = 1;
  Color color;
  std::string text;             // lettering, a name, or the look of the power behind it
  UnitId unit = -1;
  std::vector<RemovedVoxel> voxels;  // WallBreak: an even sample of what came out
  int count = 0;                // WallBreak: how many voxels came out, and unit is whoever did it: the city sends them the bill
};

enum class Outcome { Playing, Won, Lost };

// Global team formation presets toggled from the battle HUD.
enum class Formation : uint8_t { Free, StayClose, SpreadOut, Grounded };

struct FormationConfig {
  float stayCloseMax = 7.5f;   // 3..20 m: max drift from team/fight before regrouping
  float spreadOutMin = 8.5f;   // 3..24 m: min separation between allies in Spread Out
  void reset() { *this = FormationConfig{}; }
};

struct SpawnEntry {
  std::string unit;
  int count = 1;
};

// Rumble Room / Battle Room game modes.
enum class BattleMode : uint8_t {
  Skirmish,  // Staged scenario on the selected map (bank job, bay fleet, or wilds camp)
  Action,    // Escalating wave survival with full hero HP & Energy restore between waves
  IronMan,   // Hardcore wave survival with NO healing or energy recovery between waves
  Race,      // Time trial: capture 5 guarded checkpoints across the map against the clock
  Sandbox    // Custom battle & free roam with hand-picked enemy spawns and map seed
};

struct BattleRoomConfig {
  BattleMode mode = BattleMode::Skirmish;
  int theme = 0;          // 0: Mixed, 1: Syndicate, 2: Mecha, 3: Bosses, 4: Creatures
  bool harbour = false;
  std::vector<SpawnEntry> customSpawns;
  // Action / Iron Man wave escalation curve tuners.
  int startWave = 1;      // 1..15: starting wave number
  float waveScale = 1.0f; // 0.5..2.5: enemy count multiplier per wave
  int bossEvery = 3;      // 0 (Off) or 1..6: spawn a boss every N waves
  int midBossWave = 6;    // 2..12: wave when Supervillain bosses unlock
  int apexWave = 9;       // 0 (Never) or 3..15: wave when Kaiju / Apex threats unlock
  bool scaleToSquad = true;  // scale wave count to active squad size (1..4 heroes)
  void resetWaveCurve() {
    startWave = 1;
    waveScale = 1.0f;
    bossEvery = 3;
    midBossWave = 6;
    apexWave = 9;
    scaleToSquad = true;
  }
};

// Global live-adjustable gameplay tuners (configured in Options -> Difficulty).
struct DifficultyConfig {
  float heroDamage = 1.0f;       // 0.25..3.0  damage dealt by heroes & allies
  float heroToughness = 1.0f;    // 0.50..3.0  divides damage taken by heroes & allies
  float enemyDamage = 1.0f;      // 0.25..3.0  damage dealt by enemies
  float enemyToughness = 1.0f;   // 0.50..3.0  divides damage taken by enemies
  float knockback = 1.0f;        // 0.25..2.5  global launch & knockback force scale
  float destruction = 1.0f;      // 0.25..2.5  building & prop destruction force scale
  float bleedOutScale = 1.0f;    // 0.35..3.0  scales downed hero bleed-out timer (1.0 = 30s)
  float xpScale = 1.0f;          // 0.50..3.0  hero XP progression speed
  void reset() { *this = DifficultyConfig{}; }
};

class Game {
 public:
  Game(const Defs& defs, std::unique_ptr<CombatRules> rules, uint32_t seed, MapSpec map = {});

  void command(const Command& c);
  void tick();

  UnitId spawn(const std::string& defId, Team team, Vec3 pos, float yaw = 0, CombatId combat = -1);
  Unit* unit(UnitId id) { return id >= 0 && id < int(units.size()) && units[size_t(id)].active ? &units[size_t(id)] : nullptr; }
  const Unit* unit(UnitId id) const { return id >= 0 && id < int(units.size()) && units[size_t(id)].active ? &units[size_t(id)] : nullptr; }
  const Vitals& vitals(const Unit& u) const { return u.vitals; }
  const PowerDef* slotPower(const Unit& u, int slot) const;   // Q W E R
  const PowerDef* basicPower(const Unit& u) const;
  bool canSee(const Unit& u, const Unit& other) const;
  void setHeight(Unit& u, float height);
  std::vector<Fx> takeFx() { return std::exchange(fx_, {}); }
  uint64_t checksum() const;

  World world;
  const Defs& defs;
  std::unique_ptr<CombatRules> rules;
  std::vector<Unit> units;            // indexed by UnitId
  std::vector<Projectile> projectiles;
  std::vector<FallingPiece> falling;
  std::vector<Storm> storms;
  std::vector<std::unique_ptr<Object>> objects;   // held or in flight
  std::vector<Volley> volleys;
  Rng rng;
  float time = 0;
  int tickCount = 0;
  DifficultyConfig difficulty;
  FormationConfig formationConfig;
  Formation formation = Formation::Free;
  bool autoRescue = false;

  // mission.cpp
  void startMission(const std::vector<std::string>& heroes = {});  // unit ids; empty for the usual four
  void startHarbour(const std::vector<std::string>& heroes = {});   // harbour.cpp: a fight on and under the water
  void startWilds(const std::vector<std::string>& heroes = {});   // wilds.cpp: a camp and a monster in open country
  // story.cpp: the chapters of Defs::story. stage is the chapter.
  void startStory(const std::vector<std::string>& heroes = {}, int chapter = 0, float playedAlready = 0, uint32_t clean = 0);
  uint32_t storyClean = 0;              // a bit for each chapter won without a hero falling; the next ones ask for it
  bool inStory() const { return story_; }
  // training.cpp: one part of the tutorial in assets/data/lessons.txt, with the usual four.
  void startTraining(const std::string& part);
  bool inTraining() const { return training_; }
  LessonState lesson;
  size_t lessons() const { return course_.size(); }         // in this part; stage is the one being taught
  bool lessonOver() const { return doneFor_ >= 0; }          // and the next is about to begin
  float storyTime = 0;                  // seconds of story played, across saves
  std::string progress, radio, defeat;  // how the goal stands; the last thing said; why it was lost
  float radioAge = 0;
  struct Marker { Vec3 at; float radius = 3; bool guard = false; };   // guard: a place to keep enemies out of
  std::vector<Marker> markers;          // where to go
  std::vector<int> targets;             // props that have to be wrecked
  UnitId quarry = -1;                   // the one that must not get where it is going

  // team.cpp: levels, injuries, personalities and minions. Set record before start...(); settled goes up
  // when a battle or chapter has been written into it, and report says what changed.
  TeamRecord record{{}, {}, "none"};
  struct TeamNews { std::string unit, text; bool bad = false; };
  std::vector<TeamNews> report;
  int settled = 0;
  struct Speech { UnitId who; std::string text; float age = 0; float length() const { return 1.8f + float(text.size()) * .05f; } };
  std::vector<Speech> speech;           // what is being said now
  int standing() const;                 // heroes on their feet, minions not counted
  const Personality* temperOf(const Unit& u) const;
  void startCustom(const std::vector<std::string>& heroes, const std::vector<SpawnEntry>& enemies, bool harbour = false);
  void startBattleRoom(const std::vector<std::string>& heroes, const BattleRoomConfig& cfg);
  bool inBattleRoom() const { return battleRoom_; }
  BattleMode battleRoomMode() const { return brCfg_.mode; }
  // skirmish.cpp: a battle of the campaign, with both sides given; and who is left of them
  void startSkirmish(const Skirmish& s);
  // army.cpp: the player's squads in it. waiting: not here yet, and can be called in once nextCall is 0
  struct Squad { std::string name; std::vector<UnitId> ids; bool waiting = false; };
  std::vector<Squad> squads;
  float nextCall = 0;
  // Anything can be somebody else's: a person, a creature, or a machine with those in it. On the player's
  // side it fights as a minion and takes orders.
  void changeSides(UnitId id, Team to);
  Cover coverFor(Vec3 from, const Unit& target) const;   // what stops a shot from there, if anything does
  bool inSkirmish() const { return skirmish_ != nullptr; }
  SkirmishResult skirmishResult() const;
  // rebuild.cpp: damage that stays, and putting it right
  bool rebuilding() const { return skirmish_ && skirmish_->rebuild; }
  const Skirmish* skirmish() const { return skirmish_.get(); }
  std::vector<BuildSite> sites;
  std::string chosen;                   // what goes up on an empty lot, if it was decided here
  int chosenLot = -1;
  bool mayChoose() const { return rebuilding() && !skirmish_->offers.empty() && chosen.empty() && outcome == Outcome::Playing; }
  int siteAt(Vec3 p) const;             // the one there, or -1
  float skill(const Unit& u, Trade t) const;   // how good they are at it; 1 is anybody
  std::vector<int> lots;                // where the institution builds, by number of the building
  bool lotOpen(int i) const { return i >= 0 && i < int(lots.size()) && world.buildings[size_t(lots[size_t(i)])].kind == "lot"; }
  int lotAt(Vec3 p) const;              // the open one under that place, or -1
  Outcome outcome = Outcome::Playing;
  std::string objective;
  int stage = 0;
  float stageTime = 0;

  // city.cpp: people in the streets, traffic, police and the team's reputation (record.reputation).
  int cityLife = 2;                     // how busy the streets are: 0 empty, 1 quiet, 2 normal, 3 busy. Set before start...()
  bool cityAwake() const { return cityOn_; }
  CityTally tally;
  std::string headline;                 // the front page, once a battle or chapter is settled
  float regard() const { return skirmish_ && skirmish_->feared ? std::min(record.reputation, 12.f) : record.reputation; }   // what the city thinks of them here
  const Standing& standingNow() const { return defs.city.standing(regard()); }
  static Vec3 cornerAt(int corner);     // corners of the pavement: (crossing j * 5 + i) * 4 + south * 2 + east

  // physics.cpp
  struct BlastOptions { const PowerDef* power = nullptr; UnitId source = -1; Team team = Team::Villains; bool hurtsAll = false; float damage = 0; float strength = 1; const Object* with = nullptr; };
  void explode(Vec3 pos, float radius, float force, const BlastOptions& o);
  void launch(Unit& u, Vec3 velocity);
  void noise(Vec3 pos, float radius, UnitId by);
  bool underWater(const Unit& u) const;   // all of it: hard to see, and out of reach of most shots

  // carry.cpp
  Object* held(const Unit& u) const;
  bool canLift(const Unit& u, const Prop& p) const;
  bool canLift(const Unit& u, const Unit& machine) const;
  int nearestLiftable(const Unit& u, float range, float minTonnes = 0) const;   // index of a prop, or -1
  float throwRange(const Object& o) const;


  // machines.cpp
  const UnitDef* carFrom(const Prop& p) const;              // what somebody getting in would drive off in, or null
  bool mayBoard(const Unit& u, const UnitDef& machine) const;   // of a size and kind to get in at all
  bool putAboard(UnitId who, UnitId machine);   // in at once, with no walk to the door
  int freeSeats(const Unit& machine) const { return machine.def->seats - int(machine.riders.size()); }
  // Who to ask for: the driver of a machine, and anybody else themselves.
  const Unit* driver(const Unit* u) const { return u && !u->riders.empty() ? &units[size_t(u->riders[0])] : u; }
  const Unit* machineOf(const Unit& u) const { return u.aboard >= 0 ? &units[size_t(u.aboard)] : nullptr; }

 private:
  friend struct TestAccess;
  void emit(Fx f) { if (training_ && f.type == Fx::WallBreak && f.count > 0 && f.unit >= 0) did("break", f.unit); if (f.type == Fx::WallBreak && cityOn_) bill(f.pos, float(f.count) * kVoxelCost, f.unit); fx_.push_back(std::move(f)); }
  void shout(Vec3 at, const std::string& s, Color c, float size = 1) { if (!s.empty()) emit({Fx::Shout, at, {}, size, c, s}); }

  // movement.cpp
  void moveUnit(Unit& u);
  void moveGround(Unit& u, Vec3 wish);
  void moveAir(Unit& u, Vec3 goal, bool arrive, float speedScale);
  void moveThrown(Unit& u);
  void moveLeap(Unit& u);
  void moveDash(Unit& u);
  void separate();
  bool findRoute(const Unit& u, Vec3 goal, std::vector<Vec3>& out);   // ask only while pathsThisTick_ < 6
  bool steerTo(Unit& u, Vec3 goal, float closeEnough);   // true once there
  void treadThrough(Unit& u);
  void bargeTowards(Unit& u, Vec3 dir);
  void faceTowards(Unit& u, Vec3 p, float rate = 1);
  void setMove(Unit& u, Move m) { if (u.move == Move::Travel && m != Move::Travel) closeTrip(u, m == Move::Thrown && u.hardThrown); u.move = m; u.moveTime = 0; if (m != Move::Thrown) u.juggles = 0; }

  // travel.cpp
  bool startTrip(Unit& u, Vec3 goal, float closeEnough, bool anyDistance);   // false: go on foot
  void moveTravel(Unit& u);
  void closeTrip(Unit& u, bool cutShort);
  void endTrip(Unit& u, float rest);
  void travelLeap(Unit& u, const TravelStyle& s);
  void travelFlip(Unit& u, const TravelStyle& s);
  void travelSwing(Unit& u, const TravelStyle& s);
  void travelSurf(Unit& u, const TravelStyle& s);
  void travelTeleport(Unit& u, const TravelStyle& s);
  void travelSprint(Unit& u, const TravelStyle& s);
  void travelJet(Unit& u, const TravelStyle& s);
  void travelHover(Unit& u, const TravelStyle& s);
  void travelBurrow(Unit& u, const TravelStyle& s);
  void travelRoll(Unit& u, const TravelStyle& s);
  enum Touch { Clear = 0, Floor = 1, Wall = 2, Wet = 4 };
  int fly(Unit& u);                              // one tick of vel; stops at walls and floors
  void climbWall(Unit& u, const TravelStyle& s);
  void fallTowards(Unit& u, const TravelStyle& s);
  bool findAnchor(Unit& u, const TravelStyle& s, Vec3 hand);
  bool planLeap(Unit& u, const TravelStyle& s);
  void touchDown(Unit& u, const TravelStyle& s, float speed);   // a big body lands like a bomb
  void takeAim(Unit& u, float swimmable);
  bool followStreets(Unit& u);
  Vec3 weave(const Unit& u, Vec3 dir, float look, float easy = 0) const;
  float topAt(Vec3 p) const;
  bool roofed(const Unit& u, Vec3 p) const;      // something over its head
  bool dryLine(const Unit& u, Vec3 a, Vec3 b, float swimmable) const;
  void takeStride(Unit& u, float moved);         // footfalls, and whoever is under them

  // water.cpp
  void moveWater(Unit& u, Vec3 wish);
  bool steerWater(Unit& u, Vec3 goal, float closeEnough);
  void circleWater(Unit& u, Vec3 centre, float range);
  void disturbWater(Unit& u);
  bool shotMeetsWater(Projectile& b);
  void blastWater(Vec3 centre, float radius, float force);

  // orders.cpp
  void runOrders(Unit& u);
  void finishOrder(Unit& u) { if (!u.orders.empty()) u.orders.pop_front(); u.path.clear(); }
  bool engage(Unit& u, UnitId target);           // closes in and uses the basic attack
  void fireOnTheMove(Unit& u);                   // ranged units shoot while moving along queued paths
  bool runAutoRescue(Unit& u);                   // global Rescue toggle: aid fallen allies and civilians
  bool runFormation(Unit& u);                    // global Stay Close / Spread Out team spacing
  bool tryPower(Unit& u, const PowerDef& p, Vec3 at, UnitId target);
  float reach(const Unit& u, const PowerDef& p, const Unit* target) const;
  UnitId nearestEnemy(const Unit& u, float range, bool needSight) const;

  // powers.cpp
  void releasePower(Unit& u);
  void hitUnit(Unit* source, Unit& target, const PowerDef& p, Vec3 from, float strength, const Object* with = nullptr);
  void startAct(Unit& u, Act a, float length, Vec3 at);
  void applyCombatEvents();
  void tellRules();             // where everyone is, and back what state they are in
  Unit* fighter(CombatId id);
  void tickStorms();

  // flight.cpp
  void fireRound(Unit& u, const PowerDef& p, UnitId target, Vec3 at, int round);
  void tickVolleys();
  bool steerShot(Projectile& b);
  bool shotGoesOn(Projectile& b, Unit* struck);
  void comeBack(Projectile& b);
  void bounceOff(Projectile& b, float keep);

  // physics.cpp
  void tickProjectiles();
  void tickFalling();
  void damageProp(size_t i, float amount, UnitId by);
  void startFall(LoosePiece&& p);
  bool topple(FallingPiece& f);              // true when it is all down
  void crumble(FallingPiece& f);

  // carry.cpp
  bool grabProp(Unit& u, size_t i);
  bool grabWall(Unit& u, Vec3 at);               // a lump of a building or, if it is within reach and strength, its whole top
  bool grabStreet(Unit& u);
  Object& take(Unit& u, std::unique_ptr<Object> o);
  bool grabOrder(Unit& u, Order& o);             // true when finished
  bool throwOrder(Unit& u, Order& o);
  void letGo(Unit& u);
  void hurl(Unit& u, const PowerDef& p, Vec3 at);
  void swing(Unit& u, const PowerDef& p, Unit* target, Vec3 at);
  void smash(Vec3 at, float radius, float force, UnitId by);
  void tickObjects();
  void flyObject(Object& o);
  void land(Object& o);
  void wear(Object& o, float amount, UnitId by);
  bool findCover(Unit& u, const Unit& from, float range) const;   // cover.cpp
  bool findRoom(Unit& u, const Unit& from, float range) const;
  bool takeCover(Unit& u, const Unit& t, float range);
  void wearCover(const Cover& c, float force, UnitId by);
  bool useSurroundings(Unit& u, Unit& target);   // enemies reach for cars and walls too

  void knockProp(const Unit& by, size_t i, Vec3 vel, bool hard);   // sends a parked car on its way
  bool grabMachine(Unit& u, Unit& m);
  void dropMachine(Unit& m);                     // out of whoever's hands it is in

  // machines.cpp
  bool climbIn(Unit& u, Unit& m);
  void stepOut(Unit& u, Vec3 thrown = {});       // thrown: how hard, or nothing for the door
  void everyoneOut(Unit& m);
  void wreck(Unit& m);
  bool boardStep(Unit& u, UnitId machine);       // one tick of going there and getting in; true when finished
  bool boardOrder(Unit& u, Order& o);
  void heave(Unit& u, Unit& m, bool& done);
  bool driveTo(Unit& u, Vec3 goal, float closeEnough);
  void drive(Unit& u);
  bool crash(Unit& u, Vec3 at);                  // false when that stopped it
  void shoulder(Unit& u);                        // whoever and whatever is in front of it
  bool driveAt(Unit& u, Unit& t, const PowerDef* gun);
  UnitId spareMachine(const Unit& u, float range) const;
  void tickMachines();

  // wake.cpp
  void disturb(Unit& u);        // wind, water, broken glass and torn streets behind anything big or fast

  // team.cpp
  void applyCareer(Unit& u);
  void harden(Unit& u);
  void muster();
  void thinkMinion(Unit& u);
  bool followTemper(Unit& u);
  void tickTeam();
  bool say(const Unit& u, const char* when, float chance = 1, bool sure = false);   // sure: cuts a pause short
  void speak(UnitId who, const std::string& words);
  const Unit* anyHero(UnitId but = -1);
  void openWithTalk();
  void learn(Unit& u, float xp);
  void shareExperience(const Unit& fallen);
  bool pickPerk(Unit& u, int which);
  void settle(bool won);
  void mourn(const Unit& fallen);
  Rng chatter_;
  float quietUntil_ = 0, talkIn_ = 3.5f, idle_ = 0;
  int challenge_ = -1;                  // how experienced the other side is, from the team at the start
  const Talk* talk_ = nullptr;
  size_t talkAt_ = 0;
  std::vector<std::string> talked_;

  // city.cpp
  static constexpr float kVoxelCost = .0003f;   // millions of dollars for a block of a building
  void wakeCity(Vec3 scene, bool trouble);       // fills the streets, or tops them up; trouble: somebody there is hurt already
  void tickCity();
  bool thinkCitizen(Unit& u);                    // false: not one, think as usual
  void thinkWalker(Unit& u);
  void thinkCar(Unit& u);
  void thinkOfficer(Unit& u);
  void thinkPatrol(Unit& u);
  bool strollTo(Unit& u, Vec3 to, float speed);
  int nextCorner(Unit& u, bool away);
  void retire(Unit& u);                          // off the map, to come back as somebody new
  UnitId enter(const UnitDef& d, Vec3 pos, float yaw);
  UnitId spawnWalker(Vec3 clear, float gap);
  UnitId spawnCar(Vec3 clear, float gap);
  float roomAhead(const Unit& u, Vec3 way, float look, UnitId& who);   // metres of free road, and who ends it
  void bailOut(Unit& u);
  void callPolice(Vec3 scene);
  void tendHurt(Unit& u);
  void citizenDown(Unit& u);
  void bystander(Unit& u, Vec3 from, float k, UnitId by);
  void bill(Vec3 at, float millions, UnitId by);
  bool teamDid(UnitId by) const;
  void deed(const std::string& what, float times = 1);
  void heard(const Unit& u, const char* when, float chance = 1);
  void printHeadline(bool won);
  bool cityOn_ = false;
  std::vector<const UnitDef*> walkers_, motors_;
  std::vector<UnitId> breakers_;                 // by building: who last broke a piece out of it
  struct Caught { Vec3 pos; float at = 0; bool rubble = false; };
  std::vector<Caught> caught_;                   // where somebody will be found hurt, and when
  int citySpawned_ = 0, calls_ = 0;
  float heat_ = 0, refill_ = 0, crowdQuiet_ = 0;
  Vec3 scene_;

  // ai.cpp
  void think(Unit& u);
  void perceive(Unit& u);
  void tickMission();
  void tickHarbour();
  void tickWilds();
  void tickStory();
  void openChapter(int n);
  void countFoe(UnitId id);
  void restHeroes();
  void lose(const std::string& why);
  bool story_ = false, fell_ = false;
  StoryChapter now_;                    // the one being played, without what does not happen this time
  std::vector<UnitId> chapterFoes_;
  size_t waveAt_ = 0, lineAt_ = 0;
  float breach_ = 0, waveTime_ = 0, doneFor_ = -1;
  int targetCount_ = 0;
  void tickTraining();
  void openLesson(int n);
  void bringFoes(const Lesson& l);
  void did(const std::string& what, UnitId who = -1);   // who: counts only if they are a hero
  bool training_ = false;
  std::vector<Lesson> course_;
  std::vector<UnitId> casters_;
  int again_ = 0;
  UnitId patient_ = -1;
  void tickCustom();
  void tickBattleRoom();
  void spawnBattleWave();
  void placeRaceCheckpoints();
  void tickSkirmish();
  void placeArmy(Vec3 start, float yaw);
  Vec3 openGround(Vec3 at);
  void fieldSquad(size_t q, Vec3 at, float yaw, bool round);
  void callIn(size_t q, Vec3 to);
  void tickArmy();
  bool armyStands();
  float routed_ = 0, quiet_ = 0;
  void dressStreets(const Skirmish& s);           // rebuild.cpp: what stands here, and what is broken
  void breakBuilding(int i, int percent, Rng& r);
  void putUp(int i, const std::string& shape);
  void addSite(int i, const Volume& want, IVec3 lo, const std::string& name, bool fresh, int lost, float ready);
  void startRebuild();
  void tickRebuild();
  void mendStep(Unit& u, Order& o, bool& finished);
  void choose(const std::string& offer, int lot);   // lot -1: the first that is open
  void packUp();
  std::vector<std::pair<int, int>> scarsNow() const;
  std::vector<std::pair<int, int>> broken_;        // as the battle began: by building, the share gone
  std::vector<int> voxelsThen_;                    // and how many voxels each building had
  std::vector<std::pair<IVec3, Volume>> lotsThen_;  // each lot as it was when whole, with its surroundings
  float raidIn_ = 0;
  struct Group { size_t squad = 0; std::vector<std::string> who; };
  void sendGroup(const Group& g, Vec3 at, bool coming);
  std::vector<Group> groups_;           // still to come, from nextGroup_ on
  std::unique_ptr<Skirmish> skirmish_;
  std::vector<std::vector<UnitId>> theirSquads_;
  size_t nextGroup_ = 0;
  float nextIn_ = 5;
  Vec3 scene0_, entry_;                 // the place they fight over, and where the other side comes from
  UnitId brute_ = -1;
  bool harbour_ = false, wilds_ = false, custom_ = false, customHadEnemies_ = false;
  bool battleRoom_ = false;
  BattleRoomConfig brCfg_{};
  int brWave_ = 0, brKills_ = 0, brWaveTotal_ = 0, brRaceAt_ = 0;
  float brBetween_ = 0, brElapsed_ = 0;
  Vec3 brOrigin_{};
  std::vector<Vec3> brCheckpoints_;

  std::map<std::string, UnitDef> summoned_;   // creatures the rules call up that units.txt does not describe
  std::vector<Fx> fx_;
  std::vector<int> cellHead_, cellNext_;
  int nextPiece_ = 1, nextObject_ = 1;
  int pathsThisTick_ = 0, wakesThisTick_ = 0;
  std::vector<std::pair<size_t, UnitId>> propQueue_;
};

// Gives the heroes orders by itself. Call once a tick; next starts at 0. True if it thought this tick.
bool autoplay(Game& g, float& next);

}  // namespace neo
