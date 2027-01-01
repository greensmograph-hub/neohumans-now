#include "beast/shape.h"
#include "core/random.h"

namespace neo {
namespace {

struct Ring {
  Vec3 c, side, up;       // centre and the two axes of the cross-section
  float rs, ru;           // half-sizes along them
  int b0, b1; float w;    // bones, and how much of the first
  float along;
};

// A solid that others blend with.
struct Tube { std::vector<Ring> rings; float blend = 0; Vec3 mid; float reach = 0; };

float tubeDistance(const Tube& t, Vec3 p) {
  float best = 1e9f;
  for (size_t i = 0; i + 1 < t.rings.size(); i++) {
    const Ring &a = t.rings[i], &b = t.rings[i + 1];
    const Vec3 ab = b.c - a.c;
    const float k = clamp01(dot(p - a.c, ab) / std::max(dot(ab, ab), 1e-9f));
    const Vec3 q = p - lerp(a.c, b.c, k);
    const float rs = lerp(a.rs, b.rs, k), ru = lerp(a.ru, b.ru, k), small = std::max(std::min(rs, ru), 1e-5f);
    const float x = dot(q, a.side) / std::max(rs, 1e-5f), y = dot(q, a.up) / std::max(ru, 1e-5f);
    float rest = dot(q, q) - dot(q, a.side) * dot(q, a.side) - dot(q, a.up) * dot(q, a.up);
    if ((i == 0 && k <= 0) || (i + 2 == t.rings.size() && k >= 1)) rest *= 3.3f;   // ends are as blunt as sweep() draws them
    best = std::min(best, (std::sqrt(x * x + y * y + std::max(rest, 0.f) / (small * small)) - 1) * small);
  }
  return best;
}
float smoothMin(float a, float b, float k) { const float h = std::max(k - std::fabs(a - b), 0.f) / std::max(k, 1e-6f); return std::min(a, b) - h * h * k * .25f; }

struct Build {
  const Beast& b;
  SpineCurve curve;
  BeastShape out;
  Skeleton& sk;
  std::vector<Tube> tubes;
  int detail = 0;            // 0 full, 1 low
  SkinMesh* m = nullptr;
  struct Skinned { uint32_t first, last; int tube; };
  std::vector<Skinned> blended;
  bool boning = true;        // the second pass reuses the skeleton of the first
  int nextBone = 0;

  explicit Build(const Beast& src) : b(src), curve(src.spine), sk(out.skeleton) {}

  // ---- bones ----
  int bone(int parent, Vec3 pos) {
    if (boning && int(sk.bones.size()) < kMaxSkinBones) sk.bones.push_back({parent, pos});
    return std::min(nextBone++, kMaxSkinBones - 1);
  }

  // ---- vertices ----
  uint32_t vertex(Vec3 p, Vec3 n, SkinPart part, int b0, int b1, float w, float along, float back, float shade = 1, int seed = 0) {
    SkinVertex v;
    v.pos = p;
    n = normalize(n);
    v.nx = int8_t(std::lround(n.x * 127)); v.ny = int8_t(std::lround(n.y * 127)); v.nz = int8_t(std::lround(n.z * 127));
    v.part = uint8_t(part); v.bone0 = uint8_t(b0); v.bone1 = uint8_t(b1); v.weight0 = uint8_t(std::lround(clamp01(w) * 255));
    v.along = uint8_t(clamp01(along) * 255); v.back = uint8_t(clamp01(back) * 255); v.shade = uint8_t(clamp01(shade) * 255); v.seed = uint8_t(seed);
    m->vertices.push_back(v);
    return uint32_t(m->vertices.size() - 1);
  }
  void tri(uint32_t a, uint32_t c, uint32_t d) { for (uint32_t i : {a, c, d}) m->indices.push_back(uint16_t(i)); }
  bool room(size_t more = 200) const { return m->vertices.size() + more < 65000; }

  // Skins a row of rings. Rounded ends unless the last ring is a point.
  void sweep(const std::vector<Ring>& r, int sides, SkinPart part, int tube, float shade = 1, int seed = 0) {
    if (r.size() < 2 || !room(r.size() * size_t(sides) + 2)) return;
    const uint32_t first = uint32_t(m->vertices.size());
    for (auto& g : r) for (int i = 0; i < sides; i++) {
      const float a = kTau * (float(i) + .5f) / float(sides), c = std::cos(a), s = std::sin(a);
      const Vec3 n = g.side * (s / std::max(g.rs, 1e-5f)) + g.up * (c / std::max(g.ru, 1e-5f));
      vertex(g.c + g.side * (s * g.rs) + g.up * (c * g.ru), n, part, g.b0, g.b1, g.w, g.along, c * .5f + .5f, shade, seed);
    }
    const uint32_t n = uint32_t(sides);
    // Rings come with either hand, so look which way round faces out.
    float hand = 0;
    for (size_t k = 0; k + 1 < r.size(); k++) hand += dot(cross(r[k].side, r[k].up), r[k + 1].c - r[k].c);
    auto out3 = [&](uint32_t a, uint32_t c, uint32_t d) { if (hand < 0) tri(a, c, d); else tri(a, d, c); };
    for (uint32_t k = 0; k + 1 < r.size(); k++) for (uint32_t i = 0; i < n; i++) {
      const uint32_t p = first + k * n + i, q = first + k * n + (i + 1) % n;
      out3(p, q, p + n); out3(q, q + n, p + n);
    }
    auto cap = [&](const Ring& g, const Ring& inner, uint32_t row, bool end) {
      const Vec3 d = normalize(g.c - inner.c);
      const uint32_t tip = vertex(g.c + d * (std::min(g.rs, g.ru) * .55f), d, part, g.b0, g.b1, g.w, g.along, .5f, shade, seed);
      for (uint32_t i = 0; i < n; i++) { const uint32_t p = first + row * n + i, q = first + row * n + (i + 1) % n; if (end) out3(p, q, tip); else out3(q, p, tip); }
    };
    cap(r.front(), r[1], 0, false);
    cap(r.back(), r[r.size() - 2], uint32_t(r.size() - 1), true);
    if (tube >= 0) blended.push_back({first, uint32_t(m->vertices.size()), tube});
  }
  int solid(const std::vector<Ring>& r, float blend) {
    Tube t{r, blend, {}, 0};
    for (auto& g : r) t.mid += g.c * (1 / float(r.size()));
    for (auto& g : r) t.reach = std::max(t.reach, length(g.c - t.mid) + std::max(g.rs, g.ru));
    tubes.push_back(std::move(t));
    return int(tubes.size()) - 1;
  }

