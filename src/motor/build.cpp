#include "motor/build.h"
#include <algorithm>
#include <cmath>
#include "voxel/materials.h"

namespace neo {
using namespace mat;
namespace {
int whole(float v) { return std::max(1, int(std::lround(v))); }

// A slab with clipped corners seen from above, ends included.
void plate(Volume& v, int x0, int x1, int y0, int y1, int z0, int z1, int bevel, uint8_t m) {
  for (int z = z0; z <= z1; z++) {
    const int in = std::max(0, bevel - std::min(z - z0, z1 - z));
    if (x0 + in <= x1 - in) v.box(x0 + in, y0, z, x1 - in, y1, z, m);
  }
}
void wheel(Volume& v, int x0, int x1, int cz, int r, bool left) {
  for (int z = cz - r - 1; z <= cz + r; z++) for (int y = 0; y <= 2 * r; y++) {
    const float d = std::hypot(float(z - cz) + .5f, float(y - r) + .5f);
    if (d > float(r) + 1) continue;
    v.box(x0, y, z, x1, y, z, d <= float(r) ? Tire : Air);
    if (d <= float(r) * .55f) v.set(left ? x0 : x1, y, z, d < 1.6f ? Chrome : Steel);
  }
}
void barrel(Volume& v, int gun, int x, int y, int z0, int z1, uint8_t glow) {
  const int z2 = z0 + (z1 - z0) / 2;
  switch (gun) {
    case 1: v.box(x, y, z0, x, y, z2 + 4, MetalDark); v.box(x + 2, y, z0, x + 2, y, z2 + 4, MetalDark); break;
    case 2: v.box(x, y, z0, x + 1, y + 1, z1, MetalDark); v.box(x, y, z1 - 2, x + 1, y + 1, z1, Steel); break;
    case 3: v.box(x - 1, y - 1, z0, x + 2, y + 2, z1, Steel); v.box(x - 2, y - 2, z1 - 2, x + 3, y + 3, z1, MetalDark); v.box(x, y, z1, x + 1, y + 1, z1, Black); break;
    case 4: v.box(x - 3, y - 2, z0, x + 4, y + 3, z2, TintB); for (int a : {x - 2, x + 1}) for (int b : {y - 1, y + 2}) v.box(a, b, z2, a + 1, b, z2, RedGlow); break;
    case 5: v.box(x, y, z0, x + 1, y + 1, z2 + 3, Steel); v.box(x - 1, y - 1, z2 + 3, x + 2, y + 2, z2 + 5, MetalDark); v.box(x, y, z2 + 5, x + 1, y + 1, z2 + 5, LampGlow); v.box(x - 2, y - 2, z0, x - 1, y - 1, z2, Red); break;
    case 6: v.box(x, y, z0, x + 1, y + 1, z1 - 1, White); for (int z = z0 + 2; z < z1 - 1; z += 4) v.box(x - 1, y - 1, z, x + 2, y + 2, z, RedGlow); v.box(x, y, z1, x + 1, y + 1, z1, RedGlow); break;
    case 7: v.box(x - 1, y - 1, z0, x + 2, y + 2, z2, MetalDark); v.ellipsoid({float(x) + 1, float(y) + 1, float(z2) + 3}, {3, 3, 3}, CyanGlow); break;
    case 8: for (int s : {x - 2, x + 3}) { v.box(s, y, z0, s, y + 1, z2 + 5, Steel); v.box(s, y, z2 + 5, s, y + 1, z2 + 6, CyanGlow); } v.box(x, y, z0, x + 1, y + 1, z2, MetalDark); break;
    case 9: v.box(x - 1, y - 1, z0, x + 2, y + 2, z2, White); v.box(x, y, z2, x + 1, y + 1, z2 + 5, CyanGlow); break;
    case 10: v.box(x, y, z0, x + 1, y + 1, z2, MetalDark); v.ellipsoid({float(x) + 1, float(y) + 1, float(z2) + 2}, {4, 4, 2}, Steel); v.box(x, y, z2 + 3, x + 1, y + 1, z2 + 3, glow); break;
    default: break;
  }
}
// The second weapon: a pair of boxes on the sides of whatever carries it.
void pods(Volume& v, int mount, int x0, int x1, int y, int z0, int z1) {
  if (!mount) return;
  const uint8_t tip = mount == 1 ? RedGlow : mount == 2 ? CyanGlow : mount == 3 ? White : LampGlow;
  for (int x : {x0, x1 - 2}) {
    v.box(x, y, z0, x + 2, y + 3, z1, mount == 1 ? MetalDark : Steel);
    for (int a : {x, x + 2}) for (int b : {y, y + 2}) v.set(a, b + 1, z1 + 1, tip);
  }
}
int filled(const Volume& v) { return int(std::count_if(v.v.begin(), v.v.end(), [](uint8_t m) { return m != Air; })); }

void addPart(MachineModel& out, Slot s, Volume v, Vec3 origin) { out.parts.push_back({s, std::move(v), origin}); }

// ------------------------------------------------------------------ everything on wheels, tracks and air
void vehicle(const Machine& m, MachineModel& out) {
  const Chassis c = m.chassis;
  const uint8_t glow = m.glow == 1 ? RedGlow : m.glow == 2 ? CyanGlow : LampGlow;
  constexpr int L = 64;
  out.voxel = m.size / float(L);
  const int W = std::min(c == Chassis::Bike ? whole(14 * m.wide) : whole(28 * m.wide), 44) & ~1;
  const int mid = W / 2, R = W - 1;
  const auto has = [&](int e) { return (m.extras >> e & 1u) != 0; };
  const uint8_t side = m.armor >= 2 ? uint8_t(MetalDark) : uint8_t(CanopyGlass);
  Volume v(W, 64, L + 12);
  int deck = 12, roof = 20;       // the top of the body and of the cab
  int turretZ = 28;

  if (c == Chassis::Bike) {
    const int r = m.body == 2 ? 9 : 11, frontZ = m.body == 1 ? L - r - 1 : L - r - 6, x0 = mid - 2, x1 = mid + 1;
    wheel(v, x0, x1, r + 1, r, true); wheel(v, x0, x1, frontZ, m.body == 1 ? r - 2 : r, true);
    v.box(x0, r - 2, r + 6, x1, r + 4, frontZ - 10, MetalDark);
    plate(v, x0 - 2, x1 + 2, r + 4, r + whole(8 * m.tall), 24, frontZ - 8, 3, TintA);
    v.box(x0, r + 5, 10, x1, r + 6, 24, Black);
    plate(v, x0 - 1, x1 + 1, r * 2, r * 2 + 2, 4, 20, 2, TintA);
    for (int y = r; y < r * 2 + 8; y++) { const int z = frontZ - (y - r) * 2 / 5; for (int x : {x0 - 1, x1 + 1}) v.box(x, y, z - 1, x, y, z, Chrome); }
    const int bar = r * 2 + (m.body == 1 ? 10 : 6), bz = frontZ - (bar - r) * 2 / 5;
    v.box(0, bar, bz - 1, R, bar, bz, MetalDark);
    v.box(x0, bar - 4, bz + 1, x1, bar - 2, bz + 3, glow);
    if (m.body == 2) plate(v, x0 - 2, x1 + 2, r + 2, r * 2 + 4, frontZ - 14, frontZ - 6, 3, TintA);
    v.box(0, r - 1, 2, 1, r, 22, Chrome);
    if (has(0)) v.box(mid - 1, r + whole(8 * m.tall) + 1, 24, mid, r + whole(8 * m.tall) + 1, frontZ - 8, TintB);
    deck = r * 2; roof = r + whole(8 * m.tall);
    out.seat = {0, float(r + 6), float(16 - L / 2)};
    if (m.gun) barrel(v, m.gun, x0 - 3, r + 6, 24, frontZ + 4, glow);
    pods(v, m.mount, 0, R, r * 2 - 4, 4, 14);
  } else if (c == Chassis::Tracks) {
    const int tw = std::max(5, W / 5), th = 11;
    for (int x0 : {0, W - tw}) {
      for (int z = 1; z < L - 1; z++) { const int rise = std::max(0, 8 - std::min(z, L - 1 - z)) * 2 / 3; v.box(x0, rise, z, x0 + tw - 1, th, z, z % 4 ? Tire : MetalDark); }
      for (int z = 10; z <= L - 10; z += 11) for (int i = -4; i <= 4; i++) for (int j = -4; j <= 4; j++) if (i * i + j * j <= 18) v.set(x0 ? R : 0, 5 + i, z + j, i * i + j * j < 5 ? Steel : TintA);
      v.box(x0, th + 1, 4, x0 + tw - 1, th + 2, L - 5, m.armor ? TintB : TintA);
    }
    deck = th + whole(6 * m.tall) + 2;
    plate(v, tw - 1, W - tw, 5, th + 2, 3, L - 4, 4, TintA);
    for (int y = th + 3; y <= deck; y++) {
      const int k = y - th - 3;
      plate(v, tw - 2 + (m.body == 2 ? k : k / 3), W - tw + 1 - (m.body == 2 ? k : k / 3), y, y, 4 + (m.body == 0 ? k : k / 2), L - 5 - (m.body == 1 ? 0 : k * 2), m.body == 1 ? 2 : 5, TintA);
    }
    for (int x : {tw, W - tw - 3}) v.box(x, deck - 4, L - 6, x + 2, deck - 3, L - 4, glow);
    for (int z = 6; z < 20; z += 3) v.box(tw + 1, deck, z, W - tw - 2, deck, z, MetalDark);
    roof = deck; turretZ = L / 2 - 2;
  } else if (c == Chassis::Copter) {
    const float hh = (m.body == 2 ? 10.f : 8.f) * m.tall, hw = float(W) * (m.body == 1 ? .3f : .42f);
    const int cy = 6 + whole(hh), tail = cy + 1;
    v.ellipsoid({float(mid), float(cy), float(L - 20)}, {hw, hh, 20}, TintA);
    if (m.body == 2) plate(v, mid - whole(hw), mid + whole(hw) - 1, cy - whole(hh) + 1, cy + whole(hh) - 1, 18, L - 24, 2, TintA);
    for (int z = L - 14; z < L; z++) for (int y = cy; y <= cy + whole(hh); y++) for (int x = 0; x < W; x++) if (v.get(x, y, z)) v.set(x, y, z, side);
    for (int z = 2; z < L - 30; z++) { const int w = 1 + z / 14; v.box(mid - w, tail - 1 - z / 20, z, mid + w - 1, tail + 2, z, z % 24 < 4 ? TintB : TintA); }
    v.box(mid - 1, tail, 0, mid, tail + 12, 6, TintB);
    v.box(mid - 9, tail, 8, mid + 8, tail + 1, 13, TintA);
    for (int x : {mid - whole(hw), mid + whole(hw) - 2}) { v.box(x, 0, L - 36, x + 1, 1, L - 6, Steel); for (int z : {L - 30, L - 12}) v.box(x, 1, z, x + 1, cy - whole(hh) + 3, z + 1, MetalDark); }
    v.box(mid - 2, cy + whole(hh) - 1, L - 24, mid + 1, cy + whole(hh) + 4, L - 20, Steel);
    v.box(mid - 1, cy - 1, L - 1, mid, cy, L - 1, glow);
    deck = cy; roof = cy + whole(hh) + 5;
    if (m.gun) barrel(v, m.gun, mid - 1, std::max(3, cy - whole(hh) - 1), L - 16, L + 6, glow);
    v.box(0, cy - 3, L - 26, R, cy - 2, L - 20, TintA);
    pods(v, m.mount, 0, R, cy - 7, L - 30, L - 18);
    Volume rotor(76, 1, 76);
    rotor.box(0, 0, 37, 75, 0, 38, MetalDark); rotor.box(37, 0, 0, 38, 0, 75, MetalDark);
    for (int i : {0, 73}) { rotor.box(i, 0, 37, i + 2, 0, 38, Yellow); rotor.box(37, 0, i, 38, 0, i + 2, Yellow); }
    rotor.box(35, 0, 35, 40, 0, 40, Steel);
    addPart(out, Slot::Rotor, std::move(rotor), {38, 0, 38});
    out.joint[int(Slot::Rotor)] = {0, float(roof), float(L - 22 - L / 2)};
    Volume t(1, 15, 15);
    t.box(0, 7, 0, 0, 7, 14, MetalDark); t.box(0, 0, 7, 0, 14, 7, MetalDark);
    addPart(out, Slot::TailRotor, std::move(t), {.5f, 7.5f, 7.5f});
    out.joint[int(Slot::TailRotor)] = {-1.5f, float(tail + 5), float(3 - L / 2)};
  } else if (c == Chassis::Jet) {
    const int cy = 10, fw = std::max(3, whole((m.body == 2 ? 7.f : 5.f) * m.tall));
    for (int z = 0; z < L; z++) {
      const float k = z > L - 22 ? float(L - z) / 22 : 1.f;
      const float rr = std::max(1.f, float(fw) * k);
      v.box(mid - whole(rr), cy - whole(rr * .7f), z, mid + whole(rr) - 1, cy + whole(rr * .7f), z, TintA);
    }
    for (int z = 8; z < 42; z++) {
      int span = m.body == 1 ? (42 - z) * (mid) / 34 : m.body == 2 ? (z > 16 && z < 34 ? mid : 0) : (z < 30 ? (30 - z) * mid / 18 : 0);
      span = std::min(span, mid);
      if (span > 0) v.box(mid - span, cy - 1, z, mid + span - 1, cy, z, z % 12 < 3 ? TintB : TintA);
    }
    for (int z = 0; z < 14; z++) for (int x : {mid - fw, mid + fw - 1}) v.box(x, cy, z, x, cy + 13 - z * 2 / 3, z, TintB);
    v.ellipsoid({float(mid), float(cy) + float(fw) * .7f, float(L - 24)}, {float(fw) * .7f, 4, 9}, side);
    for (int x : {mid - fw + 1, mid + fw - 4}) v.box(x, cy - 2, 0, x + 2, cy + 1, 1, glow);
    for (int z : {L - 16, 20}) { v.box(mid - 1, 1, z, mid, cy - 3, z + 1, MetalDark); v.box(mid - 2, 0, z - 1, mid + 1, 1, z + 2, Tire); }
    deck = cy; roof = cy + fw + 4;
    if (m.gun) barrel(v, m.gun, mid - 1, cy - whole(float(fw) * .7f) - 2, L - 24, L + 4, glow);
    pods(v, m.mount, 2, R - 2, cy - 6, 16, 28);
  } else {
    // Road machines and skimmers share their bodies; only what is underneath differs.
    const bool hover = c == Chassis::Skimmer;
    const int r = m.body == 2 || m.body == 3 ? 7 : 6, floor = hover ? 4 : 4, hb = whole((m.body == 0 || m.body == 5 ? 7.f : 9.f) * m.tall);
    const int cab = whole((m.body == 2 || m.body == 3 ? 12.f : 9.f) * m.tall);
    deck = floor + hb; roof = deck + cab;
    plate(v, 2, R - 2, floor, floor + 2, 0, L - 1, 4, Black);
    plate(v, 1, R - 1, floor + 3, deck, 0, L - 1, m.body == 4 ? 8 : 5, TintA);
    auto glass = [&](int z0, int z1, int rake) {     // a cab with windows all round and a painted roof
      for (int i = 0; i < cab; i++) {
        const int a = z0 + i * rake / (2 * cab), b = z1 - i * rake / cab, in = 2 + i * 2 / cab;
        plate(v, in, W - 1 - in, deck + 1 + i, deck + 1 + i, a, b, 2, i == cab - 1 ? uint8_t(TintA) : side);
        if (i < cab - 1) for (int x : {in, W - 1 - in}) for (int z : {a, a + 1, (a + b) / 2, b - 1, b}) v.set(x, deck + 1 + i, z, TintA);
      }
      turretZ = (z0 + z1) / 2 - rake / 4;
    };
    switch (m.body) {
      case 0: glass(16, 40, 12); break;
      case 1: glass(13, 45, 9); break;
      case 2: glass(L - 22, L - 8, 6); plate(v, 2, R - 2, deck + 1, roof + whole(5 * m.tall), 1, L - 25, 2, TintA);
        for (int x : {2, R - 2}) v.box(x, deck + cab / 2, 2, x, deck + cab / 2 + 2, L - 26, TintB);
        turretZ = 18; roof += whole(5 * m.tall); break;
      case 3: glass(L - 24, L - 10, 5); for (int x : {1, R - 2}) { v.box(x, deck + 1, 1, x + 1, deck + 4, L - 27, TintB); for (int z = 1; z < L - 27; z += 9) v.box(x, deck + 5, z, x + 1, deck + 6, z, Steel); }
        turretZ = 16; break;
      case 4: for (int i = 0; i < cab; i++) plate(v, 1 + i, R - 1 - i, deck + 1 + i, deck + 1 + i, 2 + i, L - 10 - i * 3, 4, TintA);
        v.box(cab / 2 + 2, deck + cab - 3, L - 10 - (cab - 3) * 3, R - cab / 2 - 2, deck + cab - 2, L - 8 - (cab - 3) * 3, side); turretZ = 24; break;
      default:      // open: seats, a screen and a roll bar
        for (int y = deck - 2; y <= deck; y++) plate(v, 4, R - 4, y, y, 14, 38, 1, Air);
        for (int x : {5, mid + 2}) { v.box(x, deck - 2, 18, x + 5, deck - 2, 24, Black); v.box(x, deck - 1, 16, x + 5, deck + 4, 18, Black); }
        v.box(4, deck + 1, 40, R - 4, deck + 4, 40, side);
        for (int x : {3, R - 3}) v.box(x, deck + 1, 13, x, roof - 1, 13, Steel);
        v.box(3, roof - 1, 13, R - 3, roof - 1, 13, Steel);
        turretZ = 8; break;
    }
    out.seat = {mid > 6 ? float(mid) * .35f : 0, float(deck - 2), float(20 - L / 2)};
    // Nose and tail.
    v.box(3, floor + 3, L - 1, R - 3, floor + 4, L - 1, Steel);
    v.box(mid - 5, floor + 5, L - 1, mid + 4, deck - 2, L - 1, Black);
    for (int x : {3, R - 7}) { v.box(x, deck - 3, L - 2, x + 4, deck - 2, L - 1, glow); v.box(x, deck - 3, 0, x + 4, deck - 2, 1, Red); }
    if (m.armor >= 1) for (int x : {0, R}) v.box(x, floor + 3, 14, x, deck - 2, L - 15, TintB);
    if (m.armor >= 3) for (int x : {0, R}) for (int z = 4; z < L - 4; z += 8) v.box(x, floor + 2, z, x, deck, z + 1, Steel);
    if (hover) {
      for (int x : {0, R - 5}) for (int z : {2, L - 20}) { plate(v, x, x + 5, 0, floor + 2, z, z + 17, 2, MetalDark); v.box(x + 1, 0, z + 2, x + 4, 0, z + 15, glow); }
      v.box(mid - 3, floor + 4, 0, mid + 2, floor + 6, 0, glow);
    } else {
      std::vector<int> at{r + 5, L - r - 6};
      if (m.axles == 3) at.insert(at.begin() + 1, r + 7 + 2 * r);
      if (m.axles == 4) { at.insert(at.begin() + 1, r + 7 + 2 * r); at.insert(at.end() - 1, L - r - 8 - 2 * r); }
      for (int z : at) { wheel(v, 0, 4, z, r, true); wheel(v, R - 4, R, z, r, false); }
    }
    if (has(0)) for (int x : {mid - 4, mid + 1}) { for (int z = 0; z < L; z++) for (int y = v.ny - 1; y >= 0; y--) if (const uint8_t t = v.get(x, y, z)) { if (t == TintA) for (int k = 0; k < 3; k++) v.set(x + k, y, z, TintB); break; } }
  }

  // Extras that suit anything.
  const int back = c == Chassis::Copter || c == Chassis::Jet ? L - 30 : 3;
  if (has(1)) { for (int x : {mid - 8, mid + 7}) v.box(std::max(0, x), deck, back, std::max(0, x), deck + 4, back + 1, MetalDark); v.box(std::max(0, mid - 11), deck + 5, back - 1, std::min(R, mid + 10), deck + 5, back + 3, TintB); }
  if (has(2)) { v.box(std::max(0, mid - 6), roof + 1, turretZ + 6, mid - 1, roof + 2, turretZ + 8, RedGlow); v.box(mid, roof + 1, turretZ + 6, std::min(R, mid + 5), roof + 2, turretZ + 8, CyanGlow); }
  if (has(3)) for (int x : {1, R - 2}) { v.box(x, deck - 4, back + 7, x + 1, roof + 4, back + 9, Chrome); v.box(x, roof + 4, back + 7, x + 1, roof + 4, back + 9, Black); }
  if (has(4)) { v.box(std::max(0, mid - 7), deck, back + 2, std::max(0, mid - 7), roof + 12, back + 2, Steel); v.set(std::max(0, mid - 7), roof + 13, back + 2, RedGlow); }
  if (has(5)) for (int z = 6; z < L; z += 7) for (int x : {0, R}) v.box(x, deck - 2, z, x, deck - 1, z + 1, Chrome);
  if (m.gadget == 1) { for (int y = 3; y <= deck - 3; y++) plate(v, 1, R - 1, y, y, L, L + 1 + (deck - 3 - y) / 3, 2, Steel); }
  else if (m.gadget == 2) for (int x : {3, R - 6}) v.box(x, deck + 1, back, x + 3, deck + 4, back + 3, MetalDark);
  else if (m.gadget == 3) { for (int z : {back + 10, back + 14}) v.box(mid - 4, deck + 1, z, mid + 3, deck + 3, z + 1, Gold); v.box(mid - 2, deck + 4, back + 10, mid + 1, deck + 4, back + 15, CyanGlow); }
  else if (m.gadget == 4) { v.box(mid - 5, deck + 1, back + 8, mid + 4, deck + 4, back + 16, White); v.box(mid - 1, deck + 5, back + 9, mid, deck + 5, back + 15, Red); v.box(mid - 4, deck + 5, back + 11, mid + 3, deck + 5, back + 12, Red); }

  // The turret of whatever rolls, crawls or skims. A tank has one even with nothing in it.
  const bool turreted = (c == Chassis::Wheels || c == Chassis::Skimmer || c == Chassis::Tracks) && (m.gun || m.mount || c == Chassis::Tracks);
  if (turreted) {
    const bool big = c == Chassis::Tracks;
    const int tw = big ? std::max(16, W - 10) & ~1 : 14, tl = big ? 28 : 14, th = big ? 8 : 5, z0 = 4;
    Volume t(tw + 8, th + 8, tl + 40);
    const int cx = (tw + 8) / 2, czz = z0 + tl / 2;
    t.box(cx - 3, 0, czz - 3, cx + 2, 1, czz + 2, MetalDark);
    for (int i = 0; i < th; i++) plate(t, 4 + i / 3, tw + 3 - i / 3, 2 + i, 2 + i, z0 + i / 3, z0 + tl - 1 - i, big ? 6 : 3, i == th / 2 ? TintB : TintA);
    t.box(cx - 3, th + 2, czz - 3, cx + 1, th + 2, czz + 1, Steel);
    if (m.gun) barrel(t, m.gun, cx - 1, 2 + th / 2, z0 + tl - 5, z0 + tl + (big ? 30 : 14), glow);
    pods(t, m.mount, 1, tw + 6, 2 + th / 2 - 1, czz - 5, czz + 4);
    addPart(out, Slot::Turret, std::move(t), {float(cx), 0, float(czz)});
    const int base = c == Chassis::Tracks ? deck : m.body == 5 || m.body == 3 ? deck + 2 : roof;
    out.joint[int(Slot::Turret)] = {0, float(base), float(turretZ - L / 2)};
  }
  const Vec3 origin{float(mid), 0, float(L / 2)};
  addPart(out, Slot::Hull, std::move(v), origin);
  out.length = m.size;
  out.beam = float(W) * out.voxel;
  int top = roof;
  if (turreted && c != Chassis::Bike) top = int(out.joint[int(Slot::Turret)].y) + (c == Chassis::Tracks ? 10 : 7);
  if (c == Chassis::Bike) top = deck + 10;
  out.height = float(top) * out.voxel;
  for (Vec3& j : out.joint) j = j * out.voxel;
  out.seat = out.seat * out.voxel;
}

// ------------------------------------------------------------------ walkers, from a loader to a giant
void walker(const Machine& m, MachineModel& out) {
  const uint8_t glow = m.glow == 1 ? RedGlow : m.glow == 2 ? CyanGlow : LampGlow;
  const float s = m.size / 5.f;                // the numbers below are those of a five metre one
  out.voxel = .125f * s;
  const auto has = [&](int e) { return (m.extras >> e & 1u) != 0; };
  const float sx = m.wide, sy = std::clamp(m.tall, .85f, 1.2f);
  const int tw = whole((m.body == 2 ? 24.f : m.body == 1 ? 16.f : 20.f) * sx) & ~1, th = whole((m.body == 1 ? 18.f : 20.f) * sy), td = m.body == 2 ? 17 : 14;
  const float hip = 2.3f, knee = 1.3f, ankle = .35f, legX = .6f * sx, chest = 2.7f, shoulder = chest + float(th) * .125f - .6f;
  const float armX = float(tw) * .0625f + .38f;
  auto at = [&](Slot k, float x, float y, float z = 0) { out.joint[int(k)] = Vec3{x, y, z} * s; };
  at(Slot::Hull, 0, hip); at(Slot::Spine, 0, 2.5f); at(Slot::Chest, 0, chest); at(Slot::Head, 0, chest + float(th) * .125f - .1f, .1f);
  for (int side = 0; side < 2; side++) {
    const float x = side ? -1.f : 1.f;
    const Slot a = side ? Slot::ArmR : Slot::ArmL, l = side ? Slot::ThighR : Slot::ThighL;
    at(a, x * armX, shoulder); at(Slot(int(a) + 1), x * (armX + .15f), shoulder - 1.1f); at(Slot(int(a) + 2), x * (armX + .15f), shoulder - 2.2f);
    at(l, x * legX, hip - .1f); at(Slot(int(l) + 1), x * (legX + .08f), knee); at(Slot(int(l) + 2), x * (legX + .08f), ankle);
  }
  { const int w = whole(12 * sx) & ~1; Volume v(w, 6, 8); v.box(0, 1, 0, w - 1, 4, 7, MetalDark); v.box(2, 0, 1, w - 3, 5, 7, TintA); v.box(0, 2, 7, w - 1, 3, 7, TintB); addPart(out, Slot::Hull, std::move(v), {float(w) * .5f, 3, 4}); }
  {
    Volume v(tw + 10, th + 10, td + 10);
    const int x0 = 5, x1 = x0 + tw - 1, cx = x0 + tw / 2, z0 = 4, z1 = z0 + td - 1;
    plate(v, x0 + 3, x1 - 3, 0, 4, z0 + 2, z1 - 2, 2, MetalDark);
    for (int y = 4; y <= th; y++) {
      const int in = m.body == 1 ? std::max(0, (th - y) / 2) : y > th - 2 ? 2 : 0;
      plate(v, x0 + in, x1 - in, y, y, z0, z1 - (y > th - 4 && m.body != 2 ? y - th + 4 : 0), m.body == 1 ? 4 : 2, y == th / 2 + 2 && has(0) ? TintB : TintA);
    }
    if (m.body == 3) {         // the seat is out in the open
      v.box(x0 + 2, 6, z0 + 5, x1 - 2, th - 2, z1 + 2, Air);
      v.box(x0 + 2, 6, z0 + 5, x1 - 2, 6, z1 - 2, Black); v.box(cx - 4, 7, z0 + 4, cx + 3, th - 5, z0 + 4, Black);
      for (int x : {x0 + 1, x1 - 1}) v.box(x, 6, z1, x, th, z1, TintB);
      v.box(x0 + 1, th, z1, x1 - 1, th, z1, TintB);
    } else {
      v.box(cx - 4, th / 2, z1, cx + 3, th / 2 + 3, z1, MetalDark); v.box(cx - 2, th / 2 + 1, z1 + 1, cx + 1, th / 2 + 2, z1 + 1, glow);
    }
    if (m.armor >= 2) for (int x : {x0 - 3, x1 - 2}) v.box(x, th - 5, z0 + 1, x + 5, th + 1, z1 - 1, TintB);
    if (m.armor >= 3) { v.box(x0 + 1, 4, z1 + 1, x1 - 1, 7, z1 + 1, Steel); for (int x : {x0 - 1, x1 + 1}) v.box(x, 7, z0 + 2, x, th - 6, z1 - 2, Steel); }
    v.box(cx - 5, 6, 1, cx + 4, th - 4, z0 - 1, MetalDark);       // the engine on its back
    if (has(1)) for (int x : {x0 - 4, x1 + 1}) for (int y = th - 6; y < th + 6; y++) v.box(x, y, 1, x + 3, y, 2, y > th + 2 ? TintB : TintA);
    if (has(3)) for (int x : {cx - 5, cx + 3}) { v.box(x, th - 4, 1, x + 1, th + 7, 2, Chrome); v.box(x, th + 7, 1, x + 1, th + 7, 2, Black); }
    if (has(4)) { v.box(x0 + 1, th, 2, x0 + 1, th + 8, 2, Steel); v.set(x0 + 1, th + 9, 2, RedGlow); }
    if (has(5)) for (int x = x0; x <= x1; x += 4) v.box(x, th + 1, z0 + 3, x, th + 3, z0 + 3, Chrome);
    if (has(2)) { v.box(x0 + 2, th + 1, z0 + 8, x0 + 5, th + 2, z0 + 9, RedGlow); v.box(x1 - 5, th + 1, z0 + 8, x1 - 2, th + 2, z0 + 9, CyanGlow); }
    if (m.gadget == 2) for (int x : {x0 + 1, x1 - 4}) v.box(x, th + 1, z0 + 1, x + 3, th + 4, z0 + 4, MetalDark);
    if (m.gadget == 4) { v.box(cx - 3, 8, 0, cx + 2, 14, 0, White); v.box(cx - 1, 9, 0, cx, 13, 0, Red); }
    if (m.gadget == 3) v.box(x0 - 1, 5, z0 - 1, x1 + 1, 6, z1 + 1, Gold);
    pods(v, m.mount, 1, tw + 8, th - 2, z0 + 1, z1 - 2);
    addPart(out, Slot::Chest, std::move(v), {float(cx), 0, float(z0 + td / 2)});
  }
  {
    Volume v(12, 13, 10);
    if (m.head == 0) { v.box(2, 0, 2, 9, 6, 8, TintA); v.box(3, 2, 9, 8, 3, 9, glow); v.box(2, 7, 2, 9, 7, 7, MetalDark); }
    else if (m.head == 1) { v.ellipsoid({6, 4, 5}, {4, 4, 4}, TintA); v.box(4, 3, 9, 7, 5, 9, MetalDark); v.box(5, 4, 9, 6, 4, 9, glow); }
    else if (m.head == 2) { v.box(3, 0, 2, 8, 6, 8, TintA); v.box(4, 3, 9, 7, 3, 9, glow); for (int k = 0; k < 5; k++) { v.box(2 - k / 2, 5 + k, 6, 3 - k / 2, 5 + k, 6, TintB); v.box(8 + k / 2, 5 + k, 6, 9 + k / 2, 5 + k, 6, TintB); } }
    else { v.ellipsoid({6, 2, 5}, {5, 5, 5}, CanopyGlass); v.box(1, 0, 1, 10, 1, 8, TintA); }
    if (m.body != 3 || m.robot) addPart(out, Slot::Head, std::move(v), {6, 0, 5});
  }
  for (int side = 0; side < 2; side++) {
    const Slot a = side ? Slot::ArmR : Slot::ArmL, l = side ? Slot::ThighR : Slot::ThighL;
    const int thick = (m.body == 2 ? 10 : m.body == 1 ? 6 : 8), half = thick / 2;
    { Volume v(thick + 1, 12, thick + 1); v.box(0, 5, 0, thick, 11, thick, TintA); v.box(0, 8, 0, thick, 9, thick, TintB); v.box(2, 0, 2, thick - 2, 5, thick - 2, Steel); addPart(out, a, std::move(v), {float(half), 9, float(half)}); }
    const bool gunArm = m.gun && side == 1;     // the main weapon is its right arm
    { Volume v(thick, 12, thick); v.box(0, 0, 0, thick - 1, 8, thick - 1, TintA); v.box(0, 2, 0, thick - 1, 3, thick - 1, MetalDark); v.box(2, 9, 2, thick - 3, 11, thick - 3, Steel); if (m.arms == 2) v.box(half - 1, 4, 0, half, 11, 0, Chrome); addPart(out, Slot(int(a) + 1), std::move(v), {float(half), 10, float(half)}); }
    {
      Volume v(11, 16, 14);
      if (gunArm) {             // hangs down the arm, so it points where the arm does
        Volume along(11, 11, 24);
        barrel(along, m.gun, 4, 4, 0, 16, glow);
        Volume turned(11, 24, 11);
        for (int x = 0; x < 11; x++) for (int y = 0; y < 11; y++) for (int z = 0; z < 24; z++) turned.set(x, 23 - z, y, along.get(x, y, z));
        addPart(out, Slot(int(a) + 2), std::move(turned), {5, 21, 5});
        continue;
      }
      v.box(2, 9, 3, 8, 14, 9, MetalDark);
      if (m.arms == 1) for (int f : {2, 5, 8}) { v.box(f, 2, 8, f, 9, 9, Steel); v.box(f, 0, 9, f, 2, 10, Chrome); }
      else if (m.arms == 2) { v.box(1, 2, 2, 9, 9, 10, TintB); v.box(2, 0, 3, 8, 2, 9, Steel); }
      else if (m.arms == 3) { v.box(4, 0, 6, 5, 9, 12, Chrome); v.box(4, 0, 12, 5, 7, 12, glow); }
      else { for (int f : {2, 5, 8}) v.box(f, 3, 7, f, 9, 9, Steel); v.box(2, 5, 2, 3, 9, 4, Steel); }
      addPart(out, Slot(int(a) + 2), std::move(v), {5, 13, 6});
    }
    { Volume v(thick, 11, thick); v.box(0, 1, 0, thick - 1, 8, thick - 1, TintA); v.box(2, 0, 2, thick - 3, 10, thick - 3, Steel); v.box(0, 4, 1, thick - 1, 5, thick - 2, MetalDark); addPart(out, l, std::move(v), {float(half), 8, float(half)}); }
    { Volume v(thick + 1, 11, thick + 2); v.box(0, 0, 1, thick, 7, thick, TintA); v.box(2, 7, 2, thick - 2, 10, thick - 2, Steel); v.box(1, 5, thick, thick - 1, 8, thick + 1, TintB); if (m.armor >= 1) v.box(0, 1, thick + 1, thick, 6, thick + 1, TintB); addPart(out, Slot(int(l) + 1), std::move(v), {float(half), 8.5f, float(half)}); }
    { const int w = thick + 2; Volume v(w, 4, 15); v.box(0, 0, 0, w - 1, 1, 14, MetalDark); v.box(1, 2, 2, w - 2, 3, 9, TintA); for (int x : {0, w / 2 - 1, w - 2}) v.box(x, 0, 13, x + 1, 1, 14, TintB); addPart(out, Slot(int(l) + 2), std::move(v), {float(w) * .5f, 2.8f, 6}); }
  }
  out.height = (chest + float(th) * .125f + (m.body == 3 && !m.robot ? .1f : .65f)) * s;
  out.length = (float(td) * .125f + .4f) * s;
  out.beam = (armX * 2 + 1.2f) * s;
  out.seat = Vec3{0, chest + .55f, .55f} * s;
}
}  // namespace

MachineModel buildMachine(const Machine& recipe) {
  Machine m = recipe;
  tidy(m);
  MachineModel out;
  if (m.chassis == Chassis::Walker) walker(m, out); else vehicle(m, out);
  // Weight from what it is made of. Rotor blades and wings are mostly air already; walkers are open frames.
  float solid = 0;
  for (const MachinePart& p : out.parts) if (p.slot != Slot::Rotor && p.slot != Slot::TailRotor) solid += float(filled(p.v));
  const float dense = (m.chassis == Chassis::Copter || m.chassis == Chassis::Jet ? 150.f : m.chassis == Chassis::Tracks ? 420.f : 260.f) * (1 + .12f * float(m.armor));
  out.kg = std::max(40.f, solid * out.voxel * out.voxel * out.voxel * dense);
  return out;
}

}  // namespace neo
