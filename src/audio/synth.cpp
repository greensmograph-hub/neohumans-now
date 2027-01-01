#include "audio/synth.h"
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

inline float sweepExp(float a, float b, float t, float curve) {
  const float u = std::pow(clamp01(t), std::max(curve, 0.1f));
  if (a > 1.f && b > 1.f) return a * std::pow(b / a, u);
  return lerp(a, b, u);
}

inline float onePoleCoeff(float cutoffHz, int sampleRate) {
  if (cutoffHz >= float(sampleRate) * 0.42f) return 1.f;
  const float fc = std::clamp(cutoffHz, 220.f, float(sampleRate) * 0.42f);
  return 1.f - std::exp(-kTau * fc / float(sampleRate));
}

}  // namespace

void SynthVoice::start(const SoundLayer& l, const SoundBuffer* buf, int soundIdx, int prio,
                       const VoiceSpatial& sp, int sampleRate, uint32_t seed) {
  layer = l;
  sample = buf;
  defIndex = soundIdx;
  priority = prio;
  gainL = sp.gainL;
  gainR = sp.gainR;
  propDelay = std::max(0.f, sp.propDelay);
  reverbSend = clamp01(sp.reverbSend);
  itdL = std::clamp(sp.itdL, 0, kItdMask);
  itdR = std::clamp(sp.itdR, 0, kItdMask);

  rng = seed ? seed : 0x9e3779b9u;
  const float jit = l.jitter > 0.f ? (1.f + randSigned(rng) * l.jitter) : 1.f;
  pitch = std::clamp(sp.pitch * jit, 0.25f, 4.f);

  airCoeffL = onePoleCoeff(sp.cutoffL, sampleRate);
  airCoeffR = onePoleCoeff(sp.cutoffR, sampleRate);

  time = 0.0;
  phase = 0.0;
  fmPhase = 0.0;
  samplePos = 0.0;
  svfLow = 0.f;
  svfBand = 0.f;
  airStateL = 0.f;
  airStateR = 0.f;
  std::memset(itdBuf, 0, sizeof(itdBuf));
  itdWrite = 0;
  pink[0] = pink[1] = pink[2] = 0.f;
  brown = 0.f;
  active = true;
}

