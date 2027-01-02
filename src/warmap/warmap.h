// The campaign's screen: the city, coast or world as a small model, and the panels round it.
// Draws and asks; every rule is in src/campaign. Uses the hero creator's controls (creator/ui.h).
#pragma once
#include <array>
#include <map>
#include "campaign/brief.h"
#include "client/client.h"
#include "creator/hero.h"
#include "creator/ui.h"

namespace neo {

class WarMap {
 public:
  WarMap(Renderer& r, Client& client, const std::vector<CampaignRules>& scales);   // smallest first, at least one

  void input(const InputState& in) { ui_.input(in); }
  void frame(float dt, int fbW, int fbH);
  void open(const std::string& sheet = "");            // by name: projects, operations, rivals, team, news, new
  bool setScale(const std::string& id);                // what begin() starts; false when there is none by that name
  bool setPreset(const std::string& id);               // the same for what it is about
  void begin(uint32_t seed, int rivals, int daring);   // with `team`, led the way `lead` says
  std::string lead;                                    // a [way] of army.txt, or empty for heroes
  bool load(const std::vector<DataBlock>& data);       // false when it is damaged
  std::string title() const;                       // such as "The Long Coast, night 12"
  std::string text() const { return saveCampaign(c_.s, c_.rules); }
  bool going() const { return c_.started() && c_.s.phase != Phase::Won && c_.s.phase != Phase::Lost; }
  Campaign& campaign() { return c_; }
  void select(const std::string& district);
  void teach();                                        // the campaign part of the tutorial, from its first page
  void showNews() { if (c_.s.phase == Phase::Orders) sheet_ = Sheet::News; }
  void stageLab();                                     // for pictures: the wing, the research, full jars and a giant in a cage
  void stageRebuild(const std::string& work);          // for pictures: the chosen district in pieces, and the heroes there
  void conclude();                                     // the battle in the client is over: what came of it

  Roster* roster = nullptr;                              // where a neohuman made in the lab is kept. main.cpp sets it
  std::vector<std::string> team, recruits;             // unit ids: who starts, and who could join. main.cpp fills them in
  // For main.cpp to act on. changed: the save is out of date.
  bool wantBattle = false, wantHeroes = false, wantFullscreen = false, wantOptions = false, changed = false;
  Briefing briefing;                                   // of the battle wanted

 private:
  enum class Sheet { None, Projects, Operations, Rivals, Team, News, New, Headquarters, Comic, Lab };
  // model.cpp: the city on the table
  void build();                                        // the board of the scale being shown
  void grown();
  void landmark(Volume& v, const District& d, int half, Rng& r);
  void drawMap(float dt, int fbW, int fbH);
  void drawHeroes(float dt);
  void drawThreats(float dt);
  void drawVillains(float dt);
  Vec3 spot(int district) const;                       // the middle of it, in the scene
  Vec2 onScreen(Vec3 p) const;                         // in interface units
  int districtAt(Vec2 mouse) const;                    // -1 for the sea
  // comic.cpp: the story
  void morning();                                      // opens what is new after a night
  void page(int issue);
  void turnPage();
  void comic(Rect r);
  void ladder(Rows& rows);                             // who answers to whom, as far as anybody knows
  std::string aim() const;                             // what to do next, in a line
  int issue_ = 0;
  float issueAge_ = 0;
  // warmap.cpp
  void topBar();
  void heroPanel(Rect r);
  void districtPanel(Rect r);
  void bottomBar(Rect r);
  void labels();
  void sheet(Rect r);
  void tree(Rect r);                                   // tree.cpp: the research page
  int treeTab_ = -1;                                   // which half of the tree: -1 until it is first looked at
  void board(Rect r);                                  // the pages that are drawn and not listed, over the whole screen
  void detail(Rect r);                                 // the box that says what is pointed at, or what to do next
  std::string nextStep() const;
  bool wide() const { return sheet_ == Sheet::Projects || sheet_ == Sheet::Lab; }
  void operations(Rows& rows);
  void rivals(Rows& rows);
  void dealings(Rows& rows, int f);                    // what it thinks of the player, and what it sells
  void job(Rows& rows, int at, float width);           // the one on offer there
  void recruiting(Rows& rows);
  void news(Rows& rows);
  // lab.cpp
  void lab(Rect r);
  void hatch();                                        // gives whoever woke up in the lab a body, and puts them on the team
  std::vector<std::string> mix_;                       // samples picked for the next go
  bool forced_ = false;                                // on a prisoner, not a volunteer
  // headquarters.cpp
  void headquarters(Rows& rows);
  void cityWorks(Rows& rows, float width, bool orders);   // the part of the district's panel about it
  void wishes(Rows& rows, float col);
  void people(Rows& rows);
  std::string supplies(const Work& w) const;
  void rebuildHere();
  bool doneRebuilding();
  void drawWorks();
  std::map<std::string, ModelId> workModels_;          // by shape
  int rebuildAt_ = -1;                                 // the district being rebuilt in the client
  void beginning(Rect r);
  void battle(Rect r, bool go);
  void happening(Rect r);
  void ending(Rect r);
  void show(size_t scale);                             // puts its map on the table, with no campaign on it
  void start(const std::vector<std::string>& units, uint32_t seed, int rivals, int daring, float moreSparks, const std::string& way, const std::string& preset, const Side& side);
  // wizard.cpp: a new campaign, one question a page
  int step_ = 0;
  Side side_;
  Path belief_ = Path::None;
  float pageScroll_ = 0;
  size_t preset_ = 0;                                  // what the next campaign is about
  const CampaignRules* next() const;                   // the scale after this one, if there is one
  std::string words(const std::string& t) const { return c_.rules.words(t); }
  void sendTo(int district);
  void endNight();
  void refresh();                                      // levels and speed from the team's record, and what a night's rest did for it
  std::vector<int> chosen() const;                     // heroes ticked who can act
  Color colorOf(int faction) const;
  const UnitDef* unitOf(const HeroState& h) const { return client_.unitDefs().find(h.unit); }
  void face(const std::string& unit, float x, float y, float size);
  void heading(Rows& rows, const std::string& s);
  void note(Rows& rows, const std::string& s, Color c = ink::Dim, float width = 0);
  void say(const std::string& s, bool bad = false) { message_ = s; messageBad_ = bad; messageAge_ = 0; }
  // The sheets show names and numbers. What a thing is, is read in one fixed box under the list.
  void about(Rect r, const std::string& title, const std::string& text);   // while the mouse is on r. Outside a sheet, a tip
  // One line of a list: a name, what it costs or how it stands, and about(). True when clicked.
  bool item(Rect r, const std::string& name, const std::string& value, Color nameColor, Color valueColor, const std::string& text, bool can, bool on = false, float filled = 0);
  std::string about_, aboutText_;
  bool inSheet_ = false;

