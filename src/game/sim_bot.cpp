#include "sim_bot.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace tl {
float tyreGrip(Tyre t, int s, float wet) {
    static const float road[] = {1.18f, 1.10f, 1.f, .86f, .80f, .82f}, loose[] = {.34f, .38f, .42f, .56f, .72f, .70f};
    int i = std::clamp((int)t, 0, 5);
    if (s == SURF_ASPHALT)
        return road[i] * (1 - (i == 0 ? .66f : .40f) * wet); // slicks are hopeless in the rain
    static const float f[] = {1, .84f, 1.0f, .86f, 1.02f, .72f, .62f};
    return loose[i] * f[std::clamp(s, 0, 6)] * (1 - .16f * wet);
}

static int wrap(int i, int n) {
    i %= n;
    return i < 0 ? i + n : i;
}

void RacingLine::build(const World& w, const Path& path, const Bike& b, float skill) {
    closed = path.closed;
    len = path.len;
    n = std::max(8, (int)(len / 3));
    step = closed ? len / n : len / (n - 1);
    std::vector<Vec3> c(n);
    std::vector<Vec2> nr(n);
    std::vector<float> o(n, 0), lim(n);
    float hw = path.halfWidth;
    for (int i = 0; i < n; i++) {
        PathPt q = path.at(i * step);
        c[i] = q.p;
        nr[i] = {q.dir.y, -q.dir.x};
        lim[i] = std::max(0.f, hw - (hw > 3 ? 1.5f : .75f)) * lerpf(.6f, .92f, skill);
    }
    auto pos = [&](int i) {
        int j = closed ? wrap(i, n) : std::clamp(i, 0, n - 1);
        return Vec2{c[j].x + nr[j].x * o[j], c[j].z + nr[j].y * o[j]};
    }; // elastic band pulled tight inside the track limits
    for (int stride : {8, 4, 2, 1})
        for (int it = 0; it < 160; it++)
            for (int i = 0; i < n; i++) {
                if (!closed && (i < stride || i >= n - stride))
                    continue;
                Vec2 m = (pos(i - stride) + pos(i + stride)) * .5f, q{c[i].x, c[i].z};
                float t = dot(m - q, nr[i]);
                o[i] = clampf(o[i] + (t - o[i]) * .5f, -lim[i], lim[i]);
            }
    for (int stride : {10, 6, 3, 1})
        for (int it = 0; it < 260; it++)
            for (int i = 0; i < n; i++) {
                if (!closed && (i < 2 * stride || i >= n - 2 * stride))
                    continue;
                Vec2 a = pos(i - stride) + pos(i + stride), b2 = pos(i - 2 * stride) + pos(i + 2 * stride),
                     m = (a * 4 - b2) * (1 / 6.f), q{c[i].x, c[i].z};
                o[i] = clampf(o[i] + (dot(m - q, nr[i]) - o[i]) * .7f, -lim[i], lim[i]);
            } // then minimum bending: wide entries, late apexes
    for (int it = 0; it < 6; it++) {
        std::vector<float> t = o;
        for (int i = 0; i < n; i++) {
            int a = closed ? wrap(i - 1, n) : std::max(i - 1, 0), d = closed ? wrap(i + 1, n) : std::min(i + 1, n - 1);
            o[i] = t[i] * .5f + (t[a] + t[d]) * .25f;
        }
    }
    p.resize(n);
    k.assign(n, 0);
    v.assign(n, 0);
    for (int i = 0; i < n; i++) {
        Vec2 q = pos(i);
        p[i] = {q.x, w.ground(q.x, q.y, 1e9f).h, q.y};
        if (std::fabs(p[i].y - c[i].y) > 6)
            p[i].y = c[i].y;
    }
    const float vmax = b.spec.topGearSpeed() * .97f, h = b.spec.cgHeight;
    const Tyre ty = b.setup.tyre >= 0 ? (Tyre)b.setup.tyre : b.spec.tyre;
    const float wheelie = b.spec.wheelbase * b.spec.frontWeight / h;
    std::vector<float> mu(n), cap(n);
    for (int i = 0; i < n; i++) {
        auto P = [&](int d) {
            return p[closed ? wrap(i + d, n) : std::clamp(i + d, 0, n - 1)];
        };
        int D = 2;
        Vec3 a = P(-D), m = p[i], e = P(D);
        Vec2 u{m.x - a.x, m.z - a.z}, t{e.x - m.x, e.z - m.z};
        float lu = length(u), lt = length(t);
        if (lu > .1f && lt > .1f) {
            float cr = (u.x * t.y - u.y * t.x) / (lu * lt);
            k[i] = std::asin(clampf(cr, -1, 1)) * 2 / (lu + lt);
        }
        GroundHit g = w.ground(m.x, m.z, m.y + 1);
        mu[i] = tyreGrip(ty, g.surf, w.wet) * lerpf(.70f, .94f, skill);
        Vec2 f = lt > .1f ? t * (1 / lt) : Vec2{0, 1};
        float kv = 0, kw = 0;
        for (float o2 : {-1.f, 0.f, 1.f}) {
            float cx = m.x + f.x * o2, cz = m.z + f.y * o2;
            auto gh = [&](float d) {
                return w.ground(cx + f.x * d, cz + f.y * d, m.y + 1.5f).h;
            };
            float q = (gh(1.3f) - 2 * gh(0) + gh(-1.3f)) / (1.3f * 1.3f);
            kv = std::min(kv, q);
            kw = std::max(kw, q);
        }
        const bool jumps = path.type == ROAD_MX || path.type == ROAD_TRAIL;
        float lat = std::sqrt(mu[i] * GRAV / std::max(std::fabs(k[i]) + (jumps ? 0.f : mu[i] * std::max(0.f, -kv)), 1e-4f));
        float crest = kv < -.002f ? std::sqrt(GRAV * (jumps ? lerpf(1.2f, 2.1f, skill) : .60f) / -kv) : 1e9f,
              dip = kw > .004f ? std::sqrt(GRAV * lerpf(2.6f, 4.6f, skill) / kw) : 1e9f;
        cap[i] = std::min({vmax, lat, std::max(crest, 6.5f), std::max(dip, 7.f)});
        if (path.type == ROAD_MX)
            cap[i] = std::min(cap[i], lerpf(13.f, 18.5f, skill));
        if (path.type == ROAD_TRAIL)
            cap[i] = std::min(cap[i], lerpf(9.f, 15.f, skill));
        if (path.type == ROAD_GRAVEL)
            cap[i] = std::min(cap[i], lerpf(16.f, 27.f, skill));
        v[i] = cap[i];
    }
    if (!closed)
        v[n - 1] = cap[n - 1];
    const float pm = b.spec.peakPower() * 820.f / (b.spec.mass + b.spec.riderMass);
    int passes = closed ? 2 : 1;
    for (int ps = 0; ps < passes; ps++)
        for (int q = n - 1; q >= 0; q--) {
            int j = q + 1;
            if (j >= n) {
                if (!closed)
                    continue;
                j = 0;
            }
            float used = v[j] * v[j] * std::fabs(k[j]) / GRAV,
                  a = std::min(std::sqrt(std::max(.03f, mu[q] * mu[q] - used * used)), .92f) * GRAV * lerpf(.50f, .74f, skill);
            v[q] = std::min(v[q], std::sqrt(v[j] * v[j] + 2 * a * step));
        }
    for (int ps = 0; ps < passes; ps++)
        for (int q = 0; q < n; q++) {
            int j = q - 1;
            if (j < 0) {
                if (!closed) {
                    v[q] = std::min(v[q], 9.f);
                    continue;
                }
                j = n - 1;
            }
            float used = v[j] * v[j] * std::fabs(k[j]) / GRAV,
                  a = std::min({std::sqrt(std::max(.03f, mu[q] * mu[q] - used * used)) * .8f * GRAV, wheelie * GRAV * .85f,
                                pm / std::max(v[j], 4.f)});
            v[q] = std::min(v[q], std::sqrt(v[j] * v[j] + 2 * a * step));
        }
}

