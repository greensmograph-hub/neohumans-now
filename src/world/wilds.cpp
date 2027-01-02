// Open country: forest, desert, mountains and coast.
//
// Every map follows one plan, so that a battle works on any seed. A trail leads from the north side
// (or the city's last street) to a clearing where the enemy camps, past a deeper, wilder place
// called the lair. The trail is always gentle enough to walk and crosses water at a ford. Around
// it each biome is free to be as rough as it likes.
//
// The order is: height of the land, what the ground is made of, buildings and rock formations,
// then plants and loose stones where there is room left.
#include "core/jobs.h"
#include "world/dwellings.h"
#include "world/formations.h"
#include "world/terrain.h"

namespace neo {

class WildBuilder {
 public:
  explicit WildBuilder(World& world) : w(world), s(world.seed * 31 + uint32_t(world.map.biome) * 7001), rng(s * 7919ull + 5), b(world.map.biome), taken_(kCells * kCells, 0) {}

  void run() {
    plan();
    land();
    cover();
    if (w.map.cityEdge) { generateCityEdge(w); for (auto& p : w.props) take(p.pos.x, p.pos.z, 1.5f); }
    camp();
    switch (b) {
      case Biome::Forest: forest(); break;
      case Biome::Desert: desert(); break;
      case Biome::Mountains: mountains(); break;
      default: coast(); break;
    }
    w.spawns.push_back({"heroes", at(trailX(startZ_), startZ_), 0});
    for (float z = startZ_; z < campZ_; z += 8) w.spawns.push_back({"trail", at(trailX(z), z), 0});   // in order, for patrols
    w.spawns.push_back({"camp", at(campX_, campZ_), kPi});
    // Under water, except by the oasis, where it is the shore on the trail's side.
    const float shore = b == Biome::Desert ? (trailX(lairZ_) > lairX_ ? 1.f : -1.f) * (lakeR_ + 12) : 0;
    w.spawns.push_back({"lair", at(lairX_ + shore, lairZ_), kPi});
  }

 private:
  static constexpr int kCells = int(kWorldSize);   // one metre each, to keep things from standing in each other
  static constexpr float kShelf = 58;              // the city's edge stands on level ground down to here
  World& w;
  const uint32_t s;
  Rng rng;
  const Biome b;
  std::vector<uint8_t> taken_;
  float startZ_ = 36, campZ_ = 206, campX_ = 128, lairX_ = 60, lairZ_ = 150, lakeR_ = 24;
  float profile_[int(kWorldSize) + 1] = {};        // height of the trail, metre by metre

  Vec3 at(float x, float z) const { return {x, w.groundHeight(x, z), z}; }
  float trailX(float z) const {
    // Leaves the city straight, then wanders.
    const float free = smoothstep(kShelf - 14, 110, z);
    return kTrailX + free * ((fbm(z * .013f, 1.5f, 2, s + 1) - .5f) * 150 + std::sin(z * .07f) * 5);
  }
  // How far off the trail a spot is. Where the trail runs slantwise it is nearer than it looks along x.
  float offTrail(float x, float z) const {
    const float here = trailX(z), lean = (trailX(z + 1) - trailX(z - 1)) * .5f;
    return std::fabs(x - here) / std::sqrt(1 + lean * lean);
  }
  float riverZ(float x) const { return 138 + (fbm(x * .013f, 8.1f, 3, s + 2) - .5f) * 62; }
  float shoreZ(float x) const { return 172 + (fbm(x * .016f, 2.3f, 3, s + 3) - .5f) * 62; }
  // Distance below nought is inside the lake.
  float lake(float x, float z) const { return length(Vec2{x - lairX_, (z - lairZ_) * 1.2f}) - lakeR_ + 16 * (fbm((x + z) * .032f, (z - x) * .032f, 3, s + 4) - .5f); }

  void plan() {
    if (w.map.cityEdge) startZ_ = kEdgeStreetZ + 2;
    if (b == Biome::Coast) campZ_ = 140;
    campX_ = trailX(campZ_);
    // The lair is on whichever side of the trail has more room.
    const float mid = trailX(138), side = mid > 128 ? -1.f : 1.f;
    lairX_ = std::clamp(mid + side * 66, 38.f, kWorldSize - 38);
    lairZ_ = riverZ(lairX_);
    if (b == Biome::Desert) lairZ_ = 150;
    if (b == Biome::Coast) { lairX_ = std::clamp(campX_, 50.f, 206.f); lairZ_ = 224; }
  }

