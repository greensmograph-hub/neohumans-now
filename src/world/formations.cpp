#include "world/formations.h"

namespace neo {
using namespace mat;

static uint8_t stoneAt(RockKind k, int x, int y, int z, uint32_t seed) {
  if (k == RockKind::Granite) return valueNoise(float(x) * .16f + float(y) * .1f, float(z) * .16f + float(y) * .13f, seed) > .58f ? StoneDark : Stone;
  // Beds of sandstone, gently wavy, each a few voxels thick.
  const float bed = float(y) + valueNoise(float(x) * .07f, float(z) * .07f, seed) * 5;
  const float h = hash2f(int(bed / 4), 1, seed);
  return h < .38f ? SandstoneRed : h < .76f ? Sandstone : SandstonePale;
}

// Lays moss or snow on whatever faces the sky.
static void coat(Volume& v, uint8_t cap, uint32_t seed) {
  if (!cap) return;
  for (int z = 0; z < v.nz; z++) for (int x = 0; x < v.nx; x++)
    for (int y = v.ny - 1; y > kSunk; y--) if (v.get(x, y, z)) {
      if (valueNoise(float(x) * .2f, float(z) * .2f, seed) > (cap == SnowCap ? .22f : .42f)) v.set(x, y, z, cap);
      break;
    }
}

Volume makePillar(Rng& r, RockKind k, float radius, float height, uint8_t cap) {
  const uint32_t s = r.next();
  const float R = radius / .25f, lean = r.range(-.12f, .12f);
  const int h = int(height / .25f) + kSunk, n = int(R * 2.5f) + 4 + int(std::fabs(lean) * float(h));
  Volume v(n, h, n);
  for (int y = 0; y < h; y++) {
    const float t = clamp01(float(y - kSunk) / float(h - kSunk));
    float w;
    if (k == RockKind::Red) {
      // Wide foot, worn neck, hard cap.
      w = lerp(1.f, .52f, smoothstep(0, .6f, t)) + .42f * smoothstep(.70f, .78f, t) - .35f * smoothstep(.93f, 1, t);
      w *= .9f + .2f * hash2f(y / 3, 4, s);
    } else {
      w = lerp(1.f, .5f, std::pow(t, .8f)) * (.9f + .2f * hash2f(y / 5, 4, s)) - .25f * smoothstep(.9f, 1, t);
    }
    const float cx = float(n) * .5f + lean * float(y - h / 2), cz = float(n) * .5f;
    for (int z = 0; z < n; z++) for (int x = 0; x < n; x++) {
      const float dx = float(x) + .5f - cx, dz = float(z) + .5f - cz, a = std::atan2(dx, dz);
      const float rough = .78f + .44f * valueNoise(a * 1.9f + 9, float(y) * .06f, s + 3);
      if (std::sqrt(dx * dx + dz * dz) < R * w * rough) v.set(x, y, z, stoneAt(k, x, y, z, s));
    }
  }
  coat(v, cap, s + 8);
  return v;
}

Volume makeArch(Rng& r, RockKind k, float span, float height, uint8_t cap) {
  const uint32_t s = r.next();
  const float thick = std::max(2.2f, span * .22f) / .25f, a = span * .5f / .25f, b = height / .25f;
  const int nx = int(a * 2 + thick * 2.2f) + 4, ny = int(b) + kSunk + 2, nz = int(thick * 1.9f) + 4;
  Volume v(nx, ny, nz);
  const float cx = float(nx) * .5f, cz = float(nz) * .5f;
  for (int y = 0; y < ny; y++) for (int z = 0; z < nz; z++) for (int x = 0; x < nx; x++) {
    const float h = std::max(0.f, float(y - kSunk)), dx = (float(x) + .5f - cx), dz = float(z) + .5f - cz;
    const float n = valueNoise(float(x) * .12f + float(z) * .05f, float(y) * .12f + float(z) * .07f, s) - .5f;
    const float out = length(Vec2{dx / (a + thick * (1 + n * .5f)), h / b}), in = length(Vec2{dx / (a * (1 - n * .2f)), h / (b - thick * (.85f + n * .4f))});
    if (out > 1 || in < 1) continue;
    // The legs are the thickest part.
    if (std::fabs(dz) > thick * (.58f + .3f * (1 - h / b) + n * .5f)) continue;
    v.set(x, y, z, stoneAt(k, x, y, z, s));
  }
  coat(v, cap, s + 8);
  return v;
}

Volume makeCrag(Rng& r, RockKind k, float radius, float height, uint8_t cap) {
  const uint32_t s = r.next();
  const float R = radius / .25f, H = height / .25f;
  const int n = int(R * 2) + 6, h = int(H) + kSunk + 1;
  Volume v(n, h, n);
  for (int z = 0; z < n; z++) for (int x = 0; x < n; x++) {
    const float dx = float(x) + .5f - float(n) * .5f, dz = float(z) + .5f - float(n) * .5f, d = std::sqrt(dx * dx + dz * dz) / R;
    const float block = hash2f(int(std::floor(float(x) / 5 + valueNoise(float(z) * .1f, 3, s) * 2)), int(std::floor(float(z) / 6 + valueNoise(float(x) * .1f, 7, s) * 2)), s);
    const float edge = d + (valueNoise(float(x) * .15f, float(z) * .15f, s + 1) - .5f) * .45f;
    if (edge > 1) continue;
    const int top = kSunk + int(H * (1 - edge * edge * .7f) * (.45f + .55f * block));
    for (int y = 0; y <= std::min(top, h - 1); y++) v.set(x, y, z, stoneAt(k, x, y, z, s));
  }
  coat(v, cap, s + 8);
  return v;
}

Volume makeCabin(Rng& r) {
  const int w = r.range(26, 32), d = r.range(22, 26), wall = 11, rise = d / 2 - 2;
  const uint8_t roof = r.chance(.5f) ? Shingle : ShingleRed;
  Volume v(w, kSunk + wall + rise + 6, d);
  const int g = kSunk;
  v.box(1, 0, 2, w - 2, g - 1, d - 3, StoneDark);
  v.box(1, g, 2, w - 2, g + wall, d - 3, WoodDark);
  v.box(2, g + 1, 3, w - 3, g + wall, d - 4, Air);
  v.box(2, g, 3, w - 3, g, d - 4, Floor);
  for (int y = 0; y < rise; y++) { v.box(1, g + wall + y, 2 + y, w - 2, g + wall + y, d - 3 - y, WoodLight); v.box(2, g + wall + y, 4 + y, w - 3, g + wall + y, d - 5 - y, Air); }
  for (int y = 0; y <= rise; y++) for (int k : {y, d - 1 - y}) v.box(0, g + wall - 1 + y, k, w - 1, g + wall + y, k, roof);
  v.box(w / 2 - 2, g + 1, 2, w / 2 + 1, g + 8, 2, Door);
  for (int x : {4, w - 8}) { v.box(x, g + 4, 2, x + 3, g + 7, 2, GlassLit); v.box(x, g + 4, d - 3, x + 3, g + 7, d - 3, Glass); }
  v.box(w - 6, 0, d / 2 + 3, w - 3, v.ny - 2, d / 2 + 6, Stone);
  return v;
}

Volume makeWatchtower(Rng& r) {
  const int w = 16, deck = kSunk + 26 + r.range(0, 6);
  Volume v(w, deck + 15, w);
  for (int x : {1, w - 3}) for (int z : {1, w - 3}) v.box(x, 0, z, x + 1, deck + 11, z + 1, Trunk);
  for (int y = kSunk; y < deck; y++) {  // cross braces
    const int k = (y - kSunk) % 22, a = 2 + (k < 11 ? k : 21 - k);
    for (int z : {1, w - 2}) { v.box(a, y, z, a, y + 1, z, WoodLight); v.box(w - 1 - a, y, z, w - 1 - a, y + 1, z, WoodLight); }
    for (int x : {1, w - 2}) { v.box(x, y, a, x, y + 1, a, WoodLight); v.box(x, y, w - 1 - a, x, y + 1, w - 1 - a, WoodLight); }
  }
  v.box(0, deck, 0, w - 1, deck, w - 1, WoodLight);
  for (int y : {deck + 2, deck + 4}) { v.box(0, y, 0, w - 1, y, 0, WoodDark); v.box(0, y, w - 1, w - 1, y, w - 1, WoodDark); v.box(0, y, 0, 0, y, w - 1, WoodDark); v.box(w - 1, y, 0, w - 1, y, w - 1, WoodDark); }
  for (int i = 0; i < 4; i++) v.box(i * 2, deck + 11 + i, i * 2, w - 1 - i * 2, deck + 11 + i, w - 1 - i * 2, ShingleRed);
  return v;
}

Volume makeTent(Rng& r) {
  const int w = 16, d = r.range(16, 20), h = 10;
  Volume v(w, kSunk + h + 1, d);
  v.box(0, 0, 0, w - 1, kSunk - 1, d - 1, Canvas);
  for (int y = 0; y < h; y++) {
    const int in = y * (w / 2 - 1) / (h - 1);
    for (int x : {in, w - 1 - in}) v.box(x, kSunk + y, 0, x, kSunk + y, d - 1, Canvas);
    v.box(in, kSunk + y, d - 1, w - 1 - in, kSunk + y, d - 1, Canvas);
  }
  v.box(w / 2 - 1, kSunk + h - 1, 0, w / 2, kSunk + h - 1, d - 1, Canvas);
  return v;
}

}  // namespace neo
