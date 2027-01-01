// Conventions in the neutral pose: facing +z, left is +x, arms hang down.
//   rotX(-a) swings a limb forward, rotX(+a) back; rotX(+a) on the spine leans forward.
//   rotZ(+a) lifts the left arm sideways, rotZ(-a) the right.
#include "client/animation.h"

namespace neo {
namespace {

void stand(Pose& p, float t, float seed) {
  // Athletic staggered idle modeled on UAL1 Idle_Loop: subtle hip turn, soft knees, breathing chest.
  const float b = std::sin(t * 2.1f + seed), sway = std::sin(t * 1.05f + seed * 1.3f);
  p.r[Pelvis] = rotY(-.14f + .02f * sway) * rotX(-.04f);
  p.r[Spine] = rotX(.08f + .02f * b) * rotZ(.015f * sway);
  p.r[Chest] = rotY(.06f) * rotX(.03f * b);
  p.r[Head] = rotY(.11f - .02f * sway) * rotX(-.03f - .015f * b);
  p.r[ArmL] = rotZ(.15f + .02f * b) * rotX(.04f);
  p.r[ArmR] = rotZ(-.15f - .02f * b) * rotX(.06f);
  p.r[ForearmL] = rotX(-.30f - .03f * b);
  p.r[ForearmR] = rotX(-.34f - .03f * b);
  p.r[ThighL] = rotZ(.08f) * rotX(-.14f);
  p.r[ThighR] = rotZ(-.08f) * rotX(.08f);
  p.r[ShinL] = rotX(.18f);
  p.r[ShinR] = rotX(.16f);
  p.r[FootL] = rotX(-.04f);
  p.r[FootR] = rotX(-.14f);
  p.offset.y = -.02f + .008f * b;
}

void crouchIdle(Pose& p, float t, float seed) {
  // Low stealth crouch modeled on UAL1 Crouch_Idle_Loop: deep forward lean, head level, asymmetric knees.
  const float b = std::sin(t * 2.2f + seed);
  p.r[Pelvis] = rotX(.28f) * rotY(-.08f);
  p.r[Spine] = rotX(.40f + .02f * b);
  p.r[Chest] = rotX(.24f + .02f * b) * rotY(.08f);
  p.r[Head] = rotX(-.52f - .02f * b) * rotY(.06f);
  p.r[ArmL] = rotZ(.22f) * rotX(-.35f);
  p.r[ArmR] = rotZ(-.22f) * rotX(-.42f);
  p.r[ForearmL] = rotX(-1.05f);
  p.r[ForearmR] = rotX(-1.25f);
  p.r[ThighL] = rotZ(.12f) * rotX(-1.55f);
  p.r[ThighR] = rotZ(-.08f) * rotX(-1.05f);
  p.r[ShinL] = rotX(1.50f);
  p.r[ShinR] = rotX(1.75f);
  p.r[FootL] = rotX(.12f);
  p.r[FootR] = rotX(-.24f);
  p.offset.y = -.44f + .01f * b;
}

void combatIdle(Pose& p, float t, float seed) {
  // Boxer/brawler guard modeled on UAL1 Punch_Jab/Cross rest pose: angled hips, fists up, light bounce.
  const float b = std::sin(t * 4.2f + seed);
  p.r[Pelvis] = rotY(-.22f) * rotX(.08f);
  p.r[Spine] = rotX(.16f + .02f * b);
  p.r[Chest] = rotY(.14f) * rotX(.08f);
  p.r[Head] = rotY(.16f) * rotX(-.12f);
  p.r[ArmL] = rotZ(.28f) * rotX(-.78f + .04f * b);
  p.r[ArmR] = rotZ(-.24f) * rotX(-.62f - .04f * b);
  p.r[ForearmL] = rotX(-1.55f);
  p.r[ForearmR] = rotX(-1.75f);
  p.r[ThighL] = rotZ(.10f) * rotX(-.36f);
  p.r[ThighR] = rotZ(-.10f) * rotX(.24f);
  p.r[ShinL] = rotX(.36f + .04f * b);
  p.r[ShinR] = rotX(.30f + .04f * b);
  p.r[FootL] = rotX(-.05f);
  p.r[FootR] = rotX(-.18f);
  p.offset.y = -.05f + .015f * b;
}

void run(Pose& p, float phase, float effort, bool crouch) {
  // Walk/Jog/Sprint/Crouch stride modeled on UAL1 Walk_Loop, Jog_Fwd_Loop, Sprint_Loop & Crouch_Fwd_Loop.
  const float a = phase * kPi, s = std::sin(a), c = std::cos(a);
  const float swing = lerp(.44f, 1.12f, effort), knee = lerp(.62f, 1.72f, effort);
  const float bend = crouch ? .72f : 0.f;
  // Pelvis yaw + subtle lateral roll; chest counter-twists; head stabilizes gaze forward.
  p.r[Pelvis] = rotY(-s * lerp(.12f, .20f, effort)) * rotZ(s * lerp(.03f, .09f, effort)) * rotX(lerp(.04f, .28f, effort) + bend * .38f);
  p.r[Spine] = rotY(s * lerp(.08f, .18f, effort)) * rotX(lerp(.06f, .18f, effort) + bend * .42f);
  p.r[Chest] = rotY(s * lerp(.14f, .36f, effort)) * rotZ(-s * lerp(.02f, .07f, effort)) * rotX(lerp(.04f, .12f, effort) + bend * .20f);
  p.r[Head] = rotY(-s * lerp(.08f, .26f, effort)) * rotX(-lerp(.06f, .28f, effort) - bend * .55f);
  // Legs: asymmetric forward drive & trailing recovery + ankle push-off/heel-strike.
  p.r[ThighL] = rotX(-s * swing - .12f * effort - bend * 1.15f);
  p.r[ThighR] = rotX(s * swing - .12f * effort - bend * 1.15f);
  p.r[ShinL] = rotX(std::max(0.f, c) * knee + lerp(.12f, .20f, effort) + bend * 1.45f);
  p.r[ShinR] = rotX(std::max(0.f, -c) * knee + lerp(.12f, .20f, effort) + bend * 1.45f);
  p.r[FootL] = rotX(lerp(-.18f, .42f, clamp01(.5f + .5f * c)) * lerp(.6f, 1.f, effort));
  p.r[FootR] = rotX(lerp(-.18f, .42f, clamp01(.5f - .5f * c)) * lerp(.6f, 1.f, effort));
  // Arms: elbow bends tighter on the forward pump and opens on backswing.
  const float arm = lerp(.36f, 1.10f, effort), elbowBase = lerp(.38f, 1.45f, effort);
  p.r[ArmL] = rotZ(.14f) * rotX(s * arm);
  p.r[ArmR] = rotZ(-.14f) * rotX(-s * arm);
  p.r[ForearmL] = rotX(-(elbowBase + std::max(0.f, -s) * .35f * effort));
  p.r[ForearmR] = rotX(-(elbowBase + std::max(0.f, s) * .35f * effort));
  p.offset.y = std::fabs(c) * lerp(.03f, .085f, effort) - .03f - bend * .28f;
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
        case 1:  // right cross (modeled on UAL1 Punch_Cross: hip-to-chest whip, head locked on target)
          p.r[Pelvis] = rotY(lerp(-.32f, .34f, hit) * back) * rotX(.08f);
          p.r[Spine] = rotY(lerp(-.22f, .32f, hit) * back) * rotX(.16f);
          p.r[Chest] = rotY(lerp(-.20f, .52f, hit) * back) * rotX(.08f);
          p.r[Head] = rotY(lerp(.25f, -.38f, hit) * back) * rotX(-.10f);
          p.r[ArmR] = rotX(-1.58f * (hit + .18f * wind)) * rotZ(-.12f * wind);
          p.r[ForearmR] = rotX(-2.05f * wind - .08f);
          p.r[ArmL] = rotX(-.78f) * rotZ(.26f); p.r[ForearmL] = rotX(-1.95f);
          p.r[ThighL] = rotX(-.58f); p.r[ThighR] = rotX(.48f); p.r[ShinL] = rotX(.50f); p.r[ShinR] = rotX(.28f);
          p.r[FootR] = rotX(.22f * hit);
          p.offset.y -= .06f * hit * back;
          break;
        case 2:  // left hook (modeled on UAL2 Melee_Hook: deep hip drive, wide hooking arm, weight drop)
          p.r[Pelvis] = rotY(lerp(.45f, -.52f, hit) * back) * rotX(.12f);
          p.r[Spine] = rotY(lerp(.28f, -.36f, hit) * back) * rotX(.18f);
          p.r[Chest] = rotY(lerp(.25f, -.55f, hit) * back) * rotZ(-.12f * hit);
          p.r[Head] = rotY(lerp(-.30f, .42f, hit) * back) * rotX(-.08f);
          p.r[ArmL] = rotX(-1.48f) * rotZ(lerp(1.18f, -.38f, hit)); p.r[ForearmL] = rotX(-1.25f * wind - .55f);
          p.r[ArmR] = rotX(-.75f) * rotZ(-.24f); p.r[ForearmR] = rotX(-1.95f);
          p.r[ThighR] = rotX(-.62f); p.r[ThighL] = rotX(.42f); p.r[ShinR] = rotX(.62f); p.r[ShinL] = rotX(.32f);
          p.offset.y -= .12f * hit * back;
          break;
        default:  // uppercut, coiling low then exploding onto the toes
          p.r[Pelvis] = rotY(lerp(-.25f, .35f, hit) * back) * rotX(lerp(.22f, -.10f, hit));
          p.r[Spine] = rotY(.35f * hit * back) * rotX(lerp(.42f, -.22f, hit));
          p.r[Chest] = rotY(.32f * hit * back) * rotX(lerp(.20f, -.18f, hit));
          p.r[Head] = rotY(-.28f * hit * back) * rotX(-.12f);
          p.r[ArmR] = rotX(lerp(.65f, -2.65f, hit)); p.r[ForearmR] = rotX(lerp(-1.65f, -.55f, hit));
          p.r[ArmL] = rotX(.3f) * rotZ(.52f); p.r[ForearmL] = rotX(-1.25f);
          p.r[ThighL] = rotX(lerp(-.85f, -.1f, hit)); p.r[ShinL] = rotX(lerp(1.25f, .1f, hit)); p.r[ThighR] = rotX(lerp(-.35f, .3f, hit)); p.r[ShinR] = rotX(lerp(.95f, .1f, hit));
          p.r[FootL] = p.r[FootR] = rotX(.28f * hit * back);
          p.offset.y += lerp(-.22f, .14f, hit) * back;
      }
      break;
    case Act::Shoot: {
      // Modeled on UAL1 Pistol_Shoot: crisp early muzzle recoil kick that settles back on target.
      const float recoil = std::sin(clamp01(t * 3.2f) * kPi) * (1.f - smoothstep(.32f, .7f, t));
      p.r[Pelvis] = rotY(-.18f);
      p.r[Spine] = rotY(.22f) * rotX(.06f - .05f * recoil);
      p.r[Chest] = rotY(.18f) * rotX(-.08f * recoil);
      p.r[Head] = rotY(-.22f) * rotX(.04f * recoil);
      p.r[ArmR] = rotY(-.32f) * rotX(-1.52f - .24f * recoil); p.r[ForearmR] = rotX(-.12f * recoil);
      p.r[ArmL] = rotY(-.78f) * rotX(-1.38f - .20f * recoil); p.r[ForearmL] = rotX(-.38f - .10f * recoil);
      break;
    }
    case Act::Beam:
      p.r[Spine] = rotX(.14f); p.r[Chest] = rotX(.06f);
      p.r[Head] = rotX(-.12f);
      p.r[ArmR] = rotX(-1.52f) * rotZ(.12f); p.r[ArmL] = rotX(-1.52f) * rotZ(-.12f);
      p.r[ForearmL] = p.r[ForearmR] = rotX(-.06f);
      if (u.move == Move::Ground) { p.r[ThighL] = rotX(-.62f); p.r[ShinL] = rotX(.62f); p.r[ThighR] = rotX(.52f); p.offset.y -= .06f; }
      break;
    case Act::Cast: {
      // Modeled on UAL1 Spell_Simple_Shoot: angled caster hips, head locked forward, crisp arm thrust.
      const float up = lerp(-1.15f, -2.35f, hit);
      p.r[Pelvis] = rotY(-.36f * back);
      p.r[Spine] = rotX(lerp(.12f, -.10f, hit)) * rotY(.14f * hit);
      p.r[Chest] = rotY(.26f * hit * back) * rotX(lerp(.06f, -.12f, hit));
      p.r[Head] = rotY(.30f * back) * rotX(-.08f);
      p.r[ArmR] = rotZ(-.46f) * rotX(up); p.r[ArmL] = rotZ(.38f) * rotX(lerp(-.45f, -1.55f, hit));
      p.r[ForearmR] = rotX(lerp(-.85f, -.25f, hit)); p.r[ForearmL] = rotX(-.35f);
      p.offset.y += .03f * hit * back;
      break;
    }
    case Act::Slam:
      p.r[Spine] = rotX(lerp(-.45f, .75f, hit) * back);
      p.r[Chest] = rotX(lerp(-.20f, .25f, hit) * back);
      p.r[ArmR] = rotZ(-.25f) * rotX(lerp(-2.85f, -.75f, hit)); p.r[ArmL] = rotZ(.25f) * rotX(lerp(-2.85f, -.75f, hit));
      p.r[ForearmL] = p.r[ForearmR] = rotX(-.2f);
      p.r[ThighL] = rotX(-.92f * hit); p.r[ThighR] = rotX(-.52f * hit); p.r[ShinL] = rotX(1.25f * hit); p.r[ShinR] = rotX(1.35f * hit);
      p.offset.y -= .32f * hit * back;
      break;
    case Act::Hurl: {
      // Modeled on UAL2 OverhandThrow: hip/chest windup coil, deep forward lunge, overhead whip.
      const float th = smoothstep(.32f, .60f, t);
      p.r[Pelvis] = rotY(lerp(-.40f, .48f, th) * back) * rotX(lerp(-.10f, .28f, th));
      p.r[Spine] = rotX(lerp(-.38f, .48f, th)) * rotY(lerp(-.20f, .25f, th) * back);
      p.r[Chest] = rotY(lerp(-.25f, .38f, th) * back) * rotX(lerp(-.15f, .18f, th));
      p.r[Head] = rotY(lerp(.30f, -.38f, th) * back);
      p.r[ArmR] = rotZ(-.22f) * rotX(lerp(-2.95f, -.95f, th)); p.r[ArmL] = rotZ(.22f) * rotX(lerp(-2.95f, -1.05f, th));
      p.r[ForearmL] = p.r[ForearmR] = rotX(lerp(-.55f, -.22f, th));
      p.r[ThighL] = rotX(-.78f * th); p.r[ThighR] = rotX(.52f * th); p.r[ShinL] = rotX(.78f * th); p.r[ShinR] = rotX(.35f * th);
      p.offset.y -= .16f * th * back;
      break;
    }
    case Act::GetUp: {
      // Modeled on UAL2 LayToIdle: two-stage rise (roll & prop on hand -> tuck knees -> stand).
      const float prop = smoothstep(0.f, .45f, t), rise = smoothstep(.35f, 1.f, t);
      const float roll = (1.f - rise) * std::sin(prop * kPi);
      p.offset.y -= lerp(.62f, 0.f, rise);
      p.r[Pelvis] = rotX(lerp(-.45f, .25f, prop) * (1.f - rise)) * rotZ(-.34f * roll);
      p.r[Spine] = rotX(lerp(.3f, .95f, prop) * (1.f - rise));
      p.r[Head] = rotX(-.35f * (1.f - rise));
      p.r[ArmR] = rotZ(-.45f * roll) * rotX(-1.1f * roll); p.r[ForearmR] = rotX(-.8f * roll);
      p.r[ThighL] = rotX(-1.55f * (1.f - rise)); p.r[ShinL] = rotX(1.95f * (1.f - rise));
      p.r[ThighR] = rotX(-1.15f * (1.f - rise)); p.r[ShinR] = rotX(1.75f * (1.f - rise));
      break;
    }
    case Act::Lift: {   // down for it, then up with a heave
      const float up = smoothstep(.25f, .8f, t);
      p.r[Pelvis] = rotX(lerp(.35f, -.05f, up));
      p.r[Spine] = rotX(lerp(.75f, -.12f, up));
      p.r[ArmR] = rotZ(-.2f) * rotX(lerp(-.9f, -2.9f, up)); p.r[ArmL] = rotZ(.2f) * rotX(lerp(-.9f, -2.9f, up));
      p.r[ThighL] = rotX(lerp(-1.3f, -.2f, up)); p.r[ThighR] = rotX(lerp(-1.1f, .1f, up)); p.r[ShinL] = rotX(lerp(1.6f, .25f, up)); p.r[ShinR] = rotX(lerp(1.5f, .15f, up));
      p.offset.y -= .35f * (1 - up);
      break;
    }
    case Act::Swing: {  // Modeled on UAL1 Sword_Attack: full hip + chest coil and sweeping cleave
      p.r[Pelvis] = rotY(lerp(-.45f, .55f, hit) * back) * rotX(.10f);
      p.r[Spine] = rotY(lerp(-.45f, .50f, hit) * back) * rotX(.16f + .18f * hit);
      p.r[Chest] = rotY(lerp(-.32f, .68f, hit) * back);
      p.r[Head] = rotY(lerp(.35f, -.48f, hit) * back);
      p.r[ArmR] = rotY(lerp(-.7f, .5f, hit)) * rotX(lerp(-2.05f, -1.35f, hit)); p.r[ArmL] = rotY(lerp(-.9f, .3f, hit)) * rotX(lerp(-1.85f, -1.35f, hit));
      p.r[ForearmL] = p.r[ForearmR] = rotX(-.55f * wind - .1f);
      p.r[ThighL] = rotX(-.65f); p.r[ThighR] = rotX(.48f); p.r[ShinL] = rotX(.58f); p.r[ShinR] = rotX(.30f);
      p.offset.y -= .08f * hit * back;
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
      else if (u.crouched) crouchIdle(p, time, seed);
      else if (u.alert == Alert::Fighting || u.sinceHit < 3) combatIdle(p, time, seed);
      else stand(p, time, seed);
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
  // Reactive upper-body hit flinch (modeled on UAL1 Hit_Chest).
  if (u.hitFlash > .08f && u.move != Move::Thrown) {
    const float fl = clamp01(u.hitFlash) * .32f;
    p.r[Spine] = p.r[Spine] * rotX(-fl * .65f);
    p.r[Chest] = p.r[Chest] * rotX(-fl);
    p.r[Head] = p.r[Head] * rotX(-fl * .75f);
  }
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
