#pragma once
#include "client/catalog.h"
#include "gfx/renderer.h"

namespace neo {
struct Rig;

struct Bestiary {
  std::vector<DataBlock> pages, presets;
  bool load(const std::string& path, std::string& error);
  // Expand a template plus overrides into a canonical, portable set of traits.
  DataBlock resolve(const DataBlock& input) const;
};

struct Surface {
  Bone bone;
  Vec3 pivot;
  float flap = 0, sway = 0;
  std::vector<Vertex3> vertices;
};
struct Creature {
  std::vector<Surface> surfaces;
  void draw(Renderer& r, const Mat4 bones[], float time, float wingBeat, float swing, float flash) const;
};

void growCreature(Rig& rig, const DataBlock& traits, bool fine);
}
