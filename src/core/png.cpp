#include "core/png.h"
#include <algorithm>
#include <cstdio>
#include <vector>

namespace neo {
namespace {
uint32_t crc(const uint8_t* d, size_t n) {
  uint32_t c = ~0u;
  for (size_t i = 0; i < n; i++) { c ^= d[i]; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; }
  return ~c;
}
void be32(std::vector<uint8_t>& v, uint32_t x) { for (int s = 24; s >= 0; s -= 8) v.push_back(uint8_t(x >> s)); }
void chunk(FILE* f, const char* type, const std::vector<uint8_t>& body) {
  std::vector<uint8_t> v;
  be32(v, uint32_t(body.size()));
  for (int i = 0; i < 4; i++) v.push_back(uint8_t(type[i]));
  v.insert(v.end(), body.begin(), body.end());
  be32(v, crc(v.data() + 4, v.size() - 4));
  fwrite(v.data(), 1, v.size(), f);
}
}  // namespace

bool writePng(const std::string& path, int w, int h, const uint8_t* px) {
  FILE* f = fopen(path.c_str(), "wb");
  if (!f) return false;
  const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10};
  fwrite(sig, 1, 8, f);
  std::vector<uint8_t> ihdr;
  be32(ihdr, uint32_t(w)); be32(ihdr, uint32_t(h));
  for (uint8_t b : {8, 2, 0, 0, 0}) ihdr.push_back(b);
  chunk(f, "IHDR", ihdr);
  std::vector<uint8_t> raw;
  raw.reserve(size_t(w * 3 + 1) * size_t(h));
  for (int y = 0; y < h; y++) { raw.push_back(0); raw.insert(raw.end(), px + size_t(y) * w * 3, px + size_t(y + 1) * w * 3); }
  std::vector<uint8_t> z = {0x78, 1};
  uint32_t a = 1, b = 0;
  for (uint8_t c : raw) { a = (a + c) % 65521; b = (b + a) % 65521; }
  for (size_t i = 0; i < raw.size();) {
    size_t n = std::min<size_t>(65535, raw.size() - i);
    z.push_back(i + n == raw.size());
    z.push_back(uint8_t(n)); z.push_back(uint8_t(n >> 8)); z.push_back(uint8_t(~n)); z.push_back(uint8_t(~n >> 8));
    z.insert(z.end(), raw.begin() + long(i), raw.begin() + long(i + n));
    i += n;
  }
  be32(z, (b << 16) | a);
  chunk(f, "IDAT", z);
  chunk(f, "IEND", {});
  fclose(f);
  return true;
}
}  // namespace neo
