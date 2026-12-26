#define _WINSOCK_DEPRECATED_NO_WARNINGS
#include "platform.h"
#include <string>
#include <winsock2.h>
#include <windows.h>
#include <windowsx.h>
#include <mmsystem.h>
#include <shellapi.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <xinput.h>
#include <atomic>
#include <thread>
#include <cmath>
#include "core/util.h"
#pragma comment(lib, "ws2_32.lib")
extern "C" {
__declspec(dllexport) DWORD NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}

namespace tl {
static HWND W;
static HDC DC;
static HGLRC RC;
static Input* cur;
static bool gGrab, gFull;
static WINDOWPLACEMENT gPlace{sizeof(WINDOWPLACEMENT)};
static Input gAcc;
static int(WINAPI* swapInt)(int);
static HMODULE gGL;

static int keyOf(LPARAM l) {
    int sc = (l >> 16) & 0xff;
    if ((l >> 24) & 1)
        switch (sc) {
        case 0x48:
            return K_UP;
        case 0x50:
            return K_DOWN;
        case 0x4b:
            return K_LEFT;
        case 0x4d:
            return K_RIGHT;
        case 0x49:
            return K_PGUP;
        case 0x51:
            return K_PGDN;
        case 0x1c:
            return K_ENTER;
        default:
            return 0;
        }
    return sc;
}

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CLOSE:
        gAcc.quit = true;
        return 0;
    case WM_SETFOCUS:
        gAcc.focused = true;
        break;
    case WM_KILLFOCUS:
        gAcc.focused = false;
        for (bool& k : gAcc.key)
            k = false;
        for (bool& b : gAcc.mb)
            b = false;
        ClipCursor(nullptr);
        break;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN: {
        int k = keyOf(l);
        if (!(l & (1 << 30))) {
            gAcc.hit[k] = true;
            gAcc.key[k] = true;
        }
        if (m == WM_SYSKEYDOWN && w == VK_F4)
            gAcc.quit = true;
        return 0;
    }
    case WM_DROPFILES: {
        HDROP d = (HDROP)w;
        UINT n = DragQueryFileW(d, 0xffffffff, nullptr, 0);
        for (UINT i = 0; i < n; i++) {
            std::wstring f(DragQueryFileW(d, i, nullptr, 0) + 1, 0);
            DragQueryFileW(d, i, &f[0], (UINT)f.size());
            int k = WideCharToMultiByte(CP_UTF8, 0, f.c_str(), -1, nullptr, 0, nullptr, nullptr);
            std::string u((size_t)std::max(1, k), 0);
            WideCharToMultiByte(CP_UTF8, 0, f.c_str(), -1, &u[0], k, nullptr, nullptr);
            u.pop_back();
            gAcc.dropped.push_back(u);
        }
        DragFinish(d);
        return 0;
    }
    case WM_KEYUP:
    case WM_SYSKEYUP:
        gAcc.key[keyOf(l)] = false;
        return 0;
    case WM_CHAR:
    case WM_SYSCHAR:
        return 0;
    case WM_LBUTTONDOWN:
        gAcc.mb[0] = gAcc.mhit[0] = true;
        SetCapture(h);
        return 0;
    case WM_LBUTTONUP:
        gAcc.mb[0] = false;
        ReleaseCapture();
        return 0;
    case WM_RBUTTONDOWN:
        gAcc.mb[1] = gAcc.mhit[1] = true;
        return 0;
    case WM_RBUTTONUP:
        gAcc.mb[1] = false;
        return 0;
    case WM_MOUSEWHEEL:
        gAcc.wheel += GET_WHEEL_DELTA_WPARAM(w) / 120.f;
        return 0;
    case WM_MOUSEMOVE:
        gAcc.mx = (float)GET_X_LPARAM(l);
        gAcc.my = (float)GET_Y_LPARAM(l);
        return 0;
    case WM_INPUT: {
        RAWINPUT r;
        UINT n = sizeof r;
        if (GetRawInputData((HRAWINPUT)l, RID_INPUT, &r, &n, sizeof(RAWINPUTHEADER)) != (UINT)-1 &&
            r.header.dwType == RIM_TYPEMOUSE && !(r.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) {
            gAcc.mdx += r.data.mouse.lLastX;
            gAcc.mdy += r.data.mouse.lLastY;
        }
        break;
    }
    case WM_ERASEBKGND:
        return 1;
    }
    return DefWindowProcW(h, m, w, l);
}

