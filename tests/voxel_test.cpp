#include "check.h"
#include "voxel/voxel_world.h"
using namespace neo;

TEST(mesh_of_a_box_is_six_quads) {
  Volume v(5, 4, 3);
  v.box(0, 0, 0, 4, 3, 2, mat::BrickRed);
  std::vector<VoxelVertex> q;
  meshVolume(v, q);
  CHECK(q.size() == 24);
  auto s = faceStarts(q);
  for (size_t i = 0; i < 7; i++) CHECK(s[i] == int(i));
}
TEST(rounded_mesh_keeps_thin_surfaces_and_paint_seams) {
  Volume v(2, 1, 1);
  v.set(0, 0, 0, mat::TintA);
  v.set(1, 0, 0, mat::TintB);
  std::vector<VoxelVertex> q;
  meshRounded(v, q);
  CHECK(q.size() == 40);  // ten exterior faces, no wall between colors
  auto position = [](VoxelVertex a) {
    return Vec3{a.x + (a.pad[0]&7)*.125f, a.y + (a.pad[1]&7)*.125f, a.z + (a.pad[2]&7)*.125f};
  };
  int seams = 0;
  for (size_t i = 0; i + 3 < q.size(); i += 4) {
    Vec3 n = cross(position(q[i+1]) - position(q[i]), position(q[i+3]) - position(q[i]));
    CHECK(dot(n, position(q[i]) - Vec3{1,.5f,.5f}) > 0);
    for (size_t j = i; j < i+4; ++j) {
      const auto& a = q[j];
      CHECK((a.normalAo & 128) && a.mat == q[i].mat);
      CHECK(position(a).y > 0 && position(a).y < 1);
      if (a.mat != mat::TintA || position(a).x != 1) continue;
      ++seams;
      bool joined = false;
      for (auto& b : q) if (b.mat == mat::TintB && length(position(a) - position(b)) == 0) {
        joined = true;
        for (int k = 0; k < 3; ++k) CHECK(a.pad[k] == b.pad[k]);
      }
      CHECK(joined);
    }
  }
  CHECK(seams == 8);
  meshRounded(Volume(1, 1, 1), q);
  CHECK(q.empty());
}
TEST(mesh_groups_quads_by_facing) {
  Volume v(12, 12, 12);
  v.ellipsoid({6, 6, 6}, {5, 5, 5}, mat::Leaf, 3, .4f);
  std::vector<VoxelVertex> q;
  meshVolume(v, q);
  bool sorted = true;
  for (size_t i = 4; i < q.size(); i += 4) sorted = sorted && (q[i].normalAo & 7) >= (q[i - 4].normalAo & 7);
  CHECK(sorted);
}
TEST(half_detail_keeps_thin_walls) {
  Volume v(8, 8, 8);
  v.box(2, 0, 0, 2, 7, 7, mat::BrickRed);
  Volume h = halved(v, false);
  CHECK(h.nx == 4 && h.get(1, 0, 0) == mat::BrickRed && h.get(0, 0, 0) == 0 && h.get(2, 0, 0) == 0);
}
TEST(blast_breaks_weak_things_and_spares_strong_ones) {
  VoxelWorld w;
  w.init(2, 2, 2);
  w.fill({0, 0, 0}, {63, 63, 31}, mat::BrickRed);
  const uint64_t before = w.checksum();
  CHECK(w.blast({8, 8, 4}, 2, .01f, 1).removed == 0);
  BlastResult r = w.blast({8, 8, 4}, 2, 1000, 1);
  CHECK(r.removed > 500 && !r.sample.empty());
  CHECK(!w.solid({8, 8, 4}) && w.solid({8, 8, 7.5f}) && w.solid({1, 1, 1}));
  CHECK(w.checksum() != before);
}
TEST(raycast_hits_the_near_face) {
  VoxelWorld w;
  w.init(2, 1, 1);
  w.fill({40, 0, 0}, {42, 31, 31}, mat::Concrete);
  RayHit h = w.raycast({1, 2, 2}, {1, 0, 0}, 50);
  CHECK(h.hit && std::fabs(h.dist - 9) < .02f && h.mat == mat::Concrete);
  CHECK(!w.raycast({1, 2, 2}, {1, 0, 0}, 5).hit);
}
TEST(a_tower_cut_at_the_base_comes_loose) {
  VoxelWorld w;
  w.init(1, 2, 1);
  const IVec3 lo{8, 0, 8}, hi{15, 50, 15};
  w.fill(lo, hi, mat::Concrete);
  auto support = measureSupport(w, lo, hi);
  CHECK(findLoose(w, lo, hi, support).empty());
  w.fill({8, 10, 8}, {15, 12, 15}, 0);
  auto loose = findLoose(w, lo, hi, support);
  CHECK(loose.size() == 1);
  CHECK(!loose.empty() && loose[0].voxels == 38 * 64);
  CHECK(w.get(10, 5, 10) != 0 && w.get(10, 20, 10) == 0);
}
