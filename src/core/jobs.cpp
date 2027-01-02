#include "core/jobs.h"
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

namespace neo {
namespace {
class Pool {
 public:
  Pool() {
    int n = std::clamp(int(std::thread::hardware_concurrency()) - 1, 0, 7);
    for (int i = 0; i < n; i++) threads_.emplace_back([this] { loop(); });
  }
  ~Pool() {
    { std::lock_guard<std::mutex> l(m_); quit_ = true; }
    wake_.notify_all();
    for (auto& t : threads_) t.join();
  }
  void run(int count, const std::function<void(int)>& fn) {
    std::lock_guard<std::mutex> only(runLock_);
    { std::lock_guard<std::mutex> l(m_); fn_ = &fn; count_ = count; next_ = 0; busy_ = int(threads_.size()); gen_++; }
    wake_.notify_all();
    work();
    std::unique_lock<std::mutex> l(m_);
    done_.wait(l, [this] { return busy_ == 0; });
    fn_ = nullptr;
  }
 private:
  void work() { for (int i; (i = next_.fetch_add(1)) < count_;) (*fn_)(i); }
  void loop() {
    uint64_t seen = 0;
    for (;;) {
      { std::unique_lock<std::mutex> l(m_); wake_.wait(l, [&] { return quit_ || gen_ != seen; }); if (quit_) return; seen = gen_; }
      work();
      { std::lock_guard<std::mutex> l(m_); if (--busy_ == 0) done_.notify_all(); }
    }
  }
  std::vector<std::thread> threads_;
  std::mutex m_, runLock_;
  std::condition_variable wake_, done_;
  const std::function<void(int)>* fn_ = nullptr;
  int count_ = 0, busy_ = 0;
  uint64_t gen_ = 0;
  std::atomic<int> next_{0};
  bool quit_ = false;
};
}  // namespace

void parallelFor(int count, const std::function<void(int)>& fn) {
  if (count <= 0) return;
  if (count == 1) { fn(0); return; }
  static Pool pool;
  pool.run(count, fn);
}
}  // namespace neo
