// The speed test: the same three fights on every computer, then one card with a result to read out.
#pragma once
#include <string>
#include <vector>
#include "client/client.h"

namespace neo {

struct SpeedResult {
  float fps = 0, slowest = 0;        // average, and what the slowest hundredth of frames ran at
  float cpuMs = 0, gpuMs = 0;
  std::string picture, chip;
  int w = 0, h = 0;
};
// Works a result out of frame times in milliseconds.
SpeedResult measure(std::vector<float> frames);

class Benchmark {
 public:
  explicit Benchmark(Client& c) : client_(c) {}
  // scale shortens every part of the test, for trying it out.
  void start(float scale = 1);
  bool running() const { return scene_ >= 0 && !done_; }
  bool showing() const { return scene_ >= 0; }   // the test, or its card
  bool finished() const { return done_; }
  void close();
  void frame(float frameMs, float cpuMs, float gpuMs);   // after each frame of the client
  void draw(Renderer& r, int w, int h);                  // over the finished frame
  const SpeedResult& result() const { return result_; }
  std::string report() const;                            // the same as text, for a file

 private:
  void begin(int scene);
  Client& client_;
  int scene_ = -1;
  bool done_ = false;
  float scale_ = 1, clock_ = 0, warm_ = 0, length_ = 0;
  std::vector<float> frames_;
  double cpu_ = 0, gpu_ = 0;
  SpeedResult result_;
  MapSpec map_;                       // what the client was set to before
  bool harbour_ = false, hud_ = true;
  float gameSpeed_ = 1;
  bool custom_ = false;
  DifficultyConfig difficulty_;
};

}  // namespace neo
