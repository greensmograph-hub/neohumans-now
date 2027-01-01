// Bakes MakeHuman's base mesh, skeleton and body-shape targets (all CC0) into the small
// .body files the game loads. Usage:
//   mhbake <makehuman/data folder> <output folder>
// Steps: apply shape targets, find the joints, fold MakeHuman's 163 bones into our 16,
// simplify the mesh, label body parts for the costume shader, write.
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

struct Mesh { std::vector<Vec3> v; std::vector<IVec3> t; };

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
static Mesh simplify(Mesh m, int target) {
  const size_t n = m.v.size();
  std::vector<Quadric> q(n);
  std::vector<std::set<int>> tris(n);
  std::vector<bool> deadT(m.t.size()), deadV(n);
  std::vector<int> ver(n, 0);
  auto corner = [&](IVec3& t, int i) -> int& { return i == 0 ? t.x : i == 1 ? t.y : t.z; };
  for (size_t i = 0; i < m.t.size(); i++) {
    auto& t = m.t[i];
    Vec3 c = cross(m.v[size_t(t.y)] - m.v[size_t(t.x)], m.v[size_t(t.z)] - m.v[size_t(t.x)]);
    const double area = length(c);
    Vec3 nn = normalize(c);
    for (int k = 0; k < 3; k++) { q[size_t(corner(t, k))].plane(nn, -dot(nn, m.v[size_t(t.x)]), area); tris[size_t(corner(t, k))].insert(int(i)); }
  }
  struct Edge { double cost; int a, b, va, vb; Vec3 p; bool operator<(const Edge& o) const { return cost > o.cost; } };
  std::priority_queue<Edge> heap;
  auto push = [&](int a, int b) {
    Quadric s = q[size_t(a)];
    s.add(q[size_t(b)]);
    Edge e{1e30, a, b, ver[size_t(a)], ver[size_t(b)], {}};
    for (float t : {0.f, .25f, .5f, .75f, 1.f}) { Vec3 p = lerp(m.v[size_t(a)], m.v[size_t(b)], t); double c = s.at(p); if (c < e.cost) { e.cost = c; e.p = p; } }
    e.cost += 1e-7 * length(m.v[size_t(a)] - m.v[size_t(b)]);
    heap.push(e);
  };
  int alive = int(m.t.size());
  for (auto& t : m.t) for (auto [a, b] : {std::pair{t.x, t.y}, {t.y, t.z}, {t.z, t.x}}) if (a < b) push(a, b);
  while (alive > target && !heap.empty()) {
    Edge e = heap.top();
    heap.pop();
    const size_t a = size_t(e.a), b = size_t(e.b);
    if (deadV[a] || deadV[b] || ver[a] != e.va || ver[b] != e.vb) continue;
    // Two corners may only merge if the triangles between them are all they share. Anything else
    // pinches the skin shut, and a pinched limb costs nothing to remove.
    std::set<int> around[2];
    int between = 0, both = 0;
    for (int s = 0; s < 2; s++) for (int ti : tris[s ? b : a]) {
      bool withA = false, withB = false;
      for (int k = 0; k < 3; k++) { const int c = corner(m.t[size_t(ti)], k); withA |= c == e.a; withB |= c == e.b; if (c != e.a && c != e.b) around[s].insert(c); }
      between += !s && withA && withB;
    }
    for (int c : around[0]) both += int(around[1].count(c));
    if (both != between) continue;
    bool flips = false;
    for (size_t s : {a, b}) for (int ti : tris[s]) {
      IVec3 t = m.t[size_t(ti)];
      int shared = 0;
      Vec3 o[3], w[3];
      for (int k = 0; k < 3; k++) { const size_t c = size_t(corner(t, k)); shared += c == a || c == b; o[k] = m.v[c]; w[k] = c == a || c == b ? e.p : o[k]; }
      if (shared == 2) continue;
      if (dot(normalize(cross(o[1] - o[0], o[2] - o[0])), normalize(cross(w[1] - w[0], w[2] - w[0]))) < .2f) { flips = true; break; }
    }
    if (flips) continue;
    m.v[a] = e.p;
    q[a].add(q[b]);
    deadV[b] = true;
    ver[a]++;
    for (int ti : tris[b]) {
      if (deadT[size_t(ti)]) continue;
      IVec3& t = m.t[size_t(ti)];
      for (int k = 0; k < 3; k++) if (corner(t, k) == e.b) corner(t, k) = e.a;
      if (t.x == t.y || t.y == t.z || t.z == t.x) {
        deadT[size_t(ti)] = true;
        alive--;
        for (int k = 0; k < 3; k++) if (corner(t, k) != e.b) tris[size_t(corner(t, k))].erase(ti);
      } else tris[a].insert(ti);
    }
    std::set<int> nb;
    for (int ti : tris[a]) for (int k = 0; k < 3; k++) if (int c = corner(m.t[size_t(ti)], k); c != e.a) nb.insert(c);
    for (int c : nb) push(e.a, c);
  }
  Mesh o;
  std::vector<int> map(n, -1);
  for (size_t i = 0; i < m.t.size(); i++) {
    if (deadT[i]) continue;
    IVec3 t = m.t[i];
    for (int k = 0; k < 3; k++) { int& c = corner(t, k); if (map[size_t(c)] < 0) { map[size_t(c)] = int(o.v.size()); o.v.push_back(m.v[size_t(c)]); } c = map[size_t(c)]; }
    o.t.push_back(t);
  }
  return o;
}

