// The garage: where vehicles and robots are built, the lair's counterpart for machines. The design turns in
// the middle, choices are on the left, and what it can do in a fight is on the right.
#pragma once
#include <deque>
#include <filesystem>
#include <set>
#include "client/client.h"
#include "creator/ui.h"

namespace neo {

class Garage {
 public:
  Garage(Renderer& r, Client& client, const std::filesystem::path& folder);

  void input(const InputState& in) { ui_.input(in); }
  void frame(float dt, int fbW, int fbH);
  void open(const std::string& page);          // designs, build, arms or paint
  bool show(const std::string& id);
  void turn(float yaw) { yaw_ = yaw; }

  // Set when the player presses one of the battle buttons. The unit is ready in the client by then.
  bool wantHome = false, wantBattle = false, wantOptions = false, wantSaves = false;
  bool playAs = false;                         // drive it (or fight beside it), or against it
  std::string unit;
  int howMany = 1;

 private:
  enum Page { Designs, Build, Arms, Paint, kPages };
  void designsPage(Rows& rows);
  void buildPage(Rows& rows);
  void armsPage(Rows& rows);
  void paintPage(Rows& rows);
  void sidePanel(Rect r);
  void bottomBar(Rect r);
  void drawStage(float dt, int fbW, int fbH);
  void rebuild();
  void heading(Rows& rows, const std::string& s, const std::string& icon, Color c);
  void choice(Rows& rows, const std::string& label, int& v, const std::vector<std::string>& names);

  void edit(const Machine& m);                 // starts afresh on it
  void replace(const Machine& m);              // one step that Undo takes back
  void save();
  void remove(const std::string& id);
  void fight(bool as);
  void issue(int slot);
  void writeIssued();
  void say(const std::string& s, bool bad = false) { message_ = s; messageBad_ = bad; messageAge_ = 0; }

  Renderer& r_;
  Client& client_;
  Ui ui_;
  std::filesystem::path folder_;
  std::set<std::string> own_;                  // designs in the player's folder

  Machine machine_;
  MachineModel model_;
  MachineNature nature_;
  std::string built_, now_, saved_;
  std::deque<std::string> past_;
  UnitDef def_;                                // the one on the stage

  Page page_ = Designs;
  float scroll_[kPages] = {};
  int filter_ = -1;                            // the frame the list is narrowed to
  std::string erase_;
  std::string message_;
  bool messageBad_ = false;
  float messageAge_ = 99;
  Camera cam_;
  float yaw_ = .7f, zoom_ = 1, time_ = 0;
  uint32_t dice_ = 1;
  bool company_ = true;
};

}  // namespace neo
