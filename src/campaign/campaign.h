// The campaign: a hero institution, its rivals and a map, one night at a time. Strategy only. It knows no pictures and
// fights no battles itself: a battle the player's heroes are in is handed out as a Battle and comes back
// as a Result, and all others are settled here by strength and dice.
// What all campaigns share (factions, squads, projects, events) is in assets/data/campaign.txt. Each
// campaign_*.txt beside it is one scale: a city, a coast, the world. A "district" in here is one place on
// that map, whatever its size. Nothing in C++ asks which scale it is.
// Who the villains are, who works for whom and what the comic says is made up for each campaign by src/saga,
// and added to the rules as if it had been in the files. series.cpp plays that story.
// Same seed and same orders give the same campaign. docs/CAMPAIGN.md has the rules in plain words.
#pragma once
#include <algorithm>
#include <map>
#include <string>
#include <vector>
#include "campaign/institution.h"
#include "core/datafile.h"
#include "core/random.h"
#include "saga/saga.h"

namespace neo {

// ---- what there is, from campaign.txt ----
struct Troop {
  std::string id, name, text, faction;
  std::vector<std::string> units;                  // who turns up in a battle
  float cost = 10, strength = 5;
  int from = 0;                                    // rivals have it from this night on
  std::string needs;                               // the player needs this project first
  bool champion = false;                           // one of a kind: once beaten, gone for good
  std::string villain;                             // led by this one
  bool rides = false;                              // comes with a vehicle
  float upkeep = 1;                                // the next ones only change with what it has been given
  int grade = 0;
  bool swift = false;
  bool queen = false;                              // its people fall apart without it, see People::orphan
};
// What a squad can be given, and what it earns: army.txt. A squad that has some is one string all the same, such
// as "officers+rockets+veteran", and rules.troop() answers for it like for any other.
struct Kit {
  enum Slot { Weapons, Vehicle, Rank, Collar } slot = Weapons;   // Collar: fitted by the lab, never bought
  std::string id, name, text, needs, swap;         // needs: the player's project. swap: the unit some of them turn into
  std::vector<std::string> who, of, add;           // who: player, street, hidden or a faction. of: those who can be swapped
  int swaps = 0, from = 0, grade = 0;
  float cost = 0, strength = 0, upkeep = 0;
  bool swift = false;
};
// Another way to lead a campaign than with heroes.
struct Way { std::string id, name, text; std::vector<std::string> squads, done; int heroes = 4, most = 99, crews = 1; float funds = 0; std::vector<std::pair<std::string, float>> effects; };
// What a faction's members are, if not simply people. See peoples.cpp; every number does nothing at its default.
struct People {
  std::string id, name, marked;                    // marked: what a district is once they have been there for a while
  std::vector<std::string> likes;                  // kinds of map where it lives well
  float liked = 1, elsewhere = 1;                  // income there, and everywhere else
  float brood = 0;                                 // the chance each night that a district of its own raises a squad for nothing
  int nest = 3;                                    // up to so many, and more where the mark is deep
  float upkeep = 1;
  float salvage = 0;                               // funds for every squad that was lost where it won
  float orphan = 1;                                // strength while it has no queen
  int heir = 8;                                    // nights until there is another
  float shore = 1, inland = 1;                     // strength by the sea, and away from it
  bool swims = false;                              // attacks from any shore to any other
  float spread = 0;                                // the chance each night that the mark deepens where it rules
  float hold = 0, sour = 0;                        // for each step of it: strength there, and income lost for anybody else
};
struct Faction {
  std::string people;                              // a People by id; empty for plain ones
  bool house = false; Path belief = Path::None;    // another institution like the player's: it builds, mends and is given names, and leans this way
  std::string id, name, motto, text, trait, home;
  std::string habitat;                             // what its places look like, in habitats.txt; empty for a human city
  Color color;
  bool street = false, hidden = false;             // a street gang; a mastermind's own army, which is not there at first
  std::string role;                                // team: a hero institution like the player's; hireling: works for a price; or nothing
  std::vector<std::string> deals;                  // what it offers, see deals.txt
  int bids = 0;                                    // the chance in % that the villains buy it, when they try
  float greed = 1, daring = 1, preach = 1, thrift = 1, grit = 1, mend = 0;   // income, readiness to attack, influence, price of troops, strength in a fight, share of lost squads that come back
};
struct District {
  std::string id, name, text, map = "city";        // map: a Biome by name
  std::string habitat;                             // who built it, if not people; empty for its home faction's, if any
  float x = 0, y = 0, income = 8, sparks = 0;
  std::vector<std::string> near;
  std::string landmark, landmarkText;              // those with one count towards winning
  std::string guards;                              // troops that hold it when nobody owns it, as "a, b"
  std::string shape;                               // what its landmark looks like on the map, see warmap/model.cpp
  bool snow = false;                               // white ground
  bool coast = false;                              // by the sea, though its map is another kind
  float size = 12.5f;                              // how far its ground reaches on the map
};
// Something on nobody's side that wakes up, walks the map and wrecks what it finds. The bigger the
// campaign, the more there are and the bigger they get.
struct Threat {
  std::string id, name, unit;                      // unit: who turns up in a battle
  std::string omen, arrival;                       // the news when it stirs, and when it is there
  std::string land;                                // the district where it comes ashore
  int from = 6;                                    // the night it stirs on a calm campaign; it arrives two nights later
  float strength = 62, reward = 12;                // for the dice; sparks for whoever beats it
  int grade = 0;                                   // hardened by this much more than the rivals
  int grows = 0;                                   // and by one more for every this many nights it is left alone; 0 for never
  float height = 12;                               // on the map
  Color glow = rgb(0x2fa090);
};
// The story's people, and what they say when. The gaps in it are filled in at the time.
struct Villain { std::string id, name, unit, title; Words says; };
// Who answers to whom: gangs (and now and then one of the old outfits) to a lieutenant, and the lieutenant
// to a mastermind. What they are all working on is the plot, which takes a step every few nights.
struct Chain {
  std::string id, army, lieutenant, mastermind;    // a faction, and two troops that are also villains
  std::vector<std::string> gangs;
  std::string plot, aim;
  int every = 4, recruits = 0;                     // nights between steps, and soldiers each brings
  std::vector<Effect> effects;                     // on the player
  std::vector<std::string> steps;                  // the news of it
};
struct Project { std::string id, name, text, school; int level = 1; float cost = 10; std::vector<Effect> effects; std::string wing; Path path = Path::None; int needs = 0; };   // wing: of the headquarters, which has to stand; path and needs: points on that scale
struct Operation { std::string id, name, text, needs, at; float cost = 5; std::vector<Effect> effects; };   // at: own, rival, any or nothing for the whole city
struct Site { std::string id, name, text; std::vector<Effect> effects; };
struct Happening {
  struct Choice { std::string label, text; std::vector<Effect> effects; };
  std::string id, title, text;
  int from = 1;
  std::vector<Choice> choices;
  Path stand = Path::None;                         // only for an institution that has gone this way
  std::string team;                                // a flashpoint with this faction, while it is there
};
// Trade, jobs and friends: relations.cpp. Any faction can offer any deal.
struct Deal { std::string id, name, text; int nights = 0, regard = -30, scandal = 0; std::vector<Effect> effects, nightly; };
struct Mission { std::string id, title, text, foes, good, bad; float strength = 20; int nights = 2, from = 1; std::vector<Effect> win, lose; std::string prey; };   // prey: a giant to take alive, asked for at the lab
// What a campaign is about: switches over what the scale says, from presets.txt.
struct Preset {
  enum Goal { Ladders, Unity, None, Escape } goal = Ladders;   // every ladder broken; every other hero institution a friend or gone; no end; off the planet in time
  int countdown = 0, firstCollapse = 8, enough = 30;   // Escape: nights until the planet is gone, the night the first place goes, and the share of people (%) that has to get away
  std::string id, name, text;
  int chains = -1, finale = -1, teams = -1, hirelings = -1, nations = -1;   // -1: as the scale has it, or as many as fit
  bool takeover = true;                            // somebody can win by holding landmarks
  float friction = 1;                              // how fast hero institutions fall out, or make up
  int rivals = 1;                                  // the least there have to be
};
// A piece of the ship that takes everybody away: presets.txt, played by escape.cpp.
struct ArkPart {
  std::string id, name, text;
  float funds = 30, sparks = 10;
  int nights = 3, landmarks = 1;                   // nights to build, and landmarks that have to be held to start
};
// The laboratory: lab.cpp, with lab.txt.
struct Sample { std::string id, name, text, from, source, grows; int chance = 50, risk = 0; };
struct Bench { std::string wing; float funds = 0, sparks = 0; int nights = 2, stability = 80, budget = 100; };
struct CampaignRules {
  std::vector<Sample> samples;
  Bench people_bench, creature_bench;
  std::string rogue;                               // the squad a failed neohuman turns into
  const Sample* sample(const std::string& id) const;
  std::vector<ArkPart> ark;                        // in the order they are built
  std::string id, scale = "City", name = "Campaign", text;   // scale: what the button says
  std::string blurb;                               // what this scale means, in a line
  std::string city = "the city";                   // its name
  std::string place = "district", places = "districts", area = "the city";   // what to call things at this scale
  std::string look = "city";                       // how the map is built: city, region or world
  int order = 1;                                   // among the scales
  int landmarksToWin = 7;                          // that draw a mastermind out
  int takeover = 9;                                // landmarks that win it for the other side
  int chains = 1;                                  // ladders of villains
  bool finale = false;                             // something bigger comes once they are beaten
  int clues = 9;                                   // that lead to a lieutenant
  int patience = 12;                               // nights a mastermind waits after losing one
  // ---- how hard the scale is, before any mood ----
  int grade = 0;                                   // rivals are this much more hardened
  int ahead = 0;                                   // and this many nights ahead with their squads
  int guards = 0;                                  // more squads that a rival's landmark raises
  float riches = 1;                                // what rivals earn
  int mostHeroes = 8;                              // lockers at home
  float funds = 0, sparks = 0;                     // more to begin with, for the player
  std::vector<Threat> threats;
  std::vector<Faction> factions;                   // the first is the player's
  std::vector<District> districts;
  std::vector<Troop> troops;
  std::vector<Project> projects;
  std::vector<Kit> kits;
  std::vector<Way> ways;
  const Kit* kit(const std::string& id) const;
  const Way* way(const std::string& id) const;
  const Troop* outfit(const std::string& id) const;
  std::string withKit(const std::string& squad, const Kit& k) const;   // the squad with it, in place of what was in that slot
  bool fits(const Kit& k, const std::string& squad, int faction) const;
  mutable std::map<std::string, Troop> outfits;    // squads with equipment, made when first asked for
  std::vector<Operation> operations;
  std::vector<Site> sites;
  std::vector<Happening> happenings;
  std::vector<Deal> deals;
  std::vector<People> peoples;
  std::vector<Mission> missions;
  std::vector<Preset> presets;
  Preset preset;                                   // the one being played, already applied to the numbers above
  std::vector<Work> works;                         // the institution, as the next two
  std::vector<Wing> wings;
  std::vector<Stand> stands;
  std::vector<Need> needs;                         // kNeeds of them
  const Work* work(const std::string& id) const;
  const Wing* wing(const std::string& id) const;
  std::vector<Villain> villains;
  std::vector<Chain> chainsIn;                     // of this campaign
  std::vector<std::string> cast;                   // the rivals in this campaign
  std::string us, base;                            // the player's side and its home, as in Side
  std::vector<DataBlock> data, book, made;         // what it was read from; the writer's book; what was made up for this campaign
  std::vector<std::vector<int>> links;             // by district: who is next door, both ways
  int district(const std::string& id) const;       // -1 if there is none, as in the next one
  int faction(const std::string& id) const;
  const Troop* troop(const std::string& id) const;
  const Project* project(const std::string& id) const;
  const Operation* operation(const std::string& id) const;
  const Site* site(const std::string& id) const;
  const Villain* villain(const std::string& id) const;
  const Deal* deal(const std::string& id) const;
  const People* people(const std::string& id) const;
  const Mission* mission(const std::string& id) const;
  int threat(const std::string& id) const;
  std::string words(std::string s) const;          // "district" and "the city" as they are called at this scale
};
// The shared data, and the data of one scale, which adds to it. A block there with the same id as a shared
// one changes only the keys it names.
std::vector<Effect> readEffects(const std::string& s, const std::string& where, std::vector<std::string>& errors);
bool readArmy(const DataBlock& b, CampaignRules& r, std::vector<std::string>& errors);   // army.cpp. False: not a block of this kind
bool readPeople(const DataBlock& b, CampaignRules& r, std::vector<std::string>& errors);   // peoples.cpp
void checkArmy(const CampaignRules& r, std::vector<std::string>& errors);
CampaignRules readCampaign(const std::vector<DataBlock>& shared, const std::vector<DataBlock>& scale, std::vector<std::string>& errors);
CampaignRules readRules(std::vector<DataBlock> data, std::vector<std::string>& errors);
// The same scale with villains of its own, made up from the seed; and with those of a save.
// Who the player leads. Texts say {us} and {base} for it. It is kept with what was made up for the campaign.
struct Side {
  static constexpr size_t kLongest = 24;
  std::string name = "The Beacon Institute", base = "Beacon House";
  Color color = rgb(0x3a86e0);
  std::string us() const;                          // the name inside a sentence
  void tidy();                                     // only what a file and a screen can take; the usual name for an empty one
};
CampaignRules castRules(const CampaignRules& scale, uint32_t seed, int rivals, std::vector<std::string>& errors, const std::string& preset = "", const Side& side = {});
CampaignRules withMade(const CampaignRules& scale, const std::vector<DataBlock>& made, std::vector<std::string>& errors);
CampaignRules withPreset(CampaignRules scale, const std::string& preset);   // the first one for a name there is none of
struct Defs;
// Gives the made-up people of this campaign to the game, so that they can be spawned and drawn.
bool enlist(Defs& defs, const CampaignRules& rules, std::vector<std::string>& errors);
// All there are: campaign.txt and every campaign_*.txt in the folder, smallest scale first.
bool readInstitution(const DataBlock& b, CampaignRules& r, std::vector<std::string>& errors);   // false: not a block of this kind
std::vector<Effect> readEffects(const std::string& s, const std::string& where, std::vector<std::string>& errors);
std::vector<CampaignRules> readCampaigns(const std::string& folder, std::vector<std::string>& errors);

bool readLab(const DataBlock& b, CampaignRules& r, std::vector<std::string>& errors);   // lab.cpp
void checkLab(CampaignRules& r, std::vector<std::string>& errors);
constexpr float kHuntCost = 6;                     // sparks, to track a giant down

// ---- how one campaign stands ----
constexpr int kPlayer = 0, kNobody = -1, kThreat = -2;
constexpr int kMostLots = 3, kPatience = 7;
constexpr int kMostSquads = 8, kMostInfluence = 10, kMostFort = 2, kHeroesPerBattle = 6, kBelieves = 3, kMostCrews = 3;
constexpr size_t kCompany = 4;                     // so many squads can catch a villain without a hero

// What a district's work crews do, for whichever faction has them there.
enum class Job : uint8_t { Earn, Build, DigIn };
constexpr int kDeepest = 5;                        // steps of a mark
struct DistrictState {
  int owner = kNobody;
  std::vector<std::string> squads;                 // troop ids of whoever owns it
  int believer = kNobody, influence = 0;           // whose side its people are on, and how firmly: 0 to 10
  int unrest = 0;                                  // 0 to 100, a share of the income lost
  int fort = 0;
  std::string site; bool found = false;            // hidden until somebody searches
  int seen = 0;                                    // the night the player last saw who is here
  std::vector<std::string> remembered;             // and what was there then
  int rememberedOwner = kNobody;
  int crews = 0;                                   // workers, see army.cpp
  Job job = Job::Earn;
  // institution.cpp
  int damage = 0;                                  // 0 to 100, what the fighting has broken
  std::vector<Scar> scars;                         // which buildings, where a battle was fought for real
  std::vector<std::string> lots;                   // what stands on each; nothing yet on an empty one. At somebody's home the first is the headquarters
  std::vector<int> ground;                         // which building of the streets each was, where a battle cleared one away; else -1
  std::string plan;                                // what is going up, and where
  int lot = 0;
  // needs.cpp
  int people = 50;                                 // 0 to 100: how full it is
  // peoples.cpp
  int mark = 0, marker = -1;                       // how far it has changed, up to kDeepest, and for whom
  int waited = 0;                                  // nights its people have asked in vain
  int raised = 0;                                  // how far that is, 0 to 100
  // escape.cpp: places that are about to go, or are gone for good, and who still waits there to get away
  bool cracking = false, gone = false;
  float souls = 0;
};
// Squads on their way without a hero, until the night begins.
struct March { int from = -1, to = -1; std::vector<std::string> squads; };
// What a hero does tonight. Move goes anywhere that is joined up with theirs by your own districts, or next
// door (two away for the quick), and fights whoever is there.
enum class Task : uint8_t { Guard, Move, Rally, Search, Rest, Rebuild, Mission };   // Mission: a job, wherever it is
struct HeroState {
  std::string unit;
  int at = 0;
  Task task = Task::Guard;
  int to = -1;
  bool bring = false;                              // the squads there come along
  int away = 0;                                    // nights until they can be used again
  int level = 1;                                   // kept up to date by the screen, as the next one
  bool quick = false;                              // flies or runs: two districts a night
  std::string name;                                // for the comic; the screen fills it in, as the two above
};
// A faction that is an institution: the player's, and any other with Faction::house. See institution.cpp.
struct House {
  std::vector<std::string> wings;                  // of the headquarters
  std::string wing;                                // going up; its progress is DistrictState::raised at home
  int sway[kPaths] = {0, 0, 0};                    // points for each way
  std::string stand;                               // what people call it, a Stand by id, or nothing yet
  std::string path;                                // and the way that is: future, kin, rule or nothing
  std::string belief;                              // what the player founded it on, if they said: a small push
};
struct FactionState {
  House house;
  bool in = false;                                 // takes part
  float funds = 0, sparks = 0;
  int truce = 0, grudge = 0;                       // nights left
  int asleep = 0;                                  // nights it cannot attack
  int mourning = 0;                                // nights until it has a queen again
  std::vector<std::string> champions;              // those already sent out
  int chain = -1;                                  // whose ladder it is on
  bool known = false;                              // and whether the player knows
  float regard = 0;                                // what it thinks of the player, -100 to 100
  int until = 0;                                   // hired by that ladder up to this night; 0 for good
  bool friendly() const { return regard >= kFriend; }
  bool hostile() const { return regard <= -kFriend; }
  static constexpr float kFriend = 40;
};
struct DealState { std::string id; int faction = 0, until = 0, kept = 0; };   // kept: squads of that kind the player had already, and keeps
struct MissionState { std::string id; int at = 0, until = 0; std::vector<std::string> squads; };   // who is there
// How far one ladder of villains has been climbed.
struct ChainState {
  enum Stage { Hidden, Lieutenant, Gap, Mastermind, Broken } stage = Hidden;   // Gap: the lieutenant has fallen, and nobody has taken over yet
  float clues = 0;
  int since = 0;                                   // the night this stage began
  int lair = -1;                                   // the district
  bool turned = false;                             // the lieutenant changed sides
  int grudge = 0;                                  // times they have beaten the team
};
struct ComicIssue { int number = 1, night = 1; Issue what; };
struct ThreatState {
  enum Stage { Asleep, Stirring, Awake, Gone } stage = Asleep;
  int at = -1, night = 0;                          // night: when it stirs
  float health = 1;
  bool here(int district) const { return stage == Awake && at == district; }
};

struct Battle {
  int at = -1;
  int attacker = kPlayer, defender = kNobody;      // kNobody is the locals. With a threat, that is the other side
  int from = -1;
  int threat = -1;                                 // which one, if it is one
  std::vector<std::string> ours, theirs;           // squads
  std::vector<int> heroes;                         // indices into CampaignState::heroes
  int fort = 0;                                    // ours or theirs, whoever defends
  int grade = 0;                                   // how hardened they are
  int friends = 0;                                 // the last so many of ours are somebody else's, and go home afterwards
  std::string mission;                             // a job, which is not about who owns the place
  bool defending() const { return attacker != kPlayer; }
};
struct Result {
  bool won = false;
  std::vector<bool> oursLeft, theirsLeft;          // by squad
  std::vector<bool> heroDown;                      // by place in Battle::heroes
  int saved = 0;                                   // people helped
  float damage = 0;                                // millions, done by the team
  float threatHealth = 1;                          // what is left of it when it was not beaten
  bool fought = false;                             // for real, so that the next one knows
  std::vector<Scar> scars;                         // how the streets look now
};

struct Attack { int faction = kPlayer, from = -1, to = -1; std::vector<std::string> squads; std::vector<int> heroes; int threat = -1; std::string mission; };
struct News { std::string text; int tone = 0, at = -1; };   // tone: 1 good, -1 bad, 0 neither
enum class Phase : uint8_t { Orders, Battle, Won, Lost };

// What is growing at the lab, and who has woken up and waits to be given a face by the screen.
struct Vat { std::vector<std::string> samples; int left = 0; bool creature = false, forced = false; };
struct Subject { std::vector<std::string> samples; int seed = 0; bool quirk = false; };
struct CampaignState {
  std::vector<std::string> samples;                // one entry for each jar
  Vat vat;
  std::vector<Subject> subjects;
  uint32_t seed = 1;
  int night = 1, rivals = 4, daring = 1;           // daring: 0 calm, 1 tense, 2 grim
  int grip = 0;                                    // mornings in a row that the other side has had enough landmarks to win
  Phase phase = Phase::Orders;
  uint64_t dice = 1;
  std::vector<DistrictState> districts;
  std::vector<FactionState> factions;
  std::vector<HeroState> heroes;
  std::vector<ThreatState> threats;                // one for each in the rules
  std::vector<ChainState> chains;                  // the same
  std::vector<ComicIssue> issues;                  // of the comic, so far
  int read = 0;                                    // how many of them have been looked at
  int ark = 0, arkLeft = -1;                       // parts of the ship that are done, and nights left on the one being built (-1: none)
  float aboard = 0, perished = 0;                  // people on board, and those who were not in time
  std::vector<DealState> deals;                    // that are still running
  std::vector<MissionState> missions;              // on offer
  int flashed = 0;                                 // the night of the last flashpoint
  std::vector<std::string> beats;                  // parts of the story that come only once
  std::vector<std::string> done;                   // projects
  std::string project;                             // the one being worked on
  float work = 0;
  std::string happening;                           // waiting for an answer
  std::vector<std::string> told;
  std::vector<std::string> spent;                  // operations used tonight
  int scan = 0;                                    // nights everything can be seen
  std::vector<Attack> pending;                     // still to happen tonight
  Battle battle;                                   // in Phase::Battle, the one that waits
  std::string way;                                 // how it is led: a Way, or empty for heroes
  std::vector<March> marches;
  std::vector<News> news;                          // of the night that just ended
  std::string ending;                              // why it was won or lost
  int won = 0, lost = 0;                           // battles of the player's heroes
  std::vector<std::string> rested;                 // units whose injuries healed a little last night, for the screen to write down
};

class Campaign {
 public:
  explicit Campaign(const CampaignRules& r) : rules(r) {}
  CampaignRules rules;                             // its own copy, so that a campaign of another scale can take its place
  CampaignState s;

