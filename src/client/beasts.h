// Creatures on screen: the recipes that are known, their skins, and drawing one from what it is doing.
// Shared by the battle and the lair, where creatures are made.
#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "beast/motion.h"
#include "gfx/renderer.h"

namespace neo {

struct BeastKind {
  Beast recipe;
  BeastShape shape;
  SkinId skin = -1;
  float scale(float height) const { return height / shape.skeleton.height; }   // metres per recipe unit at this height
};
struct BeastLight { Color glow = rgb(0, 0), silhouette = rgb(0, 0); float flash = 0; Outline outline = Outline::None; };

class Bestiary {
 public:
  void load(const std::vector<DataBlock>& data, std::vector<std::string>& errors);
  // Adds a creature, or gives a known one a new shape.
  void put(const Beast& b);
  void drop(const std::string& id);
  const Beast* find(const std::string& id) const;
  const std::vector<Beast>& all() const { return beasts_; }
  // The built creature. Made the first time it is asked for. Null if the id is unknown.
  const BeastKind* kind(Renderer& r, const std::string& id);

 private:
  std::vector<Beast> beasts_;
  std::map<std::string, std::unique_ptr<BeastKind>> kinds_;
};

// Builds or rebuilds the skin of k from its recipe.
void buildKind(Renderer& r, BeastKind& k);
void drawBeast(Renderer& r, const BeastKind& k, BeastMotion& m, const BeastDoing& d, const BeastLight& l);

void drawBeastFace(Renderer& r, const Beast& b, float x, float y, float size);   // a small portrait for the interface

}  // namespace neo