static std::wstring wide(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
    w.resize(n - 1);
    return w;
}

bool platOpen(const WindowCfg& c) {
    if (HMODULE u = GetModuleHandleW(L"user32.dll")) {
        auto f = (BOOL(WINAPI*)(HANDLE))GetProcAddress(u, "SetProcessDpiAwarenessContext");
        if (!f || !f((HANDLE)-4))
            SetProcessDPIAware();
    }
    HINSTANCE I = GetModuleHandleW(nullptr);
    WNDCLASSW wc{};
    wc.style = CS_OWNDC;
    wc.lpfnWndProc = proc;
    wc.hInstance = I;
    wc.lpszClassName = L"Torqueline";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(I, MAKEINTRESOURCEW(1));
    RegisterClassW(&wc);
    PIXELFORMATDESCRIPTOR pf{sizeof pf, 1, PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER, PFD_TYPE_RGBA, 32};
    pf.cDepthBits = 0;
    pf.iLayerType = PFD_MAIN_PLANE;
    auto make = [&] {
        RECT r{0, 0, c.w, c.h};
        AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, 0);
        W = CreateWindowW(L"Torqueline", wide(c.title).c_str(), WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                          r.right - r.left, r.bottom - r.top, nullptr, nullptr, I, nullptr);
        DC = GetDC(W);
        DragAcceptFiles(W, TRUE);
        SetPixelFormat(DC, ChoosePixelFormat(DC, &pf), &pf);
    };
    make();
    if (!W)
        return false;
    HGLRC t = wglCreateContext(DC);
    if (!t || !wglMakeCurrent(DC, t)) {
        logf("no OpenGL context (error %lu)", GetLastError());
        return false;
    }
    auto mk = (HGLRC(WINAPI*)(HDC, HGLRC, const int*))wglGetProcAddress("wglCreateContextAttribsARB");
    int vers[][2] = {{4, 6}, {4, 3}, {4, 1}, {3, 3}};
    if (mk)
        for (auto& v : vers) {
            int a[] = {0x2091, v[0], 0x2092, v[1], 0x9126, 1, 0x2094, 0, 0};
            if ((RC = mk(DC, nullptr, a)))
                break;
        }
    if (!RC) {
        logf("driver offers no OpenGL 3.3 core profile");
        return false;
    }
    wglMakeCurrent(DC, RC);
    wglDeleteContext(t);
    gGL = LoadLibraryW(L"opengl32.dll");
    swapInt = (int(WINAPI*)(int))wglGetProcAddress("wglSwapIntervalEXT");
    platVsync(c.vsync);
    RAWINPUTDEVICE rd{1, 2, 0, W};
    RegisterRawInputDevices(&rd, 1, sizeof rd);
    timeBeginPeriod(1);
    if (!c.hidden) {
        ShowWindow(W, SW_SHOW);
        SetForegroundWindow(W);
    }
    if (c.fullscreen)
        platFullscreen(true);
    return true;
}

void platClose() {
    if (RC) {
        wglMakeCurrent(nullptr, nullptr);
        wglDeleteContext(RC);
        RC = nullptr;
    }
    if (W) {
        DestroyWindow(W);
        W = nullptr;
    }
    timeEndPeriod(1);
}

using XGet = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
using XSet = DWORD(WINAPI*)(DWORD, XINPUT_VIBRATION*);
static XGet xget;
static XSet xset;
static int padId = -1;
static double nextScan = 0;

static float dead(SHORT v, float d) {
    float f = v / 32767.f, a = std::fabs(f);
    return a < d ? 0 : (f < 0 ? -1 : 1) * std::fmin(1.f, (a - d) / (1 - d));
}