  // A horn, claw, tooth or hair: bends towards `towards` by `curl` radians over its length.
  void spike(Vec3 from, Vec3 dir, float len, float r, float curl, Vec3 towards, int bn, SkinPart part, int seed = 0, int steps = 0, float flat = 1) {
    if (!room()) return;
    if (!steps) steps = std::fabs(curl) > .25f ? 3 : 1;
    if (detail) steps = std::min(steps, 2);
    const int sides = detail || len < sk.height * .03f ? 3 : 5;
    dir = normalize(dir);
    const Vec3 axis = normalize(cross(dir, towards));
    const uint32_t first = uint32_t(m->vertices.size());
    Vec3 p = from, d = dir;
    for (int k = 0; k < steps; k++) {
      const float t = float(k) / float(steps), rad = r * (1 - t * .85f);
      Vec3 s = normalize(cross(d, std::fabs(d.y) < .9f ? Vec3{0, 1, 0} : Vec3{0, 0, 1})), u = cross(s, d);
      for (int i = 0; i < sides; i++) { const float a = kTau * float(i) / float(sides); const Vec3 n = s * std::cos(a) + u * std::sin(a); vertex(p + (s * (std::cos(a) * flat) + u * std::sin(a)) * rad, n, part, bn, bn, 1, t, .8f, .8f + .2f * t, seed); }
      p += d * (len / float(steps));
      if (dot(axis, axis) > .5f) d = rotate(axisAngle(axis, curl / float(steps)), d);
    }
    const uint32_t tip = vertex(p, d, part, bn, bn, 1, 1, .8f, 1, seed);
    for (int k = 0; k + 1 < steps; k++) for (int i = 0; i < sides; i++) {
      const uint32_t a = first + uint32_t(k * sides + i), c = first + uint32_t(k * sides + (i + 1) % sides), n = uint32_t(sides);
      tri(a, a + n, c); tri(c, a + n, c + n);
    }
    for (int i = 0; i < sides; i++) tri(first + uint32_t((steps - 1) * sides + i), tip, first + uint32_t((steps - 1) * sides + (i + 1) % sides));
  }
  void ball(Vec3 c, Vec3 r, int bn, SkinPart part, Vec3 pole = {0, 0, 1}, int sides = 7, int seed = 0, float shade = 1) {
    if (detail) sides = 4;
    if (!room()) return;
    pole = normalize(pole);
    const Vec3 s = normalize(cross(std::fabs(pole.y) < .95f ? Vec3{0, 1, 0} : Vec3{0, 0, 1}, pole)), u = cross(pole, s);
    const int rows = sides / 2 + 1;
    const uint32_t first = uint32_t(m->vertices.size());
    for (int k = 0; k <= rows; k++) for (int i = 0; i < sides; i++) {
      const float a = kPi * float(k) / float(rows), t = kTau * float(i) / float(sides);
      const Vec3 n = pole * std::cos(a) + (s * std::cos(t) + u * std::sin(t)) * std::sin(a);
      vertex(c + n * r, {n.x / r.x, n.y / r.y, n.z / r.z}, part, bn, bn, 1, float(k) / float(rows), n.y * .5f + .5f, shade, seed);
    }
    for (int k = 0; k < rows; k++) for (int i = 0; i < sides; i++) {
      const uint32_t n = uint32_t(sides), p = first + uint32_t(k * sides + i), q = first + uint32_t(k * sides + (i + 1) % sides);
      if (k) tri(p, p + n, q);
      if (k + 1 < rows) tri(q, p + n, q + n);
    }
  }
  // A thin triangle seen from both sides. Each corner: where, bone, and how far along.
  struct Corner { Vec3 p; int bn; float along; };
  void sheet(Corner a, Corner c, Corner d, SkinPart part, int seed = 0, int bn1 = -1, float shade = 1) {
    if (!room()) return;
    const Vec3 n = cross(c.p - a.p, d.p - a.p);
    for (float s : {1.f, -1.f}) {
      uint32_t i[3]; int k = 0;
      for (const Corner& q : {a, c, d}) i[k++] = vertex(q.p, n * s, part, q.bn, bn1 < 0 ? q.bn : bn1, bn1 < 0 ? 1.f : .7f, q.along, (s > 0) == (n.y > 0) ? .8f : .3f, shade, seed);
      if (s > 0) tri(i[0], i[1], i[2]); else tri(i[0], i[2], i[1]);
    }
  }

  // ---- the spine ----
  // The two bones a point along the spine follows.
  void spineBones(float t, int& b0, int& b1, float& w) const {
    const float f = clamp01(t) * float(sk.spine) - .5f;
    const int i = std::clamp(int(std::floor(f)), 0, sk.spine - 1);
    b0 = i; b1 = std::min(i + 1, sk.spine - 1);
    w = f < 0 ? 1 : 1 - (f - float(i));
  }
  int spineBone(float t) const { return std::clamp(int(clamp01(t) * float(sk.spine)), 0, sk.spine - 1); }
  Ring spineRing(float t) const {
    const SpinePoint p = curve.at(t);
    const Vec3 d = curve.along(t);
    Ring r{{0, p.y, p.z}, {1, 0, 0}, {0, d.z, -d.y}, p.r * p.w, p.r, 0, 0, 1, t};
    if (r.up.y < 0 && std::fabs(d.z) < .2f) r.up = {0, 0, d.y > 0 ? -1.f : 1.f};
    spineBones(t, r.b0, r.b1, r.w);
    return r;
  }
  // A point on the hide: `round` is 0 under the belly and 1 along the back.
  Vec3 onSpine(float t, float round, float side, Vec3* normal = nullptr, float depth = 1) const {
    const Ring r = spineRing(t);
    const float a = (1 - clamp01(round)) * kPi, c = std::cos(a), s = std::sin(a) * side;
    if (normal) *normal = normalize(r.side * (s / std::max(r.rs, 1e-5f)) + r.up * (c / std::max(r.ru, 1e-5f)));
    return r.c + r.side * (s * r.rs * depth) + r.up * (c * r.ru * depth);
  }

  void spine() {
    if (boning) {
      sk.spine = std::clamp(int(b.spine.size()) * 2, 7, 14);
      sk.length = curve.length;
      float rear = 2, front = -1;
      for (auto& l : b.limbs) if (l.kind == LimbKind::Leg || l.kind == LimbKind::Arm || l.kind == LimbKind::Wing) { rear = std::min(rear, l.at); front = std::max(front, l.at); }
      if (rear > 1) { rear = .35f; front = .65f; }
      sk.hips = spineBone(rear); sk.shoulders = std::max(spineBone(front), sk.hips);
      sk.root = (sk.hips + sk.shoulders) / 2;
    }
    // Bones in front of the root turn about their rear end, those behind it about their front end.
    for (int i = 0; i < sk.spine; i++) {
      const float t = (float(i) + (i < sk.root ? 1.f : i == sk.root ? .5f : 0.f)) / float(sk.spine);
      bone(i == sk.root ? -1 : i < sk.root ? i + 1 : i - 1, curve.centre(t));
    }
    const int n = detail ? sk.spine + 1 : sk.spine * 2 + 1;
    std::vector<Ring> r;
    for (int i = 0; i <= n; i++) r.push_back(spineRing(float(i) / float(n)));
    sweep(r, detail ? 7 : 14, SkinPart::Hide, solid(r, .5f));
    if (boning) for (auto& g : r) { sk.girth = std::max(sk.girth * float(&g != &r[0]), g.ru); sk.halfWidth = std::max(sk.halfWidth * float(&g != &r[0]), g.rs); }
  }

  // ---- limbs ----
  static Ring limbRing(Vec3 c, Vec3 dir, float r, float flat, int b0, int b1, float w, float along) {
    Vec3 side = cross(dir, {0, 0, 1});
    side = dot(side, side) > .02f ? normalize(side) : Vec3{1, 0, 0};
    if (side.x < 0) side = -side;
    Vec3 up = normalize(cross(side, dir));
    side = cross(dir, up);
    return {c, side, up, r * flat, r, b0, b1, w, along};
  }
  // Radius of a limb at t, with the swell of muscle near the top of each bone.
  static float limbRadius(const Limb& l, float t, int segments) {
    const float f = t * float(segments), in = f - std::floor(f);
    const float swell = std::exp(-std::pow((in - .28f) / .22f, 2.f)) * l.muscle * (f < 1 ? .55f : .35f);
    return l.thick * lerp(1.f, l.taper, std::pow(t, .75f)) * (1 + swell);
  }

  void chain(const std::vector<Vec3>& j, const std::vector<int>& bn, const Limb& l, Vec3 insideRoot, int parent) {
    const int n = int(j.size()) - 1, per = detail ? 2 : 4;
    std::vector<Ring> r;
    r.push_back(limbRing(insideRoot, normalize(j[1] - j[0]), l.thick * (1 + l.muscle * .2f), .85f, parent, bn[0], .6f, 0));
    for (int i = 0; i < n; i++) {
      const Vec3 dir = normalize(j[size_t(i) + 1] - j[size_t(i)]), before = i ? normalize(j[size_t(i)] - j[size_t(i) - 1]) : dir, after = i + 1 < n ? normalize(j[size_t(i) + 2] - j[size_t(i) + 1]) : dir;
      for (int k = 0; k < per + (i + 1 == n); k++) {
        const float t = float(k) / float(per), all = (float(i) + t) / float(n);
        Vec3 d = dir;
        if (k == 0) d = normalize(before + dir); else if (k == per) d = normalize(dir + after);
        int b0 = bn[size_t(i)], b1 = b0; float w = 1;
        if (!i) { b1 = parent; w = lerp(.35f, 1.f, smoothstep(0, .55f, t)); }   // the hide stretches where a limb leaves the body
        if (t < .3f && i) { b1 = bn[size_t(i) - 1]; w = .5f + t / .6f; }
        if (t > .7f && i + 1 < n) { b1 = bn[size_t(i) + 1]; w = .5f + (1 - t) / .6f; }
        r.push_back(limbRing(lerp(j[size_t(i)], j[size_t(i) + 1], t), d, limbRadius(l, all, n), .85f, b0, b1, w, all));
      }
    }
    sweep(r, detail ? 4 : 8, SkinPart::Hide, solid(r, .9f));
    if (!detail) for (size_t i = 1; i < r.size(); i++) out.limbVolume += kPi * r[i].rs * r[i].ru * length(r[i].c - r[i - 1].c);
  }

