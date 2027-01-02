#include "client/effects.h"
#include <cstring>
#include "voxel/materials.h"

namespace neo {

// Sprite names for "kind =". The shader side is kParticleVS and kParticleFS in gfx/shaders.h.
struct StyleName { const char* name; int family, style; };
static const StyleName kStyles[] = {
    {"cube", 0, 0}, {"shard", 0, 1}, {"flake", 0, 2}, {"spike", 0, 3}, {"slab", 0, 4},
    {"puff", 1, 0}, {"fireball", 1, 1}, {"flame", 1, 2}, {"bubble", 1, 3}, {"icon", 1, 4}, {"drop", 1, 5}, {"wisp", 1, 6},
    {"scorch", 1, 12}, {"ice", 1, 13}, {"pool", 1, 14}, {"oil", 1, 15}, {"goo", 1, 16}, {"cracks", 1, 17}, {"vines", 1, 18}, {"void", 1, 19},
    {"glow", 2, 0}, {"streak", 2, 1}, {"star", 2, 2}, {"dome", 2, 3}, {"hoop", 2, 4}, {"orb", 2, 5}, {"glow_icon", 2, 6}, {"aurora", 2, 7},
    {"ground_light", 2, 12}, {"ground_arcs", 2, 13}, {"rune", 2, 14}, {"swirl", 2, 15}, {"hexagons", 2, 16}, {"ripples", 2, 17}, {"lava", 2, 18}};
static const char* kIcons[] = {"skull", "note", "heart", "plus", "question", "snooze", "eye", "bolt", "clover", "gear", "exclaim", "spiral", "chain", "shield", "up", "down"};
static const char* kMoments[] = {"cast", "hit", "area", "wave", "dash", "slash", "aura"};

static const StyleName* findStyle(const std::string& n) { for (auto& s : kStyles) if (n == s.name) return &s; return nullptr; }
static float softFor(int family, int style) { return float(family) + float(style) * .02f; }
static float number(const std::string& s) { return float(std::atof(s.c_str())); }
static Color strong(Color c) { c.a = 255; return c; }

// ---- loading ----

std::vector<DataBlock> Effects::read(const std::string& dir, std::vector<std::string>& errors) {
  std::vector<DataBlock> all;
  for (const char* f : {"effects.txt", "effects_world.txt", "effects_powers.txt", "effects_arsenal.txt", "effects_water.txt"}) { auto d = loadData(dir + "/" + f, errors); all.insert(all.end(), d.begin(), d.end()); }
  return all;
}

std::vector<Effects::Use> Effects::uses(const DataBlock& b, const char* key, std::vector<std::string>& errors) const {
  std::vector<Use> out;
  for (const std::string& item : b.list(key)) {
    const size_t end = item.find_first_of("*@");
    auto l = layers_.find(trim(item.substr(0, end)));
    if (l == layers_.end()) { errors.push_back(b.where + ": unknown layer '" + item + "'"); continue; }
    Use u{&l->second};
    if (size_t i = item.find('*'); i != std::string::npos) u.count = number(item.substr(i + 1));
    if (size_t i = item.find('@'); i != std::string::npos) u.delay = number(item.substr(i + 1));
    out.push_back(u);
  }
  return out;
}

void Effects::load(const std::vector<DataBlock>& data, std::vector<std::string>& errors) {
  clear();
  palettes_.clear(); layers_.clear(); effects_.clear(); beamStyles_.clear(); boltStyles_.clear(); looks_.clear();
  auto pair = [](const DataBlock& b, const char* k, float& x, float& y) { auto l = b.list(k); if (!l.empty()) { x = number(l[0]); y = l.size() > 1 ? number(l[1]) : x; } };
  auto ink = [&](const DataBlock& b, const char* k, Ink& i) {
    const std::string* v = b.find(k);
    if (!v) return;
    if (*v == "core") i.role = 1; else if (*v == "main") i.role = 2; else if (*v == "tail") i.role = 3; else if (*v == "pale") i.role = 4;
    else if (v->size() == 7 && (*v)[0] == '#') i = {0, b.color(k, {})};
    else errors.push_back(b.where + ": " + k + " should be #rrggbb, core, main, tail or pale");
  };
  // Every key that means something, so that a typing mistake is reported rather than ignored.
  auto known = [&](const DataBlock& b, std::initializer_list<const char*> keys) {
    for (auto& kv : b.values) if (std::none_of(keys.begin(), keys.end(), [&](const char* k) { return kv.first == k; })) errors.push_back(b.where + ": unknown key '" + kv.first + "'");
  };
  auto iconNumber = [&](const DataBlock& b) {
    const std::string n = b.str("icon", "skull");
    for (int i = 0; i < 16; i++) if (n == kIcons[i]) return i;
    errors.push_back(b.where + ": unknown icon '" + n + "'");
    return 0;
  };
  auto like = [&](const DataBlock& b, auto& all, auto& x) {
    if (const std::string* p = b.find("like")) { auto i = all.find(*p); if (i == all.end()) errors.push_back(b.where + ": unknown '" + *p + "' (define it first)"); else x = i->second; }
  };

  for (auto& b : data) {
    if (b.type == "palette") {
      known(b, {"core", "main", "tail"});
      Palette p = tinted(b.color("main", rgb(0xffffff)));
      p.core = b.color("core", p.core); p.tail = b.color("tail", p.tail);
      palettes_[b.id] = p;
    } else if (b.type == "layer") {
      known(b, {"like", "kind", "icon", "count", "life", "size", "speed", "shape", "area", "rise", "offset", "lift", "gravity", "drag", "alpha", "swirl", "pull", "wobble", "delay", "over", "wave", "fade", "grow", "spin",
                "color", "color_end", "tint", "bounce", "fixed_size", "exact"});
      Layer l;
      like(b, layers_, l);
      if (b.find("kind") || !b.find("like")) {
        const StyleName* s = findStyle(b.str("kind", "puff"));
        if (!s) { errors.push_back(b.where + ": unknown kind '" + b.str("kind") + "'"); continue; }
        l.family = s->family; l.style = s->style; l.kind = softFor(s->family, s->style);
        l.ground = s->family > 0 ? s->style >= 12 : s->style >= 3;
        l.fadeIn = s->family == 1 && s->style < 12 ? .12f : 0; l.fadeOut = s->family == 0 ? 1.f : l.ground ? .6f : l.fadeIn;
        l.grow = s->family == 0 ? Grow::Linear : l.ground ? Grow::Pop : s->family == 1 && s->style == 0 ? Grow::Swell : Grow::Linear;
        if (s->family == 0 && s->style >= 3) l.grow = Grow::Pop;
        const float turn = l.ground ? 0.f : s->family == 0 ? 9.f : .05f;
        l.spin0 = -turn; l.spin1 = turn;
      }
      if (b.find("icon")) l.icon = iconNumber(b);
      l.count = b.num("count", l.count);
      pair(b, "life", l.life0, l.life1); pair(b, "size", l.size0, l.size1); pair(b, "speed", l.speed0, l.speed1); pair(b, "spin", l.spin0, l.spin1); pair(b, "fade", l.fadeIn, l.fadeOut);
      if (const std::string* s = b.find("shape")) {
        static const std::pair<const char*, Shape> names[] = {{"sphere", Shape::Sphere}, {"ring", Shape::Ring}, {"cone", Shape::Cone}, {"up", Shape::Up}, {"disc", Shape::Disc}, {"cover", Shape::Cover}, {"column", Shape::Column}, {"shell", Shape::Shell}, {"fall", Shape::Fall}, {"wave", Shape::Wave}};
        auto f = std::find_if(std::begin(names), std::end(names), [&](auto& n) { return *s == n.first; });
        if (f == std::end(names)) errors.push_back(b.where + ": unknown shape '" + *s + "'"); else l.shape = f->second;
      }
      if (const std::string* g = b.find("grow")) l.grow = *g == "pop" ? Grow::Pop : *g == "swell" ? Grow::Swell : Grow::Linear;
      for (auto [k, v] : {std::pair<const char*, float*>{"area", &l.area}, {"rise", &l.rise}, {"offset", &l.offset}, {"lift", &l.lift}, {"gravity", &l.gravity}, {"drag", &l.drag}, {"alpha", &l.alpha}, {"swirl", &l.swirl}, {"pull", &l.pull}, {"wobble", &l.wobble}, {"delay", &l.delay}, {"over", &l.over}, {"wave", &l.wave}}) *v = b.num(k, *v);
      if (b.find("color")) { ink(b, "color", l.a); l.b = l.a; }
      ink(b, "color_end", l.b);
      if (b.flag("tint")) { l.a = {4, {}}; l.b = {2, {}}; }
      l.bounce = b.flag("bounce", l.bounce); l.fixedSize = b.flag("fixed_size", l.fixedSize); l.exact = b.flag("exact", l.exact);
      layers_[b.id] = l;
    } else if (b.type == "effect") {
      known(b, {"like", "layers", "base", "light", "light_color", "shake", "flash", "ring", "ring_color", "arcs", "sky", "palette"});
      Effect e;
      like(b, effects_, e);
      if (b.find("layers")) e.layers = uses(b, "layers", errors);
      if (b.find("base")) e.base = uses(b, "base", errors);
      pair(b, "light", e.lightRadius, e.lightPower);
      ink(b, "light_color", e.light);
      e.shake = b.num("shake", e.shake); e.flash = b.num("flash", e.flash); e.arcs = b.integer("arcs", e.arcs);
      if (auto l = b.list("ring"); !l.empty()) { e.ringRadius = number(l[0]); e.ringLife = l.size() > 1 ? number(l[1]) : .35f; e.ringDelay = l.size() > 2 ? number(l[2]) : 0; }
      ink(b, "ring_color", e.ring);
      e.sky = b.str("sky", e.sky);
      e.palette = b.str("palette", e.palette);
      effects_[b.id] = e;
    } else if (b.type == "beam") {
      known(b, {"like", "kind", "width", "life", "sway", "solid", "layers", "palette", "end"});
      BeamStyle s;
      like(b, beamStyles_, s);
      if (const std::string* k = b.find("kind")) {
        static const char* names[] = {"laser", "jagged", "helix", "hoops", "stream"};
        int at = -1;
        for (int i = 0; i < 5; i++) if (*k == names[i]) at = i;
        if (at < 0) errors.push_back(b.where + ": unknown beam kind '" + *k + "'"); else s.kind = BeamStyle::Kind(at);
      }
      s.width = b.num("width", s.width); s.life = b.num("life", s.life); s.sway = b.num("sway", s.sway); s.solid = b.flag("solid", s.solid);
      if (b.find("layers")) s.layers = uses(b, "layers", errors);
      s.palette = b.str("palette", s.palette); s.end = b.str("end", s.end);
      beamStyles_[b.id] = s;
    } else if (b.type == "bolt") {
      known(b, {"like", "head", "icon", "size", "tail", "rate", "light", "solid", "layers", "palette"});
      BoltStyle s;
      like(b, boltStyles_, s);
      if (const std::string* k = b.find("head")) { if (const StyleName* n = findStyle(*k)) { s.kind = softFor(n->family, n->style); s.style = n->style; } else errors.push_back(b.where + ": unknown head '" + *k + "'"); }
      if (b.find("icon")) s.icon = iconNumber(b);
      s.size = b.num("size", s.size); s.tail = b.num("tail", s.tail); s.rate = b.num("rate", s.rate); s.light = b.num("light", s.light); s.solid = b.flag("solid", s.solid);
      if (b.find("layers")) s.layers = uses(b, "layers", errors);
      s.palette = b.str("palette", s.palette);
      boltStyles_[b.id] = s;
    } else if (b.type == "look") {
      known(b, {"like", "cast", "hit", "area", "wave", "dash", "slash", "aura", "beam", "bolt", "palette"});
      Look l;
      like(b, looks_, l);
      for (size_t i = 0; i < size_t(Moment::Count); i++) l.moments[i] = b.str(kMoments[i], l.moments[i]);
      l.beam = b.str("beam", l.beam); l.bolt = b.str("bolt", l.bolt); l.palette = b.str("palette", l.palette);
      looks_[b.id] = l;
    } else errors.push_back(b.where + ": expected palette, layer, effect, beam, bolt or look");
  }

  // Names that could point forwards are checked once everything is in.
  auto check = [&](const std::string& where, const auto& all, const std::string& n, const char* what) { if (!n.empty() && !all.count(n)) errors.push_back(where + ": unknown " + what + " '" + n + "'"); };
  for (auto& e : effects_) { check("effect " + e.first, palettes_, e.second.palette, "palette"); check("effect " + e.first, beamStyles_, e.second.sky, "beam"); }
  for (auto& s : beamStyles_) { check("beam " + s.first, palettes_, s.second.palette, "palette"); check("beam " + s.first, effects_, s.second.end, "effect"); }
  for (auto& s : boltStyles_) check("bolt " + s.first, palettes_, s.second.palette, "palette");
  for (auto& l : looks_) {
    for (auto& m : l.second.moments) check("look " + l.first, effects_, m, "effect");
    check("look " + l.first, beamStyles_, l.second.beam, "beam"); check("look " + l.first, boltStyles_, l.second.bolt, "bolt"); check("look " + l.first, palettes_, l.second.palette, "palette");
  }

  // What broken walls and fast movers shed. The colour comes from whatever broke.
  chunk_ = {};
  chunk_.kind = 0; chunk_.family = 0; chunk_.gravity = 20; chunk_.bounce = true; chunk_.size0 = 1; chunk_.size1 = .8f;
  glassChip_ = chunk_; glassChip_.kind = softFor(0, 2); glassChip_.style = 2;
  splinter_ = chunk_; splinter_.kind = softFor(0, 1); splinter_.style = 1;
  leafBit_ = glassChip_; leafBit_.gravity = 5; leafBit_.drag = 2; leafBit_.wobble = 1.2f;
  puffTrail_ = {};
  puffTrail_.size0 = 1; puffTrail_.size1 = 2.6f; puffTrail_.lift = 1; puffTrail_.drag = 2; puffTrail_.alpha = .4f; puffTrail_.fadeIn = puffTrail_.fadeOut = .12f; puffTrail_.grow = Grow::Swell;
  glowTrail_ = {};
  glowTrail_.kind = 2; glowTrail_.family = 2; glowTrail_.size0 = 1; glowTrail_.size1 = .2f; glowTrail_.drag = 2; glowTrail_.alpha = .8f; glowTrail_.fadeOut = 0;
}

void Effects::clear() {
  live_.clear(); beams_.clear(); rings_.clear(); lights_.clear(); steady_.clear(); fields_.clear(); tails_.clear(); heads_.clear();
  world_ = nullptr; seen_ = false; shake_ = 0; flash_ = rgb(0, 0); keep_ = 1;
}

std::vector<std::string> Effects::effectNames() const { std::vector<std::string> n; for (auto& e : effects_) n.push_back(e.first); return n; }
std::vector<std::string> Effects::lookNames() const { std::vector<std::string> n; for (auto& e : looks_) n.push_back(e.first); return n; }
static const std::string kNone, kPlainBeam = "laser", kPlainBolt = "energy";
const std::string& Effects::moment(const std::string& look, Moment m) const { const auto i = lookFor(look); return i == looks_.end() ? kNone : i->second.moments[size_t(m)]; }
const std::string& Effects::beamOf(const std::string& look) const { const auto i = lookFor(look); return i == looks_.end() ? kNone : i->second.beam; }
const std::string& Effects::boltOf(const std::string& look) const { const auto i = lookFor(look); return i == looks_.end() ? kNone : i->second.bolt; }
bool Effects::finite() const { return std::all_of(live_.begin(), live_.end(), [](const Live& p) { return std::isfinite(p.pos.x + p.pos.y + p.pos.z + p.vel.x + p.vel.y + p.vel.z + p.size); }); }

// "a, b" is b when there is no a.
std::map<std::string, Effects::Look>::const_iterator Effects::lookFor(const std::string& names) const {
  const size_t comma = names.find(", ");
  if (comma == std::string::npos) return looks_.find(names);
  const auto first = looks_.find(names.substr(0, comma));
  return first != looks_.end() ? first : lookFor(names.substr(comma + 2));
}

// ---- starting things ----

Effects::Palette Effects::tinted(Color c) { c.a = 255; return {mix(c, rgb(0xffffff), .6f), c, mix(c, rgb(0x000000), .5f)}; }

Effects::Palette Effects::paletteFor(const std::string& own, const std::string& outer, Color tint, bool recolor) const {
  if (!recolor) for (auto* n : {&outer, &own}) if (!n->empty()) if (auto p = palettes_.find(*n); p != palettes_.end()) return p->second;
  return tinted(tint);
}

static Color pick(int role, Color own, const Color& core, const Color& main, const Color& tail) {
  return role == 1 ? core : role == 2 ? main : role == 3 ? tail : role == 4 ? mix(main, rgb(0xffffff), .35f) : own;
}

float Effects::detail(Vec3 pos, float size) const {
  if (!seen_) return share_;
  const Vec3 d = pos - view_.focus;
  const float margin = size * 2 + 6;
  if (std::fabs(dot(d, view_.right)) > view_.halfW + margin || std::fabs(dot(d, view_.up)) > view_.halfH + margin) return .12f * share_;
  return view_.pixelsPerMetre < 4.5f ? .55f * share_ : share_;
}

Vec3 Effects::settle(Vec3 p) const {
  if (world_) p.y = std::max(world_->floorHeight(p.x, p.y, p.z, 1.2f), kWaterLevel);
  return p;
}

void Effects::spawn(const Use& u, Vec3 pos, float size, Vec3 dir, const Palette& c, float countScale, float fixedLife, int field, const Vec3* lineEnd) {
  const Layer& l = *u.layer;
  // Bigger blasts get more particles, but sub-linearly, and the budget thins everything out near the cap.
  const float room = std::min((1 - float(live_.size()) / float(cap())) * 2, 1.f);
  const float want = l.count * u.count * countScale;
  int n = l.exact && countScale == 1 ? int(want) : int(want * (l.exact ? 1.f : std::clamp(std::sqrt(size), .4f, 4.f)) * room + rng_.unit());
  const int total = n;
  const Color a = strong(pick(l.a.role, l.a.c, c.core, c.main, c.tail)), b = strong(pick(l.b.role, l.b.c, c.core, c.main, c.tail));
  const Vec3 flat{dir.x, 0, dir.z};
  const bool wedge = length(flat) > .3f;
  const float pace = std::clamp(std::sqrt(size) * .7f, .5f, 3.f);
  pos.y += l.offset * size;
  // A mark as wide as the effect, under a wedge: put it where the wedge goes rather than under the user's feet.
  if (l.ground && l.exact && wedge) { pos += normalize(flat) * (size * .55f); size *= .6f; }
  for (int i = 0; n > 0 && live_.size() < cap(); n--, i++) {
    Live p{};
    p.layer = &l;
    Vec3 r = rng_.inSphere(), v, off = r * (l.area * size);
    switch (l.shape) {
      case Shape::Sphere: v = normalize(r); v.y = std::fabs(v.y) * .8f + .1f; break;
      case Shape::Ring: v = normalize(Vec3{r.x, 0, r.z}) + Vec3{0, .12f, 0}; break;
      case Shape::Cone: v = normalize(dir + r * .55f); break;
      case Shape::Up: v = normalize(Vec3{r.x * .5f, 1, r.z * .5f}); break;
      case Shape::Disc: case Shape::Cover: {
        // Disc: anywhere in the circle. Cover: an even spiral, so few pieces fill it without gaps.
        const float q = (l.shape == Shape::Cover ? std::sqrt((float(i) + .5f) / float(total)) : std::sqrt(rng_.unit())) * l.area * size, an = l.shape == Shape::Cover ? float(i) * 2.39996f + p.seed : rng_.range(0.f, kTau);
        off = yawDir(an) * q + Vec3{0, rng_.unit() * l.rise * size, 0};
        v = {r.x * .25f, 1, r.z * .25f};
        break;
      }
      case Shape::Column: {
        const float h = rng_.unit();
        off = yawDir(rng_.range(0.f, kTau)) * (l.area * size * (l.swirl != 0 && l.rise > 1 ? .35f + .9f * h : 1.f)) + Vec3{0, h * l.rise * size, 0};
        v = {0, 1, 0};
        break;
      }
      case Shape::Shell: off = normalize(r) * (l.area * size); v = normalize(r) * -1.f; break;
      case Shape::Fall: {
        const float q = std::sqrt(rng_.unit()) * l.area * size;
        off = yawDir(rng_.range(0.f, kTau)) * q + Vec3{0, l.rise * rng_.range(.5f, 1.f), 0};
        v = normalize(Vec3{.28f, -1, .12f});
        break;
      }
      case Shape::Wave: {
        // Outwards from the user: a wedge when the effect has a direction, all round when it has not.
        const float an = wedge ? dirYaw(flat) + rng_.range(-.85f, .85f) : rng_.range(0.f, kTau);
        v = yawDir(an);
        off = v * (std::sqrt(rng_.range(.02f, 1.f)) * l.area * size) + Vec3{0, rng_.unit() * l.rise * size, 0};
        v.y = .15f + .2f * rng_.unit();
        break;
      }
    }
    const Vec3 from = lineEnd ? lerp(pos, *lineEnd, rng_.unit()) : pos;
    p.home = from;
    p.pos = from + off;
    p.vel = v * (rng_.range(l.speed0, l.speed1) * pace);
    p.life = fixedLife > 0 ? fixedLife : rng_.range(l.life0, l.life1);
    p.age = -(l.delay + u.delay + (l.over > 0 ? l.over * rng_.unit() : 0) + l.wave * length(off));
    p.size = l.exact ? size : l.fixedSize ? rng_.range(.75f, 1.3f) : std::min(size, 9.f) * .42f * rng_.range(.7f, 1.25f);
    p.seed = rng_.unit();
    const bool icon = l.family > 0 && l.style == (l.family == 1 ? 4 : 6);
    p.spin = icon ? float(l.icon) + .5f : rng_.range(0.f, 10.f);
    p.spinRate = icon ? 0 : rng_.range(l.spin0, l.spin1);
    p.a = a; p.b = b;
    // Palette colours are meant for light; solid pieces get the sun on top, so start them darker.
    if (l.family == 0) { const float k = rng_.range(.78f, 1.12f) * (l.a.role ? .72f : 1.f); for (Color* q : {&p.a, &p.b}) *q = {uint8_t(std::min(q->r * k, 255.f)), uint8_t(std::min(q->g * k, 255.f)), uint8_t(std::min(q->b * k, 255.f)), 255}; }
    p.field = field;
    if (l.ground) {
      p.pos = settle(p.pos);
      if (l.family > 0) p.pos.y += .03f;
      // Lift wide patches clear of uneven ground. Moving towards the camera does not move them on screen.
      if (world_ && l.family > 0 && p.size * l.size1 > .8f) {
        float top = p.pos.y;
        for (int k = 0; k < 8; k++) { const Vec3 q = p.pos + yawDir(float(k) * kPi / 4) * (p.size * l.size1 * .7f); top = std::max(top, std::min(world_->groundHeight(q.x, q.z), p.pos.y + 2.5f)); }
        p.home = {0, (top - p.pos.y) * 1.3f, 0};
      } else if (l.family > 0) p.home = {};
    }
    live_.push_back(p);
  }
}

void Effects::run(const Effect& f, Vec3 pos, float size, Vec3 dir, const Palette& c) {
  const float k = detail(pos, size);
  for (auto& u : f.base) spawn(u, pos, size, dir, c, 1);
  for (auto& u : f.layers) spawn(u, pos, size, dir, c, u.layer->exact ? 1 : k);
  const Color light = pick(f.light.role, f.light.c, c.core, c.main, c.tail);
  const float lit = std::clamp(size, .6f, 12.f);
  if (f.lightRadius > 0) lights_.push_back({pos + Vec3{0, .6f, 0}, f.lightRadius * lit + 2, 0, .12f + .06f * std::min(size, 12.f), toVec3(light) * f.lightPower});
  if (f.ringRadius > 0) rings_.push_back({pos + Vec3{0, .15f, 0}, length(Vec3{dir.x, 0, dir.z}) > .3f ? dir : Vec3{}, f.ringRadius * size, -f.ringDelay, f.ringLife, strong(pick(f.ring.role, f.ring.c, c.core, c.main, c.tail))});
  for (int i = 0; i < f.arcs; i++) {
    const bool wedge = length(Vec3{dir.x, 0, dir.z}) > .3f;
    const float a = wedge ? dirYaw(dir) + (float(i) + .5f - float(f.arcs) * .5f) * 1.7f / float(f.arcs) : (float(i) + rng_.unit()) * kTau / float(f.arcs);
    Vec3 to = pos + yawDir(a) * (size * rng_.range(.75f, 1.15f));
    to = settle(to) + Vec3{0, rng_.range(.1f, .9f), 0};
    if (auto s = beamStyles_.find("arc"); s != beamStyles_.end()) beams_.push_back({&s->second, pos + Vec3{0, .5f, 0}, to, .16f, -.03f * float(i % 3), s->second.life * rng_.range(.7f, 1.2f), c, rng_.next()});
  }
  if (!f.sky.empty()) if (auto s = beamStyles_.find(f.sky); s != beamStyles_.end()) {
    const Vec3 top = pos + Vec3{s->second.kind == BeamStyle::Jagged ? rng_.range(-4.f, 4.f) : 0, 34, 0};
    beams_.push_back({&s->second, top, pos, s->second.kind == BeamStyle::Jagged ? .5f : std::max(size * .5f, .2f), 0, s->second.life, c, rng_.next()});
  }
  if (k > .2f) {
    shake_ = std::max(shake_, f.shake * std::min(size * .22f, 1.6f));
    if (f.flash > 0) { const Color q = withAlpha(mix(light, rgb(0xffffff), .5f), f.flash * .6f * std::min(size * .2f, 1.f)); if (q.a > flash_.a) flash_ = q; }
  }
}

void Effects::play(const std::string& name, Vec3 pos, float size, Vec3 dir, Color tint, bool recolor) {
  auto e = effects_.find(name);
  if (e != effects_.end()) run(e->second, pos, size, normalize(dir), paletteFor(e->second.palette, "", tint, recolor));
}

void Effects::power(const std::string& look, Moment m, Vec3 pos, float size, Vec3 dir, Color tint, bool recolor) {
  auto l = lookFor(look);
  if (l == looks_.end()) l = looks_.find("energy");
  if (l == looks_.end()) return;
  auto e = effects_.find(l->second.moments[size_t(m)]);
  if (e != effects_.end()) run(e->second, pos, size, normalize(dir), paletteFor(e->second.palette, l->second.palette, tint, recolor));
}

void Effects::beam(const std::string& style, Vec3 a, Vec3 b, float width, Color tint, float life, bool recolor) {
  auto s = beamStyles_.find(style);
  if (s == beamStyles_.end()) s = beamStyles_.find(kPlainBeam);
  if (s == beamStyles_.end()) return;
  const BeamStyle& q = s->second;
  const Palette c = paletteFor(q.palette, "", tint, recolor);
  if (q.kind == BeamStyle::Jagged) width = std::min(width, .22f);   // lightning stays thin however strong it is
  const float len = length(b - a), lasts = life > 0 ? life : q.life;
  beams_.push_back({&q, a, b, width * q.width, 0, lasts, c, rng_.next()});
  for (float t = 0; t < len; t += 7) lights_.push_back({a + normalize(b - a) * t, 7, 0, lasts * 1.3f, toVec3(c.main) * 1.5f});
  const float k = std::max(detail(a, len), detail(b, 2));
  for (auto& u : q.layers) spawn(u, a, std::max(width, .5f), normalize(b - a), c, k * std::min(len / 10, 5.f), 0, 0, &b);
  if (auto e = effects_.find(q.end); e != effects_.end()) run(e->second, b, std::max(width * 1.6f, 1.2f), normalize(a - b), paletteFor(e->second.palette, q.palette, tint, recolor));
}

void Effects::powerBeam(const std::string& look, Vec3 a, Vec3 b, float width, Color tint, float life, bool recolor) {
  const auto l = lookFor(look);
  const bool found = l != looks_.end();
  // A look with a palette of its own overrides the beam's.
  if (found && !recolor && !l->second.palette.empty()) if (auto p = palettes_.find(l->second.palette); p != palettes_.end()) { tint = p->second.main; recolor = true; }
  beam(found && !l->second.beam.empty() ? l->second.beam : kPlainBeam, a, b, width, tint, life, recolor);
  power(look, Moment::Hit, b, std::max(width * 1.6f, 1.2f), normalize(a - b), tint, recolor);
}

void Effects::powerBolt(const std::string& look, Vec3 pos, Vec3 vel, float radius, Color tint, float dt, bool recolor) {
  const auto l = lookFor(look);
  auto s = boltStyles_.find(l == looks_.end() || l->second.bolt.empty() ? kPlainBolt : l->second.bolt);
  if (s == boltStyles_.end()) return;
  const BoltStyle& q = s->second;
  const Palette c = paletteFor(q.palette, l == looks_.end() ? kNone : l->second.palette, tint, recolor);
  const Vec3 dir = normalize(vel);
  const float big = std::clamp(.75f + radius * .22f, .8f, 2.2f), s2 = q.size * big;
  heads_.push_back({pos, s2, withAlpha(q.solid ? c.main : mix(c.main, c.core, .5f), 1), q.icon ? float(q.icon) + .5f : -1, q.kind});
  if (q.kind < .5f) heads_.back().spin = time_ * 14;
  if (q.tail > 0) {
    const Vec3 tail = pos - dir * (q.tail * big), side = normalize(cross(dir, view_.back)) * (s2 * .55f);
    const Color none = withAlpha(c.main, 0), halo = withAlpha(c.main, .75f), core = withAlpha(c.core, .9f);
    tails_.insert(tails_.end(), {{tail, none}, {pos - side, halo}, {pos + side, halo}, {lerp(tail, pos, .4f), none}, {pos - side * .45f, core}, {pos + side * .45f, core}});
  }
  if (q.light > 0) steady_.push_back({pos, 4 * big + 1, toVec3(c.main) * q.light});
  if (dt > 0) { const Vec3 back = pos - vel * dt; for (auto& u : q.layers) spawn(u, pos, big, dir * -1.f, c, q.rate * dt * detail(pos, 2) / std::max(u.layer->count, 1.f) * u.count, 0, 0, &back); }
}

void Effects::keepUp(const Effect& e, Vec3 pos, float size, float dt, const Palette& c, float countScale) {
  if (dt > 0) { const float k = detail(pos, size) * dt * countScale; for (auto& u : e.layers) spawn(u, pos, size, {0, 1, 0}, c, k); }
  if (e.lightRadius > 0) steady_.push_back({pos + Vec3{0, .8f, 0}, e.lightRadius * std::max(size, 1.f) + 1.5f, toVec3(pick(e.light.role, e.light.c, c.core, c.main, c.tail)) * (e.lightPower * (.85f + .15f * std::sin(time_ * 23 + pos.x * 3) * std::sin(time_ * 11 + pos.z)))});
}

// In a lasting effect, count means particles per second.
void Effects::sustain(const std::string& name, Vec3 pos, float size, float dt, Color tint, bool recolor) {
  auto e = effects_.find(name);
  if (e != effects_.end()) keepUp(e->second, pos, size, dt, paletteFor(e->second.palette, "", tint, recolor), 1);
}

int Effects::field(const std::string& name, Vec3 pos, float radius, float seconds, Color tint, bool recolor) {
  auto e = effects_.find(name);
  if (e == effects_.end()) return 0;
  const Palette c = paletteFor(e->second.palette, "", tint, recolor);
  const int id = nextField_++;
  for (auto& u : e->second.base) spawn(u, pos, radius, {0, 1, 0}, c, 1, seconds + .6f, id);
  fields_.push_back({id, &e->second, pos, radius, seconds, seconds, c});
  return id;
}

void Effects::stopField(int id) {
  for (auto& f : fields_) if (f.id == id) f.left = 0;
  for (auto& p : live_) if (p.field == id && p.life - p.age > .7f) { p.life = 1; p.age = .4f; }
}

void Effects::ring(Vec3 c, float r, Color col, float life, Vec3 dir) { rings_.push_back({c, dir, r, 0, life, col}); }

void Effects::debris(const std::vector<RemovedVoxel>& voxels, Vec3 origin, Vec3 push) {
  const size_t step = live_.size() > cap() / 2 ? 3 : 1;
  const float seen = detail(origin, 8);
  const auto dust = layers_.find("step_dust"), sparkle = layers_.find("glass_glint");
  const Vec3 shove = push * (1 / std::max(1.f, length(push) / 22));
  for (size_t i = 0; i < voxels.size() && live_.size() < cap(); i += step) {
    const RemovedVoxel& v = voxels[i];
    const Material& m = material(v.mat);
    if (seen < .2f ? i % 6 != 0 : float(i % 10) >= share_ * 10) continue;
    const bool glass = m.pattern == Pattern::Glass, wood = m.pattern == Pattern::Planks, leaf = m.pattern == Pattern::Foliage;
    // One broken voxel makes a few small pieces of the stuff it was made of.
    const int bits = glass ? 3 : wood ? 2 : 1;
    for (int k = 0; k < bits && live_.size() < cap(); k++) {
      Live p{};
      p.layer = glass ? &glassChip_ : wood ? &splinter_ : leaf ? &leafBit_ : &chunk_;
      p.pos = v.pos + rng_.inSphere() * .1f;
      const Vec3 out = normalize(v.pos - origin + Vec3{0, .4f, 0} + rng_.inSphere() * .5f);
      p.vel = out * rng_.range(2.f, glass ? 12.f : 9.f) + shove * rng_.range(.15f, .7f) + Vec3{0, rng_.range(1.f, 6.f), 0};
      p.life = rng_.range(1.1f, leaf ? 3.4f : 2.8f);
      p.size = kVoxel * (glass ? rng_.range(.25f, .6f) : wood ? rng_.range(.3f, .75f) : rng_.range(.45f, 1.05f));
      p.seed = rng_.unit();
      p.spin = rng_.range(0.f, 6.f); p.spinRate = rng_.range(-14.f, 14.f);
      p.a = glass ? mix(m.color, rgb(0xe8f8ff), rng_.range(.3f, .9f)) : mix(m.color, rgb(0x000000), rng_.range(0.f, .3f)); p.b = p.a;
      live_.push_back(p);
    }
    const Palette c{m.color, m.color, m.color};
    if (i % 5 == 0 && !glass && dust != layers_.end()) { Use u{&dust->second}; const float was = u.count; u.count = was; spawn(u, v.pos, .8f, {0, 1, 0}, {mix(m.color, rgb(0xb0a898), .5f), mix(m.color, rgb(0xb0a898), .5f), m.color}); }
    if (glass && i % 3 == 0 && sparkle != layers_.end()) spawn({&sparkle->second}, v.pos, .8f, {0, 1, 0}, c);
    if ((m.pattern == Pattern::Metal || m.pattern == Pattern::Plates) && i % 2 == 0) if (auto s = layers_.find("weld_sparks"); s != layers_.end()) spawn({&s->second}, v.pos, .8f, {0, 1, 0}, c);
  }
}

void Effects::trail(Vec3 pos, float size, Color c, bool smoke) {
  if (live_.size() > cap() * 3 / 4) return;
  Live p{};
  p.layer = smoke ? &puffTrail_ : &glowTrail_;
  p.pos = p.home = pos;
  p.life = smoke ? .7f : .22f;
  p.size = size;
  p.seed = rng_.unit();
  p.spin = rng_.range(0.f, 9.f);
  p.a = c; p.b = c;
  live_.push_back(p);
}

// ---- running ----

void Effects::update(float dt, const World& world) {
  world_ = &world;
  time_ += dt;
  for (size_t i = 0; i < fields_.size();) {
    Field& f = fields_[i];
    if ((f.left -= dt) <= 0) { f = fields_.back(); fields_.pop_back(); continue; }
    // Counts are written for a 4 m circle; the effect's own size scaling is undone so that only area matters.
    const float k = f.radius * f.radius / 16 / std::clamp(std::sqrt(f.radius), .4f, 4.f) * std::min(1.f, f.left * 1.5f);
    keepUp(*f.effect, f.pos, f.radius, dt, f.c, std::min(k, 6.f));
    i++;
  }
  for (size_t i = 0; i < live_.size();) {
    Live& p = live_[i];
    const Layer& l = *p.layer;
    if ((p.age += dt) >= p.life) { p = live_.back(); live_.pop_back(); continue; }
    i++;
    if (p.age < 0 || p.resting) continue;
    p.vel.y += (l.lift * 2 - l.gravity) * dt;
    if (l.drag > 0) p.vel = p.vel * std::max(0.f, 1 - l.drag * dt);
    if (l.ground) { p.spin += p.spinRate * dt; continue; }
    if (l.pull != 0) { const Vec3 d = p.home - p.pos; p.vel += normalize(d) * (l.pull * dt); }
    p.pos += p.vel * dt;
    if (l.swirl != 0) {   // round the axis it started from
      const float x = p.pos.x - p.home.x, z = p.pos.z - p.home.z, a = l.swirl * dt, k = 1 / std::sqrt(1 + a * a);
      p.pos.x = p.home.x + (x - z * a) * k; p.pos.z = p.home.z + (z + x * a) * k;
    }
    if (l.wobble != 0) p.pos += Vec3{std::sin(p.age * 7 + p.seed * 40), 0, std::cos(p.age * 6 + p.seed * 70)} * (l.wobble * dt);
    p.spin += p.spinRate * dt;
    if (l.bounce && p.vel.y < 0) {
      const float g = world.groundHeight(p.pos.x, p.pos.z) + p.size * l.size0 * (l.style == 2 ? .15f : .4f);
      if (p.pos.y < g) {
        p.pos.y = g; p.vel = {p.vel.x * .45f, -p.vel.y * .32f, p.vel.z * .45f}; p.spinRate *= .4f;
        if (p.vel.y < .8f) p.resting = true;
      }
    }
  }
  auto age = [dt](auto& v) { for (size_t i = 0; i < v.size();) { if ((v[i].age += dt) >= v[i].life) { v[i] = v.back(); v.pop_back(); } else i++; } };
  age(beams_); age(rings_); age(lights_);
}

static void ribbon(std::vector<Vertex3>& out, Vec3 a, Vec3 b, Vec3 view, float w0, float w1, Color c0, Color c1) {
  const Vec3 s = normalize(cross(b - a, view)) * .5f, s0 = s * w0, s1 = s * w1;
  out.insert(out.end(), {{a - s0, c0}, {a + s0, c0}, {b + s1, c1}, {a - s0, c0}, {b + s1, c1}, {b - s1, c1}});
}

void Effects::drawBeam(const Beam& b, const Camera& cam, std::vector<Vertex3>& glow, std::vector<Vertex3>& solid) const {
  if (b.age < 0) return;
  const BeamStyle& s = *b.style;
  std::vector<Vertex3>& v = s.solid ? solid : glow;
  const float k = 1 - b.age / b.life, len = length(b.b - b.a), px = 1 / std::max(cam.pixelsPerMetre, 1.f);
  const Vec3 dir = normalize(b.b - b.a), side = normalize(cross(dir, std::fabs(dir.y) < .9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0})), over = cross(side, dir);
  const Color core = s.solid ? b.c.core : mix(b.c.core, rgb(0xffffff), .5f);
  auto line = [&](Vec3 p, Vec3 q, float w, Color c) { ribbon(v, p, q, cam.back, std::max(w, px), std::max(w, px), c, c); };
  if (s.kind == BeamStyle::Jagged) {
    if (std::fmod(b.age * 40, 3.f) > 2.2f) return;  // flicker
    Rng g(b.seed + uint32_t(b.age * 24));
    const int n = std::clamp(int(len / 1.3f), 3, 40);
    const float sway = std::min(len * .07f, 1.1f) * s.sway;
    Vec3 prev = b.a;
    for (int i = 1; i <= n; i++) {
      Vec3 p = lerp(b.a, b.b, float(i) / float(n));
      if (i < n) p += g.inSphere() * sway;
      line(prev, p, b.width * 4, withAlpha(b.c.main, .3f * k));
      line(prev, p, b.width, withAlpha(core, k));
      if (g.chance(.25f)) {   // side branches, forking once more
        Vec3 q = p + (g.inSphere() + dir * .7f) * (1.6f + sway);
        line(p, q, b.width * .7f, withAlpha(b.c.main, .85f * k));
        if (g.chance(.5f)) line(q, q + (g.inSphere() + dir * .5f) * 1.2f, b.width * .5f, withAlpha(b.c.main, .6f * k));
      }
      prev = p;
    }
  } else if (s.kind == BeamStyle::Helix) {
    const int n = std::clamp(int(len * 2), 8, 90);
    line(b.a, b.b, b.width * .5f, withAlpha(core, .9f * k));
    line(b.a, b.b, b.width * 1.8f, withAlpha(b.c.main, .25f * k));
    for (int strand = 0; strand < 2; strand++) {
      Vec3 prev;
      for (int i = 0; i <= n; i++) {
        const float t = float(i) / float(n), a = t * len * 1.5f - b.age * 26 + float(strand) * kPi, r = b.width * s.sway * std::min(1.f, t * 8 + .1f) * (1.4f - .4f * k);
        const Vec3 p = lerp(b.a, b.b, t) + side * (std::cos(a) * r) + over * (std::sin(a) * r);
        if (i) line(prev, p, b.width * .3f, withAlpha(strand ? b.c.core : b.c.main, k));
        prev = p;
      }
    }
  } else if (s.kind == BeamStyle::Hoops) {   // rings racing along the line: sound, mind, gravity
    const int n = std::clamp(int(len / 1.4f), 3, 26);
    for (int i = 0; i < n; i++) {
      const float t = std::fmod(float(i) / float(n) + b.age * 1.6f, 1.f), r = b.width * s.sway * (.5f + 1.1f * t), al = k * std::min(1.f, (1 - t) * 4) * .9f;
      const Vec3 c = lerp(b.a, b.b, t);
      Vec3 prev = c + side * r;
      for (int j = 1; j <= 12; j++) { const float a = float(j) * kTau / 12; const Vec3 p = c + side * (std::cos(a) * r) + over * (std::sin(a) * r); line(prev, p, .12f, withAlpha(b.c.main, al)); prev = p; }
    }
    line(b.a, b.b, b.width * .7f, withAlpha(b.c.main, .22f * k));
  } else if (s.kind == BeamStyle::Stream) {  // a jet that bends, frays and hurries along
    const int n = std::clamp(int(len * 1.2f), 6, 60);
    Vec3 prev = b.a;
    float w0 = b.width * .5f;
    for (int i = 1; i <= n; i++) {
      const float t = float(i) / float(n), q = t * len * 1.3f - b.age * 34;
      const Vec3 p = lerp(b.a, b.b, t) + (side * std::sin(q) + over * std::cos(q * .8f)) * (b.width * .22f * s.sway * std::min(1.f, t * 3));
      const float w1 = b.width * (.55f + .75f * t) * (.85f + .25f * std::sin(q * 2.3f)) * (.35f + .65f * k);
      ribbon(v, prev, p, cam.back, w0 * 1.5f, w1 * 1.5f, withAlpha(b.c.main, .55f * k), withAlpha(b.c.main, .55f * k));
      ribbon(v, prev, p, cam.back, w0 * .8f, w1 * .8f, withAlpha(b.c.core, .9f * k), withAlpha(b.c.core, .9f * k));
      if (i % 3 == 0) line(prev, p + side * (w1 * .5f * std::sin(q * 5)), .1f, withAlpha(rgb(0xffffff), .8f * k));
      prev = p; w0 = w1;
    }
  } else {
    const float w = b.width * (.6f + .4f * std::sin(b.age * 90)) * (.3f + .7f * k);
    line(b.a, b.b, w * 2.6f, withAlpha(b.c.main, .28f * k));
    line(b.a, b.b, w * 1.3f, withAlpha(b.c.main, .7f * k));
    line(b.a, b.b, w * .5f, withAlpha(core, k));
  }
}

