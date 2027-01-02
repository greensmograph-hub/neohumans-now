#include "world/habitat.h"
#include <algorithm>
#include "world/dwellings.h"
#include "world/terrain.h"

namespace neo {
namespace {

const char* const kGroundNames[] = {"grass", "dry grass", "dirt", "sand", "rock", "asphalt", "sidewalk", "line white", "line yellow", "plaza", "concrete", "scorch",
  "lush", "needles", "snow", "dune", "red rock", "scree",
  "jungle floor", "root path", "creep", "ichor", "deck", "conduit", "seabed", "shell path", "ash grass", "cobble"};
static_assert(std::size(kGroundNames) == size_t(Ground::Count));

bool groundNamed(const std::string& s, Ground& out) { for (size_t i = 0; i < std::size(kGroundNames); i++) if (s == kGroundNames[i]) { out = Ground(i); return true; } return false; }
bool propNamed(const std::string& s, PropType& out) { for (int i = 0; i < int(PropType::Count); i++) if (s == propDef(PropType(i)).name) { out = PropType(i); return true; } return false; }
// "giant fern 4": the thing, and its weight, which is 1 if it is not given.
std::pair<std::string, float> weighed(const std::string& s) {
  const size_t at = s.rfind(' ');
  if (at == std::string::npos || at + 1 >= s.size() || !(s[at + 1] == '.' || (s[at + 1] >= '0' && s[at + 1] <= '9'))) return {s, 1.f};
  return {trim(s.substr(0, at)), float(std::atof(s.c_str() + at + 1))};
}
bool paved(Ground g) { return (g >= Ground::Asphalt && g <= Ground::Concrete); }
PropType pick(const Habitat::Mix<PropType>& from, float roll) {
  float all = 0;
  for (auto& x : from) all += x.second;
  roll *= all;
  for (auto& x : from) if ((roll -= x.second) < 0) return x.first;
  return from.empty() ? PropType::Count : from.back().first;
}
}  // namespace

bool readHabitat(const DataBlock& b, Habitats& out, std::vector<std::string>& errors) {
  if (b.type != "habitat") return false;
  auto wrong = [&](const std::string& what) { errors.push_back(b.where + ": " + what); };
  Habitat h;
  h.id = b.id; h.name = b.str("name", b.id); h.people = b.str("people"); h.title = b.str("title"); h.text = b.str("text");
  h.sun = b.vec3("sun", {1.02f, .92f, .76f}); h.sky = b.vec3("sky", {.37f, .43f, .54f}); h.bounce = b.vec3("bounce", {.25f, .23f, .21f}); h.water = b.vec3("water", {1, 1, 1});
  auto ground = [&](const char* key, Ground& g) { if (!groundNamed(b.str(key), g)) wrong("unknown ground '" + b.str(key) + "' for " + key); };
  ground("floor", h.floor); ground("patch", h.patch); ground("creep", h.creep); ground("path", h.path);
  h.spread = b.num("spread", h.spread); h.wander = b.num("wander", h.wander); h.width = b.num("width", h.width);
  h.pools = b.num("pools", h.pools); h.growth = b.num("growth", h.growth); h.orderly = b.flag("orderly");
  if (const std::string c = b.str("coat"); !c.empty()) {
    const auto [name, share] = weighed(c);
    for (int i = 1; i < mat::Count; i++) if (name == material(uint8_t(i)).name) h.coat = uint8_t(i);
    h.coated = share;
    if (!h.coat) wrong("unknown material '" + name + "'");
  }
  auto mix = [&](const std::string& text, const char* key) {
    Habitat::Mix<PropType> m;
    DataBlock one; one.values.push_back({"x", text});
    for (auto& s : one.list("x")) {
      const auto [name, weight] = weighed(s);
      PropType t = PropType::Count;
      if (name != "none" && !propNamed(name, t)) wrong("unknown thing '" + name + "' in " + key);
      m.push_back({t, weight});
    }
    return m;
  };
  for (auto& [key, value] : b.values) {
    if (key == "turn" || key == "swap") {   // "turn = grass: jungle floor", "swap = tree: jungle tree 3, giant fern"
      const size_t at = value.find(':');
      const std::string from = trim(value.substr(0, at)), to = at == std::string::npos ? "" : trim(value.substr(at + 1));
      if (key == "turn") { Ground a{}, c{}; if (groundNamed(from, a) && groundNamed(to, c)) h.ground.push_back({a, c}); else wrong("cannot read turn = " + value); }
      else { PropType t{}; if (propNamed(from, t) && !to.empty()) h.swap[t] = mix(to, "swap"); else wrong("cannot read swap = " + value); }
    } else if (key == "grow") h.grow = mix(value, "grow");
  }
  if (!propNamed(b.str("lamp"), h.lamp)) wrong("unknown lamp '" + b.str("lamp") + "'");
  h.great = b.list("great"); h.homes = b.list("homes");
  for (auto* l : {&h.great, &h.homes}) { if (l->empty()) wrong("needs great and homes, the buildings"); for (auto& s : *l) if (!isDwelling(s)) wrong("unknown building '" + s + "'"); }
  if (h.grow.empty()) wrong("needs grow");
  out[h.id] = h;
  return true;
}
Habitats loadHabitats(const std::string& file, std::vector<std::string>& errors) {
  Habitats out;
  for (auto& b : loadData(file, errors)) if (!readHabitat(b, out, errors)) errors.push_back(b.where + ": unknown block type '" + b.type + "'");
  return out;
}

class HabitatBuilder {
 public:
  explicit HabitatBuilder(World& world) : w(world), h(*world.habitat()), s(world.seed * 53u + 17u), rng(s * 7919ull + 3), taken_(size_t(kCells * kCells), 0) {}

