// Options menu: graphics, audio, game speed, mouse/camera feel, and rebindable controls.
#pragma once
#include "client/client.h"
#include "creator/ui.h"

namespace neo {

class Options {
 public:
  Options(Renderer& r, Client& client) : r_(r), client_(client), ui_(r) {}

  void input(const InputState& in) { ui_.input(in); }
  void open() { rebind_ = -1; scroll_ = 0; }
  void frame(float dt, int fbW, int fbH);

  bool wantClose = false;
  bool wantFullscreen = false;

 private:
  enum Tab { General, Mouse, Controls, Difficulty, kTabs };

  void generalRows(Rows& rows);
  void mouseRows(Rows& rows);
  void controlRows(Rows& rows);
  void difficultyRows(Rows& rows);
  void heading(Rows& rows, const std::string& s);
  void flagRow(Rows& rows, const std::string& label, bool& v, const char* tip = nullptr);
  void sliderRow(Rows& rows, const std::string& label, float& v, float lo, float hi, float rest, const char* tip = nullptr);

  Renderer& r_;
  Client& client_;
  Ui ui_;
  Tab tab_ = General;
  float scroll_ = 0;
  int rebind_ = -1;    // Action index currently waiting for a key press, or -1
  float time_ = 0;
};

}  // namespace neo
