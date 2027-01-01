#include "audio/audio.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace neo {
namespace {

void parsePair(const DataBlock& b, const std::string& key, float& a, float& c) {
  auto l = b.list(key);
  if (l.size() >= 1) a = float(std::atof(l[0].c_str()));
  if (l.size() >= 2) c = float(std::atof(l[1].c_str()));
  else if (l.size() == 1) c = a;
}

Wave parseWave(const std::string& s) {
  if (s == "triangle") return Wave::Triangle;
  if (s == "saw") return Wave::Saw;
  if (s == "square") return Wave::Square;
  if (s == "noise") return Wave::Noise;
  if (s == "pink") return Wave::Pink;
  if (s == "brown") return Wave::Brown;
  if (s == "crackle") return Wave::Crackle;
  if (s == "metal") return Wave::Metal;
  if (s == "sample") return Wave::Sample;
  return Wave::Sine;
}

FilterType parseFilter(const std::string& s) {
  if (s == "lowpass") return FilterType::LowPass;
  if (s == "highpass") return FilterType::HighPass;
  if (s == "bandpass") return FilterType::BandPass;
  return FilterType::None;
}

}  // namespace

bool AudioEngine::load(const std::vector<DataBlock>& data, const std::string& assetDir, std::vector<std::string>& errors) {
  const bool wasRunning = running();
  stop();

  defs_.clear();
  byName_.clear();
  samples_.clear();
  lastPlayed_.clear();
  for (auto& v : voices_) v.active = false;
  reverb_.clear();
  ambient_.reset();
  qHead_.store(0, std::memory_order_relaxed);
  qTail_.store(0, std::memory_order_relaxed);
  activeVoices_.store(0, std::memory_order_relaxed);

  std::map<std::string, SoundLayer> layers;
  std::map<std::string, int> sampleCache;

  for (const auto& b : data) {
    if (b.type == "ambient") {
      AmbientConfig cfg;
      cfg.gain = b.num("gain", cfg.gain);
      cfg.windGain = b.num("wind", cfg.windGain);
      cfg.cityGain = b.num("city", cfg.cityGain);
      cfg.waterGain = b.num("water", cfg.waterGain);
      cfg.battleGain = b.num("battle", cfg.battleGain);
      ambient_.setConfig(cfg);
      reverb_.setRoom(b.num("reverb_decay", 0.78f), b.num("reverb_damp", 0.48f));
      reverbWet_ = clamp01(b.num("reverb_wet", 0.42f));
      continue;
    }
    if (b.type != "layer") continue;
    SoundLayer l;
    l.wave = parseWave(b.str("wave", "sine"));
    parsePair(b, "freq", l.freq, l.freqEnd);
    l.freqCurve = b.num("freq_curve", 1.f);
    l.fmFreq = b.num("fm_freq", 0.f);
    l.fmDepth = b.num("fm_depth", 0.f);
    l.delay = b.num("delay", 0.f);
    l.attack = b.num("attack", 0.004f);
    l.hold = b.num("hold", 0.f);
    l.decay = b.num("decay", 0.25f);
    l.gain = b.num("gain", 0.5f);
    l.filter = parseFilter(b.str("filter", "none"));
    parsePair(b, "cutoff", l.cutoff, l.cutoffEnd);
    l.resonance = b.num("resonance", 0.75f);
    l.drive = b.num("drive", 1.f);
    l.jitter = b.num("jitter", 0.05f);

    auto loadSampleFile = [&](const std::string& samplePath) -> int {
      auto it = sampleCache.find(samplePath);
      if (it != sampleCache.end()) return it->second;
      SoundBuffer buf;
      std::string err;
      const std::string full = assetDir.empty() ? samplePath : (assetDir + "/" + samplePath);
      if (loadWav(full, buf, err)) {
        const int idx = int(samples_.size());
        samples_.push_back(std::move(buf));
        sampleCache[samplePath] = idx;
        return idx;
      }
      errors.push_back(b.where + ": " + err);
      return -1;
    };

    std::vector<std::string> sampleList = b.list("samples");
    const std::string singleSample = b.str("sample");
    if (!singleSample.empty()) sampleList.insert(sampleList.begin(), singleSample);
    if (!sampleList.empty()) {
      l.wave = Wave::Sample;
      l.autoLength = !b.find("decay") && !b.find("hold");
      for (const auto& sp : sampleList) {
        if (l.sampleCount >= SoundLayer::kMaxSamples) break;
        const int idx = loadSampleFile(sp);
        if (idx >= 0) {
          l.sampleIndices[l.sampleCount++] = idx;
          if (l.sampleIndex < 0) l.sampleIndex = idx;
        }
      }
    }
    layers[b.id] = l;
  }

  for (const auto& b : data) {
    if (b.type != "sound") continue;
    SoundDef s;
    s.id = b.id;
    s.gain = b.num("gain", 1.f);
    parsePair(b, "pitch", s.pitchMin, s.pitchMax);
    s.radius = b.num("radius", 55.f);
    s.cooldown = b.num("cooldown", 0.03f);
    s.priority = b.integer("priority", 5);
    s.maxVoices = std::max(1, b.integer("max_voices", 6));

    for (const auto& lname : b.list("layers")) {
      auto it = layers.find(lname);
      if (it == layers.end()) {
        errors.push_back(b.where + ": unknown sound layer '" + lname + "'");
      } else {
        s.layers.push_back(it->second);
      }
    }
    if (s.layers.empty()) {
      errors.push_back(b.where + ": sound '" + b.id + "' has no layers");
      continue;
    }
    const int idx = int(defs_.size());
    byName_[s.id] = idx;
    defs_.push_back(std::move(s));
    lastPlayed_.push_back(-1e9);
  }

  if (wasRunning) {
    std::string err;
    start(err);
  }
  return errors.empty();
}

