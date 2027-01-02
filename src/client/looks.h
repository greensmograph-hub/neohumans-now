// Turns a unit definition into something drawable: a MakeHuman body in a costume, or a rig made of
// voxel parts. Also owns the voxel models for props, hair, weapons, mecha and kaiju.
#pragma once
#include <map>
#include <string>
#include <vector>
#include "client/animation.h"
#include "client/catalog.h"
#include "client/parts.h"
#include "gfx/morph.h"
#include "gfx/renderer.h"
#include "motor/build.h"

namespace neo {

struct Rig {
  float baseHeight = 1.8f;
  BodyId body = -1;              // a human mesh, or -1 for a rig made only of parts
  Vec3 joints[kBones];
  Quat align[kBones];
  Fit fit;
  std::vector<RigPart> parts;
  TailShape tail;
  std::string made;              // what it was made from
  std::vector<ModelId> spine;    // rings of a serpent's body, from the neck back
};

enum CapeStyle { NoCape, LongCape, ShortCape, TatteredCape, SplitCape, Scarf,
                 Pennant, ShellCape, ForkCape, Streamers, Petals, SailCape, Stole, Icicles, Swallowtail, CometCape };

struct Look {
  Rig* rig = nullptr;
  Costume costume;
  std::vector<RigPart> extras;   // hair, headgear, wings, weapon
  Color partA, partB;            // tints for voxel parts that bring none of their own
  TailShape tail;
  Color tailA, tailB;
  int cape = NoCape, capeWeave = 0;
  Color capeColor, capeLining;
};

class Looks {
 public:
  bool load(Renderer& r, const std::string& assets, std::string& error);
  const Look& forUnit(Renderer& r, const UnitDef& d);
  // A rig made at run time from a player's or a faction's design (client/motors.cpp).
  void setRig(Renderer& r, const std::string& name, const MachineModel& m, float standsFor = 0);   // standsFor: the height of a unit it is drawn at
  void forget(const std::string& unitId) { looks_.erase(unitId); }   // after the unit's look has changed
  // The hero creator's preview: the detailed body, reshaped in place. Good until the next call.
  Look closeUp(Renderer& r, const std::string& body, const DataBlock& look);
  // Multi-hero showcase preview: caches each distinct body shape separately so multiple heroes can be drawn together.
  Look preview(Renderer& r, const std::string& body, const DataBlock& look);
  const Catalog& catalog() const { return catalog_; }
  const MorphSet& shapes() const { return shapes_; }
  // A body preset with the look's own "shape." keys on top.
  BodyShape shapeOf(const std::string& body, const DataBlock& look) const;
  ModelId prop(PropType t) const { return props_[int(t)]; }
 private:
  Look make(Renderer& r, const std::string& body, const DataBlock& look, bool fine);
  Rig& human(Renderer& r, const std::string& body, const DataBlock& look, bool fine);
  Catalog catalog_;
  MorphSet shapes_;
  Parts parts_;
  void buildProps(Renderer& r);
  void buildMecha(Renderer& r);
  void buildKaiju(Renderer& r);
  void buildSea(Renderer& r);    // sea.cpp
  void buildMachines(Renderer& r);   // machines.cpp
  std::map<std::string, Rig> rigs_;
  std::map<std::string, Look> looks_;
  ModelId props_[int(PropType::Count)] = {};
};

}  // namespace neo
