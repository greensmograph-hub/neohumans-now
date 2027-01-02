#include "world/works.h"
#include <algorithm>
#include <cmath>

// Sizes are in voxels of 0.25 m. Everything is worked out from the lot, so that it fits wherever a building stood.
namespace neo {
namespace {
using namespace mat;
constexpr int kStorey = 12;

struct Yard {
  Volume v;
  int w, d, g;       // g: the first layer above the ground
  Rng r;
  int cx() const { return w / 2; }
  int cz() const { return d / 2; }
  void box(int x0, int y0, int z0, int x1, int y1, int z1, uint8_t m) { if (x0 <= x1 && y0 <= y1 && z0 <= z1) v.box(x0, g + y0, z0, x1, g + y1, z1, m); }
  // Walls, floors every storey, and a roof.
  void hall(int x0, int z0, int x1, int z1, int h, uint8_t wall, uint8_t roof, int y = 0) {
    box(x0, y, z0, x1, y + h, z1, wall);
    for (int f = y; f < y + h; f += kStorey) { box(x0 + 1, f + 1, z0 + 1, x1 - 1, std::min(f + kStorey - 1, y + h - 1), z1 - 1, Air); box(x0 + 1, f, z0 + 1, x1 - 1, f, z1 - 1, Floor); }
    box(x0, y + h, z0, x1, y + h, z1, roof);
  }
  // Windows all round: n wide, gap between, from y0 to y1.
  void windows(int x0, int z0, int x1, int z1, int y0, int y1, int wide, int gap, uint8_t glass, uint8_t lit, float share) {
    auto run = [&](bool alongX, int fixed, int a, int b) {
      const int n = (b - a - 1 + gap) / (wide + gap);
      if (n < 1) return;
      const int start = a + (b - a + 1 - (n * wide + (n - 1) * gap)) / 2;
      for (int i = 0; i < n; i++) { const int s = start + i * (wide + gap); const uint8_t m = r.chance(share) ? lit : glass; if (alongX) box(s, y0, fixed, s + wide - 1, y1, fixed, m); else box(fixed, y0, s, fixed, y1, s + wide - 1, m); }
    };
    run(true, z0, x0 + 1, x1 - 1); run(true, z1, x0 + 1, x1 - 1); run(false, x0, z0 + 1, z1 - 1); run(false, x1, z0 + 1, z1 - 1);
  }
  void doors(int x0, int z0, int x1, int z1, uint8_t frame, uint8_t leaf) {
    const int mx = (x0 + x1) / 2, mz = (z0 + z1) / 2;
    for (int z : {z0, z1}) { box(mx - 3, 0, z, mx + 3, 10, z, frame); box(mx - 2, 1, z, mx + 2, 9, z, leaf); }
    for (int x : {x0, x1}) { box(x, 0, mz - 3, x, 10, mz + 3, frame); box(x, 1, mz - 2, x, 9, mz + 2, leaf); }
  }
  void rim(int x0, int z0, int x1, int z1, int y0, int y1, uint8_t m) { box(x0, y0, z0, x1, y1, z0, m); box(x0, y0, z1, x1, y1, z1, m); box(x0, y0, z0, x0, y1, z1, m); box(x1, y0, z0, x1, y1, z1, m); }
  void round(int x, int z, int radius, int y0, int y1, uint8_t m, bool hollow = false) {
    for (int b = -radius; b <= radius; b++) for (int a = -radius; a <= radius; a++) { const int q = a * a + b * b; if (q <= radius * radius + radius / 2 && (!hollow || q > (radius - 1) * (radius - 1))) box(x + a, y0, z + b, x + a, y1, z + b, m); }
  }
  void tree(int x, int z, int y = 0) { box(x, y, z, x, y + 7, z, Trunk); v.ellipsoid({float(x) + .5f, float(g + y + 10), float(z) + .5f}, {4.5f, 4.f, 4.5f}, r.chance(.6f) ? Leaf : LeafDark, uint32_t(x * 31 + z), .3f); }
  void garden(int x0, int z0, int x1, int z1, int y) { box(x0, y, z0, x1, y, z1, Moss); for (int i = 0; i < (x1 - x0) * (z1 - z0) / 30 + 1; i++) plant(r.range(x0, x1), r.range(z0, z1), y + 1); }
  void plant(int x, int z, int y) { box(x, y, z, x, y + r.range(0, 2), z, r.chance(.2f) ? LeafGold : Leaf); }
};

// ---------------------------------------------------------------- nothing yet
void emptyLot(Yard& k) {
  for (int z = 1; z < k.d - 1; z++) for (int x = 1; x < k.w - 1; x++) k.box(x, 0, z, x, 0, z, k.r.chance(.25f) ? Moss : k.r.chance(.3f) ? StoneDark : Trunk);
  auto fence = [&](int x, int z, bool post) { if (post) k.box(x, 0, z, x, 6, z, WoodDark); else k.box(x, 2, z, x, 5, z, WoodLight); };
  for (int x = 0; x < k.w; x++) if (std::abs(x - k.cx()) > 4) { fence(x, 0, x % 6 == 0); fence(x, k.d - 1, x % 6 == 0); }
  for (int z = 0; z < k.d; z++) if (std::abs(z - k.cz()) > 4) { fence(0, z, z % 6 == 0); fence(k.w - 1, z, z % 6 == 0); }
  for (int i = 0; i < k.w * k.d / 160; i++) { const int x = k.r.range(4, k.w - 6), z = k.r.range(4, k.d - 6); k.box(x, 1, z, x + k.r.range(0, 2), 1, z + k.r.range(0, 2), k.r.chance(.5f) ? BrickRed : Concrete); }
  k.box(k.w - 9, 1, 3, k.w - 4, 3, 7, WoodLight); k.box(k.w - 8, 4, 3, k.w - 5, 5, 6, WoodLight);   // planks
  k.box(6, 1, 2, 6, 7, 2, WoodDark); k.box(3, 8, 2, 9, 12, 2, White); k.box(4, 10, 2, 8, 10, 2, Red);   // for anybody who wants to build
}
// ---------------------------------------------------------------- for everybody
void homes(Yard& k) {
  static constexpr uint8_t walls[] = {BrickRed, StuccoYellow, StuccoBlue, StuccoCream, StuccoPink};
  const int n = std::max(1, (k.w - 2) / 18), each = (k.w - 2) / n;
  for (int i = 0; i < n; i++) {
    const int x0 = 1 + i * each, x1 = i == n - 1 ? k.w - 2 : x0 + each - 1, z0 = 3, z1 = k.d - 4, h = kStorey * (2 + (i + k.r.range(0, 1)) % 2);
    k.hall(x0, z0, x1, z1, h, walls[size_t(i + k.r.range(0, 1)) % 5], RoofTile);
    for (int f = 0; f < h; f += kStorey) k.windows(x0, z0, x1, z1, f + 4, f + 8, 3, 3, Glass, GlassLit, .5f);
    for (int z : {z0, z1}) { const int o = z == z0 ? -1 : 1, mx = (x0 + x1) / 2; k.box(mx - 1, 1, z, mx + 1, 8, z, Door); for (int f = kStorey; f < h; f += kStorey) { k.box(x0 + 2, f, z + (o < 0 ? -2 : 1), x1 - 2, f, z + (o < 0 ? -1 : 2), Trim); k.box(x0 + 2, f + 2, z + o * 2, x1 - 2, f + 2, z + o * 2, WoodLight); } }
    k.garden(x0 + 2, z0 + 2, x1 - 2, z1 - 2, h + 1);
  }
}
void clinic(Yard& k) {
  const int x0 = 2, z0 = 2, x1 = k.w - 3, z1 = k.d - 3, h = kStorey * 2;
  k.hall(x0, z0, x1, z1, h, StuccoWhite, RoofGravel);
  for (int f = 0; f < h; f += kStorey) k.windows(x0, z0, x1, z1, f + 4, f + 9, 6, 2, Glass, GlassLit, .7f);
  k.doors(x0, z0, x1, z1, Red, GlassLit);
  k.rim(x0, z0, x1, z1, h + 1, h + 2, Trim);
  // A cross on every side, and one for whoever comes by air.
  const int y = h - 2, mx = k.cx(), mz = k.cz();
  for (int z : {z0 - 1, z1 + 1}) { k.box(mx - 5, y - 3, z, mx + 5, y + 9, z, White); k.box(mx - 1, y - 1, z, mx + 1, y + 7, z, RedGlow); k.box(mx - 4, y + 2, z, mx + 4, y + 4, z, RedGlow); }
  for (int x : {x0 - 1, x1 + 1}) { k.box(x, y - 3, mz - 5, x, y + 9, mz + 5, White); k.box(x, y - 1, mz - 1, x, y + 7, mz + 1, RedGlow); k.box(x, y + 2, mz - 4, x, y + 4, mz + 4, RedGlow); }
  k.round(mx, mz, std::min(k.w, k.d) / 4, h + 1, h + 1, White);
  k.box(mx - 1, h + 1, mz - 5, mx + 1, h + 1, mz + 5, Red); k.box(mx - 5, h + 1, mz - 1, mx + 5, h + 1, mz + 1, Red);
}
void power(Yard& k) {
  const int x1 = k.w - 3, z1 = k.d - 3, h = 22, mid = k.w / 2;
  k.hall(2, 2, mid, z1, h, BrickBrown, MetalDark);
  k.windows(2, 2, mid, z1, 6, 17, 3, 3, Glass, LampGlow, .5f); k.doors(2, 2, mid, z1, Steel, Door);
  const int q = std::max(3, std::min(k.w / 4, k.d / 4) - 1);   // two stacks, striped at the top
  for (int z : {2 + q, z1 - q}) for (int y = 0; y < 74; y++) { const int in = q - y * std::max(1, q / 2) / 74; k.round(x1 - q, z, in, y, y, y > 64 ? uint8_t(y % 6 < 3 ? Red : White) : uint8_t(Concrete), y > 3); if (y == 73) k.round(x1 - q, z, in, y, y, RedGlow, true); }
  for (int z = 6; z < z1 - 3; z += 8) { k.box(4, h + 1, z, mid - 3, h + 3, z + 3, Steel); k.box(6, h + 4, z + 1, 7, h + 7, z + 2, Chrome); }
  k.rim(0, 0, k.w - 1, k.d - 1, 0, 5, MetalDark); k.box(k.cx() - 3, 0, 0, k.cx() + 3, 5, 0, Air); k.box(k.cx() - 3, 0, k.d - 1, k.cx() + 3, 5, k.d - 1, Air);
}
void police(Yard& k) {
  const int x0 = 2, z0 = 2, x1 = k.w - 3, z1 = k.d - 3, h = kStorey * 2;
  k.hall(x0, z0, x1, z1, h, BrickTan, RoofGravel);
  for (int f = 0; f < h; f += kStorey) k.windows(x0, z0, x1, z1, f + 4, f + 9, 4, 3, Glass, GlassLit, .7f);
  k.rim(x0, z0, x1, z1, h - 1, h, StuccoBlue); k.rim(x0, z0, x1, z1, h + 1, h + 2, Trim);
  k.doors(x0, z0, x1, z1, StuccoBlue, Door);
  for (int z : {z0 - 1, z1 + 1}) for (int s : {-1, 1}) { const int x = k.cx() + s * 6; k.box(x, 0, z, x, 8, z, MetalDark); k.box(x - 1, 9, z - 1, x + 1, 11, z + 1, AwningBlue); }   // the two blue lamps
  k.box(x0 + 5, h + 1, z0 + 5, x0 + 6, h + 22, z0 + 6, Steel); k.box(x0 + 2, h + 16, z0 + 5, x0 + 9, h + 16, z0 + 6, Steel); k.box(x0 + 5, h + 23, z0 + 5, x0 + 6, h + 23, z0 + 6, RedGlow);
}
void market(Yard& k) {
  const int w = k.w - 2, d = k.d - 2, h = 16;
  for (int x = 1; x <= w; x++) for (int z = 1; z <= d; z++) k.box(x, 0, z, x, 0, z, (x / 4 + z / 4) % 2 ? Concrete : Trim);
  for (int x = 1; x <= w; x += std::max(6, (w - 1) / 4)) for (int z = 1; z <= d; z += std::max(6, (d - 1) / 4)) k.box(x, 1, z, x + 1, h, z + 1, MetalDark);
  static constexpr uint8_t cloth[] = {Red, StuccoYellow, AwningBlue, SidingGreen, StuccoPink};   // stalls in rows
  int n = 0;
  for (int z = 5; z + 5 < d; z += 10) for (int x = 5; x + 6 < w; x += 9) {
    const uint8_t c = cloth[size_t(n++) % 5];
    k.box(x, 1, z, x + 5, 3, z + 3, WoodLight); k.box(x, 4, z, x + 5, 4, z + 3, n % 2 ? LeafGold : BrickRed);
    k.box(x, 5, z, x, 8, z, WoodDark); k.box(x + 5, 5, z + 3, x + 5, 8, z + 3, WoodDark);
    for (int s = 0; s < 6; s++) k.box(x + s, 9, z - 1, x + s, 9, z + 4, s % 2 ? uint8_t(White) : c);
  }
  // One long roof of glass and iron, round like a barrel.
  for (int z = 0; z < k.d; z++) { const float t = float(z) / float(k.d - 1) * 2 - 1; const int y = h + 1 + int(std::sqrt(std::max(0.f, 1 - t * t)) * 13); k.box(0, y, z, k.w - 1, y, z, z % 6 == 0 ? uint8_t(MetalDark) : uint8_t(Glass)); for (int x = 0; x < k.w; x += 8) k.box(x, y, z, x, y + 1, z, MetalDark); }
  for (int x : {0, k.w - 1}) k.box(x, h, 0, x, h + 1, k.d - 1, Gold);
}
// ---------------------------------------------------------------- the future
void solar(Yard& k) {
  const int x0 = 2, z0 = 2, x1 = k.w - 3, z1 = k.d - 3, h = 14;
  k.hall(x0, z0, x1, z1, h, White, Steel);
  k.windows(x0, z0, x1, z1, 3, 11, 8, 2, Glass, CyanGlow, .25f);
  k.doors(x0, z0, x1, z1, Chrome, CyanGlow);
  k.rim(x0, z0, x1, z1, h, h, CyanGlow);
  // Panels in rows, all leaning the same way.
  for (int z = z0 + 1; z + 7 <= z1; z += 9) for (int s = 0; s < 7; s++) k.box(x0 + 1, h + 2 + s, z + s, x1 - 1, h + 2 + s, z + s, s % 3 == 2 ? Chrome : AwningBlue);
  const int mx = k.cx();
  k.box(mx - 1, h, k.cz() - 1, mx + 1, h + 26, k.cz() + 1, Chrome);
  k.v.ellipsoid({float(mx) + .5f, float(k.g + h + 30), float(k.cz()) + .5f}, {5, 5, 5}, LampGlow);
}
void maker(Yard& k) {
  const int x0 = 1, z0 = 1, x1 = k.w - 2, z1 = k.d - 2, h = 18;
  k.hall(x0, z0, x1, z1, h, SidingWhite, Steel);
  k.windows(x0, z0, x1, z1, 3, 13, 10, 3, Glass, GlassLit, .5f);
  k.doors(x0, z0, x1, z1, Yellow, Chrome);
  k.rim(x0, z0, x1, z1, 15, 15, CyanGlow);
  // A roof like the teeth of a saw, glass on the steep side.
  for (int x = x0; x + 9 <= x1; x += 10) for (int s = 0; s < 8; s++) { k.box(x + s, h + 1, z0, x + s, h + 1 + s, z1, Steel); if (s == 7) k.box(x + 8, h + 2, z0 + 1, x + 8, h + 8, z1 - 1, CyanGlow); }
  // The arm of a crane over it, yellow.
  k.box(x1 - 4, h, z1 - 4, x1 - 2, h + 28, z1 - 2, Yellow);
  k.box(std::max(x0, x1 - 30), h + 28, z1 - 3, x1 + 1, h + 29, z1 - 3, Yellow); k.box(std::max(x0, x1 - 28), h + 16, z1 - 3, std::max(x0, x1 - 28), h + 27, z1 - 3, Chrome);
}
void arc(Yard& k) {
  const int mx = k.cx(), mz = k.cz(), half = std::min(k.w, k.d) / 2 - 2;
  k.hall(2, 2, k.w - 3, k.d - 3, 10, White, Steel);
  k.windows(2, 2, k.w - 3, k.d - 3, 3, 8, 6, 2, Glass, CyanGlow, .4f); k.doors(2, 2, k.w - 3, k.d - 3, Chrome, CyanGlow);
  const int tall = 118;
  for (int y = 11; y <= tall; y++) {   // a slim needle, wider at the foot
    const int q = std::max(2, int(float(half) * .75f * std::pow(1 - float(y - 11) / float(tall), 1.7f)) + 2);
    const bool band = y % 12 < 2;
    k.round(mx, mz, q, y, y, band ? uint8_t(CyanGlow) : y % 12 < 8 ? uint8_t(Glass) : uint8_t(White), q > 3);
    if (y % 12 == 0) k.round(mx, mz, q, y, y, Floor);
  }
  for (int ring : {46, 74, 98}) { const int q = std::min(half + 2, 16) - (ring - 46) / 9; k.round(mx, mz, q, ring, ring + 2, Chrome, true); k.round(mx, mz, q - 1, ring + 1, ring + 1, CyanGlow, true); for (int a : {-1, 1}) { k.box(std::min(mx, mx + a * q), ring + 1, mz, std::max(mx, mx + a * q), ring + 1, mz, Chrome); k.box(mx, ring + 1, std::min(mz, mz + a * q), mx, ring + 1, std::max(mz, mz + a * q), Chrome); } }
  k.v.ellipsoid({float(mx) + .5f, float(k.g + tall + 5), float(mz) + .5f}, {6, 6, 6}, CyanGlow);
}
// ---------------------------------------------------------------- our own first
void gardenWall(Yard& k, uint8_t m, int h) {
  k.rim(0, 0, k.w - 1, k.d - 1, 0, h, m);
  const int mx = k.cx(), mz = k.cz();
  k.box(mx - 2, 0, 0, mx + 2, h, 0, Air); k.box(mx - 2, 0, k.d - 1, mx + 2, h, k.d - 1, Air); k.box(0, 0, mz - 2, 0, h, mz + 2, Air); k.box(k.w - 1, 0, mz - 2, k.w - 1, h, mz + 2, Air);
}
void pitched(Yard& k, int x0, int z0, int x1, int z1, int y, uint8_t m) { for (int s = 0; z0 + s <= z1 - s; s++) { k.box(x0, y + s, z0 + s, x1, y + s, z0 + s, m); k.box(x0, y + s, z1 - s, x1, y + s, z1 - s, m); k.box(x0 + 1, y + s, z0 + s, x0 + 1, y + s, z1 - s, WoodLight); k.box(x1 - 1, y + s, z0 + s, x1 - 1, y + s, z1 - s, WoodLight); } }
void safehouse(Yard& k) {
  gardenWall(k, StoneDark, 6);
  for (int x = 1; x < k.w - 1; x++) for (int z = 1; z < k.d - 1; z++) k.box(x, 0, z, x, 0, z, Moss);
  const int x0 = k.w / 5, x1 = k.w - 1 - k.w / 5, z0 = k.d / 5, z1 = k.d - 1 - k.d / 5, h = kStorey * 2;
  k.hall(x0, z0, x1, z1, h, BrickBrown, WoodDark);
  for (int f = 0; f < h; f += kStorey) k.windows(x0, z0, x1, z1, f + 4, f + 8, 3, 4, GlassLit, GlassLit, 1);
  k.doors(x0, z0, x1, z1, Gold, Door);
  pitched(k, x0 - 1, z0 - 1, x1 + 1, z1 + 1, h, Shingle);
  k.box(x0 + 3, h, z0 + 4, x0 + 6, h + (z1 - z0) / 2 + 6, z0 + 7, BrickRed);
  for (int a : {4, k.w - 5}) for (int b : {4, k.d - 5}) k.tree(a, b, 0);
}
void school(Yard& k) {
  gardenWall(k, BrickTan, 3);
  for (int x = 1; x < k.w - 1; x++) for (int z = 1; z < k.d - 1; z++) k.box(x, 0, z, x, 0, z, Moss);
  const int x0 = 4, x1 = k.w - 5, z0 = k.d / 4, z1 = k.d - 1 - k.d / 4, h = kStorey * 2, mx = k.cx(), mz = k.cz();
  k.hall(x0, z0, x1, z1, h, BrickRed, WoodDark);
  for (int f = 0; f < h; f += kStorey) k.windows(x0, z0, x1, z1, f + 3, f + 9, 4, 3, Glass, GlassLit, .6f);
  pitched(k, x0 - 1, z0 - 1, x1 + 1, z1 + 1, h, ShingleRed);
  k.hall(mx - 7, mz - std::min(9, k.d / 4 + 2), mx + 7, mz + std::min(9, k.d / 4 + 2), h + 16, StuccoCream, Gold);
  const int b = std::min(9, k.d / 4 + 2);
  k.windows(mx - 7, mz - b, mx + 7, mz + b, h + 2, h + 12, 3, 2, LampGlow, GlassLit, .5f);
  k.doors(mx - 7, mz - b, mx + 7, mz + b, Gold, Door);
  k.v.ellipsoid({float(mx) + .5f, float(k.g + h + 17), float(mz) + .5f}, {7, 8, 7}, Gold); k.box(mx, h + 24, mz, mx, h + 32, mz, Gold); k.box(mx + 1, h + 29, mz, mx + 6, h + 32, mz, StuccoBlue);
  for (int a : {3, k.w - 4}) for (int c : {3, k.d - 4}) k.tree(a, c, 0);
}
void quarter(Yard& k) {   // homes piled on homes, each a colour of its own, with gardens on all of them
  static constexpr uint8_t walls[] = {StuccoPink, StuccoBlue, StuccoYellow, SidingGreen, BrickTan, StuccoCream};
  const int cols = std::max(2, k.w / 15), rows = std::max(2, k.d / 15), a = k.w / cols, b = k.d / rows;
  for (int j = 0; j < rows; j++) for (int i = 0; i < cols; i++) {
    const bool inner = i > 0 && i < cols - 1 && j > 0 && j < rows - 1;
    const int floors = 1 + k.r.range(0, 2) + (inner ? 2 : 0), x0 = i * a, z0 = j * b, x1 = x0 + a - 1, z1 = z0 + b - 1;
    for (int f = 0; f < floors; f++) {
      const int in = f % 2;
      k.hall(x0 + in, z0 + in, x1 - in, z1 - in, kStorey - 1, walls[size_t(k.r.range(0, 5))], WoodLight, f * kStorey);
      k.windows(x0 + in, z0 + in, x1 - in, z1 - in, f * kStorey + 4, f * kStorey + 8, 3, 3, GlassLit, LampGlow, .3f);
    }
    k.garden(x0 + 1, z0 + 1, x1 - 1, z1 - 1, floors * kStorey);
    if (k.r.chance(.5f)) k.tree(x0 + a / 2, z0 + b / 2, floors * kStorey);
    // Strings of lamps from roof to roof.
    if (i) for (int x = x0 - a / 2; x < x0 + a / 2; x += 2) k.box(x, kStorey * 3 + 2 - std::abs(x - x0) / 5, z0 + b / 2, x, kStorey * 3 + 2 - std::abs(x - x0) / 5, z0 + b / 2, LampGlow);
  }
  k.doors(0, 0, cols * a - 1, rows * b - 1, Gold, Door);
}
// ---------------------------------------------------------------- order
void spikes(Yard& k, int x0, int z0, int x1, int z1, int y) { for (int x = x0; x <= x1; x += 3) { k.box(x, y, z0, x, y + 2, z0, Steel); k.box(x, y, z1, x, y + 2, z1, Steel); } for (int z = z0; z <= z1; z += 3) { k.box(x0, y, z, x0, y + 2, z, Steel); k.box(x1, y, z, x1, y + 2, z, Steel); } }
void post(Yard& k, int x, int z, int half, int h) {
  k.box(x - half, 0, z - half, x + half, h, z + half, ConcreteDark); k.box(x - half + 1, 1, z - half + 1, x + half - 1, h - 1, z + half - 1, Air);
  k.box(x - half - 1, h, z - half - 1, x + half + 1, h + 8, z + half + 1, Black); k.box(x - half, h + 1, z - half, x + half, h + 7, z + half, Air);
  k.rim(x - half - 1, z - half - 1, x + half + 1, z + half + 1, h + 4, h + 5, RedGlow);
  k.box(x - half, h + 9, z - half, x + half, h + 10, z + half, MetalDark); k.box(x, h + 11, z, x, h + 18, z, Steel); k.box(x, h + 19, z, x, h + 20, z, RedGlow);
}
void posts(Yard& k) {
  k.rim(0, 0, k.w - 1, k.d - 1, 0, 12, ConcreteDark); spikes(k, 0, 0, k.w - 1, k.d - 1, 13);
  k.doors(0, 0, k.w - 1, k.d - 1, MetalDark, RedGlow);
  for (int x = 1; x < k.w - 1; x++) for (int z = 1; z < k.d - 1; z++) k.box(x, 0, z, x, 0, z, Asphalt);
  for (int x : {5, k.w - 6}) for (int z : {5, k.d - 6}) post(k, x, z, 3, 26);
  k.hall(k.cx() - k.w / 5, k.cz() - k.d / 5, k.cx() + k.w / 5, k.cz() + k.d / 5, 14, Black, MetalDark);
  k.windows(k.cx() - k.w / 5, k.cz() - k.d / 5, k.cx() + k.w / 5, k.cz() + k.d / 5, 9, 10, 5, 2, RedGlow, RedGlow, 1);
}
void mast(Yard& k) {
  const int mx = k.cx(), mz = k.cz();
  k.hall(2, 2, k.w - 3, k.d - 3, 16, ConcreteDark, MetalDark); k.doors(2, 2, k.w - 3, k.d - 3, Black, RedGlow); k.windows(2, 2, k.w - 3, k.d - 3, 10, 11, 7, 3, RedGlow, GlassLit, .2f); spikes(k, 2, 2, k.w - 3, k.d - 3, 17);
  for (int y = 17; y < 120; y++) { const int q = 2 + (120 - y) / 14; for (int a : {-q, q}) for (int b : {-q, q}) k.box(mx + a, y, mz + b, mx + a, y, mz + b, MetalDark); if (y % 9 == 0) k.rim(mx - q, mz - q, mx + q, mz + q, y, y, Steel); if (y % 9 == 4) k.round(mx, mz, 1, y, y, Steel); k.box(mx, y, mz, mx, y, mz, Black); }
  for (int y : {58, 84, 106}) for (int s = 0; s < 4; s++) {   // horns, one each way
    const int ox = s == 0 ? 1 : s == 1 ? -1 : 0, oz = s == 2 ? 1 : s == 3 ? -1 : 0;
    for (int n = 4; n < 11; n++) { const int q = (n - 3) / 2; k.box(mx + ox * n - (ox ? 0 : q), y - q, mz + oz * n - (oz ? 0 : q), mx + ox * n + (ox ? 0 : q), y + q, mz + oz * n + (oz ? 0 : q), n == 10 ? uint8_t(RedGlow) : uint8_t(MetalDark)); }
  }
  k.v.ellipsoid({float(mx) + .5f, float(k.g + 123), float(mz) + .5f}, {3, 3, 3}, RedGlow);
}
void prison(Yard& k) {
  const int w = k.w - 1, d = k.d - 1, h = 34, mx = k.cx(), mz = k.cz();
  for (int y = 0; y <= h; y++) { const int in = y / 9; k.rim(in, in, w - in, d - in, y, y, y % 9 == 8 ? uint8_t(Black) : uint8_t(ConcreteDark)); k.rim(in + 1, in + 1, w - in - 1, d - in - 1, y, y, ConcreteDark); if (y % kStorey == 0) k.box(in + 2, y, in + 2, w - in - 2, y, d - in - 2, Floor); }
  const int top = h / 9;
  k.box(top, h, top, w - top, h, d - top, MetalDark); spikes(k, top, top, w - top, d - top, h + 1);
  for (int y : {6, 15, 24}) k.windows(y / 9, y / 9, w - y / 9, d - y / 9, y, y + 3, 1, 4, RedGlow, GlassLit, .1f);   // slits
  k.doors(0, 0, w, d, Black, RedGlow);
  for (int x : {6, w - 6}) for (int z : {6, d - 6}) post(k, x, z, 3, h + 8);
  // The eye in the middle, which sees into every cell.
  k.round(mx, mz, 6, h, h + 34, Black); k.round(mx, mz, 8, h + 35, h + 42, MetalDark); k.round(mx, mz, 9, h + 37, h + 40, RedGlow, true); k.box(mx, h + 43, mz, mx, h + 54, mz, Steel); k.box(mx, h + 55, mz, mx, h + 56, mz, RedGlow);
}
// ---------------------------------------------------------------- home
// A fire station that keeps growing. Each wing adds a storey, a tower or something on the roof.
void headquarters(Yard& k, const std::string& shape) {
  auto has = [&](const char* id) { return shape.find(id) != std::string::npos; };
  const bool dark = has("war_room"), bright = has("workshop_floor");
  const int x0 = 1, z0 = 1, x1 = k.w - 2, z1 = k.d - 2, mx = k.cx(), mz = k.cz();
  const uint8_t wall = dark ? ConcreteDark : BrickRed;
  int h = 16;
  k.hall(x0, z0, x1, z1, h, wall, RoofGravel);
  k.windows(x0, z0, x1, z1, 3, 11, 7, 3, Glass, GlassLit, .6f);
  k.doors(x0, z0, x1, z1, StuccoWhite, has("training_hall") ? GlassLit : Red);
  k.rim(x0, z0, x1, z1, 13, 14, Trim);
  auto storey = [&](int in, int high, uint8_t m, uint8_t lit) { k.hall(x0 + in, z0 + in, x1 - in, z1 - in, high, m, Steel, h); k.windows(x0 + in, z0 + in, x1 - in, z1 - in, h + 3, h + high - 4, 5, 2, Glass, lit, .6f); h += high; };
  if (has("quarters")) storey(2, kStorey, wall, GlassLit);
  if (has("training_hall")) storey(3, 15, StuccoCream, LampGlow);
  if (has("infirmary")) { const int y = 20; storey(3, kStorey, StuccoWhite, GlassLit); for (int z : {z0 + 2, z1 - 2}) { k.box(mx - 1, h - y / 2, z, mx + 1, h - 2, z, RedGlow); k.box(mx - 4, h - 7, z, mx + 4, h - 5, z, RedGlow); } }
  if (has("lab")) { storey(4, kStorey, bright ? White : Steel, CyanGlow); k.v.ellipsoid({float(x0 + 10), float(k.g + h), float(z0 + 10)}, {6, 6, 6}, CanopyGlass); k.box(x0 + 9, h + 1, z0 + 9, x0 + 11, h + 3, z0 + 11, CyanGlow); }
  if (bright) { storey(5, 10, White, CyanGlow); k.rim(x0 + 4, z0 + 4, x1 - 4, z1 - 4, h - 1, h, CyanGlow); }
  if (has("hangar")) { const int in = 5; k.box(x0 + in - 3, h + 1, z0 + in - 3, x1 - in + 3, h + 2, z1 - in + 3, Steel); k.rim(x0 + in - 3, z0 + in - 3, x1 - in + 3, z1 - in + 3, h + 2, h + 2, Yellow); const int q = std::min(k.w, k.d) / 4; k.round(mx, mz, q, h + 3, h + 3, White, true); k.round(mx, mz, q - 2, h + 3, h + 3, Yellow, true); for (int x : {x0 + in - 2, x1 - in + 2}) for (int z : {z0 + in - 2, z1 - in + 2}) k.box(x, h + 3, z, x, h + 4, z, LampGlow); h += 2; }
  if (has("sanctuary")) { for (int x : {x0 + 5, x1 - 5}) for (int z : {z0 + 5, z1 - 5}) k.tree(x, z, h + 1); k.round(mx, mz, 3, h + 1, h + 1, CyanGlow); }
  if (dark) { for (int x : {x0 + 4, x1 - 4}) for (int z : {z0 + 4, z1 - 4}) { k.box(x - 2, 0, z - 2, x + 2, h + 20, z + 2, Black); k.box(x - 1, h + 21, z - 1, x + 1, h + 28, z + 1, Black); k.box(x, h + 29, z, x, h + 34, z, RedGlow); } }
  // The lamp on the roof was there first.
  const int lx = x1 - 6, lz = z0 + 6;
  k.box(lx - 2, h, lz - 2, lx + 2, h + 12, lz + 2, wall); k.box(lx - 2, h + 13, lz - 2, lx + 2, h + 17, lz + 2, dark ? uint8_t(RedGlow) : uint8_t(LampGlow)); k.box(lx - 3, h + 18, lz - 3, lx + 3, h + 18, lz + 3, MetalDark); k.box(lx, h + 19, lz, lx, h + 24, lz, Steel);
}
}  // namespace

Volume makeWork(const std::string& shape, int w, int d, int sunk, uint32_t seed) {
  w = std::max(w, 16); d = std::max(d, 16);
  Yard k{Volume(w, sunk + 150, d), w, d, sunk, Rng(seed)};
  if (sunk) k.v.box(0, 0, 0, w - 1, sunk - 1, d - 1, StoneDark);
  k.box(0, 0, 0, w - 1, 0, d - 1, Concrete);
  if (shape.rfind("hq", 0) == 0) headquarters(k, shape);
  else if (shape == "lot") emptyLot(k);
  else if (shape == "clinic") clinic(k);
  else if (shape == "power") power(k);
  else if (shape == "police") police(k);
  else if (shape == "market") market(k);
  else if (shape == "solar") solar(k);
  else if (shape == "maker") maker(k);
  else if (shape == "arc") arc(k);
  else if (shape == "safehouse") safehouse(k);
  else if (shape == "school") school(k);
  else if (shape == "quarter") quarter(k);
  else if (shape == "posts") posts(k);
  else if (shape == "mast") mast(k);
  else if (shape == "prison") prison(k);
  else homes(k);
  // No taller than it is.
  int top = 0;
  for (int y = 0; y < k.v.ny; y++) for (int i = 0; i < w * d; i++) if (k.v.v[size_t(y) * size_t(w * d) + size_t(i)]) { top = y; break; }
  Volume out(w, top + 1, d);
  std::copy(k.v.v.begin(), k.v.v.begin() + long(out.v.size()), out.v.begin());
  return out;
}

}  // namespace neo
