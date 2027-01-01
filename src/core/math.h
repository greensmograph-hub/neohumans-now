// Small vector maths used everywhere. Metres, y up, right handed.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace neo {

constexpr float kPi = 3.14159265358979f;
constexpr float kTau = 2.f * kPi;

struct Vec2 { float x = 0, y = 0; };
struct Vec3 { float x = 0, y = 0, z = 0; };
struct Vec4 { float x = 0, y = 0, z = 0, w = 0; };
struct IVec2 { int x = 0, y = 0; bool operator==(const IVec2&) const = default; };
struct IVec3 { int x = 0, y = 0, z = 0; bool operator==(const IVec3&) const = default; };

inline Vec2 operator+(Vec2 a, Vec2 b) { return {a.x + b.x, a.y + b.y}; }
inline Vec2 operator-(Vec2 a, Vec2 b) { return {a.x - b.x, a.y - b.y}; }
inline Vec2 operator*(Vec2 a, float s) { return {a.x * s, a.y * s}; }
inline Vec2& operator+=(Vec2& a, Vec2 b) { a = a + b; return a; }
inline float dot(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }
inline float length(Vec2 a) { return std::sqrt(dot(a, a)); }
inline Vec2 normalize(Vec2 a) { float l = length(a); return l > 1e-6f ? a * (1.f / l) : Vec2{}; }

inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator-(Vec3 a) { return {-a.x, -a.y, -a.z}; }
inline Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline Vec3 operator*(Vec3 a, Vec3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
inline Vec3& operator+=(Vec3& a, Vec3 b) { a = a + b; return a; }
inline Vec3& operator-=(Vec3& a, Vec3 b) { a = a - b; return a; }
inline Vec3& operator*=(Vec3& a, float s) { a = a * s; return a; }
inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float length(Vec3 a) { return std::sqrt(dot(a, a)); }
inline Vec3 normalize(Vec3 a) { float l = length(a); return l > 1e-6f ? a * (1.f / l) : Vec3{}; }
inline Vec2 xz(Vec3 a) { return {a.x, a.z}; }
inline float distXZ(Vec3 a, Vec3 b) { return length(xz(a) - xz(b)); }

inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
inline Vec3 lerp(Vec3 a, Vec3 b, float t) { return a + (b - a) * t; }
inline float clamp01(float v) { return std::clamp(v, 0.f, 1.f); }
inline float smoothstep(float a, float b, float v) { float t = clamp01((v - a) / (b - a)); return t * t * (3 - 2 * t); }
inline float wrapAngle(float a) {
  while (a > kPi) a -= kTau;
  while (a < -kPi) a += kTau;
  return a;
}
// Heading convention: yaw 0 looks along +z, and yaw grows towards +x.
inline Vec3 yawDir(float yaw) { return {std::sin(yaw), 0, std::cos(yaw)}; }
inline float dirYaw(Vec3 d) { return std::atan2(d.x, d.z); }
inline float approach(float v, float target, float step) { return v < target ? std::min(v + step, target) : std::max(v - step, target); }

struct Quat { float x = 0, y = 0, z = 0, w = 1; };
inline Quat operator*(Quat a, Quat b) {
  return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
          a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
inline Quat axisAngle(Vec3 axis, float a) { axis = normalize(axis); float s = std::sin(a * .5f); return {axis.x * s, axis.y * s, axis.z * s, std::cos(a * .5f)}; }
inline Quat rotX(float a) { return {std::sin(a * .5f), 0, 0, std::cos(a * .5f)}; }
inline Quat rotY(float a) { return {0, std::sin(a * .5f), 0, std::cos(a * .5f)}; }
inline Quat rotZ(float a) { return {0, 0, std::sin(a * .5f), std::cos(a * .5f)}; }
inline Quat normalize(Quat q) { float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w); return {q.x / l, q.y / l, q.z / l, q.w / l}; }
inline Quat nlerp(Quat a, Quat b, float t) {
  float s = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0 ? -1.f : 1.f;
  return normalize(Quat{lerp(a.x, b.x * s, t), lerp(a.y, b.y * s, t), lerp(a.z, b.z * s, t), lerp(a.w, b.w * s, t)});
}
inline Vec3 rotate(Quat q, Vec3 v) { Vec3 u{q.x, q.y, q.z}; Vec3 t = cross(u, v) * 2.f; return v + t * q.w + cross(u, t); }
inline Quat fromTo(Vec3 a, Vec3 b) {
  a = normalize(a); b = normalize(b);
  float d = dot(a, b);
  if (d < -0.9999f) return axisAngle(std::fabs(a.x) < .9f ? cross(a, {1, 0, 0}) : cross(a, {0, 1, 0}), kPi);
  Vec3 c = cross(a, b);
  return normalize(Quat{c.x, c.y, c.z, 1 + d});
}

struct Mat4 {  // column major, as OpenGL wants it
  float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
};
inline Mat4 operator*(const Mat4& a, const Mat4& b) {
  Mat4 r;
  for (int c = 0; c < 4; c++)
    for (int i = 0; i < 4; i++)
      r.m[c * 4 + i] = a.m[i] * b.m[c * 4] + a.m[4 + i] * b.m[c * 4 + 1] + a.m[8 + i] * b.m[c * 4 + 2] + a.m[12 + i] * b.m[c * 4 + 3];
  return r;
}
inline Vec3 transform(const Mat4& a, Vec3 p) {
  return {a.m[0] * p.x + a.m[4] * p.y + a.m[8] * p.z + a.m[12], a.m[1] * p.x + a.m[5] * p.y + a.m[9] * p.z + a.m[13],
          a.m[2] * p.x + a.m[6] * p.y + a.m[10] * p.z + a.m[14]};
}
inline Mat4 makeTransform(Vec3 pos, Quat q, Vec3 scale = {1, 1, 1}) {
  Vec3 x = rotate(q, {scale.x, 0, 0}), y = rotate(q, {0, scale.y, 0}), z = rotate(q, {0, 0, scale.z});
  return {{x.x, x.y, x.z, 0, y.x, y.y, y.z, 0, z.x, z.y, z.z, 0, pos.x, pos.y, pos.z, 1}};
}
inline Mat4 translation(Vec3 p) { return makeTransform(p, {}); }
inline Mat4 ortho(float halfW, float halfH, float zn, float zf) {
  return {{1 / halfW, 0, 0, 0, 0, 1 / halfH, 0, 0, 0, 0, -2 / (zf - zn), 0, 0, 0, -(zf + zn) / (zf - zn), 1}};
}
inline Mat4 viewMatrix(Vec3 eye, Vec3 right, Vec3 up, Vec3 back) {
  return {{right.x, up.x, back.x, 0, right.y, up.y, back.y, 0, right.z, up.z, back.z, 0, -dot(right, eye), -dot(up, eye), -dot(back, eye), 1}};
}

struct Color { uint8_t r = 255, g = 255, b = 255, a = 255; };
inline Color rgb(uint32_t hex, uint8_t a = 255) { return {uint8_t(hex >> 16), uint8_t(hex >> 8), uint8_t(hex), a}; }
inline Color withAlpha(Color c, float a) { c.a = uint8_t(clamp01(a) * 255); return c; }
inline Color mix(Color a, Color b, float t) {
  return {uint8_t(lerp(a.r, b.r, t)), uint8_t(lerp(a.g, b.g, t)), uint8_t(lerp(a.b, b.b, t)), uint8_t(lerp(a.a, b.a, t))};
}
inline Vec3 toVec3(Color c) { return {c.r / 255.f, c.g / 255.f, c.b / 255.f}; }

}  // namespace neo
