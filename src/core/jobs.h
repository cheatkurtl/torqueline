// Fixed thread pool. parallelFor blocks (the caller helps); async is fire-and-forget with a completion counter.
#pragma once
#include <atomic>
#include <functional>

namespace tl {
using JobCounter = std::atomic<int>;
void jobsInit(int workers = -1); // -1 = hardware threads - 2 (main + audio), at least 1
void jobsShutdown();
int jobsWorkers();
void jobAsync(std::function<void()> fn, JobCounter* counter = nullptr);
void jobWait(JobCounter& counter); // helps executing queued high priority jobs while waiting
void parallelFor(int count, int grain, const std::function<void(int begin, int end)>& fn);
} // namespace tl
