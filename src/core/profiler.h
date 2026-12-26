// CPU scopes + frame history. GPU scopes are fed in by the renderer.
#pragma once
#include <vector>

namespace tl {
struct ProfRow {
    const char* name;
    double cpu = 0, gpu = 0, acc = 0;
    bool isGpu = false;
};

struct Profiler {
    std::vector<ProfRow> rows;
    float hist[240] = {};
    int pos = 0;
    double frameStart = 0;
    ProfRow& row(const char* n, bool gpu);
    void endFrame(float ms);
    float percentile(float p) const;
    float average() const;
};

Profiler& prof();

struct ProfScope {
    ProfRow* r;
    double t;
    explicit ProfScope(const char* n);
    ~ProfScope();
};

#define TL_CAT2(a, b) a##b
#define TL_CAT(a, b) TL_CAT2(a, b)
#define PROF(n) ::tl::ProfScope TL_CAT(prof_, __LINE__)(n)
} // namespace tl