  // The land as it would be without the trail, the clearings and the city.
  float raw(float x, float z) const {
    const float roll = fbm(x * .018f, z * .018f, 4, s + 10) - .5f;
    const float fromTrail = std::fabs(x - trailX(z));
    switch (b) {
      case Biome::Forest: {
        const float hills = smoothstep(.45f, .8f, fbm(x * .011f, z * .011f, 3, s + 11));
        return wet(x, z, 10.5f + roll * 9 + hills * 15 * smoothstep(8, 46, fromTrail) * smoothstep(14, 50, std::fabs(z - riverZ(x))) * smoothstep(10, 50, lake(x, z)), 6, 1.9f);
      }
      case Biome::Mountains: {
        // Ridged noise makes the crests. Bands of it are pressed into ledges and cliffs.
        const float n = fbm(x * .0125f + 31, z * .0125f, 5, s + 12), ridge = 1 - std::fabs(n * 2 - 1);
        const float far = smoothstep(9, 62, fromTrail), high = far * (8 + 40 * ridge * ridge * ridge) + roll * 8 * far;
        const float step = 6.5f, k = high / step, ledge = (std::floor(k) + smoothstep(.55f, .95f, k - std::floor(k))) * step;
        return wet(x, z, 10.5f + roll * 3 + lerp(high, ledge, .6f * smoothstep(5, 12, high)), 4.5f, 2.6f);
      }
      case Biome::Desert: {
        // Dunes: long windward slope, short steep lee. Their lines wander and fade in and out.
        const float line = (x * .8f + z * .6f) * .042f + fbm(x * .012f, z * .012f, 3, s + 13) * 2.6f, f = line - std::floor(line);
        const float wave = f < .6f ? smoothstep(0, .6f, f) : 1 - smoothstep(.6f, 1, f);
        const float dunes = wave * 4.4f * smoothstep(.36f, .62f, fbm(x * .014f + 9, z * .014f, 2, s + 14));
        // Table mountains in two storeys.
        const float m = fbm(x * .0115f, z * .0115f + 60, 4, s + 15) * smoothstep(14, 44, fromTrail) * smoothstep(6, 26, lake(x, z));
        const float table = smoothstep(.535f, .56f, m) * 10 + smoothstep(.61f, .63f, m) * 9;
        float h = 9.6f + roll * 3 + lerp(dunes, 0, clamp01(table / 6)) + table;
        // A dry river bed, and the oasis it once fed.
        h -= 1.9f * smoothstep(9, 4, std::fabs(z - riverZ(x))) * (1 - clamp01(table / 10));
        return lerp(3.0f, h, smoothstep(-9, 9, lake(x, z)));
      }
      default: {
        const float d = shoreZ(x) - z;   // how far inland
        // Some of the shore is beach and some is cliff. Near the trail it is always beach.
        const float cliff = smoothstep(.47f, .56f, fbm((x + z) * .015f, (z - x) * .015f, 2, s + 16)) * smoothstep(20, 42, std::fabs(x - campX_));
        const float beach = lerp(kWaterLevel - .2f, 9.9f, smoothstep(0, 24, d)) + roll * 6 * smoothstep(8, 46, d);
        const float top = beach + cliff * 9 * smoothstep(-1, 3.5f, d + 3 * (fbm(x * .1f, z * .1f, 2, s + 17) - .5f)) * smoothstep(90, 30, d);
        const float sea = std::max(kWaterLevel - .2f + d * .24f, -6.5f);
        // Islands, well off the beach.
        const float isle = smoothstep(.56f, .72f, fbm(x * .03f, z * .03f, 2, s + 18)) * smoothstep(-22, -40, d) * smoothstep(20, 36, length(Vec2{x - lairX_, z - lairZ_}));
        return d > 0 ? top : lerp(sea, kWaterLevel + 3, isle);
      }
    }
  }
  // Cuts a river and a lake into land at height h.
  float wet(float x, float z, float h, float halfWidth, float bed) const {
    const float dr = std::fabs(z - riverZ(x)) - halfWidth - 3 * fbm(x * .05f, z * .05f, 2, s + 19), dl = lake(x, z);
    // High ground comes down to the water over a longer distance.
    const float bank = 7 + std::max(0.f, h - 12) * .9f;
    h = lerp(bed, h, smoothstep(-5, bank, dr));
    return lerp(-5.f, h, smoothstep(-18, bank, dl));
  }