static void pollPad(Pad& p) {
    static bool init = false;
    if (!init) {
        init = true;
        for (auto n : {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"})
            if (HMODULE h = LoadLibraryW(n)) {
                xget = (XGet)GetProcAddress(h, "XInputGetState");
                xset = (XSet)GetProcAddress(h, "XInputSetState");
                break;
            }
    }
    p = Pad{};
    if (!xget)
        return;
    XINPUT_STATE s{};
    if (padId < 0) {
        if (nowSec() < nextScan)
            return;
        nextScan = nowSec() + 2;
        for (int i = 0; i < 4; i++)
            if (xget(i, &s) == 0) {
                padId = i;
                break;
            }
        if (padId < 0)
            return;
    }
    if (xget(padId, &s) != 0) {
        padId = -1;
        return;
    } // scanning empty slots every frame causes spikes
    auto& g = s.Gamepad;
    p.connected = true;
    p.lx = dead(g.sThumbLX, .12f);
    p.ly = dead(g.sThumbLY, .14f);
    p.rx = dead(g.sThumbRX, .15f);
    p.ry = dead(g.sThumbRY, .15f);
    p.lt = g.bLeftTrigger / 255.f;
    p.rt = g.bRightTrigger / 255.f;

    struct M {
        WORD x;
        uint32_t b;
    };

    static const M m[] = {{0x1000, PB_A}, {0x2000, PB_B},  {0x4000, PB_X},   {0x8000, PB_Y}, {0x100, PB_LB},
                          {0x200, PB_RB}, {0x20, PB_BACK}, {0x10, PB_START}, {0x40, PB_LS},  {0x80, PB_RS},
                          {1, PB_UP},     {2, PB_DOWN},    {4, PB_LEFT},     {8, PB_RIGHT}};
    for (auto& e : m)
        if (g.wButtons & e.x)
            p.buttons |= e.b;
}

void platRumble(float a, float b) {
    static WORD la = 1, lb = 1;
    if (!xset || padId < 0)
        return;
    auto q = [](float v) {
        return (WORD)(std::fmin(1.f, std::fmax(0.f, v)) * 65535) & 0xF800;
    };
    XINPUT_VIBRATION v{(WORD)q(a), (WORD)q(b)};
    if (v.wLeftMotorSpeed == la && v.wRightMotorSpeed == lb)
        return;
    la = v.wLeftMotorSpeed;
    lb = v.wRightMotorSpeed;
    xset(padId, &v);
}

void platPump(Input& in) {
    MSG m;
    while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    uint32_t pb = in.pad.buttons;
    bool ap = in.anyPad;
    in = gAcc;
    pollPad(in.pad);
    in.padHit = in.pad.buttons & ~pb;
    in.anyPad = ap;
    for (bool& h : gAcc.hit)
        h = false;
    for (bool& h : gAcc.mhit)
        h = false;
    gAcc.mdx = gAcc.mdy = gAcc.wheel = 0;
    gAcc.dropped.clear();
    if (gGrab && in.focused) {
        RECT r;
        GetClientRect(W, &r);
        MapWindowPoints(W, nullptr, (POINT*)&r, 2);
        ClipCursor(&r);
    }
}

void platSwap() { SwapBuffers(DC); }

void platSize(int& w, int& h) {
    RECT r;
    GetClientRect(W, &r);
    w = r.right;
    h = r.bottom;
}

void platVsync(bool on) {
    if (swapInt)
        swapInt(on ? 1 : 0);
}

void platFullscreen(bool on) {
    if (on == gFull)
        return;
    gFull = on;
    if (on) {
        MONITORINFO mi{sizeof mi};
        GetWindowPlacement(W, &gPlace);
        GetMonitorInfoW(MonitorFromWindow(W, MONITOR_DEFAULTTOPRIMARY), &mi);
        SetWindowLongW(W, GWL_STYLE, GetWindowLongW(W, GWL_STYLE) & ~WS_OVERLAPPEDWINDOW);
        SetWindowPos(W, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                     mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED);
    } else {
        SetWindowLongW(W, GWL_STYLE, GetWindowLongW(W, GWL_STYLE) | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(W, &gPlace);
        SetWindowPos(W, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }
}

void platGrabMouse(bool on) {
    if (on == gGrab)
        return;
    gGrab = on;
    ShowCursor(!on);
    if (!on)
        ClipCursor(nullptr);
}

void* platGL(const char* n) {
    void* p = (void*)wglGetProcAddress(n);
    if (p == nullptr || p == (void*)1 || p == (void*)2 || p == (void*)3 || p == (void*)-1)
        p = (void*)GetProcAddress(gGL, n);
    return p;
}

void platSleep(double s) {
    if (s > .002)
        Sleep((DWORD)((s - .001) * 1000));
}

void platOpenFolder(const std::string& p) {
    std::wstring w = wide(p);
    for (wchar_t& c : w)
        if (c == L'/')
            c = L'\\';
    ShellExecuteW(W, L"explore", w.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void platMessage(const char* t) { MessageBoxW(nullptr, wide(t).c_str(), L"Torqueline", MB_OK | MB_ICONERROR); }

// ---- WASAPI, shared mode, event driven. Re-opens itself when the default device changes or disappears.
static std::thread aTh;
static std::atomic<bool> aRun{false};

static bool audioSession(int rate, const AudioCb& cb) {
    IMMDeviceEnumerator* e = nullptr;
    IMMDevice* d = nullptr;
    IAudioClient* c = nullptr;
    IAudioRenderClient* r = nullptr;
    HANDLE ev = nullptr;
    bool ok = false;
    static const GUID ieeeFloat = {3, 0, 0x10, {0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71}};
    WAVEFORMATEXTENSIBLE f{};
    f.Format = {WAVE_FORMAT_EXTENSIBLE, 2, (DWORD)rate, (DWORD)rate * 8, 8, 32, 22};
    f.Samples.wValidBitsPerSample = 32;
    f.dwChannelMask = 3;
    f.SubFormat = ieeeFloat;
    UINT32 n = 0;
    if (SUCCEEDED(
            CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&e)) &&
        SUCCEEDED(e->GetDefaultAudioEndpoint(eRender, eConsole, &d)) &&
        SUCCEEDED(d->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)&c)) &&
        SUCCEEDED(c->Initialize(AUDCLNT_SHAREMODE_SHARED, 0x00040000 | 0x80000000 | 0x08000000, 300000, 0, &f.Format, nullptr)) &&
        SUCCEEDED(c->GetBufferSize(&n)) && SUCCEEDED(c->GetService(__uuidof(IAudioRenderClient), (void**)&r))) {
        ev = CreateEventW(nullptr, 0, 0, nullptr);
        c->SetEventHandle(ev);
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
        ok = SUCCEEDED(c->Start());
        double chk = nowSec();
        while (aRun && ok) {
            if (WaitForSingleObject(ev, 200) != WAIT_OBJECT_0 && nowSec() - chk > 2)
                break;
            UINT32 pad = 0;
            if (FAILED(c->GetCurrentPadding(&pad)))
                break;
            UINT32 want = n - pad;
            BYTE* b;
            if (want && SUCCEEDED(r->GetBuffer(want, &b))) {
                cb((float*)b, (int)want);
                r->ReleaseBuffer(want, 0);
            }
            if (nowSec() - chk > 1.5) {
                chk = nowSec();
                IMMDevice* nd = nullptr;
                LPWSTR a = nullptr, z = nullptr;
                bool same = true;
                if (SUCCEEDED(e->GetDefaultAudioEndpoint(eRender, eConsole, &nd))) {
                    d->GetId(&a);
                    nd->GetId(&z);
                    same = a && z && !wcscmp(a, z);
                    CoTaskMemFree(a);
                    CoTaskMemFree(z);
                    nd->Release();
                }
                if (!same)
                    break;
            }
        }
        c->Stop();
    }
    if (r)
        r->Release();
    if (c)
        c->Release();
    if (d)
        d->Release();
    if (e)
        e->Release();
    if (ev)
        CloseHandle(ev);
    return ok;
}

bool platAudioStart(int rate, AudioCb cb) {
    if (aRun)
        return true;
    aRun = true;
    aTh = std::thread([rate, cb] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        bool said = false;
        while (aRun) {
            if (!audioSession(rate, cb)) {
                if (!said) {
                    logf("audio: no output device, retrying in background");
                    said = true;
                }
                for (int i = 0; i < 20 && aRun; i++)
                    Sleep(100);
            }
        }
        CoUninitialize();
    });
    return true;
}

void platAudioStop() {
    aRun = false;
    if (aTh.joinable())
        aTh.join();
}

static SOCKET us = INVALID_SOCKET;
static sockaddr_in ua;

bool platUdpOpen(const char* h, int p) {
    WSADATA w;
    if (WSAStartup(0x202, &w))
        return false;
    us = socket(AF_INET, SOCK_DGRAM, 0);
    ua = {};
    ua.sin_family = AF_INET;
    ua.sin_port = htons((u_short)p);
    ua.sin_addr.s_addr = inet_addr(h);
    u_long nb = 1;
    ioctlsocket(us, FIONBIO, &nb);
    return us != INVALID_SOCKET;
}

void platUdpSend(const void* d, int n) {
    if (us != INVALID_SOCKET)
        sendto(us, (const char*)d, n, 0, (sockaddr*)&ua, sizeof ua);
}
} // namespace tl
