#include "fx.h"
#include <algorithm>
#include <cmath>

namespace tl {
const char* const kCamName[CAM_COUNT] = {"Verfolger", "Verfolger weit", "Helm", "Lenker", "Streckenrand", "Orbit"};
static const Vec3 kDust[SURF_COUNT] = {{.62f, .63f, .65f}, {.50f, .46f, .40f}, {.36f, .25f, .16f}, {.26f, .24f, .13f},
                                       {.45f, .43f, .40f}, {.66f, .56f, .38f}, {.20f, .15f, .10f}};

void Effects::burst(Vec3 p, int surf, float s, bool sparks) {
    int n = (int)clampf(s * 5, 3, 36);
    Vec3 c = kDust[std::clamp(surf, 0, SURF_COUNT - 1)];
    if (surf != SURF_ASPHALT || sparks)
        for (int i = 0; i < n; i++) {
            float a = r_.range(0, 2 * PI), v = r_.range(.4f, 1.6f) * std::min(s, 6.f) * .5f;
            float L = r_.range(.5f, 1.3f);
            add({p + Vec3{0, .08f, 0},
                 {std::cos(a) * v, r_.range(.3f, 1.3f) * std::min(s, 5.f) * .35f, std::sin(a) * v},
                 L,
                 L,
                 r_.range(.12f, .3f),
                 1.1f,
                 {c.x, c.y, c.z, .34f},
                 0,
                 2.2f,
                 .6f});
        }
    if (sparks && surf == SURF_ASPHALT)
        for (int i = 0; i < n; i++) {
            float L = r_.range(.2f, .6f);
            add({p + Vec3{0, .05f, 0},
                 {r_.range(-4, 4), r_.range(.5f, 4), r_.range(-4, 4)},
                 L,
                 L,
                 .012f,
                 0,
                 {1.f, .55f, .18f, 1},
                 2,
                 .4f,
                 9.8f});
        }
}

void Effects::emitBike(BikeVis& b, const World& w, float dt, Vec3 eye) {
    if (b.ghost || length2(b.s.pos - eye) > 160 * 160) {
        b.skidOn[0] = b.skidOn[1] = false;
        return;
    }
    const float v = length(b.s.vel);
    Mat3 R = toMat3(b.s.q);
    const float wet = w.wet;
    for (int k = 0; k < 2; k++) {
        const WheelState& q = b.s.wheel[k];
        if (!q.grounded || b.s.crash != Crash::None) {
            b.skidOn[k] = false;
            continue;
        }
        const int sf = q.surf;
        Vec3 c = kDust[sf];
        float slip = std::sqrt(q.slipLong * q.slipLong + q.slipLat * q.slipLat), rate = 0;
        if (sf == SURF_ASPHALT) {
            rate = wet > .3f ? v * .8f * wet : std::max(0.f, slip - 3.5f) * 7;
        } else
            rate = clampf(v * .55f + slip * (k ? 9.f : 3.f), 0, 120) * (1 - wet * .7f);
        b.acc += rate * dt;
        int guard = 0;
        while (b.acc > 1 && guard++ < 6) {
            b.acc -= 1;
            Vec3 pos = q.contact + R.x * r_.range(-.06f, .06f) + Vec3{0, .04f, 0};
            float L;
            if (sf == SURF_ASPHALT && wet > .3f) {
                L = r_.range(.3f, .7f);
                add({pos,
                     b.s.vel * .55f + Vec3{r_.range(-.6f, .6f), r_.range(.4f, 2.f), r_.range(-.6f, .6f)},
                     L,
                     L,
                     .10f,
                     1.3f,
                     {.75f, .78f, .82f, .13f},
                     0,
                     2.5f,
                     1.f});
            } else if (sf == SURF_ASPHALT) {
                L = r_.range(.7f, 1.7f);
                add({pos,
                     b.s.vel * .22f + Vec3{r_.range(-.5f, .5f), r_.range(.3f, .9f), r_.range(-.5f, .5f)},
                     L,
                     L,
                     .16f,
                     1.4f,
                     {.80f, .80f, .82f, .20f},
                     0,
                     1.6f,
                     -.3f});
            } else {
                L = r_.range(.7f, 1.6f);
                add({pos,
                     b.s.vel * .30f + R.z * (-q.slipLong * .12f) +
                         Vec3{r_.range(-.5f, .5f), r_.range(.4f, 1.2f), r_.range(-.5f, .5f)},
                     L,
                     L,
                     .13f,
                     1.15f,
                     {c.x, c.y, c.z, .20f},
                     0,
                     1.7f,
                     .15f});
                if (k == 1 && q.slipLong > 2.5f)
                    for (int i = 0; i < 2; i++) {
                        float t = r_.range(.5f, 1.1f), s = std::min(q.slipLong, 14.f);
                        add({pos,
                             b.s.vel * .55f - R.z * (s * r_.range(.35f, .8f)) + R.x * r_.range(-1.3f, 1.3f) +
                                 Vec3{0, s * r_.range(.16f, .42f), 0},
                             t,
                             t,
                             r_.range(.012f, .034f),
                             0,
                             {c.x * .55f, c.y * .55f, c.z * .55f, 1},
                             1,
                             .25f,
                             9.8f});
                    }
            }
        }
        // marks
        float str = sf == SURF_ASPHALT ? sat((q.sat - 1.0f) * 1.1f) * sat(slip * .35f) * .75f * (1 - wet * .8f)
                    : sf == SURF_ROCK  ? 0
                                       : .30f + sat(slip * .10f) * .35f;
        Vec3 at = q.contact + q.normal * .012f;
        if (str < .04f) {
            b.skidOn[k] = false;
            continue;
        }
        if (!b.skidOn[k]) {
            b.skidOn[k] = true;
            b.lastSkid[k] = at;
            continue;
        }
        Vec3 d = at - b.lastSkid[k];
        float l = length(d);
        if (l < .22f)
            continue;
        if (l > 4) {
            b.lastSkid[k] = at;
            continue;
        }
        Vec3 sd = normalize(cross(q.normal, d), {1, 0, 0}) * ((k ? .065f : .05f) * (sf == SURF_ASPHALT ? 1.f : .85f));
        Sk e;
        e.a[0] = b.lastSkid[k] - sd;
        e.a[1] = b.lastSkid[k] + sd;
        e.b[0] = at - sd;
        e.b[1] = at + sd;
        Vec3 mc = sf == SURF_ASPHALT ? Vec3{.10f, .10f, .11f} : c * .62f;
        e.c = {mc.x, mc.y, mc.z, str};
        const size_t N = 1600;
        if (skid_.size() < N)
            skid_.push_back(e);
        else {
            skid_[skidPos_] = e;
            skidPos_ = (skidPos_ + 1) % N;
        }
        b.lastSkid[k] = at;
    }
    if (b.s.crash != Crash::None && v > 4 && r_.f() < dt * 30) {
        int sf = b.s.wheel[0].surf;
        burst(b.s.pos - Vec3{0, .4f, 0}, sf, sat(v / 15) * 1.2f, true);
    }
}

void Effects::update(float dt, const World& w) {
    size_t n = 0;
    for (auto& q : p_) {
        q.life -= dt;
        if (q.life <= 0)
            continue;
        q.v *= std::exp(-q.drag * dt);
        q.v.y -= q.grav * dt;
        q.p += q.v * dt;
        q.size += q.grow * dt;
        if (q.kind > .5f && q.v.y < 0) {
            float h = w.height(q.p.x, q.p.z);
            if (q.p.y < h) {
                if (q.kind > 1.5f) {
                    q.v.y *= -.4f;
                    q.p.y = h;
                } else
                    continue;
            }
        }
        p_[n++] = q;
    }
    p_.resize(n);
}

void Effects::rain(Vec3 eye, Vec3 vel, float a, float dt) {
    rain_.clear();
    if (a < .05f)
        return;
    static float t = 0;
    t += dt;
    int n = (int)(a * 900);
    for (int i = 0; i < n; i++) {
        float rx = hash01(i, 1), ry = hash01(i, 2), rz = hash01(i, 3), sp = 9 + hash01(i, 4) * 2;
        auto wr = [](float v, float s) {
            v = std::fmod(v, s);
            return v < 0 ? v + s : v;
        };
        const float B = 16;
        Vec3 q{wr(rx * B - eye.x, B) - B / 2, wr(ry * 9 - t * sp - eye.y, 9) - 4, wr(rz * B - eye.z, B) - B / 2};
        if (q.x * q.x + q.z * q.z < 1.2f)
            continue;
        Vec3 s = (Vec3{1.f, -sp, .4f} - vel * .8f) * .018f;
        rain_.push_back({eye + q, .0045f, {.62f, .67f, .74f, .30f}, s, 1});
    }
}

void Effects::collect(Frame& f, Vec3 eye) {
    for (auto& q : p_) {
        float t = q.life / q.max, a = q.kind < .5f ? q.c.w * std::min(1.f, t * 1.3f) * std::min(1.f, (1 - t) * 8 + .25f) : q.c.w;
        Vec3 st = q.kind > 1.5f ? q.v * .015f : Vec3{};
        f.particles.push_back({q.p, q.size, {q.c.x, q.c.y, q.c.z, a}, st, q.kind});
    }
    for (auto& q : rain_)
        f.particles.push_back(q);
    for (auto& s : skid_) {
        if (length2(s.a[0] - eye) > 130 * 130)
            continue;
        auto V = [&](Vec3 p, float u) {
            f.skid.push_back({{p.x, p.y, p.z, u}, s.c});
        };
        V(s.a[0], -1);
        V(s.a[1], 1);
        V(s.b[0], -1);
        V(s.b[0], -1);
        V(s.a[1], 1);
        V(s.b[1], 1);
    }
}

void CameraRig::update(Camera& c, const BikeVis& b, const World& w, const Config& cfg, float dt, float lx, float ly, bool back) {
    const BikeState& s = b.s;
    Mat3 R = toMat3(s.q);
    const float v = length(s.vel), hd = std::atan2(R.z.x, R.z.z);
    t_ += dt;
    const bool cr = s.crash != Crash::None;
    if (length2(s.pos - last_) > 12 * 12 || mode != lastMode_)
        init_ = false;
    lastMode_ = mode;
    last_ = s.pos;
    const bool first = !init_;
    lx_ = damp(lx_, lx, 9, dt);
    ly_ = damp(ly_, ly, 9, dt);
    c.cut = first;
    Vec3 prev = c.pos;
    float dir = v > 4 && !cr ? std::atan2(s.vel.x, s.vel.z) : hd;
    float roll = std::asin(clampf(-R.x.y, -1, 1));
    shake_ = damp(shake_,
                  clampf(v / 60, 0, 1) * .35f + (s.wheel[1].grounded && s.wheel[1].surf != SURF_ASPHALT ? sat(v / 25) * .7f : 0) +
                      sat(s.impact / 9000) * 2,
                  8, dt);
    float sh = shake_ * cfg.shake;
    auto n = [&](float f, uint32_t k) {
        return vnoise(t_ * f, k * 7.3f, k);
    };
    if (mode == CAM_CHASE || mode == CAM_FAR) {
        float far = mode == CAM_FAR ? 1.55f : 1;
        if (first) {
            yaw_ = dir;
            fov_ = 1;
            roll_ = 0;
            y_ = s.pos.y;
            h_ = 0;
        }
        if (v > 1.2f || first)
            yaw_ += wrapPi(dir - yaw_) * (1 - std::exp(-(cr ? 1.f : 4.2f + v * .05f) * dt));
        y_ = damp(y_, s.pos.y, std::fabs(s.pos.y - y_) > .8f ? 14.f : 8.f, dt);
        float a = yaw_ + (back ? PI : 0) - lx_ * 2.4f, D = (3.05f + v * .010f) * far, H = (1.02f + ly_ * .9f) * far;
        Vec3 f{std::sin(a), 0, std::cos(a)};
        Vec3 piv{s.pos.x, y_ + .42f, s.pos.z};
        Vec3 p = piv - f * D + Vec3{0, H, 0};
        float g = w.ground(p.x, p.z, p.y + 1).h + .45f;
        h_ = damp(h_, std::max(0.f, g - p.y), g > p.y + h_ ? 25.f : 4.f, dt);
        p.y = std::max(p.y + h_, g - .1f);
        SolidHit q;
        for (int i = 0; i < 3 && w.solid(p, .3f, q); i++)
            p += q.n * q.depth;
        roll_ = damp(roll_, roll * .16f, 6, dt);
        fov_ = damp(fov_, 1 + smooth(8, 75, v) * .30f, 3, dt);
        c.pos = p + Vec3{n(9, 1), n(11, 2), n(10, 3)} * (.012f * sh);
        c.target = piv + f * 1.6f + Vec3{0, .12f, 0};
        Vec3 r = normalize(cross(f, {0, 1, 0}));
        c.up = normalize(Vec3{0, 1, 0} + r * roll_);
        c.fov = 55 * DEG * fov_ * cfg.fov;
    } else if (mode == CAM_HELMET || mode == CAM_BAR) {
        Vec3 p, fw, up;
        if (mode == CAM_HELMET) {
            const Mat4& hm = b.anim.pose.m[2];
            Vec3 hp = xform(hm, {0, .115f, .095f});
            p = hp;
            if (cr) {
                fw = normalize(Vec3{hm.at(2, 0), hm.at(2, 1), hm.at(2, 2)});
                up = normalize(Vec3{hm.at(1, 0), hm.at(1, 1), hm.at(1, 2)});
            } else {
                Vec3 bf = R.z;
                bf.y *= .55f;
                fw = normalize(bf);
                float into = clampf(-dot(s.omega, Vec3{0, 1, 0}) * -.32f, -.45f, .45f);
                Mat3 Y = toMat3(axisAngle({0, 1, 0}, into));
                fw = Y * fw;
                fw.y -= .06f;
                fw = normalize(fw);
                Vec3 r = normalize(cross(fw, {0, 1, 0}));
                up = normalize(Vec3{0, 1, 0} + r * std::tan(clampf(roll, -.9f, .9f) * .55f));
            }
        } else {
            p = s.pos + R * Vec3{0, .50f, .30f};
            fw = normalize(R.z - R.y * .05f);
            up = R.y;
        }
        if (first) {
            fwd_ = fw;
            up_ = up;
        }
        float k = mode == CAM_HELMET ? 16.f : 45.f;
        fwd_ = normalize(lerp(fw, fwd_, std::exp(-k * dt)));
        up_ = normalize(lerp(up, up_, std::exp(-k * dt)));
        Vec3 f = fwd_;
        float a = (back ? PI : 0) - lx_ * 1.6f;
        f = toMat3(axisAngle({0, 1, 0}, a)) * f;
        f.y += ly_ * .5f;
        c.pos = p + Vec3{n(17, 1), n(19, 2), n(18, 3)} * (.0035f * sh);
        c.target = c.pos + normalize(f) * 5 + Vec3{n(13, 4), n(12, 5), n(11, 6)} * (.018f * sh);
        c.up = up_;
        fov_ = damp(fov_, 1 + smooth(10, 80, v) * .16f, 3, dt);
        c.fov = (mode == CAM_HELMET ? 74 : 70) * DEG * fov_ * cfg.fov;
    } else if (mode == CAM_TV) {
        float d = length(s.pos - tv_);
        if (first || d > 85 || (d > 40 && dot(s.vel, s.pos - tv_) > 0)) {
            Vec3 f = v > 2 ? normalize(Vec3{s.vel.x, 0, s.vel.z}) : normalize(Vec3{R.z.x, 0, R.z.z});
            float side = hash01((int)t_, 3) > .5f ? 1.f : -1.f, ah = clampf(v * 1.7f, 8, 55);
            tv_ = s.pos + f * ah + Vec3{f.z, 0, -f.x} * (side * (4.5f + ah * .08f));
            tv_.y = std::max(w.ground(tv_.x, tv_.z, s.pos.y + 5).h + 1.5f, s.pos.y - 1);
            SolidHit q;
            for (int i = 0; i < 6 && w.solid(tv_, .6f, q); i++)
                tv_ += q.n * (q.depth + .2f);
            if (!first)
                c.cut = true;
        }
        c.pos = tv_;
        c.target = s.pos + Vec3{0, .15f, 0};
        c.up = {0, 1, 0};
        float dd = std::max(3.f, length(s.pos - tv_));
        float want = clampf(2 * std::atan(3.4f / dd), 9 * DEG, 60 * DEG);
        fov_ = first || c.cut ? want : damp(fov_, want, 5, dt);
        c.fov = fov_;
    } else {
        Vec3 t = s.pos + Vec3{0, .1f, 0};
        float cy = std::cos(orbitPitch);
        Vec3 p = t + Vec3{std::sin(orbitYaw) * cy, std::sin(orbitPitch), std::cos(orbitYaw) * cy} * orbitDist;
        p.y = std::max(p.y, w.ground(p.x, p.z, p.y + 1).h + .2f);
        c.pos = p;
        c.target = t;
        c.up = {0, 1, 0};
        c.fov = 45 * DEG * cfg.fov;
    }
    velocity = first || c.cut || dt < 1e-5f ? s.vel : lerp(velocity, (c.pos - prev) / dt, .3f);
    if (!std::isfinite(c.pos.x + c.pos.y + c.pos.z + c.target.x)) {
        c.pos = s.pos + Vec3{0, 2, -4};
        c.target = s.pos;
    }
    init_ = true;
}
} // namespace tl
