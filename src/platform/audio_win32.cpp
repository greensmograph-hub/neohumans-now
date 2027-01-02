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
    closeDevice();
    if (event) CloseHandle(event);
  }

  void closeDevice() {
    if (!dev) return;
    waveOutReset(dev);
    for (int i = 0; i < kAudioBufs; i++) {
      if (hdrs[i].dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(dev, &hdrs[i], sizeof(WAVEHDR));
      hdrs[i].dwFlags = 0;
    }
    waveOutClose(dev);
    dev = nullptr;
  }

  bool openDevice(std::string& error) {
    closeDevice();
    const int rates[2] = {rate, rate == 44100 ? 48000 : 44100};
    const UINT devs[2] = {WAVE_MAPPER, 0};
    MMRESULT lastErr = MMSYSERR_NOERROR;
    for (int attempt = 0; attempt < 5; attempt++) {
      if (attempt > 0) Sleep(50);
      for (int ri = 0; ri < 2; ri++) {
        WAVEFORMATEX fmt{};
        fmt.wFormatTag = WAVE_FORMAT_PCM;
        fmt.nChannels = 2;
        fmt.nSamplesPerSec = DWORD(rates[ri]);
        fmt.wBitsPerSample = 16;
        fmt.nBlockAlign = fmt.nChannels * (fmt.wBitsPerSample / 8);
        fmt.nAvgBytesPerSec = fmt.nSamplesPerSec * fmt.nBlockAlign;
        for (int di = 0; di < 2; di++) {
          lastErr = waveOutOpen(&dev, devs[di], &fmt, reinterpret_cast<DWORD_PTR>(event), 0, CALLBACK_EVENT);
          if (lastErr == MMSYSERR_NOERROR) {
            rate = rates[ri];
            break;
          }
        }
        if (dev) break;
      }
      if (dev) break;
    }
    if (!dev) {
      error = "waveOutOpen failed (" + std::to_string(lastErr) + ")";
      return false;
    }
    waveOutSetVolume(dev, 0xFFFFFFFFu);
    for (int i = 0; i < kAudioBufs; i++) {
      hdrs[i] = {};
      hdrs[i].lpData = reinterpret_cast<LPSTR>(pcm[i]);
      hdrs[i].dwBufferLength = DWORD(sizeof(pcm[i]));
      if (waveOutPrepareHeader(dev, &hdrs[i], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
        error = "waveOutPrepareHeader failed";
        closeDevice();
        return false;
      }
    }
    return true;
  }

  int sampleRate() const override { return rate; }

  bool fillAndSubmit(int idx) {
    if (!dev) return false;
    std::fill_n(mix, kAudioFrames * 2, 0.f);
    cb(mix, kAudioFrames, rate, user);
    for (int i = 0; i < kAudioFrames * 2; i++) {
      const float s = std::clamp(mix[i], -1.f, 1.f);
      pcm[idx][i] = int16_t(std::lround(s * 32767.f));
    }
    hdrs[idx].dwFlags &= ~DWORD(WHDR_DONE);
    if (waveOutWrite(dev, &hdrs[idx], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
      hdrs[idx].dwFlags |= DWORD(WHDR_DONE);
      return false;
    }
    return true;
  }

  void run() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    bool ok = true;
    for (int i = 0; i < kAudioBufs; i++) ok &= fillAndSubmit(i);
    int stallTicks = ok ? 0 : 25;
    while (running.load(std::memory_order_acquire)) {
      bool submitted = false;
      bool failed = false;
      for (int i = 0; i < kAudioBufs; i++) {
        if (hdrs[i].dwFlags & WHDR_DONE) {
          if (fillAndSubmit(i)) submitted = true;
          else failed = true;
        }
      }
      if (submitted) {
        stallTicks = 0;
      } else {
        WaitForSingleObject(event, 20);
        stallTicks++;
        // If waveOut stalled or dropped (e.g. startup race / audio device wake), reopen cleanly.
        if (failed || stallTicks >= 30) {
          std::string ignored;
          if (openDevice(ignored)) {
            for (int i = 0; i < kAudioBufs; i++) fillAndSubmit(i);
            stallTicks = 0;
          } else {
            stallTicks = 20;
            Sleep(100);
          }
        }
      }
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

  if (!s->openDevice(error)) {
    delete s;
    return nullptr;
  }

  s->running.store(true, std::memory_order_release);
  s->worker = std::thread([s]() { s->run(); });
  return s;
}

}  // namespace neo
#endif