  void end(const Limb& l, Vec3 at, Vec3 dir, float side, int bn, float ankle, bool ground) {
    const float s = l.endSize, tip = l.thick * l.taper;
    const Vec3 fwd = ground ? Vec3{side * .12f, 0, 1} : normalize(dir), down = ground ? Vec3{0, -1, 0} : normalize(cross(fwd, std::fabs(fwd.x) > .9f ? Vec3{0, 0, 1} : Vec3{1, 0, 0}) * (fwd.z >= 0 ? -1.f : 1.f));
    const Vec3 flat = normalize(fwd - down * dot(fwd, down)), cross_ = normalize(cross(down, flat));
    auto toes = [&](int n, float fan, float len, float r, float curl, float claw) {
      for (int i = 0; i < n; i++) {
        const float a = n > 1 ? (float(i) / float(n - 1) - .5f) * fan : 0;
        const Vec3 d = normalize(flat * std::cos(a) + cross_ * std::sin(a)), from = at + d * (s * .25f) + down * (ground ? ankle - r : 0);
        std::vector<Ring> g;
        for (int k = 0; k < 3; k++) g.push_back(limbRing(from + d * (len * float(k) * .5f) - down * (std::sin(float(k) * 1.5f) * r * .5f), d, r * (1 - .18f * float(k)), 1, bn, bn, 1, .9f));
        if (!detail) sweep(g, 5, SkinPart::Hide, -1, .9f);
        if (claw > 0) spike(from + d * (detail ? 0 : len * .95f), d - down * .15f, claw + (detail ? len : 0), r * .6f, curl, down, bn, SkinPart::Horn, i);
      }
    };
    auto block = [&](float w, float h, float len, SkinPart part) {  // a foot standing on the ground, or a fist
      const Vec3 c = at + down * (ground ? ankle * .5f : 0);
      std::vector<Ring> g;
      const float th = ground ? std::max(ankle * .5f, h * .3f) : h * .5f;
      for (float k : {-.45f, 0.f, .45f, .8f}) g.push_back({c + flat * (k * len) + (ground ? down * (ankle * .5f - th * (1 - std::max(k, 0.f) * .35f)) : Vec3{}), cross_, -down, w * .5f * (k > .7f ? .75f : 1), th * (1 - std::max(k, 0.f) * .35f), bn, bn, 1, .95f});
      sweep(g, detail ? 4 : 7, part, -1, .92f);
    };
    switch (l.end) {
      case LimbEnd::Paw: block(s * .85f, s * .6f, s * 1.2f, SkinPart::Hide); toes(detail ? 2 : 4, .7f, s * .35f, s * .16f, .5f, s * .28f); break;
      case LimbEnd::Hoof: {
        const Vec3 c = at, e = ground ? at + down * ankle : at + flat * s;
        std::vector<Ring> g{limbRing(c, normalize(e - c), tip * 1.05f, 1, bn, bn, 1, .9f), limbRing(lerp(c, e, .3f) + flat * (s * .05f), normalize(e - c), s * .36f, .9f, bn, bn, 1, .95f), limbRing(e + flat * (s * .12f), normalize(e - c), s * .5f, .85f, bn, bn, 1, 1)};
        sweep(g, detail ? 4 : 7, SkinPart::Pad, -1);
        break;
      }
      case LimbEnd::Pad: block(s * 1.1f, s * .7f, s * 1.1f, SkinPart::Hide); if (!detail) toes(3, 1.3f, s * .12f, s * .2f, 0, s * .1f); break;
      case LimbEnd::Claw: block(s * .7f, s * .45f, s, SkinPart::Hide); toes(3, 1.0f, s * .5f, s * .17f, .8f, s * .75f); break;
      case LimbEnd::Talon:
        if (ground) sweep({limbRing(at, down, tip, 1, bn, bn, 1, .9f), limbRing(at + down * (ankle * .5f), down, std::max(tip, s * .13f), 1, bn, bn, 1, .9f), limbRing(at + down * (ankle * .9f), down, std::max(tip, s * .17f), 1, bn, bn, 1, .95f)}, detail ? 4 : 6, SkinPart::Hide, -1, .9f);
        toes(3, 1.3f, s * .8f, s * .13f, .9f, s * .55f);
        spike(at + down * (ground ? ankle * .6f : 0), -flat, s * .7f, s * .12f, .8f, down, bn, SkinPart::Horn);
        break;
      case LimbEnd::Hand: block(s * .7f, s * .45f, s * .8f, SkinPart::Hide); toes(4, .9f, s * .55f, s * .12f, .4f, s * .14f); break;
      case LimbEnd::Pincer:
        block(s * .8f, s * .6f, s, SkinPart::Shell);
        for (float k : {1.f, -1.f}) spike(at + flat * (s * .4f) + cross_ * (k * s * .22f), flat + cross_ * (k * .5f), s * (k > 0 ? 1.5f : 1.2f), s * .3f, 1.1f, cross_ * -k, bn, SkinPart::Shell, 0, 4);
        break;
      case LimbEnd::Blade: spike(at, flat - down * .3f, s * 3.2f, std::max(tip, s * .3f), 1.3f, down, bn, SkinPart::Horn, 0, 5, .35f); break;
      case LimbEnd::Point: spike(at, ground ? down : flat, ground ? ankle * 1.02f : s, tip, 0, down, bn, SkinPart::Shell); break;
      case LimbEnd::Club: ball(at + flat * (s * .4f), {s * .6f, s * .55f, s * .65f}, bn, SkinPart::Shell); for (int i = 0; i < 5 && !detail; i++) { const float a = float(i) * 1.257f; spike(at + flat * (s * .6f) + (cross_ * std::cos(a) + down * std::sin(a)) * (s * .45f), cross_ * std::cos(a) + down * std::sin(a) + flat * .4f, s * .4f, s * .14f, 0, down, bn, SkinPart::Horn); } break;
      case LimbEnd::Tendrils: {
        const int n = detail ? 3 : 5;
        for (int i = 0; i < n; i++) { const float a = (float(i) / float(n - 1) - .5f) * 1.5f; const Vec3 d = flat * std::cos(a) + cross_ * std::sin(a); spike(at, d, s * (2.1f - .5f * std::fabs(a)), std::max(tip * .55f, s * .16f), i % 2 ? .9f : -.5f, down, bn, SkinPart::Membrane, i, 4); }
        break;
      }
      case LimbEnd::Count: break;
    }
  }

  void limb(int index, float side) {
    const Limb& l = b.limbs[size_t(index)];
    const bool leg = l.kind == LimbKind::Leg;
    LimbRig rig;
    rig.kind = l.kind; rig.recipe = index; rig.side = side; rig.at = l.at;
    rig.parent = spineBone(l.at);
    Vec3 normal;
    const float s = side == 0 ? 1 : side;
    // Thick limbs start deeper in the body, so that a thigh swells out of the flank and does not hang beside it.
    const SpinePoint here = curve.at(l.at);
    const float deep = leg || l.kind == LimbKind::Arm ? std::clamp(1 - .8f * l.thick / std::max(here.r * here.w, .001f), .35f, .8f) : .9f;
    const Vec3 inside = onSpine(l.at, l.side, side, nullptr, deep * .6f), root = onSpine(l.at, l.side, side, &normal, deep);

    if (l.kind == LimbKind::Wing && l.style != WingStyle::Insect) { wing(l, rig, root, s); return; }
    if (l.kind == LimbKind::Fin || l.kind == LimbKind::Wing) { blade(l, rig, root, normal, s); return; }

    std::vector<Vec3> j;
    int n = l.joints;
    if (l.kind == LimbKind::Tentacle) {
      n = detail ? int(sk.limbs[size_t(rigAt)].segments) : 5;
      const Vec3 tip{root.x + s * l.out, root.y + l.up, root.z + l.fwd};
      Vec3 d = tip - root;
      d = dot(d, d) > 1e-6f ? normalize(d) : Vec3{0, -1, 0};
      const Vec3 sag = normalize(normal + d * .2f);
      for (int i = 0; i <= n; i++) { const float t = float(i) / float(n); j.push_back(root + d * (l.length * t) + sag * (std::sin(t * kPi) * l.length * l.bend)); }
    } else {
      // A hoof or a bird's foot stands higher off the ground than a flat sole.
      rig.drop = leg ? std::min(l.endSize * (l.end == LimbEnd::Hoof ? .9f : l.end == LimbEnd::Point ? 1.2f : l.end == LimbEnd::Talon ? .5f : .55f), root.y * .45f) : 0;
      const Vec3 tip = leg ? Vec3{root.x + s * l.out, rig.drop, root.z + l.fwd} : root + [&] { Vec3 d{s * l.out, l.up, l.fwd}; d = dot(d, d) > 1e-6f ? normalize(d) : Vec3{0, -1, 0}; return d * l.length; }();
      const Vec3 d = tip - root;
      const float len = length(d);
      const Vec3 dir = normalize(d);
      Vec3 off = Vec3{0, 0, 1} * l.knee + normalize(Vec3{s * .7f, 1, 0}) * (l.arch * 2);
      off = off - dir * dot(off, dir);
      const float mag = length(off);
      off = mag > 1e-4f ? off * (std::min(mag, 1.f + l.arch) / mag) : Vec3{};
      j.push_back(root);
      // Two bones make one knee. Three make a knee and, turned the other way, a hock; but an arched leg bends one way only.
      if (n == 2) j.push_back(root + d * .5f + off * (len * l.bend));
      else { const float back = l.arch > .3f ? .55f : -.85f; j.push_back(root + d * .34f + off * (len * l.bend)); j.push_back(root + d * .70f + off * (len * l.bend * back)); }
      j.push_back(tip);
    }
    std::vector<int> bn;
    for (int i = 0; i < n; i++) bn.push_back(bone(i ? bn.back() : rig.parent, j[size_t(i)]));
    rig.bone = bn[0]; rig.segments = n; rig.joints = j;
    for (int i = 0; i < n; i++) rig.reach += length(j[size_t(i) + 1] - j[size_t(i)]);
    chain(j, bn, l, inside, rig.parent);
    if (l.kind != LimbKind::Tentacle) {
      rig.foot = bone(bn.back(), j.back());
      end(l, j.back(), j.back() - j[j.size() - 2], side, rig.foot, rig.drop, leg);
    }
    addRig(rig);
  }