bool AudioEngine::start(std::string& error) {
  if (stream_) return true;
  stream_.reset(createAudioStream(kSampleRate, &AudioEngine::streamCallback, this, error));
  return stream_ != nullptr;
}

void AudioEngine::stop() {
  stream_.reset();
}

float AudioEngine::listenerAltitude(float zoom) {
  // Street close-up (zoom 20..30) -> ~3..6 m; default (zoom 10) -> ~12 m; map view (zoom 2) -> ~84 m.
  const float z = std::max(zoom, 1.5f);
  return std::clamp(180.f / z - 6.f, 2.5f, 95.f);
}

void AudioEngine::setListener(Vec3 focus, Vec3 right, float zoom) {
  listenerFocus_ = focus;
  const float len = length(right);
  listenerRight_ = len > 1e-4f ? (right * (1.f / len)) : Vec3{1, 0, 0};
  listenerZoom_ = std::max(zoom, 1.f);
}

void AudioEngine::setAmbient(const AmbientState& state) {
  ambAltitude_.store(clamp01(state.altitude), std::memory_order_relaxed);
  ambUrban_.store(clamp01(state.urban), std::memory_order_relaxed);
  ambWater_.store(clamp01(state.water), std::memory_order_relaxed);
  ambBattle_.store(clamp01(state.battle), std::memory_order_relaxed);
  ambPaused_.store(clamp01(state.paused), std::memory_order_relaxed);
}

void AudioEngine::push(const PlayCmd& cmd) {
  const uint32_t head = qHead_.load(std::memory_order_relaxed);
  const uint32_t next = (head + 1u) & kQueueMask;
  if (next == qTail_.load(std::memory_order_acquire)) return;
  queue_[head] = cmd;
  qHead_.store(next, std::memory_order_release);
}

