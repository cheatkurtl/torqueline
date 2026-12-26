#include "mesh.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

namespace tl {
static int8_t s8(float v) { return (int8_t)std::lround(clampf(v, -1, 1) * 127); }

static uint8_t u8(float v) { return (uint8_t)std::lround(sat(v) * 255); }

uint32_t MeshData::vert(Vec3 p, Vec3 n, const Mat& m) {
    Vtx x;
    x.p = p;
    x.n[0] = s8(n.x);
    x.n[1] = s8(n.y);
    x.n[2] = s8(n.z);
    x.n[3] = 0;
    x.c[0] = u8(m.c.x);
    x.c[1] = u8(m.c.y);
    x.c[2] = u8(m.c.z);
    x.c[3] = u8(m.ao);
    x.m[0] = u8(m.rough);
    x.m[1] = u8(m.metal);
    x.m[2] = u8(m.emis);
    x.m[3] = (uint8_t)m.slot;
    v.push_back(x);
    return (uint32_t)v.size() - 1;
}

void MeshData::tri(Vec3 a, Vec3 b, Vec3 c, const Mat& m) {
    Vec3 n = normalize(cross(b - a, c - a));
    uint32_t q = vert(a, n, m);
    vert(b, n, m);
    vert(c, n, m);
    i.insert(i.end(), {q, q + 1, q + 2});
}

void MeshData::quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, const Mat& m) {
    Vec3 n = normalize(cross(b - a, d - a));
    uint32_t q = vert(a, n, m);
    vert(b, n, m);
    vert(c, n, m);
    vert(d, n, m);
    i.insert(i.end(), {q, q + 1, q + 2, q, q + 2, q + 3});
}

