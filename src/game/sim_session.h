// One riding session: the player, AI rivals, race / time trial / trial / stunt rules, recording. No rendering, no OS calls: fully testable.
#pragma once
#include <memory>
#include <string>
#include "sim_bot.h"
#include "sim_replay.h"
#include "sim_tricks.h"

namespace tl {
enum class Phase : uint8_t { Free, Countdown, Running, Finished };

struct Agent {
    Bike bike;
    Bot bot;
    std::shared_ptr<RacingLine> line;
    Controls ctl;
    std::string name;
    float skill = .7f, pace = 1;
    bool ai = false;
    Vec3 col[3];
    int hint = -1;
    float s = 0, lat = 0, total = 0;
    int cp = 0, lap = 0, place = 1;
    double lapStart = 0, lastLap = 0, bestLap = 0, finish = 0;
    bool done = false;
    float crashT = 0, stuckT = 0, offT = 0;
    bool wasDown[2] = {true, true};
    float lastVy = 0;
    bool wasCrashed = false;
};
enum class SimEv : uint8_t { Land, Crash, Bump, Beep, Go, Lap, BestLap, Checkpoint, Finish, Dab, Trick, Reset, Shift, Cut };

struct SimEvent {
    SimEv type;
    int agent = 0;
    float value = 0;
    Vec3 pos;
    std::string text;
};

struct TrickState {
    float wheelie = 0, stoppie = 0, drift = 0, burnout = 0, air = 0, score = 0, combo = 0, idle = 0;
    int mult = 0, last = -1;
    std::string label;
    float bestWheelie = 0, bestStoppie = 0, bestAir = 0, spin = 0, bestCombo = 0;
    float curDist = 0;
    float rot = 0, held = 0, pending = 0, whip = 0; // jump in progress: rotation, seconds in the pose, points not landed yet
    int cur = 0, flips = 0;
    uint32_t used = 0, jumpTricks = 0; // bit per trick in this combo / jump
    int flipsUsed = 0;
    std::vector<std::string> chain;    // what the combo consists of, newest last
};

constexpr float COMBO_TIME = 2.4f; // seconds to start the next trick

struct Result {
    bool valid = false;
    int place = 0, medal = 0;
    double time = 0, best = 0;
    float score = 0;
    int penalties = 0;
}; // medal: 0 none, 1 bronze, 2 silver, 3 gold

class Session {
  public:
    void init(World* w, const std::vector<BikeSpec>* bikes) {
        w_ = w;
        bikes_ = bikes;
    }

    void startFree(const BikeSpec& b, const Setup& su, const Assists& as, Vec3 pos, float heading);
    bool startEvent(int ev, const BikeSpec& b, const Setup& su, const Assists& as, float difficulty, uint32_t seed = 1);
    void restart();

    void stop() {
        ev_ = -1;
        phase = Phase::Free;
    }

    void step(const Controls& player, double dt);
    void respawn(int agent, bool toTrack); // step(): any dt, internally 1 kHz
    std::vector<Agent> agents;
    std::vector<SimEvent> events;
    Phase phase = Phase::Free;
    double time = 0, clock = 0;
    float countdown = 0;
    Result result;
    TrickState tricks;
    Replay replay;
    Telemetry telemetry;
    std::vector<float> par;
    int gate = 0, penalties = 0;
    float medalTime[3] = {};
    bool playerIsAi = false;
    float idealGap = 0;

    const EventDef* event() const { return ev_ >= 0 ? &w_->events[ev_] : nullptr; }

    int eventIndex() const { return ev_; }

    const Path* path() const;

    Agent& player() { return agents[0]; }

    const Agent& player() const { return agents[0]; }

    float remainder() const { return (float)acc_; }

    const std::vector<Vec3>* trialGates() const;

    double lapTime() const { return agents.empty() ? 0 : clock - agents[0].lapStart; }

  private:
    void rules(float dt);
    void progress(Agent& a, int i, float dt);
    void collide();
    void trick(float dt);
    void poseTrick(Agent& a, Controls& c, float dt);
    void bank();
    void beginRecording();
    void record();
    void finishPlayer();
    void place(Agent& a, float s, float lat, float speed);
    World* w_ = nullptr;
    const std::vector<BikeSpec>* bikes_ = nullptr;
    int ev_ = -1;
    double acc_ = 0, recAcc_ = 0, telAcc_ = 0;
    int beep_ = 0;
    float diff_ = .6f;
    uint32_t seed_ = 1;
    BikeSpec pb_;
    Setup psu_;
    Assists pas_;
    Controls pc_;
    bool dab_ = false, trialMoved_ = false;
    float dabT_ = 0, dist_ = 0;
    Vec3 trickPos_;
    float banked_ = 0;
    TrickMode mode_ = TrickMode::None;
    float modeT_ = 0;
};

constexpr int CHECKPOINTS = 16;
std::string fmtTime(double t);
} // namespace tl
