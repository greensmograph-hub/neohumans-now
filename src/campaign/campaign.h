// The campaign: six factions and a map, one night at a time. Strategy only. It knows no pictures and
// fights no battles itself: a battle the player's heroes are in is handed out as a Battle and comes back
// as a Result, and all others are settled here by strength and dice.
// What all campaigns share (factions, squads, projects, events) is in assets/data/campaign.txt. Each
// campaign_*.txt beside it is one scale: a city, a coast, the world. A "district" in here is one place on
// that map, whatever its size. Nothing in C++ asks which scale it is.
// Same seed and same orders give the same campaign. docs/CAMPAIGN.md has the rules in plain words.
#pragma once
#include <algorithm>
#include <map>
#include <string>
#include <vector>
#include "campaign/institution.h"
#include "core/datafile.h"
#include "core/random.h"

namespace neo {

// ---- what there is, from campaign.txt ----
struct Troop {
  std::string id, name, text, faction;
  std::vector<std::string> units;                  // who turns up in a battle
  float cost = 10, strength = 5;
  int from = 0;                                    // rivals have it from this night on
  std::string needs;                               // the player needs this project first
  bool champion = false;                           // one of a kind: once beaten, gone for good
};
struct Faction {
  bool house = false; Path belief = Path::None;    // another institution like the player's: it builds, mends and is given names, and leans this way
  std::string id, name, motto, text, trait, home;
  Color color;
  float greed = 1, daring = 1, preach = 1, thrift = 1, grit = 1, mend = 0;   // income, readiness to attack, influence, price of troops, strength in a fight, share of lost squads that come back
};
struct District {
  std::string id, name, text, map = "city";        // map: a Biome by name
  float x = 0, y = 0, income = 8, sparks = 0;
  std::vector<std::string> near;
  std::string landmark, landmarkText;              // those with one count towards winning
  std::string guards;                              // troops that hold it when nobody owns it, as "a, b"
  std::string shape;                               // what its landmark looks like on the map, see warmap/model.cpp
  bool snow = false;                               // white ground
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
struct Project { std::string id, name, text, school; int level = 1; float cost = 10; std::vector<Effect> effects; std::string wing; Path path = Path::None; int needs = 0; };   // wing: of the headquarters, which has to stand; path and needs: points on that scale
struct Operation { std::string id, name, text, needs, at; float cost = 5; std::vector<Effect> effects; };   // at: own, rival, any or nothing for the whole city
struct Site { std::string id, name, text; std::vector<Effect> effects; };
struct Happening {
  struct Choice { std::string label, text; std::vector<Effect> effects; };
  std::string id, title, text;
  int from = 1;
  std::vector<Choice> choices;
  Path stand = Path::None;                         // only for an institution that has gone this way
};
struct CampaignRules {
  std::string id, scale = "City", name = "Campaign", text;   // scale: what the button says
  std::string blurb;                               // what this scale means, in a line
  std::string city = "the city";                   // its name
  std::string place = "district", places = "districts", area = "the city";   // what to call things at this scale
  std::string look = "city";                       // how the map is built: city, region or world
  int order = 1;                                   // among the scales
  int landmarksToWin = 7;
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
  std::vector<Operation> operations;
  std::vector<Site> sites;
  std::vector<Happening> happenings;
  std::vector<Work> works;                         // the institution, as the next two
  std::vector<Wing> wings;
  std::vector<Stand> stands;
  std::vector<Need> needs;                         // kNeeds of them
  const Work* work(const std::string& id) const;
  const Wing* wing(const std::string& id) const;
  std::vector<std::vector<int>> links;             // by district: who is next door, both ways
  int district(const std::string& id) const;       // -1 if there is none, as in the next one
  int faction(const std::string& id) const;
  const Troop* troop(const std::string& id) const;
  const Project* project(const std::string& id) const;
  const Operation* operation(const std::string& id) const;
  const Site* site(const std::string& id) const;
  int threat(const std::string& id) const;
  std::string words(std::string s) const;          // "district" and "the city" as they are called at this scale
};
// The shared data, and the data of one scale, which adds to it. A block there with the same id as a shared
// one changes only the keys it names.
CampaignRules readCampaign(const std::vector<DataBlock>& shared, const std::vector<DataBlock>& scale, std::vector<std::string>& errors);
// All there are: campaign.txt and every campaign_*.txt in the folder, smallest scale first.
bool readInstitution(const DataBlock& b, CampaignRules& r, std::vector<std::string>& errors);   // false: not a block of this kind
std::vector<Effect> readEffects(const std::string& s, const std::string& where, std::vector<std::string>& errors);
std::vector<CampaignRules> readCampaigns(const std::string& folder, std::vector<std::string>& errors);

// ---- how one campaign stands ----
constexpr int kPlayer = 0, kNobody = -1, kThreat = -2;
constexpr int kMostLots = 3, kPatience = 5;
constexpr int kMostSquads = 8, kMostInfluence = 10, kMostFort = 2, kHeroesPerBattle = 6, kBelieves = 3;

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
  // institution.cpp
  int damage = 0;                                  // 0 to 100, what the fighting has broken
  std::vector<Scar> scars;                         // which buildings, where a battle was fought for real
  std::vector<std::string> lots;                   // what stands on each; nothing yet on an empty one. At somebody's home the first is the headquarters
  std::vector<int> ground;                         // which building of the streets each was, where a battle cleared one away; else -1
  std::string plan;                                // what is going up, and where
  int lot = 0;
  // needs.cpp
  int people = 50;                                 // 0 to 100: how full it is
  int waited = 0;                                  // nights its people have asked in vain
  int raised = 0;                                  // how far that is, 0 to 100
};
// What a hero does tonight. Move goes anywhere that is joined up with theirs by your own districts, or next
// door (two away for the quick), and fights whoever is there.
enum class Task : uint8_t { Guard, Move, Rally, Search, Rest, Rebuild };
struct HeroState {
  std::string unit;
  int at = 0;
  Task task = Task::Guard;
  int to = -1;
  bool bring = false;                              // the squads there come along
  int away = 0;                                    // nights until they can be used again
  int level = 1;                                   // kept up to date by the screen, as the next one
  bool quick = false;                              // flies or runs: two districts a night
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
  std::vector<std::string> champions;              // those already sent out
};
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

struct Attack { int faction = kPlayer, from = -1, to = -1; std::vector<std::string> squads; std::vector<int> heroes; int threat = -1; };
struct News { std::string text; int tone = 0, at = -1; };   // tone: 1 good, -1 bad, 0 neither
enum class Phase : uint8_t { Orders, Battle, Won, Lost };

struct CampaignState {
  uint32_t seed = 1;
  int night = 1, rivals = 4, daring = 1;           // daring: 0 calm, 1 tense, 2 grim
  Phase phase = Phase::Orders;
  uint64_t dice = 1;
  std::vector<DistrictState> districts;
  std::vector<FactionState> factions;
  std::vector<HeroState> heroes;
  std::vector<ThreatState> threats;                // one for each in the rules
  std::vector<std::string> done;                   // projects
  std::string project;                             // the one being worked on
  float work = 0;
  std::string happening;                           // waiting for an answer
  std::vector<std::string> told;
  std::vector<std::string> spent;                  // operations used tonight
  int scan = 0;                                    // nights everything can be seen
  std::vector<Attack> pending;                     // still to happen tonight
  Battle battle;                                   // in Phase::Battle, the one that waits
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
  void begin(uint32_t seed, int rivals, int daring, const std::vector<HeroState>& team, float moreSparks = 0);
  bool started() const { return !s.districts.empty(); }

