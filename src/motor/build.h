// Recipe to voxels. Parts hang on the same slots a rig's bones give them: a vehicle is one piece with what
// turns by itself on top, a walker has limbs. Plain data, so that it can be tested with no window.
#pragma once
#include <vector>
#include "motor/machine.h"
#include "voxel/volume.h"

namespace neo {

enum class Slot : uint8_t { Hull, Turret, Rotor, TailRotor, Chest, Head, ArmL, ForearmL, HandL, ArmR, ForearmR, HandR, ThighL, ShinL, FootL, ThighR, ShinR, FootR, Spine, Count };

struct MachinePart { Slot slot = Slot::Hull; Volume v; Vec3 origin; };   // origin: the voxel placed on the joint

struct MachineModel {
  float voxel = .1f;                           // metres
  float height = 1.5f, length = 4, beam = 2;   // metres
  float kg = 1000;
  Vec3 joint[int(Slot::Count)];                // metres from the ground under the middle
  Vec3 seat;                                   // where somebody in an open one sits
  std::vector<MachinePart> parts;
};
MachineModel buildMachine(const Machine& m);

}  // namespace neo
