// Downloads and child processes, shared by the game, the launcher and the installer.
#pragma once
#include <functional>
#include <string>
#include <vector>

namespace tl {
struct NetHooks {
    std::function<bool()> stop;                            // true = give up
    std::function<void(double got, double total)> progress; // set = long download; total 0 = unknown
};

bool httpGet(const std::string& url, std::string& out, size_t maxSize, const NetHooks& hk = {});
std::string releaseUrl();         // release page; tests may point it at a server on this machine
const char* packageSuffix();      // end of the package name for this system
std::string newerVersion(const std::string& dir); // asks the release page, "" = nothing newer, offline or known not to start here
bool startDetached(const std::string& exe, const std::vector<std::string>& args);
void waitForProcess(long pid, int ms);
long ownPid();
#ifdef _WIN32
std::wstring W(const std::string& s);
std::string N(const wchar_t* w);
std::wstring quote(const std::string& s);
#else
int runProgram(const std::vector<std::string>& a, std::string* out, const std::function<bool()>& tick, int timeoutMs);
#endif
} // namespace tl
