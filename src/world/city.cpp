// Lays out streets, divides blocks into lots, and fills the lots with buildings and props.
#include "world/buildings.h"
#include "world/terrain.h"

namespace neo {

Volume rotateQuarter(const Volume& v, int turns) {
  turns &= 3;
  if (!turns) return v;
  Volume o(turns & 1 ? v.nz : v.nx, v.ny, turns & 1 ? v.nx : v.nz);
  for (int y = 0; y < v.ny; y++) for (int z = 0; z < v.nz; z++) for (int x = 0; x < v.nx; x++)
    if (uint8_t m = v.v[v.idx(x, y, z)]) {
      if (turns == 1) o.set(z, y, v.nx - 1 - x, m);
      else if (turns == 2) o.set(v.nx - 1 - x, y, v.nz - 1 - z, m);
      else o.set(v.nz - 1 - z, y, x, m);
    }
  return o;
}

class CityBuilder {
 public:
  CityBuilder(World& world) : w(world), rng(world.seed * 7919ull + 13) {}

  void run() {
    streets();
    for (int bz = 0; bz < 3; bz++)
      for (int bx = 0; bx < 4; bx++) {
        const float half = Layout::kStreet / 2 + Layout::kWalk;
        Lot b{Layout::streetX[bx] + half, Layout::streetZ[bz] + half, Layout::streetX[bx + 1] - half, Layout::streetZ[bz + 1] - half};
        block(b, bx, bz);
      }
    streetFurniture();
    signals();
    wilderness();
    w.spawns.push_back({"heroes", {Layout::streetX[1], 0, 138}, kPi});
    w.spawns.push_back({"enemy_base", {150, 0, 104}, kPi});
  }

  void country() { wilderness(); }

  // The last street before open country. The shelf it stands on is made by wilds.cpp.
  void edge() {
    constexpr float c = kEdgeStreetZ, half = Layout::kStreet / 2 + Layout::kWalk, r = Layout::kStreet / 2;
    ground(0, c - half, kWorldSize, c + half, Ground::Sidewalk);
    road(true, c, 0, kWorldSize);
    // Where the trail sets out the houses leave a gap.
    for (const auto& lot : {Lot{7, 0, 112, 0}, Lot{136, 0, 249, 0}})
      for (int row = 0; row < 2; row++)
        for (float x = lot.x0; x + 9 <= lot.x1;) {
          const bool shop = rng.chance(.3f);
          Volume v = shop ? makeShop(rng, 40, 40) : makeHouse(rng, 38, 40);
          const float d = float(v.nz) * kVoxel, gap = rng.range(1.5f, 6.f);
          if (x + float(v.nx) * kVoxel <= lot.x1) place(shop ? "shop" : "house", v, x, row ? c + half + 1.5f : c - half - 1.5f - d, row ? 0 : 2);
          x += float(v.nx) * kVoxel + gap;
        }
    for (float x = 8; x < kWorldSize - 8; x += 6.5f) for (int s : {-1, 1}) {
      if (std::fabs(x - kTrailX) < 9 && s > 0) continue;
      along(x, c + float(s) * (r + .5f), x, c + float(s) * (r - 1.1f), s > 0 ? kPi / 2 : -kPi / 2, s > 0 ? kPi : 0);
    }
    for (int i = 0; i < 26; i++) { const float x = rng.range(6.f, kWorldSize - 6), z = rng.range(c + half + 13, c + half + 18); if (std::fabs(x - kTrailX) > 8) yardTree(x, z); }
  }

 private:
  struct Lot { float x0, z0, x1, z1; };
  World& w;
  Rng rng;