int main(int argc, char** argv) {
  if (argc != 3) { std::fprintf(stderr, "usage: mhbake <makehuman/data> <output folder>\n"); return 1; }
  const std::string data = argv[1], out = argv[2], macro = data + "/targets/macrodetails/";

  std::vector<Vec3> base;
  std::vector<IVec3> faces;
  {
    std::ifstream f(data + "/3dobjs/base.obj");
    if (!f) { std::fprintf(stderr, "base.obj not found under %s\n", data.c_str()); return 1; }
    std::string line, group;
    while (std::getline(f, line)) {
      std::stringstream ss(line);
      std::string tag;
      ss >> tag;
      if (tag == "v") { Vec3 v; ss >> v.x >> v.y >> v.z; base.push_back(v); }
      else if (tag == "g") ss >> group;
      else if (tag == "f" && group == "body") {
        std::vector<int> i;
        std::string s;
        while (ss >> s) i.push_back(std::atoi(s.c_str()) - 1);
        for (size_t k = 2; k < i.size(); k++) faces.push_back({i[0], i[k - 1], i[k]});
      }
    }
  }
  const Json rig = loadJson(data + "/rigs/default.mhskel"), weights = loadJson(data + "/rigs/default_weights.mhw");

  struct Recipe { const char* name; std::vector<std::pair<std::string, float>> targets; int triangles; };
  auto sex = [](const char* s) {
    std::vector<std::pair<std::string, float>> t;
    for (const char* r : {"african", "asian", "caucasian"}) t.push_back({std::string(r) + "-" + s + "-young", 1 / 3.f});
    return t;
  };
  auto with = [](std::vector<std::pair<std::string, float>> a, std::vector<std::pair<std::string, float>> b) { a.insert(a.end(), b.begin(), b.end()); return a; };
  const std::vector<Recipe> recipes = {
      {"heroic_m", with(sex("male"), {{"universal-male-young-maxmuscle-averageweight", 1}, {"proportions/male-young-maxmuscle-averageweight-idealproportions", 1}}), 1000},
      {"heroic_f", with(sex("female"), {{"universal-female-young-maxmuscle-averageweight", .7f}, {"universal-female-young-averagemuscle-averageweight", .3f}, {"proportions/female-young-maxmuscle-averageweight-idealproportions", 1}}), 1000},
      {"brute", with(sex("male"), {{"universal-male-young-maxmuscle-maxweight", 1.1f}, {"proportions/male-young-maxmuscle-maxweight-idealproportions", 1}}), 1000},
      {"average_m", with(sex("male"), {{"universal-male-young-averagemuscle-averageweight", 1}}), 560},
      {"average_f", with(sex("female"), {{"universal-female-young-averagemuscle-averageweight", 1}}), 560},
  };

  for (auto& r : recipes) {
    std::vector<Vec3> pos = base;
    for (auto& [name, amount] : r.targets) {
      std::ifstream f(macro + name + ".target");
      if (!f) { std::fprintf(stderr, "missing target %s\n", name.c_str()); return 1; }
      std::string line;
      while (std::getline(f, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::stringstream ss(line);
        size_t i; Vec3 d;
        if (ss >> i >> d.x >> d.y >> d.z && i < pos.size()) pos[i] += d * amount;
      }
    }
    std::vector<bool> used(pos.size());
    for (auto& t : faces) used[size_t(t.x)] = used[size_t(t.y)] = used[size_t(t.z)] = true;
    float floor = 1e9f;
    for (size_t i = 0; i < pos.size(); i++) if (used[i]) floor = std::min(floor, pos[i].y);
    for (auto& p : pos) p = Vec3{p.x, p.y - floor, p.z} * .1f;  // decimetres to metres

    auto joint = [&](const std::string& bone, const char* end) {
      const Json& ids = rig["joints"][rig["bones"][bone][end].str];
      Vec3 c;
      for (auto& i : ids.arr) c += pos[size_t(i.num)];
      return ids.arr.empty() ? c : c * (1 / float(ids.arr.size()));
    };
    BodyMesh body;
    Vec3* j = body.joints;
    j[Pelvis] = joint("root", "head"); j[Spine] = joint("spine04", "head"); j[Chest] = joint("spine02", "head"); j[Head] = joint("neck02", "head");
    for (int s = 0; s < 2; s++) {
      const std::string x = s ? ".R" : ".L";
      const int a = s ? ArmR : ArmL, l = s ? ThighR : ThighL;
      j[a] = joint("upperarm01" + x, "head"); j[a + 1] = joint("lowerarm01" + x, "head"); j[a + 2] = joint("wrist" + x, "head");
      j[l] = joint("upperleg01" + x, "head"); j[l + 1] = joint("lowerleg01" + x, "head"); j[l + 2] = joint("foot" + x, "head");
    }
    std::vector<std::array<float, kBones>> w(pos.size());
    for (auto& [bone, list] : weights["weights"].obj) for (auto& e : list.arr) w[size_t(e.arr[0].num)][size_t(gameBone(bone))] += float(e.arr[1].num);

    Mesh small = simplify({pos, faces}, r.triangles);
    std::vector<Vec3> normals(small.v.size());
    for (auto& t : small.t) {
      Vec3 n = cross(small.v[size_t(t.y)] - small.v[size_t(t.x)], small.v[size_t(t.z)] - small.v[size_t(t.x)]);
      for (int i : {t.x, t.y, t.z}) normals[size_t(i)] += n;
    }
    float top = 0, chin = 1e9f;
    for (auto& v : small.v) top = std::max(top, v.y);
    chin = j[Head].y + (top - j[Head].y) * .18f;
    for (size_t i = 0; i < small.v.size(); i++) {
      const Vec3 p = small.v[i];
      size_t near = 0;
      float best = 1e9f;
      for (size_t k = 0; k < pos.size(); k++) if (used[k]) { Vec3 d = pos[k] - p; if (float q = dot(d, d); q < best) { best = q; near = k; } }
      int a = 0, b = 0;
      for (int k = 1; k < kBones; k++) if (w[near][size_t(k)] > w[near][size_t(a)]) a = k;
      b = a ? 0 : 1;
      for (int k = 0; k < kBones; k++) if (k != a && w[near][size_t(k)] > w[near][size_t(b)]) b = k;
      const float wa = w[near][size_t(a)], wb = w[near][size_t(b)];
      BodyVertex v{};
      v.x = p.x; v.y = p.y; v.z = p.z;
      Vec3 n = normalize(normals[i]) * 127;
      v.nx = int8_t(n.x); v.ny = int8_t(n.y); v.nz = int8_t(n.z);
      v.bone0 = uint8_t(a); v.bone1 = uint8_t(b);
      v.weight0 = uint8_t(wa + wb > 0 ? 255 * wa / (wa + wb) : 255);
      float along;
      auto chain = [&](int s, float extra) {  // distance along a limb, 0..1
        const float l0 = length(j[s + 1] - j[s]), l1 = length(j[s + 2] - j[s + 1]), total = l0 + l1 + extra;
        float d = a == s || a < ArmL ? std::clamp(dot(p - j[s], normalize(j[s + 1] - j[s])), 0.f, l0)
                : a == s + 1 ? l0 + std::clamp(dot(p - j[s + 1], normalize(j[s + 2] - j[s + 1])), 0.f, l1) : l0 + l1 + std::min(length(p - j[s + 2]), extra);
        return d / total;
      };
      if (a == ArmL || a == ForearmL || a == HandL) { v.part = 2; along = chain(ArmL, .17f); }
      else if (a == ArmR || a == ForearmR || a == HandR) { v.part = 2; along = chain(ArmR, .17f); }
      else if (a == ThighL || a == ShinL || a == FootL) { v.part = 3; along = chain(ThighL, .2f); }
      else if (a == ThighR || a == ShinR || a == FootR) { v.part = 3; along = chain(ThighR, .2f); }
      else if (a == Head && p.y > chin - .02f) { v.part = 1; along = (p.y - chin) / (top - chin); }
      else { v.part = 0; along = (p.y - (j[ThighL].y - .06f)) / (chin - j[ThighL].y + .06f); }
      v.along = uint8_t(clamp01(along) * 255);
      body.vertices.push_back(v);
    }
    for (auto& t : small.t) for (int i : {t.x, t.y, t.z}) body.indices.push_back(uint16_t(i));

    const std::string path = out + "/" + r.name + ".body";
    std::ofstream f(path, std::ios::binary);
    const uint32_t nv = uint32_t(body.vertices.size()), ni = uint32_t(body.indices.size());
    f.write("NHB1", 4);
    f.write(reinterpret_cast<const char*>(&nv), 4);
    f.write(reinterpret_cast<const char*>(&ni), 4);
    f.write(reinterpret_cast<const char*>(body.joints), sizeof body.joints);
    f.write(reinterpret_cast<const char*>(body.vertices.data()), long(nv * sizeof(BodyVertex)));
    f.write(reinterpret_cast<const char*>(body.indices.data()), long(ni * 2));
    float area = 0;
    for (auto& t : small.t) area += length(cross(small.v[size_t(t.y)] - small.v[size_t(t.x)], small.v[size_t(t.z)] - small.v[size_t(t.x)])) * .5f;
    std::printf("%s: %u vertices, %u triangles, %.2f m tall, %.2f m2 of skin\n", path.c_str(), nv, ni / 3, double(top), double(area));
    if (area < 1) { std::fprintf(stderr, "%s came out with holes in it\n", r.name); return 1; }
  }
}