  // ---- the player's turn ----
  bool setTask(int hero, Task t, int to = -1);     // false when that is not possible
  std::vector<int> reach(int hero) const;          // districts a hero can get to tonight
  const char* whyNot(const Troop& t, int at) const;   // nullptr when the player can hire it there
  bool hire(const std::string& troop, int at);
  bool dismiss(int at, size_t squad);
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

  void endNight();                                 // on to the first battle, or the next night
  // While phase is Battle: how it went. settle() lets the dice decide.
  void finish(const Result& r);
  void settle();
  void retreat();                                  // gives the district up without a fight

  // ---- looking ----
  int threatAt(int district) const;                // which one is there, or -1
  std::string who(const Battle& b) const;          // the other side by name, as it starts a sentence
  bool visible(int district) const;
  bool counts(int district) const;                 // a landmark counts for its owner once the people there believe in them
  int landmarks(int faction) const;                // those that count
  int districtsOf(int faction) const;
  float incomeOf(int district) const;
  float income(int faction) const;                 // after upkeep
  float sparksPerNight(int faction) const;
  float workPerNight() const;
  float has(const std::string& effect) const;      // the sum over finished projects, and found sites in the player's hands
  float strength(const std::vector<std::string>& squads, int faction, int at) const;
  float heroStrength(const HeroState& h) const { return h.away ? 0 : 9.f + 2.2f * float(h.level) + has("heroes"); }
  float odds(const Battle& b) const;               // 0 to 1, for the player, if the dice decide
  Battle preview(int to, const std::vector<int>& heroes) const;   // what an attack would look like, from what is known
  std::string nameOf(int faction) const { return faction < 0 ? "Locals" : rules.factions[size_t(faction)].name; }

 private:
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
  int homeOf(int faction) const;                   // its home, or the best it has left; -1 for nothing
  void apply(const Battle& b, const Result& r);
  int gradeOf(const Battle& b) const;
  Result dice(const Battle& b, Rng& r);
  std::pair<float, float> sides(const Battle& b) const;   // ours, theirs
  void take(int district, int faction, std::vector<std::string> squads);
  void push(int district, int faction, int times);
  void sendHome(HeroState& h, int nights);
  void dawn();                                     // income, influence, projects, what happens next
  void use(const std::vector<Effect>& e, int at);
  void judge();                                    // has anybody won?
  std::vector<std::string> left(const std::vector<std::string>& squads, const std::vector<bool>& alive, int faction, Rng& r);   // the lost may find their way home
  void station(int faction, int district, const std::vector<std::string>& squads);   // as many as there is room for; the rest go next door
};

std::string saveCampaign(const CampaignState& s, const CampaignRules& r);
// False when the text is damaged or from a campaign this version does not know.
bool loadCampaign(const CampaignRules& r, const std::vector<DataBlock>& data, CampaignState& out);

// A simple player, for tests and the balance tool: gives the orders for one night.
void planNight(Campaign& c, Path way = Path::None);   // way: what it tends to build
void planBuilding(Campaign& c, Path way);             // institution.cpp, part of it

}  // namespace neo
