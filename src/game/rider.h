// Rider animation: procedural pose driven by the physics state, two-bone IK to bars and pegs, ragdoll after a crash.
#pragma once
#include "physics/bike.h"
#include "render/mesh.h"

namespace tl {
enum Joint {
    J_HIP,
    J_CHEST,
    J_NECK,
    J_HEAD,
    J_SHL,
    J_SHR,
    J_ELL,
    J_ELR,
    J_HAL,
    J_HAR,
    J_HPL,
    J_HPR,
    J_KNL,
    J_KNR,
    J_ANL,
    J_ANR,
    J_TOL,
    J_TOR,
    J_COUNT
};

constexpr int RIDER_MATS = 15; // pelvis chest head, then left/right: upper arm, forearm, hand, thigh, shin, boot
int riderPart(int matIndex);

struct RiderPose {
    Vec3 j[J_COUNT];
    Mat4 m[RIDER_MATS];
};

struct BikePose {
    Mat4 chassis, steer, lower, wheel[2], swing;
};

struct BikeFrameGeo {
    Vec3 grip[2], peg[2], seat, swingPivot;
    float swingLen = .55f, torsoLean = .3f;
    bool dirt = false;
    Vec3 head, axis;
}; // subset of BikeModel, so the pose code runs without a renderer

BikePose bikePose(const Bike& geo, const BikeModel& m, const BikeState& s);

class RiderAnim {
  public:
    void update(const Bike& geo, const BikeModel& m, const BikeState& s, float lookYaw, float lean, float gLong, bool standing,
                bool tuck, float dt);

    void reset() {
        init_ = false;
        rag_ = false;
    }

    void startRagdoll(const BikeState& s);

    bool ragdoll() const { return rag_; }

    void stepRagdoll(const IGround& g, float dt);
    RiderPose pose;

  private:
    bool init_ = false, rag_ = false;
    float lean_ = 0, stand_ = 0, tuck_ = 0, g_ = 0, look_ = 0, foot_[2] = {}, air_ = 0, shift_ = 0, crouch_ = 0, crouchV_ = 0;
    Vec3 prevVel_;
    Vec3 p_[J_COUNT], o_[J_COUNT];
    float acc_ = 0, spin_ = 0;
    float tw_ = 0, tLean_ = 0, tFree_[2] = {}; // trick pose: weight and smoothed targets
    int tId_ = 0;
    Vec3 tHip_, tHand_[2], tFoot_[2];
    void build(bool worldSpace);
};

void solveIK(Vec3 a, Vec3 target, float l1, float l2, Vec3 pole, Vec3& mid, Vec3& end); // end is clamped to reach
} // namespace tl
