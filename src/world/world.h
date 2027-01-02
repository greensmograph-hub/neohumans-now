// The map: a height-field ground, destructible voxel buildings, loose props and the nav grid
// that ties them together. Changing the map always goes through the functions here, so that
// navigation, structure checks and the renderer's dirty lists stay right.
#pragma once
#include <string>
#include <vector>
#include "core/random.h"
#include "nav/nav_grid.h"
#include "voxel/voxel_world.h"
#include "world/habitat.h"
#include "world/water.h"

namespace neo {

constexpr float kWorldSize = 256.f;     // metres per side
constexpr float kTerrainStep = 0.5f;    // metres between height samples
constexpr int kTerrainN = int(kWorldSize / kTerrainStep) + 1;
constexpr int kGroundN = 2048;          // ground-type texels per side, 0.125 m each
constexpr float kWaterLevel = 6.6f;
constexpr float kCityLevel = 8.f;

enum class Ground : uint8_t { Grass, DryGrass, Dirt, Sand, Rock, Asphalt, Sidewalk, LineWhite, LineYellow, Plaza, Concrete, Scorch,
  Lush, Needles, Snow, Dune, RedRock, Scree,             // the second row is the wilderness
  JungleFloor, RootPath, Creep, Ichor, Deck, Conduit, Seabed, ShellPath, AshGrass, Cobble, Count };   // and the third the other peoples

enum class PropType : uint8_t { Sedan, Van, Pickup, Tree, Pine, Palm, Bush, Lamp, Hydrant, Bench, Dumpster, Mailbox, Barrel, Rock,
  Boulder, Birch, SnowPine, DeadTree, Cactus, Log, Reeds, Scrub, TrashCan,
  FreightCrate, Pallets, CableReel, Forklift, GasRack, Generator, Barricade, LightTower,
  PowerCell, Terminal, Relay, CallBox, LunchCart, Planter, Fountain, NewsBox, TrafficLight,
  // The other peoples: modelled in client/habitat_props.cpp, handed out by assets/data/habitats.txt.
  JungleTree, Fern, BonePile, Totem, Brazier,
  EggPod, SporeStalk, GlowBulb, Tendrils, ChitinShard,
  Pylon, ServerStack, ScrapHeap, CoolantTank, Mast,
  CoralTree, BrainCoral, KelpStalk, Clam, PearlLamp,
  Headstone, GraveLantern, Angel, IronFence, Yew, Count };

struct PropDef {
  const char* name;
  float radius, height, mass, hp;
  bool blocks;         // stops people walking through
  bool throwable;      // strong characters can pick it up
  float blastRadius, blastForce;  // explodes when destroyed, if radius > 0
  Vec3 box{};                     // width, height, length as modelled
  const char* material = "";      // what it is made of: an id in combat/data/materials.def
  bool rooted = false;            // has to be torn out of the ground
};
const PropDef& propDef(PropType t);

struct Prop {
  PropType type{};
  Vec3 pos;
  float yaw = 0;
  float scale = 1;
  float hp = 1;
  Color tint{};
  bool alive = true;
  float lean = 0;      // radians from upright, for what has been thrown down
};

struct Building {
  std::string kind;
  IVec3 lo, hi;                // voxel bounds
  std::vector<int> support;    // solid voxels per layer when whole
  int voxels = 0;              // solid voxels when whole
  bool checkQueued = false;
};

// What kind of place to build. City is the town with its river; the others are open country.
enum class Biome : uint8_t { City, Forest, Desert, Mountains, Coast, Count };
const char* biomeName(Biome b);                  // "forest"
bool biomeFromName(const std::string& name, Biome& out);
struct MapSpec {
  Biome biome = Biome::City;
  bool cityEdge = false;        // wild maps only: the last street of the city runs along the north side
  std::string habitat;          // who lives here, from habitats.txt; nothing for people
  bool home = true;             // theirs from the ground up, or a place that was human and that they hold
};

struct Spawn { std::string tag; Vec3 pos; float yaw = 0; };

struct DirtyRect { int x0 = 1 << 30, z0 = 1 << 30, x1 = -1, z1 = -1; bool empty() const { return x1 < x0; } void add(int x, int z) { x0 = std::min(x0, x); z0 = std::min(z0, z); x1 = std::max(x1, x); z1 = std::max(z1, z); } };

class World {
 public:
  VoxelWorld voxels;
  NavGrid nav;
  NavGrid navWater;               // the same for hulls: open where a boat floats
  WaterSim water;
  std::vector<Building> buildings;
  std::vector<Prop> props;
  std::vector<Spawn> spawns;      // named places the city generator picked out for missions
  uint32_t seed = 0;
  MapSpec map;

