#include "gfx/body.h"

namespace neo {

static_assert(sizeof(BodyVertex) == 24, "the renderer and the files count on this");

void finishBody(BodyMesh& m) {
  std::vector<Vec3> n(m.vertices.size());
  auto at = [&](uint16_t i) { const BodyVertex& v = m.vertices[i]; return Vec3{v.x, v.y, v.z}; };
  for (size_t i = 0; i + 2 < m.indices.size(); i += 3) {
    const Vec3 a = at(m.indices[i]), c = cross(at(m.indices[i + 1]) - a, at(m.indices[i + 2]) - a);
    for (size_t k = 0; k < 3; k++) n[m.indices[i + k]] += c;
  }
  m.height = 0;
  for (size_t i = 0; i < n.size(); i++) {
    const Vec3 u = normalize(n[i]) * 127;
    BodyVertex& v = m.vertices[i];
    v.nx = int8_t(u.x); v.ny = int8_t(u.y); v.nz = int8_t(u.z);
    m.height = std::max(m.height, v.y);
  }
  // Arms rest spread out in MakeHuman. Turn them to hang straight down.
  for (auto& q : m.align) q = Quat{};
  for (int s : {ArmL, ArmR}) {
    Quat upper = fromTo(m.joints[s + 1] - m.joints[s], {0, -1, 0});
    Quat fore = fromTo(m.joints[s + 2] - m.joints[s + 1], {0, -1, 0});
    m.align[s] = upper;
    m.align[s + 1] = m.align[s + 2] = fore;
  }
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
