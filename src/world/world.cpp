#include "world/world.h"
#include "world/terrain.h"

namespace neo {

static const PropDef kProps[int(PropType::Count)] = {
    //  name      radius height mass  hp  blocks throwable blast  box  material  rooted
    {"sedan",    1.5f, 1.45f, 1300, 90,  true,  true,  4.0f, 55, {1.9f, 1.45f, 4.5f}, "vehicle", false},
    {"van",      1.7f, 2.1f,  2100, 130, true,  true,  4.5f, 65, {2.f, 2.1f, 4.75f}, "vehicle", false},
    {"pickup",   1.6f, 1.8f,  1800, 110, true,  true,  4.2f, 60, {2.f, 1.75f, 5.f}, "vehicle", false},
    {"tree",     .45f, 7.f,   900,  60,  true,  true,  0, 0, {4.f, 6.8f, 4.f}, "timber", true},
    {"pine",     .45f, 9.f,   1100, 60,  true,  true,  0, 0, {3.f, 9.f, 3.f}, "timber", true},
    {"palm",     .35f, 8.f,   700,  50,  true,  true,  0, 0, {3.f, 8.f, 3.f}, "timber", true},
    {"bush",     .5f,  1.f,   30,   8,   false, false, 0, 0, {1.2f, 1.f, 1.2f}, "timber", true},
    {"lamp",     .25f, 6.f,   180,  30,  false, true,  0, 0, {.5f, 6.f, .6f}, "steel", true},
    {"hydrant",  .3f,  .9f,   120,  30,  false, true,  0, 0, {.6f, .9f, .6f}, "steel", true},
    {"bench",    .8f,  .9f,   60,   15,  false, true,  0, 0, {1.7f, .9f, .7f}, "timber", false},
    {"dumpster", 1.1f, 1.5f,  600,  80,  true,  true,  0, 0, {2.2f, 1.4f, 1.4f}, "steel", false},
    {"mailbox",  .35f, 1.2f,  70,   20,  false, true,  0, 0, {.6f, 1.25f, .6f}, "steel", true},
    {"barrel",   .4f,  1.f,   90,   12,  false, true,  3.6f, 75, {.75f, 1.f, .75f}, "fuel", false},
    {"rock",     1.1f, 1.3f,  2500, 200, true,  true,  0, 0, {2.4f, 1.6f, 2.1f}, "rock", false},
    {"boulder",  1.9f, 3.1f,  20000, 700, true, true,  0, 0, {4.4f, 3.1f, 3.8f}, "rock", false},
    {"birch",    .35f, 8.f,   600,  45,  true,  true,  0, 0, {4.f, 8.4f, 4.f}, "timber", true},
    {"snow_pine", .45f, 9.f,  1200, 60,  true,  true,  0, 0, {4.2f, 9.2f, 4.2f}, "timber", true},
    {"dead_tree", .35f, 6.f,  400,  30,  true,  true,  0, 0, {3.4f, 6.f, 3.4f}, "timber", true},
    {"cactus",   .4f,  4.f,   700,  25,  true,  true,  0, 0, {2.2f, 4.f, .8f}, "timber", true},
    {"log",      .6f,  .8f,   600,  60,  false, true,  0, 0, {.8f, .8f, 4.6f}, "timber", false},
    {"reeds",    .5f,  1.3f,  10,   4,   false, false, 0, 0, {1.4f, 1.3f, 1.4f}, "timber", true},
    {"scrub",    .5f,  .7f,   15,   6,   false, false, 0, 0, {1.3f, .7f, 1.3f}, "timber", true},
    {"trash can", .35f, 1.f,  25,   10,  false, true,  0, 0, {.65f, 1.f, .65f}, "steel", false},
    {"freight crate", 0.80f, 1.500f, 180, 38, true, true, 0, 0, {1.5f, 1.5f, 1.5f}, "timber", false},
    {"pallet stack", 0.80f, 0.750f, 80, 18, true, true, 0, 0, {1.5f, 0.75f, 1.5f}, "timber", false},
    {"cable reel", 0.75f, 1.500f, 320, 50, true, true, 0, 0, {1.4f, 1.5f, 1.4f}, "timber", false},
    {"forklift", 1.45f, 2.875f, 2400, 155, true, true, 0, 0, {1.7f, 2.875f, 2.9f}, "vehicle", false},
    {"gas rack", 0.70f, 1.875f, 270, 32, true, true, 4, 70, {1.4f, 1.875f, 1.1f}, "fuel", false},
    {"site generator", 0.95f, 1.500f, 520, 65, true, true, 3, 42, {1.8f, 1.5f, 1.3f}, "steel", false},
    {"work barrier", 0.85f, 1.125f, 100, 35, true, true, 0, 0, {1.7f, 1.125f, 0.8f}, "steel", false},
    {"work light", 0.50f, 3.500f, 110, 30, false, true, 0, 0, {0.9f, 3.5f, 0.9f}, "steel", false},
    {"flux cell", 0.85f, 2.250f, 610, 55, true, true, 5, 90, {1.5f, 2.25f, 1.5f}, "fuel", false},
    {"control desk", 0.80f, 1.625f, 210, 35, true, true, 0, 0, {1.5f, 1.625f, 1.1f}, "steel", true},
    {"relay mast", 0.75f, 3.625f, 450, 70, true, false, 0, 0, {1.2f, 3.625f, 1.2f}, "steel", true},
    {"call box", 0.65f, 2.375f, 250, 45, true, true, 0, 0, {1.2f, 2.375f, 1.2f}, "steel", true},
    {"lunch cart", 1.00f, 2.250f, 190, 35, true, true, 0, 0, {2.0f, 2.25f, 1.2f}, "steel", false},
    {"flower tub", 0.70f, 1.250f, 240, 35, true, true, 0, 0, {1.3f, 1.25f, 1.3f}, "rock", false},
    {"plaza fountain", 1.55f, 2.000f, 3200, 180, true, false, 0, 0, {3.0f, 2.0f, 3.0f}, "rock", true},
    {"news box", 0.45f, 1.250f, 60, 18, false, true, 0, 0, {0.8f, 1.25f, 0.8f}, "steel", false},
    {"traffic light", .25f, 4.625f, 160, 30, false, true, 0, 0, {.875f, 4.625f, .875f}, "steel", true},
    {"jungle tree", .8f, 12.f, 3200, 110, true, true, 0, 0, {6.f, 12.f, 6.f}, "timber", true},
    {"giant fern", .6f, 1.5f, 20, 6, false, false, 0, 0, {2.f, 1.5f, 2.f}, "timber", true},
    {"bone pile", .9f, 1.f, 260, 30, true, true, 0, 0, {2.f, 1.f, 1.75f}, "rock", false},
    {"totem", .45f, 4.f, 700, 45, true, true, 0, 0, {1.25f, 4.f, .875f}, "timber", true},
    {"brazier", .4f, 2.f, 130, 20, false, true, 0, 0, {.875f, 2.f, .875f}, "steel", false},
    {"egg pod", .7f, 1.75f, 240, 20, true, true, 3.4f, 60, {1.375f, 1.75f, 1.375f}, "fuel", true},
    {"spore stalk", .5f, 9.f, 900, 60, true, true, 0, 0, {4.f, 9.f, 4.f}, "timber", true},
    {"glow bulb", .3f, 3.5f, 90, 18, false, true, 0, 0, {.875f, 3.5f, 1.25f}, "timber", true},
    {"tendrils", .5f, 1.25f, 20, 6, false, false, 0, 0, {1.5f, 1.25f, 1.5f}, "timber", true},
    {"chitin shard", .9f, 3.f, 1900, 160, true, true, 0, 0, {1.875f, 3.f, 1.625f}, "rock", true},
    {"pylon", .6f, 6.f, 900, 80, true, true, 0, 0, {1.625f, 6.f, 1.625f}, "steel", true},
    {"server stack", .7f, 2.5f, 420, 40, true, true, 0, 0, {1.375f, 2.5f, 1.125f}, "steel", false},
    {"scrap heap", 1.1f, 1.25f, 700, 60, true, true, 0, 0, {2.5f, 1.25f, 2.25f}, "steel", false},
    {"coolant tank", .8f, 2.5f, 640, 40, true, true, 4.f, 70, {1.5f, 2.5f, 1.5f}, "fuel", false},
    {"mast", .5f, 9.f, 1400, 90, true, true, 0, 0, {2.5f, 9.f, 2.5f}, "steel", true},
    {"coral tree", .7f, 6.f, 1500, 70, true, true, 0, 0, {4.f, 6.f, 4.f}, "rock", true},
    {"brain coral", .9f, 1.25f, 1100, 110, true, true, 0, 0, {2.f, 1.25f, 2.f}, "rock", false},
    {"kelp stalk", .3f, 6.f, 60, 12, false, true, 0, 0, {1.625f, 6.f, 1.625f}, "timber", true},
    {"giant clam", .9f, 1.25f, 900, 90, true, true, 0, 0, {1.875f, 1.25f, 1.625f}, "rock", false},
    {"pearl lamp", .3f, 3.5f, 160, 25, false, true, 0, 0, {.875f, 3.5f, .875f}, "rock", true},
    {"headstone", .4f, 1.25f, 260, 30, false, true, 0, 0, {.875f, 1.25f, .375f}, "rock", true},
    {"grave lantern", .25f, 3.f, 110, 20, false, true, 0, 0, {.875f, 3.f, .875f}, "steel", true},
    {"stone angel", .7f, 4.f, 2600, 150, true, true, 0, 0, {2.375f, 4.f, 1.375f}, "rock", true},
    {"iron fence", .9f, 1.5f, 120, 25, true, true, 0, 0, {2.f, 1.5f, .375f}, "steel", true},
    {"black yew", .5f, 8.f, 800, 50, true, true, 0, 0, {5.f, 8.f, 5.f}, "timber", true},
};
static_assert(sizeof(kProps)/sizeof(kProps[0]) == int(PropType::Count));
const PropDef& propDef(PropType t) { return kProps[int(t)]; }

static const char* const kBiomes[int(Biome::Count)] = {"city", "forest", "desert", "mountains", "coast"};
const char* biomeName(Biome b) { return kBiomes[int(b)]; }
bool biomeFromName(const std::string& name, Biome& out) {
  for (int i = 0; i < int(Biome::Count); i++) if (name == kBiomes[i]) { out = Biome(i); return true; }
  return false;
}

void World::generate(uint32_t s, MapSpec spec, const Habitats* habitats) {
  seed = s;
  map = spec;
  look_ = {};
  if (habitats) if (auto i = habitats->find(map.habitat); i != habitats->end()) look_ = i->second;
  blastCount_ = 0;
  buildings.clear(); props.clear(); spawns.clear(); checkQueue_.clear();
  height_.assign(size_t(kTerrainN) * size_t(kTerrainN), 0);
  ground_.assign(size_t(kGroundN) * size_t(kGroundN), 0);
  const int c = int(kWorldSize / kChunkMetres);
  voxels.init(c, 8, c);
  nav.init(int(kWorldSize / kNavCell), int(kWorldSize / kNavCell));
  navWater.init(nav.width(), nav.height());
  water.init(int(kWorldSize / kWaterCell), kWaterLevel);
  if (map.biome == Biome::City) { generateTerrain(*this); if (habitat() && map.home) buildHome(*this); else generateCity(*this); }
  else generateWilds(*this);
  if (habitat()) dressHabitat(*this);
  for (auto& b : buildings) {
    b.support = measureSupport(voxels, b.lo, b.hi);
    b.voxels = 0;
    for (int n : b.support) b.voxels += n;
  }
  refreshNav({0, 0, 0}, {kWorldSize, 0, kWorldSize});
  water.fill();
  heightDirty_ = groundDirty_ = {};
}

float World::groundHeight(float x, float z) const {
  x = std::clamp(x / kTerrainStep, 0.f, float(kTerrainN) - 1.001f);
  z = std::clamp(z / kTerrainStep, 0.f, float(kTerrainN) - 1.001f);
  int ix = int(x), iz = int(z);
  float tx = x - float(ix), tz = z - float(iz);
  const float* p = &height_[size_t(ix) + size_t(kTerrainN) * size_t(iz)];
  return lerp(lerp(p[0], p[1], tx), lerp(p[kTerrainN], p[kTerrainN + 1], tx), tz);
}
float World::broadHeight(float x, float z) const {
  float sum = 0;
  for (int k = -2; k <= 2; k++) for (int i = -2; i <= 2; i++) sum += std::max(groundHeight(x + float(i) * 4, z + float(k) * 4), kWaterLevel);
  return sum / 25;
}
Vec3 World::groundNormal(float x, float z) const {
  return normalize(Vec3{groundHeight(x - .5f, z) - groundHeight(x + .5f, z), 1, groundHeight(x, z - .5f) - groundHeight(x, z + .5f)});
}
Ground World::groundType(float x, float z) const {
  int ix = std::clamp(int(x * 8), 0, kGroundN - 1), iz = std::clamp(int(z * 8), 0, kGroundN - 1);
  return Ground(ground_[size_t(ix) + size_t(kGroundN) * size_t(iz)]);
}
float World::floorHeight(float x, float y, float z, float stepUp) const { return std::max(groundHeight(x, z), voxels.topBelow(x, y + stepUp, z)); }

RayHit World::raycast(Vec3 from, Vec3 dir, float maxDist) const {
  dir = normalize(dir);
  RayHit v = voxels.raycast(from, dir, maxDist);
  const float end = v.hit ? v.dist : maxDist;
  float prev = 0;
  for (float t = 0; t <= end; t += .5f) {
    Vec3 p = from + dir * t;
    if (p.y < groundHeight(p.x, p.z)) {
      float a = prev, b = t;
      for (int i = 0; i < 6; i++) { float m = (a + b) * .5f; Vec3 q = from + dir * m; (q.y < groundHeight(q.x, q.z) ? b : a) = m; }
      return {true, from + dir * b, b, 0};
    }
    prev = t;
  }
  return v;
}
bool World::lineOfSight(Vec3 a, Vec3 b) const {
  float d = length(b - a);
  if (d < .3f) return true;
  return !raycast(a, b - a, d - .25f).hit;
}

void World::setHeight(int ix, int iz, float v) {
  if (ix < 0 || iz < 0 || ix >= kTerrainN || iz >= kTerrainN) return;
  h(ix, iz) = v;
  heightDirty_.add(ix, iz);
}

void World::paint(Vec3 c, float radius, Ground g, float ragged) {
  int x0 = int((c.x - radius) * 8), x1 = int((c.x + radius) * 8), z0 = int((c.z - radius) * 8), z1 = int((c.z + radius) * 8);
  for (int z = std::max(z0, 0); z <= std::min(z1, kGroundN - 1); z++)
    for (int x = std::max(x0, 0); x <= std::min(x1, kGroundN - 1); x++) {
      float dx = (float(x) + .5f) / 8 - c.x, dz = (float(z) + .5f) / 8 - c.z;
      float d = std::sqrt(dx * dx + dz * dz) / radius;
      if (d + ragged * (valueNoise(float(x) * .35f, float(z) * .35f, seed) * .7f + hash2f(x, z, seed) * .3f) > 1) continue;
      ground_[size_t(x) + size_t(kGroundN) * size_t(z)] = uint8_t(g);
      groundDirty_.add(x, z);
    }
}

void World::afterVoxelChange(const BlastResult& r) {
  if (r.lo.x > r.hi.x) return;
  refreshNav({float(r.lo.x) * kVoxel, 0, float(r.lo.z) * kVoxel}, {float(r.hi.x + 1) * kVoxel, 0, float(r.hi.z + 1) * kVoxel});
  for (size_t i = 0; i < buildings.size(); i++) {
    Building& b = buildings[i];
    if (b.checkQueued || b.lo.x > r.hi.x || b.hi.x < r.lo.x || b.lo.z > r.hi.z || b.hi.z < r.lo.z || b.lo.y > r.hi.y || b.hi.y < r.lo.y) continue;
    b.checkQueued = true;
    checkQueue_.push_back(int(i));
  }
}

BlastResult World::blast(Vec3 c, float radius, float force) {
  BlastResult r = voxels.blast(c, radius, force, hash32(seed + ++blastCount_));
  const float above = c.y - groundHeight(c.x, c.z);
  if (above < radius * .7f) {
    paint(c, radius * .9f, Ground::Scorch, .6f);
    const float depth = std::min(radius * .28f, 1.6f) * clamp01((force - 45) / 60) * (1 - std::max(0.f, above) / radius);
    if (depth > .08f) {
      const float cr = radius * .75f;
      for (int iz = int((c.z - cr * 1.4f) / kTerrainStep); iz <= int((c.z + cr * 1.4f) / kTerrainStep) + 1; iz++)
        for (int ix = int((c.x - cr * 1.4f) / kTerrainStep); ix <= int((c.x + cr * 1.4f) / kTerrainStep) + 1; ix++) {
          if (ix < 0 || iz < 0 || ix >= kTerrainN || iz >= kTerrainN) continue;
          float d = length(Vec2{float(ix) * kTerrainStep - c.x, float(iz) * kTerrainStep - c.z}) / cr;
          if (d >= 1.4f) continue;
          float delta = d < 1 ? -depth * (1 - d * d) : depth * .22f * (1 - (d - 1) / .4f) * (.5f + hash2f(ix, iz, seed));
          // Dry land stays above the water line, or a crater would turn into a pond nobody can climb out of.
          const float was = h(ix, iz), deepest = was > kWaterLevel ? kWaterLevel + .3f : kCityLevel - 7;
          setHeight(ix, iz, std::max(was + delta, deepest));
        }
      refreshNav(c - Vec3{cr * 1.5f, 0, cr * 1.5f}, c + Vec3{cr * 1.5f, 0, cr * 1.5f});
    }
  }
  afterVoxelChange(r);
  return r;
}

BlastResult World::gust(Vec3 c, float radius, float force) {
  BlastResult r = voxels.blast(c, radius, force, hash32(seed + ++blastCount_), false);
  afterVoxelChange(r);
  return r;
}
BlastResult World::carve(Vec3 feet, float radius, float height, float maxStrength) {
  BlastResult r = voxels.carve(feet, radius, height, maxStrength);
  afterVoxelChange(r);
  return r;
}

LoosePiece World::tearOut(IVec3 lo, IVec3 hi, bool round) {
  lo = {std::max(lo.x, 0), std::max(lo.y, 0), std::max(lo.z, 0)};
  hi = {std::min(hi.x, voxels.sizeX() - 1), std::min(hi.y, voxels.sizeY() - 1), std::min(hi.z, voxels.sizeZ() - 1)};
  LoosePiece p;
  if (lo.x > hi.x || lo.y > hi.y || lo.z > hi.z) return p;
  const Vec3 mid = Vec3{float(lo.x + hi.x), float(lo.y + hi.y), float(lo.z + hi.z)} * .5f;
  const Vec3 r{float(hi.x - lo.x) * .5f + .5f, float(hi.y - lo.y) * .5f + .5f, float(hi.z - lo.z) * .5f + .5f};
  auto inside = [&](int x, int y, int z) {
    if (!round) return true;
    const Vec3 d{(float(x) - mid.x) / r.x, (float(y) - mid.y) / r.y, (float(z) - mid.z) / r.z};
    return dot(d, d) < 1 - .25f * hash2f(x + y * 7, z + y * 3, seed);   // a ragged edge
  };
  BlastResult b;
  b.lo = hi; b.hi = lo;
  for (int y = lo.y; y <= hi.y; y++) for (int z = lo.z; z <= hi.z; z++) for (int x = lo.x; x <= hi.x; x++) {
    if (!voxels.get(x, y, z) || !inside(x, y, z)) continue;
    b.lo = {std::min(b.lo.x, x), std::min(b.lo.y, y), std::min(b.lo.z, z)};
    b.hi = {std::max(b.hi.x, x), std::max(b.hi.y, y), std::max(b.hi.z, z)};
    p.voxels++;
  }
  if (!p.voxels) return p;
  p.origin = b.lo;
  p.volume = Volume(b.hi.x - b.lo.x + 1, b.hi.y - b.lo.y + 1, b.hi.z - b.lo.z + 1);
  for (int y = b.lo.y; y <= b.hi.y; y++) for (int z = b.lo.z; z <= b.hi.z; z++) for (int x = b.lo.x; x <= b.hi.x; x++)
    if (const uint8_t m = voxels.get(x, y, z); m && inside(x, y, z)) { p.volume.set(x - b.lo.x, y - b.lo.y, z - b.lo.z, m); voxels.set(x, y, z, 0); }
  b.removed = p.voxels;
  afterVoxelChange(b);
  return p;
}

std::vector<LoosePiece> World::updateStructures() {
  if (checkQueue_.empty()) return {};
  Building& b = buildings[size_t(checkQueue_.front())];
  checkQueue_.erase(checkQueue_.begin());
  b.checkQueued = false;
  auto pieces = findLoose(voxels, b.lo, b.hi, b.support);
  for (auto& p : pieces) {
    Vec3 lo{float(p.origin.x) * kVoxel, 0, float(p.origin.z) * kVoxel};
    refreshNav(lo, lo + Vec3{float(p.volume.nx) * kVoxel, 0, float(p.volume.nz) * kVoxel});
  }
  return pieces;
}

void World::undercut(const Building& b) {
  const Vec3 lo = Vec3{float(b.lo.x), float(b.lo.y), float(b.lo.z)} * kVoxel, hi = Vec3{float(b.hi.x), 0, float(b.hi.z)} * kVoxel;
  const float ground = groundHeight((lo.x + hi.x) * .5f, hi.z + 1);
  for (float z = lo.z; z <= hi.z; z += 2) for (float x = lo.x; x < lo.x + (hi.x - lo.x) * .72f; x += 2)
    for (float y = ground + .5f; y < ground + 4; y += 1.5f) blast({x, y, z}, 1.8f, 300);
}

// Every block lands on the ground below where it ended up. Deep heaps are squashed.
void World::depositRubble(const LoosePiece& piece, const Mat4& placed) {
  const Volume& v = piece.volume;
  if (piece.voxels < 60) return;
  IVec3 lo{1 << 30, 0, 1 << 30}, hi{-1, 0, -1};
  for (int c = 0; c < 8; c++) {
    const Vec3 p = transform(placed, Vec3{c & 1 ? float(v.nx) : 0, c & 2 ? float(v.ny) : 0, c & 4 ? float(v.nz) : 0} * kVoxel) * (1 / kVoxel);
    lo = {std::min(lo.x, int(p.x) - 1), 0, std::min(lo.z, int(p.z) - 1)};
    hi = {std::max(hi.x, int(p.x) + 1), 0, std::max(hi.z, int(p.z) + 1)};
  }
  const int cells = int(kWorldSize / kVoxel);
  lo = {std::max(lo.x, 0), 0, std::max(lo.z, 0)};
  hi = {std::min(hi.x, cells - 1), 0, std::min(hi.z, cells - 1)};
  if (lo.x > hi.x || lo.z > hi.z) return;
  const int w = hi.x - lo.x + 1, d = hi.z - lo.z + 1;
  std::vector<uint16_t> amount(size_t(w) * size_t(d), 0);
  std::vector<uint8_t> kind(amount.size(), 0);
  for (int y = 0; y < v.ny; y++) for (int z = 0; z < v.nz; z++) for (int x = 0; x < v.nx; x++) {
    const uint8_t m = v.v[v.idx(x, y, z)];
    if (!m) continue;
    const Vec3 p = transform(placed, Vec3{float(x) + .5f, float(y) + .5f, float(z) + .5f} * kVoxel) * (1 / kVoxel);
    const int cx = int(p.x) - lo.x, cz = int(p.z) - lo.z;
    if (cx < 0 || cz < 0 || cx >= w || cz >= d) continue;
    const size_t i = size_t(cx) + size_t(w) * size_t(cz);
    amount[i]++; kind[i] = m;
  }
  IVec3 a{1 << 30, 0, 1 << 30}, b{-1, 0, -1};
  for (int z = 0; z < d; z++) for (int x = 0; x < w; x++) {
    const size_t i = size_t(x) + size_t(w) * size_t(z);
    if (!amount[i]) continue;
    const int wx = lo.x + x, wz = lo.z + z;
    const float pile = valueNoise(float(wx) * .22f, float(wz) * .22f, seed + 5) * 1.5f + hash2f(wx, wz, seed) * .5f;
    const int height = std::min(int(std::sqrt(float(amount[i])) * .55f * pile), 5);
    if (!height) continue;
    const int y0 = int(std::floor(groundHeight((float(wx) + .5f) * kVoxel, (float(wz) + .5f) * kVoxel) / kVoxel));
    const Pattern pat = material(kind[i]).pattern;
    const uint8_t rub = pat == Pattern::Brick || pat == Pattern::Tiles ? uint8_t(mat::RubbleBrick) : hash2f(wx, wz, 3) < .25f ? kind[i] : uint8_t(mat::Rubble);
    for (int k = 0; k < height; k++) {
      // Ends up under anything still standing rather than replacing it.
      if (voxels.get(wx, y0 + k, wz)) continue;
      voxels.set(wx, y0 + k, wz, hash2f(wx + k * 9, wz, 7) < .15f ? uint8_t(mat::Char) : rub);
    }
    a = {std::min(a.x, wx), 0, std::min(a.z, wz)};
    b = {std::max(b.x, wx), 0, std::max(b.z, wz)};
  }
  if (b.x >= 0) refreshNav({float(a.x) * kVoxel, 0, float(a.z) * kVoxel}, {float(b.x + 1) * kVoxel, 0, float(b.z + 1) * kVoxel});
}

void World::killProp(size_t i) {
  Prop& p = props[i];
  if (!p.alive) return;
  p.alive = false;
  float r = propDef(p.type).radius + 1;
  refreshNav(p.pos - Vec3{r, 0, r}, p.pos + Vec3{r, 0, r});
}

void World::addProp(Prop p) {
  p.pos.y = floorHeight(p.pos.x, p.pos.y, p.pos.z);
  p.alive = true;
  props.push_back(p);
  const float r = propDef(p.type).radius + 2;
  refreshNav(p.pos - Vec3{r, 0, r}, p.pos + Vec3{r, 0, r});
}

void World::refreshNav(Vec3 lo, Vec3 hi) {
  const int x0 = std::max(int(lo.x / kNavCell) - 1, 0), x1 = std::min(int(hi.x / kNavCell) + 1, nav.width() - 1);
  const int z0 = std::max(int(lo.z / kNavCell) - 1, 0), z1 = std::min(int(hi.z / kNavCell) + 1, nav.height() - 1);
  constexpr int kPer = int(kNavCell / kVoxel);
  for (int z = z0; z <= z1; z++)
    for (int x = x0; x <= x1; x++) {
      const float fx = (float(x) + .5f) * kNavCell, fz = (float(z) + .5f) * kNavCell;
      const float g = groundHeight(fx, fz);
      uint8_t cost = 1;
      if (x < 2 || z < 2 || x >= nav.width() - 2 || z >= nav.height() - 2 || (kWaterLevel - g < .7f && groundNormal(fx, fz).y < .72f)) cost = 0;
      else if (kWaterLevel - g > .7f) cost = 5;  // can be swum, but it is slow
      else {
        // Anything from knee to head height blocks. Lower rubble only slows people down.
        const int knee = int(std::ceil((g + .8f) / kVoxel)), head = int((g + 1.7f) / kVoxel), foot = int((g + .1f) / kVoxel);
        for (int dz = 0; dz < kPer && cost; dz++)
          for (int dx = 0; dx < kPer && cost; dx++) {
            for (int y = knee; y <= head; y++) if (voxels.get(x * kPer + dx, y, z * kPer + dz)) { cost = 0; break; }
            if (cost && voxels.get(x * kPer + dx, foot, z * kPer + dz)) cost = 2;
          }
      }
      nav.setCost({x, z}, cost);
      // Water lies on the ground and on whatever is built or piled there.
      static_assert(kNavCell == kWaterCell);
      int y = int(std::floor(g / kVoxel));
      const int top = y + int(4 / kVoxel), vx = x * kPer + kPer / 2, vz = z * kPer + kPer / 2;
      while (y < top && (voxels.get(vx, y + 1, vz) || voxels.get(vx, y, vz))) y++;
      const float bed = std::max(g, float(y) * kVoxel);
      water.setBed(x, z, bed);
      const bool rim = x < 6 || z < 6 || x >= nav.width() - 6 || z >= nav.height() - 6;
      navWater.setCost({x, z}, uint8_t(!rim && kWaterLevel - bed > 1.3f));
    }
  for (auto& p : props) {
    const PropDef& d = propDef(p.type);
    if (!p.alive || !d.blocks || p.pos.x < lo.x - 3 || p.pos.x > hi.x + 3 || p.pos.z < lo.z - 3 || p.pos.z > hi.z + 3) continue;
    const bool car = p.type <= PropType::Pickup;
    const Vec3 f = yawDir(p.yaw), s{f.z, 0, -f.x};
    const float hl = car ? 2.3f : d.radius, hw = car ? .95f : d.radius;
    for (int z = int((p.pos.z - 2.6f) / kNavCell); z <= int((p.pos.z + 2.6f) / kNavCell); z++)
      for (int x = int((p.pos.x - 2.6f) / kNavCell); x <= int((p.pos.x + 2.6f) / kNavCell); x++) {
        if (x < x0 || z < z0 || x > x1 || z > z1) continue;
        Vec3 o = nav.centre({x, z}) - p.pos;
        if (std::fabs(o.x * f.x + o.z * f.z) < hl && std::fabs(o.x * s.x + o.z * s.z) < hw) nav.setCost({x, z}, 0);
      }
  }
  nav.refresh({x0, z0}, {x1, z1});
  navWater.refresh({x0, z0}, {x1, z1});
}

}  // namespace neo