  // moreSparks: brought along from a campaign won at a smaller scale.
  // Casts new villains first, which are then in `rules`: enlist() them before a battle.
  void begin(uint32_t seed, int rivals, int daring, const std::vector<HeroState>& team, float moreSparks = 0, const std::string& way = {}, const std::string& preset = {}, const Side& side = {});
  Side side() const { return {rules.factions[kPlayer].name, rules.base, rules.factions[kPlayer].color}; }
  bool started() const { return !s.districts.empty(); }

  // ---- the player's turn ----
  bool setTask(int hero, Task t, int to = -1);     // false when that is not possible
  std::vector<int> reach(int hero) const;          // districts a hero can get to tonight
  const char* whyNot(const Troop& t, int at) const;   // nullptr when the player can hire it there
  bool hire(const std::string& troop, int at);
  bool dismiss(int at, size_t squad);
  // army.cpp: squads by themselves, what they carry, and the workers.
  std::vector<int> marchReach(int from, bool swift) const;
  bool swift(const std::string& squad) const { const Troop* t = rules.troop(squad); return t && t->swift; }
  bool march(int from, const std::vector<size_t>& squads, int to);   // to their own district calls them back
  std::vector<int> bound(int at) const;            // for each squad there, where it goes tonight, or -1
  float kitCost(const Kit& k) const { return k.cost * (1 - has("thrift") / 100); }
  const char* whyNotKit(const Kit& k, int at, size_t squad) const;
  bool giveKit(const std::string& kit, int at, size_t squad);
  float crewCost(int at) const { return 12.f + 6.f * float(s.districts[size_t(at)].crews); }
  const char* whyNotCrew(int at) const;
  bool hireCrew(int at);
  // Anybody can work for somebody else: a captured beast, hired troops, a squad that has had enough. It goes
  // to its new side's home and fights, costs and trains like the rest there.
  bool handOver(int at, size_t squad, int to);
  bool setJob(int at, Job j);
  int crewWork(int at, Job j) const { const DistrictState& d = s.districts[size_t(at)]; return d.owner >= 0 && d.job == j ? d.crews : 0; }
  int crowd(int at) const;                         // unrest a night from more soldiers than people like to see
  float supply() const;                            // what every squad of yours costs more, because there are so many
  float upkeepOf(const std::vector<std::string>& squads) const;
  const Way* way() const { return rules.way(s.way); }
  int beds() const { const Way* w = way(); return w ? std::min(lockers(), w->most) : lockers(); }
  const char* whyNotFort(int at) const;
  bool fortify(int at);
  float fortCost(int at) const { return 30.f + 30.f * float(s.districts[size_t(at)].fort); }
  float recruitCost() const { return std::max(3.f, (4.f + 2.f * float(s.heroes.size())) * (1 - has("welcome") / 100)); }   // sparks
  bool recruit(HeroState h);
  bool study(const std::string& project);          // work on this one
  bool canStudy(const Project& p) const;
  std::string whyNotStudy(const Project& p) const;   // empty when they can start
  const char* whyNot(const Operation& o, int at) const;
  bool operate(const std::string& operation, int at);
  float truceCost(int faction) const;
  // institution.cpp. Works stand in districts, wings at the headquarters.
  // All of them are for the player's unless another faction is named.
  House& house(int f = kPlayer) { return s.factions[size_t(f)].house; }
  const House& house(int f = kPlayer) const { return s.factions[size_t(f)].house; }
  Path stand(int f = kPlayer) const { return pathFrom(house(f).path); }
  const Stand* standing(int f = kPlayer) const;    // null while it has no name yet
  float trust(int f = kPlayer) const;              // 0 to 1: how firmly the map believes in it
  float apart(int a, int b) const;                 // 0 to 1: how far two of them are from seeing things the same way
  const char* whyNotFound() const;
  bool found(Path p);                              // the first nights only: what it is founded on
  int home(int f = kPlayer) const { return rules.district(rules.factions[size_t(f)].home); }
  const char* whyNot(const Work& w, int at, int f = kPlayer) const;
  bool plan(const std::string& work, int at, int f = kPlayer, int lot = -1);   // on the first empty lot unless one is named
  bool tearDown(int at, int lot);
  int freeLot(int at) const;                       // or -1
  bool has(int at, const std::string& work) const;
  // plan() pays, and the building starts.
  const char* whyNot(const Wing& w, int f = kPlayer) const;
  bool raise(const std::string& wing, int f = kPlayer);
  bool building(int at) const { const DistrictState& d = s.districts[size_t(at)]; return !d.plan.empty() || (d.owner >= 0 && at == home(d.owner) && !house(d.owner).wing.empty()); }
  bool works(int at) const { return s.districts[size_t(at)].damage < 60; }   // what was built here does, unless it lies in ruins
  float wear(int at) const;                        // what damage leaves of the income, and works add to it
  void clearLot(int at, int building);
  float upkeep(int f) const;
  // needs.cpp
  int wants(int at, int need) const;
  int gets(int at, int need) const;
  float patience(int at) const;                    // what being ignored does, times this
  int ask(int at) const;                           // the need its people ask for, or -1
  bool answers(const Work& w, int at) const;       // would be just that
  const std::string& plea(int at) const;           // in their words
  float mendRate(const HeroState& h) const { return (14.f + 2.f * float(h.level)) * (1 + has("mend") / 100); }   // damage a hero puts right in a night
  const char* whyNotRebuild(int at) const;         // going down there in person, once a night
  std::vector<int> crewAt(int at) const;           // heroes who can
  std::vector<std::string> raid(int at) const;     // squads that come to spoil it; empty when nobody does
  void rebuilt(int at, const Rebuilt& r);          // how that went
  int lockers() const { return rules.mostHeroes + int(has("lockers")); }
  std::string rank() const;                        // what the headquarters amounts to
  const char* whyNoTruce(int faction) const;
  bool makeTruce(int faction);
  void answer(size_t choice);                      // to the happening
  const char* whyNoDeal(int faction, const Deal& d) const;
  bool strike(int faction, const std::string& deal);   // a deal
  float annexCost(int faction) const;
  const char* whyNoAnnex(int faction) const;
  bool annex(int faction);                         // everything it has becomes the player's

