// How much the renderer spends on a picture, and the rule that picks it by itself.
#pragma once

namespace neo {

struct Quality {
  const char* name;
  int shadowScenery, shadowMoving;   // size of the shadow maps
  int lights;                        // lamps and flashes that light their surroundings, 12 at most
  float halfDetail;                  // blocks smaller than this many small pixels are drawn at half detail
  float particles;                   // share of the usual number
  float smoke;                       // how many times over smoke and fire may cover the screen
  bool bloom;
  int lines;                         // height of the small picture that is blown up
  int shadowEvery;                   // frames between shadows of things that move
};
constexpr int kQualities = 4;
constexpr Quality kQuality[kQualities] = {
    {"Lowest", 1024, 512, 3, 2.7f, .4f, .8f, false, 270, 2},
    {"Low", 1024, 512, 5, 1.7f, .6f, 1.2f, true, 360, 1},
    {"Medium", 1024, 1024, 8, .95f, .8f, 1.7f, true, 360, 1},
    {"High", 2048, 1024, 12, .95f, 1, 2.2f, true, 360, 1},
};

// Steps down as soon as frames are being missed because of drawing, and back up only after a long
// easy stretch. A level that proved too much is not tried again for two minutes, so it never flickers.
class AutoQuality {
 public:
  explicit AutoQuality(int level = kQualities - 1) : level_(level) {}
  int level() const { return level_; }
  void set(int level) { level_ = level; restart(); }
  void restart() { frame_ = gpu_ = cpu_ = 0; settle_ = 1.5f; easy_ = hard_ = 0; }   // after loading or a pause
  // All in milliseconds. gpu is 0 if the driver does not say. True if the level changed.
  bool frame(float frameMs, float cpuMs, float gpuMs) {
    const float dt = frameMs / 1000;
    sinceFailed_ += dt;
    if (frameMs > 250) return false;                 // a hitch or a dragged window, not the picture's fault
    if (settle_ > 0) { settle_ -= dt; return false; }
    const float k = frame_ > 0 ? .06f : 1;
    frame_ += (frameMs - frame_) * k; cpu_ += (cpuMs - cpu_) * k; gpu_ += (gpuMs - gpu_) * k;
    const bool late = frame_ > 18.5f;                // under 54 a second
    // Work, not waiting: a 50 Hz screen is late too, but idle. With no word from the driver, go by what the processor did not do.
    const bool drawing = gpu_ > 0 ? gpu_ > 11 && gpu_ > cpu_ * .6f : frame_ > 22 && cpu_ < frame_ * .6f;
    hard_ = late && drawing ? hard_ + dt : 0;
    easy_ = !late && gpu_ > 0 && gpu_ < 6 && cpu_ < 9 ? easy_ + dt : 0;
    if (hard_ > .8f && level_ > 0) { failed_ = level_; sinceFailed_ = 0; level_--; restart(); return true; }
    if (easy_ > 8 && level_ < kQualities - 1 && (level_ + 1 != failed_ || sinceFailed_ > 120)) { level_++; restart(); return true; }
    return false;
  }

 private:
  int level_, failed_ = -1;
  float frame_ = 0, gpu_ = 0, cpu_ = 0, settle_ = 1.5f, easy_ = 0, hard_ = 0, sinceFailed_ = 0;
};

}  // namespace neo
