#include "profiler.h"
#include <vector>
#include <algorithm>
#include <cstring>
#include "util.h"

namespace tl {
Profiler& prof() {
    static Profiler p;
    return p;
}

ProfRow& Profiler::row(const char* n, bool g) {
    if (rows.capacity() < 64)
        rows.reserve(64);
    for (auto& r : rows)
        if (r.isGpu == g && !strcmp(r.name, n))
            return r;
    ProfRow r;
    r.name = n;
    r.isGpu = g;
    rows.push_back(r);
    return rows.back();
}

void Profiler::endFrame(float ms) {
    hist[pos] = ms;
    pos = (pos + 1) % 240;
    for (auto& r : rows)
        if (!r.isGpu) {
            r.cpu = r.cpu * .93 + r.acc * .07;
            r.acc = 0;
        }
}

float Profiler::percentile(float p) const {
    std::vector<float> v(hist, hist + 240);
    std::sort(v.begin(), v.end());
    return v[(size_t)(p * 239)];
}

float Profiler::average() const {
    float s = 0;
    for (float h : hist)
        s += h;
    return s / 240;
}

ProfScope::ProfScope(const char* n) : r(&prof().row(n, false)), t(nowSec()) {}

ProfScope::~ProfScope() { r->acc += (nowSec() - t) * 1000; }
} // namespace tl
