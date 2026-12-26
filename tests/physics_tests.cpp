// Headless vehicle dynamics tests. They check behaviour a rider would notice, against closed-form expectations where possible.
#include <atomic>
#include <algorithm>
#include <cmath>
#include <string>
#include <cstdio>
#include <map>
#include <cstring>
#include <functional>
#include "core/jobs.h"
#include "physics/bike.h"
using namespace tl;
static std::atomic<int> gFail{0}, gRun{0};
#define CHECK(c, ...)                                                                                                            \
    do {                                                                                                                         \
        gRun++;                                                                                                                  \
        if (!(c)) {                                                                                                              \
            gFail++;                                                                                                             \
            printf("  FAIL %s:%d %s | ", "physics", __LINE__, #c);                                                               \
            printf(__VA_ARGS__);                                                                                                 \
            printf("\n");                                                                                                        \
        }                                                                                                                        \
    } while (0)

struct Flat : IGround {
    Surface s = SURF_ASPHALT;
    float wet = 0;
    std::function<float(float, float)> f;

    GroundHit ground(float x, float z, float) const override {
        GroundHit g;
        g.surf = s;
        if (f) {
            g.h = f(x, z);
            float e = .02f;
            g.n = normalize(Vec3{(f(x - e, z) - f(x + e, z)) / (2 * e), 1, (f(x, z - e) - f(x, z + e)) / (2 * e)});
        }
        return g;
    }

    float wetness() const override { return wet; }
};

struct Ledge : IGround { // a step the way the game's boxes report it: flat top, no wall-like normal at the edge
    GroundHit ground(float, float z, float) const override {
        GroundHit g;
        g.surf = SURF_ROCK;
        g.h = z > 6 ? .22f : 0;
        return g;
    }
};

static bool verbose = false;

static void trace(const char* tag, float t, const Bike& b) {
    if (verbose)
        printf("   %s t=%.2f v=%.1f lean=%.1f pitch=%.1f gear=%d rpm=%.0f Ff=%.0f Fr=%.0f sf=%.2f sr=%.2f st=%.1f h=%.2f cr=%d\n",
               tag, t, b.forwardSpeed() * 3.6f, b.lean() / DEG, b.pitch() / DEG, b.s.gear, b.s.rpm, b.s.wheel[0].load,
               b.s.wheel[1].load, b.s.wheel[0].sat, b.s.wheel[1].sat, b.s.steer / DEG, b.s.pos.y, (int)b.s.crash);
}

int main(int argc, char** argv) {
    const char* only = nullptr;
    int part = 0, parts = 1; // -p 1/4 rides every fourth machine, to split the work over processes
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-v"))
            verbose = true;
        else if (!strcmp(argv[i], "-p") && i + 1 < argc)
            sscanf(argv[++i], "%d/%d", &part, &parts);
        else
            only = argv[i];
    }
    auto bikes = loadBikes(TL_SOURCE_DATA);
    { // mod packs: override by file name, add new machines, refuse broken files, honour the enabled flag
        std::string root = userDir() + "/modtest";
        makeDirs(root + "/a/bikes");
        makeDirs(root + "/off/bikes");
        auto put = [](const std::string& f, const std::string& t) {
            writeFile(f, t.data(), t.size());
        };
        std::string base;
        readFile(std::string(TL_SOURCE_DATA) + "/bikes/mx450f.ini", base);
        put(root + "/a/bikes/mx450f.ini", "[bike]\nnumber = 77\n");
        put(root + "/a/bikes/neu.ini", base + "\n[bike]\nmodel = Neu\n");
        put(root + "/a/bikes/leer.ini", "[bike]\nmodel = Leer\n");
        put(root + "/a/bikes/gang.ini", base + "\n[drivetrain]\ngears = 0 -1 2\n");
        put(root + "/a/bikes/kurve.ini", base + "\n[engine]\nrpm = 5000 3000 1\nnm = 1 2\n");
        put(root + "/a/bikes/muell.ini", std::string("\0\xff[[[=\n==\n[x", 13));
        put(root + "/off/pack.ini", "[pack]\nenabled = 0\n");
        put(root + "/off/bikes/aus.ini", base);
        auto m = loadBikes(TL_SOURCE_DATA, {root, root + "/missing"});
        CHECK(m.size() == bikes.size() + 1, "%d bikes, expected %d", (int)m.size(), (int)bikes.size() + 1);
        for (auto& b : m) {
            CHECK(b.id != "mx450f" || (b.number == "77" && b.mass > 90), "override");
            CHECK(b.id != "aus", "disabled pack was loaded");
        }
        auto ex = loadBikes(TL_SOURCE_DATA, {std::string(TL_SOURCE_DATA) + "/../mods"});
        CHECK(ex.size() == bikes.size(), "the example pack ships disabled");
    }
    { // catalogue: complete, unique, and every machine matches its data sheet
        auto cat = loadCatalog(TL_SOURCE_DATA, bikes);
        CHECK(cat.size() > 200, "catalogue has %d entries", (int)cat.size());
        std::map<std::string, int> ids;
        size_t handMade = bikes.size();
        for (size_t i = 0; i < cat.size(); i++) {
            auto& b = cat[i];
            CHECK(ids[b.id]++ == 0, "%s twice", b.id.c_str());
            CHECK(b.peakPower() * 1.36f > (b.category == Category::Trial ? 14 : 25) && b.peakPower() * 1.36f < 225, "%s %.0f PS", b.id.c_str(), b.peakPower() * 1.36f);
            CHECK(b.topGearSpeed() > (b.category == Category::Trial ? 15 : 30) && b.topGearSpeed() < 105, "%s top gear %.0f km/h", b.id.c_str(), b.topGearSpeed() * 3.6f);
            CHECK(b.redline > 5500 && b.redline < 17000, "%s redline %.0f", b.id.c_str(), b.redline);
            bool first = i == 0 || cat[i - 1].family != b.family, last = i + 1 == cat.size() || cat[i + 1].family != b.family;
            if (first || last)
                bikes.push_back(b);
        }
        printf("catalogue: %d machines, %d of them ridden here\n", (int)cat.size(), (int)(bikes.size() - handMade));
    }
    CHECK(bikes.size() >= 14, "%zu bikes", bikes.size());
    bool cats[(int)Category::Count] = {};
    for (auto& b : bikes)
        cats[(int)b.category] = true;
    for (int i = 0; i < (int)Category::Count; i++)
        CHECK(cats[i], "category %d empty", i);
    printf("%-8s %5s %5s | %5s %6s %5s | %5s %5s | %5s %5s | %5s %5s\n", "bike", "kW", "vTheo", "0-100", "vmax", "b100", "lean",
           "ayG", "wheel", "stopp", "drop", "slide");
    jobsInit(6);
    parallelFor((int)bikes.size(), 1, [&](int i0, int i1) {
        for (int bi = i0; bi < i1; bi++) {
            const BikeSpec& sp = bikes[bi]; // every bike is independent: one job each
            if (bi % std::max(1, parts) != part)
                continue;
            if (only && sp.id != only)
                continue;
            bool offroad = sp.tyre == Tyre::Knobby || sp.tyre == Tyre::Trial;
            Flat g;
            auto sim = [&](Bike& b, float T, const std::function<Controls(float)>& c,
                           const std::function<void(float)>& each = nullptr) {
                for (int i = 0; i < T * PHYS_HZ; i++) {
                    float t = i * PHYS_DT;
                    b.step(c(t), g);
                    if (each)
                        each(t);
                    if (i % 250 == 0)
                        trace("", t, b);
                }
            };
            // 1. settles at rest, no drift, right load split
            Bike b;
            b.init(sp);
            b.reset({0, 0, 0}, 0);
            sim(b, 3, [](float) {
                Controls c;
                c.brakeF = .5f;
                return c;
            });
            CHECK(b.s.crash == Crash::None && std::fabs(b.lean()) < 1 * DEG, "%s rest lean %.2f", sp.id.c_str(), b.lean() / DEG);
            CHECK(length(Vec3{b.s.pos.x, 0, b.s.pos.z}) < .15f, "%s drifted %.3f", sp.id.c_str(), length(b.s.pos));
            float W = (sp.mass + sp.riderMass) * GRAV;
            CHECK(std::fabs(b.s.wheel[0].load + b.s.wheel[1].load - W) < W * .02f, "%s load %f vs %f", sp.id.c_str(),
                  b.s.wheel[0].load + b.s.wheel[1].load, W);
            CHECK(std::fabs(b.s.wheel[0].load / W - sp.frontWeight) < .04f, "%s front share", sp.id.c_str());
            // 1b. no weave or wobble: a lean pulse must die out at every speed, on the gas and on the brakes
            for (int brk = 0; brk < 2; brk++)
                for (float V : {5.f, 8.f, 12.f, 20.f, 30.f, 45.f, 60.f, 75.f, 86.f}) {
                    if (V > sp.topGearSpeed())
                        continue;
                    Bike k;
                    k.init(sp);
                    k.assists.antiWheelie = true;
                    k.reset({0, 0, 0}, 0, V);
                    k.s.gear = (int)sp.gears.size();
                    k.s.rpm = V / sp.wheel[1].radius * k.gearRatio(k.s.gear) * 30 / PI;
                    float peak = 0, late = 0;
                    sim(
                        k, 5,
                        [&](float t) {
                            Controls c;
                            c.lean = t > .5f && t < 1.2f ? .35f : 0;
                            c.throttle = brk ? 0 : clampf(.15f + (V - k.forwardSpeed()) * .3f, 0, 1);
                            c.brakeF = brk ? .1f : 0;
                            return c;
                        },
                        [&](float t) {
                            float l = std::fabs(k.lean()) / DEG;
                            peak = std::max(peak, l);
                            if (t > 3.5f)
                                late = std::max(late, l);
                        });
                    CHECK(k.s.crash == Crash::None && late < 4.5f && peak > 1.5f,
                          "%s weave at %.0f m/s brake %d: peak %.1f late %.1f", sp.id.c_str(), V, brk, peak, late);
                }
            // 2. launch and top speed (with TC / anti-wheelie as a normal rider would)
            b.reset({0, 0, 0}, 0);
            b.assists.antiWheelie = true;
            float t100 = -1, vmax = 0;
            sim(
                b, 45,
                [](float) {
                    Controls c;
                    c.throttle = 1;
                    c.tuck = true;
                    return c;
                },
                [&](float t) {
                    if (t100 < 0 && b.forwardSpeed() > 27.78f)
                        t100 = t;
                    vmax = std::max(vmax, b.forwardSpeed());
                });
            CHECK(b.s.crash == Crash::None, "%s crashed at full throttle", sp.id.c_str());
            CHECK(std::fabs(b.lean()) < 3 * DEG, "%s weaves at vmax: %.1f", sp.id.c_str(), b.lean() / DEG);
            if (sp.category == Category::Superbike) {
                CHECK(t100 > 2.4f && t100 < (sp.family.empty() ? 4.2f : 4.8f), "%s 0-100 %.2f", sp.id.c_str(), t100);
                CHECK(vmax * 3.6f > (sp.family.empty() ? 230 : 205) && vmax * 3.6f < (sp.family.empty() ? 325 : 335), "%s vmax %.0f", sp.id.c_str(), vmax * 3.6f);
            }
            // 3. braking from 100 with ABS
            float bd = 0;
            if (vmax > 28) {
                b.reset({0, 0, 0}, 0, 27.78f);
                float z0 = b.s.pos.z;
                sim(b, 6, [](float) {
                    Controls c;
                    c.brakeF = .9f;
                    c.brakeR = .3f;
                    c.body = -.5f;
                    return c;
                });
                bd = b.s.pos.z - z0;
                CHECK(b.s.crash == Crash::None, "%s crashed braking %d", sp.id.c_str(), (int)b.s.crash);
                CHECK(bd > 30 && bd < 75, "%s brake dist %.1f", sp.id.c_str(), bd);
            }
            // 4. steady cornering: held lean equals atan(v^2/(r g)) plus tyre-width effect
            float v0 = std::min(18.f, vmax * .6f), leanMax = 0, ay = 0;
            b.reset({0, 0, 0}, 0, v0);
            int n = 0;
            sim(
                b, 7,
                [&](float) {
                    Controls c;
                    c.lean = .7f;
                    c.throttle = clampf(.12f + (v0 - b.forwardSpeed()) * .25f, 0, .6f);
                    return c;
                },
                [&](float t) {
                    if (t > 4) {
                        leanMax += b.lean();
                        ay += std::fabs(dot(b.s.omega, Vec3{0, 1, 0})) * b.speed();
                        n++;
                    }
                });
            leanMax /= n;
            ay /= n;
            CHECK(b.s.crash == Crash::None, "%s fell in steady corner", sp.id.c_str());
            CHECK(leanMax > 18 * DEG, "%s lean only %.1f", sp.id.c_str(), leanMax / DEG);
            CHECK(std::fabs(std::atan(ay / GRAV) - leanMax) < 9 * DEG, "%s lean %.1f but ay needs %.1f", sp.id.c_str(),
                  leanMax / DEG, std::atan(ay / GRAV) / DEG);
            CHECK(b.heading() != 0 && dot(b.s.omega, Vec3{0, 1, 0}) < 0, "%s must turn right", sp.id.c_str());
            // 4b. flick left-right-left, then let go: must stand up on its own
            b.reset({0, 0, 0}, 0, v0);
            sim(b, 7, [&](float t) {
                Controls c;
                c.lean = t < 1 ? .7f : t < 2 ? -.7f : t < 3 ? .7f : 0;
                c.throttle = clampf(.12f + (v0 - b.forwardSpeed()) * .25f, 0, .6f);
                return c;
            });
            CHECK(b.s.crash == Crash::None && std::fabs(b.lean()) < 4 * DEG, "%s flick: lean %.1f crash %d", sp.id.c_str(),
                  b.lean() / DEG, (int)b.s.crash);
            // 5. wheelie: rider back + throttle, aid holds it near the balance point; without it the bike loops
            float wh = 0;
            b.assists.antiWheelie = false;
            b.reset({0, 0, 0}, 0, sp.category == Category::Trial ? 8.f : std::min(9.f, vmax * .4f));
            b.assists.tc = false;
            if (sp.category == Category::Trial) {
                b.assists.autoShift = false;
                b.s.gear = 5;
            }
            sim(
                b, 8,
                [&](float) {
                    Controls c;
                    c.throttle = 1;
                    c.body = -1;
                    return c;
                },
                [&](float) {
                    if (!b.s.wheel[0].grounded && b.pitch() > 12 * DEG)
                        wh += PHYS_DT;
                });
            // Hand-tuned machines must lift on the throttle alone. Catalogue ones may be too tame for that; trick_tests
            // checks that the wheelie and stoppie buttons work on every one of them.
            bool strong = sp.family.empty() && (sp.peakPower() > 25 || sp.category == Category::Trial);
            if (strong)
                CHECK(wh > 1.5f, "%s wheelie %.2fs", sp.id.c_str(), wh);
            b.assists.autoShift = true;
            CHECK(b.s.crash == Crash::None, "%s crash in aided wheelie %d", sp.id.c_str(), (int)b.s.crash);
            // 6. stoppie: ABS off, front brake, rider forward -> rear lifts
            float stp = 0;
            b.reset({0, 0, 0}, 0, std::min(16.f, vmax * .7f));
            b.assists.abs = false;
            sim(
                b, 1.6f,
                [&](float) {
                    Controls c;
                    c.brakeF = clampf(.9f - std::max(0.f, -b.pitch() - .15f) * 3.f -
                                          std::max(0.f, dot(b.s.omega, rotate(b.s.q, {1, 0, 0}))) * .4f,
                                      0, 1);
                    c.body = .8f;
                    return c;
                },
                [&](float) {
                    if (!b.s.wheel[1].grounded && b.s.wheel[0].grounded)
                        stp += PHYS_DT;
                });
            if (!offroad && sp.category != Category::Adventure && sp.family.empty())
                CHECK(stp > .05f, "%s stoppie %.2f", sp.id.c_str(), stp);
            b.assists.abs = b.assists.tc = true;
            // 7. landing from height: no explosion, settles
            float dropH = sp.category == Category::Motocross ? 3.f : offroad ? 1.8f : .8f;
            if (verbose)
                printf("--drop\n");
            b.reset({0, dropH, 0}, 0, 12);
            float maxH = 0;
            sim(
                b, 4,
                [&](float) {
                    Controls c;
                    c.throttle = .15f;
                    return c;
                },
                [&](float t) {
                    if (t > 1.2f)
                        maxH = std::max(maxH, b.s.pos.y);
                });
            CHECK(b.s.crash == Crash::None, "%s drop crash %d", sp.id.c_str(), (int)b.s.crash);
            CHECK(maxH < sp.cgHeight + dropH * .45f + .15f, "%s bounce %.2f", sp.id.c_str(), maxH);
            // 8. loose ground power slide: rear steps out but is caught
            if (verbose)
                printf("--slide\n");
            g.s = SURF_DIRT;
            b.reset({0, 0, 0}, 0, std::min(13.f, vmax * .5f));
            float maxBeta = 0;
            sim(
                b, 5,
                [&](float) {
                    Controls c;
                    c.lean = .6f;
                    c.throttle = .55f;
                    return c;
                },
                [&](float t) {
                    Vec3 l = rotate(conj(b.s.q), b.s.vel);
                    if (t > .5f && b.speed() > 4)
                        maxBeta = std::max(maxBeta, std::fabs(std::atan2(l.x, l.z)));
                });
            CHECK(!offroad || b.s.crash == Crash::None, "%s dirt slide crash %d beta %.0f", sp.id.c_str(), (int)b.s.crash,
                  maxBeta / DEG);
            b.assists.tc = true;
            g.s = SURF_ASPHALT;
            printf("%-8s %5.0f %5.0f | %5.2f %6.0f %5.1f | %5.1f %5.2f | %5.2f %5.2f | %5.2f %5.0f\n", sp.id.c_str(),
                   sp.peakPower(), sp.topGearSpeed() * 3.6f, t100, vmax * 3.6f, bd, leanMax / DEG, ay / GRAV, wh, stp, maxH,
                   maxBeta / DEG);
        }
    });
    jobsShutdown();
    if (!only) { // physics invariants
        Flat g;
        g.f = [](float, float) {
            return -1000.f;
        };
        Bike b;
        b.init(bikes[0]);
        b.reset({0, 0, 0}, 0, 20);
        b.assists.balance = 0;
        for (int i = 0; i < 1000; i++)
            b.step({}, g);
        CHECK(std::fabs(b.s.vel.y + GRAV) < .5f, "free fall %.2f", b.s.vel.y);
        auto air = [&](float thr, float br) {
            b.reset({0, 0, 0}, 0, 20);
            b.s.gear = 3;
            Controls c;
            c.throttle = thr;
            c.brakeR = br;
            for (int i = 0; i < 400; i++)
                b.step(c, g);
            return b.pitch();
        };
        float up = air(1, 0), dn = air(0, 1);
        CHECK(up > dn + 3 * DEG, "in-air throttle/brake pitch control %.1f vs %.1f", up / DEG, dn / DEG);
        Flat a;
        Bike c1, c2;
        c1.init(bikes[3]);
        c2.init(bikes[3]);
        c1.reset({}, 0, 10);
        c2.reset({}, 0, 10);
        Controls c;
        c.lean = .4f;
        c.throttle = .4f;
        for (int i = 0; i < 3000; i++) {
            c1.step(c, a);
            c2.step(c, a);
        }
        CHECK(!memcmp(&c1.s.pos, &c2.s.pos, sizeof(Vec3)), "determinism");
        Flat hill;
        hill.f = [](float, float z) {
            return z * .25f;
        };
        b.init(bikes[3]);
        b.reset({0, 0, 0}, 0);
        for (int i = 0; i < 4000; i++) {
            Controls h;
            h.brakeF = 1;
            h.brakeR = 1;
            b.step(h, hill);
        }
        CHECK(std::fabs(b.s.pos.z) < .6f, "holds on a hill, moved %.2f", b.s.pos.z);
        Flat step;
        step.f = [](float, float z) {
            return z > 6 ? .22f : 0.f;
        };
        step.s = SURF_ROCK;
        Ledge ledge;
        for (auto& s : bikes)
            if (s.category == Category::Trial) {
                b = Bike{};
                b.init(s);
                b.assists = {}; // the hill test above switched the balance aid off
                const float gas = s.family.empty() ? .5f : .9f;
                b.reset({0, 0, 0}, 0, 2.4f);
                for (int i = 0; i < 4000; i++) {
                    Controls t;
                    t.throttle = clampf(.12f + (2.6f - b.forwardSpeed()) * .3f, 0, gas); // a weaker engine gets more throttle
                    t.standing = true;
                    b.step(t, s.family.empty() ? (const IGround&)step : ledge); // hand-tuned machines take the harsher edge
                    if (i % 250 == 0)
                        trace("ledge", i * PHYS_DT, b);
                }
                CHECK(b.s.crash == Crash::None && b.s.pos.z > 6.8f, "%s climbs a 22 cm ledge, z=%.1f crash=%d", s.id.c_str(), b.s.pos.z,
                      (int)b.s.crash);
            }
        Ini i;
        i.parse("[a]\nx = 0.5 # c\ny=1, 2 3\n");
        CHECK(i.num("a.x", 0) == .5f && i.nums("a.y").size() == 3, "ini");
    }
    printf("%d checks, %d failed\n", gRun.load(), gFail.load());
    return gFail ? 1 : 0;
}
