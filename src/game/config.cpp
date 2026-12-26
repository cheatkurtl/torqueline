#include "config.h"
#include <algorithm>
#include <cstdio>
#include <string>
#include <cstdlib>
#include <cstring>
#include "core/util.h"

namespace tl {
const char* const kActName[A_COUNT] = {"Gas",
                                       "Vorderbremse",
                                       "Hinterbremse",
                                       "Neigen links",
                                       "Neigen rechts",
                                       "Gewicht vor",
                                       "Gewicht zur\xC3\xBC"
                                       "ck",
                                       "Hochschalten",
                                       "Runterschalten",
                                       "Kupplung",
                                       "Stehen / Sitzen",
                                       "Ducken",
                                       "Kamera",
                                       "Zur\xC3\xBC"
                                       "cksetzen",
                                       "Blick zur\xC3\xBC"
                                       "ck",
                                       "Karte",
                                       "Telemetrie",
                                       "Trick hoch / Stoppie",
                                       "Trick runter / Wheelie",
                                       "Trick links",
                                       "Trick rechts",
                                       "Backflip",
                                       "Frontflip"};
static const char* kActId[A_COUNT] = {"throttle",    "brake_front", "brake_rear", "left",   "right",    "weight_fwd",
                                      "weight_back", "shift_up",    "shift_down", "clutch", "stand",    "tuck",
                                      "camera",      "reset",       "look_back",  "map",    "telemetry",
                                      "trick_up",    "trick_down",  "trick_left", "trick_right", "backflip", "frontflip"};

std::string keyName(int k) {
    static const char* row1 = "1234567890";
    static const char* a = "QWERTYUIOP";
    static const char* b = "ASDFGHJKL";
    static const char* c = "ZXCVBNM";
    static char s[4];
    s[1] = 0;
    if (k >= K_1 && k <= K_0) {
        s[0] = row1[k - K_1];
        return s;
    }
    if (k >= K_Q && k <= K_P) {
        s[0] = a[k - K_Q];
        if (k == K_Y)
            s[0] = 'Z';
        return s;
    }
    if (k >= K_A && k <= K_L) {
        s[0] = b[k - K_A];
        return s;
    }
    if (k >= K_Z && k <= K_M) {
        s[0] = c[k - K_Z];
        if (k == K_Z)
            s[0] = 'Y';
        return s;
    } // German layout labels
    switch (k) {
    case 0:
        return "–";
    case K_ESC:
        return "Esc";
    case K_BACK:
        return "R\xC3\xBC"
               "cktaste";
    case K_TAB:
        return "Tab";
    case K_ENTER:
        return "Enter";
    case K_LCTRL:
        return "Strg";
    case K_LSHIFT:
        return "Umschalt";
    case K_RSHIFT:
        return "Umschalt R";
    case K_LALT:
        return "Alt";
    case K_SPACE:
        return "Leertaste";
    case K_UP:
        return "Pfeil hoch";
    case K_DOWN:
        return "Pfeil runter";
    case K_LEFT:
        return "Pfeil links";
    case K_RIGHT:
        return "Pfeil rechts";
    case K_PGUP:
        return "Bild hoch";
    case K_PGDN:
        return "Bild runter";
    case K_COMMA:
        return ",";
    case K_DOT:
        return ".";
    }
    static char f[12];
    if (k >= K_F1 && k <= K_F10) {
        snprintf(f, sizeof f, "F%d", k - K_F1 + 1);
        return f;
    }
    snprintf(f, sizeof f, "Taste %d", k);
    return f;
}

void Config::resetKeys() {
    const int d[] = {K_W, K_S, K_SPACE, K_A, K_D, K_LCTRL, K_LSHIFT, K_E, K_Q, K_X, K_V, K_F, K_C, K_R, K_B, K_M, K_T, K_I, K_K, K_J, K_L, K_U, K_O},
              e[] = {K_UP, K_DOWN, 0, K_LEFT, K_RIGHT, 0, 0, K_PGUP, K_PGDN, 0, 0, 0, 0, K_BACK, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    for (int i = 0; i < A_COUNT; i++) {
        key[i] = d[i];
        key2[i] = e[i];
    }
}

Config::Config() {
    gfx.preset(quality);
    applyAssist(0);
    resetKeys();
}

void Config::applyAssist(int p) {
    assist = p;
    if (p == 0) {
        as = Assists{};
        as.antiWheelie = true;
        as.stability = .8f;
        autoBody = autoStand = true;
    } else if (p == 1) {
        as = Assists{};
        as.antiWheelie = false;
        as.stability = .35f;
        as.trick = .8f;
        autoBody = false;
        autoStand = true;
    } else if (p == 2) {
        as = Assists{};
        as.balance = .7f;
        as.antiWheelie = as.tc = as.abs = as.autoShift = as.wheelieAid = false;
        as.stability = 0;
        as.trick = 0;
        autoBody = autoStand = false;
    }
}

void Config::load() {
    Ini i;
    if (!i.load(userDir() + "/config.ini"))
        return;
    firstRun = false;
    quality = std::clamp(i.integer("gfx.quality", 2), 0, 4);
    gfx.preset(std::min(quality, 3));
    GfxSettings& g = gfx;
    g.scale = clampf(i.num("gfx.scale", g.scale), .5f, 1.5f);
    g.dynamicRes = i.flag("gfx.dynamic", g.dynamicRes);
    g.targetFps = std::clamp(i.integer("gfx.target_fps", 60), 30, 240);
    g.shadows = std::clamp(i.integer("gfx.shadows", g.shadows), 0, 3);
    g.grass = std::clamp(i.integer("gfx.grass", g.grass), 0, 3);
    g.trees = std::clamp(i.integer("gfx.trees", g.trees), 0, 3);
    g.ssao = std::clamp(i.integer("gfx.ssao", g.ssao), 0, 1);
    g.bloom = std::clamp(i.integer("gfx.bloom", g.bloom), 0, 1);
    g.motionBlur = clampf(i.num("gfx.motion_blur", g.motionBlur), 0, 1);
    g.vsync = i.flag("gfx.vsync", true);
    g.fullscreen = i.flag("gfx.fullscreen", false);
    winW = std::clamp(i.integer("gfx.window_w", 1280), 640, 7680);
    winH = std::clamp(i.integer("gfx.window_h", 720), 360, 4320);
    applyAssist(std::clamp(i.integer("assist.preset", 0), 0, 3));
    as.balance = clampf(i.num("assist.balance", as.balance), 0, 1);
    as.stability = clampf(i.num("assist.stability", as.stability), 0, 1);
    as.trick = clampf(i.num("assist.trick", as.trick), 0, 1);
    as.abs = i.flag("assist.abs", as.abs);
    as.tc = i.flag("assist.tc", as.tc);
    as.antiWheelie = i.flag("assist.anti_wheelie", as.antiWheelie);
    as.autoClutch = i.flag("assist.auto_clutch", as.autoClutch);
    as.autoShift = i.flag("assist.auto_shift", as.autoShift);
    as.wheelieAid = i.flag("assist.wheelie_aid", as.wheelieAid);
    autoBody = i.flag("assist.auto_body", autoBody);
    autoStand = i.flag("assist.auto_stand", autoStand);
    master = sat(i.num("audio.master", master));
    engine = sat(i.num("audio.engine", engine));
    effects = sat(i.num("audio.effects", effects));
    leanSens = clampf(i.num("input.lean", 1), .5f, 1.5f);
    deadzone = clampf(i.num("input.deadzone", .06f), 0, .4f);
    rumble = sat(i.num("input.rumble", 1));
    fov = clampf(i.num("view.fov", 1), .7f, 1.4f);
    shake = clampf(i.num("view.shake", 1), 0, 1.5f);
    cam = std::clamp(i.integer("view.camera", 0), 0, 4);
    metric = i.flag("view.metric", true);
    hud = i.flag("view.hud", true);
    minimap = i.flag("view.minimap", true);
    fpsShow = i.flag("view.fps", false);
    udp = i.flag("telemetry.udp", false);
    udpPort = std::clamp(i.integer("telemetry.port", 20777), 1024, 65535);
    autoUpdate = i.flag("update.auto", true); // read by the launcher
    difficulty = sat(i.num("game.difficulty", .55f));
    tod = clampf(i.num("game.time", 10.5f), 0, 24);
    dayspeed = clampf(i.num("game.day_speed", 0), 0, 120);
    weather = std::clamp(i.integer("game.weather", 0), 0, 3);
    bike = i.str("game.bike", bike);
    for (int k = 0; k < A_COUNT; k++) {
        key[k] = i.integer(std::string("keys.") + kActId[k], key[k]) & 255;
        key2[k] = i.integer(std::string("keys.") + kActId[k] + "_alt", key2[k]) & 255;
    }
    for (auto& e : i.kv) {
        auto pre = [&](const char* p) {
            size_t n = strlen(p);
            return e.first.compare(0, n, p) == 0 ? e.first.substr(n) : std::string();
        };
        std::string s;
        if (!(s = pre("best.")).empty())
            best[s] = (float)atof(e.second.c_str());
        else if (!(s = pre("medal.")).empty())
            medal[s] = std::clamp(atoi(e.second.c_str()), 0, 3);
        else if (!(s = pre("paint.")).empty())
            paint[s] = std::clamp(atoi(e.second.c_str()), 0, 63);
        else if (!(s = pre("setup_")).empty()) {
            size_t d = s.find('.');
            if (d != std::string::npos) {
                std::string id = s.substr(0, d);
                if (!setups.count(id))
                    setups[id].load(i, "setup_" + id);
            }
        }
    }
}

void Config::save() const {
    Ini i;
    i.set("gfx.quality", quality);
    i.set("gfx.scale", gfx.scale);
    i.set("gfx.dynamic", gfx.dynamicRes);
    i.set("gfx.target_fps", gfx.targetFps);
    i.set("gfx.shadows", gfx.shadows);
    i.set("gfx.grass", gfx.grass);
    i.set("gfx.trees", gfx.trees);
    i.set("gfx.ssao", gfx.ssao);
    i.set("gfx.bloom", gfx.bloom);
    i.set("gfx.motion_blur", gfx.motionBlur);
    i.set("gfx.vsync", gfx.vsync);
    i.set("gfx.fullscreen", gfx.fullscreen);
    i.set("gfx.window_w", winW);
    i.set("gfx.window_h", winH);
    i.set("assist.preset", assist);
    i.set("assist.balance", as.balance);
    i.set("assist.stability", as.stability);
    i.set("assist.trick", as.trick);
    i.set("assist.abs", as.abs);
    i.set("assist.tc", as.tc);
    i.set("assist.anti_wheelie", as.antiWheelie);
    i.set("assist.auto_clutch", as.autoClutch);
    i.set("assist.auto_shift", as.autoShift);
    i.set("assist.wheelie_aid", as.wheelieAid);
    i.set("assist.auto_body", autoBody);
    i.set("assist.auto_stand", autoStand);
    i.set("audio.master", master);
    i.set("audio.engine", engine);
    i.set("audio.effects", effects);
    i.set("input.lean", leanSens);
    i.set("input.deadzone", deadzone);
    i.set("input.rumble", rumble);
    i.set("view.fov", fov);
    i.set("view.shake", shake);
    i.set("view.camera", cam);
    i.set("view.metric", metric);
    i.set("view.hud", hud);
    i.set("view.minimap", minimap);
    i.set("view.fps", fpsShow);
    i.set("telemetry.udp", udp);
    i.set("telemetry.port", udpPort);
    i.set("update.auto", autoUpdate);
    i.set("game.difficulty", difficulty);
    i.set("game.time", tod);
    i.set("game.day_speed", dayspeed);
    i.set("game.weather", weather);
    i.set("game.bike", bike);
    for (int k = 0; k < A_COUNT; k++) {
        i.set(std::string("keys.") + kActId[k], key[k]);
        i.set(std::string("keys.") + kActId[k] + "_alt", key2[k]);
    }
    for (auto& e : best)
        i.set("best." + e.first, e.second);
    for (auto& e : medal)
        i.set("medal." + e.first, e.second);
    for (auto& e : paint)
        i.set("paint." + e.first, e.second);
    for (auto& e : setups)
        e.second.save(i, "setup_" + e.first);
    if (!i.save(userDir() + "/config.ini"))
        logf("config could not be saved");
}
} // namespace tl