void AudioEngine::play(const std::string& id, Vec3 pos, float intensity, float pitch, const SpatialParams& sp) {
  auto it = byName_.find(id);
  if (it == byName_.end()) return;
  const int idx = it->second;
  const SoundDef& def = defs_[size_t(idx)];

  const double now = stream_ ? timeSeconds() : virtualClock_;
  if (now - lastPlayed_[size_t(idx)] < double(def.cooldown)) return;

  // Virtual 3D ear rises above the focus point as the player zooms out.
  const float camAlt = listenerAltitude(listenerZoom_);
  const float altT = clamp01((camAlt - 12.f) / 72.f);  // 0 at street level, 1 at strategic map view
  const Vec3 ear = listenerFocus_ + Vec3{0.f, camAlt, 0.f};
  const Vec3 d3 = pos - ear;
  const Vec3 dFocus = pos - listenerFocus_;
  const float horizDist = std::sqrt(dFocus.x * dFocus.x + dFocus.z * dFocus.z);
  const float dist3D = std::sqrt(d3.x * d3.x + d3.y * d3.y + d3.z * d3.z);

  const float maxHear = def.radius * 2.4f + camAlt * 1.4f;
  if (dist3D > maxHear) return;

  const float occ = clamp01(sp.occlusion);
  const float enc = clamp01(sp.enclosure);

  // Perceptual 3D distance rolloff: loud & punchy up close, smoothly quieter as you pull away or zoom out.
  const float refDist = std::max(def.radius * 0.30f, 10.f);
  const float distRatio = dist3D / refDist;
  const float atten = 1.f / (1.f + std::pow(distRatio, 1.65f));
  const float zoomGain = lerp(1.12f, 0.38f, altT);
  const float occGain = lerp(1.f, 0.36f, occ);
  const float totalGain = def.gain * std::clamp(intensity, 0.05f, 3.f) * atten * zoomGain * occGain;
  if (totalGain < 0.006f) return;

  // True 3D angular stereo panning relative to the elevated ear:
  // vivid wide separation when zoomed in; cohesive city-scale stereo when zoomed out.
  const float pan = std::clamp((dot(d3, listenerRight_) / std::max(dist3D, 5.f)) * 1.25f, -0.95f, 0.95f);
  const float angle = (pan * 0.5f + 0.5f) * (kPi * 0.5f);

  // Interaural time difference (up to ~0.62 ms delay on the far ear).
  const int itd = int(std::lround(std::fabs(pan) * 27.f));
  const int itdL = pan > 0.f ? itd : 0;
  const int itdR = pan < 0.f ? itd : 0;

  // Combined 3D air absorption + zoom altitude muffling + voxel occlusion + far-ear head shadow.
  const float farT = clamp01((dist3D - 8.f) / std::max(def.radius * 1.35f, 35.f));
  const float airCutoff = lerp(22050.f, 1250.f, std::pow(farT, 1.35f));
  const float altCutoff = lerp(22050.f, 1550.f, std::pow(altT, 0.85f));
  const float occCutoff = lerp(22050.f, 700.f, occ);
  const float baseCutoff = std::min({airCutoff, altCutoff, occCutoff});
  const float shadowScale = lerp(1.f, 0.38f, std::fabs(pan));
  const float cutoffL = pan > 0.f ? (baseCutoff * shadowScale) : baseCutoff;
  const float cutoffR = pan < 0.f ? (baseCutoff * shadowScale) : baseCutoff;

  // Speed-of-sound propagation delay (driven mainly by horizontal distance + gentle altitude term).
  const float propDelay = std::clamp((horizDist + camAlt * 0.28f - 8.f) / kSoundSpeed, 0.f, 0.55f);

  // Subtle Doppler shift for moving sources.
  float doppler = 1.f;
  if (dist3D > 1.f && dot(sp.vel, sp.vel) > 0.25f) {
    const float radial = dot(sp.vel, d3 * (-1.f / dist3D));
    doppler = std::clamp(kSoundSpeed / std::max(kSoundSpeed - radial, 60.f), 0.75f, 1.32f);
  }

  // City reverb send: grows with distance, high-altitude diffusion, urban canyon enclosure, and occlusion.
  const float revSend = std::clamp(0.04f + farT * 0.42f + altT * 0.28f + enc * 0.38f + occ * 0.22f, 0.04f, 0.82f);

  const float randPitch = rng_.range(def.pitchMin, def.pitchMax);

  lastPlayed_[size_t(idx)] = now;
  playedCount_.fetch_add(1, std::memory_order_relaxed);

  PlayCmd cmd;
  cmd.type = PlayCmd::Play;
  cmd.defIndex = idx;
  cmd.spatial.gainL = totalGain * std::cos(angle);
  cmd.spatial.gainR = totalGain * std::sin(angle);
  cmd.spatial.pitch = std::clamp(pitch * randPitch * doppler, 0.35f, 3.f);
  cmd.spatial.cutoffL = cutoffL;
  cmd.spatial.cutoffR = cutoffR;
  cmd.spatial.propDelay = propDelay;
  cmd.spatial.reverbSend = revSend;
  cmd.spatial.itdL = itdL;
  cmd.spatial.itdR = itdR;
  cmd.seed = rng_.next();
  push(cmd);
}