void Effects::draw(Renderer& r, const Camera& cam, const World& world) {
  view_ = cam; seen_ = true;
  for (auto& o : out_) o.clear();
  const float ppm = std::max(cam.pixelsPerMetre, 1.f), screen = std::max(4 * cam.halfW * cam.halfH, 1.f), least = .55f / ppm;
  float covered = 0;
  for (auto& p : live_) {
    if (p.age < 0) continue;
    const Layer& l = *p.layer;
    const float t = p.age / p.life;
    const Vec3 d = p.pos - cam.focus;
    const float reach = p.size * std::max(l.size0, l.size1);
    if (std::fabs(dot(d, cam.right)) > cam.halfW + reach || std::fabs(dot(d, cam.up)) > cam.halfH + reach) continue;
    Color c = mix(p.a, p.b, t);
    // fadeIn is when it is fully there; from fadeOut on it goes.
    float a = l.alpha;
    if (t < l.fadeIn) a *= t / l.fadeIn; else if (t > l.fadeOut) a *= 1 - (t - l.fadeOut) / (1 - l.fadeOut);
    if (l.exact && l.family == 2 && p.size > 12) a *= std::max(5 / p.size, .12f);   // light as wide as a street would hide everything
    float grow = t;
    if (l.grow == Grow::Swell) grow = 1 - (1 - t) * (1 - t);                     // swells fast, then drifts
    else if (l.grow == Grow::Pop) { const float q = clamp01(p.age / std::min(.14f, p.life * .3f)); grow = 1 - (1 - q) * (1 - q); }
    float s = lerp(l.size0, l.size1, grow) * p.size;
    if (l.family == 0) { if (t > .8f) s *= (1 - t) * 5; a = 1; }
    else s = std::max(s, least);
    c.a = uint8_t(clamp01(a) * 255);
    const bool big = l.family > 0 && !l.ground && (l.family == 1 ? l.style < 2 || l.style == 6 : l.style == 0) && s * ppm > 3;
    if (big) { covered += 4 * s * s; if (p.seed > keep_) continue; }
    float spin = p.spin;
    Vec3 at = p.pos;
    if (l.family > 0 && (l.family == 2 ? l.style == 1 : l.style == 5)) {
      // Streaks and flames point the way they travel, which for swirling ones is mostly round and round.
      const Vec3 v = p.vel + Vec3{p.home.z - p.pos.z, 0, p.pos.x - p.home.x} * l.swirl;
      spin = std::atan2(dot(v, cam.up), dot(v, cam.right));
    }
    if (l.ground && l.family > 0) at += cam.back * p.home.y;
    out_[l.ground ? 0 : l.family == 1 && (l.style == 0 || l.style == 6) ? 1 : 2].push_back({at, s, c, spin, l.kind});
  }
  // Too much smoke over too many pixels is what hurts a weak graphics chip: thin it, gradually.
  coverage_ = covered / screen;
  keep_ = lerp(keep_, coverage_ > smoke_ ? smoke_ / coverage_ : 1.f, .25f);
  for (auto& h : heads_) if (h.spin < 0) h.spin = time_ * 3;
  out_[2].insert(out_[2].end(), heads_.begin(), heads_.end());
  heads_.clear();
  for (auto& o : out_) r.particles(o);

  std::vector<Vertex3>&v = tails_;
  std::vector<Vertex3> solid;
  for (auto& b : beams_) drawBeam(b, cam, v, solid);
  if (!solid.empty()) r.overlay(solid.data(), int(solid.size()));
  for (auto& g : rings_) {
    if (g.age < 0) continue;
    const float t = g.age / g.life, rad = g.radius * (1 - (1 - t) * (1 - t) * (1 - t)), w = std::max(.25f, std::min(g.radius * .16f, 2.4f) * (1 - t));   // a giant's ring is long, not a white sheet
    const bool wedge = length(g.dir) > .1f;
    const float mid = wedge ? dirYaw(g.dir) : 0, half = wedge ? .95f : kPi;
    const int n = std::clamp(int(g.radius * 4), 16, 64);
    const Color c = withAlpha(g.col, .8f * (1 - t)), z = withAlpha(g.col, 0);
    auto at = [&](float a, float q) { Vec3 p = g.c + yawDir(a) * q; p.y = std::max(world.groundHeight(p.x, p.z) + .12f, g.c.y); return p; };
    Vec3 p0 = at(mid - half, std::max(rad - w, 0.f)), q0 = at(mid - half, rad);
    for (int i = 0; i < n; i++) {
      const float a1 = mid - half + 2 * half * float(i + 1) / float(n);
      const Vec3 p1 = at(a1, std::max(rad - w, 0.f)), q1 = at(a1, rad);
      v.insert(v.end(), {{p0, z}, {q0, c}, {q1, c}, {p0, z}, {q1, c}, {p1, z}});
      p0 = p1; q0 = q1;
    }
  }
  if (!v.empty()) r.glow(v.data(), int(v.size()));
  v.clear();
  for (auto& l : lights_) if (l.age >= 0) r.light({l.pos, l.radius, l.color * (1 - l.age / l.life)});
  for (auto& l : steady_) r.light(l);
  steady_.clear();
}

}  // namespace neo
