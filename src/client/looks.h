// Turns a unit definition into something drawable: a MakeHuman body in a costume, or a rig made of
// voxel parts. Also owns the voxel models for props, hair, weapons, mecha and kaiju.
#pragma once
#include <map>
#include <string>
#include <vector>
#include "client/animation.h"
#include "gfx/renderer.h"

namespace neo {

struct RigPart { Bone bone; ModelId model; Vec3 at; };   // at: offset from the joint in the neutral pose

struct Rig {
  float baseHeight = 1.8f;
  BodyId body = -1;              // a MakeHuman mesh, or -1 for a rig made only of parts
  Vec3 joints[kBones];
  Quat align[kBones];
  std::vector<RigPart> parts;
  std::vector<ModelId> tail;     // from the pelvis outwards
  float tailStep = 0;
  std::vector<ModelId> spine;    // rings of a serpent's body, from the neck back
};

struct Look {
  Rig* rig = nullptr;
  Costume costume;
  std::vector<RigPart> extras;   // hair, weapon
  Color partA, partB;            // tints for voxel parts
  bool cape = false;
  Color capeColor;
};

class Looks {
 public:
  bool load(Renderer& r, const std::string& assets, std::string& error);
  const Look& forUnit(Renderer& r, const UnitDef& d);
  ModelId prop(PropType t) const { return props_[int(t)]; }
 private:
  void buildProps(Renderer& r);
  void buildMecha(Renderer& r);
  void buildKaiju(Renderer& r);
  void buildSea(Renderer& r);    // sea.cpp
  std::map<std::string, Rig> rigs_;
  std::map<std::string, Look> looks_;
  std::map<std::string, ModelId> shared_;
  ModelId props_[int(PropType::Count)] = {};
};

}  // namespace neo
