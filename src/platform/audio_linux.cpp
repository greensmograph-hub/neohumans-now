#if defined(__linux__)
#include <dlfcn.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <thread>
#include "platform/platform.h"

namespace neo {
namespace {

constexpr int kAudioFrames = 512;

// Minimal ALSA ABI loaded dynamically via dlopen so builds need no libasound-dev package.
struct snd_pcm_t;
using SndOpen = int (*)(snd_pcm_t**, const char*, int, int);
using SndSetParams = int (*)(snd_pcm_t*, int, int, unsigned int, unsigned int, int, unsigned int);
using SndWritei = long (*)(snd_pcm_t*, const void*, unsigned long);
using SndRecover = int (*)(snd_pcm_t*, int, int);
using SndDrop = int (*)(snd_pcm_t*);
using SndClose = int (*)(snd_pcm_t*);

class LinuxAudioStream final : public AudioStream {
 public:
  void* lib = nullptr;
  snd_pcm_t* pcm = nullptr;
  SndWritei writei = nullptr;
  SndRecover recover = nullptr;
  SndDrop drop = nullptr;
  SndClose close = nullptr;
  AudioCallback cb = nullptr;
  void* user = nullptr;
  int rate = 44100;
  std::atomic<bool> running{false};
  std::thread worker;

  ~LinuxAudioStream() override {
    running.store(false, std::memory_order_release);
    if (worker.joinable()) worker.join();
    if (pcm) {
      if (drop) drop(pcm);
      if (close) close(pcm);
    }
    if (lib) dlclose(lib);
  }

  int sampleRate() const override { return rate; }

  void run() {
    float mix[kAudioFrames * 2]{};
    int16_t out[kAudioFrames * 2]{};
    while (running.load(std::memory_order_acquire)) {
      std::fill_n(mix, kAudioFrames * 2, 0.f);
      cb(mix, kAudioFrames, rate, user);
      for (int i = 0; i < kAudioFrames * 2; i++) {
        const float s = std::clamp(mix[i], -1.f, 1.f);
        out[i] = int16_t(std::lround(s * 32767.f));
      }
      long r = writei(pcm, out, kAudioFrames);
      if (r < 0 && recover) r = recover(pcm, int(r), 1);
      if (r < 0) break;
    }
  }
};

}  // namespace

AudioStream* createAudioStream(int sampleRate, AudioCallback cb, void* user, std::string& error) {
  if (!cb || sampleRate < 8000) { error = "invalid audio parameters"; return nullptr; }
  void* lib = dlopen("libasound.so.2", RTLD_LAZY);
  if (!lib) { error = "libasound.so.2 not found"; return nullptr; }

  auto open = reinterpret_cast<SndOpen>(dlsym(lib, "snd_pcm_open"));
  auto setParams = reinterpret_cast<SndSetParams>(dlsym(lib, "snd_pcm_set_params"));
  auto writei = reinterpret_cast<SndWritei>(dlsym(lib, "snd_pcm_writei"));
  auto recover = reinterpret_cast<SndRecover>(dlsym(lib, "snd_pcm_recover"));
  auto drop = reinterpret_cast<SndDrop>(dlsym(lib, "snd_pcm_drop"));
  auto close = reinterpret_cast<SndClose>(dlsym(lib, "snd_pcm_close"));
  if (!open || !setParams || !writei || !close) {
    dlclose(lib);
    error = "ALSA symbols missing";
    return nullptr;
  }

  snd_pcm_t* pcm = nullptr;
  if (open(&pcm, "default", 0 /*PLAYBACK*/, 0) < 0) {
    dlclose(lib);
    error = "could not open ALSA default device";
    return nullptr;
  }
  // Format 2 = SND_PCM_FORMAT_S16_LE, access 3 = SND_PCM_ACCESS_RW_INTERLEAVED.
  if (setParams(pcm, 2, 3, 2, unsigned(sampleRate), 1, 40000) < 0) {
    close(pcm);
    dlclose(lib);
    error = "snd_pcm_set_params failed";
    return nullptr;
  }

  auto s = new LinuxAudioStream();
  s->lib = lib;
  s->pcm = pcm;
  s->writei = writei;
  s->recover = recover;
  s->drop = drop;
  s->close = close;
  s->cb = cb;
  s->user = user;
  s->rate = sampleRate;
  s->running.store(true, std::memory_order_release);
  s->worker = std::thread([s]() { s->run(); });
  return s;
}

}  // namespace neo
#endif
