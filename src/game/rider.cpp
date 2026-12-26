#include "rider.h"
#include <algorithm>
#include <cmath>
#include "sim_tricks.h"

namespace tl {
using namespace dim;
static const int kPart[RIDER_MATS] = {RP_PELVIS, RP_CHEST, RP_HEAD,  RP_UARM, RP_UARM, RP_FARM, RP_FARM, RP_HAND,
                                      RP_HAND,   RP_THIGH, RP_THIGH, RP_SHIN, RP_SHIN, RP_BOOT, RP_BOOT};

int riderPart(int i) { return kPart[i]; }

void solveIK(Vec3 a, Vec3 t, float l1, float l2, Vec3 pole, Vec3& mid, Vec3& end) {
    Vec3 d = t - a;
    float L = length(d), mx = (l1 + l2) * .998f, mn = std::fabs(l1 - l2) + .02f;
    Vec3 u = L > 1e-4f ? d / L : Vec3{0, -1, 0};
    L = clampf(L, mn, mx);
    end = a + u * L;
    float c = clampf((l1 * l1 + L * L - l2 * l2) / (2 * l1 * L), -1, 1), h = l1 * std::sqrt(std::max(0.f, 1 - c * c));
    Vec3 p = normalize(pole - u * dot(pole, u), {0, 0, 1});
    mid = a + u * (l1 * c) + p * h;
}

static Mat3 bone(Vec3 a, Vec3 b, Vec3 front) {
    Mat3 m;
    m.y = normalize(b - a);
    m.x = normalize(cross(m.y, front), {1, 0, 0});
    m.z = cross(m.x, m.y);
    return m;
}

// Trick poses in bike space. Anchor: 0 = where it normally is (grip / peg), 1 = relative to shoulder / hip, 2 = handlebar centre, 3 = seat.
struct Limb {
    int at;
    Vec3 o;
};

struct TrickPose {
    Vec3 hip; // offset from the seat
    float lean;
    Limb hand[2], foot[2]; // left, right
};

static Vec3 follow(Vec3 a, Vec3 b, float rate, float dt) { return lerp(b, a, std::exp(-rate * dt)); }

static const TrickPose& trickPose(int id) {
    static const Limb N{0, {}};
    static const TrickPose P[TK_COUNT] = {
        {{0, .1f, 0}, .3f, {N, N}, {N, N}},
        /*superman   */ {{0, .55f, -.55f}, 1.38f, {N, N}, {{1, {.09f, .14f, -.83f}}, {1, {-.09f, .14f, -.83f}}}},
        /*seat grab  */ {{0, .46f, -.92f}, 1.25f, {{3, {.11f, .05f, -.25f}}, {3, {-.11f, .05f, -.25f}}}, {{1, {.12f, .22f, -.80f}}, {1, {-.12f, .22f, -.80f}}}},
        /*nac-nac    */ {{.14f, .30f, -.10f}, .55f, {N, N}, {N, {3, {.50f, .22f, -.62f}}}},
        /*lazy boy   */ {{0, .14f, .06f}, -1.15f, {{1, {.16f, .10f, -.52f}}, {1, {-.16f, .10f, -.52f}}}, {{2, {.15f, -.04f, .04f}}, {2, {-.15f, -.04f, .04f}}}},
        /*heelclicker*/ {{0, .26f, -.02f}, .12f, {N, N}, {{2, {.07f, .24f, .10f}}, {2, {-.07f, .24f, .10f}}}},
        /*no-hander  */ {{0, .26f, -.05f}, .02f, {{1, {.52f, .16f, -.06f}}, {1, {-.52f, .16f, -.06f}}}, {N, N}},
        /*can-can    */ {{.05f, .24f, -.02f}, .30f, {N, N}, {N, {3, {.50f, .16f, .42f}}}},
        /*cliffhanger*/ {{0, .74f, .28f}, -.06f, {{1, {.22f, .50f, .04f}}, {1, {-.22f, .50f, .04f}}}, {{2, {.12f, -.05f, .02f}}, {2, {-.12f, -.05f, .02f}}}},
        /*kiss       */ {{0, 1.28f, .10f}, 2.72f, {N, N}, {{1, {.07f, .84f, -.14f}}, {1, {-.07f, .84f, -.14f}}}},
        /*one-hander */ {{.03f, .24f, -.04f}, .22f, {N, {1, {-.50f, .26f, -.04f}}}, {N, N}},
        /*cordova    */ {{0, .60f, .26f}, -.95f, {N, N}, {{2, {.13f, -.05f, .03f}}, {2, {-.13f, -.05f, .03f}}}},
        /*nf can-can */ {{.12f, .30f, -.02f}, .32f, {N, N}, {{3, {.62f, .24f, .30f}}, {3, {.52f, .32f, .42f}}}},
        /*w stand    */ {{0, .80f, -.10f}, .98f, {N, N}, {{3, {.09f, .12f, -.08f}}, {3, {-.09f, .12f, -.08f}}}},
        /*w no hand  */ {{0, .20f, -.06f}, .10f, {{1, {.54f, .10f, .02f}}, {1, {-.54f, .10f, .02f}}}, {N, N}},
        /*w flamingo */ {{0, .80f, -.08f}, 1.02f, {N, N}, {{3, {.03f, .12f, -.06f}}, {1, {-.12f, .10f, -.80f}}}},
        /*w no foot  */ {{0, .12f, -.06f}, .22f, {N, N}, {{1, {.52f, -.22f, .40f}}, {1, {-.52f, -.22f, .40f}}}},
        /*w one foot */ {{.02f, .12f, -.06f}, .22f, {N, N}, {N, {1, {-.55f, -.10f, .36f}}}},
        /*w one hand */ {{0, .14f, -.05f}, .18f, {{1, {.50f, .24f, -.02f}}, N}, {N, N}},
        /*w highchair*/ {{0, .24f, .24f}, -.05f, {N, N}, {{2, {.17f, .12f, .26f}}, {2, {-.17f, .12f, .26f}}}},
        /*s no foot  */ {{0, .16f, -.12f}, .30f, {N, N}, {{1, {.55f, -.20f, -.10f}}, {1, {-.55f, -.20f, -.10f}}}},
        /*s one foot */ {{0, .16f, -.12f}, .30f, {N, N}, {N, {1, {-.40f, -.05f, -.62f}}}},
        /*s highchair*/ {{0, .24f, .20f}, -.10f, {N, N}, {{2, {.17f, .12f, .26f}}, {2, {-.17f, .12f, .26f}}}},
        /*s one hand */ {{0, .14f, -.12f}, .25f, {{1, {.52f, .20f, -.05f}}, N}, {N, N}},
        /*s tail grab*/ {{0, .20f, -.14f}, .20f, {{3, {.10f, .08f, -.42f}}, N}, {N, N}},
        /*c no hand  */ {{0, .12f, -.05f}, .02f, {{1, {.54f, .06f, .02f}}, {1, {-.54f, .06f, .02f}}}, {N, N}},
        /*c christ   */ {{0, .90f, .02f}, .04f, {{1, {.55f, .08f, 0}}, {1, {-.55f, .08f, 0}}}, {{3, {.10f, .12f, .02f}}, {3, {-.10f, .12f, .02f}}}}};
    return P[id > 0 && id < TK_COUNT ? id : 0];
}

BikePose bikePose(const Bike& b, const BikeModel& m, const BikeState& s) {
    BikePose o;
    Mat3 R = toMat3(s.q);
    o.chassis = mat4(R, s.pos);
    Mat3 st = toMat3(axisAngle(b.headAxis(), s.steer));
    Vec3 h = b.headPoint();
    o.steer = o.chassis * mat4(st, h);
    Vec3 wf = h + st * (b.localWheelCenter(0, s.wheel[0].x) - h);
    o.lower = o.chassis * mat4(st, wf);
    o.wheel[0] = o.lower * mat4(axisAngle({1, 0, 0}, s.wheel[0].angle), {});
    Vec3 wr = b.localWheelCenter(1, s.wheel[1].x);
    o.wheel[1] = o.chassis * mat4(axisAngle({1, 0, 0}, s.wheel[1].angle), wr);
    Vec3 d = m.swingPivot - wr;
    o.swing = o.chassis * mat4(basisZ(d, {0, 1, 0}), m.swingPivot);
    return o;
}

void RiderAnim::update(const Bike& b, const BikeModel& m, const BikeState& s, float lookYaw, float leanIn, float gLong,
                       bool standing, bool tuck, float dt) {
    if (rag_)
        return;
    const bool dirt = m.dirtRider;
    const Category cat = b.spec.category;
    Mat3 R = toMat3(s.q);
    float v = dot(s.vel, R.z), roll = std::asin(clampf(-R.x.y, -1, 1)); // + = right
    bool air = !s.wheel[0].grounded && !s.wheel[1].grounded;
    if (!init_) {
        init_ = true;
        lean_ = roll;
        stand_ = standing;
        tuck_ = 0;
        g_ = 0;
        look_ = 0;
        foot_[0] = foot_[1] = 0;
        prevVel_ = s.vel;
        crouch_ = crouchV_ = 0;
        air_ = 0;
        tw_ = 0;
        tId_ = 0;
    }
    if (s.trick) {
        if (tw_ < .03f) {
            tHip_ = trickPose(s.trick).hip;
            tLean_ = trickPose(s.trick).lean;
        }
        tId_ = s.trick;
    }
    tw_ = damp(tw_, s.trick ? 1.f : 0.f, s.trick ? 9.f : 13.f, dt);
    const float tw = smooth(0, 1, tw_);
    const TrickPose& tp = trickPose(tId_);
    tHip_ = follow(tHip_, tp.hip, 11, dt);
    tLean_ = damp(tLean_, tp.lean, 11, dt);
    float freeW[2], footW[2];
    for (int k = 0; k < 2; k++) {
        tFree_[k] = damp(tFree_[k], tp.hand[k].at ? 1.f : 0.f, 12, dt);
        freeW[k] = tFree_[k] * tw;
        footW[k] = tp.foot[k].at ? tw : 0;
    }
    float az = dt > 1e-5f ? clampf((s.vel.y - prevVel_.y) / dt, -60, 90) : 0;
    prevVel_ = s.vel;
    float cf = -az * .0011f * (standing ? 1.f : .45f) * 60 - crouch_ * 190 - crouchV_ * 21;
    if (dt > 0) {
        float h = std::min(dt, .033f);
        crouchV_ += cf * h;
        crouch_ = clampf(crouch_ + crouchV_ * h, -.24f, .10f);
    } // legs work as a damped spring
    lean_ = damp(lean_, roll, 9, dt);
    stand_ = damp(stand_, standing || air ? 1.f : 0.f, 6, dt);
    tuck_ = damp(tuck_, tuck ? 1.f : 0.f, 6, dt);
    g_ = damp(g_, clampf(gLong, -1.3f, 1.3f), 6, dt);
    look_ = damp(look_, clampf(lookYaw, -1.0f, 1.0f), 7, dt);
    air_ = damp(air_, air ? 1.f : 0.f, 5, dt);
    float la = std::fabs(lean_), side = -sgn(lean_); /* +1 = left */
    float hang = (cat == Category::Superbike ? .16f : dirt ? -.05f : .07f) * smooth(.35f, .95f, la) * side;
    Vec3 hip = m.seat + Vec3{hang, .085f, 0} + Vec3{s.riderOff.x * .35f, s.riderOff.y * .3f, s.riderOff.z * .9f};
    hip.y += stand_ * (cat == Category::Trial ? .46f : dirt ? .27f : .14f) + crouch_;
    hip.z += stand_ * .04f - tuck_ * .06f;
    hip.y = std::max(hip.y, m.seat.y + .07f);
    if (la > .2f && hang != 0)
        hip.y -= std::fabs(hang) * .25f;
    float tl = m.torsoLean + stand_ * (dirt ? .34f : .22f) + tuck_ * (1.30f - m.torsoLean) * .9f - g_ * .10f -
               clampf(s.riderOff.z, -.3f, .2f) * .9f + smooth(20, 60, v) * .12f;
    tl = clampf(tl, .02f, 1.40f);
    tl = lerpf(tl, tLean_, tw);
    hip = lerp(hip, m.seat + tHip_, tw);
    float sway = (1 - tw) *
        clampf(dirt ? -lean_ * .42f : lean_ * .16f, -.45f, .45f); // dirt riders keep the body upright and push the bike down
    Vec3 up = normalize(Vec3{-std::sin(sway), std::cos(tl) * std::cos(sway), std::sin(tl) * std::cos(sway)});
    up.x = -std::sin(sway);
    Vec3* j = pose.j;
    Vec3 C = hip + normalize(lerp({0, 1, 0}, up, .75f)) * .13f, N = C + up * SPINE;
    Vec3 right0 = normalize(cross(up, Vec3{0, 0, 1} - up * up.z), {1, 0, 0});
    (void)right0;
    Vec3 X{1, 0, 0};
    X = normalize(X - up * dot(X, up));
    Mat3 st = toMat3(axisAngle(b.headAxis(), s.steer)); // shoulders follow the bars a little
    X = normalize(X + cross(up, X) * (-s.steer * .35f));
    Vec3 sh = C + up * .375f;
    j[J_HIP] = hip;
    j[J_CHEST] = C;
    j[J_NECK] = N;
    j[J_SHL] = sh + X * SHOULDER;
    j[J_SHR] = sh - X * SHOULDER;
    Vec3 gr[2];
    for (int k = 0; k < 2; k++)
        gr[k] = b.headPoint() + st * m.grip[k];
    float far = std::max(freeW[0] > .5f ? 0.f : length(gr[0] - j[J_SHL]), freeW[1] > .5f ? 0.f : length(gr[1] - j[J_SHR])), reach = (UARM + FARM + .055f) * .985f;
    if (far > reach) {
        Vec3 mid = (gr[0] + gr[1]) * .5f, d = normalize(mid - sh) * (far - reach + .005f);
        for (int q : {J_CHEST, J_NECK, J_SHL, J_SHR})
            j[q] += d;
        j[J_HIP] += d * .7f;
        hip = j[J_HIP];
        sh += d;
        N = j[J_NECK];
        C = j[J_CHEST];
    } // the torso follows before the arms overstretch
    const Vec3 bar = b.headPoint() + st * ((m.grip[0] + m.grip[1]) * .5f);
    auto anchor = [&](const Limb& l, Vec3 own) {
        return (l.at == 1 ? own : l.at == 2 ? bar : m.seat) + l.o;
    };
    for (int k = 0; k < 2; k++) {
        float d = k ? -1.f : 1.f;
        Vec3 S = j[J_SHL + k], G = gr[k], wrist = G + normalize(Vec3{d * .02f, .30f, -1.f}) * .062f;
        if (tp.hand[k].at) {
            tHand_[k] = freeW[k] < .05f ? anchor(tp.hand[k], S) : follow(tHand_[k], anchor(tp.hand[k], S), 14, dt);
        }
        wrist = lerp(wrist, tHand_[k], freeW[k]);
        Vec3 pole = Vec3{d * (dirt ? 1.05f : .60f), dirt ? .25f : -.65f, dirt ? -.15f : -.40f} + Vec3{0, 0, 0};
        Vec3 el, en;
        solveIK(S, wrist, UARM, FARM, pole, el, en);
        j[J_ELL + k] = el;
        j[J_HAL + k] = en;
        float in = (d == side ? 1.f : 0.f);
        float slow = 1 - smooth(1.2f, 4.f, std::fabs(v));
        float cornerFoot = dirt && cat != Category::Trial && !air && stand_ < .5f
                               ? in * smooth(.30f, .62f, la) * smooth(4, 8, v) * (1 - smooth(24, 34, v))
                               : 0;
        float stopFoot = s.footDown && slow > .1f && (d == (la < .04f ? 1.f : side) || std::fabs(v) < .3f) ? slow : 0;
        float ft = std::max(cornerFoot, stopFoot);
        foot_[k] = damp(foot_[k], ft, 8, dt);
        Vec3 H = hip + Vec3{d * HIP, -.02f, 0}, peg = m.peg[k] + Vec3{d * .012f, .108f, -.055f};
        j[J_HPL + k] = H;
        float gy = s.wheel[1].grounded ? m.peg[k].y - 0 : m.peg[k].y;
        (void)gy;
        Vec3 cornerT = H + Vec3{d * .30f, -.52f, .52f}, stopT{d * .37f, 0, m.peg[k].z + .10f};
        {
            float ground = -b.spec.cgHeight - std::tan(clampf(roll, -.6f, .6f)) * -(d * .37f) * -1.f;
            stopT.y = std::max(ground + .115f, H.y - (THIGH + SHIN) * .985f);
        }
        Vec3 off = cornerFoot > stopFoot ? cornerT : stopT;
        Vec3 A = lerp(peg, off, foot_[k]);
        if (tp.foot[k].at)
            tFoot_[k] = footW[k] < .05f ? anchor(tp.foot[k], H) : follow(tFoot_[k], anchor(tp.foot[k], H), 14, dt);
        A = lerp(A, tFoot_[k], footW[k]);
        float knee = !dirt && cat != Category::Stunt ? in * smooth(.42f, .95f, la) * smooth(8, 15, v) : 0;
        Vec3 kp = Vec3{d * (.18f + knee * 1.25f + stand_ * .10f), .35f, 1.f};
        Vec3 K, E;
        solveIK(H, A, THIGH, SHIN, kp, K, E);
        j[J_KNL + k] = K;
        j[J_ANL + k] = E;
        Vec3 td = normalize(
            lerp(Vec3{d * (.10f + knee * .3f), -.10f, 1}, Vec3{d * .25f, cornerFoot > stopFoot ? .35f : 0.f, 1}, foot_[k]));
        td = normalize(lerp(td, normalize((E - K) * .8f + up * .1f + Vec3{d * .05f, 0, .12f}), footW[k]));
        j[J_TOL + k] = E + td * .16f + Vec3{0, -.05f, 0};
    }
    Vec3 hd = normalize(lerp(Vec3{0, 1, 0}, up, .30f - tuck_ * .1f));
    j[J_HEAD] = N + hd * .10f;
    build(false); // head levels itself against the horizon
    {
        float ux = std::sin(look_), uz = std::cos(look_);
        float hr = clampf(lean_ * (dirt ? .55f : .45f), -.6f, .6f);
        Mat3 H = toMat3(axisAngle({0, 0, 1}, -hr) * axisAngle({1, 0, 0}, .10f + tuck_ * .06f));
        Mat3 yaw = basisZ(Vec3{ux, 0, uz}, {0, 1, 0});
        Mat3 M;
        M.x = H * yaw.x;
        M.y = H * yaw.y;
        M.z = H * yaw.z;
        pose.m[2] = mat4(M, N);
    }
    for (int k = 0; k < 2; k++) {
        Vec3 h = j[J_HAL + k], G = gr[k] + Vec3{0, .010f, 0};
        Mat3 hm = bone(h, G + (G - h) * .3f, st * Vec3{0, 1, 0});
        Vec3 bar = st * Vec3{1, 0, 0};
        hm.x = normalize(bar - hm.y * dot(bar, hm.y));
        hm.z = cross(hm.x, hm.y);
        if (freeW[k] > .4f)
            hm = bone(h, h + (h - j[J_ELL + k]), up);
        pose.m[7 + k] = mat4(hm, h);
    }
    Mat4 W = mat4(R, s.pos);
    for (auto& q : pose.m)
        q = W * q;
    for (auto& q : pose.j)
        q = s.pos + R * q;
}

void RiderAnim::build(bool world) {
    Vec3* j = pose.j;
    Vec3 X = normalize(j[J_SHL] - j[J_SHR], {1, 0, 0}), HX = normalize(j[J_HPL] - j[J_HPR], {1, 0, 0});
    auto M = [&](Vec3 a, Vec3 b, Vec3 f) {
        return mat4(bone(a, b, f), a);
    };
    auto torso = [&](Vec3 a, Vec3 b, Vec3 x) {
        Vec3 y = normalize(b - a);
        return mat4(bone(a, b, cross(x, y)), a);
    };
    pose.m[0] = torso(j[J_HIP], j[J_CHEST], HX);
    pose.m[1] = torso(j[J_CHEST], j[J_NECK], X);
    if (world)
        pose.m[2] = torso(j[J_NECK], j[J_HEAD], X);
    Vec3 cf = cross(X, normalize(j[J_NECK] - j[J_CHEST])), hf = cross(HX, normalize(j[J_CHEST] - j[J_HIP]));
    for (int k = 0; k < 2; k++) {
        Vec3 S = j[J_SHL + k], E = j[J_ELL + k], H = j[J_HAL + k];
        Vec3 bend = E - (S + H) * .5f;
        pose.m[3 + k] = M(S, E, -bend + cf * .02f);
        pose.m[5 + k] = M(E, H, -bend + cf * .02f);
        if (world)
            pose.m[7 + k] = M(H, H + (H - E), cf);
        Vec3 P = j[J_HPL + k], K = j[J_KNL + k], A = j[J_ANL + k], T = j[J_TOL + k];
        Vec3 kb = K - (P + A) * .5f;
        if (length2(kb) < 1e-5f)
            kb = hf;
        pose.m[9 + k] = M(P, K, kb);
        pose.m[11 + k] = M(K, A, kb);
        Vec3 fwd = T + (world ? Vec3{} : Vec3{0, .05f, 0}) - A;
        pose.m[13 + k] = mat4(basisZ(fwd, normalize(K - A)), A);
    }
}

struct Link {
    int a, b;
    float l;
    float k;
};

static const Link kLinks[] = {
    {J_HIP, J_CHEST, .13f, 1},      {J_CHEST, J_NECK, SPINE, 1},     {J_NECK, J_HEAD, .10f, 1},  {J_CHEST, J_SHL, .42f, 1},
    {J_CHEST, J_SHR, .42f, 1},      {J_SHL, J_SHR, SHOULDER * 2, 1}, {J_NECK, J_SHL, .21f, 1},   {J_NECK, J_SHR, .21f, 1},
    {J_HIP, J_HPL, HIP + .005f, 1}, {J_HIP, J_HPR, HIP + .005f, 1},  {J_HPL, J_HPR, HIP * 2, 1}, {J_CHEST, J_HPL, .185f, 1},
    {J_CHEST, J_HPR, .185f, 1},     {J_HIP, J_NECK, .57f, .3f},      {J_SHL, J_HPL, .57f, .15f}, {J_SHR, J_HPR, .57f, .15f},
    {J_SHL, J_ELL, UARM, 1},        {J_SHR, J_ELR, UARM, 1},         {J_ELL, J_HAL, FARM, 1},    {J_ELR, J_HAR, FARM, 1},
    {J_HPL, J_KNL, THIGH, 1},       {J_HPR, J_KNR, THIGH, 1},        {J_KNL, J_ANL, SHIN, 1},    {J_KNR, J_ANR, SHIN, 1},
    {J_ANL, J_TOL, .168f, 1},       {J_ANR, J_TOR, .168f, 1},        {J_KNL, J_TOL, .47f, .6f},  {J_KNR, J_TOR, .47f, .6f}};

void RiderAnim::startRagdoll(const BikeState& s) {
    if (rag_)
        return;
    rag_ = true;
    acc_ = 0;
    const float h = 1 / 240.f;
    Vec3 c = s.pos;
    for (int i = 0; i < J_COUNT; i++) {
        p_[i] = pose.j[i];
        Vec3 v = s.vel + cross(rotate(s.q, s.omega), p_[i] - c) * .6f;
        float l = length(v);
        if (l > 90)
            v *= 90 / l;
        v.y += .8f;
        o_[i] = p_[i] - v * h;
    }
}

void RiderAnim::stepRagdoll(const IGround& g, float dt) {
    if (!rag_)
        return;
    const float h = 1 / 240.f;
    acc_ = std::min(acc_ + dt, .1f);
    static const float rad[J_COUNT] = {.12f, .13f, .08f, .14f,  .08f,  .08f, .055f, .055f, .05f,
                                       .05f, .10f, .10f, .065f, .065f, .06f, .06f,  .045f, .045f};
    while (acc_ >= h) {
        acc_ -= h;
        for (int i = 0; i < J_COUNT; i++) {
            Vec3 v = p_[i] - o_[i];
            o_[i] = p_[i];
            p_[i] += v * .9994f + Vec3{0, -GRAV * h * h, 0};
        }
        for (int it = 0; it < 5; it++) {
            for (auto& l : kLinks) {
                Vec3 d = p_[l.b] - p_[l.a];
                float L = length(d);
                if (L < 1e-5f)
                    continue;
                Vec3 c = d * ((L - l.l) / L * .5f * l.k);
                p_[l.a] += c;
                p_[l.b] -= c;
            }
            auto keep = [&](int a, int b, float mn) {
                Vec3 d = p_[b] - p_[a];
                float L = length(d);
                if (L < mn && L > 1e-5f) {
                    Vec3 c = d * ((L - mn) / L * .5f);
                    p_[a] += c;
                    p_[b] -= c;
                }
            };
            keep(J_HPL, J_ANL, .34f);
            keep(J_HPR, J_ANR, .34f);
            keep(J_SHL, J_HAL, .20f);
            keep(J_SHR, J_HAR, .20f);
            keep(J_KNL, J_KNR, .13f);
            keep(J_ANL, J_ANR, .12f);
            keep(J_HEAD, J_CHEST, .46f);
            keep(J_KNL, J_CHEST, .30f);
            keep(J_KNR, J_CHEST, .30f);
            keep(J_ELL, J_ELR, .24f);
        }
        for (int i = 0; i < J_COUNT; i++) {
            GroundHit q = g.ground(p_[i].x, p_[i].z, p_[i].y);
            float d = (q.h + rad[i] - p_[i].y) * q.n.y;
            if (d > 0) {
                p_[i] += q.n * d;
                Vec3 v = p_[i] - o_[i];
                float vn = dot(v, q.n);
                Vec3 t = v - q.n * vn;
                float tl = length(t), mu = (q.surf == SURF_ASPHALT ? .55f : .75f) * std::max(GRAV * h * h * 1.3f, d * .5f);
                t *= tl > mu ? (tl - mu) / tl : 0.f;
                o_[i] = p_[i] - t - q.n * (vn < 0 ? -vn * .12f : vn * .5f);
            }
            SolidHit sh;
            if (g.solid(p_[i], rad[i], sh)) {
                p_[i] += sh.n * sh.depth;
                Vec3 v = p_[i] - o_[i];
                float vn = dot(v, sh.n);
                if (vn < 0)
                    v -= sh.n * (vn * 1.2f);
                o_[i] = p_[i] - v * .97f;
            }
        }
    }
    for (int i = 0; i < J_COUNT; i++)
        pose.j[i] = p_[i];
    build(true);
}
} // namespace tl