  void endNight();                                 // on to the first battle, or the next night
  // While phase is Battle: how it went. settle() lets the dice decide.
  void finish(const Result& r);
  void settle();
  void retreat();                                  // gives the district up without a fight

  // ---- the laboratory (lab.cpp) ----
  bool labStands() const;
  int sampleRoom() const;
  int mostInMix() const;
  int sampleCount(const std::string& id) const;
  bool wild(const std::string& squad) const;       // creatures all through, which a collar fits
  static bool collared(const std::string& squad);
  int stability(const std::vector<std::string>& mix, bool creature, bool forced) const;   // % that all goes well
  const char* whyNotBrew(const std::vector<std::string>& mix, bool creature, bool forced) const;
  bool brew(std::vector<std::string> mix, bool creature, bool forced);
  bool adopt(size_t subject, HeroState h);         // the screen has made them a body: they join the team
  const char* whyNotHunt() const;
  std::string huntNext() const;                    // the mission, or nothing
  bool hunt();
  void gain(const std::string& from, int at);      // a sample, if luck and room allow
  bool takeAlive(const std::string& squad, int at, bool giant);
  void spoils(const Battle& b, std::vector<std::string>& beaten);   // removes those taken alive
  void labNight();

  // ---- looking ----
  int threatAt(int district) const;                // which one is there, or -1
  std::string who(const Battle& b) const;          // the other side by name, as it starts a sentence
  std::string unclaimed(const std::vector<std::string>& squads, bool start) const;   // what to call a side with no faction
  bool visible(int district) const;
  bool counts(int district) const;                 // a landmark counts for its owner once the people there believe in them
  int landmarks(int faction) const;                // those that count
  int landmarksOf(int chain) const;                // and those of everybody on that ladder
  bool allied(int a, int b) const;                 // neither fights the other
  bool knownAs(int faction, int chain) const;      // the player knows it is on that ladder
  bool outsider(int f) const { return f > kPlayer && !rules.factions[size_t(f)].role.empty() && s.factions[size_t(f)].chain < 0; }   // a team or hirelings, on nobody's ladder
  bool team(int f) const { return f > kPlayer && rules.factions[size_t(f)].role == "team"; }
  bool peace(int f) const;                         // it will not attack the player
  const DealState* dealWith(int f) const;
  int boughtFrom(int f) const;                     // squads and heroes of theirs on the player's side
  const MissionState* missionAt(int district) const;
  int lairOf(const std::string& villain) const;    // where they stand on the map, or -1
  float hope() const;                              // 0 to 1: how much the people believe in the institution
  int cover(int chain) const;                      // landmarks the player needs before this mastermind comes out
  int districtsOf(int faction) const;
  float incomeOf(int district) const;
  float income(int faction) const;                 // after upkeep
  float sparksPerNight(int faction) const;
  float workPerNight() const;
  float has(const std::string& effect) const;      // the sum over finished projects, and found sites in the player's hands
  float strength(const std::vector<std::string>& squads, int faction, int at) const;
  float heroStrength(const HeroState& h) const { return h.away ? 0 : 9.f + 2.2f * float(h.level) + has("heroes"); }
  float odds(const Battle& b) const;               // 0 to 1, for the player, if the dice decide
  Battle preview(int to, const std::vector<int>& heroes, const std::string& job = "") const;   // what an attack would look like, from what is known
  int lastNights() const { return 6 - 2 * s.daring; }   // that grip has to last before all is lost
  std::string nameOf(int faction) const { return faction < 0 ? "Locals" : rules.factions[size_t(faction)].name; }

