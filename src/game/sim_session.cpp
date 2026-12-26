#include "sim_session.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include "core/jobs.h"
#include "core/profiler.h"

namespace tl {
std::string fmtTime(double t) {
    if (t <= 0 || t > 35999)
        return "--:--.---";
    int ms = (int)std::lround(t * 1000), m = ms / 60000;
    char b[32];
    snprintf(b, sizeof b, "%d:%02d.%03d", m, ms / 1000 % 60, ms % 1000);
    return b;
}

static const char* kNames[] = {"Jonas Fink", "Mara Voss",   "Emil Krafft", "Lina Sturm", "Theo Brandt",
                               "Nora Helm",  "Finn Lorenz", "Ida Falk",    "Ben Arndt",  "Romy Keil"};

const Path* Session::path() const {
    const EventDef* e = event();
    if (!e || e->path < 0 || e->kind == EventKind::Trial || e->kind == EventKind::Stunt)
        return nullptr;
    return &w_->paths[e->path];
}

const std::vector<Vec3>* Session::trialGates() const {
    const EventDef* e = event();
    return e && e->kind == EventKind::Trial ? &w_->trialSections[e->path] : nullptr;
}

static void setupAgent(Agent& a, const BikeSpec& b, const Setup& s, const Assists& as) {
    a.bike.init(b, s);
    a.bike.assists = as;
    a.col[0] = b.color;
    a.col[1] = b.color2;
    a.col[2] = b.color3;
}

static Setup forWeather(const World& w, const BikeSpec& s,
                        Setup q) { // stock slicks come off when it is wet; an explicit choice stays
    if (w.wet > .3f && q.tyre < 0 && s.tyre == Tyre::Slick)
        q.tyre = (int)Tyre::Sport;
    return q;
}

void Session::beginRecording() {
    replay.clear();
    for (auto& a : agents) {
        ReplayRider r;
        r.bike = a.bike.spec.id;
        r.name = a.name;
        for (int c = 0; c < 3; c++) {
            r.color[c * 3] = a.col[c].x;
            r.color[c * 3 + 1] = a.col[c].y;
            r.color[c * 3 + 2] = a.col[c].z;
        }
        replay.riders.push_back(r);
    }
    if (event())
        replay.event = event()->id;
    telemetry.s.clear();
    recAcc_ = telAcc_ = 0;
    dist_ = 0;
}

void Session::startFree(const BikeSpec& b, const Setup& su, const Assists& as, Vec3 pos, float hd) {
    ev_ = -1;
    phase = Phase::Free;
    pb_ = b;
    psu_ = su;
    pas_ = as;
    agents.clear();
    agents.resize(1);
    setupAgent(agents[0], b, forWeather(*w_, b, su), as);
    agents[0].name = "Du";
    GroundHit g = w_->ground(pos.x, pos.z, pos.y + 1.5f);
    agents[0].bike.reset({pos.x, g.h, pos.z}, hd);
    time = clock = 0;
    acc_ = 0;
    tricks = {};
    result = {};
    events.clear();
    beginRecording();
}

void Session::place(Agent& a, float s, float lat, float speed) {
    const Path& p = *path();
    PathPt q = p.at(s);
    Vec3 g{q.p.x + q.dir.y * lat, 0, q.p.z - q.dir.x * lat};
    g.y = w_->ground(g.x, g.z, q.p.y + 2).h;
    a.bike.reset(g, std::atan2(q.dir.x, q.dir.y), speed);
    a.hint = -1;
    float l;
    a.s = p.project(g.x, g.z, l, a.hint);
    a.lat = l;
    a.wasDown[0] = a.wasDown[1] = true;
    a.crashT = a.stuckT = a.offT = 0;
    a.bot.offset = a.bot.wantOffset = 0;
    if (a.line) {
        Vec3 ln = a.line->at(a.s);
        a.bot.offset = (g.x - ln.x) * q.dir.y - (g.z - ln.z) * q.dir.x;
    }
    a.bot.thr = a.bot.brk = 0;
    a.wasCrashed = false;
}

bool Session::startEvent(int ev, const BikeSpec& b, const Setup& su, const Assists& as, float diff, uint32_t seed) {
    if (ev < 0 || ev >= (int)w_->events.size())
        return false;
    ev_ = ev;
    pb_ = b;
    psu_ = su;
    pas_ = as;
    diff_ = diff;
    seed_ = seed;
    const EventDef& e = w_->events[ev];
    int n = 1 + (e.kind == EventKind::Race ? e.rivals : 0);
    agents.clear();
    agents.resize(n);
    Rng r(seed * 31 + 7);
    std::vector<const BikeSpec*> pool;
    for (auto& k : *bikes_)
        if (k.category == e.cat && k.family.empty()) // rivals ride the hand-made machines
            pool.push_back(&k);
    if (pool.empty())
        pool.push_back(&b);
    setupAgent(agents[0], b, forWeather(*w_, b, su), as);
    agents[0].name = "Du";
    const Path* p = path();
    int nameOff = (int)(r.next() % 10);
    for (int i = 1; i < n; i++) {
        Agent& a = agents[i];
        const BikeSpec& k = *pool[i % pool.size()];
        setupAgent(a, k, forWeather(*w_, k, {}), {});
        a.ai = true;
        a.bike.assists.antiWheelie = true;
        a.bike.assists.stability = 1;
        a.name = kNames[(nameOff + i) % 10];
        a.skill = clampf(lerpf(.35f, 1.f, diff) - .06f * (i - 1) + r.range(-.03f, .03f), .15f, 1.f);
        a.bot.seed = r.next();
        static const Vec3 pal[] = {{.80f, .08f, .05f}, {.05f, .22f, .75f}, {.95f, .50f, .02f}, {.06f, .50f, .16f},
                                   {.90f, .82f, .06f}, {.45f, .08f, .55f}, {.05f, .55f, .60f}};
        a.col[0] = pal[(i + nameOff) % 7];
        a.col[1] = i & 1 ? Vec3{.04f, .04f, .05f} : Vec3{.8f, .8f, .8f};
        a.col[2] = i & 1 ? Vec3{.85f, .85f, .85f} : pal[(i + 3) % 7];
    }
    if (p) {
        parallelFor(n, 1, [&](int x, int y) {
            for (int i = x; i < y; i++) {
                agents[i].line = std::make_shared<RacingLine>();
                agents[i].line->build(*w_, *p, agents[i].bike, i == 0 ? .90f : agents[i].skill);
            }
        });
        float t = agents[0].line->parTime() * (p->closed ? 1 : 1);
        medalTime[2] = t * 1.06f;
        medalTime[1] = t * 1.18f;
        medalTime[0] = t * 1.38f;
    }
    restart();
    return true;
}

void Session::restart() {
    const EventDef* e = event();
    if (!e) {
        if (!agents.empty())
            startFree(pb_, psu_, pas_, agents[0].bike.s.pos, agents[0].bike.heading());
        return;
    }
    const int n = (int)agents.size();
    const Path* p = path();
    int slot = e->kind == EventKind::Race ? n / 2 : 0;
    for (int i = 0; i < n; i++) {
        Agent& a = agents[i];
        int g = i == 0 ? slot : (i <= slot ? i - 1 : i);
        a.cp = 0;
        a.lap = 0;
        a.total = 0;
        a.place = g + 1;
        a.lapStart = a.lastLap = a.bestLap = a.finish = 0;
        a.done = false;
        if (p) {
            float hw = p->halfWidth, lat = hw > 3 ? (g % 3 - 1) * hw * .5f : (g & 1 ? .45f : -.45f);
            float back = hw > 3 ? 4 + (g / 3) * 6.f + (g % 3) * 1.2f : 3 + g * 4.f;
            place(a, p->closed ? p->len - back : 26 - back, n == 1 ? 0 : lat, 0);
            a.total = p->closed ? -back : 0;
        } else {
            a.bike.reset(e->start, e->heading);
            a.wasDown[0] = a.wasDown[1] = true;
            a.wasCrashed = false;
            a.crashT = 0;
        }
    }
    phase = Phase::Countdown;
    countdown = 3.6f;
    beep_ = 4;
    time = clock = 0;
    acc_ = 0;
    gate = 1;
    penalties = 0;
    dab_ = trialMoved_ = false;
    dabT_ = 0;
    tricks = {};
    banked_ = 0;
    result = {};
    events.clear();
    beginRecording();
}

void Session::respawn(int i, bool toTrack) {
    Agent& a = agents[i];
    const EventDef* e = event();
    if (path()) {
        place(a, a.s, clampf(a.lat, -path()->halfWidth * .5f, path()->halfWidth * .5f), a.ai ? 5.f : 0);
    } else if (const auto* g = trialGates()) {
        int k = std::clamp(gate - 1, 0, (int)g->size() - 1), m = std::min(k + 1, (int)g->size() - 1);
        Vec3 d = (*g)[m] - (*g)[k];
        float hd = m == k ? a.bike.heading() : std::atan2(d.x, d.z);
        Vec3 q = (*g)[k];
        q.y = w_->ground(q.x, q.z, q.y + 2).h;
        a.bike.reset(q, hd);
    } else {
        Vec3 q = a.bike.s.pos;
        float hd = a.bike.heading();
        GroundHit h = w_->ground(q.x, q.z, q.y + .5f);
        if (e && e->kind == EventKind::Stunt && length(q - e->start) > 160) {
            q = e->start;
            hd = e->heading;
        } else if (toTrack || q.y < WATER_Y + .3f || h.n.y < .80f || std::fabs(q.x) > WHALF - 30 || std::fabs(q.z) > WHALF - 30)
            q = w_->respawnPoint(q, hd);
        else {
            SolidHit sh;
            for (int k = 0; k < 12 && w_->solid(q + Vec3{0, .5f, 0}, .7f, sh); k++)
                q += Vec3{sh.n.x, 0, sh.n.z} * (sh.depth + .4f);
        }
        q.y = w_->ground(q.x, q.z, q.y + 1).h;
        a.bike.reset(q, hd);
    }
    a.crashT = 0;
    a.stuckT = 0;
    a.wasCrashed = false;
    a.wasDown[0] = a.wasDown[1] = true;
    events.push_back({SimEv::Reset, i});
}

void Session::progress(Agent& a, int i, float dt) {
    const Path* p = path();
    if (!p || phase == Phase::Countdown)
        return;
    float lat, old = a.s, s = p->project(a.bike.s.pos.x, a.bike.s.pos.z, lat, a.hint), d = s - old;
    if (p->closed) {
        if (d > p->len / 2)
            d -= p->len;
        if (d < -p->len / 2)
            d += p->len;
    }
    if (std::fabs(d) > 40) {
        a.hint = -1;
        return;
    }
    a.s = s;
    a.lat = lat;
    bool in = std::fabs(lat) < p->halfWidth + 5;
    a.offT = in ? 0 : a.offT + dt;
    if (a.done || phase != Phase::Running) {
        return;
    }
    const EventDef& e = *event();
    float seg = p->len / CHECKPOINTS;
    a.total = (float)a.lap * p->len + s;
    if (p->closed && a.cp == 0 && s > p->len * .75f)
        a.total -= p->len;
    if (p->closed && a.cp >= CHECKPOINTS - 1 && s < seg)
        a.total += p->len;
    if (in && a.cp < CHECKPOINTS - 1) {
        float c = (a.cp + 1) * seg;
        if (s >= c && s < c + seg * .9f) {
            a.cp++;
            if (i == 0)
                events.push_back({SimEv::Checkpoint, 0, (float)a.cp});
        } else if (i == 0 && s >= c + seg * .9f && s < c + seg * 3 && a.cp > 0) {
            events.push_back({SimEv::Cut, 0});
            place(a, c - 4, 0, 0);
        }
    }
    bool cross = p->closed ? (d > 0 && old > p->len * .9f && s < p->len * .1f) : s >= p->len - 6;
    if (cross && a.cp >= CHECKPOINTS - 1) {
        a.lastLap = clock - a.lapStart;
        a.lapStart = clock;
        a.cp = 0;
        a.lap++;
        bool best = a.bestLap == 0 || a.lastLap < a.bestLap;
        if (best)
            a.bestLap = a.lastLap;
        if (i == 0)
            events.push_back({best ? SimEv::BestLap : SimEv::Lap, 0, (float)a.lastLap});
        if (a.lap >= e.laps) {
            a.done = true;
            a.finish = clock;
            a.total = 1e6f - a.place;
            if (i == 0)
                finishPlayer();
        }
    }
}

void Session::finishPlayer() {
    const EventDef& e = *event();
    Agent& a = agents[0];
    phase = Phase::Finished;
    result = {};
    result.valid = true;
    result.time = a.finish;
    result.best = a.bestLap;
    result.place = a.place;
    result.penalties = penalties;
    result.score = banked_;
    if (e.kind == EventKind::Race)
        result.medal = a.place <= 3 ? 4 - a.place : 0;
    else if (e.kind == EventKind::TimeTrial)
        result.medal = a.bestLap <= medalTime[2] ? 3 : a.bestLap <= medalTime[1] ? 2 : a.bestLap <= medalTime[0] ? 1 : 0;
    else if (e.kind == EventKind::Trial)
        result.medal = penalties <= 1 ? 3 : penalties <= 5 ? 2 : penalties <= 10 ? 1 : 0;
    else
        result.medal = banked_ >= 12000 ? 3 : banked_ >= 6000 ? 2 : banked_ >= 2500 ? 1 : 0;
    events.push_back({SimEv::Finish, 0, (float)result.medal});
}

// Turns the trick stick into a body position. Down = wheelie, up = stoppie; once up, any direction keeps it up and picks the variant.
void Session::poseTrick(Agent& a, Controls& c, float dt) {
    Bike& b = a.bike;
    BikeState& s = b.s;
    const int sec = stickSector(c.trickX, c.trickY);
    const bool f = s.wheel[0].grounded, r = s.wheel[1].grounded;
    const float v = b.forwardSpeed(), help = b.assists.trick;
    if (s.crash != Crash::None) {
        mode_ = TrickMode::None;
        s.trick = 0;
        return;
    }
    int want = TK_NONE;
    if (!f && !r) {
        mode_ = TrickMode::Air;
        const float left = b.timeToLand(*w_);
        if (s.airTime > .08f && !(help >= .5f && left < .30f)) // with help the rider is back on the pegs in time
            want = trickFor(TrickMode::Air, sec, c.trickMod);
    } else {
        if (mode_ == TrickMode::Air) {
            if (s.trick && modeT_ > .22f && help < .5f)
                s.crash = Crash::Impact; // landed without hands or feet where they belong
            mode_ = TrickMode::None;
        }
        if (sec < 0)
            mode_ = TrickMode::None;
        else if (mode_ == TrickMode::None && v > 1.2f)
            mode_ = sec >= 3 && sec <= 5 ? TrickMode::Wheelie : sec == 7 || sec <= 1 ? TrickMode::Stoppie : TrickMode::Cruise;
        if (mode_ == TrickMode::Stoppie && v < 2.2f)
            mode_ = TrickMode::None;
        const bool freeWheelie = !f && r && b.pitch() > 12 * DEG && c.body < -.5f; // held the classic way with weight and throttle
        if (mode_ == TrickMode::Wheelie || (freeWheelie && mode_ == TrickMode::Cruise)) {
            if (mode_ == TrickMode::Wheelie) {
                c.wheelie = true;
                c.body = -1;
                c.brakeF = 0;
                c.throttle = std::max(c.throttle, v < 17 ? .62f : .40f);
            }
            if (!f && b.pitch() > 14 * DEG)
                want = trickFor(TrickMode::Wheelie, sec, false);
        } else if (mode_ == TrickMode::Stoppie) {
            c.stoppie = true;
            c.body = .8f;
            c.throttle = 0;
            c.brakeF = std::max(c.brakeF, r ? .62f : .30f);
            if (!r && b.pitch() < -9 * DEG)
                want = trickFor(TrickMode::Stoppie, sec, false);
        } else if (mode_ == TrickMode::Cruise && f && r && v > 4)
            want = trickFor(TrickMode::Cruise, sec, false);
    }
    if (want != s.trick) {
        s.trick = (uint8_t)want;
        modeT_ = 0;
    } else
        modeT_ += dt;
}

void Session::bank() {
    TrickState& t = tricks;
    float p = t.combo * std::max(1, t.mult);
    t.score += p;
    if (phase != Phase::Finished)
        banked_ += p;
    t.bestCombo = std::max(t.bestCombo, p);
    events.push_back({SimEv::Trick, 0, p, agents[0].bike.s.pos, "Combo"});
    t.combo = 0;
    t.mult = 0;
    t.last = -1;
    t.used = 0;
    t.flipsUsed = 0;
    t.chain.clear();
    t.label.clear();
}

void Session::trick(float dt) {
    TrickState& t = tricks;
    const Bike& b = agents[0].bike;
    const BikeState& s = b.s;
    float v = std::fabs(b.forwardSpeed());
    Vec3 fw = rotate(s.q, {0, 0, 1});
    bool f = s.wheel[0].grounded, r = s.wheel[1].grounded;
    if (s.crash != Crash::None) {
        if (t.combo + t.pending > 0)
            events.push_back({SimEv::Trick, 0, -(t.combo + t.pending), s.pos, "Combo verloren"});
        TrickState n; // keep only what is already safe
        n.score = t.score;
        n.bestWheelie = t.bestWheelie;
        n.bestStoppie = t.bestStoppie;
        n.bestAir = t.bestAir;
        n.bestCombo = t.bestCombo;
        t = n;
        return;
    }
    auto link = [&](const std::string& name, bool fresh) { // a new element: longer chain, higher multiplier
        t.mult = std::min(t.mult + (fresh ? 1 : 0), 20);
        t.mult = std::max(t.mult, 1);
        if (t.chain.empty() || t.chain.back() != name)
            t.chain.push_back(name);
        if (t.chain.size() > 6)
            t.chain.erase(t.chain.begin());
        t.label = name;
        t.idle = 0;
    };
    float slope = r ? std::asin(clampf(dot(s.wheel[1].normal, normalize(Vec3{fw.x, 0, fw.z})), -1, 1)) : 0,
          rel = b.pitch() + slope;
    int cur = -1;
    float gain = 0;
    auto run = [&](float& x, bool on, float& best) {
        if (on) {
            x += dt;
            best = std::max(best, x);
        } else
            x = std::max(0.f, x - dt * 4);
        return on && x > .45f;
    };
    float dummy = 0;
    float beta = v > 4 ? std::fabs(wrapPi(std::atan2(s.vel.x, s.vel.z) - b.heading())) : 0;
    if (run(t.wheelie, r && !f && rel > 9 * DEG && v > 1.5f, t.bestWheelie)) {
        cur = 0;
        gain = 90 + 260 * sat(rel / 1.0f) + v * 5;
    }
    if (run(t.stoppie, f && !r && b.pitch() < -7 * DEG && v > 1.f, t.bestStoppie)) {
        cur = 1;
        gain = 260 + 420 * sat(-b.pitch() / .9f) + v * 8;
    }
    if (run(t.drift, r && beta > 13 * DEG && beta < 1.6f && v > 5, dummy)) {
        cur = 2;
        gain = 120 + beta * 260 + v * 5;
    }
    if (run(t.burnout, r && v < 3 && std::fabs(s.wheel[1].slipLong) > 5, dummy)) {
        cur = 3;
        gain = 70;
    }
    const TrickDef& d = trickDef(s.trick);
    const uint32_t bit = 1u << s.trick;
    if (s.trick != t.cur) {
        t.cur = s.trick;
        t.held = 0;
    }
    if (s.trick) {
        float was = t.held;
        t.held += dt;
        const float worth = t.used & bit ? .5f : 1.f; // repeating yourself pays half
        if (!f && !r) {
            if (was < .25f && t.held >= .25f) { // long enough to count as shown
                t.pending += d.base * worth;
                t.jumpTricks |= bit;
                t.label = d.name;
            }
            if (t.held > .25f)
                t.pending += d.rate * worth * dt;
        } else {
            if (was < .35f && t.held >= .35f) {
                t.combo += d.base * worth;
                link(d.name, !(t.used & bit));
                t.used |= bit;
            }
            if (t.held > .35f) {
                t.combo += d.rate * worth * dt;
                t.idle = 0;
            }
        }
    }
    if (!f && !r) {
        t.air += dt;
        const Vec3 w = mulT(toMat3(s.q), s.omega);
        t.spin += length(s.omega) * dt;
        t.rot -= w.x * dt; // + = backwards
        Vec3 h{s.vel.x, 0, s.vel.z};
        if (length(h) > 4 && rotate(s.q, {0, 1, 0}).y > .1f)
            t.whip = std::max(t.whip, std::fabs(wrapPi(std::atan2(h.x, h.z) - b.heading())));
        int n = (int)((std::fabs(t.rot) + 1.0f) / (2 * PI));
        if (n > t.flips) {
            t.flips = n;
            t.pending += 1200.f * n;
            t.label = std::string(n > 1 ? n > 2 ? "Dreifacher " : "Doppelter " : "") + (t.rot > 0 ? "Backflip" : "Frontflip");
        }
    } else {
        if (t.air > .45f) {
            float pts = 160 * t.air * t.air + 40 * t.spin + t.pending;
            t.bestAir = std::max(t.bestAir, t.air);
            char q[48];
            snprintf(q, sizeof q, "Sprung %.1f s", t.air);
            bool any = false;
            for (int i = 1; i < TK_COUNT; i++)
                if (t.jumpTricks & (1u << i)) {
                    link(trickDef(i).name, !(t.used & (1u << i)));
                    any = true;
                }
            t.used |= t.jumpTricks;
            if (t.flips) {
                const int k = std::min(t.flips, 3) + (t.rot > 0 ? 0 : 3);
                link(std::string(t.flips > 1 ? t.flips > 2 ? "Dreifacher " : "Doppelter " : "") +
                         (t.rot > 0 ? "Backflip" : "Frontflip"),
                     !(t.flipsUsed & (1 << k)));
                t.flipsUsed |= 1 << k;
                any = true;
            }
            if (t.whip > 32 * DEG) {
                pts += 500 * t.whip;
                link("Whip", !(t.flipsUsed & 256));
                t.flipsUsed |= 256;
                any = true;
            }
            if (!any)
                link(q, t.last != 4);
            t.combo += pts;
            events.push_back({SimEv::Trick, 0, pts, s.pos, t.label});
            t.last = 4;
        }
        t.air = t.spin = t.rot = t.pending = t.whip = 0;
        t.flips = 0;
        t.jumpTricks = 0;
    }
    static const char* nm[] = {"Wheelie", "Stoppie", "Drift", "Burnout"};
    if (cur >= 0) {
        if (t.last != cur) {
            t.last = cur;
            t.curDist = 0;
            link(nm[cur], !(t.flipsUsed & (512 << cur)));
            t.flipsUsed |= 512 << cur;
        }
        t.curDist += v * dt;
        t.combo += gain * dt;
        if (!s.trick)
            t.label = nm[cur];
        t.idle = 0;
    } else if (t.combo > 0 && (f || r) && !(s.trick && t.held > .35f)) {
        t.idle += dt;
        if (t.idle > .5f && t.last >= 0 && t.last < 4)
            t.last = -1;
        if (t.idle > COMBO_TIME)
            bank();
    }
}

void Session::collide() {
    for (size_t i = 0; i < agents.size(); i++)
        for (size_t k = i + 1; k < agents.size(); k++) {
            BikeState &a = agents[i].bike.s, &b = agents[k].bike.s;
            Vec3 d = b.pos - a.pos;
            if (length2(d) > 9 || a.crash != Crash::None || b.crash != Crash::None)
                continue;
            for (float za : {.55f, -.55f})
                for (float zb : {.55f, -.55f}) {
                    Vec3 ra = rotate(a.q, {0, 0, za}), rb = rotate(b.q, {0, 0, zb}), e = b.pos + rb - a.pos - ra;
                    float l = length(e);
                    if (l > .74f || l < 1e-3f)
                        continue;
                    Vec3 n = e / l;
                    n.y *= .2f;
                    n = normalize(n);
                    float pen = .74f - l;
                    float rv = dot(b.vel - a.vel, n), ma = agents[i].bike.spec.mass + 78, mb = agents[k].bike.spec.mass + 78,
                          J = (std::max(0.f, -rv) * .55f + pen * 1.4f) / (1 / ma + 1 / mb) * .5f;
                    a.vel -= n * (J / ma);
                    b.vel += n * (J / mb);
                    if (rv < -1.5f)
                        events.push_back({SimEv::Bump, (int)i, -rv, (a.pos + b.pos) * .5f});
                }
        }
}

void Session::rules(float dt) { // 100 Hz
    if (phase == Phase::Countdown) {
        countdown -= dt;
        int b = (int)std::ceil(countdown);
        if (b < beep_ && b >= 1 && b <= 3)
            events.push_back({SimEv::Beep, 0, (float)b});
        beep_ = b;
        if (countdown <= 0) {
            phase = Phase::Running;
            clock = 0;
            for (auto& a : agents)
                a.lapStart = 0;
            events.push_back({SimEv::Go, 0});
        }
    }
    const EventDef* e = event();
    for (size_t i = 0; i < agents.size(); i++) {
        Agent& a = agents[i];
        progress(a, (int)i, dt);
        BikeState& s = a.bike.s;
        bool cr = s.crash != Crash::None;
        if (cr && !a.wasCrashed)
            events.push_back({SimEv::Crash, (int)i, s.impact, s.pos});
        a.wasCrashed = cr;
        a.crashT = cr ? a.crashT + dt : 0;
        if (cr && a.crashT > (a.ai ? 2.2f : 5.f))
            respawn((int)i, false);
        else if ((a.ai || (i == 0 && playerIsAi)) && phase != Phase::Countdown) {
            a.stuckT = a.bike.speed() < 1.2f && !cr ? a.stuckT + dt : 0;
            if (a.stuckT > 3 || a.offT > 4)
                respawn((int)i, false);
        }
        if (s.pos.y < WATER_Y - .8f || std::fabs(s.pos.x) > WHALF - 12 || std::fabs(s.pos.z) > WHALF - 12)
            respawn((int)i, true);
        if (!std::isfinite(s.pos.x + s.pos.y + s.pos.z + s.vel.x + s.omega.x)) {
            a.bike.reset(w_->spawn, 0);
            respawn((int)i, true);
        }
    }
    if (path()) {
        for (size_t i = 0; i < agents.size(); i++)
            if (!agents[i].done) {
                int pl = 1;
                for (size_t k = 0; k < agents.size(); k++)
                    if (k != i && (agents[k].done || agents[k].total > agents[i].total))
                        pl++;
                agents[i].place = pl;
            }
        for (size_t i = 1; i < agents.size(); i++) {
            Agent& a = agents[i];
            float want = 0, hw = path()->halfWidth;
            float pace = 1;
            for (size_t k = 0; k < agents.size(); k++)
                if (k != i) {
                    const Agent& o = agents[k];
                    float ds = o.total - a.total;
                    if (ds > .5f && ds < 5 + a.bike.speed() * .5f && std::fabs(o.lat - a.lat) < 1.3f) {
                        float side = o.lat > 0 ? -1.f : 1.f;
                        want = side * std::min(1.9f, hw * .45f);
                        if (ds < 3.f && a.bike.speed() > o.bike.speed())
                            pace = .93f;
                    }
                }
            a.bot.wantOffset = want;
            float gap = a.total - agents[0].total;
            a.pace = pace * clampf(1 - gap * .00035f, .93f, 1.045f);
        } // mild catch-up
    }
    if (const auto* g = trialGates())
        if (phase == Phase::Running) {
            const BikeState& s = agents[0].bike.s;
            bool foot = s.footDown || agents[0].bike.speed() < .22f;
            dabT_ = foot ? dabT_ + dt : 0;
            trialMoved_ = trialMoved_ || (clock > 1 && agents[0].bike.speed() > 1); // feet are free until the rider sets off
            if (dabT_ > .35f && !dab_ && trialMoved_) {
                dab_ = true;
                penalties++;
                events.push_back({SimEv::Dab, 0, (float)penalties});
            }
            if (!foot && agents[0].bike.speed() > .6f)
                dab_ = false;
            if (agents[0].wasCrashed && agents[0].crashT <= dt * 1.5f) {
                penalties += 5;
                events.push_back({SimEv::Dab, 0, (float)penalties});
            }
            Vec3 d = s.pos - (*g)[gate];
            d.y = 0;
            if (length(d) < 2.6f) {
                gate++;
                if (gate >= (int)g->size()) {
                    gate = (int)g->size() - 1;
                    agents[0].finish = agents[0].bestLap = clock;
                    agents[0].done = true;
                    finishPlayer();
                } else
                    events.push_back({SimEv::Checkpoint, 0, (float)gate});
            }
            if (clock > 180 && phase == Phase::Running) {
                penalties += 20;
                agents[0].finish = clock;
                finishPlayer();
            }
        }
    if (e && e->kind == EventKind::Stunt && phase == Phase::Running && clock >= 90) {
        if (tricks.combo > 0)
            bank();
        agents[0].finish = clock;
        finishPlayer();
    }
    if (phase == Phase::Free || (e && e->kind == EventKind::Stunt && phase == Phase::Running))
        trick(dt);
}

void Session::record() {
    std::vector<RepSample> row(agents.size());
    for (size_t i = 0; i < agents.size(); i++)
        row[i] = packState(agents[i].bike.s, agents[i].ctl.standing, agents[i].ctl.tuck);
    replay.push(row);
}

void Session::step(const Controls& player, double dt) {
    if (agents.empty())
        return;
    acc_ = std::min(acc_ + dt, .12);
    pc_.shiftUp |= player.shiftUp;
    pc_.shiftDown |= player.shiftDown;
    bool up = pc_.shiftUp, dn = pc_.shiftDown;
    pc_ = player;
    pc_.shiftUp = up;
    pc_.shiftDown = dn;
    bool hold = false;
    const int BLOCK = 10;
    while (acc_ >= BLOCK * PHYS_DT) {
        acc_ -= BLOCK * PHYS_DT;
        const float bdt = BLOCK * PHYS_DT;
        bool cd = phase == Phase::Countdown;
        int n = (int)agents.size();
        auto run = [&](int i) {
            Agent& a = agents[i];
            Controls c;
            if (a.ai || (i == 0 && (playerIsAi || (phase == Phase::Finished && path())) && a.line)) {
                c = a.bot.drive(a.bike, *a.line, a.s, bdt, a.ai ? a.pace : playerIsAi ? 1.f : .8f);
                if (!path()->closed && a.done) {
                    c.throttle = 0;
                    c.brakeF = c.brakeR = .5f;
                }
            } else if (i == 0) {
                c = pc_;
                if (!cd)
                    poseTrick(a, c, bdt);
            }
            if (cd) {
                c.lean = 0;
                c.brakeF = c.brakeR = 1;
                c.clutch = 1;
                if (a.ai)
                    c.throttle = .35f + .2f * std::sin((float)time * 9 + i);
                c.shiftUp = c.shiftDown = false;
            }
            a.ctl = c;
            int g0 = a.bike.s.gear;
            for (int k = 0; k < BLOCK; k++) {
                a.lastVy = std::min(a.lastVy * .9f, a.bike.s.vel.y);
                a.bike.step(c, *w_);
                c.shiftUp = c.shiftDown = false;
            }
            if (i == 0 && a.bike.s.gear != g0)
                hold = true;
        };
        if (n > 1)
            parallelFor(n, 1, [&](int x, int y) {
                for (int i = x; i < y; i++)
                    run(i);
            });
        else
            run(0);
        pc_.shiftUp = pc_.shiftDown = false;
        if (hold) {
            events.push_back({SimEv::Shift, 0, (float)agents[0].bike.s.gear});
            hold = false;
        }
        for (int i = 0; i < n; i++) {
            Agent& a = agents[i];
            for (int w = 0; w < 2; w++) {
                bool g = a.bike.s.wheel[w].grounded;
                if (g && !a.wasDown[w]) {
                    float f = a.bike.s.wheel[w].load / 9.81f / (a.bike.spec.mass + 78);
                    if (f > 1.0f || a.lastVy < -1.6f)
                        events.push_back({SimEv::Land, i, std::max(-a.lastVy, f), a.bike.s.wheel[w].contact});
                }
                a.wasDown[w] = g;
            }
        } // landing strength from the vertical speed just before contact
        if (n > 1)
            collide();
        time += bdt;
        if (phase == Phase::Running)
            clock += bdt;
        dist_ += agents[0].bike.speed() * bdt;
        rules(bdt);
        telAcc_ += bdt;
        recAcc_ += bdt;
        {
            const Bike& b = agents[0].bike;
            const BikeState& s = b.s;
            // Horizontal axes that follow the heading: in the leaned body frame a clean corner would read as zero lateral g.
            const Vec3 ga = toMat3(s.q) * b.gForce();
            const float hd = b.heading(), gFwd = ga.x * std::sin(hd) + ga.z * std::cos(hd),
                        gRight = -ga.x * std::cos(hd) + ga.z * std::sin(hd);
            telemetry.push({(float)time, b.forwardSpeed(), s.rpm, (float)s.gear, s.throttle, agents[0].ctl.brakeF,
                            agents[0].ctl.brakeR, b.lean() / DEG, b.pitch() / DEG, s.wheel[0].x, s.wheel[1].x, s.wheel[0].sat,
                            s.wheel[1].sat, gFwd / GRAV, gRight / GRAV, s.pos.x, s.pos.y, s.pos.z, dist_});
        }
        if (recAcc_ >= 1.0 / REPLAY_HZ) {
            recAcc_ -= 1.0 / REPLAY_HZ;
            record();
        }
    }
}
} // namespace tl
