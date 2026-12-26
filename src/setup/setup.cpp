// Installer and uninstaller for Windows. One small program: with a package appended to it, it installs; as "uninstall.exe" it removes.
//   setup.exe [/S] [/D=<folder>] [/NODESKTOP]     /S = no window, exit code 0 = installed
//   uninstall.exe [/S]
//   torqueline-setup.exe --pack <zip> <out.exe>   builds the installer
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "core/util.h"
#include "launcher/net.h"
#include "launcher/update.h"
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
using namespace tl;
namespace fs = std::filesystem;

static const char MAGIC[8] = {'T', 'L', 'S', 'E', 'T', 'U', 'P', '1'};
static const wchar_t* GAME = L"torqueline.exe";
static const wchar_t* LAUNCHER = L"torqueline-launcher.exe";
static const wchar_t* OWN[] = {L"data", L"docs", L"torqueline.exe", L"README.md", L"LICENSE", L"torqueline-launcher.exe"}; // launcher last

// ------------------------------------------------------------------------------------------------ system
static fs::path envPath(const wchar_t* n) {
    const wchar_t* e = _wgetenv(n);
    return e ? fs::path(e) : fs::path();
}

static fs::path known(const KNOWNFOLDERID& id) {
    PWSTR p = nullptr;
    fs::path r;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p)))
        r = p;
    CoTaskMemFree(p);
    return r;
}

// Tests keep shortcuts and the registry entry away from the real ones.
static fs::path testRoot() { return envPath(L"TORQUELINE_SETUP_TEST"); }
static fs::path menuLink() { return (testRoot().empty() ? known(FOLDERID_Programs) : testRoot() / "menu") / L"Torqueline.lnk"; }
static fs::path deskLink() { return (testRoot().empty() ? known(FOLDERID_Desktop) : testRoot() / "desktop") / L"Torqueline.lnk"; }
static std::wstring regKey() {
    return std::wstring(L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Torqueline") + (testRoot().empty() ? L"" : L"-Test");
}

static fs::path selfPath() {
    std::vector<wchar_t> b(32768);
    GetModuleFileNameW(nullptr, b.data(), (DWORD)b.size());
    return b.data();
}

static bool there(const fs::path& p) {
    std::error_code e;
    return fs::exists(fs::symlink_status(p, e));
}

static bool slurp(const fs::path& p, std::string& out) { return readFile(p.u8string(), out); }

static bool spill(const fs::path& p, const std::string& d) {
    std::error_code e;
    fs::create_directories(p.parent_path(), e);
    FILE* f = _wfopen(p.c_str(), L"wb");
    if (!f)
        return false;
    bool ok = fwrite(d.data(), 1, d.size(), f) == d.size();
    return !fclose(f) && ok;
}

static bool wipe(const fs::path& p) { // does not follow links
    std::error_code e;
    for (int i = 0; i < 20; i++) {
        fs::remove_all(p, e);
        if (!there(p))
            return true;
        Sleep(100);
    }
    return false;
}

static bool move(const fs::path& a, const fs::path& b) { // virus scanners hold fresh files for a moment
    for (int i = 0; i < 30; i++) {
        if (MoveFileExW(a.c_str(), b.c_str(), MOVEFILE_REPLACE_EXISTING))
            return true;
        Sleep(100);
    }
    return false;
}

static bool running(const fs::path& exe) {
    if (!there(exe))
        return false;
    for (int i = 0; i < 20; i++) {
        HANDLE h = CreateFileW(exe.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            CloseHandle(h);
            return false;
        }
        Sleep(100);
    }
    return true;
}

static bool shortcut(const fs::path& link, const fs::path& dir) {
    std::error_code e;
    fs::create_directories(link.parent_path(), e);
    IShellLinkW* s = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, (void**)&s)))
        return false;
    s->SetPath((dir / LAUNCHER).c_str()); // the launcher repairs an interrupted update first; the game itself asks about new versions
    s->SetArguments(L"--no-update");
    s->SetWorkingDirectory(dir.c_str());
    s->SetIconLocation((dir / GAME).c_str(), 0);
    s->SetDescription(L"Torqueline");
    IPersistFile* f = nullptr;
    bool ok = SUCCEEDED(s->QueryInterface(IID_IPersistFile, (void**)&f)) && SUCCEEDED(f->Save(link.c_str(), TRUE));
    if (f)
        f->Release();
    s->Release();
    return ok;
}

static std::wstring regRead(const wchar_t* name) {
    wchar_t b[2048];
    DWORD n = sizeof b;
    return RegGetValueW(HKEY_CURRENT_USER, regKey().c_str(), name, RRF_RT_REG_SZ, nullptr, b, &n) == ERROR_SUCCESS ? b : L"";
}