void AudioEngine::playUi(const std::string& id, float gain, float pitch) {
  auto it = byName_.find(id);
  if (it == byName_.end()) return;
  const int idx = it->second;
  const SoundDef& def = defs_[size_t(idx)];

  const double now = stream_ ? timeSeconds() : virtualClock_;
  if (now - lastPlayed_[size_t(idx)] < double(def.cooldown)) return;
  lastPlayed_[size_t(idx)] = now;
  playedCount_.fetch_add(1, std::memory_order_relaxed);

  const float g = def.gain * std::clamp(gain, 0.f, 2.f) * 0.7071f;
  const float randPitch = rng_.range(def.pitchMin, def.pitchMax);

  PlayCmd cmd;
  cmd.type = PlayCmd::Play;
  cmd.defIndex = idx;
  cmd.spatial.gainL = g;
  cmd.spatial.gainR = g;
  cmd.spatial.pitch = std::clamp(pitch * randPitch, 0.5f, 2.5f);
  cmd.spatial.cutoffL = 22050.f;
  cmd.spatial.cutoffR = 22050.f;
  cmd.spatial.propDelay = 0.f;
  cmd.spatial.reverbSend = 0.f;
  cmd.seed = rng_.next();
  push(cmd);
}

void AudioEngine::stopAll() {
  PlayCmd cmd;
  cmd.type = PlayCmd::StopAll;
  push(cmd);
}

void AudioEngine::spawnSound(const PlayCmd& cmd, int sampleRate) {
  if (cmd.defIndex < 0 || cmd.defIndex >= int(defs_.size())) return;
  const SoundDef& def = defs_[size_t(cmd.defIndex)];

  const int maxLayerVoices = def.maxVoices * std::max(1, int(def.layers.size()));
  int sameCount = 0;
  for (int i = 0; i < kMaxVoices; i++) {
    if (voices_[i].active && voices_[i].defIndex == cmd.defIndex) sameCount++;
  }

  uint32_t seed = cmd.seed ? cmd.seed : 1u;
  for (const SoundLayer& layer : def.layers) {
    int slot = -1;
    if (sameCount >= maxLayerVoices) {
      double oldest = -1.0;
      for (int i = 0; i < kMaxVoices; i++) {
        if (voices_[i].active && voices_[i].defIndex == cmd.defIndex && voices_[i].time > oldest) {
          oldest = voices_[i].time;
          slot = i;
        }
      }
    } else {
      for (int i = 0; i < kMaxVoices; i++) {
        if (!voices_[i].active) { slot = i; break; }
      }
      if (slot < 0) {
        int bestPrio = def.priority;
        float bestScore = 1e9f;
        for (int i = 0; i < kMaxVoices; i++) {
          if (voices_[i].priority < bestPrio ||
              (voices_[i].priority == bestPrio && voices_[i].loudness() < bestScore)) {
            bestPrio = voices_[i].priority;
            bestScore = voices_[i].loudness();
            slot = i;
          }
        }
      } else {
        sameCount++;
      }
    }
    if (slot < 0) continue;

    seed = seed * 1664525u + 1013904223u;
    int pickIdx = layer.sampleIndex;
    if (layer.sampleCount > 1) {
      pickIdx = layer.sampleIndices[seed % uint32_t(layer.sampleCount)];
    }
    const SoundBuffer* buf = (pickIdx >= 0 && pickIdx < int(samples_.size()))
                                 ? &samples_[size_t(pickIdx)]
                                 : nullptr;
    voices_[slot].start(layer, buf, cmd.defIndex, def.priority, cmd.spatial, sampleRate, seed);
  }
}