  // Ways run where a city's streets would, so that battles and orders work the same, but they wander. Between
  // them lie twelve blocks: a great building with homes about it, or a pond or a grove.
  void home() {
    w.buildings.clear(); w.props.clear(); w.spawns.clear();
    bool pond[3][4] = {};
    for (int bz = 0; bz < 3; bz++) for (int bx = 0; bx < 4; bx++) pond[bz][bx] = rng.chance(h.pools);
    floors();
    for (float c : Layout::streetZ) way(true, c);
    for (float c : Layout::streetX) way(false, c);
    for (float x : Layout::streetX) for (float z : Layout::streetZ) patch(x, z, h.width * .5f + 3.5f, h.path);
    int great = rng.range(0, int(h.great.size()) - 1);
    for (int bz = 0; bz < 3; bz++) for (int bx = 0; bx < 4; bx++) {
      const float in = h.width * .5f + h.wander + 1.5f;
      const Lot b{Layout::streetX[bx] + in, Layout::streetZ[bz] + in, Layout::streetX[bx + 1] - in, Layout::streetZ[bz + 1] - in};
      if (pond[bz][bx]) { dig(b); raise(pickOne(h.homes), b, 30); continue; }
      raise(h.great[size_t(great++) % h.great.size()], b, 80);
      for (int i = 0; i < 5; i++) raise(pickOne(h.homes), b, 50);
    }
    lamps();
    generateCountry(w);   // the far side of the river; dressHabitat() changes what grows there
    for (auto& p : w.props) take(p.pos.x, p.pos.z, 1);
    grow(0, Layout::cityZ1 + 1, 3.4f, h.growth);
    const float sx = Layout::streetX[1], sz = Layout::streetZ[2];
    w.spawns.push_back({"heroes", {sx, kCityLevel, 138}, kPi});
    for (float z = 138; z > sz; z -= 8) w.spawns.push_back({"trail", {sx, kCityLevel, z}, kPi});
    for (float x = sx; x < Layout::streetX[3]; x += 8) w.spawns.push_back({"trail", {x, kCityLevel, sz}, 0});
    w.spawns.push_back({"camp", {Layout::streetX[3], kCityLevel, sz}, 0});
    w.spawns.push_back({"enemy_base", {Layout::streetX[3], kCityLevel, sz}, 0});
    w.spawns.push_back({"lair", {158, w.groundHeight(158, riverCentre(158, w.seed)), riverCentre(158, w.seed)}, kPi});
  }

