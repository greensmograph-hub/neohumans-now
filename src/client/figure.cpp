#include "client/figure.h"
#include "core/random.h"

namespace neo {

void drawFigure(Renderer& r, const Look& l, const Mat4 bones[kBones], const FigureLight& f, float time, float seed) {
  const Rig& g = *l.rig;
  if (g.body >= 0) {
    BodyInstance b;
    b.body = g.body; b.bones = bones; b.costume = &l.costume; b.glow = f.glow; b.flash = f.flash; b.silhouette = f.silhouette; b.outline = f.outline;
    r.body(b);
  }
  const float lamp = float(f.glow.a) / 255.f * .35f;
  auto part = [&](const RigPart& p) {
    ModelInstance m;
    m.model = p.model;
    const Quat a = g.body >= 0 ? g.align[p.bone] : Quat{};
    // Bone matrices act on rest-pose points; parts are modelled in the neutral pose, so undo the alignment.
    Quat turn;
    if (p.flap != 0) turn = rotY(p.flap * (-.9f + lerp(.10f * std::sin(time * 1.7f + seed), .8f * std::sin(time * 9 + seed), clamp01(f.wingBeat)) + .8f * clamp01(f.wingBeat)));
    m.xform = bones[p.bone] * makeTransform(g.joints[p.bone], Quat{-a.x, -a.y, -a.z, a.w}) * makeTransform(p.at, turn, p.scale);
    m.tintA = p.ownTints ? p.tintA : l.partA; m.tintB = p.ownTints ? p.tintB : l.partB;
    m.flash = f.flash; m.outline = f.outline;
    m.emissive = std::max(lamp, p.emissive);
    r.model(m);
  };
  for (auto& p : g.parts) part(p);
  for (auto& p : l.extras) if (!f.handsFull || p.bone != HandR) part(p);
  auto tail = [&](const TailShape& t, Color a, Color b) {
    Mat4 at = bones[Pelvis] * makeTransform(g.joints[Pelvis] + t.root, rotX(-t.droop));
    for (size_t i = 0; i < t.pieces.size(); i++) {
      const float sway = std::sin(time * 1.5f - float(i) * .7f + seed) * .22f + f.tailSwing;
      at = at * makeTransform({0, 0, i ? -t.step : 0}, rotY(sway) * rotX(i < 3 ? -.10f : .16f));
      ModelInstance m;
      m.model = t.pieces[i]; m.xform = at; m.tintA = a; m.tintB = b; m.flash = f.flash; m.outline = f.outline;
      r.model(m);
    }
  };
  tail(g.tail, l.partA, l.partB);
  tail(l.tail, l.tailA, l.tailB);
}

// Weave coordinates follow the cloth, even on a moving or tapered panel.
static float threadWeight(int weave, int row, int col) {
  const int edge = std::min(col, 15 - col);
  switch (weave) {
    case 1: return edge == 0 || row == 4 ? 1.f : 0.f;
    case 2: return float((row + col / 2) % 2);
    case 3: return row == edge / 2 ? 1.f : 0.f;
    case 4: return edge >= 7 - row || (row == 4 && col % 3 == 0) ? 1.f : .1f * row;
    case 5: return std::abs(row - 2) + (7 - edge) / 2 == 2 ? 1.f : 0.f;
    case 6: return (col + row) % 4 == 0 || (col - row) % 4 == 0 ? .85f : 0.f;
    case 7: return edge == 2 || edge == 5 ? 1.f : 0.f;
    case 8: return row * .25f;
    case 9: return (edge + row * 3) % 7 == 1 ? 1.f : 0.f;
    case 10: return edge <= row ? .9f : 0.f;
    default: return 0;
  }
}

void drawCape(Renderer& r, const Look& l, const Mat4 bones[kBones], Vec3 chain[6], const CapeMotion& m) {
  const float s = m.scale, speed = length(m.vel);
  const bool scarf = l.cape == Scarf;
  const bool shortCut = l.cape == ShortCape || l.cape == ShellCape;
  const float seg = (shortCut ? .13f : scarf || l.cape == Petals ? .20f : .245f) * s;
  const Rig& g = *l.rig;
  const Vec3 j = g.joints[Chest];
  const Vec3 root = transform(bones[Chest], {j.x, lerp(g.joints[ArmL].y, g.joints[Head].y, scarf ? .8f : .35f), j.z + (g.body >= 0 ? g.fit.backAt - .012f : -.11f)});
  const Vec3 side = normalize(transform(bones[Chest], j + Vec3{1, 0, 0}) - transform(bones[Chest], j));
  if (m.fresh) for (int i = 0; i < 6; i++) chain[i] = root + Vec3{0, -seg * float(i), 0} + m.behind * (.1f * s);
  chain[0] = root;
  for (int i = 1; i < 6; i++) {
    const float flap = std::sin(m.time * (5 + speed * .5f) - float(i) * 1.1f + m.seed) * (.3f + speed * .06f);
    chain[i] += (Vec3{0, -7, 0} + m.behind * 1.3f + side * (flap * .5f) + Vec3{0, flap * std::min(speed * .1f, 1.f), 0}) * std::min(m.dt * (1.2f + float(i) * .2f), .1f);
    chain[i] = chain[i - 1] + normalize(chain[i] - chain[i - 1]) * seg;
    const float front = dot(chain[i] - m.feet, m.behind);  // keep it behind the legs
    if (front < .17f * s && !m.loose) chain[i] += m.behind * (.17f * s - front);
  }
  const float shoulder = scarf ? .035f : std::fabs(g.joints[ArmL].x) * 1.02f / std::max(g.baseHeight, .1f) * 1.8f;
  const int kCols = l.cape >= Pennant || l.capeWeave ? 16 : 8;
  Vec3 grid[6][17];
  for (int i = 0; i < 6; i++) {
    const Vec3 along = normalize(i ? chain[i] - chain[i - 1] : chain[1] - chain[0]), out = normalize(cross(along, side));
    for (int c = 0; c <= kCols; c++) {
      const float k = float(c) / kCols * 2 - 1;
      float wide = (shoulder + (scarf ? .008f : .030f) * float(i)) * s;
      const float v = i * .2f;
      switch (l.cape) {
        case Pennant: wide *= 1 - .94f * v * v; break;
        case ShellCape: wide *= 1 + .55f * v; break;
        case Stole: wide *= .65f - .2f * v; break;
        case CometCape: wide *= 1 - .8f * v; break;
        case Streamers: case Swallowtail: wide *= 1 + .32f * v; break;
      }
      const float fold = std::sin(k * 8.5f + m.seed + float(i) * .25f) * (.010f + .010f * float(i)) * s * (scarf ? .3f : 1);
      Vec3 p = chain[i] + side * (k * wide) - out * fold;
      if (!scarf && i == 0) p += m.behind * (-.085f * k * k * s) + Vec3{0, (.045f - .03f * k * k) * s, 0};   // wraps over the shoulders
      if (i == 5 && l.cape == TatteredCape) p += along * (-seg * (.1f + .8f * hash2f(c, int(m.seed), 7)));
      if (i == 5 && l.cape != TatteredCape) p += along * (-seg * .18f * k * k);
      // Spread hem offsets across the chain to keep neighboring rows in order.
      float trim = 0;
      switch (l.cape) {
        case ShellCape: trim = .75f * std::abs(std::cos(k * 6.283185f)); break;
        case ForkCape: trim = 2.7f * (1 - std::fabs(k)); break;
        case Streamers: trim = std::fabs(k); break;
        case Petals: trim = 1.1f * std::abs(std::cos(k * 9.424778f)); break;
        case SailCape: trim = 1.45f * (k + 1); break;
        case Icicles: trim = c % 2 ? .4f * std::fabs(k) : 1.55f; break;
        case Swallowtail: trim = 1.75f * std::fabs(2 * std::fabs(k) - 1); break;
        case CometCape: p += side * (.32f * s * v * v); break;
      }
      p += along * (-seg * v * trim);
      grid[i][c] = p;
    }
  }
  Vertex3 t[5 * 16 * 12];
  int n = 0;
  for (int i = 0; i < 5; i++) for (int c = 0; c < kCols; c++) {
    if (i > 0 && l.cape == Streamers && (c == 4 || c == 5 || c == 10 || c == 11)) continue;
    if (i > 0 && l.cape == Swallowtail && std::abs(c - 7.5f) < i * .8f) continue;
    if (l.cape == SplitCape && i > 0 && (c == kCols / 2 || c == kCols / 2 - 1) ) { const float in = .5f * std::min(float(i) * .5f, 1.f); (c == kCols / 2 ? grid[i + 1][c] : grid[i + 1][c + 1]) = lerp(chain[i + 1], c == kCols / 2 ? grid[i + 1][c + 1] : grid[i + 1][c], in); }
    if (l.cape == TatteredCape && i == 4 && hash2f(c, 3, 5) < .2f) continue;
    const Vec3 a = grid[i][c], b = grid[i][c + 1], d = grid[i + 1][c], e = grid[i + 1][c + 1];
    const Color base = i == 4 && l.cape != Scarf ? mix(l.capeColor, rgb(0), .15f) : l.capeColor;
    const Color col = mix(base, l.partB, threadWeight(l.capeWeave, i, c));
    for (Vec3 p : {a, b, e, a, e, d}) t[n++] = {p, col};
    const Vec3 in = m.behind * (-.012f * s);          // the lining, a finger's width inside
    for (Vec3 p : {a, e, b, a, d, e}) t[n++] = {p + in, l.capeLining};
  }
  r.solid(t, n, m.outline);
}

Color auraTint(const std::string& aura) {
  if (aura == "flames") return withAlpha(rgb(0xff7820), .30f);
  if (aura == "frost") return withAlpha(rgb(0x88dcff), .26f);
  if (aura == "toxic") return withAlpha(rgb(0x68e838), .26f);
  if (aura == "void") return withAlpha(rgb(0x8838d8), .30f);
  if (aura == "ki") return withAlpha(rgb(0xffd848), .32f);
  if (aura == "lightning") return withAlpha(rgb(0x70b8ff), .30f);
  if (aura == "cosmic") return withAlpha(rgb(0xa868ff), .28f);
  if (aura == "radiant") return withAlpha(rgb(0xfff0a8), .30f);
  return rgb(0, 0);
}

void drawAura(Renderer& r, const std::string& aura, Vec3 feet, float height, float radius, Vec3 camRight, Vec3 camUp, float time, float seed) {
  if (aura.empty() || aura == "none") return;
  const float h = std::max(height, .2f), rad = std::max(radius, h * .22f);
  const float s = h / 1.8f;
  std::vector<Vertex3> v;
  v.reserve(192);
  auto diamond = [&](Vec3 c, float w, float tall, Color col) {
    const Vec3 dx = camRight * w, dy = camUp * tall;
    const Vec3 top = c + dy, bot = c - dy, lft = c - dx, rgt = c + dx;
    v.push_back({top, col}); v.push_back({rgt, col}); v.push_back({bot, col});
    v.push_back({top, col}); v.push_back({bot, col}); v.push_back({lft, col});
  };
  auto ribbon = [&](Vec3 a, Vec3 b, float w, Color ca, Color cb) {
    const Vec3 side = camRight * w;
    v.push_back({a - side, ca}); v.push_back({a + side, ca}); v.push_back({b + side, cb});
    v.push_back({a - side, ca}); v.push_back({b + side, cb}); v.push_back({b - side, cb});
  };

  if (aura == "flames") {
    for (int i = 0; i < 16; i++) {
      const float fi = float(i);
      const float cycle = std::fmod(time * (1.3f + .35f * hash2f(i, 1)) + hash2f(i, 2) * 4.f + seed * .17f, 1.f);
      const float ang = fi * 2.39996f + time * 1.1f + seed + std::sin(cycle * 6.f + fi) * .3f;
      const float rDist = rad * (.65f + .55f * hash2f(i, 3)) * (1.f - cycle * .35f);
      const Vec3 base = feet + Vec3{std::cos(ang) * rDist, cycle * h * 1.05f, std::sin(ang) * rDist};
      const float fade = std::sin(cycle * kPi);
      const Color c = withAlpha(cycle < .45f ? rgb(0xffe060) : cycle < .78f ? rgb(0xff7018) : rgb(0xd02810), .75f * fade);
      const float sz = (.055f + .04f * hash2f(i, 4)) * s * (1.1f - cycle * .55f);
      diamond(base, sz * .8f, sz * 2.2f, c);
    }
  } else if (aura == "frost") {
    for (int i = 0; i < 16; i++) {
      const float fi = float(i);
      const float cycle = std::fmod(time * (.45f + .18f * hash2f(i, 5)) + hash2f(i, 6) * 5.f + seed * .21f, 1.f);
      const float ang = fi * 2.39996f - time * .7f + seed;
      const float rDist = rad * (.85f + .75f * hash2f(i, 7));
      const Vec3 p = feet + Vec3{std::cos(ang) * rDist, (1.f - cycle) * h * 1.15f + .05f * h, std::sin(ang) * rDist};
      const float fade = std::sin(cycle * kPi);
      const Color c = withAlpha(i % 2 ? rgb(0xd8f8ff) : rgb(0x78d4ff), .78f * fade);
      const float sz = (.045f + .035f * hash2f(i, 8)) * s;
      // Crossed snowflake / ice shard.
      diamond(p, sz, sz * 1.35f, c);
      diamond(p, sz * 1.35f, sz * .45f, withAlpha(rgb(0xffffff), .55f * fade));
    }
  } else if (aura == "toxic") {
    for (int i = 0; i < 14; i++) {
      const float fi = float(i);
      const float cycle = std::fmod(time * (.75f + .28f * hash2f(i, 9)) + hash2f(i, 10) * 3.f + seed * .13f, 1.f);
      const float ang = fi * 2.39996f + time * .55f + seed;
      const float wob = std::sin(time * 4.5f + fi) * .08f * s;
      const float rDist = rad * (.75f + .65f * hash2f(i, 11)) + wob;
      const Vec3 p = feet + Vec3{std::cos(ang) * rDist, cycle * h * 1.02f, std::sin(ang) * rDist};
      const float fade = std::sin(cycle * kPi);
      const float sz = (.055f + .045f * hash2f(i, 12)) * s * (.6f + .6f * fade);
      diamond(p, sz, sz, withAlpha(i % 3 ? rgb(0x78f038) : rgb(0xc8ff68), .72f * fade));
      diamond(p + camUp * (sz * .3f) - camRight * (sz * .2f), sz * .32f, sz * .32f, withAlpha(rgb(0xe8ffb8), .6f * fade));
    }
  } else if (aura == "void") {
    for (int i = 0; i < 16; i++) {
      const float fi = float(i);
      const float cycle = std::fmod(time * (.85f + .3f * hash2f(i, 13)) + hash2f(i, 14) * 4.f + seed * .19f, 1.f);
      const float ang = fi * 2.39996f + time * (1.8f + .6f * (i % 3)) + seed;
      const float rDist = rad * (1.45f - .75f * cycle);
      const float y = (.15f + .85f * hash2f(i, 15)) * h + std::sin(ang * 2.f) * .12f * h;
      const Vec3 p = feet + Vec3{std::cos(ang) * rDist, y, std::sin(ang) * rDist};
      const float fade = std::sin(cycle * kPi);
      const float sz = (.05f + .035f * hash2f(i, 16)) * s;
      diamond(p, sz * 1.3f, sz * .85f, withAlpha(i % 2 ? rgb(0x9838e8) : rgb(0xd868ff), .78f * fade));
    }
  } else if (aura == "ki") {
    for (int i = 0; i < 14; i++) {
      const float fi = float(i);
      const float cycle = std::fmod(time * (2.1f + .5f * hash2f(i, 17)) + hash2f(i, 18) * 3.f + seed * .11f, 1.f);
      const float ang = fi * 2.39996f + time * .9f + seed;
      const float rDist = rad * (.8f + .45f * hash2f(i, 19));
      const Vec3 base = feet + Vec3{std::cos(ang) * rDist, cycle * h * .85f, std::sin(ang) * rDist};
      const Vec3 top = base + Vec3{0, (.32f + .28f * hash2f(i, 20)) * s, 0};
      const float fade = std::sin(cycle * kPi);
      ribbon(base, top, (.04f + .03f * hash2f(i, 21)) * s, withAlpha(rgb(0xffb828), .65f * fade), withAlpha(rgb(0xfff498), .15f * fade));
    }
  } else if (aura == "lightning") {
    const int step = int(time * 13.f + seed * 7.f);
    for (int i = 0; i < 7; i++) {
      const float a0 = hash2f(i, step, 1) * kTau;
      const float a1 = a0 + (hash2f(i, step, 2) - .5f) * 1.8f;
      const float r0 = rad * (.75f + .55f * hash2f(i, step, 3));
      const float r1 = rad * (.75f + .55f * hash2f(i, step, 4));
      const float y0 = (.1f + .85f * hash2f(i, step, 5)) * h;
      const float y1 = std::clamp(y0 + (hash2f(i, step, 6) - .5f) * .55f * h, .05f * h, 1.05f * h);
      const Vec3 p0 = feet + Vec3{std::cos(a0) * r0, y0, std::sin(a0) * r0};
      const Vec3 p2 = feet + Vec3{std::cos(a1) * r1, y1, std::sin(a1) * r1};
      const Vec3 p1 = lerp(p0, p2, .5f) + Vec3{(hash2f(i, step, 7) - .5f) * .25f * s, (hash2f(i, step, 8) - .5f) * .2f * s, (hash2f(i, step, 9) - .5f) * .25f * s};
      const Color c0 = withAlpha(rgb(0xb8ecff), .9f), c1 = withAlpha(rgb(0x58a8ff), .7f);
      ribbon(p0, p1, .025f * s, c0, c1);
      ribbon(p1, p2, .022f * s, c1, c0);
    }
  } else if (aura == "cosmic") {
    for (int i = 0; i < 16; i++) {
      const float fi = float(i);
      const float ang = fi * 2.39996f + time * (.65f + .35f * (i % 3)) + seed;
      const float rDist = rad * (.95f + .65f * hash2f(i, 22));
      const float y = (.12f + .92f * hash2f(i, 23)) * h + std::sin(time * 1.4f + fi) * .08f * h;
      const Vec3 p = feet + Vec3{std::cos(ang) * rDist, y, std::sin(ang) * rDist};
      const float twinkle = .35f + .65f * std::pow(.5f + .5f * std::sin(time * (3.5f + hash2f(i, 24) * 3.f) + fi), 2.f);
      const Color c = withAlpha(i % 3 == 0 ? rgb(0x80e8ff) : i % 3 == 1 ? rgb(0xc880ff) : rgb(0xffa8e0), .85f * twinkle);
      const float sz = (.035f + .03f * hash2f(i, 25)) * s * (.7f + .5f * twinkle);
      diamond(p, sz * 1.7f, sz * .35f, c);
      diamond(p, sz * .35f, sz * 1.7f, c);
    }
  } else if (aura == "radiant") {
    for (int i = 0; i < 14; i++) {
      const float fi = float(i);
      const float cycle = std::fmod(time * (.7f + .25f * hash2f(i, 26)) + hash2f(i, 27) * 4.f + seed * .15f, 1.f);
      const float ang = fi * 2.39996f + time * .5f + seed;
      const float rDist = rad * (.8f + .55f * hash2f(i, 28));
      const Vec3 p = feet + Vec3{std::cos(ang) * rDist, cycle * h * 1.1f + .05f * h, std::sin(ang) * rDist};
      const float fade = std::sin(cycle * kPi);
      const float sz = (.045f + .03f * hash2f(i, 29)) * s;
      diamond(p, sz, sz * 1.6f, withAlpha(i % 2 ? rgb(0xfff6c0) : rgb(0xffd860), .75f * fade));
    }
  }

  if (!v.empty()) r.glow(v.data(), int(v.size()));
}

}  // namespace neo
