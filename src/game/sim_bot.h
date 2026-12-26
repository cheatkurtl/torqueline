// AI riders: a racing line with a speed profile per bike, and a controller that rides the real physics through the player's inputs.
#pragma once
#include <vector>
#include "world/world.h"

namespace tl {
float tyreGrip(Tyre t, int surf, float wet); // planning estimate, slightly below what the physics really allows

struct RacingLine {
    std::vector<Vec3> p;
    std::vector<float> k /*curvature, + = right*/, v;
    float step = 3, len = 0;
    bool closed = false;
    int n = 0;
    void build(const World& w, const Path& path, const Bike& b, float skill);
    Vec3 at(float s) const;
    float speed(float s) const;
    float curv(float s) const;
    float parTime() const;
};

struct Bot {
    float offset = 0, wantOffset = 0, thr = 0, brk = 0, wobble = 0;
    uint32_t seed = 1;
    Controls drive(const Bike& b, const RacingLine& l, float s, float dt, float pace = 1);
};
} // namespace tl
