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
  // A roof with its ridge along z, or along x. Open at the ends, filled with the wall.
  void gable(int x0, int z0, int x1, int z1, int y, uint8_t roof, uint8_t wall, bool alongX = false) {
    const int wide = alongX ? z1 - z0 : x1 - x0;
    for (int s = 0; s * 2 <= wide; s++) {
      if (alongX) { box(x0, y + s, z0 + s, x1, y + s, z0 + s, roof); box(x0, y + s, z1 - s, x1, y + s, z1 - s, roof); for (int x : {x0 + 1, x1 - 1}) box(x, y + s, z0 + s + 1, x, y + s, z1 - s - 1, wall); }
      else { box(x0 + s, y + s, z0, x0 + s, y + s, z1, roof); box(x1 - s, y + s, z0, x1 - s, y + s, z1, roof); for (int z : {z0 + 1, z1 - 1}) box(x0 + s + 1, y + s, z, x1 - s - 1, y + s, z, wall); }
    }
  }
  // A picture of '#' on a wall that faces +z, or +x when side is set. The corner is its lower left.
  void picture(const std::vector<const char*>& rows, int x, int y, int z, uint8_t m, bool side = false) {
    for (size_t r = 0; r < rows.size(); r++) for (int c = 0; rows[r][c]; c++) if (rows[r][c] == '#') { const int h = y + int(rows.size() - 1 - r); if (side) box(x, h, z - c, x, h, z - c, m); else box(x + c, h, z, x + c, h, z, m); }
  }
  // Something on four wheels, nose towards +z, or +x when side is set.
  void van(int x, int z, uint8_t body, uint8_t band, uint8_t lamp, bool side = false, int len = 16, int high = 8) {
    auto at = [&](int a, int y0, int b, int c, int y1, int d, uint8_t m) { if (side) box(x + b, y0, z + a, x + d, y1, z + c, m); else box(x + a, y0, z + b, x + c, y1, z + d, m); };
    const int cab = len - 4;
    at(0, 2, 0, 6, high, cab, body); at(0, 2, cab + 1, 6, 5, len, body); at(0, 4, 0, 6, 4, cab, band); at(1, 6, cab + 1, 5, high, cab + 1, Glass); at(0, high - 1, cab - 2, 6, high, cab - 1, Glass);
    for (int b : {1, cab}) { at(0, 1, b, 0, 2, b + 2, Black); at(6, 1, b, 6, 2, b + 2, Black); }
    at(1, high + 1, cab - 4, 5, high + 1, cab - 3, lamp);
  }
  void tree(int x, int z, int y = 0) { box(x, y, z, x, y + 7, z, Trunk); v.ellipsoid({float(x) + .5f, float(g + y + 10), float(z) + .5f}, {4.5f, 4.f, 4.5f}, r.chance(.6f) ? Leaf : LeafDark, uint32_t(x * 31 + z), .3f); }
  void garden(int x0, int z0, int x1, int z1, int y) { if (x1 < x0 || z1 < z0) return; box(x0, y, z0, x1, y, z1, Moss); for (int i = 0; i < (x1 - x0) * (z1 - z0) / 30 + 1; i++) plant(r.range(x0, x1), r.range(z0, z1), y + 1); }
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
void homes(Yard& k) {   // a row of narrow houses, no two the same height or colour
  static constexpr uint8_t walls[] = {StuccoYellow, BrickRed, StuccoBlue, StuccoPink, StuccoCream, SidingGreen};
  const int n = std::max(1, (k.w - 1) / 13), each = (k.w - 1) / n, first = k.r.range(0, 5);
  for (int x = 0; x < k.w; x++) for (int z = 0; z < k.d; z++) k.box(x, 0, z, x, 0, z, Moss);
  for (int i = 0; i < n; i++) {
    const int x0 = i * each + 1, x1 = i == n - 1 ? k.w - 2 : x0 + each - 1, mx = (x0 + x1) / 2, z0 = 5, z1 = k.d - 7, h = kStorey * (i % 2 ? 3 : 2) + k.r.range(0, 3);
    const uint8_t wall = walls[size_t(first + i) % 6];
    k.hall(x0, z0, x1, z1, h, wall, WoodDark);
    for (int f = 0; f < h - 6; f += kStorey) k.windows(x0, z0, x1, z1, f + 4, f + 8, 3, 2, Glass, GlassLit, .6f);
    k.gable(x0 - 1, z0 - 1, x1 + 1, z1 + 1, h, i % 2 ? RoofTile : Shingle, wall);
    k.box(mx - 1, h + 2, z1, mx + 1, h + 4, z1, GlassLit);   // somebody is still up
    for (int z : {z0, z1}) {
      const int o = z == z0 ? -1 : 1;
      k.box(mx - 1, 1, z, mx + 1, 8, z, i % 2 ? Gold : Red); k.box(mx - 2, 9, z + o, mx + 2, 9, z + o * 2, White);
      for (int q = 1; q <= 3; q++) k.box(mx - 2, 0, z + o * q, mx + 2, 2 - (q + 1) / 2, z + o * q, Stone);
      k.box(x0 + 1, kStorey + 2, z + o, x1 - 1, kStorey + 2, z + o, WoodLight); for (int x = x0 + 1; x < x1; x++) k.plant(x, z + o, kStorey + 3);   // flower boxes
      k.box(x0, 1, z + o * 4, mx - 3, 2, z + o * 4, White); k.box(mx + 3, 1, z + o * 4, x1 - 1, 2, z + o * 4, White);
    }
    k.box(x0 + 1, h, z0 + 5, x0 + 3, h + each / 2 + 5, z0 + 7, BrickBrown); k.box(x0 + 1, h + each / 2 + 6, z0 + 5, x0 + 3, h + each / 2 + 6, z0 + 7, Black);
  }
}
void clinic(Yard& k) {   // a white ward behind, a glass entrance in front, and room for the ambulance
  static const std::vector<const char*> cross = {"..###..", "..###..", "#######", "#######", "#######", "..###..", "..###.."};
  const int x0 = 1, x1 = k.w - 2, z0 = 1, mid = k.d * 11 / 20, h = kStorey * 2 + 2, mx = k.cx(), front = k.d - 4;
  for (int x = 0; x < k.w; x++) for (int z = mid; z < k.d; z++) k.box(x, 0, z, x, 0, z, z % 8 < 1 && x > mx ? White : ConcreteDark);
  k.hall(x0, z0, x1, mid, h, StuccoWhite, White);
  for (int f = 0; f < h - 4; f += kStorey) k.windows(x0, z0, x1, mid, f + 4, f + 9, 9, 1, Glass, GlassLit, .6f);
  k.rim(x0, z0, x1, mid, h - 2, h - 1, Red); k.rim(x0, z0, x1, mid, h + 1, h + 1, Trim);
  // The entrance: a drum of glass.
  const int q = std::max(4, k.w / 6), ex = x0 + q + 2;
  k.round(ex, mid + q / 2, q, 0, 13, GlassLit, true); k.round(ex, mid + q / 2, q + 1, 14, 15, White); k.round(ex, mid + q / 2, q - 2, 16, 16, Red);
  k.box(ex - 2, 1, mid + q / 2 + q, ex + 2, 9, mid + q / 2 + q, Air);
  // A roof for the ambulance to stop under, and the ambulance.
  k.box(mx + 1, 13, mid, x1, 14, front, White); k.box(mx + 1, 13, front, x1, 14, front, Red); k.box(x1, 13, mid, x1, 14, front, Red);
  for (int x : {mx + 2, x1 - 1}) k.box(x, 0, front - 1, x, 12, front - 1, Steel);
  if (k.w >= 30) k.van(mx + 6, mid + 2, White, Red, RedGlow);
  // The cross on a slab above everything, lit, and a pad for whoever comes by air.
  const int top = h + 4;
  k.box(x1 - 10, h + 1, z0 + 2, x1 - 2, top + 9, z0 + 4, White); k.picture(cross, x1 - 9, top + 1, z0 + 5, RedGlow); k.picture(cross, x1 - 9, top + 1, z0 + 1, RedGlow);
  const int pr = std::max(4, std::min(k.w, mid) / 3), px = x0 + pr + 2, pz = (z0 + mid) / 2;
  k.round(px, pz, pr, h + 1, h + 1, ConcreteDark); k.round(px, pz, pr, h + 1, h + 1, Yellow, true);
  k.box(px - 2, h + 1, pz - 3, px - 2, h + 1, pz + 3, White); k.box(px + 2, h + 1, pz - 3, px + 2, h + 1, pz + 3, White); k.box(px - 2, h + 1, pz, px + 2, h + 1, pz, White);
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
void police(Yard& k) {   // stone steps, four columns, a clock tower with a gold star, two blue lamps
  static const std::vector<const char*> star = {"....#....", "....#....", "...###...", "#########", ".#######.", "..#####..", "..#####..", ".###.###.", ".#.....#."};
  const int x0 = 2, x1 = k.w - 3, z0 = 2, z1 = k.d - 10, h = kStorey * 2, mx = k.cx(), half = std::max(5, k.w / 5);
  for (int x = 0; x < k.w; x++) for (int z = z1 + 1; z < k.d; z++) k.box(x, 0, z, x, 0, z, Asphalt);
  k.hall(x0, z0, x1, z1, h, StuccoCream, Steel);
  k.rim(x0, z0, x1, z1, 0, 2, StoneDark);
  for (int f = 0; f < h; f += kStorey) k.windows(x0, z0, x1, z1, f + 4, f + 9, 3, 4, Glass, GlassLit, .7f);
  k.rim(x0 - 1, z0 - 1, x1 + 1, z1 + 1, h - 1, h + 1, StuccoBlue); k.rim(x0, z0, x1, z1, h + 2, h + 2, Trim);
  // The porch.
  for (int q = 0; q < 4; q++) k.box(mx - half - 1, 0, z1 + 1, mx + half + 1, 3 - q, z1 + 4 + q, Stone);
  for (int i = 0; i < 4; i++) { const int x = mx - half + i * (half * 2 - 1) / 3; k.box(x, 3, z1 + 3, x + 1, h - 6, z1 + 4, White); }
  k.box(mx - half - 1, h - 5, z1 + 1, mx + half + 1, h - 4, z1 + 5, White);
  for (int s = 0; s <= half / 2; s++) k.box(mx - half + s * 2, h - 3 + s, z1 + 1, mx + half - s * 2, h - 3 + s, z1 + 4, StuccoBlue);
  k.box(mx - 2, 3, z1, mx + 2, 12, z1, Door);
  for (int o : {-1, 1}) { const int x = mx + o * (half + 2); k.box(x, 0, z1 + 5, x, 9, z1 + 5, MetalDark); k.box(x - 1, 10, z1 + 4, x + 1, 13, z1 + 6, AwningBlue); k.box(x, 14, z1 + 5, x, 14, z1 + 5, White); }
  // The tower, with the star on every side.
  const int t = 6, tz = (z0 + z1) / 2, top = h + 26;
  k.box(mx - t, h, tz - t, mx + t, top, tz + t, StuccoCream); k.box(mx - t - 1, top - 1, tz - t - 1, mx + t + 1, top, tz + t + 1, StuccoBlue);
  for (int o : {-1, 1}) { k.box(mx - 5, top - 13, tz + o * t, mx + 5, top - 3, tz + o * t, StuccoBlue); k.picture(star, mx - 4, top - 12, tz + o * (t + 1), Gold); k.box(mx + o * t, top - 13, tz - 5, mx + o * t, top - 3, tz + 5, StuccoBlue); k.picture(star, mx + o * (t + 1), top - 12, tz + 4, Gold, true); }
  for (int q = 0; q <= t; q++) k.box(mx - t + q, top + 1 + q, tz - t + q, mx + t - q, top + 1 + q, tz + t - q, Steel);
  k.box(mx, top + t, tz, mx, top + t + 9, tz, Steel); k.box(mx, top + t + 10, tz, mx, top + t + 10, tz, RedGlow);
  if (const int room = mx - half - 3; room >= 9) { k.van(0, k.d - 8, Black, White, AwningBlue, true, std::min(room, 13), 7); k.van(k.w - 1 - std::min(room, 13), k.d - 8, Black, White, AwningBlue, true, std::min(room, 13), 7); }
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
void solar(Yard& k) {   // a flower of panels, open to the sky, with a small sun in it
  const int mx = k.cx(), mz = k.cz(), R = std::min(k.w, k.d) / 2 - 1, core = std::max(4, R * 2 / 5);
  for (int x = 0; x < k.w; x++) for (int z = 0; z < k.d; z++) k.box(x, 0, z, x, 0, z, std::abs(x - mx) < 3 || std::abs(z - mz) < 3 ? White : Moss);
  k.round(mx, mz, core + 4, 0, 1, White); k.round(mx, mz, core + 2, 2, 20, White, true); k.round(mx, mz, core + 2, 6, 15, Glass, true); k.round(mx, mz, core + 2, 10, 10, CyanGlow, true); k.round(mx, mz, core + 2, 12, 12, Floor); k.round(mx, mz, core + 3, 20, 21, Chrome);
  for (int a : {-1, 1}) { k.box(mx - 2, 1, mz + a * (core + 2), mx + 2, 9, mz + a * (core + 2), CyanGlow); k.box(mx + a * (core + 2), 1, mz - 2, mx + a * (core + 2), 9, mz + 2, CyanGlow); }
  // Two rings of petals, the outer one flatter.
  for (int ring = 0; ring < 2; ring++) for (int z = 0; z < k.d; z++) for (int x = 0; x < k.w; x++) {
    const float dx = float(x - mx), dz = float(z - mz), far = std::sqrt(dx * dx + dz * dz), from = float(core) + 1, to = ring ? float(R) : float(R) * .72f;
    if (far < from || far > to) continue;
    const float turn = (std::atan2(dz, dx) / kTau + (ring ? 0 : .0625f) + 1) * 8, part = std::abs(turn - std::floor(turn) - .5f) * 2, t = (far - from) / (to - from);
    if (part > 1.05f - t * t * .75f) continue;   // rounded off at the tip
    const int y = 21 + int(t * (ring ? 9.f : 17.f) + (1 - part) * -1.5f);
    const bool edge = part > .85f - t * t * .75f || t > .93f;
    k.box(x, y, z, x, y + 1, z, edge ? uint8_t(White) : uint8_t(AwningBlue));
  }
  k.v.ellipsoid({float(mx) + .5f, float(k.g + 29), float(mz) + .5f}, {float(core) * .85f, float(core) * .85f, float(core) * .85f}, LampGlow);
  for (int a : {3, k.w - 4}) for (int b : {3, k.d - 4}) { k.box(a, 1, b, a, 7, b, Chrome); k.box(a - 1, 8, b - 1, a + 1, 8, b + 1, CyanGlow); }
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
void safehouse(Yard& k) {   // an old house nobody looks at twice: a round tower, ivy, and a lamp that is always on
  gardenWall(k, StoneDark, 7);
  for (int x = 1; x < k.w - 1; x++) for (int z = 1; z < k.d - 1; z++) k.box(x, 0, z, x, 0, z, k.r.chance(.08f) ? LeafGold : Moss);
  const int x0 = k.w / 6, x1 = k.w * 2 / 3, z0 = k.d / 6, z1 = k.d * 3 / 5, h = kStorey * 2, q = std::max(3, k.w / 8);
  k.hall(x0, z0, x1, z1, h, Stone, WoodDark);
  for (int f = 0; f < h; f += kStorey) k.windows(x0, z0, x1, z1, f + 4, f + 8, 2, 4, GlassLit, GlassLit, 1);
  k.gable(x0 - 2, z0 - 1, x1 + 2, z1 + 1, h, Shingle, WoodLight, true);
  const int mx = (x0 + x1) / 2;
  k.box(mx - 2, 0, z1, mx + 2, 10, z1, WoodLight); k.box(mx - 1, 1, z1, mx + 1, 9, z1, SidingGreen); k.box(mx - 3, 11, z1 + 1, mx + 3, 11, z1 + 4, Shingle); for (int x : {mx - 3, mx + 3}) k.box(x, 1, z1 + 4, x, 10, z1 + 4, WoodLight);
  k.box(mx + 4, 8, z1 + 1, mx + 5, 10, z1 + 2, LampGlow);
  for (int z = z1 + 1; z < k.d; z++) k.box(mx - 1, 0, z, mx + 1, 0, z, Sandstone);
  // The tower, with a hat.
  const int tall = h + 14;
  k.round(x1, z1, q, 0, tall, Stone, true); for (int f = kStorey; f <= tall; f += kStorey) k.round(x1, z1, q - 1, f, f, Floor);
  for (int f : {5, 17, tall - 8}) for (int a : {-1, 1}) { k.box(x1 - 1, f, z1 + a * q, x1 + 1, f + 4, z1 + a * q, GlassLit); k.box(x1 + a * q, f, z1 - 1, x1 + a * q, f + 4, z1 + 1, GlassLit); }
  for (int y = 0; y < q * 3; y++) k.round(x1, z1, q + 1 - y * (q + 1) / (q * 3), tall + 1 + y, tall + 1 + y, ShingleRed, y > 0 && y < q * 2);
  k.box(x1, tall + q * 3, z1, x1, tall + q * 3 + 4, z1, Gold);
  // Ivy, thickest low down.
  for (int y = 1; y < tall - 6; y++) for (int z = 0; z < k.d; z++) for (int x = 0; x < k.w; x++) {
    if (!k.r.chance(.75f - float(y) / float(tall))) continue;
    const bool house = (z == z1 + 1 && x >= x0 && x < mx - 4) || (x == x0 - 1 && z >= z0 && z <= z1) || (x == x1 + 1 && z >= z0 && z < z1 - q && y < h);
    const int a = x - x1, b = z - z1, far = a * a + b * b;
    if (house || (far > q * q + q / 2 && far <= (q + 1) * (q + 1) && (a > 2 || b > 2) && std::abs(a) > 2)) k.box(x, y, z, x, y, z, k.r.chance(.5f) ? Leaf : LeafDark);
  }
  k.box(x0 + 3, h, z0 + 3, x0 + 6, h + (z1 - z0) / 2 + 8, z0 + 6, BrickRed);
  // A greenhouse in the back garden.
  const int gx = k.w - 2 - k.w / 5;
  k.box(gx, 1, 3, k.w - 4, 8, z0 + 8, Glass); k.box(gx + 1, 1, 4, k.w - 5, 7, z0 + 7, Air); k.garden(gx + 1, 4, k.w - 5, z0 + 7, 1); k.gable(gx, 3, k.w - 4, z0 + 8, 9, Glass, Glass);
  k.tree(4, k.d - 6, 0); k.tree(k.w - 6, k.d - 6, 0);
}
void school(Yard& k) {   // a mansion round a courtyard, with a golden dome
  gardenWall(k, BrickTan, 3);
  for (int x = 1; x < k.w - 1; x++) for (int z = 1; z < k.d - 1; z++) k.box(x, 0, z, x, 0, z, Moss);
  const int x0 = 3, x1 = k.w - 4, z0 = 3, back = k.d * 2 / 5, z1 = k.d - 6, wing = std::max(6, k.w / 4), h = kStorey * 2 - 2, mx = k.cx();
  auto house = [&](int a, int b, int c, int d, bool alongX) {
    k.hall(a, b, c, d, h, BrickRed, WoodDark); k.rim(a, b, c, d, kStorey, kStorey, White);
    k.windows(a, b, c, d, 3, 9, 3, 2, Glass, GlassLit, .7f); k.windows(a, b, c, d, 15, 19, 3, 2, Glass, GlassLit, .6f);
    k.gable(a - 1, b - 1, c + 1, d + 1, h, SidingGrey, BrickRed, alongX);
  };
  house(x0, z0, x1, back, true); house(x0, z0, x0 + wing, z1, false); house(x1 - wing, z0, x1, z1, false);
  // The hall in the middle, under the dome.
  const int q = std::max(5, k.w / 7), cz = (z0 + back) / 2, high = h + 12;
  k.hall(mx - q, z0 - 1, mx + q, back + 3, high, StuccoCream, White); k.windows(mx - q, z0 - 1, mx + q, back + 3, h + 2, high - 3, 2, 2, LampGlow, GlassLit, .5f);
  for (int i = 0; i < 4; i++) { const int x = mx - q + 1 + i * (q * 2 - 3) / 3; k.box(x, 0, back + 5, x + 1, h, back + 6, White); }
  k.box(mx - q, h + 1, back + 3, mx + q, h + 2, back + 7, White); k.box(mx - 2, 0, back + 3, mx + 2, 10, back + 3, Gold); k.box(mx - 1, 1, back + 3, mx + 1, 9, back + 3, Door);
  k.round(mx, cz, q, high + 1, high + 4, White, true); k.v.ellipsoid({float(mx) + .5f, float(k.g + high + 4), float(cz) + .5f}, {float(q), float(q) + 2, float(q)}, Gold);
  k.box(mx, high + q + 6, cz, mx, high + q + 16, cz, Gold); k.box(mx + 1, high + q + 12, cz, mx + 7, high + q + 16, cz, StuccoBlue);
  // The courtyard: a path, a fountain that glows a little, and gate posts.
  for (int z = back + 4; z < k.d; z++) k.box(mx - 2, 0, z, mx + 2, 0, z, Sandstone);
  const int fz = (back + 4 + z1) / 2 + 2, fr = std::max(2, k.w / 12);
  k.round(mx, fz, fr + 1, 0, 2, Stone); k.round(mx, fz, fr, 2, 2, CyanGlow); k.box(mx, 2, fz, mx, 7, fz, Stone); k.round(mx, fz, 1, 7, 7, CyanGlow);
  for (int o : {-4, 4}) { k.box(mx + o - 1, 0, k.d - 2, mx + o + 1, 10, k.d - 1, BrickTan); k.box(mx + o, 11, k.d - 2, mx + o, 12, k.d - 1, LampGlow); }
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
void posts(Yard& k) {   // wire, sandbags, a barrier across the road, and one tower that sees everything
  const int w = k.w - 1, d = k.d - 1, mx = k.cx(), mz = k.cz();
  for (int x = 0; x <= w; x++) for (int z = 0; z <= d; z++) k.box(x, 0, z, x, 0, z, Asphalt);
  auto wire = [&](int x, int z, int n) { const bool gate = std::abs(x - mx) < 6 || std::abs(z - mz) < 6; if (gate) return; if (n % 8 == 0) k.box(x, 0, z, x, 11, z, ConcreteDark); for (int y = 1; y < 10; y++) if ((n + y) % 3 == 0) k.box(x, y, z, x, y, z, Steel); k.box(x, 10, z, x, 10, z, n % 2 ? uint8_t(Steel) : uint8_t(Black)); };
  for (int x = 0; x <= w; x++) { wire(x, 0, x); wire(x, d, x); }
  for (int z = 0; z <= d; z++) { wire(0, z, z); wire(w, z, z); }
  for (int i = -6; i <= 6; i++) { const uint8_t m = (i + 6) / 3 % 2 ? Red : White; for (int z : {0, d}) k.box(mx + i, 5, z, mx + i, 6, z, m); for (int x : {0, w}) k.box(x, 5, mz + i, x, 6, mz + i, m); }
  for (int o : {-7, 7}) { for (int z : {0, d}) k.box(mx + o, 0, z, mx + o, 9, z, Yellow); for (int x : {0, w}) k.box(x, 0, mz + o, x, 9, mz + o, Yellow); }
  // Huts in the corners, sandbags before them.
  const int a = std::max(4, k.w / 6);
  for (int sx : {0, 1}) for (int sz : {0, 1}) {
    const int x0 = sx ? w - 2 - a : 2, z0 = sz ? d - 2 - a : 2;
    k.box(x0, 0, z0, x0 + a, 9, z0 + a, ConcreteDark); k.box(x0, 6, z0, x0 + a, 7, z0 + a, RedGlow); k.box(x0 - 1, 10, z0 - 1, x0 + a + 1, 10, z0 + a + 1, Black);
    const int bx = sx ? x0 - 3 : x0 + a + 2; for (int y = 0; y < 4; y++) k.box(bx, y, z0 + y % 2, bx + 1, y, z0 + a - y % 2, Sandstone);
  }
  // The tower: four legs, a cabin, and lamps that turn night into day.
  const int q = std::max(4, k.w / 9), h = 52;
  for (int y = 0; y < h; y++) { const int o = q + (h - y) / 14; for (int i : {-o, o}) for (int j : {-o, o}) k.box(mx + i, y, mz + j, mx + i + (i < 0), y, mz + j + (j < 0), MetalDark); if (y % 13 == 12) { k.rim(mx - o, mz - o, mx + o, mz + o, y, y, Steel); } }
  k.box(mx - q - 3, h, mz - q - 3, mx + q + 3, h + 1, mz + q + 3, MetalDark); k.box(mx - q - 1, h + 2, mz - q - 1, mx + q + 1, h + 11, mz + q + 1, Black); k.rim(mx - q - 1, mz - q - 1, mx + q + 1, mz + q + 1, h + 5, h + 8, RedGlow);
  for (int y = 0; y < 3; y++) k.box(mx - q - 3 + y * 2, h + 12 + y, mz - q - 3 + y * 2, mx + q + 3 - y * 2, h + 12 + y, mz + q + 3 - y * 2, MetalDark);
  for (int i : {-1, 1}) for (int j : {-1, 1}) { const int x = mx + i * (q + 3), z = mz + j * (q + 3); k.box(x - 1, h + 2, z - 1, x + 1, h + 6, z + 1, Steel); k.box(x - 1, h + 3, z - 1 + (j > 0 ? 2 : 0), x + 1, h + 5, z - 1 + (j > 0 ? 3 : 0), LampGlow); }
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
// A fire station that keeps growing. Each wing is a storey of its own, and whichever went up last has the roof;
// some also leave something standing outside, so that all of them can be told from the street.
void headquarters(Yard& k, const std::string& shape) {
  auto has = [&](const char* id) { return shape.find(id) != std::string::npos; };
  const bool dark = has("war_room"), pad = has("hangar");
  const int x0 = 1, z0 = 1, x1 = k.w - 2, z1 = k.d - 2, mx = k.cx(), mz = k.cz();
  const uint8_t wall = dark ? ConcreteDark : BrickRed;
  int h = 18, in = 0;
  std::string last;
  k.hall(x0, z0, x1, z1, h, wall, RoofGravel);
  k.windows(x0, z0, x1, z1, 4, 11, 5, 3, Glass, GlassLit, .6f);
  // The engine's doors, still red, and the old sign.
  const int bay = std::max(4, k.w / 6);
  for (int o : {-1, 1}) { const int a = mx + o * (bay / 2 + 2); for (int z : {z0, z1}) { k.box(a - bay / 2 - 1, 0, z, a + bay / 2 + 1, 13, z, StuccoWhite); k.box(a - bay / 2, 0, z, a + bay / 2, 12, z, dark ? Black : Red); for (int y = 3; y < 12; y += 3) k.box(a - bay / 2, y, z, a + bay / 2, y, z, dark ? uint8_t(RedGlow) : uint8_t(StuccoWhite)); } }
  for (int x : {x0, x1}) { k.box(x, 0, mz - 3, x, 11, mz + 3, StuccoWhite); k.box(x, 0, mz - 2, x, 10, mz + 2, dark ? Black : Red); }
  k.rim(x0, z0, x1, z1, 15, 16, dark ? RedGlow : Gold); k.rim(x0, z0, x1, z1, h + 1, h + 1, Trim);
  auto storey = [&](const char* id, int high, uint8_t m, uint8_t glass, uint8_t lit, int wide) {
    if (!has(id)) return false;
    in += in < 6 ? 2 : 0;
    k.hall(x0 + in, z0 + in, x1 - in, z1 - in, high, m, RoofGravel, h);
    k.windows(x0 + in, z0 + in, x1 - in, z1 - in, h + 3, h + high - 3, wide, 2, glass, lit, .6f);
    h += high; last = id;
    return true;
  };
  const auto lo = [&] { return x0 + in; };
  if (storey("quarters", kStorey + 1, wall, Glass, GlassLit, 3)) for (int z : {lo() - 1, z1 - in + 1}) for (int x = lo() + 2; x + 5 < x1 - in; x += 8) { k.box(x, h - 11, z, x + 5, h - 11, z, WoodLight); k.box(x, h - 10, z, x + 5, h - 9, z, Leaf); }   // balconies, all green
  if (storey("training_hall", 17, StuccoCream, Glass, LampGlow, 6)) { k.rim(lo(), z0 + in, x1 - in, z1 - in, h - 2, h - 1, Awning); k.rim(lo(), z0 + in, x1 - in, z1 - in, h - 16, h - 16, Awning); }
  if (storey("infirmary", kStorey + 1, StuccoWhite, Glass, GlassLit, 7)) {
    k.rim(lo(), z0 + in, x1 - in, z1 - in, h - 1, h - 1, Red);
    for (int z : {z0 + in - 1, z1 - in + 1}) { k.box(mx - 5, h - 12, z, mx + 5, h - 1, z, White); k.box(mx - 1, h - 11, z, mx + 1, h - 3, z, RedGlow); k.box(mx - 4, h - 8, z, mx + 4, h - 6, z, RedGlow); }
    for (int x : {lo() - 1, x1 - in + 1}) { k.box(x, h - 12, mz - 5, x, h - 1, mz + 5, White); k.box(x, h - 11, mz - 1, x, h - 3, mz + 1, RedGlow); k.box(x, h - 8, mz - 4, x, h - 6, mz + 4, RedGlow); }
  }
  if (storey("lab", kStorey + 1, White, CyanGlow, Glass, 9)) for (int x : {lo() - 1, x1 - in + 1}) for (int z : {z0 + in + 4, z1 - in - 4}) { k.box(x, h - 12, z, x, h + 2, z, Chrome); k.box(x, h + 3, z, x, h + 4, z, CyanGlow); }
  if (storey("workshop_floor", 14, Steel, LampGlow, CyanGlow, 4)) { k.rim(lo() - 1, z0 + in - 1, x1 - in + 1, z1 - in + 1, h - 1, h, CyanGlow); for (int z = z0 + in + 3; z < z1 - in - 2; z += 8) k.box(x1 - in + 1, h - 13, z, x1 - in + 2, h - 2, z + 2, Yellow); }
  const int a0 = x0 + in, a1 = x1 - in, b0 = z0 + in, b1 = z1 - in, q = std::max(3, std::min(a1 - a0, b1 - b0) / 4);
  if (pad) {   // a deck wider than the house, and something fast on it
    const int o = 3;
    for (int x : {a0 - 2, a1 + 2}) for (int z : {b0 - 2, b1 + 2}) for (int s = 0; s < 5; s++) k.box(std::min(x, x + (x < mx ? s : -s)), h - 2 - s, std::min(z, z + (z < mz ? s : -s)), std::max(x, x + (x < mx ? s : -s)), h - 2 - s, std::max(z, z + (z < mz ? s : -s)), Steel);
    k.box(a0 - o, h + 1, b0 - o, a1 + o, h + 2, b1 + o, Steel); k.rim(a0 - o, b0 - o, a1 + o, b1 + o, h + 2, h + 2, Yellow); h += 2;
    k.round(mx, mz, q * 2 - 1, h + 1, h + 1, White, true); k.round(mx, mz, q * 2 - 3, h + 1, h + 1, Yellow, true);
    for (int x : {a0 - o, a1 + o}) for (int z : {b0 - o, b1 + o}) k.box(x, h + 1, z, x, h + 2, z, CyanGlow);
    const uint8_t hull = dark ? Black : White, glow = dark ? RedGlow : CyanGlow;
    for (int s = -q * 2 + 2; s <= q * 2 - 2; s++) {   // the jet, nose to +z
      const float t = float(s + q * 2 - 2) / float(std::max(1, q * 4 - 4));
      const int body = std::max(0, int(2.6f * (1 - t * t * t))), span = t < .55f ? int(float(q * 2 - 3) * (1 - t * 1.5f)) + 1 : 0;
      k.box(mx - body, h + 3, mz + s, mx + body, h + 5, mz + s, hull); if (span > body) { k.box(mx - span, h + 4, mz + s, mx + span, h + 4, mz + s, s % 5 == 0 ? glow : hull); }
      if (t > .55f && t < .8f) k.box(mx - 1, h + 6, mz + s, mx + 1, h + 6, mz + s, CanopyGlass);
      if (t < .2f) for (int e : {-2, 2}) k.box(mx + e, h + 5, mz + s, mx + e, h + 9 - s - q * 2 + 2, mz + s, hull);
    }
    for (int e : {-1, 1}) k.box(mx + e, h + 3, mz - q * 2 + 1, mx + e, h + 4, mz - q * 2 + 1, glow);
    k.box(mx, h + 1, mz + q, mx, h + 2, mz + q, Black); for (int e : {-3, 3}) k.box(mx + e, h + 1, mz - q, mx + e, h + 3, mz - q, Black);
  } else if (last == "quarters") { k.garden(a0 + 1, b0 + 1, a1 - 1, b1 - 1, h + 1); k.round(a0 + 7, b0 + 7, 4, h + 6, h + 14, WoodLight); k.round(a0 + 7, b0 + 7, 4, h + 15, h + 15, WoodDark); k.round(a0 + 7, b0 + 7, 2, h + 16, h + 17, WoodDark); for (int x : {a0 + 4, a0 + 10}) for (int z : {b0 + 4, b0 + 10}) k.box(x, h + 1, z, x, h + 5, z, MetalDark); }
  else if (last == "training_hall") { k.box(a0 + 1, h + 1, b0 + 1, a1 - 1, h + 1, b1 - 1, Awning); k.rim(a0 + 3, b0 + 3, a1 - 3, b1 - 3, h + 1, h + 1, White); k.box(a0 + 3, h + 1, mz, a1 - 3, h + 1, mz, White); k.round(mx, mz, 4, h + 1, h + 1, White, true); for (int z : {b0 + 3, b1 - 3}) { k.box(mx, h + 1, z, mx, h + 9, z, Steel); k.box(mx - 3, h + 8, z, mx + 3, h + 12, z, White); } }
  else if (last == "infirmary") { k.round(mx, mz, q + 2, h + 1, h + 1, White); k.box(mx - 1, h + 1, mz - q, mx + 1, h + 1, mz + q, Red); k.box(mx - q, h + 1, mz - 1, mx + q, h + 1, mz + 1, Red); }
  else if (last == "lab") { k.round(mx, mz, q + 2, h + 1, h + 4, White); k.v.ellipsoid({float(mx) + .5f, float(k.g + h + 5), float(mz) + .5f}, {float(q) + 2, float(q) + 2, float(q) + 2}, Chrome); k.box(mx - 1, h + 5, mz, mx + 1, h + q + 8, mz + q + 3, CyanGlow); k.round(mx, mz, q + 2, h + 1, h + 4, White); k.box(mx, h + q + 4, mz + 2, mx, h + q + 12, mz + 4, MetalDark); }
  else if (last == "workshop_floor") { for (int x = a0 + 1; x + 6 <= a1; x += 8) for (int s = 0; s < 6; s++) { k.box(x + s, h + 1, b0 + 1, x + s, h + 1 + s, b1 - 1, s == 5 ? uint8_t(CyanGlow) : uint8_t(Steel)); } }
  if (has("sanctuary")) {   // a garden in the old yard: trees up the walls and a tree on the roof
    for (int x : {x0 + 1, x1 - 1}) for (int z : {z0 + 1, z1 - 1}) { k.tree(x, z, 19); k.box(x - 2, 18, z - 2, x + 2, 19, z + 2, Moss); }
    for (int y = 1; y < 15; y++) for (int i = 0; i < k.w; i++) if (k.r.chance(.5f) && (i < k.w / 4 || i > k.w * 3 / 4)) { k.box(i, 15 - y, z1 + 1, i, 15 - y, z1 + 1, k.r.chance(.2f) ? LeafGold : Leaf); k.box(x1 + 1, 15 - y, i, x1 + 1, 15 - y, i, k.r.chance(.2f) ? LeafGold : Leaf); }
    if (!pad && last.empty()) { k.garden(a0 + 2, b0 + 2, a1 - 2, b1 - 2, h + 1); k.round(mx, mz, q - 1, h + 1, h + 2, Stone); k.round(mx, mz, q - 2, h + 2, h + 2, CyanGlow); k.box(mx, h, mz, mx, h + 9, mz, Trunk); k.v.ellipsoid({float(mx) + .5f, float(k.g + h + 14), float(mz) + .5f}, {7, 6, 7}, LeafGold, 5, .3f); }
  }
  if (dark) {   // four black spires, and the banners
    for (int x : {x0 + 2, x1 - 2}) for (int z : {z0 + 2, z1 - 2}) { k.box(x - 3, 0, z - 3, x + 3, h + 16, z + 3, Black); for (int y = 0; y < 18; y++) k.box(x - 2 + y / 6, h + 17 + y, z - 2 + y / 6, x + 2 - y / 6, h + 17 + y, z + 2 - y / 6, Black); k.box(x, h + 35, z, x, h + 41, z, RedGlow); for (int y = 8; y < h + 14; y += 8) k.box(x - 3, y, z - 3, x + 3, y, z + 3, RedGlow); }
    for (int o : {-1, 1}) { k.box(mx + o * bay - 2, 14, z1 + 1, mx + o * bay + 2, 17, z1 + 1, Black); k.box(x1 + 1, 4, mz + o * 8 - 2, x1 + 1, 17, mz + o * 8 + 2, Red); k.box(x1 + 1, 9, mz + o * 8 - 1, x1 + 1, 12, mz + o * 8 + 1, Black); }
  }
  if (dark && !pad) for (int y = 0; y < 6; y++) { const int o = q + 5 - y * 2; if (o < 2) break; k.box(mx - o, h + 1 + y * 3, mz - o, mx + o, h + 3 + y * 3, mz + o, Black); k.rim(mx - o, mz - o, mx + o, mz + o, h + 3 + y * 3, h + 3 + y * 3, y % 2 ? MetalDark : RedGlow); }   // and somewhere to look down from
  // The beacon on its tower was there first, and stays above everything.
  const int lx = x1 - 4, lz = z0 + 4, t = h + (pad ? 12 : 16);
  k.box(lx - 3, 0, lz - 3, lx + 3, t, lz + 3, wall); k.box(lx - 4, t + 1, lz - 4, lx + 4, t + 1, lz + 4, Trim); k.box(lx - 2, t + 2, lz - 2, lx + 2, t + 7, lz + 2, dark ? uint8_t(RedGlow) : uint8_t(LampGlow));
  for (int a : {-3, 3}) for (int b : {-3, 3}) k.box(lx + a, t + 2, lz + b, lx + a, t + 7, lz + b, MetalDark);
  for (int y = 0; y < 4; y++) k.box(lx - 4 + y, t + 8 + y, lz - 4 + y, lx + 4 - y, t + 8 + y, lz + 4 - y, dark ? Black : Gold);
  k.box(lx, t + 12, lz, lx, t + 17, lz, Steel);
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
