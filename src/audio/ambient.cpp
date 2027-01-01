#include "audio/ambient.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include "core/math.h"

namespace neo {
namespace {

inline uint32_t xorshift32(uint32_t& s) {
  s ^= s << 13;
  s ^= s >> 17;
  s ^= s << 5;
  return s;
}

inline float randSigned(uint32_t& s) {
  return float(int32_t(xorshift32(s))) * (1.f / 2147483648.f);
}

inline float randUnit(uint32_t& s) {
  return float(xorshift32(s) & 0xFFFFFFu) * (1.f / 16777216.f);
}

inline float svfBand(float in, float fc, float res, int sr, float& low, float& band) {
  const float f = std::min(2.f * std::sin(kPi * std::clamp(fc, 40.f, float(sr) * 0.36f) / float(sr)), 0.90f);
  const float q = 1.f / std::clamp(res, 0.5f, 4.f);
  const float hp = in - low - q * band;
  band = std::clamp(band + f * hp, -3.f, 3.f);
  low = std::clamp(low + f * band, -3.f, 3.f);
  return band;
}

}  // namespace

void AmbientBed::reset() {
  std::memset(ch_, 0, sizeof(ch_));
  ch_[0].rng = 0x12345678u;
  ch_[1].rng = 0x87654321u;
  cur_ = {};
  lfoTime_ = 0.0;
  sirenPhase_ = 0.0;
  duckSmooth_ = 1.f;
}

void AmbientBed::render(float* out, int frames, int sampleRate, const AmbientState& target, float sfxDuck) {
  if (!out || frames <= 0 || cfg_.gain <= 0.0005f) return;
  const double dt = 1.0 / double(sampleRate);
  const float cityLpC = 1.f - std::exp(-kTau * 175.f / float(sampleRate));
  const float battleLpC = 1.f - std::exp(-kTau * 105.f / float(sampleRate));
  const float crackleLpC = 1.f - std::exp(-kTau * 1600.f / float(sampleRate));

  const float wantDuck = std::clamp(1.f - sfxDuck * 0.45f, 0.45f, 1.f);

  for (int i = 0; i < frames; i++) {
    // Smooth state transitions (~0.3 s time constant) so camera moves never click or jump.
    constexpr float kSmooth = 0.00018f;
    cur_.altitude += (clamp01(target.altitude) - cur_.altitude) * kSmooth;
    cur_.urban += (clamp01(target.urban) - cur_.urban) * kSmooth;
    cur_.water += (clamp01(target.water) - cur_.water) * kSmooth;
    cur_.battle += (clamp01(target.battle) - cur_.battle) * kSmooth;
    cur_.paused += (clamp01(target.paused) - cur_.paused) * 0.001f;
    duckSmooth_ += (wantDuck - duckSmooth_) * 0.0006f;

    lfoTime_ += dt;
    const float t = float(lfoTime_);

    // Slow wind gusts (slightly different phase per ear for natural stereo movement).
    const float gustL = 0.5f + 0.5f * std::sin(t * 0.31f + 0.4f * std::sin(t * 0.13f));
    const float gustR = 0.5f + 0.5f * std::sin(t * 0.27f + 1.7f + 0.4f * std::sin(t * 0.17f));
    const float windFcL = lerp(260.f, 680.f, cur_.altitude) + gustL * lerp(220.f, 520.f, cur_.altitude);
    const float windFcR = lerp(280.f, 720.f, cur_.altitude) + gustR * lerp(220.f, 520.f, cur_.altitude);
    const float windLevel = cfg_.windGain * lerp(0.32f, 1.0f, cur_.altitude) * (0.72f + 0.28f * (gustL + gustR) * 0.5f);

    // Urban bed fades slightly at high altitude and scales with downtown density.
    const float cityLevel = cfg_.cityGain * cur_.urban * lerp(1.0f, 0.35f, cur_.altitude);

    // River water rush fades with altitude.
    const float waterLevel = cfg_.waterGain * cur_.water * lerp(1.0f, 0.25f, cur_.altitude);
    const float waterFcL = 950.f + 380.f * std::sin(t * 0.43f);
    const float waterFcR = 1020.f + 380.f * std::sin(t * 0.39f + 2.1f);

    // Distant battle bed: low chaos rumble + distant fire crackle + very faint far siren.
    const float battleLevel = cfg_.battleGain * cur_.battle;
    float siren = 0.f;
    if (cur_.battle > 0.22f) {
      const float sirenWindow = smoothstep(0.22f, 0.75f, cur_.battle) * (0.5f + 0.5f * std::sin(t * 0.22f));
      const float sirenHz = 610.f + 170.f * std::sin(t * 1.45f);
      sirenPhase_ += double(sirenHz) * dt;
      if (sirenPhase_ >= 1.0) sirenPhase_ -= std::floor(sirenPhase_);
      siren = std::sin(float(sirenPhase_) * kTau) * sirenWindow * 0.045f;
    }

    const float masterScale = cfg_.gain * duckSmooth_ * lerp(1.f, 0.45f, cur_.paused);

    for (int c = 0; c < 2; c++) {
      NoiseChan& n = ch_[c];
      const float w = randSigned(n.rng);
      n.pink[0] = 0.99765f * n.pink[0] + w * 0.0990460f;
      n.pink[1] = 0.96300f * n.pink[1] + w * 0.2965164f;
      n.pink[2] = 0.57000f * n.pink[2] + w * 1.0526913f;
      const float pink = (n.pink[0] + n.pink[1] + n.pink[2] + w * 0.1848f) * 0.22f;
      n.brown = std::clamp(n.brown * 0.986f + w * 0.11f, -1.f, 1.f);

      float sig = 0.f;

      // 1. Wind layer.
      if (windLevel > 0.001f) {
        const float fc = (c == 0) ? windFcL : windFcR;
        sig += svfBand(pink, fc, 1.35f, sampleRate, n.windLow, n.windBand) * windLevel;
      }

      // 2. Urban hum & distant traffic bed.
      if (cityLevel > 0.001f) {
        n.cityLp += cityLpC * (n.brown * 1.4f - n.cityLp);
        sig += n.cityLp * cityLevel;
      }

      // 3. River / water ambience.
      if (waterLevel > 0.001f) {
        const float fc = (c == 0) ? waterFcL : waterFcR;
        const float rush = svfBand(pink * 0.7f + w * 0.22f, fc, 0.85f, sampleRate, n.waterLow, n.waterBand);
        sig += rush * waterLevel;
      }

      // 4. Battle tension: distant sub-rumble + faint embers + far siren.
      if (battleLevel > 0.001f) {
        n.battleLp += battleLpC * (n.brown * 1.9f - n.battleLp);
        const float ember = (randUnit(n.rng) < 0.0015f * cur_.battle) ? randSigned(n.rng) * 0.9f : 0.f;
        n.crackleLp += crackleLpC * (ember - n.crackleLp);
        const float sirenPan = (c == 0) ? 0.65f : 0.35f;
        sig += (n.battleLp * 0.85f + n.crackleLp * 0.45f + siren * sirenPan) * battleLevel;
      }

      out[i * 2 + c] += sig * masterScale;
    }
  }
}

}  // namespace neo
