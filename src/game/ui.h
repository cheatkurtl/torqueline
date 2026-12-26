// Immediate-mode 2D drawing. Virtual resolution: 1080 units high, width follows the aspect ratio.
#pragma once
#include <string>
#include <vector>
#include "render/renderer.h"

namespace tl {
struct Col {
    float r = 1, g = 1, b = 1, a = 1;

    Col fade(float f) const { return {r, g, b, a * f}; }
};

namespace pal {
const Col bg{.030f, .036f, .046f, .90f}, panel{.055f, .065f, .080f, .86f}, line{1, 1, 1, .10f}, text{.93f, .95f, .97f, 1},
    dim{.60f, .66f, .72f, 1}, acc{1.f, .42f, .08f, 1}, good{.28f, .85f, .45f, 1}, bad{1.f, .25f, .22f, 1},
    blue{.25f, .62f, 1.f, 1}, gold{1.f, .78f, .24f, 1}, silver{.80f, .84f, .88f, 1}, bronze{.85f, .52f, .28f, 1};
}

class Ui {
  public:
    std::vector<UiVtx> v;
    float W = 1920, H = 1080, S = 1;

    void begin(int w, int h) {
        v.clear();
        S = h / 1080.f;
        H = 1080;
        W = w / S;
    }

    void rect(float x, float y, float w, float h, Col c, float r = 0);
    void tri(Vec2 a, Vec2 b, Vec2 c, Col k);
    void quad(Vec2 a, Vec2 b, Vec2 c, Vec2 d, Col k);
    void gradV(float x, float y, float w, float h, Col top, Col bot);
    void gradH(float x, float y, float w, float h, Col l, Col r);
    void line(Vec2 a, Vec2 b, float th, Col c);
    void ring(Vec2 p, float r0, float r1, Col c);

    void disc(Vec2 p, float r, Col c) { ring(p, -9, r, c); }

    void arc(Vec2 p, float r0, float r1, float a0, float a1, Col c); // angles: 0 = up, + = clockwise
    void text(float x, float y, float size, const std::string& s, Col c = pal::text, int align = 0,
              float weight = .03f); // y = top of the capitals; align 0 left, 1 centre, 2 right
    static float width(const std::string& s, float size);
    void map(Vec2 a, Vec2 b, Vec2 c, Vec2 d, Vec2 ua, Vec2 ub, Vec2 uc, Vec2 ud, Col k);

  private:
    void put(Vec2 p, Vec2 uv, Col c, Vec4 s) { v.push_back({{p.x * S, p.y * S, uv.x, uv.y}, {c.r, c.g, c.b, c.a}, s}); }
};
} // namespace tl
