// Motorcycle dynamics. One rigid chassis (bike + rider) with 6 DOF, two unsprung masses, two spinning wheels,
// a real steering DOF, crankshaft + clutch, and a rider whose mass moves. Everything runs at PHYS_HZ.
// Wheelies, stoppies, high-/low-sides, whips and gyroscopic effects are not scripted; they fall out of the forces.
#pragma once
#include <string>
#include <vector>
#include "core/math.h"
#include "core/util.h"

namespace tl {
constexpr int PHYS_HZ = 1000;
constexpr float PHYS_DT = 1.f / PHYS_HZ;
constexpr float GRAV = 9.81f;

enum Surface : uint8_t { SURF_ASPHALT, SURF_GRAVEL, SURF_DIRT, SURF_GRASS, SURF_ROCK, SURF_SAND, SURF_MUD, SURF_COUNT };

const char* surfaceName(int s);
enum class Tyre : uint8_t { Slick, Sport, Street, Dual, Knobby, Trial, Count };
enum class Category : uint8_t { Motocross, Enduro, Supermoto, Superbike, Naked, Adventure, Trial, Stunt, Count };
const char* categoryName(Category c);

struct GroundHit {
    float h = 0;
    Vec3 n{0, 1, 0};
    Surface surf = SURF_GRASS;
};

struct SolidHit {
    Vec3 n;
    float depth = 0;
};

struct IGround { // implemented by the world and by the synthetic test tracks
    virtual ~IGround() = default;
    virtual GroundHit ground(float x, float z, float yRef) const = 0;

    virtual bool solid(Vec3 p, float r, SolidHit& out) const {
        (void)p;
        (void)r;
        (void)out;
        return false;
    }

    virtual float wetness() const { return 0; }
};

struct SuspensionSpec {
    float travel, k, preload, comp, reb;
};

struct WheelSpec {
    float radius, crown, width, inertia, unsprung;
};

struct BikeSpec {
    std::string id, brand, model, family; // family: model line in the catalogue, empty for hand-made bikes
    std::string estimated;                 // catalogue fields that are estimates
    Category category = Category::Naked;
    int year = 2025;
    float mass = 190, riderMass = 78, wheelbase = 1.42f, cgHeight = .66f, frontWeight = .49f, seatHeight = .82f;
    float rake = 24, trail = .1f, steerLock = 35;
    Vec3 inertia{34, 30, 14}; // pitch, yaw, roll (kg m2, incl. rider)
    WheelSpec wheel[2];
    SuspensionSpec susp[2];
    Tyre tyre = Tyre::Sport;
    float brake[2] = {650, 350};
    std::vector<float> curveRpm, curveNm;
    float idle = 1300, redline = 11000, crankInertia = .02f, engineBrake = .1f;
    bool crankReverse = false;
    std::vector<float> gears;
    float primary = 1.7f, finalDrive = 2.7f, cdA = .4f, antiSquat = .32f;
    // Audio / visuals
    int cylinders = 2;
    int strokes = 4;
    float displacement = 700;
    std::vector<float> firing{0, 360};
    float exhaustLen = 1.f, exhaustVol = .8f, exhaustBright = .5f;
    Vec3 color{.8f, .1f, .1f}, color2{.05f, .05f, .06f}, color3{.9f, .9f, .9f};
    std::string number = "7";
    std::string modelFile; // 3D model from a mod pack, empty = the built-in one
    float modelTurn = 0;   // degrees around the vertical axis
    bool modelZUp = false;
    float torqueAt(float rpm) const;
    float peakPower() const;
    float topGearSpeed() const;
    void fromIni(const Ini& i);
};

std::vector<BikeSpec> loadCatalog(const std::string& dataDir, const std::vector<BikeSpec>& base); // data/catalog/*.csv
std::vector<BikeSpec> loadBikes(const std::string& dataDir,
                                const std::vector<std::string>& modDirs = {}); // data/bikes + mods/*/bikes + mods/*/pack.ini overrides

struct Setup { // garage tuning, all relative
    float spring[2] = {1, 1}, comp[2] = {1, 1}, reb[2] = {1, 1}, final = 1, brakeBias = 0, engineMap = 1, steerDamper = 1;
    int tyre = -1;
    void clampAll();
    void save(Ini& i, const std::string& sec) const;
    void load(const Ini& i, const std::string& sec);
};

struct Assists {
    float balance = 1;
    bool abs = true, tc = true, antiWheelie = false, autoClutch = true, autoShift = true, wheelieAid = true;
    float stability = 0; /* arcade help: 0 = pure physics */
    float trick = 1;     /* help with wheelies, stoppies and flips: 0 = pure physics */
};

struct Controls {
    float throttle = 0, brakeF = 0, brakeR = 0, clutch = 0, lean = 0 /*+right*/, body = 0 /*+forward,-back*/;
    bool shiftUp = false, shiftDown = false, standing = false, tuck = false, paddleBack = false;
    float trickX = 0, trickY = 0, flip = 0; // trick stick (+right, +up), flip: + = backflip
    bool trickMod = false, wheelie = false, stoppie = false;
};

struct WheelState {
    float spin = 0, angle = 0, x = 0, v = 0, kappa = 0, alpha = 0, load = 0, slipLong = 0, slipLat = 0, sat = 0, brakeTemp = 40,
          tyreTemp = 45; // sat: friction use 0..1+
    Vec3 center, contact, normal{0, 1, 0}, fwd{0, 0, 1}, axle{1, 0, 0};
    Surface surf = SURF_ASPHALT;
    bool grounded = false;
    float airTime = 0;
};
enum class Crash : uint8_t { None, LowSide, HighSide, Impact, Loop };

struct BikeState { // POD: replay and network friendly
    Vec3 pos, vel, omega;
    Quat q;
    WheelState wheel[2];
    float steer = 0, steerVel = 0, rpm = 0;
    int gear = 1;
    float clutchSlip = 0, throttle = 0, load = 0;
    Vec3 riderOff, riderVel;
    float shiftTimer = 0;
    bool limiter = false;
    Crash crash = Crash::None;
    float crashTime = 0, impact = 0, airTime = 0;
    bool footDown = false;
    uint8_t trick = 0; // body position, see game/sim_tricks.h
};

class Bike {
  public:
    BikeSpec spec;
    Setup setup;
    Assists assists;
    BikeState s;
    void init(const BikeSpec& sp, const Setup& su = {});
    void reset(Vec3 groundPos, float heading, float speed = 0);
    void step(const Controls& in, const IGround& g, float dt = PHYS_DT);

