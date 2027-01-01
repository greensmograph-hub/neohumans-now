#include "check.h"
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <vector>
#include "audio/audio.h"
#include "audio/wav.h"
#include "core/datafile.h"

using namespace neo;
namespace fs = std::filesystem;

namespace {
float rmsChannel(const std::vector<float>& stereo, int ch) {
  double sum = 0.0;
  const size_t frames = stereo.size() / 2;
  for (size_t i = 0; i < frames; i++) {
    const double s = stereo[i * 2 + size_t(ch)];
    sum += s * s;
  }
  return frames > 0 ? float(std::sqrt(sum / double(frames))) : 0.f;
}
}  // namespace

TEST(audio_loads_sounds_data) {
  const std::string assets = (fs::path(NEO_SOURCE_DIR) / "assets").string();
  std::vector<std::string> errors;
  auto data = loadData(assets + "/data/sounds.txt", errors);
  CHECK(errors.empty());

  AudioEngine audio;
  CHECK(audio.load(data, assets, errors));
  CHECK(errors.empty());
  CHECK(audio.soundCount() >= 25);

  const char* required[] = {
      "fire", "rocket", "energy", "lightning", "beam", "wind",
      "muzzle_bullet", "muzzle_rocket", "muzzle_energy", "muzzle_lightning",
      "impact", "thud", "slash", "whoosh", "launch", "footfall", "splash",
      "wall_break", "collapse", "prop_wood", "prop_metal", "prop_car_boom",
      "heal", "shield", "spark", "roar", "down",
      "alert_curious", "alert_spotted",
      "ui_select", "ui_order_move", "ui_order_attack", "ui_power", "ui_pause", "ui_banner",
      "ice", "fire_hit", "malfunction", "mech_step", "teleport", "beast_down",
      "shotgun", "heavy_gun", "reload", "beam_charge", "tech_on", "crit_hit", "leap",
      "fire_whoosh", "mystic_cast", "circuit_zap",
      "beast_growl", "beast_grunt", "beast_hiss", "beast_snarl", "beast_croak"};
  for (const char* id : required) CHECK(audio.hasSound(id));
}

TEST(audio_spatial_panning_and_attenuation) {
  const std::string assets = (fs::path(NEO_SOURCE_DIR) / "assets").string();
  std::vector<std::string> errors;
  AudioEngine audio;
  CHECK(audio.load(loadData(assets + "/data/sounds.txt", errors), assets, errors));
  audio.setAmbientEnabled(false);
  audio.setListener({0, 0, 0}, {1, 0, 0}, 10.f);

  // Sound to the right should be louder in the right channel (buffer covers propagation delay).
  audio.play("fire", {25, 0, 0}, 1.f);
  std::vector<float> buf(16384 * 2, 0.f);
  audio.mix(buf.data(), 16384);
  const float rL = rmsChannel(buf, 0), rR = rmsChannel(buf, 1);
  CHECK(rR > rL * 1.3f);
  CHECK(rR > 0.01f);

  // Near vs far attenuation.
  audio.stopAll();
  std::vector<float> flush(4096 * 2, 0.f);
  audio.mix(flush.data(), 4096);

  audio.play("fire", {10, 0, 0}, 1.f);
  std::vector<float> nearBuf(22050 * 2, 0.f);
  audio.mix(nearBuf.data(), 22050);
  const float nearRms = rmsChannel(nearBuf, 0) + rmsChannel(nearBuf, 1);

  audio.stopAll();
  audio.mix(flush.data(), 4096);

  audio.play("fire", {70, 0, 0}, 1.f);
  std::vector<float> farBuf(22050 * 2, 0.f);
  audio.mix(farBuf.data(), 22050);
  const float farRms = rmsChannel(farBuf, 0) + rmsChannel(farBuf, 1);
  CHECK(farRms > 0.002f);
  CHECK(nearRms > farRms * 1.8f);
}

