// The lair: where creatures are made. The creature stands in the middle with handles to pull its body
// into shape, pages of choices are on the left, and what that body can do in a fight is on the right.
// Uses the hero creator's controls (creator/ui.h).
#pragma once
#include <deque>
#include <filesystem>
#include <set>
#include "beast/quick.h"
#include "client/client.h"
#include "creator/ui.h"

namespace neo {

class Lair {
 public:
  Lair(Renderer& r, Client& client, const std::filesystem::path& folder);

  void input(const InputState& in) { ui_.input(in); }
  void frame(float dt, int fbW, int fbH);
  void open(const std::string& page);          // by name, as on the tabs
  bool show(const std::string& id);            // puts a known creature on the stage
  void edit(Beast b);
  void pose(int n) { pose_ = n; }
  void turn(float yaw) { yaw_ = yaw; }
  const std::string& problem() const { return problem_; }

  // Set when the player presses one of the battle buttons. The unit is ready in the client by then.
  bool wantHome = false, wantBattle = false, wantHeroes = false, wantOptions = false, wantSaves = false, wantFullscreen = false;
  bool playAs = false;                         // as the creature, or against it
  std::string unit;
  int howMany = 1;

 private:
  enum Page { Creatures, Quick, BodyPage, Limbs, HeadPage, Parts, Skin, Fighting, kPages };
  // pages.cpp
  void pageRows(Rows& rows);
  void creaturesPage(Rows& rows);
  void quickPage(Rows& rows);
  void bodyPage(Rows& rows);
  void limbsPage(Rows& rows);
  void headPage(Rows& rows);
  void partsPage(Rows& rows);
  void skinPage(Rows& rows);
  void fightingPage(Rows& rows);
  void sidePanel(Rect r);
  void colorDetail(Rect r);
  void heading(Rows& rows, const std::string& s);
  void note(Rows& rows, const std::string& s, Color c = ink::Dim);
  void number(Rows& rows, const std::string& label, float& v, float lo, float hi, float rest);
  void count(Rows& rows, const std::string& label, int& v, int lo, int hi);
  void toggle(Rows& rows, const std::string& label, bool& v);
  void choice(Rows& rows, const std::string& label, int now, const std::vector<std::string>& names, std::function<void(int)> set);
  void color(Rows& rows, const std::string& label, Color& c);

  void drawStage(float dt, int fbW, int fbH);
  void handles();                              // the knobs on the body
  void bottomBar(Rect r);
  void rebuild();
  float bodyLength() const { return kind_.shape.skeleton.length; }
  Vec3 toWorld(Vec3 recipe) const;
  Vec3 pull(Vec3 from) const;                  // where the mouse has dragged a point of the body to

  void replace(Beast b);                       // one step that Undo takes back
  void rollGroup(BeastGroup g);
  void neighbour(int by);                      // the next creature in the list
  void quickKey(Key k);
  void remember();
  void undo(bool redo);
  void save();
  void remove(const std::string& id);
  void fight(bool as);
  void say(const std::string& s, bool bad = false) { message_ = s; messageBad_ = bad; messageAge_ = 0; }

  Renderer& r_;
  Client& client_;
  Ui ui_;
  std::filesystem::path folder_;
  std::set<std::string> own_;                  // creatures in the player's folder
  std::string problem_;

  Beast beast_;
  BeastKind kind_;
  BeastNature nature_;
  BeastMotion motion_;
  std::string now_, saved_, built_;            // the recipe as text
  std::deque<std::string> past_, future_;

  Page page_ = Creatures;
  float scroll_[kPages] = {};
  int point_ = 0, limb_ = 0, part_ = 0;        // the one being worked on
  std::vector<QuickTrait> traits_;             // made anew each frame the quick page is open
  int trait_ = 0;
  bool traitMoved_ = false;                    // by the keys, so the page scrolls along
  Color* picked_ = nullptr;                    // the color being mixed, inside beast_.paint
  std::string pickedName_, erase_;
  float hue_[3] = {};
  Color hueOf_ = rgb(0, 0);
  uint32_t dice_ = 1;
  int knob_ = -1;                              // the handle being pulled
  float pullScale_ = 1;                        // the scale of the stage is held still meanwhile

  std::string message_;
  bool messageBad_ = false;
  float messageAge_ = 99;

  Camera cam_;
  float yaw_ = .9f, zoom_ = 1, time_ = 0, span_ = 2, shownScale_ = 1, air_ = 0;
  int pose_ = 0;
  bool fresh_ = true, company_ = true;
};

}  // namespace neo
