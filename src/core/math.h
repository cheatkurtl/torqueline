// Torqueline math. Right-handed, Y up. Vehicle space: +Z forward, +Y up, +X LEFT.
// Positive rotations: +X = nose down / wheel rolling forward, +Y = turn left, +Z = lean right.
#pragma once
#include <cstddef>
#include <cstdint>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace tl {
constexpr float PI = 3.14159265358979f;
constexpr float DEG = PI / 180.f;

inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }

inline float sat(float v) { return clampf(v, 0.f, 1.f); }

inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }

inline float smooth(float a, float b, float x) {
    float t = sat((x - a) / (b - a));
    return t * t * (3 - 2 * t);
}

inline float sgn(float v) { return v < 0 ? -1.f : 1.f; }

// Frame-rate independent exponential approach.
inline float damp(float cur, float target, float rate, float dt) { return target + (cur - target) * std::exp(-rate * dt); }

inline float wrapPi(float a) {
    while (a > PI)
        a -= 2 * PI;
    while (a < -PI)
        a += 2 * PI;
    return a;
}

struct Vec2 {
    float x = 0, y = 0;
};

inline Vec2 operator+(Vec2 a, Vec2 b) { return {a.x + b.x, a.y + b.y}; }

inline Vec2 operator-(Vec2 a, Vec2 b) { return {a.x - b.x, a.y - b.y}; }

inline Vec2 operator*(Vec2 a, float s) { return {a.x * s, a.y * s}; }

inline float dot(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }

inline float length(Vec2 a) { return std::sqrt(dot(a, a)); }

struct Vec3 {
    float x = 0, y = 0, z = 0;
    Vec3() = default;

    constexpr Vec3(float X, float Y, float Z) : x(X), y(Y), z(Z) {}

    Vec3& operator+=(Vec3 b) {
        x += b.x;
        y += b.y;
        z += b.z;
        return *this;
    }

    Vec3& operator-=(Vec3 b) {
        x -= b.x;
        y -= b.y;
        z -= b.z;
        return *this;
    }

    Vec3& operator*=(float s) {
        x *= s;
        y *= s;
        z *= s;
        return *this;
    }
};

inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }

inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }

inline Vec3 operator-(Vec3 a) { return {-a.x, -a.y, -a.z}; }

inline Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }

inline Vec3 operator*(float s, Vec3 a) { return a * s; }

inline Vec3 operator*(Vec3 a, Vec3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }

inline Vec3 operator/(Vec3 a, float s) { return a * (1.f / s); }

inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

inline Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

inline float length2(Vec3 a) { return dot(a, a); }

inline float length(Vec3 a) { return std::sqrt(dot(a, a)); }

inline Vec3 normalize(Vec3 a, Vec3 fallback = {0, 1, 0}) {
    float l = length(a);
    return l > 1e-8f ? a / l : fallback;
}

inline Vec3 lerp(Vec3 a, Vec3 b, float t) { return a + (b - a) * t; }

inline Vec3 vmin(Vec3 a, Vec3 b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }

inline Vec3 vmax(Vec3 a, Vec3 b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }

struct Vec4 {
    float x = 0, y = 0, z = 0, w = 0;
};

struct Quat {
    float x = 0, y = 0, z = 0, w = 1;
};

inline Quat operator*(Quat a, Quat b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}

inline Quat conj(Quat q) { return {-q.x, -q.y, -q.z, q.w}; }

inline Quat normalize(Quat q) {
    float l = 1.f / std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return {q.x * l, q.y * l, q.z * l, q.w * l};
}

inline Quat axisAngle(Vec3 a, float r) {
    float s = std::sin(r * .5f);
    return {a.x * s, a.y * s, a.z * s, std::cos(r * .5f)};
}

inline Vec3 rotate(Quat q, Vec3 v) {
    Vec3 u{q.x, q.y, q.z};
    Vec3 t = cross(u, v) * 2.f;
    return v + t * q.w + cross(u, t);
}

inline Quat slerp(Quat a, Quat b, float t) { // nlerp: inputs are always close (interpolation between ticks)
    float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    float s = d < 0 ? -1.f : 1.f;
    return normalize(Quat{lerpf(a.x, b.x * s, t), lerpf(a.y, b.y * s, t), lerpf(a.z, b.z * s, t), lerpf(a.w, b.w * s, t)});
}

struct Mat3 {
    Vec3 x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};
};

inline Mat3 toMat3(Quat q) { return {rotate(q, {1, 0, 0}), rotate(q, {0, 1, 0}), rotate(q, {0, 0, 1})}; }

inline Vec3 operator*(const Mat3& m, Vec3 v) { return m.x * v.x + m.y * v.y + m.z * v.z; }

inline Vec3 mulT(const Mat3& m, Vec3 v) { return {dot(m.x, v), dot(m.y, v), dot(m.z, v)}; }

