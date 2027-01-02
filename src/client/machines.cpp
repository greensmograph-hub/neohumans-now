// How machines look, and how the player gets people in and out of them.
#include "client/client.h"

namespace neo {
using namespace mat;

namespace {
constexpr float kBlock = .125f;
void wheels(Volume& v, int z0, int z1, int size = 5) {
  for (int z : {z0, z1}) for (int x : {0, v.nx - 2}) {
    v.box(x, 0, z, x + 1, size - 1, z + size - 1, Tire);
    for (int c : {z, z + size - 1}) for (int y : {0, size - 1}) v.box(x, y, c, x + 1, y, c, Air);
    v.box(x ? x + 1 : x, size / 2, z + size / 2, x ? x + 1 : x, size / 2, z + size / 2, Chrome);
  }
}
}  // namespace

// A rig of one piece on the pelvis bone. What turns by itself hangs on another: a gun turret on the
// chest, the main rotor on the head, the tail rotor on the right arm.
void Looks::buildMachines(Renderer& r) {
  auto rig = [&](const char* name, float height) -> Rig& { Rig& g = rigs_[name]; g.baseHeight = height; for (auto& j : g.joints) j = {}; return g; };
  auto put = [&](Rig& g, Bone b, const Volume& v, Vec3 origin) { g.parts.push_back({b, r.addModel(v, kBlock, origin), {}}); };
  // The three that stand parked in the streets use the very models that stand there.
  for (auto& [name, type, height] : {std::tuple<const char*, PropType, float>{"sedan", PropType::Sedan, 1.45f}, {"van", PropType::Van, 2.1f}, {"pickup", PropType::Pickup, 1.8f}})
    rig(name, height).parts.push_back({Pelvis, prop(type), {}});

  {
    Volume v(15, 14, 36);
    v.box(0, 2, 0, 14, 6, 35, TintA); v.box(0, 2, 0, 14, 2, 35, Black); v.box(0, 3, 11, 14, 5, 25, White); v.box(1, 7, 10, 13, 10, 27, Glass); v.box(1, 11, 12, 13, 11, 25, White);
    for (int z : {10, 18, 27}) for (int x : {1, 13}) v.box(x, 7, z, x, 10, z, White);
    v.box(0, 3, 0, 14, 6, 9, TintB); v.box(0, 3, 26, 14, 6, 34, TintB);
    v.box(0, 6, 0, 14, 6, 1, Air); v.box(0, 4, 35, 2, 5, 35, White); v.box(12, 4, 35, 14, 5, 35, White); v.box(0, 4, 0, 2, 5, 0, Red); v.box(12, 4, 0, 14, 5, 0, Red);
    v.box(2, 12, 18, 6, 13, 19, RedGlow); v.box(8, 12, 18, 12, 13, 19, CyanGlow); v.box(7, 12, 18, 7, 12, 19, MetalDark);
    v.box(2, 1, 35, 12, 4, 35, MetalDark); wheels(v, 4, 27);
    put(rig("cruiser", 1.55f), Pelvis, v, {7.5f, 0, 18});
  }
  {
    Volume v(7, 10, 18);
    v.box(2, 0, 0, 4, 4, 4, Tire); v.box(2, 0, 13, 4, 4, 17, Tire);
    for (int z : {0, 4, 13, 17}) for (int y : {0, 4}) v.box(2, y, z, 4, y, z, Air);
    for (int z : {2, 15}) v.box(2, 2, z, 4, 2, z, Chrome);
    v.box(2, 2, 5, 4, 4, 11, MetalDark); v.box(2, 5, 9, 4, 6, 13, TintA); v.box(2, 5, 1, 4, 5, 8, Black); v.box(2, 5, 0, 4, 6, 1, TintA); v.box(3, 3, 12, 3, 8, 14, Chrome);
    v.box(0, 8, 12, 6, 8, 12, MetalDark); v.box(2, 7, 13, 4, 8, 14, TintB); v.set(3, 7, 15, LampGlow); v.box(1, 2, 2, 1, 2, 8, Chrome); v.set(3, 5, 0, RedGlow);
    put(rig("motorcycle", 1.2f), Pelvis, v, {3.5f, 0, 9});
  }
  {  // The Long Bonnet: most of it is engine
    Volume v(16, 13, 44);
    v.box(0, 2, 0, 15, 5, 43, TintA); v.box(1, 6, 2, 14, 6, 40, TintA); v.box(0, 2, 0, 15, 2, 43, Black); v.box(2, 7, 8, 13, 9, 19, Glass); v.box(2, 10, 9, 13, 10, 17, TintA);
    for (int x : {2, 13}) v.box(x, 7, 8, x, 9, 9, TintA);
    v.box(4, 7, 24, 11, 7, 38, TintB); v.box(6, 8, 27, 9, 9, 34, MetalDark); v.box(7, 10, 29, 8, 10, 32, Chrome);          // the blower
    v.box(7, 3, 0, 8, 6, 43, TintB);
    for (int z = 22; z < 36; z += 4) for (int x : {0, 15}) v.box(x, 3, z, x, 3, z + 2, Chrome);                               // pipes
    v.box(0, 6, 0, 1, 10, 4, TintA); v.box(14, 6, 0, 15, 10, 4, TintA); v.box(0, 10, 0, 15, 10, 3, TintB);                    // wing
    v.box(0, 4, 43, 3, 4, 43, LampGlow); v.box(12, 4, 43, 15, 4, 43, LampGlow); v.box(0, 4, 0, 5, 4, 0, RedGlow); v.box(10, 4, 0, 15, 4, 0, RedGlow);
    v.box(6, 3, 0, 9, 5, 0, CyanGlow);
    wheels(v, 4, 34, 6);
    Rig& g = rig("long_bonnet", 1.5f);
    put(g, Pelvis, v, {8, 0, 22});
    g.joints[Chest] = {0, 1.35f, -1.1f};
    Volume t(5, 4, 10);
    t.box(0, 0, 0, 4, 1, 4, MetalDark); t.box(1, 2, 0, 3, 3, 4, TintB); for (int x : {1, 3}) t.box(x, 2, 5, x, 2, 9, Chrome);
    put(g, Chest, t, {2.5f, 0, 2.5f});
  }
  {
    Volume v(18, 19, 45);
    v.box(0, 3, 0, 17, 5, 44, MetalDark); v.box(0, 6, 28, 17, 10, 44, TintA); v.box(1, 11, 29, 16, 16, 38, TintA); v.box(2, 12, 38, 15, 15, 38, Glass); for (int x : {1, 16}) v.box(x, 12, 31, x, 15, 35, Glass);
    for (int x : {0, 17}) v.box(x, 6, 0, x, 10, 27, TintA);
    v.box(0, 6, 0, 17, 10, 0, TintA); for (int z = 3; z < 27; z += 6) for (int x : {0, 17}) v.box(x, 6, z, x, 10, z, TintB);
    v.box(2, 4, 44, 15, 9, 44, Steel); for (int x = 3; x < 16; x += 3) v.box(x, 4, 44, x, 9, 44, Black); v.box(0, 9, 44, 1, 10, 44, LampGlow); v.box(16, 9, 44, 17, 10, 44, LampGlow);
    v.box(5, 17, 30, 12, 17, 31, LampGlow); v.box(6, 6, 10, 11, 8, 15, MetalDark);
    wheels(v, 5, 33, 7); wheels(v, 13, 33, 7);
    Rig& g = rig("gun_truck", 2.4f);
    put(g, Pelvis, v, {9, 0, 22.5f});
    g.joints[Chest] = {0, 1.15f, -1.2f};
    Volume t(11, 11, 19);
    t.box(4, 0, 4, 6, 4, 6, MetalDark); t.box(3, 5, 1, 7, 7, 8, Steel); t.box(4, 6, 9, 4, 6, 18, MetalDark); t.box(6, 6, 9, 6, 6, 18, MetalDark); t.box(0, 3, 9, 10, 10, 9, TintB); t.box(4, 5, 9, 6, 7, 9, Air); t.box(8, 4, 3, 9, 6, 6, Yellow);
    put(g, Chest, t, {5.5f, 0, 5.5f});
  }
  {
    Volume v(20, 21, 48);
    v.box(0, 3, 0, 19, 17, 33, TintA); v.box(1, 3, 34, 18, 9, 47, TintA); v.box(1, 10, 34, 18, 16, 40, TintA); v.box(3, 12, 40, 16, 14, 40, Glass); for (int x : {1, 18}) v.box(x, 12, 36, x, 14, 38, Glass);
    for (int z = 2; z < 33; z += 5) for (int x : {0, 19}) v.box(x, 3, z, x, 17, z, Steel);
    v.box(0, 9, 0, 19, 10, 33, TintB); v.box(3, 18, 2, 16, 18, 31, Steel); v.box(4, 5, 0, 9, 15, 0, MetalDark); v.box(10, 5, 0, 15, 15, 0, Steel); v.box(8, 10, 0, 11, 11, 0, Gold);
    for (int x : {0, 19}) { v.box(x, 11, 14, x, 15, 18, Gold); v.box(x, 12, 15, x, 14, 17, TintA); }
    v.box(0, 2, 47, 19, 6, 47, Steel); v.box(1, 7, 47, 3, 8, 47, LampGlow); v.box(16, 7, 47, 18, 8, 47, LampGlow); v.box(8, 19, 30, 11, 20, 31, RedGlow); v.box(0, 2, 0, 19, 2, 47, Black);
    wheels(v, 4, 36, 7); wheels(v, 13, 36, 7);
    put(rig("bullion_van", 2.6f), Pelvis, v, {10, 0, 24});
  }
  {
    Volume v(28, 12, 54);
    for (int x : {0, 22}) { v.box(x, 0, 2, x + 5, 7, 51, Tire); v.box(x, 0, 0, x + 5, 1, 2, Air); v.box(x, 0, 51, x + 5, 1, 53, Air); for (int z = 3; z < 51; z += 3) v.box(x, 0, z, x + 5, 7, z, MetalDark); const int out = x ? 27 : 0; for (int z = 6; z < 50; z += 8) v.box(out, 2, z, out, 4, z + 3, Steel); v.box(x, 8, 0, x + 5, 8, 53, TintA); }
    v.box(6, 2, 2, 21, 8, 51, TintA); v.box(4, 9, 4, 23, 10, 44, TintA); for (int k = 0; k < 6; k++) v.box(6, 8 - k, 51 - k / 2, 21, 8 - k, 53 - k / 2, TintA);
    v.box(7, 10, 3, 20, 10, 12, MetalDark); for (int z = 4; z < 12; z += 2) v.box(8, 10, z, 19, 10, z, Black); v.box(5, 7, 52, 7, 8, 53, LampGlow); v.box(20, 7, 52, 22, 8, 53, LampGlow); v.box(0, 8, 24, 5, 8, 28, TintB); v.box(22, 8, 24, 27, 8, 28, TintB);
    Rig& g = rig("tank", 2.5f);
    put(g, Pelvis, v, {14, 0, 27});
    g.joints[Chest] = {0, 1.35f, -.3f};
    Volume t(20, 10, 46);
    t.box(2, 0, 2, 17, 6, 17, TintA); t.box(4, 0, 0, 15, 5, 20, TintA); t.box(1, 2, 4, 18, 4, 14, TintA); t.box(5, 7, 5, 9, 8, 9, MetalDark); t.box(12, 7, 6, 15, 7, 9, TintB); t.box(8, 1, 20, 11, 5, 23, MetalDark);
    t.box(9, 2, 23, 10, 3, 43, Steel); t.box(8, 2, 41, 11, 4, 45, MetalDark); t.box(9, 2, 45, 10, 3, 45, Black); t.box(2, 3, 2, 17, 3, 2, TintB); t.box(6, 9, 6, 6, 9, 14, MetalDark);
    put(g, Chest, t, {10, 0, 10});
  }
  {
    Volume v(20, 24, 68);
    v.ellipsoid({10, 11, 46}, {7.5f, 8, 17}, TintA); v.box(5, 12, 52, 14, 17, 61, Glass); v.ellipsoid({10, 11, 50}, {4, 4, 12}, MetalDark);
    for (int z = 0; z < 32; z++) { const int w = 1 + z / 10; v.box(10 - w, 12 - z / 12, z, 9 + w, 14, z, TintA); }
    v.box(9, 14, 0, 10, 22, 4, TintA); v.box(9, 20, 0, 10, 22, 4, TintB); v.box(3, 13, 2, 16, 13, 6, TintA); v.box(7, 18, 36, 12, 20, 50, MetalDark); v.box(9, 21, 43, 10, 22, 44, Steel);
    v.box(0, 9, 40, 19, 9, 46, TintA); for (int x : {0, 17}) { v.box(x, 6, 38, x + 2, 8, 48, MetalDark); v.box(x, 7, 48, x + 2, 8, 48, RedGlow); }
    for (int x : {3, 16}) { v.box(x, 0, 32, x, 0, 60, Steel); for (int z : {38, 54}) v.box(x, 1, z, x, 5, z, Steel); }
    v.box(9, 2, 58, 10, 3, 66, MetalDark); v.box(2, 11, 44, 2, 12, 47, TintB); v.box(17, 11, 44, 17, 12, 47, TintB); v.set(9, 22, 1, RedGlow);
    Rig& g = rig("helicopter", 3.5f);
    put(g, Pelvis, v, {10, 0, 44});
    g.joints[Head] = {0, 2.85f, 0};
    Volume m(76, 1, 76);
    m.box(0, 0, 37, 75, 0, 39, MetalDark); m.box(37, 0, 0, 39, 0, 75, MetalDark); m.box(36, 0, 36, 40, 0, 40, Steel); for (int x : {0, 72}) m.box(x, 0, 37, x + 3, 0, 39, Yellow); for (int z : {0, 72}) m.box(37, 0, z, 39, 0, z + 3, Yellow);
    put(g, Head, m, {38, 0, 38});
    g.joints[ArmR] = {-.2f, 2.3f, -5.3f};
    Volume t(1, 13, 13);
    t.box(0, 6, 0, 0, 6, 12, MetalDark); t.box(0, 0, 6, 0, 12, 6, MetalDark);
    put(g, ArmR, t, {.5f, 6.5f, 6.5f});
  }
  // Two walkers on one frame: the Syndicate's closed one, and the fire brigade's with its open cage.
  for (const bool rescue : {false, true}) {
    Rig& g = rig(rescue ? "sunday" : "strider", rescue ? 5.4f : 5.f);
    Vec3* j = g.joints;
    j[Pelvis] = {0, 2.3f, 0}; j[Spine] = {0, 2.5f, 0}; j[Chest] = {0, 2.7f, 0}; j[Head] = {0, rescue ? 4.95f : 4.35f, .1f};
    for (int s = 0; s < 2; s++) {
      const float x = s ? -1.f : 1.f;
      const int a = s ? ArmR : ArmL, l = s ? ThighR : ThighL;
      j[a] = {x * 1.35f, 4.1f, 0}; j[a + 1] = {x * 1.5f, 3.0f, 0}; j[a + 2] = {x * 1.5f, 1.8f, 0};
      j[l] = {x * .6f, 2.2f, 0}; j[l + 1] = {x * .68f, 1.3f, 0}; j[l + 2] = {x * .68f, .35f, 0};
    }
    { Volume v(12, 6, 8); v.box(0, 1, 0, 11, 4, 7, MetalDark); v.box(3, 0, 1, 8, 5, 7, TintA); v.box(0, 2, 7, 11, 3, 7, TintB); put(g, Pelvis, v, {6, 3, 4}); }
    {
      Volume v(20, 20, 16);
      if (rescue) {
        v.box(2, 0, 1, 17, 3, 13, TintA); v.box(1, 4, 0, 18, 15, 4, TintA); v.box(0, 9, 1, 19, 14, 8, TintA); v.box(4, 4, 5, 15, 14, 13, Air);   // the seat is out in the open
        v.box(4, 4, 5, 15, 4, 8, Black); v.box(5, 5, 4, 14, 12, 5, Black);
        for (int x : {2, 17}) { v.box(x, 4, 13, x, 15, 13, TintB); v.box(x, 16, 4, x, 16, 13, TintB); } v.box(2, 16, 13, 17, 16, 13, TintB); v.box(2, 16, 4, 17, 16, 4, TintB);
        v.box(2, 1, 13, 17, 2, 14, White); for (int x = 2; x < 18; x += 4) v.box(x, 1, 13, x + 1, 2, 14, TintA); v.box(3, 17, 2, 6, 18, 4, RedGlow); v.box(13, 17, 2, 16, 18, 4, CyanGlow); v.box(5, 5, 0, 14, 12, 0, MetalDark);
      } else {
        v.box(3, 0, 2, 16, 3, 12, MetalDark); v.box(1, 4, 1, 18, 12, 13, TintA); v.box(0, 7, 3, 19, 13, 11, TintA); v.box(5, 5, 13, 14, 10, 14, MetalDark); v.box(6, 6, 14, 13, 9, 15, LampGlow); for (int x : {8, 11}) v.box(x, 6, 15, x, 9, 15, MetalDark);
        v.box(1, 11, 13, 18, 11, 13, TintB); for (int x : {0, 14}) { v.box(x, 14, 1, x + 5, 18, 9, MetalDark); for (int k : {1, 3}) for (int y : {15, 17}) v.set(x + k, y, 9, RedGlow); }
      }
      put(g, Chest, v, {10, 0, 7});
    }
    if (!rescue) { Volume v(6, 5, 7); v.box(0, 0, 0, 5, 3, 6, TintA); v.box(1, 1, 6, 4, 2, 6, RedGlow); v.box(0, 4, 0, 5, 4, 5, MetalDark); put(g, Head, v, {3, 0, 3}); }
    for (int side = 0; side < 2; side++) {
      const Bone a = side ? ArmR : ArmL, l = side ? ThighR : ThighL;
      { Volume v(8, 12, 9); v.box(0, 5, 0, 7, 11, 8, TintA); v.box(0, 8, 0, 7, 9, 8, TintB); v.box(2, 0, 2, 5, 5, 6, Steel); put(g, a, v, {4, 9, 4.5f}); }
      { Volume v(8, 12, 8); v.box(0, 0, 0, 7, 8, 7, TintA); v.box(0, 2, 0, 7, 3, 7, MetalDark); v.box(2, 9, 2, 5, 11, 5, Steel); if (rescue) v.box(0, 6, 0, 7, 7, 7, White); put(g, Bone(a + 1), v, {4, 10, 4}); }
      { Volume v(9, 9, 9); v.box(1, 6, 1, 7, 8, 7, MetalDark); for (int f : {1, 4, 7}) v.box(f, 0, 5, f, 6, 7, Steel); v.box(2, 1, 1, 6, 6, 2, Steel); for (int f : {1, 4, 7}) v.box(f, 0, 5, f, 1, 6, TintB); put(g, Bone(a + 2), v, {4.5f, 7, 4.5f}); }
      { Volume v(7, 10, 8); v.box(0, 1, 0, 6, 8, 7, TintA); v.box(2, 0, 2, 4, 9, 5, Steel); v.box(0, 4, 1, 6, 5, 6, MetalDark); put(g, l, v, {3.5f, 8, 4}); }
      { Volume v(8, 11, 9); v.box(0, 0, 1, 7, 7, 7, TintA); v.box(2, 7, 2, 5, 10, 6, Steel); v.box(1, 5, 7, 6, 8, 8, TintB); v.box(0, 1, 0, 7, 2, 8, MetalDark); put(g, Bone(l + 1), v, {4, 8.5f, 4.5f}); }
      { Volume v(10, 4, 15); v.box(0, 0, 0, 9, 1, 14, MetalDark); v.box(1, 2, 2, 8, 3, 9, TintA); for (int x : {0, 4, 8}) v.box(x, 0, 13, x + 1, 1, 14, TintB); put(g, Bone(l + 2), v, {5, 2.8f, 6}); }
    }
  }
  {  // The one people mean by mecha: long legs, a fin on the brow, wings on the shoulders, a light in the chest
    Rig& g = rig("champion", 7);
    Vec3* j = g.joints;
    j[Pelvis] = {0, 3.45f, 0}; j[Spine] = {0, 3.8f, 0}; j[Chest] = {0, 4.2f, 0}; j[Head] = {0, 5.75f, .05f};
    for (int s = 0; s < 2; s++) {
      const float x = s ? -1.f : 1.f;
      const int a = s ? ArmR : ArmL, l = s ? ThighR : ThighL;
      j[a] = {x * 1.35f, 5.35f, 0}; j[a + 1] = {x * 1.5f, 4.05f, 0}; j[a + 2] = {x * 1.5f, 2.75f, 0};
      j[l] = {x * .55f, 3.35f, 0}; j[l + 1] = {x * .62f, 1.95f, 0}; j[l + 2] = {x * .62f, .4f, 0};
    }
    { Volume v(12, 8, 8); v.box(1, 2, 0, 10, 6, 7, MetalDark); v.box(3, 0, 1, 8, 5, 7, White); v.box(0, 3, 1, 2, 7, 6, TintA); v.box(9, 3, 1, 11, 7, 6, TintA); v.box(4, 3, 7, 7, 5, 7, TintB); put(g, Pelvis, v, {6, 4, 4}); }
    {
      Volume v(18, 14, 13);
      v.box(5, 0, 2, 12, 4, 9, MetalDark); v.box(2, 4, 2, 15, 11, 10, TintA); v.box(0, 7, 3, 17, 12, 9, TintA); v.box(3, 9, 11, 7, 11, 11, TintB); v.box(10, 9, 11, 14, 11, 11, TintB);
      v.box(6, 4, 10, 11, 9, 12, White); v.box(7, 5, 12, 10, 8, 12, CyanGlow); v.box(6, 12, 4, 11, 13, 8, MetalDark); v.box(3, 3, 0, 6, 10, 1, MetalDark); v.box(11, 3, 0, 14, 10, 1, MetalDark); v.box(4, 2, 0, 5, 2, 1, LampGlow); v.box(12, 2, 0, 13, 2, 1, LampGlow);
      put(g, Chest, v, {9, 1, 6});
    }
    {
      Volume v(13, 13, 9);
      v.box(4, 0, 1, 8, 6, 7, White); v.box(3, 3, 0, 9, 7, 5, TintA); v.box(4, 3, 7, 8, 4, 8, CyanGlow); v.box(5, 0, 7, 7, 1, 8, TintB); v.box(6, 5, 7, 6, 8, 8, TintB);
      for (int k = 0; k < 6; k++) { v.box(5 - k, 7 + k, 7, 6 - k, 7 + k, 7, TintB); v.box(6 + k, 7 + k, 7, 7 + k, 7 + k, 7, TintB); }
      put(g, Head, v, {6.5f, 0, 4});
    }
    for (int side = 0; side < 2; side++) {
      const Bone a = side ? ArmR : ArmL, l = side ? ThighR : ThighL;
      const int out = side ? 0 : 1;   // which way is away from the body
      { Volume v(12, 17, 9); const int o = out ? 3 : 0; v.box(o, 7, 0, o + 8, 12, 8, TintA); v.box(o, 7, 0, o + 8, 7, 8, TintB); v.box(o + 2, 0, 2, o + 6, 7, 6, White); for (int k = 0; k < 5; k++) { const int x = out ? 7 + k : 4 - k; v.box(x, 10 + k, 1, x, 12 + k, 7, k > 2 ? TintB : TintA); } put(g, a, v, {out ? 7.f : 5.f, 10, 4.5f}); }
      { Volume v(7, 13, 8); v.box(1, 1, 1, 5, 11, 6, White); v.box(0, 1, 0, 6, 7, 7, TintA); v.box(0, 2, 0, 6, 2, 7, MetalDark); v.box(2, 3, 7, 4, 10, 7, TintB); put(g, Bone(a + 1), v, {3.5f, 11, 4}); }
      { Volume v(7, 7, 7); v.box(1, 1, 1, 5, 6, 5, MetalDark); for (int f : {1, 3, 5}) v.box(f, 0, 4, f, 3, 6, Steel); put(g, Bone(a + 2), v, {3.5f, 6, 3.5f}); }
      { Volume v(8, 13, 8); v.box(1, 0, 1, 6, 12, 6, White); v.box(0, 3, 0, 7, 11, 5, TintA); v.box(2, 5, 7, 5, 8, 7, TintB); v.box(2, 1, 6, 5, 9, 7, White); put(g, l, v, {4, 11.5f, 4}); }
      { Volume v(9, 16, 10); v.box(1, 1, 1, 7, 13, 8, TintA); v.box(0, 1, 0, 8, 6, 9, TintA); v.box(2, 12, 2, 6, 15, 9, TintB); v.box(0, 3, 0, 8, 3, 9, MetalDark); v.box(3, 4, 9, 5, 10, 9, White); v.box(2, 5, 0, 6, 8, 0, LampGlow); put(g, Bone(l + 1), v, {4.5f, 13, 4.5f}); }
      { Volume v(9, 4, 14); v.box(0, 0, 0, 8, 1, 13, MetalDark); v.box(1, 1, 1, 7, 3, 9, TintB); v.box(2, 1, 9, 6, 2, 13, TintA); put(g, Bone(l + 2), v, {4.5f, 3.2f, 5}); }
    }
  }
}

// The paint of a machine: its own, or that of the parked car it was; burnt once it is wrecked.
Look Client::paintOf(const Unit& u) {
  Look l = looks_.forUnit(*r_, *u.def);
  if (u.tint.a) l.partA = u.tint;
  if (u.down) { l.partA = mix(l.partA, rgb(0x1c1816), .8f); l.partB = mix(l.partB, rgb(0x1c1816), .8f); }
  return l;
}

// Whoever can be seen sitting in it. bones is the machine's.
void Client::drawRiders(const Unit& m, const Look& l, const Mat4 bones[kBones], float flash) {
  if (!m.def->open) return;
  for (size_t i = 0; i < m.riders.size() && i < 2; i++) {
    const Unit& u = game_->units[size_t(m.riders[i])];
    if (creatureOf(*u.def)) continue;
    const Look& who = looks_.forUnit(*r_, *u.def);
    const Rig& g = *who.rig;
    const Bone on = m.drives() ? Pelvis : Chest;
    const float s = u.height / g.baseHeight, k = l.rig->baseHeight / m.def->height;
    const Vec3 seat = m.def->seat * k + Vec3{0, .05f, float(i) * -.45f};
    Pose p;
    p.r[Spine] = rotX(m.drives() ? .3f : .05f); p.r[Head] = rotX(m.drives() ? -.25f : 0);
    for (Bone t : {ThighL, ThighR}) p.r[t] = rotZ(t == ThighL ? .22f : -.22f) * rotX(-1.35f);
    for (Bone t : {ShinL, ShinR}) p.r[t] = rotX(1.45f);
    for (Bone t : {ArmL, ArmR}) p.r[t] = rotX(i ? -.6f : -1.15f);
    Mat4 at[kBones];
    poseToMatrices(p, g.joints, g.body >= 0 ? g.align : nullptr, bones[on] * makeTransform(seat, {}, {s * k, s * k, s * k}) * translation(g.joints[Pelvis] * -1.f), at);
    FigureLight light;
    light.flash = flash;
    light.outline = m.team == Team::Heroes ? Outline::Friend : Outline::None;
    drawFigure(*r_, who, at, light, time_, float(u.id));
  }
}

// In somebody's hands, or in the air. at is where its wheels would stand.
void Client::drawCarried(const Unit& m, const Mat4& at) {
  const Look l = paintOf(m);
  const float s = m.height / l.rig->baseHeight;
  Mat4 bones[kBones];
  poseToMatrices(Pose{}, l.rig->joints, nullptr, at * makeTransform({}, {}, {s, s, s}), bones);
  FigureLight light;
  light.flash = m.hitFlash * .5f;
  drawFigure(*r_, l, bones, light, time_, float(m.id));
  drawRiders(m, l, bones, 0);
}

// ------------------------------------------------------------------ getting in and out

// A machine under the mouse. Long ones can be pointed at anywhere along their length.
UnitId Client::machineAt(float x, float y) const {
  UnitId best = -1;
  float bd = 1e9f;
  for (auto& u : game_->units) {
    if (!u.active || u.down || !u.machine() || u.gripped >= 0) continue;
    const Vec3 half = yawDir(u.yaw) * (u.def->length * .35f), mid = u.pos + Vec3{0, u.height * .5f, 0};
    const Vec2 m{x, y}, a = r_->project(mid - half), b = r_->project(mid + half), ab = b - a;
    const float t = clamp01(dot(m - a, ab) / std::max(dot(ab, ab), 1.f)), wide = std::max(u.radius(), u.height * .45f) * zoom_ * float(r_->stats().pixelScale);
    const float d = length(m - (a + ab * t)) - wide;
    if (d < 4 * ui_ && d < bd) { bd = d; best = u.id; }
  }
  return best;
}

// What the key for getting in would do with what is under the mouse, for whoever is selected.
bool Client::rideUnder(float x, float y, Order& o) const {
  o = {};
  o.type = Order::Board;
  if (const UnitId m = machineAt(x, y); m >= 0 && std::find(selected_.begin(), selected_.end(), m) == selected_.end()) { o.target = m; o.pos = game_->units[size_t(m)].pos; return true; }
  const int i = propUnder(x, y);
  if (i < 0 || !game_->carFrom(game_->world.props[size_t(i)])) return false;
  o.prop = i;
  o.pos = game_->world.props[size_t(i)].pos;
  return true;
}

// Points at a machine: the selected get in. Points at nothing: those in one get out, and anybody
// on foot takes the nearest.
void Client::boardOrLeave(bool queue) {
  std::vector<UnitId> walking, riding;
  for (UnitId id : selected_) if (const Unit* u = game_->unit(id)) (u->machine() ? riding : walking).push_back(id);
  Order o;
  const bool aimed = rideUnder(mx_, my_, o);
  auto send = [&](Command::Type t, const std::vector<UnitId>& who) { Command c; c.type = t; c.units = who; c.order = o; c.queue = queue; game_->command(c); };
  if (walking.empty()) {
    if (riding.empty()) return;
    send(Command::GetOut, riding);
    audio_.playUi("ui_order_move");
    return;
  }
  if (!aimed) {
    const Unit& who = *game_->unit(walking[0]);
    float bd = 16;
    for (auto& m : game_->units) if (m.active && !m.down && m.machine() && m.gripped < 0 && (m.empty() || m.team == Team::Heroes || m.citizen.role == Civic::Traffic) && game_->freeSeats(m) > 0 && game_->mayBoard(who, *m.def)) if (const float d = distXZ(m.pos, who.pos); d < bd) { bd = d; o.target = m.id; o.pos = m.pos; }
    const auto& props = game_->world.props;
    if (o.target < 0) for (size_t i = 0; i < props.size(); i++) if (const float d = distXZ(props[i].pos, who.pos); d < bd) if (const UnitDef* def = game_->carFrom(props[i]); def && game_->mayBoard(who, *def)) { bd = d; o.prop = int(i); o.pos = props[i].pos; }
    if (o.target < 0 && o.prop < 0) { message("NOTHING TO GET INTO HERE"); return; }
  }
  // One each of parked cars; the others follow into the same one once it is a machine.
  if (o.prop >= 0) walking.erase(walking.begin() + 1, walking.end());
  send(Command::Give, walking);
  pings_.push_back({o.pos, rgb(0x80ffb0), 0});
  audio_.playUi("ui_order_move");
}

// A hero who has got in is played through the machine, and again as themselves once out of it.
void Client::followSeats() {
  auto now = [&](UnitId id) {
    if (id < 0 || id >= int(game_->units.size())) return id;
    const Unit& u = game_->units[size_t(id)];
    if (u.aboard >= 0) return u.aboard;
    if (u.machine() && u.riders.empty() && u.lastTeam == Team::Heroes && u.lastDriver >= 0) { const Unit& d = game_->units[size_t(u.lastDriver)]; return d.aboard >= 0 ? d.aboard : d.id; }
    return id;
  };
  bool changed = false;
  for (auto& id : selected_) { const UnitId n = now(id); changed |= n != id; id = n; }
  if (!changed) return;
  const UnitId first = active_ < int(selected_.size()) ? selected_[size_t(active_)] : -1;
  std::vector<UnitId> once;
  for (UnitId id : selected_) if (std::find(once.begin(), once.end(), id) == once.end()) once.push_back(id);
  selected_ = once;
  active_ = std::max(0, int(std::find(selected_.begin(), selected_.end(), first) - selected_.begin()));
}

}  // namespace neo
