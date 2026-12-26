// Small window that keeps the game up to date and then starts it. Whatever goes wrong with an update, the installed game starts.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "core/util.h"
#include "update.h"
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <winhttp.h>
#define PLAT "-windows-x64.zip"
#define EXE ".exe"
#else
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#define PLAT "-linux-x64.tar.gz"
#define EXE ""
#endif
using namespace tl;
using Args = std::vector<std::string>;

static const char* URL = "https://github.com/cheatkurtl/torqueline/releases";

struct Shared {
    std::mutex m;
    std::string text = "Starte ...";
    float frac = -1;           // <0 = unknown
    std::atomic<int> phase{1}; // 0 can be skipped, 1 files are being moved, 2 skipped by the user
    std::atomic<bool> done{false}, stop{false};

    void say(const std::string& t, float f = -1) {
        std::lock_guard<std::mutex> l(m);
        text = t;
        frac = f;
    }

    void progress(double got, double total) {
        std::lock_guard<std::mutex> l(m);
        frac = total > 0 ? (float)std::min(got / total, 1.) : -1;
    }
};

static Shared S;

static std::string baseUrl() { // tests use a server on this machine; nothing else can be configured
    const char* e = getenv("TORQUELINE_UPDATE_URL");
    return e && !strncmp(e, "http://127.0.0.1:", 17) ? e : URL;
}

// ------------------------------------------------------------------------------------------------ system
#ifdef _WIN32
static std::wstring W(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}

static std::string N(const wchar_t* w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n - 1 : 0, 0);
    if (n > 1)
        WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
    return s;
}

static bool httpGet(const std::string& url, std::string& out, size_t maxSize, bool show) {
    std::wstring u = W(url);
    wchar_t host[256], path[2048];
    URL_COMPONENTS c{};
    c.dwStructSize = sizeof c;
    c.lpszHostName = host;
    c.dwHostNameLength = 256;
    c.lpszUrlPath = path;
    c.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(u.c_str(), 0, 0, &c))
        return false;
    HINTERNET s = WinHttpOpen(L"Torqueline-Launcher", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0);
    if (!s)
        s = WinHttpOpen(L"Torqueline-Launcher", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
    HINTERNET h = nullptr, r = nullptr;
    bool ok = false;
    out.clear();
    if (s) {
        WinHttpSetTimeouts(s, 4000, 4000, 5000, show ? 20000 : 6000);
        h = WinHttpConnect(s, host, c.nPort, 0);
    }
    if (h)
        r = WinHttpOpenRequest(h, L"GET", path, nullptr, nullptr, nullptr,
                               c.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
    if (r && WinHttpSendRequest(r, nullptr, 0, nullptr, 0, 0, 0) && WinHttpReceiveResponse(r, nullptr)) {
        DWORD code = 0, n = sizeof code, len = 0, ln = sizeof len;
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &n, nullptr);
        WinHttpQueryHeaders(r, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &len, &ln, nullptr);
        ok = code == 200;
        char buf[32768];
        while (ok) {
            DWORD got = 0;
            if (S.stop || !WinHttpReadData(r, buf, sizeof buf, &got) || out.size() + got > maxSize)
                ok = false;
            if (!ok || !got)
                break;
            out.append(buf, got);
            if (show)
                S.progress((double)out.size(), len);
        }
        ok = ok && (!len || out.size() == len);
        logf("GET %s: %lu, %u bytes%s", url.c_str(), code, (unsigned)out.size(), ok ? "" : " (failed)");
    } else
        logf("GET %s: error %lu", url.c_str(), GetLastError());
    for (HINTERNET x : {r, h, s})
        if (x)
            WinHttpCloseHandle(x);
    return ok;
}

static std::wstring quote(const std::string& s) {
    std::wstring o = L"\"";
    int bs = 0;
    for (wchar_t c : W(s)) {
        if (c == L'\\') {
            bs++;
            continue;
        }
        o.append(c == L'"' ? bs * 2 + 1 : bs, L'\\');
        bs = 0;
        o += c;
    }
    o.append(bs * 2, L'\\');
    return o + L"\"";
}

