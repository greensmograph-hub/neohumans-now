// Draws the water: a moving sheet where it moves, two triangles a tile where it lies calm.
// The renderer calls draw() after everything solid. Knows nothing of the simulation, only heights.
#pragma once
#include <functional>
#include <string>
#include <vector>
#include "core/math.h"
#include "gfx/gl.h"

namespace neo {

class WaterPass {
 public:
  static constexpr int kTile = 16;         // cells along a tile
  static constexpr float kCell = .5f;      // metres

  // Full source of the two shaders, for the renderer to compile: common and lighting go in front.
  static std::string vertex(const std::string& common);
  static std::string fragment(const std::string& common, const std::string& lighting);
  void init(gl::uint program) { program_ = program; }
  void resize(int cells);                  // per side; forgets everything
  // texels: kTile * kTile pairs of surface height and foam, or null if they have not changed.
  void setTile(int tx, int tz, bool wet, bool moving, const float* texels);
  // Expects blending on and the ground heights bound as uHeight. Returns triangles drawn.
  int draw(float restLevel, float groundN, float groundStep, bool coarse, const std::function<bool(Vec3, float)>& inView);

 private:
  void upload();
  gl::uint program_ = 0, texture_ = 0, vao_ = 0, vbo_ = 0;
  int n_ = 0, t_ = 0;
  bool fresh_ = true;
  std::vector<float> texels_;
  std::vector<uint8_t> state_, dirty_;     // state: 0 dry, 1 calm, 2 moving
  std::vector<float> list_[2];
};

}  // namespace neo