  void land() {
    // The trail takes the height of the land it crosses, smoothed until it can be walked.
    std::vector<float> p(size_t(kWorldSize) + 1);
    for (size_t z = 0; z < p.size(); z++) p[z] = std::max(raw(trailX(float(z)), float(z)), kWaterLevel + .7f);
    if (w.map.cityEdge) for (size_t z = 0; z < size_t(kShelf); z++) p[z] = kCityLevel;
    for (int z = 0; z <= int(kWorldSize); z++) {
      float sum = 0;
      int n = 0;
      for (int k = std::max(z - 9, 0); k <= std::min(z + 9, int(kWorldSize)); k++) { sum += p[size_t(k)]; n++; }
      profile_[z] = sum / float(n);
    }
    // Where the trail meets the river it dips to a ford, knee deep.
    if (b == Biome::Forest || b == Biome::Mountains) for (int z = 0; z <= int(kWorldSize); z++) {
      const float d = std::fabs(float(z) - riverZ(trailX(float(z))));
      profile_[z] = lerp(kWaterLevel - .4f, profile_[z], smoothstep(6, 26, d));
    }
    const bool river = b == Biome::Forest || b == Biome::Mountains;
    parallelFor(kTerrainN, [&](int iz) {
      for (int ix = 0; ix < kTerrainN; ix++) {
        const float x = float(ix) * kTerrainStep, z = float(iz) * kTerrainStep;
        float h = raw(x, z);
        const float road = z < campZ_ ? offTrail(x, z) : 99;
        const float ford = river ? smoothstep(24, 10, std::fabs(z - riverZ(x))) : 0;   // wide enough to cut a corner on
        h = lerp(profile_[std::min(int(z + .5f), int(kWorldSize))], h, smoothstep(2.5f + ford * 9, 15 + ford * 9, road));
        // Level ground to fight and camp on.
        h = lerp(profile_[int(campZ_)], h, smoothstep(17, 34, length(Vec2{x - campX_, z - campZ_})));
        h = lerp(profile_[int(startZ_)], h, smoothstep(8, 20, length(Vec2{x - trailX(startZ_), z - startZ_})));
        if (w.map.cityEdge) h = lerp(kCityLevel, h, smoothstep(kShelf - 6, kShelf + 26, z + 8 * (fbm(x * .04f, 3, 2, s + 20) - .5f)));
        w.h(ix, iz) = std::min(h, 50.f);
      }
    });
  }

  // What the ground is made of, an eighth of a metre at a time. `n` is broad noise, `d` dither.
  Ground kind(float x, float z, float h, float up, float n, float d) const {
    const float above = h - kWaterLevel;
    switch (b) {
      case Biome::Forest:
        if (above < .45f + n * .6f) return above < -1.5f ? Ground::Dirt : Ground::Sand;
        if (up < .78f) return Ground::Rock;
        return n + d > .58f ? Ground::Needles : n + d < .34f ? Ground::Grass : Ground::Lush;
      case Biome::Mountains: {
        if (above < .5f) return Ground::Scree;
        const float line = 21 + (n - .5f) * 14;
        if (up < .74f) return Ground::Rock;
        if (h + d * 20 > line) return Ground::Snow;
        if (up < .86f || h > line - 5) return Ground::Scree;
        return n + d > .55f ? Ground::Needles : n + d < .36f ? Ground::DryGrass : Ground::Grass;
      }
      case Biome::Desert:
        if (up < .74f && h > 15) return Ground::RedRock;
        if (lake(x, z) < 8 + n * 9) return above < .3f ? Ground::Sand : Ground::Lush;
        if (std::fabs(z - riverZ(x)) < 4 + n * 3) return Ground::Dirt;
        return h > 17.5f ? (n + d > .5f ? Ground::RedRock : Ground::Dune) : Ground::Dune;
      default:
        if (up < .76f) return Ground::Rock;
        if (above < 1.3f + n * 1.8f) return Ground::Sand;
        return n + d > .58f ? Ground::DryGrass : n + d < .36f ? Ground::Grass : Ground::Lush;
    }
  }
  void cover() {
    parallelFor(kGroundN / 8, [&](int row) {   // a metre of map to each job
      for (int gz = row * 8; gz < row * 8 + 8; gz++)
        for (int gx = 0; gx < kGroundN; gx++) {
          const float x = (float(gx) + .5f) / 8, z = (float(gz) + .5f) / 8;
          const float n = fbm(x * .09f, z * .09f, 3, s + 30), d = (hash2f(gx, gz, s) - .5f) * .07f;
          Ground g = kind(x, z, w.groundHeight(x, z), w.groundNormal(x, z).y, n, d);
          if (w.map.cityEdge && z < kShelf + (n - .5f) * 24) g = n > .6f ? Ground::DryGrass : Ground::Grass;
          // The trail itself, worn and ragged, and trampled earth in the camp.
          const float worn = (n - .5f) * 3 + d * 10;
          const bool path = (!w.map.cityEdge || z > kEdgeStreetZ) && z < campZ_ && offTrail(x, z) < 1.5f + worn, yard = length(Vec2{x - campX_, z - campZ_}) < 12 + worn * 3;
          if ((path || yard) && w.groundHeight(x, z) > kWaterLevel - .1f) g = b == Biome::Mountains ? Ground::Scree : Ground::Dirt;
          w.ground_[size_t(gx) + size_t(kGroundN) * size_t(gz)] = uint8_t(g);
        }
    });
  }