static std::string versionOf(const std::string& exe) {
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE rd, wr;
    if (!CreatePipe(&rd, &wr, &sa, 0))
        return "";
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = si.hStdError = wr;
    PROCESS_INFORMATION pi{};
    std::wstring cmd = quote(exe) + L" --version";
    UINT old = SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX); // a missing DLL must not open a dialog
    BOOL ok = CreateProcessW(W(exe).c_str(), &cmd[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    SetErrorMode(old);
    CloseHandle(wr);
    std::string out;
    if (ok) {
        DWORD code = 1;
        if (WaitForSingleObject(pi.hProcess, 30000) != WAIT_OBJECT_0)
            TerminateProcess(pi.hProcess, 1);
        else
            GetExitCodeProcess(pi.hProcess, &code);
        char b[256];
        DWORD n = 0;
        if (code == 0 && ReadFile(rd, b, sizeof b, &n, nullptr))
            out.assign(b, n);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    CloseHandle(rd);
    out = out.substr(0, out.find_first_of("\r\n"));
    return out.substr(out.rfind(' ') + 1);
}

static HANDLE gLock = INVALID_HANDLE_VALUE;

static bool lockDir(const std::string& p) {
    gLock = CreateFileW(W(p).c_str(), GENERIC_WRITE | DELETE, 0, nullptr, OPEN_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    return gLock != INVALID_HANDLE_VALUE || GetLastError() != ERROR_SHARING_VIOLATION; // read-only folder: nothing to protect
}

static int startGame(const std::string& exe, const Args& args) {
    std::wstring cmd = quote(exe);
    for (auto& a : args)
        cmd += L" " + quote(a);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(W(exe).c_str(), &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        logf("cannot start %s: %lu", exe.c_str(), GetLastError());
        MessageBoxW(nullptr, L"Das Spiel lässt sich nicht starten. Bitte das Paket neu herunterladen und entpacken.",
                    L"Torqueline", MB_ICONERROR);
        return 1;
    }
    AllowSetForegroundWindow(pi.dwProcessId);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 0;
}
#else
// argv goes straight to the program, no shell involved. out == nullptr: discard.
static int runProgram(const Args& a, std::string* out, const std::function<bool()>& tick, int timeoutMs) {
    int fd[2];
    if (pipe2(fd, O_CLOEXEC))
        return -1;
    std::vector<char*> v;
    for (auto& s : a)
        v.push_back((char*)s.c_str());
    v.push_back(nullptr);
    pid_t p = fork();
    if (p < 0) {
        close(fd[0]);
        close(fd[1]);
        return -1;
    }
    if (!p) {
        int n = open("/dev/null", O_RDWR);
        dup2(n, 0);
        dup2(fd[1], 1);
        dup2(n, 2);
        execvp(v[0], v.data());
        _exit(127);
    }
    close(fd[1]);
    int st = 0, waited = 0;
    bool killed = false;
    while (waitpid(p, &st, WNOHANG) == 0) {
        usleep(20000);
        waited += 20;
        if (!killed && (waited > timeoutMs || (tick && !tick()))) {
            kill(p, SIGKILL);
            killed = true;
        }
    }
    if (out) {
        char b[512];
        ssize_t n = read(fd[0], b, sizeof b);
        out->assign(b, n > 0 ? n : 0);
    }
    close(fd[0]);
    return !killed && WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

static bool httpGet(const std::string& url, std::string& out, size_t maxSize, bool show) {
    const char* tmp = getenv("TMPDIR");
    std::string t = std::string(tmp && *tmp ? tmp : "/tmp") + "/torqueline-XXXXXX";
    int fd = mkstemp(&t[0]); // private file, name not guessable
    if (fd < 0)
        return false;
    close(fd);
    const bool local = !url.compare(0, 7, "http://");
    std::string proto = local ? "=http" : "=https";
    auto tick = [&] {
        struct stat st;
        if (stat(t.c_str(), &st))
            return !S.stop;
        if (show && st.st_size > 0)
            S.say("Lade Update ... " + std::to_string(st.st_size / 1024) + " KB");
        return !S.stop && (size_t)st.st_size <= maxSize;
    };
    int limit = show ? 1800 : 10;
    int rc = runProgram({"curl",
                         "-q",
                         "-fsSL",
                         "--proto",
                         proto,
                         "--proto-redir",
                         proto,
                         "--max-redirs",
                         "5",
                         "--connect-timeout",
                         "5",
                         "--speed-limit",
                         "500",
                         "--speed-time",
                         "20",
                         "-m",
                         std::to_string(limit),
                         "-A",
                         "Torqueline-Launcher",
                         "-o",
                         t,
                         "--",
                         url},
                        nullptr, tick, limit * 1000 + 2000);
    if (rc == 127) { // no curl on this system
        Args a{"wget", "-q", "-T", show ? "20" : "6", "-t", "1", "-U", "Torqueline-Launcher", "-O", t};
        if (!local)
            a.push_back("--https-only");
        a.push_back(url);
        rc = runProgram(a, nullptr, tick, limit * 1000 + 2000);
    }
    bool ok = rc == 0 && readFile(t, out) && out.size() <= maxSize;
    unlink(t.c_str());
    logf("GET %s: exit %d, %zu bytes", url.c_str(), rc, out.size());
    return ok;
}

static std::string versionOf(const std::string& exe) {
    std::string out;
    if (runProgram({exe, "--version"}, &out, nullptr, 30000) != 0)
        return "";
    out = out.substr(0, out.find('\n'));
    return out.substr(out.rfind(' ') + 1);
}

static bool lockDir(const std::string& p) {
    int f = open(p.c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0644);
    return f < 0 || !flock(f, LOCK_EX | LOCK_NB) || (close(f), false); // held until this process turns into the game
}

static int startGame(const std::string& exe, const Args& args) {
    std::vector<char*> v{(char*)exe.c_str()};
    for (auto& a : args)
        v.push_back((char*)a.c_str());
    v.push_back(nullptr);
    execv(exe.c_str(), v.data());
    logf("cannot start %s: %s", exe.c_str(), strerror(errno));
    fprintf(stderr, "Das Spiel lässt sich nicht starten. Bitte das Paket neu herunterladen und entpacken.\n");
    return 1;
}
#endif

// ------------------------------------------------------------------------------------------------ worker
static UpdateResult gResult = UpdateResult::UpToDate;

static void work(std::string dir, bool update) {
    auto nap = [](int ms) {
        for (int i = 0; i < ms && !S.stop; i += 20)
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
    };
    UpdateJob j{dir, baseUrl(), TL_VERSION, PLAT, "torqueline" EXE, "torqueline-launcher" EXE};
    std::string err;
    const bool managed = fileExists(dir + "/data/shaders/common.glsl") && fileExists(dir + "/" + j.game); // not a build folder
    if (managed && !lockDir(dir + "/.update.lock")) {
        S.say("Ein anderer Launcher arbeitet noch ...");
        for (int i = 0; i < 300; i++) {
            nap(100);
            if (lockDir(dir + "/.update.lock"))
                break;
        }
        update = false;
    }
    if (!recoverUpdate(dir)) {
        S.say("Unterbrochenes Update ließ sich nicht zurücknehmen");
        gResult = UpdateResult::Failed;
        nap(4000);
    } else if (update && managed) {
        UpdateHooks h;
        h.get = httpGet;
        h.versionOf = versionOf;
        h.status = [](const std::string& t) {
            S.say(t);
        };
        h.commit = [] {
            int z = 0;
            return S.phase.compare_exchange_strong(z, 1);
        };
        S.phase = 0;
        gResult = runUpdate(j, h, err);
        int moved = 1;
        S.phase.compare_exchange_strong(moved, 0);
        if (gResult == UpdateResult::Failed)
            S.say("Update nicht möglich: " + err);
        else if (gResult == UpdateResult::NotWritable)
            S.say("Update verfügbar, aber der Spielordner ist schreibgeschützt");
        else if (gResult == UpdateResult::GameRunning)
            S.say("Update verfügbar, aber das Spiel läuft noch");
        else if (gResult == UpdateResult::Updated)
            S.say("Aktualisiert", 1);
        if (gResult == UpdateResult::Failed || gResult == UpdateResult::NotWritable || gResult == UpdateResult::GameRunning)
            nap(3500);
        else if (gResult == UpdateResult::Updated)
            nap(500);
    }
    S.done = true;
}

// true = the user wants out of the update; false = files are being swapped right now, wait
static bool trySkip() {
    int z = 0;
    if (S.phase.compare_exchange_strong(z, 2)) {
        S.stop = true;
        return true;
    }
    return false;
}

// ------------------------------------------------------------------------------------------------ window
// Both return false if the user closed the window, i.e. does not want to play.
static const char* BUTTON = "Ohne Update starten";
constexpr int WW = 460, WH = 170, BX = 260, BY = 122, BW = 180, BH = 30;
#ifdef _WIN32
static HFONT gBig, gText;
static float gK = 1;
static bool gSkip = false, gQuit = false;

static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM l) {
    auto R = [](int x, int y, int ww, int h) {
        return RECT{(int)(x * gK), (int)(y * gK), (int)((x + ww) * gK), (int)((y + h) * gK)};
    };
    switch (m) {
    case WM_CLOSE:
        gQuit = true;
        return 0;
    case WM_KEYDOWN:
        gSkip |= a == VK_ESCAPE || a == VK_RETURN;
        return 0;
    case WM_LBUTTONUP: {
        RECT b = R(BX, BY, BW, BH);
        POINT p{(short)LOWORD(l), (short)HIWORD(l)};
        gSkip |= !!PtInRect(&b, p);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PRINTCLIENT:
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC dst = m == WM_PAINT ? BeginPaint(w, &ps) : (HDC)a, d = CreateCompatibleDC(dst);
        RECT all = R(0, 0, WW, WH);
        HBITMAP bm = CreateCompatibleBitmap(dst, all.right, all.bottom);
        HGDIOBJ ob = SelectObject(d, bm);
        auto fill = [&](RECT r, COLORREF c) {
            SetBkColor(d, c);
            ExtTextOutW(d, 0, 0, ETO_OPAQUE, &r, L"", 0, nullptr);
        };
        std::string t;
        float f;
        {
            std::lock_guard<std::mutex> g(S.m);
            t = S.text;
            f = S.frac;
        }
        fill(all, RGB(20, 22, 26));
        fill(R(20, 22, 5, 26), RGB(255, 106, 19));
        fill(R(20, 100, 420, 6), RGB(46, 50, 58));
        float x0 = f < 0 ? fmodf(GetTickCount() * .0006f, 1.25f) - .25f : 0, x1 = f < 0 ? x0 + .25f : f;
        x0 = std::max(x0, 0.f);
        x1 = std::min(x1, 1.f);
        fill(R(20 + (int)(420 * x0), 100, (int)(420 * (x1 - x0)), 6), RGB(255, 106, 19));
        fill(R(BX, BY, BW, BH), RGB(46, 50, 58));
        SetBkMode(d, TRANSPARENT);
        auto text = [&](RECT r, const std::string& s, HFONT fo, COLORREF c, UINT fl) {
            SelectObject(d, fo);
            SetTextColor(d, c);
            DrawTextW(d, W(s).c_str(), -1, &r, fl | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
        };
        text(R(36, 16, 300, 38), "TORQUELINE", gBig, RGB(240, 240, 240), 0);
        text(R(300, 16, 140, 38), TL_VERSION, gText, RGB(130, 136, 146), DT_RIGHT);
        text(R(20, 66, 420, 26), t, gText, RGB(205, 208, 214), 0);
        text(R(BX, BY, BW, BH), BUTTON, gText, RGB(230, 230, 230), DT_CENTER);
        BitBlt(dst, 0, 0, all.right, all.bottom, d, 0, 0, SRCCOPY);
        SelectObject(d, ob);
        DeleteObject(bm);
        DeleteDC(d);
        if (m == WM_PAINT)
            EndPaint(w, &ps);
        return 0;
    }
    }
    return DefWindowProcW(w, m, a, l);
}

static bool window(bool quickHide) {
    SetProcessDPIAware();
    HDC sc = GetDC(nullptr);
    gK = GetDeviceCaps(sc, LOGPIXELSY) / 96.f;
    ReleaseDC(nullptr, sc);
    auto font = [](float px, int weight) {
        return CreateFontW(-(int)(px * gK), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    };
    gBig = font(24, 700);
    gText = font(14, 400);
    WNDCLASSW c{};
    c.lpfnWndProc = proc;
    c.hInstance = GetModuleHandleW(nullptr);
    c.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
    c.hIcon = LoadIconW(c.hInstance, (LPCWSTR)MAKEINTRESOURCEW(1));
    c.lpszClassName = L"TorquelineLauncher";
    RegisterClassW(&c);
    DWORD st = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT r{0, 0, (int)(WW * gK), (int)(WH * gK)};
    AdjustWindowRect(&r, st, FALSE);
    int ww = r.right - r.left, wh = r.bottom - r.top;
    HWND w = CreateWindowW(c.lpszClassName, L"Torqueline", st, (GetSystemMetrics(SM_CXSCREEN) - ww) / 2,
                           (GetSystemMetrics(SM_CYSCREEN) - wh) / 2, ww, wh, nullptr, nullptr, c.hInstance, nullptr);
    ULONGLONG t0 = GetTickCount64();
    bool shown = false;
    while (!S.done) {
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
        if ((gSkip || gQuit) && (S.phase == 2 || trySkip()))
            break;
        if (!shown && (!quickHide || GetTickCount64() - t0 > 350)) { // a quick "nothing new" should not flash a window
            ShowWindow(w, SW_SHOW);
            SetForegroundWindow(w);
            shown = true;
        }
        InvalidateRect(w, nullptr, FALSE);
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 16, QS_ALLINPUT);
    }
    DestroyWindow(w);
    return !gQuit;
}
#else
static std::string latin1(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        uint8_t c = s[i];
        if (c < 128)
            o += (char)c;
        else if ((c & 0xe0) == 0xc0 && i + 1 < s.size())
            o += (char)((c & 3) << 6 | (s[++i] & 63));
    }
    return o;
}

static bool window(bool quickHide) {
    Display* d = XOpenDisplay(nullptr);
    if (!d) { // the game will explain that it needs a display
        while (!S.done)
            usleep(20000);
        return true;
    }
    int sc = DefaultScreen(d);
    auto color = [&](int r, int g, int b) {
        XColor c{};
        c.red = r * 257;
        c.green = g * 257;
        c.blue = b * 257;
        return XAllocColor(d, DefaultColormap(d, sc), &c) ? c.pixel : r > 100 ? WhitePixel(d, sc) : BlackPixel(d, sc);
    };
    unsigned long bg = color(20, 22, 26), line = color(46, 50, 58), acc = color(255, 106, 19), fg = color(225, 226, 230);
    Window w = XCreateSimpleWindow(d, RootWindow(d, sc), (DisplayWidth(d, sc) - WW) / 2, (DisplayHeight(d, sc) - WH) / 2, WW, WH,
                                   0, bg, bg);
    XStoreName(d, w, "Torqueline");
    XClassHint ch{(char*)"torqueline", (char*)"Torqueline"};
    XSetClassHint(d, w, &ch);
    XSizeHints sh{};
    sh.flags = PMinSize | PMaxSize;
    sh.min_width = sh.max_width = WW;
    sh.min_height = sh.max_height = WH;
    XSetWMNormalHints(d, w, &sh);
    Atom del = XInternAtom(d, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(d, w, &del, 1);
    XSelectInput(d, w, ExposureMask | KeyPressMask | ButtonReleaseMask);
    auto font = [&](std::initializer_list<const char*> names) {
        for (auto n : names)
            if (XFontStruct* f = XLoadQueryFont(d, n))
                return f;
        return (XFontStruct*)nullptr;
    };
    XFontStruct* big = font({"-*-helvetica-bold-r-normal-*-24-*-*-*-*-*-iso8859-1", "9x15bold", "fixed"});
    XFontStruct* txt = font({"-*-helvetica-medium-r-normal-*-14-*-*-*-*-*-iso8859-1", "7x13", "fixed"});
    Pixmap pm = XCreatePixmap(d, w, WW, WH, DefaultDepth(d, sc));
    GC g = XCreateGC(d, pm, 0, nullptr);
    XSetGraphicsExposures(d, g, False);
    auto t0 = std::chrono::steady_clock::now();
    bool shown = false, skip = false, quit = false;
    while (!S.done) {
        while (XPending(d)) {
            XEvent e;
            XNextEvent(d, &e);
            if (e.type == ClientMessage && (Atom)e.xclient.data.l[0] == del)
                quit = true;
            else if (e.type == KeyPress) {
                KeySym k = XLookupKeysym(&e.xkey, 0);
                skip |= k == XK_Escape || k == XK_Return;
            } else if (e.type == ButtonRelease)
                skip |= e.xbutton.x >= BX && e.xbutton.x < BX + BW && e.xbutton.y >= BY && e.xbutton.y < BY + BH;
        }
        if ((skip || quit) && (S.phase == 2 || trySkip()))
            break;
        float t = std::chrono::duration<float>(std::chrono::steady_clock::now() - t0).count();
        if (!shown && (!quickHide || t > .35f)) {
            XMapRaised(d, w);
            shown = true;
        }
        if (shown) {
            std::string s;
            float f;
            {
                std::lock_guard<std::mutex> l(S.m);
                s = latin1(S.text);
                f = S.frac;
            }
            auto rect = [&](unsigned long c, int x, int y, int ww, int h) {
                XSetForeground(d, g, c);
                if (ww > 0)
                    XFillRectangle(d, pm, g, x, y, ww, h);
            };
            auto text = [&](XFontStruct* fo, unsigned long c, int x, int y, const std::string& q, int align) {
                if (!fo)
                    return;
                XSetFont(d, g, fo->fid);
                XSetForeground(d, g, c);
                XDrawString(d, pm, g, x - XTextWidth(fo, q.c_str(), (int)q.size()) * align / 2, y, q.c_str(), (int)q.size());
            };
            rect(bg, 0, 0, WW, WH);
            rect(acc, 20, 22, 5, 26);
            rect(line, 20, 100, 420, 6);
            float x0 = f < 0 ? fmodf(t * .6f, 1.25f) - .25f : 0, x1 = f < 0 ? x0 + .25f : f;
            x0 = std::max(x0, 0.f);
            x1 = std::min(x1, 1.f);
            rect(acc, 20 + (int)(420 * x0), 100, (int)(420 * (x1 - x0)), 6);
            rect(line, BX, BY, BW, BH);
            text(big, fg, 36, 43, "TORQUELINE", 0);
            text(txt, fg, 440, 40, TL_VERSION, 2);
            text(txt, fg, 20, 84, s, 0);
            text(txt, fg, BX + BW / 2, BY + 20, BUTTON, 1);
            XCopyArea(d, pm, w, g, 0, 0, WW, WH, 0, 0);
            XFlush(d);
        }
        usleep(16000);
    }
    XCloseDisplay(d);
    return !quit;
}
#endif

int main(int argc, char** argv) {
    Args args;
#ifdef _WIN32
    int n = 0;
    wchar_t** wa = CommandLineToArgvW(GetCommandLineW(), &n);
    for (int i = 1; i < n; i++)
        args.push_back(N(wa[i]));
    LocalFree(wa);
#else
    args.assign(argv + 1, argv + argc);
#endif
    auto take = [&](const char* f) {
        auto i = std::find(args.begin(), args.end(), f);
        if (i == args.end())
            return false;
        args.erase(i);
        return true;
    };
    if (take("--version")) {
        printf("Torqueline Launcher %s\n", TL_VERSION);
        return 0;
    }
    const bool noUpdate = take("--no-update"), only = take("--update-only"); // everything else is passed on to the game
    makeDirs(userDir());
    logInit(userDir() + "/launcher.log");
    logf("Torqueline Launcher %s", TL_VERSION);
    Ini cfg;
    cfg.load(userDir() + "/config.ini");
    const std::string dir = exeDir(), game = dir + "/torqueline" EXE;
    std::thread t(work, dir, !noUpdate && cfg.flag("update.auto", true));
    bool play = true;
    if (only)
        t.join();
    else {
        play = window(true);
        for (int i = 0; i < 25 && !S.done; i++) // skipped: let a running download clean up after itself
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        if (S.done)
            t.join();
        else
            t.detach(); // skipped: the worker sits in a network call and will not touch the installation any more
    }
    if (only) {
        logf("result %d", (int)gResult);
        return gResult == UpdateResult::Failed ? 1 : 0;
    }
    int rc = play ? startGame(game, args) : 0;
    fflush(nullptr);
#ifdef _WIN32
    TerminateProcess(GetCurrentProcess(), rc);
#else
    _exit(rc);
#endif
    return rc;
}
