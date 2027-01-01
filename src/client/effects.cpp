#include "client/effects.h"

namespace neo {

void Effects::load(const std::vector<DataBlock>& data, std::vector<std::string>& errors) {
  for (auto& b : data) {
    auto pair = [&](const char* k, float& x, float& y) { auto l = b.list(k); if (!l.empty()) { x = float(std::atof(l[0].c_str())); y = l.size() > 1 ? float(std::atof(l[1].c_str())) : x; } };
    if (b.type == "layer") {
      Layer l;
      const std::string kind = b.str("kind", "puff");
      if (kind != "cube" && kind != "puff" && kind != "glow") errors.push_back(b.where + ": unknown kind '" + kind + "'");
      l.kind = kind == "cube" ? 0.f : kind == "puff" ? 1.f : 2.f;
      l.count = b.num("count", l.count);
      pair("life", l.life0, l.life1); pair("size", l.size0, l.size1); pair("speed", l.speed0, l.speed1);
      const std::string shape = b.str("shape", "sphere");
      l.shape = shape == "ring" ? Shape::Ring : shape == "cone" ? Shape::Cone : shape == "up" ? Shape::Up : Shape::Sphere;
      l.area = b.num("area", l.area); l.lift = b.num("lift"); l.gravity = b.num("gravity"); l.drag = b.num("drag"); l.alpha = b.num("alpha", 1);
      l.a = b.color("color", rgb(0xffffff)); l.b = b.color("color_end", l.a);
      l.tint = b.flag("tint"); l.bounce = b.flag("bounce"); l.fixedSize = b.flag("fixed_size");
      layers_[b.id] = l;
    } else if (b.type == "effect") {
      Effect e;
      e.layers = b.list("layers");
      pair("light", e.lightRadius, e.lightPower);
      if (b.find("light_color")) e.light = b.color("light_color", rgb(0xffffff));
      e.shake = b.num("shake");
      for (auto& l : e.layers) if (!layers_.count(l)) errors.push_back(b.where + ": unknown layer '" + l + "'");
      effects_[b.id] = e;
    } else errors.push_back(b.where + ": expected layer or effect");
  }
}

void Effects::spawn(const Layer& l, Vec3 pos, float size, Vec3 dir, Color tint) {
  // Bigger blasts get more particles, but sub-linearly, and the budget thins everything out near the cap.
  const float room = 1 - float(live_.size()) / kMaxParticles;
  int n = int(l.count * std::clamp(std::sqrt(size), .4f, 4.f) * std::min(room * 2, 1.f) + rng_.unit());
  for (; n > 0 && live_.size() < kMaxParticles; n--) {
    Live p{};
    Vec3 r = rng_.inSphere(), v;
    switch (l.shape) {
      case Shape::Sphere: v = normalize(r); v.y = std::fabs(v.y) * .8f + .1f; break;
      case Shape::Ring: v = normalize(Vec3{r.x, 0, r.z}) + Vec3{0, .12f, 0}; break;
      case Shape::Cone: v = normalize(dir + r * .55f); break;
      case Shape::Up: v = normalize(Vec3{r.x * .5f, 1, r.z * .5f}); break;
    }
    p.pos = pos + r * (l.area * size);
    p.vel = v * (rng_.range(l.speed0, l.speed1) * std::clamp(std::sqrt(size) * .7f, .5f, 3.f));
    p.life = rng_.range(l.life0, l.life1);
    const float s = l.fixedSize ? rng_.range(.75f, 1.3f) : size * .42f * rng_.range(.7f, 1.25f);
    p.size0 = l.size0 * s; p.size1 = l.size1 * s;
    p.spin = rng_.range(0.f, 10.f); p.spinRate = rng_.range(-9.f, 9.f);
    p.lift = l.lift; p.gravity = l.gravity; p.drag = l.drag; p.alpha = l.alpha; p.kind = l.kind;
    p.a = l.tint ? mix(tint, rgb(0xffffff), .35f) : l.a;
    p.b = l.tint ? tint : l.b;
    p.bounce = l.bounce;
    live_.push_back(p);
  }
}

void Effects::play(const std::string& name, Vec3 pos, float size, Vec3 dir, Color tint) {
  auto e = effects_.find(name);
  if (e == effects_.end()) e = effects_.find("fire");
  if (e == effects_.end()) return;
  const Effect& f = e->second;
  for (auto& l : f.layers) if (auto i = layers_.find(l); i != layers_.end()) spawn(i->second, pos, size, normalize(dir), tint);
  if (f.lightRadius > 0) lights_.push_back({pos + Vec3{0, .6f, 0}, f.lightRadius * std::max(size, .6f) + 2, 0, .12f + .06f * size, toVec3(f.light.a ? f.light : tint) * f.lightPower});
  shake_ = std::max(shake_, f.shake * std::min(size * .22f, 1.6f));
}

void Effects::debris(const std::vector<RemovedVoxel>& voxels, Vec3 origin, Vec3 push) {
  const size_t step = live_.size() > kMaxParticles / 2 ? 3 : 1;
  for (size_t i = 0; i < voxels.size() && live_.size() < kMaxParticles; i += step) {
    const RemovedVoxel& v = voxels[i];
    const Material& m = material(v.mat);
    Live p{};
    p.pos = v.pos;
    Vec3 out = normalize(v.pos - origin + Vec3{0, .4f, 0});
    p.vel = out * rng_.range(2.f, 9.f) + push * rng_.range(.15f, .6f) + Vec3{0, rng_.range(1.f, 6.f), 0};
    p.life = rng_.range(1.1f, 2.8f);
    p.size0 = kVoxel * rng_.range(.5f, 1.05f); p.size1 = p.size0 * .8f;
    p.spin = rng_.range(0.f, 6.f); p.spinRate = rng_.range(-14.f, 14.f);
    p.gravity = 20; p.alpha = 1; p.kind = 0; p.bounce = true;
    p.a = mix(m.color, rgb(0x000000), rng_.range(0.f, .3f)); p.b = p.a;
    live_.push_back(p);
    if (i % 5 == 0) spawn(layers_["step_dust"], v.pos, .8f, {0, 1, 0}, m.color);
  }
}

void Effects::trail(Vec3 pos, float size, Color c, bool smoke) {
  if (live_.size() > kMaxParticles * 3 / 4) return;
  Live p{};
  p.pos = pos;
  p.life = smoke ? .7f : .22f;
  p.size0 = size; p.size1 = smoke ? size * 2.6f : size * .2f;
  p.spin = rng_.range(0.f, 9.f); p.lift = smoke ? 1.f : 0.f; p.drag = 2; p.alpha = smoke ? .4f : .8f; p.kind = smoke ? 1.f : 2.f;
  p.a = c; p.b = c;
  live_.push_back(p);
}
void Effects::beam(Vec3 a, Vec3 b, float w, Color c, float life) {
  beams_.push_back({a, b, w, 0, life, c, false, rng_.next()});
  const float len = length(b - a);
  for (float t = 0; t < len; t += 7) lights_.push_back({a + normalize(b - a) * t, 7, 0, life * 1.3f, toVec3(c) * 1.5f});
}
void Effects::lightning(Vec3 a, Vec3 b, Color c, float life) { beams_.push_back({a, b, .16f, 0, life, c, true, rng_.next()}); }
void Effects::ring(Vec3 c, float r, Color col, float life, Vec3 dir) { rings_.push_back({c, dir, r, 0, life, col}); }
void Effects::slash(Vec3 at, Vec3 dir, float size, Color c) {
  Layer l;
  l.kind = 2; l.count = 4; l.life0 = .05f; l.life1 = .12f; l.size0 = .14f; l.size1 = .03f; l.speed0 = 4; l.speed1 = 9; l.shape = Shape::Cone; l.tint = true; l.fixedSize = true;
  spawn(l, at, size, dir, c);
}

void Effects::update(float dt, const World& world) {
  for (size_t i = 0; i < live_.size();) {
    Live& p = live_[i];
    if ((p.age += dt) >= p.life) { p = live_.back(); live_.pop_back(); continue; }
    p.vel.y += (p.lift * 2 - p.gravity) * dt;
    if (p.drag > 0) p.vel = p.vel * std::max(0.f, 1 - p.drag * dt);
    p.pos += p.vel * dt;
    p.spin += p.spinRate * dt;
    if (p.bounce && p.vel.y < 0) {
      const float g = world.groundHeight(p.pos.x, p.pos.z) + p.size0 * .4f;
      if (p.pos.y < g) { p.pos.y = g; p.vel = {p.vel.x * .45f, -p.vel.y * .32f, p.vel.z * .45f}; p.spinRate *= .4f; if (p.vel.y < .8f) { p.vel = {}; p.spinRate = 0; p.bounce = false; p.gravity = 0; } }
    }
    i++;
  }
  auto age = [dt](auto& v) { for (size_t i = 0; i < v.size();) { if ((v[i].age += dt) >= v[i].life) { v[i] = v.back(); v.pop_back(); } else i++; } };
  age(beams_); age(rings_); age(lights_);
}

static void ribbon(std::vector<Vertex3>& out, Vec3 a, Vec3 b, Vec3 view, float w, Color c) {
  Vec3 s = normalize(cross(b - a, view)) * (w * .5f);
  for (Vec3 p : {a - s, a + s, b + s, a - s, b + s, b - s}) out.push_back({p, c});
}

void Effects::draw(Renderer& r, const Camera& cam, const World& world) {
  out_.clear();
  for (auto& p : live_) {
    const float t = p.age / p.life;
    Color c = mix(p.a, p.b, t);
    float a = p.alpha;
    if (p.kind > .5f) a *= t < .12f && p.kind < 1.5f ? t / .12f : 1 - (t - .12f) / .88f;
    c.a = uint8_t(clamp01(a) * 255);
    // Puffs swell fast, then drift.
    const float grow = p.kind > .5f && p.kind < 1.5f ? 1 - (1 - t) * (1 - t) : t;
    float s = lerp(p.size0, p.size1, grow);
    if (p.kind < .5f && t > .8f) s *= (1 - t) * 5;
    out_.push_back({p.pos, s, c, p.spin, p.kind});
  }
  r.particles(out_);

  std::vector<Vertex3> v;
  for (auto& b : beams_) {
    const float k = 1 - b.age / b.life;
    if (b.jagged) {
      if (std::fmod(b.age * 40, 3.f) > 2.2f) continue;  // flicker
      Rng g(b.seed + uint32_t(b.age * 24));
      const float len = length(b.b - b.a);
      const int n = std::max(3, int(len / 1.3f));
      Vec3 prev = b.a;
      for (int i = 1; i <= n; i++) {
        Vec3 p = lerp(b.a, b.b, float(i) / float(n));
        if (i < n) p += g.inSphere() * std::min(len * .07f, 1.1f);
        ribbon(v, prev, p, cam.back, b.width * 4, withAlpha(b.c, .3f * k));
        ribbon(v, prev, p, cam.back, b.width, withAlpha(rgb(0xffffff), k));
        if (g.chance(.25f)) ribbon(v, p, p + g.inSphere() * 2.2f, cam.back, b.width * .7f, withAlpha(b.c, .8f * k));
        prev = p;
      }
    } else {
      const float w = b.width * (.6f + .4f * std::sin(b.age * 90)) * (.3f + .7f * k);
      ribbon(v, b.a, b.b, cam.back, w * 2.6f, withAlpha(b.c, .28f * k));
      ribbon(v, b.a, b.b, cam.back, w * 1.3f, withAlpha(b.c, .7f * k));
      ribbon(v, b.a, b.b, cam.back, w * .5f, withAlpha(rgb(0xffffff), k));
    }
  }
  if (!v.empty()) r.glow(v.data(), int(v.size()));

  v.clear();
  for (auto& g : rings_) {
    const float t = g.age / g.life, rad = g.radius * (1 - (1 - t) * (1 - t) * (1 - t)), w = std::max(.25f, g.radius * .16f * (1 - t));
    const bool wedge = length(g.dir) > .1f;
    const float mid = wedge ? dirYaw(g.dir) : 0, half = wedge ? .95f : kPi;
    const int n = std::clamp(int(g.radius * 4), 16, 64);
    const Color c = withAlpha(g.col, .8f * (1 - t)), z = withAlpha(g.col, 0);
    auto at = [&](float a, float q) { Vec3 p = g.c + yawDir(a) * q; p.y = std::max(world.groundHeight(p.x, p.z) + .12f, g.c.y); return p; };
    for (int i = 0; i < n; i++) {
      const float a0 = mid - half + 2 * half * float(i) / float(n), a1 = mid - half + 2 * half * float(i + 1) / float(n);
      Vec3 p0 = at(a0, std::max(rad - w, 0.f)), p1 = at(a1, std::max(rad - w, 0.f)), q0 = at(a0, rad), q1 = at(a1, rad);
      v.insert(v.end(), {{p0, z}, {q0, c}, {q1, c}, {p0, z}, {q1, c}, {p1, z}});
    }
  }
  if (!v.empty()) r.glow(v.data(), int(v.size()));
  for (auto& l : lights_) r.light({l.pos, l.radius, l.color * (1 - l.age / l.life)});
}

}  // namespace neo
