// Turns a recipe into a skin and a skeleton.
//
// Every piece is a tube swept along bones. Where tubes meet, their points are pushed out onto one
// smoothly blended surface and take their shading from it, so a leg grows out of a flank instead of
// poking through it. That costs far fewer triangles than wrapping the whole animal in an even net.
#pragma once
#include "beast/beast.h"

namespace neo {

struct LimbRig {
  LimbKind kind = LimbKind::Leg;
  int recipe = 0;             // index into Beast::limbs
  float side = 1;             // +1 left, -1 right, 0 in the middle
  int bone = 0, segments = 0; // the chain: bone .. bone + segments - 1
  int foot = -1;              // the bone after the chain, for legs and arms
  int ray = -1, rays = 0;     // wing fingers
  int parent = 0;             // the spine bone it hangs from
  float at = 0;
  float reach = 0;            // length of the chain
  float drop = 0;             // height of the ankle above the ground at rest
  std::vector<Vec3> joints;   // segments + 1 points at rest
};
struct HeadRig {
  int neck = 0, necks = 0;    // for extra heads: a neck chain of its own. For the first, the front of the spine.
  int head = 0, jaw = -1, jaw2 = -1;
  int trunk = -1, trunks = 0;
  float fan = 0;              // which way this head leans, -1..1
  bool chest = false;         // a face in the body, which hardly moves by itself
  Vec3 mouth;                 // at rest
};

struct Skeleton {
  struct Joint { int parent = -1; Vec3 pos; };
  std::vector<Joint> bones;
  int spine = 0;              // spine bones are 0 .. spine - 1, from the tail to the head
  int root = 0;               // the spine bone the body turns about; those before it trail, those after lead
  int hips = 0, shoulders = 0;   // the spine bones where the rear and front limbs hang
  std::vector<LimbRig> limbs;
  std::vector<HeadRig> heads;
  int legs = 0;               // how many reach the ground
  float height = 1;           // highest point at rest: maps to Beast::size
  float length = 1, girth = .2f;  // along the spine; the thickest half-height
  float legLength = 0;        // average
  float belly = 0;            // lowest point of the body at rest, without limbs
  float reachBack = 0, reachFront = 0, halfWidth = .2f;
};

struct BeastShape {
  SkinMesh mesh[2];           // full and low detail
  Skeleton skeleton;
  float volume = 0;           // in recipe units cubed
  float limbVolume = 0;
};

BeastShape buildShape(const Beast& b);

}  // namespace neo
