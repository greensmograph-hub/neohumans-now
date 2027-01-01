#include "audio/wav.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace neo {
namespace {

uint16_t u16(const uint8_t* p) { return uint16_t(p[0] | (uint16_t(p[1]) << 8)); }
uint32_t u32(const uint8_t* p) { return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24); }
void put16(FILE* f, uint16_t v) { uint8_t b[2] = {uint8_t(v), uint8_t(v >> 8)}; std::fwrite(b, 1, 2, f); }
void put32(FILE* f, uint32_t v) { uint8_t b[4] = {uint8_t(v), uint8_t(v >> 8), uint8_t(v >> 16), uint8_t(v >> 24)}; std::fwrite(b, 1, 4, f); }

}  // namespace

bool loadWav(const std::string& path, SoundBuffer& out, std::string& error) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) { error = "cannot open " + path; return false; }
  std::fseek(f, 0, SEEK_END);
  const long sz = std::ftell(f);
  std::fseek(f, 0, SEEK_SET);
  if (sz < 44) { std::fclose(f); error = "wav too small: " + path; return false; }
  std::vector<uint8_t> raw(static_cast<size_t>(sz));
  if (std::fread(raw.data(), 1, raw.size(), f) != raw.size()) { std::fclose(f); error = "read failed: " + path; return false; }
  std::fclose(f);

  if (std::memcmp(raw.data(), "RIFF", 4) != 0 || std::memcmp(raw.data() + 8, "WAVE", 4) != 0) {
    error = "not a RIFF/WAVE file: " + path;
    return false;
  }

  uint16_t fmt = 0, ch = 0, bits = 0;
  uint32_t rate = 0;
  const uint8_t* dataPtr = nullptr;
  uint32_t dataSize = 0;

  size_t off = 12;
  while (off + 8 <= raw.size()) {
    const uint8_t* id = raw.data() + off;
    const uint32_t len = u32(id + 4);
    off += 8;
    if (off + len > raw.size()) break;
    if (std::memcmp(id, "fmt ", 4) == 0 && len >= 16) {
      fmt = u16(raw.data() + off);
      ch = u16(raw.data() + off + 2);
      rate = u32(raw.data() + off + 4);
      bits = u16(raw.data() + off + 14);
    } else if (std::memcmp(id, "data", 4) == 0) {
      dataPtr = raw.data() + off;
      dataSize = len;
    }
    off += len + (len & 1u);
  }

  if (!dataPtr || ch < 1 || ch > 2 || rate < 8000 || (fmt != 1 && fmt != 3)) {
    error = "unsupported wav format: " + path;
    return false;
  }

  const int bytesPerSample = bits / 8;
  if ((fmt == 1 && bits != 8 && bits != 16 && bits != 24) || (fmt == 3 && bits != 32)) {
    error = "unsupported wav bit depth: " + path;
    return false;
  }

  const size_t totalSamples = dataSize / size_t(bytesPerSample);
  out.samples.resize(totalSamples);
  out.channels = int(ch);
  out.sampleRate = int(rate);

  for (size_t i = 0; i < totalSamples; i++) {
    const uint8_t* p = dataPtr + i * size_t(bytesPerSample);
    float v = 0;
    if (fmt == 1 && bits == 8) {
      v = (float(p[0]) - 128.f) / 128.f;
    } else if (fmt == 1 && bits == 16) {
      v = float(int16_t(u16(p))) / 32768.f;
    } else if (fmt == 1 && bits == 24) {
      int32_t s = int32_t(p[0]) | (int32_t(p[1]) << 8) | (int32_t(p[2]) << 16);
      if (s & 0x800000) s |= ~0xFFFFFF;
      v = float(s) / 8388608.f;
    } else if (fmt == 3 && bits == 32) {
      std::memcpy(&v, p, 4);
    }
    out.samples[i] = std::clamp(v, -1.f, 1.f);
  }
  return true;
}

bool writeWav(const std::string& path, const float* interleaved, int frames, int channels, int sampleRate) {
  if (!interleaved || frames <= 0 || channels < 1 || channels > 2 || sampleRate < 8000) return false;
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  const uint32_t dataBytes = uint32_t(frames * channels * 2);
  std::fwrite("RIFF", 1, 4, f);
  put32(f, 36 + dataBytes);
  std::fwrite("WAVEfmt ", 1, 8, f);
  put32(f, 16);
  put16(f, 1);  // PCM
  put16(f, uint16_t(channels));
  put32(f, uint32_t(sampleRate));
  put32(f, uint32_t(sampleRate * channels * 2));
  put16(f, uint16_t(channels * 2));
  put16(f, 16);
  std::fwrite("data", 1, 4, f);
  put32(f, dataBytes);
  for (int i = 0; i < frames * channels; i++) {
    const float s = std::clamp(interleaved[i], -1.f, 1.f);
    put16(f, uint16_t(int16_t(std::lround(s * 32767.f))));
  }
  std::fclose(f);
  return true;
}

}  // namespace neo