  // Bat and bird wings: an arm, a hand of long fingers, and skin or feathers between them. The
  // fingers are bones, so the wing folds the way a real one does.
  void wing(const Limb& l, LimbRig rig, Vec3 root, float s) {
    const bool feather = l.style == WingStyle::Feather;
    const float L = l.length, C = l.chord;
    const Vec3 up{0, .12f, 0};
    auto pt = [&](float x, float z, float lift = 0) { return root + Vec3{s * x * L, lift * L, z * C} + up * (std::sin(x * 2.2f) * L * .5f); };
    const Vec3 S = root, E = pt(.24f, .05f), W = pt(.48f, .30f);
    const int b0 = bone(rig.parent, S), b1 = bone(b0, E);
    rig.bone = b0; rig.segments = 2; rig.joints = {S, E, W};
    const int n = feather ? 5 : 4;
    rig.rays = n;
    Limb arm = l; arm.joints = 2; arm.muscle = .25f;
    chain({S, E, W}, {b0, b1}, arm, onSpine(l.at, l.side, s, nullptr, .5f), rig.parent);
    struct Tip { Vec3 p; int bn; };
    std::vector<Tip> tips;
    for (int i = 0; i < n; i++) {
      const float t = float(i) / float(n - 1);
      const Vec3 tip = feather ? pt(lerp(1.f, .52f, t * t * .6f + t * .4f), lerp(.10f, -.85f, std::sqrt(t))) : pt(lerp(1.f, .46f, t), lerp(.02f, -.82f, std::pow(t, .7f)));
      const int bn = bone(b1, W);
      if (!i) rig.ray = bn;
      tips.push_back({tip, bn});
      if (!feather || i == 0) spike(W, tip - W, length(tip - W), arm.thick * l.taper * .8f, .1f, {0, 0, -1}, bn, feather ? SkinPart::Hide : SkinPart::Membrane, i, 2);
    }
    const SkinPart skin = feather ? SkinPart::Hair : SkinPart::Membrane;
    const float scallop = feather ? .10f : .24f;
    auto web = [&](Vec3 hub, int hubBone, Vec3 a, int ba, Vec3 c, int bc, int seed) {
      // The trailing edge dips between two fingers. Feathers get several short dips instead of one.
      const int cuts = detail ? 1 : feather ? 3 : 2;
      Vec3 prev = a; int pb = ba;
      for (int k = 1; k <= cuts * 2; k++) {
        const float t = float(k) / float(cuts * 2);
        Vec3 p = lerp(a, c, t);
        const float in = feather ? (k % 2 ? scallop : 0.f) : std::sin(t * kPi) * scallop;
        p = lerp(p, hub, in);
        const int bn = t < .5f ? ba : bc;
        sheet({hub, hubBone, .1f}, {prev, pb, 1}, {p, bn, 1}, skin, seed * 7 + k, -1, .95f);
        prev = p; pb = bn;
      }
    };
    for (int i = 0; i + 1 < n; i++) web(W, tips[size_t(i)].bn, tips[size_t(i)].p, tips[size_t(i)].bn, tips[size_t(i) + 1].p, tips[size_t(i) + 1].bn, i);
    const Tip last = tips.back();
    const float back = std::max(l.at - C * .75f / std::max(curve.length, .01f), .02f);
    const Vec3 H = onSpine(back, std::min(l.side, .8f), s, nullptr, .95f), M = lerp(lerp(last.p, H, .5f), E, feather ? .12f : .3f);
    const int hb = spineBone(back);
    sheet({W, b1, .2f}, {last.p, last.bn, 1}, {M, b1, 1}, skin, 50);
    sheet({W, b1, .2f}, {M, b1, 1}, {E, b1, .2f}, skin, 51);
    sheet({E, b1, .2f}, {M, b1, 1}, {H, hb, 1}, skin, 52);
    sheet({E, b0, .2f}, {H, hb, 1}, {S, rig.parent, .1f}, skin, 53);
    if (!feather) spike(W, {s * .3f, .5f, 1}, L * .07f, arm.thick * .3f, .6f, {0, -1, 0}, b1, SkinPart::Horn);
    rig.reach = L;
    addRig(rig);
  }

  // Insect wings, fins and flippers: one flat leaf, on two bones so that it can bend.
  void blade(const Limb& l, LimbRig rig, Vec3 root, Vec3 normal, float s) {
    Vec3 d{s * l.out, l.up, l.fwd};
    if (rig.side == 0) d.x = 0;
    if (dot(d, d) < 1e-6f) d = normal;
    d = normalize(d);
    Vec3 chordDir = Vec3{0, 0, -1} - d * dot(Vec3{0, 0, -1}, d);
    chordDir = dot(chordDir, chordDir) > .01f ? normalize(chordDir) : Vec3{0, -1, 0};
    const Vec3 mid = root + d * (l.length * .45f);
    const int b0 = bone(rig.parent, root), b1 = bone(b0, mid);
    rig.bone = b0; rig.segments = 2; rig.joints = {root, mid, root + d * l.length}; rig.reach = l.length;
    const bool insect = l.kind == LimbKind::Wing;
    const int n = detail ? 3 : 6;
    auto edge = [&](float t, bool lead) {   // a leaf: narrow root, wide middle, round or swept tip
      const float w = insect ? std::pow(std::max(std::sin(kPi * std::pow(t, .75f)), 0.f), .6f) * .5f + .05f * (1 - t) : (1 - t * t * .75f) * .5f;
      return root + d * (l.length * t) + chordDir * (l.chord * (lead ? -w : w) + (insect ? 0 : l.chord * .5f * t));
    };
    const SkinPart part = insect ? SkinPart::Membrane : SkinPart::Hide;
    for (int i = 0; i < n; i++) {
      const float t0 = float(i) / float(n), t1 = float(i + 1) / float(n);
      const int ba = t0 < .45f ? b0 : b1, bc = t1 < .45f ? b0 : b1;
      const Corner A{edge(t0, true), ba, t0}, B{edge(t0, false), ba, t0}, C{edge(t1, true), bc, t1}, D{edge(t1, false), bc, t1};
      sheet(A, B, D, part, i); sheet(A, D, C, part, i);
      if (!insect) spike(A.p, C.p - A.p, length(C.p - A.p) * 1.05f, l.thick * (1 - t0 * .8f), 0, d, ba, SkinPart::Hide, i);
    }
    addRig(rig);
  }

  int rigAt = 0;
  void addRig(const LimbRig& r) { if (boning) sk.limbs.push_back(r); rigAt++; }