  int homeOf(int faction) const;                   // its home, or the best it has left; -1 for nothing
  // peoples.cpp
  const People* people(int faction) const;
  bool coast(int district) const;
  std::vector<int> doors(int district, int faction) const;   // where it can attack from there
  // ---- off the planet before it goes (escape.cpp) ----
  bool escaping() const { return rules.preset.goal == Preset::Escape; }
  int nightsLeft() const { return std::max(0, rules.preset.countdown - s.night + 1); }
  float souls() const;                             // everybody there ever was: aboard, waiting and lost
  int shareAboard() const;                         // in percent
  float arkFunds() const;                          // what the next part takes
  float arkSparks() const;
  const char* whyNoArk() const;                    // nullptr when the next part can be started
  bool buildArk();
  const char* whyNoLaunch() const;
  bool launch();
  void sever();                                    // takes the links of places that are gone out of the rules
  std::string condition(int f) const;              // how its people are doing, in a line or two; empty for humans
  float nature(int faction, int district) const;             // what that does to its strength; district may be -1
  float yield(int district) const;                           // and to the income
  // Parts of a night, on their own for the tests.
  void grow(Rng& r);                               // at dawn: marks, broods and queens
  void meet(Rng& r);                               // at dawn: who thinks what, deals, jobs
  std::vector<std::string> friendsAt(int district, size_t room, std::string& who) const;
  void duel(int faction);
 private:
  void scavenge(int faction, int squads);
  std::vector<Attack> takeMarches();
  void join(std::vector<Attack>& mine, std::vector<Attack> squads) const;
  void arrange(int from, const std::vector<int>& to);   // the other way round from bound()
  void season(std::vector<std::string>& squads, int faction, Rng& r);   // those who came through a fight they won
  void equip(int faction, Rng& r);                 // what a rival spends on its people
  void workCrews(Rng& r);                          // a morning's work that is neither money nor quiet
  // institution.cpp, called from the night
  float built(const std::string& effect, int f = kPlayer) const;   // its part of has()
  float here(int at, const std::string& effect) const;
  int walls(int at) const;                         // fort levels, with those a work adds
  float envy(int at) const;                        // how much more a rival wants the place
  void hurt(int at, int damage);
  void wreck(const Battle& b, const Result& x);    // what a battle did to the streets, and who was locked up
  void riseUp(Rng& r);
  void buildOn(Rng& r);                            // the institution's part of the morning
  void finishBuilding(int at);
  void listen(Rng& r);                             // needs.cpp: one night of it
  void runHouse(int f);                            // what another institution builds tonight
  void swing(Path p, int points, int f = kPlayer);
  void nameIt(int f);                                   // a new name, when the points say so
  Rng roll() { return Rng(s.dice = s.dice * 6364136223846793005ull + 1442695040888963407ull); }
  void say(const std::string& t, int tone = 0, int at = -1) { s.news.push_back({rules.words(t), tone, at}); }
  void look();                                     // brings what the player remembers up to date
  void planRivals(Rng& r);
  void planHeroes();
  bool fromHere(int hero) const;                   // can take part in defending where it is
  void run();                                      // through the pending attacks, until one needs the player
  bool clash(const Attack& a);                     // true when it has to wait for the player
  int wander(int threat, Rng& r) const;            // where it goes next
  bool meetThreat(const Attack& a);
  // A wounded giant hits as hard as before, so it only loses part of its strength.
  float threatStrength(int threat) const { return rules.threats[size_t(threat)].strength * (.35f + .65f * s.threats[size_t(threat)].health); }
  void apply(const Battle& b, const Result& r);
  int gradeOf(const Battle& b) const;
  Result dice(const Battle& b, Rng& r);
  std::pair<float, float> sides(const Battle& b) const;   // ours, theirs
  void take(int district, int faction, std::vector<std::string> squads);
  void push(int district, int faction, int times);
  void sendHome(HeroState& h, int nights);
  void doom(Rng& r);                               // the night's boarding, building and collapse
  void dawn();                                     // income, influence, projects, what happens next
  void use(const std::vector<Effect>& e, int at);
  void judge();                                    // has anybody won?
  // relations.cpp: everybody who is not on a ladder.
  void mind(int faction, float n);                 // it thinks that much better of the player
  void mindAll(float n);                           // all hero institutions do
  void endDeal(size_t i, bool broken);
  void special(const Effect& e, int faction);      // the effects that need somebody else
  int sorePoint() const;                           // the district that hurts the player's enemies most, or -1
  void job(const Battle& b, const Result& r);      // how a mission went
  void flash(Rng& r);                              // what asks for an answer today
  // series.cpp: the story.
  void crossroads();
  bool uprising();
  void unfold(Rng& r);                             // what the villains do next, at dawn
  void clue(int faction, float n);
  void reveal(int faction, const char* beat);
  void callOut(int chain, const std::string& troop, int fort, Rng& r);   // a villain takes a stronghold
  void beaten(const std::string& villain, int at);
  void escaped(const std::string& villain, int at, const std::vector<int>& heroes);
  void lend(int faction, int squads);              // somebody else's people come to help
  Words wordsFor(int chain, int faction, int at);
  void issue(const std::string& beat, Words words, int faction = -1, const std::string& villain = "");
  std::vector<std::string> left(const std::vector<std::string>& squads, const std::vector<bool>& alive, int faction, Rng& r);   // the lost may find their way home
  void station(int faction, int district, const std::vector<std::string>& squads);   // as many as there is room for; the rest go next door
};

std::string saveCampaign(const CampaignState& s, const CampaignRules& r);
// Into a campaign of that scale, with the villains it had. False, and nothing changed, when the text is
// damaged or from a campaign this version does not know.
bool loadCampaign(const CampaignRules& scale, const std::vector<DataBlock>& data, Campaign& out);

// A simple player, for tests and the balance tool: gives the orders for one night.
void planNight(Campaign& c, Path way = Path::None);   // way: what it tends to build
void planBuilding(Campaign& c, Path way);             // institution.cpp, part of it
bool fairGame(const Campaign& c, int faction);      // whom it would attack
void planArmy(Campaign& c);                        // army.cpp, its part with squads and crews

}  // namespace neo
