// Continuous procedural city/water/wind/battle ambient soundscape.
// Runs directly on the real-time audio thread with zero heap allocations.
#pragma once
#include <cstdint>

namespace neo {

struct AmbientConfig {
  float gain = 0.22f;
  float windGain = 0.38f;
  float cityGain = 0.34f;
  float waterGain = 0.42f;
  float battleGain = 0.36f;
};

struct AmbientState {
  float altitude = 0.f;  // 0 = street zoom, 1 = high strategic map view
  float urban = 0.5f;    // 0 = open park/water, 1 = dense buildings
  float water = 0.f;     // 0 = inland, 1 = over/beside river
  float battle = 0.f;    // 0 = calm, 1 = intense combat / collapses / kaiju
  float paused = 0.f;    // 0 = active, 1 = paused (softly ducks ambient)
};

class AmbientBed {
 public:
  AmbientBed() { reset(); }

  void reset();
  void setConfig(const AmbientConfig& cfg) { cfg_ = cfg; }
  const AmbientConfig& config() const { return cfg_; }

  // Mixes stereo ambient soundscape into `out` (interleaved stereo, `frames * 2`).
  // `sfxDuck` (0..1) gently ducks the bed when loud foreground SFX are active.
  void render(float* out, int frames, int sampleRate, const AmbientState& target, float sfxDuck);

 private:
  struct NoiseChan {
    uint32_t rng = 1u;
    float pink[3]{};
    float brown = 0.f;
    float windLow = 0.f, windBand = 0.f;
    float waterLow = 0.f, waterBand = 0.f;
    float cityLp = 0.f;
    float battleLp = 0.f;
    float crackleLp = 0.f;
  };

  AmbientConfig cfg_{};
  AmbientState cur_{};
  NoiseChan ch_[2]{};
  double lfoTime_ = 0.0;
  double sirenPhase_ = 0.0;
  float duckSmooth_ = 1.f;
};

}  // namespace neo
