// Poses made from what a unit is doing. Works for anything with the 16-bone skeleton.
#pragma once
#include "game/game.h"
#include "gfx/body.h"

namespace neo {
// The pose the unit should be heading for right now.
// held: what is in the unit's hands, or null.
Pose targetPose(const Unit& u, float time, const Object* held = nullptr);
// Where a held object goes, given the hands. rest is how it sits when nobody is swinging it.
Mat4 heldTransform(const Unit& u, const Object& o, Vec3 handL, Vec3 handR, float yaw);
Mat4 thrownTransform(const Object& o, float alpha);
// Moves `current` towards `target`. Snappy for people, heavier for giants.
void blendPose(Pose& current, const Pose& target, float dt, float scaleRatio);
// The same for a unit crossing the city in style (travel_look.cpp). p starts as a flat-out run.
void poseTravel(Pose& p, const Unit& u, float time);
Quat leanTravel(const Unit& u, float alpha);
bool travelHidden(const Unit& u);   // between here and there
// Where the body stands and how it leans, including flight banking and tumbling.
Mat4 rootTransform(const Unit& u, float alpha, float baseHeight);
}
