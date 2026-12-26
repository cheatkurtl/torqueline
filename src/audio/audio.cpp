#include "audio.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include "core/util.h"

namespace tl {
constexpr float SR = AUDIO_RATE;

static inline float lpc(float hz) { return 1 - std::exp(-2 * PI * hz / SR); }

static inline float soft(float x) { return x / std::sqrt(1 + x * x); }

EngineSpec engineSpec(const BikeSpec& b) {
    EngineSpec e;
    e.cyl = std::clamp(b.cylinders, 1, 6);
    e.strokes = b.strokes;
    e.disp = b.displacement;
    for (int i = 0; i < e.cyl; i++)
        e.firing[i] = i < (int)b.firing.size() ? b.firing[i] : i * (b.strokes == 2 ? 360.f : 720.f) / e.cyl;
    e.pipe = clampf(b.exhaustLen, .3f, 2.5f);
    e.vol = b.exhaustVol;
    e.bright = b.exhaustBright;
    e.redline = b.redline;
    return e;
}

void EngineVoice::init(const EngineSpec& s, uint32_t seed) {
    *this = EngineVoice{};
    s_ = s;
    r_ = Rng(seed * 7919 + 13);
    for (int i = 0; i < 6; i++) {
        amp_[i] = 0;
        age_[i] = 1;
    }
}

// Resonant two-pole band-pass (state variable), stable for f < SR/6
static inline float svf(float* z, float in, float f, float q) {
    z[0] += f * z[1];
    float hp = in - z[0] - q * z[1];
    z[1] += f * hp;
    return z[1];
}

void EngineVoice::render(const VoiceParams& to, float* o, int n) {
    const float cyc = s_.strokes == 2 ? 360.f : 720.f, dt = 1 / SR;
    float r0 = rpm_, r1 = std::max(0.f, to.rpm * to.pitch), t0 = thr_, t1 = to.throttle, l0 = load_, l1 = std::max(0.f, to.load);
    rpm_ = r1;
    thr_ = t1;
    load_ = l1;
    const float perCyl = s_.disp / s_.cyl, big = clampf(perCyl / 450, .25f, 1.4f);
    const bool two = s_.strokes == 2;
    // primary pipe and a collector/muffler section, lengths in samples (round trip handled by two directions in one loop)
    int L0 = std::clamp((int)(s_.pipe * 2 / 500.f * SR), 40, 1000), L1 = std::clamp((int)(s_.pipe * .74f / 500.f * SR), 20, 1000);
    float mid = (r0 + r1) * .5f, rr = mid / s_.redline;
    float open = lerpf(.35f, 1.f, (l0 + l1) * .5f);
    float cut = lpc(lerpf(700, 3800, s_.bright) * (.55f + .9f * open) * (.7f + .6f * rr)),
          damp = lpc(lerpf(2200, 5200, s_.bright));
    float f1 = 2 * PI * lerpf(210, 95, big) / SR,
          f2 = 2 * PI * (two ? 820 + 900 * rr : lerpf(620, 330, big) * (1 + .35f * rr)) / SR,
          f3 = 2 * PI * (two ? 2300.f : 1450.f) / SR;
    for (int i = 0; i < n; i++) {
        float k = (i + 1) / (float)n, rpm = lerpf(r0, r1, k), thr = lerpf(t0, t1, k), ld = lerpf(l0, l1, k);
        float dg = rpm * 6 * dt;
        cyclePhase_ += dg;
        float pm = cyclePhase_;
        if (pm >= cyc)
            cyclePhase_ -= cyc;
        float p = 0;
        float rise = std::max(3.5f, 26 - 14 * ld), fall = two ? 34.f : 62.f;
        for (int c = 0; c < s_.cyl; c++) {
            float a = s_.firing[c];
            bool fire = pm - dg < a && pm >= a;
            if (pm >= cyc && a < pm - cyc)
                fire = true;
            if (fire) {
                float e = .16f + .84f * ld;
                float jitter = 1 + (r_.f() - .5f) * lerpf(two ? .75f : .42f, .07f, ld);
                if (rpm < s_.redline * .3f)
                    jitter *= 1 + (r_.f() - .5f) * .16f;
                if (to.limiter > .5f && r_.f() < .6f)
                    e *= .1f;
                if (ld < .1f && thr < .06f && rr > .42f && r_.f() < .05f * rr) {
                    popT_ = 1;
                    pop_ = .8f + r_.f() * 1.3f;
                }
                amp_[c] = e * jitter;
                age_[c] = 0;
            }
            age_[c] += dg;
            float x = age_[c];
            if (x < fall * 6)
                p += amp_[c] * (1 - std::exp(-x / rise)) * std::exp(-x / fall) * 1.5f;
        }
        float w = r_.f() * 2 - 1;
        nz_ += (w - nz_) * .35f;
        if (popT_ > .001f) {
            p += pop_ * popT_ * (.65f + .7f * w);
            popT_ *= .9972f;
        }
        p *= 1 + nz_ * (.10f + .16f * ld); // turbulent flow rides on the pressure pulse
        // waveguide: open end reflects inverted and low-passed
        float* D = dly_[0];
        float back = D[(wp_ - L0) & 1023];
        lp_[0] += (back - lp_[0]) * damp;
        float pipe = p - lp_[0] * (two ? .74f : .60f);
        D[wp_ & 1023] = pipe;
        float* E = dly_[1];
        float b2 = E[(wp_ - L1) & 1023];
        lp_[1] += (b2 - lp_[1]) * damp;
        float muf = pipe - lp_[1] * .45f;
        E[wp_ & 1023] = muf;
        wp_++;
        lp_[2] += (muf - lp_[2]) * cut;
        lp_[3] += (lp_[2] - lp_[3]) * std::min(1.f, cut * 1.8f);
        float rad = lp_[3] - dc_;
        dc_ += rad * .0022f; // radiation: high-pass
        float body = rad * .85f + svf(bq_[0], rad, f1, .55f) * .75f * big +
                     svf(bq_[1], rad, f2, two ? .22f : .5f) * (two ? .9f + 1.1f * smooth(.55f, .8f, rr) : .42f) +
                     svf(bq_[2], rad, f3, .6f) * (.22f + .5f * s_.bright * ld);
        float in = 0;
        {
            lp_[4] += (w - lp_[4]) * .12f;
            lp_[5] += (lp_[4] - lp_[5]) * .05f;
            in = (lp_[4] - lp_[5]) * thr * thr * (.5f + p) * .95f;
        } // intake roar
        whine_ += rpm / 60 * (two ? 11 : 17) * dt;
        if (whine_ > 1)
            whine_ -= 1;
        float mech = (std::sin(whine_ * 2 * PI) * .010f + std::sin(whine_ * 4 * PI + 1) * .005f) * rr +
                     w * .010f * (.4f + rr) * (.5f + .5f * std::sin(cyclePhase_ * DEG * 4));
        float drive = 1.1f + 1.7f * ld;
        o[i] =
            soft((body * 1.35f + in) * drive) / (.55f + .45f * drive) * (.36f + .64f * std::max(ld, rr * .45f)) * s_.vol + mech;
    }
}

void Audio::init() {
    for (int i = 0; i < AUDIO_VOICES; i++)
        v_[i].init(EngineSpec{}, i + 1);
}

void Audio::setEngine(int i, const EngineSpec& s) {
    if (i < 0 || i >= AUDIO_VOICES)
        return;
    while (gate_[i].exchange(1, std::memory_order_acquire)) {
    }
    pend_[i] = s;
    dirty_[i] = true;
    gate_[i].store(0, std::memory_order_release);
}

void Audio::setParams(const AudioParams& p) {
    slot_[writeIdx_] = p;
    writeIdx_ = mid_.exchange(writeIdx_ | 4, std::memory_order_acq_rel) & 3;
}

void Audio::play(Sfx s, float g, float p) {
    uint32_t w = qw_.load(std::memory_order_relaxed);
    Ev& e = q_[w % QN];
    e = Ev{};
    e.s = s;
    e.g = g;
    e.p = p;
    e.seed = w * 2654435761u + 1;
    qw_.store(w + 1, std::memory_order_release);
}

void Audio::block(float* o) {
    if (mid_.load(std::memory_order_acquire) & 4)
        readIdx_ = mid_.exchange(readIdx_, std::memory_order_acq_rel) & 3;
    prev_ = cur_;
    cur_ = slot_[readIdx_];
    const AudioParams &P = cur_, &Q = prev_;
    float L[BLK] = {}, R[BLK] = {}, send[BLK] = {}, m[BLK];
    float live = 1 - P.paused, inv = 1.f / BLK;
    for (int i = 0; i < AUDIO_VOICES; i++) { // engines
        if (dirty_[i] && !gate_[i].exchange(1, std::memory_order_acquire)) {
            v_[i].init(pend_[i], i + 1);
            dirty_[i] = false;
            gate_[i].store(0, std::memory_order_release);
        }
        const VoiceParams& q = P.v[i];
        float g = q.on * live * P.engine / (1 + q.dist * q.dist * .0045f + q.dist * .035f);
        if (g < .0006f && vg_[i] < .0006f) {
            vg_[i] = 0;
            continue;
        }
        v_[i].render(q, m, BLK);
        float air = lpc(clampf(15000 / (1 + q.dist * .05f) * (1 - .35f * q.behind), 500, 15000));
        float g0 = vg_[i], p0 = vp_[i];
        vg_[i] = g;
        vp_[i] = q.pan;
        for (int k = 0; k < BLK; k++) {
            float t = (k + 1) * inv, gg = lerpf(g0, g, t), a = (lerpf(p0, q.pan, t) * .85f + 1) * PI / 4;
            vlp_[i] += (m[k] - vlp_[i]) * air;
            float x = vlp_[i] * gg;
            L[k] += x * std::cos(a) * 1.2f;
            R[k] += x * std::sin(a) * 1.2f;
            send[k] += x * (.25f + sat(q.dist / 60) * .5f);
        }
    }
    const float fx = P.effects * live;
    float v = P.speed; // tyres, wind, rain, chain
    float wind = std::pow(sat(v / 75), 1.7f) * lerpf(.9f, .5f, P.helmet), wc = lpc(180 + v * 17), wc2 = lpc(60);
    float rollC[2], rollG[2], grit[2], sqG[2], slG[2];
    for (int w = 0; w < 2; w++) {
        int s = (int)P.surf[w];
        static const float hz[] = {420, 1500, 480, 700, 600, 900, 260}, gn[] = {.10f, .34f, .26f, .20f, .18f, .20f, .22f};
        rollC[w] = lpc(hz[std::clamp(s, 0, 6)] * (.6f + v / 60));
        float ld = sat(P.wload[w] / 1400);
        rollG[w] = gn[std::clamp(s, 0, 6)] * sat(v / 22) * ld;
        grit[w] = (s == 1 ? .012f : s == 2 || s == 4 ? .004f : 0) * sat(v / 12) * ld;
        float sl = sat((P.skid[w] - .75f) * 1.1f) * sat(P.slip[w] / 2.5f) * ld;
        sqG[w] = s == 0 ? sl * (1 - P.rain * .8f) * .20f : 0;
        slG[w] = s != 0 ? sl * .42f : sl * .12f;
    }
    float rn = P.rain * .10f,
          sf[2] = {2 * PI * (760 + 110 * sat(P.slip[0] / 9)) / SR, 2 * PI * (640 + 150 * sat(P.slip[1] / 9)) / SR};
    for (int k = 0; k < BLK; k++) {
        float w0 = r_.f() * 2 - 1, w1 = r_.f() * 2 - 1;
        f_[0] += (w0 - f_[0]) * wc;
        f_[1] += (w1 - f_[1]) * wc;
        f_[2] += (f_[0] - f_[2]) * wc2;
        f_[3] += (f_[1] - f_[3]) * wc2;
        f_[4] += (r_.f() - .5f - f_[4]) * .00012f;
        float gust = 1 + f_[4] * 9;
        float wl = (f_[0] - f_[2] * .6f) * wind * gust * 1.7f * fx, wr = (f_[1] - f_[3] * .6f) * wind * gust * 1.7f * fx;
        float e = 0;
        for (int w = 0; w < 2; w++) {
            float* z = f_ + 6 + w * 7;
            float x = w ? w1 : w0;
            z[0] += (x - z[0]) * rollC[w];
            z[1] += (z[0] - z[1]) * .02f;
            e += (z[0] - z[1]) * rollG[w] * 2.4f;
            if (r_.f() < grit[w])
                z[2] = (r_.f() - .3f) * .9f;
            e += svf(z + 3, z[2], .55f, .5f) * .30f;
            z[2] *= .55f;
            z[5] += (x - z[5]) * .17f;
            e += z[5] * slG[w] * (.7f + .6f * z[0]);
            if (sqG[w] > .0005f) {
                float q = svf(sq_ + w * 2, x * .22f, sf[w] * (1 + z[1] * .5f), .045f);
                e += soft(q * 3) * sqG[w];
            }
        }
        e += (w0 - f_[0]) * rn * .5f;
        if (P.chain > 0 && r_.f() < .004f * P.chain)
            f_[20] = .5f;
        e += svf(f_ + 21, f_[20], .7f, .3f) * .05f * P.chain;
        f_[20] *= .8f;
        e *= fx;
        L[k] += wl + e;
        R[k] += wr + e;
        send[k] += e * .25f;
    }
    uint32_t qw = qw_.load(std::memory_order_acquire);
    if (qw - qr_ > QN)
        qr_ = qw - QN;
    while (qr_ != qw) {
        Ev e = q_[qr_++ % QN];
        int b = 0;
        for (int i = 0; i < 16; i++) {
            if (!act_[i].on) {
                b = i;
                break;
            }
            if (act_[i].t > act_[b].t)
                b = i;
        }
        e.on = true;
        act_[b] = e;
    }
    for (auto& e : act_) {
        if (!e.on)
            continue;
        Rng r(e.seed);
        float a = (e.p * .8f + 1) * PI / 4, gl = std::cos(a) * 1.3f, gr = std::sin(a) * 1.3f, len = .4f;
        for (int k = 0; k < BLK; k++) {
            float t = e.t, x = 0, n = r.f() * 2 - 1;
            auto S = [&](float hz, float d) {
                return std::sin(2 * PI * hz * t) * std::exp(-t * d);
            };
            switch (e.s) {
            case Sfx::Thud: {
                float ph = 2 * PI * (48 * t + 34 * (1 - std::exp(-t * 26)) / 26);
                e.st[0] += (n - e.st[0]) * .06f;
                x = std::sin(ph) * std::exp(-t * 15) * .95f + e.st[0] * std::exp(-t * 32) * 1.5f + S(310, 60) * .15f;
                break;
            }
            case Sfx::Crash: {
                len = 1.4f;
                e.st[0] += (n - e.st[0]) * .25f;
                x = e.st[0] * std::exp(-t * 7) * .8f + S(72, 9) * .8f + S(437, 7) * .16f + S(1130, 9) * .13f +
                    S(1874, 11) * .10f + S(2970, 15) * .07f;
                float t2 = t - .21f;
                if (t2 > 0)
                    x += std::exp(-t2 * 12) * (e.st[0] * .6f + std::sin(2 * PI * 690 * t2) * .15f);
                break;
            }
            case Sfx::Shift:
                len = .09f;
                x = S(210, 70) * .35f + n * std::exp(-t * 170) * .25f + S(1650, 120) * .08f;
                break;
            case Sfx::Click:
                len = .05f;
                x = S(1250, 130) * .22f;
                break;
            case Sfx::Accept:
                len = .22f;
                x = (S(660, 20) + (t > .06f ? std::sin(2 * PI * 990 * (t - .06f)) * std::exp(-(t - .06f) * 20) : 0)) * .16f;
                break;
            case Sfx::Beep:
                len = .24f;
                x = std::sin(2 * PI * 620 * t) * smooth(0, .006f, t) * smooth(.22f, .17f, t) * .22f;
                break;
            case Sfx::Go:
                len = .7f;
                x = std::sin(2 * PI * 1240 * t) * smooth(0, .006f, t) * smooth(.68f, .45f, t) * .24f;
                break;
            case Sfx::Splash:
                e.st[0] += (n - e.st[0]) * .3f;
                x = e.st[0] * std::exp(-t * 9) * .5f;
                break;
            case Sfx::Scrape:
                len = .25f;
                e.st[0] = n - e.st[1];
                e.st[1] = n;
                x = e.st[0] * .16f * smooth(.25f, .05f, t) + S(2240, 10) * .05f;
                break;
            case Sfx::Cheer: {
                len = 2.8f;
                e.st[0] += (n - e.st[0]) * .16f;
                e.st[1] += (e.st[0] - e.st[1]) * .05f;
                x = (e.st[0] - e.st[1]) * smooth(0, .4f, t) * smooth(2.8f, 1.2f, t) *
                    (.7f + .3f * std::sin(t * 23) * std::sin(t * 7)) * .8f;
                break;
            }
            }
            x *= e.g * P.effects;
            L[k] += x * gl;
            R[k] += x * gr;
            send[k] += x * .35f;
            e.t += 1 / SR;
        }
        e.seed = r.s;
        if (e.t > len)
            e.on = false;
    }
    static const int DL[4] = {1789, 2371, 3049, 4027};
    float fb = lerpf(.30f, .74f, P.space), wet = lerpf(.05f, .24f, P.space), g0 = Q.master,
          g1 = P.master; // four line feedback network: distant echo of valley, forest or village
    for (int k = 0; k < BLK; k++) {
        float d[4], s = 0;
        for (int i = 0; i < 4; i++) {
            d[i] = rev_[i][(rp_ - DL[i]) & 8191];
            rl_[i] += (d[i] - rl_[i]) * .28f;
            s += rl_[i];
        }
        for (int i = 0; i < 4; i++)
            rev_[i][rp_ & 8191] = send[k] + (rl_[i] - s * .5f) * fb;
        rp_++;
        float l = L[k] + (d[0] + d[2]) * wet, r = R[k] + (d[1] + d[3]) * wet, g = lerpf(g0, g1, (k + 1) * inv);
        l *= g;
        r *= g;
        float pk = std::max(std::fabs(l), std::fabs(r)) * lim_;
        if (pk > .92f)
            lim_ *= .92f / pk;
        else
            lim_ += (1 - lim_) * .00004f;
        o[k * 2] = clampf(l * lim_, -1, 1);
        o[k * 2 + 1] = clampf(r * lim_, -1, 1);
    }
}

void Audio::render(float* s, int n) {
    double t0 = nowSec();
    float pk = 0;
    for (int i = 0; i < n; i++) {
        if (pos_ >= BLK) {
            block(out_);
            pos_ = 0;
        }
        s[i * 2] = out_[pos_ * 2];
        s[i * 2 + 1] = out_[pos_ * 2 + 1];
        pk = std::max(pk, std::fabs(s[i * 2]));
        pos_++;
    }
    peak_ = std::max(pk, peak_.load() * .95f);
    cpu_ = cpu_.load() * .95f + .05f * (float)((nowSec() - t0) * SR / std::max(1, n));
}
} // namespace tl
