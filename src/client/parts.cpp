#include "client/parts.h"
#include <functional>
#include "core/random.h"

namespace neo {
using namespace mat;
namespace {

constexpr int kAz = 24, kEl = 12;
float gHead[kEl][kAz];   // distance from the head's centre to its surface, by direction

float headRadius(Vec3 p) {
  const float az = (std::atan2(p.x, p.z) / kTau + .5f) * kAz - .5f, el = (std::atan2(p.y, std::hypot(p.x, p.z)) / kPi + .5f) * kEl - .5f;
  const int a = int(std::floor(az)), e = std::clamp(int(std::floor(el)), 0, kEl - 2);
  const float fa = az - std::floor(az), fe = clamp01(el - float(e));
  auto at = [&](int i, int k) { return gHead[i][(k + kAz) % kAz]; };
  return lerp(lerp(at(e, a), at(e, a + 1), fa), lerp(at(e + 1, a), at(e + 1, a + 1), fa), fe);
}

// Where a point is compared with the head: d out from the surface, up from chin 0 to crown 1, and
// turn from the face 0 round to the back 1.
struct H {
  Vec3 p; float d, up, turn, side, grain;
  explicit H(Vec3 q) : p(q) {
    d = length(q) - headRadius(q); up = q.y / .216f + .5f; turn = std::atan2(std::fabs(q.x), q.z) / kPi; side = std::fabs(q.x);
    grain = valueNoise(std::atan2(q.x, q.z + .02f) * 9, q.y * 9, 3);
  }
  float line() const { return turn < .30f ? .83f : turn < .48f ? lerp(.83f, .52f, (turn - .30f) / .18f) : turn < .60f ? lerp(.52f, .16f, (turn - .48f) / .12f) : .10f; }
  bool scalp(float thick) const { return d < thick && d > -.02f && up > line(); }
  bool curtain(float thick, float low, float from = .46f) const {  // hair hanging from the sides and back
    return up <= .6f && p.y > low && turn > from && std::hypot(p.x / .085f, (p.z + .012f) / .098f) < 1.02f + thick / .09f && std::hypot(p.x / .085f, (p.z + .012f) / .098f) > .80f;
  }
};
float seg(Vec3 p, Vec3 a, Vec3 b) { const Vec3 d = b - a; return length(p - a - d * clamp01(dot(p - a, d) / dot(d, d))); }
bool cone(Vec3 p, Vec3 a, Vec3 b, float r0, float r1) { const Vec3 d = b - a; const float t = clamp01(dot(p - a, d) / dot(d, d)); return length(p - a - d * t) < lerp(r0, r1, t); }
bool ball(Vec3 p, Vec3 c, Vec3 r) { const Vec3 q = p - c; return dot(Vec3{q.x / r.x, q.y / r.y, q.z / r.z}, Vec3{q.x / r.x, q.y / r.y, q.z / r.z}) < 1; }
bool box(Vec3 p, Vec3 c, Vec3 h) { return std::fabs(p.x - c.x) < h.x && std::fabs(p.y - c.y) < h.y && std::fabs(p.z - c.z) < h.z; }
auto A(bool b) { return b ? TintA : Air; }
Vec3 mirror(Vec3 p) { p.x = std::fabs(p.x); return p; }
float wave(float v) { return std::sin(v); }

using Fn = std::function<uint8_t(Vec3)>;
enum Place { OnHead, OnShoulder, OneShoulder, OnWrist, OneWrist, OnWaist, OnShin, OnBack, InHand, OffHand, OnTail, FittedHead, EitherHand };
struct Part { const char *slot, *name; Place place; Vec3 lo, hi; Fn at; float flap = 0, emissive = 0, maxFit = 2;
  bool fits(const std::string& key) const { return key == slot || (key == "offhand" && place == EitherHand); }
};

const Vec3 kHairLo{-.20f, -.20f, -.22f}, kHairHi{.20f, .26f, .20f}, kLongLo{-.22f, -.52f, -.30f};

const std::vector<Part>& table() {
  static const std::vector<Part> t = {
      // Starter costume parts. Local +Z faces forward and +X points out on the left limb.
      {"headgear", "sport goggles", OnHead, {-.12f,-.055f,-.12f}, {.12f,.065f,.15f}, [](Vec3 p) {
        const H h(p);
        Vec3 q=mirror(p);
        if (box(q,{.04f,.009f,.105f},{.044f,.033f,.022f}))
          return uint8_t(box(q,{.04f,.009f,.105f},{.031f,.019f,.03f}) ? Glass : TintB);
        return uint8_t(std::fabs(p.y-.009f)<.018f && h.d<.018f && h.d>-.023f ? TintA : Air);
      }},
      {"headgear", "half helm", OnHead, {-.13f,-.09f,-.15f}, {.13f,.16f,.15f}, [](Vec3 p) {
        H h(p);
        if (h.up < (h.turn<.35f ? .69f : .29f) || h.d>.031f || h.d<-.016f) return uint8_t(Air);
        return uint8_t(std::fabs(p.x)<.023f || (h.turn<.35f && h.up<.76f) ? TintB : TintA);
      }},
      {"shoulders_part", "sport caps", OnShoulder, {-.09f,-.11f,-.13f}, {.15f,.12f,.13f}, [](Vec3 p) {
        if (p.y<-.052f || !ball(p,{.025f,0,0},{.108f,.092f,.108f})) return uint8_t(Air);
        return uint8_t(p.y<-.02f || std::fabs(p.x-.05f)<.014f ? TintB : TintA);
      }},
      {"wrist_part", "cuffs", OnWrist, {-.08f,-.02f,-.08f}, {.08f,.11f,.08f}, [](Vec3 p) {
        return uint8_t(std::hypot(p.x,p.z)<.061f && p.y>=0 && p.y<.088f ?
                       (p.y<.022f || p.y>.065f ? TintB : TintA) : Air);
      }},
      {"wrist_part", "bracers", OnWrist, {-.09f,-.02f,-.09f}, {.10f,.21f,.09f}, [](Vec3 p) {
        if (p.y<0 || p.y>.155f+p.x*.5f) return uint8_t(Air);
        if (box(p,{.065f,.09f,0},{.018f,.075f,.032f})) return uint8_t(TintB);
        return uint8_t(std::hypot(p.x,p.z)<.055f+.12f*p.y ? (p.y<.026f ? TintB : TintA) : Air);
      }},
      {"waist_part", "clasp belt", OnWaist, {-.21f,-.05f,-.16f}, {.21f,.05f,.18f}, [](Vec3 p) {
        if (box(p,{0,0,.135f},{.05f,.041f,.024f})) return uint8_t(TintB);
        return uint8_t(std::fabs(p.y)<.032f && std::hypot(p.x/.18f,p.z/.132f)<1 ? TintA : Air);
      }},
      {"waist_part", "utility belt", OnWaist, {-.23f,-.09f,-.17f}, {.23f,.07f,.18f}, [](Vec3 p) {
        Vec3 q=mirror(p);
        if (box(q,{.103f,-.012f,.107f},{.043f,.054f,.042f}) ||
            box(q,{.165f,-.012f,.008f},{.04f,.056f,.05f})) return uint8_t(p.y>.011f ? TintB : TintA);
        if (box(q,{0,0,.133f},{.042f,.038f,.022f})) return uint8_t(TintB);
        return uint8_t(std::fabs(p.y)<.032f && std::hypot(p.x/.18f,p.z/.132f)<1 ? TintA : Air);
      }},
      {"shin_part", "knee pads", OnShin, {-.10f,-.094f,-.10f}, {.10f,.084f,.13f}, [](Vec3 p) {
        if (ball(p,{0,-.014f,.051f},{.079f,.076f,.056f})) return uint8_t(p.z>.085f ? TintB : TintA);
        return uint8_t(std::fabs(p.y+.021f)<.037f && std::hypot(p.x,p.z)<.078f ? TintA : Air);
      }},
      {"shin_part", "greaves", OnShin, {-.10f,-.35f,-.10f}, {.10f,.06f,.13f}, [](Vec3 p) {
        if (p.y<-.315f || p.y>.028f-std::fabs(p.x)*.8f) return uint8_t(Air);
        if (p.z<0 && std::fabs(p.y+.16f)<.092f) return uint8_t(Air);
        return uint8_t(std::hypot(p.x,p.z-.016f)<.09f+p.y*.095f ?
                       (p.y>-.026f || p.y<-.28f || (p.z>.06f && std::fabs(p.x)<.016f) ? TintB : TintA) : Air);
      }},
      // Daybreak
      {"headgear", "sun diadem", OnHead, {-.17f,-.16f,-.17f}, {.17f,.20f,.17f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        if (seg(q,{0,.042f,.103f},{.092f,.065f,.018f})<.016f) return TintB;
        if (ball(p,{0,.065f,.104f},{.028f,.037f,.018f})) return TintA;
        return cone(q,{.071f,.052f,.053f},{.134f,.143f,-.018f},.022f,.003f)?TintB:Air;
      }},
      {"shoulders_part", "ray mantle", OnShoulder, {-.11f,-.11f,-.14f}, {.20f,.18f,.14f}, [](Vec3 p) -> uint8_t {
        for (int i=0;i<3;i++) if (cone(p,{0,0,0},{.164f-i*.034f,.052f+i*.041f,0},.071f,.014f))
          return p.x+.66f*p.y>.132f ? TintB:TintA;
        return Air;
      }},
      {"wrist_part", "sun discs", OnWrist, {-.11f,-.04f,-.11f}, {.11f,.22f,.11f}, [](Vec3 p) -> uint8_t {
        if (std::hypot(p.x,p.z)<.057f && p.y>0 && p.y<.137f) return TintA;
        float r=std::hypot(p.y-.075f,p.z);
        return p.x>.031f && p.x<.09f && r<.082f ? (r>.056f || r<.027f ? TintB:TintA):Air;
      }},
      {"waist_part", "sun clasp", OnWaist, {-.235f,-.26f,-.16f}, {.235f,.11f,.19f}, [](Vec3 p) -> uint8_t {
        bool band=std::hypot(p.x/.18f,p.z/.132f)<1;
        float r=std::hypot(p.x,p.y);
        if (p.z>.10f && p.z<.165f && r<.069f) return r>.047f || r<.023f ? TintB:TintA;
        return band && std::fabs(p.y)<.025f ? TintB:Air;
      }},
      {"shin_part", "ray guards", OnShin, {-.13f,-.36f,-.15f}, {.13f,.10f,.13f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        if (cone(q,{.047f,-.21f,.044f},{.085f,.075f,.056f},.03f,.012f)) return TintB;
        return p.y>-.30f && p.y<.035f-q.x && std::hypot(p.x,p.z-.022f)<.078f+p.y*.08f ? TintA:Air;
      }},
      {"back_part", "sun wheel", OnBack, {-.7f,-.43f,-.25f}, {.7f,.61f,.012f}, [](Vec3 p) -> uint8_t {
        float r=std::hypot(p.x,p.y-.095f);
        if (std::fabs(p.z+.115f)<.026f && r>.355f && r<.404f) return TintB;
        if (std::fabs(p.z+.11f)<.024f && r>.384f && r<.5f && std::cos(12*std::atan2(p.x,p.y-.095f))>.83f) return TintA;
        return box(p,{0,-.08f,-.06f},{.061f,.173f,.064f})?TintA:Air;
      }},
      // Deep Orbit
      {"headgear", "bubble helm", OnHead, {-.17f,-.16f,-.17f}, {.17f,.20f,.17f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        float r=length(p-Vec3{0,.015f,0});
        if (ball(q,{.12f,0,0},{.038f,.058f,.058f})) return TintB;
        if (r>.153f || r<.123f) return Air;
        if (p.z>.062f && std::fabs(p.y-.019f)<.071f) return Glass;
        return std::fabs(p.y+.067f)<.019f?TintB:TintA;
      }},
      {"shoulders_part", "orbit shells", OnShoulder, {-.11f,-.11f,-.14f}, {.20f,.18f,.14f}, [](Vec3 p) -> uint8_t {
        if (!ball(p,{.025f,.003f,0},{.111f,.107f,.108f})) return Air;
        return std::fabs(p.y)<.018f?TintB:p.x>.106f?MetalDark:TintA;
      }},
      {"wrist_part", "gravity rings", OnWrist, {-.11f,-.04f,-.11f}, {.11f,.22f,.11f}, [](Vec3 p) -> uint8_t {
        if (p.y<0 || p.y>.169f) return Air;
        bool ring=std::fmod(p.y,.071f)<.031f;
        return std::hypot(p.x,p.z)<(ring?.083f:.058f)?(ring?TintB:TintA):Air;
      }},
      {"waist_part", "orbit belt", OnWaist, {-.235f,-.26f,-.16f}, {.235f,.11f,.19f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        bool band=std::hypot(p.x/.18f,p.z/.132f)<1;
        if (ball(q,{.155f,0,.035f},{.061f,.064f,.083f})) return p.y>0?TintB:TintA;
        return band && std::fabs(p.y)<.046f ? (std::fabs(p.y)<.016f?TintB:TintA):Air;
      }},
      {"shin_part", "thruster boots", OnShin, {-.13f,-.36f,-.15f}, {.13f,.10f,.13f}, [](Vec3 p) -> uint8_t {
        if (std::hypot(p.x,p.z+.084f)<.053f && p.y<-.085f && p.y>-.352f) return p.y<-.3f?TintB:MetalDark;
        return p.y<-.052f && p.y>-.317f && std::hypot(p.x,p.z)<.083f ? (p.y<-.26f?TintB:TintA):Air;
      }},
      {"back_part", "twin tanks", OnBack, {-.7f,-.43f,-.25f}, {.7f,.61f,.012f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        if (seg(q,{.112f,-.21f,-.109f},{.112f,.177f,-.109f})<.091f)
          return std::fabs(p.y)<.037f?TintB:std::fabs(p.y)>.19f?MetalDark:TintA;
        return box(p,{0,0,-.05f},{.125f,.122f,.054f})?MetalDark:Air;
      }},
      // Switchyard
      {"headgear", "comms mask", OnHead, {-.17f,-.16f,-.17f}, {.17f,.20f,.17f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        if (box(q,{.099f,.01f,0},{.032f,.055f,.051f})) return q.x>.113f?TintB:TintA;
        if (p.x>0 && seg(p,{.108f,.03f,0},{.125f,.178f,-.034f})<.015f) return TintB;
        if (box(p,{0,-.055f,.102f},{.068f,.039f,.036f})) return q.x<.025f?MetalDark:TintA;
        return box(q,{.059f,-.042f,.114f},{.019f,.033f,.031f})?TintB:Air;
      }},
      {"shoulders_part", "rail plates", OnShoulder, {-.11f,-.11f,-.14f}, {.20f,.18f,.14f}, [](Vec3 p) -> uint8_t {
        for (int i=0;i<3;i++) if (box(p,{.02f+i*.031f,.062f-i*.04f,0},{.072f,.027f,.092f}))
          return p.x>.068f+i*.031f ? TintB:TintA;
        return Air;
      }},
      {"wrist_part", "line launchers", OnWrist, {-.11f,-.04f,-.11f}, {.11f,.22f,.11f}, [](Vec3 p) -> uint8_t {
        if (box(p,{.058f,.089f,0},{.038f,.113f,.052f})) return p.y<.012f?MetalDark:std::fabs(p.z)<.016f?TintB:TintA;
        return p.y>.012f && p.y<.15f && std::hypot(p.x,p.z)<.06f?MetalDark:Air;
      }},
      {"waist_part", "tool rig", OnWaist, {-.235f,-.26f,-.16f}, {.235f,.11f,.19f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        bool band=std::hypot(p.x/.18f,p.z/.132f)<1;
        if (box(q,{.142f,-.052f,.084f},{.052f,.096f,.061f})) return std::fabs(p.y+.038f)<.02f?TintB:TintA;
        if (box(p,{0,0,.129f},{.047f,.045f,.023f})) return Chrome;
        return band && std::fabs(p.y)<.04f?MetalDark:Air;
      }},
      {"shin_part", "track guards", OnShin, {-.13f,-.36f,-.15f}, {.13f,.10f,.13f}, [](Vec3 p) -> uint8_t {
        if (box(p,{0,-.133f,.061f},{.055f,.153f,.035f})) return std::fabs(p.x)<.017f?TintB:TintA;
        return std::hypot(p.x,p.z)<.083f && (std::fabs(p.y+.068f)<.026f || std::fabs(p.y+.24f)<.026f)?MetalDark:Air;
      }},
      {"back_part", "cable reels", OnBack, {-.7f,-.43f,-.25f}, {.7f,.61f,.012f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        float r=std::hypot(q.x-.139f,p.y);
        if (p.z<-.074f && p.z>-.205f && r<.135f) return r<.04f || r>.109f?TintB:MetalDark;
        return box(p,{0,0,-.05f},{.193f,.094f,.055f})?TintA:Air;
      }},
      // Night Garden
      {"headgear", "petal mask", OnHead, {-.17f,-.16f,-.17f}, {.17f,.20f,.17f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        if (cone(q,{.039f,.04f,.095f},{.146f,.147f,-.024f},.037f,.003f)) return q.x>.092f?TintB:TintA;
        return seg(q,{0,.022f,.113f},{.092f,-.047f,.063f})<.016f?TintB:Air;
      }},
      {"shoulders_part", "thorn petals", OnShoulder, {-.11f,-.11f,-.14f}, {.20f,.18f,.14f}, [](Vec3 p) -> uint8_t {
        for (int i=-1;i<=1;i++) if (cone(p,{.022f,0,0},{.124f,.145f-.04f*std::abs(i),i*.108f},.067f,.004f))
          return p.y>.079f ? TintB:TintA;
        return Air;
      }},
      {"wrist_part", "vine wraps", OnWrist, {-.11f,-.04f,-.11f}, {.11f,.22f,.11f}, [](Vec3 p) -> uint8_t {
        if (p.y<0 || p.y>.192f) return Air;
        float twist=std::cos(p.y*64+std::atan2(p.x,p.z));
        return std::hypot(p.x,p.z)<(twist>0?.073f:.055f)?(twist>0?TintB:TintA):Air;
      }},
      {"waist_part", "leaf sash", OnWaist, {-.235f,-.26f,-.16f}, {.235f,.11f,.19f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        bool band=std::hypot(p.x/.18f,p.z/.132f)<1;
        if (cone(p,{.118f,.025f,.103f},{.191f,-.232f,.125f},.058f,.01f)) return p.y<-.14f?TintB:TintA;
        return band && std::fabs(p.y+.02f-.29f*q.x)<.034f?TintB:Air;
      }},
      {"shin_part", "thorn boots", OnShin, {-.13f,-.36f,-.15f}, {.13f,.10f,.13f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        if (cone(p,{.049f,-.118f,0},{.117f,.071f,-.036f},.04f,.004f)) return TintB;
        return std::hypot(p.x,p.z)<.074f && p.y>-.307f && p.y<.039f-1.25f*q.x ? TintA:Air;
      }},
      {"back_part", "petal fan", OnBack, {-.7f,-.43f,-.25f}, {.7f,.61f,.012f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        for(int i=0;i<4;i++) {
          Vec3 tip{.255f+i*.132f,.49f-i*.219f,-.185f};
          if (cone(q,{.052f,0,-.06f},tip,.088f,.009f)) return q.x>tip.x*.71f?TintB:TintA;
        }
        return Air;
      }},
      // Breakwater
      {"headgear", "dive seal", OnHead, {-.18f,-.14f,-.15f}, {.18f,.21f,.17f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        if (box(q,{.045f,.008f,.107f},{.046f,.043f,.024f})) return std::fabs(p.y)<.026f?Glass:TintB;
        return ball(p,{0,-.055f,.105f},{.064f,.041f,.053f})?MetalDark:Air;
      }},
      {"shoulders_part", "reef shells", OnShoulder, {-.12f,-.14f,-.17f}, {.19f,.17f,.17f}, [](Vec3 p) -> uint8_t {
        return ball(p,{.04f,.02f,0},{.107f,.101f,.11f})?(std::sin(p.z*90)>.47f?TintB:TintA):Air;
      }, 0, 0, 1.22f},
      {"back_part", "sonar mast", OnBack, {-.51f,-.43f,-.28f}, {.51f,.59f,.035f}, [](Vec3 p) -> uint8_t {
        if (seg(p,{0,-.23f,-.09f},{0,.39f,-.09f})<.032f) return TintB;
        return box(p,{0,0,-.073f},{.123f,.18f,.08f})?TintA:std::hypot(p.x,p.y-.36f)<.12f && std::fabs(p.z+.09f)<.022f?TintA:Air;
      }},
      {"weapon", "tuning fork", InHand, {-.21f,-.66f,-.11f}, {.24f,.14f,.15f}, [](Vec3 p) -> uint8_t {
        if (p.y>-.282f && p.y<.106f && std::hypot(p.x,p.z)<.024f) return p.y<-.154f?TintB:MetalDark;
        Vec3 q=mirror(p);
        return p.y<-.26f && p.y>-.57f && std::hypot(q.x-.082f,p.z)<.027f?TintB:box(p,{0,-.265f,0},{.11f,.033f,.033f})?MetalDark:Air;
      }},
      {"offhand", "dive gauge", OffHand, {-.425f,-.39f,-.07f}, {.425f,.39f,.19f}, [](Vec3 p) -> uint8_t {
        float r=std::hypot(p.x,p.y); return r<.115f && p.z>.012f && p.z<.117f?(p.z<.08f?MetalDark:r>.08f?TintB:std::fabs(p.x-.5f*p.y)<.015f?Black:CyanGlow):Air;
      }},
      // Kiln Guard
      {"headgear", "kiln hood", OnHead, {-.18f,-.14f,-.15f}, {.18f,.21f,.17f}, [](Vec3 p) -> uint8_t {
        if (box(p,{0,.004f,.105f},{.096f,.081f,.044f})) return std::fabs(p.y-.017f)<.016f?LampGlow:TintA;
        return box(p,{0,.064f,0},{.11f,.07f,.11f})?MetalDark:Air;
      }},
      {"shoulders_part", "forge slabs", OnShoulder, {-.12f,-.14f,-.17f}, {.19f,.17f,.17f}, [](Vec3 p) -> uint8_t {
        return box(p,{.035f,.034f,0},{.097f,.073f,.105f})?(p.y>.073f && std::fabs(p.z)<.068f?TintB:MetalDark):Air;
      }, 0, 0, 1.22f},
      {"back_part", "flue pair", OnBack, {-.51f,-.43f,-.28f}, {.51f,.59f,.035f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        return std::hypot(q.x-.086f,p.z+.099f)<.067f && p.y<.36f && p.y>-.24f?(p.y>.29f?TintB:MetalDark):box(p,{0,0,-.037f},{.1f,.12f,.05f})?TintA:Air;
      }},
      {"weapon", "slag maul", InHand, {-.21f,-.66f,-.11f}, {.24f,.14f,.15f}, [](Vec3 p) -> uint8_t {
        if (p.y>-.282f && p.y<.106f && std::hypot(p.x,p.z)<.024f) return p.y<-.154f?TintB:MetalDark;
        Vec3 q=mirror(p);
        return box(p,{0,-.38f,0},{.167f,.094f,.082f})?(q.x>.116f?TintB:MetalDark):Air;
      }},
      {"offhand", "heat shield", OffHand, {-.425f,-.39f,-.07f}, {.425f,.39f,.19f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        return box(p,{0,0,.073f},{.205f,.284f,.042f})?(std::fabs(p.y)<.036f && q.x<.139f?Glass:q.x>.16f?TintB:MetalDark):Air;
      }},
      // Vesper Court
      {"headgear", "lace mask", OnHead, {-.18f,-.14f,-.15f}, {.18f,.21f,.17f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        return cone(q,{.043f,.012f,.112f},{.16f,.101f,.022f},.042f,.007f)?(q.x>.1f?TintB:TintA):Air;
      }},
      {"shoulders_part", "gilt fringe", OnShoulder, {-.12f,-.14f,-.17f}, {.19f,.17f,.17f}, [](Vec3 p) -> uint8_t {
        if (ball(p,{.03f,.05f,0},{.107f,.052f,.103f})) return TintB;
        return p.y<.051f && p.y>-.109f && std::hypot(p.x-.03f,p.z)<.098f && std::cos(95*p.z)>.05f?TintA:Air;
      }, 0, 0, 1.22f},
      {"back_part", "court collar", OnBack, {-.51f,-.43f,-.28f}, {.51f,.59f,.035f}, [](Vec3 p) -> uint8_t {
        float r=std::hypot(p.x,p.y); return p.y>-.082f && r<.39f && std::fabs(p.z+.08f+r*.12f)<.043f?(r>.345f?TintB:TintA):Air;
      }},
      {"weapon", "bell wand", InHand, {-.21f,-.66f,-.11f}, {.24f,.14f,.15f}, [](Vec3 p) -> uint8_t {
        if (p.y>-.282f && p.y<.106f && std::hypot(p.x,p.z)<.024f) return p.y<-.154f?TintB:MetalDark;
        return p.y<-.24f && p.y>-.43f && std::hypot(p.x,p.z)<.05f+(-p.y-.24f)*.34f?(p.y<-.395f?TintB:TintA):Air;
      }},
      {"offhand", "fold fan", OffHand, {-.425f,-.39f,-.07f}, {.425f,.39f,.19f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        float r=std::hypot(p.x,p.y+.156f); return r<.439f && p.y>-.124f+q.x*.42f && std::fabs(p.z-.094f)<.026f?(r>.39f || std::cos(23*std::atan2(p.x,p.y+.156f))>.68f?TintB:TintA):Air;
      }},
      // Dust Courier
      {"headgear", "trail wrap", OnHead, {-.18f,-.14f,-.15f}, {.18f,.21f,.17f}, [](Vec3 p) -> uint8_t {
        return H(p).d<.032f && H(p).d>-.018f && p.y<-.008f?(p.y<-.067f?TintA:TintB):Air;
      }},
      {"shoulders_part", "field rolls", OnShoulder, {-.12f,-.14f,-.17f}, {.19f,.17f,.17f}, [](Vec3 p) -> uint8_t {
        return seg(p,{.045f,.054f,-.104f},{.045f,.054f,.104f})<.055f?(std::fabs(p.z)>.045f?TintA:TintB):Air;
      }, 0, 0, 1.22f},
      {"back_part", "mail tubes", OnBack, {-.51f,-.43f,-.28f}, {.51f,.59f,.035f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        for(int i=0;i<3;i++) if(seg(p,{-.18f,.09f-i*.134f,-.098f},{.18f,.09f-i*.134f,-.098f})<.062f) return q.x>.144f?TintB:TintA;
        return Air;
      }},
      {"weapon", "trail hook", InHand, {-.21f,-.66f,-.11f}, {.24f,.14f,.15f}, [](Vec3 p) -> uint8_t {
        if (p.y>-.282f && p.y<.106f && std::hypot(p.x,p.z)<.024f) return p.y<-.154f?TintB:MetalDark;
        return seg(p,{0,-.29f,0},{.142f,-.399f,0})<.032f || seg(p,{.142f,-.399f,0},{.177f,-.27f,0})<.029f?Chrome:Air;
      }},
      {"offhand", "map case", OffHand, {-.425f,-.39f,-.07f}, {.425f,.39f,.19f}, [](Vec3 p) -> uint8_t {
        return box(p,{0,0,.064f},{.119f,.165f,.052f})?(std::fabs(p.y)<.024f?TintB:WoodDark):Air;
      }},
      // Ashen Order
      {"headgear", "gate helm", OnHead, {-.18f,-.14f,-.15f}, {.18f,.21f,.17f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        if(H(p).d>.03f || H(p).d<-.023f) return Air;
        return std::fabs(p.y-.011f)<.014f && q.x>.018f?Air:q.x<.018f?TintB:MetalDark;
      }},
      {"shoulders_part", "scale lames", OnShoulder, {-.12f,-.14f,-.17f}, {.19f,.17f,.17f}, [](Vec3 p) -> uint8_t {
        for(int i=0;i<3;i++) if(ball(p,{.02f+.024f*i,.057f-.06f*i,0},{.082f,.061f,.115f})) return std::fabs(p.z)>.084f?TintB:TintA;
        return Air;
      }, 0, 0, 1.22f},
      {"back_part", "watch pennant", OnBack, {-.51f,-.43f,-.28f}, {.51f,.59f,.035f}, [](Vec3 p) -> uint8_t {
        if(seg(p,{0,-.22f,-.084f},{0,.534f,-.084f})<.025f) return TintB;
        return p.x>0 && p.x<.33f && p.y>.30f+.21f*p.x && p.y<.51f && std::fabs(p.z+.09f+.042f*std::sin(17*p.x))<.023f?TintA:Air;
      }},
      {"weapon", "cleaver", InHand, {-.21f,-.66f,-.11f}, {.24f,.14f,.15f}, [](Vec3 p) -> uint8_t {
        if (p.y>-.282f && p.y<.106f && std::hypot(p.x,p.z)<.024f) return p.y<-.154f?TintB:MetalDark;
        Vec3 q=mirror(p);
        return p.y<-.22f && p.y>-.63f && std::fabs(p.z)<.036f && q.x<.085f?(q.x>.049f?Chrome:TintA):Air;
      }},
      {"offhand", "gate shield", OffHand, {-.425f,-.39f,-.07f}, {.425f,.39f,.19f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        return q.x<.231f && std::fabs(p.y)<.35f-q.x*.37f && std::fabs(p.z-.083f)<.032f?(q.x<.034f || std::fabs(p.y)>.239f?TintB:TintA):Air;
      }},
      // Cold Front
      {"headgear", "snow lens", OnHead, {-.18f,-.14f,-.15f}, {.18f,.21f,.17f}, [](Vec3 p) -> uint8_t {
        return box(p,{0,.014f,.094f},{.108f,.041f,.036f})?(std::fabs(p.y-.014f)<.023f?CyanGlow:TintA):Air;
      }},
      {"shoulders_part", "ice drifts", OnShoulder, {-.12f,-.14f,-.17f}, {.19f,.17f,.17f}, [](Vec3 p) -> uint8_t {
        return ball(p,{.024f,.026f,0},{.124f,.074f,.116f})?(p.y>.026f?White:TintA):Air;
      }, 0, 0, 1.22f},
      {"back_part", "ice cluster", OnBack, {-.51f,-.43f,-.28f}, {.51f,.59f,.035f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        for(int i=0;i<3;i++) if(cone(q,{.046f,-.17f,-.08f},{.09f+.126f*i,.51f-.145f*i,-.16f},.074f,.006f)) return p.y>.12f?TintB:TintA;
        return Air;
      }},
      {"weapon", "frost pick", InHand, {-.21f,-.66f,-.11f}, {.24f,.14f,.15f}, [](Vec3 p) -> uint8_t {
        if (p.y>-.282f && p.y<.106f && std::hypot(p.x,p.z)<.024f) return p.y<-.154f?TintB:MetalDark;
        return cone(p,{-.092f,-.354f,0},{.21f,-.267f,0},.062f,.008f)?Chrome:Air;
      }},
      {"offhand", "facet shield", OffHand, {-.425f,-.39f,-.07f}, {.425f,.39f,.19f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        return q.x+std::fabs(p.y)*.61f<.223f && std::fabs(p.z-.071f)<.046f?(p.y>p.x?TintB:TintA):Air;
      }},
      // Signal Crew
      {"headgear", "array band", OnHead, {-.18f,-.14f,-.15f}, {.18f,.21f,.17f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        if(seg(p,{-.108f,.02f,0},{-.126f,.186f,.01f})<.016f) return TintB;
        return ball(q,{.091f,.005f,0},{.042f,.064f,.063f})?MetalDark:Air;
      }},
      {"shoulders_part", "relay boxes", OnShoulder, {-.12f,-.14f,-.17f}, {.19f,.17f,.17f}, [](Vec3 p) -> uint8_t {
        return box(p,{.025f,.04f,0},{.088f,.059f,.107f})?(std::fabs(p.z)>.079f?TintB:TintA):Air;
      }, 0, 0, 1.22f},
      {"back_part", "radio array", OnBack, {-.51f,-.43f,-.28f}, {.51f,.59f,.035f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        if(box(p,{0,-.037f,-.081f},{.17f,.223f,.093f})) return p.y>.09f?MetalDark:TintA;
        return seg(q,{.126f,.141f,-.121f},{.185f,.55f,-.134f})<.024f?TintB:Air;
      }},
      {"weapon", "pulse meter", InHand, {-.21f,-.66f,-.11f}, {.24f,.14f,.15f}, [](Vec3 p) -> uint8_t {
        if (p.y>-.282f && p.y<.106f && std::hypot(p.x,p.z)<.024f) return p.y<-.154f?TintB:MetalDark;
        if(box(p,{0,-.225f,.04f},{.066f,.083f,.084f})) return p.z>.082f?CyanGlow:MetalDark;
        return Air;
      }},
      {"offhand", "wrist scope", OffHand, {-.425f,-.39f,-.07f}, {.425f,.39f,.19f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        return box(p,{0,0,.084f},{.104f,.121f,.063f})?(p.z>.11f && q.x<.074f?CyanGlow:TintA):Air;
      }},
      // Red Circus
      {"headgear", "stage mask", OnHead, {-.18f,-.14f,-.15f}, {.18f,.21f,.17f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        return ball(q,{.052f,.015f,.092f},{.057f,.042f,.028f})?(q.x>.068f?TintB:TintA):Air;
      }},
      {"shoulders_part", "ruff fans", OnShoulder, {-.12f,-.14f,-.17f}, {.19f,.17f,.17f}, [](Vec3 p) -> uint8_t {
        for(int i=-2;i<=2;i++) if(ball(p,{.064f,.048f-.009f*i*i,i*.042f},{.092f,.057f,.028f})) return i%2?TintA:TintB;
        return Air;
      }, 0, 0, 1.22f},
      {"back_part", "silk loops", OnBack, {-.51f,-.43f,-.28f}, {.51f,.59f,.035f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        return std::fabs(std::hypot(q.x-.209f,p.y)-.203f)<.035f && std::fabs(p.z+.079f)<.03f?(p.y<0?TintA:TintB):Air;
      }},
      {"weapon", "ring baton", InHand, {-.21f,-.66f,-.11f}, {.24f,.14f,.15f}, [](Vec3 p) -> uint8_t {
        if (p.y>-.282f && p.y<.106f && std::hypot(p.x,p.z)<.024f) return p.y<-.154f?TintB:MetalDark;
        return std::fabs(std::hypot(p.x,p.y+.399f)-.144f)<.034f && std::fabs(p.z)<.03f?TintB:Air;
      }},
      {"offhand", "triple rings", OffHand, {-.425f,-.39f,-.07f}, {.425f,.39f,.19f}, [](Vec3 p) -> uint8_t {
        for(int i=-1;i<=1;i++) if(std::fabs(std::hypot(p.x-.118f*i,p.y)-.109f)<.024f && std::fabs(p.z-.088f-.03f*i)<.026f) return i?TintB:TintA;
        return Air;
      }},
      // Afterimage
      {"headgear", "slip visor", OnHead, {-.18f,-.14f,-.15f}, {.18f,.21f,.17f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        return seg(q,{0,0,.112f},{.109f,.042f,-.045f})<.025f?(q.x<.076f?TintB:TintA):Air;
      }},
      {"shoulders_part", "slip fins", OnShoulder, {-.12f,-.14f,-.17f}, {.19f,.17f,.17f}, [](Vec3 p) -> uint8_t {
        return cone(p,{.033f,.017f,.023f},{.154f,.141f,-.137f},.074f,.007f)?(p.x>.107f?TintB:TintA):Air;
      }, 0, 0, 1.22f},
      {"back_part", "tail vanes", OnBack, {-.51f,-.43f,-.28f}, {.51f,.59f,.035f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        for(int i=-1;i<=1;i++) if(cone(q,{.101f,0,-.054f},{.443f,.28f*i,-.236f},.063f,.009f)) return i?TintA:TintB;
        return Air;
      }},
      {"weapon", "arc rod", InHand, {-.21f,-.66f,-.11f}, {.24f,.14f,.15f}, [](Vec3 p) -> uint8_t {
        if (p.y>-.282f && p.y<.106f && std::hypot(p.x,p.z)<.024f) return p.y<-.154f?TintB:MetalDark;
        return cone(p,{0,-.24f,0},{.138f,-.572f,0},.05f,.016f)?CyanGlow:Air;
      }},
      {"offhand", "vector buckler", OffHand, {-.425f,-.39f,-.07f}, {.425f,.39f,.19f}, [](Vec3 p) -> uint8_t {
        float r=std::hypot(p.x,p.y); return r<.217f && std::fabs(p.z-.078f)<.034f?(std::sin(3*std::atan2(p.y,p.x)+12*r)>.26f?TintB:TintA):Air;
      }},
      // Stone Choir
      {"headgear", "stone brow", OnHead, {-.18f,-.14f,-.15f}, {.18f,.21f,.17f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        return ball(q,{.042f,.057f,.084f},{.064f,.04f,.045f})?(q.x<.026f?TintB:TintA):Air;
      }},
      {"shoulders_part", "basalt caps", OnShoulder, {-.12f,-.14f,-.17f}, {.19f,.17f,.17f}, [](Vec3 p) -> uint8_t {
        return std::fabs(p.x-.044f)+std::fabs(p.z)+std::fabs(p.y-.032f)<.171f?(p.y>.1f?TintB:TintA):Air;
      }, 0, 0, 1.22f},
      {"back_part", "monoliths", OnBack, {-.51f,-.43f,-.28f}, {.51f,.59f,.035f}, [](Vec3 p) -> uint8_t {
        for(int i=-1;i<=1;i++) if(box(p,{.129f*i,0,-.091f},{.061f,.39f-.11f*std::abs(i),.08f})) return std::fabs(p.y)<.038f?TintB:TintA;
        return Air;
      }},
      {"weapon", "stone chisel", InHand, {-.21f,-.66f,-.11f}, {.24f,.14f,.15f}, [](Vec3 p) -> uint8_t {
        if (p.y>-.282f && p.y<.106f && std::hypot(p.x,p.z)<.024f) return p.y<-.154f?TintB:MetalDark;
        Vec3 q=mirror(p);
        return std::fabs(p.z)<.051f && p.y<-.18f && p.y>-.465f && q.x<.046f-.064f*p.y?(p.y<-.39f?Chrome:TintA):Air;
      }},
      {"offhand", "geode", OffHand, {-.425f,-.39f,-.07f}, {.425f,.39f,.19f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        float r=q.x+std::fabs(p.y)*.74f+std::fabs(p.z-.068f); return r<.241f?(r>.193f?TintA:TintB):Air;
      }},
      // ---- Mantles ----
      // Night Orchard
      {"headgear", "bud crown", OnHead, {-.19f,-.16f,-.17f}, {.19f,.29f,.17f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        if (ball(p,{0,.046f,.11f},{.039f,.074f,.03f})) return TintB;
        if (cone(q,{.084f,.006f,.045f},{.165f,.24f,-.098f},.055f,.006f)) return p.y>.172f?TintB:TintA;
        return ball(p,{0,.047f,0},{.113f,.059f,.123f})?TintA:Air;
      }},
      {"shoulders_part", "seed pods", OnShoulder, {-.12f,-.14f,-.17f}, {.21f,.21f,.17f}, [](Vec3 p) -> uint8_t {
        if (ball(p,{.042f,.02f,0},{.112f,.082f,.115f})) return p.y<0?TintB:TintA;
        for (int i=-1;i<=1;i++)
          if (ball(p,{.112f,.087f-.024f*std::abs(i),.072f*i},{.055f,.082f,.046f})) return p.y>.12f?TintB:TintA;
        return Air;
      }, 0, 0, 1.22f},
      {"wrist_part", "vine cuffs", OnWrist, {-.13f,-.04f,-.11f}, {.13f,.22f,.11f}, [](Vec3 p) -> uint8_t {
        if (cone(p,{.048f,.044f,0},{.116f,.20f,-.032f},.041f,.004f)) return TintB;
        return std::hypot(p.x,p.z)<.074f && std::fabs(p.y-.073f)<.062f ? (p.y<.037f?TintB:TintA):Air;
      }},
      {"waist_part", "berry band", OnWaist, {-.235f,-.26f,-.16f}, {.235f,.11f,.19f}, [](Vec3 p) -> uint8_t {
        Vec3 q=mirror(p);
        if (ball(q,{.064f,-.018f,.133f},{.042f,.049f,.045f}) || ball(q,{.157f,-.034f,.08f},{.036f,.046f,.038f})) return TintB;
        return std::hypot(p.x/.19f,p.z/.14f)<1 && std::fabs(p.y)<.038f?TintA:Air;
      }},
      {"shin_part", "leaf greaves", OnShin, {-.14f,-.36f,-.15f}, {.14f,.10f,.16f}, [](Vec3 p) -> uint8_t {
        if (ball(p,{0,-.14f,.063f},{.083f,.173f,.049f})) return std::fabs(p.x)<.017f?TintB:TintA;
        return cone(p,{.046f,-.21f,0},{.13f,.067f,-.074f},.049f,.008f)?TintA:Air;
      }},
      // Jet Kiln
      {"headgear", "furnace helm", OnHead, {-.17f,-.16f,-.17f}, {.17f,.24f,.17f}, [](Vec3 p) -> uint8_t {
        if (box(p,{0,.01f,.116f},{.105f,.023f,.026f})) return TintB;
        if (box(p,{0,-.05f,.113f},{.08f,.04f,.021f})) return std::cos(p.x*112)>.2f?MetalDark:TintA;
        if (box(p,{0,.13f,0},{.024f,.088f,.087f})) return p.y>.18f?TintB:MetalDark;
        return box(p,{0,.021f,0},{.113f,.115f,.113f})?TintA:Air;
      }},
      {"shoulders_part", "fan housings", OnShoulder, {-.12f,-.14f,-.17f}, {.22f,.2f,.17f}, [](Vec3 p) -> uint8_t {
        float r=std::hypot(p.x-.065f,p.y-.02f);
        if (r<.087f && p.z>.084f && p.z<.128f) return r>.06f || r<.023f?TintB:MetalDark;
        return box(p,{.063f,.018f,0},{.129f,.103f,.102f})?TintA:Air;
      }, 0, 0, 1.22f},
      {"wrist_part", "vent cuffs", OnWrist, {-.13f,-.04f,-.11f}, {.13f,.22f,.11f}, [](Vec3 p) -> uint8_t {
        if (box(p,{.075f,.087f,0},{.038f,.103f,.064f})) return std::cos(p.y*100)>.3f?TintB:MetalDark;
        return box(p,{0,.084f,0},{.064f,.073f,.069f})?TintA:Air;
      }},
      {"waist_part", "flywheel", OnWaist, {-.235f,-.26f,-.16f}, {.235f,.11f,.19f}, [](Vec3 p) -> uint8_t {
        float r=std::hypot(p.x,p.y);
        if (p.z>.105f && p.z<.18f && r<.078f) return r>.047f?TintB:MetalDark;
        return box(p,{0,0,0},{.181f,.037f,.134f})?TintA:Air;
      }},
      {"shin_part", "ram boots", OnShin, {-.13f,-.36f,-.15f}, {.13f,.10f,.15f}, [](Vec3 p) -> uint8_t {
        if (box(p,{0,-.135f,.06f},{.078f,.16f,.052f})) return p.y>-.06f || p.y<-.26f?TintB:TintA;
        return seg(p,{.083f,-.296f,0},{.083f,-.024f,0})<.031f?Steel:Air;
      }},
      {"weapon", "reed sabre", InHand, {-.22f,-.89f,-.16f}, {.22f,.14f,.16f}, [](Vec3 p) -> uint8_t {
        if (p.y>-.29f && p.y<.12f && std::hypot(p.x,p.z)<.029f) return MetalDark;
        if (p.y>-.094f) return Air;
        const float x=std::fabs(p.x);
        const float z=std::fabs(p.z);
        if (box(p,{0,-.105f,0},{.14f,.023f,.035f})) return TintB;
        return z<.021f && x<.056f*clamp01((p.y+.766f)*6) ? (x<.019f?TintA:Chrome):Air;
      }},
      {"offhand", "spire shield", OffHand, {-.31f,-.38f,-.04f}, {.31f,.38f,.15f}, [](Vec3 p) -> uint8_t {
        if (p.z<-.01f || p.z>.112f) return Air;
        const float x=std::fabs(p.x);
        const float y=std::fabs(p.y);
        if (x+.6f*y>.29f || y>.36f) return Air;
        return x+.6f*y>.24f || x<.029f ? TintB : TintA;
      }},
      {"weapon", "signal paddle", InHand, {-.22f,-.89f,-.16f}, {.22f,.14f,.16f}, [](Vec3 p) -> uint8_t {
        if (p.y>-.29f && p.y<.12f && std::hypot(p.x,p.z)<.029f) return MetalDark;
        if (p.y>-.094f) return Air;
        const float x=std::fabs(p.x);
        const float y=std::fabs(p.y);
        if (box(p,{0,-.39f,0},{.15f,.156f,.034f})) return x<.032f || y<.28f ? TintB:TintA;
        return Air;
      }},
      {"offhand", "lap clock", OffHand, {-.31f,-.38f,-.04f}, {.31f,.38f,.15f}, [](Vec3 p) -> uint8_t {
        if (p.z<-.01f || p.z>.112f) return Air;
        const float x=std::fabs(p.x);
        const float r=std::hypot(p.x,p.y);
        if (r>.239f) return Air;
        return r>.20f || seg(p,{0,0,p.z},{.09f,-.13f,p.z})<.02f || (x<.018f && p.y>0)?TintB:TintA;
      }},
      {"weapon", "split lance", InHand, {-.22f,-.89f,-.16f}, {.22f,.14f,.16f}, [](Vec3 p) -> uint8_t {
        if (p.y>-.29f && p.y<.12f && std::hypot(p.x,p.z)<.029f) return MetalDark;
        if (p.y>-.094f) return Air;
        const float x=std::fabs(p.x);
        const float y=std::fabs(p.y);
        const float z=std::fabs(p.z);
        if (seg(mirror(p),{0,-.32f,0},{.11f,-.728f,0})<.029f) return TintB;
        return y<.45f && x<.04f && z<.04f ? Steel:Air;
      }},
      {"offhand", "vent plate", OffHand, {-.31f,-.38f,-.04f}, {.31f,.38f,.15f}, [](Vec3 p) -> uint8_t {
        if (p.z<-.01f || p.z>.112f) return Air;
        const float x=std::fabs(p.x);
        const float y=std::fabs(p.y);
        if (x>.23f || y>.285f) return Air;
        if (x>.19f || y>.25f) return TintB;
        return x<.045f || std::cos(p.y*62)>.1f ? TintA:Air;
      }},
      {"weapon", "beacon staff", InHand, {-.22f,-.89f,-.16f}, {.22f,.14f,.16f}, [](Vec3 p) -> uint8_t {
        if (p.y>-.29f && p.y<.12f && std::hypot(p.x,p.z)<.029f) return MetalDark;
        if (p.y>-.094f) return Air;
        const float x=std::fabs(p.x);
        const float y=std::fabs(p.y);
        if (ball(p,{0,-.62f,0},{.093f,.128f,.093f})) return TintB;
        if (y>.46f && y<.78f && std::hypot(p.x,p.z)<.132f && (y>.72f || y<.51f || x<.018f)) return TintA;
        return y<.49f && std::hypot(p.x,p.z)<.032f ? MetalDark:Air;
      }},
      {"offhand", "cage lamp", OffHand, {-.31f,-.38f,-.04f}, {.31f,.38f,.15f}, [](Vec3 p) -> uint8_t {
        if (p.z<-.01f || p.z>.112f) return Air;
        const float x=std::fabs(p.x);
        const float y=std::fabs(p.y);
        if (x+.5f*y>.21f || y>.224f) return Air;
        return x<.026f || x+.5f*y>.17f || y>.17f ? MetalDark:TintB;
      }},
      {"weapon", "bud wand", InHand, {-.22f,-.89f,-.16f}, {.22f,.14f,.16f}, [](Vec3 p) -> uint8_t {
        if (p.y>-.29f && p.y<.12f && std::hypot(p.x,p.z)<.029f) return MetalDark;
        if (p.y>-.094f) return Air;
        if (ball(p,{0,-.44f,0},{.073f,.165f,.073f})) return TintB;
        return seg(mirror(p),{0,-.29f,0},{.139f,-.47f,0})<.046f ? TintA:Air;
      }},
      {"offhand", "petal guard", OffHand, {-.31f,-.38f,-.04f}, {.31f,.38f,.15f}, [](Vec3 p) -> uint8_t {
        if (p.z<-.01f || p.z>.112f) return Air;
        const float r=std::hypot(p.x,p.y);
        if (r<.072f) return TintB;
        return r<.212f+.058f*std::cos(6*std::atan2(p.y,p.x)) ? (r>.17f?TintA:TintB):Air;
      }},
      {"weapon", "weather vane", InHand, {-.22f,-.89f,-.16f}, {.22f,.14f,.16f}, [](Vec3 p) -> uint8_t {
        if (p.y>-.29f && p.y<.12f && std::hypot(p.x,p.z)<.029f) return MetalDark;
        if (p.y>-.094f) return Air;
        const float x=std::fabs(p.x);
        const float y=std::fabs(p.y);
        const float z=std::fabs(p.z);
        if (y<.71f && std::hypot(p.x,p.z)<.024f) return MetalDark;
        if (y>.465f && y<.62f && z<.027f) return p.x>0 ? (x<.19f-std::fabs(y-.54f)?TintB:Air) : (x<.18f?TintA:Air);
        return Air;
      }},
      {"offhand", "wind rose", OffHand, {-.31f,-.38f,-.04f}, {.31f,.38f,.15f}, [](Vec3 p) -> uint8_t {
        if (p.z<-.01f || p.z>.112f) return Air;
        const float x=std::fabs(p.x);
        const float y=std::fabs(p.y);
        const float r=std::hypot(p.x,p.y);
        if (r>.22f && r<.253f) return TintA;
        return std::max(x,y)+3*std::min(x,y)<.25f ? TintB:Air;
      }},
      {"weapon", "vault key", InHand, {-.22f,-.89f,-.16f}, {.22f,.14f,.16f}, [](Vec3 p) -> uint8_t {
        if (p.y>-.29f && p.y<.12f && std::hypot(p.x,p.z)<.029f) return MetalDark;
        if (p.y>-.094f) return Air;
        const float x=std::fabs(p.x);
        const float y=std::fabs(p.y);
        const float z=std::fabs(p.z);
        if (z>.037f) return Air;
        if (std::fabs(std::hypot(p.x,p.y+.23f)-.105f)<.03f) return TintA;
        return (x<.032f && y>.32f && y<.68f) || (p.x>0 && x<.132f && (std::fabs(y-.61f)<.033f || std::fabs(y-.48f)<.03f))?TintB:Air;
      }},
      {"offhand", "ledger", OffHand, {-.31f,-.38f,-.04f}, {.31f,.38f,.15f}, [](Vec3 p) -> uint8_t {
        if (p.z<-.01f || p.z>.112f) return Air;
        const float x=std::fabs(p.x);
        const float y=std::fabs(p.y);
        if (x>.168f || y>.232f) return Air;
        return p.x<-.113f || y>.18f || x+y<.086f ? TintB:TintA;
      }},
      {"weapon", "prism pike", InHand, {-.22f,-.89f,-.16f}, {.22f,.14f,.16f}, [](Vec3 p) -> uint8_t {
        if (p.y>-.29f && p.y<.12f && std::hypot(p.x,p.z)<.029f) return MetalDark;
        if (p.y>-.094f) return Air;
        const float x=std::fabs(p.x);
        const float y=std::fabs(p.y);
        const float z=std::fabs(p.z);
        if (x+z<.123f-.62f*std::fabs(y-.58f)) return x>.054f?TintA:TintB;
        return y<.45f && std::hypot(p.x,p.z)<.029f?Chrome:Air;
      }},
      {"offhand", "shard bank", OffHand, {-.31f,-.38f,-.04f}, {.31f,.38f,.15f}, [](Vec3 p) -> uint8_t {
        if (p.z<-.01f || p.z>.112f) return Air;
        const float x=std::fabs(p.x);
        const float y=std::fabs(p.y);
        if (x>.20f) return Air;
        return y<.32f-.6f*x-2*std::fabs(std::remainder(p.x,.112f)) ? (y>.107f?TintB:TintA):Air;
      }},
      {"weapon", "crescent crook", InHand, {-.22f,-.89f,-.16f}, {.22f,.14f,.16f}, [](Vec3 p) -> uint8_t {
        if (p.y>-.29f && p.y<.12f && std::hypot(p.x,p.z)<.029f) return MetalDark;
        if (p.y>-.094f) return Air;
        const float y=std::fabs(p.y);
        const float z=std::fabs(p.z);
        if (y<.54f && std::hypot(p.x,p.z)<.023f) return TintA;
        return z<.033f && std::hypot(p.x,p.y+.65f)<.16f && std::hypot(p.x-.074f,p.y+.70f)>.135f ? TintB:Air;
      }},
      {"offhand", "orbit ring", OffHand, {-.31f,-.38f,-.04f}, {.31f,.38f,.15f}, [](Vec3 p) -> uint8_t {
        if (p.z<-.01f || p.z>.112f) return Air;
        const float r=std::hypot(p.x,p.y);
        if (r<.081f || std::fabs(r-.241f)<.019f) return TintB;
        return std::fabs(p.x+p.y)<.04f && r<.25f ? TintA:Air;
      }},
      {"weapon", "flare torch", InHand, {-.22f,-.89f,-.16f}, {.22f,.14f,.16f}, [](Vec3 p) -> uint8_t {
        if (p.y>-.29f && p.y<.12f && std::hypot(p.x,p.z)<.029f) return MetalDark;
        if (p.y>-.094f) return Air;
        const float x=std::fabs(p.x);
        const float y=std::fabs(p.y);
        const float z=std::fabs(p.z);
        if (y>.36f && y<.74f && x+z<.19f-.39f*(y-.36f)) return TintB;
        return y<.4f && std::hypot(p.x,p.z)<.028f+.21f*y?TintA:Air;
      }},
      {"offhand", "exhaust coil", OffHand, {-.31f,-.38f,-.04f}, {.31f,.38f,.15f}, [](Vec3 p) -> uint8_t {
        if (p.z<-.01f || p.z>.112f) return Air;
        const float r=std::hypot(p.x,p.y);
        if (r>.208f) return Air;
        return std::cos(r*72)>.1f ? TintB:MetalDark;
      }},
      // ---- hair ----
      {"hair_style", "short", OnHead, kHairLo, kHairHi, [](Vec3 p) { H h(p); return A(h.scalp(.012f + .012f * h.grain)); }},
      {"hair_style", "crew cut", OnHead, kHairLo, kHairHi, [](Vec3 p) { H h(p); return A(h.scalp(h.up > .9f ? .022f : .006f)); }},
      {"hair_style", "side part", OnHead, kHairLo, kHairHi, [](Vec3 p) { H h(p); const float over = clamp01((p.x + .03f) * 9); return A(h.scalp(p.x > .034f && p.x < .042f ? .004f : p.x > .034f ? .012f : .018f + .024f * (1 - over) * clamp01(h.up * 2 - 1))); }},
      {"hair_style", "quiff", OnHead, kHairLo, kHairHi, [](Vec3 p) { H h(p); const float f = clamp01((p.z - .02f) * 14) * clamp01((h.up - .78f) * 6) * clamp01((.062f - h.side) * 40); return A(h.scalp(.010f + f * (.05f + .02f * h.grain))); }},
      {"hair_style", "slicked back", OnHead, kHairLo, kHairHi, [](Vec3 p) { H h(p); return A(h.scalp(.011f + .006f * wave(p.x * 260)) || (h.curtain(.016f, -.13f, .7f) && h.up < .2f)); }},
      {"hair_style", "spiky", OnHead, {-.26f, -.2f, -.28f}, {.26f, .32f, .24f}, [](Vec3 p) { H h(p); const float a = std::atan2(p.x, p.z) * 5.1f, s = wave(a + h.up * 5) * wave(h.up * 17 + a * .4f); return A(h.up > h.line() - .03f && h.d > -.02f && h.d < .016f + .085f * std::pow(std::max(0.f, s), 1.4f) * clamp01(h.up * 2 - .5f)); }},
      {"hair_style", "swept", OnHead, {-.24f, -.2f, -.3f}, {.24f, .28f, .2f}, [](Vec3 p) { H h(p); return A(h.scalp(.014f + .05f * clamp01(h.turn * 1.6f - .3f) * clamp01(h.up * 1.7f - .5f) * (.6f + .7f * std::fabs(wave(p.x * 55))))); }},
      {"hair_style", "mohawk", OnHead, {-.2f, -.2f, -.26f}, {.2f, .34f, .24f}, [](Vec3 p) { H h(p); return A((h.scalp(.004f)) || (h.side < .016f && h.d > -.02f && h.up > .30f && (h.turn > .5f || h.up > .82f) && h.d < .085f + .02f * wave(std::atan2(p.y, p.z) * 16))); }},
      {"hair_style", "curls", OnHead, {-.22f, -.24f, -.22f}, {.22f, .28f, .22f}, [](Vec3 p) { H h(p); const float b = wave(p.x * 120) * wave(p.y * 120) * wave(p.z * 120); return A(h.up > h.line() - .14f * float(h.turn > .45f) && h.d > -.02f && h.d < .030f + .016f * b); }},
      {"hair_style", "big", OnHead, {-.3f, -.28f, -.3f}, {.3f, .36f, .26f}, [](Vec3 p) { H h(p); return A(h.up > h.line() - .25f * clamp01(h.turn * 3 - 1.1f) && h.d > -.02f && h.d < .085f + .022f * h.grain && !(h.turn < .28f && h.up < .86f)); }},
      {"hair_style", "bob", OnHead, kHairLo, kHairHi, [](Vec3 p) { H h(p); return A(h.scalp(.020f + .004f * h.grain) || h.curtain(.022f, -.085f, .37f) || (h.turn < .26f && h.up > .74f && h.d > 0 && h.d < .014f)); }},
      {"hair_style", "long", OnHead, kLongLo, kHairHi, [](Vec3 p) { H h(p); return A(h.scalp(.018f + .006f * h.grain) || h.curtain(.020f, -.12f, .40f) || (p.y <= -.08f && p.y > -.40f + .05f * std::fabs(wave(p.x * 40)) && std::fabs(p.x) < .105f - std::max(0.f, -.25f - p.y) * .3f && std::fabs(p.z + .105f + .02f * wave(p.y * 11)) < .024f)); }},
      {"hair_style", "wavy", OnHead, kLongLo, kHairHi, [](Vec3 p) { H h(p); const float w = .016f * wave(p.y * 46 + h.side * 20); return A(h.scalp(.024f + .010f * h.grain) || h.curtain(.032f + w, -.16f, .36f) || (p.y <= -.1f && p.y > -.34f && std::fabs(p.x) < .125f + w && std::fabs(p.z + .10f) < .032f + w * .5f)); }},
      {"hair_style", "ponytail", OnHead, kLongLo, {.2f, .26f, .2f}, [](Vec3 p) { H h(p); return uint8_t(ball(p, {0, .055f, -.125f}, {.022f, .022f, .018f}) ? TintB : A(h.scalp(.011f) || cone(p, {0, .07f, -.13f}, {0, -.02f, -.20f}, .026f, .034f) || cone(p, {0, -.02f, -.20f}, {0, -.27f, -.18f}, .034f, .010f))); }},
      {"hair_style", "twin tails", OnHead, {-.3f, -.44f, -.24f}, {.3f, .28f, .2f}, [](Vec3 p) { H h(p); const Vec3 q = mirror(p); return uint8_t(ball(q, {.085f, .075f, -.05f}, {.02f, .02f, .02f}) ? TintB : A(h.scalp(.012f) || cone(q, {.1f, .08f, -.055f}, {.17f, .02f, -.08f}, .024f, .036f) || cone(q, {.17f, .02f, -.08f}, {.19f, -.34f, -.07f}, .036f, .008f))); }},
      {"hair_style", "bun", OnHead, {-.2f, -.2f, -.26f}, {.2f, .28f, .2f}, [](Vec3 p) { H h(p); return uint8_t(seg(p, {-.05f, .12f, -.11f}, {.06f, .16f, -.10f}) < .005f ? TintB : A(h.scalp(.010f) || ball(p, {0, .13f, -.10f}, {.05f, .046f, .05f}))); }},
      {"hair_style", "braids", OnHead, {-.2f, -.5f, -.22f}, {.2f, .26f, .2f}, [](Vec3 p) { H h(p); const Vec3 q = mirror(p); const float r = .019f + .006f * std::fabs(wave(p.y * 75)); return uint8_t(q.x > .05f && p.y < -.36f && p.y > -.385f && seg(q, {.095f, -.05f, -.02f}, {.10f, -.42f, .045f}) < .022f ? TintB : A(h.scalp(h.side < .003f ? .002f : .011f + .004f * wave(h.turn * 60)) || seg(q, {.088f, .0f, -.045f}, {.095f, -.08f, -.01f}) < r || seg(q, {.095f, -.08f, -.01f}, {.10f, -.41f, .045f}) < r)); }},
      {"hair_style", "locs", OnHead, {-.24f, -.38f, -.28f}, {.24f, .28f, .2f}, [](Vec3 p) { H h(p); const float a = std::atan2(p.x, p.z + .01f), k = wave(a * 13), low = -.22f - .07f * hash2f(int(std::floor(a * 13 / kTau + 20)), 4); return A(h.scalp(.018f + .010f * k) || (h.turn > .40f && p.y < .05f && p.y > low && k > -.15f && std::fabs(std::hypot(p.x / .1f, (p.z + .015f) / .115f) - 1.02f - std::max(0.f, -p.y) * .9f) < .16f)); }},
      {"hair_style", "topknot", OnHead, {-.2f, -.2f, -.26f}, {.2f, .32f, .2f}, [](Vec3 p) { H h(p); return uint8_t(ball(p, {0, .125f, -.055f}, {.017f, .012f, .017f}) ? TintB : A((h.scalp(.008f) && h.up > .62f) || cone(p, {0, .12f, -.055f}, {0, .18f, -.07f}, .014f, .032f) || cone(p, {0, .18f, -.07f}, {0, .15f, -.15f}, .030f, .008f))); }},
      {"hair_style", "fire", OnHead, {-.22f, -.16f, -.26f}, {.22f, .42f, .22f}, [](Vec3 p) { H h(p); const float n = valueNoise(p.x * 30 + 9, p.z * 30 + p.y * 9, 5), top = .05f + .24f * n * clamp01(1 - h.side * 5); return uint8_t(h.up > h.line() && h.d > -.02f && (h.d < .018f || (p.y > .05f && p.y < .09f + top && std::hypot(p.x, p.z + p.y * .25f) < .11f - p.y * .22f)) ? (n > .55f || h.d < .01f ? TintB : TintA) : Air); }, 0, .9f},
      {"hair_style", "bald", OnHead, {}, {}, nullptr},
      // ---- headgear ----
      {"headgear", "horns", OnHead, {-.26f, .0f, -.14f}, {.26f, .30f, .16f}, [](Vec3 p) { const Vec3 q = mirror(p); return A(cone(q, {.055f, .085f, .05f}, {.14f, .13f, .05f}, .027f, .022f) || cone(q, {.14f, .13f, .05f}, {.16f, .26f, .07f}, .022f, .005f)); }},
      {"headgear", "ram horns", OnHead, {-.26f, -.14f, -.2f}, {.26f, .2f, .16f}, [](Vec3 p) { const Vec3 q = mirror(p); const float a = std::atan2(q.y - .02f, q.z + .01f), r = std::hypot(q.y - .02f, q.z + .01f), t = (a + kPi) / kTau; return A(std::fabs(r - .075f) < .010f + .020f * t && std::fabs(q.x - .105f - .04f * (1 - t)) < .010f + .020f * t && (std::fmod(t * 14, 1.f) > .2f || r < .08f)); }},
      {"headgear", "antlers", OnHead, {-.34f, .04f, -.16f}, {.34f, .44f, .16f}, [](Vec3 p) { const Vec3 q = mirror(p); return A(seg(q, {.05f, .1f, 0}, {.13f, .2f, -.03f}) < .013f || seg(q, {.13f, .2f, -.03f}, {.24f, .38f, .02f}) < .010f || seg(q, {.13f, .2f, -.03f}, {.13f, .33f, .08f}) < .009f || seg(q, {.18f, .28f, -.005f}, {.29f, .29f, .05f}) < .008f); }},
      {"headgear", "antennae", OnHead, {-.16f, .08f, -.05f}, {.16f, .34f, .2f}, [](Vec3 p) { const Vec3 q = mirror(p); return uint8_t(ball(q, {.10f, .30f, .11f}, {.021f, .021f, .021f}) ? TintB : A(seg(q, {.03f, .1f, .05f}, {.05f, .22f, .06f}) < .007f || seg(q, {.05f, .22f, .06f}, {.10f, .30f, .11f}) < .007f)); }},
      {"headgear", "crest", OnHead, {-.03f, -.06f, -.24f}, {.03f, .30f, .2f}, [](Vec3 p) { H h(p); const float a = std::atan2(p.y, p.z) * 14; return uint8_t(h.side < .016f && h.up > .35f && (h.up > .9f || h.turn > .6f) && h.d > 0 && h.d < .10f ? (h.d < .03f ? TintB : TintA) : Air) * uint8_t(h.d < .03f || wave(a) > -.75f); }},
      {"headgear", "fin", OnHead, {-.03f, .02f, -.24f}, {.03f, .32f, .18f}, [](Vec3 p) { H h(p); return A(h.side < .010f && h.d > -.01f && h.up > .75f && h.d < .02f + .11f * clamp01((.06f - p.z) * 6)); }},
      {"headgear", "head fins", OnHead, {-.18f, -.04f, -.2f}, {.18f, .2f, .06f}, [](Vec3 p) { const Vec3 q = mirror(p); return A(q.x > .075f && q.x < .105f + .10f * clamp01(-q.z * 5) * .6f && q.y > -.01f - q.z * .5f && q.y < .03f - q.z * .75f && q.z > -.17f && q.z < .03f && std::fabs(q.x - .09f - std::max(0.f, -q.z) * .25f) < .012f); }},
      {"headgear", "crown", OnHead, {-.14f, .03f, -.16f}, {.14f, .2f, .16f}, [](Vec3 p) { H h(p); const float a = std::atan2(p.x, p.z) * 8 / kTau, v = std::fabs(a - std::round(a)); const float r = std::hypot(p.x / .092f, (p.z - .0f) / .112f); return uint8_t(r > .95f && r < 1.14f && p.y > .065f && p.y < .105f + (.5f - v) * .11f ? (v < .12f && p.y > .075f && p.y < .10f ? TintB : TintA) : Air); }},
      {"headgear", "circlet", OnHead, {-.12f, .02f, -.14f}, {.12f, .12f, .16f}, [](Vec3 p) { H h(p); return uint8_t(ball(p, {0, .062f, .115f}, {.015f, .02f, .014f}) ? TintB : A(h.d > -.012f && h.d < .014f && std::fabs(p.y - .056f) < .012f)); }},
      {"headgear", "halo", OnHead, {-.17f, .17f, -.2f}, {.17f, .24f, .14f}, [](Vec3 p) { const float r = std::hypot(p.x, p.z + .03f); return A(std::fabs(r - .12f) < .013f && std::fabs(p.y - .20f) < .011f); }, 0, 1},
      {"headgear", "headband", OnHead, {-.13f, -.1f, -.26f}, {.13f, .12f, .16f}, [](Vec3 p) { H h(p); return A((h.d > -.012f && h.d < .014f && std::fabs(p.y - .052f) < .018f) || (p.z < -.09f && seg(p, {.01f, .05f, -.11f}, {.05f + .01f * wave(p.z * 60), -.06f, -.22f}) < .013f) || (p.z < -.09f && seg(p, {-.01f, .05f, -.11f}, {-.02f, -.08f, -.21f}) < .012f)); }},
      {"headgear", "hood", OnHead, {-.2f, -.24f, -.24f}, {.2f, .22f, .2f}, [](Vec3 p) { H h(p); const float peak = .012f * clamp01(p.y * 10); return A((h.d > .020f && h.d < .044f + peak && (h.turn > .36f || h.up > .92f) && h.up > -.05f) || (p.y <= -.08f && p.y > -.17f && std::hypot(p.x / .15f, (p.z + .02f) / .13f) < 1 && std::hypot(p.x / .15f, (p.z + .02f) / .13f) > .78f)); }},
      {"headgear", "wide hat", OnHead, {-.28f, .0f, -.28f}, {.28f, .26f, .28f}, [](Vec3 p) { const float r = std::hypot(p.x, p.z); return uint8_t(r < .26f - .03f * std::fabs(p.x) && std::fabs(p.y - .062f - r * r * .35f * (p.x * p.x > p.z * p.z ? 1.f : -.3f)) < .010f ? TintA : r < .115f - (p.y - .06f) * .18f && p.y > .06f && p.y < .20f - .03f * float(std::fabs(p.x) < .025f) ? (p.y < .095f ? TintB : TintA) : Air); }},
      {"headgear", "top hat", OnHead, {-.2f, .0f, -.2f}, {.2f, .34f, .2f}, [](Vec3 p) { const float r = std::hypot(p.x, p.z); return uint8_t((r < .17f && std::fabs(p.y - .075f) < .011f) || (r < .105f + (p.y - .1f) * .06f && p.y > .07f && p.y < .30f) ? (p.y > .088f && p.y < .125f ? TintB : TintA) : Air); }},
      {"headgear", "cap", OnHead, {-.14f, .0f, -.16f}, {.14f, .18f, .26f}, [](Vec3 p) { H h(p); return uint8_t((h.d > -.012f && h.d < .022f && p.y > .045f) ? TintA : p.z > .07f && p.z < .22f - p.x * p.x * 6 && std::fabs(p.x) < .085f && std::fabs(p.y - .062f + (p.z - .1f) * .2f) < .009f ? TintB : Air); }},
      {"headgear", "headphones", OnHead, {-.16f, -.08f, -.06f}, {.16f, .18f, .06f}, [](Vec3 p) { H h(p); return uint8_t(std::fabs(p.z) < .018f && h.up > .6f && h.d > -.004f && h.d < .026f ? TintA : ball(mirror(p), {.098f, -.005f, -.005f}, {.030f, .042f, .038f}) ? TintB : Air); }},
      {"headgear", "winged helm", OnHead, {-.2f, .0f, -.22f}, {.2f, .3f, .16f}, [](Vec3 p) { H h(p); const Vec3 q = mirror(p); return uint8_t((h.d > -.018f && h.d < .018f && h.up > .74f) ? TintA : q.x > .095f && q.x < .118f && q.y > .02f - q.z * .3f && q.y < .07f - q.z * 1.2f - .02f * std::fabs(wave(q.z * 70)) && q.z < .03f && q.z > -.16f ? TintB : Air); }},
      {"headgear", "glass dome", OnHead, {-.24f, -.2f, -.22f}, {.24f, .26f, .24f}, [](Vec3 p) { const float r = length(p - Vec3{0, .01f, .005f}), h = std::hypot(p.x, p.z); if (p.y < -.13f && p.y > -.165f && h < .175f && h > .13f) return uint8_t(TintA); if (r < .190f || r > .204f || p.y < -.14f) return uint8_t(Air); return uint8_t(std::fabs(std::fabs(p.x) - std::fabs(p.z)) < .006f ? TintB : length(p - Vec3{.10f, .13f, .11f}) < .028f ? White : Air); }},
      // ---- ears ----
      {"ears", "cat", OnHead, {-.14f, .03f, -.06f}, {.14f, .22f, .08f}, [](Vec3 p) { const Vec3 q = mirror(p); const float t = (q.y - .07f) / .11f, w = .034f * (1 - t); return uint8_t(t > -.2f && t < 1 && std::fabs(q.x - .062f - t * .018f) < w && std::fabs(q.z - .01f) < .016f ? (std::fabs(q.x - .062f - t * .018f) < w * .5f && q.z > .012f ? TintB : TintA) : Air); }},
      {"ears", "spikes", OnHead, {-.14f, .0f, -.06f}, {.14f, .28f, .08f}, [](Vec3 p) { const Vec3 q = mirror(p); const float t = (q.y - .06f) / .17f; return A(t > -.3f && t < 1 && std::fabs(q.x - .070f) < .024f * (1 - t) && std::fabs(q.z + .005f) < .028f * (1 - t)); }},
      {"ears", "rabbit", OnHead, {-.16f, .04f, -.1f}, {.16f, .44f, .06f}, [](Vec3 p) { const Vec3 q = mirror(p); return uint8_t(ball(q, {.055f + .05f * clamp01((q.y - .1f) * 4), .25f, -.02f}, {.030f, .17f, .016f}) ? (ball(q, {.055f + .05f * clamp01((q.y - .1f) * 4), .25f, -.006f}, {.016f, .14f, .012f}) ? TintB : TintA) : Air); }},
      {"ears", "elf", OnHead, {-.24f, -.06f, -.14f}, {.24f, .14f, .04f}, [](Vec3 p) { return A(cone(mirror(p), {.075f, -.01f, -.005f}, {.20f, .075f, -.075f}, .024f, .004f)); }},
      {"ears", "gills", OnHead, {-.2f, -.1f, -.16f}, {.2f, .14f, .04f}, [](Vec3 p) { const Vec3 q = mirror(p); const float a = std::atan2(q.y - .0f, q.x - .07f + -q.z * .6f), r = std::hypot(q.y, q.x - .07f); return uint8_t(q.x > .07f && r < .085f + .02f * wave(a * 9) && std::fabs(q.z + .03f + r * .5f) < .010f ? (wave(a * 9) > .3f ? TintB : TintA) : Air); }},
      // ---- shoulders: origin at the joint, x outwards ----
      {"shoulders_part", "pads", OnShoulder, {-.12f, -.12f, -.13f}, {.15f, .13f, .13f}, [](Vec3 p) { return uint8_t(ball(p, {.02f, .015f, 0}, {.105f, .085f, .10f}) && p.y > -.02f ? (p.y < .003f ? TintB : TintA) : Air); }},
      {"shoulders_part", "pauldrons", OnShoulder, {-.14f, -.2f, -.16f}, {.18f, .17f, .16f}, [](Vec3 p) { const bool top = ball(p, {.02f, .03f, 0}, {.125f, .105f, .125f}) && p.y > 0, mid = ball(p, {.03f, -.035f, 0}, {.11f, .09f, .115f}) && p.y > -.06f && p.x > -.02f; return uint8_t((top && p.y < .020f) || (mid && p.y < -.045f && !top) ? TintB : A(top || mid)); }},
      {"shoulders_part", "spikes", OnShoulder, {-.12f, -.1f, -.14f}, {.24f, .24f, .14f}, [](Vec3 p) { return uint8_t(ball(p, {.01f, .01f, 0}, {.10f, .08f, .095f}) && p.y > -.02f ? TintA : cone(p, {.02f, .06f, 0}, {.06f, .21f, 0}, .026f, .003f) || cone(p, {.07f, .03f, .03f}, {.20f, .13f, .05f}, .024f, .003f) || cone(p, {.07f, .03f, -.03f}, {.20f, .13f, -.05f}, .024f, .003f) ? TintB : Air); }},
      {"shoulders_part", "fur", OnShoulder, {-.18f, -.14f, -.18f}, {.18f, .16f, .18f}, [](Vec3 p) { const float n = valueNoise(p.x * 60 + p.y * 40, p.z * 60 - p.y * 30, 8); return uint8_t(ball(p, {-.01f, .02f, 0}, {.11f + .05f * n, .07f + .05f * n, .12f + .05f * n}) && p.y > -.06f - .05f * n ? (n > .72f ? TintB : TintA) : Air); }},
      {"shoulders_part", "epaulettes", OnShoulder, {-.12f, -.1f, -.1f}, {.13f, .1f, .1f}, [](Vec3 p) { return uint8_t(box(p, {-.01f, .06f, 0}, {.085f, .012f, .052f}) ? TintA : p.x > .06f && p.x < .09f && p.y < .06f && p.y > -.02f && std::fabs(p.z) < .055f && wave(p.z * 260) > -.2f ? TintB : Air); }},
      {"shoulders_part", "crystals", OnShoulder, {-.12f, -.06f, -.14f}, {.2f, .28f, .14f}, [](Vec3 p) { return uint8_t(cone(p, {0, .02f, 0}, {.03f, .25f, -.02f}, .040f, .006f) || cone(p, {.04f, .01f, .03f}, {.16f, .17f, .07f}, .032f, .005f) ? TintA : cone(p, {.02f, .01f, -.04f}, {.09f, .18f, -.11f}, .030f, .005f) || cone(p, {-.04f, .02f, .03f}, {-.06f, .15f, .07f}, .024f, .004f) ? TintB : Air); }, 0, .45f},
      {"shoulders_part", "cannon", OnShoulder, {-.1f, -.04f, -.2f}, {.12f, .22f, .3f}, [](Vec3 p) { const float r = std::hypot(p.x - .01f, p.y - .13f); return uint8_t(r < .048f && p.z > -.16f && p.z < .26f ? (r < .026f && p.z > .22f ? RedGlow : p.z > .20f || std::fabs(p.z) < .02f ? TintB : TintA) : box(p, {.01f, .06f, 0}, {.03f, .04f, .06f}) ? MetalDark : Air); }},
      // Machine people. A "machine arm" and "machine forearm" are worn on the left only.
      {"shoulders_part", "machine arm", OneShoulder, {-.09f, -.31f, -.10f}, {.13f, .12f, .10f}, [](Vec3 p) { const float r = std::hypot(p.x, p.z); if (ball(p, {.015f, .005f, 0}, {.092f, .085f, .092f})) return uint8_t(std::hypot(p.y, p.z) < .035f && p.x > .07f ? TintB : TintA); if (p.y > -.05f) return uint8_t(Air); if (p.y < -.26f) return uint8_t(r < .062f ? MetalDark : Air); return uint8_t(r < .060f ? (std::fabs(std::fmod(p.y + 1, .07f) - .035f) < .010f ? MetalDark : p.z > .035f && std::fabs(p.x) < .016f ? CyanGlow : Steel) : Air); }, 0, 0, 1.25f},
      {"shoulders_part", "missile pods", OnShoulder, {-.10f, -.03f, -.14f}, {.17f, .24f, .15f}, [](Vec3 p) { if (!box(p, {.03f, .13f, 0}, {.088f, .082f, .125f})) return uint8_t(box(p, {.02f, .03f, 0}, {.05f, .04f, .07f}) ? MetalDark : Air); return uint8_t(p.z > .10f && std::fabs(std::fmod(p.x + 1.06f, .06f) - .03f) < .018f && std::fabs(std::fmod(p.y + .94f, .06f) - .03f) < .018f ? RedGlow : p.y > .19f ? TintB : TintA); }, 0, 0, 1.3f},
      {"shoulders_part", "suit plates", OnShoulder, {-.13f, -.17f, -.15f}, {.19f, .15f, .15f}, [](Vec3 p) { const bool cap = ball(p, {.025f, .02f, 0}, {.118f, .098f, .118f}) && p.y > -.03f, low = ball(p, {.04f, -.05f, 0}, {.095f, .085f, .10f}) && p.y <= -.03f && p.x > 0; return uint8_t(cap ? (p.x > .10f && std::fabs(p.z) < .03f ? CyanGlow : p.y < -.01f ? TintB : TintA) : low ? (p.y < -.11f ? TintB : TintA) : Air); }, 0, 0, 1.3f},
      {"wrist_part", "machine forearm", OneWrist, {-.09f, -.05f, -.09f}, {.09f, .27f, .09f}, [](Vec3 p) { const float r = std::hypot(p.x, p.z); return uint8_t(p.y < 0 || p.y > .25f || r > .050f + .05f * p.y ? Air : p.y < .03f || p.y > .225f ? MetalDark : p.x > .03f && std::fabs(p.z) < .014f ? CyanGlow : std::fabs(std::fmod(p.y, .08f) - .04f) < .009f ? MetalDark : TintA); }},
      {"wrist_part", "repulsor gauntlets", OnWrist, {-.11f, -.03f, -.11f}, {.11f, .23f, .11f}, [](Vec3 p) { const float r = std::hypot(p.x, p.z), wide = .052f + .09f * std::max(0.f, p.y - .05f); if (p.y < 0 || p.y > .20f || r > wide) return uint8_t(Air); return uint8_t(p.y < .024f ? CyanGlow : p.y > .175f || (p.y > .03f && p.y < .05f) ? TintB : TintA); }},
      {"wrist_part", "arm cannons", OnWrist, {-.12f, -.16f, -.12f}, {.12f, .22f, .12f}, [](Vec3 p) { const float r = std::hypot(p.x, p.z); if (p.y > .19f || p.y < -.15f || r > .082f) return uint8_t(Air); if (p.y < -.12f) return uint8_t(r > .045f ? TintB : RedGlow); return uint8_t(std::fabs(p.y + .02f) < .018f || p.y > .165f ? TintB : p.y < -.04f ? MetalDark : TintA); }},
      {"shin_part", "jet greaves", OnShin, {-.12f, -.37f, -.14f}, {.12f, .07f, .13f}, [](Vec3 p) { const float r = std::hypot(p.x, p.z); if (std::hypot(p.x, p.z + .075f) < .032f && p.y < -.10f && p.y > -.33f) return uint8_t(p.y < -.30f ? LampGlow : MetalDark); return uint8_t(p.y < -.32f || p.y > .03f || r > .076f + p.y * .05f ? Air : p.y > -.01f || p.y < -.285f ? TintB : TintA); }},
      {"headgear", "crest fin", OnHead, {-.16f, -.03f, -.14f}, {.16f, .26f, .17f}, [](Vec3 p) { const Vec3 q = mirror(p); return uint8_t(cone(q, {.01f, .07f, .115f}, {.13f, .22f, .06f}, .018f, .004f) ? TintB : box(q, {0, .065f, .115f}, {.022f, .026f, .02f}) ? RedGlow : Air); }},
      {"headgear", "implant", OnHead, {-.02f, -.10f, -.14f}, {.14f, .15f, .15f}, [](Vec3 p) { const H h(p); if (p.x < .012f || h.d > .012f || h.d < -.02f || h.up < .42f || h.up > .86f) return uint8_t(Air); return uint8_t(length(p - Vec3{.036f, .006f, .10f}) < .019f ? RedGlow : h.turn > .30f && h.turn < .36f ? MetalDark : Steel); }},
      {"headgear", "antennae", OnHead, {-.15f, -.04f, -.07f}, {.15f, .30f, .07f}, [](Vec3 p) { const Vec3 q = mirror(p); return uint8_t(ball(q, {.095f, .01f, 0}, {.030f, .042f, .042f}) ? TintA : seg(q, {.11f, .03f, -.01f}, {.118f, .13f, -.02f}) < .009f ? MetalDark : ball(q, {.118f, .14f, -.02f}, {.017f, .017f, .017f}) ? CyanGlow : Air); }},
      {"back_part", "reactor pack", OnBack, {-.24f, -.34f, -.26f}, {.24f, .26f, .01f}, [](Vec3 p) { const Vec3 q = mirror(p); const float r = std::hypot(p.x, p.y - .02f); if (r < .105f && p.z < -.05f && p.z > -.19f) return uint8_t(p.z < -.16f ? (r < .065f ? CyanGlow : TintB) : MetalDark); if (std::hypot(q.x - .16f, p.z + .10f) < .05f && p.y < .16f && p.y > -.28f) return uint8_t(p.y < -.25f ? LampGlow : p.y > .12f ? TintB : TintA); return uint8_t(box(p, {0, -.02f, -.055f}, {.15f, .15f, .045f}) ? TintA : Air); }},
      // ---- back: origin between the shoulder blades, z backwards is minus ----
      {"back_part", "feathered wings", OnBack, {0, -.75f, -.10f}, {1.25f, .5f, .03f}, [](Vec3 p) { const float x = p.x / 1.2f; if (x < 0 || x > 1) return uint8_t(Air); const float top = .10f + .34f * std::sin(x * 2.3f), k = std::fabs(std::fmod(x * 11, 1.f) - .5f), low = top - .12f - .78f * std::sin(std::min(1.f, x * 1.25f + .12f) * kPi * .86f) * (1 - .35f * x) + .07f * k; return uint8_t(std::fabs(p.z + .035f + .03f * x) < .016f + .010f * float(p.y > top - .11f) && p.y < top && p.y > low ? (p.y > top - .15f - .03f * k ? TintB : k > .44f ? White : TintA) : Air); }, .35f},
      {"back_part", "bat wings", OnBack, {0, -.55f, -.10f}, {1.2f, .55f, .03f}, [](Vec3 p) { const float x = p.x / 1.15f; if (x < 0 || x > 1) return uint8_t(Air); const float top = .05f + .42f * std::sin(x * 2.5f) - .1f * x, f = std::fmod(x * 4, 1.f), low = top - .04f - (.62f - .35f * x) * (1 - .55f * std::sin(f * kPi)); const bool bone = p.y > top - .035f || (f < .07f && p.y > low); return uint8_t(std::fabs(p.z + .03f) < (bone ? .018f : .008f) && p.y < top && p.y > low ? (bone ? TintB : TintA) : Air); }, .35f},
      {"back_part", "tech wings", OnBack, {0, -.35f, -.14f}, {1.05f, .55f, .03f}, [](Vec3 p) { for (int i = 0; i < 3; i++) { const float a = .55f - .42f * float(i), l = .95f - .2f * float(i), u = p.x * std::cos(a) + p.y * std::sin(a), v = -p.x * std::sin(a) + p.y * std::cos(a); if (u > .06f && u < l && v < .012f && v > -.085f * (1 - u / l) - .02f && std::fabs(p.z + .05f + .02f * float(i)) < .011f) return uint8_t(v < -.075f * (1 - u / l) - .004f ? CyanGlow : v > -.01f ? TintB : TintA); } return uint8_t(ball(p, {.05f, 0, -.05f}, {.06f, .09f, .05f}) ? MetalDark : Air); }, .10f},
      {"back_part", "insect wings", OnBack, {0, -.6f, -.08f}, {.95f, .6f, .03f}, [](Vec3 p) { for (int i = 0; i < 2; i++) { const float a = i ? -.55f : .45f, l = i ? .62f : .9f, u = p.x * std::cos(a) + p.y * std::sin(a), v = -p.x * std::sin(a) + p.y * std::cos(a), w = .15f * std::sin(clamp01(u / l) * kPi) * (i ? .8f : 1.f); if (u > 0 && u < l && std::fabs(v) < w && std::fabs(p.z + .03f) < .008f) return uint8_t(std::fabs(v) < .010f || std::fabs(v) > w - .016f || std::fmod(u * 9, 1.f) < .1f ? TintB : TintA); } return uint8_t(Air); }, .9f},
      {"back_part", "jetpack", OnBack, {-.2f, -.3f, -.24f}, {.2f, .2f, .0f}, [](Vec3 p) { const Vec3 q = mirror(p); const float r = std::hypot(q.x - .085f, q.z + .11f); return uint8_t(p.y > -.22f && p.y < .14f && r < .066f - .03f * clamp01((p.y - .08f) * 14) ? (std::fabs(p.y + .02f) < .02f ? TintB : TintA) : p.y <= -.22f && p.y > -.28f && r < .048f ? (r < .034f && p.y < -.25f ? LampGlow : MetalDark) : box(p, {0, -.02f, -.06f}, {.05f, .1f, .04f}) ? MetalDark : Air); }},
      {"back_part", "crossed swords", OnBack, {-.34f, -.34f, -.14f}, {.34f, .46f, .0f}, [](Vec3 p) { for (float s : {-1.f, 1.f}) { const Vec3 a{-.22f * s, -.30f, -.05f - .02f * s}, b{.24f * s, .40f, -.05f - .02f * s}; const Vec3 d = normalize(b - a); const float u = dot(p - a, d), r = length(p - a - d * u); if (u > 0 && u < .86f) { if (u > .68f && r < .014f) return uint8_t(TintB); if (u > .65f && u <= .68f && r < .045f) return uint8_t(Chrome); if (u <= .65f && r < .022f) return uint8_t(TintA); } } return uint8_t(Air); }},
      {"back_part", "quiver", OnBack, {-.2f, -.3f, -.16f}, {.24f, .42f, .0f}, [](Vec3 p) { const Vec3 a{-.10f, -.26f, -.075f}, d = normalize(Vec3{.16f, .5f, 0}); const float u = dot(p - a, d); const Vec3 o = p - a - d * u; const float r = length(o); return uint8_t(u > 0 && u < .44f && r < .052f ? (u > .40f || u < .03f ? TintB : TintA) : u >= .44f && u < .60f && r < .045f && wave(o.x * 190) * wave(o.z * 190) > .25f ? (u > .53f ? White : WoodLight) : Air); }},
      {"back_part", "turbine", OnBack, {-.22f, -.22f, -.2f}, {.22f, .22f, .0f}, [](Vec3 p) { const float r = std::hypot(p.x, p.y), a = std::atan2(p.y, p.x); return uint8_t(p.z > -.13f && r < .17f && r > .145f ? TintA : p.z < -.05f && p.z > -.11f && r < .145f && wave(a * 6) > .1f ? TintB : p.z > -.12f && r < .045f ? CyanGlow : p.z > -.05f && r < .15f ? MetalDark : Air); }},
      {"back_part", "shell", OnBack, {-.3f, -.42f, -.26f}, {.3f, .28f, .06f}, [](Vec3 p) { const bool in = ball(p, {0, -.06f, -.02f}, {.26f, .32f, .20f}) && p.z < .0f; const float e = std::hypot(p.x / .26f, (p.y + .06f) / .32f); return uint8_t(!in ? Air : e > .88f ? TintB : std::fabs(wave(p.x * 24)) < .16f || std::fabs(wave((p.y + .06f) * 20)) < .16f ? TintB : TintA); }},
      {"back_part", "spines", OnBack, {-.04f, -.5f, -.26f}, {.04f, .2f, .04f}, [](Vec3 p) { const float k = std::fmod(p.y + 1.0f, .14f) / .14f, big = .6f + .4f * std::sin((p.y + .5f) * 4.2f); return uint8_t(std::fabs(p.x) < .018f && p.z < .02f && -p.z < .03f + .17f * big * (1 - k) ? (-p.z > .09f * big ? TintB : TintA) : Air); }},
      // ---- weapons hang along the arm, so they point forward when it is raised ----
      {"weapon", "bat", InHand, {-.06f, -.84f, -.06f}, {.06f, .09f, .06f}, [](Vec3 p) { const float r = std::hypot(p.x, p.z); return uint8_t(p.y < -.35f ? (r < .050f ? WoodLight : Air) : p.y < .08f && r < .022f ? WoodDark : Air); }},
      {"weapon", "rifle", InHand, {-.05f, -.72f, -.09f}, {.05f, .28f, .12f}, [](Vec3 p) { return uint8_t(box(p, {0, -.48f, -.01f}, {.016f, .24f, .016f}) || box(p, {0, -.12f, 0}, {.036f, .20f, .05f}) ? MetalDark : box(p, {0, -.16f, .08f}, {.016f, .07f, .03f}) ? Black : box(p, {0, .17f, .01f}, {.025f, .10f, .035f}) ? WoodDark : Air); }},
      {"weapon", "launcher", InHand, {-.1f, -.74f, -.1f}, {.1f, .64f, .14f}, [](Vec3 p) { const float r = std::hypot(p.x, p.z); return uint8_t(r < .085f && p.y > -.72f && p.y < .62f ? (r < .05f && p.y < -.62f ? RedGlow : std::fabs(p.y - .26f) < .05f ? TintB : MetalDark) : box(p, {0, -.03f, .10f}, {.03f, .1f, .03f}) ? Black : Air); }},
      {"weapon", "hammer", InHand, {-.18f, -1.08f, -.16f}, {.18f, .26f, .16f}, [](Vec3 p) { return uint8_t(box(p, {0, -.92f, 0}, {.165f, .14f, .125f}) ? (std::fabs(p.y + .92f) < .035f ? TintB : Steel) : std::hypot(p.x, p.z) < .030f && p.y < .24f ? WoodDark : Air); }},
      {"weapon", "sword", InHand, {-.09f, -.92f, -.03f}, {.09f, .16f, .03f}, [](Vec3 p) { return uint8_t(p.y > -.05f && p.y < .13f && std::hypot(p.x, p.z) < .018f ? TintA : std::fabs(p.y + .06f) < .016f && std::fabs(p.x) < .085f && std::fabs(p.z) < .018f ? TintB : p.y < -.07f && std::fabs(p.x) < .030f * clamp01((p.y + .91f) * 9) && std::fabs(p.z) < .011f ? (std::fabs(p.x) < .007f ? Steel : Chrome) : Air); }},
      {"weapon", "energy blade", InHand, {-.05f, -1.0f, -.05f}, {.05f, .12f, .05f}, [](Vec3 p) { const float r = std::hypot(p.x, p.z); return uint8_t(p.y < -.10f && r < .027f ? (r < .012f ? White : TintB) : p.y < .11f && r < .024f ? MetalDark : Air); }, 0, .95f},
      {"weapon", "staff", InHand, {-.05f, -1.05f, -.05f}, {.05f, .95f, .05f}, [](Vec3 p) { const float r = std::hypot(p.x, p.z), e = std::fabs(p.y + .05f); return uint8_t(r < .020f && e < .96f ? (e > .82f ? TintB : TintA) : r < .030f && e > .84f && e < .9f ? TintB : Air); }},
      {"weapon", "pistol", InHand, {-.04f, -.34f, -.05f}, {.04f, .05f, .12f}, [](Vec3 p) { return uint8_t(box(p, {0, -.17f, -.01f}, {.020f, .15f, .026f}) ? (p.y < -.29f ? TintB : MetalDark) : box(p, {0, -.03f, .045f}, {.018f, .03f, .055f}) ? TintA : Air); }},
      {"weapon", "axe", InHand, {-.05f, -.92f, -.12f}, {.05f, .2f, .28f}, [](Vec3 p) { return uint8_t(std::hypot(p.x, p.z) < .022f ? WoodDark : std::fabs(p.x) < .018f * (1.2f - p.z * 3) + .006f && p.z > 0 && p.z < .24f && std::fabs(p.y + .76f) < .05f + p.z * .42f && p.y > -.91f ? (p.z > .19f ? Chrome : TintB) : Air); }},
      {"weapon", "spear", InHand, {-.06f, -1.35f, -.05f}, {.06f, .8f, .05f}, [](Vec3 p) { return uint8_t(p.y > -1.06f && std::hypot(p.x, p.z) < .018f ? TintA : p.y <= -1.04f && std::fabs(p.x) < .05f * (p.y + 1.34f) / .3f && std::fabs(p.z) < .014f ? Chrome : std::fabs(p.y + 1.03f) < .025f && std::hypot(p.x, p.z) < .032f ? TintB : Air); }},
      {"weapon", "claws", InHand, {-.06f, -.38f, -.04f}, {.06f, -.02f, .10f}, [](Vec3 p) { const float k = std::fabs(std::fmod(p.x + .06f, .035f) - .0175f); return uint8_t(p.y < -.06f && k < .008f && std::fabs(p.z - .02f - .06f * p.y * p.y * 9) < .012f ? Chrome : box(p, {0, -.06f, .02f}, {.052f, .022f, .026f}) ? TintA : Air); }},
      {"weapon", "boomerang", InHand, {-.06f, -.52f, -.05f}, {.06f, .06f, .34f}, [](Vec3 p) { return uint8_t(seg(p, {0, .02f, .02f}, {0, -.24f, .26f}) < .030f || seg(p, {0, -.24f, .26f}, {0, -.48f, .02f}) < .030f ? (std::fabs(p.x) < .016f ? (std::fabs(p.y + .24f) > .2f ? TintB : TintA) : Air) : Air); }},
      {"weapon", "disc", InHand, {-.05f, -.36f, -.18f}, {.05f, .06f, .20f}, [](Vec3 p) { const float r = std::hypot(p.y + .15f, p.z - .01f); return uint8_t(r < .175f && std::fabs(p.x) < .028f - r * .09f ? (r > .145f ? TintB : r < .05f ? CyanGlow : TintA) : Air); }},
      {"weapon", "rope", InHand, {-.08f, -.44f, -.16f}, {.08f, .04f, .18f}, [](Vec3 p) { const float r = std::hypot((p.y + .19f) / 1.2f, p.z - .01f); return uint8_t(std::fabs(r - .13f) < .026f && std::fabs(p.x) < .05f ? (wave(p.x * 150 + std::atan2(p.y + .19f, p.z) * 4) > -.5f ? TintA : WoodDark) : seg(p, {0, -.02f, 0}, {0, -.07f, 0}) < .03f ? TintB : Air); }},
      {"offhand", "shield", OffHand, {-.34f, -.36f, .0f}, {.34f, .36f, .14f}, [](Vec3 p) { const float r = std::hypot(p.x, p.y); return uint8_t(r < .32f && std::fabs(p.z - .09f + r * r * .5f) < .016f ? (r > .27f ? TintB : r > .20f ? TintA : r > .12f ? TintB : TintA) : Air); }},
      {"offhand", "kite shield", OffHand, {-.28f, -.5f, .0f}, {.28f, .36f, .12f}, [](Vec3 p) { const float w = p.y > 0 ? .25f : .25f * std::sqrt(std::max(0.f, 1 + p.y / .48f)); return uint8_t(p.y < .34f && std::fabs(p.x) < w && std::fabs(p.z - .07f + p.x * p.x * .6f) < .016f ? (std::fabs(p.x) > w - .035f || p.y > .305f || std::fabs(p.x) < .025f || std::fabs(p.y - .1f) < .025f ? TintB : TintA) : Air); }},
      {"offhand", "orb", OffHand, {-.12f, -.3f, -.02f}, {.12f, -.06f, .22f}, [](Vec3 p) { const float r = length(p - Vec3{0, -.18f, .10f}); return uint8_t(r < .085f ? TintB : r < .11f && valueNoise(p.x * 40, p.y * 40 + p.z * 30, 3) > .66f ? TintA : Air); }, 0, .9f},
      // Street gear. H follows the reference head. Keep open faces compatible
      // with the painted mask underneath, and keep the trim small on plain cloth.
      {"headgear", "balaclava", FittedHead, {-.136f,-.144f,-.144f}, {.136f,.152f,.16f}, [](Vec3 p) -> uint8_t {
        H h(p);
        if (h.d < -.018f || h.d > .017f || h.up < -.035f) return Air;
        float slit = std::hypot(h.side * .36f, (p.y - .006f) * 1.2f);
        if (p.z > .042f && slit < .025f) return Air;
        if (p.z > .042f && slit < .032f) return Black;
        return h.up < .07f || (h.turn > .93f && h.side < .006f) ? Black : TintA;
      }},
      {"headgear", "half mask", FittedHead, {-.128f,-.144f,-.128f}, {.128f,.056f,.16f}, [](Vec3 p) -> uint8_t {
        H h(p);
        if (h.d < -.02f || h.d > .019f) return Air;
        float lip = -.032f + .029f * clamp01(1 - h.side / .055f);
        if (h.turn > .39f) return std::fabs(p.y+.039f) < .012f ? Black : Air;
        if (p.y > lip || p.y < -.135f + .18f*h.turn) return Air;
        if (p.y > lip-.009f || std::fabs(p.y+.065f-.19f*h.side) < .005f) return Black;
        return TintA;
      }},
      {"headgear", "biker helmet", FittedHead, {-.144f,-.136f,-.152f}, {.144f,.168f,.176f}, [](Vec3 p) -> uint8_t {
        Vec3 q = mirror(p);
        if (ball(q,{.114f,.008f,.027f},{.014f,.022f,.022f})) return MetalDark;
        if (ball(p,{0,-.071f,.083f},{.109f,.047f,.085f})) {
          if (p.z > .146f && q.x < .046f && std::fabs(p.y+.069f)<.012f) return Black;
          return TintA;
        }
        if (!ball(p,{0,.016f,0},{.119f,.14f,.143f}) || p.y < -.096f) return Air;
        if (p.z > .034f && p.y > -.043f && p.y < .058f)
          return p.y < -.032f || p.y > .046f ? Black : CanopyGlass;
        if (p.y < -.078f) return Black;
        return q.x < .013f && p.y > .08f ? TintB : TintA;
      }},
      {"headgear", "welding mask", FittedHead, {-.144f,-.152f,-.144f}, {.144f,.16f,.192f}, [](Vec3 p) -> uint8_t {
        H h(p);
        Vec3 q = mirror(p);
        if (ball(q,{.107f,.005f,.032f},{.018f,.022f,.022f})) return Metal;
        if (box(p,{0,.009f,.157f},{.081f,.041f,.016f}))
          return q.x < .065f && std::fabs(p.y-.009f)<.025f ? CanopyGlass : Black;
        if (std::fabs(p.y)<.024f && h.d<.024f && h.d>-.012f && p.z<.072f) return Black;
        float face = .151f - .28f*q.x - .20f*std::fabs(p.y);
        if (std::fabs(p.y+.01f) > .133f || q.x > .107f-.42f*std::max(0.f,std::fabs(p.y)-.08f)) return Air;
        if (q.x>.089f && p.z>.019f && p.z<face && std::fabs(p.y)<.088f) return TintA;
        if (p.z<face-.024f || p.z>face) return Air;
        return p.y < -.118f || p.y > .105f ? MetalDark : TintA;
      }},
      {"headgear", "hockey mask", FittedHead, {-.128f,-.144f,-.144f}, {.128f,.128f,.168f}, [](Vec3 p) -> uint8_t {
        H h(p);
        Vec3 q = mirror(p);
        if (p.z < .055f && std::fabs(p.y-.003f)<.014f && h.d<.02f && h.d>-.012f) return Black;
        if (p.z<.023f || !ball(p,{0,0,.027f},{.105f,.121f,.123f})) return Air;
        if (std::hypot((q.x-.042f)*.69f,p.y-.006f)<.023f) return Air;
        if (ball(q,{.08f,.055f,.095f},{.009f,.009f,.04f})) return MetalDark;
        for (float x : {.015f,.043f,.071f}) {
          if (std::hypot(q.x-x,p.y+.04f)<.01f || (x<.06f && std::hypot(q.x-x,p.y+.07f)<.01f)) return Black;
        }
        if (q.x<.009f && p.y>.07f) return TintB;
        return TintA;
      }},
      {"headgear", "watch cap", FittedHead, {-.136f,-.064f,-.144f}, {.136f,.184f,.144f}, [](Vec3 p) -> uint8_t {
        float edge = .028f + p.z*.26f;
        if (p.y < edge || !ball(p,{0,.05f,-.012f},{.117f,.117f,.128f})) return Air;
        if (p.y < edge+.035f) return p.x>.024f && p.x<.052f && p.z>.074f ? TintB : TintA;
        return ball(p,{0,.05f,-.012f},{.106f,.112f,.119f}) ? TintA : Air;
      }},
      {"headgear", "respirator", FittedHead, {-.144f,-.128f,-.144f}, {.144f,.064f,.192f}, [](Vec3 p) -> uint8_t {
        H h(p);
        Vec3 q = mirror(p);
        if (p.z<.09f && std::fabs(p.y+.038f)<.012f && h.d<.018f && h.d>-.012f) return Black;
        if (ball(q,{.065f,-.069f,.112f},{.043f,.039f,.047f})) {
          if (p.z>.145f) return std::cos(p.y*250)>.1f ? Black : MetalDark;
          return p.z>.128f ? TintB : TintA;
        }
        if (ball(p,{0,-.069f,.102f},{.058f,.045f,.051f})) return p.z>.14f ? Black : MetalDark;
        return Air;
      }},
      {"headgear", "safety glasses", FittedHead, {-.128f,-.048f,-.08f}, {.128f,.064f,.16f}, [](Vec3 p) -> uint8_t {
        Vec3 q = mirror(p);
        if (seg(q,{.083f,.017f,.083f},{.095f,.011f,-.025f})<.01f) return TintA;
        float z = .128f - q.x*.32f;
        if (std::fabs(p.z-z)>.012f || q.x>.091f || p.y>.038f || p.y<-.017f) return Air;
        return p.y>.025f || q.x<.011f || q.x>.081f ? TintA : CanopyGlass;
      }},
      // Both hands use the same grip origin, with the working end along -Y.
      {"weapon", "taped bat", EitherHand, {-.07f,-.8f,-.07f}, {.07f,.12f,.07f}, [](Vec3 p) -> uint8_t {
        float r = std::hypot(p.x,p.z);
        if (p.y>.078f && p.y<.102f && r<.033f) return TintA;
        if (p.y>.08f || p.y<-.707f || r>.021f+.027f*clamp01((-p.y-.15f)*3)) return Air;
        if (p.y>-.16f) return std::cos(140*p.y+40*p.x)>0 ? Black : TintA;
        return std::fabs(p.y+.62f)<.027f || std::fabs(p.y+.68f)<.012f ? TintB : WoodLight;
      }},
      {"weapon", "machete", EitherHand, {-.05f,-.62f,-.08f}, {.05f,.12f,.15f}, [](Vec3 p) -> uint8_t {
        if (p.y>-.095f) return cone(p,{0,.08f,-.017f},{0,-.09f,0},.028f,.021f) ? TintA : Air;
        float t = clamp01((-p.y-.095f)*2);
        float edge = .032f+.082f*t*t;
        if (std::fabs(p.x)>.013f || p.z>edge || p.z<-.026f+.044f*t*t || -p.y>.55f+.55f*p.z) return Air;
        return p.z>edge-.019f ? Chrome : Metal;
      }},
      {"weapon", "broadsword", EitherHand, {-.05f,-.78f,-.16f}, {.05f,.17f,.16f}, [](Vec3 p) -> uint8_t {
        if (ball(p,{0,.12f,0},{.035f,.037f,.035f})) return MetalDark;
        if (box(p,{0,-.104f,0},{.026f,.019f,.14f})) return TintB;
        if (p.y>-.1f) return std::hypot(p.x,p.z)<.022f && p.y<.12f ? TintA : Air;
        float width = std::min(.047f+.012f*p.y,(.762f+p.y)*.32f);
        if (std::fabs(p.z)>width || std::fabs(p.x)>.015f) return Air;
        return std::fabs(p.z)>width-.013f ? Chrome : std::fabs(p.z)<.01f && p.y>-.62f ? MetalDark : Metal;
      }},
      {"weapon", "knife", EitherHand, {-.04f,-.36f,-.064f}, {.04f,.12f,.064f}, [](Vec3 p) -> uint8_t {
        if (box(p,{0,-.082f,0},{.023f,.013f,.057f})) return MetalDark;
        if (p.y>-.08f) return std::hypot(p.x,p.z)<.021f && p.y<.094f ? TintA : Air;
        float edge = .035f - .075f*std::pow(clamp01((-p.y-.215f)*7),2.f);
        if (std::fabs(p.x)>.012f || p.z<-.024f || p.z>edge) return Air;
        return p.z>edge-.015f ? Chrome : Metal;
      }},
      {"weapon", "claw", EitherHand, {-.065f,-.29f,-.06f}, {.065f,.1f,.2f}, [](Vec3 p) -> uint8_t {
        if (box(p,{0,-.035f,.052f},{.05f,.056f,.028f})) return TintA;
        if (cone(p,{0,-.06f,.055f},{0,-.19f,.15f},.033f,.024f) ||
            cone(p,{0,-.19f,.15f},{0,-.27f,.086f},.024f,.007f)) return p.z>.14f ? Chrome : Metal;
        return Air;
      }},
      {"weapon", "baton", EitherHand, {-.05f,-.55f,-.05f}, {.05f,.12f,.05f}, [](Vec3 p) -> uint8_t {
        if (std::fabs(p.y+.105f)<.023f && std::hypot(p.x,p.z)<.039f) return TintB;
        return seg(p,{0,.081f,0},{0,-.516f,0})<.024f ? (p.y>-.11f ? TintA : Black) : Air;
      }},
      {"weapon", "crowbar", EitherHand, {-.04f,-.56f,-.15f}, {.04f,.2f,.06f}, [](Vec3 p) -> uint8_t {
        if (seg(p,{0,.075f,0},{0,-.47f,0})<.019f || seg(p,{0,-.47f,0},{0,-.53f,-.058f})<.021f) return TintA;
        if (cone(p,{0,-.53f,-.058f},{0,-.465f,-.128f},.022f,.012f) ||
            cone(p,{0,.075f,0},{0,.18f,-.038f},.019f,.011f)) return MetalDark;
        return Air;
      }},
      {"weapon", "pipe wrench", EitherHand, {-.055f,-.42f,-.09f}, {.055f,.12f,.13f}, [](Vec3 p) -> uint8_t {
        if (box(p,{0,-.365f,.016f},{.032f,.027f,.094f}) || box(p,{0,-.312f,-.053f},{.032f,.055f,.025f})) return Metal;
        if (box(p,{0,-.232f,.022f},{.04f,.031f,.077f})) return TintA;
        if (box(p,{0,-.176f,-.012f},{.037f,.024f,.049f})) return MetalDark;
        return box(p,{0,-.06f,0},{.021f,.16f,.029f}) ? TintA : Air;
      }},
      {"weapon", "flashlight", EitherHand, {-.065f,-.24f,-.065f}, {.065f,.12f,.065f}, [](Vec3 p) -> uint8_t {
        float r = std::hypot(p.x,p.z);
        if (p.y>.09f || p.y<-.217f || r>.026f+.029f*clamp01((-p.y-.106f)*18)) return Air;
        if (p.y<-.193f) return r<.04f ? White : Metal;
        return p.y>.064f || p.y<-.13f ? Black : TintA;
      }},
      {"back_part", "canvas pack", OnBack, {-.2f,-.32f,-.23f}, {.2f,.16f,.02f}, [](Vec3 p) -> uint8_t {
        Vec3 q = mirror(p);
        if (box(q,{.077f,-.17f,-.173f},{.066f,.077f,.039f})) return p.y>-.133f ? TintB : TintA;
        if (!box(p,{0,-.071f,-.08f},{.167f,.204f,.087f}) || q.x+std::fabs(p.y+.071f)>.332f) return Air;
        if (std::fabs(q.x-.092f)<.018f && p.z<-.135f) return std::fabs(p.y+.03f)<.021f ? Metal : Black;
        return p.y>.018f ? TintB : TintA;
      }},
      {"tail_part", "cat", OnTail, {}, {}, nullptr}, {"tail_part", "lizard", OnTail, {}, {}, nullptr}, {"tail_part", "devil", OnTail, {}, {}, nullptr}, {"tail_part", "fox", OnTail, {}, {}, nullptr},
  };
  return t;
}

ModelId sample(Renderer& r, const Part& p, float s, bool flip) {
  const Vec3 size = p.hi - p.lo;
  Volume v(std::max(1, int(std::ceil(size.x / s))), std::max(1, int(std::ceil(size.y / s))), std::max(1, int(std::ceil(size.z / s))));
  for (int y = 0; y < v.ny; y++) for (int z = 0; z < v.nz; z++) for (int x = 0; x < v.nx; x++) {
    const Vec3 q = p.lo + Vec3{float(x) + .5f, float(y) + .5f, float(z) + .5f} * s;
    if (const uint8_t m = p.at(q)) v.set(flip ? v.nx - 1 - x : x, y, z, m);
  }
  const Vec3 o = p.lo * (-1 / s);
  // Round the whole accessory after mirroring so both sides share the same finish.
  return r.addModel(v, s, flip ? Vec3{float(v.nx) - o.x, o.y, o.z} : o, true);
}

}  // namespace

Parts::HeadBox Parts::headBox(const BodyMesh& m) {
  Vec3 lo{9, 9, 9}, hi{-9, -9, -9};
  for (auto& v : m.vertices) if (v.part == 1 && std::abs(v.px) < 1500) {   // leaves the ears out
    lo = {std::min(lo.x, v.x), std::min(lo.y, v.y), std::min(lo.z, v.z)};
    hi = {std::max(hi.x, v.x), std::max(hi.y, v.y), std::max(hi.z, v.z)};
  }
  return {(lo + hi) * .5f, (hi - lo) * .5f};
}

static float armGirth(const BodyMesh& m) {
  const Vec3 a = m.joints[ArmL], d = normalize(m.joints[ForearmL] - a);
  float g = .02f;
  for (auto& v : m.vertices) if (v.part == 2 && v.along < 70 && v.bone0 == ArmL) { const Vec3 p = Vec3{v.x, v.y, v.z} - a; g = std::max(g, length(p - d * dot(p, d))); }
  return g;
}
static float backDepth(const BodyMesh& m) {
  float z = 0;
  for (auto& v : m.vertices) if (v.part == 0 && std::fabs(v.y - m.joints[ArmL].y + .06f) < .07f && std::fabs(v.x) < .09f) z = std::min(z, v.z - m.joints[Chest].z);
  return z;
}

void Parts::reference(const BodyMesh& m) {
  box_ = headBox(m);
  armGirth_ = armGirth(m);
  backDepth_ = backDepth(m);
  for (auto& row : gHead) for (float& f : row) f = 0;
  for (auto& v : m.vertices) if (v.part == 1 && std::abs(v.px) < 1500) {
    const Vec3 p = Vec3{v.x, v.y, v.z} - box_.centre;
    const int a = std::clamp(int((std::atan2(p.x, p.z) / kTau + .5f) * kAz), 0, kAz - 1), e = std::clamp(int((std::atan2(p.y, std::hypot(p.x, p.z)) / kPi + .5f) * kEl), 0, kEl - 1);
    gHead[e][a] = std::max(gHead[e][a], length(p));
  }
  for (int pass = 0; pass < 24; pass++) for (int e = 0; e < kEl; e++) for (int a = 0; a < kAz; a++) if (gHead[e][a] == 0) {
    float s = 0; int n = 0;
    for (auto [de, da] : {std::pair{0, 1}, {0, kAz - 1}, {1, 0}, {-1, 0}}) if (e + de >= 0 && e + de < kEl) if (const float q = gHead[e + de][(a + da) % kAz]; q > 0) { s += q; n++; }
    if (n) gHead[e][a] = s / float(n);
  }
  for (int a = 0; a < kAz; a++) for (float* f : {&gHead[kEl - 1][a]}) *f = std::max(*f, box_.half.y);
}

Fit Parts::fit(const BodyMesh& m) const {
  const HeadBox b = headBox(m);
  Fit f;
  f.wrist = length(m.joints[HandL]-m.joints[ForearmL]);
  f.shin = length(m.joints[FootL]-m.joints[ShinL]);
  const auto pelvis = m.joints[Pelvis];
  const float y = pelvis.y + m.height*.055f;
  float width=.08f, front=pelvis.z, back=pelvis.z;
  for (auto& v : m.vertices) if (v.part==0 && std::fabs(v.y-y)<.035f) {
    width=std::max(width,std::fabs(v.x));
    front=std::max(front,v.z);
    back=std::min(back,v.z);
  }
  f.waist={0,y-pelvis.y,(front+back)*.5f-pelvis.z};
  f.waistScale={std::max(.9f,(width+.024f)/.18f),m.height/1.75f,std::max(.95f,((front-back)*.5f+.025f)/.132f)};
  f.head = b.centre - m.joints[Head];
  f.headScale = {b.half.x / box_.half.x, b.half.y / box_.half.y, b.half.z / box_.half.z};
  f.shoulder = std::clamp(armGirth(m) / armGirth_, .7f, 1.9f);
  f.backAt = backDepth(m);
  f.back = std::clamp(length(m.joints[ArmL] - m.joints[ArmR]) / .34f, .8f, 1.5f);
  f.hand = std::clamp(m.height / 1.7f, .8f, 1.3f);
  // Find the palm centre in neutral hand space so held weapons sit inside the grip rather than outside the wrist.
  Vec3 palm{};
  int palmN = 0;
  for (const auto& v : m.vertices) {
    if (v.bone0 == HandR && v.weight0 >= 128) {
      palm += rotate(m.align[HandR], Vec3{v.x, v.y, v.z} - m.joints[HandR]);
      palmN++;
    }
  }
  f.handAt = palmN ? palm * (1.f / float(palmN)) : Vec3{0, -.08f * f.hand, 0};
  return f;
}

const std::vector<std::string>& Parts::names(const std::string& slot) {
  static std::map<std::string, std::vector<std::string>> all;
  auto& n = all[slot];
  if (n.empty()) { n.push_back("none"); for (auto& p : table()) if (p.fits(slot)) n.push_back(p.name); }
  return n;
}

void Parts::add(Renderer& r, const std::string& slot, const std::string& name, bool fine, const Fit& f, Color a, Color b, std::vector<RigPart>& out) {
  for (auto& p : table()) {
    if (!p.fits(slot) || name != p.name || !p.at) continue;
    const bool left = slot == "offhand";
    auto model = [&](bool flip) {
      const auto [it, fresh] = models_.try_emplace(slot + "/" + name + (fine ? "+" : "") + (flip ? "<" : ""), -1);
      // Sample slender blades, ears and helmet rims more closely than broad armor.
      const float size = p.place == FittedHead ? (fine ? .008f : .014f) :
                         p.place == OnHead ? (fine ? .0115f : .018f) :
                         (p.place == InHand || p.place == EitherHand) ? (fine ? .011f : .019f) :
                         fine ? .0155f : (p.flap > 0 ? .020f : .028f);
      if (fresh) it->second = sample(r, p, size, flip);
      return it->second;
    };
    RigPart q;
    q.tintA = a; q.tintB = b; q.ownTints = true; q.emissive = p.emissive;
    switch (p.place) {
      case FittedHead: case OnHead: q.bone = Head; q.model = model(false); q.at = f.head; q.scale = f.headScale; out.push_back(q); break;
      case OnShoulder: case OneShoulder: for (bool right : {false, true}) {
        if (right && p.place == OneShoulder) break;
        q.bone = right ? ArmR : ArmL; q.model = model(right); q.scale = Vec3{1, 1, 1} * ((name=="sport caps" || name=="ray mantle" || name=="orbit shells" || name=="rail plates" || name=="thorn petals") ? std::min(f.shoulder,1.36f) : std::min(f.shoulder,p.maxFit)); out.push_back(q); } break;
      case OnWaist:
        q.bone=Pelvis; q.model=model(false); q.at=f.waist; q.scale=f.waistScale;
        out.push_back(q);
        break;
      case OnWrist: case OneWrist: case OnShin: {
        bool wrist=p.place!=OnShin;
        float girth=std::clamp((f.hand+f.shoulder)*.5f,.85f,1.42f);
        q.scale={girth,wrist ? f.wrist/.25f : f.shin/.41f,girth};
        if (wrist) q.at.y=-f.wrist;
        for (bool right : {false,true}) {
          if (right && p.place==OneWrist) break;
          q.bone=wrist ? (right?ForearmR:ForearmL) : (right?ShinR:ShinL);
          q.model=model(right);
          out.push_back(q);
        }
        break;
      }
      case OnBack:
        q.bone = Chest; q.at = {0, .17f * f.hand, f.backAt + .02f}; q.scale = Vec3{1, 1, 1} * f.back;
        if (p.flap > 0) for (bool right : {false, true}) { q.model = model(right); q.at.x = right ? -.05f : .05f; q.flap = right ? p.flap : -p.flap; out.push_back(q); }
        else { q.model = model(false); out.push_back(q); }
        break;
      case EitherHand: case InHand:
        q.bone = left ? HandL : HandR; q.model = model(left); q.at = f.handAt;
        if (left) q.at.x = -q.at.x;
        q.scale = Vec3{1, 1, 1} * f.hand; out.push_back(q); break;
      case OffHand: q.bone = ForearmL; q.model = model(false); q.at = {.02f, -.18f * f.hand, .02f}; q.scale = Vec3{1, 1, 1} * f.hand; out.push_back(q); break;
      case OnTail: break;
    }
    return;
  }
}

TailShape Parts::tail(Renderer& r, const std::string& name, bool fine) {
  TailShape t;
  const int kind = name == "cat" ? 0 : name == "lizard" ? 1 : name == "devil" ? 2 : name == "fox" ? 3 : -1;
  if (kind < 0) return t;
  const int n = kind == 1 ? 9 : 10;
  t.step = .088f; t.root = {0, .01f, -.10f}; t.droop = kind == 1 ? .30f : .16f;
  for (int i = 0; i < n; i++) {
    const auto [it, fresh] = models_.try_emplace("tail/" + name + std::to_string(i) + (fine ? "+" : ""), -1);
    if (fresh) {
      const float u = float(i) / float(n - 1), rad = kind == 0 ? .026f : kind == 1 ? lerp(.085f, .014f, u) : kind == 2 ? .017f : .03f + .065f * std::sin(u * 2.9f);
      const Part p{"", "", OnTail, {-.12f, -.12f, -.12f}, {.12f, .12f, .05f}, [=](Vec3 q) {
        if (kind == 2 && i == n - 1) return uint8_t(std::fabs(q.y) < .014f && std::fabs(q.x) < .075f * clamp01((q.z + .11f) * 9) && q.z < .03f ? TintB : Air);
        const bool in = cone(q, {0, 0, .01f}, {0, 0, -.09f}, rad, rad * .96f);
        const bool tip = (kind == 0 && i % 3 == 2) || (kind == 3 && i >= n - 3) || (kind == 1 && q.y < -rad * .45f);
        return uint8_t(in ? (tip ? TintB : TintA) : kind == 1 && std::fabs(q.x) < .012f && q.y > 0 && q.y < rad + .035f * (1 - u) * std::fabs(wave(q.z * 36)) ? TintB : Air); }};
      it->second = sample(r, p, fine ? .0155f : .02f, false);
    }
    t.pieces.push_back(it->second);
  }
  return t;
}

}  // namespace neo
