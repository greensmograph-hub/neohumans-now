// Conventions in the neutral pose: facing +z, left is +x, arms hang down.
//   rotX(-a) swings a limb forward, rotX(+a) back; rotX(+a) on the spine leans forward.
//   rotZ(+a) lifts the left arm sideways, rotZ(-a) the right.
#include "client/animation.h"

namespace neo {
namespace {

void stand(Pose& p, float t, float seed) {
  const float b = std::sin(t * 1.9f + seed);
  p.r[Spine] = rotX(.03f + .015f * b);
  p.r[Chest] = rotX(.02f * b);
  p.r[ArmL] = rotZ(.16f) * rotX(.05f);
  p.r[ArmR] = rotZ(-.16f) * rotX(.05f);
  p.r[ForearmL] = rotX(-.25f);
  p.r[ForearmR] = rotX(-.25f);
  p.r[ThighL] = rotZ(.09f);
  p.r[ThighR] = rotZ(-.09f);
}

void run(Pose& p, float phase, float effort, bool crouch) {
  const float a = phase * kPi, s = std::sin(a), c = std::cos(a);
  const float swing = lerp(.42f, 1.0f, effort), knee = lerp(.55f, 1.75f, effort);
  const float bend = crouch ? .7f : 0;
  p.r[Pelvis] = rotY(-s * .18f) * rotX(lerp(.02f, .18f, effort) + bend * .4f);
  p.r[Spine] = rotY(s * .22f) * rotX(lerp(.03f, .16f, effort) + bend * .35f);
  p.r[Head] = rotX(-lerp(.04f, .24f, effort) - bend * .5f);
  p.r[ThighL] = rotX(-s * swing - bend);
  p.r[ThighR] = rotX(s * swing - bend);
  p.r[ShinL] = rotX(std::max(0.f, c) * knee + .12f + bend * 1.3f);
  p.r[ShinR] = rotX(std::max(0.f, -c) * knee + .12f + bend * 1.3f);
  const float arm = lerp(.35f, 1.05f, effort), elbow = lerp(.3f, 1.6f, effort);
  p.r[ArmL] = rotZ(.14f) * rotX(s * arm);
  p.r[ArmR] = rotZ(-.14f) * rotX(-s * arm);
  p.r[ForearmL] = rotX(-elbow);
  p.r[ForearmR] = rotX(-elbow);
  p.offset.y = std::fabs(c) * .07f * effort - .03f - bend * .22f;
}

void fly(Pose& p, float speed01, float t, float seed) {
  // Hovering upright at rest; stretched out behind one fist at speed.
  const float k = speed01, w = std::sin(t * 2.3f + seed) * .06f;
  p.r[Spine] = rotX(-.08f * k);
  p.r[Head] = rotX(-.75f * k);
  p.r[ArmR] = nlerp(rotZ(-.35f) * rotX(-.15f), rotX(-2.9f), smoothstep(.35f, .8f, k));
  p.r[ForearmR] = nlerp(rotX(-.35f), Quat{}, k);
  p.r[ArmL] = nlerp(rotZ(.35f) * rotX(-.15f), rotZ(.18f) * rotX(.15f), k);
  p.r[ForearmL] = nlerp(rotX(-.35f), rotX(-.1f), k);
  p.r[ThighL] = rotX(lerp(-.12f, .12f, k) + w);
  p.r[ThighR] = rotX(lerp(-.5f, .05f, k) - w);
  p.r[ShinL] = rotX(lerp(.25f, .1f, k));
  p.r[ShinR] = rotX(lerp(.9f, .25f, k));
  p.r[FootL] = p.r[FootR] = rotX(.9f);
}

// Lying flat (rootTransform sees to that). The crawl, or, going fast or deep, like a dolphin.
void swim(Pose& p, float phase, float effort, bool dolphin) {
  const float a = phase * kPi * 1.3f;
  p.r[Head] = rotX(-.7f);
  p.r[FootL] = p.r[FootR] = rotX(.9f);
  if (dolphin) {
    const float s = std::sin(a * 1.2f), c = std::sin(a * 1.2f - .9f), e = .25f + .35f * effort;
    p.r[Spine] = rotX(s * e * .6f); p.r[Pelvis] = rotX(-s * e * .4f);
    p.r[ThighL] = p.r[ThighR] = rotX(-c * e); p.r[ShinL] = p.r[ShinR] = rotX(.25f + std::max(0.f, c) * e * 1.6f);
    p.r[ArmL] = rotZ(.12f) * rotX(.15f); p.r[ArmR] = rotX(-2.95f); p.r[ForearmL] = rotX(-.1f);
    return;
  }
  p.r[Spine] = rotY(std::sin(a) * .35f);
  p.r[ArmL] = rotZ(.2f) * rotX(-a); p.r[ArmR] = rotZ(-.2f) * rotX(-a - kPi);
  p.r[ForearmL] = rotX(-.35f); p.r[ForearmR] = rotX(-.35f);
  const float k = std::sin(a * 3) * .32f;
  p.r[ThighL] = rotX(k); p.r[ThighR] = rotX(-k); p.r[ShinL] = rotX(.2f); p.r[ShinR] = rotX(.2f);
}

void act(Pose& p, const Unit& u) {
  const float t = clamp01(u.actTime / std::max(u.actLength, .01f));
  // 0 wound up, 1 struck: the blow lands early and holds.
  const float hit = smoothstep(.12f, .34f, t), back = 1 - smoothstep(.7f, 1, t), wind = 1 - hit;
  switch (u.act) {
    case Act::Strike:
      switch (u.combo % 3) {
        case 1:  // right cross
          p.r[Spine] = rotY(lerp(-.5f, .75f, hit) * back) * rotX(.15f);
          p.r[ArmR] = rotX(-1.55f * (hit + .2f * wind)); p.r[ForearmR] = rotX(-2.0f * wind);
          p.r[ArmL] = rotX(-.7f); p.r[ForearmL] = rotX(-1.9f);
          p.r[ThighL] = rotX(-.55f); p.r[ThighR] = rotX(.45f); p.r[ShinL] = rotX(.45f); p.r[ShinR] = rotX(.25f);
          break;
        case 2:  // left hook
          p.r[Spine] = rotY(lerp(.6f, -.8f, hit) * back) * rotX(.1f);
          p.r[ArmL] = rotX(-1.5f) * rotZ(lerp(1.1f, -.3f, hit)); p.r[ForearmL] = rotX(-1.1f * wind - .3f);
          p.r[ArmR] = rotX(-.7f); p.r[ForearmR] = rotX(-1.9f);
          p.r[ThighR] = rotX(-.55f); p.r[ThighL] = rotX(.45f); p.r[ShinR] = rotX(.45f); p.r[ShinL] = rotX(.25f);
          break;
        default:  // uppercut, rising onto the toes
          p.r[Spine] = rotY(.5f * hit * back) * rotX(lerp(.5f, -.3f, hit));
          p.r[ArmR] = rotX(lerp(.6f, -2.6f, hit)); p.r[ForearmR] = rotX(lerp(-1.6f, -.5f, hit));
          p.r[ArmL] = rotX(.3f) * rotZ(.5f); p.r[ForearmL] = rotX(-1.2f);
          p.r[ThighL] = rotX(lerp(-.8f, -.1f, hit)); p.r[ShinL] = rotX(lerp(1.2f, .1f, hit)); p.r[ThighR] = rotX(lerp(-.3f, .3f, hit)); p.r[ShinR] = rotX(lerp(.9f, .1f, hit));
          p.offset.y += lerp(-.2f, .12f, hit) * back;
      }
      break;
    case Act::Shoot:
      p.r[Spine] = rotY(.35f);
      p.r[ArmR] = rotY(-.35f) * rotX(-1.5f + .12f * (1 - t)); p.r[ForearmR] = Quat{};
      p.r[ArmL] = rotY(-.8f) * rotX(-1.35f); p.r[ForearmL] = rotX(-.35f);
      break;
    case Act::Beam:
      p.r[Spine] = rotX(.12f);
      p.r[ArmR] = rotX(-1.5f) * rotZ(.12f); p.r[ArmL] = rotX(-1.5f) * rotZ(-.12f);
      p.r[ForearmL] = p.r[ForearmR] = rotX(-.05f);
      if (u.move == Move::Ground) { p.r[ThighL] = rotX(-.6f); p.r[ShinL] = rotX(.6f); p.r[ThighR] = rotX(.5f); }
      break;
    case Act::Cast: {
      const float up = lerp(-1.2f, -2.4f, hit);
      p.r[Spine] = rotX(lerp(.1f, -.15f, hit));
      p.r[ArmR] = rotZ(-.5f) * rotX(up); p.r[ArmL] = rotZ(.35f) * rotX(lerp(-.4f, -1.5f, hit));
      p.r[ForearmR] = rotX(-.4f); p.r[ForearmL] = rotX(-.3f);
      break;
    }
    case Act::Slam:
      p.r[Spine] = rotX(lerp(-.45f, .75f, hit) * back);
      p.r[ArmR] = rotZ(-.25f) * rotX(lerp(-2.8f, -.8f, hit)); p.r[ArmL] = rotZ(.25f) * rotX(lerp(-2.8f, -.8f, hit));
      p.r[ForearmL] = p.r[ForearmR] = rotX(-.2f);
      p.r[ThighL] = rotX(-.9f * hit); p.r[ThighR] = rotX(-.5f * hit); p.r[ShinL] = rotX(1.2f * hit); p.r[ShinR] = rotX(1.3f * hit);
      p.offset.y -= .3f * hit * back;
      break;
    case Act::Hurl: {
      const float th = smoothstep(.35f, .6f, t);
      p.r[Spine] = rotX(lerp(-.45f, .6f, th));
      p.r[ArmR] = rotZ(-.2f) * rotX(lerp(-2.9f, -1.0f, th)); p.r[ArmL] = rotZ(.2f) * rotX(lerp(-2.9f, -1.0f, th));
      p.r[ForearmL] = p.r[ForearmR] = rotX(-.3f);
      p.r[ThighL] = rotX(-.6f * th); p.r[ThighR] = rotX(.5f * th); p.r[ShinL] = rotX(.6f * th);
      break;
    }
    case Act::GetUp: p.offset.y -= .6f * (1 - t); p.r[Spine] = rotX(1.0f * (1 - t)); p.r[ThighL] = rotX(-1.6f * (1 - t)); p.r[ShinL] = rotX(2.0f * (1 - t)); p.r[ShinR] = rotX(1.6f * (1 - t)); break;
    case Act::Lift: {   // down for it, then up with a heave
      const float up = smoothstep(.25f, .8f, t);
      p.r[Spine] = rotX(lerp(1.0f, -.15f, up));
      p.r[ArmR] = rotZ(-.2f) * rotX(lerp(-.9f, -2.9f, up)); p.r[ArmL] = rotZ(.2f) * rotX(lerp(-.9f, -2.9f, up));
      p.r[ThighL] = rotX(lerp(-1.3f, -.2f, up)); p.r[ThighR] = rotX(lerp(-1.1f, .1f, up)); p.r[ShinL] = rotX(lerp(1.6f, .25f, up)); p.r[ShinR] = rotX(lerp(1.5f, .15f, up));
      p.offset.y -= .35f * (1 - up);
      break;
    }
    case Act::Swing: {  // both hands, from behind one shoulder to past the other
      p.r[Spine] = rotY(lerp(-.9f, 1.0f, hit) * back) * rotX(.15f + .2f * hit);
      p.r[ArmR] = rotY(lerp(-.7f, .5f, hit)) * rotX(lerp(-2.0f, -1.35f, hit)); p.r[ArmL] = rotY(lerp(-.9f, .3f, hit)) * rotX(lerp(-1.8f, -1.35f, hit));
      p.r[ForearmL] = p.r[ForearmR] = rotX(-.5f * wind - .1f);
      p.r[ThighL] = rotX(-.6f); p.r[ThighR] = rotX(.45f); p.r[ShinL] = rotX(.5f); p.r[ShinR] = rotX(.25f);
      break;
    }
    case Act::None: break;
  }
}

// Arms only, so that legs go on walking, flying or leaping underneath.
void carry(Pose& p, const Unit& u, const Object& o) {
  if (u.held && !o.club) {        // braced behind it
    p.r[Spine] = rotX(.3f); p.r[Head] = rotX(-.15f);
    p.r[ArmR] = rotZ(-.25f) * rotX(-1.35f); p.r[ArmL] = rotZ(.25f) * rotX(-1.35f);
    p.r[ForearmL] = p.r[ForearmR] = rotX(-.35f);
    if (length(xz(u.vel)) < .4f) { p.r[ThighL] = rotX(-.8f); p.r[ShinL] = rotX(.9f); p.r[ThighR] = rotX(.5f); p.r[ShinR] = rotX(.3f); p.offset.y = -.1f; }
  } else if (o.club) {            // over the shoulder
    p.r[ArmR] = rotZ(-.25f) * rotX(-.9f); p.r[ForearmR] = rotX(-1.7f);
    p.r[ArmL] = rotY(-.5f) * rotX(-1.1f); p.r[ForearmL] = rotX(-1.3f);
  } else {                        // overhead
    p.r[Spine] = rotX(-.06f);
    p.r[ArmR] = rotZ(-.22f) * rotX(-2.95f); p.r[ArmL] = rotZ(.22f) * rotX(-2.95f);
    p.r[ForearmL] = p.r[ForearmR] = rotX(-.18f);
  }
}
}  // namespace

// Turns the thing so that its broad side faces forward.
static Quat broadside(const Object& o) {
  Quat q = o.box.x < o.box.z ? rotY(kPi / 2) : Quat{};
  if (o.chunk && o.box.y < std::min(o.box.x, o.box.z) * .7f) q = rotX(-kPi / 2) * q;   // a slab is stood on its edge
  return q;
}

Mat4 heldTransform(const Unit& u, const Object& o, Vec3 handL, Vec3 handR, float yaw) {
  const Vec3 fwd = yawDir(yaw), mid = (handL + handR) * .5f, half{0, o.box.y * .5f, 0};
  const float t = clamp01(u.actTime / std::max(u.actLength, .01f));
  Vec3 at;    // of the object's middle
  Quat q;
  if (o.club) {
    // Gripped a little way up the trunk.
    Vec3 dir = normalize(Vec3{0, 1, 0} - fwd * .75f);
    if (u.act == Act::Swing) {
      const float hit = smoothstep(.1f, .42f, t), a = lerp(1.9f, -1.5f, hit);
      dir = normalize(yawDir(yaw - a) + Vec3{0, lerp(.6f, .1f, hit), 0});
    } else if (u.act == Act::Lift) dir = normalize(Vec3{0, 1, 0} - fwd * (.75f * t));
    q = fromTo({0, 1, 0}, dir) * rotY(yaw);
    at = handR + dir * (o.box.y * .5f - std::min(o.box.y * .12f, u.height * .35f));
  } else if (u.act == Act::Swing) {
    // Overhead and down in front, like a hammer.
    const float hit = smoothstep(.1f, .42f, t), a = lerp(-.3f, 1.75f, hit), arm = u.height * .45f + o.box.y * .4f;
    at = u.pos + Vec3{0, u.height * .6f, 0} + Vec3{0, std::cos(a) * arm, 0} + fwd * (std::sin(a) * (arm + u.radius()));
    at.y = std::max(at.y, u.pos.y + o.box.y * .4f);
    q = rotY(yaw) * rotX(a);
  } else if (u.held) {
    q = rotY(yaw) * broadside(o);
    const float deep = std::min({o.box.x, o.box.z, o.chunk ? o.box.y : 99.f});
    const float tall = o.chunk && o.box.y < std::min(o.box.x, o.box.z) * .7f ? std::min(o.box.x, o.box.z) : o.box.y;
    at = u.pos + fwd * (u.radius() + .3f * u.scale.ratio + deep * .5f) + Vec3{0, tall * .5f + .1f, 0};
  } else {
    q = rotY(yaw);
    at = mid + half + Vec3{0, .02f, 0} - fwd * (o.box.z > 3 ? .15f * u.scale.ratio : 0);
  }
  // On its way up from where it stood.
  const float k = smoothstep(0, .24f * std::sqrt(std::max(u.scale.ratio, .6f)), o.since);
  if (k < 1) { q = nlerp(rotY(o.fromYaw) * rotX(o.fromLean), q, k); at = lerp(o.from + half, at, k); }
  return makeTransform(at, q) * translation(half * -1.f);
}

Mat4 thrownTransform(const Object& o, float alpha) {
  const Vec3 v = normalize(Vec3{o.vel.x, 0, o.vel.z});
  const Quat q = axisAngle(length(v) > .1f ? normalize(Vec3{v.z, .25f, -v.x}) : Vec3{1, 0, 0}, lerp(o.prevTumble, o.tumble, alpha)) * rotY(o.yaw);
  return makeTransform(lerp(o.prevPos, o.pos, alpha), q) * translation({0, -o.box.y * .5f, 0});
}

Pose targetPose(const Unit& u, float time, const Object* held) {
  Pose p;
  const float seed = float(u.id) * 1.7f, speed = length(xz(u.vel));
  const float natural = 7 * std::sqrt(u.scale.ratio);  // speed at which this size is flat out
  if (u.def->aquatic) return p;   // one piece; the whole of it pitches and rolls
  if (u.down || (u.dazed > 0 && u.move == Move::Ground)) {
    p.r[ArmL] = rotZ(1.1f); p.r[ArmR] = rotZ(-.8f) * rotX(-.5f); p.r[ForearmR] = rotX(-.9f);
    p.r[ThighL] = rotZ(.25f); p.r[ThighR] = rotZ(-.2f) * rotX(-.4f); p.r[ShinR] = rotX(.8f);
    return p;
  }
  switch (u.move) {
    case Move::Ground:
      if (speed > .35f) run(p, u.stridePhase, clamp01(speed / natural), u.crouched);
      else { stand(p, time, seed); if (u.crouched) { p.r[ThighL] = rotX(-1.3f); p.r[ThighR] = rotX(-.7f); p.r[ShinL] = rotX(1.6f); p.r[ShinR] = rotX(1.7f); p.r[Spine] = rotX(.5f); p.r[Head] = rotX(-.4f); p.offset.y = -.42f; }
             else if (u.alert == Alert::Fighting || u.sinceHit < 3) { p.r[ThighL] = rotX(-.35f); p.r[ThighR] = rotX(.25f); p.r[ShinL] = rotX(.3f); p.r[ShinR] = rotX(.25f); p.r[ArmL] = rotX(-.7f); p.r[ArmR] = rotX(-.55f); p.r[ForearmL] = p.r[ForearmR] = rotX(-1.6f); p.offset.y = -.04f; } }
      break;
    case Move::Air: fly(p, clamp01(speed / u.def->flySpeed), time, seed); break;
    case Move::Water:
      if (speed > 1.2f) swim(p, u.stridePhase, clamp01(speed / std::max(u.def->swimSpeed, 1.f)), u.diving || speed > 9);
      else {  // treading water
        run(p, time * 1.1f + seed, .45f, false);
        p.r[ArmL] = rotZ(1.2f + .3f * std::sin(time * 4 + seed)); p.r[ArmR] = rotZ(-1.2f + .3f * std::sin(time * 4 + seed));
      }
      break;
    case Move::Thrown: {
      const float f = time * 13 + seed;
      p.r[Spine] = rotX(-.4f);
      p.r[ArmL] = rotZ(1.4f + .5f * std::sin(f)); p.r[ArmR] = rotZ(-1.4f + .5f * std::cos(f));
      p.r[ThighL] = rotX(-.6f + .5f * std::sin(f * .8f)); p.r[ThighR] = rotX(-.3f + .5f * std::cos(f * .9f));
      p.r[ShinL] = rotX(.7f); p.r[ShinR] = rotX(.5f);
      break;
    }
    case Move::Leap: {
      const float t = clamp01(u.leapTime / u.leapLength), up = 1 - smoothstep(.35f, .8f, t);
      p.r[Spine] = rotX(lerp(.5f, .1f, up));
      p.r[ThighL] = rotX(-1.5f + .6f * up); p.r[ThighR] = rotX(lerp(-1.3f, .35f, up)); p.r[ShinL] = rotX(1.8f); p.r[ShinR] = rotX(lerp(1.7f, .5f, up));
      p.r[ArmR] = rotZ(-.2f) * rotX(lerp(-2.9f, -2.2f, up)); p.r[ArmL] = rotZ(.3f) * rotX(lerp(-2.9f, .4f, up)); p.r[ForearmL] = p.r[ForearmR] = rotX(-.3f);
      break;
    }
    case Move::Dash:
      if (u.def->flies) fly(p, 1, time, seed);
      else { run(p, u.stridePhase, 1, false); p.r[Spine] = rotX(.55f); p.r[Head] = rotX(-.5f); p.r[ArmL] = rotX(1.1f); p.r[ArmR] = rotX(1.1f); p.r[ForearmL] = p.r[ForearmR] = rotX(-.1f); }
      break;
    case Move::Travel: break;   // below
  }
  if (u.move == Move::Travel) { run(p, u.stridePhase, 1, false); poseTravel(p, u, time); }
  if (held) carry(p, u, *held);
  if (u.act != Act::None) act(p, u);
  return p;
}

void blendPose(Pose& c, const Pose& t, float dt, float ratio) {
  const float k = 1 - std::exp(-dt * 26 / std::pow(std::max(ratio, .5f), .45f));
  for (int b = 0; b < kBones; b++) c.r[b] = nlerp(c.r[b], t.r[b], k);
  c.offset = lerp(c.offset, t.offset, k);
}

Mat4 rootTransform(const Unit& u, float alpha, float base) {
  const Vec3 pos = lerp(u.prevPos, u.pos, alpha);
  const float yaw = u.prevYaw + wrapAngle(u.yaw - u.prevYaw) * alpha;
  const float s = u.height / base;
  Quat lean;
  float pivot = base * .55f;
  if (u.move == Move::Air) lean = rotZ(lerp(u.prevBank, u.bank, alpha)) * rotX(lerp(u.prevPitch, u.pitch, alpha));
  else if (u.move == Move::Travel) lean = leanTravel(u, alpha);
  else if (u.move == Move::Water && (u.def->aquatic || !u.down)) { lean = rotZ(lerp(u.prevBank, u.bank, alpha)) * rotX(lerp(u.prevPitch, u.pitch, alpha)); if (u.def->hull) pivot = base * u.def->draught; else if (u.def->aquatic) pivot = base * .5f; }
  else if (u.move == Move::Dash && u.def->flies) lean = rotX(1.25f);
  else if (u.move == Move::Thrown && u.hardThrown) lean = rotX(-std::min(u.moveTime * 2.2f, 1.f) * 1.2f - u.moveTime * 7 / std::sqrt(u.scale.ratio));
  else if (u.move == Move::Leap && u.moving) lean = rotX(u.leapTime / u.leapLength * .4f);
  else if (u.down || (u.dazed > 0 && u.move == Move::Ground)) { lean = rotX(-kPi / 2); pivot = base * .07f; }
  const Quat q = rotY(yaw) * lean;
  // Turn about the middle of the body, not the feet. A body lying down rests on its back.
  const Mat4 m = makeTransform(pos + Vec3{0, pivot * s, 0}, q, {s, s, s});
  const bool lying = u.down && !u.def->aquatic && u.move != Move::Thrown;
  return m * translation({0, lying ? -base * .5f : -pivot, 0});
}

}  // namespace neo