  // ---- placing things ----
  bool free(float x, float z, float r) const {
    if (x < 3 + r || z < 3 + r || x > kWorldSize - 3 - r || z > kWorldSize - 3 - r) return false;
    for (int cz = int(z - r); cz <= int(z + r); cz++) for (int cx = int(x - r); cx <= int(x + r); cx++) if (taken_[size_t(cx + cz * kCells)]) return false;
    return true;
  }
  void take(float x, float z, float r) {
    for (int cz = std::max(int(z - r), 0); cz <= std::min(int(z + r), kCells - 1); cz++) for (int cx = std::max(int(x - r), 0); cx <= std::min(int(x + r), kCells - 1); cx++) taken_[size_t(cx + cz * kCells)] = 1;
  }
  // Keeps the trail, the camp and the starting place open.
  bool open(float x, float z, float margin) const {
    return (z < campZ_ + 2 && offTrail(x, z) < 2.6f + margin) || length(Vec2{x - campX_, z - campZ_}) < 15 + margin || length(Vec2{x - trailX(startZ_), z - startZ_}) < 8 + margin || (w.map.cityEdge && z < kShelf - 2 + margin);
  }
  void prop(PropType t, float x, float z, float scale = 1, Color tint = {}, float yaw = -1) {
    Prop p;
    p.type = t;
    p.pos = at(x, z);
    p.yaw = yaw < 0 ? rng.range(0.f, kTau) : yaw;
    p.scale = scale;
    p.hp = propDef(t).hp;
    p.tint = tint;
    w.props.push_back(p);
  }
  Color stone() { return mix(b == Biome::Desert ? rgb(0xb8683f) : rgb(0x85827a), b == Biome::Desert ? rgb(0xd39a63) : rgb(0xa39f95), rng.unit()); }
  void stones(float x, float z) {
    if (rng.chance(.22f) && free(x, z, 2.6f) && !open(x, z, 2)) { const float k = rng.range(.7f, 1.15f); prop(PropType::Boulder, x, z, k, stone()); take(x, z, 2.2f); }
    else { const float k = rng.range(.6f, 1.2f); prop(PropType::Rock, x, z, k, stone()); take(x, z, 1); }
  }

  // Walks the map on a shaken grid and asks `grow` what should stand at each spot, if anything.
  template <class F> void scatter(float spacing, F grow) {
    for (float gz = 5; gz < kWorldSize - 5; gz += spacing)
      for (float gx = 5; gx < kWorldSize - 5; gx += spacing) {
        const float jx = rng.range(-.45f, .45f), jz = rng.range(-.45f, .45f), x = gx + jx * spacing, z = gz + jz * spacing;
        if (open(x, z, 0) || !free(x, z, .4f)) continue;
        grow(x, z, w.groundHeight(x, z) - kWaterLevel, w.groundNormal(x, z).y);
      }
  }