  void dress() {
    const bool city = w.map.biome == Biome::City, ours = w.map.home;
    Ground to[size_t(Ground::Count)];
    for (size_t i = 0; i < size_t(Ground::Count); i++) to[i] = Ground(i);
    for (auto& [a, b] : h.ground) to[size_t(a)] = b;
    // Patches of creep, thick in the middle and frayed at the edge. Where streets are still in use it keeps off the crossings.
    const float least = quantile(1 - h.spread);
    for (int gz = 0; gz < kGroundN; gz++) for (int gx = 0; gx < kGroundN; gx++) {
      uint8_t& g = w.ground_[size_t(gx) + size_t(kGroundN) * size_t(gz)];
      if (paved(Ground(g)) && city && !ours) {
        const float x = float(gx) / 8, z = float(gz) / 8;
        if (spot(x, z) + (hash2f(gx, gz, s) - .5f) * .05f > least) g = uint8_t(h.creep);
      } else g = uint8_t(to[g]);
    }
    std::vector<Prop> kept;
    for (auto& p : w.props) {
      const auto i = h.swap.find(p.type);
      if (i != h.swap.end() && p.alive) {
        const PropType t = pick(i->second, rng.unit());
        if (t == PropType::Count) continue;
        if (t != p.type) {
          // A bigger thing than the one before needs room, or it would stand in a wall.
          if (propDef(t).blocks && !roomFor(p.pos, propDef(t).radius)) continue;
          p.type = t; p.hp = propDef(t).hp; p.tint = {};
          p.scale = std::clamp(p.scale, .75f, 1.25f);
        }
      }
      kept.push_back(p);
    }
    w.props = std::move(kept);
    if (city && !ours) {
      coat();
      for (auto& p : w.props) take(p.pos.x, p.pos.z, 1.2f);
      for (auto& b : w.buildings) for (int z = b.lo.z; z <= b.hi.z; z += 4) for (int x = b.lo.x; x <= b.hi.x; x += 4) take(float(x) * kVoxel, float(z) * kVoxel, 0);   // not indoors
      for (float x : Layout::streetX) for (int z = 0; z < 220; z++) take(x, float(z), 3.6f);
      for (float z : Layout::streetZ) for (int x = 0; x < kCells; x++) take(float(x), z, 3.6f);
      grow(0, Layout::cityZ1, 4.2f, h.growth * .55f);
    } else if (!city) {
      for (auto& p : w.props) take(p.pos.x, p.pos.z, 1.2f);
      for (auto& p : w.spawns) take(p.pos.x, p.pos.z, p.tag == "camp" ? 15 : 7);
      grow(w.map.cityEdge ? 60 : 4, kWorldSize - 4, 6.5f, h.growth * .5f);
    }
  }

 private:
  struct Lot { float x0, z0, x1, z1; };
  static constexpr int kCells = int(kWorldSize);
  World& w;
  const Habitat& h;
  const uint32_t s;
  Rng rng;
  std::vector<uint8_t> taken_;

  const std::string& pickOne(const std::vector<std::string>& l) { return l[size_t(rng.range(0, int(l.size()) - 1))]; }
  float spot(float x, float z) const { return fbm(x * .045f, z * .045f, 3, s + 40); }
  // Noise is not evenly spread, so ask it where the given share of it lies.
  float quantile(float share) const {
    std::vector<float> v;
    for (int z = 4; z < 256; z += 8) for (int x = 4; x < 256; x += 8) v.push_back(spot(float(x), float(z)));
    std::sort(v.begin(), v.end());
    return v[std::min(v.size() - 1, size_t(share * float(v.size())))];
  }
  void set(float x, float z, Ground g) { const int gx = int(x * 8), gz = int(z * 8); if (gx >= 0 && gz >= 0 && gx < kGroundN && gz < kGroundN) w.ground_[size_t(gx) + size_t(kGroundN) * size_t(gz)] = uint8_t(g); }
  void take(float x, float z, float r) { for (int cz = std::max(int(z - r), 0); cz <= std::min(int(z + r), kCells - 1); cz++) for (int cx = std::max(int(x - r), 0); cx <= std::min(int(x + r), kCells - 1); cx++) taken_[size_t(cx + cz * kCells)] = 1; }
  bool free(float x, float z, float r) const {
    if (x < 3 + r || z < 3 + r || x > kWorldSize - 3 - r || z > kWorldSize - 3 - r) return false;
    for (int cz = int(z - r); cz <= int(z + r); cz++) for (int cx = int(x - r); cx <= int(x + r); cx++) if (taken_[size_t(cx + cz * kCells)]) return false;
    return true;
  }
  bool roomFor(Vec3 p, float r) const { for (float dz = -r; dz <= r + .01f; dz += .4f) for (float dx = -r; dx <= r + .01f; dx += .4f) for (float y : {.4f, 1.4f, 2.4f}) if (w.voxels.solid(p + Vec3{dx, y, dz})) return false; return true; }

