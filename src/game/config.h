// Settings, key bindings, garage and career progress. One INI file, written atomically.
#pragma once
#include <map>
#include "physics/bike.h"
#include "platform/platform.h"
#include "render/renderer.h"

namespace tl {
enum Action {
    A_THROTTLE,
    A_BRAKEF,
    A_BRAKER,
    A_LEFT,
    A_RIGHT,
    A_FWD,
    A_BACK,
    A_UP,
    A_DOWN,
    A_CLUTCH,
    A_STAND,
    A_TUCK,
    A_CAM,
    A_RESET,
    A_LOOK,
    A_MAP,
    A_TELE,
    A_TUP,
    A_TDOWN,
    A_TLEFT,
    A_TRIGHT,
    A_FLIPB,
    A_FLIPF,
    A_COUNT
};

extern const char* const kActName[A_COUNT];
std::string keyName(int k);

struct Config {
    GfxSettings gfx;
    int quality = 2, assist = 0 /*0 beginner 1 sport 2 expert 3 custom*/;
    Assists as;
    bool autoBody = true, autoStand = true, metric = true, hud = true, minimap = true, fpsShow = false, udp = false, autoUpdate = true;
    int udpPort = 20777, cam = 0;
    float master = .8f, engine = 1, effects = 1, leanSens = 1, deadzone = .06f, rumble = 1, fov = 1, shake = 1, difficulty = .55f,
          tod = 10.5f, dayspeed = 0;
    int weather = 0, winW = 1280, winH = 720;
    int key[A_COUNT], key2[A_COUNT];
    std::string bike = "mx450f";
    std::map<std::string, Setup> setups;
    std::map<std::string, float> best;
    std::map<std::string, int> medal, paint; // paint: bike id -> colour scheme
    bool firstRun = true;
    Config();
    void load();
    void save() const;
    void applyAssist(int preset);
    void resetKeys();
};
} // namespace tl
