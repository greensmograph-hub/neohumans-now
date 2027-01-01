#include "gfx/skin_pass.h"
#include <cstddef>

namespace neo {
using gl::uint;

void SkinPass::init(uint program, uint shadowProgram) {
  program_ = program; shadow_ = shadowProgram;
  for (int i = 0; i < 2; i++) {
    const uint p = i ? shadow_ : program_;
    gl::UseProgram(p);
    gl::Uniform1i(gl::GetUniformLocation(p, "uSkins"), kUnit);
    at_[i] = {gl::GetUniformLocation(p, "uFirst"), gl::GetUniformLocation(p, "uStride"), gl::GetUniformLocation(p, "uInvHeight"), gl::GetUniformLocation(p, "uSilhouette")};
  }
  gl::GenBuffers(1, &buffer_);
  gl::GenTextures(1, &texture_);
}

void SkinPass::fill(Mesh& m, const SkinMesh& from) {
  if (!m.vao) {
    gl::GenVertexArrays(1, &m.vao);
    gl::GenBuffers(2, m.buf);
    gl::BindVertexArray(m.vao);
    gl::BindBuffer(gl::ARRAY_BUFFER, m.buf[0]);
    auto at = [](size_t n) { return reinterpret_cast<const void*>(n); };
    constexpr int kSize = sizeof(SkinVertex);
    gl::EnableVertexAttribArray(0); gl::VertexAttribPointer(0, 3, gl::FLOAT, false, kSize, at(offsetof(SkinVertex, pos)));
    gl::EnableVertexAttribArray(1); gl::VertexAttribPointer(1, 4, gl::BYTE, true, kSize, at(offsetof(SkinVertex, nx)));
    gl::EnableVertexAttribArray(2); gl::VertexAttribIPointer(2, 4, gl::UNSIGNED_BYTE, kSize, at(offsetof(SkinVertex, bone0)));
    gl::EnableVertexAttribArray(3); gl::VertexAttribIPointer(3, 4, gl::UNSIGNED_BYTE, kSize, at(offsetof(SkinVertex, part)));
    gl::BindBuffer(gl::ELEMENT_ARRAY_BUFFER, m.buf[1]);
  }
  gl::BindVertexArray(m.vao);
  gl::BindBuffer(gl::ARRAY_BUFFER, m.buf[0]);
  gl::BufferData(gl::ARRAY_BUFFER, gl::sizei(from.vertices.size() * sizeof(SkinVertex)), from.vertices.data(), gl::DYNAMIC_DRAW);
  gl::BufferData(gl::ELEMENT_ARRAY_BUFFER, gl::sizei(from.indices.size() * 2), from.indices.data(), gl::DYNAMIC_DRAW);
  gl::BindVertexArray(0);
  m.indices = int(from.indices.size());
}

SkinId SkinPass::add(const SkinMesh lod[2], int bones, float height) {
  size_t i = 0;
  while (i < skins_.size() && skins_[i].used) i++;
  if (i == skins_.size()) skins_.emplace_back();
  skins_[i].used = true;
  update(SkinId(i), lod, bones, height);
  return SkinId(i);
}
void SkinPass::update(SkinId id, const SkinMesh lod[2], int bones, float height) {
  Skin& s = skins_[size_t(id)];
  for (int i = 0; i < 2; i++) { fill(s.lod[i], lod[i]); s.queue[i].clear(); }
  s.bones = bones; s.height = height;
}
void SkinPass::remove(SkinId id) { Skin& s = skins_[size_t(id)]; if (s.used) drop(s); }
void SkinPass::drop(Skin& s) { for (auto& m : s.lod) if (m.vao) { gl::DeleteVertexArrays(1, &m.vao); gl::DeleteBuffers(2, m.buf); } s = {}; }

void SkinPass::begin(float ppm, float time) {
  ppm_ = ppm; time_ = time; any_ = marked_ = false;
  for (auto& s : skins_) for (auto& q : s.queue) q.clear();
}

void SkinPass::submit(const SkinInstance& in) {
  Skin& s = skins_[size_t(in.skin)];
  const float pixels = s.height * in.scale * ppm_;
  auto& q = s.queue[pixels < 26 ? 1 : 0];   // small on screen: the simple mesh
  const size_t at = q.size();
  q.resize(at + size_t(kPaint + s.bones * 3));
  Vec4* t = &q[at];
  const SkinPaint& p = *in.paint;
  auto col = [](Color c, float w) { const Vec3 v = toVec3(c); return Vec4{v.x, v.y, v.z, w}; };
  *t++ = col(p.base, in.fade); *t++ = col(p.belly, in.flash); *t++ = col(p.mark, p.gloss); *t++ = col(p.horn, p.glowing); *t++ = col(p.eye, in.blink ? 1.f : 0.f); *t++ = col(p.glow, 0);
  *t++ = {float(p.pattern), float(p.surface), p.patternSize, p.patternStrength};
  *t++ = {pixels, time_, float(in.outline), 0};
  *t++ = col(in.glow, float(in.glow.a) / 255.f);
  *t++ = col(in.silhouette, float(in.silhouette.a) / 255.f);
  for (int i = 0; i < s.bones; i++) for (int r = 0; r < 3; r++) { const float* m = in.bones[i].m; *t++ = {m[r], m[4 + r], m[8 + r], m[12 + r]}; }
  any_ = true;
  marked_ |= in.outline != 0;
}

void SkinPass::upload() {
  if (!any_) return;
  texels_.clear();
  constexpr size_t kMost = 65536;   // what every OpenGL 3.3 driver promises to hold
  for (auto& s : skins_) for (int i = 0; i < 2; i++) {
    const size_t stride = size_t(kPaint + s.bones * 3), fit = (kMost - texels_.size()) / stride * stride;
    if (s.queue[i].size() > fit) s.queue[i].resize(fit);
    s.first[i] = int(texels_.size());
    texels_.insert(texels_.end(), s.queue[i].begin(), s.queue[i].end());
  }
  const size_t bytes = texels_.size() * sizeof(Vec4);
  gl::BindBuffer(gl::TEXTURE_BUFFER, buffer_);
  if (bytes > capacity_) capacity_ = bytes + bytes / 2;
  gl::BufferData(gl::TEXTURE_BUFFER, gl::sizei(capacity_), nullptr, gl::STREAM_DRAW);
  gl::BufferSubData(gl::TEXTURE_BUFFER, 0, gl::sizei(bytes), texels_.data());
}

void SkinPass::draw(Mode mode, int& draws, int& triangles) {
  if (!any_ || (mode == Mark && !marked_)) return;
  const Places& at = at_[mode == Shadow];
  gl::UseProgram(mode == Shadow ? shadow_ : program_);
  gl::ActiveTexture(gl::TEXTURE0 + uint(kUnit));
  gl::BindTexture(gl::TEXTURE_BUFFER, texture_);
  gl::TexBuffer(gl::TEXTURE_BUFFER, gl::RGBA32F, buffer_);
  if (mode != Shadow) gl::Uniform1i(at.hidden, mode == Hidden ? 1 : mode == Mark ? 2 : 0);
  for (auto& s : skins_) for (int i = 0; i < 2; i++) {
    const int stride = kPaint + s.bones * 3, n = int(s.queue[i].size()) / stride;
    // A handful of triangles is plenty for a shadow or a flat pattern.
    const Mesh& m = s.lod[mode == Solid || mode == Mark ? i : 1];
    if (!n || !m.indices) continue;
    gl::Uniform1i(at.first, s.first[i]);
    gl::Uniform1i(at.stride, stride);
    if (mode != Shadow) gl::Uniform1f(at.height, 1 / s.height);
    gl::BindVertexArray(m.vao);
    gl::DrawElementsInstanced(gl::TRIANGLES, m.indices, gl::UNSIGNED_SHORT, nullptr, n);
    draws++; triangles += m.indices / 3 * n;
  }
  gl::BindVertexArray(0);
}

}  // namespace neo
