// Seeded randomness and noise. Never use rand() or std::random in the simulation: the same
// seed has to give the same city and the same battle on every machine.
#pragma once
#include <cstdint>
#include "core/math.h"

namespace neo {

inline uint32_t hash32(uint32_t x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
inline uint32_t hash2(int x, int y, uint32_t seed = 0) { return hash32(uint32_t(x) * 0x9E3779B1u ^ hash32(uint32_t(y) * 0x85EBCA77u ^ seed)); }
inline float hash2f(int x, int y, uint32_t seed = 0) { return (hash2(x, y, seed) >> 8) * (1.f / 16777216.f); }

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed = 1) : s(seed * 0x9E3779B97F4A7C15ull + 0x1234567ull) { next(); next(); }
  uint32_t next() { s = s * 6364136223846793005ull + 1442695040888963407ull; uint32_t x = uint32_t(((s >> 18) ^ s) >> 27); int r = int(s >> 59); return (x >> r) | (x << ((-r) & 31)); }
  float unit() { return (next() >> 8) * (1.f / 16777216.f); }               // [0,1)
  // Never call this twice among the arguments of one function: compilers differ on which goes first,
  // and every city after that differs too. Use named values, or braces, which go left to right.
  float range(float a, float b) { return a + (b - a) * unit(); }
  int range(int a, int b) { return a + int(next() % uint32_t(b - a + 1)); }  // inclusive
  bool chance(float p) { return unit() < p; }
  Vec3 inSphere() { for (;;) { Vec3 v{range(-1.f, 1.f), range(-1.f, 1.f), range(-1.f, 1.f)}; if (dot(v, v) <= 1) return v; } }
};

inline float valueNoise(float x, float y, uint32_t seed) {
  float fx = std::floor(x), fy = std::floor(y);
  int ix = int(fx), iy = int(fy);
  float tx = x - fx, ty = y - fy;
  tx = tx * tx * tx * (tx * (tx * 6 - 15) + 10); ty = ty * ty * ty * (ty * (ty * 6 - 15) + 10);
  return lerp(lerp(hash2f(ix, iy, seed), hash2f(ix + 1, iy, seed), tx), lerp(hash2f(ix, iy + 1, seed), hash2f(ix + 1, iy + 1, seed), tx), ty);
}
// Fractal noise in roughly [0,1].
inline float fbm(float x, float y, int octaves, uint32_t seed) {
  float sum = 0, amp = .5f, norm = 0;
  for (int i = 0; i < octaves; i++) { sum += amp * valueNoise(x, y, seed + uint32_t(i) * 101u); norm += amp; x = x * 2.03f + 17.1f; y = y * 2.03f - 9.2f; amp *= .5f; }
  return sum / norm;
}

}  // namespace neo