  void ground(float x0, float z0, float x1, float z1, Ground g) {
    for (int z = std::max(0, int(z0 * 8)); z < std::min(kGroundN, int(z1 * 8)); z++)
      for (int x = std::max(0, int(x0 * 8)); x < std::min(kGroundN, int(x1 * 8)); x++) w.ground_[size_t(x) + size_t(kGroundN) * size_t(z)] = uint8_t(g);
  }
  void road(bool alongX, float c, float a, float b) {
    const float r = Layout::kStreet / 2;
    auto strip = [&](float lo, float hi, float s, float e, Ground g) { alongX ? ground(s, lo, e, hi, g) : ground(lo, s, hi, e, g); };
    strip(c - r, c + r, a, b, Ground::Asphalt);
    strip(c - .25f, c - .125f, a, b, Ground::LineYellow);
    strip(c + .125f, c + .25f, a, b, Ground::LineYellow);
    for (float s = a; s < b; s += 5) for (float off : {-2.4f, 2.4f}) strip(c + off - .0625f, c + off + .0625f, s, std::min(s + 2, b), Ground::LineWhite);
  }
  void streets() {
    const float half = Layout::kStreet / 2 + Layout::kWalk, r = Layout::kStreet / 2;
    const float x0 = Layout::streetX[0] - half, x1 = Layout::streetX[4] + half, z0 = Layout::streetZ[0] - half, z1 = Layout::streetZ[3] + half;
    for (float c : Layout::streetZ) ground(x0, c - half, x1, c + half, Ground::Sidewalk);
    for (float c : Layout::streetX) ground(c - half, z0, c + half, z1, Ground::Sidewalk);
    ground(Layout::bridgeX - half, z1 - 1, Layout::bridgeX + half, 216, Ground::Concrete);
    for (float c : Layout::streetZ) road(true, c, x0 + Layout::kWalk, x1 - Layout::kWalk);
    for (float c : Layout::streetX) road(false, c, z0 + Layout::kWalk, c == Layout::bridgeX ? 216 : z1 - Layout::kWalk);
    for (float cx : Layout::streetX)
      for (float cz : Layout::streetZ) {
        ground(cx - r, cz - r, cx + r, cz + r, Ground::Asphalt);
        for (float s = -r + .5f; s < r - .5f; s += 1.25f)  // crossings
          for (int k = 0; k < 2; k++) {
            const float o = k ? r + .3f : -r - 2.3f;
            ground(cx + s, cz + o, cx + s + .6f, cz + o + 2, Ground::LineWhite);
            ground(cx + o, cz + s, cx + o + 2, cz + s + .6f, Ground::LineWhite);
          }
        // Round the pavement corners by cutting them back.
        for (int sx : {-1, 1}) for (int sz : {-1, 1})
          for (float a = 0; a < 2; a += .125f) for (float b = 0; b < 2; b += .125f)
            if (length(Vec2{2 - a, 2 - b}) > 2) { float gx = cx + float(sx) * (r + a) - .0625f, gz = cz + float(sz) * (r + b) - .0625f; ground(gx, gz, gx + .125f, gz + .125f, Ground::Asphalt); }
      }
  }

  // Places a building with its front facing the way `turns` says: 0 = -z, 1 = -x, 2 = +z, 3 = +x.
  void place(const char* kind, const Volume& vol, float x, float z, int turns) {
    Volume v = rotateQuarter(vol, turns);
    IVec3 at{int(x / kVoxel), int(kCityLevel / kVoxel), int(z / kVoxel)};
    w.voxels.stamp(v, at);
    Building b;
    b.kind = kind;
    b.lo = at;
    b.hi = {at.x + v.nx - 1, at.y + v.ny - 1, at.z + v.nz - 1};
    w.buildings.push_back(std::move(b));
  }
  void prop(PropType t, float x, float z, float yaw = 0, float scale = 1, Color tint = {}) {
    Prop p;
    p.type = t;
    p.pos = {x, w.groundHeight(x, z), z};
    p.yaw = yaw;
    p.scale = scale;
    p.hp = propDef(t).hp;
    p.tint = tint;
    w.props.push_back(p);
  }
  bool clear(float x, float z, float r) const {
    for (auto& p : w.props) if (length(Vec2{p.pos.x - x, p.pos.z - z}) < r + propDef(p.type).radius) return false;
    for (float dz = -r; dz <= r; dz += .5f) for (float dx = -r; dx <= r; dx += .5f) for (float y : {.4f, 1.5f, 2.6f}) if (w.voxels.solid({x + dx, kCityLevel + y, z + dz})) return false;
    return true;
  }

