// Thin OS layer: window + GL context, input, audio device, UDP. One implementation file per OS, no third-party code.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace tl {
enum Key { // Linux evdev codes = PS/2 set 1 scan codes for the main block: physical positions, layout independent
    K_ESC = 1,
    K_1 = 2,
    K_2,
    K_3,
    K_4,
    K_5,
    K_6,
    K_7,
    K_8,
    K_9,
    K_0,
    K_BACK = 14,
    K_TAB = 15,
    K_Q = 16,
    K_W,
    K_E,
    K_R,
    K_T,
    K_Y,
    K_U,
    K_I,
    K_O,
    K_P,
    K_ENTER = 28,
    K_LCTRL = 29,
    K_A = 30,
    K_S,
    K_D,
    K_F,
    K_G,
    K_H,
    K_J,
    K_K,
    K_L,
    K_LSHIFT = 42,
    K_Z = 44,
    K_X,
    K_C,
    K_V,
    K_B,
    K_N,
    K_M,
    K_COMMA,
    K_DOT,
    K_RSHIFT = 54,
    K_LALT = 56,
    K_SPACE = 57,
    K_F1 = 59,
    K_F2,
    K_F3,
    K_F4,
    K_F5,
    K_F6,
    K_F7,
    K_F8,
    K_F9,
    K_F10,
    K_F11 = 87,
    K_F12 = 88,
    K_UP = 103,
    K_PGUP = 104,
    K_LEFT = 105,
    K_RIGHT = 106,
    K_DOWN = 108,
    K_PGDN = 109,
    K_COUNT = 256
};

enum PadBtn {
    PB_A = 1,
    PB_B = 2,
    PB_X = 4,
    PB_Y = 8,
    PB_LB = 16,
    PB_RB = 32,
    PB_BACK = 64,
    PB_START = 128,
    PB_LS = 256,
    PB_RS = 512,
    PB_UP = 1024,
    PB_DOWN = 2048,
    PB_LEFT = 4096,
    PB_RIGHT = 8192
};

struct Pad {
    bool connected = false;
    float lx = 0, ly = 0, rx = 0, ry = 0, lt = 0, rt = 0;
    uint32_t buttons = 0;
};

struct Input {
    bool key[K_COUNT] = {}, hit[K_COUNT] = {};
    float mdx = 0, mdy = 0, wheel = 0, mx = 0, my = 0;
    bool mb[3] = {}, mhit[3] = {};
    Pad pad;
    uint32_t padHit = 0;
    bool focused = true, quit = false, anyPad = false;
    std::vector<std::string> dropped; // files pulled onto the window
};

struct WindowCfg {
    int w = 1280, h = 720;
    bool fullscreen = false, vsync = true, hidden = false;
    std::string title = "Torqueline";
};

using AudioCb = std::function<void(float* stereo, int frames)>;
bool platOpen(const WindowCfg& c);
void platClose();
void platPump(Input& in);
void platSwap();
void platSize(int& w, int& h);
void platVsync(bool on);
void platFullscreen(bool on);
void platGrabMouse(bool on);
void* platGL(const char* name);
void platRumble(float low, float high);
void platSleep(double sec);
void platMessage(const char* text);
void platOpenFolder(const std::string& path);
bool platAudioStart(int rate, AudioCb cb);
void platAudioStop();
bool platUdpOpen(const char* host, int port);
void platUdpSend(const void* d, int n);
} // namespace tl
