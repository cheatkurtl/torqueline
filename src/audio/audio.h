// Real-time sound synthesis. No samples: engines are simulated as combustion pulses travelling through an exhaust waveguide,
// everything else (tyres, wind, impacts, rain) is filtered noise and resonators driven by the physics state.
#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include "physics/bike.h"

namespace tl {
constexpr int AUDIO_RATE = 48000, AUDIO_VOICES = 8;

struct EngineSpec {
    int cyl = 1, strokes = 4;
    float disp = 450, firing[6] = {}, pipe = .9f, vol = 1, bright = .5f, redline = 11000;
};

EngineSpec engineSpec(const BikeSpec& b);

struct VoiceParams {
    float on = 0, rpm = 1500, throttle = 0, load = 0, limiter = 0, dist = 0, pan = 0, pitch = 1, behind = 0;
};

struct AudioParams {
    VoiceParams v[AUDIO_VOICES];
    float speed = 0, skid[2] = {}, slip[2] = {}, wload[2] = {}, surf[2] = {}, rain = 0, helmet = 0, space = 0, master = .8f,
          engine = 1, effects = 1, chain = 0, air = 0, brake = 0, paused = 0;
};
enum class Sfx : uint8_t { Thud, Crash, Shift, Click, Accept, Beep, Go, Splash, Cheer, Scrape };

class EngineVoice {
  public:
    void init(const EngineSpec& s, uint32_t seed);
    void render(const VoiceParams& to, float* mono, int n); // block based, parameters are ramped
  private:
    EngineSpec s_;
    float rpm_ = 1200, thr_ = 0, load_ = 0;
    double phase_ = 0;
    float amp_[6] = {}, age_[6] = {}, dly_[2][1024] = {};
    int wp_ = 0;
    float lp_[8] = {}, bq_[3][4] = {}, hp_ = 0, hpx_ = 0, nz_ = 0, pop_ = 0, popT_ = 0, dc_ = 0;
    Rng r_{1};
    float cyclePhase_ = 0;
    float whine_ = 0;
};

class Audio {
  public:
    void init();
    void setEngine(int voice, const EngineSpec& s);
    void setParams(const AudioParams& p);
    void play(Sfx s, float gain = 1, float pan = 0);
    void render(float* stereo, int frames);

    float peak() const { return peak_.load(); }

    float cpuLoad() const { return cpu_.load(); }

  private:
    static constexpr int BLK = 128;

    struct Ev {
        Sfx s;
        float g, p;
        float t = 0;
        bool on = false;
        uint32_t seed = 1;
        float st[6] = {};
    };

    void block(float* out);
    EngineVoice v_[AUDIO_VOICES];
    float vg_[AUDIO_VOICES] = {}, vp_[AUDIO_VOICES] = {}, vlp_[AUDIO_VOICES] = {};
    EngineSpec pend_[AUDIO_VOICES];
    std::atomic<bool> dirty_[AUDIO_VOICES]{};
    std::atomic<int> gate_[AUDIO_VOICES]{};
    AudioParams slot_[3], cur_, prev_;
    std::atomic<int> latest_{0};
    int writeIdx_ = 1;
    int readIdx_ = 2;
    std::atomic<int> mid_{0}; // triple buffer
    static constexpr int QN = 64;
    Ev q_[QN];
    std::atomic<uint32_t> qw_{0};
    uint32_t qr_ = 0;
    Ev act_[16];
    Rng r_{77};
    float f_[24] = {};
    float rev_[4][8192] = {};
    int rp_ = 0;
    float rl_[4] = {};
    float out_[BLK * 2] = {};
    int pos_ = BLK;
    float lim_ = 1;
    float sq_[4] = {};
    std::atomic<float> peak_{0}, cpu_{0};
};
} // namespace tl
