#include "world/dwellings.h"
#include "world/buildings.h"

// All sizes are in voxels of 0.25 m. Everything stands on y = 0 and hangs together, so that it only falls when
// somebody knocks it down. Most are at least 32 by 32, the size of a building lot.
namespace neo {
namespace {
using namespace mat;

float len(float x, float z) { return std::sqrt(x * x + z * z); }
// Asks f(x, y, z) about the middle of every block. 0 leaves what is there.
template <class F> void carveOut(Volume& v, F f) {
  for (int y = 0; y < v.ny; y++) for (int z = 0; z < v.nz; z++) for (int x = 0; x < v.nx; x++)
    if (const int m = f(float(x) + .5f, float(y) + .5f, float(z) + .5f); m >= 0) v.v[v.idx(x, y, z)] = uint8_t(m);
}
constexpr int Keep = -1;
// A limb from a to b, thinner at the far end.
void limb(Volume& v, Vec3 a, Vec3 b, float ra, float rb, uint8_t m) {
  const Vec3 d = b - a;
  const float l2 = std::max(dot(d, d), .01f), R = std::max(ra, rb) + 1;
  for (int y = std::max(0, int(std::min(a.y, b.y) - R)); y <= std::min(v.ny - 1, int(std::max(a.y, b.y) + R)); y++)
    for (int z = std::max(0, int(std::min(a.z, b.z) - R)); z <= std::min(v.nz - 1, int(std::max(a.z, b.z) + R)); z++)
      for (int x = std::max(0, int(std::min(a.x, b.x) - R)); x <= std::min(v.nx - 1, int(std::max(a.x, b.x) + R)); x++) {
        const Vec3 p{float(x) + .5f, float(y) + .5f, float(z) + .5f};
        const float t = clamp01(dot(p - a, d) / l2);
        if (length(p - (a + d * t)) < lerp(ra, rb, t)) v.set(x, y, z, m);
      }
}
void disc(Volume& v, float cx, float cz, float r, int y0, int y1, uint8_t m) {
  for (int y = y0; y <= y1; y++) for (int z = int(cz - r) - 1; z <= int(cz + r) + 1; z++) for (int x = int(cx - r) - 1; x <= int(cx + r) + 1; x++)
    if (len(float(x) + .5f - cx, float(z) + .5f - cz) < r) v.set(x, y, z, m);
}
void leaves(Volume& v, Vec3 c, Vec3 r, uint8_t a, uint8_t b, uint32_t seed) {
  for (int y = int(c.y - r.y); y <= int(c.y + r.y); y++) for (int z = int(c.z - r.z); z <= int(c.z + r.z); z++) for (int x = int(c.x - r.x); x <= int(c.x + r.x); x++) {
    const Vec3 d{(float(x) + .5f - c.x) / r.x, (float(y) + .5f - c.y) / r.y, (float(z) + .5f - c.z) / r.z};
    const float n = valueNoise(float(x) * .45f + float(y) * .3f, float(z) * .45f - float(y) * .3f, seed) - .5f;
    if (dot(d, d) + n * .7f < .9f) v.set(x, y, z, n > .12f ? b : a);
  }
}

// ------------------------------------------------------------------ jungle

// A round hall under a thatched dome, with a hearth inside and horns over the door.
Volume lodge(Rng& r) {
  const int n = r.range(36, 44), h = r.range(22, 28);
  const float c = float(n) * .5f, R = c - 2;
  Volume v(n, h + 8, n);
  const uint32_t s = r.next();
  carveOut(v, [&](float x, float y, float z) -> int {
    const float d = len(x - c, z - c), a = std::atan2(x - c, z - c);
    if (y < 1) return d < R ? Floor : d < R + 1 ? StoneDark : Keep;
    if (y < 9) return d > R - 3 && d < R - 1 ? (std::fabs(std::sin(a * 11)) > .93f ? BoneWhite : Bark) : Keep;
    const float t = (y - 8) / float(h - 8), edge = (R + 1.5f) * std::sqrt(std::max(0.f, 1 - t * t)) + valueNoise(a * 6, y * .3f, s);
    return d < edge && d > edge - 2.6f ? (std::fmod(y, 7) < 1 ? Bark : Thatch) : Keep;
  });
  disc(v, c, c, 3, h - 2, h + 1, Bark);
  for (int k : {-1, 1}) { limb(v, {c, float(h), c}, {c + float(k) * 5, float(h + 6), c}, 1.3f, .7f, BoneWhite); limb(v, {c + float(k) * 5, 0, 2}, {c + float(k) * 3, 13, 1.5f}, 1.5f, .8f, BoneWhite); }
  v.box(int(c) - 3, 1, 0, int(c) + 2, 8, 5, Air);
  v.box(int(c) - 2, 1, int(c) - 2, int(c) + 1, 1, int(c) + 1, StoneDark); v.box(int(c) - 1, 2, int(c) - 1, int(c), 3, int(c), LampGlow);
  for (int k = 0; k < 4; k++) { const float a = .7f + float(k) * 1.57f; v.box(int(c + std::sin(a) * (R - 2)), 4, int(c + std::cos(a) * (R - 2)), int(c + std::sin(a) * (R - 2)) + 1, 6, int(c + std::cos(a) * (R - 2)) + 1, LampGlow); }
  return v;
}

// A tree as tall as an office, with huts on a deck round its trunk.
Volume greatTree(Rng& r) {
  const int n = 60, h = r.range(62, 78), deck = r.range(20, 26);
  const float c = float(n) * .5f;
  const uint32_t s = r.next();
  Volume v(n, h + 14, n);
  for (int k = 0; k < 8; k++) { const float a = float(k) * kTau / 8 + r.range(-.25f, .25f), l = r.range(12.f, 20.f); limb(v, {c, 10, c}, {c + std::sin(a) * l, 0, c + std::cos(a) * l}, 4.5f, 1.6f, Bark); }
  limb(v, {c, 0, c}, {c, float(h) * .55f, c}, 7, 4.6f, Bark);
  for (int k = 0; k < 5; k++) {
    const float a = float(k) * kTau / 5 + r.range(-.3f, .3f), l = r.range(13.f, 17.f), y = float(h) * r.range(.68f, .9f);
    const Vec3 tip{c + std::sin(a) * l, y, c + std::cos(a) * l};
    limb(v, {c, float(h) * .5f, c}, tip, 3.4f, 1.6f, Bark);
    leaves(v, tip + Vec3{0, 3, 0}, {12.5f, 7.5f, 12.5f}, LeafJungle, k % 2 ? LeafLime : LeafDark, s + uint32_t(k));
  }
  limb(v, {c, float(h) * .5f, c}, {c, float(h), c}, 4, 2, Bark);
  leaves(v, {c, float(h) + 2, c}, {15, 10, 15}, LeafJungle, LeafLime, s + 9);
  disc(v, c, c, 15, deck, deck, WoodLight);
  for (int k = 0; k < 20; k++) { const float a = float(k) * kTau / 20; v.box(int(c + std::sin(a) * 14), deck + 1, int(c + std::cos(a) * 14), int(c + std::sin(a) * 14), deck + 3, int(c + std::cos(a) * 14), WoodDark); }
  for (int k = 0; k < 3; k++) {
    const float a = float(k) * kTau / 3 + .5f, x = c + std::sin(a) * 10, z = c + std::cos(a) * 10;
    disc(v, x, z, 4.2f, deck + 1, deck + 6, Bark); disc(v, x, z, 3.2f, deck + 1, deck + 6, Air);
    for (int y = 0; y < 5; y++) disc(v, x, z, 5.4f - float(y) * 1.1f, deck + 7 + y, deck + 7 + y, Thatch);
    v.box(int(x + std::sin(a) * 4), deck + 3, int(z + std::cos(a) * 4), int(x + std::sin(a) * 4), deck + 4, int(z + std::cos(a) * 4), LampGlow);
    limb(v, {c + std::sin(a + 1) * 5, float(deck) - 9, c + std::cos(a + 1) * 5}, {c + std::sin(a + 1) * 13, float(deck), c + std::cos(a + 1) * 13}, 1, 1, WoodDark);
  }
  limb(v, {c + 9, 0, c - 20}, {c + 5, float(deck), c - 11}, 1.1f, 1.1f, WoodDark);   // the way up
  return v;
}

// What the city had here, a hundred wet seasons later.
Volume ruin(Rng& r) {
  const int w = r.range(40, 56), d = r.range(38, 46);
  Volume b = r.chance(.5f) ? makeApartment(r, w, d) : makeOffice(r, w, d);
  const int top = std::min(b.ny, r.range(28, 52));
  const uint32_t s = r.next();
  Volume v(b.nx, top + 8, b.nz);
  const float cx = r.chance(.5f) ? 0.f : float(v.nx), cz = r.chance(.5f) ? 0.f : float(v.nz);
  for (int y = 0; y < top; y++) for (int z = 0; z < v.nz; z++) for (int x = 0; x < v.nx; x++) {
    const uint8_t m = b.get(x, y, z);
    if (!m) continue;
    const float bite = len(float(x) - cx, float(z) - cz) / float(std::max(v.nx, v.nz)), n = fbm(float(x) * .11f, float(z) * .11f, 2, s);
    if (float(y) > float(top) * (.45f + .55f * std::min(1.f, bite + n * .4f)) + 2) continue;
    const float vine = valueNoise(float(x + z) * .22f, float(y) * .05f, s + 3);
    const bool pane = m == Glass || m == GlassLit;
    v.set(x, y, z, pane ? (hash2f(x / 7 + z / 7, y / 7, s) < .5f ? uint8_t(Air) : uint8_t(Glass)) : vine > .60f ? (vine > .74f ? uint8_t(LeafLime) : uint8_t(Moss)) : m);
  }
  for (int z = 0; z < v.nz; z++) for (int x = 0; x < v.nx; x++)   // whatever faces the sky has gone green
    for (int y = top; y > 2; y--) if (v.get(x, y, z)) {
      const float n = valueNoise(float(x) * .2f, float(z) * .2f, s + 7);
      if (n > .3f) v.set(x, y, z, Moss);
      if (n > .66f) v.box(x, y + 1, z, x, y + 1 + int((n - .66f) * 16), z, hash2f(x, z, s) < .5f ? LeafJungle : LeafDark);
      break;
    }
  return v;
}

// A ring of carved posts and tusks round a beast of stone.
Volume totems(Rng& r) {
  const int n = 36;
  const float c = 18;
  Volume v(n, 34, n);
  disc(v, c, c, 17, 0, 0, StoneDark);
  for (int k = 0; k < 9; k++) {
    const float a = float(k) * kTau / 9 + kTau / 18 + kPi, x = c + std::sin(a) * 15, z = c + std::cos(a) * 15;
    if (k % 2) limb(v, {x, 0, z}, {c + std::sin(a) * 9, 17, c + std::cos(a) * 9}, 1.8f, .6f, BoneWhite);
    else {
      const int h = r.range(13, 20);
      for (int y = 0; y < h; y++) disc(v, x, z, y % 6 == 5 ? 2.6f : 1.9f, y, y, y % 6 == 5 ? Hide : y % 6 == 2 ? StuccoYellow : Bark);
      v.box(int(x) - 3, h - 3, int(z), int(x) + 3, h - 2, int(z), Hide);
    }
  }
  disc(v, c, c, 7, 1, 2, Stone); disc(v, c, c, 5, 3, 4, StoneDark);
  limb(v, {c, 4, c + 2}, {c, 16, c}, 4.6f, 3.4f, Stone);                                              // haunches and chest
  limb(v, {c, 17, c - 1}, {c, 18, c - 6}, 3.4f, 2.2f, Stone);                                         // head and muzzle
  for (int k : {-1, 1}) { limb(v, {c + float(k) * 3, 12, c - 2}, {c + float(k) * 3.5f, 5, c - 5}, 1.6f, 1.5f, Stone); limb(v, {c + float(k) * 2, 20, c}, {c + float(k) * 7, 28, c + 2}, 1.3f, .7f, BoneWhite); v.set(int(c) + (k > 0 ? 1 : -2), 19, int(c) - 4, LampGlow); }
  return v;
}

// A hollow hill.
Volume den(Rng& r) {
  const int n = r.range(36, 46), h = r.range(13, 19);
  const float c = float(n) * .5f, R = c - 1;
  const uint32_t s = r.next();
  Volume v(n, h + 6, n);
  carveOut(v, [&](float x, float y, float z) -> int {
    const float a = std::atan2(x - c, z - c), d = len(x - c, z - c) / (R * (.88f + .2f * valueNoise(a * 1.6f + 9, 2, s))), t = y / float(h);
    const float q = d * d + t * t;
    if (q > 1) return Keep;
    if (q < .52f && y >= 1) return Air;
    return y > float(h) * .35f && q > .8f ? (valueNoise(x * .2f, z * .2f, s + 2) > .4f ? Moss : Trunk) : valueNoise(x * .2f + y * .2f, z * .2f, s) > .55f ? StoneDark : Stone;
  });
  for (int y = 1; y < 10; y++) for (int z = 0; z < int(c); z++) { const int w = int(std::sqrt(std::max(0.f, 1 - float(y * y) / 100)) * 5); v.box(int(c) - w, y, z, int(c) + w - 1, y, z, Air); }
  for (int k : {-1, 1}) { limb(v, {c + float(k) * 7, 0, 3}, {c + float(k) * 2, 13, 2}, 1.9f, .7f, BoneWhite); leaves(v, {c + float(k) * 9, float(h) - 3, c + 3}, {5, 4, 5}, LeafJungle, LeafLime, s + uint32_t(k + 2)); }
  return v;
}

// ------------------------------------------------------------------ hive

Volume spire(Rng& r) {
  const int n = 38, h = r.range(64, 104);
  const float c = 19, twist = r.range(.035f, .06f) * (r.chance(.5f) ? 1.f : -1.f);
  const uint32_t s = r.next();
  Volume v(n, h, n);
  carveOut(v, [&](float x, float y, float z) -> int {
    const float t = y / float(h), lean = std::sin(t * 2.6f) * 3, a = std::atan2(x - c - lean, z - c), d = len(x - c - lean, z - c);
    const float rib = std::fabs(std::sin((a + y * twist) * 2.5f));
    const float R = lerp(15.5f, 2.2f, std::pow(t, .62f)) + (rib > .9f ? 1.6f : 0.f) + 1.5f * std::sin(y * .28f) * (1 - t);
    if (d > R) return Keep;
    if (d < R - 4 && y > 2) return std::fmod(y, 17) < 2 ? Resin : Keep;
    if (rib < .22f && std::fmod(y + 4, 17) > 7 && std::fmod(y + 4, 17) < 13 && d > R - 2) return hash2f(int(y / 17), int(a * 2), s) < .75f ? HiveGlow : Air;
    return rib > .8f ? ChitinDark : Chitin;
  });
  v.box(int(c) - 3, 1, 0, int(c) + 2, 9, 8, Air);
  return v;
}

Volume brood(Rng& r) {
  const int n = r.range(42, 52), h = r.range(20, 27);
  const float c = float(n) * .5f, R = c - 1;
  Volume v(n, h + 8, n);
  carveOut(v, [&](float x, float y, float z) -> int {
    const float a = std::atan2(x - c, z - c), rib = std::fabs(std::sin(a * 5)), t = y / float(h), d = len(x - c, z - c);
    const float edge = R * std::pow(std::max(0.f, 1 - std::pow(t, 2.4f)), .5f) * (rib > .88f ? 1.f : .92f);
    if (y < 1) return d < R ? ChitinDark : Keep;
    if (d > edge || d < edge - 2.6f) return Keep;
    if (rib < .45f && t > .3f && t < .52f) return HiveGlow;
    return rib > .85f ? ChitinDark : std::fmod(y, 6) < 1 ? Resin : Chitin;
  });
  for (int k = 0; k < 3; k++) { const float a = float(k) * kTau / 3 + .4f; limb(v, {c + std::sin(a) * 5, float(h) - 4, c + std::cos(a) * 5}, {c + std::sin(a) * 9, float(h) + 6, c + std::cos(a) * 9}, 2.2f, .7f, ChitinDark); }
  for (int y = 1; y < 11; y++) { const int w = y < 7 ? 5 : 11 - y; v.box(int(c) - w, y, 0, int(c) + w - 1, y, 9, Air); }
  for (int k = 0; k < 6; k++) { const float a = r.range(0.f, kTau), d = r.range(6.f, R - 9), q = r.range(1.6f, 2.8f); const Vec3 e{c + std::sin(a) * d, 2, c + std::cos(a) * d}; v.ellipsoid(e, {q, q * 1.6f, q}, k % 2 ? HiveGlow : Resin); }
  return v;
}

Volume hatchery(Rng& r) {
  const int n = r.range(34, 42);
  const float c = float(n) * .5f;
  Volume v(n, 26, n);
  disc(v, c, c, c - 1, 0, 0, ChitinDark);
  disc(v, c, c, c - 3, 1, 1, Resin);
  auto egg = [&](float x, float z, float q) {
    const float h = q * 1.55f;
    v.ellipsoid({x, h * .8f, z}, {q, h, q}, Resin);
    v.ellipsoid({x, h * 1.15f, z}, {q * .86f, h * .62f, q * .86f}, HiveGlow);
    for (int k = 0; k < 5; k++) { const float a = float(k) * kTau / 5; limb(v, {x + std::sin(a) * (q + 1), 0, z + std::cos(a) * (q + 1)}, {x + std::sin(a) * q * .75f, h * 1.3f, z + std::cos(a) * q * .75f}, 1.1f, .6f, ChitinDark); }
  };
  egg(c, c, 7.5f);
  const int k = r.range(5, 6);
  for (int i = 0; i < k; i++) { const float a = float(i) * kTau / float(k) + .5f, q = r.range(3.2f, 4.6f); egg(c + std::sin(a) * (c - 6), c + std::cos(a) * (c - 6), q); }
  return v;
}

// A covered way between the ribs of something enormous.
Volume ribs(Rng& r) {
  const int w = 36, d = r.range(44, 58), h = r.range(20, 26);
  const float c = 18;
  Volume v(w, h + 4, d);
  for (int z = 3; z < d - 3; z += 8) {
    const float big = .78f + .22f * std::sin(float(z) / float(d) * kPi);
    for (float a = 0; a <= kPi; a += .02f) { const float q = 1.3f + .9f * std::fabs(std::cos(a)), x = c + std::cos(a) * 15.5f, y = std::sin(a) * float(h) * big; limb(v, {x, y, float(z)}, {x, y, float(z) + 1.5f}, q, q, a > 1.2f && a < 1.94f ? Resin : ChitinDark); }
  }
  for (int z = 2; z < d - 2; z++) { const float big = .78f + .22f * std::sin(float(z) / float(d) * kPi); limb(v, {c, float(h) * big, float(z)}, {c, float(h) * big, float(z + 1)}, 2.2f, 2.2f, ChitinDark); if (z % 8 == 7) v.box(17, int(float(h) * big) - 4, z, 18, int(float(h) * big) - 2, z + 1, HiveGlow); }
  return v;
}

Volume maw(Rng& r) {
  const int n = r.range(36, 42), h = 15;
  const float c = float(n) * .5f;
  Volume v(n, h + 8, n);
  carveOut(v, [&](float x, float y, float z) -> int {
    const float d = len(x - c, z - c), out = c - 1 - y * .55f, in = 7 + y * .22f;
    if (y > h || d > out) return Keep;
    if (d < in) return y < 2 ? HiveGlow : Keep;
    return d < in + 2 ? Resin : std::fabs(std::sin(std::atan2(x - c, z - c) * 4)) > .9f ? ChitinDark : Chitin;
  });
  for (int k = 0; k < 9; k++) { const float a = float(k) * kTau / 9; limb(v, {c + std::sin(a) * 11, float(h) - 2, c + std::cos(a) * 11}, {c + std::sin(a) * 6, float(h) + 6, c + std::cos(a) * 6}, 1.8f, .6f, BoneWhite); }
  return v;
}

// ------------------------------------------------------------------ machine

void hollow(Volume& v, int x0, int y0, int z0, int x1, int y1, int z1, uint8_t m, int thick = 2) { v.box(x0, y0, z0, x1, y1, z1, m); v.box(x0 + thick, y0 + 1, z0 + thick, x1 - thick, y1 - thick, z1 - thick, Air); }

Volume foundry(Rng& r) {
  const int w = r.range(54, 64), d = r.range(42, 52), h = r.range(20, 26);
  Volume v(w, h + 34, d);
  hollow(v, 1, 0, 2, w - 2, h, d - 3, PlateDark);
  for (int x = 1; x < w - 2; x += 9) for (int z : {1, d - 2}) { v.box(x, 0, z, x + 2, h + 2, z, PlateLight); }   // buttresses
  for (int x = 6; x < w - 7; x += 9) for (int z : {2, d - 3}) { v.box(x, 6, z, x + 3, 7, z, HotGlow); v.box(x, 11, z, x + 3, 12, z, HotGlow); }
  for (int z = 6; z < d - 8; z += 8) for (int x : {1, w - 2}) v.box(x, 8, z, x, 13, z + 3, HotGlow);
  for (int k = 0; k * 10 + 12 < w; k++) for (int y = 0; y < 6; y++) v.box(3 + k * 10, h + 1 + y, 5, 3 + k * 10 + 8 - y, h + 1 + y, d - 7, y == 3 ? PlateLight : PlateRust);   // sawtooth roof
  const int stacks = r.range(2, 3);
  for (int k = 0; k < stacks; k++) {
    const float x = 10 + float(k) * float(w - 20) / float(stacks - 1), z = float(d) - 12;
    const int top = h + 20 + r.range(0, 11);
    disc(v, x, z, 4.4f, h - 1, top, PlateRust); disc(v, x, z, 3, h + 8, top, Air);
    for (int y = h + 6; y < top; y += 8) disc(v, x, z, 5, y, y, PlateDark), disc(v, x, z, 3, y, y, HotGlow);
    disc(v, x, z, 3, h + 7, h + 8, HotGlow);
  }
  v.box(w / 2 - 7, 1, 2, w / 2 + 6, 13, 3, Air); v.box(w / 2 - 8, 14, 1, w / 2 + 7, 15, 3, Yellow);
  v.box(w / 2 - 4, 1, d / 2 - 4, w / 2 + 3, 5, d / 2 + 3, PlateRust); v.box(w / 2 - 3, 6, d / 2 - 3, w / 2 + 2, 6, d / 2 + 2, HotGlow);
  return v;
}

Volume dataCore(Rng& r) {
  const int n = 46;
  Volume v(n, 92, n);
  const uint32_t s = r.next();
  v.box(0, 0, 0, n - 1, 1, n - 1, PlateLight); v.box(2, 2, 2, n - 3, 3, n - 3, PlateDark);
  auto slab = [&](int x0, int z0, int x1, int z1, int h) {
    hollow(v, x0, 3, z0, x1, h, z1, PlateDark);
    for (int y = 6; y < h - 2; y++) for (int z = z0; z <= z1; z++) for (int x = x0; x <= x1; x++) {
      if (x != x0 && x != x1 && z != z0 && z != z1) continue;
      const int u = (x == x0 || x == x1 ? z - z0 : x - x0), lane = u / 4;
      const bool up = u % 4 == 2 && hash2f(lane, y / 9, s + uint32_t(x0)) < .55f, over = y % 9 == 4 && hash2f(lane, y / 9, s + 5u + uint32_t(z0)) < .4f;
      if (up || over) v.set(x, y, z, CyanGlow);
    }
    v.box(x0, h + 1, z0, x1, h + 1, z1, PlateLight);
  };
  slab(15, 15, 30, 30, r.range(66, 86));
  slab(4, 5, 13, 18, r.range(24, 48)); slab(32, 6, 41, 16, r.range(20, 40)); slab(30, 32, 41, 41, r.range(26, 52)); slab(5, 28, 13, 40, r.range(18, 36));
  for (int y : {12, 20}) { v.box(13, y, 11, 16, y + 1, 12, PlateLight); v.box(11, y, 13, 12, y + 1, 30, PlateLight); }
  return v;
}

Volume reactor(Rng& r) {
  const int n = 44, h = r.range(30, 40);
  const float c = 22;
  Volume v(n, h + 12, n);
  disc(v, c, c, 21, 0, 1, PlateLight);
  carveOut(v, [&](float x, float y, float z) -> int {
    const float d = len(x - c, z - c), a = std::atan2(x - c, z - c);
    if (y < 2 || y > h) return Keep;
    const int ring = int(y) % 10;
    const float R = ring < 2 ? 15.5f : 14;
    if (d < R && d > R - 2.5f) return ring == 5 || ring == 6 ? CyanGlow : std::fabs(std::sin(a * 6)) > .96f ? PlateLight : PlateDark;
    if (d < 5) return y > 3 && int(y) % 4 ? CyanGlow : PlateLight;
    return Keep;
  });
  for (int y = 0; y < 8; y++) { disc(v, c, c, 15.5f - float(y * y) * .22f, h + y, h + y, y == 7 ? CyanGlow : PlateLight); }
  for (int k = 0; k < 6; k++) { const float a = float(k) * kTau / 6 + .5f; limb(v, {c + std::sin(a) * 20, 0, c + std::cos(a) * 20}, {c + std::sin(a) * 14, float(h) * .7f, c + std::cos(a) * 14}, 2, 1.5f, PlateRust); }
  v.box(int(c) - 4, 2, 5, int(c) + 3, 11, 12, Air); v.box(int(c) - 5, 12, 6, int(c) + 4, 13, 8, Yellow);
  return v;
}

// Where the next of them is being put together.
Volume gantry(Rng& r) {
  const int w = 50, d = 40, h = r.range(34, 42);
  Volume v(w, h + 5, d);
  v.box(0, 0, 0, w - 1, 0, d - 1, PlateLight); v.box(12, 1, 10, 37, 2, 29, PlateDark);
  for (int x : {1, w - 4}) {
    for (int z : {3, d - 6}) v.box(x, 0, z, x + 2, h, z + 2, Yellow);
    for (int y = 3; y < h - 4; y++) { const int k = y % 26, z = 6 + (k < 13 ? k * 2 : (26 - k) * 2); v.box(x + 1, y, z, x + 1, y + 1, std::min(z + 2, d - 6), PlateRust); }
    v.box(x, h, 2, x + 2, h + 2, d - 3, PlateRust);
  }
  v.box(0, h + 3, d / 2 - 3, w - 1, h + 4, d / 2 + 2, Yellow);
  const int c = w / 2, z = d / 2;
  for (int k : {-1, 1}) { v.box(c + k * 4, 24, z, c + k * 4, h + 3, z, Chrome); v.box(c + k * 6 - 2, 3, z - 3, c + k * 6 + 2, 13, z + 3, PlateLight); v.box(c + k * 6 - 1, 6, z - 4, c + k * 6 + 1, 7, z - 4, CyanGlow); }
  hollow(v, c - 9, 14, z - 5, c + 9, 25, z + 5, PlateDark); v.box(c - 3, 17, z - 6, c + 2, 21, z - 5, HotGlow);                       // the body
  v.box(c - 15, 15, z - 3, c - 10, 24, z + 3, PlateLight);                                                                            // one arm so far
  v.box(c - 3, 26, z - 3, c + 3, 30, z + 2, PlateLight); v.box(c - 2, 28, z - 4, c + 2, 28, z - 4, RedGlow);
  return v;
}

Volume ziggurat(Rng& r) {
  const int n = r.range(44, 54), steps = r.range(4, 5);
  Volume v(n, steps * 8 + 14, n);
  for (int k = 0; k < steps; k++) {
    const int in = k * 5, y = k * 8;
    hollow(v, in, y, in, n - 1 - in, y + 7, n - 1 - in, k % 2 ? PlateLight : PlateDark);
    for (int a = in + 4; a < n - in - 6; a += 7) for (int side : {in, n - 1 - in}) { v.box(a, y + 3, side, a + 3, y + 4, side, k % 2 ? HotGlow : CyanGlow); v.box(side, y + 3, a, side, y + 4, a + 3, k % 2 ? HotGlow : CyanGlow); }
  }
  const int c = n / 2, y = steps * 8;
  v.box(c - 2, y, c - 2, c + 1, y + 9, c + 1, PlateRust); v.box(c - 4, y + 10, c - 4, c + 3, y + 11, c + 3, PlateLight); v.box(c - 1, y + 12, c - 1, c, y + 13, c, RedGlow);
  v.box(c - 4, 1, 0, c + 3, 7, 3, Air);
  return v;
}

// ------------------------------------------------------------------ reef

Volume shell(Rng& r) {
  const int n = r.range(44, 54), h = r.range(26, 34);
  const float c = float(n) * .5f, R = c - 1;
  Volume v(n, h + 10, n);
  const uint8_t band = r.chance(.5f) ? CoralRed : CoralGold;
  carveOut(v, [&](float x, float y, float z) -> int {
    const float back = z - float(n) * .72f, a = std::atan2(x - c, -back + 1), d = len(x - c, z - c), t = y / float(h);
    if (y < 1) return d < R ? Nacre : Keep;
    const float fold = .5f + .5f * std::sin(a * 15), edge = R * std::sqrt(std::max(0.f, 1 - t * t)) * (.9f + .1f * fold);
    if (d > edge || d < edge - 2.4f) return Keep;
    return fold > .75f ? int(Nacre) : std::fmod(y + d * .3f, 9) < 2 ? int(band) : fold < .15f ? int(SeaGlass) : int(Nacre);
  });
  for (int y = 1; y < 14; y++) { const int w = int(9 * std::sqrt(1 - float(y * y) / 200)); v.box(int(c) - w, y, 0, int(c) + w - 1, y, 10, Air); }
  for (int k = 0; k < 7; k++) { const float a = (float(k) - 3) * .36f; limb(v, {c, float(h) - 5, c + 4}, {c + std::sin(a) * 11, float(h) + 4 + std::cos(a) * 4, c + 7}, 2.2f, 1, k % 2 ? band : uint8_t(Nacre)); }
  disc(v, c, c + 3, 4, 1, 2, band); v.ellipsoid({c, 5, c + 3}, {2.6f, 2.6f, 2.6f}, LampGlow);
  return v;
}

Volume coral(Rng& r) {
  const int n = 48, h = r.range(54, 78);
  const float c = 24;
  Volume v(n, h, n);
  const uint8_t a0[] = {CoralRed, CoralViolet, CoralGold};
  const uint8_t m = a0[r.range(0, 2)], tip = m == CoralGold ? CoralRed : CoralGold;
  struct Twig { Vec3 at, dir; float len, thick; int left; };
  std::vector<Twig> todo{{{c, 0, c}, {0, 1, 0}, float(h) * .3f, 7.5f, 4}};
  while (!todo.empty()) {
    const Twig t = todo.back(); todo.pop_back();
    Vec3 end = t.at + t.dir * t.len;
    end.x = std::clamp(end.x, 4.f, float(n) - 4); end.z = std::clamp(end.z, 4.f, float(n) - 4); end.y = std::min(end.y, float(h) - 3);
    limb(v, t.at, end, t.thick, t.thick * .74f, m);
    if (!t.left) { limb(v, end, end + Vec3{0, 1.5f, 0}, t.thick, t.thick * .8f, r.chance(.35f) ? uint8_t(LampGlow) : tip); continue; }
    const int k = t.left == 4 ? 4 : 2;
    const float turn = r.range(0.f, kTau);
    for (int i = 0; i < k; i++) { const float a = turn + float(i) * kTau / float(k), out = r.range(.5f, .95f); todo.push_back({end, normalize(Vec3{std::sin(a) * out, r.range(.7f, 1.1f), std::cos(a) * out}), t.len * r.range(.6f, .82f), t.thick * .68f, t.left - 1}); }
  }
  for (int k = 0; k < 7; k++) { const float a = float(k) * kTau / 7; limb(v, {c, 5, c}, {c + std::sin(a) * 17, 0, c + std::cos(a) * 17}, 5, 2.2f, m); }
  for (int k : {14, 15, 16}) disc(v, c, c, 11.5f - float(std::abs(k - 15)), k, k, Nacre);   // somebody lives up there
  disc(v, c, c, 10, 17, 17, Nacre);
  return v;
}

Volume pearl(Rng& r) {
  const int n = r.range(40, 48);
  const float c = float(n) * .5f, R = c - 3, cy = R * .55f;
  Volume v(n, int(cy + R) + 6, n);
  const uint8_t m = r.chance(.5f) ? CoralViolet : CoralRed;
  carveOut(v, [&](float x, float y, float z) -> int {
    const float d = length(Vec3{x - c, y - cy, z - c}), a = std::atan2(x - c, z - c), ring = len(x - c, z - c);
    if (y < 1) return ring < R ? Nacre : Keep;
    if (d < R && d > R - 1.6f) return std::fabs(std::sin(a * 4)) > .965f || std::fmod(y, 12) < 1 ? Nacre : SeaGlass;
    if (y < 5 && ring < R + 2 && ring > R - 3) return m;
    return Keep;
  });
  disc(v, c, c, 7, int(cy + R) - 2, int(cy + R) + 1, Nacre); v.ellipsoid({c, cy + R + 3, c}, {2.5f, 2.5f, 2.5f}, LampGlow);
  limb(v, {c, 1, c}, {c, cy, c}, 4, 2, m); v.ellipsoid({c, cy + 4, c}, {5, 5, 5}, LampGlow);
  v.box(int(c) - 4, 1, 0, int(c) + 3, 9, 8, Air);
  return v;
}

// A ship the sea kept.
Volume wreck(Rng& r) {
  const int w = 32, d = r.range(64, 76);
  const uint32_t s = r.next();
  Volume v(w, 42, d);
  carveOut(v, [&](float x, float y, float z) -> int {
    const float lean = (y - 8) * .22f, t = z / float(d), beam = 12 * std::sqrt(std::max(0.f, 1 - std::pow(std::fabs(t * 2 - 1), 3.f)));
    const float px = x - 15 - lean, deck = 15 + 5 * std::pow(std::fabs(t * 2 - 1), 2.f), half = beam * std::sqrt(clamp01((y + 3) / 15));
    if (y > deck || std::fabs(px) > half) return Keep;
    if (fbm(z * .09f, y * .12f, 2, s) > .66f) return Keep;   // holed
    const bool skin = std::fabs(px) > half - 1.7f || y < 2;
    if (skin) return valueNoise(z * .16f, y * .2f, s + 4) > .7f ? (x < 15 ? CoralRed : CoralGold) : std::fmod(z, 9) < 1.2f ? Trunk : WoodDark;
    return y > deck - 1.5f && y > deck - 2.5f ? WoodLight : Keep;
  });
  for (float z : {float(d) * .33f, float(d) * .66f}) { limb(v, {15, 1, z}, {22, 40, z}, 1.8f, 1, Trunk); limb(v, {12, 30, z}, {30, 26, z}, 1, .8f, Trunk); for (int k = 0; k < 9; k++) v.box(13 + k * 2, 22 + (k * 7) % 4, int(z), 14 + k * 2, 29 - k / 3, int(z), Kelp); }
  return v;
}

Volume palace(Rng& r) {
  const int n = 50;
  const float c = 25;
  Volume v(n, 84, n);
  disc(v, c, c, 24, 0, 1, Nacre); disc(v, c, c, 21, 2, 2, CoralViolet);
  auto turret = [&](float x, float z, float R, int h, uint8_t roof) {
    for (int y = 2; y < h; y++) { const float q = R * (1 + .12f * std::sin(float(y) * .5f)); disc(v, x, z, q, y, y, y % 9 == 8 ? roof : uint8_t(Nacre)); if (y % 9 > 3 && y % 9 < 7) for (int k = 0; k < 4; k++) { const float a = float(k) * kTau / 4 + .8f; v.box(int(x + std::sin(a) * (q - 1)), y, int(z + std::cos(a) * (q - 1)), int(x + std::sin(a) * (q - 1)) + 1, y, int(z + std::cos(a) * (q - 1)) + 1, LampGlow); } if (R > 4) disc(v, x, z, q - 2.5f, y, y, y % 9 == 8 ? Nacre : Air); }
    for (int y = 0; float(y) < R * 2.6f; y++) disc(v, x, z, (R + 1.6f) * (1 - std::pow(float(y) / (R * 2.6f), 1.5f)) + .6f, h + y, h + y, y % 4 == 3 ? uint8_t(Nacre) : roof);
  };
  turret(c, c, 9, r.range(40, 52), CoralRed);
  for (int k = 0; k < 5; k++) { const float a = float(k) * kTau / 5 + .6f; turret(c + std::sin(a) * 17, c + std::cos(a) * 17, r.range(4.4f, 5.6f), r.range(16, 32), k % 2 ? CoralGold : CoralViolet); }
  v.box(int(c) - 3, 3, 12, int(c) + 2, 11, 19, Air);
  return v;
}

// ------------------------------------------------------------------ grave

Volume mausoleum(Rng& r) {
  const int w = r.range(36, 42), d = r.range(40, 48), h = 20;
  Volume v(w, h + 20, d);
  for (int k = 0; k < 3; k++) v.box(k, k, k, w - 1 - k, k, d - 1 - k, k % 2 ? Stone : GraveStone);
  hollow(v, 6, 3, 12, w - 7, h, d - 5, GraveStone);
  for (int x = 4; x <= w - 7; x += (w - 11) / 4) { v.box(x, 3, 5, x + 2, h, 7, Stone); v.box(x - 1, 3, 4, x + 3, 3, 8, GraveStone); v.box(x - 1, h, 4, x + 3, h, 8, GraveStone); }
  for (int z = 15; z < d - 8; z += 7) for (int x : {5, w - 6}) { v.box(x, 3, z, x, h, z + 1, Stone); v.box(x == 5 ? 6 : w - 7, 8, z + 3, x == 5 ? 6 : w - 7, 15, z + 4, GhostGlow); }
  v.box(2, h + 1, 3, w - 3, h + 2, d - 4, Stone);
  for (int y = 0; y < w / 2 - 4; y += 2) v.box(3 + y, h + 3 + y / 2, 3, w - 4 - y, h + 3 + y / 2, d - 4, y % 4 ? SlateRoof : GraveStone);
  v.box(w / 2 - 3, 3, 12, w / 2 + 2, 13, 13, Air); v.box(w / 2 - 2, 3, 13, w / 2 + 1, 12, 13, GhostGlow);
  v.box(w / 2 - 1, h + 11, 3, w / 2, h + 18, 4, GraveStone); v.box(w / 2 - 3, h + 15, 3, w / 2 + 2, h + 16, 4, GraveStone);
  return v;
}

Volume chapel(Rng& r) {
  const int w = 38, d = r.range(58, 68), wall = 22, tower = r.range(44, 54);
  Volume v(w, tower + 32, d);
  hollow(v, 5, 0, 12, w - 6, wall, d - 3, BrickBlack, 1); v.box(6, 0, 13, w - 7, 0, d - 4, GraveStone);
  const int span = w - 10;
  for (int k = 0; k <= span / 2; k++) for (int x : {4 + k, w - 5 - k}) v.box(x, wall + k + k / 3, 11, x, wall + k + k / 3 + 2, d - 2, SlateRoof);
  for (int k = 0; k <= span / 2; k++) v.box(5 + k, wall + k + k / 3, d - 3, w - 6 - k, wall + k + k / 3, d - 3, BrickBlack);
  for (int z = 18; z < d - 7; z += 9) for (int side : {0, 1}) {
    const int x = side ? w - 6 : 5, out = side ? 1 : -1;
    for (int y = 0; y < 12; y++) v.box(x, 6 + y, z + (y > 9 ? 1 : 0), x, 6 + y, z + (y > 9 ? 2 : 3), y % 4 == 3 ? uint8_t(MetalDark) : (z / 9 + y / 4) % 3 == 0 ? uint8_t(GlassLit) : uint8_t(StainedGlass));
    for (int k = 1; k <= 4; k++) v.box(x + out * k, 0, z - 4, x + out * k, wall - k * 4, z - 3, GraveStone);   // buttresses
  }
  hollow(v, w / 2 - 7, 0, 0, w / 2 + 6, tower, 13, BrickBlack);
  for (int x : {w / 2 - 8, w / 2 + 6}) for (int z : {0, 12}) { v.box(x, 0, z, x + 1, tower + 3, z + 1, GraveStone); v.box(x, tower + 4, z, x, tower + 8, z, SlateRoof); }
  for (int k = 0; k < 28; k++) { const int in = k / 4; v.box(w / 2 - 7 + in, tower + 1 + k, in, w / 2 + 6 - in, tower + 1 + k, 13 - in, SlateRoof); }
  for (int y = tower - 14; y < tower - 3; y++) for (int a = -2; a < 2; a++) { v.set(w / 2 + a, y, 0, GhostGlow); v.set(w / 2 + a, y, 13, GhostGlow); v.set(w / 2 - 7, y, 7 + a, GhostGlow); v.set(w / 2 + 6, y, 7 + a, GhostGlow); }
  for (float a = 0; a < kTau; a += .05f) for (float q = 0; q < 4.5f; q += .5f) v.set(int(float(w) * .5f + std::sin(a) * q), int(24 + std::cos(a) * q), 0, q > 3.6f ? GraveStone : q < 1.5f ? GlassLit : StainedGlass);
  v.box(w / 2 - 3, 1, 0, w / 2 + 2, 11, 1, Air); v.box(w / 2 - 4, 12, 0, w / 2 + 3, 12, 0, GraveStone);
  v.box(w / 2 - 3, 1, 13, w / 2 + 2, 10, 13, Air); v.box(w / 2 - 3, 1, 12, w / 2 + 2, 10, 12, Air);
  return v;
}

// A family house whose family came back.
Volume deadHouse(Rng& r) {
  const int w = r.range(38, 44), d = r.range(36, 42);
  Volume v = makeHouse(r, w, d);
  const uint32_t s = r.next();
  for (int y = 0; y < v.ny; y++) for (int z = 0; z < v.nz; z++) for (int x = 0; x < v.nx; x++) {
    uint8_t& m = v.v[v.idx(x, y, z)];
    if (!m) continue;
    const Pattern p = material(m).pattern;
    if (p == Pattern::Shingles || p == Pattern::Tiles) { if (fbm(float(x) * .12f, float(z) * .12f, 2, s) > .67f) m = Air; else m = SlateRoof; }
    else if (m == Glass || m == GlassLit) m = hash2f((x + z) / 8, y / 10, s) < .3f ? uint8_t(GhostGlow) : (x + z + y * 2) % 5 < 2 ? uint8_t(WoodDark) : uint8_t(Air);   // boarded up, or not empty
    else if (m == Trim) m = BrickBlack;
    else if (m == Door) m = Char;
    else if (p == Pattern::Planks && m != Floor) m = DeadWood;
    else if (p == Pattern::Brick || p == Pattern::Concrete) m = valueNoise(float(x + z) * .2f, float(y) * .1f, s) > .62f ? uint8_t(Moss) : uint8_t(BrickBlack);
  }
  return v;
}

Volume crypts(Rng& r) {
  const int n = 44;
  Volume v(n, 40, n);
  v.box(0, 0, 0, n - 1, 0, n - 1, GraveStone);
  for (int k : {0, n - 1}) { v.box(0, 1, k, n - 1, 5, k, BrickBlack); v.box(k, 1, 0, k, 5, n - 1, BrickBlack); }
  for (int a = 0; a < n; a += 6) for (int k : {0, n - 1}) { v.box(a, 1, k, a + 1, 8, k, GraveStone); v.box(k, 1, a, k, 8, a + 1, GraveStone); }
  v.box(n / 2 - 5, 1, 0, n / 2 + 4, 8, 0, Air);
  for (int k : {-6, 5}) { v.box(n / 2 + k, 1, 0, n / 2 + k, 12, 1, GraveStone); v.box(n / 2 + k, 13, 0, n / 2 + k, 14, 1, GhostGlow); }
  for (int x : {4, n - 14}) for (int z : {6, 18, 30}) {
    const int h = r.range(6, 9);
    v.box(x, 1, z, x + 9, h, z + 8, r.chance(.5f) ? GraveStone : Stone);
    for (int k = 0; k < 4; k++) v.box(x - 1 + k, h + 1 + k, z - 1, x + 10 - k, h + 1 + k, z + 9, k ? SlateRoof : GraveStone);
    const int door = x < n / 2 ? x + 9 : x;
    v.box(door, 1, z + 3, door, 5, z + 5, r.chance(.45f) ? GhostGlow : MetalDark);
  }
  const int c = n / 2;
  v.box(c - 4, 1, c - 4, c + 3, 3, c + 3, Stone); for (int k = 0; k < 30; k++) { const int w = 3 - k / 10; v.box(c - w, 4 + k, c - w, c + w - 1, 4 + k, c + w - 1, GraveStone); } v.box(c - 1, 34, c - 1, c, 36, c, GhostGlow);
  return v;
}

Volume belfry(Rng& r) {
  const int n = 34, h = r.range(58, 76);
  Volume v(n, h + 24, n);
  v.box(0, 0, 0, n - 1, 1, n - 1, GraveStone);
  for (int y = 2; y < h; y++) { const int in = 5 + y / 24; if (y % 24 == 0) v.box(in - 2, y, in - 2, n + 1 - in, y, n + 1 - in, GraveStone); hollow(v, in, y, in, n - 1 - in, y, n - 1 - in, BrickBlack, 2); v.box(in + 2, y, in + 2, n - 3 - in, y, n - 3 - in, y % 24 ? Air : Floor); }
  const int in = 5 + h / 24, c = n / 2;
  for (int y = h - 16; y < h - 3; y++) for (int a = -4; a < 4; a++) if (std::abs(a) < 3 + (y < h - 7)) { v.box(c + a, y, in - 1, c + a, y, in + 2, Air); v.box(c + a, y, n - 3 - in, c + a, y, n - in, Air); v.box(in - 1, y, c + a, in + 2, y, c + a, Air); v.box(n - 3 - in, y, c + a, n - in, y, c + a, Air); }
  v.box(in, h, in, n - 1 - in, h, n - 1 - in, GraveStone);
  for (int k = 0; k < 22; k++) { const int q = in - 1 + k / 2; if (q >= c) break; v.box(q, h + 1 + k, q, n - 1 - q, h + 1 + k, n - 1 - q, SlateRoof); }
  limb(v, {float(c), float(h), float(c)}, {float(c), float(h) - 7, float(c)}, .9f, .9f, MetalDark); disc(v, float(c), float(c), 3.4f, h - 13, h - 7, Gold); disc(v, float(c), float(c), 4.2f, h - 14, h - 13, Gold);
  for (int y = 14; y < h - 20; y += 12) for (int side : {5 + y / 24, n - 6 - y / 24}) { v.box(c - 1, y, side, c, y + 5, side, GhostGlow); v.box(side, y, c - 1, side, y + 5, c, GhostGlow); }
  v.box(c - 3, 2, 0, c + 2, 11, 8, Air);
  return v;
}

const std::pair<const char*, Volume (*)(Rng&)> kShapes[] = {
    {"lodge", lodge}, {"great_tree", greatTree}, {"ruin", ruin}, {"totems", totems}, {"den", den},
    {"spire", spire}, {"brood", brood}, {"hatchery", hatchery}, {"ribs", ribs}, {"maw", maw},
    {"foundry", foundry}, {"data_core", dataCore}, {"reactor", reactor}, {"gantry", gantry}, {"ziggurat", ziggurat},
    {"shell", shell}, {"coral", coral}, {"pearl", pearl}, {"wreck", wreck}, {"palace", palace},
    {"mausoleum", mausoleum}, {"chapel", chapel}, {"dead_house", deadHouse}, {"crypts", crypts}, {"belfry", belfry}};

// Whatever no longer touches the ground through its neighbours goes, and so do empty layers on top.
Volume tidy(const Volume& v, int sunk) {
  std::vector<uint8_t> held(v.v.size(), 0);
  std::vector<IVec3> open;
  auto reach = [&](int x, int y, int z) { if (v.get(x, y, z) && !held[v.idx(x, y, z)]) { held[v.idx(x, y, z)] = 1; open.push_back({x, y, z}); } };
  for (int z = 0; z < v.nz; z++) for (int x = 0; x < v.nx; x++) reach(x, 0, z);
  int top = 0;
  while (!open.empty()) {
    const IVec3 p = open.back(); open.pop_back();
    top = std::max(top, p.y);
    reach(p.x + 1, p.y, p.z); reach(p.x - 1, p.y, p.z); reach(p.x, p.y + 1, p.z); reach(p.x, p.y - 1, p.z); reach(p.x, p.y, p.z + 1); reach(p.x, p.y, p.z - 1);
  }
  Volume o(v.nx, top + 1 + sunk, v.nz);
  for (int y = -sunk; y <= top; y++) for (int z = 0; z < v.nz; z++) for (int x = 0; x < v.nx; x++) { const size_t i = v.idx(x, std::max(y, 0), z); if (held[i]) o.set(x, y + sunk, z, v.v[i]); }
  return o;
}
}  // namespace

bool isDwelling(const std::string& shape) { for (auto& s : kShapes) if (shape == s.first) return true; return false; }
std::string dwellingName(const std::string& shape) {
  static const std::pair<const char*, const char*> names[] = {{"great_tree", "Great tree"}, {"ruin", "Overgrown ruin"}, {"totems", "Totem circle"}, {"brood", "Brood nest"}, {"ribs", "Rib hall"},
    {"data_core", "Data core"}, {"shell", "Shell house"}, {"coral", "Coral tower"}, {"pearl", "Pearl dome"}, {"wreck", "Old wreck"}, {"dead_house", "Empty house"}};
  for (auto& [id, name] : names) if (shape == id) return name;
  std::string n = shape;
  if (!n.empty()) n[0] = char(n[0] - 32);
  return n;
}
Volume makeDwelling(const std::string& shape, Rng& r, int sunk) {
  for (auto& s : kShapes) if (shape == s.first) return tidy(s.second(r), sunk);
  return {};
}

}  // namespace neo