  // ---- heads ----
  void head(int index, Vec3 at, int parent, float fan, HeadRig rig) {
    const BeastHead& h = b.head;
    const float s = h.size, W = h.wide, T = h.tall;
    const Quat q = rotY(fan * h.spread * .9f) * rotX(h.pitch);
    const Vec3 f = rotate(q, {0, 0, 1}), u = rotate(q, {0, 1, 0}), x = rotate(q, {1, 0, 0});
    auto P = [&](float px, float py, float pz) { return at + x * (px * s) + u * (py * s) + f * (pz * s); };
    const int hb = bone(parent, at);
    rig.head = hb; rig.fan = fan;
    const int sides = detail ? 6 : 11;
    const bool jaws = h.mouth == Mouth::Jaws || h.mouth == Mouth::Trunk;
    const float nose = jaws ? .75f + h.snout * (h.mouth == Mouth::Trunk ? .35f : 1.f) : h.mouth == Mouth::Maw ? .75f : .7f;
    auto ring = [&](float pz, float py, float w, float t, int bn, float along) { return Ring{P(0, py, pz), x, u, w * s * W, t * s * T, bn, bn, 1, along}; };
    std::vector<Ring> r;
    Ring nape = ring(-.75f, -.05f, .72f, .78f, hb, 0); nape.b1 = parent; nape.w = .5f;
    r.push_back(nape);
    r.push_back(ring(-.3f, .06f, .96f, .98f, hb, .15f));
    r.push_back(ring(.15f, .08f, .98f, .94f, hb, .3f));
    if (jaws) {
      r.push_back(ring(.50f, .05f, .80f, .70f, hb, .45f));
      r.push_back(ring(lerp(.5f, nose, .35f), .02f, .60f, .46f, hb, .6f));
      if (!detail) r.push_back(ring(lerp(.5f, nose, .7f), .0f, .52f, .38f, hb, .8f));
      r.push_back(ring(nose - .06f, .0f, .46f, .34f, hb, .95f));
    } else r.push_back(ring(nose - .15f, .0f, .62f, .60f, hb, .7f));
    const int tube = solid(r, .6f);
    sweep(r, sides, SkinPart::Hide, tube);

    Rng rng(91);
    if (jaws) {
      // The lower jaw swings about a point below the ears.
      const Vec3 hinge = P(0, -.30f * T, .0f);
      const int jb = rig.jaw = bone(hb, hinge);
      const float deep = .24f * h.jaw, end_ = nose - .12f;
      std::vector<Ring> j;
      for (auto [k, w] : {std::pair{0.f, .88f}, {.35f, .74f}, {.75f, .55f}, {1.f, .45f}}) j.push_back(ring(lerp(-.05f, end_, k), lerp(-.47f, -.31f, k) * T - deep * .25f, w, deep * (1.15f - .4f * k), jb, k));
      sweep(j, detail ? 5 : 9, SkinPart::Hide, -1, .88f);
      // The inside of the mouth, seen when it opens.
      std::vector<Ring> g;
      for (auto [k, w] : {std::pair{.05f, .60f}, {.5f, .46f}, {.96f, .30f}}) g.push_back(ring(lerp(.0f, end_, k), lerp(-.47f, -.31f, k) * T + deep * (.90f - .4f * k) - .05f, w, .06f, jb, k));
      sweep(g, detail ? 4 : 6, SkinPart::Mouth, -1, .6f);
      const int teeth = detail ? 2 : std::clamp(int(3 + h.snout * 3), 3, 9);
      if (h.teeth > .02f) for (float side : {1.f, -1.f}) for (int i = 0; i < teeth; i++) {
        const float k = (float(i) + .4f) / float(teeth), z = lerp(.35f, nose - .1f, k), w = lerp(.60f, .40f, k) * .88f;
        const float fang = (i == teeth - 2 || teeth < 3 ? 1.9f : 1.f) * h.teeth * .22f;
        spike(P(side * w * W, -.20f * T, z), u * -1.f + f * .1f, fang * s, .06f * s * (1 + h.teeth * .4f), .2f, f * -1.f, hb, SkinPart::Horn, i);
        if (i && !detail) spike(P(side * w * W * .92f, (-.42f) * T, z - .07f), u, fang * s * .75f, .055f * s, .2f, f * -1.f, jb, SkinPart::Horn, i);
      }
      // Nose pad or nostrils.
      if (h.mouth == Mouth::Jaws) {
        if (b.paint.surface == 1) ball(P(0, .12f * T, nose + .05f), Vec3{.2f * W, .14f * T, .14f} * s, hb, SkinPart::Pad, f, 6);
        else if (!detail) for (float side : {1.f, -1.f}) ball(P(side * .2f * W, .26f * T, nose - .12f), Vec3{.07f, .07f, .09f} * s, hb, SkinPart::Mouth, u, 4);
      }
      rig.mouth = P(0, -.25f * T, nose);
    } else if (h.mouth == Mouth::Beak) {
      const float len = .5f + h.snout * .8f;
      const int jb = rig.jaw = bone(hb, P(0, -.2f * T, .3f));
      auto bill = [&](float y, float t, float droop, int bn, float scale) {
        std::vector<Ring> g;
        for (float k : {0.f, .35f, .7f, 1.f}) { Ring a = ring(.45f + len * k * scale, y - droop * k * k, .5f * (1 - k * .93f), t * (1 - k * .85f), bn, k); g.push_back(a); }
        sweep(g, detail ? 4 : 7, SkinPart::Horn, -1, bn == jb ? .8f : 1.f);
      };
      bill(.02f, .46f * h.jaw, .32f, hb, 1); bill(-.34f * T, .20f * h.jaw, .05f, jb, .78f);
      rig.mouth = P(0, -.2f, .45f + len);
    } else if (h.mouth == Mouth::Mandibles) {
      const float len = .5f + h.snout * .7f;
      rig.jaw = bone(hb, P(.35f * W, -.25f * T, .5f)); rig.jaw2 = bone(hb, P(-.35f * W, -.25f * T, .5f));
      for (float side : {1.f, -1.f}) {
        const int bn = side > 0 ? rig.jaw : rig.jaw2;
        spike(P(side * .4f * W, -.28f * T, .42f), f + x * (side * .75f), len * s * 1.25f, .2f * s * h.jaw, 1.5f, x * -side, bn, SkinPart::Shell, 0, 4);
        if (!detail) for (int i = 0; i < 2; i++) spike(P(side * .18f * W, -.35f * T, .55f), f + u * -.7f + x * (side * .2f * float(i)), .4f * s, .05f * s, .4f, f * -1.f, hb, SkinPart::Hide, i);
      }
      rig.mouth = P(0, -.3f, .9f);
    } else if (h.mouth == Mouth::Maw) {
      const Vec3 c = P(0, -.05f, nose - .08f);
      std::vector<Ring> g{ring(nose - .25f, -.05f, .6f, .6f, hb, 0), ring(nose + .02f, -.05f, .66f, .64f, hb, .5f), ring(nose + .03f, -.05f, .5f, .48f, hb, 1)};
      sweep(g, detail ? 6 : 11, SkinPart::Mouth, -1, .7f);
      const int n = detail ? 6 : 12;
      for (int rows = 0; rows < (detail ? 1 : 2); rows++) for (int i = 0; i < n; i++) { const float a = kTau * (float(i) + .5f * float(rows)) / float(n), w = rows ? .34f : .58f; const Vec3 o = x * (std::cos(a) * W) + u * (std::sin(a) * T); spike(c + o * (w * s) + f * (.08f * s), f - o * (rows ? .9f : .25f), (.18f + .3f * h.teeth) * s * (rows ? .7f : 1.f), .08f * s, .5f, -o, hb, SkinPart::Horn, i); }
      rig.mouth = c;
    } else rig.mouth = P(0, -.1f, .8f);
    if (h.mouth == Mouth::Trunk) {
      const float len = (1.6f + h.snout * 1.6f) * s;
      Limb t; t.thick = .34f * s; t.taper = .45f; t.muscle = 0; t.joints = 5;
      std::vector<Vec3> j; std::vector<int> bn;
      const Vec3 from = P(0, .0f, nose - .2f);
      for (int i = 0; i <= 5; i++) { const float k = float(i) / 5; j.push_back(from + f * (std::sin(k * 1.9f) * len * .22f) - Vec3{0, 1, 0} * (k * len * .92f)); }
      for (int i = 0; i < 5; i++) bn.push_back(bone(i ? bn.back() : hb, j[size_t(i)]));
      rig.trunk = bn[0]; rig.trunks = 5;
      chain(j, bn, t, P(0, 0, nose - .5f), hb);
    }

    // Eyes sit on the skull wherever the line from its middle meets the skin.
    const float er = h.eyeSize * s * (h.gaze == Gaze::Compound ? .85f : .62f);
    for (int i = 0; i < h.eyes; i++) {
      const bool lone = h.eyes % 2 && i == h.eyes - 1;
      const float side = lone ? 0 : i % 2 ? -1.f : 1.f, row = float(i / 2);
      const float a = lerp(.35f, 1.25f, h.eyeSide) * (1 + row * .16f);
      Vec3 d = f * (std::cos(a) * .9f) + x * (std::sin(a) * side) + u * (lone ? .55f : .42f - row * .22f + (row > 1 ? .5f : 0.f));
      d = normalize(d);
      const Vec3 mid = P(0, .08f, lone ? .2f : .12f - row * .2f);
      float t = .2f * s;
      for (int k = 0; k < 24 && tubeDistance(tubes[size_t(tube)], mid + d * t) < -er * .22f; k++) t += .05f * s;
      const Vec3 look = normalize(d + f * .35f);
      ball(mid + d * t, {er, er, er}, hb, SkinPart::Eye, look, 8, int(h.gaze));
      // A brow throws the eye into shadow, which is most of what makes a face look fierce.
      if (!detail && h.eyes <= 2 && !lone && h.mouth != Mouth::Mandibles && h.gaze != Gaze::Compound) {
        std::vector<Ring> g;
        const Vec3 b0 = mid + d * (t + er * .15f) + u * (er * .85f);
        for (float k : {-1.3f, 0.f, 1.2f}) { const Vec3 c = b0 + (f - u * .28f) * (k * er) - d * (std::fabs(k) * er * .35f); g.push_back({c, normalize(cross(u, f)), u, er * .62f * (1 - std::fabs(k) * .35f), er * .36f * (1 - std::fabs(k) * .3f), hb, hb, 1, .3f}); }
        sweep(g, 5, SkinPart::Hide, -1, .85f);
      }
    }

    if (h.ears != Ears::None) for (float side : {1.f, -1.f}) {
      const Vec3 from = P(side * .58f * W, .72f * T, -.28f);
      const float e = h.earSize * s;
      auto leaf = [&](Vec3 dir, float len, float wide, float droop, SkinPart part) {  // a hollow leaf
        dir = normalize(dir);
        const Vec3 across = normalize(cross(dir, f + x * (side * .5f))), face = cross(across, dir);
        const Vec3 tip = from + dir * len - u * droop, l0 = from - across * (wide * .5f), r0 = from + across * (wide * .5f), lm = from + dir * (len * .5f) - across * (wide * .55f) - u * (droop * .3f), rm = from + dir * (len * .5f) + across * (wide * .55f) - u * (droop * .3f), deep = from + dir * (len * .35f) + face * (wide * (dot(face, f) > 0 ? -.25f : .25f));
        for (auto& [p0, p1] : {std::pair{l0, lm}, {lm, tip}, {tip, rm}, {rm, r0}}) sheet({p0, hb, .2f}, {p1, hb, .8f}, {deep, hb, .1f}, part, 3, -1, .85f);
      };
      // A broad round ear: a fan from the root, flat against the neck or cupped upright.
      auto round_ = [&](Vec3 root, Vec3 out, Vec3 down, float r) {
        out = normalize(out); down = normalize(down - out * dot(down, out));
        const Vec3 mid = root + out * (r * .75f);
        const int n = detail ? 5 : 8;
        Vec3 before;
        for (int i = 0; i <= n; i++) {
          const float a = kTau * (float(i) / float(n));
          const Vec3 q = mid - out * (std::cos(a) * r * .9f) + down * (std::sin(a) * r * (1.05f + .15f * std::sin(a)) + r * .15f * (1 - std::cos(a))) + f * (r * .12f * std::cos(a));
          if (i) sheet({mid, hb, .1f}, {before, hb, .9f}, {q, hb, .9f}, SkinPart::Hide, 3);
          before = q;
        }
      };
      switch (h.ears) {
        case Ears::Point: leaf(u + x * (side * .35f) - f * .1f, .75f * e, .55f * e, 0, SkinPart::Hide); break;
        case Ears::Round: round_(P(side * .62f * W, .62f * T, -.1f), u + x * (side * .8f), x * -side + f * .5f, .32f * e); break;
        case Ears::Long: leaf(u + x * (side * .3f) - f * .35f, 1.5f * e, .5f * e, 0, SkinPart::Hide); break;
        case Ears::Floppy: round_(P(side * .8f * W, .45f * T, -.15f), x * (side * .55f) - f * .9f, u * -1.f, .62f * e); break;
        case Ears::Fin: leaf(x * side + u * .5f - f * .9f, 1.1f * e, .9f * e, 0, SkinPart::Membrane); break;
        default: break;
      }
    }

    for (auto& p : b.parts) {
      const float len = p.size;
      const SkinPart horn = p.glow ? SkinPart::Glow : SkinPart::Horn;
      switch (p.kind) {
        case PartKind::Horns: {
          const int pairs = std::clamp(p.count, 1, 4);
          for (int i = 0; i < pairs; i++) for (float side : {1.f, -1.f}) {
            const float k = float(i) / 4;
            spike(P(side * (.5f + k * .3f) * W, (.72f - k * .5f) * T, .0f - k * .8f), u * (1 - k) + x * (side * (.5f + .3f * std::fabs(p.curl))) - f * (p.curl * .6f), len * (1 - k * .8f), .17f * s * std::min(1.3f, .55f + len / s * .2f), p.curl * 2.2f, p.curl > .9f ? f - u * .6f : p.curl < 0 ? f : f * -1.f, hb, horn, i, 5);
          }
          break;
        }
        case PartKind::Antlers: for (float side : {1.f, -1.f}) {
          const Vec3 from = P(side * .4f * W, .75f * T, -.1f), d = normalize(u + x * (side * .55f) - f * .35f);
          spike(from, d, len, .1f * s, .7f, f, hb, horn, 1, 4);
          for (int i = 1; i <= std::clamp(p.count, 1, 5); i++) { const float k = float(i) / 6; spike(from + d * (len * k) + f * (len * k * k * .25f), f * .9f + u * .7f + x * (side * .3f * float(i % 2)), len * (.5f - k * .25f), .065f * s, .5f, u, hb, horn, i, 2); }
        } break;
        case PartKind::Tusks: for (float side : {1.f, -1.f}) spike(P(side * .42f * W, -.25f * T, nose * .72f), f - u * .55f + x * (side * .35f), len, .12f * s, 1.5f * std::max(p.curl, .1f), u, hb, horn, 0, 5); break;
        case PartKind::NoseHorn: { const int n = std::clamp(p.count, 1, 3); for (int i = 0; i < n; i++) spike(P(0, (.32f + .25f * float(i)) * T, nose - .15f - .45f * float(i)), u + f * (.55f - .2f * float(i)), len * (1 - .4f * float(i)), .2f * s, p.curl, f * -1.f, hb, horn, i, 4); } break;
        case PartKind::Crest: {
          const int n = detail ? 3 : 7;
          const SkinPart part = p.glow ? SkinPart::Glow : b.paint.surface == 3 || b.paint.surface == 1 ? SkinPart::Hair : SkinPart::Horn;
          for (int i = 0; i < n; i++) { const float k = float(i) / float(n - 1); spike(P(0, .85f * T - k * .15f, .45f - k * 1.1f), u * (1.2f - k * .7f) - f * (.3f + k), len * (.55f + .45f * std::sin(k * kPi)), .13f * s, p.curl, f * -1.f, hb, part, i, 2, .5f); }
          break;
        }
        case PartKind::Antennae: for (float side : {1.f, -1.f}) for (int i = 0; i < std::clamp(p.count / 2, 1, 2); i++) {
          // Swept in steps by hand, since the tip has to sit at the end of the curve.
          Vec3 q = P(side * (.3f + .2f * float(i)) * W, .8f * T, .15f - .4f * float(i)), d = normalize(u * 1.1f + x * (side * (.45f + .4f * float(i))) + f * .25f);
          const Vec3 axis = normalize(cross(d, f));
          std::vector<Ring> g;
          const int n = detail ? 3 : 6;
          for (int k = 0; k < n; k++) { g.push_back(limbRing(q, d, s * .075f * (1 - .5f * float(k) / float(n)), 1, hb, hb, 1, float(k) / float(n))); q += d * (len / float(n)); d = rotate(axisAngle(axis, (.5f + p.curl) / float(n)), d); }
          sweep(g, 4, SkinPart::Hide, -1, .9f);
          ball(q - d * (len / float(n)), Vec3{1, 1, 1} * (s * .15f), hb, horn, d, 6);
        } break;
        case PartKind::Glands: for (float side : {1.f, -1.f}) ball(P(side * .75f * W, -.1f * T, -.35f), Vec3{.3f, .3f, .36f} * len * 2, hb, p.glow ? SkinPart::Glow : SkinPart::Membrane, x * side, 7); break;
        default: break;
      }
    }
    if (boning) sk.heads.push_back(rig);
    (void)index;
  }

