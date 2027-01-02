#include "voxel/voxel_world.h"
#include <cstring>
#include <utility>
#include "core/random.h"

namespace neo {

void VoxelWorld::init(int x, int y, int z) {
  cx_ = x; cy_ = y; cz_ = z;
  chunks_.clear();
  chunks_.resize(size_t(x) * size_t(y) * size_t(z));
  dirty_.assign(chunks_.size(), 0);
  dirtyList_.clear();
}

void VoxelWorld::markDirty(int x, int y, int z) {
  // A voxel on a chunk border changes the neighbour's faces and occlusion too.
  for (int dy = -1; dy <= 1; dy++)
    for (int dz = -1; dz <= 1; dz++)
      for (int dx = -1; dx <= 1; dx++) {
        int a = (x + dx) >> 5, b = (y + dy) >> 5, c = (z + dz) >> 5;
        if (a < 0 || b < 0 || c < 0 || a >= cx_ || b >= cy_ || c >= cz_) continue;
        size_t i = chunkIndex(a, b, c);
        if (!dirty_[i]) { dirty_[i] = 1; dirtyList_.push_back(int(i)); }
      }
}

void VoxelWorld::set(int x, int y, int z, uint8_t m) {
  if (unsigned(x) >= unsigned(sizeX()) || unsigned(y) >= unsigned(sizeY()) || unsigned(z) >= unsigned(sizeZ())) return;
  auto& c = chunks_[chunkIndex(x >> 5, y >> 5, z >> 5)];
  if (!c) {
    if (!m) return;
    c = std::make_unique<ChunkData>();
    c->fill(0);
  }
  uint8_t& v = (*c)[local(x & 31, y & 31, z & 31)];
  if (v == m) return;
  v = m;
  const int lx = x & 31, ly = y & 31, lz = z & 31;
  if (lx && ly && lz && lx < 31 && ly < 31 && lz < 31) {
    size_t i = chunkIndex(x >> 5, y >> 5, z >> 5);
    if (!dirty_[i]) { dirty_[i] = 1; dirtyList_.push_back(int(i)); }
  } else markDirty(x, y, z);
}

void VoxelWorld::fill(IVec3 lo, IVec3 hi, uint8_t m) {
  for (int y = lo.y; y <= hi.y; y++) for (int z = lo.z; z <= hi.z; z++) for (int x = lo.x; x <= hi.x; x++) set(x, y, z, m);
}

Volume VoxelWorld::extract(IVec3 lo, IVec3 hi) const {
  Volume v(hi.x - lo.x + 1, hi.y - lo.y + 1, hi.z - lo.z + 1);   // starts out empty
  for (int y = std::max(0, -lo.y); y < v.ny && lo.y + y < sizeY(); y++)
    for (int z = std::max(0, -lo.z); z < v.nz && lo.z + z < sizeZ(); z++)
      for (int x = std::max(lo.x, 0); x <= std::min(hi.x, sizeX() - 1);) {   // a chunk's worth of the row at a time
        const int n = std::min(std::min(hi.x, sizeX() - 1), x | 31) - x + 1;
        if (const auto& c = chunks_[chunkIndex(x >> 5, (lo.y + y) >> 5, (lo.z + z) >> 5)]) std::memcpy(&v.v[v.idx(x - lo.x, y, z)], &(*c)[local(x & 31, (lo.y + y) & 31, (lo.z + z) & 31)], size_t(n));
        x += n;
      }
  return v;
}

void VoxelWorld::stamp(const Volume& v, IVec3 at) {
  for (int y = 0; y < v.ny; y++) for (int z = 0; z < v.nz; z++) for (int x = 0; x < v.nx; x++)
    if (uint8_t m = v.v[v.idx(x, y, z)]) set(at.x + x, at.y + y, at.z + z, m);
}

static void grow(BlastResult& r, int x, int y, int z) {
  if (r.lo.x > r.hi.x) { r.lo = r.hi = {x, y, z}; return; }
  r.lo = {std::min(r.lo.x, x), std::min(r.lo.y, y), std::min(r.lo.z, z)};
  r.hi = {std::max(r.hi.x, x), std::max(r.hi.y, y), std::max(r.hi.z, z)};
}
static void sampleRemoved(BlastResult& r, int x, int y, int z, uint8_t m) {
  constexpr size_t kMax = 160;
  RemovedVoxel v{{(float(x) + .5f) * kVoxel, (float(y) + .5f) * kVoxel, (float(z) + .5f) * kVoxel}, m};
  if (r.sample.size() < kMax) r.sample.push_back(v);
  else if (uint32_t k = hash32(uint32_t(r.removed)) % uint32_t(r.removed + 1); k < kMax) r.sample[k] = v;
  r.removed++;
}

BlastResult VoxelWorld::blast(Vec3 c, float radius, float force, uint32_t seed, bool scorch) {
  BlastResult res;
  const float reach = radius * 1.35f;
  const int x0 = int(std::floor((c.x - reach) / kVoxel)), x1 = int(std::floor((c.x + reach) / kVoxel));
  const int y0 = int(std::floor((c.y - reach) / kVoxel)), y1 = int(std::floor((c.y + reach) / kVoxel));
  const int z0 = int(std::floor((c.z - reach) / kVoxel)), z1 = int(std::floor((c.z + reach) / kVoxel));
  const float widest = radius * 1.35f / kVoxel + 1;   // in voxels, with one to spare for rounding
  for (int y = std::max(y0, 0); y <= std::min(y1, sizeY() - 1); y++)
    for (int z = std::max(z0, 0); z <= std::min(z1, sizeZ() - 1); z++) {
      // Only the part of this row inside the ball, and nothing of it where a whole chunk is air.
      const float dy = float(y) + .5f - c.y / kVoxel, dz = float(z) + .5f - c.z / kVoxel, left = widest * widest - dy * dy - dz * dz;
      if (left < 0) continue;
      const float half = std::sqrt(left) + 1, mid = c.x / kVoxel;
      const int from = std::max({x0, 0, int(std::floor(mid - half))}), to = std::min({x1, sizeX() - 1, int(std::ceil(mid + half))});
      for (int x = from; x <= to; x++) {
        const auto& chunk = chunks_[chunkIndex(x >> 5, y >> 5, z >> 5)];
        if (!chunk) { x |= 31; continue; }
        const uint8_t m = (*chunk)[local(x & 31, y & 31, z & 31)];
        if (!m) continue;
        Vec3 p{(float(x) + .5f) * kVoxel, (float(y) + .5f) * kVoxel, (float(z) + .5f) * kVoxel};
        float d = length(p - c) / radius;
        if (d > 1.35f) continue;
        float ragged = hash2f(x * 7 + z, y * 13 - z, seed);
        float f = force * (1.f - d * (.8f + .4f * ragged));
        if (f > material(m).strength) { set(x, y, z, 0); sampleRemoved(res, x, y, z, m); grow(res, x, y, z); }
        else if (scorch && d < .95f + .4f * valueNoise(float(x + y) * .28f, float(z - y) * .28f, seed) + .06f * ragged && material(m).charred != m) { set(x, y, z, material(m).charred); grow(res, x, y, z); }
      }
    }
  return res;
}

BlastResult VoxelWorld::carve(Vec3 feet, float radius, float height, float maxStrength) {
  BlastResult res;
  const int y0 = int(std::floor(feet.y / kVoxel + .5f)), y1 = int(std::floor((feet.y + height) / kVoxel));
  for (int z = int(std::floor((feet.z - radius) / kVoxel)); z <= int(std::floor((feet.z + radius) / kVoxel)); z++)
    for (int x = int(std::floor((feet.x - radius) / kVoxel)); x <= int(std::floor((feet.x + radius) / kVoxel)); x++) {
      float dx = (float(x) + .5f) * kVoxel - feet.x, dz = (float(z) + .5f) * kVoxel - feet.z;
      if (dx * dx + dz * dz > radius * radius) continue;
      for (int y = y0; y <= y1; y++)
        if (uint8_t m = get(x, y, z); m && material(m).strength <= maxStrength) { set(x, y, z, 0); sampleRemoved(res, x, y, z, m); grow(res, x, y, z); }
    }
  return res;
}

RayHit VoxelWorld::raycast(Vec3 from, Vec3 dir, float maxDist) const {
  dir = normalize(dir);
  const float o[3] = {from.x / kVoxel, from.y / kVoxel, from.z / kVoxel}, d[3] = {dir.x, dir.y, dir.z};
  int c[3], step[3];
  float tMax[3], tDelta[3];
  for (int i = 0; i < 3; i++) {
    c[i] = int(std::floor(o[i]));
    step[i] = d[i] > 0 ? 1 : -1;
    tDelta[i] = std::fabs(d[i]) > 1e-8f ? 1 / std::fabs(d[i]) : 1e30f;
    tMax[i] = std::fabs(d[i]) > 1e-8f ? (d[i] > 0 ? float(c[i] + 1) - o[i] : o[i] - float(c[i])) * tDelta[i] : 1e30f;
  }
  const float end = maxDist / kVoxel;
  float t = 0;
  while (t <= end) {
    if (uint8_t m = get(c[0], c[1], c[2])) return {true, from + dir * (t * kVoxel), t * kVoxel, m};
    int a = tMax[0] < tMax[1] ? (tMax[0] < tMax[2] ? 0 : 2) : (tMax[1] < tMax[2] ? 1 : 2);
    t = tMax[a];
    tMax[a] += tDelta[a];
    c[a] += step[a];
  }
  return {};
}

float VoxelWorld::topBelow(float x, float y, float z) const {
  const int vx = int(std::floor(x / kVoxel)), vz = int(std::floor(z / kVoxel));
  if (vx < 0 || vz < 0 || vx >= sizeX() || vz >= sizeZ()) return -1e9f;
  for (int vy = std::min(int(std::floor(y / kVoxel)), sizeY() - 1); vy >= 0;) {
    const auto& c = chunks_[chunkIndex(vx >> 5, vy >> 5, vz >> 5)];
    if (!c) { vy = (vy >> 5 << 5) - 1; continue; }
    if ((*c)[local(vx & 31, vy & 31, vz & 31)]) return float(vy + 1) * kVoxel;
    vy--;
  }
  return -1e9f;
}

bool VoxelWorld::paddedChunk(int index, Volume& p) const {
  const auto& c = chunks_[size_t(index)];
  if (!c) return false;
  if (p.nx != kChunk + 2) p = Volume(kChunk + 2, kChunk + 2, kChunk + 2);
  IVec3 cc = chunkCoord(index);
  const int ox = cc.x * kChunk - 1, oy = cc.y * kChunk - 1, oz = cc.z * kChunk - 1;
  bool any = false;
  for (int y = 0; y < kChunk + 2; y++)
    for (int z = 0; z < kChunk + 2; z++) {
      uint8_t* row = &p.v[p.idx(0, y, z)];
      if (y > 0 && z > 0 && y <= kChunk && z <= kChunk) {
        std::memcpy(row + 1, &(*c)[local(0, y - 1, z - 1)], kChunk);
        for (int x = 1; x <= kChunk && !any; x++) any = row[x] != 0;
        row[0] = get(ox, oy + y, oz + z);
        row[kChunk + 1] = get(ox + kChunk + 1, oy + y, oz + z);
      } else for (int x = 0; x < kChunk + 2; x++) row[x] = get(ox + x, oy + y, oz + z);
    }
  return any;
}

std::vector<int> VoxelWorld::takeDirty() {
  for (int i : dirtyList_) dirty_[size_t(i)] = 0;
  return std::exchange(dirtyList_, {});
}
size_t VoxelWorld::memoryBytes() const {
  size_t n = chunks_.size() * sizeof(void*);
  for (auto& c : chunks_) if (c) n += sizeof(ChunkData);
  return n;
}
uint64_t VoxelWorld::checksum() const {
  uint64_t h = 1469598103934665603ull;
  for (size_t i = 0; i < chunks_.size(); i++)
    if (chunks_[i])
      for (size_t k = 0; k < chunks_[i]->size(); k++) if (uint8_t v = (*chunks_[i])[k]) h = (h ^ (i * 32768 + k) ^ (uint64_t(v) << 40)) * 1099511628211ull;
  return h;
}

std::vector<int> measureSupport(const VoxelWorld& w, IVec3 lo, IVec3 hi) {
  std::vector<int> n(size_t(hi.y - lo.y + 1), 0);
  for (int y = lo.y; y <= hi.y; y++) for (int z = lo.z; z <= hi.z; z++) for (int x = lo.x; x <= hi.x; x++) n[size_t(y - lo.y)] += w.get(x, y, z) != 0;
  return n;
}

std::vector<LoosePiece> findLoose(VoxelWorld& world, IVec3 lo, IVec3 hi, const std::vector<int>& full) {
  std::vector<LoosePiece> out;
  Volume v = world.extract(lo, hi);
  const int nx = v.nx, ny = v.ny, nz = v.nz;
  const size_t layer = size_t(nx) * size_t(nz);

  // Rule two: a storey that has lost most of its structure gives way. Averaging over a metre
  // keeps one row of windows from counting as a weak storey.
  int breakAt = -1;
  Vec3 tip;
  std::vector<int> now(size_t(ny), 0);
  for (int y = 0; y < ny; y++) for (size_t i = 0; i < layer; i++) now[size_t(y)] += v.v[size_t(y) * layer + i] != 0;
  constexpr int kBand = 4;
  for (int y = 0; y + kBand < ny && breakAt < 0; y++) {
    int f = 0, n = 0;
    for (int k = 0; k < kBand; k++) { f += full[size_t(y + k)]; n += now[size_t(y + k)]; }
    if (f > 40 && float(n) < .42f * float(f)) breakAt = y + kBand - 1;
  }
  std::vector<int> stack;
  std::vector<uint8_t> held(v.v.size(), 0);
  auto flood = [&] {
    while (!stack.empty()) {
      int i = stack.back();
      stack.pop_back();
      int y = int(size_t(i) / layer), r = int(size_t(i) % layer), x = r % nx, z = r / nx;
      const int nb[6] = {x > 0 ? i - 1 : -1, x < nx - 1 ? i + 1 : -1, z > 0 ? i - nx : -1, z < nz - 1 ? i + nx : -1, y > 0 ? i - int(layer) : -1, y < ny - 1 ? i + int(layer) : -1};
      for (int n : nb) if (n >= 0 && v.v[size_t(n)] && !held[size_t(n)]) { held[size_t(n)] = 1; stack.push_back(n); }
    }
  };
  if (breakAt >= 0) {
    // Lean towards the side that lost its walls.
    Vec3 have, had{float(nx) * .5f, 0, float(nz) * .5f};
    int n = 0;
    for (int y = std::max(0, breakAt - kBand + 1); y <= breakAt; y++)
      for (size_t i = 0; i < layer; i++) if (v.v[size_t(y) * layer + i]) { have += Vec3{float(i % size_t(nx)), 0, float(i / size_t(nx))}; n++; }
    if (n) tip = (had - have * (1.f / float(n))) * (2.f / float(std::max(nx, nz)));
  }
  for (size_t i = 0; i < layer; i++) if (v.v[i]) { held[i] = 1; stack.push_back(int(i)); }
  if (breakAt >= 0) {
    // Cut the block above off before flooding, so that it counts as loose.
    Volume saved = v;
    std::fill(v.v.begin() + long(size_t(breakAt + 1) * layer), v.v.end(), uint8_t(0));
    flood();
    v = std::move(saved);
  } else flood();

  std::vector<uint8_t> seen = held;
  for (size_t s = 0; s < v.v.size(); s++) {
    if (!v.v[s] || seen[s]) continue;
    seen[s] = 1;
    stack.push_back(int(s));
    // Collect this component.
    std::vector<int> cells{int(s)};
    IVec3 a{nx, ny, nz}, b{-1, -1, -1};
    while (!stack.empty()) {
      int i = stack.back();
      stack.pop_back();
      int y = int(size_t(i) / layer), r = int(size_t(i) % layer), x = r % nx, z = r / nx;
      a = {std::min(a.x, x), std::min(a.y, y), std::min(a.z, z)};
      b = {std::max(b.x, x), std::max(b.y, y), std::max(b.z, z)};
      const int nb[6] = {x > 0 ? i - 1 : -1, x < nx - 1 ? i + 1 : -1, z > 0 ? i - nx : -1, z < nz - 1 ? i + nx : -1, y > 0 ? i - int(layer) : -1, y < ny - 1 ? i + int(layer) : -1};
      for (int n : nb) if (n >= 0 && v.v[size_t(n)] && !seen[size_t(n)]) { seen[size_t(n)] = 1; stack.push_back(n); cells.push_back(n); }
    }
    LoosePiece p;
    p.volume = Volume(b.x - a.x + 1, b.y - a.y + 1, b.z - a.z + 1);
    p.origin = {lo.x + a.x, lo.y + a.y, lo.z + a.z};
    p.tipDirection = tip;
    p.voxels = int(cells.size());
    for (int i : cells) {
      int y = int(size_t(i) / layer), r = int(size_t(i) % layer), x = r % nx, z = r / nx;
      p.volume.set(x - a.x, y - a.y, z - a.z, v.v[size_t(i)]);
      world.set(lo.x + x, lo.y + y, lo.z + z, 0);
    }
    out.push_back(std::move(p));
  }
  return out;
}

}  // namespace neo