  // ---- home ----
  float stray(float along, float c) const {   // straight again at every crossing
    return h.wander * 2.2f * (fbm(along * .045f, c * .37f, 2, s + 9) - .5f) * 2;
  }
  float calm(float at, const float* lines, int n) const { float d = 99; for (int i = 0; i < n; i++) d = std::min(d, std::fabs(at - lines[i])); return smoothstep(3, 16, d); }
  Vec2 wayAt(bool alongX, float c, float t) const {
    const float off = std::clamp(stray(t, c), -h.wander, h.wander) * (alongX ? calm(t, Layout::streetX, 5) : calm(t, Layout::streetZ, 4));
    return alongX ? Vec2{t, c + off} : Vec2{c + off, t};
  }
  void patch(float x, float z, float r, Ground g) {
    for (float dz = -r; dz <= r; dz += .125f) for (float dx = -r; dx <= r; dx += .125f) {
      const float rag = h.orderly ? 0 : (valueNoise((x + dx) * .9f, (z + dz) * .9f, s + 5) - .5f) * 1.6f + (hash2f(int((x + dx) * 8), int((z + dz) * 8), s) - .5f) * .5f;
      const float d = h.orderly ? std::max(std::fabs(dx), std::fabs(dz)) : length(Vec2{dx, dz});
      if (d + rag < r) set(x + dx, z + dz, g);
    }
    take(x, z, r);
  }
  void way(bool alongX, float c) {
    const float end = alongX ? kWorldSize : c == Layout::bridgeX ? 214 : Layout::streetZ[3] + 5;
    for (float t = alongX ? 0.f : 6.f; t < end; t += h.orderly ? .5f : 1.f) { const Vec2 p = wayAt(alongX, c, t); patch(p.x, p.y, h.width * .5f, h.path); }
  }
  void floors() {
    const int end = int((Layout::cityZ1 + 6) * 8);
    for (int gz = 0; gz < end; gz++) for (int gx = 0; gx < kGroundN; gx++) {
      const float x = float(gx) / 8, z = float(gz) / 8, n = fbm(x * .07f, z * .07f, 3, s + 21) + (hash2f(gx, gz, s) - .5f) * .05f;
      if (z > Layout::cityZ1 - 2 && w.groundHeight(x, z) < kCityLevel - .6f) continue;
      w.ground_[size_t(gx) + size_t(kGroundN) * size_t(gz)] = uint8_t(n > .57f ? h.patch : h.floor);
    }
  }
  // A pond in the middle of a block, with banks anybody can walk.
  void dig(const Lot& b) {
    const float cx = (b.x0 + b.x1) * .5f + rng.range(-3.f, 3.f), cz = (b.z0 + b.z1) * .5f + rng.range(-2.f, 2.f), rx = (b.x1 - b.x0) * .40f, rz = (b.z1 - b.z0) * .40f;
    for (int iz = int(b.z0 / kTerrainStep); iz <= int(b.z1 / kTerrainStep); iz++) for (int ix = int(b.x0 / kTerrainStep); ix <= int(b.x1 / kTerrainStep); ix++) {
      const float x = float(ix) * kTerrainStep, z = float(iz) * kTerrainStep;
      const float d = length(Vec2{(x - cx) / rx, (z - cz) / rz}) + .5f * (fbm(x * .09f, z * .09f, 2, s + 33) - .5f);
      if (d < 1) w.setHeight(ix, iz, lerp(5.1f, kCityLevel, smoothstep(.25f, 1, d)));
    }
    for (float z = b.z0; z < b.z1; z += 1) for (float x = b.x0; x < b.x1; x += 1) if (w.groundHeight(x, z) < kWaterLevel + .5f) take(x, z, .4f);
  }
  bool raise(const std::string& kind, const Lot& b, int tries) {
    Volume v = makeDwelling(kind, rng);
    const float wx = float(v.nx) * kVoxel, wz = float(v.nz) * kVoxel;
    for (int i = 0; i < tries; i++) {
      float x = rng.range(b.x0, std::max(b.x0, b.x1 - wx)), z = rng.range(b.z0, std::max(b.z0, b.z1 - wz));
      if (h.orderly) { x = b.x0 + std::floor((x - b.x0) / 2) * 2; z = rng.chance(.5f) ? b.z0 : std::max(b.z0, b.z1 - wz); }
      bool ok = true;
      for (float dz = -1; dz <= wz + 1 && ok; dz += 1) for (float dx = -1; dx <= wx + 1 && ok; dx += 1) ok = free(x + dx, z + dz, 0) && w.groundHeight(x + dx, z + dz) > kCityLevel - .05f;
      if (!ok) continue;
      // The way in faces whichever street is nearer.
      v = rotateQuarter(v, z + wz * .5f < (b.z0 + b.z1) * .5f ? 0 : 2);
      const IVec3 at{int(x / kVoxel), int(kCityLevel / kVoxel), int(z / kVoxel)};
      w.voxels.stamp(v, at);
      Building r;
      r.kind = kind; r.lo = at; r.hi = {at.x + v.nx - 1, std::min(at.y + v.ny, w.voxels.sizeY()) - 1, at.z + v.nz - 1};
      w.buildings.push_back(std::move(r));
      for (float dz = 0; dz <= wz; dz += 1) for (float dx = 0; dx <= wx; dx += 1) take(x + dx, z + dz, 0);
      return true;
    }
    return false;
  }
  void lamps() {
    auto stand = [&](Vec2 p, float yaw) { if (roomFor({p.x, w.groundHeight(p.x, p.y), p.y}, .5f)) { prop(h.lamp, p.x, p.y, 1, yaw); take(p.x, p.y, .5f); } };
    const float off = h.width * .5f + .5f;
    int k = 0;
    for (float c : Layout::streetZ) for (float x = Layout::streetX[0] + 11; x < Layout::streetX[4]; x += 11) if (calm(x, Layout::streetX, 5) > .5f) { const Vec2 p = wayAt(true, c, x); const float q = k++ % 2 ? off : -off; stand({p.x, p.y + q}, q > 0 ? kPi : 0); }
    for (float c : Layout::streetX) for (float z = Layout::streetZ[0] + 11; z < Layout::streetZ[3]; z += 11) if (calm(z, Layout::streetZ, 4) > .5f) { const Vec2 p = wayAt(false, c, z); const float q = k++ % 2 ? off : -off; stand({p.x + q, p.y}, q > 0 ? -kPi / 2 : kPi / 2); }
  }
  void prop(PropType t, float x, float z, float scale, float yaw) {
    Prop p;
    p.type = t; p.pos = {x, w.groundHeight(x, z), z}; p.yaw = yaw; p.scale = scale; p.hp = propDef(t).hp;
    w.props.push_back(p);
  }
  // Plants and clutter wherever there is room, in thickets and clearings.
  void grow(float z0, float z1, float step, float share) {
    for (float gz = z0 + 4; gz < z1; gz += step) for (float gx = 4; gx < kWorldSize - 4; gx += step) {
      const float jx = rng.range(-.45f, .45f), jz = rng.range(-.45f, .45f), roll = rng.unit(), which = rng.unit(), size = rng.range(.8f, 1.2f), turn = rng.range(0.f, kTau);
      const float x = gx + jx * step, z = gz + jz * step, thick = fbm(x * .05f, z * .05f, 2, s + 61);
      if (roll > share * smoothstep(.25f, .7f, thick) * 2) continue;
      const PropType t = pick(h.grow, which);
      const float r = propDef(t).radius;
      if (t == PropType::Count || !free(x, z, r) || w.groundHeight(x, z) < kWaterLevel + .4f || w.groundNormal(x, z).y < .84f) continue;
      const Vec3 at{x, w.groundHeight(x, z), z};
      if (!roomFor(at, r + .3f)) continue;
      prop(t, x, z, size, h.orderly ? std::round(turn / (kPi / 2)) * (kPi / 2) : turn);
      take(x, z, std::max(0.f, r - .3f));
    }
  }

