#include "world/water.h"

namespace neo {

namespace {
constexpr float kDt = 1 / 30.f;
constexpr float kG = 14;           // brisker than real, to go with the rest of the game
constexpr float kDeepest = 5.5f;   // deeper water carries waves no faster, which keeps the step stable
constexpr float kDrag = .992f;    // open water forgets its waves in some ten seconds
constexpr int kEdge = 8;           // cells at the map's edge that soak waves up and keep the river full
}

void WaterSim::init(int n, float rest) {
  n_ = n; t_ = n / kTile; rest_ = rest; moving_ = 0;
  const size_t c = size_t(n) * size_t(n), t = size_t(t_) * size_t(t_);
  for (auto* v : {&bed_, &depth_, &vx_, &vz_, &qx_, &qz_, &foam_}) v->assign(c, 0);
  awake_.assign(t, 0); work_.assign(t, 0); changed_.assign(t, 1);
  springs_.clear();
}

void WaterSim::wake(int x0, int z0, int x1, int z1) {
  x0 = std::max(x0, 0) / kTile; z0 = std::max(z0, 0) / kTile; x1 = std::min(x1, n_ - 1) / kTile; z1 = std::min(z1, n_ - 1) / kTile;
  for (int z = z0; z <= z1; z++) for (int x = x0; x <= x1; x++) awake_[size_t(x + z * t_)] = 1;
}

void WaterSim::setBed(int x, int z, float h) {
  if (x < 0 || z < 0 || x >= n_ || z >= n_) return;
  const size_t i = at(x, z);
  if (std::fabs(bed_[i] - h) < 1e-4f) return;
  const bool wet = depth_[i] > kDry;
  if (wet && h > bed_[i]) depth_[i] = std::max(0.f, depth_[i] - (h - bed_[i]));
  bed_[i] = h;
  auto wetAt = [&](int a, int b) { return a >= 0 && b >= 0 && a < n_ && b < n_ && depth_[at(a, b)] > kDry; };
  if (wet || wetAt(x - 1, z) || wetAt(x + 1, z) || wetAt(x, z - 1) || wetAt(x, z + 1)) wake(x - 1, z - 1, x + 1, z + 1);
}

void WaterSim::fill() {
  for (size_t i = 0; i < bed_.size(); i++) { depth_[i] = std::max(0.f, rest_ - bed_[i]); vx_[i] = vz_[i] = qx_[i] = qz_[i] = foam_[i] = 0; }
  std::fill(awake_.begin(), awake_.end(), uint8_t(0));
  std::fill(changed_.begin(), changed_.end(), uint8_t(1));
  springs_.clear();
}

void WaterSim::tick() {
  for (size_t i = 0; i < springs_.size(); i++) {
    Spring& s = springs_[i];
    addWater(s.at, .9f, s.rate * kDt);
    if ((s.left -= kDt) <= 0) { springs_.erase(springs_.begin() + long(i)); i--; }
  }
  // Work on every waking tile and the ones next to it, so that what flows over an edge arrives.
  std::fill(work_.begin(), work_.end(), uint8_t(0));
  moving_ = 0;
  for (int z = 0; z < t_; z++)
    for (int x = 0; x < t_; x++) {
      if (!awake_[size_t(x + z * t_)]) continue;
      moving_++;
      for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) if (x + dx >= 0 && z + dz >= 0 && x + dx < t_ && z + dz < t_) work_[size_t(x + dx + (z + dz) * t_)] = 1;
    }
  if (!moving_) return;
  list_.clear();
  for (int i = 0; i < t_ * t_; i++) if (work_[size_t(i)]) list_.push_back(i);