    // Derived quantities
    float speed() const { return length(s.vel); }

    float forwardSpeed() const { return dot(s.vel, rotate(s.q, {0, 0, 1})); }

    float lean() const;
    float pitch() const;
    float heading() const; // rad: +right, +nose up, yaw

    float wheelieBalancePitch() const { return balance_; }

    bool airborne() const { return !s.wheel[0].grounded && !s.wheel[1].grounded; }

    Vec3 localWheelCenter(int w, float x) const;

    Vec3 headAxis() const { return headAxis_; }

    Vec3 headPoint() const { return head_; }

    float cgHeight() const { return spec.cgHeight; }

    float sag(int w) const { return sag_[w]; }

    Vec3 gForce() const { return gBody_; }

    float
    stickForCurvature(float kRight) const; // lean input that produces a path curvature (1/m, + = right) at the current speed
    float gearRatio(int g) const;

    float groundOffset() const { return spec.cgHeight; }

    float timeToLand(const IGround& g) const; // ballistic estimate, 0 when a wheel touches

  private:
    bool startFlip(float dir, float theta, float timeLeft);
    float mass_ = 0, balance_ = 0, sag_[2]{}, k_[2]{}, preload_[2]{}, comp_[2]{}, reb_[2]{};
    Vec3 invI_, I_, head_, headAxis_, wc_[2], axis_[2];
    float forkOff_ = 0, leanMax_ = 50 * DEG;
    float thr_ = 0, bf_ = 0, br_ = 0, lean_ = 0, body_ = 0, clutchPos_ = 0, limT_ = 0, tcCut_ = 1, absRel_[2] = {1, 1},
          gripTime_ = 0, betaF_ = 0, loadF_ = 1000, slopeF_ = 0, leanI_ = 0;
    Vec3 gBody_{0, GRAV, 0};
    bool shiftHeld_ = false;
    float autoShiftHold_ = 0;
    int pendingGear_ = 0;
    float flip_ = 0, flipAng_ = 0, flipTo_ = 0;
    float landed_ = 0; // time left in which a bounce after a flip is levelled out
    bool flipUsed_ = false; // the button must be let go before the next jump may start a flip
    bool settle_ = false; // a flip just ended: catch the rest of the spin before landing
    Tyre tyre_ = Tyre::Sport;
};
} // namespace tl
