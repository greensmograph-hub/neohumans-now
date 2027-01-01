#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <thread>
#include <vector>
#include "platform/platform.h"

namespace neo {
namespace {

constexpr int kAudioBufs = 4;
constexpr int kAudioFrames = 512;

class WinAudioStream final : public AudioStream {
 public:
  HWAVEOUT dev = nullptr;
  HANDLE event = nullptr;
  WAVEHDR hdrs[kAudioBufs]{};
  int16_t pcm[kAudioBufs][kAudioFrames * 2]{};
  float mix[kAudioFrames * 2]{};
  AudioCallback cb = nullptr;
  void* user = nullptr;
  int rate = 44100;
  std::atomic<bool> running{false};
  std::thread worker;

  ~WinAudioStream() override {
    running.store(false, std::memory_order_release);
    if (event) SetEvent(event);
    if (worker.joinable()) worker.join();
    if (dev) {
      waveOutReset(dev);
      for (int i = 0; i < kAudioBufs; i++) {
        if (hdrs[i].dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(dev, &hdrs[i], sizeof(WAVEHDR));
      }
      waveOutClose(dev);
    }
    if (event) CloseHandle(event);
  }

  int sampleRate() const override { return rate; }

  void fillAndSubmit(int idx) {
    std::fill_n(mix, kAudioFrames * 2, 0.f);
    cb(mix, kAudioFrames, rate, user);
    for (int i = 0; i < kAudioFrames * 2; i++) {
      const float s = std::clamp(mix[i], -1.f, 1.f);
      pcm[idx][i] = int16_t(std::lround(s * 32767.f));
    }
    hdrs[idx].dwFlags &= ~DWORD(WHDR_DONE);
    waveOutWrite(dev, &hdrs[idx], sizeof(WAVEHDR));
  }

  void run() {
    for (int i = 0; i < kAudioBufs; i++) fillAndSubmit(i);
    while (running.load(std::memory_order_acquire)) {
      bool submitted = false;
      for (int i = 0; i < kAudioBufs; i++) {
        if (hdrs[i].dwFlags & WHDR_DONE) {
          fillAndSubmit(i);
          submitted = true;
        }
      }
      if (!submitted) WaitForSingleObject(event, 20);
    }
  }
};

}  // namespace

AudioStream* createAudioStream(int sampleRate, AudioCallback cb, void* user, std::string& error) {
  if (!cb || sampleRate < 8000) { error = "invalid audio parameters"; return nullptr; }
  auto s = new WinAudioStream();
  s->cb = cb;
  s->user = user;
  s->rate = sampleRate;
  s->event = CreateEventA(nullptr, FALSE, FALSE, nullptr);
  if (!s->event) { error = "CreateEvent failed"; delete s; return nullptr; }

  WAVEFORMATEX fmt{};
  fmt.wFormatTag = WAVE_FORMAT_PCM;
  fmt.nChannels = 2;
  fmt.nSamplesPerSec = DWORD(sampleRate);
  fmt.wBitsPerSample = 16;
  fmt.nBlockAlign = fmt.nChannels * (fmt.wBitsPerSample / 8);
  fmt.nAvgBytesPerSec = fmt.nSamplesPerSec * fmt.nBlockAlign;

  MMRESULT r = waveOutOpen(&s->dev, WAVE_MAPPER, &fmt, reinterpret_cast<DWORD_PTR>(s->event), 0, CALLBACK_EVENT);
  if (r != MMSYSERR_NOERROR) {
    error = "waveOutOpen failed (" + std::to_string(r) + ")";
    delete s;
    return nullptr;
  }

  for (int i = 0; i < kAudioBufs; i++) {
    s->hdrs[i].lpData = reinterpret_cast<LPSTR>(s->pcm[i]);
    s->hdrs[i].dwBufferLength = DWORD(sizeof(s->pcm[i]));
    if (waveOutPrepareHeader(s->dev, &s->hdrs[i], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
      error = "waveOutPrepareHeader failed";
      delete s;
      return nullptr;
    }
  }

  s->running.store(true, std::memory_order_release);
  s->worker = std::thread([s]() { s->run(); });
  return s;
}

}  // namespace neo
#endif