static bool regWrite(const fs::path& dir, size_t bytes) {
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, regKey().c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr) != ERROR_SUCCESS)
        return false;
    bool ok = true;
    auto str = [&](const wchar_t* n, const std::wstring& v) {
        ok &= RegSetValueExW(k, n, 0, REG_SZ, (const BYTE*)v.c_str(), (DWORD)((v.size() + 1) * 2)) == ERROR_SUCCESS;
    };
    auto num = [&](const wchar_t* n, DWORD v) {
        ok &= RegSetValueExW(k, n, 0, REG_DWORD, (const BYTE*)&v, 4) == ERROR_SUCCESS;
    };
    const std::wstring un = L"\"" + (dir / L"uninstall.exe").wstring() + L"\"";
    str(L"DisplayName", L"Torqueline");
    str(L"DisplayVersion", W(TL_VERSION));
    str(L"Publisher", L"Torqueline");
    str(L"InstallLocation", dir.wstring());
    str(L"DisplayIcon", (dir / GAME).wstring());
    str(L"UninstallString", un);
    str(L"QuietUninstallString", un + L" /S");
    str(L"URLInfoAbout", L"https://github.com/cheatkurtl/torqueline");
    num(L"NoModify", 1);
    num(L"NoRepair", 1);
    num(L"EstimatedSize", (DWORD)(bytes / 1024));
    RegCloseKey(k);
    return ok;
}

// ------------------------------------------------------------------------------------------------ package
// <program> <zip> <8 bytes size> <magic>
static bool payload(std::string& self, size_t& off, size_t& len) {
    if (!slurp(selfPath(), self) || self.size() < 16 || memcmp(self.data() + self.size() - 8, MAGIC, 8))
        return false;
    uint64_t n = 0;
    memcpy(&n, self.data() + self.size() - 16, 8);
    if (n > self.size() - 16)
        return false;
    len = (size_t)n;
    off = self.size() - 16 - len;
    return true;
}

static int packInstaller(const fs::path& zip, const fs::path& out) {
    std::string self, z, err;
    std::vector<PackEntry> f;
    if (!slurp(selfPath(), self) || !slurp(zip, z) || !unpack(z, f, err))
        return 1;
    uint64_t n = z.size();
    std::string d = self + z;
    d.append((const char*)&n, 8);
    d.append(MAGIC, 8);
    return spill(out, d) ? 0 : 1;
}

// ------------------------------------------------------------------------------------------------ work
struct State {
    std::mutex m;
    std::string text;
    std::atomic<float> frac{0};
    std::atomic<int> phase{0}; // 0 question, 1 working, 2 done, 3 failed
    fs::path dir;
    bool desk = true;

    void say(const std::string& s) {
        std::lock_guard<std::mutex> l(m);
        text = s;
    }
};
static State S;

static bool isGame(const fs::path& d) { return there(d / GAME) && there(d / "data" / "shaders"); }

static fs::path fixFolder(fs::path d) { // never spread files into a folder that holds other things
    std::error_code e;
    if (there(d) && !isGame(d) && !fs::is_empty(d, e))
        d /= "Torqueline";
    return d;
}

