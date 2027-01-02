// The destructible part of the map: a sparse grid of 32^3 voxel chunks. Empty chunks cost
// one null pointer. World position = voxel index * kVoxel.
#pragma once
#include <array>
#include <memory>
#include <vector>
#include "core/math.h"
#include "voxel/volume.h"

namespace neo {

constexpr float kVoxel = 0.25f;  // metres
constexpr int kChunk = 32;       // voxels per chunk side, 8 metres
constexpr float kChunkMetres = kChunk * kVoxel;

struct RemovedVoxel { Vec3 pos; uint8_t mat; };

struct BlastResult {
  int removed = 0;
  std::vector<RemovedVoxel> sample;  // an evenly spread subset, for debris
  IVec3 lo{1, 1, 1}, hi{0, 0, 0};    // voxel bounds of everything changed; empty if lo.x > hi.x
};

struct RayHit { bool hit = false; Vec3 pos; float dist = 0; uint8_t mat = 0; };

class VoxelWorld {
 public:
  using ChunkData = std::array<uint8_t, size_t(kChunk) * kChunk * kChunk>;

  void init(int chunksX, int chunksY, int chunksZ);
  int sizeX() const { return cx_ * kChunk; }
  int sizeY() const { return cy_ * kChunk; }
  int sizeZ() const { return cz_ * kChunk; }
  int chunkCount() const { return int(chunks_.size()); }
  IVec3 chunkCoord(int i) const { return {i % cx_, i / (cx_ * cz_), i / cx_ % cz_}; }

  uint8_t get(int x, int y, int z) const {
    if (unsigned(x) >= unsigned(sizeX()) || unsigned(y) >= unsigned(sizeY()) || unsigned(z) >= unsigned(sizeZ())) return 0;
    const auto& c = chunks_[chunkIndex(x >> 5, y >> 5, z >> 5)];
    return c ? (*c)[local(x & 31, y & 31, z & 31)] : uint8_t(0);
  }
  void set(int x, int y, int z, uint8_t m);
  void fill(IVec3 lo, IVec3 hi, uint8_t m);  // inclusive
  uint8_t at(Vec3 p) const { return get(int(std::floor(p.x / kVoxel)), int(std::floor(p.y / kVoxel)), int(std::floor(p.z / kVoxel))); }
  bool solid(Vec3 p) const { return at(p) != 0; }

  // Copies a region into a dense volume, or stamps one in.
  Volume extract(IVec3 lo, IVec3 hi) const;
  void stamp(const Volume& v, IVec3 at);

  // Removes voxels weaker than force * (1 - distance / radius) and scorches the survivors nearby.
  BlastResult blast(Vec3 centre, float radius, float force, uint32_t seed, bool scorch = true);
  // Removes a standing capsule of voxels, for a body going through a wall. maxStrength caps what gives way.
  BlastResult carve(Vec3 feet, float radius, float height, float maxStrength);

  RayHit raycast(Vec3 from, Vec3 dir, float maxDist) const;
  // Highest solid voxel top at or below y in this column, or -1e9 if there is none.
  float topBelow(float x, float y, float z) const;

  // Fills `padded` (34^3) with a chunk and its border. False if the chunk is empty.
  bool paddedChunk(int index, Volume& padded) const;
  // Chunks changed since the last call. The renderer uses this to rebuild meshes.
  std::vector<int> takeDirty();
  size_t memoryBytes() const;
  uint64_t checksum() const;

 private:
  size_t chunkIndex(int x, int y, int z) const { return size_t(x) + size_t(cx_) * (size_t(z) + size_t(cz_) * size_t(y)); }
  static size_t local(int x, int y, int z) { return size_t(x) + kChunk * (size_t(z) + kChunk * size_t(y)); }
  void markDirty(int x, int y, int z);
  int cx_ = 0, cy_ = 0, cz_ = 0;
  std::vector<std::unique_ptr<ChunkData>> chunks_;
  std::vector<uint8_t> dirty_;
  std::vector<int> dirtyList_;
};

// A part of a building that has lost its support.
struct LoosePiece {
  Volume volume;
  IVec3 origin;      // voxel position of the volume's corner
  Vec3 tipDirection; // which way it leans as it falls; zero for straight down
  int voxels = 0;
};

// Finds every part of the region that no longer holds up, removes it from the world and returns it.
// Two rules decide that: a part is loose if nothing joins it to the ground (y == lo.y counts as
// ground), and everything above a storey is loose once that storey has lost most of its structure.
// fullSupport[i] is the solid voxel count layer i had when the building was whole.
std::vector<LoosePiece> findLoose(VoxelWorld& world, IVec3 lo, IVec3 hi, const std::vector<int>& fullSupport);
std::vector<int> measureSupport(const VoxelWorld& world, IVec3 lo, IVec3 hi);

}  // namespace neo
