// A dense block of voxels of any size, and the mesher that turns one into quads.
// Buildings pieces, cars, trees, mecha limbs and world chunks all go through meshVolume().
#pragma once
#include <array>
#include <cstdint>
#include <vector>
#include "voxel/materials.h"

namespace neo {

struct Volume {
  int nx = 0, ny = 0, nz = 0;
  std::vector<uint8_t> v;

  Volume() = default;
  Volume(int x, int y, int z) : nx(x), ny(y), nz(z), v(size_t(x) * size_t(y) * size_t(z), 0) {}
  bool in(int x, int y, int z) const { return x >= 0 && y >= 0 && z >= 0 && x < nx && y < ny && z < nz; }
  size_t idx(int x, int y, int z) const { return size_t(x) + size_t(nx) * (size_t(z) + size_t(nz) * size_t(y)); }
  uint8_t get(int x, int y, int z) const { return in(x, y, z) ? v[idx(x, y, z)] : uint8_t(0); }
  void set(int x, int y, int z, uint8_t m) { if (in(x, y, z)) v[idx(x, y, z)] = m; }
  // Inclusive box fill.
  void box(int x0, int y0, int z0, int x1, int y1, int z1, uint8_t m);
  void ellipsoid(Vec3 c, Vec3 r, uint8_t m, uint32_t seed = 0, float roughness = 0);
};

// 8 bytes. Four per quad, drawn with the shared index pattern 0 1 2 0 2 3.
struct VoxelVertex {
  uint8_t x, y, z;     // in voxels
  uint8_t normalAo;    // normal index in the low 3 bits (+x -x +y -y +z -z), ambient occlusion 0..3 in the next 2
  uint8_t mat;
  uint8_t pad[3];
};

// Greedy meshing with baked ambient occlusion. Reads a border of one voxel around the volume
// through `padded`, which has dimensions (nx+2, ny+2, nz+2). Dimensions must be 254 or less.
void meshPadded(const Volume& padded, std::vector<VoxelVertex>& out);
void meshVolume(const Volume& vol, std::vector<VoxelVertex>& out);

// Small costume models only. Bit 7 of normalAo marks fractional positions
// and per-vertex normals packed into pad, with the same quad index pattern.
void meshRounded(const Volume& vol, std::vector<VoxelVertex>& out);

// Quads come out grouped by the way they face: +x -x +y -y +z -z. starts[i] is the first quad of
// group i and starts[6] the total, so a renderer can skip the groups that face away from the camera.
std::array<int, 7> faceStarts(const std::vector<VoxelVertex>& verts);
// Half the resolution, for drawing from far away. `border` is for padded volumes, whose outer
// layer stays one thick.
Volume halved(const Volume& v, bool border);

}  // namespace neo