void MeshData::box(const Mat3& r, Vec3 c, Vec3 h, const Mat& m, float bv) {
    if (bv <= 0) {
        for (int a = 0; a < 3; a++)
            for (int s = -1; s <= 1; s += 2) {
                Vec3 e[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
                Vec3 n = e[a] * (float)s, u = e[(a + 1) % 3] * (float)s, w = e[(a + 2) % 3];
                auto P = [&](float x, float y) {
                    Vec3 q = n + u * x + w * y;
                    return c + r * (q * h);
                };
                quad(P(-1, -1), P(1, -1), P(1, 1), P(-1, 1), m);
            }
        return;
    }
    const int S = 5;
    std::vector<Vec3> pts;
    const float fz[] = {-1, -1, 1, 1};
    for (int k = 0; k < 4; k++) {
        float in = (k == 0 || k == 3) ? bv : 0;
        for (int q = 0; q < 4; q++)
            for (int j = 0; j < S - 2; j++) {
                float a = (q + j / float(S - 3)) * PI / 2;
                float cx = (q == 0 || q == 3) ? 1.f : -1.f, cy = q < 2 ? 1.f : -1.f;
                float rr = std::max(bv - in, .0001f);
                pts.push_back(c + r * Vec3{cx * (h.x - bv) + std::cos(a) * rr, cy * (h.y - bv) + std::sin(a) * rr,
                                           fz[k] * h.z + (k == 0 || k == 3 ? 0 : -fz[k] * bv)});
            }
    }
    int seg = 4 * (S - 2);
    grid(pts, 4, seg, true, false, [&](int, int) { return m; });
    for (int e = 0; e < 2; e++) {
        Vec3 ce = c + r * Vec3{0, 0, e ? h.z : -h.z}, n = r * Vec3{0, 0, e ? 1.f : -1.f};
        uint32_t q = vert(ce, n, m);
        for (int j = 0; j < seg; j++)
            vert(pts[(e ? 3 : 0) * seg + j], n, m);
        for (int j = 0; j < seg; j++) {
            uint32_t a = q + 1 + j, b = q + 1 + (j + 1) % seg;
            if (e)
                i.insert(i.end(), {q, a, b});
            else
                i.insert(i.end(), {q, b, a});
        }
    }
}

void MeshData::grid(const std::vector<Vec3>& p, int R, int S, bool cs, bool cr, const std::function<Mat(int, int)>& mat,
                    bool flip) { // rings along travel, segs counter-clockwise when looking against travel
    std::vector<Vec3> n(p.size());
    int s1 = cs ? S : S - 1, r1 = cr ? R : R - 1;
    auto id = [&](int r, int s) {
        return (r % R) * S + s % S;
    };
    for (int r = 0; r < r1; r++)
        for (int s = 0; s < s1; s++) {
            Vec3 a = p[id(r, s)], b = p[id(r, s + 1)], c = p[id(r + 1, s + 1)], d = p[id(r + 1, s)];
            Vec3 k = cross(c - a, d - b) * -1.f;
            if (flip)
                k = -k;
            n[id(r, s)] += k;
            n[id(r, s + 1)] += k;
            n[id(r + 1, s)] += k;
            n[id(r + 1, s + 1)] += k;
        }
    uint32_t q = (uint32_t)v.size();
    for (int r = 0; r < R; r++)
        for (int s = 0; s < S; s++)
            vert(p[r * S + s], normalize(-n[r * S + s]), mat(r, s));
    for (int r = 0; r < r1; r++)
        for (int s = 0; s < s1; s++) {
            uint32_t a = q + id(r, s), b = q + id(r, s + 1), c = q + id(r + 1, s + 1), d = q + id(r + 1, s);
            if (flip)
                i.insert(i.end(), {a, d, c, a, c, b});
            else
                i.insert(i.end(), {a, b, c, a, c, d});
        }
}

void MeshData::loft(std::vector<Sec> s, const Mat& m, int S, bool caps, const std::function<Mat(float, float)>& paint, int sub) {
    if (s.size() < 2)
        return;
    if (s.front().z > s.back().z)
        std::reverse(s.begin(), s.end());
    std::vector<Sec> o;
    int n = (int)s.size();
    for (int k = 0; k + 1 < n; k++) {
        Sec a = s[std::max(0, k - 1)], b = s[k], c = s[k + 1], d = s[std::min(n - 1, k + 2)];
        for (int j = 0; j < sub; j++) {
            float t = j / (float)sub;
            auto H = [&](float A, float B, float C, float D) {
                return .5f * (2 * B + (C - A) * t + (2 * A - 5 * B + 4 * C - D) * t * t + (3 * B - A - 3 * C + D) * t * t * t);
            };
            o.push_back({H(a.z, b.z, c.z, d.z), H(a.y, b.y, c.y, d.y), std::max(.001f, H(a.hw, b.hw, c.hw, d.hw)),
                         std::max(.001f, H(a.hh, b.hh, c.hh, d.hh)), H(a.e, b.e, c.e, d.e), H(a.x, b.x, c.x, d.x)});
        }
    }
    o.push_back(s.back());
    std::vector<Vec3> p;
    for (auto& q : o)
        for (int k = 0; k < S; k++) {
            float a = k * 2 * PI / S, c = std::cos(a), si = std::sin(a), e = 2 / std::max(1.f, q.e);
            p.push_back(
                {q.x + sgn(c) * std::pow(std::fabs(c), e) * q.hw, q.y + sgn(si) * std::pow(std::fabs(si), e) * q.hh, q.z});
        }
    int R = (int)o.size();
    auto M = [&](int r, int k) {
        return paint ? paint(r / float(R - 1), k * 2 * PI / S) : m;
    };
    grid(p, R, S, true, false, M);
    if (caps)
        for (int e = 0; e < 2; e++) {
            int r = e ? R - 1 : 0;
            Vec3 c{o[r].x, o[r].y, o[r].z}, N{0, 0, e ? 1.f : -1.f};
            Mat mm = M(r, 0);
            uint32_t q = vert(c, N, mm);
            for (int k = 0; k < S; k++)
                vert(p[r * S + k], N, mm);
            for (int k = 0; k < S; k++) {
                uint32_t a = q + 1 + k, b = q + 1 + (k + 1) % S;
                if (e)
                    i.insert(i.end(), {q, a, b});
                else
                    i.insert(i.end(), {q, b, a});
            }
        }
}

void MeshData::tube(std::vector<Vec3> P, float r, const Mat& m, int S, bool sm, float r2) {
    if (sm && P.size() > 2) {
        std::vector<Vec3> o;
        int n = (int)P.size();
        for (int k = 0; k + 1 < n; k++) {
            Vec3 a = P[std::max(0, k - 1)], b = P[k], c = P[k + 1], d = P[std::min(n - 1, k + 2)];
            for (int j = 0; j < 5; j++) {
                float t = j / 5.f;
                o.push_back(
                    (b * 2 + (c - a) * t + (a * 2 - b * 5 + c * 4 - d) * (t * t) + (b * 3 - a - c * 3 + d) * (t * t * t)) * .5f);
            }
        }
        o.push_back(P.back());
        P = o;
    }
    int n = (int)P.size();
    std::vector<Vec3> p;
    Vec3 up = std::fabs(normalize(P[1] - P[0]).y) > .9f ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
    for (int k = 0; k < n; k++) {
        Vec3 d = normalize(P[std::min(n - 1, k + 1)] - P[std::max(0, k - 1)]);
        Mat3 b = basisZ(d, up);
        up = b.y;
        float rr = r2 > 0 ? lerpf(r, r2, k / float(n - 1)) : r;
        for (int s = 0; s < S; s++) {
            float a = s * 2 * PI / S;
            p.push_back(P[k] + (b.x * std::cos(a) + b.y * std::sin(a)) * rr);
        }
    }
    grid(p, n, S, true, false, [&](int, int) { return m; });
    for (int e = 0; e < 2; e++) {
        int r0 = e ? n - 1 : 0;
        Vec3 N = normalize(e ? P[n - 1] - P[n - 2] : P[0] - P[1]);
        uint32_t q = vert(P[r0], N, m);
        for (int s = 0; s < S; s++)
            vert(p[r0 * S + s], N, m);
        for (int s = 0; s < S; s++) {
            uint32_t a = q + 1 + s, b = q + 1 + (s + 1) % S;
            if (e)
                i.insert(i.end(), {q, a, b});
            else
                i.insert(i.end(), {q, b, a});
        }
    }
}

void MeshData::cyl(Vec3 a, Vec3 b, float ra, float rb, const Mat& m, int S, bool caps) {
    Mat3 k = basisZ(normalize(b - a), std::fabs(normalize(b - a).y) > .9f ? Vec3{1, 0, 0} : Vec3{0, 1, 0});
    std::vector<Vec3> p;
    for (int r = 0; r < 2; r++)
        for (int s = 0; s < S; s++) {
            float t = s * 2 * PI / S;
            p.push_back((r ? b : a) + (k.x * std::cos(t) + k.y * std::sin(t)) * (r ? rb : ra));
        }
    grid(p, 2, S, true, false, [&](int, int) { return m; });
    if (caps)
        for (int e = 0; e < 2; e++) {
            Vec3 N = k.z * (e ? 1.f : -1.f);
            uint32_t q = vert(e ? b : a, N, m);
            for (int s = 0; s < S; s++)
                vert(p[e * S + s], N, m);
            for (int s = 0; s < S; s++) {
                uint32_t x = q + 1 + s, y = q + 1 + (s + 1) % S;
                if (e)
                    i.insert(i.end(), {q, x, y});
                else
                    i.insert(i.end(), {q, y, x});
            }
        }
}

void MeshData::sphere(Vec3 c, Vec3 r, const Mat& m, int S, int R) {
    std::vector<Vec3> p;
    for (int k = 0; k <= R; k++)
        for (int s = 0; s < S; s++) {
            float a = -PI / 2 + PI * k / R, b = s * 2 * PI / S;
            p.push_back(c + Vec3{std::cos(a) * std::cos(b) * r.x, std::cos(a) * std::sin(b) * r.y, std::sin(a) * r.z});
        }
    uint32_t q = (uint32_t)v.size();
    grid(p, R + 1, S, true, false, [&](int, int) { return m; });
    for (size_t k = 0; k < p.size(); k++) {
        Vec3 d = p[k] - c;
        Vec3 n = normalize(Vec3{d.x / (r.x * r.x), d.y / (r.y * r.y), d.z / (r.z * r.z)});
        v[q + k].n[0] = s8(n.x);
        v[q + k].n[1] = s8(n.y);
        v[q + k].n[2] = s8(n.z);
    }
}

void MeshData::lathe(Vec3 c, Vec3 ax, const std::vector<Vec2>& pr, const Mat& m, int S, bool cp) {
    Mat3 k = basisZ(ax, std::fabs(ax.y) > .9f ? Vec3{1, 0, 0} : Vec3{0, 1, 0});
    std::vector<Vec3> p;
    int n = (int)pr.size();
    for (int s = 0; s < S; s++) {
        float t = s * 2 * PI / S;
        for (int j = 0; j < n; j++)
            p.push_back(c + (k.x * std::cos(t) + k.y * std::sin(t)) * pr[j].x + k.z * pr[j].y);
    }
    grid(p, S, n, cp, true, [&](int, int) { return m; });
}

void MeshData::append(const MeshData& o, const Mat4& t) {
    uint32_t q = (uint32_t)v.size();
    for (auto x : o.v) {
        x.p = xform(t, x.p);
        Vec3 n{x.n[0] / 127.f, x.n[1] / 127.f, x.n[2] / 127.f};
        Vec3 r = normalize(xform(t, n) - xform(t, {}));
        x.n[0] = s8(r.x);
        x.n[1] = s8(r.y);
        x.n[2] = s8(r.z);
        v.push_back(x);
    }
    for (auto k : o.i)
        i.push_back(q + k);
}

void MeshData::bounds(Vec3& a, Vec3& b) const {
    a = {1e9f, 1e9f, 1e9f};
    b = -a;
    for (auto& x : v) {
        a = vmin(a, x.p);
        b = vmax(b, x.p);
    }
}

void MeshData::digits(const std::string& s, const Mat3& r, Vec3 c, float h, const Mat& m) {
    float w = 0;
    for (char ch : s)
        w += glyphAdvance((uint8_t)ch);
    float x = -w * .5f, k = h / .7f;
    for (char ch : s) {
        for (auto& q : glyphStrokes((uint8_t)ch)) {
            Vec2 d = q.b - q.a;
            float l = length(d);
            if (l < 1e-4f)
                continue;
            Vec2 n{-d.y / l * .055f, d.x / l * .055f}, e = d * (.05f / l);
            auto P = [&](Vec2 p) {
                return c + r * Vec3{(x + p.x) * k, (p.y - .35f) * k, 0};
            };
            Vec2 a = q.a - e, b = q.b + e;
            quad(P(a - n), P(b - n), P(b + n), P(a + n), m);
        }
        x += glyphAdvance((uint8_t)ch);
    }
}

// ---------------------------------------------------------------- vector font
uint32_t utf8Next(const char*& s) {
    uint8_t c = (uint8_t)*s++;
    if (c < 0x80)
        return c;
    int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
    uint32_t r = c & (0x3F >> n);
    while (n-- && *s)
        r = r << 6 | (*s++ & 0x3F);
    return r;
}

// Each glyph: polylines on a 4 x 7 lattice (x a..e, y 0..9 with 2 = baseline, 9 = cap height, 7 = x-height); ' ' separates strokes.
static const char* glyphDef(uint32_t c, float& adv) {
    adv = .56f;
    switch (c) {
#define G(ch, s)                                                                                                                 \
    case ch:                                                                                                                     \
        return s;
#define N(ch, w, s)                                                                                                              \
    case ch:                                                                                                                     \
        adv = w;                                                                                                                 \
        return s;
        G('A', "a2c9e2 b4d4")
        G('B', "a2a9d9e8e7d6a6 d6e5e3d2a2") G('C', "e8d9b9a8a3b2d2e3") G('D', "a2a9c9e7e4c2a2") G('E', "e9a9a2e2 a6d6") G(
            'F', "e9a9a2 a6d6") G('G', "e8d9b9a8a3b2d2e3e5c5") G('H', "a2a9 e2e9 a6e6") N('I', .24f, "a2a9") G('J', "e9e3d2b2a3")
            G('K', "a2a9 e9a5 b6e2") G('L', "a9a2e2") N('M', .66f, "a2a9c5e9e2") G('N', "a2a9e2e9") G('O', "b9d9e8e3d2b2a3a8b9")
                G('P', "a2a9d9e8e6d5a5") G('Q', "b9d9e8e3d2b2a3a8b9 d4e1") G('R', "a2a9d9e8e6d5a5 c5e2") G(
                    'S', "e8d9b9a8a7b6d5e4e3d2b2a3") G('T', "a9e9 c9c2") G('U', "a9a3b2d2e3e9") G('V', "a9c2e9")
                    N('W', .7f, "a9b2c7d2e9") G('X', "a2e9 a9e2") G('Y', "a9c5e9 c5c2") G('Z', "a9e9a2e2") G(
                        '0', "b9d9e8e3d2b2a3a8b9") G('1', "b7c9c2 b2d2") G('2', "a8b9d9e8e7a2e2") G('3', "a9e9c6d6e5e3d2b2a3")
                        G('4', "d2d9a4e4") G('5', "e9a9a6d6e5e3d2a2") G('6', "d9b9a7a3b2d2e3e5d6a6") G('7', "a9e9b2")
                            G('8', "b6a7a8b9d9e8e7d6b6a5a3b2d2e3e5d6") G('9', "b2d2e4e8d9b9a8a6b5e5") N('a', .5f, "a7d7d2a2a5d5")
                                N('b', .5f, "a9a2d2d6a6") N('c', .46f, "d7a7a2d2") N('d', .5f, "d9d2a2a7d7") N(
                                    'e', .5f,
                                    "a5d5d7a7a2d2") N('f', .36f, "c9b9b2 a7c7") N('g', .5f, "d2a2a7d7d0a0")
                                    N('h', .5f, "a9a2 a7d7d2") N('i', .22f, "a2a7 a9a9") N('j', .26f, "b7b0a0 b9b9") N(
                                        'k', .48f, "a9a2 d7a4 b5d2") N('l', .24f, "a9a2")
                                        N('m', .68f, "a2a7e7e2 c7c2") N('n', .5f, "a2a7d7d2") N('o', .5f, "a2a7d7d2a2") N(
                                            'p', .5f,
                                            "a0a7d7d2a2") N('q', .5f, "d0d7a7a2d2")
                                            N('r', .4f, "a2a7c7") N('s', .48f, "d7a7a5d4d2a2") N(
                                                't', .38f, "b9b2c2 a7c7") N('u', .5f, "a7a2d2d7")
                                                N('v', .48f, "a7b2d7") N('w', .66f, "a7b2c6d2e7") N('x', .48f, "a2d7 a7d2") N(
                                                    'y', .5f,
                                                    "a7a2d2 d7d0a0") N('z', .48f, "a7d7a2d2")
                                                    N(0xE4, .5f, "a7d7d2a2a5d5 a9a9 d9d9") N(0xF6, .5f, "a2a7d7d2a2 a9a9 d9d9") N(
                                                        0xFC,
                                                        .5f, "a7a2d2d7 a9a9 d9d9") N(0xDF, .52f, "a2a9c9d8c6d5d3c2b2")
                                                        G(0xC4, "a2c8e2 b4d4 aAaA eAeA") G(
                                                            0xD6,
                                                            "b8d8e7e3d2b2a3a7b8 aAaA eAeA") G(0xDC, "a8a3b2d2e3e8 aAaA eAeA")
                                                            N(' ', .32f, "") N('.', .2f, "a2a2") N(',', .22f, "b2a1") N(
                                                                ':', .2f,
                                                                "a3a3 a6a6") N(';', .22f, "b2a1 b6b6")
                                                                N('-', .42f, "a5c5") N('+', .52f, "a5d5 b7b3") N(
                                                                    '/', .46f, "a1d9") N('!', .2f, "a9a5 a2a2")
                                                                    N('?', .5f, "a8b9d8d7b5b4 b2b2") N('(', .3f, "b9a7a3b1") N(
                                                                        ')', .3f,
                                                                        "a9b7b3a1") N('[', .3f, "b9a9a1b1")
                                                                        N(']', .3f,
                                                                          "a9b9b1a1") N('%', .62f, "a2e9 a9b9b8a8a9 d3e3e2d2d3")
                                                                            N('=', .5f, "a4d4 a6d6") N('<', .42f, "c8a5c2")
                                                                                N('>', .42f, "a8c5a2") N('\'', .2f, "a9a7") N(
                                                                                    '"', .32f, "a9a7 b9b7") N('_', .5f, "a1d1")
                                                                                    N('*', .4f, "a5c8 a8c5") N(
                                                                                        '#', .56f, "b2b9 d2d9 a4e4 a7e7")
                                                                                        N(0xB7, .24f,
                                                                                          "a5a5") N(0xB0, .32f, "a9b9b8a8a9")
                                                                                            N(0xD7, .46f,
                                                                                              "a3d6 a6d3") N(0x2022, .3f, "a5a5")
                                                                                                N(0x2013, .5f, "a5d5") N(
                                                                                                    '&', .56f, "e2a7b9c8a4b2c2e5")
                                                                                                    N('|', .2f, "a1a9")
                                                                                                        N(0x25B6, .5f, "a3a8d5a3")
#undef G
#undef N
                                                                                                            default : adv = .5f;
        return "a2a8d8d2a2";
    }
}

float glyphAdvance(uint32_t c) {
    float a;
    glyphDef(c, a);
    return a;
}

const std::vector<Stroke>& glyphStrokes(uint32_t cp) {
    static std::vector<std::pair<uint32_t, std::vector<Stroke>>> cache;
    for (auto& e : cache)
        if (e.first == cp)
            return e.second;
    std::vector<Stroke> r;
    float adv;
    const char* s = glyphDef(cp, adv);
    bool has = false;
    Vec2 last;
    while (*s) {
        if (*s == ' ') {
            has = false;
            s++;
            continue;
        }
        float x = .06f + (s[0] - 'a') * .1f, y = ((s[1] == 'A' ? 10 : s[1] - '0') - 2) * .1f;
        if (cp == 'M' || cp == 'W' || cp == 'm' || cp == 'w')
            x = .06f + (s[0] - 'a') * .13f;
        if (cp == '%')
            x = .06f + (s[0] - 'a') * .12f;
        s += 2;
        Vec2 p{x, y};
        if (has)
            r.push_back({last, p});
        last = p;
        has = true;
    }
    cache.push_back({cp, r});
    return cache.back().second;
}
} // namespace tl