static std::string install() { // "" = fine
    std::error_code e;
    const fs::path dir = S.dir;
    if (!dir.is_absolute())
        return "Ungültiger Ordner";
    if (there(dir) && !isGame(dir) && !fs::is_empty(dir, e))
        return "Der Ordner enthält andere Dateien";
    if (running(dir / GAME))
        return "Torqueline läuft noch. Bitte zuerst beenden.";
    std::string self, err;
    size_t off = 0, len = 0;
    S.say("Entpacken ...");
    if (!payload(self, off, len))
        return "Der Installer ist unvollständig. Bitte neu herunterladen.";
    std::vector<PackEntry> files;
    if (!unpack(self.substr(off, len), files, err))
        return "Der Installer ist beschädigt. Bitte neu herunterladen.";
    if (there(dir / ".update" / "journal"))
        recoverUpdate(dir.u8string());
    const bool fresh = !there(dir);
    const fs::path stage = dir / ".setup", neu = stage / "new", old = stage / "old";
    auto undo = [&] {
        wipe(stage);
        if (fresh)
            fs::remove(dir, e); // only if empty
    };
    if (!wipe(stage))
        return "Der Ordner ist blockiert";
    size_t total = 1, done = 0, bytes = 0;
    for (auto& f : files)
        total += f.data.size();
    S.say("Dateien werden kopiert ...");
    for (auto& f : files) {
        if (!spill(neu / fs::u8path(f.name), f.data)) {
            undo();
            return "Schreiben nicht möglich. Ist der Ordner beschreibbar und genug Platz frei?";
        }
        bytes += f.data.size();
        done += f.data.size();
        S.frac = .9f * done / total;
    }
    fs::create_directories(old, e);
    std::vector<std::pair<const wchar_t*, bool>> moved; // name, had an old version
    bool ok = true;
    for (auto n : OWN) {
        const bool had = there(dir / n);
        if (had && !move(dir / n, old / n)) {
            ok = false;
            break;
        }
        moved.push_back({n, had});
        if (!move(neu / n, dir / n)) {
            ok = false;
            break;
        }
    }
    if (!ok) {
        for (size_t i = moved.size(); i--;) {
            wipe(dir / moved[i].first);
            if (moved[i].second)
                move(old / moved[i].first, dir / moved[i].first);
        }
        undo();
        return "Dateien sind blockiert. Es wurde nichts verändert.";
    }
    // mods: add what is missing, keep everything the player has
    fs::create_directories(dir / "mods", e);
    if (there(neu / "mods"))
        for (auto& m : fs::directory_iterator(neu / "mods", e))
            if (!there(dir / "mods" / m.path().filename()))
                move(m.path(), dir / "mods" / m.path().filename());
    if (!spill(dir / "uninstall.exe", self.substr(0, off)))
        logf("uninstall.exe not written");
    wipe(stage);
    if (!shortcut(menuLink(), dir))
        logf("no start menu entry");
    if (S.desk && !shortcut(deskLink(), dir))
        logf("no desktop shortcut");
    if (!regWrite(dir, bytes))
        logf("no uninstall entry");
    S.frac = 1;
    return "";
}

static std::string uninstall() {
    std::error_code e;
    const fs::path dir = S.dir;
    if (!isGame(dir))
        return "Hier ist kein Torqueline installiert";
    if (running(dir / GAME) || running(dir / LAUNCHER))
        return "Torqueline läuft noch. Bitte zuerst beenden.";
    S.say("Wird entfernt ...");
    // A running program can be moved but not deleted: park it in the temp folder.
    if (fs::equivalent(selfPath().parent_path(), dir, e)) {
        wchar_t t[MAX_PATH + 1], n[MAX_PATH + 1];
        if (GetTempPathW(MAX_PATH, t) && GetTempFileNameW(t, L"tlu", 0, n))
            MoveFileExW(selfPath().c_str(), n, MOVEFILE_REPLACE_EXISTING);
        SetCurrentDirectoryW(t);
    }
    bool ok = true;
    for (size_t i = 0; i < std::size(OWN); i++) {
        ok &= wipe(dir / OWN[i]);
        S.frac = (i + 1.f) / std::size(OWN);
    }
    for (auto n : {".update", ".setup", ".update.lock", "uninstall.exe"})
        ok &= wipe(dir / n) || !strcmp(n, "uninstall.exe");
    for (auto n : {"beispiel-pack/pack.ini", "beispiel-pack/bikes/mx450f.ini", "beispiel-pack/bikes/xr520.ini", "beispiel-pack/bikes", "beispiel-pack"}) // the example; folders only go if the player added nothing
        fs::remove(dir / "mods" / n, e);
    fs::remove(dir / "mods", e); // these two only disappear if nothing else is inside
    fs::remove(dir, e);
    fs::remove(menuLink(), e);
    fs::remove(deskLink(), e);
    if (fs::path(regRead(L"InstallLocation")) == dir)
        RegDeleteKeyW(HKEY_CURRENT_USER, regKey().c_str());
    return ok ? "" : "Einige Dateien sind blockiert und wurden nicht entfernt";
}

// ------------------------------------------------------------------------------------------------ window
static const int WW = 560, WH = 290;
static bool gUn = false, gClose = false, gStart = false;
static float gK = 1;
static HFONT gBig, gText;
static HWND gWin;

static RECT R(int x, int y, int w, int h) {
    return RECT{(int)(x * gK), (int)(y * gK), (int)((x + w) * gK), (int)((y + h) * gK)};
}

static RECT rMain() { return R(350, 236, 190, 36); }
static RECT rSide() { return R(200, 236, 140, 36); }
static RECT rDir() { return R(420, 106, 120, 30); }
static RECT rDesk() { return R(20, 152, 300, 26); }

