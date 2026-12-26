// Self-update: find the newest release, download, verify, unpack, test-start, swap. No window and no network code in here.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace tl {
struct Release {
    std::string version, file, sha;
};

struct PackEntry {
    std::string name, data; // name without the top folder of the archive
    bool exec = false;
};

std::string sha256(const std::string& data);
bool inflateRaw(const uint8_t* src, size_t n, std::string& out, size_t maxOut);
bool unpack(const std::string& archive, std::vector<PackEntry>& out, std::string& err,
            bool keepTop = false); // .zip or .tar.gz; keepTop leaves the names as they are
int compareVersions(const std::string& a, const std::string& b);                        // "1.10.0" > "1.9.3"
bool parseSums(const std::string& sums, const std::string& suffix, Release& out);       // suffix: "-windows-x64.zip"

struct UpdateHooks {
    std::function<bool(const std::string& url, std::string& out, size_t maxSize, bool showProgress)> get;
    std::function<std::string(const std::string& exe)> versionOf; // runs "<exe> --version", empty if it does not start
    std::function<void(const std::string& text)> status;
    std::function<bool()> commit; // last chance to stop: false = the user skipped the update
    int testStopAfter = -1;       // tests only: pretend the power fails after this many file moves
};

enum class UpdateResult { UpToDate, Updated, Offline, Skipped, NotWritable, GameRunning, Failed };

struct UpdateJob {
    std::string dir, url, current, suffix, game, launcher; // install folder, release page, version, archive name end, file names
};

UpdateResult runUpdate(const UpdateJob& job, const UpdateHooks& h, std::string& err);
bool recoverUpdate(const std::string& dir); // undo or finish a swap that was cut off; call before anything else
} // namespace tl
