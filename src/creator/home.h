// Traditional Splash Screen main menu + dedicated Campaign, Battle Room, and Registry sub-menus,
// backed by a live 3D showcase of the player's active squad.
#pragma once
#include <string>
#include <vector>
#include "client/client.h"
#include "client/figure.h"
#include "creator/creator.h"
#include "creator/ui.h"

namespace neo {

class Home {
 public:
  Home(Renderer& r, Client& client, Creator& creator);

  void input(const InputState& in) { ui_.input(in); }
  void open(bool keepView = false);
  void frame(float dt, int fbW, int fbH);

  // Navigation flags consumed by main.cpp.
  bool wantCampaign = false;
  bool wantNewCampaign = false;
  bool wantBattle = false;
  bool wantReturn = false;
  bool wantHeroes = false;
  bool wantTeam = false;
  bool wantLair = false;
  bool wantGarage = false;
  bool wantSaves = false;
  bool wantOptions = false;
  bool wantFullscreen = false;
  bool wantQuit = false;
  std::string wantLesson;
  int campaignNight = 0;

 private:
  enum class View { Splash, Campaign, BattleRoom, Registry };

  struct ShowcaseSlot {
    std::string key;
    Look look;
    Pose pose;
    Vec3 cape[6]{};
    bool fresh = true;
  };

  void drawStage(float dt, int fbW, int fbH);
  void drawSplash(float W, float H);
  void drawSubHeader(float W, const char* title);
  void campaignRows(Rows& rows);
  void battleRoomRows(Rows& rows);
  void customSandboxRows(Rows& rows);
  void matchupRows(Rows& rows);
  void registryRows(Rows& rows);
  void learnRows(Rows& rows);
  void say(const std::string& s, bool bad = false) { message_ = s; messageBad_ = bad; messageAge_ = 0; }
  std::vector<const Hero*> activeHeroes() const;

  Renderer& r_;
  Client& client_;
  Creator& creator_;
  Ui ui_;
  Camera cam_;
  ShowcaseSlot slots_[4];
  View view_ = View::Splash;
  float time_ = 0;
  float yaw_ = .18f, zoom_ = 1.f;
  float leftScroll_ = 0, rightScroll_ = 0;
  bool startOver_ = false;
  bool travelTeam_ = false;
  bool showMatchup_ = true;
  bool showWaveAdv_ = false;
  int sandboxTab_ = 1;  // 0: Matchup dataviz, 1: Spawns editor
  uint32_t dice_ = 1;
  std::string message_;
  bool messageBad_ = false;
  float messageAge_ = 99;
};

}  // namespace neo
