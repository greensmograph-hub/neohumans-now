// The map as a model on a table: one block model for each district, the sea round it, and whoever is out there.
#include <cmath>
#include "client/figure.h"
#include "core/random.h"
#include "warmap/warmap.h"

namespace neo {
namespace {
constexpr Vec3 kTable{1000, 400, 1000};   // far from any battle, so that the last one is never in the picture
constexpr float kCell = .5f;              // metres a block; the map is 100 by 64
constexpr int kCellsX = 208, kCellsZ = 140;
constexpr int kBase = 4;                  // blocks of ground over the sea
constexpr uint8_t kSea = 255;
constexpr float kFigure = 6.f;           // how tall a hero stands on it
}  // namespace

// Ground goes to the nearest district, with a wandering border; too far from all of them is sea.
void WarMap::build() {
  const auto& all = c_.rules.districts;
  Board& made = boards_[scale_];
  std::vector<uint8_t>& land_ = made.land;
  // From further off a town is a patch of streets in open country. In blocks, from its middle.
  const float town = c_.rules.look == "region" ? 19.f : c_.rules.look == "world" ? 13.f : 1e3f;
  land_.assign(size_t(kCellsX * kCellsZ), kSea);
  auto wobble = [](float x, float z, int salt) {
    const int ix = int(std::floor(x)), iz = int(std::floor(z));
    const float fx = smoothstep(0, 1, x - float(ix)), fz = smoothstep(0, 1, z - float(iz));
    auto n = [&](int a, int b) { return float(hash2(a, b, uint32_t(salt)) % 1000) / 1000 - .5f; };
    return lerp(lerp(n(ix, iz), n(ix + 1, iz), fx), lerp(n(ix, iz + 1), n(ix + 1, iz + 1), fx), fz);
  };
  for (int z = 0; z < kCellsZ; z++) for (int x = 0; x < kCellsX; x++) {
    const float px = (float(x) - 4) * kCell, pz = (float(z) - 6) * kCell;
    const float qx = px + wobble(px / 5, pz / 5, 1) * 5, qz = pz + wobble(px / 5, pz / 5, 2) * 5;
    float best = 1e9f;
    int who = -1;
    for (size_t i = 0; i < all.size(); i++) { const float d = std::hypot(qx - all[i].x, qz - all[i].y) * 12.5f / all[i].size; if (d < best) { best = d; who = int(i); } }
    if (best < 12.5f + wobble(px / 4, pz / 4, 3) * 4) land_[size_t(z * kCellsX + x)] = uint8_t(who);
  }
  auto at = [&](int x, int z) { return x < 0 || z < 0 || x >= kCellsX || z >= kCellsZ ? kSea : land_[size_t(z * kCellsX + x)]; };
  for (size_t i = 0; i < all.size(); i++) {
    const District& d = all[i];
    Biome biome = Biome::City;
    biomeFromName(d.map, biome);
    const int cx = int(d.x / kCell) + 4, cz = int(d.y / kCell) + 6, half = 34, high = 46;   // the block of space round it
    Volume v(half * 2 + 1, high, half * 2 + 1);
    Rng r(uint32_t(i) * 91 + 5);
    auto inside = [&](int x, int z) { return at(cx - half + x, cz - half + z) == int(i); };
    auto edge = [&](int x, int z) { for (int e = 1; e <= 2; e++) for (auto& [a, b] : {std::pair{e, 0}, {-e, 0}, {0, e}, {0, -e}}) if (!inside(x + a, z + b)) return true; return false; };
    auto groundAt = [&](int x, int z) {
      if (biome != Biome::Mountains) return kBase;
      const float gx = float(cx + x) * .11f, gz = float(cz + z) * .11f, mid = std::hypot(float(x - half), float(z - half)) / 20;
      return kBase + int(std::max(0.f, (wobble(gx, gz, 7) + .32f) * 16 * std::min(1.f, mid * mid)));   // a clearing in the middle for whoever stands there
    };
    for (int z = 0; z < v.nz; z++) for (int x = 0; x < v.nx; x++) if (inside(x, z)) {
      const int h = groundAt(x, z);
      const bool rim = edge(x, z);
      int top = mat::ConcreteDark;
      switch (biome) {
        case Biome::Forest: top = r.chance(.2f) ? int(mat::LeafDark) : int(mat::Moss); break;
        case Biome::Desert: top = r.chance(.1f) ? int(mat::SandstoneRed) : int(mat::SandstonePale); break;
        case Biome::Mountains: top = h > kBase + 5 ? mat::SnowCap : h > kBase + 1 ? mat::Stone : mat::Moss; break;
        case Biome::Coast: top = r.chance(.25f) ? mat::Moss : mat::Sandstone; break;
        default: top = std::hypot(float(x - half), float(z - half)) > town + wobble(float(x) / 5, float(z) / 5, int(i)) * 5 ? (r.chance(.12f) ? mat::LeafDark : mat::Moss) : (cx + x) % 9 == 0 || (cz + z) % 9 == 0 ? mat::Asphalt : mat::ConcreteDark; break;
      }
      if (d.snow) top = r.chance(.08f) ? mat::Stone : mat::SnowCap;
      v.box(x, 0, z, x, h - 1, z, mat::StoneDark);
      v.set(x, h - 1, z, uint8_t(rim ? int(mat::TintA) : top));
    }
    const bool mark = !d.landmark.empty();
    auto clear = [&](int x, int z, int w, int e) {   // all of it on this ground, off the border, and out of the middle
      for (int b = -1; b <= e; b++) for (int a = -1; a <= w; a++) if (!inside(x + a, z + b) || edge(x + a, z + b)) return false;
      const float mx = float(x) + float(w) / 2 - float(half), mz = float(z) + float(e) / 2 - float(half);
      return std::fabs(mx) > 11 || mz < -8 || mz > 10;
    };
    if (biome == Biome::City) {
      static constexpr uint8_t walls[] = {mat::BrickRed, mat::BrickBrown, mat::BrickTan, mat::StuccoCream, mat::Concrete, mat::StuccoBlue, mat::StuccoYellow, mat::SidingGrey};
      const float rich = std::clamp((d.income - 8) / 7, 0.f, 1.f);
      for (int bz = 0; bz < v.nz; bz++) for (int bx = 0; bx < v.nx; bx++) {
        if ((cx + bx) % 9 != 1 || (cz + bz) % 9 != 1) continue;   // a block between the streets, in up to four plots
        for (int plot = 0; plot < 4; plot++) {
          const int x = bx + plot % 2 * 4, z = bz + plot / 2 * 4, w = r.range(3, 4), e = r.range(3, 4);
          if (!clear(x, z, w, e) || r.chance(.12f) || std::hypot(float(x - half), float(z - half)) > town) continue;
          const float near = 1 - std::min(1.f, std::hypot(float(x - half), float(z - half)) / 26);
          const int h = r.range(2, 4) + int(near * rich * r.range(4.f, 20.f)) + (r.chance(.1f) ? 3 : 0);
          const uint8_t wall = h > 11 ? (r.chance(.5f) ? int(mat::Glass) : int(mat::Steel)) : walls[size_t(r.range(0, 7))];
          v.box(x, kBase, z, x + w - 1, kBase + h - 1, z + e - 1, wall);
          for (int y = kBase + 1; y < kBase + h; y += 2) for (int a = 0; a < w; a++) { if (r.chance(.4f)) v.set(x + a, y, z + e - 1, mat::GlassLit); if (r.chance(.3f)) v.set(x + w - 1, y, z + std::min(a, e - 1), mat::GlassLit); }
          v.box(x, kBase + h - 1, z, x + w - 1, kBase + h - 1, z + e - 1, r.chance(.5f) ? mat::RoofGravel : mat::RoofTile);
          if (h > 14) v.box(x + 1, kBase + h, z + 1, x + 1, kBase + h + 3, z + 1, mat::Metal);
        }
      }
    }
    if (biome != Biome::City || town < 100) for (int n = 0; n < 130; n++) {
      const int x = r.range(3, v.nx - 4), z = r.range(3, v.nz - 4), g = groundAt(x, z);
      if (!clear(x, z, 1, 1) || (biome == Biome::City && (n % 2 || std::hypot(float(x - half), float(z - half)) < town + 3))) continue;
      if (biome == Biome::Forest || biome == Biome::City || (biome == Biome::Mountains && g < kBase + 4) || (biome == Biome::Coast && n % 3 == 0)) {
        const int h = r.range(3, 6);
        const uint8_t leaf = r.chance(.5f) ? mat::Leaf : mat::LeafDark;
        v.box(x, g, z, x, g + 1, z, mat::Trunk);
        for (int y = 0; y < h; y++) { const int w = (h - y) / 2; v.box(x - w, g + 1 + y, z - w, x + w, g + 1 + y, z + w, leaf); }
      } else if (biome == Biome::Desert && n % 3 == 0) v.box(x, g, z, x, g + r.range(1, 3), z, r.chance(.5f) ? mat::CactusGreen : mat::SandstoneRed);
      else if (n % 5 == 0) v.ellipsoid({float(x), float(g), float(z)}, {2.2f, r.range(1.f, 3.f), 1.8f}, biome == Biome::Desert ? mat::SandstoneRed : mat::Stone, uint32_t(n), .3f);
    }
    if (mark) landmark(v, d, half, r);
    made.tiles.push_back(r_.addModel(v, kCell, {float(half) + .5f, 0, float(half) + .5f}));
  }
  for (size_t i = 0; i < all.size(); i++) for (int n : c_.rules.links[i]) if (n > int(i)) {
    const District &a = all[i], &b = all[size_t(n)];
    bool wet = std::fabs(a.x - b.x) > 50;   // round the back of the world
    for (float t = .2f; t < .81f && !wet; t += .05f) wet = at(int(lerp(a.x, b.x, t) / kCell) + 4, int(lerp(a.y, b.y, t) / kCell) + 6) == kSea;
    if (wet) made.lanes.push_back({int(i), n});
  }
  if (flag_ >= 0) return;   // the pieces are the same on every board
  Volume flag(7, 15, 2);
  flag.box(0, 0, 0, 0, 14, 0, mat::Chrome); flag.box(1, 9, 0, 6, 14, 0, mat::TintA); flag.box(2, 11, 0, 4, 12, 0, mat::TintB);
  flag_ = r_.addModel(flag, .3f, {.5f, 0, .5f});
  Volume pawn(3, 6, 3);   // a squad
  pawn.box(0, 0, 0, 2, 3, 2, mat::TintA); pawn.box(0, 4, 0, 2, 5, 2, mat::TintB); pawn.box(0, 0, 1, 2, 0, 1, mat::Black);
  pawn_ = r_.addModel(pawn, .3f, {1.5f, 0, 1.5f});
  Volume tower(7, 9, 7);
  tower.box(0, 0, 0, 6, 6, 6, mat::Concrete); for (int k = 0; k < 7; k += 2) for (int z : {0, 6}) { tower.set(k, 7, z, mat::Concrete); tower.set(z, 7, k, mat::Concrete); }
  tower.box(2, 0, 6, 4, 3, 6, mat::TintA);
  tower_ = r_.addModel(tower, .3f, {3.5f, 0, 3.5f});
  grown();
}

// What a people's mark looks like from above. A new habitat is one more line here; without one it gets the first.
void WarMap::grown() {
  auto add = [&](const char* id, auto&& tall, auto&& low) {
    Volume a(11, 16, 11), b(11, 8, 11);
    tall(a); low(b);
    growth_[id] = {r_.addModel(a, .3f, {5.5f, 0, 5.5f}), r_.addModel(b, .3f, {5.5f, 0, 5.5f})};
  };
  add("jungle", [](Volume& v) { v.box(5, 0, 5, 5, 7, 5, mat::Trunk); v.ellipsoid({5.5f, 10, 5.5f}, {5, 4, 5}, mat::LeafDark, 3, .3f); v.ellipsoid({4, 12, 6}, {3, 3, 3}, mat::Leaf, 5, .3f); },
      [](Volume& v) { v.ellipsoid({4, 1, 5}, {4, 3, 4}, mat::Leaf, 7, .3f); v.ellipsoid({8, 1, 7}, {3, 2, 3}, mat::LeafDark, 9, .3f); });
  add("hive", [](Volume& v) { for (int y = 0; y < 15; y++) { const int w = (15 - y) / 4; v.box(5 - w, y, 5 - w, 5 + w, y, 5 + w, y == 7 ? mat::HiveGlow : y % 3 ? mat::Chitin : mat::Resin); } },
      [](Volume& v) { v.ellipsoid({5.5f, 0, 5.5f}, {5, 5, 5}, mat::Chitin, 3, .2f); v.ellipsoid({5.5f, 5, 5.5f}, {1.2f, 1.5f, 1.2f}, mat::HiveGlow); });
  add("machine", [](Volume& v) { v.box(2, 0, 2, 8, 2, 8, mat::PlateDark); v.box(4, 3, 4, 6, 12, 6, mat::PlateLight); v.box(4, 9, 4, 6, 10, 6, mat::HotGlow); v.box(5, 13, 5, 5, 15, 5, mat::Chrome); },
      [](Volume& v) { v.box(1, 0, 2, 9, 3, 8, mat::PlateLight); v.box(2, 4, 3, 4, 6, 5, mat::PlateRust); v.box(6, 4, 3, 8, 4, 7, mat::HotGlow); });
  add("reef", [](Volume& v) { v.box(5, 0, 5, 5, 6, 5, mat::CoralRed); v.box(1, 6, 5, 9, 6, 5, mat::CoralRed); for (int x : {1, 5, 9}) v.box(x, 6, 5, x, 10 + x % 4, 5, mat::CoralRed); v.box(5, 4, 2, 5, 4, 8, mat::CoralViolet); for (int z : {2, 8}) v.box(5, 4, z, 5, 9, z, mat::CoralViolet); },
      [](Volume& v) { v.ellipsoid({5.5f, 0, 5.5f}, {5.5f, 1.4f, 5.5f}, mat::SeaGlass); v.ellipsoid({4, 1, 4}, {2, 3, 2}, mat::CoralGold, 3, .2f); v.box(8, 0, 8, 8, 6, 8, mat::Kelp); });
  add("grave", [](Volume& v) { v.box(3, 0, 4, 7, 9, 6, mat::GraveStone); v.box(4, 10, 4, 6, 11, 6, mat::GraveStone); v.box(5, 5, 7, 5, 7, 7, mat::GhostGlow); },
      [](Volume& v) { v.box(1, 0, 4, 3, 4, 5, mat::GraveStone); v.box(6, 0, 3, 8, 3, 4, mat::GraveStone); });
}

// Landmarks stand up behind the middle. A new shape is one more line here, and its name in the data.
void WarMap::landmark(Volume& v, const District& d, int half, Rng& r) {
  const int x = half, z = half - 11, high = v.ny;
  auto col = [&](int w, int y0, int y1, uint8_t m) { v.box(x - w, kBase + y0, z - w, x + w, kBase + y1, z + w, m); };
  const std::string& s = d.shape;
  if (d.map == "city") v.box(x - 5, kBase, z - 5, x + 5, high - 1, z + 5, mat::Air);
  col(4, 0, 1, mat::Trim);
  if (s == "lighthouse") { col(2, 2, 15, mat::StuccoWhite); col(2, 6, 8, mat::Red); col(2, 12, 13, mat::Red); col(1, 16, 18, mat::LampGlow); col(2, 19, 19, mat::MetalDark); }
  else if (s == "tree") { col(1, 2, 14, mat::Trunk); v.ellipsoid({float(x), float(kBase + 19), float(z)}, {9, 8, 9}, mat::Leaf, 3, .3f); }
  else if (s == "glass") { v.ellipsoid({float(x), float(kBase), float(z)}, {7, 2, 7}, mat::CyanGlow, 5, .3f); for (int k = 0; k < 7; k++) { const int a = x + r.range(-5, 5), b = z + r.range(-5, 5); v.box(a, kBase, b, a, kBase + r.range(4, 13), b, mat::CyanGlow); } }
  else if (s == "dishes") { for (int k = -1; k <= 1; k++) { v.box(x + k * 6, kBase, z, x + k * 6, kBase + 8, z, mat::Metal); v.box(x + k * 6 - 2, kBase + 8, z - 1, x + k * 6 + 2, kBase + 11, z - 1, mat::White); v.set(x + k * 6, kBase + 10, z + 1, mat::RedGlow); } }
  else if (s == "dome") { col(5, 2, 7, mat::StuccoWhite); for (int k = -4; k <= 4; k += 2) v.box(x + k, kBase + 2, z + 5, x + k, kBase + 7, z + 5, mat::Trim); v.ellipsoid({float(x), float(kBase + 9), float(z)}, {4, 5, 4}, mat::Gold); col(0, 13, 17, mat::Gold); }
  else if (s == "graves") { for (int k = 0; k < 12; k++) { const int a = x + r.range(-9, 9), b = z + r.range(-4, 5); v.box(a, kBase, b, a + 1, kBase + 3, b, mat::Stone); } col(2, 2, 7, mat::StoneDark); col(1, 8, 9, mat::StoneDark); v.box(x, kBase + 2, z + 3, x, kBase + 5, z + 3, mat::GlassLit); }
  else if (s == "works") { col(4, 2, 6, mat::BrickBrown); for (int k : {-3, 0, 3}) v.box(x + k, kBase + 7, z - 1, x + k + 1, kBase + 20, z, mat::BrickRed); for (int k : {-3, 0, 3}) v.set(x + k, kBase + 21, z, mat::RedGlow); }
  else if (s == "clock") { col(4, 2, 10, mat::ConcreteDark); col(3, 11, 20, mat::Gold); v.box(x - 2, kBase + 13, z + 4, x + 2, kBase + 17, z + 4, mat::LampGlow); }
  else if (s == "hall") { col(4, 2, 9, mat::StuccoCream); col(2, 10, 13, mat::RoofTile); col(0, 14, 18, mat::LampGlow); }
  else if (s == "rig") { for (int a : {-4, 4}) for (int b : {-4, 4}) v.box(x + a, kBase, z + b, x + a, kBase + 6, z + b, mat::MetalDark); col(5, 6, 7, mat::Steel); for (int y = 8; y < 24; y++) { const int w = (24 - y) / 5; for (int a : {-w, w}) for (int b : {-w, w}) v.set(x + a, kBase + y, z + b, mat::Red); } v.set(x, kBase + 24, z, mat::RedGlow); }
  else { col(3, 2, 12, mat::BrickRed); col(2, 13, 19, mat::BrickRed); col(1, 20, 23, mat::RoofTile); v.box(x - 1, kBase + 15, z + 2, x + 1, kBase + 17, z + 2, mat::GlassLit); }   // "tower"
}

Vec3 WarMap::spot(int i) const {
  const District& d = c_.rules.districts[size_t(i)];
  return kTable + Vec3{d.x, kBase * kCell, d.y};
}
Vec2 WarMap::onScreen(Vec3 p) const { const Vec2 q = r_.project(p); return {q.x / ui_.scale(), q.y / ui_.scale()}; }

int WarMap::districtAt(Vec2 m) const {
  Vec3 o, dir;
  r_.pickRay({m.x * ui_.scale(), m.y * ui_.scale()}, o, dir);
  const Vec3 p = o + dir * ((kTable.y + kBase * kCell - o.y) / dir.y) - kTable;
  const int x = int(std::floor(p.x / kCell)) + 4, z = int(std::floor(p.z / kCell)) + 6;
  if (x < 0 || z < 0 || x >= kCellsX || z >= kCellsZ) return -1;
  const uint8_t who = board().land[size_t(z * kCellsX + x)];
  return who == kSea ? -1 : int(who);
}

void WarMap::drawMap(float dt, int fbW, int fbH) {
  if (board().tiles.empty()) build();
  constexpr float left = 132, right = 174, top = 20, bottom = 38;
  const float s = ui_.scale(), px = std::max(1.f, std::round(float(fbH) / 360));
  const float freeW = (ui_.width() - left - right) * s / px, freeH = (ui_.height() - top - bottom) * s / px;
  cam_.yaw = 0; cam_.pitch = .92f;
  const float tilt = std::sin(cam_.pitch);
  cam_.pixelsPerMetre = std::min(freeW / 102, freeH / (68 * tilt + 8)) * zoom_;
  const float aside = (right - left) * .5f * s / px / cam_.pixelsPerMetre, down = (bottom - top) * .5f * s / px / cam_.pixelsPerMetre / tilt;
  // Dragging moves the map only as far as there is map.
  const float loose = 1 - 1 / zoom_;
  pan_.x = std::clamp(pan_.x, -55 * loose, 55 * loose); pan_.y = std::clamp(pan_.y, -38 * loose, 38 * loose);
  cam_.focus = kTable + Vec3{49.5f + aside + pan_.x, 2, 31 + down + pan_.y};
  r_.setFlash({});
  r_.begin(cam_, fbW, fbH, time_);

  // The sea, and the light that fell into it eleven years ago.
  std::vector<Vertex3> v;
  auto quad = [&](Vec3 a, Vec3 b, Vec3 c, Vec3 d, Color col) { for (Vec3 p : {a, b, c, a, c, d}) v.push_back({kTable + p, col}); };
  const float far = 220;
  quad({-far, .2f, -far}, {-far, .2f, far}, {far, .2f, far}, {far, .2f, -far}, rgb(0x1c4460));
  for (int i = 0; i < 70; i++) {   // the crests of waves
    const float x = float(hash2(i, 1, 5) % 1700) / 10 - 35, z = float(hash2(i, 2, 5) % 1100) / 10 - 20, t = std::fmod(time_ * .12f + float(i) * .37f, 1.f), w = 2.5f * std::sin(t * kPi);
    quad({x - w, .25f, z + t * 2}, {x - w, .25f, z + t * 2 + .35f}, {x + w, .25f, z + t * 2 + .35f}, {x + w, .25f, z + t * 2}, rgb(0x2f6684));
  }
  r_.solid(v.data(), int(v.size()));
  v.clear();
  // Lights under the water: where something fell, and where something is stirring.
  auto deep = [&](Vec3 at, Color c, float size) {
    for (int ring = 0; ring < 3; ring++) for (int i = 0; i < 24; i++) {
      const float a = float(i) * kTau / 24, b = a + kTau / 24, q = (4 + float(ring) * 3.5f) * size * (1 + .08f * std::sin(time_ * 1.3f + float(ring)));
      for (Vec3 p : {at, at + Vec3{std::cos(a) * q * 1.6f, 0, std::sin(a) * q * .7f}, at + Vec3{std::cos(b) * q * 1.6f, 0, std::sin(b) * q * .7f}}) v.push_back({kTable + p, c});
    }
  };
  if (c_.rules.look == "city") deep({48, .35f, 66}, rgb(0x2fd0b0, 12), 1);
  for (size_t i = 0; i < c_.s.threats.size(); i++) if (c_.s.threats[i].stage == ThreatState::Stirring) {
    const Threat& t = c_.rules.threats[i];
    if (c_.rules.look == "city") deep({48, .35f, 66}, withAlpha(t.glow, .1f), 1);
    else if (const int at = c_.rules.district(t.land); at >= 0) deep(spot(at) - kTable + Vec3{0, .3f, 0}, withAlpha(t.glow, .12f), .7f);
  }
  r_.glow(v.data(), int(v.size()));
  v.clear();

  // Ways over the water.
  for (auto [a, b] : board().lanes) {
    Vec3 p = spot(a) - kTable, q = spot(b) - kTable;
    p.y = q.y = .3f;
    auto dashes = [&](Vec3 from, Vec3 to) { const Vec3 dir = normalize(to - from), side = Vec3{dir.z, 0, -dir.x} * .16f; for (float t = 1, all = distXZ(from, to); t < all; t += 2.2f) quad(from + dir * t - side, from + dir * t + side, from + dir * std::min(t + 1, all) + side, from + dir * std::min(t + 1, all) - side, rgb(0x7fb0c4)); };
    if (std::fabs(p.x - q.x) < 50) { dashes(p, q); continue; }
    if (p.x > q.x) std::swap(p, q);   // off one edge and in at the other
    const float mid = (p.z + q.z) / 2;
    dashes(p, {-3, .3f, mid}); dashes(q, {103, .3f, mid});
  }
  if (!v.empty()) r_.solid(v.data(), int(v.size()));
  v.clear();

  const auto& s0 = c_.s;
  for (size_t i = 0; i < board().tiles.size(); i++) {
    const bool on = c_.started();
    const bool known = !on || c_.visible(int(i));
    const int owner = on ? (known ? s0.districts[i].owner : s0.districts[i].rememberedOwner) : kNobody;
    ModelInstance m;
    m.model = board().tiles[i];
    if (on && s0.districts[i].gone) continue;
    m.xform = makeTransform(kTable + Vec3{c_.rules.districts[i].x, 0, c_.rules.districts[i].y}, Quat{});
    m.tintA = colorOf(owner); m.tintB = m.tintA;
    m.flash = int(i) == over_ ? .10f : int(i) == district_ ? .06f : 0;
    m.fixed = true;
    r_.model(m);
    if (!on) continue;
    const Vec3 at = spot(int(i));
    // Two rings of whatever grows there, outside the pieces; each step of the mark adds five.
    if (const int mark = known ? s0.districts[i].mark : 0; mark > 0 && !growth_.empty()) {
      const auto found = growth_.find(c_.rules.factions[size_t(s0.districts[i].marker)].habitat);
      const auto& grows = found == growth_.end() ? growth_.begin()->second : found->second;
      for (int k = 0; k < mark * 5; k++) {
        const float a = float(k) * 2.4f + float(i), far = (5.8f + float(hash2(int(i), k, 11) % 100) * .06f) * std::sqrt(c_.rules.districts[i].size / 12.5f);
        const Vec3 p = at + Vec3{std::cos(a) * far, 0, std::sin(a) * far * .9f};
        const int x = int(std::floor((p.x - kTable.x) / kCell)) + 4, z = int(std::floor((p.z - kTable.z) / kCell)) + 6;
        if (x < 0 || z < 0 || x >= kCellsX || z >= kCellsZ || board().land[size_t(z * kCellsX + x)] != i) continue;
        ModelInstance g; g.model = grows[size_t(k % 2)]; g.xform = makeTransform(p, Quat{}, Vec3{1, 1, 1} * (1.3f + float(hash2(k, int(i), 3) % 50) * .01f)); g.fixed = true;
        r_.model(g);
      }
    }
    if (owner != kNobody) { ModelInstance f; f.model = flag_; f.xform = makeTransform(at + Vec3{-4.6f, 0, -1.5f}, Quat{}, Vec3{1.6f, 1.6f, 1.6f}); f.tintA = colorOf(owner); f.tintB = mix(f.tintA, rgb(0xffffff), .6f); r_.model(f); }
    const auto& squads = known ? s0.districts[i].squads : s0.districts[i].remembered;
    for (size_t q = 0; q < squads.size(); q++) {
      const Troop* t = c_.rules.troop(squads[q]);
      ModelInstance p;
      p.model = pawn_;
      p.xform = makeTransform(at + Vec3{-3.4f + float(q % 4) * 2.1f, 0, 2.6f + float(q / 4) * 1.9f}, Quat{}, t && t->champion ? Vec3{2.2f, 2.2f, 2.2f} : Vec3{1.5f, 1.5f, 1.5f});
      p.tintA = mix(colorOf(owner), rgb(0x202428), known ? .15f : .6f); p.tintB = known ? t && t->champion ? rgb(0xffe070) : rgb(0xd8a880) : rgb(0x707478);
      r_.model(p);
    }
    for (int k = 0; k < s0.districts[i].fort && known; k++) { ModelInstance f; f.model = tower_; f.xform = makeTransform(at + Vec3{4.6f, 0, -1.f + float(k) * 3}, Quat{}); f.tintA = colorOf(owner); r_.model(f); }
  }

  if (c_.started()) {
    // Where the ticked heroes can go tonight, and where they are going.
    std::vector<Vertex3> marks;
    auto ring = [&](Vec3 c, float radius, float w, Color col) { for (int i = 0; i < 28; i++) { const float a = float(i) * kTau / 28, b = a + kTau / 28; const Vec3 p{std::cos(a), 0, std::sin(a)}, q{std::cos(b), 0, std::sin(b)}; for (Vec3 e : {p * radius, q * radius, q * (radius - w), p * radius, q * (radius - w), p * (radius - w)}) marks.push_back({c + e + Vec3{0, .15f, 0}, col}); } };
    auto strip = [&](Vec3 a, Vec3 b, float w, Color col) { const Vec3 dir = normalize(b - a), side = Vec3{dir.z, 0, -dir.x} * w; for (Vec3 e : {a - side, b - side, b + side, a - side, b + side, a + side}) marks.push_back({e + Vec3{0, .15f, 0}, col}); };
    const auto who = picked().empty() ? chosen() : std::vector<int>{};
    if (!picked().empty()) {
      const auto& here = s0.districts[size_t(pickFrom_)].squads;
      for (int d : c_.marchReach(pickFrom_, std::all_of(picks_.begin(), picks_.end(), [&](size_t i) { return c_.swift(here[i]); }))) ring(spot(d), 5.6f, .45f, withAlpha(s0.districts[size_t(d)].owner == kPlayer ? rgb(0x80c0ff) : rgb(0xffd060), .55f + .2f * std::sin(time_ * 3)));
    }
    if (s0.phase == Phase::Orders && !who.empty()) {
      std::vector<int> can = c_.reach(who[0]);
      for (size_t k = 1; k < who.size(); k++) { const auto r = c_.reach(who[k]); can.erase(std::remove_if(can.begin(), can.end(), [&](int d) { return std::find(r.begin(), r.end(), d) == r.end(); }), can.end()); }
      for (int d : can) ring(spot(d), 5.6f, .45f, withAlpha(s0.districts[size_t(d)].owner == kPlayer ? rgb(0x80c0ff) : rgb(0xffd060), .55f + .2f * std::sin(time_ * 3)));
    }
    // The end of the world: holes where places were, and a red ring round whatever goes next.
    for (size_t i = 0; i < s0.districts.size(); i++) {
      const float size = std::sqrt(c_.rules.districts[i].size / 12.5f), beat = .5f + .5f * std::sin(time_ * 4 + float(i));
      if (s0.districts[i].gone) for (int k = 0; k < 3; k++) ring(spot(int(i)) + Vec3{0, -1.2f, 0}, (2.f + 1.8f * float(k) + beat) * size, .7f, withAlpha(rgb(0xff7830), .5f - .13f * float(k)));
      if (s0.districts[i].cracking) for (float wide : {5.f, 7.5f}) ring(spot(int(i)), wide * size + beat, .6f, withAlpha(rgb(0xff4020), .45f + .4f * beat));
    }
    if (district_ >= 0) ring(spot(district_), 6.4f, .5f, rgb(0xffffff, 230));
    std::vector<std::pair<int, int>> going;
    for (auto& h : s0.heroes) if (h.task == Task::Move && h.to >= 0) going.push_back({h.at, h.to});
    for (auto& m : s0.marches) going.push_back({m.from, m.to});
    for (auto [from, to] : going) {
      const Vec3 a = spot(from), b = spot(to), dir = normalize(b - a);
      const float all = distXZ(a, b) - 4;
      for (float t = 4 + std::fmod(time_ * 4, 2.4f); t < all; t += 2.4f) strip(a + dir * t, a + dir * std::min(t + 1.3f, all), .35f, rgb(0xffe070, 240));
      const Vec3 tip = a + dir * (all + 1.2f), back = a + dir * (all - 1), side = Vec3{dir.z, 0, -dir.x} * 1.3f;
      for (Vec3 e : {tip, back - side, back + side}) marks.push_back({e + Vec3{0, .2f, 0}, rgb(0xffe070, 240)});
    }
    if (!marks.empty()) r_.overlay(marks.data(), int(marks.size()));
    drawWorks();
    drawHeroes(dt);
    drawThreats(dt);
    drawVillains(dt);
  }
  r_.end();
}

void WarMap::drawHeroes(float dt) {
  walkers_.resize(c_.s.heroes.size());
  std::vector<int> here(c_.rules.districts.size(), 0);
  for (size_t i = 0; i < c_.s.heroes.size(); i++) {
    const HeroState& h = c_.s.heroes[i];
    const UnitDef* d = unitOf(h);
    Walker& w = walkers_[i];
    const int n = here[size_t(h.at)]++;
    if (!d) continue;
    const Vec3 want = spot(h.at) + Vec3{-2.2f + float(n % 4) * 2.6f, 0, .6f - float(n / 4) * 2.8f};
    if (w.fresh || h.away > 0) { w.at = want; w.fresh = true; }
    const Vec3 to = want - w.at;
    const float far = length(to), step = std::min(far, dt * std::max(16.f, far * 2));
    if (far > .01f) w.at += to * (step / far);
    if (h.away > 0) continue;   // in bed
    const Look& l = client_.looks().forUnit(r_, *d);
    Unit u;
    u.id = int(i) + 1; u.def = d; u.height = kFigure * std::clamp(std::pow(d->height / 1.8f, .4f), .6f, 1.5f); u.scale = scaleFor(u.height);
    const float yaw = far > .3f ? dirYaw(to) : .25f;
    w.yaw += wrapAngle(yaw - w.yaw) * (1 - std::exp(-dt * 10));
    u.yaw = u.prevYaw = w.yaw; u.pos = u.prevPos = w.at;
    if (far > .3f) { u.vel = normalize(to) * 12.f; w.stride += dt * 2.6f; u.stridePhase = w.stride; }
    u.alert = h.task == Task::Move ? Alert::Fighting : Alert::Calm;
    const Pose want2 = targetPose(u, time_);
    if (w.fresh) w.pose = want2; else blendPose(w.pose, want2, dt, 1);
    w.fresh = false;
    Mat4 bones[kBones];
    poseToMatrices(w.pose, l.rig->joints, l.rig->body >= 0 ? l.rig->align : nullptr, rootTransform(u, 1, l.rig->baseHeight), bones);
    FigureLight light;
    light.outline = i < ticked_.size() && ticked_[i] ? Outline::Chosen : Outline::Friend;
    drawFigure(r_, l, bones, light, time_, float(i));
  }
}

void WarMap::drawThreats(float dt) {
  beasts_.resize(c_.s.threats.size());
  for (size_t i = 0; i < c_.s.threats.size(); i++) {
    const ThreatState& k = c_.s.threats[i];
    const Threat& t = c_.rules.threats[i];
    Walker& w = beasts_[i];
    const UnitDef* d = k.stage == ThreatState::Awake && k.at >= 0 ? client_.unitDefs().find(t.unit) : nullptr;
    if (!d) { w.fresh = true; continue; }
    const Vec3 want = spot(k.at) + Vec3{0, 0, -3.5f};
    if (w.fresh) w.at = want;
    const Vec3 to = want - w.at;
    const float far = length(to);
    if (far > .01f) w.at += to * (std::min(far, dt * 9) / far);
    const Vec3 g = toVec3(t.glow);
    r_.light({w.at + Vec3{0, 6, 4}, 16, g * 1.4f});
    static const std::string creature = "creature:";
    if (const BeastKind* kind = d->body.rfind(creature, 0) == 0 ? client_.bestiary().kind(r_, d->body.substr(creature.size())) : nullptr) {
      BeastDoing b;
      b.pos = w.at; b.yaw = far > .3f ? dirYaw(to) : .3f; b.scale = kind->scale(t.height);
      if (far > .3f) b.vel = normalize(to) * 9.f;
      b.alert = true; b.time = time_; b.dt = dt; b.seed = float(i);
      if (w.fresh) w.beast.reset();
      w.fresh = false;
      drawBeast(r_, *kind, w.beast, b, {withAlpha(t.glow, .25f), rgb(0xff5040), 0, Outline::Target});
      continue;
    }
    const Look& l = client_.looks().forUnit(r_, *d);
    Unit u;
    u.id = 99 + int(i); u.def = d; u.height = t.height; u.scale = scaleFor(u.height); u.yaw = u.prevYaw = far > .3f ? dirYaw(to) : .3f; u.pos = u.prevPos = w.at; u.alert = Alert::Fighting;
    if (far > .3f) { u.vel = normalize(to) * 9.f; w.stride += dt; u.stridePhase = w.stride; }
    const Pose p = targetPose(u, time_);
    if (w.fresh) w.pose = p; else blendPose(w.pose, p, dt, 3);
    w.fresh = false;
    Mat4 bones[kBones];
    poseToMatrices(w.pose, l.rig->joints, l.rig->body >= 0 ? l.rig->align : nullptr, rootTransform(u, 1, l.rig->baseHeight), bones);
    FigureLight light;
    light.outline = Outline::Target;
    drawFigure(r_, l, bones, light, time_, 9 + float(i));
  }
}

// A lieutenant or mastermind who has come out stands in their stronghold, for everybody to see.
void WarMap::drawVillains(float dt) {
  villains_.resize(c_.s.chains.size());
  for (size_t i = 0; i < c_.s.chains.size(); i++) {
    const ChainState& x = c_.s.chains[i];
    const Chain& k = c_.rules.chainsIn[i];
    const Villain* v = x.stage == ChainState::Lieutenant ? c_.rules.villain(k.lieutenant) : x.stage == ChainState::Mastermind ? c_.rules.villain(k.mastermind) : nullptr;
    const int at = v ? c_.lairOf(v->id) : -1;
    const UnitDef* d = at >= 0 ? client_.unitDefs().find(v->unit) : nullptr;
    Walker& w = villains_[i];
    if (!d) { w.fresh = true; continue; }
    const Look& l = client_.looks().forUnit(r_, *d);
    Unit u;
    u.id = 199 + int(i); u.def = d; u.height = kFigure * (x.stage == ChainState::Mastermind ? 1.55f : 1.25f); u.scale = scaleFor(u.height);
    u.yaw = u.prevYaw = .3f; u.pos = u.prevPos = spot(at) + Vec3{1, 0, -2.5f}; u.alert = Alert::Fighting;
    const Pose p = targetPose(u, time_);
    if (w.fresh) w.pose = p; else blendPose(w.pose, p, dt, 2);
    w.fresh = false;
    Mat4 bones[kBones];
    poseToMatrices(w.pose, l.rig->joints, l.rig->body >= 0 ? l.rig->align : nullptr, rootTransform(u, 1, l.rig->baseHeight), bones);
    FigureLight light;
    light.outline = Outline::Target;
    r_.light({u.pos + Vec3{0, 6, 4}, 12, toVec3(d->look.color("accent", rgb(0xff5040))) * .8f});
    drawFigure(r_, l, bones, light, time_, 19 + float(i));
  }
}

}  // namespace neo
