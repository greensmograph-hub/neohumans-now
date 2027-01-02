// Plants, lamps and clutter of the other peoples (assets/data/habitats.txt). Same rules as street_props.cpp,
// except that the big plants use coarser blocks, as the trees do.
#include "client/street_props.h"
#include "core/random.h"

namespace neo {
using namespace mat;
namespace {
void branch(Volume& v, Vec3 a, Vec3 b, float ra, float rb, uint8_t m) {
  const int n = int(length(b - a) * 1.6f) + 1;
  for (int i = 0; i <= n; i++) {
    const float t = float(i) / float(n), r = lerp(ra, rb, t);
    const Vec3 c = lerp(a, b, t);
    for (int y = int(c.y - r); y <= int(c.y + r); y++) for (int z = int(c.z - r); z <= int(c.z + r); z++) for (int x = int(c.x - r); x <= int(c.x + r); x++)
      if (length(Vec3{float(x) + .5f, float(y) + .5f, float(z) + .5f} - c) <= r + .1f) v.set(x, y, z, m);
  }
}
void crown(Volume& v, Vec3 c, Vec3 r, uint8_t a, uint8_t b, uint32_t seed) {
  for (int y = 0; y < v.ny; y++) for (int z = 0; z < v.nz; z++) for (int x = 0; x < v.nx; x++) {
    const Vec3 d{(float(x) + .5f - c.x) / r.x, (float(y) + .5f - c.y) / r.y, (float(z) + .5f - c.z) / r.z};
    const float n = valueNoise(float(x) * .5f + float(y) * .35f, float(z) * .5f - float(y) * .35f, seed) - .5f;
    if (dot(d, d) + n * .8f < .9f) v.set(x, y, z, n > .1f ? b : a);
  }
}
}  // namespace

float propVoxel(PropType t) {
  switch (t) {
    case PropType::JungleTree: return .25f;
    case PropType::SporeStalk: case PropType::CoralTree: case PropType::Yew: return .2f;
    default: return .125f;
  }
}

Volume habitatProp(PropType t) {
  switch (t) {
    // ---- jungle
    case PropType::JungleTree: {
      Volume v(29, 48, 29);
      const Vec3 mid{14.5f, 0, 14.5f};
      for (int k = 0; k < 5; k++) { const float a = float(k) * kTau / 5; branch(v, mid + Vec3{0, 5.6f, 0}, mid + Vec3{std::sin(a) * 5.6f, 0, std::cos(a) * 5.6f}, 1.5f, .8f, Bark); }
      branch(v, mid, mid + Vec3{.8f, 32, 0}, 2.1f, 1.3f, Bark);
      for (int k = 0; k < 4; k++) {
        const float a = float(k) * kTau / 4 + .6f;
        const Vec3 tip = mid + Vec3{std::sin(a) * 7.2f, 33.6f + float(k % 2) * 4.8f, std::cos(a) * 7.2f};
        branch(v, mid + Vec3{.4f, 24, 0}, tip, 1.1f, .7f, Bark);
        crown(v, tip + Vec3{0, 1.6f, 0}, {6.8f, 4, 6.8f}, LeafJungle, k % 2 ? LeafLime : LeafDark, 3 + uint32_t(k));
      }
      crown(v, mid + Vec3{.8f, 42.4f, 0}, {8, 5.1f, 8}, LeafJungle, LeafLime, 9);
      for (int k = 0; k < 7; k++) {   // hanging vines
        const int x = 6 + int(hash2f(k, 1, 4) * 17), z = 6 + int(hash2f(k, 2, 4) * 17);
        int y = 47;
        while (y > 0 && !v.get(x, y, z)) y--;
        while (y > 0 && v.get(x, y, z)) y--;
        if (y > 16) v.box(x, y - 4 - int(hash2f(k, 3, 4) * 10), z, x, y, z, Moss);
      }
      v.box(14, 47, 14, 15, 47, 15, LeafJungle);
      return v;
    }
    case PropType::Fern: {
      Volume v(16, 12, 16);
      v.box(7, 0, 7, 8, 3, 8, LeafDark);
      for (int k = 0; k < 11; k++) { const float a = float(k) * kTau / 11, up = k % 3 == 0 ? 2.3f : 1.75f; for (float r = 0; r < 7.6f; r += .4f) { const int y = int(2 + r * up - r * r * (k % 3 == 0 ? .14f : .2f)); const int x = int(8 + std::sin(a) * r), z = int(8 + std::cos(a) * r); v.set(x, y, z, k % 2 ? LeafJungle : LeafLime); if (r > 1.5f && r < 6.5f) v.set(x + (std::fabs(std::cos(a)) > .6f ? 1 : 0), y, z + (std::fabs(std::cos(a)) > .6f ? 0 : 1), LeafJungle); } }
      v.box(8, 9, 8, 8, 11, 8, LeafLime);
      return v;
    }
    case PropType::BonePile: {
      Volume v(16, 8, 14);
      v.ellipsoid({8, 0, 7}, {7, 3.5f, 6}, BoneWhite, 2, .8f);
      for (int k = 0; k < 4; k++) branch(v, {3 + float(k) * 3, 1, 3}, {2 + float(k) * 3.6f, 6, 10}, .6f, .5f, BoneWhite);
      v.box(6, 3, 1, 10, 6, 5, BoneWhite); v.set(7, 5, 1, Black); v.set(9, 5, 1, Black); v.box(7, 3, 1, 9, 3, 1, Black); v.box(7, 7, 2, 9, 7, 4, BoneWhite);
      return v;
    }
    case PropType::Totem: {
      Volume v(10, 32, 7);
      v.box(3, 0, 2, 6, 31, 5, Bark);
      for (int y : {3, 12, 21}) { v.box(2, y, 1, 7, y + 6, 5, y == 12 ? Hide : WoodLight); v.box(3, y + 4, 0, 3, y + 5, 1, LampGlow); v.box(6, y + 4, 0, 6, y + 5, 1, LampGlow); v.box(3, y + 1, 0, 6, y + 1, 1, BoneWhite); }
      v.box(0, 23, 3, 1, 27, 3, Hide); v.box(8, 23, 3, 9, 27, 3, Hide); v.box(2, 29, 3, 2, 31, 3, BoneWhite); v.box(7, 29, 3, 7, 31, 3, BoneWhite);
      return v;
    }
    case PropType::Brazier: {
      Volume v(7, 16, 7);
      for (int x : {1, 5}) for (int z : {1, 5}) v.box(x, 0, z, x, 7, z, WoodDark);
      v.box(1, 8, 1, 5, 9, 5, StoneDark); v.box(0, 10, 0, 6, 10, 6, StoneDark); v.box(1, 10, 1, 5, 12, 5, HotGlow); v.box(2, 13, 2, 4, 14, 4, LampGlow); v.set(3, 15, 3, LampGlow);
      return v;
    }
    // ---- hive
    case PropType::EggPod: {
      Volume v(11, 14, 11);
      v.ellipsoid({5.5f, 5, 5.5f}, {5, 6.4f, 5}, Resin); v.ellipsoid({5.5f, 8.5f, 5.5f}, {3.9f, 5.5f, 3.9f}, HiveGlow);
      for (int k = 0; k < 4; k++) { const float a = float(k) * kTau / 4 + .8f; branch(v, {5.5f + std::sin(a) * 5, 0, 5.5f + std::cos(a) * 5}, {5.5f + std::sin(a) * 3, 11, 5.5f + std::cos(a) * 3}, .7f, .5f, ChitinDark); }
      v.set(5, 0, 5, Resin); v.set(5, 13, 5, HiveGlow);
      return v;
    }
    case PropType::SporeStalk: {
      Volume v(26, 45, 26);
      for (int y = 0; y < 38; y++) { const float x = 13 + std::sin(float(y) * .13f) * 2.4f, z = 13 + std::cos(float(y) * .1f) * 1.6f, r = 2.1f - float(y) * .024f; branch(v, {x, float(y), z}, {x, float(y) + 1, z}, r, r, y % 7 == 6 ? ChitinDark : Chitin); }
      auto cap = [&](float x, float y, float z, float r, uint8_t m) { for (int k = 0; k < int(r * .75f); k++) { const float q = r * std::sqrt(1 - std::pow(float(k) / (r * .75f), 2.f)); for (int b = 0; b < 26; b++) for (int a = 0; a < 26; a++) { const float d = length(Vec2{float(a) + .5f - x, float(b) + .5f - z}); if (d < q) v.set(a, int(y) + k, b, k == 0 && d > r * .35f && (a + b) % 3 ? uint8_t(HiveGlow) : m); } } };
      cap(11.5f, 37, 11.5f, 11, Resin);
      branch(v, {14, 20, 13}, {20, 26, 17}, 1, .8f, Chitin); cap(20, 26, 17, 5.2f, Chitin);
      branch(v, {14, 12, 14}, {7, 17, 19}, 1, .8f, Chitin); cap(7, 17, 19, 4.6f, Chitin);
      v.box(11, 44, 11, 12, 44, 12, ChitinDark);
      return v;
    }
    case PropType::GlowBulb: {
      Volume v(7, 28, 10);
      for (int y = 0; y < 24; y++) v.box(3, y, 2 + y * y / 190, 3 + (y < 9), y, 2 + y * y / 190 + (y < 14), y % 5 == 4 ? ChitinDark : Chitin);
      branch(v, {3.5f, 24, 5}, {3.5f, 25, 7}, 1, 1, Chitin); v.ellipsoid({3.5f, 21.5f, 7}, {2.6f, 3.4f, 2.6f}, HiveGlow); v.box(2, 24, 5, 4, 25, 8, ChitinDark); v.box(3, 26, 5, 3, 27, 5, ChitinDark);
      return v;
    }
    case PropType::Tendrils: {
      Volume v(12, 10, 12);
      for (int k = 0; k < 9; k++) { const float a = float(k) * 2.4f, d = 1 + hash2f(k, 1, 3) * 3.6f, h = 4 + hash2f(k, 2, 3) * 5; const Vec3 b{6 + std::sin(a) * d, 0, 6 + std::cos(a) * d}; for (float y = 0; y < h; y += .5f) v.set(int(b.x + std::sin(a + y * .5f) * y * .16f), int(y), int(b.z + std::cos(a + y * .5f) * y * .16f), y > h - 1.2f ? HiveGlow : k % 2 ? Chitin : Resin); }
      v.box(5, 0, 5, 6, 8, 6, Chitin); v.box(5, 9, 5, 6, 9, 6, HiveGlow);
      return v;
    }
    case PropType::ChitinShard: {
      Volume v(15, 24, 13);
      branch(v, {7, 0, 6}, {9, 22, 7}, 4.2f, .9f, Chitin); branch(v, {4, 0, 5}, {1.5f, 13, 4}, 2.8f, .7f, ChitinDark); branch(v, {10, 0, 8}, {13, 9, 11}, 2.4f, .7f, ChitinDark);
      v.box(8, 21, 6, 9, 23, 7, Chitin);
      return v;
    }
    // ---- machine
    case PropType::Pylon: {
      Volume v(13, 48, 13);
      v.box(1, 0, 1, 11, 1, 11, PlateLight); v.box(3, 2, 3, 9, 5, 9, PlateDark);
      for (int y = 6; y < 42; y++) { const int w = y < 24 ? 2 : 1; v.box(6 - w, y, 6 - w, 6 + w, y, 6 + w, y % 8 == 0 ? PlateLight : PlateDark); if (y % 8 > 4) for (int k : {6 - w, 6 + w}) { v.set(k, y, 6, CyanGlow); v.set(6, y, k, CyanGlow); } }
      for (int y : {30, 35, 40}) { const int w = y == 35 ? 6 : 5; for (int z = 0; z < 13; z++) for (int x = 0; x < 13; x++) { const float d = length(Vec2{float(x) - 6, float(z) - 6}); if (d < float(w) + .3f) v.set(x, y, z, d > float(w) - 1 ? PlateLight : PlateDark); } }
      v.ellipsoid({6.5f, 44, 6.5f}, {3, 3.4f, 3}, CyanGlow); v.box(6, 46, 6, 6, 47, 6, CyanGlow);
      return v;
    }
    case PropType::ServerStack: {
      Volume v(11, 20, 9);
      v.box(0, 0, 0, 10, 19, 8, PlateDark); v.box(0, 0, 0, 10, 0, 8, MetalDark); v.box(0, 19, 0, 10, 19, 8, PlateLight);
      for (int y = 2; y < 18; y += 3) for (int z : {0, 8}) { v.box(1, y, z, 9, y, z, Black); for (int x = 2; x < 9; x += 2) if (hash2f(x, y, uint32_t(z)) < .6f) v.set(x, y, z, hash2f(x, y, 9) < .8f ? CyanGlow : HotGlow); }
      return v;
    }
    case PropType::ScrapHeap: {
      Volume v(20, 10, 18);
      v.ellipsoid({10, 0, 9}, {9.4f, 6.5f, 8.4f}, PlateRust, 4, .6f);
      for (int k = 0; k < 9; k++) { const int x = 2 + int(hash2f(k, 1, 6) * 12), z = 2 + int(hash2f(k, 2, 6) * 11), y = int(hash2f(k, 3, 6) * 4); v.box(x, y, z, x + 2 + k % 3, y + 2, z + 1 + k % 4, k % 3 == 0 ? PlateLight : k % 3 == 1 ? PlateDark : Steel); }
      branch(v, {8, 2, 8}, {15, 9, 6}, .7f, .6f, MetalDark); branch(v, {9, 2, 10}, {4, 8, 14}, .7f, .6f, Steel); v.set(10, 6, 5, RedGlow);
      v.box(9, 4, 8, 10, 9, 9, PlateDark);
      return v;
    }
    case PropType::CoolantTank: {
      Volume v(12, 20, 12);
      for (int y = 0; y < 18; y++) for (int z = 0; z < 12; z++) for (int x = 0; x < 12; x++) if (length(Vec2{float(x) - 5.5f, float(z) - 5.5f}) < (y == 17 ? 4.4f : 5.7f)) v.set(x, y, z, y < 2 || y == 16 || y == 8 ? PlateLight : y > 9 && y < 14 ? CyanGlow : PlateDark);
      v.box(5, 18, 5, 6, 19, 6, Yellow); v.box(3, 18, 5, 8, 18, 6, Yellow);
      return v;
    }
    case PropType::Mast: {
      Volume v(20, 72, 20);
      v.box(5, 0, 5, 14, 2, 14, PlateLight);
      for (int y = 3; y < 64; y++) { const int w = 4 - y / 18; for (int x : {9 - w, 10 + w}) for (int z : {9 - w, 10 + w}) v.set(x, y, z, PlateRust); const int k = y % (2 * w + 2); for (int e : {9 - w, 10 + w}) { v.set(9 - w + k, y, e, PlateDark); v.set(e, y, 10 + w - k, PlateDark); } }
      for (int y : {24, 40, 54}) { const int w = y == 40 ? 9 : 7; v.box(9 - w, y, 9, 10 + w, y + 1, 10, PlateLight); v.box(9, y + 3, 9 - w, 10, y + 4, 10 + w, PlateLight); for (int e : {9 - w, 10 + w}) { v.box(e, y - 2, 9, e, y, 10, CyanGlow); v.box(9, y + 1, e, 10, y + 3, e, HotGlow); } v.box(6, y, 6, 13, y + 4, 13, PlateDark); }
      v.box(9, 64, 9, 10, 70, 10, MetalDark); v.box(9, 71, 9, 10, 71, 10, RedGlow);
      return v;
    }
    // ---- reef
    case PropType::CoralTree: {
      Volume v(26, 30, 26);
      branch(v, {13, 0, 13}, {13, 9, 13}, 2.9f, 2, CoralRed);
      for (int k = 0; k < 6; k++) {
        const float a = float(k) * kTau / 6 + .3f; const Vec3 m{13 + std::sin(a) * 5.5f, 15 + float(k % 2) * 3, 13 + std::cos(a) * 5.5f};
        branch(v, {13, 7, 13}, m, 1.8f, 1.2f, CoralRed);
        for (int j = -1; j < 2; j++) { const float b = a + float(j) * .75f; const Vec3 e{m.x + std::sin(b) * 5, m.y + 6.5f + float(j == 0) * 3, m.z + std::cos(b) * 5}; branch(v, m, e, 1.2f, .8f, CoralRed); branch(v, e, e + Vec3{0, 1, 0}, 1, 1, CoralGold); }
      }
      branch(v, {13, 9, 13}, {13, 28, 13}, 1.7f, .8f, CoralRed); v.box(12, 27, 12, 13, 29, 13, CoralGold);
      return v;
    }
    case PropType::BrainCoral: {
      Volume v(16, 10, 16);
      v.ellipsoid({8, 2, 8}, {7.9f, 8, 7.9f}, CoralViolet);
      for (int z = 0; z < 16; z++) for (int x = 0; x < 16; x++) for (int y = 9; y >= 0; y--) if (v.get(x, y, z)) { const float n = std::fabs(valueNoise(float(x) * .42f, float(z) * .42f, 5) - .5f); if (n < .09f) v.set(x, y, z, CoralGold); break; }
      return v;
    }
    case PropType::KelpStalk: {
      Volume v(13, 48, 13);
      for (int k = 0; k < 3; k++) {
        const int top = k == 0 ? 48 : 30 + k * 5;
        for (int y = 0; y < top; y++) { const float a = float(y) * .17f + float(k) * 2.1f, d = 1.2f + float(k) * .8f; const int x = int(6.5f + std::sin(a) * d + float(k - 1)), z = int(6.5f + std::cos(a) * d); v.set(x, y, z, Kelp); v.set(x, y, z + 1, Kelp); if (y % 4 == k) { const int s = y % 8 < 4 ? 1 : -1; for (int q = 1; q < 5; q++) { v.set(x + s * q, y + q / 2, z, q > 3 ? LeafLime : Kelp); v.set(x, y + q / 2, z + s * q, Kelp); } } }
      }
      return v;
    }
    case PropType::Clam: {
      Volume v(15, 10, 13);
      for (int z = 0; z < 13; z++) for (int x = 0; x < 15; x++) {
        const float dx = (float(x) - 7) / 7.4f, dz = (float(z) - 12) / 12.4f, d = dx * dx + dz * dz;
        if (d > 1) continue;
        const int rib = int(std::fabs(std::sin(std::atan2(dx, -dz + .05f) * 6)) * 2), in = int((1 - d) * 3);
        v.box(x, 0, z, x, 1 + rib - (in > 2), z, Nacre);
        v.box(x, 4 + (12 - z) / 3 + in / 2, z, x, 5 + (12 - z) / 3 + in / 2, z, rib ? Nacre : CoralRed);
      }
      v.box(3, 1, 11, 11, 7, 12, Nacre); v.box(4, 2, 5, 10, 2, 10, CoralViolet); v.ellipsoid({7.5f, 4, 7}, {1.8f, 1.8f, 1.8f}, LampGlow); v.box(6, 9, 2, 8, 9, 4, Nacre);
      return v;
    }
    case PropType::PearlLamp: {
      Volume v(7, 28, 7);
      for (int y = 0; y < 21; y++) { const float r = y < 3 ? 2.9f - float(y) * .4f : 1.2f + .4f * std::sin(float(y) * .7f); branch(v, {3.5f, float(y) + .5f, 3.5f}, {3.5f, float(y) + .6f, 3.5f}, r, r, y % 6 == 5 ? Nacre : CoralRed); }
      v.ellipsoid({3.5f, 24, 3.5f}, {3, 3, 3}, LampGlow); for (int k : {0, 6}) { v.box(k, 20, 3, k, 25, 3, Nacre); v.box(3, 20, k, 3, 25, k, Nacre); } v.box(1, 20, 1, 5, 20, 5, Nacre); v.set(3, 27, 3, Nacre);
      return v;
    }
    // ---- grave
    case PropType::Headstone: {
      Volume v(7, 10, 3);
      v.box(0, 0, 0, 6, 0, 2, StoneDark); v.box(1, 1, 1, 5, 8, 1, GraveStone); v.box(2, 9, 1, 4, 9, 1, GraveStone); v.box(2, 5, 1, 4, 5, 1, StoneDark); v.set(3, 4, 1, StoneDark); v.set(3, 6, 1, StoneDark); v.set(1, 8, 1, Moss); v.set(1, 7, 1, Moss);
      return v;
    }
    case PropType::GraveLantern: {
      Volume v(7, 24, 7);
      v.box(1, 0, 1, 5, 1, 5, StoneDark); v.box(3, 2, 3, 3, 15, 3, MetalDark); v.box(2, 15, 2, 4, 15, 4, MetalDark);
      v.box(1, 16, 1, 5, 16, 5, MetalDark); v.box(2, 17, 2, 4, 20, 4, GhostGlow); for (int x : {1, 5}) for (int z : {1, 5}) v.box(x, 17, z, x, 20, z, MetalDark); v.box(0, 21, 0, 6, 21, 6, SlateRoof); v.box(1, 22, 1, 5, 22, 5, SlateRoof); v.set(3, 23, 3, MetalDark);
      return v;
    }
    case PropType::Angel: {
      Volume v(19, 32, 11);
      v.box(4, 0, 1, 14, 4, 9, StoneDark); v.box(5, 5, 2, 13, 6, 8, GraveStone);
      for (int y = 7; y < 21; y++) { const int w = y < 15 ? 3 - (y - 7) / 5 : 2; v.box(9 - w, y, 4, 9 + w, y, 7, GraveStone); }
      v.box(8, 21, 4, 10, 24, 6, GraveStone); v.box(7, 23, 5, 11, 24, 7, Stone);                        // bowed head, hair
      v.box(7, 15, 2, 11, 17, 4, GraveStone);                                                             // hands over the face of the sword
      v.box(9, 7, 2, 9, 15, 2, StoneDark);
      for (int k = 0; k < 8; k++) for (int s : {-1, 1}) { const int x = 9 + s * (2 + k); v.box(x, 10 + k, 8, x, 22 + std::min(k, 9 - k) * 2 + k / 2, 8, k % 2 ? Stone : GraveStone); }
      v.box(4, 29, 8, 4, 31, 8, GraveStone); v.box(4, 20, 8, 4, 29, 8, GraveStone); v.box(14, 29, 8, 14, 31, 8, GraveStone); v.box(14, 20, 8, 14, 29, 8, GraveStone);
      return v;
    }
    case PropType::IronFence: {
      Volume v(16, 12, 3);
      for (int x = 1; x < 16; x += 2) { v.box(x, 0, 1, x, 10, 1, MetalDark); v.set(x, 11, 1, Gold); }
      v.box(0, 2, 1, 15, 2, 1, MetalDark); v.box(0, 8, 1, 15, 8, 1, MetalDark);
      for (int x : {0, 15}) v.box(x, 0, 0, x, 10, 2, GraveStone);
      return v;
    }
    case PropType::Yew: {
      Volume v(30, 40, 30);
      for (int y = 0; y < 22; y++) { const float x = 15 + std::sin(float(y) * .22f) * 1.8f, r = 2.7f - float(y) * .06f; branch(v, {x, float(y), 15}, {x, float(y) + 1, 15}, r, r, DeadWood); }
      for (int k = 0; k < 7; k++) {
        const float a = float(k) * 2.4f, l = 8 + float(k % 3) * 2; const Vec3 from{15, 12 + float(k) * 1.6f, 15}, to{15 + std::sin(a) * l, 20 + float(k) * 2.2f, 15 + std::cos(a) * l};
        branch(v, from, to, 1.2f, .6f, DeadWood);
        if (k % 3) crown(v, to, {5.5f, 2.6f, 5.5f}, LeafBlack, DeadWood, 20 + uint32_t(k));
      }
      branch(v, {15, 20, 15}, {17, 38, 15}, 1.3f, .7f, DeadWood); crown(v, {17, 35, 15}, {6, 3, 6}, LeafBlack, LeafBlack, 31); v.box(16, 37, 14, 17, 39, 15, DeadWood);
      for (int k = 0; k < 4; k++) { const float a = float(k) * kTau / 4 + .4f; branch(v, {15, 4, 15}, {15 + std::sin(a) * 6, 0, 15 + std::cos(a) * 6}, 1.3f, .7f, DeadWood); }
      return v;
    }
    default: return {};
  }
}
}  // namespace neo