  // Two rows of lots, back to back, facing the streets on the -z and +z sides.
  void rows(const Lot& b, const char* kind, Volume (*make)(Rng&, int, int), float minW, float maxW, float depth, float setback, float gap) {
    for (int row = 0; row < 2; row++)
      for (float x = b.x0 + .5f; x + minW <= b.x1;) {
        float wid = std::min(rng.range(minW, maxW), b.x1 - x);
        if (b.x1 - x - wid < minW) wid = std::min(b.x1 - x, maxW);
        Volume v = make(rng, int(wid / kVoxel), int(depth / kVoxel));
        const float vd = float(v.nz) * kVoxel;
        place(kind, v, x, row ? b.z1 - setback - vd : b.z0 + setback, row ? 2 : 0);
        x += float(v.nx) * kVoxel + gap;
      }
  }

  // Keep the original scatter rolls so later blocks keep their seeded layout.
  // Only loose yard clutter can yield its place to a loading or utility station.
  void loadingYard(const Lot& b, size_t first) {
    const float cx=(b.x0+b.x1)*.5f;
    auto station=[&](PropType t, float dx, float depth, float yaw=0.f) {
      float x=cx+dx, z=b.z1-depth;
      const float r=propDef(t).radius+.65f;
      w.props.erase(std::remove_if(w.props.begin()+first,w.props.end(),[&](const Prop& p) {
        return (p.type==PropType::Barrel || p.type==PropType::Dumpster) &&
               length(Vec2{p.pos.x-x,p.pos.z-z}) < r+propDef(p.type).radius;
      }),w.props.end());
      prop(t,x,z,yaw);
    };
    station(PropType::FreightCrate,-15,10);
    station(PropType::FreightCrate,-13,10);
    station(PropType::Pallets,-15,7.6f);
    station(PropType::CableReel,-12.7f,7.6f,-.8f);
    station(PropType::Forklift,-8.8f,8,-.45f);
    station(PropType::LightTower,-5,10,-.5f);
    station(PropType::Barricade,-6,4);
    station(PropType::Barricade,-10,4);
    station(PropType::Relay,8,11);
    station(PropType::Terminal,6,8,.4f);
    station(PropType::PowerCell,10,8);
    station(PropType::Generator,14,10);
    station(PropType::GasRack,16,6);
    station(PropType::LightTower,14,4,-1.f);
  }

