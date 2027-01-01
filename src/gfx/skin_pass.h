// Draws creatures: smooth meshes with skeletons of any shape (core/skin.h). One draw call for all
// the creatures of a kind. The renderer owns one of these and calls it between its own passes.
#pragma once
#include <string>
#include <vector>
#include "core/skin.h"
#include "gfx/gl.h"

namespace neo {

using SkinId = int;

struct SkinInstance {
  SkinId skin = 0;
  const Mat4* bones = nullptr;   // as many as the skin was added with
  const SkinPaint* paint = nullptr;
  Color glow = rgb(0, 0);        // alpha is strength
  Color silhouette = rgb(0, 0);  // where something hides it; alpha 0 for none
  float flash = 0, fade = 0;
  float scale = 1;               // metres per mesh unit, to choose how much detail to draw
  bool blink = false;
  int outline = 0;               // see Outline in renderer.h
};

class SkinPass {
 public:
  void init(unsigned program, unsigned shadowProgram);
  SkinId add(const SkinMesh lod[2], int bones, float height);
  void update(SkinId id, const SkinMesh lod[2], int bones, float height);
  void remove(SkinId id);

  void begin(float pixelsPerMetre, float time);
  void submit(const SkinInstance& s);
  void upload();
  enum Mode { Shadow, Hidden, Solid, Mark };
  void draw(Mode mode, int& draws, int& triangles);

 private:
  static constexpr int kPaint = 10, kUnit = 9;   // texels of paint per instance; the texture unit used
  struct Mesh { unsigned vao = 0, buf[2] = {}; int indices = 0; };
  struct Skin { Mesh lod[2]; int bones = 0; float height = 1; bool used = false; std::vector<Vec4> queue[2]; int first[2] = {}; };
  void fill(Mesh& m, const SkinMesh& from);
  void drop(Skin& s);
  std::vector<Skin> skins_;
  std::vector<Vec4> texels_;
  unsigned program_ = 0, shadow_ = 0, buffer_ = 0, texture_ = 0;
  size_t capacity_ = 0;
  struct Places { int first, stride, height, hidden; } at_[2] = {};
  float ppm_ = 9, time_ = 0;
  bool any_ = false, marked_ = false;
};

}  // namespace neo