static void begin() {
    int z = 0;
    if (!S.phase.compare_exchange_strong(z, 1))
        return;
    std::thread([] {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        std::string e = gUn ? uninstall() : install();
        logf("%s: %s", gUn ? "uninstall" : "install", e.empty() ? "ok" : e.c_str());
        S.say(!e.empty() ? e : gUn ? "Torqueline wurde entfernt. Spielstände und Einstellungen sind noch da." : "Fertig installiert.");
        S.phase = e.empty() ? 2 : 3;
        CoUninitialize();
    }).detach();
}

static void choose() {
    BROWSEINFOW b{};
    b.hwndOwner = gWin;
    b.lpszTitle = L"Ordner für Torqueline";
    b.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    if (PIDLIST_ABSOLUTE p = SHBrowseForFolderW(&b)) {
        wchar_t t[MAX_PATH];
        if (SHGetPathFromIDListW(p, t) && *t)
            S.dir = fixFolder(t);
        CoTaskMemFree(p);
    }
}

static void press() {
    const int ph = S.phase;
    if (ph == 0)
        begin();
    else if (ph == 2) {
        gStart = !gUn;
        gClose = true;
    } else if (ph == 3)
        S.phase = 0;
}

static void paint(HDC dst) {
    HDC d = CreateCompatibleDC(dst);
    RECT all = R(0, 0, WW, WH);
    HBITMAP bm = CreateCompatibleBitmap(dst, all.right, all.bottom);
    HGDIOBJ ob = SelectObject(d, bm);
    auto fill = [&](RECT r, COLORREF c) {
        SetBkColor(d, c);
        ExtTextOutW(d, 0, 0, ETO_OPAQUE, &r, L"", 0, nullptr);
    };
    auto text = [&](RECT r, const std::wstring& s, HFONT fo, COLORREF c, UINT fl) {
        SelectObject(d, fo);
        SetTextColor(d, c);
        SetBkMode(d, TRANSPARENT);
        DrawTextW(d, s.c_str(), -1, &r, fl | DT_VCENTER | DT_NOPREFIX | DT_SINGLELINE | (fl & DT_PATH_ELLIPSIS ? 0 : DT_END_ELLIPSIS));
    };
    const COLORREF bg = RGB(20, 22, 26), line = RGB(46, 50, 58), acc = RGB(255, 106, 19), fg = RGB(230, 230, 232), dim = RGB(150, 156, 166);
    const int ph = S.phase;
    fill(all, bg);
    fill(R(20, 24, 6, 32), acc);
    text(R(38, 18, 340, 44), L"TORQUELINE", gBig, fg, 0);
    text(R(380, 18, 160, 44), W(std::string("Version ") + TL_VERSION), gText, dim, DT_RIGHT);
    std::string t;
    {
        std::lock_guard<std::mutex> l(S.m);
        t = S.text;
    }
    if (ph == 0) {
        text(R(20, 76, 520, 24), gUn ? L"Torqueline von diesem PC entfernen?" : L"Wird installiert nach:", gText, fg, 0);
        text(R(20, 106, gUn ? 520 : 390, 30), S.dir.wstring(), gText, dim, DT_PATH_ELLIPSIS);
        if (gUn)
            text(R(20, 152, 520, 26), L"Spielstände, Einstellungen und eigene Mods bleiben erhalten.", gText, dim, 0);
        else {
            fill(rDir(), line);
            text(rDir(), L"Ändern ...", gText, fg, DT_CENTER);
            fill(R(20, 156, 18, 18), line);
            if (S.desk)
                fill(R(24, 160, 10, 10), acc);
            text(R(48, 152, 300, 26), L"Symbol auf dem Desktop", gText, fg, 0);
        }
    } else {
        text(R(20, 92, 520, 28), W(t), gText, ph == 3 ? RGB(255, 140, 110) : fg, 0);
        fill(R(20, 136, 520, 8), line);
        fill(R(20, 136, (int)(520 * S.frac), 8), acc);
    }
    if (ph != 1) {
        fill(rMain(), acc);
        text(rMain(), ph == 3 ? L"Nochmal" : ph == 2 ? (gUn ? L"Schließen" : L"Spielen") : gUn ? L"Entfernen" : L"Installieren", gText, RGB(20, 22, 26),
             DT_CENTER);
        if (!(ph == 2 && gUn)) {
            fill(rSide(), line);
            text(rSide(), ph == 2 ? L"Schließen" : L"Abbrechen", gText, fg, DT_CENTER);
        }
    }
    BitBlt(dst, 0, 0, all.right, all.bottom, d, 0, 0, SRCCOPY);
    SelectObject(d, ob);
    DeleteObject(bm);
    DeleteDC(d);
}