static float lerpAt(const std::vector<float>& a, float s, float step, int n, bool closed) {
    float t = s / step;
    int i = (int)std::floor(t);
    t -= i;
    int j = i + 1;
    if (closed) {
        i = wrap(i, n);
        j = wrap(j, n);
    } else {
        i = std::clamp(i, 0, n - 1);
        j = std::clamp(j, 0, n - 1);
    }
    return lerpf(a[i], a[j], t);
}

Vec3 RacingLine::at(float s) const {
    float t = s / step;
    int i = (int)std::floor(t);
    t -= i;
    int j = i + 1;
    if (closed) {
        i = wrap(i, n);
        j = wrap(j, n);
    } else {
        if (i >= n - 1) {
            Vec3 d = p[n - 1] - p[n - 2];
            return p[n - 1] + d * (s / step - (n - 1));
        }
        i = std::max(i, 0);
        j = std::clamp(j, 0, n - 1);
    }
    return lerp(p[i], p[j], t);
}

float RacingLine::speed(float s) const { return lerpAt(v, s, step, n, closed); }

float RacingLine::curv(float s) const { return lerpAt(k, s, step, n, closed); }

float RacingLine::parTime() const {
    float t = 0;
    for (int i = 0; i < n; i++)
        t += step / std::max(v[i], 2.f);
    return t;
}

