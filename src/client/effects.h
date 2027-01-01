// Particles and short-lived visuals. What an effect looks like is in assets/data/effects.txt;
// this file only knows how to run it. A fixed pool with a hard cap keeps big fights cheap.
#pragma once
#include <map>
#include <string>
#include <vector>
#include "core/datafile.h"
#include "core/random.h"
#include "gfx/renderer.h"
#include "world/world.h"

namespace neo {

class Effects {
 public:
  static constexpr size_t kMaxParticles = 5000;

  void load(const std::vector<DataBlock>& data, std::vector<std::string>& errors);
  // size scales counts, spread and particle sizes. tint is used by layers marked tint = true.
  void play(const std::string& effect, Vec3 pos, float size, Vec3 dir = {0, 1, 0}, Color tint = rgb(0xffffff));
  void debris(const std::vector<RemovedVoxel>& voxels, Vec3 origin, Vec3 push);
  void trail(Vec3 pos, float size, Color c, bool smoke);        // one puff left behind by something moving
  void beam(Vec3 a, Vec3 b, float width, Color c, float life);
  void lightning(Vec3 a, Vec3 b, Color c, float life);
  void ring(Vec3 centre, float radius, Color c, float life, Vec3 dir = {});  // dir: a wedge rather than a full ring
  void slash(Vec3 at, Vec3 dir, float size, Color c);

  void update(float dt, const World& world);
  void draw(Renderer& r, const Camera& cam, const World& world);
  float takeShake() { return std::exchange(shake_, 0.f); }
  size_t count() const { return live_.size(); }
  void clear() { live_.clear(); beams_.clear(); rings_.clear(); lights_.clear(); }

 private:
  enum class Shape { Sphere, Ring, Cone, Up };
  struct Layer {
    float kind = 1;  // as Particle::soft
    float count = 8, life0 = .3f, life1 = 1, size0 = .3f, size1 = 1, speed0 = 0, speed1 = 0, area = .1f, lift = 0, gravity = 0, drag = 0, alpha = 1;
    Shape shape = Shape::Sphere;
    Color a, b;
    bool tint = false, bounce = false, fixedSize = false;
  };
  struct Effect { std::vector<std::string> layers; float lightRadius = 0, lightPower = 0, shake = 0; Color light = rgb(0, 0); };
  struct Live { Vec3 pos, vel; float age, life, size0, size1, spin, spinRate, lift, gravity, drag, alpha, kind; Color a, b; bool bounce; };
  struct Beam { Vec3 a, b; float width, age, life; Color c; bool jagged; uint32_t seed; };
  struct RingFx { Vec3 c, dir; float radius, age, life; Color col; };
  struct Glow { Vec3 pos; float radius, age, life; Vec3 color; };

  void spawn(const Layer& l, Vec3 pos, float size, Vec3 dir, Color tint);
  std::map<std::string, Layer> layers_;
  std::map<std::string, Effect> effects_;
  std::vector<Live> live_;
  std::vector<Beam> beams_;
  std::vector<RingFx> rings_;
  std::vector<Glow> lights_;
  std::vector<Particle> out_;
  float shake_ = 0;
  Rng rng_{77};
};

}  // namespace neo
