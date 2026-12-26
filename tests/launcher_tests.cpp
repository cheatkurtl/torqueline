// Updater: hashes, archives, versions, and the file swap with a power cut after every single step.
#include <atomic>
#include <cstdio>
#include <chrono>
#include <filesystem>
#include <map>
#include <thread>
#ifdef _WIN32
#include <share.h>
#endif
#include "core/util.h"
#include "launcher/update.h"
using namespace tl;
namespace fs = std::filesystem;
static int gFail = 0, gRun = 0;
#define CHECK(c, ...)                                                                                                            \
    do {                                                                                                                         \
        gRun++;                                                                                                                  \
        if (!(c)) {                                                                                                              \
            gFail++;                                                                                                             \
            printf("  FAIL launcher:%d %s | ", __LINE__, #c);                                                                    \
            printf(__VA_ARGS__);                                                                                                 \
            printf("\n");                                                                                                        \
        }                                                                                                                        \
    } while (0)

using Files = std::map<std::string, std::string>;

static uint32_t crc(const std::string& s) {
    uint32_t c = ~0u;
    for (uint8_t b : s) {
        c ^= b;
        for (int k = 0; k < 8; k++)
            c = c >> 1 ^ (0xedb88320u & (0u - (c & 1)));
    }
    return ~c;
}

static std::string num(uint32_t v, int n) {
    std::string s;
    for (int i = 0; i < n; i++)
        s += (char)(v >> (8 * i));
    return s;
}

static std::string zip(const Files& f) { // stored, not compressed
    std::string o, c;
    for (auto& e : f) {
        std::string h = num(0, 2) + num(0, 2) + num(0, 4) + num(crc(e.second), 4) + num((uint32_t)e.second.size(), 4) +
                        num((uint32_t)e.second.size(), 4) + num((uint32_t)e.first.size(), 2) + num(0, 2);
        c += "PK\1\2" + num(20, 2) + num(20, 2) + h + num(0, 2) + num(0, 2) + num(0, 2) + num(0, 4) + num((uint32_t)o.size(), 4) +
             e.first;
        o += "PK\3\4" + num(20, 2) + h + e.first + e.second;
    }
    uint32_t at = (uint32_t)o.size();
    return o + c + "PK\5\6" + num(0, 4) + num((uint32_t)f.size(), 2) + num((uint32_t)f.size(), 2) + num((uint32_t)c.size(), 4) +
           num(at, 4) + num(0, 2);
}

static Files tree(const fs::path& d) { // everything the player sees
    Files r;
    for (auto& e : fs::recursive_directory_iterator(d)) {
        std::string n = fs::relative(e.path(), d).generic_u8string(), s;
        if (e.is_regular_file() && n.compare(0, 7, ".update")) {
            readFile(e.path().u8string(), s);
            r[n] = s;
        }
    }
    return r;
}

static void put(const fs::path& d, const Files& f) {
    fs::remove_all(d);
    for (auto& e : f) {
        fs::path p = d / fs::u8path(e.first);
        fs::create_directories(p.parent_path());
        writeFile(p.u8string(), e.second.data(), e.second.size());
    }
}

int main() {
    CHECK(sha256("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "empty");
    CHECK(sha256("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "abc");
    CHECK(sha256(std::string(1000000, 'a')) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0", "million a");
    for (int n : {55, 56, 63, 64, 65, 119, 120})
        CHECK(sha256(std::string(n, 'x')).size() == 64, "%d", n);

    CHECK(compareVersions("1.10.0", "1.9.3") > 0 && compareVersions("1.1.0", "1.1.0") == 0 &&
              compareVersions("1.0.9", "1.1.0") < 0,
          "order");
    const std::string h(64, 'a');
    Release r;
    CHECK(parseSums(h + "  torqueline-1.2.3-linux-x64.tar.gz\n" + h + " *torqueline-1.2.3-windows-x64.zip\r\n",
                    "-windows-x64.zip", r) &&
              r.version == "1.2.3" && r.sha == h && r.file == "torqueline-1.2.3-windows-x64.zip",
          "%s", r.version.c_str());
    for (const char* bad :
         {"torqueline-1.2-windows-x64.zip", "torqueline-1.2.3/../x-windows-x64.zip", "torqueline--windows-x64.zip",
          "other-1.2.3-windows-x64.zip", "torqueline-1.2.3-beta-windows-x64.zip"})
        CHECK(!parseSums(h + "  " + bad + "\n", "-windows-x64.zip", r), "%s", bad);
    CHECK(!parseSums("<html>404</html>", "-windows-x64.zip", r), "html");

    std::string out; // raw deflate of "hello hello hello hello\n", fixed codes
    const uint8_t fixed[] = {0xcb, 0x48, 0xcd, 0xc9, 0xc9, 0x57, 0xc8, 0x40, 0x27, 0xb9, 0x00};
    CHECK(inflateRaw(fixed, sizeof fixed, out, 1000) && out == "hello hello hello hello\n", "%s", out.c_str());
    CHECK(!inflateRaw(fixed, sizeof fixed - 3, out, 1000), "cut");
    CHECK(!inflateRaw(fixed, sizeof fixed, out, 10), "limit");
    uint32_t rnd = 7; // garbage must be refused or decoded, never crash
    for (int i = 0; i < 3000; i++) {
        uint8_t g[80];
        for (auto& b : g)
            b = (uint8_t)((rnd = rnd * 1664525 + 1013904223) >> 24);
        inflateRaw(g, sizeof g, out, 4096);
        CHECK(out.size() <= 4096, "limit");
    }

    std::vector<PackEntry> pe;
    std::string err;
    for (const char* bad : {"../evil", "t/../../evil", "/abs/x", "t/C:/x", "t/a\\..\\b", "t//x", "t/x."})
        CHECK(!unpack(zip({{bad, "x"}}), pe, err), "%s accepted", bad);
    std::string z = zip({{"t/a.txt", "AAAA"}, {"t/b/c.txt", "BB"}});
    CHECK(unpack(z, pe, err) && pe.size() == 2 && pe[1].name == "b/c.txt" && pe[1].data == "BB", "zip");
    for (size_t i = 0; i < z.size(); i++) { // every single damaged byte and every cut
        std::string q = z;
        q[i] ^= 0x55;
        unpack(q, pe, err);
        unpack(z.substr(0, i), pe, err);
        unpack("\x1f\x8b\x08" + z.substr(i), pe, err);
    }

#ifdef _WIN32
    const std::string X = ".exe";
#else
    const std::string X;
#endif
    fs::path d = fs::temp_directory_path() / fs::u8path("tl_launcher_tüst");
    const Files before = {{"torqueline" + X, "old game"},
                          {"torqueline-launcher" + X, "old launcher"},
                          {"data/shaders/common.glsl", "old"},
                          {"data/gone.txt", "old"},
                          {"README.md", "old"},
                          {"mods/beispiel-pack/pack.ini", "enabled = 1"},
                          {"mods/meins/pack.ini", "my pack"},
                          {"notizen.txt", "mine"}};
    const Files after = {{"torqueline" + X, "new game"},
                         {"torqueline-launcher" + X, "new launcher"},
                         {"data/shaders/common.glsl", "new"},
                         {"data/fresh.txt", "new"},
                         {"README.md", "new"},
                         {"NEU.md", "new"},
                         {"mods/beispiel-pack/pack.ini", "enabled = 1"},
                         {"mods/meins/pack.ini", "my pack"},
                         {"mods/zweites/pack.ini", "new"},
                         {"notizen.txt", "mine"}};
    const std::string T = "torqueline-2.0.0/";
    std::string pkg = zip({{T + "torqueline" + X, "new game"},
                           {T + "torqueline-launcher" + X, "new launcher"},
                           {T + "data/shaders/common.glsl", "new"},
                           {T + "data/fresh.txt", "new"},
                           {T + "README.md", "new"},
                           {T + "NEU.md", "new"},
                           {T + "mods/beispiel-pack/pack.ini", "enabled = 0"},
                           {T + "mods/zweites/pack.ini", "new"}});
    UpdateJob J{d.u8string(), "u", "1.0.0", ".zip", "torqueline" + X, "torqueline-launcher" + X};
    std::string sums = sha256(pkg) + "  torqueline-2.0.0.zip\n", works = "2.0.0";
    int gets = 0;
    bool online = true, commit = true;
    UpdateHooks H;
    H.get = [&](const std::string& u, std::string& o, size_t, bool) {
        gets++;
        o = u == "u/latest/download/SHA256SUMS.txt" ? sums : u == "u/download/v2.0.0/torqueline-2.0.0.zip" ? pkg : "";
        return online && !o.empty();
    };
    H.versionOf = [&](const std::string&) {
        return works;
    };
    H.status = [](const std::string&) {
    };
    H.commit = [&] {
        return commit;
    };

    put(d, before);
    CHECK(runUpdate(J, H, err) == UpdateResult::Updated && tree(d) == after, "update: %s", err.c_str());
    CHECK(fileExists(J.dir + "/.update/old/data/gone.txt"), "previous version is kept");
    J.current = "2.0.0";
    CHECK(runUpdate(J, H, err) == UpdateResult::UpToDate, "same version");
    J.current = "3.0.0";
    CHECK(runUpdate(J, H, err) == UpdateResult::UpToDate, "no downgrade");
    J.current = "1.0.0";

    int cuts = 0;
    for (int n = 0; n < 100; n++) { // power fails after n moves; the next start must find one complete version
        put(d, before);
        H.testStopAfter = n;
        UpdateResult q = runUpdate(J, H, err);
        if (q == UpdateResult::Updated)
            break;
        cuts++;
        CHECK(recoverUpdate(J.dir), "recover after %d", n);
        Files t = tree(d);
        CHECK(t == before || t == after, "mixed version after %d moves", n);
        CHECK(!fileExists(J.dir + "/.update/journal"), "journal left");
        H.testStopAfter = -1;
        CHECK(runUpdate(J, H, err) == UpdateResult::Updated && tree(d) == after, "retry after %d", n);
    }
    CHECK(cuts >= 13, "only %d cut points", cuts);
    H.testStopAfter = -1;

    put(d, before);
    online = false;
    CHECK(runUpdate(J, H, err) == UpdateResult::Offline && tree(d) == before, "offline");
    online = true;
    commit = false;
    CHECK(runUpdate(J, H, err) == UpdateResult::Skipped && tree(d) == before, "skipped");
    commit = true;
    std::string good = sums;
    sums[0] = sums[0] == '0' ? '1' : '0';
    CHECK(runUpdate(J, H, err) == UpdateResult::Failed && tree(d) == before, "wrong checksum");
    sums = good;
    works = "";
    CHECK(runUpdate(J, H, err) == UpdateResult::Failed && tree(d) == before, "new version does not start");
    gets = 0;
    CHECK(runUpdate(J, H, err) == UpdateResult::UpToDate && gets == 1, "bad release is not downloaded again");
#ifdef _WIN32
    works = "2.0.0";
    for (int ms : {700, 5000}) { // a virus scanner lets go again, a running game does not
        put(d, before);
        FILE* f = _wfsopen((d / "torqueline.exe").c_str(), L"rb", _SH_DENYWR);
        std::atomic<bool> over{false};
        std::thread t([&] {
            if (ms < 1000) // one sleep: many short ones add up on a busy machine
                std::this_thread::sleep_for(std::chrono::milliseconds(ms));
            while (ms >= 1000 && !over) // the "game" runs until the launcher has given up
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            fclose(f);
        });
        UpdateResult q = runUpdate(J, H, err);
        over = true;
        t.join();
        CHECK(q == (ms < 1000 ? UpdateResult::Updated : UpdateResult::GameRunning), "%d ms: result %d", ms, (int)q);
        CHECK(tree(d) == (ms < 1000 ? after : before), "%d ms", ms);
    }
#endif
    fs::remove_all(d);
    printf("%d checks, %d failed\n", gRun, gFail);
    return gFail != 0;
}
