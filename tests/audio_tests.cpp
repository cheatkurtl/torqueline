// Renders every engine offline and checks pitch, level, spectrum and real-time cost. "audio_tests out/" also writes WAV files.
#include <cstdio>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>
#include <cstring>
#include "audio/audio.h"
#include "core/util.h"
using namespace tl;
static int gFail = 0, gRun = 0;
#define CHECK(c, ...)                                                                                                            \
    do {                                                                                                                         \
        gRun++;                                                                                                                  \
        if (!(c)) {                                                                                                              \
            gFail++;                                                                                                             \
            printf("  FAIL audio:%d %s | ", __LINE__, #c);                                                                       \
            printf(__VA_ARGS__);                                                                                                 \
            printf("\n");                                                                                                        \
        }                                                                                                                        \
    } while (0)

static float tone(const std::vector<float>& x, float hz) {
    double re = 0, im = 0;
    for (size_t i = 0; i < x.size(); i++) {
        double w = .5 - .5 * std::cos(2 * 3.14159265358979 * i / x.size()), a = 2 * 3.14159265358979 * hz * i / AUDIO_RATE;
        re += x[i] * w * std::cos(a);
        im += x[i] * w * std::sin(a);
    }
    return (float)(std::sqrt(re * re + im * im) * 4 / x.size());
}

static void wav(const std::string& p, const std::vector<float>& s) {
    std::string o;
    auto u32 = [&](uint32_t v) {
        o.append((char*)&v, 4);
    };
    auto u16 = [&](uint16_t v) {
        o.append((char*)&v, 2);
    };
    uint32_t n = (uint32_t)s.size() * 2;
    o += "RIFF";
    u32(36 + n);
    o += "WAVEfmt ";
    u32(16);
    u16(1);
    u16(2);
    u32(AUDIO_RATE);
    u32(AUDIO_RATE * 4);
    u16(4);
    u16(16);
    o += "data";
    u32(n);
    for (float f : s)
        u16((uint16_t)(int16_t)(clampf(f, -1, 1) * 32767));
    writeFile(p, o.data(), o.size());
}

#ifdef TL_SANITIZED
static const double kBudget = 5; // instrumented code says nothing about real time
#else
static const double kBudget = .5;
#endif

int main(int argc, char** argv) {
    auto bikes = loadBikes(TL_SOURCE_DATA);
    static Audio A;
    A.init();
    for (auto& b : bikes) {
        EngineSpec e = engineSpec(b);
        EngineVoice v;
        v.init(e, 5);
        float rpm = b.redline * .6f;
        std::vector<float> x(AUDIO_RATE), warm(AUDIO_RATE / 2);
        VoiceParams p;
        p.on = 1;
        p.rpm = rpm;
        p.throttle = 1;
        p.load = 1;
        for (size_t i = 0; i + 128 <= warm.size(); i += 128)
            v.render(p, &warm[i], 128);
        for (size_t i = 0; i + 128 <= x.size(); i += 128)
            v.render(p, &x[i], 128);
        double rms = 0;
        float pk = 0;
        bool fin = true;
        for (float f : x) {
            rms += f * f;
            pk = std::max(pk, std::fabs(f));
            fin &= std::isfinite(f);
        }
        rms = std::sqrt(rms / x.size());
        float cyc = rpm / 60 / (b.strokes == 2 ? 1 : 2), fire = cyc * b.cylinders;
        float best = 0;
        int bh = 0;
        for (int h = 1; h <= 16; h++) {
            float t = tone(x, cyc * h);
            if (t > best) {
                best = t;
                bh = h;
            }
        }
        float off = tone(x, cyc * (bh + .5f));
        VoiceParams q = p;
        q.throttle = q.load = 0;
        for (size_t i = 0; i + 128 <= x.size(); i += 128)
            v.render(q, &x[i], 128);
        double ro = 0;
        for (float f : x)
            ro += f * f;
        ro = std::sqrt(ro / x.size());
        printf("%-8s fire %5.0f Hz  rms %.3f  peak %.2f  strongest order %2d (%.3f, between orders %.3f)  overrun rms %.3f\n",
               b.id.c_str(), fire, rms, pk, bh, best, off, ro);
        CHECK(fin && rms > .05 && rms < .8 && pk < 2.5f, "%s level", b.id.c_str());
        CHECK(best > off * 2.f, "%s is not harmonic", b.id.c_str());
        CHECK(ro < rms * .8 && ro > .002, "%s overrun", b.id.c_str());
    }
    AudioParams P;
    for (int i = 0; i < AUDIO_VOICES; i++) {
        A.setEngine(i, engineSpec(bikes[i % bikes.size()]));
        P.v[i].on = 1;
        P.v[i].rpm = 6000;
        P.v[i].throttle = P.v[i].load = 1;
        P.v[i].dist = i * 8.f;
    }
    P.speed = 40;
    P.skid[0] = P.skid[1] = 1.6f;
    P.slip[0] = P.slip[1] = 5;
    P.wload[0] = P.wload[1] = 1200;
    P.rain = .5f;
    P.space = .6f;
    std::vector<float> s(AUDIO_RATE * 2 * 4);
    double t = nowSec();
    for (int i = 0; i < AUDIO_RATE * 4; i += 480) {
        A.setParams(P);
        if (i % 24000 == 0) {
            A.play(Sfx::Thud);
            A.play(Sfx::Crash, .7f);
        }
        A.render(&s[i * 2], 480);
    }
    double load = (nowSec() - t) / 4;
    bool ok = true;
    float pk = 0;
    for (float f : s) {
        ok &= std::isfinite(f);
        pk = std::max(pk, std::fabs(f));
    }
    printf("full mix, 8 engines: %.1f %% of one core, peak %.2f\n", load * 100, pk);
    CHECK(ok && pk <= 1, "mix range");
    CHECK(load < kBudget, "real-time budget: %.2f", load);
    if (argc > 1) {
        makeDirs(argv[1]);
        for (auto& b : bikes) {
            static Audio a;
            a.init();
            a.setEngine(0, engineSpec(b));
            std::vector<float> o((size_t)AUDIO_RATE * 2 * 9);
            AudioParams q;
            q.v[0].on = 1;
            q.master = 1;
            float rpm = b.idle;
            int gear = 0;
            for (int i = 0; i < AUDIO_RATE * 9; i += 480) {
                float tm = i / (float)AUDIO_RATE;
                if (tm < 1.5f)
                    rpm = b.idle;
                else if (tm < 6) {
                    rpm += b.redline * (.006f - gear * .0012f);
                    if (rpm > b.redline * .97f && gear < 3) {
                        rpm *= .72f;
                        gear++;
                    }
                    rpm = std::min(rpm, b.redline);
                } else
                    rpm = std::max(b.idle, rpm - b.redline * .0032f);
                q.v[0].rpm = rpm;
                q.v[0].throttle = q.v[0].load = tm > 1.5f && tm < 6;
                a.setParams(q);
                a.render(&o[(size_t)i * 2], 480);
            }
            wav(std::string(argv[1]) + "/" + b.id + ".wav", o);
        }
    }
    printf("%d checks, %d failed\n", gRun, gFail);
    return gFail != 0;
}