  void heads() {
    const int n = b.head.count;
    const Vec3 front = curve.centre(1) + curve.along(1) * (b.head.size * .25f);
    HeadRig first;
    first.neck = sk.shoulders + 1; first.necks = std::max(0, sk.spine - 1 - sk.shoulders);
    if (b.head.seat == Seat::Chest) {   // sunk into the front of the body, wherever that is
      const float t = lerp(clamp01((float(sk.shoulders) + .5f) / float(sk.spine)), .8f, .5f);
      const Ring g = spineRing(t);
      const float up = std::fabs(g.up.z), ahead = std::fabs(curve.along(t).z);
      const float skin = std::min(up > .05f ? g.ru / up : 1e9f, ahead > .05f ? (1 - t) * curve.length / ahead + g.ru * .5f : 1e9f);
      first.chest = true; first.necks = 0;
      head(0, g.c + Vec3{0, 0, std::max(skin - b.head.size * .35f, 0.f)}, spineBone(t), 0, first);
      return;
    }
    head(0, front, sk.spine - 1, 0, first);
    // Extra heads: copies of the neck, fanned out from the shoulders.
    const float start = std::min((float(sk.shoulders) + .9f) / float(sk.spine), .9f);
    for (int i = 1; i < n; i++) {
      const float fan = float((i + 1) / 2) * (i % 2 ? 1.f : -1.f) / std::max(1.f, std::floor(float(n) / 2));
      const Vec3 o = curve.centre(start);
      const Quat q = rotY(fan * b.head.spread * 1.3f) * rotX(std::fabs(fan) * .12f);
      constexpr int kBonesEach = 4;
      HeadRig rig;
      rig.necks = kBonesEach;
      std::vector<Ring> r;
      std::vector<int> bn;
      const int parent = spineBone(start);
      for (int k = 0; k < kBonesEach; k++) { const int id = bone(k ? bn.back() : parent, o + rotate(q, curve.centre(lerp(start, 1.f, float(k) / kBonesEach)) - o)); bn.push_back(id); }
      rig.neck = bn[0];
      const int rings = detail ? 4 : 9;
      for (int k = 0; k <= rings; k++) {
        const float t = float(k) / float(rings), f = t * kBonesEach - .5f;
        Ring g = spineRing(lerp(start, 1.f, t));
        g.c = o + rotate(q, g.c - o); g.side = rotate(q, g.side); g.up = rotate(q, g.up);
        g.rs *= .86f; g.ru *= .86f;
        const int j = std::clamp(int(std::floor(f)), 0, kBonesEach - 1);
        g.b0 = f < 0 ? parent : bn[size_t(j)]; g.b1 = f < 0 ? bn[0] : bn[size_t(std::min(j + 1, kBonesEach - 1))]; g.w = f < 0 ? .5f - (f + .5f) : 1 - (f - float(j));
        r.push_back(g);
      }
      sweep(r, detail ? 6 : 11, SkinPart::Hide, solid(r, .6f));
      head(i, o + rotate(q, front - o), bn.back(), fan, rig);
    }
  }