inline Quat fromMat3(const Mat3& m) {
    float t = m.x.x + m.y.y + m.z.z;
    Quat q;
    if (t > 0) {
        float s = std::sqrt(t + 1) * 2;
        q = {(m.y.z - m.z.y) / s, (m.z.x - m.x.z) / s, (m.x.y - m.y.x) / s, s / 4};
    } else if (m.x.x > m.y.y && m.x.x > m.z.z) {
        float s = std::sqrt(1 + m.x.x - m.y.y - m.z.z) * 2;
        q = {s / 4, (m.y.x + m.x.y) / s, (m.z.x + m.x.z) / s, (m.y.z - m.z.y) / s};
    } else if (m.y.y > m.z.z) {
        float s = std::sqrt(1 + m.y.y - m.x.x - m.z.z) * 2;
        q = {(m.y.x + m.x.y) / s, s / 4, (m.z.y + m.y.z) / s, (m.z.x - m.x.z) / s};
    } else {
        float s = std::sqrt(1 + m.z.z - m.x.x - m.y.y) * 2;
        q = {(m.z.x + m.x.z) / s, (m.z.y + m.y.z) / s, s / 4, (m.x.y - m.y.x) / s};
    }
    return normalize(q);
}

// Basis with z along dir and y as close to up as possible.
inline Mat3 basisZ(Vec3 dir, Vec3 up) {
    Mat3 m;
    m.z = normalize(dir, {0, 0, 1});
    m.x = normalize(cross(up, m.z), {1, 0, 0});
    m.y = cross(m.z, m.x);
    return m;
}

struct Mat4 { // column major
    float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

    float& at(int c, int r) { return m[c * 4 + r]; }

    float at(int c, int r) const { return m[c * 4 + r]; }
};

inline Mat4 operator*(const Mat4& a, const Mat4& b) {
    Mat4 o;
    for (int c = 0; c < 4; c++)
        for (int r = 0; r < 4; r++) {
            float s = 0;
            for (int k = 0; k < 4; k++)
                s += a.at(k, r) * b.at(c, k);
            o.at(c, r) = s;
        }
    return o;
}

inline Vec4 mul(const Mat4& a, Vec4 v) {
    return {a.at(0, 0) * v.x + a.at(1, 0) * v.y + a.at(2, 0) * v.z + a.at(3, 0) * v.w,
            a.at(0, 1) * v.x + a.at(1, 1) * v.y + a.at(2, 1) * v.z + a.at(3, 1) * v.w,
            a.at(0, 2) * v.x + a.at(1, 2) * v.y + a.at(2, 2) * v.z + a.at(3, 2) * v.w,
            a.at(0, 3) * v.x + a.at(1, 3) * v.y + a.at(2, 3) * v.z + a.at(3, 3) * v.w};
}

inline Vec3 xform(const Mat4& a, Vec3 v) {
    Vec4 r = mul(a, {v.x, v.y, v.z, 1});
    return {r.x, r.y, r.z};
}

inline Mat4 mat4(const Mat3& r, Vec3 p, Vec3 s = {1, 1, 1}) {
    Mat4 o;
    Vec3 c[3] = {r.x * s.x, r.y * s.y, r.z * s.z};
    for (int i = 0; i < 3; i++) {
        o.at(i, 0) = c[i].x;
        o.at(i, 1) = c[i].y;
        o.at(i, 2) = c[i].z;
    }
    o.at(3, 0) = p.x;
    o.at(3, 1) = p.y;
    o.at(3, 2) = p.z;
    return o;
}

inline Mat4 mat4(Quat q, Vec3 p) { return mat4(toMat3(q), p); }

inline Mat4 perspective(float fovy, float aspect, float n, float f) {
    Mat4 o;
    float t = 1.f / std::tan(fovy * .5f);
    for (float& v : o.m)
        v = 0;
    o.at(0, 0) = t / aspect;
    o.at(1, 1) = t;
    o.at(2, 2) = (f + n) / (n - f);
    o.at(3, 2) = 2 * f * n / (n - f);
    o.at(2, 3) = -1;
    return o;
}

inline Mat4 ortho(float l, float r, float b, float t, float n, float f) {
    Mat4 o;
    o.at(0, 0) = 2 / (r - l);
    o.at(1, 1) = 2 / (t - b);
    o.at(2, 2) = -2 / (f - n);
    o.at(3, 0) = -(r + l) / (r - l);
    o.at(3, 1) = -(t + b) / (t - b);
    o.at(3, 2) = -(f + n) / (f - n);
    return o;
}

inline Mat4 lookAt(Vec3 eye, Vec3 at, Vec3 up) {
    Vec3 f = normalize(at - eye), s = normalize(cross(f, up), {1, 0, 0}), u = cross(s, f);
    Mat4 o;
    o.at(0, 0) = s.x;
    o.at(1, 0) = s.y;
    o.at(2, 0) = s.z;
    o.at(0, 1) = u.x;
    o.at(1, 1) = u.y;
    o.at(2, 1) = u.z;
    o.at(0, 2) = -f.x;
    o.at(1, 2) = -f.y;
    o.at(2, 2) = -f.z;
    o.at(3, 0) = -dot(s, eye);
    o.at(3, 1) = -dot(u, eye);
    o.at(3, 2) = dot(f, eye);
    return o;
}