  void block(const Lot& b, int bx, int bz) {
    const float cx = (b.x0 + b.x1) / 2, cz = (b.z0 + b.z1) / 2;
    enum { Houses, Shops, Flats, Downtown, Bank, Park, Yard };
    static constexpr int plan[3][4] = {{Houses, Flats, Downtown, Yard}, {Shops, Park, Bank, Flats}, {Houses, Shops, Flats, Houses}};
    switch (plan[bz][bx]) {
      case Houses:
        rows(b, "house", makeHouse, 8.5f, 10, 10, 2.5f, 2.2f);
        for (int i = 0; i < 9; i++) { const float x = rng.range(b.x0 + 1, b.x1 - 1), z = rng.range(b.z0 + 1, b.z1 - 1); yardTree(x, z); }
        break;
      case Shops:
        ground(b.x0, b.z0, b.x1, b.z1, Ground::Concrete);
        rows(b, "shop", makeShop, 8, 12, 11, 0, 0);
        for (int i = 0; i < 4; i++) { float x = rng.range(b.x0 + 2, b.x1 - 2); if (clear(x, cz, 1.3f)) prop(PropType::Dumpster, x, cz, 0, 1, rgb(0x3f6b4a)); }
        for (int i = 0; i < 5; i++) { float x = rng.range(b.x0 + 2, b.x1 - 2), z = cz + rng.range(-2.f, 2.f); if (clear(x, z, .6f)) prop(PropType::Barrel, x, z, 0, 1, rgb(0xb03a26)); }
        break;
      case Flats:
        ground(b.x0, cz - 6, b.x1, cz + 6, Ground::Concrete);
        rows(b, "apartment", makeApartment, 16, 18, 10, .5f, 2.5f);
        for (float x = b.x0 + 3; x < b.x1 - 2; x += 3.2f) if (rng.chance(.6f) && clear(x, cz, 1.9f)) car(x, cz, rng.chance(.5f) ? 0.f : kPi);
        break;
      case Downtown:
        ground(b.x0, b.z0, b.x1, b.z1, Ground::Plaza);
        place("office", makeOffice(rng, 66, 58), b.x0 + 1, b.z0 + 2, 0);
        place("office", makeOffice(rng, 58, 66), b.x1 - 16, b.z1 - 18, 2);
        place("shop", makeShop(rng, 52, 44), b.x1 - 15, b.z0 + 1, 0);
        place("apartment", makeApartment(rng, 64, 40), b.x0 + 1, b.z1 - 13.5f, 2);
        plazaTrees(cx, cz, 5);
        break;
      case Bank:
        ground(b.x0, b.z0, b.x1, b.z1, Ground::Plaza);
        place("bank", makeBank(rng, 72, 60), cx - 9, b.z0 + 2, 2);
        place("office", makeOffice(rng, 42, 50), b.x1 - 11.5f, b.z0 + 1, 0);
        place("shop", makeShop(rng, 40, 40), b.x0 + .5f, b.z0 + 1, 0);
        // Keep the central approach and the bank guards' spawn lanes open.
        prop(PropType::CallBox,cx-15,b.z1-13);
        prop(PropType::NewsBox,cx-13,b.z1-13);
        prop(PropType::LunchCart,cx-10,b.z1-12,.25f);
        prop(PropType::Planter,cx-7,b.z1-11);
        prop(PropType::Fountain,cx+11,b.z1-12);
        for (float dx : {7.f,15.f}) prop(PropType::Planter,cx+dx,b.z1-12);
        plazaTrees(cx, b.z1 - 6, 14);
        for (float x = cx - 12; x <= cx + 12; x += 6) prop(PropType::Bench, x, b.z1 - 3.5f, 0);
        break;
      case Park:
        for (float t = 0; t < 1; t += .004f) {
          w.paint({lerp(b.x0, b.x1, t), 0, cz + std::sin(t * 7) * 6}, 1.3f, Ground::Dirt, .25f);
          w.paint({cx + std::sin(t * 6) * 5, 0, lerp(b.z0, b.z1, t)}, 1.3f, Ground::Dirt, .25f);
        }
        for (int i = 0; i < 46; i++) {
          float x = rng.range(b.x0 + 1, b.x1 - 1), z = rng.range(b.z0 + 1, b.z1 - 1);
          if (w.groundType(x, z) != Ground::Dirt && clear(x, z, 1.6f)) plant(rng.chance(.25f) ? PropType::Pine : rng.chance(.3f) ? PropType::Bush : PropType::Tree, x, z, .8f, 1.2f);
        }
        for (int i = 0; i < 6; i++) { float x = rng.range(b.x0 + 4, b.x1 - 4), z = rng.range(b.z0 + 4, b.z1 - 4); if (clear(x, z, 1)) prop(PropType::Bench, x, z, rng.range(0.f, kTau)); }
        break;
      case Yard: {
        ground(b.x0, b.z0, b.x1, b.z1, Ground::Concrete);
        place("warehouse", makeWarehouse(rng, 68, 72), b.x0 + 1, b.z0 + 2, 2);
        place("warehouse", makeWarehouse(rng, 64, 60), b.x1 - 17, b.z0 + 2, 2);
        const size_t first=w.props.size();
        for (int i = 0; i < 16; i++) { float x = rng.range(b.x0 + 2, b.x1 - 2), z = rng.range(b.z1 - 11, b.z1 - 2); if (clear(x, z, .7f)) { const PropType t = rng.chance(.75f) ? PropType::Barrel : PropType::Dumpster; prop(t, x, z, 0, 1, rng.chance(.5f) ? rgb(0xb03a26) : rgb(0x2f5f8f)); } }
        loadingYard(b,first);
        break;
      }
    }
  }
  void plant(PropType t, float x, float z, float small, float large) { const float yaw = rng.range(0.f, kTau), size = rng.range(small, large); prop(t, x, z, yaw, size, t == PropType::Rock ? rgb(0xa9a59b) : Color{}); }
  void yardTree(float x, float z) { if (clear(x, z, 1.4f)) plant(rng.chance(.3f) ? PropType::Palm : rng.chance(.4f) ? PropType::Bush : PropType::Tree, x, z, .75f, 1.05f); }
  void plazaTrees(float cx, float cz, float spread) { for (float x = cx - spread; x <= cx + spread; x += 7) if (clear(x, cz, 1.5f)) prop(PropType::Tree, x, cz, 0, .8f); }

