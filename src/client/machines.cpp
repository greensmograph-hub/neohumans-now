// How machines look, and how the player gets people in and out of them.
#include "client/client.h"

namespace neo {
using namespace mat;

namespace {
constexpr float kBlock = .125f;
// Road and air hulls use two samples per block. Bake the curves once during
// model creation, keeping the rig coordinates and the draw count unchanged.
constexpr float kPanel = kBlock / 2;

// A horizontal plate with clipped corners, inclusive bounds like Volume::box.
void plate(Volume& v, int x, int y, int z, int top, int end, int bevel, uint8_t material) {
  for (int i = z; i <= end; ++i) {
    const int inset = x + std::max(0, bevel - std::min(i - z, end - i));
    v.box(inset, y, i, v.nx - 1 - inset, top, i, material);
  }
}

// Recess the rubber into the body, leaving a one-voxel dark wheel well.
void axle(Volume& v, int centre, int radius) {
  const int width = radius > 5 ? 5 : 4;
  for (int z = centre - radius - 1; z <= centre + radius; ++z) {
    for (int y = 0; y <= 2 * radius; ++y) {
      const float r = std::hypot(z + .5f - centre, y + .5f - radius);
      if (r > radius + 1) continue;
      for (int side : {0, v.nx - width}) {
        const int outer = side ? v.nx - 1 : 0;
        v.box(side, y, z, side + width - 1, y, z, r <= radius ? Tire : Air);
        if (r <= radius * .6f) v.set(outer, y, z, r < 1.6f ? Chrome : r < radius * .42f ? MetalDark : Steel);
      }
    }
  }
}

// A raked windscreen and rear glass with painted pillars and a rolled roof edge.
void canopy(Volume& v, int base, int height, int rear, int front, int rake, uint8_t paint, bool split) {
  for (int i = 0; i < height; ++i) {
    const int x = 2 + i * 2 / height, y = base + i;
    const int a = rear + i * rake / (2 * height), b = front - i * rake / height;
    plate(v, x, y, a, y, b, 2, CanopyGlass);
    for (int s : {x, v.nx - 1 - x}) {
      v.box(s, y, a + 1, s, y, a + 3, paint);
      v.box(s, y, b - 3, s, y, b - 1, paint);
      if (split) v.box(s, y, (front + rear) / 2 - 1, s, y, (front + rear) / 2, MetalDark);
    }
  }
  plate(v, 3, base + height, rear + rake / 2, base + height, front - rake, 3, paint);
  plate(v, 4, base + height + 1, rear + rake / 2 + 1, base + height + 1, front - rake - 1, 3, paint);
  for (int x : {0, v.nx - 3}) v.box(x, base + 1, front - 6, x + 2, base + 2, front - 5, MetalDark);
}

void bumper(Volume& v, int y, int lampY) {
  const int end = v.nz - 1, mid = v.nx / 2;
  v.box(3, y, end, v.nx - 4, y + 1, end, Steel);
  v.box(8, y + 2, end, v.nx - 9, lampY + 1, end, Black);
  v.box(mid - 2, y, end, mid + 1, y + 1, end, White);
  for (int x : {3, v.nx - 8}) {
    v.box(x, lampY, end - 1, x + 4, lampY + 1, end, LampGlow);
    v.box(x, y + 2, 0, x + 4, y + 3, 1, Red);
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

  // All seven share the same fine grid. Origins below remain in rig blocks.
  auto hull = [&](Rig& g, const Volume& v, Vec3 origin) {
    g.parts.push_back({Pelvis, r.addModel(v, kPanel, origin * 2.f), {}});
  };
  {
    Volume v(30, 27, 72);
    plate(v, 2, 4, 1, 6, 70, 4, MetalDark);
    plate(v, 1, 6, 0, 11, 71, 4, TintB);
    plate(v, 2, 12, 2, 13, 68, 4, TintB);
    plate(v, 3, 14, 4, 14, 65, 4, TintB);
    canopy(v, 15, 7, 16, 57, 7, TintA, true);
    for (int x : {1, 28}) {
      v.box(x, 6, 18, x, 12, 52, White);
      v.box(x, 7, 18, x, 7, 52, TintB);
      v.box(x, 9, 40, x, 11, 42, Gold);
      for (int z : {23, 37}) v.box(x, 12, z, x, 12, z + 2, MetalDark);
    }
    v.box(5, 24, 34, 24, 24, 37, MetalDark);
    v.box(5, 25, 34, 12, 26, 37, RedGlow);
    v.box(17, 25, 34, 24, 26, 37, CyanGlow);
    bumper(v, 5, 10);
    for (int x : {9, 19}) v.box(x, 4, 70, x + 1, 12, 71, MetalDark);
    axle(v, 13, 5);
    axle(v, 59, 5);
    hull(rig("cruiser", 1.55f), v, {7.5f, 0, 18});
  }
  {
    Volume v(14, 20, 36);
    for (int centre : {6, 30}) {
      for (int y = 0; y < 12; ++y) for (int z = centre - 6; z < centre + 6; ++z) {
        const float radius = std::hypot(y - 5.5f, z + .5f - centre);
        if (radius <= 5.6f) v.box(5, y, z, 8, y, z, radius > 3.7f ? Tire : radius < 1.6f ? Chrome : Steel);
      }
    }
    v.box(4, 4, 12, 9, 8, 22, MetalDark);
    for (int y : {5, 7}) v.box(3, y, 14, 10, y, 19, Steel);
    v.box(4, 8, 2, 9, 9, 16, Black);
    plate(v, 2, 10, 0, 11, 6, 2, TintA);
    plate(v, 3, 12, 1, 12, 5, 1, TintA);
    // Short front mudguard follows the tire rather than filling the fork.
    for (int z = 26; z < 35; ++z) {
      int y = std::abs(z-30) >= 3 ? 11 : 12;
      v.box(5, y, z, 8, y, z, TintA);
    }
    v.box(5, 10, 0, 8, 11, 0, RedGlow);
    v.ellipsoid({7, 11, 20}, {4, 3, 6}, TintA);
    for (int x : {4, 9}) {
      v.box(x, 5, 6, x, 6, 14, MetalDark);
      for (int y = 5; y < 18; ++y) v.box(x, y, 29 - (y-5)/2, x, y, 30 - (y-5)/2, Chrome);
    }
    v.box(1, 5, 3, 3, 6, 15, Chrome);
    v.box(1, 5, 2, 3, 6, 3, MetalDark);
    v.box(0, 17, 23, 13, 17, 24, MetalDark);
    for (int x : {1, 11}) {
      v.box(x, 17, 24, x, 19, 24, MetalDark);
      v.box(x, 19, 23, x+1, 19, 24, Chrome);
    }
    v.ellipsoid({7, 15, 26}, {3, 3, 3}, TintB);
    v.box(6, 14, 28, 7, 16, 28, LampGlow);
    v.box(5, 17, 25, 8, 19, 26, CanopyGlass);
    hull(rig("motorcycle", 1.2f), v, {3.5f, 0, 9});
  }
  {
    Volume v(32, 24, 88);
    plate(v, 2, 4, 0, 6, 87, 5, Black);
    plate(v, 1, 6, 0, 10, 87, 5, TintA);
    plate(v, 2, 11, 1, 12, 85, 5, TintA);
    plate(v, 3, 13, 4, 13, 82, 5, TintA);
    canopy(v, 14, 6, 11, 44, 7, TintA, false);
    // Twin racing stripes, a raised intake, louvered fenders and side pipes.
    for (int x : {11, 18}) {
      v.box(x, 14, 43, x + 2, 14, 81, TintB);
      v.box(x, 22, 16, x + 2, 22, 35, TintB);
    }
    plate(v, 11, 15, 53, 17, 69, 2, MetalDark);
    v.box(12, 18, 56, 19, 18, 67, Steel);
    v.box(13, 16, 69, 18, 17, 69, Black);
    for (int x : {4, 24}) for (int z = 54; z < 64; z += 3) v.box(x, 13, z, x + 3, 13, z, Black);
    for (int x : {0, 30}) {
      v.box(x, 5, 23, x+1, 6, 59, Chrome);
      v.box(x, 10, 4, x+1, 19, 6, TintA);
    }
    v.box(0, 19, 2, 31, 20, 7, TintB);
    bumper(v, 4, 9);
    v.box(12, 7, 0, 19, 9, 0, CyanGlow);
    axle(v, 14, 6);
    axle(v, 74, 6);
    Rig& g = rig("long_bonnet", 1.5f);
    hull(g, v, {8, 0, 22});
    g.joints[Chest] = {0, 1.35f, -1.1f};
    Volume t(5, 4, 10);
    plate(t, 0, 0, 0, 1, 4, 1, MetalDark);
    plate(t, 1, 2, 0, 3, 4, 1, TintB);
    for (int x : {1, 3}) t.box(x, 2, 5, x, 2, 9, Chrome);
    put(g, Chest, t, {2.5f, 0, 2.5f});
  }
  {
    Volume v(36, 38, 90);
    plate(v, 3, 6, 0, 10, 89, 3, MetalDark);
    plate(v, 2, 11, 0, 12, 55, 1, Steel);
    for (int x : {1, 33}) {
      for (int y : {13, 17, 21}) v.box(x, y, 1, x+1, y+2, 54, TintA);
      for (int z = 1; z <= 54; z += 13) v.box(x-1, 11, z, x+2, 24, z+1, TintB);
      v.box(x, 8, 49, x+1, 13, 68, Steel);
    }
    v.box(2, 13, 0, 33, 22, 1, TintA);
    v.box(13, 13, 19, 22, 18, 32, MetalDark);
    plate(v, 2, 10, 56, 20, 89, 4, TintA);
    plate(v, 4, 21, 56, 22, 86, 3, TintA);
    canopy(v, 23, 9, 56, 79, 4, TintA, false);
    v.box(10, 34, 61, 25, 34, 64, MetalDark);
    for (int x = 11; x < 26; x += 4) v.box(x, 35, 62, x+1, 36, 64, LampGlow);
    for (int x : {2, 31}) {
      v.box(x, 11, 54, x+2, 35, 55, MetalDark);
      v.box(x, 32, 54, x+2, 33, 55, Steel);
    }
    bumper(v, 7, 16);
    for (int x = 10; x < 27; x += 3) v.box(x, 10, 89, x, 18, 89, Steel);
    axle(v, 17, 7);
    axle(v, 33, 7);
    axle(v, 73, 7);
    Rig& g = rig("gun_truck", 2.4f);
    hull(g, v, {9, 0, 22.5f});
    g.joints[Chest] = {0, 1.15f, -1.2f};
    Volume t(11, 11, 19);
    t.box(4, 0, 4, 6, 4, 6, MetalDark);
    plate(t, 3, 5, 1, 7, 8, 1, Steel);
    for (int x = 0; x < 11; ++x) {
      int edge = std::min(x, 10-x);
      int z = edge < 2 ? 8 : 9;
      t.box(x, 3, z, x, 7 + std::min(edge, 3), z, TintB);
    }
    t.box(4, 5, 9, 6, 7, 9, Air);
    for (int x : {4, 6}) {
      t.box(x, 6, 9, x, 6, 18, MetalDark);
      t.set(x, 6, 17, Chrome);
    }
    t.box(8, 4, 3, 9, 6, 6, Yellow);
    put(g, Chest, t, {5.5f, 0, 5.5f});
  }
  {
    Volume v(40, 42, 96);
    plate(v, 3, 5, 0, 9, 95, 4, Black);
    plate(v, 1, 9, 0, 31, 67, 3, TintA);
    for (int i = 0; i < 5; ++i) plate(v, 1+i, 32+i, i, 32+i, 67-i, 3, TintA);
    plate(v, 2, 10, 65, 19, 95, 4, TintA);
    plate(v, 3, 20, 65, 21, 92, 3, TintA);
    canopy(v, 22, 10, 63, 84, 5, TintA, false);
    for (int x : {1, 38}) {
      for (int z : {5, 19, 46, 60}) v.box(x, 11, z, x, 31, z+1, Steel);
      v.box(x, 17, 3, x, 19, 64, TintB);
      v.box(x, 20, 3, x, 20, 64, MetalDark);
      for (int i = -5; i <= 5; ++i) {
        int span = 5 - std::abs(i);
        v.box(x, 26-span, 33+i, x, 26+span, 33+i, TintB);
      }
      v.box(x, 24, 32, x, 28, 34, TintA);
    }
    // Vault doors, locking rails, roof hatch and twin warning beacons.
    v.box(6, 10, 0, 33, 32, 0, MetalDark);
    for (int x : {7, 21}) {
      v.box(x, 11, 0, x+11, 30, 0, Steel);
      v.box(x+5, 12, 0, x+6, 29, 0, Chrome);
    }
    v.box(17, 18, 0, 22, 22, 0, TintB);
    plate(v, 12, 37, 16, 37, 33, 3, MetalDark);
    plate(v, 13, 38, 17, 38, 32, 3, Steel);
    v.box(10, 37, 55, 29, 38, 59, MetalDark);
    for (int x : {11, 25}) v.box(x, 39, 56, x+3, 40, 58, RedGlow);
    bumper(v, 7, 15);
    for (int y : {10, 13, 16}) v.box(9, y, 95, 30, y, 95, Steel);
    axle(v, 15, 7);
    axle(v, 33, 7);
    axle(v, 79, 7);
    hull(rig("bullion_van", 2.6f), v, {10, 0, 24});
  }
  {
    Volume v(56, 23, 108);
    plate(v, 9, 5, 5, 14, 101, 6, TintA);
    // The track belt turns up around the two end wheels.
    for (int x : {0, 44}) {
      for (int z = 2; z <= 105; ++z) {
        const int rise = std::max(0, 11 - std::min(z, 107-z)) * 2 / 3;
        v.box(x, rise, z, x+11, 15, z, z%5 ? Tire : MetalDark);
      }
      int face = x ? 55 : 0;
      for (int z = 12; z <= 96; z += 14) {
        for (int i = -5; i <= 5; ++i) for (int j = -5; j <= 5; ++j) {
          int d = i*i + j*j;
          if (d <= 30) v.set(face, 7+i, z+j, d < 6 ? Steel : d < 18 ? TintA : MetalDark);
        }
      }
      for (int z = 6; z < 100; z += 16) v.box(x, 13, z, x+11, 17, z+14, z==54 ? TintB : TintA);
    }
    for (int i = 0; i < 7; ++i) plate(v, 7+i/2, 15+i, 5+i, 15+i, 104-2*i, 6, TintA);
    for (int x : {13, 32}) {
      v.box(x, 22, 14, x+10, 22, 29, MetalDark);
      for (int z = 15; z < 29; z += 3) v.box(x, 22, z, x+10, 22, z, Steel);
    }
    for (int x : {8, 43}) v.box(x, 16, 100, x+4, 18, 103, LampGlow);
    Rig& g = rig("tank", 2.5f);
    hull(g, v, {14, 0, 27});
    g.joints[Chest] = {0, 1.35f, -.3f};
    Volume t(40, 19, 92);
    plate(t, 5, 0, 5, 2, 35, 7, MetalDark);
    for (int i = 0; i < 11; ++i)
      plate(t, 1+i/2, 3+i, i/3, 3+i, 42-i/2, 7, i==5 ? TintB : TintA);
    t.ellipsoid({13,14,16}, {6,2,6}, MetalDark);
    t.ellipsoid({13,16,16}, {5,1,5}, TintA);
    t.box(10, 16, 20, 15, 18, 22, Steel);
    t.box(24, 14, 14, 30, 15, 20, MetalDark);
    t.box(25, 14, 21, 29, 15, 21, CanopyGlass);
    plate(t, 14, 3, 37, 11, 47, 2, MetalDark);
    t.box(18, 5, 47, 21, 8, 87, Steel);
    for (int z : {48, 61, 82}) t.box(17, 4, z, 22, 9, z+2, MetalDark);
    t.box(17, 4, 85, 22, 9, 91, MetalDark);
    t.box(18, 5, 91, 21, 8, 91, Black);
    g.parts.push_back({Chest, r.addModel(t, kPanel, {20, 0, 20}), {}});
  }
  {
    Volume v(40, 46, 136);
    // Shape the cockpit glazing on the shell itself, so the windows follow
    // the nose. Leave a central mullion, door frames and a lower cheek stripe.
    for (int z = 58; z < 127; ++z) {
      const float dz = (z-92.f)/35;
      for (int y = 6; y < 38; ++y) {
        const float dy = (y-21.5f)/16;
        float section = 1 - dz*dz - dy*dy;
        if (section <= 0) continue;
        int w = std::min(15, int(17*std::sqrt(section)+.5f));
        if (!w) continue;
        bool glass = y>=22 && y<=34 && ((z>=81 && z<=94) || z>=98);
        v.box(20-w, y, z, 19+w, y, z, glass ? CanopyGlass : y<12 ? MetalDark : y==20 ? TintB : TintA);
        if (glass && z>=98) v.box(19,y,z,20,y,z,TintA);
      }
    }
    for (int z = 0; z < 72; ++z) {
      int w = 2 + z/17;
      v.box(20-w, 25-z/10, z, 19+w, 28, z, z>=12 && z<17 ? TintB : TintA);
    }
    for (int i = 0; i < 17; ++i) v.box(18,28+i,0,21,28+i,12-i/2,i>12 ? TintB : TintA);
    v.box(6, 27, 5, 33, 28, 11, TintA);
    v.box(19, 45, 1, 20, 45, 3, RedGlow);
    for (int x : {12, 27}) {
      v.ellipsoid({x+.5f,36,84}, {5,5,15}, MetalDark);
      v.box(x-2, 34, 69, x+2, 38, 72, Steel);
      v.box(x-1, 35, 69, x+1, 37, 69, Black);
      v.box(x-2, 35, 97, x+2, 38, 98, Black);
    }
    v.box(18, 36, 86, 21, 45, 89, Steel);
    v.box(1, 17, 79, 38, 19, 92, TintA);
    for (int x : {0, 34}) {
      v.box(x, 11, 76, x+5, 17, 96, MetalDark);
      for (int i : {1,4}) for (int j : {12,15}) v.set(x+i, j, 96, Black);
    }
    for (int x : {6, 32}) {
      v.box(x, 0, 65, x+1, 1, 116, Steel);
      for (int i = 0; i < 4; ++i) v.box(x,i,116+i,x+1,i+1,117+i,Steel);
      for (int z : {78, 104}) for (int i = 0; i <= 10; ++i) {
        int leg = x + (x==6 ? i/2 : -i/2);
        v.box(leg, i, z, leg+1, i, z+2, MetalDark);
      }
    }
    v.ellipsoid({20,9,115}, {4,4,5}, MetalDark);
    v.box(19, 7, 117, 20, 8, 133, Steel);
    Rig& g = rig("helicopter", 3.5f);
    hull(g, v, {10, 0, 44});
    g.joints[Head] = {0, 2.85f, 0};
    Volume m(76, 1, 76);
    for (int i = 0; i < 76; ++i) {
      const int tip = std::min(i, 75-i);
      uint8_t color = tip < 3 ? Yellow : tip > 31 ? Steel : MetalDark;
      int shift = tip < 8 ? 1 : 0;
      int a = i < 38 ? 36 + shift : 37 - shift;
      m.box(i, 0, a, i, 0, a+2, color);
      m.box(73-a, 0, i, 75-a, 0, i, color);
    }
    plate(m, 35, 0, 35, 0, 40, 2, Steel);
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