  // ---- things along the body ----
  void extras() {
    int seed = 0;
    for (auto& p : b.parts) {
      const SkinPart horn = p.glow ? SkinPart::Glow : SkinPart::Horn;
      const int n = detail ? std::max(2, p.count / 2) : p.count;
      const Vec3 tail = curve.centre(0), out_ = curve.along(0) * -1.f;
      switch (p.kind) {
        case PartKind::Spikes: for (int i = 0; i < n; i++) {
          const float k = n > 1 ? float(i) / float(n - 1) : .5f, t = lerp(p.at, p.to, k), big = .45f + .55f * std::sin(k * kPi);
          const Vec3 d = curve.along(t);
          for (float side : {0.f, 1.f, -1.f}) {
            if (side != 0 && (detail || p.count < 10)) continue;
            Vec3 nrm; const Vec3 at = onSpine(t, side == 0 ? 1.f : .80f, side, &nrm, .92f);
            spike(at, nrm - d * (p.curl * .6f), p.size * big * (side == 0 ? 1.f : .6f), p.size * .2f, p.curl, d * -1.f, spineBone(t), horn, seed++, 2);
          }
        } break;
        case PartKind::Plates: for (int i = 0; i < n; i++) {
          const float k = n > 1 ? float(i) / float(n - 1) : .5f, t = lerp(p.at, p.to, k), big = p.size * (.35f + .65f * std::sin(k * kPi)), side = i % 2 ? .07f : -.07f;
          Vec3 nrm; const Vec3 at = onSpine(t, 1 - std::fabs(side), side < 0 ? -1.f : 1.f, &nrm, .9f), d = curve.along(t);
          const int bn = spineBone(t);
          const SkinPart part = p.glow ? SkinPart::Glow : SkinPart::Shell;
          const Vec3 thick = Vec3{1, 0, 0} * (big * .09f), a = at - d * (big * .36f), c = at + d * (big * .36f), l = at + nrm * (big * .55f) - d * (big * .52f), r = at + nrm * (big * .5f) + d * (big * .42f), top = at + nrm * big - d * (big * (.1f + p.curl * .4f));
          for (float s : {1.f, -1.f}) {
            const Vec3 o = thick * s, m0 = at + nrm * (big * .45f) + o * 1.6f;
            const Vec3 ringPts[] = {a + o, l, top, r, c + o};
            for (int e = 0; e + 1 < 5; e++) sheet({ringPts[e], bn, e == 0 ? 0.f : .8f}, {ringPts[e + 1], bn, e == 3 ? 0.f : .8f}, {m0, bn, .4f}, part, seed);
          }
          seed++;
        } break;
        case PartKind::Sail: {
          const int k = detail ? 5 : 14;
          Corner low{}, high{};
          for (int i = 0; i <= k; i++) {
            const float f = float(i) / float(k), t = lerp(p.at, p.to, f), tall = p.size * std::pow(std::sin(lerp(.12f, 2.9f, f)), .7f) * (i % 2 ? .93f : 1.f);
            Vec3 nrm; const Vec3 at = onSpine(t, 1, 0, &nrm, .9f), d = curve.along(t);
            const Corner lo{at, spineBone(t), 0}, hi{at + nrm * tall - d * (tall * p.curl * .7f), spineBone(t), 1};
            if (i) { sheet(low, lo, hi, p.glow ? SkinPart::Glow : SkinPart::Membrane, i); sheet(low, hi, high, p.glow ? SkinPart::Glow : SkinPart::Membrane, i); }
            if (!detail && i % 2 == 0) spike(at, hi.p - at, length(hi.p - at) * 1.06f, p.size * .035f, 0, d, lo.bn, SkinPart::Horn, i);
            low = lo; high = hi;
          }
        } break;
        case PartKind::Mane: {
          const int rows = detail ? 3 : 6, round = detail ? 5 : 9;
          Rng r(7);
          for (int i = 0; i < rows; i++) for (int j = 0; j < round; j++) {
            const float t = lerp(p.at, p.to, (float(i) + r.unit() * .6f) / float(rows)), a = lerp(.18f, 1.f, float(j) / float(round - 1));
            const float len = p.size * r.range(.7f, 1.2f);
            for (float side : {1.f, -1.f}) { if (a > .98f && side < 0) continue; Vec3 nrm; const Vec3 at = onSpine(t, a, side, &nrm, .9f); spike(at, nrm * .8f - curve.along(t) * 1.1f - Vec3{0, .25f, 0}, len, len * .22f, .5f, {0, -1, 0}, spineBone(t), SkinPart::Hair, seed++, 2, .6f); }
          }
        } break;
        case PartKind::Shell: {
          // A second skin over the back, in overlapping bands.
          const int bands = std::clamp(p.count, 1, 12), arc = detail ? 6 : 10;
          for (int i = 0; i < bands; i++) {
            const float t0 = lerp(p.at, p.to, float(i) / float(bands)), t1 = lerp(p.at, p.to, (float(i) + 1.12f) / float(bands));
            std::vector<uint32_t> prev;
            for (int k = 0; k < 3; k++) {
              const float t = std::min(lerp(t0, t1, float(k) * .5f), 1.f), f = clamp01((t - p.at) / std::max(p.to - p.at, .01f));
              const float puff = 1 + p.size * (.25f + std::sqrt(std::max(std::sin(clamp01(f) * kPi), 0.f))) * (bands > 1 ? 1.06f - .05f * float(k) : 1.f);
              const Ring g = spineRing(t);
              std::vector<uint32_t> row;
              for (int j = 0; j <= arc; j++) {
                const float a = lerp(-1.95f, 1.95f, float(j) / float(arc)), c = std::cos(a), s = std::sin(a);
                const float lip = std::fabs(a) > 1.8f ? .98f : 1.f;
                row.push_back(vertex(g.c + g.side * (s * g.rs * puff * lip * 1.05f) + g.up * (c * g.ru * puff * lip), g.side * (s / g.rs) + g.up * (c / g.ru) + curve.along(t) * (k == 0 ? -.35f : .0f), SkinPart::Shell, g.b0, g.b1, g.w, f, std::fabs(a) / 1.95f, k == 0 ? .7f : 1.f, i));
              }
              if (k) for (size_t j = 0; j + 1 < row.size(); j++) { tri(prev[j], row[j], prev[j + 1]); tri(prev[j + 1], row[j], row[j + 1]); }
              prev = row;
            }
          }
        } break;
        case PartKind::TailClub: {
          const Vec3 c = tail + out_ * (p.size * .5f);
          ball(c, {p.size * .7f, p.size * .55f, p.size * .8f}, 0, SkinPart::Shell, out_, 9);
          for (int i = 0; i < std::min(n, 8); i++) { const float a = kTau * float(i) / float(std::min(n, 8)); const Vec3 d = Vec3{1, 0, 0} * std::cos(a) + Vec3{0, 1, 0} * std::sin(a); spike(c + d * (p.size * .45f), d + out_ * .2f, p.size * .6f, p.size * .17f, 0, out_, 0, horn, i); }
        } break;
        case PartKind::Stinger: ball(tail, Vec3{1, 1, 1} * (p.size * .36f), 0, SkinPart::Shell, out_, 7); spike(tail, out_, p.size * 1.3f, p.size * .2f, 1.3f, {0, -1, 0}, 0, horn, 0, 5); break;
        case PartKind::TailBlade: for (float s : {1.f, -1.f}) spike(tail, out_ + Vec3{0, s * .5f, 0}, p.size * (s > 0 ? 1.5f : .9f), p.size * .25f, .5f * s, {0, -1, 0}, 0, horn, 0, 4, .3f); break;
        case PartKind::TailFin: case PartKind::Fluke: {
          const bool flat = p.kind == PartKind::Fluke;
          const SpinePoint r = curve.at(.06f);
          const Vec3 from = curve.centre(.06f), across = flat ? Vec3{1, 0, 0} : normalize(Vec3{0, 1, 0} - out_ * out_.y);
          for (float s : {1.f, -1.f}) {
            const Vec3 tip = tail + across * (s * p.size) + out_ * (p.size * (.45f + .4f * p.curl)), notch = tail + out_ * (p.size * .3f), lead = from + across * (s * r.r * .5f), mid = lerp(lead, tip, .55f) - out_ * (p.size * .08f);
            const int bn = 0, b1 = spineBone(.06f);
            sheet({lead, b1, 0}, {mid, bn, .5f}, {notch, bn, .5f}, SkinPart::Hide, 1); sheet({mid, bn, .5f}, {tip, bn, 1}, {notch, bn, .5f}, SkinPart::Hide, 2);
            spike(lead, tip - lead, length(tip - lead), p.size * .07f, .1f, out_, bn, SkinPart::Hide, 0, 2);
          }
        } break;
        case PartKind::Tuft: for (int i = 0; i < (detail ? 3 : 8); i++) { const float a = float(i) * 2.4f; spike(tail - out_ * (p.size * .1f), out_ + (Vec3{1, 0, 0} * std::cos(a) + Vec3{0, 1, 0} * std::sin(a)) * .35f, p.size * (1 - .05f * float(i)), p.size * .2f, .4f, {0, -1, 0}, 0, SkinPart::Hair, i, 2); } break;
        default: break;   // head parts, made with the head
      }
    }
  }

