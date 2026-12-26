// Every trick, flip and combo, ridden on synthetic ground through the same inputs a player has.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include "core/jobs.h"
#include "game/sim_session.h"
using namespace tl;
static int gRun = 0, gFail = 0;
#define CHECK(c, ...)                                                                                                            \
    do {                                                                                                                         \
        gRun++;                                                                                                                  \
        if (!(c)) {                                                                                                              \
            gFail++;                                                                                                             \
            printf("FAIL %s:%d ", __FILE__, __LINE__);                                                                           \
            printf(__VA_ARGS__);                                                                                                 \
            printf("\n");                                                                                                        \
        }                                                                                                                        \
    } while (0)

int main(int argc, char** argv) {
    // optional: trick_tests <part> <parts> [v] splits the bikes over several processes
    const int part = argc > 2 ? atoi(argv[1]) : 0, parts = argc > 2 ? std::max(1, atoi(argv[2])) : 1;
    const bool verbose = argc > 3;
    int index = 0;
    jobsInit();
    World w;
    w.generate(7);
    auto bikes = loadBikes(TL_SOURCE_DATA);
    const std::vector<BikeSpec> base = bikes;
    for (auto& c : loadCatalog(TL_SOURCE_DATA, base)) // weakest, middle and strongest of the catalogue
        if (c.id == "ktm_125_exc_2000" || c.id == "ktm_250_exc_racing_2002" || c.id == "ktm_500_exc_f_2026")
            bikes.push_back(c);
    auto start = [&](Session& s, const BikeSpec& b, float help) {
        Assists as;
        as.trick = help;
        as.antiWheelie = true; // the trick button must win over the beginner's wheelie brake
        as.stability = .8f;
        s.init(&w, &bikes);
        s.startFree(b, {}, as, w.spawn, w.spawnHeading);
    };
    // Straight, flat run on the longest road section near the spawn.
    Vec3 at{};
    float hd = 0;
    {
        float best = 1e9f;
        for (auto& p : w.paths)
            if (p.type == ROAD_HIGHWAY || p.type == ROAD_CIRCUIT)
                for (float s = 0; s + 260 < p.len; s += 20) {
                    float bend = 0, climb = 0;
                    for (float q = 0; q < 260; q += 10) {
                        PathPt a = p.at(s + q);
                        bend = std::max(bend, std::fabs(a.curv) * 100);
                        climb = std::max(climb, std::fabs(a.p.y - p.at(s).p.y) / 10);
                    }
                    if (bend + climb < best) {
                        best = bend + climb;
                        PathPt a = p.at(s);
                        at = a.p;
                        hd = std::atan2(a.dir.x, a.dir.y);
                    }
                }
    }
    { // every catalogue line, oldest and newest: the buttons lift the front and the rear wheel, and nobody falls
        auto cat = loadCatalog(TL_SOURCE_DATA, base);
        int k = 0;
        for (size_t i = 0; i < cat.size(); i++) {
            const BikeSpec& b = cat[i];
            const bool edge = i == 0 || cat[i - 1].family != b.family || i + 1 == cat.size() || cat[i + 1].family != b.family;
            if (!edge || k++ % parts != part)
                continue;
            float up[2] = {0, 0};
            for (int m = 0; m < 2; m++) {
                Session s;
                start(s, b, 1);
                s.player().bike.reset(at, hd, m ? 16.f : b.category == Category::Trial ? 4.f : 9.f);
                for (int t = 0; t < 250; t++) {
                    Controls c;
                    c.trickY = m ? 1.f : -1.f;
                    s.step(c, .01);
                    const BikeState& q = s.player().bike.s;
                    if (!q.wheel[m].grounded && q.wheel[1 - m].grounded)
                        up[m] += .01f;
                }
                CHECK(s.player().bike.s.crash == Crash::None, "%s %s crash %d", b.id.c_str(), m ? "stoppie" : "wheelie",
                      (int)s.player().bike.s.crash);
            }
            CHECK(up[0] > .8f, "%s wheelie button %.2f s", b.id.c_str(), up[0]);
            CHECK(up[1] > .25f, "%s stoppie button %.2f s", b.id.c_str(), up[1]);
        }
    }
    for (auto& b : bikes) {
        if (index++ % parts != part || b.category == Category::Trial)
            continue;
        const float dirs[8][2] = {{0, 1}, {1, 1}, {1, 0}, {1, -1}, {0, -1}, {-1, -1}, {-1, 0}, {-1, 1}};
        // wheelies: button only, then every variant
        std::set<int> seen;
        float up = 0;
        for (int d = 0; d < 8; d++) {
            Session s;
            start(s, b, 1);
            s.player().bike.reset(at, hd, 9);
            for (int i = 0; i < 400; i++) {
                Controls c;
                c.trickX = i < 110 ? 0 : dirs[d][0];
                c.trickY = i < 110 ? -1 : dirs[d][1];
                s.step(c, .01);
                const BikeState& q = s.player().bike.s;
                seen.insert(q.trick);
                if (!q.wheel[0].grounded && q.wheel[1].grounded)
                    up += .01f;
            }
            CHECK(s.player().bike.s.crash == Crash::None, "%s wheelie dir %d crash %d", b.id.c_str(), d,
                  (int)s.player().bike.s.crash);
        }
        CHECK(up > 16, "%s wheelie time %.1f of 32 s", b.id.c_str(), up);
        for (int k = TK_W_STAND; k <= TK_W_HIGHCHAIR; k++)
            CHECK(seen.count(k), "%s missing %s", b.id.c_str(), trickDef(k).name);
        // stoppies
        seen.clear();
        float sup = 0;
        for (int d = 0; d < 8; d++) {
            Session s;
            start(s, b, 1);
            s.player().bike.reset(at, hd, 20);
            for (int i = 0; i < 300; i++) {
                Controls c;
                c.trickX = i < 60 ? 0 : dirs[d][0];
                c.trickY = i < 60 ? 1 : dirs[d][1];
                s.step(c, .01);
                const BikeState& q = s.player().bike.s;
                seen.insert(q.trick);
                if (q.wheel[0].grounded && !q.wheel[1].grounded)
                    sup += .01f;
            }
            CHECK(s.player().bike.s.crash == Crash::None, "%s stoppie dir %d crash %d", b.id.c_str(), d,
                  (int)s.player().bike.s.crash);
        }
        CHECK(sup > 4, "%s stoppie time %.1f", b.id.c_str(), sup);
        for (int k = TK_S_NOFOOT; k <= TK_S_TAILGRAB; k++)
            CHECK(seen.count(k), "%s missing %s", b.id.c_str(), trickDef(k).name);
        if (verbose)
            printf("%-8s wheelie %.1f s, stoppie %.1f s\n", b.id.c_str(), up, sup);
        // air: all twelve poses and both flips from a big jump, released by the help, landed clean
        if (b.category != Category::Motocross && b.category != Category::Enduro)
            continue;
        for (int mod = 0; mod < 2; mod++)
            for (int d = 0; d < 8; d++) {
                Session s;
                start(s, b, 1);
                s.player().bike.reset(at, hd, 14);
                s.player().bike.s.vel.y = 9;
                s.player().bike.s.pos.y += .3f;
                bool got = false;
                for (int i = 0; i < 420; i++) {
                    Controls c;
                    c.trickX = i < 170 ? dirs[d][0] : 0;
                    c.trickY = i < 170 ? dirs[d][1] : 0;
                    c.trickMod = mod;
                    s.step(c, .01);
                    got |= s.player().bike.s.trick == trickFor(TrickMode::Air, d, mod);
                }
                CHECK(got && s.player().bike.s.crash == Crash::None, "%s air dir %d mod %d got %d crash %d", b.id.c_str(), d, mod,
                      got, (int)s.player().bike.s.crash);
                CHECK(s.tricks.bestCombo + s.tricks.combo > 500, "%s air points %.0f", b.id.c_str(), s.tricks.combo);
            }
        for (int dir = -1; dir <= 1; dir += 2)
            for (float vy : {7.f, 9.f, 11.f}) {
                bool tooHard = false; // the same drop without a flip: flat ground from that height can be a crash in itself
                {
                    Session p;
                    start(p, b, 1);
                    p.player().bike.reset(at, hd, 14);
                    p.player().bike.s.vel.y = vy;
                    p.player().bike.s.pos.y += .3f;
                    for (int i = 0; i < 520; i++) {
                        p.step({}, .01);
                        tooHard |= p.player().bike.s.crash != Crash::None;
                    }
                    CHECK(!tooHard || vy > 10, "%s plain jump vy %.0f", b.id.c_str(), vy);
                }
                Session s;
                start(s, b, 1);
                s.player().bike.reset(at, hd, 14);
                s.player().bike.s.vel.y = vy;
                s.player().bike.s.pos.y += .3f;
                int flips = 0;
                for (int i = 0; i < 520; i++) {
                    Controls c;
                    c.flip = i < 300 ? (float)dir : 0;
                    s.step(c, .01);
                    flips = std::max(flips, s.tricks.flips);
                }
                CHECK(flips >= 1, "%s flip %d vy %.0f: none", b.id.c_str(), dir, vy);
                CHECK(tooHard || s.player().bike.s.crash == Crash::None, "%s flip %d vy %.0f crash %d", b.id.c_str(), dir, vy,
                      (int)s.player().bike.s.crash);
                if (verbose)
                    printf("%-8s flip %+d vy %.0f: %d turns%s\n", b.id.c_str(), dir, vy, flips, tooHard ? " (too hard even without)" : "");
            }
        { // without help an unfinished trick ends in the dirt
            Session s;
            start(s, b, 0);
            s.player().bike.reset(at, hd, 12);
            s.player().bike.s.vel.y = 6;
            s.player().bike.s.pos.y += .3f;
            bool crash = false;
            for (int i = 0; i < 250; i++) {
                Controls c;
                c.trickY = 1;
                s.step(c, .01);
                crash |= s.player().bike.s.crash != Crash::None;
            }
            CHECK(crash, "%s superman into the ground was fine", b.id.c_str());
        }
    }
    { // combo: wheelie, two variants, jump trick. Multiplier grows, then the points are banked once.
        const BikeSpec* b = &bikes[0];
        for (auto& k : bikes)
            if (k.category == Category::Enduro)
                b = &k;
        Session s;
        start(s, *b, 1);
        s.player().bike.reset(at, hd, 10);
        int mult = 0;
        for (int i = 0; i < 900; i++) {
            Controls c;
            if (i < 120)
                c.trickY = -1;
            else if (i < 220)
                c.trickX = -1;
            else if (i < 320)
                c.trickX = 1;
            if (i == 400)
                s.player().bike.s.vel.y = 8, s.player().bike.s.pos.y += .3f;
            if (i > 405 && i < 480)
                c.trickY = 1;
            s.step(c, .01);
            mult = std::max(mult, s.tricks.mult);
        }
        CHECK(mult >= 4, "combo multiplier %d", mult);
        CHECK(s.tricks.score > 0 && s.tricks.combo == 0 && std::fabs(s.tricks.score - s.tricks.bestCombo) < 1, "bank %.0f / %.0f",
              s.tricks.score, s.tricks.bestCombo);
    }
    { // replays keep the pose and the gear
        BikeState a, o;
        a.gear = 6;
        a.trick = TK_C_CHRIST;
        bool x, y;
        RepSample r = packState(a, false, false);
        unpackState(r, r, 0, o, x, y);
        CHECK(o.gear == 6 && o.trick == TK_C_CHRIST, "replay gear %d trick %d", o.gear, o.trick);
    }
    printf("%d checks, %d failed\n", gRun, gFail);
    jobsShutdown();
    return gFail != 0;
}