  // Sets a building or rock down with its foot in the ground. Gives up if the ground is too uneven.
  bool place(const char* kind, const Volume& v, float x, float z, float maxDrop) {
    const float hx = float(v.nx) * kVoxel * .5f, hz = float(v.nz) * kVoxel * .5f;
    if (x - hx < 4 || z - hz < 4 || x + hx > kWorldSize - 4 || z + hz > kWorldSize - 4) return false;
    float lo = 1e9f, hi = -1e9f;
    for (float dz = -hz; dz <= hz; dz += 1) for (float dx = -hx; dx <= hx; dx += 1) { const float h = w.groundHeight(x + dx, z + dz); lo = std::min(lo, h); hi = std::max(hi, h); if (!free(x + dx, z + dz, 0)) return false; }
    if (hi - lo > maxDrop) return false;
    const IVec3 a{int((x - hx) / kVoxel), std::max(0, int(lo / kVoxel) - kSunk + 1), int((z - hz) / kVoxel)};
    if (a.y + v.ny >= w.voxels.sizeY()) return false;
    w.voxels.stamp(v, a);
    Building r;
    r.kind = kind;
    r.lo = a;
    r.hi = {a.x + v.nx - 1, a.y + v.ny - 1, a.z + v.nz - 1};
    w.buildings.push_back(std::move(r));
    take(x, z, std::max(hx, hz) + .5f);
    return true;
  }
  // Tries random spots until `count` of them stand. ok(x, z, above water) narrows down where.
  template <class M, class O> void rocks(const char* kind, int count, float maxDrop, M make, O ok) {
    for (int i = 0; i < count * 60 && count > 0; i++) {
      const float x = rng.range(12.f, kWorldSize - 12), z = rng.range(12.f, kWorldSize - 12);
      if (open(x, z, 7) || !ok(x, z, w.groundHeight(x, z) - kWaterLevel)) continue;
      if (place(kind, rotateQuarter(make(), rng.range(0, 3)), x, z, maxDrop)) count--;
    }
  }

  void camp() {
    const float x = campX_, z = campZ_;
    for (float t = z - 20; t < z; t += .25f) take(trailX(t), t, 1.2f);   // the way in stays clear
    if (const Habitat* h = w.habitat(); h && w.map.home) { settle(*h); return; }
    if (!place("watchtower", makeWatchtower(rng), x + 8, z - 8, 3)) place("watchtower", makeWatchtower(rng), x - 8, z - 8, 3);
    place("watchtower", makeWatchtower(rng), x - 9, z + 7, 3);
    place("cabin", makeCabin(rng), x, z + 10.5f, 3);
    place("tent", rotateQuarter(makeTent(rng), 3), x + 10.5f, z + 2, 3);
    place("tent", rotateQuarter(makeTent(rng), 1), x - 11, z - 2, 3);
    for (int i = 0; i < 9; i++) {
      const float a = rng.range(0.f, kTau), d = rng.range(6.f, 13.f), px = x + std::sin(a) * d, pz = z + std::cos(a) * d;
      if (free(px, pz, .6f)) { prop(PropType::Barrel, px, pz, 1, rng.chance(.6f) ? rgb(0xb03a26) : rgb(0x2f5f8f)); take(px, pz, .5f); }
    }
    for (const Vec2 o : {Vec2{-13, 3}, Vec2{12, 8}}) if (free(x + o.x, z + o.y, 2)) { prop(o.x < 0 ? PropType::Van : PropType::Pickup, x + o.x, z + o.y, 1, rgb(0x4a5140), rng.range(.3f, 1.2f)); take(x + o.x, z + o.y, 2); }
  }

  // The same place when another people lives there: their buildings round the clearing, and more of them about the country.
  void settle(const Habitat& h) {
    auto one = [&](const std::vector<std::string>& l) -> const std::string& { return l[size_t(rng.range(0, int(l.size()) - 1))]; };
    int near = 0;
    for (int i = 0; i < 40 && near < 5; i++) {
      const std::string& kind = near ? one(h.homes) : one(h.great);
      const float a = rng.range(-2.4f, 2.4f), d = rng.range(15.f, 25.f), x = campX_ + std::sin(a) * d, z = campZ_ + std::cos(a) * d;
      near += place(kind.c_str(), makeDwelling(kind, rng, kSunk), x, z, 4);
    }
    for (int i = 0; i < 7; i++) { const std::string kind = one(i % 3 ? h.homes : h.great); rocks(kind.c_str(), 1, 3, [&] { return makeDwelling(kind, rng, kSunk); }, [](float, float, float a) { return a > .8f; }); }
  }

