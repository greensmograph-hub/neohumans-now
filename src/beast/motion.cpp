// Conventions: facing +z, left is +x. rotX(+a) tips the nose down, rotY(+a) turns it left,
// rotZ(+a) lifts the left side.
#include "beast/motion.h"
#include "core/random.h"

namespace neo {
namespace {

float ease(float v, float to, float rate, float dt) { return lerp(v, to, 1 - std::exp(-rate * dt)); }
float frac(float v) { return v - std::floor(v); }

// Bends a chain of bones so that it ends at `to`, starting from a guess that is already bent the
// right way. Lengths stay as they are.
void reach(std::vector<Vec3>& j, const std::vector<float>& len, Vec3 to) {
  const Vec3 from = j[0];
  const size_t n = len.size();
  float all = 0;
  for (float l : len) all += l;
  const Vec3 d = to - from;
  if (length(d) > all * .998f) { Vec3 dir = normalize(d); for (size_t i = 0; i < n; i++) j[i + 1] = j[i] + dir * len[i]; return; }
  for (int k = 0; k < 7; k++) {
    j[n] = to;
    for (size_t i = n; i-- > 1;) j[i] = j[i + 1] + normalize(j[i] - j[i + 1]) * len[i];
    j[0] = from;
    for (size_t i = 0; i < n; i++) j[i + 1] = j[i] + normalize(j[i + 1] - j[i]) * len[i];
    if (length(j[n] - to) < all * .004f) break;
  }
}

// When in its stride each leg lands. Three patterns, which the body slides between as it speeds up.
float footfall(int pair, int pairs, bool right, int gait) {
  const float side = right ? .5f : 0;
  if (pairs == 1) return side;
  if (pairs > 2) return gait == 0 ? frac(float(pair) * .28f + side) : .5f * float((pair + int(right)) % 2);   // a wave, then tripods
  if (gait == 0) return frac(float(pair) * .25f + side);                            // walk: one foot at a time
  if (gait == 1) return .5f * float((pair + int(right)) % 2);                       // trot: diagonal pairs
  return pair == 0 ? (right ? .10f : 0) : (right ? .58f : .47f);                    // gallop: hind feet, then fore feet
}

}  // namespace

void BeastMotion::step(const Beast& b, const Skeleton& sk, const BeastDoing& d) {
  const size_t n = sk.bones.size();
  turn_.assign(n, Quat{}); at_.resize(n); world_.resize(n);
  for (size_t i = 0; i < n; i++) at_[i] = sk.bones[i].pos;
  const float dt = fresh_ ? 10.f : d.dt, t = d.time + d.seed * 3.7f, scale = d.scale;
  const float metres = sk.height * scale;
  // Big bodies answer slowly.
  const float quick = 1 / std::pow(std::max(metres, .3f), .35f);

  // ---- what the body is doing, smoothed ----
  const Vec3 fwd = yawDir(d.yaw), left{fwd.z, 0, -fwd.x};
  const float ground = length(xz(d.vel)), v = ground / scale;
  if (!fresh_ && d.dt > 0) yawRate_ = ease(yawRate_, std::clamp(wrapAngle(d.yaw - lastYaw_) / d.dt, -6.f, 6.f), 9, d.dt); else if (fresh_) yawRate_ = 0;
  lastYaw_ = d.yaw;
  const bool flying = d.mode == BeastMode::Air, wet = d.mode == BeastMode::Water, thrown = d.mode == BeastMode::Thrown, leaping = d.mode == BeastMode::Leap;
  const bool grounded = d.mode == BeastMode::Ground || d.mode == BeastMode::Dash;
  air_ = ease(air_, flying && !d.down, 5 * quick, dt); swim_ = ease(swim_, wet && !d.down, 4, dt); fall_ = ease(fall_, d.down, 7 * quick, dt);
  loose_ = ease(loose_, !grounded || d.down, 9 * quick, dt); crouch_ = ease(crouch_, d.crouched, 8, dt);
  const float reachRound = sk.length * .35f, turning = std::fabs(yawRate_) * reachRound;
  const float pace = v + (sk.legs ? turning : 0);
  go_ = ease(go_, pace * scale > .12f * std::sqrt(metres) ? 1.f : 0.f, 10 * quick, dt);
  drift_ = lerp(drift_, Vec3{dot(d.vel, left), 0, dot(d.vel, fwd)} * (1 / scale), 1 - std::exp(-10 * dt));
  speed_ = ease(speed_, length(d.vel), 4, dt); climb_ = ease(climb_, d.vel.y, 4, dt);

  // ---- the gait, from speed against leg length ----
  const float leg = std::max(sk.legs ? sk.legLength : sk.length * .25f, 1e-3f), legM = leg * scale;
  const float froude = (pace * scale) * (pace * scale) / (9.81f * legM);
  bool stiff = false;
  for (auto& l : b.limbs) stiff |= l.kind == LimbKind::Leg && l.end == LimbEnd::Pad;
  const int pairs = std::max(1, sk.legs / 2);
  const float wantGait = froude < .45f ? 0.f : froude < 2.6f || stiff || pairs != 2 || metres > 9 ? 1.f : 2.f;
  gait_ = ease(gait_, wantGait, 5, dt);
  float strideLen = leg * std::clamp(1.35f + 1.5f * std::sqrt(froude), 1.3f, 7.f);
  const float fastest = 2.6f / std::pow(std::max(legM, .03f), .38f);         // strides a second this size can manage
  strideLen = std::max(strideLen, pace / fastest);
  const float rate = pace / strideLen;
  const float duty = std::clamp(std::min(lerp(.66f, .40f, clamp01(froude / 3)), 1.15f * leg / strideLen), .12f, .7f);
  if (!fresh_) { stride_ = frac(stride_ + rate * d.dt); }
  effort_ = ease(effort_, clamp01(froude / 3), 6, dt);
  const float beat = stride_ * kTau;

  // ---- attacks: a wind-up, a blow that lands early, and a recovery ----
  const float a = d.act == BeastAct::None ? 1.f : clamp01(d.actAt);
  const float wind = smoothstep(0, .16f, a) * (1 - smoothstep(.16f, .32f, a)), hit = smoothstep(.16f, .32f, a) * (1 - smoothstep(.55f, 1, a)), held = smoothstep(0, .2f, a) * (1 - smoothstep(.8f, 1, a));
  const float hand = d.combo % 2 ? -1.f : 1.f;
  float jaw = .04f + .03f * std::sin(t * 1.7f), headPitch = 0, headYaw = 0, neckPitch = 0, neckYaw = 0, tailYaw = 0, tailPitch = 0, bodyPitch = 0, bodyYaw = 0, lunge = 0, rear = 0;
  switch (d.act) {
    case BeastAct::Bite: neckPitch = -.55f * wind + .30f * hit; headPitch = -.15f * wind - .1f * hit; lunge = -.10f * wind + .30f * hit; jaw = smoothstep(0, .2f, a) * (1 - smoothstep(.30f, .38f, a)) * .85f; neckYaw = hand * .25f * wind; break;
    case BeastAct::Peck: neckPitch = -.5f * wind + .75f * hit; headPitch = .2f * hit; lunge = .15f * hit; jaw = .3f * wind; break;
    case BeastAct::Gore: headPitch = .75f * wind - .55f * hit; neckPitch = .5f * wind - .35f * hit; lunge = -.12f * wind + .38f * hit; bodyPitch = .12f * wind - .12f * hit; break;
    case BeastAct::TailSweep: bodyYaw = hand * (-.5f * wind + 2.4f * hit); tailYaw = hand * (.5f * wind - .9f * hit); tailPitch = .1f * hit; neckYaw = -bodyYaw * .25f; break;
    case BeastAct::Slam: rear = wind + held * .25f - hit * .7f; neckPitch = .4f * hit; jaw = .6f * held; break;
    case BeastAct::Claw: rear = .35f * (wind + hit); neckPitch = -.2f * wind; jaw = .4f * held; lunge = .18f * hit; break;
    case BeastAct::Breath: neckPitch = -.35f * wind + .05f * held; jaw = .9f * held; headPitch = .05f * std::sin(t * 31) * held; lunge = -.05f * held; break;
    case BeastAct::Roar: neckPitch = -.45f * held; headPitch = -.25f * held; jaw = (.85f + .1f * std::sin(t * 40)) * held; headYaw = .15f * std::sin(t * 9) * held; rear = .15f * held; break;
    case BeastAct::Lash: lunge = .1f * hit; jaw = .3f * held; break;
    case BeastAct::None: break;
  }
  if (d.down) jaw = .3f;

  // ---- the trunk of the body ----
  const float bounceRate = gait_ > 1.5f ? 1.f : 2.f;
  const float bob = -std::cos(beat * bounceRate + .6f) * leg * lerp(.012f, .055f, effort_) * go_ * (1 - loose_);
  const float gallop = clamp01(gait_ - 1) * go_ * (1 - loose_);
  bodyPitch += std::sin(beat - .6f) * .11f * gallop;
  const float sway = sk.legs == 2 ? std::sin(beat) * .07f * go_ : sk.legs ? std::sin(beat) * .025f * go_ * (1 - gallop) : 0;
  Vec3 lift{0, bob - leg * .28f * crouch_, lunge * std::min(leg, sk.length * .5f)};
  lift.y += std::sin(t * 1.6f) * .006f * sk.height * (1 - loose_);
  bodyYaw *= 1 - fall_;
  // Rearing up turns the body about the hind feet.
  const bool canRear = sk.legs >= 4;
  const Vec3 hip = sk.bones[size_t(sk.hips)].pos;
  const float up = canRear ? rear * .55f : rear * .22f;
  Quat body = rotY(bodyYaw) * rotZ(sway) * rotX(bodyPitch - up);
  Vec3 middle = sk.bones[size_t(sk.root)].pos;
  middle = hip + rotate(rotX(-up), middle - hip) + lift;
  // Down: over onto the side, or for a many-legged crawler onto the back with the legs curled up.
  const bool crawler = sk.legs >= 6;
  const float rollTo = (crawler ? 2.9f : 1.45f) * (frac(d.seed * .37f) < .5f ? 1.f : -1.f);
  if (fall_ > .001f && sk.legs) {
    body = body * rotZ(rollTo * fall_);
    middle.y = lerp(middle.y, crawler ? std::max(sk.girth, .05f) * 1.0f : sk.halfWidth * .95f, fall_);
  } else if (fall_ > .001f) middle.y = lerp(middle.y, std::min(middle.y, sk.girth * 1.05f), fall_);

  // ---- the spine: a direction for each bone, compared with the body ----
  bool fluke = false;
  for (auto& p : b.parts) fluke |= p.kind == PartKind::Fluke;
  const float crawl = sk.legs ? 0.f : (1 - loose_), swimming = swim_ + air_ * (sk.limbs.empty() ? 1.f : .15f);
  const float waveLen = sk.length * (sk.legs ? 1.1f : .75f);
  if (!fresh_) wave_ = frac(wave_ + d.dt * (crawl > .5f ? std::min(v / waveLen, 2.4f / std::sqrt(std::max(sk.length * scale, .2f)) + .2f) : (.25f + std::min(speed_ / std::max(sk.length * scale, .1f), 2.2f / std::sqrt(std::max(sk.length * scale, .15f))) * .9f)));
  const float slither = crawl * lerp(.16f, .62f, go_);
  const float stroke = swimming * lerp(.16f, .34f, clamp01(speed_ / (2 + sk.length * scale)));
  const int front = sk.spine - 1, neckFrom = sk.shoulders + 1;
  const float idle = (1 - go_) * (1 - fall_);
  headYaw += .35f * idle * (valueNoise(t * .35f, d.seed, 3) - .5f) * (d.alert ? .6f : 2.f);
  for (int i = 0; i < sk.spine; i++) {
    const float along = float(i) / float(std::max(front, 1));
    float yaw = 0, pitch = 0;
    const float ph = wave_ * kTau + (1 - along) * sk.length / waveLen * -kTau;
    yaw += slither * std::sin(ph) * (.5f + .5f * (1 - along));
    const float amp = stroke * (.15f + 1.25f * (1 - along) * (1 - along));
    (fluke ? pitch : yaw) += amp * std::sin(ph);
    yaw += std::clamp(yawRate_ * .10f, -.4f, .4f) * (along - .5f) * 1.6f * (1 - fall_);
    if (i < sk.hips) {             // tail
      const float k = float(sk.hips - i) / float(std::max(sk.hips, 1));
      const float lag = std::sin(t * 1.5f * quick + 1 - k * 2.4f) * .16f + std::sin(beat - k * 2) * .12f * go_;
      if (sk.legs) yaw += lag * k * (1 - fall_);
      yaw += -std::clamp(yawRate_ * .22f, -.9f, .9f) * k + tailYaw * (.4f + k);
      pitch += std::sin(t * 1.1f * quick - k * 1.5f) * .05f * k + tailPitch - std::cos(beat * 2 - k) * .05f * go_ * k + .18f * k * gallop - .25f * k * fall_;
    }
    if (i >= sk.hips && i < neckFrom && sk.hips < sk.shoulders) pitch += std::sin(beat - .9f) * .30f * gallop * (float(i - sk.hips) / float(sk.shoulders - sk.hips + 1) - .5f) * -2.f;   // the back bends and stretches at a gallop
    if (i >= neckFrom) {           // neck: holds steady while the body works, and aims
      const float k = float(i - neckFrom + 1) / float(std::max(1, front - neckFrom + 1));
      pitch += neckPitch * k - bodyPitch * k * .8f + up * k * .8f + std::cos(beat * bounceRate) * .035f * go_ * k + .16f * effort_ * k * (1 - loose_) + .05f * std::sin(t * 1.2f) * idle * k + .1f * crouch_ * k;
      yaw += neckYaw * k - sway * k + std::clamp(yawRate_ * .12f, -.5f, .5f) * k + headYaw * .5f * k;
    } else if (sk.shoulders >= front) { pitch += neckPitch * .5f * along; yaw += neckYaw * .5f * along; }
    if (!sk.legs && d.act != BeastAct::None && along > .55f) pitch -= (wind * .7f - hit * .3f) * (along < .8f ? 1.f : -.5f);   // a snake rears to strike
    pitch -= .15f * fall_ * (along > .8f ? -1.f : 0.f);
    turn_[size_t(i)] = body * rotY(yaw) * rotX(pitch);
  }
  // Place them outwards from the root.
  auto hang = [&](int i) { const int p = sk.bones[size_t(i)].parent; at_[size_t(i)] = at_[size_t(p)] + rotate(turn_[size_t(p)], sk.bones[size_t(i)].pos - sk.bones[size_t(p)].pos); };
  at_[size_t(sk.root)] = middle;
  for (int i = sk.root + 1; i < sk.spine; i++) hang(i);
  for (int i = sk.root - 1; i >= 0; i--) hang(i);

  // ---- limbs ----
  // Ranks of legs from the back, for the gait.
  auto rank = [&](const LimbRig& l) { int r = 0; for (auto& o : sk.limbs) r += o.kind == LimbKind::Leg && (o.at < l.at - 1e-4f || (std::fabs(o.at - l.at) <= 1e-4f && o.recipe < l.recipe)); return sk.legs == 2 ? 0 : r / 2; };
  int fore = 0;   // the front pair of legs may strike, if there are legs to spare
  for (auto& l : sk.limbs) if (l.kind == LimbKind::Leg) fore = std::max(fore, rank(l));
  bool arms = false;
  for (auto& l : sk.limbs) arms |= l.kind == LimbKind::Arm;

  for (size_t li = 0; li < sk.limbs.size(); li++) {
    const LimbRig& l = sk.limbs[li];
    const Limb& recipe = b.limbs[size_t(l.recipe)];
    const float s = l.side == 0 ? 1.f : l.side;
    hang(l.bone);
    const Quat hold = turn_[size_t(l.parent)];
    const Vec3 root = at_[size_t(l.bone)];

    if (l.kind == LimbKind::Leg || l.kind == LimbKind::Arm) {
      const Vec3 restRoot = l.joints.front(), restTip = l.joints.back();
      const Vec3 carried = root + rotate(hold, restTip - restRoot);   // where the foot would be if the leg were rigid
      Vec3 to = carried;
      float tip = 0;                                                    // pitch of the foot
      const bool isLeg = l.kind == LimbKind::Leg;
      if (isLeg) {
        const int r = rank(l);
        const int lo = std::min(int(gait_), 1);
        float a0 = footfall(r, pairs, l.side < 0, lo), a1 = footfall(r, pairs, l.side < 0, lo + 1);
        a1 = a0 + (frac(a1 - a0 + .5f) - .5f);                          // the short way round
        const float p = frac(stride_ - lerp(a0, a1, gait_ - float(lo)) + 1);
        // While a foot is down it travels back exactly as fast as the ground goes by.
        const float span = duty / std::max(rate, 1e-3f);
        Vec3 slide = (drift_ + Vec3{restTip.z, 0, -restTip.x} * yawRate_) * (span * .5f * go_);
        const float most = leg * .62f, far = length(slide);
        if (far > most) slide = slide * (most / far);
        Vec3 stand = restTip + Vec3{0, 0, lunge * .2f};
        stand.x = lerp(stand.x, stand.x * .7f, effort_ * (sk.legs == 2 ? 1.f : .5f));   // feet close in under a running body
        const float liftTo = leg * lerp(.10f, .26f, effort_) * (recipe.arch > .3f ? 1.5f : 1.f);
        if (p < duty) { const float k = p / duty; stand += slide * (1 - 2 * k); tip = smoothstep(.7f, 1, k) * .45f * go_; stand.y += tip * recipe.endSize * .4f; }
        else { const float k = (p - duty) / (1 - duty); stand += slide * (2 * smoothstep(0, 1, k) - 1); stand.y += std::sin(k * kPi) * liftTo * go_; tip = lerp(.8f, -.35f, smoothstep(.1f, .8f, k)) * go_; }
        if (d.ground && loose_ < .5f) {
          const Vec3 w = d.pos + (left * stand.x + fwd * stand.z) * scale;
          stand.y += std::clamp((d.ground(d.ctx, w.x, d.pos.y + leg * scale * .5f, w.z) - d.pos.y) / scale, -leg * .3f, leg * .45f) * (1 - loose_);
        }
        to = stand;
        // Off the ground: tucked up in flight, trailing in water, curled when down.
        if (loose_ > .001f) {
          const bool behind = r == 0;
          const float L = l.reach;
          Vec3 hangAt = restRoot + (restTip - restRoot) * .62f + Vec3{0, 0, behind ? -L * .55f : L * .08f};
          if (swim_ > .01f) hangAt = restRoot + Vec3{s * L * .25f, -L * .45f + std::sin(t * 5 * quick + float(r) * 1.7f + s) * L * .22f, -L * .35f + std::cos(t * 5 * quick + float(r) * 1.7f + s) * L * .25f};
          if (thrown) hangAt = restRoot + (restTip - restRoot) * .7f + Vec3{std::sin(t * 11 + float(li)), std::cos(t * 9 + float(li) * 2), std::sin(t * 12 + float(li) * 3)} * (L * .25f);
          if (leaping) { const float k = d.leap; hangAt = restRoot + (restTip - restRoot) * lerp(.95f, .8f, std::sin(k * kPi)) + Vec3{0, 0, behind ? L * lerp(-.75f, .45f, smoothstep(.25f, .9f, k)) : L * lerp(.55f, .15f, smoothstep(.5f, 1, k))}; }
          if (d.down) hangAt = restRoot + (restTip - restRoot) * (crawler ? .45f : .78f) + Vec3{-s * L * .15f, 0, (behind ? -.1f : .15f) * L};
          to = lerp(to, root + rotate(hold, hangAt - restRoot), loose_);
          tip = lerp(tip, .5f, loose_);
        }
      } else {
        const float swing = std::sin(beat + (l.side > 0 ? kPi : 0)) * .22f * go_ * (1 - loose_);
        to = root + rotate(hold * rotX(-swing + .25f * effort_) * rotX(std::sin(t * 1.3f + s) * .03f), restTip - restRoot);
        if (d.down) to = root + rotate(hold, (restTip - restRoot) * .8f);
      }
      // Striking limbs: up and back, then down through the target.
      const bool armed = isLeg ? !arms && canRear && rank(l) == fore : true;
      if (armed && (d.act == BeastAct::Claw || d.act == BeastAct::Slam || d.act == BeastAct::Lash)) {
        const bool both = d.act == BeastAct::Slam, mine = both || l.side == hand || l.side == 0;
        if (mine) {
          const float L = l.reach;
          const Vec3 high = root + rotate(body, Vec3{s * L * .35f, L * .55f, L * .15f}), low = root + rotate(body, Vec3{-s * L * (both ? 0.f : .25f), both ? -L * .5f : -L * .15f, L * .92f});
          to = lerp(lerp(to, high, clamp01(wind * 1.2f)), low, hit);
        }
      }
      std::vector<Vec3> j;
      std::vector<float> len;
      const Quat swingTo = fromTo(rotate(hold, restTip - restRoot), to - root) * hold;
      for (auto& q : l.joints) j.push_back(root + rotate(swingTo, q - restRoot));
      for (size_t i = 0; i + 1 < l.joints.size(); i++) len.push_back(std::max(length(l.joints[i + 1] - l.joints[i]), 1e-4f));
      reach(j, len, to);
      for (int i = 0; i < l.segments; i++) {
        const Vec3 was = l.joints[size_t(i) + 1] - l.joints[size_t(i)], is = j[size_t(i) + 1] - j[size_t(i)];
        turn_[size_t(l.bone + i)] = fromTo(rotate(swingTo, was), is) * swingTo;
        at_[size_t(l.bone + i)] = j[size_t(i)];
      }
      const Quat last = turn_[size_t(l.bone + l.segments - 1)];
      at_[size_t(l.foot)] = j.back();
      turn_[size_t(l.foot)] = isLeg ? nlerp(rotY(bodyYaw) * rotX(tip), last, loose_) : last;
      if (armed && isLeg && !arms && rear > 0 && canRear) turn_[size_t(l.foot)] = nlerp(turn_[size_t(l.foot)], last, clamp01(rear * 1.5f));
      continue;
    }

    if (l.kind == LimbKind::Tentacle) {
      Quat q = hold;
      for (int i = 0; i < l.segments; i++) {
        const float k = float(i + 1) / float(l.segments), ph = t * 1.7f * quick + float(li) * 1.9f - float(i) * .8f;
        float drag = std::clamp(drift_.z * scale / (4 + metres), -.3f, .35f);
        q = q * rotX(std::sin(ph) * .17f * k + drag * .5f - (d.act == BeastAct::Lash ? (wind * -.45f + hit * .75f) : 0.f)) * rotZ(std::cos(ph * .83f) * .17f * k);
        if (i) hang(l.bone + i);
        turn_[size_t(l.bone + i)] = q;
      }
      continue;
    }

    // Wings and fins: angles for the whole limb, in body space. `lift` raises it, `sweep` folds it back.
    const bool wing = l.kind == LimbKind::Wing;
    const float spanM = l.reach * scale * 2;
    if (wing && recipe.style == WingStyle::Insect) {
      const float busy = std::max(air_, d.mode == BeastMode::Leap ? 1.f : 0.f), f = std::sin((d.time * 13.7f + float(li / 2) * .5f) * kTau);
      turn_[size_t(l.bone)] = hold * rotZ(s * (lerp(.12f, f * .85f + .15f, busy))) * rotY(s * lerp(1.05f, .05f, busy));
      hang(l.bone + 1);
      turn_[size_t(l.bone + 1)] = turn_[size_t(l.bone)] * rotZ(s * std::cos(d.time * 13.7f * kTau) * .2f * busy);
      continue;
    }
    if (!wing) {
      const float f = std::sin(t * lerp(1.2f, 3.4f, clamp01(swim_ + air_)) * quick + float(l.recipe)) * lerp(.06f, .32f, clamp01(swim_ + air_));
      turn_[size_t(l.bone)] = l.side == 0 ? hold : hold * rotZ(s * f) * rotY(s * .25f * clamp01(speed_ / 12) * swim_);
      hang(l.bone + 1);
      turn_[size_t(l.bone + 1)] = turn_[size_t(l.bone)] * (l.side == 0 ? rotY(-yawRate_ * .05f) : rotZ(s * std::sin(t * 3.4f * quick + float(l.recipe) - .9f) * .22f * clamp01(swim_ + air_)));
      continue;
    }
    if (li == 0 || sk.limbs[li - 1].kind != LimbKind::Wing) {   // one beat for all wings
      const float labour = clamp01(1.15f - speed_ / 26 + climb_ * .08f);
      if (!fresh_) flap_ = frac(flap_ + d.dt * (2.9f / std::pow(std::max(spanM, .4f), .55f)) * lerp(.55f, 1.15f, labour));
    }
    const float glide = smoothstep(.55f, .95f, clamp01(speed_ / 24 - climb_ * .05f)) * .8f;
    const float open = std::max({air_, leaping ? .8f : 0.f, d.act == BeastAct::Roar ? held : 0.f, thrown ? .6f : 0.f, d.down ? .45f * fall_ : 0.f}), shut = 1 - open;
    const float up0 = std::sin(flap_ * kTau), up1 = std::sin(flap_ * kTau - .9f), up2 = std::sin(flap_ * kTau - 1.6f);
    const float amp = air_ * lerp(.72f, .10f, glide), rise = lerp(.14f, -.95f, shut);
    auto heading = [&](Vec3 from, Vec3 to) { const Vec3 k = to - from; return std::atan2(-k.z, s * k.x); };   // 0 straight out, + back
    auto pose = [&](int bone_, float lift, float wantShut, float rest) { turn_[size_t(bone_)] = hold * rotZ(s * lift) * rotY(s * (wantShut - rest) * shut); };
    const int arm = l.bone, fore_ = l.bone + 1;
    const float beatIn = clamp01(-std::cos(flap_ * kTau)) * air_ * (1 - glide);   // wings half close on the way up
    pose(arm, rise + amp * up0, .95f, heading(l.joints[0], l.joints[1]));
    hang(fore_);
    pose(fore_, rise * .9f + amp * (.55f * up0 + .6f * up1), -1.25f, heading(l.joints[1], l.joints[2]));
    for (int i = 0; i < l.rays; i++) {
      const int f = l.ray + i;
      hang(f);
      const float k = float(i) / float(std::max(1, l.rays - 1));
      pose(f, rise * .9f + amp * (.35f * up0 + .55f * up1 + .55f * up2) * (1 - .25f * k), 1.72f + .06f * k, lerp(.05f, 1.35f, k));
      turn_[size_t(f)] = turn_[size_t(f)] * rotY(s * .18f * beatIn);
    }
  }

  // ---- heads ----
  for (size_t h = 0; h < sk.heads.size(); h++) {
    const HeadRig& r = sk.heads[h];
    const float own = float(h) * 2.1f;
    if (h) {
      Quat q = turn_[size_t(sk.bones[size_t(r.neck)].parent)];
      // Heads take turns at biting.
      const float mine = d.act == BeastAct::Bite || d.act == BeastAct::Peck ? float((d.combo + int(h)) % int(sk.heads.size()) == 0) : 1.f;
      for (int i = 0; i < r.necks; i++) {
        hang(r.neck + i);
        const float k = float(i + 1) / float(r.necks);
        turn_[size_t(r.neck + i)] = q * rotY((std::sin(t * .9f + own) * .14f + neckYaw * mine) * k) * rotX((std::sin(t * 1.25f + own) * .10f + neckPitch * mine) * k);
      }
    }
    hang(r.head);
    const Quat neck = turn_[size_t(sk.bones[size_t(r.head)].parent)];
    const float settle = r.chest ? 0.f : h ? .3f : .55f, free = r.chest ? .2f : 1.f;
    // The head keeps its own level: part of whatever the neck does is taken back out.
    Quat level = nlerp(neck, body, settle);
    turn_[size_t(r.head)] = level * rotY(headYaw * free + (h ? std::sin(t * .8f + own) * .15f : 0.f)) * rotX(headPitch * free + .03f * std::sin(t * 1.3f + own) * free) * rotZ(.06f * idle * free * std::sin(t * .41f + own));
    if (r.jaw >= 0) {
      hang(r.jaw);
      const float open = std::max(0.f, jaw + (h ? .05f * std::sin(t * 2 + own) : 0.f));
      if (r.jaw2 >= 0) { hang(r.jaw2); turn_[size_t(r.jaw)] = turn_[size_t(r.head)] * rotY(open * .7f); turn_[size_t(r.jaw2)] = turn_[size_t(r.head)] * rotY(-open * .7f); }
      else turn_[size_t(r.jaw)] = turn_[size_t(r.head)] * rotX(open * (b.head.mouth == Mouth::Beak ? .7f : .75f));
    }
    if (r.trunk >= 0) {
      Quat q = turn_[size_t(r.head)];
      for (int i = 0; i < r.trunks; i++) { hang(r.trunk + i); q = q * rotX(std::sin(t * 1.1f - float(i) * .7f) * .08f - .35f * held) * rotZ(std::sin(t * .8f - float(i) * .6f) * .06f); turn_[size_t(r.trunk + i)] = q; }
    }
  }

  // ---- out to the world ----
  const float pivot = sk.bones[size_t(sk.root)].pos.y;
  Quat lean;
  if (flying || air_ > .01f) lean = rotZ(d.bank) * rotX(d.pitch * .8f);
  if (wet) lean = rotZ(d.bank * .6f) * rotX(d.pitch);
  if (thrown) lean = rotX(-d.tumble);
  if (leaping) lean = rotX(lerp(-.35f, .45f, smoothstep(.1f, .95f, d.leap)));
  root_ = makeTransform(d.pos + Vec3{0, pivot * scale, 0}, rotY(d.yaw) * lean, {scale, scale, scale}) * translation({0, -pivot, 0});
  const float breath = 1 + .014f * std::sin(t * 2.1f * quick) * (1 - fall_);
  for (size_t i = 0; i < n; i++) {
    Mat4 m = makeTransform(at_[i], turn_[i]);
    if (int(i) >= sk.hips && int(i) <= sk.shoulders) m = m * makeTransform({}, {}, {breath, breath, 1});
    world_[i] = root_ * (m * translation(sk.bones[i].pos * -1.f));
  }
  if (!sk.heads.empty()) mouth_ = transform(world_[size_t(sk.heads[0].head)], sk.heads[0].mouth);
  blink_ = !d.down ? frac(t * .23f) < .018f : true;
  fresh_ = false;
}

}  // namespace neo