  // ---- one skin ----
  // Pushes the points of blended tubes onto the smooth surface around all of them and takes the
  // normals from it. Triangles that end up well inside another tube are left out.
  void blend() {
    std::vector<uint8_t> buried(m->vertices.size(), 0);
    for (auto& part : blended) {
      const Tube& own = tubes[size_t(part.tube)];
      std::vector<const Tube*> near;
      for (auto& t : tubes) if (&t != &own && length(t.mid - own.mid) < t.reach + own.reach) near.push_back(&t);
      for (uint32_t i = part.first; i < part.last; i++) {
        SkinVertex& v = m->vertices[i];
        const float k = std::max(.02f * sk.height, .6f * std::min(own.reach, sk.girth) * own.blend);
        auto field = [&](Vec3 p) { float d = tubeDistance(own, p); for (auto* t : near) { if (length(p - t->mid) > t->reach + k) continue; d = smoothMin(d, tubeDistance(*t, p), k); } return d; };
        float other = 1e9f;
        for (auto* t : near) if (length(v.pos - t->mid) < t->reach + k) other = std::min(other, tubeDistance(*t, v.pos));
        if (other > k) continue;
        if (other < -k * .45f) { buried[i] = part.tube != 0; continue; }   // the trunk itself stays whole
        const float h = .004f * sk.height;
        Vec3 n;
        for (int step = 0; step < 3; step++) {
          const float d = field(v.pos);
          n = normalize(Vec3{field(v.pos + Vec3{h, 0, 0}) - field(v.pos - Vec3{h, 0, 0}), field(v.pos + Vec3{0, h, 0}) - field(v.pos - Vec3{0, h, 0}), field(v.pos + Vec3{0, 0, h}) - field(v.pos - Vec3{0, 0, h})});
          if (step == 2 || d > -1e-4f) break;
          v.pos += n * std::min(-d, k * .5f);
        }
        if (dot(n, n) > .5f) { v.nx = int8_t(n.x * 127); v.ny = int8_t(n.y * 127); v.nz = int8_t(n.z * 127); }
        v.shade = uint8_t(float(v.shade) * lerp(.72f, 1.f, smoothstep(-k * .4f, k * .5f, other)));
      }
    }
    std::vector<uint16_t> keep;
    for (size_t i = 0; i + 2 < m->indices.size(); i += 3) {
      const uint16_t a = m->indices[i], c = m->indices[i + 1], d = m->indices[i + 2];
      if (detail && buried[a] && buried[c] && buried[d]) continue;   // up close, a swinging leg can bring these into view
      keep.insert(keep.end(), {a, c, d});
    }
    m->indices = std::move(keep);
  }

  void pass(int level) {
    detail = level; m = &out.mesh[level];
    boning = level == 0; nextBone = 0; rigAt = 0;
    tubes.clear(); blended.clear();
    if (boning) { sk.height = 0; for (auto& p : curve.points) sk.height = std::max(sk.height, p.y + p.r); }
    spine();
    for (int i = 0; i < int(b.limbs.size()); i++) { if (b.limbs[size_t(i)].pair) { limb(i, 1); limb(i, -1); } else limb(i, 0); }
    heads();
    extras();
    blend();
  }

  void finish() {
    float legs = 0;
    for (auto& l : sk.limbs) if (l.kind == LimbKind::Leg) { sk.legs++; legs += l.reach; }
    sk.legLength = sk.legs ? legs / float(sk.legs) : 0;
    sk.height = 0; sk.belly = 1e9f;
    for (auto& p : curve.points) sk.belly = std::min(sk.belly, p.y - p.r);
    for (size_t i = 1; i < curve.points.size(); i++) { const SpinePoint& p = curve.points[i]; out.volume += kPi * p.r * p.r * p.w * curve.length / float(curve.points.size() - 1); }
    const float s = b.head.size;
    out.volume += out.limbVolume + 4 * s * s * s * b.head.wide * b.head.tall * (1 + .25f * b.head.snout) * float(b.head.count);
    for (auto& v : out.mesh[0].vertices) {
      // Wings do not count towards height, or a folded dragon would shrink.
      if (v.part != uint8_t(SkinPart::Membrane) && v.part != uint8_t(SkinPart::Hair)) sk.height = std::max(sk.height, v.pos.y);
      sk.reachBack = std::max(sk.reachBack, -v.pos.z); sk.reachFront = std::max(sk.reachFront, v.pos.z);
    }
    sk.height = std::max(sk.height, .01f);
  }
};

}  // namespace

BeastShape buildShape(const Beast& source) {
  Beast b = source;
  tidy(b);
  // Heads hang off the last spine bone, so keep enough bones in hand for the busiest recipes.
  Build k(b);
  k.pass(0);
  k.pass(1);
  k.finish();
  return std::move(k.out);
}

}  // namespace neo
