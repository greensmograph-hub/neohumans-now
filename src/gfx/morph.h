// The adjustable human. Mixes MakeHuman's shape targets (baked by tools/mhbake) into a BodyMesh.
// This runs once when a body is made or a slider moves, never per frame: in battle a reshaped hero
// costs the same to draw as any other.
#pragma once
#include <string>
#include <vector>
#include "core/datafile.h"
#include "gfx/body.h"

namespace neo {

struct BodyShape {
  float sex = .5f;       // 0 female, 1 male
  float age = 0;         // 0 young adult, 1 old
  float muscle = .5f, weight = .5f;   // .5 is average; up to 1.25 for the larger than life
  float proportion = .8f;             // 0 odd, 1 heroic
  float bust = .5f;
  std::vector<float> sliders;         // -1..1, in the order of MorphSet::sliders()
};

enum class Detail { Crowd, Battle, Close };

struct Garment {
  float length = 0, flare = 0;   // a skirt or coat tails, 0..1; length 0 for none
  bool shod = false;             // in boots: the toes become one rounded toecap
};

class MorphSet {
 public:
  struct Slider { std::string name, label, group; int less = -1, more = -1; };
  bool load(const std::string& path, std::string& error);
  const std::vector<Slider>& sliders() const { return sliders_; }
  BodyMesh build(const BodyShape& s, Detail d, Garment g = {}) const;
  // "sex", "muscle" and so on, then one key per slider.
  BodyShape read(const DataBlock& b, const std::string& prefix = "") const;
  void write(const BodyShape& s, std::string& out, const std::string& prefix = "") const;
 private:
  struct Label { uint8_t bone0, bone1, weight0, part, along, pad; int16_t px, pz; };
  struct Offset { uint16_t vertex; int8_t d[3]; };
  struct Morph { std::string name; float scale = 0; std::vector<Offset> offsets; Vec3 joints[kBones]; };
  int find(const std::string& name) const;
  std::vector<Vec3> base_;
  std::vector<Label> labels_;
  Vec3 joints_[kBones];
  std::vector<uint16_t> tris_[6];   // crowd, battle, close, eyes, skirt, fine skirt
  std::vector<Slider> sliders_;
  std::vector<Morph> morphs_;
  int age_[2][2], build_[2][2][3][3], prop_[2][2][3][3], bust_[2][3][3];
};

}  // namespace neo
