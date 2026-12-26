#include "sim_replay.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include <cstring>

namespace tl {
static int16_t qi(float v, float s) { return (int16_t)std::lround(clampf(v * s, -32767, 32767)); }

RepSample packState(const BikeState& s, bool standing, bool tuck) {
    RepSample r{};
    r.p[0] = s.pos.x;
    r.p[1] = s.pos.y;
    r.p[2] = s.pos.z;
    r.q[0] = qi(s.q.x, 32767);
    r.q[1] = qi(s.q.y, 32767);
    r.q[2] = qi(s.q.z, 32767);
    r.q[3] = qi(s.q.w, 32767);
    r.steer = qi(s.steer, 20000);
    r.rider[0] = qi(s.riderOff.x, 20000);
    r.rider[1] = qi(s.riderOff.y, 20000);
    r.rider[2] = qi(s.riderOff.z, 20000);
    for (int w = 0; w < 2; w++) {
        const WheelState& k = s.wheel[w];
        r.susp[w] = qi(k.x, 50000);
        float a = std::fmod(k.angle, 2 * PI);
        if (a < 0)
            a += 2 * PI;
        r.ang[w] = (uint16_t)(a / (2 * PI) * 65535);
        r.spin[w] = qi(k.spin, 50);
        r.slip[w] = (uint8_t)clampf(k.sat * 100, 0, 255);
        if (k.grounded)
            r.flags |= 1 << w;
    }
    r.surf = (uint8_t)(s.wheel[0].surf | (s.wheel[1].surf << 4));
    r.rpm = (uint16_t)clampf(s.rpm, 0, 65535);
    r.gear = (uint8_t)((s.gear & 7) | (s.trick << 3));
    r.thr = (uint8_t)(sat(s.throttle) * 255);
    r.load = (uint8_t)(sat(s.load) * 255);
    if (s.footDown)
        r.flags |= 4;
    if (s.limiter)
        r.flags |= 8;
    if (standing)
        r.flags |= 16;
    if (tuck)
        r.flags |= 32;
    r.crash = (uint8_t)s.crash;
    return r;
}

void unpackState(const RepSample& a, const RepSample& b, float t, BikeState& s, bool& standing, bool& tuck) {
    auto L = [&](float x, float y) {
        return lerpf(x, y, t);
    };
    auto Q = [](const RepSample& r) {
        const float k = 1 / 32767.f;
        return normalize(Quat{r.q[0] * k, r.q[1] * k, r.q[2] * k, r.q[3] * k});
    };
    Vec3 pa{a.p[0], a.p[1], a.p[2]}, pb{b.p[0], b.p[1], b.p[2]};
    bool cut = length(pb - pa) > 4;
    if (cut)
        t = 0;
    s.pos = lerp(pa, pb, t);
    s.vel = cut ? Vec3{} : (pb - pa) * (float)REPLAY_HZ;
    Quat qa = Q(a), qb = Q(b);
    s.q = slerp(qa, qb, t);
    Quat dq = conj(qa) * qb;
    if (dq.w < 0)
        dq = {-dq.x, -dq.y, -dq.z, -dq.w};
    s.omega = cut ? Vec3{} : Vec3{dq.x, dq.y, dq.z} * (2.f * REPLAY_HZ);
    s.steer = L(a.steer, b.steer) / 20000;
    s.riderOff = {L(a.rider[0], b.rider[0]) / 20000, L(a.rider[1], b.rider[1]) / 20000, L(a.rider[2], b.rider[2]) / 20000};
    const RepSample& n = t < .5f ? a : b;
    for (int w = 0; w < 2; w++) {
        WheelState& k = s.wheel[w];
        k.x = L(a.susp[w], b.susp[w]) / 50000;
        k.spin = L(a.spin[w], b.spin[w]) / 50;
        float a0 = a.ang[w] / 65535.f * 2 * PI, turn = k.spin / REPLAY_HZ, a1 = b.ang[w] / 65535.f * 2 * PI;
        a1 += std::round((a0 + turn - a1) / (2 * PI)) * 2 * PI;
        k.angle = L(a0, a1);
        k.sat = L(a.slip[w], b.slip[w]) / 100;
        k.grounded = n.flags & (1 << w);
        k.surf = (Surface)std::min<int>((n.surf >> (w * 4)) & 15, SURF_COUNT - 1);
        k.load = k.grounded ? 1100.f : 0;
    }
    s.rpm = L(a.rpm, b.rpm);
    s.gear = n.gear & 7;
    s.trick = n.gear >> 3;
    s.throttle = L(a.thr, b.thr) / 255;
    s.load = L(a.load, b.load) / 255;
    s.footDown = n.flags & 4;
    s.limiter = n.flags & 8;
    standing = n.flags & 16;
    tuck = n.flags & 32;
    s.crash = (Crash)std::min<int>(n.crash, 4);
}

void Replay::push(const std::vector<RepSample>& row) {
    if (row.size() != riders.size() || row.empty())
        return;
    int n = frames();
    if (n < maxFrames)
        data.insert(data.end(), row.begin(), row.end());
    else {
        std::copy(row.begin(), row.end(), data.begin() + (std::ptrdiff_t)((size_t)head_ * riders.size()));
        head_ = (head_ + 1) % n;
    }
}

bool Replay::sample(int r, float t, BikeState& s, bool& st, bool& tk) const {
    int n = frames();
    if (n < 2 || r < 0 || r >= (int)riders.size())
        return false;
    float f = clampf(t * REPLAY_HZ, 0, n - 1.001f);
    int i = (int)f;
    unpackState(at(i, r), at(i + 1, r), f - i, s, st, tk);
    return true;
}

bool Replay::save(const std::string& path) const {
    std::string o = "TQR2";
    auto P = [&](const void* d, size_t n) {
        o.append((const char*)d, n);
    };
    auto S = [&](const std::string& s) {
        uint16_t n = (uint16_t)std::min<size_t>(s.size(), 1000);
        P(&n, 2);
        P(s.data(), n);
    };
    uint32_t nr = (uint32_t)riders.size(), nf = (uint32_t)frames();
    P(&nr, 4);
    P(&nf, 4);
    P(&result, 4);
    S(event);
    for (auto& r : riders) {
        S(r.bike);
        S(r.name);
        P(r.color, sizeof r.color);
    }
    for (uint32_t f = 0; f < nf; f++)
        P(&at((int)f, 0), sizeof(RepSample) * nr);
    return writeFile(path, o.data(), o.size());
}

bool Replay::load(const std::string& path) {
    std::string d;
    if (!readFile(path, d) || d.size() < 16 || memcmp(d.data(), "TQR2", 4))
        return false;
    size_t p = 4;
    bool ok = true;
    auto G = [&](void* o, size_t n) {
        if (p + n > d.size()) {
            ok = false;
            memset(o, 0, n);
            return;
        }
        memcpy(o, d.data() + p, n);
        p += n;
    };
    auto S = [&] {
        uint16_t n;
        G(&n, 2);
        if (n > 1000 || p + n > d.size()) {
            ok = false;
            return std::string();
        }
        std::string s = d.substr(p, n);
        p += n;
        return s;
    };
    uint32_t nr, nf;
    clear();
    G(&nr, 4);
    G(&nf, 4);
    G(&result, 4);
    if (nr == 0 || nr > 32 || nf > 4000000) {
        clear();
        return false;
    }
    event = S();
    for (uint32_t i = 0; i < nr && ok; i++) {
        ReplayRider r;
        r.bike = S();
        r.name = S();
        G(r.color, sizeof r.color);
        riders.push_back(r);
    }
    size_t need = (size_t)nr * nf * sizeof(RepSample);
    if (!ok || p + need != d.size()) {
        clear();
        return false;
    }
    data.resize((size_t)nr * nf);
    if (need)
        memcpy(data.data(), d.data() + p, need);
    for (auto& r : data)
        for (float f : r.p)
            if (!std::isfinite(f) || std::fabs(f) > 1e6f) {
                clear();
                return false;
            }
    return true;
}

bool Telemetry::csv(const std::string& path) const {
    std::string o = kTelNames;
    o += "\n";
    char b[512];
    for (auto& v : s) {
        int n = snprintf(b, sizeof b,
                         "%.3f,%.3f,%.0f,%.0f,%.3f,%.3f,%.3f,%.2f,%.2f,%.4f,%.4f,%.3f,%.3f,%.3f,%.3f,%.2f,%.2f,%.2f,%.2f\n", v.t,
                         v.speed, v.rpm, v.gear, v.throttle, v.brakeF, v.brakeR, v.lean, v.pitch, v.suspF, v.suspR, v.slipF,
                         v.slipR, v.gLong, v.gLat, v.x, v.y, v.z, v.dist);
        o.append(b, (size_t)n);
    }
    return writeFile(path, o.data(), o.size());
}
} // namespace tl
