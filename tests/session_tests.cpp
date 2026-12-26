// Whole events ridden by AI on the real physics, plus replay, telemetry and save round trips. "session_tests <event>" runs one event verbosely.
#include <cstdio>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>
#include <cstring>
#include "core/jobs.h"
#include "game/sim_session.h"
using namespace tl;
static int gFail = 0, gRun = 0;
#define CHECK(c, ...)                                                                                                            \
    do {                                                                                                                         \
        gRun++;                                                                                                                  \
        if (!(c)) {                                                                                                              \
            gFail++;                                                                                                             \
            printf("  FAIL session:%d %s | ", __LINE__, #c);                                                                     \
            printf(__VA_ARGS__);                                                                                                 \
            printf("\n");                                                                                                        \
        }                                                                                                                        \
    } while (0)

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    jobsInit();
    static World w;
    w.generate();
    auto bikes = loadBikes(TL_SOURCE_DATA);
    auto bikeFor = [&](Category c) -> const BikeSpec& {
        for (auto& b : bikes)
            if (b.category == c)
                return b;
        return bikes[0];
    };
    const char* only = argc > 1 && argv[1][0] != '-' ? argv[1] : nullptr;
    Session keep;
    keep.init(&w, &bikes);
    if (only && !strcmp(only, "rest")) {
        keep.playerIsAi = true;
        keep.startEvent(w.findEvent("mx_tt"), bikes[0], {}, {}, .5f);
        for (int i = 0; i < 2000; i++)
            keep.step({}, .02);
    }
    // "keys": a person on a keyboard. On/off keys, decisions every 0.1 s, 0.2 s reaction time, beginner and sport assists.
    if (!only || !strcmp(only, "keys"))
        for (const char* id : {"ring_tt", "mx_tt", "pass"})
            for (int preset = 0; preset < 2; preset++) {
                Session s;
                s.init(&w, &bikes);
                Assists as;
                as.antiWheelie = preset == 0;
                as.stability = preset == 0 ? .8f : .35f;
                int ev = w.findEvent(id);
                s.startEvent(ev, bikeFor(w.events[ev].cat), {}, as, .5f);

                struct Keys {
                    int lean = 0;
                    bool gas = false, brake = false;
                };

                std::vector<Keys> delay(10);
                Keys now;
                float lean = 0, thr = 0, brk = 0, off = 0;
                int crashes = 0, tick = 0;
                auto ramp = [](float& x, float to, float up, float dn) {
                    float r = std::fabs(to) > std::fabs(x) && to * x >= 0 ? up : dn;
                    x += clampf(to - x, -r * .02f, r * .02f);
                };
                auto& me = s.agents[0];
                for (; s.time < 90 && s.phase != Phase::Finished; tick++) {
                    float v = me.bike.speed(), look = 7 + v * 1.25f;
                    PathPt q = s.path()->at(me.s + look);
                    const float T = .45f, yaw = me.bike.s.omega.y; // people steer for where the bike will be, not where it is
                    Vec3 d = q.p - (me.bike.s.pos + me.bike.s.vel * T);
                    float h = me.bike.heading() + yaw * T, right = -d.x * std::cos(h) + d.z * std::sin(h);
                    float want = me.bike.stickForCurvature(2 * right / std::max(9.f, d.x * d.x + d.z * d.z));
                    if (tick % 5 == 0) {
                        now.lean = want > std::min(.85f, lean + .04f) ? 1 : want < std::max(-.85f, lean - .04f) ? -1 : 0;
                        float lim = 99;
                        for (float ds = 0; ds < 160; ds += 8) { // brakes early enough for the slowest point ahead
                            float vs = me.line->speed(me.s + ds) * .80f;
                            lim = std::min(lim, std::sqrt(vs * vs + 2 * 3.5f * std::max(0.f, ds - v * .4f)));
                        }
                        now.gas = v < lim;
                        now.brake = v > lim * 1.10f;
                    }
                    delay.push_back(now);
                    Keys k = delay[delay.size() - 11];
                    ramp(lean, (float)k.lean, 2.6f, 4.8f);
                    ramp(thr, k.gas ? 1.f : 0, 4.5f, 9);
                    ramp(brk, k.brake ? .85f : 0, 3.4f, 9);
                    Controls c;
                    c.lean = lean * (preset == 0 ? .92f : 1);
                    c.throttle = thr;
                    c.brakeF = brk;
                    c.body = clampf(thr * .35f * (1 - smooth(8, 25, v)) - brk * .55f, -.6f, .5f);
                    c.standing = !strcmp(id, "mx_tt") && v > 6;
                    s.step(c, .02);
                    for (auto& x : s.events)
                        crashes += x.type == SimEv::Crash && x.agent == 0;
                    s.events.clear();
                    off += std::fabs(me.lat) > 5 ? .02f : 0;
                }
                printf("keys %-8s preset %d: %5.0f m in %.0f s, %d crashes, %.1f s off line\n", id, preset, me.total, s.time,
                       crashes, off);
                CHECK(me.total > 600, "keyboard rider got only %.0f m", me.total);
                // single runs scatter: with tiny changes to the settings both v1.1.1 and this version reach 3 on the pass
                CHECK(crashes <= (preset == 0 ? 3 : 5), "%d crashes", crashes);
            }
    if (!only || !strcmp(only, "wet")) // rain: everybody still gets round
        for (const char* id : {"ring_race", "mx_race", "sm_race"}) {
            w.wet = 1;
            Session s;
            s.init(&w, &bikes);
            s.playerIsAi = true;
            int ev = w.findEvent(id);
            s.startEvent(ev, bikeFor(w.events[ev].cat), {}, {}, .7f);
            s.agents[0].bike.assists.stability = 1;
            s.agents[0].bike.assists.antiWheelie = true;
            int crashes = 0;
            while (s.time < 100) {
                s.step({}, .02);
                for (auto& x : s.events)
                    crashes += x.type == SimEv::Crash;
                s.events.clear();
            }
            float lo = 1e9f, hi = 0;
            for (auto& a : s.agents) {
                lo = std::min(lo, a.total);
                hi = std::max(hi, a.total);
            }
            printf("wet %-9s %d riders, %d crashes in 100 s, %.0f to %.0f m\n", id, (int)s.agents.size(), crashes, lo, hi);
            CHECK(crashes <= 8, "%d crashes in the rain", crashes);
            CHECK(lo > 500, "slowest rider only %.0f m", lo);
            if (!strcmp(id, "ring_race")) // litre bikes must get their power down too
                CHECK(lo > .8f * hi, "field torn apart: %.0f to %.0f m", lo, hi);
            w.wet = 0;
        }
    for (auto& e : w.events) {
        if (e.kind == EventKind::Trial || e.kind == EventKind::Stunt)
            continue;
        if (only && e.id != only)
            continue;
        Session s;
        s.init(&w, &bikes);
        s.playerIsAi = true;
        s.startEvent(w.findEvent(e.id), bikeFor(e.cat), {}, {}, .7f);
        s.agents[0].bike.assists.antiWheelie = true;
        s.agents[0].bike.assists.stability = 1;
        double t0 = nowSec();
        int crashes = 0, resets = 0;
        float vmax = 0;
        double limit = s.agents[0].line->parTime() * e.laps * 1.9 + 30;
        while (s.phase != Phase::Finished && s.time < limit) {
            s.step({}, .02);
            if (only && argc > 2) {
                static std::vector<std::string> log;
                auto& a = s.agents[0];
                auto& W = a.bike.s.wheel;
                char b[300];
                snprintf(
                    b, sizeof b,
                    "      s%6.0f v%5.1f vt%5.1f lean%4.0f cmd%5.2f k%6.3f thr%.2f/%.2f bF%.2f g%d sat %.2f %.2f slipL %.1f %.1f slipS %.1f %.1f load %4.0f %4.0f lat%5.1f pit%3.0f surf%d\n",
                    a.s, a.bike.speed(), a.line->speed(a.s), a.bike.lean() / DEG, a.ctl.lean, a.line->curv(a.s), a.ctl.throttle,
                    a.bike.s.throttle, a.ctl.brakeF, a.bike.s.gear, W[0].sat, W[1].sat, W[0].slipLong, W[1].slipLong,
                    W[0].slipLat, W[1].slipLat, W[0].load, W[1].load, a.lat, a.bike.pitch() / DEG, W[1].surf);
                log.push_back(b);
                static int post = 0;
                for (auto& q : s.events)
                    if (q.type == SimEv::Reset && q.agent == 0)
                        post = 1;
                if (post && post < 160 && argc > 3) {
                    if (post % 6 == 1)
                        printf("  R%s", b);
                    post++;
                }
                for (auto& q : s.events)
                    if (q.type == SimEv::Crash && q.agent == 0) {
                        for (size_t i = log.size() > 70 ? log.size() - 70 : 0; i < log.size(); i += 4)
                            printf("%s", log[i].c_str());
                        log.clear();
                    }
            }
            for (auto& q : s.events) {
                if (q.type == SimEv::Crash) {
                    crashes++;
                    if (only)
                        printf("    crash agent %d type %d at t %.1f s %.0f lat %.1f v %.1f\n", q.agent,
                               (int)s.agents[q.agent].bike.s.crash, s.clock, s.agents[q.agent].s, s.agents[q.agent].lat,
                               s.agents[q.agent].bike.speed());
                }
                if (q.type == SimEv::Reset) {
                    resets++;
                    if (only && !crashes)
                        printf("    reset %d s %.0f\n", q.agent, s.agents[q.agent].s);
                }
            }
            s.events.clear();
            vmax = std::max(vmax, s.agents[0].bike.speed());
            if (only && argc > 2 && std::fmod(s.time, 2.0) < .02) {
                auto& a = s.agents[0];
                printf("  t%6.1f s%6.0f lat%5.1f v%5.1f target%5.1f lean%4.0f gear%d thr%.2f\n", s.time, a.s, a.lat,
                       a.bike.speed(), a.line->speed(a.s), a.bike.lean() / DEG, a.bike.s.gear, a.ctl.throttle);
            }
        }
        double el = nowSec() - t0;
        int done = 0;
        for (auto& a : s.agents)
            done += a.lap;
        printf("%-10s %s  best %s  par %s  place %d  laps by all %d  crashes %d resets %d  vmax %.0f km/h  | %.0fx real time\n",
               e.id.c_str(), s.phase == Phase::Finished ? "finished" : "TIMEOUT ", fmtTime(s.agents[0].bestLap).c_str(),
               fmtTime(s.medalTime[2]).c_str(), s.agents[0].place, done, crashes, resets, vmax * 3.6f, s.time / el);
        CHECK(s.phase == Phase::Finished, "%s: lap %d s %.0f", e.id.c_str(), s.agents[0].lap, s.agents[0].s);
        CHECK(crashes <= (int)s.agents.size() * e.laps, "%s: %d crashes", e.id.c_str(), crashes);
        CHECK(s.replay.frames() > 60 * (std::min(s.time, 700.0) - 3), "%s: replay %d frames", e.id.c_str(), s.replay.frames());
        if (e.id == "sm_race")
            keep = std::move(s);
    }
    if (!only || !strcmp(only, "rest")) { // replay fidelity and file handling
        Replay& r = keep.replay;
        int n = r.frames();
        BikeState st;
        bool a, b;
        CHECK(n > 100 && r.sample(0, (n - 2) / 60.f, st, a, b), "no replay");
        CHECK(length(st.pos - keep.agents[0].bike.s.pos) < 3, "replay end %.2f m off",
              length(st.pos - keep.agents[0].bike.s.pos));
        std::string p = userDir() + "/test_tmp.tqr";
        Replay q;
        CHECK(r.save(p) && q.load(p), "save/load");
        CHECK(q.frames() == n && q.riders.size() == r.riders.size() && !memcmp(q.data.data(), r.data.data(), 64), "content");
        std::string d;
        readFile(p, d);
        d.resize(d.size() / 2);
        writeFile(p, d.data(), d.size());
        CHECK(!q.load(p), "truncated file accepted");
        d = "TQR2garbage-garbage-garbage";
        writeFile(p, d.data(), d.size());
        CHECK(!q.load(p), "garbage accepted");
        remove(p.c_str());
        { // lateral g is horizontal and matches the lean angle while cornering
            Session g;
            g.init(&w, &bikes);
            g.playerIsAi = true;
            g.startEvent(w.findEvent("ring_tt"), bikeFor(Category::Superbike), {}, {}, .6f);
            g.agents[0].bike.assists.stability = 1;
            for (int i = 0; i < 3500; i++) {
                g.step({}, .02);
                g.events.clear();
            }
            double lg = 0, gg = 0;
            for (auto& t : g.telemetry.s)
                if (t.speed > 8 && std::fabs(t.lean) > 15 && std::fabs(t.lean) < 55) {
                    lg += std::tan(std::fabs(t.lean) * DEG);
                    gg += t.lean > 0 ? t.gLat : -t.gLat;
                }
            printf("lateral g: sum %.0f, from lean %.0f, rode %.0f m\n", gg, lg, g.agents[0].total);
            CHECK(lg > 300 && gg > .7 * lg && gg < 1.3 * lg, "lateral g sum %.0f, from lean %.0f", gg, lg);
        }
        std::string c = userDir() + "/test_tmp.csv";
        CHECK(keep.telemetry.csv(c), "csv");
        readFile(c, d);
        CHECK(d.size() > 10000 && d.find("speed_ms") != std::string::npos, "csv content");
        remove(c.c_str());
        Replay ring;
        ring.maxFrames = 50;
        ring.riders.resize(1);
        for (int i = 0; i < 173; i++) {
            BikeState x{};
            x.pos = {i * .1f, 0, 0};
            x.q = {0, 0, 0, 1};
            ring.push({packState(x, false, false)});
        }
        CHECK(ring.frames() == 50 && ring.sample(0, 0, st, a, b) && std::fabs(st.pos.x - 12.3f) < .02f, "ring start %.2f",
              st.pos.x);
        Session f;
        f.init(&w, &bikes);
        f.startFree(bikes[0], {}, {}, w.spawn, w.spawnHeading);
        Controls c1;
        c1.throttle = 1;
        for (int i = 0; i < 300; i++)
            f.step(c1, .02);
        CHECK(f.player().bike.speed() > 5, "free ride %.1f", f.player().bike.speed());
        f.player().bike.s.crash = Crash::Impact;
        for (int i = 0; i < 300; i++)
            f.step({}, .02);
        CHECK(f.player().bike.s.crash == Crash::None, "auto respawn");
        f.player().bike.s.pos = {WHALF + 500, 50, 0};
        f.step({}, .05);
        f.step({}, .05);
        CHECK(std::fabs(f.player().bike.s.pos.x) < WHALF, "world edge");
        Session t;
        t.init(&w, &bikes);
        for (auto& e : w.events)
            if (e.kind == EventKind::Trial || e.kind == EventKind::Stunt) {
                CHECK(t.startEvent(w.findEvent(e.id), bikeFor(e.cat), {}, {}, .5f), "start");
                for (int i = 0; i < 10000 && t.phase != Phase::Finished; i++)
                    t.step({}, .02);
                CHECK(t.phase == Phase::Finished && t.result.valid && t.result.medal == 0, "%s idle player: phase %d medal %d",
                      e.id.c_str(), (int)t.phase, t.result.medal);
            }
    }
    printf("%d checks, %d failed\n", gRun, gFail);
    jobsShutdown();
    return gFail != 0;
}
