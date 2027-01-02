// Options menu: graphics, audio, game speed, mouse/camera feel, rebindable controls, difficulty, and save manager.
#pragma once
#include "client/client.h"
#include "creator/hero.h"
#include "creator/saves.h"
#include "creator/ui.h"

namespace neo {

class Options {
 public:
  Options(Renderer& r, Client& client, SaveManager& saves, Roster& roster)
      : r_(r), client_(client), saves_(saves), roster_(roster), ui_(r) {}

  void input(const InputState& in) { ui_.input(in); }
  void open(bool savesTab = false);
  void frame(float dt, int fbW, int fbH);

  bool wantClose = false;
  bool wantFullscreen = false;
  bool wantSpeedTest = false;
  bool wantSyncLegacy = false;   // a save was loaded: sync story.txt / team.txt
  bool wantStartStory = false;   // load a story save directly into battle
  SaveSlot loaded;               // the save that battle comes from

 private:
  enum Tab { General, Mouse, Controls, Difficulty, Saves, kTabs };

  void generalRows(Rows& rows);
  void mouseRows(Rows& rows);
  void controlRows(Rows& rows);
  void difficultyRows(Rows& rows);
  void savesRows(Rows& rows);
  void refreshSaves();
  void say(const std::string& msg, bool bad = false) { status_ = msg; statusBad_ = bad; statusAge_ = 0; }
  void heading(Rows& rows, const std::string& s);
  void flagRow(Rows& rows, const std::string& label, bool& v, const char* tip = nullptr);
  void sliderRow(Rows& rows, const std::string& label, float& v, float lo, float hi, float rest, const char* tip = nullptr);

  Renderer& r_;
  Client& client_;
  SaveManager& saves_;
  Roster& roster_;
  Ui ui_;
  Tab tab_ = General;
  float scroll_ = 0;
  int rebind_ = -1;    // Action index currently waiting for a key press, or -1
  float time_ = 0;

  // Save manager state.
  std::vector<SaveSlot> slots_;
  std::string newSaveName_;
  std::string confirmDelete_, confirmOverwrite_;
  std::string renameId_, renameBuf_;
  std::string status_;
  bool statusBad_ = false;
  float statusAge_ = 99;
};

}  // namespace neo