  void forest() {
    rocks("crag", 9, 2.5f, [&] { const float r = rng.range(2.5f, 5.f), h = rng.range(2.5f, 6.f); return makeCrag(rng, RockKind::Granite, r, h, mat::Moss); }, [](float, float, float a) { return a > 1; });
    rocks("arch", 1, 2.5f, [&] { return makeArch(rng, RockKind::Granite, 7, 8, mat::Moss); }, [](float, float, float a) { return a > 1; });
    rocks("cabin", 1, 1.4f, [&] { return makeCabin(rng); }, [&](float x, float z, float a) { return a > .8f && lake(x, z) < 26; });
    scatter(4.f, [&](float x, float z, float a, float up) {
      const float dense = fbm(x * .028f, z * .028f, 3, s + 40), gold = fbm(x * .02f, z * .02f, 2, s + 41), r = rng.unit();
      if (a > -.7f && a < .35f) { if (r < .5f) prop(PropType::Reeds, x, z, rng.range(.8f, 1.3f)); return; }
      if (a < .6f || up < .8f) { if (a > .6f && r < .12f) stones(x, z); return; }
      if (dense < .40f) { if (r < .10f) prop(PropType::Bush, x, z, rng.range(.7f, 1.3f)); else if (r < .13f) stones(x, z); return; }   // glades
      if (r > .55f + dense * .5f) return;
      const float k = rng.range(.75f, 1.35f), t = rng.unit();
      if (t < .035f) { prop(PropType::Log, x, z, k); take(x, z, 1.8f); return; }
      if (t < .07f) { stones(x, z); return; }
      if (t < .17f) { prop(PropType::Bush, x, z, k); return; }
      prop(gold > .6f ? (t < .75f ? PropType::Birch : PropType::Pine) : t < .68f ? PropType::Pine : PropType::Tree, x, z, k);
      take(x, z, .5f);
    });
  }

  void desert() {
    auto dry = [&](float x, float z, float a) { return a > 1.2f && lake(x, z) > 14; };
    rocks("arch", 4, 3, [&] { const float w2 = rng.range(7.f, 12.f), h = rng.range(8.f, 13.f); return makeArch(rng, RockKind::Red, w2, h, 0); }, dry);
    rocks("pillar", 24, 2.5f, [&] { const float r = rng.range(1.5f, 3.4f), h = rng.range(6.f, 15.f); return makePillar(rng, RockKind::Red, r, h, 0); }, dry);
    rocks("crag", 11, 2.5f, [&] { const float r = rng.range(3.f, 6.f), h = rng.range(3.f, 7.f); return makeCrag(rng, RockKind::Red, r, h, 0); }, dry);
    scatter(4.5f, [&](float x, float z, float a, float up) {
      const float r = rng.unit(), l = lake(x, z);
      if (a > -.7f && a < .3f) { if (r < .55f) prop(PropType::Reeds, x, z, rng.range(.8f, 1.3f)); return; }
      if (a < .3f || up < .8f) return;
      if (l < 16) {
        if (r < .42f) { prop(PropType::Palm, x, z, rng.range(.75f, 1.2f)); take(x, z, .5f); }
        else if (r < .66f) prop(PropType::Bush, x, z, rng.range(.7f, 1.3f));
        return;
      }
      const float patch = fbm(x * .03f, z * .03f, 2, s + 42), wadi = std::fabs(z - riverZ(x));
      if (wadi < 9 && r < .16f) { if (r < .05f) stones(x, z); else if (r < .08f) prop(PropType::DeadTree, x, z, rng.range(.7f, 1.1f)); else prop(PropType::Scrub, x, z, rng.range(.8f, 1.5f)); return; }
      if (patch > .5f) { if (r < .09f) { prop(PropType::Cactus, x, z, rng.range(.7f, 1.35f)); take(x, z, .5f); } else if (r < .24f) prop(PropType::Scrub, x, z, rng.range(.7f, 1.5f)); else if (r < .27f) stones(x, z); }
      else if (r < .03f) prop(PropType::Scrub, x, z, rng.range(.7f, 1.3f));
      else if (r < .04f) stones(x, z);
    });
  }

