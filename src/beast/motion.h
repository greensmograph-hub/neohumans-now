// Brings a skeleton to life. Nothing is recorded: gaits, wing beats, swimming strokes and attacks are
// worked out from the shape, its real size and what the body is doing. Keeps a little state between
// frames so that changes are smooth. Presentation only: the battle never reads it.
#pragma once
#include <vector>
#include "beast/shape.h"

namespace neo {

enum class BeastMode : uint8_t { Ground, Air, Water, Thrown, Leap, Dash };
enum class BeastAct : uint8_t { None, Bite, Claw, Gore, TailSweep, Slam, Breath, Roar, Lash, Peck };

struct BeastDoing {
  Vec3 pos, vel;                // metres, metres a second
  float yaw = 0, pitch = 0, bank = 0;
  float scale = 1;              // metres per recipe unit
  BeastMode mode = BeastMode::Ground;
  float leap = 0;               // 0..1 through a leap
  float tumble = 0;             // radians, when thrown hard
  bool down = false, crouched = false, alert = false;
  BeastAct act = BeastAct::None;
  float actAt = 0;              // 0..1 through the act
  int combo = 0;
  float time = 0, dt = 0, seed = 0;
  // Ground height at a spot, so that feet find kerbs and rubble. Null for flat ground at pos.y.
  float (*ground)(const void* ctx, float x, float y, float z) = nullptr;
  const void* ctx = nullptr;
};

class BeastMotion {
 public:
  void reset() { fresh_ = true; }
  void step(const Beast& b, const Skeleton& sk, const BeastDoing& d);
  const std::vector<Mat4>& bones() const { return world_; }   // rest pose to world
  bool blink() const { return blink_; }
  Vec3 mouth() const { return mouth_; }                       // in the world
  Mat4 root() const { return root_; }

 private:
  std::vector<Quat> turn_;      // each bone's rotation from its rest pose, in body space
  std::vector<Vec3> at_;        // where each bone starts, in body space
  std::vector<Mat4> world_;
  Mat4 root_;
  Vec3 mouth_;
  float stride_ = 0, wave_ = 0, flap_ = 0;   // phases, in cycles
  float go_ = 0, gait_ = 0, yawRate_ = 0, lastYaw_ = 0, air_ = 0, swim_ = 0, fall_ = 0, loose_ = 0, crouch_ = 0, effort_ = 0, speed_ = 0, climb_ = 0;
  Vec3 drift_;
  bool fresh_ = true, blink_ = false;
};

}  // namespace neo
