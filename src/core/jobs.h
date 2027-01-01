// A fixed pool of worker threads for work that can be split up (meshing, world building).
#pragma once
#include <functional>

namespace neo {
// Runs fn(i) for i in [0,count) across the cores and returns when all are done.
// The calling thread helps. fn must not touch shared state without its own locking.
void parallelFor(int count, const std::function<void(int)>& fn);
}  // namespace neo
