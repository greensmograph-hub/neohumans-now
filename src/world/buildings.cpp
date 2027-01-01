#include "world/buildings.h"

// All sizes are in voxels of 0.25 m, so a 1.8 m person is 7 tall, a door 9 and a storey 12.
namespace neo {
namespace {
using namespace mat;
template <size_t N> uint8_t pick(Rng& r, const uint8_t (&a)[N]) { return a[size_t(r.range(0, int(N) - 1))]; }
constexpr int kStorey = 12;

struct Rect { int x0, z0, x1, z1; int w() const { return x1 - x0 + 1; } int d() const { return z1 - z0 + 1; } };

void walls(Volume& v, Rect r, int y0, int y1, uint8_t m) {
  v.box(r.x0, y0, r.z0, r.x1, y1, r.z0, m);
  v.box(r.x0, y0, r.z1, r.x1, y1, r.z1, m);
  v.box(r.x0, y0, r.z0, r.x0, y1, r.z1, m);
  v.box(r.x1, y0, r.z0, r.x1, y1, r.z1, m);
}
// A window of width ww in one wall. side: 0 front, 1 back, 2 left, 3 right.
void window(Volume& v, Rect r, int side, int at, int y, int ww, int wh, uint8_t glass, uint8_t frame, bool sill = true) {
  auto put = [&](int a, int yy, int depth, uint8_t m) {
    switch (side) {
      case 0: v.set(r.x0 + a, yy, r.z0 - depth, m); break;
      case 1: v.set(r.x0 + a, yy, r.z1 + depth, m); break;
      case 2: v.set(r.x0 - depth, yy, r.z0 + a, m); break;
      case 3: v.set(r.x1 + depth, yy, r.z0 + a, m); break;
    }
  };
  for (int a = -1; a <= ww; a++) for (int b = -1; b <= wh; b++) {
    bool edge = a < 0 || a == ww || b < 0 || b == wh;
    if (edge && frame == Air) continue;
    put(at + a, y + b, 0, edge ? frame : glass);
  }
  if (sill && frame != Air) for (int a = -1; a <= ww; a++) put(at + a, y - 1, 1, frame);
}
void windowRow(Volume& v, Rect r, int side, int y, int ww, int wh, int gap, Rng& rng, uint8_t frame, float lit = .12f) {
  const int len = side < 2 ? r.w() : r.d();
  const int n = (len - 4 + gap) / (ww + gap);
  if (n < 1) return;
  const int start = (len - (n * ww + (n - 1) * gap)) / 2;
  for (int i = 0; i < n; i++) window(v, r, side, start + i * (ww + gap), y, ww, wh, rng.chance(lit) ? GlassLit : Glass, frame);
}
void door(Volume& v, Rect r, int x, bool open) {
  v.box(x - 1, 1, r.z0, x + 4, 10, r.z0, Trim);
  v.box(x, 1, r.z0, x + 3, 9, r.z0, open ? Air : Door);
}
// Inside walls, so that a broken building shows rooms.
void rooms(Volume& v, Rect r, int y0, int y1, Rng& rng, uint8_t m) {
  const int split = r.x0 + r.w() / 2 + rng.range(-3, 3);
  v.box(split, y0, r.z0 + 1, split, y1, r.z1 - 1, m);
  const int across = r.z0 + r.d() / 2 + rng.range(-3, 3);
  v.box(r.x0 + 1, y0, across, r.x1 - 1, y1, across, m);
  for (int dx : {r.x0 + r.w() / 4, r.x0 + r.w() * 3 / 4}) v.box(dx, y0, across, dx + 3, std::min(y0 + 8, y1), across, Air);
  for (int dz : {r.z0 + r.d() / 4, r.z0 + r.d() * 3 / 4}) v.box(split, y0, dz, split, std::min(y0 + 8, y1), dz + 3, Air);
  // A little furniture.
  for (int i = 0; i < 4; i++) {
    int x = rng.range(r.x0 + 2, r.x1 - 6), z = rng.range(r.z0 + 2, r.z1 - 5);
    const int sx = rng.range(2, 4), sy = rng.range(1, 3), sz = rng.range(1, 3);
    v.box(x, y0, z, x + sx, y0 + sy, z + sz, rng.chance(.5f) ? WoodDark : rng.chance(.5f) ? AwningBlue : WoodLight);
  }
}
void roofClutter(Volume& v, Rect r, int y, Rng& rng) {
  const int n = 1 + r.w() * r.d() / 900;
  for (int i = 0; i < n; i++) {
    int x = rng.range(r.x0 + 3, r.x1 - 9), z = rng.range(r.z0 + 3, r.z1 - 9);
    switch (rng.range(0, 3)) {
      case 0: v.box(x, y, z, x + 5, y + 3, z + 4, Metal); v.box(x + 1, y + 4, z + 1, x + 4, y + 4, z + 3, MetalDark); break;
      case 1: v.box(x, y, z, x + 1, y + 2, z + 1, MetalDark); v.box(x, y + 3, z, x + 2, y + 3, z + 2, Metal); break;
      case 2:  // water tank
        v.box(x, y, z, x, y + 3, z, MetalDark); v.box(x + 4, y, z, x + 4, y + 3, z, MetalDark); v.box(x, y, z + 4, x, y + 3, z + 4, MetalDark); v.box(x + 4, y, z + 4, x + 4, y + 3, z + 4, MetalDark);
        v.box(x, y + 4, z, x + 4, y + 9, z + 4, WoodDark); v.box(x + 1, y + 10, z + 1, x + 3, y + 10, z + 3, MetalDark); break;
      default: v.box(x, y, z, x + 7, y + 8, z + 6, StuccoWhite); v.box(x + 2, y, z, x + 4, y + 6, z, Door); v.box(x - 1, y + 9, z - 1, x + 8, y + 9, z + 7, ConcreteDark); break;
    }
  }
}
void flatRoof(Volume& v, Rect r, int y, uint8_t wall, uint8_t cap, Rng& rng) {
  v.box(r.x0, y, r.z0, r.x1, y, r.z1, RoofGravel);
  walls(v, r, y + 1, y + 3, wall);
  walls(v, r, y + 4, y + 4, cap);
  roofClutter(v, r, y + 1, rng);
}
}  // namespace

Volume makeHouse(Rng& rng, int w, int d) {
  const int storeys = rng.chance(.55f) ? 2 : 1;
  const int porch = 8, eave = 2;
  const int bodyH = storeys * kStorey;
  const int span = w / 2 + eave;
  const int rise = span * 2 / 3 + 2;
  Volume v(w + 2 * eave, bodyH + rise + 6, d + porch + eave);
  Rect r{eave, porch, eave + w - 1, porch + d - 1};
  const uint8_t wall = pick(rng, {SidingWhite, SidingWhite, SidingGreen, SidingGrey, BrickBrown, BrickRed, StuccoCream, StuccoYellow});
  const uint8_t roof = pick(rng, {RoofTile, Shingle, Shingle, ShingleRed});
  const uint8_t trim = Trim;

  v.box(r.x0, 0, r.z0, r.x1, 0, r.z1, Concrete);
  for (int s = 0; s < storeys; s++) {
    const int y = s * kStorey;
    walls(v, r, y + 1, y + kStorey - 1, wall);
    v.box(r.x0, y + kStorey, r.z0, r.x1, y + kStorey, r.z1, Floor);
    rooms(v, r, y + 1, y + kStorey - 1, rng, Plaster);
    for (int side = 0; side < 4; side++) windowRow(v, r, side, y + 4, 5, 5, 7, rng, trim);
  }
  for (int y = 1; y <= bodyH; y++) for (int x : {r.x0, r.x1}) for (int z : {r.z0, r.z1}) v.set(x, y, z, trim);
  door(v, r, r.x0 + w / 2 - 2, false);

  // Gable roof: the ridge runs front to back.
  for (int i = 0; i <= span; i++) {
    const int y = bodyH + i * 2 / 3;
    const int xl = r.x0 - eave + i, xr = r.x1 + eave - i;
    if (xl > xr) break;
    for (int z = r.z0 - eave; z <= r.z1 + eave; z++) { v.set(xl, y, z, roof); v.set(xr, y, z, roof); v.set(xl, y + 1, z, roof); v.set(xr, y + 1, z, roof); }
    v.box(xl + 1, y, r.z0, xr - 1, y, r.z0, wall);
    v.box(xl + 1, y, r.z1, xr - 1, y, r.z1, wall);
  }
  const int cx = r.x0 + 4, cz = r.z0 + d / 2;  // chimney
  v.box(cx, bodyH, cz, cx + 3, bodyH + 12, cz + 3, BrickRed);
  v.box(cx + 1, bodyH + 10, cz + 1, cx + 2, bodyH + 12, cz + 2, Char);

  // Porch.
  const int px0 = r.x0 + w / 2 - 9, px1 = r.x0 + w / 2 + 8;
  v.box(px0, 0, 1, px1, 0, porch - 1, WoodLight);
  for (int x : {px0, px1}) for (int z : {1}) v.box(x, 1, z, x, 9, z, trim);
  v.box(px0 - 1, 10, 0, px1 + 1, 10, porch - 1, roof);
  v.box(px0, 2, 1, px0 + 5, 3, 1, trim);
  v.box(px1 - 5, 2, 1, px1, 3, 1, trim);
  return v;
}

Volume makeShop(Rng& rng, int w, int d) {
  const int storeys = rng.range(1, 2);
  const int front = 5, h1 = 14, H = h1 + (storeys - 1) * kStorey;
  Volume v(w, H + 22, d + front);
  Rect r{0, front, w - 1, front + d - 1};
  const uint8_t wall = pick(rng, {BrickRed, BrickTan, StuccoCream, StuccoYellow, StuccoBlue, StuccoPink, StuccoWhite});
  v.box(r.x0, 0, r.z0, r.x1, 0, r.z1, Concrete);
  walls(v, r, 1, H, wall);
  rooms(v, {r.x0, r.z0 + d / 2, r.x1, r.z1}, 1, h1 - 1, rng, Plaster);
  // Shop front.
  v.box(r.x0 + 2, 3, r.z0, r.x1 - 2, 9, r.z0, Glass);
  for (int x = r.x0 + 2; x <= r.x1 - 2; x += 8) v.box(x, 1, r.z0, x, 10, r.z0, Trim);
  door(v, r, r.x0 + w / 2 - 2, true);
  const uint8_t aw = rng.chance(.5f) ? Awning : AwningBlue;
  for (int i = 0; i < front; i++)
    for (int x = r.x0 + 1; x <= r.x1 - 1; x++) v.set(x, 11 - (front - i) / 3, i, x / 3 % 2 ? aw : uint8_t(White));
  v.box(r.x0 + 1, 10, front - 2, r.x1 - 1, 10, front - 2, aw);  // joins the two steps, or the lower one would hang in the air
  v.box(r.x0 + 4, 12, r.z0 - 1, r.x1 - 4, 14, r.z0 - 1, aw);
  for (int s = 1; s < storeys; s++) {
    const int y = h1 + (s - 1) * kStorey;
    v.box(r.x0 + 1, y, r.z0 + 1, r.x1 - 1, y, r.z1 - 1, Floor);
    rooms(v, r, y + 1, y + kStorey - 1, rng, Plaster);
    for (int side = 0; side < 4; side++) windowRow(v, r, side, y + 4, 5, 6, 6, rng, Trim);
  }
  windowRow(v, r, 1, 4, 4, 5, 9, rng, Trim);
  flatRoof(v, r, H + 1, wall, Trim, rng);
  return v;
}

Volume makeApartment(Rng& rng, int w, int d) {
  const int storeys = rng.range(4, 6), bal = 5, H = storeys * kStorey;
  Volume v(w, H + 18, d + 2 * bal);
  Rect r{0, bal, w - 1, bal + d - 1};
  const uint8_t wall = pick(rng, {StuccoCream, StuccoWhite, BrickTan, Concrete, BrickRed, StuccoYellow});
  v.box(r.x0, 0, r.z0, r.x1, 0, r.z1, Concrete);
  for (int s = 0; s < storeys; s++) {
    const int y = s * kStorey;
    walls(v, r, y + 1, y + kStorey - 1, wall);
    walls(v, r, y + kStorey, y + kStorey, s + 1 == storeys ? wall : uint8_t(ConcreteDark));
    v.box(r.x0 + 1, y + kStorey, r.z0 + 1, r.x1 - 1, y + kStorey, r.z1 - 1, Floor);
    for (int x = r.x0 + w / 4; x < r.x1 - 4; x += w / 4) v.box(x, y + 1, r.z0 + 1, x, y + kStorey - 1, r.z1 - 1, Plaster);
    v.box(r.x0 + 1, y + 1, r.z0 + d / 2 - 3, r.x1 - 1, y + kStorey - 1, r.z0 + d / 2 - 3, Plaster);
    v.box(r.x0 + 1, y + 1, r.z0 + d / 2 + 3, r.x1 - 1, y + kStorey - 1, r.z0 + d / 2 + 3, Plaster);
    for (int side = 0; side < 4; side++) windowRow(v, r, side, y + 4, 4, 5, 6, rng, side < 2 ? Trim : Air, .18f);
    if (s > 0)
      for (int x = r.x0 + 5; x + 10 < r.x1; x += 20)
        for (int f = 0; f < 2; f++) {  // balconies
          const int z0 = f ? r.z1 + 1 : 1, z1 = f ? r.z1 + bal - 1 : r.z0 - 1, rail = f ? z1 : z0;
          v.box(x, y, z0, x + 9, y, z1, ConcreteDark);
          v.box(x, y + 1, rail, x + 9, y + 3, rail, MetalDark);
          v.box(x, y + 1, z0, x, y + 3, z1, MetalDark);
          v.box(x + 9, y + 1, z0, x + 9, y + 3, z1, MetalDark);
          v.box(x + 3, y + 1, f ? r.z1 : r.z0, x + 6, y + 9, f ? r.z1 : r.z0, Glass);
        }
  }
  door(v, r, r.x0 + w / 2 - 2, true);
  v.box(r.x0 + w / 2 - 5, 11, 0, r.x0 + w / 2 + 5, 11, r.z0 - 1, ConcreteDark);
  flatRoof(v, r, H + 1, wall, ConcreteDark, rng);
  return v;
}

Volume makeOffice(Rng& rng, int w, int d) {
  const int storeys = rng.range(8, 12), H = storeys * kStorey;
  Volume v(w, H + 22, d);
  Rect r{0, 0, w - 1, d - 1};
  const uint8_t frame = pick(rng, {Concrete, MetalDark, StuccoWhite, BrickBrown});
  for (int s = 0; s < storeys; s++) {
    const int y = s * kStorey;
    v.box(r.x0, y, r.z0, r.x1, y, r.z1, s ? uint8_t(ConcreteDark) : uint8_t(Concrete));
    walls(v, r, y + 1, y + 3, frame);
    walls(v, r, y + 4, y + kStorey - 1, Glass);
    for (int x = 0; x < w; x += 8) for (int z : {r.z0, r.z1}) v.box(x, y, z, x + 1, y + kStorey - 1, z, frame);
    for (int z = 0; z < d; z += 8) for (int x : {r.x0, r.x1}) v.box(x, y, z, x, y + kStorey - 1, z + 1, frame);
    for (int x : {r.x0, r.x1 - 1}) for (int z : {r.z0, r.z1 - 1}) v.box(x, y, z, x + 1, y + kStorey - 1, z + 1, frame);
    v.box(w / 2 - 6, y + 1, d / 2 - 6, w / 2 + 6, y + kStorey - 1, d / 2 + 6, Concrete);  // lift core
    v.box(w / 2 - 5, y + 1, d / 2 - 5, w / 2 + 5, y + kStorey - 1, d / 2 + 5, Air);
    for (int x = 10; x < w - 6; x += 14) for (int z = 8; z < d - 4; z += 12) {
      v.box(x, y + 1, z, x, y + kStorey - 1, z, Steel);
      if (rng.chance(.6f)) v.box(x + 2, y + 1, z, x + 6, y + 3, z + 2, rng.chance(.5f) ? WoodLight : White);
    }
    for (int k = 0; k < 6; k++) {  // lit offices
      int x = rng.range(0, w / 8 - 1) * 8 + 2;
      v.box(x, y + 4, rng.chance(.5f) ? r.z0 : r.z1, x + 5, y + kStorey - 1, 0, GlassLit);
    }
  }
  door(v, r, w / 2 - 2, true);
  flatRoof(v, r, H, frame, ConcreteDark, rng);
  return v;
}

Volume makeBank(Rng& rng, int w, int d) {
  const int steps = 10, H = 30;
  Volume v(w, H + 22, d + steps);
  Rect r{2, steps, w - 3, steps + d - 1};
  for (int i = 0; i < 3; i++) v.box(0, i, i * 2, w - 1, i, steps + d - 1 - (i ? 0 : 0), Concrete);
  walls(v, r, 3, H, StuccoCream);
  v.box(r.x0, 2, r.z0, r.x1, 2, r.z1, Trim);
  for (int side = 1; side < 4; side++) windowRow(v, r, side, 9, 5, 12, 8, rng, Trim, 0);
  windowRow(v, r, 0, 9, 4, 12, 9, rng, Trim, .5f);
  v.box(w / 2 - 4, 3, r.z0, w / 2 + 3, 13, r.z0, Gold);
  v.box(w / 2 - 3, 3, r.z0, w / 2 + 2, 12, r.z0, Air);
  for (int x = 4; x < w - 4; x += 9) {  // columns
    v.box(x, 2, 6, x + 2, H - 1, 8, Trim);
    v.box(x - 1, H - 2, 5, x + 3, H - 1, 9, Trim);
  }
  v.box(0, H, 4, w - 1, H + 3, r.z1, Trim);
  for (int i = 0; i < w / 2; i++) { int y = H + 4 + i / 4; v.box(i, y, 5, w - 1 - i, y, 7, Trim); }
  // Dome.
  const Vec3 c{float(w) / 2, float(H + 3), float(steps) + float(d) / 2};
  for (int y = H + 3; y < v.ny; y++) for (int z = 0; z < v.nz; z++) for (int x = 0; x < w; x++) {
    Vec3 q{float(x) + .5f - c.x, float(y) - c.y, float(z) + .5f - c.z};
    float l = length(q);
    if (l < 15 && l > 13.4f) v.set(x, y, z, Gold);
  }
  // Vault.
  v.box(w / 2 - 8, 3, r.z1 - 14, w / 2 + 8, 14, r.z1 - 1, Steel);
  v.box(w / 2 - 7, 3, r.z1 - 13, w / 2 + 7, 13, r.z1 - 2, Air);
  for (int i = 0; i < 8; i++) { int x = rng.range(w / 2 - 6, w / 2 + 4), z = rng.range(r.z1 - 12, r.z1 - 4); v.box(x, 3, z, x + 2, 3 + rng.range(0, 2), z + 1, Gold); }
  return v;
}

Volume makeWarehouse(Rng& rng, int w, int d) {
  const int H = 22;
  Volume v(w, H + 12, d);
  Rect r{0, 0, w - 1, d - 1};
  const uint8_t wall = pick(rng, {BrickRed, Metal, BrickBrown, Concrete});
  v.box(0, 0, 0, w - 1, 0, d - 1, Concrete);
  walls(v, r, 1, H, wall);
  for (int z = 0; z < d; z++) {  // saw-tooth roof
    const int k = z % 16, y = H + 1 + k / 2;
    v.box(0, y, z, w - 1, y, z, k == 15 ? uint8_t(Glass) : uint8_t(RoofGravel));
    for (int x : {0, w - 1}) v.box(x, H + 1, z, x, y, z, wall);
    if (k == 15) v.box(0, H + 1, z, w - 1, y, z, Glass);
  }
  for (int z = 8; z < d - 4; z += 16) for (int x = w / 4; x < w - 2; x += w / 4) v.box(x, 1, z, x, H, z, Steel);
  for (int i = 0; i < 9; i++) { int x = rng.range(4, w - 12), z = rng.range(10, d - 10), s = rng.range(4, 7); const int top = rng.range(4, 9); v.box(x, 1, z, x + s, top, z + s, rng.chance(.6f) ? WoodLight : Metal); }
  v.box(w / 2 - 9, 1, 0, w / 2 + 8, 14, 0, Air);
  for (int side = 1; side < 4; side++) windowRow(v, r, side, 13, 6, 4, 8, rng, MetalDark, .1f);
  return v;
}

}  // namespace neo