inline Mat4 inverse(const Mat4& a) {
    const float* m = a.m;
    Mat4 o;
    float inv[16];
    inv[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] + m[9] * m[7] * m[14] + m[13] * m[6] * m[11] -
             m[13] * m[7] * m[10];
    inv[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] - m[8] * m[7] * m[14] - m[12] * m[6] * m[11] +
             m[12] * m[7] * m[10];
    inv[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] + m[8] * m[7] * m[13] + m[12] * m[5] * m[11] -
             m[12] * m[7] * m[9];
    inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] - m[8] * m[6] * m[13] - m[12] * m[5] * m[10] +
              m[12] * m[6] * m[9];
    inv[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] - m[9] * m[3] * m[14] - m[13] * m[2] * m[11] +
             m[13] * m[3] * m[10];
    inv[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] + m[8] * m[3] * m[14] + m[12] * m[2] * m[11] -
             m[12] * m[3] * m[10];
    inv[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] - m[8] * m[3] * m[13] - m[12] * m[1] * m[11] +
             m[12] * m[3] * m[9];
    inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] + m[8] * m[2] * m[13] + m[12] * m[1] * m[10] -
              m[12] * m[2] * m[9];
    inv[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] + m[5] * m[3] * m[14] + m[13] * m[2] * m[7] -
             m[13] * m[3] * m[6];
    inv[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] - m[4] * m[3] * m[14] - m[12] * m[2] * m[7] +
             m[12] * m[3] * m[6];
    inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] + m[4] * m[3] * m[13] + m[12] * m[1] * m[7] -
              m[12] * m[3] * m[5];
    inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] - m[4] * m[2] * m[13] - m[12] * m[1] * m[6] +
              m[12] * m[2] * m[5];
    inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] - m[5] * m[3] * m[10] - m[9] * m[2] * m[7] +
             m[9] * m[3] * m[6];
    inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] + m[4] * m[3] * m[10] + m[8] * m[2] * m[7] -
             m[8] * m[3] * m[6];
    inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] - m[4] * m[3] * m[9] - m[8] * m[1] * m[7] +
              m[8] * m[3] * m[5];
    inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] + m[4] * m[2] * m[9] + m[8] * m[1] * m[6] -
              m[8] * m[2] * m[5];
    float det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    det = det != 0 ? 1.f / det : 0;
    for (int i = 0; i < 16; i++)
        o.m[i] = inv[i] * det;
    return o;
}

// Hash / value noise (deterministic on every compiler: integer hashing only).
inline uint32_t hash2(int x, int y, uint32_t seed = 0) {
    uint32_t h = seed ^ 0x9E3779B9u;
    h ^= (uint32_t)x * 0x85EBCA6Bu;
    h = (h << 13) | (h >> 19);
    h *= 0xC2B2AE35u;
    h ^= (uint32_t)y * 0x27D4EB2Fu;
    h = (h << 15) | (h >> 17);
    h *= 0x165667B1u;
    h ^= h >> 15;
    h *= 0x85EBCA77u;
    h ^= h >> 13;
    return h;
}

inline float hash01(int x, int y, uint32_t seed = 0) { return (hash2(x, y, seed) >> 8) * (1.f / 16777216.f); }

inline float vnoise(float x, float y, uint32_t seed = 0) { // [-1,1], quintic
    float fx = std::floor(x), fy = std::floor(y);
    int ix = (int)fx, iy = (int)fy;
    float u = x - fx, v = y - fy;
    u = u * u * u * (u * (u * 6 - 15) + 10);
    v = v * v * v * (v * (v * 6 - 15) + 10);
    float a = hash01(ix, iy, seed), b = hash01(ix + 1, iy, seed), c = hash01(ix, iy + 1, seed), d = hash01(ix + 1, iy + 1, seed);
    return (a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v) * 2 - 1;
}

inline float fbm(float x, float y, int oct, uint32_t seed = 0, float gain = .5f) {
    float s = 0, a = 1, n = 0;
    for (int i = 0; i < oct; i++) {
        s += a * vnoise(x, y, seed + i * 131);
        n += a;
        a *= gain;
        float t = x * 1.6f + y * 1.2f;
        y = -x * 1.2f + y * 1.6f;
        x = t;
    }
    return s / n;
}

struct Rng {
    uint32_t s;

    explicit Rng(uint32_t seed = 1) : s(seed ? seed : 1) {}

    uint32_t next() {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return s;
    }

    float f() { return (next() >> 8) * (1.f / 16777216.f); }

    float range(float a, float b) { return a + (b - a) * f(); }
};
} // namespace tl