static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM l) {
    switch (m) {
    case WM_CLOSE:
        gClose = S.phase != 1; // not in the middle of copying
        return 0;
    case WM_KEYDOWN:
        if (a == VK_RETURN)
            press();
        else if (a == VK_SPACE && S.phase == 0 && !gUn)
            S.desk = !S.desk;
        else if (a == VK_ESCAPE)
            gClose = S.phase != 1;
        return 0;
    case WM_LBUTTONUP: {
        POINT p{(short)LOWORD(l), (short)HIWORD(l)};
        auto hit = [&](RECT r) {
            return !!PtInRect(&r, p);
        };
        if (S.phase == 1)
            return 0;
        if (hit(rMain()))
            press();
        else if (hit(rSide()))
            gClose = true;
        else if (S.phase == 0 && !gUn && hit(rDir()))
            choose();
        else if (S.phase == 0 && !gUn && hit(rDesk()))
            S.desk = !S.desk;
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PRINTCLIENT:
        paint((HDC)a);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        paint(BeginPaint(w, &ps));
        EndPaint(w, &ps);
        return 0;
    }
    }
    return DefWindowProcW(w, m, a, l);
}

static void window() {
    SetProcessDPIAware();
    HDC sc = GetDC(nullptr);
    gK = GetDeviceCaps(sc, LOGPIXELSY) / 96.f;
    ReleaseDC(nullptr, sc);
    auto font = [](float px, int weight) {
        return CreateFontW(-(int)(px * gK), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    };
    gBig = font(28, 700);
    gText = font(15, 400);
    WNDCLASSW c{};
    c.lpfnWndProc = proc;
    c.hInstance = GetModuleHandleW(nullptr);
    c.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
    c.hIcon = LoadIconW(c.hInstance, (LPCWSTR)MAKEINTRESOURCEW(1));
    c.lpszClassName = L"TorquelineSetup";
    RegisterClassW(&c);
    const DWORD st = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT r = R(0, 0, WW, WH);
    AdjustWindowRect(&r, st, FALSE);
    const int ww = r.right - r.left, wh = r.bottom - r.top;
    gWin = CreateWindowW(c.lpszClassName, gUn ? L"Torqueline entfernen" : L"Torqueline installieren", st, (GetSystemMetrics(SM_CXSCREEN) - ww) / 2,
                         (GetSystemMetrics(SM_CYSCREEN) - wh) / 2, ww, wh, nullptr, nullptr, c.hInstance, nullptr);
    ShowWindow(gWin, SW_SHOW);
    SetForegroundWindow(gWin);
    while (!gClose) {
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
        InvalidateRect(gWin, nullptr, FALSE);
        MsgWaitForMultipleObjects(0, nullptr, FALSE, S.phase == 1 ? 16 : 100, QS_ALLINPUT);
    }
    DestroyWindow(gWin);
}

int main() {
    SetDllDirectoryW(L"");
    int n = 0;
    wchar_t** wa = CommandLineToArgvW(GetCommandLineW(), &n);
    std::vector<std::wstring> a(wa + 1, wa + n);
    LocalFree(wa);
    if (a.size() == 3 && a[0] == L"--pack")
        return packInstaller(a[1], a[2]);
    bool silent = false;
    fs::path want;
    for (auto& x : a) {
        if (x == L"/S")
            silent = true;
        else if (x == L"/NODESKTOP")
            S.desk = false;
        else if (!x.compare(0, 3, L"/D="))
            want = x.substr(3);
        else if (x == L"--version") {
            printf("Torqueline Setup %s\n", TL_VERSION);
            return 0;
        }
    }
    logInit((fs::temp_directory_path() / "torqueline-setup.log").u8string());
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    std::string self;
    size_t off, len;
    gUn = !payload(self, off, len);
    self.clear();
    self.shrink_to_fit();
    if (gUn) {
        S.dir = selfPath().parent_path();
        if (!isGame(S.dir)) {
            if (!silent)
                MessageBoxW(nullptr, L"Der Installer ist unvollständig. Bitte neu herunterladen.", L"Torqueline", MB_ICONERROR);
            return 2;
        }
    } else if (!want.empty())
        S.dir = want.lexically_normal();
    else {
        fs::path before = regRead(L"InstallLocation");
        S.dir = !before.empty() && isGame(before) ? before : fixFolder(known(FOLDERID_LocalAppData) / "Programs" / "Torqueline");
    }
    if (silent) {
        std::string e = gUn ? uninstall() : install();
        logf("%s", e.empty() ? "ok" : e.c_str());
        return e.empty() ? 0 : 1;
    }
    window();
    if (gStart)
        startDetached((S.dir / LAUNCHER).u8string(), {"--no-update"});
    return 0;
}
