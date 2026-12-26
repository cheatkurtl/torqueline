// Particles, skid marks and cameras.
#pragma once
#include "config.h"
#include "rider.h"

namespace tl {
struct BikeVis { // everything needed to draw and hear one machine, from the live session or from a replay
    const Bike* geo = nullptr;
    int model = 0;
    BikeState s;
    bool standing = false, tuck = false, ghost = false;
    Vec3 col[3];
    RiderAnim anim;
    float lean = 0, gLong = 0, lastV = 0;
    Vec3 lastSkid[2];
    bool skidOn[2] = {};
    float dirt = 0;
    Vec3 prevPos;
    float acc = 0;
};

class Effects {
  public:
    void clear() {
        p_.clear();
        skid_.clear();
        skidPos_ = 0;
    }

    void emitBike(BikeVis& b, const World& w, float dt, Vec3 eye);
    void burst(Vec3 p, int surf, float strength, bool sparks);
    void update(float dt, const World& w);
    void rain(Vec3 eye, Vec3 vel, float amount, float dt);
    void collect(Frame& f, Vec3 eye);

    size_t count() const { return p_.size(); }

  private:
    struct P {
        Vec3 p, v;
        float life, max, size, grow;
        Vec4 c;
        float kind, drag, grav;
    };

    struct Sk {
        Vec3 a[2], b[2];
        Vec4 c;
    };

    std::vector<P> p_;
    std::vector<Sk> skid_;
    size_t skidPos_ = 0;
    std::vector<ParticleInst> rain_;
    Rng r_{99};

    void add(const P& q) {
        if (p_.size() < 2400)
            p_.push_back(q);
    }
};

enum CamMode { CAM_CHASE, CAM_FAR, CAM_HELMET, CAM_BAR, CAM_TV, CAM_ORBIT, CAM_COUNT };

extern const char* const kCamName[CAM_COUNT];

class CameraRig {
  public:
    int mode = CAM_CHASE;
    float orbitYaw = .7f, orbitPitch = .16f, orbitDist = 3.4f;

    void cut() { init_ = false; }

    void update(Camera& c, const BikeVis& b, const World& w, const Config& cfg, float dt, float lookX, float lookY, bool back);

    bool onboard() const { return mode == CAM_HELMET || mode == CAM_BAR; }

    Vec3 velocity;

  private:
    bool init_ = false;
    float yaw_ = 0, fov_ = 1, roll_ = 0, y_ = 0, t_ = 0, shake_ = 0, lx_ = 0, ly_ = 0, h_ = 0;
    Vec3 tv_, last_, fwd_{0, 0, 1}, up_{0, 1, 0};
    int lastMode_ = -1;
};
} // namespace tl