TEST(audio_zoom_out_is_quieter_and_muffled) {
  const std::string assets = (fs::path(NEO_SOURCE_DIR) / "assets").string();
  std::vector<std::string> errors;
  AudioEngine audio;
  CHECK(audio.load(loadData(assets + "/data/sounds.txt", errors), assets, errors));
  audio.setAmbientEnabled(false);

  auto highFreqRatio = [](const std::vector<float>& stereo) {
    // Ratio of sample-to-sample derivative RMS to signal RMS (brighter = higher ratio).
    double sigSq = 0.0, diffSq = 0.0;
    const size_t frames = stereo.size() / 2;
    for (size_t i = 1; i < frames; i++) {
      const double a = stereo[(i - 1) * 2], b = stereo[i * 2];
      sigSq += b * b;
      diffSq += (b - a) * (b - a);
    }
    return sigSq > 1e-12 ? float(std::sqrt(diffSq / sigSq)) : 0.f;
  };

  std::vector<float> flush(4096 * 2, 0.f);

  // Zoomed in (street close-up, zoom = 18): loud and bright.
  audio.setListener({0, 0, 0}, {1, 0, 0}, 18.f);
  audio.play("shotgun", {4, 0, 0}, 1.f);
  std::vector<float> closeBuf(16384 * 2, 0.f);
  audio.mix(closeBuf.data(), 16384);
  const float closeRms = rmsChannel(closeBuf, 0) + rmsChannel(closeBuf, 1);
  const float closeBright = highFreqRatio(closeBuf);

  audio.stopAll();
  audio.mix(flush.data(), 4096);

  // Zoomed out (strategic map view, zoom = 2.2): noticeably quieter and muffled.
  audio.setListener({0, 0, 0}, {1, 0, 0}, 2.2f);
  audio.play("shotgun", {4, 0, 0}, 1.f);
  std::vector<float> farBuf(22050 * 2, 0.f);
  audio.mix(farBuf.data(), 22050);
  const float farRms = rmsChannel(farBuf, 0) + rmsChannel(farBuf, 1);
  const float farBright = highFreqRatio(farBuf);

  CHECK(farRms > 0.002f);
  CHECK(closeRms > farRms * 2.2f);
  CHECK(closeBright > farBright * 1.25f);
}

TEST(audio_propagation_occlusion_and_reverb) {
  const std::string assets = (fs::path(NEO_SOURCE_DIR) / "assets").string();
  std::vector<std::string> errors;
  AudioEngine audio;
  CHECK(audio.load(loadData(assets + "/data/sounds.txt", errors), assets, errors));
  audio.setAmbientEnabled(false);
  audio.setListener({0, 0, 0}, {1, 0, 0}, 10.f);

  // 1. Speed-of-sound propagation delay: 75 m away -> ~0.31 s delay before arrival.
  audio.play("fire", {75, 0, 0}, 1.2f);
  std::vector<float> early(4410 * 2, 0.f);   // first 100 ms
  std::vector<float> later(22050 * 2, 0.f);  // next 500 ms
  audio.mix(early.data(), 4410);
  audio.mix(later.data(), 22050);
  CHECK(rmsChannel(early, 0) + rmsChannel(early, 1) < 0.0005f);
  CHECK(rmsChannel(later, 0) + rmsChannel(later, 1) > 0.01f);

  // 2. Occlusion attenuates and muffles a sound behind a building.
  audio.stopAll();
  std::vector<float> flush(4096 * 2, 0.f);
  audio.mix(flush.data(), 4096);

  SpatialParams clearSp{0.f, 0.f, {}};
  SpatialParams blockedSp{1.f, 0.f, {}};
  audio.play("impact", {8, 0, 0}, 1.f, 1.f, clearSp);
  std::vector<float> clearBuf(8192 * 2, 0.f);
  audio.mix(clearBuf.data(), 8192);
  const float clearRms = rmsChannel(clearBuf, 0) + rmsChannel(clearBuf, 1);

  audio.stopAll();
  audio.mix(flush.data(), 4096);

  audio.play("impact", {8, 0, 0}, 1.f, 1.f, blockedSp);
  std::vector<float> blockedBuf(8192 * 2, 0.f);
  audio.mix(blockedBuf.data(), 8192);
  const float blockedRms = rmsChannel(blockedBuf, 0) + rmsChannel(blockedBuf, 1);
  CHECK(clearRms > blockedRms * 1.5f);

  // 3. Urban canyon enclosure feeds a measurable reverb tail after a short transient ends.
  audio.stopAll();
  audio.mix(flush.data(), 4096);
  SpatialParams canyonSp{0.f, 1.f, {}};
  audio.play("impact", {6, 0, 0}, 1.2f, 1.f, canyonSp);
  std::vector<float> head(12000 * 2, 0.f);  // ~270 ms (direct impact finishes by ~150 ms)
  std::vector<float> tail(8192 * 2, 0.f);   // reverb tail
  audio.mix(head.data(), 12000);
  audio.mix(tail.data(), 8192);
  CHECK(rmsChannel(tail, 0) + rmsChannel(tail, 1) > 0.002f);
}

