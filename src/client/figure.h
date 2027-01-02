// Draws one character from its look and a pose. Shared by the battle and the hero creator.
#pragma once
#include "client/looks.h"

namespace neo {

struct FigureLight {
  Color glow = rgb(0, 0), silhouette = rgb(0, 0);
  float flash = 0;
  Outline outline = Outline::None;
  float wingBeat = 0;    // 0 folded and breathing, 1 beating hard
  float tailSwing = 0;
  bool handsFull = false;   // put their own weapon away
};
void drawFigure(Renderer& r, const Look& l, const Mat4 bones[kBones], const FigureLight& f, float time, float seed);

// The cape hangs from a chain of six points that the caller keeps from frame to frame.
struct CapeMotion {
  Vec3 vel, behind, feet;
  float scale = 1, time = 0, dt = 0, seed = 0;
  bool loose = false;    // in the air, where it need not clear the legs
  bool fresh = false;    // start the chain anew
  Outline outline = Outline::None;
};
void drawCape(Renderer& r, const Look& l, const Mat4 bones[kBones], Vec3 chain[6], const CapeMotion& m);

// Visible elemental costume aura (flames, frost, toxic, void, ki, lightning, cosmic, radiant).
Color auraTint(const std::string& aura);
void drawAura(Renderer& r, const std::string& aura, Vec3 feet, float height, float radius, Vec3 camRight, Vec3 camUp, float time, float seed);

}  // namespace neo