Controls Bot::drive(const Bike& b, const RacingLine& l, float s, float dt, float pace) {
    Controls c;
    const float v = std::max(b.forwardSpeed(), 0.f);
    const Vec3 pos = b.s.pos;
    offset += clampf(wantOffset - offset, -1.f, 1.f) * dt * std::min(1.5f, v * .10f);
    const float Ld = clampf(3.0f + v * .55f, 4.f, 40.f);
    float hd = b.heading();
    if (v > 5)
        hd += wrapPi(std::atan2(b.s.vel.x, b.s.vel.z) - hd) * .8f;
    auto pt = [&](float q) {
        Vec3 a = l.at(q), e = l.at(q + 2);
        Vec2 d{e.x - a.x, e.z - a.z};
        float dl = std::max(length(d), .01f);
        a.x += d.y / dl * offset;
        a.z -= d.x / dl * offset;
        return a;
    };
    Vec3 t = pt(s + Ld);
    float dx = t.x - pos.x, dz = t.z - pos.z, dist = std::max(std::sqrt(dx * dx + dz * dz), 1.f),
          al = wrapPi(std::atan2(dx, dz) - hd), kp = -2 * std::sin(clampf(al, -1.3f, 1.3f)) / dist; // slow: pure pursuit
    Vec3 q0 = pt(s), q1 = pt(s + 3);
    Vec2 tg{q1.x - q0.x, q1.z - q0.z};
    float tl = std::max(length(tg), .01f);
    tg = tg * (1 / tl);
    float el = (pos.x - q0.x) * tg.y - (pos.z - q0.z) * tg.x,
          ed = v * std::sin(wrapPi(
                       hd - std::atan2(tg.x, tg.y))); // fast: preview curvature + PD on the lateral error (+ = left of the line)
    const float tau = .38f, om = lerpf(1.5f, 1.05f, smooth(15, 50, v));
    float ep = el + ed * tau, mg = tyreGrip(b.setup.tyre >= 0 ? (Tyre)b.setup.tyre : b.spec.tyre, b.s.wheel[1].surf, 0) * GRAV,
          lim = mg * .55f;
    float ar = v * v * (l.curv(s + v * tau) * .7f + l.curv(s + v * (tau + .22f)) * .3f) +
               clampf(om * om * ep + 1.7f * om * ed, -lim, lim);
    ar = clampf(ar, -mg * .92f, mg * .92f);
    float kf = ar / std::max(v * v, 16.f);
    float kr = lerpf(kp, kf, smooth(6, 11, v));
    c.lean = b.stickForCurvature(kr);
    float vt = std::min(l.speed(s + v * .12f), l.speed(s + v * .45f) + v * .10f) * pace;
    vt = std::min(vt, lerpf(vt, 7.f, smooth(.65f, 1.2f, std::fabs(al))));
    if (vt < 3)
        vt = 3;
    float e = vt - v;
    const bool air = b.airborne();
    float la = std::fabs(b.lean());
    float th = clampf(.10f + e * .34f, 0, 1), br = clampf((-e - .35f) * .20f, 0, .95f);
    th = std::min(th, lerpf(1.f, .42f, smooth(.45f, .95f, la)));
    if (b.spec.tyre == Tyre::Knobby || b.spec.tyre == Tyre::Dual)
        br *= .85f;
    if (air) {
        th = b.pitch() < -.30f ? .6f : .12f;
        br = 0;
    }
    const float W = (b.spec.mass + b.spec.riderMass) * GRAV;
    if (!air && b.s.wheel[1].load < W * .10f && b.s.wheel[0].grounded)
        br *= .45f;
    if (!air && b.s.wheel[0].load < W * .06f && la > .2f)
        th *= .5f;
    thr = damp(thr, th, th > thr ? 5.f : 14.f, dt);
    brk = damp(brk, br, 11, dt);
    c.throttle = thr;
    c.brakeF = brk * lerpf(1.f, .55f, smooth(.3f, .8f, la));
    c.brakeR = brk * .55f;
    if (air && b.pitch() > .45f)
        c.brakeR = .7f;
    c.body = clampf(e > 2 ? .55f : -brk * .7f, -1, 1);
    if (air) {
        float vp = std::atan2(b.s.vel.y, std::max(v, 3.f));
        c.body = clampf((b.pitch() - vp * .7f) * 1.5f, -.8f, .8f);
        c.lean *= .25f;
    }
    c.standing = b.spec.category == Category::Motocross || b.spec.category == Category::Enduro ? la < .35f && v > 6 : false;
    c.tuck = b.spec.category == Category::Superbike && v > 45 && la < .15f && e > 1;
    return c;
}
} // namespace tl