  // army.cpp: squads and workers
  const std::vector<size_t>& picked();
  void dropPicks();
  void pick(int at, size_t squad);
  void sendSquads(int to);
  bool marchRow(Rows& rows, bool orders, float width);
  void squadRows(Rows& rows, bool orders, float width);
  void crewRows(Rows& rows, bool orders, float width);
  void armyRows(Rows& rows);
  std::vector<size_t> picks_;                          // squads picked, by number in
  int pickFrom_ = -1;                                  // this district
  int equip_ = -1;                                     // the squad whose equipment is being looked at

  // guide.cpp: that tutorial. It goes along with the player's own campaign.
  const std::vector<Lesson>& course();
  float guideHeight();                                 // 0 when it is not on
  void guide(Rect r);
  void openPage(size_t n);
  void did(const char* what);
  void pointAt(const char* what, Rect r);              // lights it up when the page is about it
  std::vector<Lesson> course_;
  LessonState page_;
  size_t pageAt_ = 0;
  bool guiding_ = false;
  float pageDone_ = -1;

  Renderer& r_;
  Client& client_;
  Ui ui_;
  const std::vector<CampaignRules>& scales_;
  Campaign c_;
  size_t scale_ = 0, pick_ = 0;                        // the one shown, and the one a new campaign would have
  Sheet sheet_ = Sheet::None;
  float scroll_ = 0, sideScroll_ = 0, teamScroll_ = 0;
  float sheetW_ = 300;
  std::vector<bool> ticked_;
  int district_ = -1, over_ = -1;
  std::string operation_;                              // waiting for a district to be clicked
  int seedRoll_ = 0, rivals_ = 4, daring_ = 1;         // the new campaign being set up

  std::string message_;
  bool messageBad_ = false;
  float messageAge_ = 99;

  Camera cam_;
  float time_ = 0, zoom_ = 1;
  Vec2 pan_;
  struct Board {                                       // built once for each scale, when it is first shown
    std::vector<ModelId> tiles;                        // one for each district
    std::vector<uint8_t> land;                         // whose ground each cell is, 255 for the sea
    std::vector<std::pair<int, int>> lanes;            // links that cross the sea
  };
  std::vector<Board> boards_;
  const Board& board() const { return boards_[scale_]; }
  ModelId flag_ = -1, pawn_ = -1, tower_ = -1;
  std::map<std::string, std::array<ModelId, 2>> growth_;   // what a people's mark looks like on the board, by habitat
  struct Walker { Vec3 at; bool fresh = true; float yaw = 0, stride = 0; Pose pose; BeastMotion beast; };
  std::vector<Walker> walkers_;
  std::vector<Walker> beasts_, villains_;              // one for each threat, and for each ladder
};

}  // namespace neo
