// The hero creator: a studio with the hero in the middle, pages of choices on the left, details on
// the right. Everything it offers comes from assets/data/creator.txt and combat/data.
#pragma once
#include <deque>
#include "client/client.h"
#include "creator/hero.h"
#include "creator/ui.h"

namespace neo {

class Creator {
 public:
  Creator(Renderer& r, Client& client, const std::filesystem::path& heroes, const std::filesystem::path& starters);

  void input(const InputState& in) { ui_.input(in); }
  void frame(float dt, int fbW, int fbH);      // draws the studio and the controls, and acts on clicks
  void open(const std::string& page);          // by name, as on the tabs
  void edit(Hero h);                           // puts a hero on the stage
  const Hero& hero() const { return hero_; }
  Roster& roster() { return roster_; }
  void pose(int n) { pose_ = n; }
  void turn(float yaw) { yaw_ = yaw; }

  // Set when the player has pressed the battle button; the units are ready in the client by then.
  bool wantHome = false, wantBattle = false, wantReturn = false, wantFullscreen = false, wantLair = false, wantSpeedTest = false, wantOptions = false, wantCampaign = false, wantSaves = false;   // wantLair: off to the creatures. wantCampaign: to the map
  std::string wantLesson;                      // a part of the tutorial: basics, powers or campaign
  std::vector<std::string> battleTeam;         // unit ids
  bool enlistTeam(std::string& error);         // fills battleTeam from the picked heroes
  void setTravelTeam(bool on) { travelTeam_ = on; }
  std::vector<std::string> enlistAll();        // makes every hero there is ready, and says who they are: the player's first
  int campaignNight = 0;                       // of the campaign that can be gone on with; 0 for none

 private:
  enum Page { Heroes, TeamPage, Origin, Body, Face, CostumePage, PartsPage, Colors, EmblemPage, Powers, Traits, GearPage, Stats, kPages };
  Rulebook book() const { return {client_.combatData(), client_.looks().catalog()}; }

  void drawStage(float dt, int fbW, int fbH);
  void pageRows(Rows& rows);
  void sidePanel(Rect r);
  void bottomBar(Rect r);
  void heroesPage(Rows& rows);
  void learnRows(Rows& rows);
  void teamPage(Rows& rows);      // team_page.cpp, as the next four
  void careerDetail(Rect r);
  std::vector<std::string> nextTeam() const;
  const Hero* ownHero(const std::string& unit) const;
  std::string nameOf(const std::string& unit) const;
  std::string mate_;              // the unit whose story is on the right
  void originPage(Rows& rows);
  void bodyPage(Rows& rows);
  void facePage(Rows& rows);
  void costumePage(Rows& rows);
  void partsPage(Rows& rows);
  void colorsPage(Rows& rows);
  void emblemPage(Rows& rows);
  void powersPage(Rows& rows);
  void traitsPage(Rows& rows);
  void gearPage(Rows& rows);
  void statsPage(Rows& rows);
  void powerDetail(Rect r);
  void colorDetail(Rect r);
  void listDetail(Rect r);
  void rosterDetail(Rect r);
  void customDetail(Rect r);
  void startStory(bool goOn);
  bool startOver_ = false;   // asked once already whether to drop the saved story
  void summary(Rect r);

  // Rows that several pages use.
  void heading(Rows& rows, const std::string& s);
  void note(Rows& rows, const std::string& s, Color c = ink::Dim);
  void styleRow(Rows& rows, const std::string& label, const std::string& key, const std::vector<std::string>& names, const std::string& normal, const std::string& colorKey = "");
  void colorRow(Rows& rows, const std::string& label, const std::string& key);
  void numberRow(Rows& rows, const std::string& label, const std::string& key, float lo, float hi, float rest);
  void flagRow(Rows& rows, const std::string& label, const std::string& key);
  Color colorOf(const std::string& key) const;
  std::string valueOf(const std::string& key, const std::string& normal) const;

  void remember();                              // an undo step, once a change is finished
  void restore(const std::string& text);
  void undo(bool redo);
  void save();
  void setTravel(const DataBlock& t);
  void say(const std::string& s, bool bad = false) { message_ = s; messageBad_ = bad; messageAge_ = 0; }
  bool human() const;

  Renderer& r_;
  Client& client_;
  Ui ui_;
  Roster roster_;
  Hero hero_;
  std::string shown_;                           // what the preview was last built from
  Look look_;
  nh::combat::Ledger ledger_;

  std::string now_, saved_;                     // the hero as text: for undo, and to tell if it needs saving
  std::deque<std::string> past_, future_;

  Page page_ = Heroes;
  float scroll_[kPages] = {}, sideScroll_ = 0;
  std::string colorKey_, colorLabel_;           // the color being picked on the right
  std::string listKey_, listLabel_, listNormal_;
  std::vector<std::string> listNames_;          // the style list open on the right
  int picked_ = -1;                             // the power being tuned
  nh::combat::DefId looked_ = nh::combat::kNone;   // the power being read about
  int source_ = -1;                             // show powers of this source only
  std::string erase_;                           // hero whose delete button was pressed once
  int brush_ = -1;                              // emblem painting: 1 draws, 0 rubs out
  float hue_[3] = {0, 0, 0};
  std::string hueOf_;
  uint32_t dice_ = 1;
  bool travelTeam_ = false;                     // send in movers() instead of the picked heroes

  std::string message_;
  bool messageBad_ = false;
  float messageAge_ = 99;

  // The stage.
  Pose poseNow_;
  Vec3 cape_[6];
  Camera cam_;
  float yaw_ = .45f, zoom_ = 1, time_ = 0, phase_ = 0, shownHeight_ = 1.8f, focusAt_ = .5f, focusSpan_ = 1;
  int pose_ = 0;
  bool fresh_ = true, company_ = true;
};

}  // namespace neo
