// CPU mesh building: lofts, tubes, boxes, revolved shapes. All models in the game are built from these at load time.
#pragma once
#include <functional>
#include <memory>
#include <vector>
#include "core/math.h"
#include "physics/bike.h"

namespace tl {
struct Vtx {
    Vec3 p;
    int8_t n[4];
    uint8_t c[4];
    uint8_t m[4];
};

struct Mat {
    Vec3 c{.5f, .5f, .5f};
    float rough = .6f, metal = 0, emis = 0;
    int slot = 0;
    float ao = 1;
}; // slot 1..3 = livery colours, 4 = switchable light

struct Sec {
    float z, y, hw, hh, e = 2.4f, x = 0;
}; // one loft section: position along Z, centre height, half sizes, superellipse exponent

struct TexSet { // pictures of an imported model: square layers of one size, RGBA
    int size = 0, layers = 0;
    std::vector<uint8_t> px;
};

struct MeshData {
    std::vector<Vtx> v;
    std::vector<uint32_t> i;
    std::vector<Vec3> uv; // imported models only: u, v, layer + 1 (0 = no picture)
    uint32_t vert(Vec3 p, Vec3 n, const Mat& m);
    void quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, const Mat& m);
    void tri(Vec3 a, Vec3 b, Vec3 c, const Mat& m);
    void box(const Mat3& r, Vec3 c, Vec3 h, const Mat& m, float bevel = 0);

    void box(Vec3 c, Vec3 h, const Mat& m, float bevel = 0) { box(Mat3{}, c, h, m, bevel); }

    void grid(const std::vector<Vec3>& pts, int rings, int segs, bool closedSeg, bool closedRing,
              const std::function<Mat(int, int)>& mat, bool flip = false);
    void loft(std::vector<Sec> s, const Mat& m, int segs = 18, bool caps = true,
              const std::function<Mat(float t, float a)>& paint = nullptr, int sub = 3);
    void tube(std::vector<Vec3> path, float r, const Mat& m, int segs = 8, bool smoothPath = true, float r2 = -1);
    void cyl(Vec3 a, Vec3 b, float ra, float rb, const Mat& m, int segs = 16, bool caps = true);
    void sphere(Vec3 c, Vec3 r, const Mat& m, int seg = 14, int ring = 10);
    void lathe(Vec3 c, Vec3 axis, const std::vector<Vec2>& prof, const Mat& m, int segs = 40,
               bool closedProf = false); // profile: (radius, along axis)
    void append(const MeshData& o, const Mat4& t);
    void digits(const std::string& s, const Mat3& r, Vec3 c, float h, const Mat& m);
    void bounds(Vec3& a, Vec3& b) const;
};

struct BikeModel {
    MeshData chassis, steer, lower, wheel[2], swing;
    Vec3 grip[2], peg[2], seat, swingPivot, headlight, tail, exhaust;
    float swingLen = .55f;
    bool dirtRider = false;
    std::shared_ptr<TexSet> tex;
    float torsoLean = .3f;
};

BikeModel buildBike(const Bike& b);

enum RiderPart { RP_PELVIS, RP_CHEST, RP_HEAD, RP_UARM, RP_FARM, RP_HAND, RP_THIGH, RP_SHIN, RP_BOOT, RP_COUNT };

struct RiderModel {
    MeshData part[RP_COUNT];
};

RiderModel buildRider(bool dirt);

namespace dim {
constexpr float UARM = .29f, FARM = .27f, THIGH = .43f, SHIN = .43f, SPINE = .46f, SHOULDER = .19f, HIP = .11f, NECK = .10f;
}

struct TreeVtxInfo {
    float hw, h;
};

MeshData buildTree(int kind, TreeVtxInfo& info);
std::vector<uint8_t> leafTexture(int n);
MeshData buildProp(int kind, int variant);

// 7-stroke vector font, also used for number plates. Glyph space: x 0..adv, y 0..1 (baseline 0, cap height .7)
struct Stroke {
    Vec2 a, b;
};

const std::vector<Stroke>& glyphStrokes(uint32_t cp);
float glyphAdvance(uint32_t cp);
uint32_t utf8Next(const char*& s);
} // namespace tl