  constexpr float k = kDt / kWaterCell, kVMax = .45f / k;
  // 1. Water speeds up towards lower water.
  for (int t : list_) {
    const int x0 = t % t_ * kTile, z0 = t / t_ * kTile;
    for (int z = z0; z < z0 + kTile; z++) {
      auto face = [&](std::vector<float>& vel, std::vector<float>& q, size_t step, int x1) {
        float *v = &vel[at(0, z)], *f = &q[at(0, z)];
        const float *b = &bed_[at(0, z)], *d = &depth_[at(0, z)];
        for (int x = x0; x < x1; x++) {
          const size_t i = size_t(x), j = i + step;
          const float ha = b[i] + d[i], hb = b[j] + d[j];
          const float deep = std::max(ha, hb) - std::max(b[i], b[j]);   // how much of the face is under water
          float s = (v[i] + (ha - hb) * (kG * k)) * kDrag;
          s /= 1 + .05f * kDt * std::fabs(s) / std::max(deep, .02f);     // shallow water drags on the ground
          s = std::min(std::max(s, -kVMax), kVMax);
          s = deep > kDry ? s : 0;
          v[i] = s;
          f[i] = s * std::min(deep, kDeepest) * k;
        }
      };
      face(vx_, qx_, 1, std::min(x0 + kTile, n_ - 1));
      if (z < n_ - 1) face(vz_, qz_, size_t(n_), x0 + kTile);
    }
  }
  // 2. No cell may give more than it has. Each face has one giver, so scaling in place is safe.
  for (int t : list_) {
    const int x0 = t % t_ * kTile, z0 = t / t_ * kTile;
    for (int z = z0; z < z0 + kTile; z++)
      for (int x = x0; x < x0 + kTile; x++) {
        const size_t i = at(x, z);
        if (depth_[i] > 4) continue;
        float *r = &qx_[i], *l = x ? &qx_[i - 1] : nullptr, *dn = &qz_[i], *up = z ? &qz_[i - size_t(n_)] : nullptr;
        const float out = std::max(*r, 0.f) + std::max(*dn, 0.f) + (l ? std::max(-*l, 0.f) : 0) + (up ? std::max(-*up, 0.f) : 0);
        if (out <= depth_[i]) continue;
        const float s = depth_[i] / out;
        if (*r > 0) *r *= s;
        if (*dn > 0) *dn *= s;
        if (l && *l < 0) *l *= s;
        if (up && *up < 0) *up *= s;
      }
  }
  // 3. Move it.
  for (int t : list_) {
    const int x0 = t % t_ * kTile, z0 = t / t_ * kTile;
    float busy = 0, foamy = 0;
    bool puddle = false;
    for (int z = z0; z < z0 + kTile; z++) {
      const size_t row = at(0, z);
      const float* above = z ? &qz_[row - size_t(n_)] : nullptr;
      for (int x = x0; x < x0 + kTile; x++) {
        const size_t i = row + size_t(x);
        const float change = (x ? qx_[i - 1] : 0) - qx_[i] + (above ? above[x] : 0) - qz_[i];
        depth_[i] = std::max(depth_[i] + change, 0.f);
        if (depth_[i] > 0 && bed_[i] > rest_ + .2f) {  // floodwater soaks away and finds the drains
          depth_[i] = std::max(depth_[i] - .0005f, 0.f);
          puddle = true;
        }
        const float stir = std::fabs(change);
        // Breaking water goes white, and stays so for a while.
        foam_[i] = std::min(std::max(foam_[i] * .962f - .002f, 0.f) + std::min(std::max(stir - .13f, 0.f) * .8f, .12f), 1.f);
        busy = std::max(busy, std::max(stir * 30, std::max(std::fabs(qx_[i]), std::fabs(qz_[i])) * 2));
        foamy = std::max(foamy, foam_[i]);
      }
    }
    const bool rim = x0 == 0 || z0 == 0 || x0 + kTile == n_ || z0 + kTile == n_;
    if (rim)
      for (int z = z0; z < z0 + kTile; z++)
        for (int x = x0; x < x0 + kTile; x++) {
          const int e = std::min({x, z, n_ - 1 - x, n_ - 1 - z});
          if (e >= kEdge) continue;
          const size_t i = at(x, z);
          const float soak = .25f * (1 - float(e) / kEdge), want = std::max(rest_ - bed_[i], 0.f);
          depth_[i] += (want - depth_[i]) * soak;
          vx_[i] *= 1 - soak; vz_[i] *= 1 - soak;
        }
    const bool stays = busy > .025f || foamy > .02f || puddle;
    if (!stays && awake_[size_t(t)])
      for (int z = z0; z < z0 + kTile; z++) for (int x = x0; x < x0 + kTile; x++) { const size_t i = at(x, z); vx_[i] = vz_[i] = qx_[i] = qz_[i] = foam_[i] = 0; }
    awake_[size_t(t)] = stays;
    changed_[size_t(t)] = 1;
  }
}

float WaterSim::depth(float x, float z) const {
  const int ix = std::clamp(int(x / kWaterCell), 0, n_ - 1), iz = std::clamp(int(z / kWaterCell), 0, n_ - 1);
  const float d = depth_[at(ix, iz)];
  return d > kDry ? d : 0;
}

float WaterSim::surface(float x, float z) const {
  const float fx = std::clamp(x / kWaterCell - .5f, 0.f, float(n_) - 1.001f), fz = std::clamp(z / kWaterCell - .5f, 0.f, float(n_) - 1.001f);
  const int ix = int(fx), iz = int(fz);
  const float tx = fx - float(ix), tz = fz - float(iz);
  float sum = 0, weight = 0;
  for (int k = 0; k < 4; k++) {  // only the wet corners count
    const size_t i = at(std::min(ix + (k & 1), n_ - 1), std::min(iz + (k >> 1), n_ - 1));
    if (depth_[i] <= kDry) continue;
    const float w = (k & 1 ? tx : 1 - tx) * (k >> 1 ? tz : 1 - tz) + 1e-4f;
    sum += w * (bed_[i] + depth_[i]);
    weight += w;
  }
  return weight > 0 ? sum / weight : bed_[at(ix, iz)];
}

Vec2 WaterSim::flow(float x, float z) const {
  const int ix = std::clamp(int(x / kWaterCell), 1, n_ - 1), iz = std::clamp(int(z / kWaterCell), 1, n_ - 1);
  const size_t i = at(ix, iz);
  if (depth_[i] <= kDry) return {0, 0};
  return {(vx_[i] + vx_[i - 1]) * .5f, (vz_[i] + vz_[i - size_t(n_)]) * .5f};
}

