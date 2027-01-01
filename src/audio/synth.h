// Real-time procedural sound synthesizer voice. Zero heap allocations during rendering.
// Each [layer] in assets/data/sounds.txt maps to one SoundLayer; an active voice renders it
// with per-ear head-shadowing, interaural time difference (ITD), and reverb send.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "audio/wav.h"

namespace neo {

enum class Wave : uint8_t {
  Sine,
  Triangle,
  Saw,
  Square,
  Noise,    // white noise
  Pink,     // 1/f noise
  Brown,    // deep rumble noise
  Crackle,  // sparse impulses (electricity, sparks, rubble)
  Metal,    // inharmonic FM clang
  Sample,   // preloaded WAV buffer
};

enum class FilterType : uint8_t { None, LowPass, HighPass, BandPass };

struct SoundLayer {
  static constexpr int kMaxSamples = 8;
  Wave wave = Wave::Sine;
  float freq = 220.f;
  float freqEnd = 220.f;
  float freqCurve = 1.f;
  float fmFreq = 0.f;
  float fmDepth = 0.f;
  float delay = 0.f;
  float attack = 0.004f;
  float hold = 0.f;
  float decay = 0.25f;
  float gain = 0.5f;
  FilterType filter = FilterType::None;
  float cutoff = 2400.f;
  float cutoffEnd = 2400.f;
  float resonance = 0.75f;
  float drive = 1.f;
  float jitter = 0.05f;
  int sampleIndex = -1;
  int sampleIndices[kMaxSamples]{-1, -1, -1, -1, -1, -1, -1, -1};
  int sampleCount = 0;
  bool autoLength = false;  // for Wave::Sample: play full buffer length unless decay was set
};

struct SoundDef {
  std::string id;
  std::vector<SoundLayer> layers;
  float gain = 1.f;
  float pitchMin = 0.94f;
  float pitchMax = 1.06f;
  float radius = 55.f;
  float cooldown = 0.03f;
  int priority = 5;
  int maxVoices = 6;
};

struct VoiceSpatial {
  float gainL = 0.7071f;
  float gainR = 0.7071f;
  float pitch = 1.f;
  float cutoffL = 22050.f;     // per-ear air absorption + occlusion + head shadow
  float cutoffR = 22050.f;
  float propDelay = 0.f;       // speed-of-sound propagation delay in seconds
  float reverbSend = 0.f;      // 0..1 send level into city reverb bus
  int itdL = 0;                // interaural time delay in samples (0..31)
  int itdR = 0;
};

struct SynthVoice {
  static constexpr int kItdMask = 31;  // 32-sample ITD ring buffer (~0.72 ms @ 44.1 kHz)

  SoundLayer layer{};
  const SoundBuffer* sample = nullptr;
  int defIndex = -1;
  int priority = 5;
  float gainL = 0.f;
  float gainR = 0.f;
  float pitch = 1.f;
  float airCoeffL = 1.f;
  float airCoeffR = 1.f;
  float propDelay = 0.f;
  float reverbSend = 0.f;
  int itdL = 0;
  int itdR = 0;

  double time = 0.0;
  double phase = 0.0;
  double fmPhase = 0.0;
  double samplePos = 0.0;
  float svfLow = 0.f;
  float svfBand = 0.f;
  float airStateL = 0.f;
  float airStateR = 0.f;
  float itdBuf[kItdMask + 1]{};
  int itdWrite = 0;
  float pink[3]{};
  float brown = 0.f;
  uint32_t rng = 1u;
  bool active = false;

  void start(const SoundLayer& l, const SoundBuffer* buf, int soundIdx, int prio,
             const VoiceSpatial& sp, int sampleRate, uint32_t seed);
  // Mixes direct stereo into `out` and optional reverb send into `revOut`. Returns false when done.
  bool render(float* out, float* revOut, int frames, int sampleRate);
  float loudness() const { return (gainL + gainR) * layer.gain; }
};

}  // namespace neo