  // habitats: where map.habitat is looked up. One that is not in there is ignored.
  void generate(uint32_t seed, MapSpec map = {}, const Habitats* habitats = nullptr);
  const Habitat* habitat() const { return look_.id.empty() ? nullptr : &look_; }
  // Streets with people and traffic in them.
  bool peopled() const { return map.biome == Biome::City && !(habitat() && map.home); }
  const Spawn* findSpawn(const std::string& tag) const { for (auto& s : spawns) if (s.tag == tag) return &s; return nullptr; }
  // Ground level with the bumps averaged out, for the camera.
  float broadHeight(float x, float z) const;

  float groundHeight(float x, float z) const;
  Vec3 groundNormal(float x, float z) const;
  Ground groundType(float x, float z) const;
  float waterDepth(float x, float z) const { return water.depth(x, z); }        // as it is now, waves and floods included
  float waterSurface(float x, float z) const { return water.surface(x, z); }    // the ground where it is dry
  // The ground, or the top of the water where there is any. Unlike waterSurface it never counts a building.
  float openHeight(float x, float z) const { return waterDepth(x, z) > .02f ? std::max(groundHeight(x, z), waterSurface(x, z)) : groundHeight(x, z); }
  // The surface something standing at height y rests on: ground, floor, rubble or roof.
  float floorHeight(float x, float y, float z, float stepUp = .55f) const;
  // True if neither terrain nor voxels are between a and b.
  bool lineOfSight(Vec3 a, Vec3 b) const;
  RayHit raycast(Vec3 from, Vec3 dir, float maxDist) const;
  bool inBounds(Vec3 p, float margin = 2) const { return p.x > margin && p.z > margin && p.x < kWorldSize - margin && p.z < kWorldSize - margin; }

  // Breaks voxels and digs the ground. Does not touch props or units: the game does that.
  BlastResult blast(Vec3 centre, float radius, float force);
  BlastResult gust(Vec3 center, float radius, float force);   // breaks walls without burning or digging
  // Takes a lump out of a building in one piece: everything in the box, or only the ellipsoid that
  // fills it. lo and hi are inclusive voxel bounds. What was resting on it may then come down.
  LoosePiece tearOut(IVec3 lo, IVec3 hi, bool round);
  BlastResult carve(Vec3 feet, float radius, float height, float maxStrength);
  // Checks one queued building for collapse. Call once a tick.
  std::vector<LoosePiece> updateStructures();
  // Leaves a low mound of rubble voxels where a piece landed.
  bool settling() const { return !checkQueue_.empty(); }   // updateStructures() still has something to look at
  void undercut(const Building& b);   // knocks out the west side of the ground floor, for tests and pictures
  void depositRubble(const LoosePiece& piece, const Mat4& placed);   // placed: from the piece's corner to the world
  void paint(Vec3 centre, float radius, Ground g, float raggedness = .35f);
  void setHeight(int ix, int iz, float h);
  void killProp(size_t index);
  void addProp(Prop p);               // put on the ground below p.pos
  void refreshNav(Vec3 lo, Vec3 hi);

  const std::vector<float>& heights() const { return height_; }
  const std::vector<uint8_t>& groundTypes() const { return ground_; }
  DirtyRect takeHeightDirty() { auto d = heightDirty_; heightDirty_ = {}; return d; }
  DirtyRect takeGroundDirty() { auto d = groundDirty_; groundDirty_ = {}; return d; }

 private:
  friend class CityBuilder;
  friend class WildBuilder;
  friend class HabitatBuilder;
  void afterVoxelChange(const BlastResult& r);
  float& h(int ix, int iz) { return height_[size_t(ix) + size_t(kTerrainN) * size_t(iz)]; }
  Habitat look_;
  std::vector<float> height_;
  std::vector<uint8_t> ground_;
  std::vector<int> checkQueue_;
  DirtyRect heightDirty_, groundDirty_;
  uint32_t blastCount_ = 0;
};

void generateTerrain(World& w);   // terrain.cpp
void generateCity(World& w);      // city.cpp
void generateCityEdge(World& w);  // city.cpp: one street of houses and shops along the north side
void generateCountry(World& w);   // city.cpp: what grows beyond the city
void generateWilds(World& w);     // wilds.cpp: land, plants, rocks and the places a battle needs
void buildHome(World& w);         // habitat.cpp: the town of another people on the land a city would stand on
void dressHabitat(World& w);      // and its ground, plants and furniture, once everything else stands
Volume rotateQuarter(const Volume& v, int turns);

}  // namespace neo
