#include "gfx/morph.h"
#include <cstdio>
#include <cstring>

namespace neo {
namespace {
struct Reader {
  const std::string& d;
  size_t at = 0;
  bool ok = true;
  void raw(void* to, size_t n) { if (!ok || n > d.size() - at) { ok = false; return; } std::memcpy(to, d.data() + at, n); at += n; }
  template <class T> T get() { T v{}; raw(&v, sizeof v); return v; }
  std::string text() { std::string s(get<uint8_t>(), ' '); raw(s.data(), s.size()); return s; }
  // A count, refused when the file could not hold that many.
  size_t count(size_t each) { const size_t n = get<uint32_t>(); if (n > (d.size() - at) / each) ok = false; return ok ? n : 0; }
};
struct Macro { const char* name; float BodyShape::*value; float most; };
const Macro kMacros[] = {{"sex", &BodyShape::sex, 1}, {"age", &BodyShape::age, 1}, {"muscle", &BodyShape::muscle, 1.25f}, {"weight", &BodyShape::weight, 1.25f}, {"proportion", &BodyShape::proportion, 1}, {"bust", &BodyShape::bust, 1}};
}  // namespace

int MorphSet::find(const std::string& name) const {
  for (size_t i = 0; i < morphs_.size(); i++) if (morphs_[i].name == name) return int(i);
  return -1;
}

// Written by bake() in tools/mhbake/mhbake.cpp. Little endian.
bool MorphSet::load(const std::string& path, std::string& error) {
  std::string data;
  if (!readFile(path, data)) { error = path + ": cannot open"; return false; }
  Reader r{data};
  char magic[4] = {};
  r.raw(magic, 4);
  if (std::memcmp(magic, "NHM1", 4) != 0) { error = path + ": not a body file"; return false; }
  const size_t n = r.count(sizeof(Vec3) + 10);
  base_.resize(n); labels_.resize(n);
  r.raw(base_.data(), n * sizeof(Vec3));
  for (auto& l : labels_) { r.raw(&l, 6); l.px = r.get<int16_t>(); l.pz = r.get<int16_t>(); r.ok &= l.bone0 < kBones && l.bone1 < kBones; }
  r.raw(joints_, sizeof joints_);
  for (auto& t : tris_) { t.resize(r.count(2)); r.raw(t.data(), t.size() * 2); for (uint16_t i : t) r.ok &= i < n; }
  for (size_t i = r.count(3); i > 0; i--) { Slider s; s.name = r.text(); s.label = r.text(); s.group = r.text(); sliders_.push_back(s); }
  for (size_t i = r.count(9); i > 0 && r.ok; i--) {
    Morph m;
    m.name = r.text();
    m.scale = r.get<float>();
    m.offsets.resize(r.count(5));
    for (auto& o : m.offsets) { o.vertex = r.get<uint16_t>(); r.raw(o.d, 3); r.ok &= o.vertex < n; }
    r.raw(m.joints, sizeof m.joints);
    morphs_.push_back(std::move(m));
  }
  auto need = [&](const std::string& name) { const int i = find(name); if (i < 0) r.ok = false; return i; };
  for (int s = 0; s < 2 && r.ok; s++) for (int k = 0; k < 2; k++) {
    const std::string sk = std::to_string(s) + std::to_string(k);
    age_[s][k] = need("base" + sk);
    for (int m = 0; m < 3; m++) for (int w = 0; w < 3; w++) {
      const std::string mw = std::to_string(m) + std::to_string(w);
      build_[s][k][m][w] = need("build" + sk + mw);
      prop_[s][k][m][w] = need("prop" + sk + mw);
      if (!s) bust_[k][m][w] = need("bust" + std::to_string(k) + mw);
    }
  }
  for (auto& s : sliders_) { s.less = need(s.name + "-"); s.more = need(s.name + "+"); }
  if (!r.ok) error = path + ": damaged body file";
  return r.ok;
}

BodyMesh MorphSet::build(const BodyShape& s, Detail detail, Garment g) const {
  std::vector<Vec3> pos = base_;
  BodyMesh out;
  std::copy(joints_, joints_ + kBones, out.joints);
  auto add = [&](int i, float k) {
    if (std::fabs(k) < 1e-4f) return;
    const Morph& m = morphs_[size_t(i)];
    const float f = k * m.scale;
    for (auto& o : m.offsets) pos[o.vertex] += Vec3{float(o.d[0]), float(o.d[1]), float(o.d[2])} * f;
    for (int b = 0; b < kBones; b++) out.joints[b] += m.joints[b] * k;
  };
  // MakeHuman's own recipe: every mix of sex, age, muscle and weight has a target, shared out by closeness.
  auto levels = [](float v, float l[3]) { l[0] = std::max(0.f, 1 - 2 * v); l[1] = std::max(0.f, 1 - std::fabs(2 * v - 1)); l[2] = std::max(0.f, 2 * v - 1); };
  float m3[3], w3[3];
  levels(s.muscle, m3); levels(s.weight, w3);
  const float sex[2] = {1 - s.sex, s.sex}, age[2] = {1 - s.age, s.age}, prop[2] = {std::max(0.f, 1 - 2 * s.proportion), std::max(0.f, 2 * s.proportion - 1)}, bust[2] = {std::max(0.f, 1 - 2 * s.bust), std::max(0.f, 2 * s.bust - 1)};
  for (int x = 0; x < 2; x++) for (int k = 0; k < 2; k++) {
    add(age_[x][k], sex[x] * age[k]);
    for (int m = 0; m < 3; m++) for (int w = 0; w < 3; w++) {
      const float q = sex[x] * m3[m] * w3[w];
      add(build_[x][k][m][w], q * age[k]);
      add(prop_[x][k][m][w], q * prop[k]);
      if (!x) add(bust_[k][m][w], q * bust[k]);
    }
  }
  for (size_t i = 0; i < sliders_.size() && i < s.sliders.size(); i++) { const float v = s.sliders[i]; add(v < 0 ? sliders_[i].less : sliders_[i].more, std::fabs(v)); }

  float floor = 1e9f;
  for (uint16_t i : tris_[1]) floor = std::min(floor, pos[i].y);
  for (auto& p : pos) p.y -= floor;
  for (auto& j : out.joints) j.y -= floor;

  if (g.shod) {
    // Toes are pulled towards their neighbours until the gaps close. Further back the foot is left alone.
    auto give = [&](size_t i) { const Label& l = labels_[i]; return l.part == 3 ? smoothstep(222, 236, float(l.along)) : 0.f; };
    const auto& t = tris_[int(detail)];
    std::vector<Vec3> sum(pos.size());
    std::vector<float> n(pos.size());
    float reach[2] = {-1e9f, -1e9f};
    auto tip = [&](float (&r)[2]) { r[0] = r[1] = -1e9f; for (uint16_t i : t) if (give(i) > 0) { float& k = r[pos[i].x > 0]; k = std::max(k, pos[i].z); } };
    tip(reach);
    for (int pass = 0; pass < 14; pass++) {
      std::fill(sum.begin(), sum.end(), Vec3{}); std::fill(n.begin(), n.end(), 0.f);
      for (size_t i = 0; i < t.size(); i += 3) for (int k = 0; k < 3; k++) { const uint16_t a = t[i + size_t(k)], b = t[i + size_t((k + 1) % 3)]; if (give(a) > 0) { sum[a] += pos[b]; n[a]++; } if (give(b) > 0) { sum[b] += pos[a]; n[b]++; } }
      for (size_t i = 0; i < pos.size(); i++) if (n[i] > 0) pos[i] = lerp(pos[i], sum[i] * (1 / n[i]), .5f * give(i));
    }
    // That draws them in, so stretch the cap back out to where the longest toe was.
    float now[2];
    tip(now);
    for (size_t i = 0; i < pos.size(); i++) if (const float k = n[i] > 0 ? give(i) : 0; k > 0) {
      const int side = pos[i].x > 0;
      const float ankle = out.joints[side ? FootL : FootR].z, ball = ankle + (reach[side] - ankle) * .55f;
      if (pos[i].z > ball && now[side] > ball) pos[i].z = ball + (pos[i].z - ball) * (reach[side] - ball) / (now[side] - ball);
      pos[i].y *= 1 + .25f * k;
    }
  }

  std::vector<int> index(pos.size(), -1);
  auto emit = [&](int i) {
    const Label& l = labels_[size_t(i)];
    Vec3 p = pos[size_t(i)];
    if (l.part == 5) {
      const float k = float(l.along) / 255 * g.flare, mid = out.joints[Pelvis].z;
      p.x *= 1 + k; p.z = mid + (p.z - mid) * (1 + k);
    }
    BodyVertex v{};
    v.x = p.x; v.y = p.y; v.z = p.z;
    v.part = l.part; v.bone0 = l.bone0; v.bone1 = l.bone1; v.weight0 = l.weight0; v.along = l.along; v.px = l.px; v.pz = l.pz;
    out.vertices.push_back(v);
    return int(out.vertices.size()) - 1;
  };
  auto take = [&](const std::vector<uint16_t>& t) { for (uint16_t i : t) { if (index[i] < 0) index[i] = emit(i); out.indices.push_back(uint16_t(index[i])); } };
  take(tris_[int(detail)]);
  if (detail == Detail::Close) take(tris_[3]);
  if (g.length > 0) {  // both sides, as the inside shows when the legs move
    const auto& t = tris_[detail == Detail::Close ? 5 : 4];
    std::vector<uint16_t> keep;
    for (size_t i = 0; i < t.size(); i += 3) if (float(std::min({labels_[t[i]].along, labels_[t[i + 1]].along, labels_[t[i + 2]].along})) < g.length * 255) keep.insert(keep.end(), {t[i], t[i + 1], t[i + 2]});
    take(keep);
    for (uint16_t i : keep) index[i] = -1;
    for (size_t i = 0; i < keep.size(); i += 3) std::swap(keep[i], keep[i + 1]);
    take(keep);
  }
  finishBody(out);
  return out;
}

BodyShape MorphSet::read(const DataBlock& b, const std::string& prefix) const {
  BodyShape s;
  for (auto& m : kMacros) s.*m.value = std::clamp(b.num(prefix + m.name, s.*m.value), 0.f, m.most);
  for (auto& k : sliders_) s.sliders.push_back(std::clamp(b.num(prefix + k.name), -1.f, 1.f));
  return s;
}

void MorphSet::write(const BodyShape& s, std::string& out, const std::string& prefix) const {
  char line[96];
  auto put = [&](const std::string& name, float v) { std::snprintf(line, sizeof line, "%s%s = %.3f\n", prefix.c_str(), name.c_str(), double(v)); out += line; };
  for (auto& m : kMacros) put(m.name, s.*m.value);
  for (size_t i = 0; i < sliders_.size() && i < s.sliders.size(); i++) if (std::fabs(s.sliders[i]) > .004f) put(sliders_[i].name, s.sliders[i]);
}

}  // namespace neo