  void car(float x, float z, float yaw) {
    static const uint32_t paint[] = {0xa63224, 0xc9c4b8, 0x2f4f72, 0x3a3d40, 0x6f7f5b, 0xd0a53a, 0x8b9aa5, 0x5a2b2b, 0xe8e6e0};
    PropType t = rng.chance(.6f) ? PropType::Sedan : rng.chance(.5f) ? PropType::Van : PropType::Pickup;
    yaw += rng.range(-.04f, .04f);
    prop(t, x, z, yaw, 1, rgb(paint[rng.range(0, 8)]));
  }

  void streetFurniture() {
    const float curb = Layout::kStreet / 2, half = curb + Layout::kWalk;
    auto nearCross = [&](float v, const float* lines, int n) { for (int i = 0; i < n; i++) if (std::fabs(v - lines[i]) < half + 2) return true; return false; };
    for (float c : Layout::streetZ)
      for (float x = Layout::streetX[0]; x < Layout::streetX[4]; x += 6.5f) {
        if (nearCross(x, Layout::streetX, 5)) continue;
        for (int s : {-1, 1}) along(x, c + float(s) * (curb + .5f), x, c + float(s) * (curb - 1.1f), s > 0 ? kPi / 2 : -kPi / 2, s > 0 ? kPi : 0);
      }
    for (float c : Layout::streetX)
      for (float z = Layout::streetZ[0]; z < Layout::streetZ[3]; z += 6.5f) {
        if (nearCross(z, Layout::streetZ, 4)) continue;
        for (int s : {-1, 1}) along(c + float(s) * (curb + .5f), z, c + float(s) * (curb - 1.1f), z, s > 0 ? 0.f : kPi, s > 0 ? -kPi / 2 : kPi / 2);
      }
  }
  void signals() {
    constexpr float at = Layout::kStreet / 2 + .5f;
    for (float cx : Layout::streetX) for (float cz : Layout::streetZ) for (float s : {-1.f, 1.f}) prop(PropType::TrafficLight, cx + s * at, cz + s * at);
  }
  void along(float px, float pz, float cx, float cz, float carYaw, float face) {
    const float r = rng.unit();
    if (r > .55f && r < .66f) prop(PropType::TrashCan, px, pz, face, 1, rgb(0x5d6668));
    if (r < .22f) prop(PropType::Lamp, px, pz, face);
    else if (r < .42f) plant(rng.chance(.5f) ? PropType::Palm : PropType::Tree, px, pz, .85f, .85f);
    else if (r < .47f) prop(PropType::Hydrant, px, pz, face, 1, rgb(0xc03a2b));
    else if (r < .51f) prop(PropType::Mailbox, px, pz, face, 1, rgb(0x2f5f9f));
    else if (r < .55f) prop(PropType::Bench, px, pz, face);
    if (rng.chance(.3f)) car(cx, cz, carYaw);
  }

  void wilderness() {
    for (int i = 0; i < 900; i++) {
      const float x = rng.range(4.f, kWorldSize - 4), z = rng.range(Layout::cityZ1 + 2, kWorldSize - 4);
      const float h = w.groundHeight(x, z);
      if (std::fabs(x - Layout::bridgeX) < 8 && z < 222) continue;
      if (h < kWaterLevel + .5f || w.groundNormal(x, z).y < .86f) continue;
      if (fbm(x * .03f, z * .03f, 3, w.seed + 31) < .44f) continue;  // clearings
      bool ok = true;
      const float need = rng.range(1.2f, 2.6f);
      for (auto& p : w.props) if (p.pos.z > Layout::cityZ1 && length(Vec2{p.pos.x - x, p.pos.z - z}) < need) { ok = false; break; }
      if (!ok) continue;
      const float r = rng.unit();
      plant(r < .55f ? PropType::Pine : r < .8f ? PropType::Tree : r < .95f ? PropType::Bush : PropType::Rock, x, z, .75f, 1.3f);
    }
  }
};

void generateCity(World& w) { CityBuilder(w).run(); }
void generateCountry(World& w) { CityBuilder(w).country(); }
void generateCityEdge(World& w) { CityBuilder(w).edge(); }

}  // namespace neo
