#include "gfx/body.h"
#include <cstring>
#include "core/datafile.h"

namespace neo {

// File: "NHB1", vertex count, index count, 16 joints, then the arrays. Little endian.
bool loadBody(const std::string& path, BodyMesh& m, std::string& error) {
  std::string d;
  if (!readFile(path, d)) { error = path + ": cannot open"; return false; }
  uint32_t nv = 0, ni = 0;
  const size_t head = 12 + sizeof(float) * 3 * kBones;
  if (d.size() < head || std::memcmp(d.data(), "NHB1", 4) != 0) { error = path + ": not a body file"; return false; }
  std::memcpy(&nv, &d[4], 4);
  std::memcpy(&ni, &d[8], 4);
  if (nv > 65535 || ni > 400000 || d.size() != head + nv * sizeof(BodyVertex) + ni * 2) { error = path + ": damaged body file"; return false; }
  std::memcpy(m.joints, &d[12], sizeof m.joints);
  m.vertices.resize(nv);
  m.indices.resize(ni);
  std::memcpy(m.vertices.data(), &d[head], nv * sizeof(BodyVertex));
  std::memcpy(m.indices.data(), &d[head + nv * sizeof(BodyVertex)], ni * 2);
  m.height = 0;
  for (auto& v : m.vertices) m.height = std::max(m.height, v.y);
  for (uint16_t i : m.indices) if (i >= nv) { error = path + ": damaged body file"; return false; }
  // Arms rest spread out in MakeHuman. Turn them to hang straight down.
  for (auto& q : m.align) q = Quat{};
  for (int s : {ArmL, ArmR}) {
    Quat upper = fromTo(m.joints[s + 1] - m.joints[s], {0, -1, 0});
    Quat fore = fromTo(m.joints[s + 2] - m.joints[s + 1], {0, -1, 0});
    m.align[s] = upper;
    m.align[s + 1] = m.align[s + 2] = fore;
  }
  return true;
}

void poseToMatrices(const Pose& p, const Vec3 j[kBones], const Quat* align, const Mat4& root, Mat4 out[kBones]) {
  Quat rot[kBones];
  Vec3 pos[kBones];
  for (int b = 0; b < kBones; b++) {
    const int par = kBoneParent[b];
    if (par < 0) { rot[b] = p.r[b]; pos[b] = j[b] + p.offset; }
    else {
      const Quat a = align ? align[par] : Quat{};
      rot[b] = rot[par] * p.r[b];
      pos[b] = pos[par] + rotate(rot[par], rotate(a, j[b] - j[par]));
    }
    const Quat q = align ? rot[b] * align[b] : rot[b];
    out[b] = root * (makeTransform(pos[b], q) * translation(j[b] * -1.f));
  }
}

}  // namespace neo
