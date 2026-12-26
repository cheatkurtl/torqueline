#include <cstdio>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>
#include "core/jobs.h"
#include "core/util.h"
#include "world/world.h"
using namespace tl;
static int gFail = 0, gRun = 0;
#define CHECK(c, ...)                                                                                                            \
    do {                                                                                                                         \
        gRun++;                                                                                                                  \
        if (!(c)) {                                                                                                              \
            gFail++;                                                                                                             \
            printf("  FAIL world:%d %s | ", __LINE__, #c);                                                                       \
            printf(__VA_ARGS__);                                                                                                 \
            printf("\n");                                                                                                        \
        }                                                                                                                        \
    } while (0)

int main(int argc, char** argv) {
    jobsInit();
    World w;
    w.generate();
    printf("generated in %.2f s, %zu paths, %zu props, %zu events\n", w.genSeconds, w.paths.size(), w.obs.size(),
           w.events.size());
    for (auto& p : w.paths) {
        float gmax = 0, off = 0, cmax = 0;
        int wrong = 0;
        for (size_t i = 1; i < p.pts.size(); i++) {
            auto& a = p.pts[i - 1];
            auto& b = p.pts[i];
            gmax = std::max(gmax, std::fabs(w.height(b.p.x, b.p.z) - w.height(a.p.x, a.p.z)) / 2);
            off = std::max(off, std::fabs(w.height(b.p.x, b.p.z) - b.p.y));
            cmax = std::max(cmax, std::fabs(b.curv));
            wrong += w.roadEdge(b.p.x, b.p.z) < (p.type == ROAD_TRAIL ? 0.f : .3f);
        }
        printf("  %-24s %6.0f m  grade %.2f  |dh| %.2f  Rmin %.0f  gaps %d\n", p.name.c_str(), p.len, gmax, off, 1 / cmax, wrong);
        CHECK(p.len > 50, "%s", p.name.c_str());
        CHECK(wrong == 0, "%s has %d gaps", p.name.c_str(), wrong);
        CHECK(p.type == ROAD_TRAIL || p.type == ROAD_MX || p.type == ROAD_SM || gmax < .3f, "%s grade %.2f", p.name.c_str(),
              gmax);
    }
    Rng r(3);
    for (int i = 0; i < 20000; i++) {
        float x = r.range(-4000, 4000), z = r.range(-4000, 4000);
        Vec3 n;
        float h = w.height(x, z, &n);
        CHECK(std::isfinite(h) && h > -5 && h < 900, "h=%f", h);
        float e = .05f, gx = (w.height(x + e, z) - w.height(x - e, z)) / (2 * e);
        CHECK(std::fabs(gx + n.x / n.y) < .06f, "normal vs slope %.3f %.3f at %.0f %.0f", gx, -n.x / n.y, x, z);
    }
    double t = nowSec();
    float acc = 0;
    for (int i = 0; i < 200000; i++)
        acc += w.ground(r.range(-900, 900), r.range(-900, 900), 500).h;
    double ns = (nowSec() - t) / 200000 * 1e9;
    printf("ground(): %.0f ns  (%f)\n", ns, acc);
    CHECK(ns < 4000, "ground query %.0f ns", ns);
    World w2;
    w2.generate();
    CHECK(w2.H == w.H && w2.road == w.road && w2.inset[0].h == w.inset[0].h, "generation must be deterministic");
    int tr = 0;
    std::vector<TreeInst> v;
    for (int z = -62; z < 62; z++)
        for (int x = -62; x < 62; x++) {
            w.trees(x, z, v);
            tr += (int)v.size();
            for (auto& q : v)
                if (w.roadEdge(q.p.x, q.p.z) > 0)
                    CHECK(false, "tree on road");
        }
    printf("trees: %d\n", tr);
    CHECK(tr > 60000, "%d trees", tr);
    if (argc > 1) {
        std::string o = "P6 512 512 255\n";
        o.append((char*)w.mapRGB.data(), w.mapRGB.size());
        writeFile(argv[1], o.data(), o.size());
    }
    jobsShutdown();
    printf("%d checks, %d failed\n", gRun, gFail);
    return gFail != 0;
}
