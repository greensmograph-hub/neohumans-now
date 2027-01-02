#include "motor/machine.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include "core/random.h"

namespace neo {
namespace {
using Names = std::vector<std::string>;
const char* const kChassisIds[] = {"wheels", "bike", "tracks", "skimmer", "copter", "jet", "walker"};
int pick(Rng& r, int n) { return n > 0 ? int(r.next() % uint32_t(n)) : 0; }
}  // namespace

const Names& chassisNames() { static const Names n{"Wheels", "Bike", "Tracks", "Skimmer", "Copter", "Jet", "Walker"}; return n; }
const Names& bodyNames(Chassis c) {
  static const Names road{"Coupe", "Sedan", "Box", "Flatbed", "Wedge", "Open"}, bike{"Street", "Chopper", "Racer"}, tank{"Low", "Boxy", "Sloped"},
      copter{"Pod", "Gunship", "Carrier"}, jet{"Dart", "Delta", "Heavy"}, walker{"Boxy", "Sleek", "Bulky", "Open"};
  switch (c) {
    case Chassis::Bike: return bike;
    case Chassis::Tracks: return tank;
    case Chassis::Copter: return copter;
    case Chassis::Jet: return jet;
    case Chassis::Walker: return walker;
    default: return road;
  }
}
const Names& gunNames(Chassis c) {
  static const Names vehicle{"None", "Machine gun", "Autocannon", "Cannon", "Rockets", "Flamer", "Laser", "Plasma", "Arc", "Freeze ray", "Sonic"};
  static const Names walker{"Fists", "Machine gun", "Autocannon", "Cannon", "Rockets", "Flamer", "Laser", "Plasma", "Arc", "Freeze ray", "Sonic"};
  return c == Chassis::Walker ? walker : vehicle;
}
const Names& mountNames() { static const Names n{"None", "Rocket pods", "Static bolts", "Ice shards", "Sunburst"}; return n; }
const Names& gadgetNames() { static const Names n{"None", "Ram", "Smoke", "Shockwave", "Repair kit"}; return n; }
const Names& headNames() { static const Names n{"Visor", "One eye", "Horned", "Dome"}; return n; }
const Names& armNames() { static const Names n{"Hands", "Claws", "Pistons", "Blades"}; return n; }
const Names& extraNames() { static const Names n{"Stripes", "Spoiler", "Light bar", "Stacks", "Antenna", "Spikes"}; return n; }
const Names& glowNames() { static const Names n{"Amber", "Red", "Cyan"}; return n; }

void sizeRange(Chassis c, float& lo, float& hi) {
  static constexpr float range[][2] = {{3, 10}, {1.7f, 3}, {3.5f, 12}, {3, 9}, {5, 14}, {5, 15}, {1.2f, 14}};
  lo = range[int(c)][0]; hi = range[int(c)][1];
}

void tidy(Machine& m) {
  auto in = [](int& v, int n) { v = std::clamp(v, 0, n - 1); };
  m.chassis = Chassis(std::clamp(int(m.chassis), 0, int(Chassis::Count) - 1));
  in(m.body, int(bodyNames(m.chassis).size())); in(m.gun, int(gunNames(m.chassis).size())); in(m.mount, int(mountNames().size()));
  in(m.gadget, int(gadgetNames().size())); in(m.head, int(headNames().size())); in(m.arms, int(armNames().size())); in(m.glow, int(glowNames().size()));
  float lo, hi;
  sizeRange(m.chassis, lo, hi);
  auto num = [](float& v, float a, float b, float rest) { v = std::isfinite(v) ? std::clamp(v, a, b) : rest; };
  num(m.size, lo, hi, lo); num(m.wide, .7f, 1.5f, 1); num(m.tall, .7f, 1.5f, 1);
  m.axles = std::clamp(m.axles, 2, 4);
  m.armor = std::clamp(m.armor, 0, 3);
  m.extras &= (1u << extraNames().size()) - 1;
  for (char& c : m.name) if (c == '#' || c == '[' || c == ']' || c == '\n' || c == '\r') c = ' ';
  m.name = trim(m.name).substr(0, 40);
  for (char& c : m.text) if (c == '#' || c == '\n' || c == '\r') c = ' ';
}

std::string writeMachine(const Machine& m) {
  auto num = [](float v) { char b[24]; std::snprintf(b, sizeof b, "%.2f", double(v)); return std::string(b); };
  auto col = [](Color c) { char b[8]; std::snprintf(b, sizeof b, "#%02x%02x%02x", c.r, c.g, c.b); return std::string(b); };
  std::string out = "[machine " + m.id + "]\nname = " + m.name + "\n";
  if (!m.text.empty()) out += "text = " + m.text + "\n";
  out += std::string("frame = ") + kChassisIds[int(m.chassis)] + "\n";
  const std::pair<const char*, int> whole[] = {{"body", m.body}, {"axles", m.axles}, {"armor", m.armor}, {"gun", m.gun}, {"mount", m.mount}, {"gadget", m.gadget}, {"head", m.head}, {"arms", m.arms}, {"glow", m.glow}, {"extras", int(m.extras)}};
  out += "size = " + num(m.size) + "\nwide = " + num(m.wide) + "\ntall = " + num(m.tall) + "\n";
  for (auto& [k, v] : whole) out += std::string(k) + " = " + std::to_string(v) + "\n";
  out += std::string("robot = ") + (m.robot ? "true" : "false") + "\npaint = " + col(m.paint) + "\ntrim = " + col(m.trim) + "\n";
  return out;
}

std::vector<Machine> readMachines(const std::vector<DataBlock>& data, std::vector<std::string>& errors) {
  static const char* const keys[] = {"name", "text", "frame", "body", "axles", "armor", "gun", "mount", "gadget", "head", "arms", "glow", "extras", "size", "wide", "tall", "robot", "paint", "trim"};
  std::vector<Machine> out;
  for (const DataBlock& b : data) {
    if (b.type != "machine") { errors.push_back(b.where + ": not a [machine]"); continue; }
    for (auto& kv : b.values) if (std::none_of(std::begin(keys), std::end(keys), [&](const char* k) { return kv.first == k; })) errors.push_back(b.where + ": unknown key '" + kv.first + "'");
    Machine m;
    m.id = b.id; m.name = b.str("name", b.id); m.text = b.str("text");
    const std::string frame = b.str("frame", "wheels");
    const auto f = std::find_if(std::begin(kChassisIds), std::end(kChassisIds), [&](const char* k) { return frame == k; });
    if (f == std::end(kChassisIds)) errors.push_back(b.where + ": no such frame '" + frame + "'"); else m.chassis = Chassis(f - std::begin(kChassisIds));
    m.body = b.integer("body", m.body); m.axles = b.integer("axles", m.axles); m.armor = b.integer("armor", m.armor); m.gun = b.integer("gun");
    m.mount = b.integer("mount"); m.gadget = b.integer("gadget"); m.head = b.integer("head"); m.arms = b.integer("arms"); m.glow = b.integer("glow");
    m.extras = unsigned(std::max(0, b.integer("extras")));
    m.size = b.num("size", m.size); m.wide = b.num("wide", 1); m.tall = b.num("tall", 1);
    m.robot = b.flag("robot"); m.paint = b.color("paint", m.paint); m.trim = b.color("trim", m.trim);
    tidy(m);
    out.push_back(std::move(m));
  }
  return out;
}

Machine randomMachine(uint32_t seed, int chassis) {
  Rng r(uint64_t(seed) * 2654435761u + 17);
  Machine m;
  m.chassis = Chassis(chassis >= 0 ? chassis : pick(r, int(Chassis::Count)));
  const Chassis c = m.chassis;
  m.body = pick(r, int(bodyNames(c).size()));
  float lo, hi;
  sizeRange(c, lo, hi);
  m.size = lerp(lo, lo + (hi - lo) * .65f, r.unit());
  m.wide = lerp(.85f, 1.25f, r.unit()); m.tall = lerp(.85f, 1.25f, r.unit());
  m.axles = m.size > 6.5f ? 3 + pick(r, 2) : 2;
  m.armor = pick(r, 4);
  m.gun = pick(r, int(gunNames(c).size()));
  m.mount = r.chance(.4f) ? 1 + pick(r, int(mountNames().size()) - 1) : 0;
  m.gadget = r.chance(.5f) ? 1 + pick(r, int(gadgetNames().size()) - 1) : 0;
  m.head = pick(r, int(headNames().size())); m.arms = pick(r, int(armNames().size()));
  m.robot = r.chance(c == Chassis::Walker ? .5f : .12f);
  for (size_t i = 0; i < extraNames().size(); i++) if (r.chance(.22f)) m.extras |= 1u << i;
  m.glow = pick(r, 3);
  static constexpr uint32_t paints[] = {0x2a4a7a, 0xa02c24, 0x2c2c32, 0xd8d4c8, 0x4a5a34, 0xd89820, 0x5a3878, 0x2a7078, 0x7a7e84, 0x8a4a28, 0x1c5a38, 0xc8581c};
  static constexpr uint32_t trims[] = {0xe8b030, 0xe8e4d8, 0x20242c, 0xc83028, 0x40c0d8, 0x90d840, 0xb0b4bc};
  m.paint = rgb(paints[pick(r, int(std::size(paints)))]); m.trim = rgb(trims[pick(r, int(std::size(trims)))]);
  static const char* const first[] = {"Iron", "Night", "Storm", "Red", "Atlas", "Hammer", "Ghost", "Thunder", "Brass", "Vulture", "Solar", "Grim", "Comet", "Titan"};
  static const char* const last[][4] = {{"Runner", "Hauler", "Cruiser", "Wagon"}, {"Hornet", "Courier", "Stinger", "Arrow"}, {"Bulwark", "Crusher", "Anvil", "Ram"},
      {"Skate", "Drifter", "Manta", "Glider"}, {"Kite", "Dragonfly", "Hawk", "Lifter"}, {"Dart", "Falcon", "Lancer", "Meteor"}, {"Sentinel", "Warden", "Colossus", "Drone"}};
  m.name = std::string(first[pick(r, int(std::size(first)))]) + " " + last[int(c)][pick(r, 4)];
  tidy(m);
  return m;
}

Machine mutateMachine(Machine m, uint32_t seed) {
  Rng r(uint64_t(seed) * 40503u + 5);
  const Machine other = randomMachine(seed, int(m.chassis));
  for (int i = 0; i < 3; i++) switch (pick(r, 9)) {
    case 0: m.body = other.body; break;
    case 1: m.size *= lerp(.8f, 1.25f, r.unit()); break;
    case 2: m.wide = other.wide; m.tall = other.tall; break;
    case 3: m.gun = other.gun; break;
    case 4: m.mount = other.mount; m.gadget = other.gadget; break;
    case 5: m.extras ^= 1u << pick(r, int(extraNames().size())); break;
    case 6: m.head = other.head; m.arms = other.arms; break;
    case 7: m.armor = other.armor; break;
    default: m.trim = other.trim; break;
  }
  tidy(m);
  return m;
}

}  // namespace neo