  void mountains() {
    rocks("crag", 18, 5, [&] { const float r = rng.range(2.5f, 6.f), h = rng.range(4.f, 9.f); return makeCrag(rng, RockKind::Granite, r, h, mat::SnowCap); }, [](float, float, float a) { return a > 6 && a < 34; });
    rocks("pillar", 6, 4, [&] { const float r = rng.range(1.8f, 3.f), h = rng.range(7.f, 13.f); return makePillar(rng, RockKind::Granite, r, h, mat::SnowCap); }, [](float, float, float a) { return a > 2 && a < 34; });
    rocks("arch", 2, 4, [&] { const float w2 = rng.range(7.f, 10.f), h = rng.range(8.f, 11.f); return makeArch(rng, RockKind::Granite, w2, h, mat::SnowCap); }, [](float, float, float a) { return a > 2 && a < 30; });
    scatter(3.8f, [&](float x, float z, float a, float up) {
      const float r = rng.unit(), dense = fbm(x * .03f, z * .03f, 3, s + 43), h = a + kWaterLevel;
      if (a < .6f) { if (a > -.5f && r < .12f) stones(x, z); return; }
      if (up < .8f) { if (r < .05f && up > .7f) stones(x, z); return; }
      if (r < .03f) { stones(x, z); return; }
      const float line = 30 + (dense - .5f) * 20;     // no trees above this
      if (h > line || dense < .42f || r > .35f + dense * .6f) return;
      const float k = rng.range(.7f, 1.3f) * (1 - .3f * smoothstep(line - 8, line, h));
      if (r < .05f) { prop(PropType::DeadTree, x, z, k); take(x, z, .5f); return; }
      prop(h > 17 + (dense - .5f) * 12 ? PropType::SnowPine : PropType::Pine, x, z, k);
      take(x, z, .5f);
    });
  }

  void coast() {
    auto offshore = [&](float x, float z, float a) { const float d = shoreZ(x) - z; return a < 1 && a > -9 && d < -5 && d > -46 && length(Vec2{x - lairX_, z - lairZ_}) > 20; };
    rocks("stack", 9, 6, [&] { const float r = rng.range(2.2f, 4.5f), h = rng.range(11.f, 20.f); return makePillar(rng, RockKind::Granite, r, h, mat::Moss); }, offshore);
    rocks("arch", 2, 6, [&] { const float w2 = rng.range(8.f, 12.f), h = rng.range(13.f, 17.f); return makeArch(rng, RockKind::Granite, w2, h, mat::Moss); }, offshore);
    rocks("crag", 9, 3, [&] { const float r = rng.range(2.5f, 5.f), h = rng.range(2.5f, 5.f); return makeCrag(rng, RockKind::Granite, r, h, mat::Moss); }, [](float, float, float a) { return a > -1 && a < 10; });
    rocks("cabin", 2, 1.5f, [&] { return makeCabin(rng); }, [&](float x, float z, float a) { const float d = shoreZ(x) - z; return a > 1.2f && d > 14 && d < 50; });
    scatter(4.f, [&](float x, float z, float a, float up) {
      const float r = rng.unit(), dense = fbm(x * .03f, z * .03f, 3, s + 44);
      if (a < .35f) { if (a > -1.5f && r < .05f) stones(x, z); return; }
      if (up < .8f) return;
      if (a < 2.6f) {
        if (dense > .47f && r < .13f) { prop(PropType::Palm, x, z, rng.range(.8f, 1.2f)); take(x, z, .5f); }
        else if (r > .975f) stones(x, z);
        else if (r > .95f) { prop(PropType::Log, x, z, rng.range(.6f, 1.f)); take(x, z, 1.5f); }   // driftwood
        else if (r > .9f) prop(PropType::Scrub, x, z, rng.range(.7f, 1.3f));
        return;
      }
      if (r < .05f) { prop(r < .035f ? PropType::Bush : PropType::Scrub, x, z, rng.range(.7f, 1.4f)); return; }
      if (r < .065f) { stones(x, z); return; }
      if (dense < .46f || r > dense * .95f) return;
      prop(r < .18f ? PropType::Palm : r < .28f ? PropType::Bush : r < .42f ? PropType::Tree : PropType::Pine, x, z, rng.range(.75f, 1.25f));
      take(x, z, .5f);
    });
  }
};

void generateWilds(World& w) { WildBuilder(w).run(); }

}  // namespace neo
