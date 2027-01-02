// Add-on pieces for characters: hair, headgear, ears, shoulders, wings, tails and weapons. Each is a
// small function that says what material is at a point, sampled into voxels at two sizes: fine for
// the hero creator, coarse for battle. To add one, add a line to kParts in parts.cpp.
#pragma once
#include <map>
#include <string>
#include <vector>
#include "gfx/body.h"
#include "gfx/renderer.h"

namespace neo {

struct RigPart {
  Bone bone = Pelvis;
  ModelId model = -1;
  Vec3 at;                        // offset from the joint in the neutral pose
  Vec3 scale = {1, 1, 1};
  Color tintA, tintB;
  bool ownTints = false;          // otherwise the look's own two
  float flap = 0;                 // wings: how far they beat, signed by side
  float emissive = 0;
};

// How one body's head and limbs compare with the body the parts were modelled on.
struct Fit { Vec3 waist, waistScale = {1,1,1}; float wrist = .24f, shin = .4f; Vec3 head, headScale = {1, 1, 1}, handAt = {0, -.08f, 0}; float shoulder = 1, back = 1, backAt = -.12f, hand = 1; };

struct TailShape { std::vector<ModelId> pieces; float step = 0; Vec3 root; float droop = 0; };

class Parts {
 public:
  void reference(const BodyMesh& m);              // the body everything is modelled on
  Fit fit(const BodyMesh& m) const;
  static const std::vector<std::string>& names(const std::string& slot);   // what a slot offers, "none" first
  // Adds the named part of a slot to out. Unknown names add nothing.
  void add(Renderer& r, const std::string& slot, const std::string& name, bool fine, const Fit& f, Color a, Color b, std::vector<RigPart>& out);
  TailShape tail(Renderer& r, const std::string& name, bool fine);
 private:
  struct HeadBox { Vec3 centre, half; };
  static HeadBox headBox(const BodyMesh& m);
  HeadBox box_;
  float armGirth_ = .05f, backDepth_ = -.12f;
  std::map<std::string, ModelId> models_;
};

}  // namespace neo
