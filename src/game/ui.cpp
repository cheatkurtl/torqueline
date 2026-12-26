#include "ui.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace tl {
void Ui::quad(Vec2 a, Vec2 b, Vec2 c, Vec2 d, Col k) {
    Vec4 s{0, 0, 0, 0};
    put(a, {}, k, s);
    put(b, {}, k, s);
    put(c, {}, k, s);
    put(a, {}, k, s);
    put(c, {}, k, s);
    put(d, {}, k, s);
}

void Ui::tri(Vec2 a, Vec2 b, Vec2 c, Col k) {
    Vec4 s{0, 0, 0, 0};
    put(a, {}, k, s);
    put(b, {}, k, s);
    put(c, {}, k, s);
}

void Ui::rect(float x, float y, float w, float h, Col c, float r) {
    if (r <= 0) {
        quad({x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}, c);
        return;
    }
    float hw = w * .5f * S, hh = h * .5f * S;
    Vec4 s{2, hw, hh, std::min({r * S, hw, hh})};
    float e = 1.f / S;
    Vec2 p[4] = {{x - e, y - e}, {x + w + e, y - e}, {x + w + e, y + h + e}, {x - e, y + h + e}},
         u[4] = {{-hw - 1, -hh - 1}, {hw + 1, -hh - 1}, {hw + 1, hh + 1}, {-hw - 1, hh + 1}};
    for (int i : {0, 1, 2, 0, 2, 3})
        put(p[i], u[i], c, s);
}

void Ui::gradV(float x, float y, float w, float h, Col t, Col b) {
    Vec4 s{0, 0, 0, 0};
    put({x, y}, {}, t, s);
    put({x + w, y}, {}, t, s);
    put({x + w, y + h}, {}, b, s);
    put({x, y}, {}, t, s);
    put({x + w, y + h}, {}, b, s);
    put({x, y + h}, {}, b, s);
}

void Ui::gradH(float x, float y, float w, float h, Col l, Col r) {
    Vec4 s{0, 0, 0, 0};
    put({x, y}, {}, l, s);
    put({x + w, y}, {}, r, s);
    put({x + w, y + h}, {}, r, s);
    put({x, y}, {}, l, s);
    put({x + w, y + h}, {}, r, s);
    put({x, y + h}, {}, l, s);
}

void Ui::line(Vec2 a, Vec2 b, float th, Col c) {
    Vec2 d = b - a;
    float l = length(d);
    if (l < 1e-3f)
        return;
    d = d * (1 / l);
    Vec2 n{-d.y, d.x}, m = (a + b) * .5f;
    float hw = l * .5f + th * .3f, hh = std::max(th * .5f, .5f / S), e = 1.f / S;
    Vec4 s{2, hw * S, hh * S, 0};
    auto P = [&](float u, float w) {
        return m + d * u + n * w;
    };
    float U = hw + e, Q = hh + e;
    Vec2 p[4] = {P(-U, -Q), P(U, -Q), P(U, Q), P(-U, Q)},
         u[4] = {{-U * S, -Q * S}, {U * S, -Q * S}, {U * S, Q * S}, {-U * S, Q * S}};
    for (int i : {0, 1, 2, 0, 2, 3})
        put(p[i], u[i], c, s);
}

void Ui::ring(Vec2 c, float r0, float r1, Col k) {
    float e = r1 + 1.5f / S;
    Vec4 s{4, r1 * S, r0 * S, 0};
    Vec2 q[4] = {{-e, -e}, {e, -e}, {e, e}, {-e, e}};
    for (int i : {0, 1, 2, 0, 2, 3})
        put(c + q[i], q[i] * S, k, s);
}

void Ui::arc(Vec2 p, float r0, float r1, float a0, float a1, Col c) { // drawn as ring sectors, so the rim stays anti-aliased
    int n = std::max(1, (int)std::ceil(std::fabs(a1 - a0) / .16f));
    Vec4 s{4, r1 * S, r0 * S, 0};
    float e = (r1 + 2 / S) / std::cos((a1 - a0) / n * .5f);
    auto D = [&](float a) {
        return Vec2{std::sin(a) * e, -std::cos(a) * e};
    };
    for (int i = 0; i < n; i++) {
        Vec2 a = D(lerpf(a0, a1, i / (float)n)), b = D(lerpf(a0, a1, (i + 1) / (float)n));
        put(p, {}, c, s);
        put(p + a, a * S, c, s);
        put(p + b, b * S, c, s);
    }
}

float Ui::width(const std::string& t, float size) {
    float w = 0;
    const char* s = t.c_str();
    while (*s)
        w += glyphAdvance(utf8Next(s));
    return w * size;
}

void Ui::text(float x, float y, float size, const std::string& t, Col c, int align, float weight) {
    if (t.empty())
        return;
    if (align)
        x -= width(t, size) * (align == 1 ? .5f : 1.f);
    float base = y + .7f * size;
    Vec4 st{1, 0, 0, weight};
    const char* s = t.c_str();
    while (*s) {
        uint32_t cp = utf8Next(s);
        if (cp != ' ') {
            Vec4 u = fontUV(cp);
            float x0 = x - FONT_PAD * size, x1 = x + 1.2f * size, y0 = base - size, y1 = base + .36f * size;
            Vec2 p[4] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}},
                 q[4] = {{u.x, u.y}, {u.x + u.z, u.y}, {u.x + u.z, u.y + u.w}, {u.x, u.y + u.w}};
            for (int i : {0, 1, 2, 0, 2, 3})
                put(p[i], q[i], c, st);
        }
        x += glyphAdvance(cp) * size;
    }
}

void Ui::map(Vec2 a, Vec2 b, Vec2 c, Vec2 d, Vec2 ua, Vec2 ub, Vec2 uc, Vec2 ud, Col k) {
    Vec4 s{3, 0, 0, 0};
    put(a, ua, k, s);
    put(b, ub, k, s);
    put(c, uc, k, s);
    put(a, ua, k, s);
    put(c, uc, k, s);
    put(d, ud, k, s);
}
} // namespace tl
