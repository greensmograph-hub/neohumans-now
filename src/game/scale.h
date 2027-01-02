// What size does to the rules of movement. Everything follows from height, so a gang member, a
// seven-metre mecha and a thirty-metre kaiju all run through the same code, and a character who
// grows mid-fight changes how they move at once. Nothing else in game/ should test for "is giant".
#pragma once
#include "core/math.h"

namespace neo {

struct ScaleRules {
  float ratio;        // height compared with a 1.8 m person
  float radius;       // body radius, metres
  float mass;         // kilograms, by the cube of height
  float stepUp;       // tallest ledge taken in stride
  float stride;       // metres per pace; giants look slow because their paces are long
  float treadForce;   // walls weaker than this break when walked into
  float trample;      // characters shorter than this are trodden underfoot
  float knockScale;   // how far a given blow throws it
  float shake;        // how much each footfall shakes the camera
  float span;         // how far it reaches in one bound, line or blink, compared with a person
  float pace;         // how fast it crosses the map: gentler than size, or ants would never arrive
  bool usesPaths;     // small things walk round obstacles; large ones go through or over them
};

inline ScaleRules scaleFor(float height, float density = 1) {
  ScaleRules s;
  const float r = s.ratio = height / 1.8f;
  s.radius = .35f * std::pow(r, 1.05f);
  s.mass = 85 * r * r * r * density;
  s.stepUp = .55f * r;
  s.stride = .85f * height;
  s.treadForce = r < 1.9f ? 0 : 24 * r;      // 3.5 m breaks timber and brick, 9 m breaks steel
  s.trample = r < 1.9f ? 0 : height * .45f;
  s.knockScale = 1 / std::pow(std::max(s.mass / 85, .05f), .45f);
  s.shake = r < 1.9f ? 0 : std::min(.05f * r, .6f);
  s.span = std::sqrt(r);
  s.pace = std::pow(r, r < 1 ? .2f : .3f);
  s.usesPaths = r < 1.9f;
  return s;
}

// Who fits into what. A sedan takes a man of 2.4 m with his knees round his ears; nobody of seven
// metres drives one. What is open only has to bear them.
inline bool fitsInside(float who, float machine, bool open) { return who < machine * (open ? 2.1f : 1.7f); }

}  // namespace neo
