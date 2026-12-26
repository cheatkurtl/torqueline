#include "net.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "core/util.h"
#include "update.h"
#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#else
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace tl {
using Args = std::vector<std::string>;
static const char* URL = "https://github.com/cheatkurtl/torqueline/releases";

std::string releaseUrl() { // tests use a server on this machine; nothing else can be configured
    const char* e = getenv("TORQUELINE_UPDATE_URL");
    return e && !strncmp(e, "http://127.0.0.1:", 17) ? e : URL;
}

#ifdef _WIN32
const char* packageSuffix() { return "-windows-x64.zip"; }

std::wstring W(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}

std::string N(const wchar_t* w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n - 1 : 0, 0);
    if (n > 1)
        WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
    return s;
}

bool httpGet(const std::string& url, std::string& out, size_t maxSize, const NetHooks& hk) {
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
        WinHttpSetTimeouts(s, 4000, 4000, 5000, hk.progress ? 20000 : 6000);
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
            if ((hk.stop && hk.stop()) || !WinHttpReadData(r, buf, sizeof buf, &got) || out.size() + got > maxSize)
                ok = false;
            if (!ok || !got)
                break;
            out.append(buf, got);
            if (hk.progress)
                hk.progress((double)out.size(), len);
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

std::wstring quote(const std::string& s) {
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

bool startDetached(const std::string& exe, const Args& args) {
    std::wstring cmd = quote(exe);
    for (auto& a : args)
        cmd += L" " + quote(a);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(W(exe).c_str(), &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        logf("cannot start %s: %lu", exe.c_str(), GetLastError());
        return false;
    }
    AllowSetForegroundWindow(pi.dwProcessId);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

void waitForProcess(long pid, int ms) {
    if (HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, (DWORD)pid)) {
        WaitForSingleObject(h, (DWORD)ms);
        CloseHandle(h);
    }
}

long ownPid() { return (long)GetCurrentProcessId(); }
#else
const char* packageSuffix() { return "-linux-x64.tar.gz"; }

// argv goes straight to the program, no shell involved. out == nullptr: discard.
int runProgram(const Args& a, std::string* out, const std::function<bool()>& tick, int timeoutMs) {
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

bool httpGet(const std::string& url, std::string& out, size_t maxSize, const NetHooks& hk) {
    const bool show = !!hk.progress;
    auto stopped = [&] { return hk.stop && hk.stop(); };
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
            return !stopped();
        if (show && st.st_size > 0)
            hk.progress((double)st.st_size, 0);
        return !stopped() && (size_t)st.st_size <= maxSize;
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

bool startDetached(const std::string& exe, const Args& args) {
    std::vector<char*> v{(char*)exe.c_str()};
    for (auto& a : args)
        v.push_back((char*)a.c_str());
    v.push_back(nullptr);
    if (access(exe.c_str(), X_OK))
        return false;
    pid_t p = fork();
    if (!p) {
        setsid();
        execv(exe.c_str(), v.data());
        _exit(127);
    }
    return p > 0;
}

void waitForProcess(long pid, int ms) {
    for (; pid > 1 && ms > 0 && !kill((pid_t)pid, 0); ms -= 50)
        usleep(50000);
}

long ownPid() { return (long)getpid(); }
#endif

std::string newerVersion(const std::string& dir) {
    std::string sums, skip;
    Release r;
    if (!httpGet(releaseUrl() + "/latest/download/SHA256SUMS.txt", sums, 1 << 16) || !parseSums(sums, packageSuffix(), r))
        return "";
    if (readFile(dir + "/.update/skip", skip) && skip == r.sha)
        return "";
    return compareVersions(r.version, TL_VERSION) > 0 ? r.version : "";
}
} // namespace tl