TEST(audio_ambient_bed_responds_and_stays_bounded) {
  const std::string assets = (fs::path(NEO_SOURCE_DIR) / "assets").string();
  std::vector<std::string> errors;
  AudioEngine audio;
  CHECK(audio.load(loadData(assets + "/data/sounds.txt", errors), assets, errors));
  audio.setAmbientEnabled(true);

  AmbientState calm{};
  calm.urban = 0.8f;
  calm.water = 0.f;
  calm.battle = 0.f;
  audio.setAmbient(calm);

  std::vector<float> buf(22050 * 2, 0.f);
  audio.mix(buf.data(), 22050);
  const float calmRms = rmsChannel(buf, 0) + rmsChannel(buf, 1);
  CHECK(calmRms > 0.002f);
  for (float s : buf) {
    CHECK(std::isfinite(s));
    CHECK(s >= -1.001f && s <= 1.001f);
  }

  // Intense battle + river + high altitude should produce stronger ambient energy than calm.
  AmbientState intense{};
  intense.altitude = 0.9f;
  intense.urban = 0.4f;
  intense.water = 0.8f;
  intense.battle = 1.f;
  audio.setAmbient(intense);
  for (int i = 0; i < 3; i++) audio.mix(buf.data(), 22050);
  const float intenseRms = rmsChannel(buf, 0) + rmsChannel(buf, 1);
  CHECK(intenseRms > calmRms * 1.15f);

  // Muting silences ambient cleanly.
  audio.setMuted(true);
  std::vector<float> chunk(512 * 2, 0.f);
  for (int i = 0; i < 12; i++) audio.mix(chunk.data(), 512);
  CHECK(rmsChannel(chunk, 0) < 0.002f);
  CHECK(rmsChannel(chunk, 1) < 0.002f);
}

TEST(audio_stress_and_bounds) {
  const std::string assets = (fs::path(NEO_SOURCE_DIR) / "assets").string();
  std::vector<std::string> errors;
  AudioEngine audio;
  CHECK(audio.load(loadData(assets + "/data/sounds.txt", errors), assets, errors));
  audio.setListener({0, 0, 0}, {1, 0, 0}, 10.f);

  const char* sounds[] = {"fire", "lightning", "beam", "collapse", "roar", "wall_break", "impact", "muzzle_bullet", "heal"};
  std::vector<float> chunk(512 * 2, 0.f);
  float peak = 0.f;
  for (int step = 0; step < 30; step++) {
    for (int j = 0; j < 9; j++) {
      SpatialParams sp{float(j % 2) * 0.6f, 0.5f, {float(j * 4), 0, 0}};
      audio.play(sounds[j], {float((step * 7 + j * 5) % 40 - 20), 0, float(j * 3 - 10)}, 1.2f, 1.f, sp);
    }
    audio.mix(chunk.data(), 512);
    for (float s : chunk) {
      CHECK(std::isfinite(s));
      CHECK(s >= -1.001f && s <= 1.001f);
      peak = std::max(peak, std::fabs(s));
    }
  }
  CHECK(peak > 0.2f);
  CHECK(audio.activeVoices() <= AudioEngine::kMaxVoices);

  audio.setMuted(true);
  for (int i = 0; i < 12; i++) audio.mix(chunk.data(), 512);
  CHECK(rmsChannel(chunk, 0) < 0.002f);
  CHECK(rmsChannel(chunk, 1) < 0.002f);
}

TEST(audio_wav_roundtrip) {
  const fs::path tmp = fs::temp_directory_path() / "neo_audio_roundtrip_test.wav";
  constexpr int kFrames = 512;
  std::vector<float> src(kFrames * 2);
  for (int i = 0; i < kFrames; i++) {
    const float t = float(i) / 44100.f;
    src[size_t(i * 2 + 0)] = 0.5f * std::sin(kTau * 440.f * t);
    src[size_t(i * 2 + 1)] = 0.25f * std::cos(kTau * 880.f * t);
  }
  CHECK(writeWav(tmp.string(), src.data(), kFrames, 2, 44100));

  SoundBuffer loaded;
  std::string err;
  CHECK(loadWav(tmp.string(), loaded, err));
  CHECK(loaded.channels == 2);
  CHECK(loaded.sampleRate == 44100);
  CHECK(loaded.frames() == kFrames);

  float maxDiff = 0.f;
  for (size_t i = 0; i < src.size(); i++) maxDiff = std::max(maxDiff, std::fabs(src[i] - loaded.samples[i]));
  CHECK(maxDiff < 0.001f);
  std::error_code ec;
  fs::remove(tmp, ec);
}
