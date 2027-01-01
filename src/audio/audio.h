// Data-driven spatial sound effects & ambient engine.
// Sound recipes and ambient tuning live in assets/data/sounds.txt; real-time mixing runs on the
// audio callback thread using a lock-free command queue, fixed voice pool, stereo reverb bus,
// and procedural ambient bed. Works offline via mix() for tests.
#pragma once
#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "audio/ambient.h"
#include "audio/reverb.h"
#include "audio/synth.h"
#include "core/datafile.h"
#include "core/math.h"
#include "core/random.h"
#include "platform/platform.h"

namespace neo {

struct SpatialParams {
  float occlusion = 0.f;  // 0 = clear line of sight, 1 = blocked by solid buildings/terrain
  float enclosure = 0.f;  // 0 = open sky/river, 1 = tight urban canyon (more city reverb)
  Vec3 vel{};             // optional source velocity for subtle Doppler pitch shift
};

class AudioEngine {
 public:
  static constexpr int kSampleRate = 44100;
  static constexpr int kMaxVoices = 64;
  static constexpr uint32_t kQueueMask = 127;  // 128-slot SPSC ring buffer
  static constexpr float kSoundSpeed = 220.f;  // gameplay-tuned speed of sound (m/s)

  AudioEngine() = default;
  ~AudioEngine() { stop(); }
  AudioEngine(const AudioEngine&) = delete;
  AudioEngine& operator=(const AudioEngine&) = delete;

  // Parses [layer], [sound], and optional [ambient] blocks from assets/data/sounds.txt.
  bool load(const std::vector<DataBlock>& data, const std::string& assetDir, std::vector<std::string>& errors);

  // Starts/stops OS audio playback. Safe to skip in headless/test mode; mix() still works offline.
  bool start(std::string& error);
  void stop();
  bool running() const { return stream_ != nullptr; }

  bool hasSound(const std::string& id) const { return byName_.count(id) > 0; }
  size_t soundCount() const { return defs_.size(); }

  // Updates the camera-aligned 3D listener (world focus point, camera right axis, current zoom).
  void setListener(Vec3 focus, Vec3 right, float zoom);
  // Virtual ear altitude (metres above focus) derived from zoom.
  static float listenerAltitude(float zoom);
  // Updates the continuous ambient soundscape parameters (safe to call every frame).
  void setAmbient(const AmbientState& state);
  void setAmbientEnabled(bool on) { ambientEnabled_.store(on, std::memory_order_relaxed); }
  bool ambientEnabled() const { return ambientEnabled_.load(std::memory_order_relaxed); }

  // Plays a 3D spatialized world sound (intensity scales loudness; pitch multiplies base pitch).
  void play(const std::string& id, Vec3 pos, float intensity = 1.f, float pitch = 1.f,
            const SpatialParams& sp = {});
  // Plays a centered non-spatial UI/feedback sound.
  void playUi(const std::string& id, float gain = 1.f, float pitch = 1.f);
  void stopAll();

  void setVolume(float v) { volume_.store(clamp01(v), std::memory_order_relaxed); }
  float volume() const { return volume_.load(std::memory_order_relaxed); }
  void setMuted(bool m) { muted_.store(m, std::memory_order_relaxed); }
  bool muted() const { return muted_.load(std::memory_order_relaxed); }

  // Renders interleaved stereo float32 frames into `out`. Called by the OS audio stream or tests.
  void mix(float* out, int frames, int sampleRate = kSampleRate);

  int activeVoices() const { return activeVoices_.load(std::memory_order_relaxed); }
  uint64_t playedCount() const { return playedCount_.load(std::memory_order_relaxed); }

 private:
  struct PlayCmd {
    enum Type : uint8_t { Play, StopAll } type = Play;
    int defIndex = -1;
    VoiceSpatial spatial{};
    uint32_t seed = 1u;
  };

  void push(const PlayCmd& cmd);
  void consumeCommands(int sampleRate);
  void spawnSound(const PlayCmd& cmd, int sampleRate);
  static void streamCallback(float* out, int frames, int sampleRate, void* user);

  std::vector<SoundDef> defs_;
  std::map<std::string, int> byName_;
  std::vector<SoundBuffer> samples_;
  std::vector<double> lastPlayed_;

  Vec3 listenerFocus_{};
  Vec3 listenerRight_{1, 0, 0};
  float listenerZoom_ = 10.f;
  double virtualClock_ = 0.0;
  Rng rng_{0x534f554eu};

  PlayCmd queue_[kQueueMask + 1]{};
  std::atomic<uint32_t> qHead_{0};
  std::atomic<uint32_t> qTail_{0};

  SynthVoice voices_[kMaxVoices]{};
  CityReverb reverb_;
  AmbientBed ambient_;
  float reverbWet_ = 0.42f;
  float masterGain_ = 0.8f;
  float dcInL_ = 0.f, dcOutL_ = 0.f, dcInR_ = 0.f, dcOutR_ = 0.f;

  // Lock-free atomic ambient state snapshot updated by the client thread.
  std::atomic<float> ambAltitude_{0.f};
  std::atomic<float> ambUrban_{0.5f};
  std::atomic<float> ambWater_{0.f};
  std::atomic<float> ambBattle_{0.f};
  std::atomic<float> ambPaused_{0.f};
  std::atomic<bool> ambientEnabled_{true};

  std::atomic<float> volume_{0.8f};
  std::atomic<bool> muted_{false};
  std::atomic<int> activeVoices_{0};
  std::atomic<uint64_t> playedCount_{0};

  std::unique_ptr<AudioStream> stream_;
};

}  // namespace neo
