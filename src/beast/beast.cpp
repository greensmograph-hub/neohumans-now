#include "beast/beast.h"
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include "core/random.h"

namespace neo {

using Names = std::vector<std::string>;
const Names& limbNames() { static const Names n{"leg", "arm", "wing", "fin", "tentacle"}; return n; }
const Names& endNames() { static const Names n{"paw", "hoof", "claw", "talon", "pad", "hand", "pincer", "blade", "point", "club", "tendrils"}; return n; }
const Names& gazeNames() { static const Names n{"round", "slit", "luminous", "compound"}; return n; }
const Names& seatNames() { static const Names n{"neck", "chest"}; return n; }
const Names& wingNames() { static const Names n{"bat", "feather", "insect"}; return n; }
const Names& mouthNames() { static const Names n{"jaws", "beak", "mandibles", "maw", "trunk", "none"}; return n; }
const Names& earNames() { static const Names n{"none", "point", "round", "long", "floppy", "fin"}; return n; }
const Names& partNames() { static const Names n{"spikes", "plates", "sail", "mane", "shell", "horns", "antlers", "tusks", "nose_horn", "crest", "tail_club", "stinger", "tail_blade", "tail_fin", "fluke", "tuft", "glands", "antennae"}; return n; }
const Names& patternNames() { static const Names n{"plain", "stripes", "spots", "patches", "bands", "saddle", "speckle"}; return n; }
const Names& surfaceNames() { static const Names n{"hide", "fur", "scales", "feathers", "chitin", "slime", "stone", "metal", "bark"}; return n; }

namespace {

int indexOf(const Names& names, const std::string& s) { for (size_t i = 0; i < names.size(); i++) if (names[i] == s) return int(i); return -1; }

std::vector<float> numbers(const std::string& s) { std::vector<float> v; std::stringstream ss(s); std::string w; while (ss >> w) v.push_back(float(std::atof(w.c_str()))); return v; }

// One `name key=value key=value` line, with every key checked.
struct Line {
  std::string head, where;
  std::vector<std::pair<std::string, std::string>> kv;
  std::vector<std::string>& errors;
  Line(const std::string& text, std::string at, std::vector<std::string>& e) : where(std::move(at)), errors(e) {
    std::stringstream ss(text);
    ss >> head;
    std::string w;
    while (ss >> w) { const size_t eq = w.find('='); if (eq == std::string::npos) errors.push_back(where + ": expected key=value, not '" + w + "'"); else kv.emplace_back(w.substr(0, eq), w.substr(eq + 1)); }
  }
  void num(const char* k, float& v) { for (auto i = kv.begin(); i != kv.end(); ++i) if (i->first == k) { v = float(std::atof(i->second.c_str())); kv.erase(i); return; } }
  void num(const char* k, int& v) { float f = float(v); num(k, f); v = int(std::lround(std::clamp(f, -1000.f, 1000.f))); }
  void flag(const char* k, bool& v) { for (auto i = kv.begin(); i != kv.end(); ++i) if (i->first == k) { v = i->second == "yes" || i->second == "true" || i->second == "1"; kv.erase(i); return; } }
  template <class E> void word(const char* k, const Names& names, E& v) {
    for (auto i = kv.begin(); i != kv.end(); ++i) if (i->first == k) { set(names, i->second, v); kv.erase(i); return; }
  }
  template <class E> void set(const Names& names, const std::string& s, E& v) {
    const int n = indexOf(names, s);
    if (n >= 0) v = E(n); else errors.push_back(where + ": unknown word '" + s + "'");
  }
  void done() { for (auto& p : kv) errors.push_back(where + ": unknown setting '" + p.first + "'"); }
};

// The same visits write and read, so a new setting is added in one place.
template <class L> void visitLimb(L& l, Limb& b) {
  l.flag("pair", b.pair); l.num("at", b.at); l.num("side", b.side);
  if (b.kind != LimbKind::Leg) { l.num("length", b.length); l.num("up", b.up); }
  l.num("out", b.out); l.num("fwd", b.fwd);
  l.num("thick", b.thick); l.num("taper", b.taper);
  if (b.kind == LimbKind::Tentacle) l.num("bend", b.bend);
  if (b.kind == LimbKind::Leg || b.kind == LimbKind::Arm) { l.num("bend", b.bend); l.num("knee", b.knee); l.num("arch", b.arch); l.num("joints", b.joints); l.num("muscle", b.muscle); l.word("end", endNames(), b.end); l.num("end_size", b.endSize); }
  if (b.kind == LimbKind::Wing || b.kind == LimbKind::Fin) l.num("chord", b.chord);
  if (b.kind == LimbKind::Wing) l.word("style", wingNames(), b.style);
}
template <class L> void visitHead(L& l, BeastHead& h) {
  l.word("seat", seatNames(), h.seat); l.num("count", h.count); l.num("spread", h.spread); l.num("size", h.size); l.num("snout", h.snout); l.num("wide", h.wide); l.num("tall", h.tall); l.num("jaw", h.jaw); l.num("pitch", h.pitch);
  l.num("teeth", h.teeth); l.num("eyes", h.eyes); l.num("eye_size", h.eyeSize); l.num("eye_side", h.eyeSide); l.word("gaze", gazeNames(), h.gaze); l.word("ears", earNames(), h.ears); l.num("ear_size", h.earSize);
}
template <class L> void visitPart(L& l, BeastPart& p) {
  l.num("at", p.at); l.num("to", p.to); l.num("size", p.size); l.num("count", p.count); l.num("curl", p.curl); l.flag("glow", p.glow);
}

struct Writer {
  std::string out;
  void num(const char* k, float v) { char t[40]; std::snprintf(t, sizeof t, " %s=%.4g", k, double(v)); out += t; }
  void num(const char* k, int v) { out += std::string(" ") + k + "=" + std::to_string(v); }
  void flag(const char* k, bool v) { out += std::string(" ") + k + "=" + (v ? "yes" : "no"); }
  template <class E> void word(const char* k, const Names& names, E v) { out += std::string(" ") + k + "=" + names[size_t(v)]; }
};

std::string hex(Color c) { char t[8]; std::snprintf(t, sizeof t, "#%02x%02x%02x", c.r, c.g, c.b); return t; }

}  // namespace

std::vector<Beast> readBeasts(const std::vector<DataBlock>& data, std::vector<std::string>& errors, const std::vector<Beast>& known) {
  std::vector<Beast> out;
  for (auto& d : data) {
    if (d.type != "beast") { errors.push_back(d.where + ": unknown block type '" + d.type + "'"); continue; }
    Beast b;
    if (const std::string* like = d.find("like")) {
      bool found = false;
      for (const std::vector<Beast>* list : {&known, static_cast<const std::vector<Beast>*>(&out)}) for (auto& k : *list) if (k.id == *like) { b = k; found = true; }
      if (!found) errors.push_back(d.where + ": there is no beast '" + *like + "' yet");
    }
    b.id = d.id;
    bool limbs = false, parts = false;
    for (auto& [k, v] : d.values) {
      if (k == "like") continue;
      else if (k == "name") b.name = v;
      else if (k == "text") b.text = v;
      else if (k == "temper") b.temper = v;
      else if (k == "grounded") b.grounded = v == "true";
      else if (k == "hp") b.hp = std::clamp(std::atoi(v.c_str()), 0, 20000);
      else if (k == "might") b.might = std::clamp(std::atoi(v.c_str()), 0, 110);
      else if (k == "hide") b.hide = std::clamp(std::atoi(v.c_str()), 0, 30);
      else if (k == "size") b.size = float(std::atof(v.c_str()));
      else if (k == "gifts") b.gifts = d.list("gifts");
      else if (k == "spine") {
        b.spine.clear();
        std::stringstream ss(v);
        std::string one;
        while (std::getline(ss, one, ',')) { const auto n = numbers(one); if (n.size() == 3 || n.size() == 4) b.spine.push_back({n[0], n[1], n[2], n.size() == 4 ? n[3] : 1}); else errors.push_back(d.where + ": each spine point needs: z y thickness [width]"); }
      } else if (k == "limb" || k == "part" || k == "head") {
        Line l(v, d.where, errors);
        if (k == "limb") {
          if (!limbs) { b.limbs.clear(); limbs = true; }
          Limb m; l.set(limbNames(), l.head, m.kind);
          if (m.kind == LimbKind::Wing) { m.side = .8f; m.length = 1; }
          visitLimb(l, m); b.limbs.push_back(m);
        } else if (k == "part") {
          if (!parts) { b.parts.clear(); parts = true; }
          if (l.head == "none") continue;
          BeastPart p; l.set(partNames(), l.head, p.kind); visitPart(l, p); b.parts.push_back(p);
        } else { l.set(mouthNames(), l.head, b.head.mouth); visitHead(l, b.head); }
        l.done();
      }
      else if (k == "base") b.paint.base = d.color(k, b.paint.base);
      else if (k == "belly") b.paint.belly = d.color(k, b.paint.belly);
      else if (k == "mark") b.paint.mark = d.color(k, b.paint.mark);
      else if (k == "horn") b.paint.horn = d.color(k, b.paint.horn);
      else if (k == "eye") b.paint.eye = d.color(k, b.paint.eye);
      else if (k == "glow") b.paint.glow = d.color(k, b.paint.glow);
      else if (k == "pattern" || k == "surface") { const int n = indexOf(k == "pattern" ? patternNames() : surfaceNames(), v); if (n < 0) errors.push_back(d.where + ": unknown " + k + " '" + v + "'"); else (k == "pattern" ? b.paint.pattern : b.paint.surface) = n; }
      else if (k == "pattern_size") b.paint.patternSize = d.num(k);
      else if (k == "pattern_strength") b.paint.patternStrength = d.num(k);
      else if (k == "glowing") b.paint.glowing = d.num(k);
      else if (k == "gloss") b.paint.gloss = d.num(k);
      else errors.push_back(d.where + ": unknown setting '" + k + "'");
    }
    if (b.name.empty()) b.name = b.id;
    if (b.spine.size() < 2) { errors.push_back(d.where + ": a beast needs a spine of at least two points"); continue; }
    tidy(b);
    out.push_back(std::move(b));
  }
  return out;
}

std::string writeBeast(const Beast& source) {
  Beast b = source;
  std::string o = "[beast " + b.id + "]\nname = " + b.name + "\n";
  char t[96];
  if (!b.text.empty()) o += "text = " + b.text + "\n";
  std::snprintf(t, sizeof t, "size = %.4g\n", double(b.size)); o += t;
  if (!b.temper.empty()) o += "temper = " + b.temper + "\n";
  if (b.grounded) o += "grounded = true\n";
  if (b.hp) o += "hp = " + std::to_string(b.hp) + "\n";
  if (b.might) o += "might = " + std::to_string(b.might) + "\n";
  if (b.hide) o += "hide = " + std::to_string(b.hide) + "\n";
  o += "spine = ";
  for (size_t i = 0; i < b.spine.size(); i++) { auto& p = b.spine[i]; std::snprintf(t, sizeof t, "%s%.4g %.4g %.4g %.4g", i ? ", " : "", double(p.z), double(p.y), double(p.r), double(p.w)); o += t; }
  Writer h; visitHead(h, b.head);
  o += "\nhead = " + mouthNames()[size_t(b.head.mouth)] + h.out + "\n";
  for (auto& l : b.limbs) { Writer w; visitLimb(w, l); o += "limb = " + limbNames()[size_t(l.kind)] + w.out + "\n"; }
  for (auto& p : b.parts) { Writer w; visitPart(w, p); o += "part = " + partNames()[size_t(p.kind)] + w.out + "\n"; }
  const SkinPaint& s = b.paint;
  const std::pair<const char*, Color> colors[] = {{"base", s.base}, {"belly", s.belly}, {"mark", s.mark}, {"horn", s.horn}, {"eye", s.eye}, {"glow", s.glow}};
  for (auto& [k, c] : colors) o += std::string(k) + " = " + hex(c) + "\n";
  o += "pattern = " + patternNames()[size_t(s.pattern)] + "\nsurface = " + surfaceNames()[size_t(s.surface)] + "\n";
  std::snprintf(t, sizeof t, "pattern_size = %.4g\npattern_strength = %.4g\n", double(s.patternSize), double(s.patternStrength)); o += t;
  std::snprintf(t, sizeof t, "glowing = %.4g\ngloss = %.4g\n", double(s.glowing), double(s.gloss)); o += t;
  if (!b.gifts.empty()) { o += "gifts = "; for (size_t i = 0; i < b.gifts.size(); i++) o += (i ? ", " : "") + b.gifts[i]; o += "\n"; }
  return o;
}

void tidy(Beast& b) {
  auto fit = [](float& v, float lo, float hi, float fallback) { v = std::isfinite(v) ? std::clamp(v, lo, hi) : fallback; };
  fit(b.size, .03f, 120, 1);
  if (b.spine.size() > 14) b.spine.resize(14);
  while (b.spine.size() < 2) b.spine.push_back({float(b.spine.size()) - .5f, 1, .2f, 1});
  for (auto& p : b.spine) { fit(p.z, -20, 20, 0); fit(p.y, .01f, 20, 1); fit(p.r, .01f, 5, .2f); fit(p.w, .3f, 3, 1); }
  float len = 0;
  for (size_t i = 1; i < b.spine.size(); i++) {
    // Points that sit on top of each other have no direction between them.
    if (length(Vec2{b.spine[i].z - b.spine[i - 1].z, b.spine[i].y - b.spine[i - 1].y}) < .02f) b.spine[i].z = b.spine[i - 1].z + .02f;
    len += length(Vec2{b.spine[i].z - b.spine[i - 1].z, b.spine[i].y - b.spine[i - 1].y});
  }
  if (b.limbs.size() > 8) b.limbs.resize(8);
  for (auto& l : b.limbs) {
    fit(l.at, 0, 1, .5f); fit(l.side, 0, 1, .4f); fit(l.length, .02f, len * 4 + 1, 1); fit(l.out, -5, 10, .1f); fit(l.fwd, -10, 10, 0); fit(l.up, -10, 10, 0);
    fit(l.bend, 0, .6f, .2f); fit(l.knee, -1, 1, 1); fit(l.arch, 0, 1.5f, 0); l.joints = std::clamp(l.joints, 2, 3);
    fit(l.thick, .004f, 3, .1f); fit(l.taper, .05f, 1.5f, .4f); fit(l.muscle, 0, 1, .4f); fit(l.endSize, .005f, 4, .1f); fit(l.chord, .02f, 10, .5f);
  }
  auto& h = b.head;
  h.count = std::clamp(h.count, 1, 5); h.eyes = std::clamp(h.eyes, 0, 8);
  fit(h.spread, 0, 1, .5f); fit(h.size, .01f, 5, .2f); fit(h.snout, 0, 4, 1); fit(h.wide, .4f, 2.5f, 1); fit(h.tall, .4f, 2.5f, 1); fit(h.jaw, .2f, 2.5f, 1); fit(h.pitch, -1.4f, 1.6f, 0);
  fit(h.teeth, 0, 2, .5f); fit(h.eyeSize, .05f, .8f, .2f); fit(h.eyeSide, 0, 1, .7f); fit(h.earSize, .2f, 4, 1);
  if (b.parts.size() > 10) b.parts.resize(10);
  for (auto& p : b.parts) { fit(p.at, 0, 1, .2f); fit(p.to, 0, 1, .8f); if (p.to < p.at) std::swap(p.at, p.to); fit(p.size, .005f, 5, .1f); p.count = std::clamp(p.count, 1, 24); fit(p.curl, -1, 1.5f, .3f); }
  auto& s = b.paint;
  s.pattern = std::clamp(s.pattern, 0, int(patternNames().size()) - 1); s.surface = std::clamp(s.surface, 0, int(surfaceNames().size()) - 1);
  fit(s.patternSize, .2f, 5, 1); fit(s.patternStrength, 0, 1, .8f); fit(s.glowing, 0, 1, 0); fit(s.gloss, 0, 1, .15f);
}

Limb newLimb(LimbKind kind, float L) {
  Limb l;
  l.kind = kind;
  l.thick = L * .035f; l.endSize = L * .05f; l.at = .6f; l.out = L * .03f;
  switch (l.kind) {
    case LimbKind::Arm: l.length = L * .35f; l.at = .78f; l.out = .4f; l.fwd = .8f; l.up = -.5f; l.end = LimbEnd::Claw; l.knee = -1; l.joints = 2; break;
    case LimbKind::Wing: l.length = L * .8f; l.chord = L * .45f; l.at = .7f; l.side = .85f; l.thick = L * .02f; break;
    case LimbKind::Fin: l.length = L * .2f; l.chord = L * .14f; l.out = 1; l.up = -.2f; l.fwd = -.5f; l.thick = L * .012f; break;
    case LimbKind::Tentacle: l.length = L * .7f; l.at = .85f; l.out = .5f; l.up = -.4f; l.fwd = .8f; l.taper = .2f; break;
    default: break;
  }
  if (l.kind == LimbKind::Arm || l.kind == LimbKind::Fin || l.kind == LimbKind::Tentacle) { const float k = l.length / length(Vec3{l.out, l.up, l.fwd}); l.out *= k; l.up *= k; l.fwd *= k; }
  return l;
}

// ---- relatives and strangers ----
Beast mutate(const Beast& from, uint32_t seed, float a) {
  Beast b = from;
  Rng r(seed);
  auto stretch = [&](float& v, float k = .35f) { v *= std::exp(r.range(-k, k) * a); };
  auto shift = [&](float& v, float k) { v += r.range(-k, k) * a; };
  // The whole body changes together first, so that proportions stay believable.
  float longer = 1, fatter = 1, taller = 1;
  stretch(longer, .25f); stretch(fatter, .3f); stretch(taller, .2f);
  const float hip = b.spine[b.spine.size() / 2].y;
  for (auto& p : b.spine) { p.z *= longer; p.y = hip * taller + (p.y - hip) * (1 + r.range(-.25f, .25f) * a); p.r *= fatter * (1 + r.range(-.15f, .15f) * a); stretch(p.w, .12f); }
  for (auto& l : b.limbs) { stretch(l.length); stretch(l.thick, .3f); stretch(l.taper, .2f); stretch(l.endSize, .4f); stretch(l.out, .3f); stretch(l.chord, .3f); shift(l.muscle, .3f); shift(l.bend, .05f); }
  auto& h = b.head;
  stretch(h.size, .25f); stretch(h.snout, .5f); stretch(h.wide, .2f); stretch(h.tall, .2f); stretch(h.jaw, .4f); shift(h.teeth, .5f); stretch(h.eyeSize, .4f); stretch(h.earSize, .4f);
  for (auto& p : b.parts) { stretch(p.size, .5f); shift(p.curl, .4f); }
  auto tint = [&](Color& c) { auto ch = [&](uint8_t v) { return uint8_t(std::clamp(float(v) * (1 + r.range(-.35f, .35f) * a), 8.f, 245.f)); }; const uint8_t x = ch(c.r), y = ch(c.g), z = ch(c.b); c = {x, y, z, 255}; };
  tint(b.paint.base); tint(b.paint.belly); tint(b.paint.mark); tint(b.paint.eye);
  if (r.chance(.5f * a)) b.paint.pattern = r.range(0, int(patternNames().size()) - 1);
  stretch(b.paint.patternSize, .5f);
  tidy(b);
  return b;
}

Beast randomBeast(uint32_t seed, const std::vector<Beast>& stock) {
  Rng r(seed ^ 0x51ab3u);
  auto any = [&]() -> const Beast& { return stock[size_t(r.range(0, int(stock.size()) - 1))]; };
  Beast b = mutate(any(), r.next(), .9f);
  const Beast &face = any(), &coat = any(), &extra = any();
  const float ratio = b.head.size / std::max(face.head.size, .01f);
  if (r.chance(.6f)) { const int n = b.head.count; const float s = b.head.size, pitch = b.head.pitch; b.head = face.head; b.head.size = s; b.head.pitch = pitch; b.head.count = r.chance(.12f) ? r.range(2, 3) : n; }
  if (r.chance(.7f)) b.paint = coat.paint;
  if (r.chance(.6f)) { b.parts.clear(); for (BeastPart p : extra.parts) { p.size *= std::clamp(ratio, .3f, 3.f); b.parts.push_back(p); } }
  if (r.chance(.25f)) for (auto& l : extra.limbs) if (l.kind == LimbKind::Wing) { Limb w = l; w.length *= std::clamp(ratio, .3f, 3.f); w.chord *= std::clamp(ratio, .3f, 3.f); w.thick *= std::clamp(ratio, .3f, 3.f); b.limbs.push_back(w); break; }
  static const char* const first[] = {"Ash", "Bog", "Cinder", "Dusk", "Echo", "Fen", "Gloom", "Hollow", "Iron", "Jade", "Mire", "Night", "Ridge", "Rust", "Salt", "Thorn", "Vault", "Wharf"};
  static const char* const second[] = {"back", "claw", "fang", "gullet", "hide", "horn", "jaw", "maw", "prowler", "runner", "stalker", "strider", "tail", "wing"};
  const int i = r.range(0, 17), j = r.range(0, 13);
  b.name = std::string(first[i]) + second[j];
  b.id = "random_" + std::to_string(seed);
  b.text.clear();
  b.size = std::exp(r.range(std::log(.4f), std::log(30.f)));
  tidy(b);
  return b;
}

// ---- the spine ----
SpineCurve::SpineCurve(const std::vector<SpinePoint>& p) {
  auto at4 = [&](int i) -> const SpinePoint& { return p[size_t(std::clamp(i, 0, int(p.size()) - 1))]; };
  auto cr = [](float a, float b, float c, float d, float t) { return .5f * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t * t * t); };
  std::vector<SpinePoint> fine;
  constexpr int kSteps = 12;
  for (int i = 0; i + 1 < int(p.size()); i++)
    for (int k = 0; k < kSteps + (i + 2 == int(p.size())); k++) {
      const float t = float(k) / kSteps;
      const SpinePoint &a = at4(i - 1), &b = at4(i), &c = at4(i + 1), &d = at4(i + 2);
      fine.push_back({cr(a.z, b.z, c.z, d.z, t), cr(a.y, b.y, c.y, d.y, t), std::max(cr(a.r, b.r, c.r, d.r, t), std::min(b.r, c.r) * .7f), cr(a.w, b.w, c.w, d.w, t)});
    }
  std::vector<float> s{0};
  for (size_t i = 1; i < fine.size(); i++) s.push_back(s.back() + std::hypot(fine[i].z - fine[i - 1].z, fine[i].y - fine[i - 1].y));
  length = std::max(s.back(), 1e-4f);
  constexpr int kEven = 96;
  size_t j = 0;
  for (int i = 0; i <= kEven; i++) {
    const float want = length * float(i) / kEven;
    while (j + 2 < s.size() && s[j + 1] < want) j++;
    const float t = clamp01((want - s[j]) / std::max(s[j + 1] - s[j], 1e-6f));
    const SpinePoint &a = fine[j], &b = fine[j + 1];
    points.push_back({lerp(a.z, b.z, t), lerp(a.y, b.y, t), lerp(a.r, b.r, t), lerp(a.w, b.w, t)});
  }
}
SpinePoint SpineCurve::at(float t) const {
  const float f = clamp01(t) * float(points.size() - 1);
  const size_t i = std::min(size_t(f), points.size() - 2);
  const SpinePoint &a = points[i], &b = points[i + 1];
  const float k = f - float(i);
  return {lerp(a.z, b.z, k), lerp(a.y, b.y, k), lerp(a.r, b.r, k), lerp(a.w, b.w, k)};
}
Vec3 SpineCurve::along(float t) const {
  const Vec3 d = normalize(centre(std::min(t + .02f, 1.f)) - centre(std::max(t - .02f, 0.f)));
  return length > 0 && dot(d, d) > .5f ? d : Vec3{0, 0, 1};
}

}  // namespace neo
