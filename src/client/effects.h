// Particles and short-lived visuals. What an effect looks like is in assets/data/effects*.txt;
// this file only knows how to run it. A fixed pool with a hard cap, and a limit on how much of
// the screen smoke may cover, keep big fights cheap. docs/EFFECTS.md is the guide.
#pragma once
#include <deque>
#include <map>
#include <string>
#include <utility>
#include <vector>
#include "core/datafile.h"
#include "core/random.h"
#include "gfx/renderer.h"
#include "world/world.h"

namespace neo {

// The points in a power's life that have a look of their own.
enum class Moment { Cast, Hit, Area, Wave, Dash, Slash, Aura, Count };

class Effects {
 public:
  static constexpr size_t kMaxParticles = 5000;

  // particles: share of the usual number. smoke: how many times over smoke and fire may cover the screen.
  void setBudget(float particles, float smoke) { share_ = particles; smoke_ = smoke; }
  void load(const std::vector<DataBlock>& data, std::vector<std::string>& errors);
  static std::vector<DataBlock> read(const std::string& dataDir, std::vector<std::string>& errors);  // every effects*.txt

  // One-off effects. size scales counts, spread and particle sizes. tint is used by effects without a palette of
  // their own; recolor uses it even then, for heroes with fire of another colour.
  void play(const std::string& effect, Vec3 pos, float size, Vec3 dir = {0, 1, 0}, Color tint = rgb(0xffffff), bool recolor = false);
  // The effect a [look] names for that moment. Unknown looks fall back to a plain one in the power's colour.
  void power(const std::string& look, Moment m, Vec3 pos, float size, Vec3 dir = {0, 1, 0}, Color tint = rgb(0xffffff), bool recolor = false);
  void powerBeam(const std::string& look, Vec3 a, Vec3 b, float width, Color tint, float life = 0, bool recolor = false);
  // A projectile in flight; call every frame. dt 0 draws it without leaving a trail.
  void powerBolt(const std::string& look, Vec3 pos, Vec3 vel, float radius, Color tint, float dt, bool recolor = false);

  // Lasting effects. sustain() is called every frame for something that follows a unit (pos = feet, size = height).
  void sustain(const std::string& effect, Vec3 pos, float size, float dt, Color tint = rgb(0xffffff), bool recolor = false);
  // field() stays on the ground by itself: flames, ice, gas. Returns a number for stopField.
  int field(const std::string& effect, Vec3 pos, float radius, float seconds, Color tint = rgb(0xffffff), bool recolor = false);
  void stopField(int id);

  void debris(const std::vector<RemovedVoxel>& voxels, Vec3 origin, Vec3 push);
  void trail(Vec3 pos, float size, Color c, bool smoke);        // one puff left behind by something moving
  void beam(const std::string& style, Vec3 a, Vec3 b, float width, Color tint, float life = 0, bool recolor = false);
  void ring(Vec3 centre, float radius, Color c, float life, Vec3 dir = {});  // dir: a wedge rather than a full ring

  void update(float dt, const World& world);
  void draw(Renderer& r, const Camera& cam, const World& world);
  float takeShake() { return std::exchange(shake_, 0.f); }
  Color takeFlash() { return std::exchange(flash_, rgb(0, 0)); }   // whole-screen tint, alpha is strength
  void clear();

  bool has(const std::string& effect) const { return effects_.count(effect) != 0; }
  bool hasLook(const std::string& look) const { return lookFor(look) != looks_.end(); }
  std::vector<std::string> effectNames() const;
  std::vector<std::string> lookNames() const;
  const std::string& moment(const std::string& look, Moment m) const;   // the effect's name, or ""
  const std::string& beamOf(const std::string& look) const;
  const std::string& boltOf(const std::string& look) const;
  size_t count() const { return live_.size(); }
  float coverage() const { return coverage_; }   // smoke and fire drawn last frame, in screens
  bool finite() const;                            // for tests

