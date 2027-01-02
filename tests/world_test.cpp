#include "check.h"
#include "world/terrain.h"
#include "client/street_props.h"
using namespace neo;

TEST(city_is_the_same_for_the_same_seed) {
  World a, b, c;
  a.generate(7); b.generate(7); c.generate(8);
  CHECK(a.voxels.checksum() == b.voxels.checksum() && a.heights() == b.heights() && a.groundTypes() == b.groundTypes() && a.props.size() == b.props.size());
  CHECK(a.voxels.checksum() != c.voxels.checksum());
}
TEST(city_holds_together_and_has_everything) {
  for (uint32_t seed : {1u, 7u, 42u}) {
    World w;
    w.generate(seed);
    CHECK(w.buildings.size() > 15 && w.props.size() > 200);
    CHECK(w.waterDepth(90, riverCentre(90, seed)) > 4);
    int standing = 0;
    for (auto& b : w.buildings) { std::vector<LoosePiece> l = findLoose(w.voxels, b.lo, b.hi, b.support); int lost = 0; for (auto& p : l) lost += p.voxels; standing += lost < b.voxels / 20; }
    CHECK(standing == int(w.buildings.size()));  // nothing falls down by itself
    CHECK(w.voxels.memoryBytes() < 64u << 20);
  }
}
TEST(a_building_falls_when_its_ground_floor_goes) {
  World w;
  w.generate(7);
  size_t tall = 0;
  for (size_t i = 0; i < w.buildings.size(); i++) if (w.buildings[i].hi.y - w.buildings[i].lo.y > w.buildings[tall].hi.y - w.buildings[tall].lo.y) tall = i;
  const Building b = w.buildings[tall];
  for (float x = float(b.lo.x) * kVoxel; x <= float(b.hi.x) * kVoxel + 2; x += 3)
    for (float z = float(b.lo.z) * kVoxel; z <= float(b.hi.z) * kVoxel + 2; z += 3) w.blast({x, kCityLevel + 1.5f, z}, 4, 900);
  int fell = 0;
  for (int i = 0; i < 60; i++) for (auto& p : w.updateStructures()) fell += p.voxels;
  CHECK(fell > b.voxels / 3);
}

TEST(city_set_pieces_have_geometry_and_clear_navigation_on_removal) {
  for (int i=int(PropType::FreightCrate);i<int(PropType::JungleTree);i++) {   // habitat_test.cpp has the rest
    auto t=PropType(i);
    Volume v=streetProp(t);
    CHECK(v.nx>0 && v.ny>0 && v.nz>0);
    CHECK(v.ny*.125f==propDef(t).height);
    bool top=false, bottom=false;
    for (int z=0;z<v.nz;z++) for (int x=0;x<v.nx;x++) {
      top |= v.get(x,v.ny-1,z)!=0;
      bottom |= v.get(x,0,z)!=0;
    }
    CHECK(top && bottom);
  }
  World w;
  w.generate(7);
  bool seen[int(PropType::Count)]{};
  for (float z=90;z<98;z+=.5f) CHECK(w.nav.walkable(Vec3{150,0,z},.45f));
  for (size_t i=0;i<w.props.size();i++) {
    const auto& p=w.props[i];
    if (p.type<PropType::FreightCrate) continue;
    seen[int(p.type)]=true;
    const auto& d=propDef(p.type);
    CHECK(p.alive && p.hp==d.hp && d.hp>0 && d.mass>0);
    CHECK(!w.voxels.solid(p.pos+Vec3{0,.5f,0}));
    for (size_t j=0;j<w.props.size();j++) if (i!=j) {
      const auto& other=w.props[j];
      CHECK(distXZ(p.pos,other.pos)>=d.radius+propDef(other.type).radius);
    }
    auto cell=w.nav.cell(p.pos);
    CHECK((w.nav.cost(cell)==0)==d.blocks);
    w.killProp(i);
    CHECK(!p.alive && w.nav.cost(cell)>0);
  }
  for (int i=int(PropType::FreightCrate);i<int(PropType::JungleTree);i++) CHECK(seen[i]);
  for (int i=int(PropType::JungleTree);i<int(PropType::Count);i++) CHECK(!seen[i]);   // nothing of theirs in a human city
}
