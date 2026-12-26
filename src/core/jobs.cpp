#include "jobs.h"
#include <functional>
#include <algorithm>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace tl {
namespace {
struct Job {
    std::function<void()> fn;
    JobCounter* counter;
};

struct Pool {
    std::vector<std::thread> threads;
    std::deque<Job> hi, lo;
    std::mutex m;
    std::condition_variable cv;
    bool quit = false;
} g;

void run(Job& j) {
    j.fn();
    if (j.counter)
        j.counter->fetch_sub(1, std::memory_order_acq_rel);
}

bool pop(Job& out, bool hiOnly) {
    std::lock_guard<std::mutex> l(g.m);
    auto& q = !g.hi.empty() ? g.hi : g.lo;
    if (q.empty() || (hiOnly && &q == &g.lo))
        return false;
    out = std::move(q.front());
    q.pop_front();
    return true;
}

void worker() {
    for (;;) {
        Job j;
        {
            std::unique_lock<std::mutex> l(g.m);
            g.cv.wait(l, [] { return g.quit || !g.hi.empty() || !g.lo.empty(); });
            if (g.quit)
                return;
            auto& q = !g.hi.empty() ? g.hi : g.lo;
            j = std::move(q.front());
            q.pop_front();
        }
        run(j);
    }
}
} // namespace

void jobsInit(int n) {
    if (!g.threads.empty())
        return;
    if (n < 0)
        n = std::max(1, (int)std::thread::hardware_concurrency() - 2);
    g.quit = false;
    for (int i = 0; i < n; i++)
        g.threads.emplace_back(worker);
}

void jobsShutdown() {
    {
        std::lock_guard<std::mutex> l(g.m);
        g.quit = true;
    }
    g.cv.notify_all();
    for (auto& t : g.threads)
        t.join();
    g.threads.clear();
    // Drain rather than drop, so nobody waits on a counter forever.
    Job j;
    while (pop(j, false))
        run(j);
}

int jobsWorkers() { return (int)g.threads.size(); }

void jobAsync(std::function<void()> fn, JobCounter* c) {
    if (c)
        c->fetch_add(1);
    if (g.threads.empty()) {
        Job j{std::move(fn), c};
        run(j);
        return;
    }
    {
        std::lock_guard<std::mutex> l(g.m);
        g.lo.push_back({std::move(fn), c});
    }
    g.cv.notify_one();
}

void jobWait(JobCounter& c) {
    while (c.load(std::memory_order_acquire) > 0) {
        Job j;
        if (pop(j, false))
            run(j);
        else
            std::this_thread::yield();
    }
}

void parallelFor(int count, int grain, const std::function<void(int, int)>& fn) {
    if (count <= 0)
        return;
    grain = std::max(1, grain);
    if (g.threads.empty() || count <= grain) {
        fn(0, count);
        return;
    }

    // Shared state outlives this call: a helper that is scheduled late just finds no work left.
    struct St {
        std::atomic<int> next{0}, left{0};
        const std::function<void(int, int)>* fn;
        int count, grain;
    };

    auto st = std::make_shared<St>();
    st->fn = &fn;
    st->count = count;
    st->grain = grain;
    int chunks = (count + grain - 1) / grain;
    st->left = chunks;
    auto body = [st] {
        for (;;) {
            int b = st->next.fetch_add(st->grain);
            if (b >= st->count)
                return;
            (*st->fn)(b, std::min(st->count, b + st->grain));
            st->left.fetch_sub(1, std::memory_order_acq_rel);
        }
    };
    int helpers = std::min(chunks - 1, (int)g.threads.size());
    {
        std::lock_guard<std::mutex> l(g.m);
        for (int i = 0; i < helpers; i++)
            g.hi.push_back({body, nullptr});
    }
    g.cv.notify_all();
    body();
    while (st->left.load(std::memory_order_acquire) > 0)
        std::this_thread::yield();
}
} // namespace tl
