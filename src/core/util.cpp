#include "util.h"
#include <string>
#include <vector>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <clocale>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <locale>
#include <mutex>
#include <sstream>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif
namespace fs = std::filesystem;

namespace tl {
static FILE* gLog = nullptr;
static std::mutex gLogM;

static fs::path P(const std::string& s) { // paths are UTF-8; text from argv may still be in the system code page
    try {
        return fs::u8path(s);
    } catch (...) {
    }
    try {
        return fs::path(s);
    } catch (...) {
        return {};
    }
}

static FILE* openFile(const std::string& p, const char* mode) {
#ifdef _WIN32
    std::wstring m(mode, mode + strlen(mode));
    return _wfopen(P(p).c_str(), m.c_str());
#else
    return fopen(p.c_str(), mode);
#endif
}

void logInit(const std::string& p) { gLog = openFile(p, "w"); }

void logf(const char* f, ...) {
    char b[4096];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof b, f, a);
    va_end(a);
    std::lock_guard<std::mutex> l(gLogM);
    fprintf(stdout, "%s\n", b);
    fflush(stdout);
    if (gLog) {
        fprintf(gLog, "[%9.3f] %s\n", nowSec(), b);
        fflush(gLog);
    }
}

double nowSec() {
    static auto t0 = std::chrono::steady_clock::now();
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

bool readFile(const std::string& p, std::string& o) {
    std::ifstream f(P(p), std::ios::binary);
    if (!f)
        return false;
    std::stringstream s;
    s << f.rdbuf();
    o = s.str();
    return true;
}

bool writeFile(const std::string& p, const void* d, size_t n) {
    std::string t = p + ".tmp";
    {
        std::ofstream f(P(t), std::ios::binary);
        if (!f)
            return false;
        f.write((const char*)d, (std::streamsize)n);
        if (!f)
            return false;
    }
    std::error_code e;
    fs::rename(P(t), P(p), e);
    if (e) {
        fs::remove(P(p), e);
        fs::rename(P(t), P(p), e);
    }
    return !e;
}

bool fileExists(const std::string& p) {
    std::error_code e;
    return fs::exists(P(p), e);
}

void makeDirs(const std::string& p) {
    std::error_code e;
    fs::create_directories(P(p), e);
}

std::vector<std::string> listDir(const std::string& p, bool dirs, const char* ext) {
    std::vector<std::string> r;
    std::error_code e;
    for (auto it = fs::directory_iterator(P(p), e); !e && it != fs::directory_iterator(); it.increment(e)) {
        std::error_code q;
        if (it->is_directory(q) != dirs)
            continue;
        if (*ext && it->path().extension() != ext)
            continue;
        r.push_back(it->path().filename().u8string());
    }
    std::sort(r.begin(), r.end());
    return r;
}

std::string exeDir() {
#ifdef _WIN32
    wchar_t b[2048];
    GetModuleFileNameW(nullptr, b, 2048);
    return fs::path(b).parent_path().u8string();
#else
    char b[4096];
    ssize_t n = readlink("/proc/self/exe", b, sizeof b - 1);
    if (n <= 0)
        return ".";
    b[n] = 0;
    return fs::path(b).parent_path().u8string();
#endif
}

std::string userDir() {
    static std::string dir = [] {
        std::string d;
#ifdef _WIN32
        if (const wchar_t* h = _wgetenv(L"TORQUELINE_HOME"))
            d = fs::path(h).u8string();
        if (d.empty()) {
            const wchar_t* a = _wgetenv(L"APPDATA");
            d = a ? (fs::path(a) / "Torqueline").u8string() : exeDir() + "/user";
        }
#else
        if (const char* h = getenv("TORQUELINE_HOME"))
            d = h;
        if (d.empty()) {
            const char* x = getenv("XDG_DATA_HOME");
            const char* h = getenv("HOME");
            d = x ? std::string(x) + "/torqueline" : std::string(h ? h : ".") + "/.local/share/torqueline";
        }
#endif
        makeDirs(d);
        return d;
    }();
    return dir;
}

std::string dataDir() {
    static std::string dir = [] {
        for (auto c : {exeDir() + "/data", exeDir() + "/../share/torqueline/data", std::string("data"), std::string("../data"),
                       std::string(TL_SOURCE_DATA)})
            if (fileExists(c + "/shaders") && fileExists(c + "/bikes"))
                return c;
        return std::string("data");
    }();
    return dir;
}

static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

void Ini::parse(const std::string& t) {
    std::istringstream f(t);
    std::string l, sec;
    while (std::getline(f, l)) {
        size_t c = l.find_first_of("#;");
        if (c != std::string::npos)
            l.resize(c);
        l = trim(l);
        if (l.empty())
            continue;
        if (l[0] == '[') {
            size_t e = l.find(']');
            sec = e == std::string::npos ? "" : trim(l.substr(1, e - 1));
            continue;
        }
        size_t e = l.find('=');
        if (e == std::string::npos)
            continue;
        kv[(sec.empty() ? "" : sec + ".") + trim(l.substr(0, e))] = trim(l.substr(e + 1));
    }
}

bool Ini::load(const std::string& p) {
    std::string t;
    if (!readFile(p, t))
        return false;
    parse(t);
    return true;
}

std::string Ini::dump() const {
    std::string o, sec = "\1";
    for (auto& e : kv) {
        size_t d = e.first.find('.');
        std::string s = d == std::string::npos ? "" : e.first.substr(0, d),
                    k = d == std::string::npos ? e.first : e.first.substr(d + 1);
        if (s != sec) {
            if (!s.empty())
                o += "[" + s + "]\n";
            sec = s;
        }
        o += k + " = " + e.second + "\n";
    }
    return o;
}

bool Ini::save(const std::string& p) const {
    auto s = dump();
    return writeFile(p, s.data(), s.size());
}

std::string Ini::str(const std::string& k, const std::string& d) const {
    auto i = kv.find(k);
    return i == kv.end() ? d : i->second;
}

// Locale independent: a German desktop locale must not turn "0.5" into 0.
static bool toNum(const std::string& s, float& v) {
    std::istringstream i(s);
    i.imbue(std::locale::classic());
    return (bool)(i >> v);
}

float Ini::num(const std::string& k, float d) const {
    auto i = kv.find(k);
    float v;
    return i != kv.end() && toNum(i->second, v) ? v : d;
}

int Ini::integer(const std::string& k, int d) const { return (int)num(k, (float)d); }

bool Ini::flag(const std::string& k, bool d) const { return num(k, d ? 1.f : 0.f) != 0; }

std::vector<float> Ini::nums(const std::string& k, std::vector<float> d) const {
    auto i = kv.find(k);
    if (i == kv.end())
        return d;
    std::vector<float> r;
    std::string s = i->second;
    for (char& c : s)
        if (c == ',')
            c = ' ';
    std::istringstream f(s);
    f.imbue(std::locale::classic());
    float v;
    while (f >> v)
        r.push_back(v);
    return r.empty() ? d : r;
}

void Ini::set(const std::string& k, float v) {
    std::ostringstream o;
    o.imbue(std::locale::classic());
    o << v;
    kv[k] = o.str();
}

void Ini::set(const std::string& k, int v) { kv[k] = std::to_string(v); }
} // namespace tl
