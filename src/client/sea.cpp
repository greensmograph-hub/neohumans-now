// Everything the client shows of the water: the surface, spray, hulls and the sea serpent.
#include "client/client.h"

namespace neo {
using namespace mat;

// Hands the renderer whichever tiles of water changed since the last frame.
void Client::syncWater() {
  WaterSim& w = game_->world.water;
  static_assert(WaterSim::kTile == 16 && kWaterCell == .5f);   // what Renderer::waterTile expects
  float texels[WaterSim::kTile * WaterSim::kTile * 2];
  for (int z = 0; z < w.tiles(); z++)
    for (int x = 0; x < w.tiles(); x++) {
      if (!w.takeChanged(x, z)) continue;
      w.copyTile(x, z, texels, WaterSim::kTile * 2);
      const uint8_t s = w.tile(x, z);
      r_->waterTile(x, z, s != WaterSim::Dry, s == WaterSim::Moving, texels);
    }
}

// What is on and under the water but not a body: bubbles, hydrants.
void Client::drawSea(float dt) {
  if (dt <= 0) return;
  const World& w = game_->world;
  for (auto& s : w.water.springs()) if (r_->visible(s.at, 4)) fx_.play("hydrant_jet", s.at + Vec3{0, .5f, 0}, 1, {0, 1, 0});
  for (auto& u : game_->units) {
    if (!u.active || u.move != Move::Water || !r_->visible(u.pos, u.height)) continue;
    const float chance = hash2f(int(time_ * 60), u.id, 5);
    if (game_->underWater(u) ? chance < .16f : u.sinking > 0 && u.moveTime < 60 && chance < .5f) {
      const float a = hash2f(int(time_ * 60), u.id, 6) * kTau, r = u.radius() * 1.2f;
      const Vec3 p = u.pos + Vec3{std::sin(a) * r, 0, std::cos(a) * r};
      fx_.play("bubbles", {p.x, w.waterSurface(p.x, p.z) + .05f, p.z}, std::min(u.radius(), 2.f));
    }
  }
}

// A ring on the surface over a diver of ours, joined to them by a line, so they are never lost.
void Client::drawDiverMark(const Unit& u, Vec3 p, Color c) {
  const World& w = game_->world;
  const float surface = w.waterSurface(p.x, p.z) + .1f, r = u.radius() + .5f;
  std::vector<Vertex3> v;
  for (int i = 0; i < 20; i += 2) {
    const Vec3 a = yawDir(kTau * float(i) / 20 + time_ * .5f), b = yawDir(kTau * float(i + 1) / 20 + time_ * .5f), m{p.x, surface, p.z};
    for (Vec3 q : {m + a * r, m + b * r, m + b * (r + .16f), m + a * r, m + b * (r + .16f), m + a * (r + .16f)}) v.push_back({q, c});
  }
  const Vec3 s = cam_.right * .05f, top{p.x, surface, p.z}, head = p + Vec3{0, u.height, 0};
  const Color d = withAlpha(c, .5f);
  for (Vec3 q : {head - s, head + s, top + s, head - s, top + s, top - s}) v.push_back({q, d});
  r_->glow(v.data(), int(v.size()));
}

// The body of a serpent, strung along the points the simulation trails behind its head.
void Client::drawSpine(const Unit& u, const Look& l, float alpha, float flash) {
  const auto& models = l.rig->spine;
  if (u.spine.size() != u.prevSpine.size() || models.empty()) return;
  const float speed = length(u.vel), surge = u.diving || u.down ? .25f : 1.f;
  auto joint = [&](size_t i) {
    Vec3 p = lerp(u.prevSpine[i], u.spine[i], alpha) + Vec3{0, u.height * .5f, 0};
    if (i == 0 || u.down) return p;
    // Swims by throwing itself into coils; near the surface they break the water.
    const float k = std::min(float(i) / 3, 1.f), a = game_->time * (1.6f + speed * .16f) - float(i) * .85f;
    const Vec3 along = normalize(u.spine[i - 1] - u.spine[i]);
    return p + Vec3{along.z, 0, -along.x} * (std::sin(a * .8f) * 1.7f * k) + Vec3{0, std::sin(a * .9f) * 1.15f * k * surge, 0};
  };
  Vec3 ahead = joint(0);
  for (size_t i = 1; i < u.spine.size(); i++) {
    const Vec3 p = joint(i), d = normalize(ahead - p);
    ModelInstance m;
    m.model = models[std::min(i - 1, models.size() - 1)];
    const float s = u.height / u.def->height;
    m.xform = makeTransform((p + ahead) * .5f, rotY(dirYaw(d)) * rotX(-std::asin(std::clamp(d.y, -1.f, 1.f))), {s, s, s});
    m.tintA = l.partA; m.tintB = l.partB; m.flash = flash;
    m.emissive = u.act != Act::None ? .35f : 0;
    r_->model(m);
    ahead = p;
  }
}

namespace {
// A ship's hull: full aft, drawn in towards the bow, narrower at the keel.
void hull(Volume& v, int deck, int length, float fine, uint8_t side, uint8_t below, int waterline) {
  const float half = float(v.nx) * .5f;
  for (int y = 0; y <= deck; y++)
    for (int z = 0; z < length; z++) {
      const float up = float(y) / float(deck), reach = float(length) * (.86f + .14f * up), t = float(z) / reach;
      if (t >= 1) continue;
      const float taper = 1 - std::pow(std::max(0.f, (t - .5f) / .5f), fine), flare = .62f + .38f * std::sqrt(up), stern = z < 3 ? .88f : 1.f;
      const int w = int(half * taper * flare * stern);
      for (int x = int(half) - w; x < int(half) + w; x++) v.set(x, y, z, y < waterline ? below : side);
    }
}
}  // namespace

void Looks::buildSea(Renderer& r) {
  const float s = .125f;
  auto vessel = [&](const char* name, float height, const Volume& v) {
    Rig& g = rigs_[name];
    g.baseHeight = height;
    for (auto& j : g.joints) j = {};
    g.parts.push_back({Pelvis, r.addModel(v, s, {float(v.nx) * .5f, 0, float(v.nz) * .5f}), {}});
  };
  {  // the harbor patrol's launch, 9 m
    Volume v(24, 30, 72);
    hull(v, 11, 72, 2.2f, TintA, TintB, 6);
    for (int z = 0; z < 72; z++) for (int x = 0; x < 24; x++) if (v.get(x, 11, z) && v.get(x, 10, z) && x > 1 && x < 22 && v.get(x - 1, 11, z) && v.get(x + 1, 11, z) && z < 64) v.set(x, 11, z, WoodLight);
    v.box(5, 12, 22, 18, 18, 42, TintA); v.box(5, 15, 24, 18, 17, 42, Glass); v.box(4, 19, 20, 19, 19, 43, TintA); v.box(6, 15, 42, 17, 17, 43, Glass);
    for (int x : {5, 12, 18}) v.box(x, 15, 42, x, 18, 43, TintA);
    v.box(11, 20, 30, 12, 26, 31, MetalDark); v.box(8, 23, 30, 15, 23, 31, MetalDark); v.box(6, 20, 38, 8, 21, 40, RedGlow); v.box(15, 20, 38, 17, 21, 40, CyanGlow);
    v.box(10, 12, 50, 13, 14, 53, MetalDark); v.box(11, 14, 53, 12, 14, 60, Steel);            // bow gun
    for (int x : {3, 19}) v.box(x, 12, 4, x + 1, 13, 12, MetalDark);
    v.box(4, 8, 0, 8, 13, 2, Black); v.box(15, 8, 0, 19, 13, 2, Black);                          // outboards
    vessel("launch", 2.6f, v);
  }
  {  // a Syndicate gunboat, 12 m: riveted plates and brass
    Volume v(30, 38, 96);
    hull(v, 13, 96, 1.8f, TintA, mat::MetalDark, 7);
    for (int z = 0; z < 96; z++) for (int x = 0; x < 30; x++) if (v.get(x, 13, z)) { v.set(x, 13, z, z % 8 == 0 ? MetalDark : Steel); if (v.get(x, 9, z)) v.set(x, 9, z, TintB); }
    v.box(7, 14, 30, 22, 22, 52, TintA); v.box(7, 18, 32, 22, 20, 53, Glass); v.box(6, 23, 28, 23, 23, 54, TintB);
    for (int x = 7; x <= 22; x += 5) v.box(x, 18, 32, x, 20, 53, TintA);
    v.box(12, 14, 14, 17, 29, 20, MetalDark); v.box(11, 27, 13, 18, 28, 21, TintB); v.box(13, 30, 15, 16, 30, 19, RedGlow);   // funnel
    v.box(14, 24, 44, 15, 35, 45, MetalDark); v.box(10, 31, 44, 19, 31, 45, MetalDark);
    for (int z : {64, 4}) { v.box(11, 14, z, 18, 17, z + 7, TintB); for (int x : {12, 16}) v.box(x, 16, z + 7, x + 1, 17, z + 16, MetalDark); }
    for (int x : {2, 25}) v.box(x, 14, 34, x + 2, 16, 50, TintB);                               // torpedo tubes
    vessel("gunboat", 3, v);
  }
  {  // the Brass Pike, 17 m
    Volume v(28, 32, 136);
    for (int z = 0; z < 136; z++) {
      const float t = float(z) / 135, k = std::min(std::sqrt(std::min((1 - t) / .16f, 1.f)), .2f + .8f * std::min(t / .32f, 1.f));
      for (int y = 0; y < 18; y++) for (int x = 0; x < 28; x++) {
        const float dx = (float(x) + .5f - 14) / (12 * k), dy = (float(y) + .5f - 9) / (9 * k);
        if (dx * dx + dy * dy < 1) v.set(x, y, z, y > 15 ? MetalDark : z % 17 == 0 ? TintB : TintA);
      }
    }
    v.box(10, 16, 66, 17, 25, 88, TintA); v.box(11, 20, 88, 16, 23, 89, LampGlow); v.box(9, 25, 64, 18, 26, 90, TintB); v.box(13, 27, 76, 14, 31, 77, MetalDark); v.box(13, 30, 77, 14, 31, 79, RedGlow);
    for (int i = 0; i < 9; i++) v.box(13, 17, 96 + i * 4, 14, 18 + (i < 5 ? i : 9 - i) / 2, 97 + i * 4, Steel);   // saw-tooth ram guard
    v.box(2, 8, 4, 25, 9, 14, TintB); v.box(13, 0, 4, 14, 20, 14, TintB); v.box(0, 9, 98, 27, 10, 106, TintB);      // fins
    for (int x : {4, 21}) { v.box(x, 7, 122, x + 2, 9, 130, Black); }
    for (int x : {1, 26}) for (int z = 50; z < 84; z += 8) v.box(x, 10, z, x, 12, z + 2, LampGlow);
    vessel("submarine", 3, v);
  }
  {  // Mother Eel: a head, and a body in rings that shrink towards the tail
    const float e = .16f;
    Rig& g = rigs_["serpent"];
    g.baseHeight = 3.6f;
    for (auto& j : g.joints) j = {};
    auto hide = [](Volume& v, uint32_t seed) { for (int y = 0; y < v.ny; y++) for (int z = 0; z < v.nz; z++) for (int x = 0; x < v.nx; x++) if (v.get(x, y, z) == TintA && valueNoise(float(x) * .25f + float(y) * .2f, float(z) * .25f, seed) > .7f) v.set(x, y, z, LeafDark); };
    {
      Volume v(28, 32, 52);
      v.ellipsoid({14, 15, 14}, {10, 9.5f, 13}, TintA, 1, .08f); v.ellipsoid({14, 16, 30}, {8, 6, 18}, TintA, 2, .08f);   // skull, snout
      v.ellipsoid({14, 9, 28}, {7, 3.2f, 17}, TintB, 3, .06f);                                                             // jaw
      v.box(6, 11, 24, 21, 12, 46, Black);
      for (int z = 25; z < 45; z += 3) for (int x : {7, 20}) { v.box(x, 11, z, x, 13, z, White); v.set(x, 11, z + 1, White); }
      for (int x : {5, 21}) v.box(x, 18, 26, x + 1, 20, 29, CyanGlow);
      for (int i = 0; i < 12; i++) v.box(13, 22, 4 + i * 2, 14, 31 - std::abs(i - 5), 5 + i * 2, i % 3 ? TintB : CyanGlow);   // crest
      for (int i = 0; i < 8; i++) { v.box(2 - i / 4, 10 + i, 2 + i, 4, 11 + i, 8, TintB); v.box(23, 10 + i, 2 + i, 25 + i / 4, 11 + i, 8, TintB); }   // gills
      hide(v, 1);
      g.parts.push_back({Pelvis, r.addModel(v, e, {14, 3.7f, 8}), {}});
    }
    for (int i = 0; i < 16; i++) {
      const float t = float(i) / 15, rad = (i < 5 ? 8.6f + float(i) * .35f : 10 - (float(i) - 5) * .82f);
      const int n = int(rad * 2) + 4, fin = std::max(2, int(rad * .7f));
      Volume v(n, n + fin, 19);
      const float c = float(n) * .5f;
      for (int z = 0; z < 19; z++) for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
        const float q = rad * (1 - .10f * std::fabs(float(z) - 9) / 9), dx = float(x) + .5f - c, dy = float(y) + .5f - c;
        if (dx * dx + dy * dy < q * q) v.set(x, y, z, dy < -q * .45f ? TintB : TintA);
      }
      for (int z = 1; z < 18; z++) v.box(int(c) - 1, int(c + rad) - 1, z, int(c), int(c + rad) - 1 + fin * (4 + (z * 5) % 7) / 10, z, TintB);
      if (i % 2 == 0) for (int x : {int(c - rad), int(c + rad) - 1}) v.box(x, int(c) + 1, 8, x + 0, int(c) + 2, 10, CyanGlow);
      if (t > .9f) for (int z = 0; z < 19; z++) v.box(int(c) - 1, std::max(0, int(c) - 2 - (18 - z) / 3), z, int(c), std::min(v.ny - 1, int(c) + 2 + (18 - z) / 3), z, TintB);
      hide(v, uint32_t(40 + i));
      g.spine.push_back(r.addModel(v, e, {c, c, 9.5f}));
    }
  }
}

}  // namespace neo
