// A creature as a short recipe: a spine with thickness, and limbs, heads and parts fixed along it.
// Everything else follows from the recipe:
//   shape.h   a smooth skin and a skeleton
//   motion.h  how it stands, walks, gallops, crawls, slithers, flies, swims, fights and falls
//   nature.h  what it weighs, how fast and strong it is, and how it attacks
// Recipes live in assets/data/beasts.txt and in the player's own creatures folder. The text format
// is described in docs/CREATURES_GUIDE.md.
#pragma once
#include <string>
#include <vector>
#include "core/datafile.h"
#include "core/skin.h"

namespace neo {

// Recipe lengths are in any unit that suits; `size` sets the real height. Facing +z, left is +x,
// and the ground is at y = 0.
struct SpinePoint { float z = 0, y = 1, r = .2f, w = 1; };   // r: half the thickness, w: width compared with it

enum class LimbKind : uint8_t { Leg, Arm, Wing, Fin, Tentacle, Count };
enum class LimbEnd : uint8_t { Paw, Hoof, Claw, Talon, Pad, Hand, Pincer, Blade, Point, Club, Tendrils, Count };
enum class WingStyle : uint8_t { Bat, Feather, Insect, Count };
struct Limb {
  LimbKind kind = LimbKind::Leg;
  bool pair = true;             // one on each side
  float at = .5f;               // along the spine: 0 tail tip, 1 head end
  float side = .35f;            // round the body: 0 belly, 1 back
  float length = .6f;           // arms, wings, fins, tentacles; a leg always reaches the ground
  float out = .1f, fwd = 0, up = 0;   // where the tip rests, from the root; for a leg, `up` is unused
  float bend = .18f;            // how far the joints stand off the straight line
  float knee = 1;               // the first joint points forward (1) or back (-1)
  float arch = 0;               // joints lifted up and out, as on a spider
  int joints = 3;               // bones between root and foot, 2 or 3
  float thick = .1f, taper = .4f, muscle = .4f;
  LimbEnd end = LimbEnd::Paw;
  float endSize = .1f;
  float chord = .5f;            // width of a wing or fin
  WingStyle style = WingStyle::Bat;
};

enum class Mouth : uint8_t { Jaws, Beak, Mandibles, Maw, Trunk, None, Count };
enum class Gaze : uint8_t { Round, Slit, Luminous, Compound, Count };   // compound eyes bulge, luminous ones light up
enum class Seat : uint8_t { Neck, Chest, Count };   // Chest: no head at all, the face is in the body
enum class Ears : uint8_t { None, Point, Round, Long, Floppy, Fin, Count };
struct BeastHead {
  Mouth mouth = Mouth::Jaws;
  Seat seat = Seat::Neck;
  int count = 1;                // more than one: each on a neck of its own
  float spread = .5f;           // how far the necks fan out
  float size = .15f, snout = 1, wide = 1, tall = 1, jaw = 1;
  float pitch = .1f;            // nose down, radians
  float teeth = .5f;
  int eyes = 2;
  float eyeSize = .2f, eyeSide = .7f;   // 0 looks ahead, 1 sideways
  Gaze gaze = Gaze::Round;
  Ears ears = Ears::None;
  float earSize = 1;
};

enum class PartKind : uint8_t { Spikes, Plates, Sail, Mane, Shell, Horns, Antlers, Tusks, NoseHorn, Crest, TailClub, Stinger, TailBlade, TailFin, Fluke, Tuft, Glands, Antennae, Count };
struct BeastPart {
  PartKind kind = PartKind::Spikes;
  float at = .2f, to = .8f;     // along the spine, for those that run along it
  float size = .1f;
  int count = 8;
  float curl = .3f;             // horns and spikes: how much they sweep back
  bool glow = false;
};

struct Beast {
  std::string id, name, text;
  float size = 1;               // metres from the ground to the highest point, standing
  std::vector<SpinePoint> spine;
  std::vector<Limb> limbs;
  BeastHead head;
  std::vector<BeastPart> parts;
  SkinPaint paint;
  std::vector<std::string> gifts;   // extra powers and traits from the combat rules
  std::string temper;           // "timid", "wild" or "fierce"
  bool grounded = false;        // has wings and does not fly
  int hp = 0, might = 0, hide = 0;  // for a creature written for one big fight; 0: worked out from the body
};

// Names as written in files, in the order of the enums.
const std::vector<std::string>& limbNames();
const std::vector<std::string>& endNames();
const std::vector<std::string>& wingNames();
const std::vector<std::string>& mouthNames();
const std::vector<std::string>& earNames();
const std::vector<std::string>& gazeNames();
const std::vector<std::string>& seatNames();
const std::vector<std::string>& partNames();
const std::vector<std::string>& patternNames();
const std::vector<std::string>& surfaceNames();

// Reads [beast id] blocks. `like = other` starts from a copy of one read earlier or in `known`.
std::vector<Beast> readBeasts(const std::vector<DataBlock>& data, std::vector<std::string>& errors, const std::vector<Beast>& known = {});
std::string writeBeast(const Beast& b);
// Brings every number into the range the builder can take, whatever a file or a slider said.
void tidy(Beast& b);
// A limb of a sensible shape for a body whose spine is this long.
Limb newLimb(LimbKind kind, float bodyLength);
// A new creature, or with `from` a relative of that one. The same seed gives the same creature.
Beast randomBeast(uint32_t seed, const std::vector<Beast>& stock);
Beast mutate(const Beast& from, uint32_t seed, float amount);

// The spine as a smooth curve. t runs by length from 0 at the tail tip to 1 at the head end.
struct SpineCurve {
  std::vector<SpinePoint> points;   // evenly spaced
  float length = 0;
  explicit SpineCurve(const std::vector<SpinePoint>& p);
  SpinePoint at(float t) const;
  Vec3 centre(float t) const { const SpinePoint p = at(t); return {0, p.y, p.z}; }
  Vec3 along(float t) const;        // direction towards the head
};

}  // namespace neo
