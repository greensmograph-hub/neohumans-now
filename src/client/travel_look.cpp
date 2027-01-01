// What crossing the city in style looks like: poses, and the ropes, flames, boards and streaks that
// go with them. How each style moves is in game/travel.cpp.
#include "client/client.h"

namespace neo {

static const TravelStyle& styleOf(const Unit& u) { return u.def->travel[size_t(u.trip.style)]; }

bool travelHidden(const Unit& u) { return u.move == Move::Travel && u.trip.phase == Trip::Gone; }

// p holds a flat-out run when it arrives here, which is most of what sprinting and wall running need.
void poseTravel(Pose& p, const Unit& u, float time) {
  const Trip& t = u.trip;
  const float wave = std::sin(time * 9 + float(u.id));
  const auto tuck = [&] {
    p = {};
    p.r[Spine] = rotX(.75f); p.r[Head] = rotX(.35f);
    p.r[ThighL] = rotX(-1.9f); p.r[ThighR] = rotX(-1.7f); p.r[ShinL] = p.r[ShinR] = rotX(2.0f);
    p.r[ArmL] = rotX(-1.1f) * rotZ(.2f); p.r[ArmR] = rotX(-1.1f) * rotZ(-.2f); p.r[ForearmL] = p.r[ForearmR] = rotX(-1.3f);
  };
  const auto spread = [&] {   // wide open at the top of a fall
    p = {};
    p.r[Spine] = rotX(.25f); p.r[Head] = rotX(-.35f);
    p.r[ArmL] = rotZ(1.5f + .1f * wave) * rotX(-.3f); p.r[ArmR] = rotZ(-1.3f - .1f * wave) * rotX(-.5f); p.r[ForearmL] = p.r[ForearmR] = rotX(-.5f);
    p.r[ThighL] = rotX(-1.1f); p.r[ThighR] = rotX(.3f); p.r[ShinL] = rotX(1.4f); p.r[ShinR] = rotX(.9f);
  };
  switch (styleOf(u).motion) {
    case Motion::Sprint:
      p.r[Spine] = rotX(.42f); p.r[Head] = rotX(-.5f);
      break;
    case Motion::Leap: {
      p = {};
      if (t.phase != Trip::Airborne) {
        p.r[Spine] = rotX(.8f); p.r[Head] = rotX(-.5f); p.r[ThighL] = rotX(-1.6f); p.r[ThighR] = rotX(-1.3f); p.r[ShinL] = p.r[ShinR] = rotX(1.9f);
        p.r[ArmL] = rotX(.9f); p.r[ArmR] = rotX(-.6f); p.offset.y = -.42f;
        break;
      }
      const float q = clamp01(t.phaseTime / t.length), up = 1 - smoothstep(.3f, .7f, q);
      p.r[Spine] = rotX(lerp(.45f, .05f, up)); p.r[Head] = rotX(-.4f);
      p.r[ThighL] = rotX(lerp(-1.3f, -1.5f, up)); p.r[ThighR] = rotX(lerp(-.9f, .45f, up)); p.r[ShinL] = rotX(1.7f); p.r[ShinR] = rotX(lerp(1.2f, .5f, up));
      p.r[ArmR] = rotZ(-.25f) * rotX(lerp(-1.2f, -2.8f, up)); p.r[ArmL] = rotZ(.6f) * rotX(lerp(-1.2f, .5f, up)); p.r[ForearmL] = p.r[ForearmR] = rotX(-.35f);
      break;
    }
    case Motion::Flip: case Motion::Swing:
      if (t.phase == Trip::OnLine) {
        p = {};
        const float back = std::clamp(u.vel.y * .05f, -.8f, .8f);   // legs trail on the way down and kick through on the way up
        const Bone arm = t.leftHand ? ArmL : ArmR, other = t.leftHand ? ArmR : ArmL, lower = t.leftHand ? ForearmR : ForearmL;
        const float s = t.leftHand ? 1.f : -1.f;
        p.r[Spine] = rotX(-.1f - back * .2f); p.r[Head] = rotX(-.25f);
        p.r[arm] = rotX(-3.0f) * rotZ(s * .05f);
        p.r[other] = rotZ(-s * .7f) * rotX(.35f - back * .5f); p.r[lower] = rotX(-.6f);
        p.r[ThighL] = rotX(.15f - back * 1.2f); p.r[ThighR] = rotX(-.45f - back * 1.1f); p.r[ShinL] = rotX(.5f); p.r[ShinR] = rotX(1.1f);
      } else if (t.phase == Trip::Airborne) { if (t.spinRate > 0) tuck(); else spread(); }
      break;
    case Motion::Surf: {
      p = {};
      const float lean = u.bank;
      p.r[Spine] = rotX(.3f) * rotZ(-lean * .5f); p.r[Chest] = rotY(-.5f); p.r[Head] = rotY(-.8f);
      p.r[ThighL] = rotZ(.42f) * rotX(-.5f); p.r[ThighR] = rotZ(-.42f) * rotX(-.3f); p.r[ShinL] = rotX(.75f); p.r[ShinR] = rotX(.5f);
      p.r[ArmL] = rotZ(1.35f + lean * .6f + .05f * wave) * rotX(-.2f); p.r[ArmR] = rotZ(-1.15f + lean * .6f) * rotX(.15f); p.r[ForearmL] = p.r[ForearmR] = rotX(-.4f);
      p.offset.y = -.14f;
      break;
    }
    case Motion::Teleport:
      p = {};
      p.r[Spine] = rotX(.45f); p.r[ThighL] = rotX(-.9f); p.r[ThighR] = rotX(-.4f); p.r[ShinL] = rotX(1.2f); p.r[ShinR] = rotX(1.0f);
      p.r[ArmL] = rotZ(.9f) * rotX(.3f); p.r[ArmR] = rotZ(-.9f) * rotX(.3f); p.r[ForearmL] = p.r[ForearmR] = rotX(-1.f); p.offset.y = -.22f;
      break;
    case Motion::Jet: {
      p = {};
      const float k = clamp01(length(xz(u.vel)) / styleOf(u).speed), shake = .03f * std::sin(time * 47 + float(u.id));
      p.r[Spine] = rotX(-.06f); p.r[Head] = rotX(-.75f * k);
      p.r[ArmL] = rotZ(lerp(.55f, .2f, k) + shake) * rotX(.35f * k); p.r[ArmR] = rotZ(-lerp(.55f, .2f, k) - shake) * rotX(.35f * k);
      p.r[ForearmL] = p.r[ForearmR] = rotX(-.2f);
      p.r[ThighL] = rotZ(.06f) * rotX(.05f - .25f * (1 - k)); p.r[ThighR] = rotZ(-.06f) * rotX(.1f); p.r[ShinL] = rotX(.12f + .3f * (1 - k)); p.r[ShinR] = rotX(.1f);
      p.r[FootL] = p.r[FootR] = rotX(.8f);
      break;
    }
  }
}

// How the whole body leans, and the turn it makes away from its heading.
Quat leanTravel(const Unit& u, float alpha) {
  const Trip& t = u.trip;
  switch (styleOf(u).motion) {
    case Motion::Flip: case Motion::Swing:
      if (t.phase == Trip::OnWall) return rotX(-.75f);
      if (t.phase == Trip::OnLine) {   // hang along the line
        const Vec3 r = normalize(t.anchor - u.chest());
        const Vec3 own = rotate(rotY(-u.yaw), r);
        return nlerp(Quat{}, fromTo({0, 1, 0}, own), .75f);
      }
      return rotX(lerp(t.prevSpin, t.spin, alpha));
    case Motion::Surf: return rotZ(lerp(u.prevBank, u.bank, alpha)) * rotX(lerp(u.prevPitch, u.pitch, alpha)) * rotY(1.15f);
    case Motion::Jet: return rotZ(lerp(u.prevBank, u.bank, alpha)) * rotX(lerp(u.prevPitch, u.pitch, alpha));
    default: return {};
  }
}

void Client::drawTravel(const Unit& u, UnitView& v, const Look& l, const Mat4* bones, float alpha, float dt) {
  // What was left behind fades even after the trip is over.
  for (auto& q : v.wakeline) q.age += dt;
  const bool going = u.move == Move::Travel && !u.down;
  if (going) { const TravelStyle& s = styleOf(u); v.wakeFx = s.fx; v.wakeColor = s.color; }
  const bool ice = v.wakeFx == "ice", water = v.wakeFx == "water";
  const float life = ice ? 1.5f : water ? .55f : v.wakeFx == "flame" ? .22f : .3f;
  size_t gone = 0;
  while (gone < v.wakeline.size() && v.wakeline[gone].age > life) gone++;
  v.wakeline.erase(v.wakeline.begin(), v.wakeline.begin() + long(gone));
  const float ratio = u.scale.ratio, size = std::max(ratio, .25f);
  const Vec3 feet = lerp(u.prevPos, u.pos, alpha);
  const bool ribbon = ice || water || v.wakeFx == "streak" || v.wakeFx == "light";
  if (going && ribbon && u.trip.phase != Trip::Gone && length(u.vel) > 4 * u.scale.pace && (v.wakeline.empty() || length(v.wakeline.back().pos - feet) > .6f * size)) v.wakeline.push_back({feet, 0});
  if (v.wakeline.size() > 1 && ribbon) {
    std::vector<Vertex3> t;
    Vec3 pa, pb;
    for (size_t i = 0; i <= v.wakeline.size(); i++) {
      const bool tip = i == v.wakeline.size();
      if (tip && !going) break;
      const Vec3 at = tip ? feet + (ice ? yawDir(u.trip.heading) * (.8f * size) : Vec3{}) : v.wakeline[i].pos, from = i ? v.wakeline[i - 1].pos : v.wakeline[1].pos;
      const float k = tip ? 1 : 1 - v.wakeline[i].age / life;
      const Vec3 way = i ? at - from : from - at;
      if (ice || water) {   // a slab under the feet, sinking as it melts
        const Vec3 side = normalize(Vec3{way.z, 0, -way.x}) * ((ice ? .55f : .9f * k + .2f) * size), down{0, -(ice ? .45f : .7f) * size * (.3f + .7f * k) - (1 - k) * .5f, 0};
        const Vec3 a = at - side + Vec3{0, -.06f * size, 0}, b = at + side + Vec3{0, -.06f * size, 0};
        if (i) {
          const Color c = mix(v.wakeColor, rgb(0xffffff), ice ? .35f * k : .2f), d = mix(v.wakeColor, rgb(0x10405c), ice ? .25f : .5f);
          for (Vec3 p : {pa, pb, b, pa, b, a}) t.push_back({p, c});
          for (auto& [e0, e1] : {std::pair{pa, a}, std::pair{b, pb}}) for (Vec3 p : {e0, e1, e1 + down, e0, e1 + down, e0 + down}) t.push_back({p, d});
        }
        pa = a; pb = b;
      } else if (i) {   // streaks at chest and shins
        const Vec3 side = normalize(cross(way, cam_.back));
        for (auto& [h, w] : {std::pair{.66f, .34f}, std::pair{.2f, .2f}}) {
          const Vec3 up{0, u.height * h, 0}, wide = side * (w * size * (.3f + .7f * k));
          const Color c = withAlpha(v.wakeColor, .2f * k * k), z = withAlpha(v.wakeColor, .2f * std::max(k - .08f, 0.f) * std::max(k - .08f, 0.f));
          for (auto& x : {Vertex3{from + up - wide, z}, {from + up + wide, z}, {at + up + wide, c}, {from + up - wide, z}, {at + up + wide, c}, {at + up - wide, c}}) t.push_back(x);
        }
      }
    }
    if (!t.empty()) { if (ice || water) r_->solid(t.data(), int(t.size())); else r_->glow(t.data(), int(t.size())); }
  }
  if (!going) return;

  const Trip& trip = u.trip;
  // The library's own look for styles that draw nothing of theirs here.
  if (const TravelStyle& s = styleOf(u); dt > 0 && s.fx.empty() && !s.rule.empty() && trip.phase != Trip::OnWall) fx_.sustain("travel_" + s.rule, trip.airborne ? u.chest() : feet, size, dt, s.color);
  const auto joint = [&](Bone b) { return transform(bones[b], l.rig->joints[b]); };
  if (trip.phase == Trip::OnLine) {
    // The line flies out to the wall, then snaps straight.
    const Vec3 hand = joint(trip.leftHand ? HandL : HandR), end = lerp(hand, trip.anchor, clamp01((trip.phaseTime + kTick * alpha) / .1f));
    const Vec3 side = normalize(cross(end - hand, cam_.back)) * (.055f * std::max(size, .6f));
    const Color c = v.wakeColor;
    const Vertex3 t[] = {{hand - side, c}, {hand + side, c}, {end + side, c}, {hand - side, c}, {end + side, c}, {end - side, c}};
    r_->solid(t, 6);
  }
  if (trip.thrust > .02f && v.wakeFx == "flame") {
    const Vec3 down = normalize(joint(FootL) - joint(ThighL) + joint(FootR) - joint(ThighR));
    std::vector<Vertex3> t;
    const auto flame = [&](Vec3 at, Vec3 dir, float len, float wide) {
      len *= 1 + .25f * std::sin(time_ * 61 + at.x * 7);
      const Vec3 s = normalize(cross(dir, cam_.back)) * wide, tip = at + dir * len;
      const Color out = withAlpha(v.wakeColor, .75f), none = withAlpha(v.wakeColor, 0), core = withAlpha(rgb(0xfff8e8), 1);
      for (auto& x : {Vertex3{at - s, out}, {at + s, out}, {tip, none}, {at - s * .5f, core}, {at + s * .5f, core}, {at + dir * (len * .55f), none}}) t.push_back(x);
      if (dt > 0 && hash2f(int(time_ * 60), int(at.x * 31)) < .35f) fx_.trail(at + dir * len * .8f, .2f * size, rgb(0xb8b4b0), true);
    };
    const float len = (.5f + 1.7f * trip.thrust) * size;
    flame(joint(FootL), down, len, .17f * size); flame(joint(FootR), down, len, .17f * size);
    if (u.def->flies) { flame(joint(HandL), down, len * .45f, .1f * size); flame(joint(HandR), down, len * .45f, .1f * size); }
    r_->glow(t.data(), int(t.size()));
    r_->light({joint(FootL) + down * (.5f * size), 4 + 3 * size, toVec3(v.wakeColor) * (1.4f * trip.thrust)});
  }
  if (water) {   // the board
    const Vec3 on = yawDir(trip.heading) * (1.15f * size), side = normalize(Vec3{on.z, 0, -on.x}) * (.3f * size), c = feet + Vec3{0, .02f, 0};
    const Color top = l.costume.accent, edge = mix(top, rgb(0), .45f);
    const Vec3 nose = c + on + Vec3{0, .18f * size, 0}, tail = c - on, lower{0, -.1f * size, 0};
    Vertex3 t[] = {{tail - side * .6f, top}, {c - side, top}, {c + side, top}, {tail - side * .6f, top}, {c + side, top}, {tail + side * .6f, top}, {c - side, top}, {nose, top}, {c + side, top},
                   {c - side, edge}, {nose, edge}, {c - side + lower, edge}, {c + side, edge}, {nose, edge}, {c + side + lower, edge}};
    r_->solid(t, 15);
  }
  if (dt > 0 && (ice || water) && hash2f(int(time_ * 60), u.id) < .6f) fx_.trail(feet + Vec3{0, -.3f * size, 0} - yawDir(trip.heading) * (.8f * size), .4f * size, ice ? rgb(0xe8f8ff) : rgb(0xd0ecf4), true);
  if (dt > 0 && v.wakeFx == "streak" && u.trip.speed > 30 && hash2f(int(time_ * 60), u.id) < .3f) fx_.beam("lightning", u.chest(), feet + Vec3{0, u.height * .2f, 0} - yawDir(trip.heading) * (2.5f * size), .08f, v.wakeColor, .08f);
}

}  // namespace neo
