#include "app/benchmark.h"
#include <algorithm>
#include <cstdio>

namespace neo {
namespace {
struct Scene { const char* name; bool bay; Biome biome; float skip, warm, length; };
// The first one waits longest: the automatic picture quality finds its level there.
constexpr Scene kScenes[] = {{"City", false, Biome::City, 5, 7, 10}, {"Bay", true, Biome::City, 12, 2, 8}, {"Forest", false, Biome::Forest, 12, 2, 8}};
constexpr int kScenesN = int(std::size(kScenes));
const Color kInk = rgb(0xe8e6dc), kDim = rgb(0x98a09a), kAmber = rgb(0xe8b848);
}  // namespace

SpeedResult measure(std::vector<float> f) {
  SpeedResult r;
  if (f.empty()) return r;
  double sum = 0, slow = 0;
  for (float v : f) sum += double(v);
  std::sort(f.begin(), f.end(), std::greater<>());
  const size_t n = std::max<size_t>(1, f.size() / 100);
  for (size_t i = 0; i < n; i++) slow += double(f[i]);
  r.fps = float(1000. * double(f.size()) / std::max(sum, .001));
  r.slowest = float(1000. * double(n) / std::max(slow, .001));
  return r;
}

void Benchmark::start(float scale) {
  if (scene_ < 0) { map_ = client_.map; harbour_ = client_.harbour; hud_ = client_.showHud; gameSpeed_ = client_.speed(); custom_ = client_.customBattle; difficulty_ = client_.difficulty; }
  client_.setSpeed(1);   // the same test for everyone
  client_.customBattle = false;
  client_.difficulty.reset();
  scale_ = scale; done_ = false;
  frames_.clear(); cpu_ = gpu_ = 0;
  begin(0);
}

void Benchmark::begin(int i) {
  const Scene& s = kScenes[i];
  scene_ = i; clock_ = 0; warm_ = s.warm * scale_; length_ = s.length * scale_;
  client_.harbour = s.bay;
  client_.map = {};
  client_.map.biome = s.biome;
  client_.plain = true;
  client_.newBattle(7, {"skylance", "big_monday", "quickstep", "madame_static"});
  client_.setDemo(true);
  client_.showHelp = false;
  client_.showHud = true;
  client_.setZoom(10);
  client_.skip(s.skip);
}

void Benchmark::close() {
  client_.setSpeed(gameSpeed_);
  client_.customBattle = custom_;
  client_.difficulty = difficulty_;
  scene_ = -1; done_ = false;
  client_.map = map_; client_.harbour = harbour_; client_.showHud = hud_;
  client_.setDemo(false);
  client_.plain = false;
}

void Benchmark::frame(float ms, float cpu, float gpu) {
  if (!running()) return;
  clock_ += std::min(ms, 100.f) / 1000;   // loading the next fight does not use up its warm-up
  if (clock_ > warm_) { frames_.push_back(ms); cpu_ += double(cpu); gpu_ += double(gpu); }
  if (clock_ < warm_ + length_) return;
  if (scene_ + 1 < kScenesN) { begin(scene_ + 1); return; }
  const float n = float(std::max<size_t>(frames_.size(), 1));
  const SpeedResult drawn = result_;   // the window and chip, noted by draw()
  result_ = measure(frames_);
  result_.w = drawn.w; result_.h = drawn.h; result_.chip = drawn.chip;
  result_.cpuMs = float(cpu_) / n; result_.gpuMs = float(gpu_) / n;
  result_.picture = kQuality[client_.quality()].name;
  done_ = true;
  client_.paused = true;
}

std::string Benchmark::report() const {
  char b[400];
  std::snprintf(b, sizeof b, "NEOHUMANS SPEED TEST\nRead out: %.0f, %.0f, %s\n\n%.0f frames a second on average, %.0f in the slowest moments\nPicture: %s%s, window %dx%d\nProcessor %.1f ms, graphics %.1f ms a frame\n%s\n",
                double(result_.fps), double(result_.slowest), result_.picture.c_str(), double(result_.fps), double(result_.slowest), result_.picture.c_str(), client_.autoQuality() ? " (automatic)" : "", result_.w, result_.h, double(result_.cpuMs), double(result_.gpuMs), result_.chip.c_str());
  return b;
}

void Benchmark::draw(Renderer& r, int w, int h) {
  if (!showing()) return;
  result_.w = w; result_.h = h; result_.chip = r.chip();
  const float u = std::max(1.f, std::round(float(h) / 540)), W = float(w), H = float(h);
  auto line = [&](float y, const std::string& s, Color c, float k) {
    k = std::max(1.f, std::min(std::round(u * k), std::floor((W - 30 * u) / std::max(Renderer::textWidth(s, 1), 1.f))));
    r.text((W - Renderer::textWidth(s, k)) / 2, y, k, s, c);
  };
  if (!done_) {
    r.rect(W / 2 - 130 * u, H * .18f, 260 * u, 34 * u, rgb(0x10161a, 224));
    line(H * .18f + 6 * u, "SPEED TEST " + std::to_string(scene_ + 1) + " OF " + std::to_string(kScenesN) + ": " + kScenes[scene_].name, kAmber, 1);
    line(H * .18f + 19 * u, clock_ < warm_ ? "Getting ready. Esc stops it." : "Measuring. Leave the mouse alone.", kInk, 1);
    return;
  }
  const float cw = 340 * u, ch = 190 * u, x = (W - cw) / 2, y = (H - ch) / 2;
  r.rect(0, 0, W, H, rgb(0x000000, 120));
  r.rect(x - u, y - u, cw + 2 * u, ch + 2 * u, kAmber);
  r.rect(x, y, cw, ch, rgb(0x10161a));
  const bool smooth = result_.fps >= 55 && result_.slowest >= 28, fine = result_.fps >= 30;
  char b[160];
  line(y + 12 * u, "READ THIS OUT", kDim, 1);
  std::snprintf(b, sizeof b, "%.0f, %.0f, %s", double(result_.fps), double(result_.slowest), result_.picture.c_str());
  line(y + 30 * u, b, kAmber, 4);
  line(y + 72 * u, smooth ? "This computer runs the game smoothly." : fine ? "Playable, with some slow moments." : "Too slow. This is what we need to fix.", smooth ? rgb(0x78d878) : fine ? rgb(0xe8c040) : rgb(0xe87058), 1);
  std::snprintf(b, sizeof b, "%.0f frames a second, %.0f in the slowest moments", double(result_.fps), double(result_.slowest));
  line(y + 96 * u, b, kInk, 1);
  std::snprintf(b, sizeof b, "Processor %.1f ms, graphics %.1f ms, window %dx%d", double(result_.cpuMs), double(result_.gpuMs), w, h);
  line(y + 110 * u, b, kDim, 1);
  line(y + 124 * u, result_.chip.substr(0, 54), kDim, 1);
  line(y + 160 * u, "Enter: test again      Esc: menu", kInk, 1);
}

}  // namespace neo
