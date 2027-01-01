// Bakes MakeHuman's base mesh, skeleton and body-shape targets (all CC0) into the one file every
// human body in the game comes from, assets/bodies/human.morph. Usage:
//   mhbake <makehuman/data folder> <output file>
// Steps: read the shape targets, fold MakeHuman's 163 bones into our 16, simplify the mesh to three
// levels of detail, label body parts for the costume shader, write. gfx/morph.cpp mixes the targets.
// To add a slider, add a line to kSliders and bake again. The hero creator finds it by itself.
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <queue>
#include <set>
#include <sstream>
#include "core/datafile.h"
#include "gfx/body.h"

using namespace neo;

// ---- just enough JSON ----
struct Json {
  enum { Null, Num, Str, Arr, Obj } type = Null;
  double num = 0;
  std::string str;
  std::vector<Json> arr;
  std::map<std::string, Json> obj;
  const Json& operator[](const std::string& k) const { static const Json none; auto i = obj.find(k); return i == obj.end() ? none : i->second; }
};
static Json parseJson(const char*& p) {
  auto ws = [&] { while (*p && std::strchr(" \t\r\n,:", *p)) p++; };
  ws();
  Json j;
  if (*p == '{') {
    j.type = Json::Obj;
    for (p++, ws(); *p && *p != '}'; ws()) { Json k = parseJson(p); j.obj[k.str] = parseJson(p); }
    if (*p) p++;
  } else if (*p == '[') {
    j.type = Json::Arr;
    for (p++, ws(); *p && *p != ']'; ws()) j.arr.push_back(parseJson(p));
    if (*p) p++;
  } else if (*p == '"') {
    j.type = Json::Str;
    for (p++; *p && *p != '"'; p++) { if (*p == '\\' && p[1]) p++; j.str += *p; }
    if (*p) p++;
  } else {
    char* e;
    j.num = std::strtod(p, &e);
    if (e != p) { j.type = Json::Num; p = e; } else while (*p && !std::strchr(",]} \n\r\t", *p)) p++;  // null, true, false
  }
  return j;
}
static Json loadJson(const std::string& path) {
  std::string s;
  if (!readFile(path, s)) { std::fprintf(stderr, "cannot open %s\n", path.c_str()); std::exit(1); }
  const char* p = s.c_str();
  return parseJson(p);
}

static int gameBone(const std::string& n) {
  const bool left = n.size() > 2 && n.substr(n.size() - 2) == ".L";
  auto has = [&](const char* s) { return n.rfind(s, 0) == 0; };
  if (has("upperarm")) return left ? ArmL : ArmR;
  if (has("lowerarm")) return left ? ForearmL : ForearmR;
  if (has("wrist") || has("finger") || has("metacarpal")) return left ? HandL : HandR;
  if (has("upperleg")) return left ? ThighL : ThighR;
  if (has("lowerleg")) return left ? ShinL : ShinR;
  if (has("foot") || has("toe")) return left ? FootL : FootR;
  if (has("root") || has("pelvis")) return Pelvis;
  if (has("spine05") || has("spine04") || has("spine03")) return Spine;
  if (has("spine") || has("clavicle") || has("shoulder") || has("breast") || has("neck01")) return Chest;
  return Head;
}

