#include "platform.h"
#include <string>
#include <X11/Xatom.h>
#include <X11/XKBlib.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <alsa/asoundlib.h>
#include <arpa/inet.h>
#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#include <atomic>
#include <cmath>
#include <cstring>
#include <vector>
#include <thread>
#include "core/util.h"

namespace tl {
// GLX is loaded at run time, so the binary has no hard dependency on a specific libGL.
using FB = void*;
using GLXC = void*;
static void* gl;
static void* (*getProc)(const unsigned char*);
static FB* (*chooseFB)(Display*, int, const int*, int*);
static XVisualInfo* (*visFB)(Display*, FB);
static int (*makeCur)(Display*, XID, GLXC);
static void (*swapB)(Display*, XID);
static void (*destroyC)(Display*, GLXC);
static Display* D;
static Window W;
static GLXC C;
static Atom aDel, aState, aFull;
static Input gAcc;
static int gw, gh;
static bool gGrab, gFull;
static Cursor blank;
static int gErr;

static int xerr(Display*, XErrorEvent*) {
    gErr = 1;
    return 0;
}

bool platOpen(const WindowCfg& c) {
    XInitThreads();
    D = XOpenDisplay(nullptr);
    if (!D) {
        logf("cannot open X display (Wayland sessions need XWayland)");
        return false;
    }
    gl = dlopen("libGL.so.1", RTLD_NOW | RTLD_GLOBAL);
    if (!gl) {
        logf("libGL.so.1 not found");
        return false;
    }
    getProc = (decltype(getProc))dlsym(gl, "glXGetProcAddressARB");
    chooseFB = (decltype(chooseFB))dlsym(gl, "glXChooseFBConfig");
    visFB = (decltype(visFB))dlsym(gl, "glXGetVisualFromFBConfig");
    makeCur = (decltype(makeCur))dlsym(gl, "glXMakeCurrent");
    swapB = (decltype(swapB))dlsym(gl, "glXSwapBuffers");
    destroyC = (decltype(destroyC))dlsym(gl, "glXDestroyContext");
    if (!getProc || !chooseFB || !visFB || !makeCur || !swapB)
        return false;
    int at[] = {0x8010, 1, 0x8011, 1, 0x22, 0x8002, 8, 8, 9, 8, 10, 8, 5, 1, 0};
    int n = 0;
    FB* f = chooseFB(D, DefaultScreen(D), at, &n);
    if (!f || !n) {
        logf("no GLX framebuffer config");
        return false;
    }
    XVisualInfo* v = visFB(D, f[0]);
    if (!v)
        return false;
    XSetWindowAttributes a{};
    a.colormap = XCreateColormap(D, RootWindow(D, v->screen), v->visual, AllocNone);
    a.event_mask = KeyPressMask | KeyReleaseMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask | StructureNotifyMask |
                   FocusChangeMask;
    gw = c.w;
    gh = c.h;
    W = XCreateWindow(D, RootWindow(D, v->screen), 0, 0, c.w, c.h, 0, v->depth, InputOutput, v->visual, CWColormap | CWEventMask,
                      &a);
    XStoreName(D, W, c.title.c_str());
    aDel = XInternAtom(D, "WM_DELETE_WINDOW", 0);
    aState = XInternAtom(D, "_NET_WM_STATE", 0);
    aFull = XInternAtom(D, "_NET_WM_STATE_FULLSCREEN", 0);
    XSetWMProtocols(D, W, &aDel, 1);
    if (!c.hidden)
        XMapWindow(D, W);
    XkbSetDetectableAutoRepeat(D, 1, nullptr);
    auto mk = (GLXC (*)(Display*, FB, GLXC, int, const int*))getProc((const unsigned char*)"glXCreateContextAttribsARB");
    if (!mk)
        return false;
    auto old = XSetErrorHandler(xerr);
    int vers[][2] = {{4, 6}, {4, 3}, {4, 1}, {3, 3}};
    for (auto& q : vers) {
        int ca[] = {0x2091, q[0], 0x2092, q[1], 0x9126, 1, 0};
        gErr = 0;
        C = mk(D, f[0], nullptr, 1, ca);
        XSync(D, 0);
        if (C && !gErr)
            break;
        C = nullptr;
    }
    XSetErrorHandler(old);
    if (!C) {
        logf("driver offers no OpenGL 3.3 core profile");
        return false;
    }
    makeCur(D, W, C);
    platVsync(c.vsync);
    char z[1] = {0};
    Pixmap px = XCreateBitmapFromData(D, W, z, 1, 1);
    XColor k{};
    blank = XCreatePixmapCursor(D, px, px, &k, &k, 0, 0);
    if (c.fullscreen)
        platFullscreen(true);
    return true;
}

void platClose() {
    if (D) {
        makeCur(D, 0, nullptr);
        if (C && destroyC)
            destroyC(D, C);
        XDestroyWindow(D, W);
        XCloseDisplay(D);
        D = nullptr;
    }
}

// ---- gamepads via evdev, with force feedback
static int pfd = -1, ffId = -1;
static double nextScan;
static Pad pad;
static input_absinfo ai[ABS_CNT];
static bool hatTrig;

static bool bit(const unsigned long* b, int i) { return (b[i / (8 * sizeof(long))] >> (i % (8 * sizeof(long)))) & 1; }

static void scanPads() {
    DIR* d = opendir("/dev/input");
    if (!d)
        return;
    while (dirent* e = readdir(d)) {
        if (strncmp(e->d_name, "event", 5))
            continue;
        std::string p = std::string("/dev/input/") + e->d_name;
        int fd = open(p.c_str(), O_RDWR | O_NONBLOCK);
        if (fd < 0)
            fd = open(p.c_str(), O_RDONLY | O_NONBLOCK);
        if (fd < 0)
            continue;
        unsigned long kb[KEY_CNT / (8 * sizeof(long)) + 1] = {};
        ioctl(fd, EVIOCGBIT(EV_KEY, sizeof kb), kb);
        if (!bit(kb, BTN_SOUTH) || !bit(kb, BTN_START)) {
            close(fd);
            continue;
        }
        for (int a : {ABS_X, ABS_Y, ABS_Z, ABS_RX, ABS_RY, ABS_RZ, ABS_HAT0X, ABS_HAT0Y})
            if (ioctl(fd, EVIOCGABS(a), &ai[a]) < 0)
                ai[a] = {};
        hatTrig = !(ai[ABS_Z].maximum > 0);
        pfd = fd;
        ffId = -1;
        pad = Pad{};
        pad.connected = true;
        char n[128] = "?";
        ioctl(fd, EVIOCGNAME(sizeof n), n);
        logf("gamepad: %s", n);
        break;
    }
    closedir(d);
}

static float ax(int a, float dz) {
    float lo = ai[a].minimum, hi = ai[a].maximum, v = hi > lo ? (ai[a].value - lo) / (hi - lo) * 2 - 1 : 0, m = std::fabs(v);
    return m < dz ? 0 : (v < 0 ? -1 : 1) * std::fmin(1.f, (m - dz) / (1 - dz));
}

static void pollPad() {
    if (pfd < 0) {
        if (nowSec() < nextScan)
            return;
        nextScan = nowSec() + 2;
        scanPads();
        if (pfd < 0)
            return;
    }
    input_event e;
    ssize_t r;
    while ((r = read(pfd, &e, sizeof e)) == (ssize_t)sizeof e) {
        if (e.type == EV_ABS && e.code < ABS_CNT)
            ai[e.code].value = e.value;
        else if (e.type == EV_KEY) {
            struct M {
                int k;
                uint32_t b;
            };

            static const M m[] = {{BTN_SOUTH, PB_A},        {BTN_EAST, PB_B},          {BTN_NORTH, PB_X},
                                  {BTN_WEST, PB_Y},         {BTN_TL, PB_LB},           {BTN_TR, PB_RB},
                                  {BTN_SELECT, PB_BACK},    {BTN_START, PB_START},     {BTN_THUMBL, PB_LS},
                                  {BTN_THUMBR, PB_RS},      {BTN_DPAD_UP, PB_UP},      {BTN_DPAD_DOWN, PB_DOWN},
                                  {BTN_DPAD_LEFT, PB_LEFT}, {BTN_DPAD_RIGHT, PB_RIGHT}};
            for (auto& q : m)
                if (e.code == q.k)
                    pad.buttons = e.value ? pad.buttons | q.b : pad.buttons & ~q.b;
            if (hatTrig && e.code == BTN_TL2)
                pad.lt = e.value;
            if (hatTrig && e.code == BTN_TR2)
                pad.rt = e.value;
        }
    }
    if (r < 0 && errno == ENODEV) {
        close(pfd);
        pfd = -1;
        pad = Pad{};
        return;
    }
    pad.lx = ax(ABS_X, .12f);
    pad.ly = -ax(ABS_Y, .14f);
    pad.rx = ax(ABS_RX, .15f);
    pad.ry = -ax(ABS_RY, .15f);
    if (!hatTrig) {
        auto t = [](int a) {
            return ai[a].maximum > ai[a].minimum ? float(ai[a].value - ai[a].minimum) / (ai[a].maximum - ai[a].minimum) : 0.f;
        };
        pad.lt = t(ABS_Z);
        pad.rt = t(ABS_RZ);
    }
    if (ai[ABS_HAT0X].maximum > 0) {
        pad.buttons &= ~(PB_LEFT | PB_RIGHT | PB_UP | PB_DOWN);
        if (ai[ABS_HAT0X].value < 0)
            pad.buttons |= PB_LEFT;
        if (ai[ABS_HAT0X].value > 0)
            pad.buttons |= PB_RIGHT;
        if (ai[ABS_HAT0Y].value < 0)
            pad.buttons |= PB_UP;
        if (ai[ABS_HAT0Y].value > 0)
            pad.buttons |= PB_DOWN;
    }
}

void platRumble(float a, float b) {
    static int la = -1, lb = -1;
    if (pfd < 0)
        return;
    int A = (int)(std::fmin(1.f, std::fmax(0.f, a)) * 31), B = (int)(std::fmin(1.f, std::fmax(0.f, b)) * 31);
    if (A == la && B == lb && ffId >= 0)
        return;
    la = A;
    lb = B;
    ff_effect f{};
    f.type = FF_RUMBLE;
    f.id = (short)ffId;
    f.u.rumble.strong_magnitude = (unsigned short)(A * 2114);
    f.u.rumble.weak_magnitude = (unsigned short)(B * 2114);
    f.replay.length = 1000;
    if (ioctl(pfd, EVIOCSFF, &f) < 0)
        return;
    ffId = f.id;
    input_event p{};
    p.type = EV_FF;
    p.code = (unsigned short)ffId;
    p.value = 1;
    if (write(pfd, &p, sizeof p) < 0)
        ffId = -1;
}

void platPump(Input& in) {
    while (XPending(D)) {
        XEvent e;
        XNextEvent(D, &e);
        switch (e.type) {
        case ClientMessage:
            if ((Atom)e.xclient.data.l[0] == aDel)
                gAcc.quit = true;
            break;
        case ConfigureNotify:
            gw = e.xconfigure.width;
            gh = e.xconfigure.height;
            break;
        case FocusIn:
            gAcc.focused = true;
            break;
        case FocusOut:
            gAcc.focused = false;
            for (bool& k : gAcc.key)
                k = false;
            break;
        case KeyPress:
        case KeyRelease: {
            int k = (int)e.xkey.keycode - 8;
            if (k > 0 && k < K_COUNT) {
                bool dn = e.type == KeyPress;
                if (dn && !gAcc.key[k])
                    gAcc.hit[k] = true;
                gAcc.key[k] = dn;
            }
            break;
        }
        case ButtonPress:
        case ButtonRelease: {
            bool dn = e.type == ButtonPress;
            int b = e.xbutton.button;
            if (b == 4 && dn)
                gAcc.wheel += 1;
            else if (b == 5 && dn)
                gAcc.wheel -= 1;
            else {
                int i = b == 1 ? 0 : b == 3 ? 1 : b == 2 ? 2 : -1;
                if (i >= 0) {
                    gAcc.mb[i] = dn;
                    if (dn)
                        gAcc.mhit[i] = true;
                }
            }
            break;
        }
        case MotionNotify:
            if (gGrab) {
                int dx = e.xmotion.x - gw / 2, dy = e.xmotion.y - gh / 2;
                if (dx || dy) {
                    gAcc.mdx += dx;
                    gAcc.mdy += dy;
                }
            }
            gAcc.mx = e.xmotion.x;
            gAcc.my = e.xmotion.y;
            break;
        }
    }
    if (gGrab && gAcc.focused && (gAcc.mx != gw / 2 || gAcc.my != gh / 2))
        XWarpPointer(D, 0, W, 0, 0, 0, 0, gw / 2, gh / 2);
    uint32_t pb = in.pad.buttons;
    in = gAcc;
    pollPad();
    in.pad = pad;
    in.padHit = in.pad.buttons & ~pb;
    for (bool& h : gAcc.hit)
        h = false;
    for (bool& h : gAcc.mhit)
        h = false;
    gAcc.mdx = gAcc.mdy = gAcc.wheel = 0;
}

void platSwap() { swapB(D, W); }

void platSize(int& w, int& h) {
    w = gw;
    h = gh;
}

void platVsync(bool on) {
    if (auto f = (void (*)(Display*, XID, int))getProc((const unsigned char*)"glXSwapIntervalEXT"))
        f(D, W, on);
    else if (auto m = (int (*)(unsigned))getProc((const unsigned char*)"glXSwapIntervalMESA"))
        m(on);
}

void platFullscreen(bool on) {
    if (on == gFull)
        return;
    gFull = on;
    XEvent e{};
    e.type = ClientMessage;
    e.xclient.window = W;
    e.xclient.message_type = aState;
    e.xclient.format = 32;
    e.xclient.data.l[0] = on;
    e.xclient.data.l[1] = (long)aFull;
    e.xclient.data.l[3] = 1;
    XSendEvent(D, DefaultRootWindow(D), 0, SubstructureNotifyMask | SubstructureRedirectMask, &e);
    XFlush(D);
}

void platGrabMouse(bool on) {
    if (on == gGrab)
        return;
    gGrab = on;
    if (on) {
        XDefineCursor(D, W, blank);
        XWarpPointer(D, 0, W, 0, 0, 0, 0, gw / 2, gh / 2);
    } else
        XUndefineCursor(D, W);
}

void* platGL(const char* n) { return getProc((const unsigned char*)n); }

void platSleep(double s) {
    if (s > .0002)
        usleep((useconds_t)((s - .0001) * 1e6));
}

void platMessage(const char* t) { fprintf(stderr, "%s\n", t); }

void platOpenFolder(const std::string& p) {
    pid_t c = fork();
    if (c == 0) {
        if (fork() == 0)
            execlp("xdg-open", "xdg-open", p.c_str(), (char*)nullptr);
        _exit(0);
    }
    if (c > 0)
        waitpid(c, nullptr, 0);
}

static std::thread aTh;
static std::atomic<bool> aRun{false};

static void alsaQuiet(const char*, int, const char*, int, const char*, ...) {}

bool platAudioStart(int rate, AudioCb cb) {
    if (aRun)
        return true;
    aRun = true;
    aTh = std::thread([rate, cb] {
        snd_lib_error_set_handler(alsaQuiet);
        bool said = false;
        std::vector<float> b(256 * 2);
        while (aRun) {
            snd_pcm_t* p = nullptr;
            if (snd_pcm_open(&p, "default", SND_PCM_STREAM_PLAYBACK, 0) < 0 ||
                snd_pcm_set_params(p, SND_PCM_FORMAT_FLOAT, SND_PCM_ACCESS_RW_INTERLEAVED, 2, (unsigned)rate, 1, 30000) < 0) {
                if (p)
                    snd_pcm_close(p);
                if (!said)
                    logf("audio: no output device, retrying in background");
                said = true;
                for (int i = 0; i < 20 && aRun; i++)
                    usleep(100000);
                continue;
            }
            while (aRun) {
                cb(b.data(), 256);
                snd_pcm_sframes_t n = snd_pcm_writei(p, b.data(), 256);
                if (n < 0)
                    n = snd_pcm_recover(p, (int)n, 1);
                if (n < 0)
                    break;
            }
            snd_pcm_close(p);
        }
    });
    return true;
}

void platAudioStop() {
    aRun = false;
    if (aTh.joinable())
        aTh.join();
}

static int us = -1;
static sockaddr_in ua;

bool platUdpOpen(const char* h, int p) {
    us = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, 0);
    ua = {};
    ua.sin_family = AF_INET;
    ua.sin_port = htons((uint16_t)p);
    return us >= 0 && inet_pton(AF_INET, h, &ua.sin_addr) == 1;
}

void platUdpSend(const void* d, int n) {
    if (us >= 0 && sendto(us, d, n, 0, (sockaddr*)&ua, sizeof ua) < 0) {
    }
}
} // namespace tl
