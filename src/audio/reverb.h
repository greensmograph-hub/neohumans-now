// Zero-allocation stereo Schroeder/Freeverb-style city reverb bus.
// Fixed delay buffers; safe to run directly on the real-time audio callback thread.
#pragma once
#include <algorithm>
#include <cstdint>

namespace neo {

class CityReverb {
 public:
  CityReverb() { clear(); }

  void clear();
  // Adds wet stereo reflections from `send` into `out` (both interleaved stereo, `frames * 2`).
  void process(const float* send, float* out, int frames, float wetGain = 0.42f);

  void setRoom(float feedback, float damp) {
    feedback_ = std::clamp(feedback, 0.2f, 0.90f);
    damp_ = std::clamp(damp, 0.05f, 0.85f);
  }

 private:
  static constexpr int kCombs = 4;
  static constexpr int kAllpass = 2;
  static constexpr int kCombLenL[kCombs] = {1116, 1188, 1277, 1356};
  static constexpr int kCombLenR[kCombs] = {1139, 1211, 1300, 1379};
  static constexpr int kApLenL[kAllpass] = {225, 556};
  static constexpr int kApLenR[kAllpass] = {248, 579};
  static constexpr int kMaxComb = 1400;
  static constexpr int kMaxAp = 600;

  struct Comb {
    float buf[kMaxComb]{};
    int len = 1000;
    int idx = 0;
    float lp = 0.f;
    float tick(float in, float fb, float damp);
  };

  struct Allpass {
    float buf[kMaxAp]{};
    int len = 256;
    int idx = 0;
    float tick(float in);
  };

  Comb combL_[kCombs]{}, combR_[kCombs]{};
  Allpass apL_[kAllpass]{}, apR_[kAllpass]{};
  float feedback_ = 0.78f;
  float damp_ = 0.48f;
};

}  // namespace neo