// Quadric-error edge collapse (Garland and Heckbert).
struct Quadric {
  double a[10] = {};
  void plane(Vec3 n, double d, double w) {
    const double p[4] = {n.x, n.y, n.z, d};
    for (int i = 0, k = 0; i < 4; i++) for (int j = i; j < 4; j++) a[k++] += w * p[i] * p[j];
  }
  void add(const Quadric& q) { for (int i = 0; i < 10; i++) a[i] += q.a[i]; }
  double at(Vec3 v) const {
    const double x = v.x, y = v.y, z = v.z;
    return a[0] * x * x + 2 * a[1] * x * y + 2 * a[2] * x * z + 2 * a[3] * x + a[4] * y * y + 2 * a[5] * y * z + 2 * a[6] * y + a[7] * z * z + 2 * a[8] * z + a[9];
  }
};
struct Slider { const char *name, *label, *group; std::vector<const char*> less, more; };
// "*" in a target name stands for both sides, l and r.
static const std::vector<Slider> kSliders = {
    {"shoulders", "Shoulders", "Torso", {"measure/measure-shoulder-dist-decr", "torso/torso-scale-horiz-decr"}, {"measure/measure-shoulder-dist-incr", "torso/torso-scale-horiz-incr"}},
    {"chest", "Chest depth", "Torso", {"torso/torso-scale-depth-decr"}, {"torso/torso-scale-depth-incr"}},
    {"taper", "V shape", "Torso", {"torso/torso-vshape-decr"}, {"torso/torso-vshape-incr"}},
    {"pecs", "Chest muscle", "Torso", {"torso/torso-muscle-pectoral-decr"}, {"torso/torso-muscle-pectoral-incr"}},
    {"back", "Back muscle", "Torso", {"torso/torso-muscle-dorsi-decr"}, {"torso/torso-muscle-dorsi-incr"}},
    {"abs", "Abs", "Torso", {"stomach/stomach-tone-decr"}, {"stomach/stomach-tone-incr"}},
    {"belly", "Belly", "Torso", {"stomach/stomach-pregnant-decr"}, {"stomach/stomach-pregnant-incr"}},
    {"waist", "Waist", "Torso", {"measure/measure-waist-circ-decr"}, {"measure/measure-waist-circ-incr"}},
    {"hips", "Hips", "Torso", {"measure/measure-hips-circ-decr"}, {"measure/measure-hips-circ-incr"}},
    {"seat", "Seat", "Torso", {"buttocks/buttocks-volume-decr"}, {"buttocks/buttocks-volume-incr"}},
    {"torso_length", "Torso length", "Torso", {"torso/torso-scale-vert-decr"}, {"torso/torso-scale-vert-incr"}},
    {"neck", "Neck width", "Torso", {"measure/measure-neck-circ-decr"}, {"measure/measure-neck-circ-incr"}},
    {"neck_length", "Neck length", "Torso", {"measure/measure-neck-height-decr"}, {"measure/measure-neck-height-incr"}},
    {"upper_arms", "Upper arms", "Limbs", {"armslegs/*-upperarm-muscle-decr", "armslegs/*-upperarm-shoulder-muscle-decr"}, {"armslegs/*-upperarm-muscle-incr", "armslegs/*-upperarm-shoulder-muscle-incr"}},
    {"forearms", "Forearms", "Limbs", {"armslegs/*-lowerarm-muscle-decr"}, {"armslegs/*-lowerarm-muscle-incr"}},
    {"arm_length", "Arm length", "Limbs", {"measure/measure-upperarm-length-decr", "measure/measure-lowerarm-length-decr"}, {"measure/measure-upperarm-length-incr", "measure/measure-lowerarm-length-incr"}},
    {"hands", "Hands", "Limbs", {"armslegs/*-hand-scale-decr"}, {"armslegs/*-hand-scale-incr"}},
    {"thighs", "Thighs", "Limbs", {"armslegs/*-upperleg-muscle-decr", "measure/measure-thigh-circ-decr"}, {"armslegs/*-upperleg-muscle-incr", "measure/measure-thigh-circ-incr"}},
    {"calves", "Calves", "Limbs", {"armslegs/*-lowerleg-muscle-decr"}, {"armslegs/*-lowerleg-muscle-incr"}},
    {"leg_length", "Leg length", "Limbs", {"measure/measure-upperleg-height-decr", "measure/measure-lowerleg-height-decr"}, {"measure/measure-upperleg-height-incr", "measure/measure-lowerleg-height-incr"}},
    {"feet", "Feet", "Limbs", {"armslegs/*-foot-scale-decr"}, {"armslegs/*-foot-scale-incr"}},
    {"head_width", "Head width", "Head", {"head/head-scale-horiz-decr"}, {"head/head-scale-horiz-incr"}},
    {"head_height", "Head height", "Head", {"head/head-scale-vert-decr"}, {"head/head-scale-vert-incr"}},
    {"face_square", "Oval to square", "Head", {"head/head-oval"}, {"head/head-square"}},
    {"face_taper", "Pear to heart", "Head", {"head/head-triangular"}, {"head/head-invertedtriangular"}},
    {"face_fat", "Lean to full", "Head", {"head/head-fat-decr"}, {"head/head-fat-incr"}},
    {"jaw", "Jaw width", "Head", {"chin/chin-width-decr", "chin/chin-bones-decr"}, {"chin/chin-width-incr", "chin/chin-bones-incr"}},
    {"chin", "Chin", "Head", {"chin/chin-prominent-decr"}, {"chin/chin-prominent-incr"}},
    {"chin_height", "Chin height", "Head", {"chin/chin-height-decr"}, {"chin/chin-height-incr"}},
    {"cheekbones", "Cheekbones", "Head", {"cheek/*-cheek-bones-decr"}, {"cheek/*-cheek-bones-incr"}},
    {"cheeks", "Cheeks", "Head", {"cheek/*-cheek-volume-decr"}, {"cheek/*-cheek-volume-incr"}},
    {"forehead", "Forehead", "Head", {"forehead/forehead-scale-vert-decr"}, {"forehead/forehead-scale-vert-incr"}},
    {"brow", "Brow ridge", "Features", {"eyebrows/eyebrows-trans-backward"}, {"eyebrows/eyebrows-trans-forward"}},
    {"eye_size", "Eye size", "Features", {"eyes/*-eye-scale-decr"}, {"eyes/*-eye-scale-incr"}},
    {"eye_gap", "Eye spacing", "Features", {"eyes/*-eye-trans-in"}, {"eyes/*-eye-trans-out"}},
    {"eye_tilt", "Eye tilt", "Features", {"eyes/*-eye-corner2-down"}, {"eyes/*-eye-corner2-up"}},
    {"nose_width", "Nose width", "Features", {"nose/nose-scale-horiz-decr"}, {"nose/nose-scale-horiz-incr"}},
    {"nose_length", "Nose length", "Features", {"nose/nose-scale-vert-decr"}, {"nose/nose-scale-vert-incr"}},
    {"nose_depth", "Nose depth", "Features", {"nose/nose-scale-depth-decr"}, {"nose/nose-scale-depth-incr"}},
    {"nose_hump", "Nose bridge", "Features", {"nose/nose-hump-decr"}, {"nose/nose-hump-incr"}},
    {"mouth_width", "Mouth width", "Features", {"mouth/mouth-scale-horiz-decr"}, {"mouth/mouth-scale-horiz-incr"}},
    {"lips", "Lips", "Features", {"mouth/mouth-upperlip-volume-decr", "mouth/mouth-lowerlip-volume-decr", "mouth/mouth-scale-vert-decr"}, {"mouth/mouth-upperlip-volume-incr", "mouth/mouth-lowerlip-volume-incr", "mouth/mouth-scale-vert-incr"}},
    {"ears", "Ear size", "Features", {"ears/*-ear-scale-decr"}, {"ears/*-ear-scale-incr"}},
    {"ear_points", "Ear points", "Features", {"ears/*-ear-shape-round"}, {"ears/*-ear-shape-pointed"}},
};

