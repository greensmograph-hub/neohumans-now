#include "audio/reverb.h"
#include <cstring>

namespace neo {

inline float CityReverb::Comb::tick(float in, float fb, float damp) {
  const float out = buf[idx];
  lp = out * (1.f - damp) + lp * damp;
  buf[idx] = in + lp * fb;
  if (++idx >= len) idx = 0;
  return out;
}

inline float CityReverb::Allpass::tick(float in) {
  const float delayed = buf[idx];
  const float out = -in + delayed;
  buf[idx] = in + delayed * 0.5f;
  if (++idx >= len) idx = 0;
  return out;
}

void CityReverb::clear() {
  for (int i = 0; i < kCombs; i++) {
    std::memset(combL_[i].buf, 0, sizeof(combL_[i].buf));
    std::memset(combR_[i].buf, 0, sizeof(combR_[i].buf));
    combL_[i].len = kCombLenL[i];
    combR_[i].len = kCombLenR[i];
    combL_[i].idx = combR_[i].idx = 0;
    combL_[i].lp = combR_[i].lp = 0.f;
  }
  for (int i = 0; i < kAllpass; i++) {
    std::memset(apL_[i].buf, 0, sizeof(apL_[i].buf));
    std::memset(apR_[i].buf, 0, sizeof(apR_[i].buf));
    apL_[i].len = kApLenL[i];
    apR_[i].len = kApLenR[i];
    apL_[i].idx = apR_[i].idx = 0;
  }
}

void CityReverb::process(const float* send, float* out, int frames, float wetGain) {
  if (!send || !out || frames <= 0) return;
  for (int i = 0; i < frames; i++) {
    // Cross-feed slightly so stereo echoes feel wide and cohesive.
    const float inL = (send[i * 2 + 0] * 0.72f + send[i * 2 + 1] * 0.28f) * 0.32f;
    const float inR = (send[i * 2 + 1] * 0.72f + send[i * 2 + 0] * 0.28f) * 0.32f;

    float sumL = 0.f, sumR = 0.f;
    for (int c = 0; c < kCombs; c++) {
      sumL += combL_[c].tick(inL, feedback_, damp_);
      sumR += combR_[c].tick(inR, feedback_, damp_);
    }
    for (int a = 0; a < kAllpass; a++) {
      sumL = apL_[a].tick(sumL);
      sumR = apR_[a].tick(sumR);
    }

    out[i * 2 + 0] += sumL * wetGain;
    out[i * 2 + 1] += sumR * wetGain;
  }
}

}  // namespace neo