bool SynthVoice::render(float* out, float* revOut, int frames, int sampleRate) {
  if (!active) return false;
  const double dt = 1.0 / double(sampleRate);
  const float attack = std::max(layer.attack, 0.0005f);
  float hold = std::max(layer.hold, 0.f);
  float decay = std::max(layer.decay, 0.002f);

  const double sampleRateRatio = (layer.wave == Wave::Sample && sample && sample->sampleRate > 0)
                                     ? (double(sample->sampleRate) / double(sampleRate)) * double(pitch)
                                     : 0.0;
  if (layer.wave == Wave::Sample && layer.autoLength && sample && sample->frames() > 0 && sampleRateRatio > 1e-6) {
    const float naturalDur = float(double(sample->frames()) / (double(sample->sampleRate) * double(pitch)));
    decay = std::min(0.025f, naturalDur * 0.2f);
    hold = std::max(0.f, naturalDur - attack - decay);
  }
  const double startDelay = double(layer.delay) + double(propDelay);
  const double itdTail = double(std::max(itdL, itdR)) * dt;
  const double totalDur = startDelay + double(attack + hold + decay) + itdTail;

  for (int i = 0; i < frames; i++) {
    const double t = time;
    time += dt;
    if (t < startDelay) continue;

    const float localT = float(t - startDelay);
    const float dur = attack + hold + decay;
    float s = 0.f;

    if (localT < dur) {
      // Smooth AHD envelope with natural exponential decay tail.
      float env = 1.f;
      if (localT < attack) {
        env = localT / attack;
      } else if (localT < attack + hold) {
        env = 1.f;
      } else {
        const float u = (localT - attack - hold) / decay;
        const float e = std::exp(-5.0f * u);
        env = std::max(0.f, (e - 0.00673795f) / (1.f - 0.00673795f));
      }

      const float normT = clamp01(localT / dur);
      float freq = sweepExp(layer.freq, layer.freqEnd, normT, layer.freqCurve) * pitch;

      float sig = 0.f;
      if (layer.wave == Wave::Sample) {
        if (!sample || sample->frames() <= 0) { active = false; return false; }
        const int f0 = int(samplePos);
        if (f0 < sample->frames() - 1) {
          const float frac = float(samplePos - double(f0));
          const int ch = sample->channels;
          const float a = sample->samples[size_t(f0 * ch)];
          const float b = sample->samples[size_t((f0 + 1) * ch)];
          sig = lerp(a, b, frac);
          samplePos += sampleRateRatio;
        }
      } else {
        if (layer.fmDepth > 0.f && layer.fmFreq > 0.f) {
          fmPhase += double(layer.fmFreq * pitch) * dt;
          if (fmPhase >= 1.0) fmPhase -= std::floor(fmPhase);
          freq += std::sin(float(fmPhase) * kTau) * layer.fmDepth * pitch;
        }
        freq = std::clamp(freq, 12.f, float(sampleRate) * 0.45f);
        phase += double(freq) * dt;
        if (phase >= 1.0) phase -= std::floor(phase);
        const float p = float(phase);

        switch (layer.wave) {
          case Wave::Sine:
            sig = std::sin(p * kTau);
            break;
          case Wave::Triangle:
            sig = 1.f - 4.f * std::fabs(p - 0.5f);
            break;
          case Wave::Saw:
            sig = 2.f * p - 1.f;
            break;
          case Wave::Square:
            sig = p < 0.5f ? 1.f : -1.f;
            break;
          case Wave::Noise:
            sig = randSigned(rng);
            break;
          case Wave::Pink: {
            const float w = randSigned(rng);
            pink[0] = 0.99765f * pink[0] + w * 0.0990460f;
            pink[1] = 0.96300f * pink[1] + w * 0.2965164f;
            pink[2] = 0.57000f * pink[2] + w * 1.0526913f;
            sig = (pink[0] + pink[1] + pink[2] + w * 0.1848f) * 0.22f;
            break;
          }
          case Wave::Brown: {
            brown = std::clamp(brown * 0.985f + randSigned(rng) * 0.12f, -1.f, 1.f);
            sig = brown * 1.8f;
            break;
          }
          case Wave::Crackle: {
            const float prob = std::clamp(freq / float(sampleRate), 0.0005f, 0.25f);
            sig = randUnit(rng) < prob ? randSigned(rng) * 2.2f : randSigned(rng) * 0.08f;
            break;
          }
          case Wave::Metal: {
            const float a1 = std::sin(p * kTau);
            const float a2 = std::sin(float(t * double(freq) * 2.756) * kTau);
            const float a3 = std::sin(float(t * double(freq) * 5.404) * kTau);
            sig = (a1 * 0.5f + a2 * 0.35f + a3 * 0.25f) * (0.7f + 0.3f * randSigned(rng));
            break;
          }
          case Wave::Sample:
            break;
        }
      }

      if (layer.filter != FilterType::None) {
        const float fc = std::clamp(sweepExp(layer.cutoff, layer.cutoffEnd, normT, 1.f), 40.f, float(sampleRate) * 0.38f);
        const float f = std::min(2.f * std::sin(kPi * fc / float(sampleRate)), 0.92f);
        const float q = 1.f / std::clamp(layer.resonance, 0.5f, 6.f);
        const float hp = sig - svfLow - q * svfBand;
        svfBand = std::clamp(svfBand + f * hp, -4.f, 4.f);
        svfLow = std::clamp(svfLow + f * svfBand, -4.f, 4.f);
        if (layer.filter == FilterType::LowPass) sig = svfLow;
        else if (layer.filter == FilterType::HighPass) sig = hp;
        else sig = svfBand;
      }

      if (layer.drive > 1.01f) {
        sig = std::tanh(sig * layer.drive) / std::tanh(layer.drive);
      }

      s = sig * env * layer.gain;
    } else if (t >= totalDur) {
      active = false;
      return false;
    }

    // Interaural time difference (ITD) ring buffer.
    itdBuf[itdWrite] = s;
    float sL = itdBuf[(itdWrite - itdL) & kItdMask];
    float sR = itdBuf[(itdWrite - itdR) & kItdMask];
    itdWrite = (itdWrite + 1) & kItdMask;

    // Per-ear distance air absorption + occlusion + head-shadow low-pass.
    if (airCoeffL < 0.999f) {
      airStateL += airCoeffL * (sL - airStateL);
      sL = airStateL;
    }
    if (airCoeffR < 0.999f) {
      airStateR += airCoeffR * (sR - airStateR);
      sR = airStateR;
    }

    const float outL = sL * gainL;
    const float outR = sR * gainR;
    out[i * 2 + 0] += outL;
    out[i * 2 + 1] += outR;
    if (revOut && reverbSend > 0.001f) {
      revOut[i * 2 + 0] += outL * reverbSend;
      revOut[i * 2 + 1] += outR * reverbSend;
    }
  }

  if (time >= totalDur) {
    active = false;
    return false;
  }
  return true;
}

}  // namespace neo
