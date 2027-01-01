#include "client/figure.h"
#include "core/random.h"

namespace neo {

void drawFigure(Renderer& r, const Look& l, const Mat4 bones[kBones], const FigureLight& f, float time, float seed) {
  const Rig& g = *l.rig;
  if (!g.creature.surfaces.empty()) {
    g.creature.draw(r, bones, time + seed, f.wingBeat, f.tailSwing, f.flash);
    return;
  }
  if (g.body >= 0) {
    BodyInstance b;
    b.body = g.body; b.bones = bones; b.costume = &l.costume; b.glow = f.glow; b.flash = f.flash; b.silhouette = f.silhouette;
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
    m.flash = f.flash;
    m.emissive = std::max(lamp, p.emissive);
    r.model(m);
  };
  for (auto& p : g.parts) part(p);
  for (auto& p : l.extras) part(p);
  auto tail = [&](const TailShape& t, Color a, Color b) {
    Mat4 at = bones[Pelvis] * makeTransform(g.joints[Pelvis] + t.root, rotX(-t.droop));
    for (size_t i = 0; i < t.pieces.size(); i++) {
      const float sway = std::sin(time * 1.5f - float(i) * .7f + seed) * .22f + f.tailSwing;
      at = at * makeTransform({0, 0, i ? -t.step : 0}, rotY(sway) * rotX(i < 3 ? -.10f : .16f));
      ModelInstance m;
      m.model = t.pieces[i]; m.xform = at; m.tintA = a; m.tintB = b; m.flash = f.flash;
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
  r.solid(t, n);
}

}  // namespace neo