void AudioEngine::consumeCommands(int sampleRate) {
  uint32_t tail = qTail_.load(std::memory_order_relaxed);
  const uint32_t head = qHead_.load(std::memory_order_acquire);
  while (tail != head) {
    const PlayCmd& cmd = queue_[tail];
    if (cmd.type == PlayCmd::StopAll) {
      for (auto& v : voices_) v.active = false;
      reverb_.clear();
    } else {
      spawnSound(cmd, sampleRate);
    }
    tail = (tail + 1u) & kQueueMask;
  }
  qTail_.store(tail, std::memory_order_release);
}

void AudioEngine::mix(float* out, int frames, int sampleRate) {
  if (!out || frames <= 0) return;
  std::fill_n(out, frames * 2, 0.f);
  consumeCommands(sampleRate);

  // Process in fixed stack blocks so we never heap-allocate the reverb send buffer.
  constexpr int kChunk = 512;
  float revSend[kChunk * 2];
  int live = 0;
  float sfxPeak = 0.f;

  int offset = 0;
  while (offset < frames) {
    const int n = std::min(kChunk, frames - offset);
    float* dst = out + offset * 2;
    std::fill_n(revSend, n * 2, 0.f);

    live = 0;
    for (int i = 0; i < kMaxVoices; i++) {
      if (voices_[i].active) {
        if (voices_[i].render(dst, revSend, n, sampleRate)) live++;
      }
    }

    // Track foreground SFX energy to gently duck the ambient bed during big blasts.
    for (int i = 0; i < n * 2; i++) sfxPeak = std::max(sfxPeak, std::fabs(dst[i]));

    // Add outdoor city reflections / reverb tail.
    reverb_.process(revSend, dst, n, reverbWet_);

    // Add continuous procedural city/water/wind/battle ambient bed.
    if (ambientEnabled_.load(std::memory_order_relaxed)) {
      AmbientState st;
      st.altitude = ambAltitude_.load(std::memory_order_relaxed);
      st.urban = ambUrban_.load(std::memory_order_relaxed);
      st.water = ambWater_.load(std::memory_order_relaxed);
      st.battle = ambBattle_.load(std::memory_order_relaxed);
      st.paused = ambPaused_.load(std::memory_order_relaxed);
      ambient_.render(dst, n, sampleRate, st, clamp01(sfxPeak));
    }

    offset += n;
  }
  activeVoices_.store(live, std::memory_order_relaxed);

  // Smooth master gain ramp + gentle DC blocker + soft limiter so dense fights stay punchy.
  const float targetGain = muted_.load(std::memory_order_relaxed) ? 0.f : volume_.load(std::memory_order_relaxed);
  constexpr float kDcR = 0.995f;
  for (int i = 0; i < frames; i++) {
    masterGain_ += (targetGain - masterGain_) * 0.004f;
    float l = out[i * 2 + 0] * masterGain_;
    float r = out[i * 2 + 1] * masterGain_;

    const float yl = l - dcInL_ + kDcR * dcOutL_;
    dcInL_ = l; dcOutL_ = yl;
    const float yr = r - dcInR_ + kDcR * dcOutR_;
    dcInR_ = r; dcOutR_ = yr;

    out[i * 2 + 0] = std::tanh(yl * 1.15f);
    out[i * 2 + 1] = std::tanh(yr * 1.15f);
  }
  virtualClock_ += double(frames) / double(sampleRate);
}

void AudioEngine::streamCallback(float* out, int frames, int sampleRate, void* user) {
  static_cast<AudioEngine*>(user)->mix(out, frames, sampleRate);
}

}  // namespace neo