// Calls f(cell, distance / radius) for every cell in a circle, and wakes them.
template <class F> void WaterSim::disc(Vec3 c, float radius, F f) {
  const int x0 = std::max(int((c.x - radius) / kWaterCell), 0), x1 = std::min(int((c.x + radius) / kWaterCell), n_ - 1);
  const int z0 = std::max(int((c.z - radius) / kWaterCell), 0), z1 = std::min(int((c.z + radius) / kWaterCell), n_ - 1);
  if (x0 > x1 || z0 > z1) return;
  wake(x0, z0, x1, z1);
  for (int z = z0; z <= z1; z++)
    for (int x = x0; x <= x1; x++) {
      const float dx = (float(x) + .5f) * kWaterCell - c.x, dz = (float(z) + .5f) * kWaterCell - c.z, r = std::sqrt(dx * dx + dz * dz) / radius;
      if (r < 1) f(at(x, z), r);
    }
}

void WaterSim::push(Vec3 c, float radius, float draught, Vec3 v) {
  radius = std::max(radius, kWaterCell * 1.1f);
  disc(c, radius, [&](size_t i, float r) {
    if (depth_[i] <= kDry) return;
    const float hold = std::min(draught / depth_[i], 1.f) * (1 - r * r) * .28f;   // a deep column hardly notices a small keel
    vx_[i] += (v.x - vx_[i]) * hold;
    vz_[i] += (v.z - vz_[i]) * hold;
  });
}

void WaterSim::displace(Vec3 c, float radius, float volume) {
  radius = std::max(radius, kWaterCell * 1.5f);
  constexpr float kCellArea = kWaterCell * kWaterCell;
  const float outer = radius * 1.7f, in2 = 1 / 1.7f;
  float inner = 0, ring = 0, taken = 0;
  disc(c, outer, [&](size_t i, float r) { if (depth_[i] > kDry) { if (r < in2) inner += 1 - r / in2 * r / in2; else ring += 1; } });
  if (inner <= 0 || ring <= 0) return;
  const float dig = volume / kCellArea / inner;
  disc(c, outer, [&](size_t i, float r) {
    if (r >= in2 || depth_[i] <= kDry) return;
    const float take = std::min(dig * (1 - r / in2 * r / in2), depth_[i] * .85f);
    depth_[i] -= take;
    taken += take;
  });
  disc(c, outer, [&](size_t i, float r) { if (r >= in2 && depth_[i] > kDry) { depth_[i] += taken / ring; foam_[i] = std::min(foam_[i] + .5f, 1.f); } });
}

void WaterSim::addWater(Vec3 c, float radius, float volume) {
  float cells = 0;
  disc(c, radius, [&](size_t, float) { cells++; });
  if (cells > 0) disc(c, radius, [&](size_t i, float) { depth_[i] += volume / (kWaterCell * kWaterCell) / cells; foam_[i] = std::min(foam_[i] + .1f, 1.f); });
}

void WaterSim::addFoam(Vec3 c, float radius, float amount) {
  disc(c, std::max(radius, kWaterCell * .8f), [&](size_t i, float r) { if (depth_[i] > kDry) foam_[i] = std::min(foam_[i] + amount * (1 - r * r), 1.f); });
}

uint8_t WaterSim::tile(int tx, int tz) const {
  if (awake_[size_t(tx + tz * t_)]) return Moving;
  for (int z = tz * kTile; z < (tz + 1) * kTile; z++) for (int x = tx * kTile; x < (tx + 1) * kTile; x++) if (depth_[at(x, z)] > kDry) return Calm;
  return Dry;
}

void WaterSim::copyTile(int tx, int tz, float* out, int stride) const {
  for (int z = 0; z < kTile; z++)
    for (int x = 0; x < kTile; x++) {
      const int cx = tx * kTile + x, cz = tz * kTile + z;
      const size_t i = at(cx, cz);
      float h = kNoWater;
      if (depth_[i] > kDry) h = bed_[i] + depth_[i];
      else {  // carry the surface one cell past the edge; the ground then cuts a clean shoreline
        float sum = 0, n = 0;
        for (int dz = -1; dz <= 1; dz++)
          for (int dx = -1; dx <= 1; dx++) {
            if (cx + dx < 0 || cz + dz < 0 || cx + dx >= n_ || cz + dz >= n_) continue;
            const size_t j = at(cx + dx, cz + dz);
            if (depth_[j] > kDry) { sum += bed_[j] + depth_[j]; n++; }
          }
        if (n > 0) h = sum / n;
      }
      out[z * stride + x * 2] = h;
      out[z * stride + x * 2 + 1] = foam_[i];
    }
}

double WaterSim::volume() const { double v = 0; for (float d : depth_) v += double(d); return v * double(kWaterCell * kWaterCell); }
uint64_t WaterSim::checksum() const { uint64_t h = 1469598103934665603ull; for (float d : depth_) h = (h ^ uint64_t(int64_t(std::lround(d * 1000)))) * 1099511628211ull; return h; }

}  // namespace neo
