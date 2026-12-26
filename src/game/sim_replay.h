// Compact replay recording (56 bytes per bike and sample) and telemetry channels.
#pragma once
#include <deque>
#include "physics/bike.h"

namespace tl {
constexpr int REPLAY_HZ = 60;

struct RepSample {
    float p[3];
    int16_t q[4];
    int16_t steer, susp[2], rider[3];
    uint16_t ang[2];
    uint16_t rpm;
    uint8_t gear, thr, load, flags, slip[2], surf, crash;
    int16_t spin[2];
}; // flags: 1 front down, 2 rear down, 4 foot, 8 limiter, 16 standing, 32 tuck

RepSample packState(const BikeState& s, bool standing, bool tuck);
void unpackState(const RepSample& a, const RepSample& b, float t, BikeState& s, bool& standing, bool& tuck);

struct ReplayRider {
    std::string bike, name;
    float color[9];
};

class Replay {
  public:
    std::vector<ReplayRider> riders;
    std::vector<RepSample> data;
    std::string event;
    float result = 0;
    int maxFrames = REPLAY_HZ * 60 * 12;

    void clear() {
        riders.clear();
        data.clear();
        head_ = 0;
        result = 0;
        event.clear();
    }

    int frames() const { return riders.empty() ? 0 : (int)(data.size() / riders.size()); }

    float duration() const { return std::max(0, frames() - 1) / (float)REPLAY_HZ; }

    void push(const std::vector<RepSample>& row);
    bool sample(int rider, float t, BikeState& s, bool& standing, bool& tuck) const;
    bool save(const std::string& p) const;
    bool load(const std::string& p);

  private:
    const RepSample& at(int frame, int r) const {
        int n = frames();
        return data[(size_t)((head_ + frame) % n) * riders.size() + r];
    }

    int head_ = 0;
};

struct TelSample {
    float t, speed, rpm, gear, throttle, brakeF, brakeR, lean, pitch, suspF, suspR, slipF, slipR, gLong, gLat, x, y, z, dist;
};

const char* const kTelNames =
    "time_s,speed_ms,rpm,gear,throttle,brake_front,brake_rear,lean_deg,pitch_deg,susp_front_m,susp_rear_m,slip_front,slip_rear,g_long,g_lat,x_m,y_m,z_m,distance_m";

struct Telemetry {
    std::deque<TelSample> s;
    size_t cap = 100 * 60 * 6;

    void push(const TelSample& v) {
        s.push_back(v);
        if (s.size() > cap)
            s.pop_front();
    }

    bool csv(const std::string& path) const;
};
} // namespace tl
