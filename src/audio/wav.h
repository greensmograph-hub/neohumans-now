// Minimal PCM WAV reader and writer for optional sampled sounds and offline audio tests.
#pragma once
#include <string>
#include <vector>

namespace neo {

struct SoundBuffer {
  std::vector<float> samples;  // interleaved in [-1, 1]
  int channels = 1;
  int sampleRate = 44100;
  int frames() const { return channels > 0 ? int(samples.size()) / channels : 0; }
};

bool loadWav(const std::string& path, SoundBuffer& out, std::string& error);
bool writeWav(const std::string& path, const float* interleaved, int frames, int channels, int sampleRate);

}  // namespace neo
