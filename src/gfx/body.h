// A human body mesh ready to draw, and the 16-bone skeleton everything shares. Made by gfx/morph.h.
#pragma once
#include <vector>
#include "core/math.h"

namespace neo {

enum Bone : int { Pelvis, Spine, Chest, Head, ArmL, ForearmL, HandL, ArmR, ForearmR, HandR, ThighL, ShinL, FootL, ThighR, ShinR, FootR, kBones };
// The bone each one hangs from.
constexpr int kBoneParent[kBones] = {-1, Pelvis, Spine, Chest, Chest, ArmL, ForearmL, Chest, ArmR, ForearmR, Pelvis, ThighL, ShinL, Pelvis, ThighR, ShinR};

struct BodyVertex {  // 24 bytes
  float x, y, z;     // rest position, metres, feet at y = 0
  int8_t nx, ny, nz;
  uint8_t part;      // 0 torso, 1 head, 2 arm, 3 leg, 4 eye, 5 skirt, 6 neck
  uint8_t bone0, bone1, weight0, along;  // along: 0..255 from the start of the part to its end
  int16_t px, pz;    // where the costume is painted from: x and z on a middling body, 32767 = its height.
                     // They stay put when the body is reshaped, so an emblem or a mask does too.
};

struct BodyMesh {
  std::vector<BodyVertex> vertices;
  std::vector<uint16_t> indices;
  Vec3 joints[kBones];     // rest joint positions
  Quat align[kBones];      // turns the rest pose into the neutral pose: standing, arms straight down
  float height = 1.8f;
};

// Works out normals, height and alignment once positions, joints and triangles are in place.
void finishBody(BodyMesh& m);

// What an animation produces: a rotation for each bone relative to its parent, in the neutral pose,
// plus an offset for the whole body. The same pose drives MakeHuman bodies, mecha and kaiju.
struct Pose {
  Quat r[kBones];
  Vec3 offset;
};
// World matrix for each bone. For bodies the matrices act on rest-pose vertices.
void poseToMatrices(const Pose& pose, const Vec3 joints[kBones], const Quat* align, const Mat4& root, Mat4 out[kBones]);

}  // namespace neo