  // ---- places they hold ----
  void coat() {
    if (!h.coat) return;
    const float least = quantile(1 - h.coated);
    for (auto& b : w.buildings) {
      for (int z = b.lo.z; z <= b.hi.z; z++) for (int x = b.lo.x; x <= b.hi.x; x++) {
        const float n = spot(float(x) * kVoxel + 90, float(z) * kVoxel + 40), edge = valueNoise(float(x) * .21f, float(z) * .21f, s + 2) * .22f;
        if (n + edge - .11f < least) continue;
        bool roof = true;
        int down = 6 + int(hash2f(x / 2, z / 2, s + 8) * 26);   // how far it hangs over the edge
        for (int y = b.hi.y; y > b.lo.y && down > 0; y--) {
          const uint8_t m = w.voxels.get(x, y, z);
          if (!m) { if (!roof) down--; continue; }
          const bool side = !w.voxels.get(x + 1, y, z) || !w.voxels.get(x - 1, y, z) || !w.voxels.get(x, y, z + 1) || !w.voxels.get(x, y, z - 1);
          if (!roof) down--;
          if ((roof || side) && material(m).pattern != Pattern::Glass) w.voxels.set(x, y, z, h.coat);
          roof = false;
        }
      }
    }
  }
};

void buildHome(World& w) { HabitatBuilder(w).home(); }
void dressHabitat(World& w) { HabitatBuilder(w).dress(); }

}  // namespace neo