 private:
  enum class Shape { Sphere, Ring, Cone, Up, Disc, Cover, Column, Shell, Fall, Wave };
  enum class Grow { Linear, Swell, Pop };
  struct Palette { Color core, main, tail; };
  struct Ink { int role = 0; Color c = rgb(0xffffff); };   // role: 0 this colour, 1 core, 2 main, 3 tail, 4 pale main
  struct Layer {
    float kind = 1;        // as Particle::soft
    int family = 1, style = 0, icon = 0;
    float count = 8, life0 = .3f, life1 = 1, size0 = .3f, size1 = 1, speed0 = 0, speed1 = 0, area = .1f, rise = 0, offset = 0;
    float lift = 0, gravity = 0, drag = 0, alpha = 1, swirl = 0, pull = 0, wobble = 0;
    float delay = 0, over = 0, wave = 0, fadeIn = 0, fadeOut = 1, spin0 = 0, spin1 = 0;
    Shape shape = Shape::Sphere;
    Grow grow = Grow::Linear;
    Ink a, b;
    bool bounce = false, fixedSize = false, exact = false, ground = false;
  };
  struct Use { const Layer* layer; float count = 1, delay = 0; };   // a layer as an effect uses it: "sparks*2@0.1"
  struct Effect {
    std::vector<Use> layers, base;      // base: put down once by field() for its whole life
    float lightRadius = 0, lightPower = 0, shake = 0, flash = 0;
    Ink light{2, {}};
    float ringRadius = 0, ringLife = 0, ringDelay = 0;
    Ink ring{4, {}};
    int arcs = 0;
    std::string sky;                    // a beam that comes down from above
    std::string palette;
  };
  struct BeamStyle { enum Kind { Laser, Jagged, Helix, Hoops, Stream } kind = Laser; float width = 1, life = .35f, sway = 1; bool solid = false; std::vector<Use> layers; std::string palette, end; };
  struct BoltStyle { float kind = 2; int style = 0, icon = 0; float size = .3f, tail = 1.5f, rate = 30, light = 1; bool solid = false; std::vector<Use> layers; std::string palette; };
  struct Look { std::string moments[size_t(Moment::Count)], beam, bolt, palette; };

  struct Live { Vec3 pos, vel, home; float age, life, size, spin, spinRate, seed; const Layer* layer; Color a, b; int field; bool resting; };
  struct Beam { const BeamStyle* style; Vec3 a, b; float width, age, life; Palette c; uint32_t seed; };
  struct RingFx { Vec3 c, dir; float radius, age, life; Color col; };
  struct Glow { Vec3 pos; float radius, age, life; Vec3 color; };
  struct Field { int id; const Effect* effect; Vec3 pos; float radius, left, total; Palette c; };

  std::map<std::string, Look>::const_iterator lookFor(const std::string& names) const;
  static Palette tinted(Color c);
  Palette paletteFor(const std::string& own, const std::string& outer, Color tint, bool recolor) const;
  void run(const Effect& e, Vec3 pos, float size, Vec3 dir, const Palette& c);
  void keepUp(const Effect& e, Vec3 pos, float size, float dt, const Palette& c, float countScale);
  void spawn(const Use& u, Vec3 pos, float size, Vec3 dir, const Palette& c, float countScale = 1, float life = 0, int field = 0, const Vec3* lineEnd = nullptr);
  float detail(Vec3 pos, float size) const;      // fewer particles for what is off screen or far away
  Vec3 settle(Vec3 p) const;                     // down onto the street, roof or water below
  void drawBeam(const Beam& b, const Camera& cam, std::vector<Vertex3>& glow, std::vector<Vertex3>& solid) const;
  std::vector<Use> uses(const DataBlock& b, const char* key, std::vector<std::string>& errors) const;

  std::map<std::string, Palette> palettes_;
  std::map<std::string, Layer> layers_;
  std::map<std::string, Effect> effects_;
  std::map<std::string, BeamStyle> beamStyles_;
  std::map<std::string, BoltStyle> boltStyles_;
  std::map<std::string, Look> looks_;
  Layer chunk_, glassChip_, splinter_, leafBit_, puffTrail_, glowTrail_;
  std::vector<Live> live_;
  std::vector<Beam> beams_;
  std::vector<RingFx> rings_;
  std::vector<Glow> lights_;
  std::vector<Light> steady_;
  std::vector<Field> fields_;
  std::vector<Vertex3> tails_;
  std::vector<Particle> heads_;
  std::vector<Particle> out_[3];   // flat on the ground, smoke, everything else
  const World* world_ = nullptr;
  Camera view_;
  bool seen_ = false;
  float shake_ = 0, coverage_ = 0, keep_ = 1, time_ = 0;
  Color flash_ = rgb(0, 0);
  float share_ = 1, smoke_ = 2.2f;
  size_t cap() const { return size_t(float(kMaxParticles) * (.3f + .7f * share_)); }
  int nextField_ = 1;
  Rng rng_{77};
};

}  // namespace neo
