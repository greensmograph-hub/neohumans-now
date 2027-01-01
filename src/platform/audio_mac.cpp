#if defined(__APPLE__)
#include <AudioToolbox/AudioToolbox.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "platform/platform.h"

namespace neo {
namespace {

constexpr int kAudioBufs = 3;
constexpr int kAudioFrames = 512;

class MacAudioStream final : public AudioStream {
 public:
  AudioQueueRef queue = nullptr;
  AudioQueueBufferRef bufs[kAudioBufs]{};
  float mix[kAudioFrames * 2]{};
  AudioCallback cb = nullptr;
  void* user = nullptr;
  int rate = 44100;

  ~MacAudioStream() override {
    if (queue) {
      AudioQueueStop(queue, true);
      AudioQueueDispose(queue, true);
    }
  }

  int sampleRate() const override { return rate; }

  void fill(AudioQueueBufferRef buf) {
    std::fill_n(mix, kAudioFrames * 2, 0.f);
    cb(mix, kAudioFrames, rate, user);
    auto* out = reinterpret_cast<int16_t*>(buf->mAudioData);
    for (int i = 0; i < kAudioFrames * 2; i++) {
      const float s = std::clamp(mix[i], -1.f, 1.f);
      out[i] = int16_t(std::lround(s * 32767.f));
    }
    buf->mAudioDataByteSize = UInt32(kAudioFrames * 2 * sizeof(int16_t));
    AudioQueueEnqueueBuffer(queue, buf, 0, nullptr);
  }

  static void callback(void* ud, AudioQueueRef, AudioQueueBufferRef buf) {
    static_cast<MacAudioStream*>(ud)->fill(buf);
  }
};

}  // namespace

AudioStream* createAudioStream(int sampleRate, AudioCallback cb, void* user, std::string& error) {
  if (!cb || sampleRate < 8000) { error = "invalid audio parameters"; return nullptr; }
  auto s = new MacAudioStream();
  s->cb = cb;
  s->user = user;
  s->rate = sampleRate;

  AudioStreamBasicDescription fmt{};
  fmt.mSampleRate = double(sampleRate);
  fmt.mFormatID = kAudioFormatLinearPCM;
  fmt.mFormatFlags = kLinearPCMFormatFlagIsSignedInteger | kLinearPCMFormatFlagIsPacked;
  fmt.mFramesPerPacket = 1;
  fmt.mChannelsPerFrame = 2;
  fmt.mBitsPerChannel = 16;
  fmt.mBytesPerPacket = 4;
  fmt.mBytesPerFrame = 4;

  OSStatus st = AudioQueueNewOutput(&fmt, MacAudioStream::callback, s, nullptr, nullptr, 0, &s->queue);
  if (st != noErr) {
    error = "AudioQueueNewOutput failed (" + std::to_string(st) + ")";
    delete s;
    return nullptr;
  }

  const UInt32 bytes = UInt32(kAudioFrames * 2 * sizeof(int16_t));
  for (int i = 0; i < kAudioBufs; i++) {
    if (AudioQueueAllocateBuffer(s->queue, bytes, &s->bufs[i]) != noErr) {
      error = "AudioQueueAllocateBuffer failed";
      delete s;
      return nullptr;
    }
    s->fill(s->bufs[i]);
  }
  if (AudioQueueStart(s->queue, nullptr) != noErr) {
    error = "AudioQueueStart failed";
    delete s;
    return nullptr;
  }
  return s;
}

}  // namespace neo
#endif