using Offsets = std::map<int, Vec3>;  // vertex -> metres
static bool readTarget(const std::string& path, float amount, Offsets& o) {
  std::ifstream f(path);
  if (!f) return false;
  for (std::string line; std::getline(f, line);) {
    if (line.empty() || line[0] == '#') continue;
    std::stringstream ss(line);
    int i; Vec3 d;
    if (ss >> i >> d.x >> d.y >> d.z) o[i] += d * (amount * .1f);
  }
  return true;
}

// Edge collapse that only ever moves a vertex onto its neighbour, so what is left are original
// MakeHuman vertices and every target still applies exactly. Judged on several shapes at once.
static void collapse(const std::vector<std::vector<Vec3>>& shapes, std::vector<IVec3>& t, int target, const std::vector<float>& care) {
  const size_t n = shapes[0].size(), S = shapes.size();
  std::vector<Quadric> q(n * S);
  std::vector<std::set<int>> tris(n);
  std::vector<char> deadT(t.size()), deadV(n);
  std::vector<int> ver(n);
  auto corner = [](IVec3& c, int i) -> int& { return i == 0 ? c.x : i == 1 ? c.y : c.z; };
  std::map<std::pair<int, int>, int> uses;
  for (size_t i = 0; i < t.size(); i++) {
    for (int k = 0; k < 3; k++) { const int a = corner(t[i], k), b = corner(t[i], (k + 1) % 3); tris[size_t(a)].insert(int(i)); uses[{std::min(a, b), std::max(a, b)}]++; }
    for (size_t s = 0; s < S; s++) {
      const auto& v = shapes[s];
      const Vec3 a = v[size_t(t[i].x)], c = cross(v[size_t(t[i].y)] - a, v[size_t(t[i].z)] - a), nn = normalize(c);
      for (int k = 0; k < 3; k++) q[size_t(corner(t[i], k)) * S + s].plane(nn, -dot(nn, a), length(c));
    }
  }
  std::vector<char> edge(n);  // open borders (neck of the skirt, mouth) must not shrink away
  for (auto& [e, c] : uses) if (c == 1) edge[size_t(e.first)] = edge[size_t(e.second)] = 1;
  struct Edge { double cost; int a, b, va, vb; bool operator<(const Edge& o) const { return cost > o.cost; } };  // b moves onto a
  std::priority_queue<Edge> heap;
  auto push = [&](int a, int b) {
    for (int flip = 0; flip < 2; flip++, std::swap(a, b)) {
      if (edge[size_t(b)] && !edge[size_t(a)]) continue;
      double c = 0;
      for (size_t s = 0; s < S; s++) { Quadric m = q[size_t(a) * S + s]; m.add(q[size_t(b) * S + s]); c += m.at(shapes[s][size_t(a)]); }
      c += 1e-7 * length(shapes[0][size_t(a)] - shapes[0][size_t(b)]);
      heap.push({c * care[size_t(b)], a, b, ver[size_t(a)], ver[size_t(b)]});
    }
  };
  for (auto& [e, c] : uses) push(e.first, e.second);
  int alive = int(t.size());
  while (alive > target && !heap.empty()) {
    const Edge e = heap.top();
    heap.pop();
    const size_t a = size_t(e.a), b = size_t(e.b);
    if (deadV[a] || deadV[b] || ver[a] != e.va || ver[b] != e.vb) continue;
    std::set<int> na, nb;
    for (int ti : tris[a]) for (int k = 0; k < 3; k++) na.insert(corner(t[size_t(ti)], k));
    for (int ti : tris[b]) for (int k = 0; k < 3; k++) nb.insert(corner(t[size_t(ti)], k));
    int common = 0;
    for (int c : nb) common += na.count(c) && c != e.a && c != e.b;
    bool bad = common > 2;
    for (int ti : tris[b]) {
      IVec3 c = t[size_t(ti)];
      if (c.x == e.a || c.y == e.a || c.z == e.a) continue;
      for (size_t s = 0; s < S && !bad; s++) {
        Vec3 o[3], w[3];
        for (int k = 0; k < 3; k++) { const int v = corner(c, k); o[k] = shapes[s][size_t(v)]; w[k] = v == e.b ? shapes[s][a] : o[k]; }
        bad |= dot(normalize(cross(o[1] - o[0], o[2] - o[0])), normalize(cross(w[1] - w[0], w[2] - w[0]))) < .25f;
      }
    }
    if (bad) continue;
    for (size_t s = 0; s < S; s++) q[a * S + s].add(q[b * S + s]);
    deadV[b] = 1;
    ver[a]++;
    for (int ti : tris[b]) {
      if (deadT[size_t(ti)]) continue;
      IVec3& c = t[size_t(ti)];
      for (int k = 0; k < 3; k++) if (corner(c, k) == e.b) corner(c, k) = e.a;
      if (c.x == c.y || c.y == c.z || c.z == c.x) { deadT[size_t(ti)] = 1; alive--; for (int k = 0; k < 3; k++) tris[size_t(corner(c, k))].erase(ti); }
      else tris[a].insert(ti);
    }
    nb.clear();
    for (int ti : tris[a]) for (int k = 0; k < 3; k++) if (int c = corner(t[size_t(ti)], k); c != e.a) nb.insert(c);
    for (int c : nb) push(e.a, c);
  }
  std::vector<IVec3> out;
  for (size_t i = 0; i < t.size(); i++) if (!deadT[i]) out.push_back(t[i]);
  t = out;
}

