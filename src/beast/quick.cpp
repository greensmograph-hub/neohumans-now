#include "beast/quick.h"
#include <algorithm>
#include <cmath>
#include "core/random.h"

namespace neo {
namespace {
using Names = std::vector<std::string>;
float lengthOf(const Beast& b) { return SpineCurve(b.spine).length; }
Limb* first(Beast& b, LimbKind k) { for (auto& l : b.limbs) if (l.kind == k) return &l; return nullptr; }
const Limb* first(const Beast& b, LimbKind k) { return first(const_cast<Beast&>(b), k); }
int countOf(const Beast& b, LimbKind k) { return int(std::count_if(b.limbs.begin(), b.limbs.end(), [k](const Limb& l) { return l.kind == k; })); }

// Keeps the first `n` limbs of a kind, or adds more below the last one.
void setCount(Beast& b, LimbKind kind, int n) {
  int seen = 0;
  std::erase_if(b.limbs, [&](const Limb& l) { return l.kind == kind && ++seen > n; });
  for (; seen < n && b.limbs.size() < 8; seen++) {
    Limb l = newLimb(kind, lengthOf(b));
    for (auto& o : b.limbs) if (o.kind == kind) { l = o; l.at = std::max(.1f, o.at - .1f); l.length *= .93f; l.thick *= .9f; l.out *= 1.15f; }
    b.limbs.push_back(l);
  }
}

// A number seen as the nearest of a few steps.
QuickTrait steps(BeastGroup g, const char* name, Names options, std::vector<float> at, std::function<float(const Beast&)> get, std::function<void(Beast&, float)> set) {
  return {g, name, std::move(options),
          [at, get](const Beast& b) {
            const float v = get(b);
            if (v <= 0) return -2;
            int best = 0;
            for (int i = 1; i < int(at.size()); i++) if (std::fabs(std::log(v / at[size_t(i)])) < std::fabs(std::log(v / at[size_t(best)]))) best = i;
            return best;
          },
          [at, set](Beast& b, int i) { set(b, at[size_t(i)]); }};
}

// One kind of part out of a family, such as what grows on the back. Option 0 is none.
QuickTrait family(const char* name, std::vector<PartKind> kinds, float size, bool ofHead) {
  Names options{"none"};
  for (PartKind k : kinds) options.push_back(partNames()[size_t(k)]);
  auto in = [kinds](PartKind k) { const auto i = std::find(kinds.begin(), kinds.end(), k); return i == kinds.end() ? -1 : int(i - kinds.begin()); };
  return {BeastGroup::Parts, name, options,
          [in](const Beast& b) {
            int found = 0;
            for (auto& p : b.parts) if (const int i = in(p.kind); i >= 0) { if (found && found != i + 1) return -1; found = i + 1; }
            return found;
          },
          [in, kinds, size, ofHead](Beast& b, int i) {
            std::erase_if(b.parts, [&](const BeastPart& p) { return in(p.kind) >= 0; });
            if (!i) return;
            BeastPart p;
            p.kind = kinds[size_t(i - 1)];
            p.size = size * (ofHead ? b.head.size : lengthOf(b));
            if (p.kind == PartKind::Shell) p.size *= .5f;
            if (p.kind == PartKind::Sail) p.size *= 2.2f;
            if (p.kind == PartKind::Antlers || p.kind == PartKind::Antennae) p.size *= 2;
            p.count = ofHead ? (p.kind == PartKind::Antlers ? 4 : 2) : 10;
            if (b.parts.size() >= 10) b.parts.pop_back();
            b.parts.push_back(p);
          }};
}

template <class E> QuickTrait named(BeastGroup g, const char* name, const Names& options, E BeastHead::*field) {
  return {g, name, options, [field](const Beast& b) { return int(b.head.*field); }, [field](Beast& b, int i) { b.head.*field = E(i); }};
}

QuickTrait ends(const char* name, LimbKind kind, std::vector<LimbEnd> which) {
  Names options;
  for (LimbEnd e : which) options.push_back(endNames()[size_t(e)]);
  return {BeastGroup::Limbs, name, options,
          [kind, which](const Beast& b) {
            const Limb* l = first(b, kind);
            if (!l) return -2;
            for (auto& o : b.limbs) if (o.kind == kind && o.end != l->end) return -1;
            const auto i = std::find(which.begin(), which.end(), l->end);
            return i == which.end() ? -1 : int(i - which.begin());
          },
          [kind, which](Beast& b, int i) { for (auto& l : b.limbs) if (l.kind == kind) l.end = which[size_t(i)]; }};
}

bool sameCoat(const SkinPaint& a, const SkinPaint& b) {
  auto eq = [](Color x, Color y) { return x.r == y.r && x.g == y.g && x.b == y.b; };
  return eq(a.base, b.base) && eq(a.belly, b.belly) && eq(a.mark, b.mark) && eq(a.horn, b.horn) && eq(a.eye, b.eye);
}
}  // namespace

const std::vector<std::string>& groupNames() { static const Names n{"body", "limbs", "head", "parts", "skin", "fighting"}; return n; }

std::vector<QuickTrait> quickTraits(const std::vector<Beast>& stock) {
  using G = BeastGroup;
  std::vector<QuickTrait> t;
  t.push_back(steps(G::Body, "Height", {"30 cm", "1 m", "2 m", "3 m", "5 m", "9 m", "16 m", "30 m", "50 m"}, {.3f, 1, 2, 3, 5, 9, 16, 30, 50},
                    [](const Beast& b) { return b.size; }, [](Beast& b, float v) { b.size = v; }));
  t.push_back(steps(G::Body, "Bulk", {"thin", "lean", "solid", "heavy", "massive"}, {.045f, .075f, .11f, .165f, .25f},
                    [](const Beast& b) { float r = 0; for (auto& p : b.spine) r = std::max(r, p.r); return r / lengthOf(b); },
                    [](Beast& b, float v) { float r = 0; for (auto& p : b.spine) r = std::max(r, p.r); const float k = v * lengthOf(b) / r; for (auto& p : b.spine) p.r *= k; }));

  t.push_back({G::Limbs, "Arms", {"none", "2", "4", "6"}, [](const Beast& b) { const int n = countOf(b, LimbKind::Arm); return n > 3 ? -1 : n; }, [](Beast& b, int i) { setCount(b, LimbKind::Arm, i); }});
  t.push_back(steps(G::Limbs, "Reach", {"short", "medium", "long", "very long"}, {.25f, .38f, .55f, .8f},
                    [](const Beast& b) { const Limb* l = first(b, LimbKind::Arm); return l ? l->length / lengthOf(b) : 0.f; },
                    [](Beast& b, float v) {
                      const Limb* a = first(b, LimbKind::Arm);
                      if (!a) return;
                      const float k = v * lengthOf(b) / a->length;
                      for (auto& l : b.limbs) if (l.kind == LimbKind::Arm) { l.length *= k; l.out *= k; l.up *= k; l.fwd *= k; }
                    }));
  t.push_back(ends("Hands", LimbKind::Arm, {LimbEnd::Hand, LimbEnd::Claw, LimbEnd::Blade, LimbEnd::Club, LimbEnd::Pincer, LimbEnd::Tendrils}));
  t.push_back(ends("Feet", LimbKind::Leg, {LimbEnd::Paw, LimbEnd::Hoof, LimbEnd::Claw, LimbEnd::Talon, LimbEnd::Pad, LimbEnd::Point}));
  Names wings{"none"};
  wings.insert(wings.end(), wingNames().begin(), wingNames().end());
  t.push_back({G::Limbs, "Wings", wings, [](const Beast& b) { const Limb* l = first(b, LimbKind::Wing); return l ? int(l->style) + 1 : 0; },
               [](Beast& b, int i) { if (!i || !first(b, LimbKind::Wing)) setCount(b, LimbKind::Wing, i ? 1 : 0); for (auto& l : b.limbs) if (l.kind == LimbKind::Wing) l.style = WingStyle(i - 1); }});
  t.push_back({G::Limbs, "Tentacles", {"none", "2", "4", "6"}, [](const Beast& b) { const int n = countOf(b, LimbKind::Tentacle); return n > 3 ? -1 : n; }, [](Beast& b, int i) { setCount(b, LimbKind::Tentacle, i); }});

  t.push_back({G::Head, "Heads", {"one", "two", "three", "five", "in the chest"},
               [](const Beast& b) { if (b.head.seat == Seat::Chest) return 4; const int n = b.head.count; return n <= 3 ? n - 1 : n == 5 ? 3 : -1; },
               [](Beast& b, int i) { b.head.seat = i == 4 ? Seat::Chest : Seat::Neck; b.head.count = i == 4 ? 1 : i == 3 ? 5 : i + 1; }});
  t.push_back(named(G::Head, "Mouth", mouthNames(), &BeastHead::mouth));
  t.push_back(steps(G::Head, "Snout", {"flat", "short", "medium", "long", "very long"}, {.3f, .65f, 1, 1.5f, 2.3f}, [](const Beast& b) { return std::max(b.head.snout, .01f); }, [](Beast& b, float v) { b.head.snout = v; }));
  t.push_back(steps(G::Head, "Teeth", {"none", "small", "sharp", "huge"}, {.02f, .4f, 1, 1.9f}, [](const Beast& b) { return std::max(b.head.teeth, .01f); }, [](Beast& b, float v) { b.head.teeth = v < .1f ? 0 : v; }));
  t.push_back({G::Head, "Eyes", {"none", "1", "2", "4", "6", "8"},
               [](const Beast& b) { static const int n[] = {0, 1, 2, 4, 6, 8}; for (int i = 0; i < 6; i++) if (n[i] == b.head.eyes) return i; return -1; },
               [](Beast& b, int i) { static const int n[] = {0, 1, 2, 4, 6, 8}; b.head.eyes = n[i]; }});
  t.push_back(named(G::Head, "Gaze", gazeNames(), &BeastHead::gaze));
  t.push_back(named(G::Head, "Ears", earNames(), &BeastHead::ears));

  t.push_back(family("Crown", {PartKind::Horns, PartKind::Antlers, PartKind::Crest, PartKind::Antennae, PartKind::NoseHorn}, 1.4f, true));
  t.push_back(family("Back", {PartKind::Spikes, PartKind::Plates, PartKind::Sail, PartKind::Mane, PartKind::Shell}, .09f, false));
  t.push_back(family("Tail tip", {PartKind::TailClub, PartKind::Stinger, PartKind::TailBlade, PartKind::TailFin, PartKind::Fluke, PartKind::Tuft}, .07f, false));

  Names coats;
  std::vector<SkinPaint> paints;
  for (auto& b : stock) { coats.push_back(b.name); paints.push_back(b.paint); }
  if (!paints.empty())
    t.push_back({G::Skin, "Colors", coats, [paints](const Beast& b) { for (size_t i = 0; i < paints.size(); i++) if (sameCoat(paints[i], b.paint)) return int(i); return -1; },
                 [paints](Beast& b, int i) { const auto& p = paints[size_t(i)]; b.paint.base = p.base; b.paint.belly = p.belly; b.paint.mark = p.mark; b.paint.horn = p.horn; b.paint.eye = p.eye; b.paint.glow = p.glow; }});
  t.push_back({G::Skin, "Pattern", patternNames(), [](const Beast& b) { return b.paint.pattern; }, [](Beast& b, int i) { b.paint.pattern = i; }});
  t.push_back({G::Skin, "Surface", surfaceNames(), [](const Beast& b) { return b.paint.surface; }, [](Beast& b, int i) { b.paint.surface = i; }});

  static const Names tempers{"timid", "wild", "fierce"};
  t.push_back({G::Fighting, "Temper", tempers, [](const Beast& b) { const auto i = std::find(tempers.begin(), tempers.end(), b.temper); return i == tempers.end() ? -1 : int(i - tempers.begin()); },
               [](Beast& b, int i) { b.temper = tempers[size_t(i)]; }});
  return t;
}

void stepTrait(const QuickTrait& t, Beast& b, int by) {
  const int n = int(t.options.size()), now = t.now(b);
  t.set(b, now < 0 ? (by < 0 ? n - 1 : 0) : ((now + by) % n + n) % n);
  tidy(b);
}

Beast reroll(const Beast& b, BeastGroup group, uint32_t seed, const std::vector<Beast>& stock) {
  Rng r(seed ^ 0x7e11u);
  Beast c = b;
  const Beast& from = stock.empty() ? b : stock[size_t(r.range(0, int(stock.size()) - 1))];
  // Lengths are in each recipe's own unit, so whatever is borrowed is brought to this body's.
  const float body = lengthOf(b) / lengthOf(from), face = b.head.size / std::max(from.head.size, .01f);
  auto scaled = [&](Limb l) { for (float* v : {&l.length, &l.out, &l.fwd, &l.up, &l.thick, &l.endSize, &l.chord}) *v *= body; return l; };
  switch (group) {
    case BeastGroup::Body:
      // Another creature's spine fits only where it stands on as many legs.
      if (r.chance(.5f) && countOf(from, LimbKind::Leg) == countOf(b, LimbKind::Leg)) { c.spine = from.spine; for (auto& p : c.spine) { p.z *= body; p.y *= body; p.r *= body; } }
      break;
    case BeastGroup::Limbs: c.limbs.clear(); for (auto& l : from.limbs) c.limbs.push_back(scaled(l)); break;
    case BeastGroup::Head: c.head = from.head; c.head.size = b.head.size; if (r.chance(.4f)) c.head.gaze = Gaze(r.range(0, int(Gaze::Count) - 1)); break;
    case BeastGroup::Parts:
      c.parts.clear();
      for (BeastPart p : from.parts) { p.size *= std::clamp(face, .2f, 5.f); c.parts.push_back(p); }
      break;
    case BeastGroup::Skin: c.paint = from.paint; break;
    default: break;
  }
  const Beast m = mutate(c, r.next(), .8f);
  Beast out = b;
  switch (group) {
    case BeastGroup::Body: out.spine = m.spine; out.size = b.size * std::exp(r.range(-.9f, .9f)); break;
    case BeastGroup::Limbs: out.limbs = m.limbs; break;
    case BeastGroup::Head: out.head = m.head; break;
    case BeastGroup::Parts:
      out.parts = m.parts;
      for (auto& t : quickTraits({})) if (t.group == group && r.chance(.45f)) t.set(out, r.range(0, int(t.options.size()) - 1));
      break;
    case BeastGroup::Skin: out.paint = m.paint; break;
    case BeastGroup::Fighting: out.gifts = from.gifts; { static const char* const tempers[] = {"timid", "wild", "fierce"}; out.temper = tempers[r.range(0, 2)]; } break;
    default: break;
  }
  tidy(out);
  return out;
}

}  // namespace neo