static bool bake(const std::string& data, const std::string& out) {
  const std::string root = data + "/targets/", macro = root + "macrodetails/";
  std::vector<Vec3> base;
  std::map<std::string, std::vector<IVec3>> groups;
  {
    std::ifstream f(data + "/3dobjs/base.obj");
    if (!f) { std::fprintf(stderr, "base.obj not found under %s\n", data.c_str()); return false; }
    std::string line, group, tag;
    while (std::getline(f, line)) {
      std::stringstream ss(line);
      ss >> tag;
      if (tag == "v") { Vec3 v; ss >> v.x >> v.y >> v.z; base.push_back(v * .1f); }
      else if (tag == "g") ss >> group;
      else if (tag == "f") { std::vector<int> i; for (std::string s; ss >> s;) i.push_back(std::atoi(s.c_str()) - 1); for (size_t k = 2; k < i.size(); k++) groups[group].push_back({i[0], i[k - 1], i[k]}); }
      tag.clear();
    }
  }
  const Json rig = loadJson(data + "/rigs/default.mhskel"), weights = loadJson(data + "/rigs/default_weights.mhw");

  // ---- every target, by the name the game mixes it under ----
  std::vector<std::pair<std::string, Offsets>> morphs;
  auto need = [&](Offsets& o, const std::string& path, float k) { if (!readTarget(path, k, o)) { std::fprintf(stderr, "missing target %s\n", path.c_str()); return false; } return true; };
  const char *sexes[] = {"female", "male"}, *ages[] = {"young", "old"}, *levels[] = {"min", "average", "max"};
  for (int s = 0; s < 2; s++) {
    const std::string sex = sexes[s];
    for (int a = 0; a < 2; a++) {
      Offsets o;
      for (const char* r : {"african", "asian", "caucasian"}) if (!need(o, macro + r + "-" + sex + "-" + ages[a] + ".target", 1 / 3.f)) return false;
      morphs.push_back({"base" + std::to_string(s) + std::to_string(a), o});
    }
    for (int m = 0; m < 3; m++) for (int w = 0; w < 3; w++) {
      const std::string mw = std::string(levels[m]) + "muscle-" + levels[w] + "weight", at = std::to_string(m) + std::to_string(w);
      for (int a = 0; a < 2; a++) { Offsets o; if (!need(o, macro + "universal-" + sex + "-" + ages[a] + "-" + mw + ".target", 1)) return false; morphs.push_back({"build" + std::to_string(s) + std::to_string(a) + at, o}); }
      for (int p = 0; p < 2; p++) { Offsets o; if (!need(o, macro + "proportions/" + sex + "-young-" + mw + (p ? "-idealproportions.target" : "-uncommonproportions.target"), 1)) return false; morphs.push_back({"prop" + std::to_string(s) + std::to_string(p) + at, o}); }
      if (!s) for (int c = 0; c < 2; c++) { Offsets o; if (!need(o, root + "breast/female-young-" + mw + (c ? "-maxcup" : "-mincup") + "-averagefirmness.target", 1)) return false; morphs.push_back({"bust" + std::to_string(c) + at, o}); }
    }
  }
  for (auto& s : kSliders) for (int k = 0; k < 2; k++) {
    Offsets o;
    for (std::string f : k ? s.more : s.less) {
      const size_t star = f.find('*');
      for (const char* side : {"l", "r"}) { std::string g = f; if (star != std::string::npos) g[star] = *side; if (!need(o, root + g + ".target", 1)) return false; if (star == std::string::npos) break; }
    }
    morphs.push_back({std::string(s.name) + (k ? "+" : "-"), o});
  }
  auto shape = [&](std::initializer_list<std::pair<const char*, float>> mix) {
    std::vector<Vec3> v = base;
    for (auto& [name, k] : mix) for (auto& m : morphs) if (m.first == name) for (auto& [i, d] : m.second) v[size_t(i)] += d * k;
    return v;
  };
  const std::vector<std::vector<Vec3>> shapes = {
      shape({{"base00", .5f}, {"base10", .5f}, {"build0011", .5f}, {"build1011", .5f}}),
      shape({{"base10", 1}, {"build1021", 1}, {"prop1121", 1}}),
      shape({{"base00", 1}, {"build0021", 1}, {"prop0121", 1}}),
      shape({{"base10", 1}, {"build1022", 1}}),
  };
  const auto& mid = shapes[0];

  // ---- joints, weights and labels, on the middling shape ----
  const char* jointBones[kBones] = {"root", "spine04", "spine02", "neck02", "upperarm01.L", "lowerarm01.L", "wrist.L", "upperarm01.R", "lowerarm01.R", "wrist.R", "upperleg01.L", "lowerleg01.L", "foot.L", "upperleg01.R", "lowerleg01.R", "foot.R"};
  std::vector<int> jointVerts[kBones];
  Vec3 j[kBones];
  for (int b = 0; b < kBones; b++) {
    for (auto& i : rig["joints"][rig["bones"][jointBones[b]]["head"].str].arr) jointVerts[b].push_back(int(i.num));
    if (jointVerts[b].empty()) { std::fprintf(stderr, "no joint for %s\n", jointBones[b]); return false; }
    for (int i : jointVerts[b]) j[b] += mid[size_t(i)] * (1 / float(jointVerts[b].size()));
  }
  std::vector<std::array<float, kBones>> w(base.size());
  for (auto& [bone, list] : weights["weights"].obj) for (auto& e : list.arr) w[size_t(e.arr[0].num)][size_t(gameBone(bone))] += float(e.arr[1].num);

  // ---- three levels of detail, each made from the one before, so that they share vertices. ----
  const auto& body = groups["body"];
  std::vector<float> care(base.size(), 1), even(base.size(), 1);
  float top = 0, sole = 1e9f;
  for (auto& t : body) { top = std::max(top, mid[size_t(t.x)].y); sole = std::min(sole, mid[size_t(t.x)].y); }
  for (auto& t : body) for (int i : {t.x, t.y, t.z}) {
    const Vec3 p = mid[size_t(i)];
    const size_t k = size_t(i);
    if (w[k][Head] > .5f) care[k] = p.z > j[Head].z + .05f ? 60.f : p.z > j[Head].z - .02f ? 8.f : 2.f;  // the face is what people look at
    if (w[k][HandL] + w[k][HandR] > .5f) { care[k] = .5f; even[k] = .05f; }
    if (w[k][FootL] + w[k][FootR] > .5f) care[k] = .6f;
    if (w[k][Head] > .5f) even[k] = .6f;
  }
  std::vector<IVec3> fine = body, coarse, crowd, eyes, skirt = groups["helper-skirt"], skirtCoarse;
  collapse(shapes, fine, 4400, care);
  coarse = fine;
  collapse(shapes, coarse, 1000, even);
  crowd = coarse;
  collapse(shapes, crowd, 560, even);
  for (const char* g : {"helper-l-eye", "helper-r-eye"}) { auto e = groups[g]; collapse(shapes, e, 90, even); eyes.insert(eyes.end(), e.begin(), e.end()); }
  collapse(shapes, skirt, 420, even);
  skirtCoarse = skirt;
  collapse(shapes, skirtCoarse, 130, even);

  const std::vector<IVec3>* parts[] = {&crowd, &coarse, &fine, &eyes, &skirtCoarse, &skirt};
  std::vector<int> ids;
  std::map<int, int> index;
  for (auto* p : parts) for (auto& t : *p) for (int i : {t.x, t.y, t.z}) if (index.emplace(i, int(ids.size())).second) ids.push_back(i);
  std::set<int> isEye, isSkirt;
  for (auto& t : eyes) for (int i : {t.x, t.y, t.z}) isEye.insert(i);
  for (auto& t : skirt) for (int i : {t.x, t.y, t.z}) isSkirt.insert(i);
  float skirtTop = 0, skirtLow = 1e9f;
  for (int i : isSkirt) { skirtTop = std::max(skirtTop, mid[size_t(i)].y); skirtLow = std::min(skirtLow, mid[size_t(i)].y); }

  // The head runs from the chin to the crown. What is under the line from chin to ear lobe is neck.
  auto centreOf = [&](const char* target, float share) {
    Offsets o; readTarget(root + target + ".target", 1, o);
    float big = 0; Vec3 c; int n = 0;
    for (auto& e : o) big = std::max(big, length(e.second));
    for (auto& e : o) if (length(e.second) > big * share && e.first < 13380) { c += mid[size_t(e.first)]; n++; }
    return c * (1 / float(std::max(n, 1)));
  };
  const Vec3 lobe = centreOf("ears/l-ear-lobe-incr", .5f);
  Vec3 tip{0, 1e9f, 0};
  for (auto& t : body) { const Vec3 p = mid[size_t(t.x)]; if (std::fabs(p.x) < .008f && p.z > j[Head].z + .09f && p.y > lobe.y - .09f && p.y < tip.y) tip = p; }
  const float chin = tip.y, tall = top - sole, jaw = (lobe.y - tip.y) / std::max(tip.z - lobe.z, .01f);
  auto aboveJaw = [&](Vec3 p) { return p.y > chin - .004f + std::max(0.f, tip.z - p.z) * jaw * (p.z < lobe.z ? 1.f : .9f); };
  const float neckBase = j[Chest].y + (j[Head].y - j[Chest].y) * .86f, hip = j[ThighL].y - .06f;
  {
    auto say = [&](const char* name, Vec3 p) { std::printf("  %-10s x %.4f  z %.4f  up the head %.3f\n", name, double(p.x / tall), double(p.z / tall), double((p.y - chin) / (top - chin))); };
    std::printf("  head %.4f, torso %.4f of the height\n", double((top - chin) / tall), double((neckBase - hip) / tall));
    say("upper lip", centreOf("mouth/mouth-upperlip-volume-incr", .5f)); say("lower lip", centreOf("mouth/mouth-lowerlip-volume-incr", .5f)); say("left lobe", lobe);
    Vec3 c; for (int i : isEye) if (mid[size_t(i)].x > 0) c += mid[size_t(i)] * (2 / float(isEye.size()));
    say("left eye", c); say("nose", centreOf("nose/nose-point-up", .7f));
  }
  std::ofstream f(out, std::ios::binary);
  auto put = [&](const auto& v) { f.write(reinterpret_cast<const char*>(&v), sizeof v); };
  auto text = [&](const std::string& s) { put(uint8_t(s.size())); f.write(s.data(), long(s.size())); };
  f.write("NHM1", 4);
  put(uint32_t(ids.size()));
  for (int i : ids) put(base[size_t(i)]);
  for (int i : ids) {  // bones, weight, label, and where the costume is painted from
    const auto& b = w[size_t(i)];
    const Vec3 p = mid[size_t(i)];
    int a = 0, c;
    for (int k = 1; k < kBones; k++) if (b[size_t(k)] > b[size_t(a)]) a = k;
    c = a ? 0 : 1;
    for (int k = 0; k < kBones; k++) if (k != a && b[size_t(k)] > b[size_t(c)]) c = k;
    const float wa = b[size_t(a)], wb = b[size_t(c)];
    uint8_t part; float along;
    auto chain = [&](int s, float extra) {
      const float l0 = length(j[s + 1] - j[s]), l1 = length(j[s + 2] - j[s + 1]);
      const float d = a == s || a < ArmL ? std::clamp(dot(p - j[s], normalize(j[s + 1] - j[s])), 0.f, l0)
                    : a == s + 1 ? l0 + std::clamp(dot(p - j[s + 1], normalize(j[s + 2] - j[s + 1])), 0.f, l1) : l0 + l1 + std::min(length(p - j[s + 2]), extra);
      return d / (l0 + l1 + extra);
    };
    if (isEye.count(i)) { part = 4; a = c = Head; along = (p.y - chin) / (top - chin); }
    else if (isSkirt.count(i)) { part = 5; along = (skirtTop - p.y) / (skirtTop - skirtLow); }
    else if (a >= ArmL && a <= HandR) { part = 2; along = chain(a <= HandL ? ArmL : ArmR, .17f); }
    else if (a >= ThighL) { part = 3; along = chain(a <= FootL ? ThighL : ThighR, .2f); }
    else if (a == Head && aboveJaw(p)) { part = 1; along = (p.y - chin) / (top - chin); }
    else if (a == Head) { part = 6; along = (p.y - neckBase) / (lobe.y - neckBase); }
    else { part = 0; along = (p.y - hip) / (neckBase - hip); }
    const uint8_t rec[6] = {uint8_t(a), uint8_t(c), uint8_t(part == 4 ? 255 : wa + wb > 0 ? 255 * wa / (wa + wb) : 255), part, uint8_t(clamp01(along) * 255), 0};
    put(rec);
    put(int16_t(std::clamp(p.x / tall, -1.f, 1.f) * 32767));
    put(int16_t(std::clamp(p.z / tall, -1.f, 1.f) * 32767));
  }
  auto jointOf = [&](const Offsets& o, int b) { Vec3 c; for (int i : jointVerts[b]) if (auto it = o.find(i); it != o.end()) c += it->second * (1 / float(jointVerts[b].size())); return c; };
  for (int b = 0; b < kBones; b++) { Vec3 c; for (int i : jointVerts[b]) c += base[size_t(i)] * (1 / float(jointVerts[b].size())); put(c); }
  for (auto* p : parts) { put(uint32_t(p->size() * 3)); for (auto& t : *p) for (int i : {t.x, t.y, t.z}) put(uint16_t(index[i])); }
  put(uint32_t(kSliders.size()));
  for (auto& s : kSliders) { text(s.name); text(s.label); text(s.group); }
  put(uint32_t(morphs.size()));
  for (auto& [name, o] : morphs) {
    text(name);
    float big = 1e-6f;
    for (auto& [i, d] : o) if (index.count(i)) big = std::max({big, std::fabs(d.x), std::fabs(d.y), std::fabs(d.z)});
    std::vector<std::pair<uint16_t, std::array<int8_t, 3>>> e;
    for (size_t k = 0; k < ids.size(); k++) if (auto it = o.find(ids[k]); it != o.end()) {
      const std::array<int8_t, 3> d = {int8_t(std::lround(it->second.x / big * 127)), int8_t(std::lround(it->second.y / big * 127)), int8_t(std::lround(it->second.z / big * 127))};
      if (d[0] || d[1] || d[2]) e.push_back({uint16_t(k), d});
    }
    put(big / 127);
    put(uint32_t(e.size()));
    for (auto& [k, d] : e) { put(k); put(d); }
    for (int b = 0; b < kBones; b++) put(jointOf(o, b));
  }
  std::printf("%s: %zu vertices, %zu, %zu and %zu triangles, %zu targets, %ld kB\n", out.c_str(), ids.size(), crowd.size(), coarse.size(), fine.size(), morphs.size(), long(f.tellp()) / 1000);
  return bool(f);
}

int main(int argc, char** argv) {
  if (argc != 3) { std::fprintf(stderr, "usage: mhbake <makehuman/data> <output file>\n"); return 1; }
  return bake(argv[1], argv[2]) ? 0 : 1;
}
