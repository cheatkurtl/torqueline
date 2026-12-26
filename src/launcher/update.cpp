#include "update.h"
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <set>
#include <sstream>
#include <thread>
#include "core/util.h"
#ifdef _WIN32
#include <io.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif
namespace fs = std::filesystem;

namespace tl {
// ------------------------------------------------------------------------------------------------ SHA-256
std::string sha256(const std::string& in) {
    static const uint32_t K[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01,
        0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
        0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147,
        0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08,
        0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
        0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    auto rot = [](uint32_t x, int n) {
        return x >> n | x << (32 - n);
    };
    auto block = [&](const uint8_t* p) {
        uint32_t w[64], v[8];
        for (int i = 0; i < 16; i++)
            w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 | (uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
        for (int i = 16; i < 64; i++)
            w[i] = w[i - 16] + (rot(w[i - 15], 7) ^ rot(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] +
                   (rot(w[i - 2], 17) ^ rot(w[i - 2], 19) ^ w[i - 2] >> 10);
        memcpy(v, h, sizeof v);
        for (int i = 0; i < 64; i++) {
            uint32_t a = v[7] + (rot(v[4], 6) ^ rot(v[4], 11) ^ rot(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[i] + w[i],
                     b = (rot(v[0], 2) ^ rot(v[0], 13) ^ rot(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
            for (int k = 7; k > 0; k--)
                v[k] = v[k - 1];
            v[4] += a;
            v[0] = a + b;
        }
        for (int i = 0; i < 8; i++)
            h[i] += v[i];
    };
    const uint8_t* p = (const uint8_t*)in.data();
    size_t n = in.size(), i = 0;
    for (; i + 64 <= n; i += 64)
        block(p + i);
    uint8_t t[128] = {};
    size_t r = n - i, e = r < 56 ? 64 : 128;
    if (r)
        memcpy(t, p + i, r);
    t[r] = 0x80;
    for (int k = 0; k < 8; k++)
        t[e - 1 - k] = (uint8_t)((uint64_t)n * 8 >> (8 * k));
    block(t);
    if (e == 128)
        block(t + 64);
    char s[65];
    for (int k = 0; k < 8; k++)
        snprintf(s + k * 8, 9, "%08x", h[k]);
    return s;
}

// ------------------------------------------------------------------------------------------------ inflate
namespace {
struct Bits {
    const uint8_t *p, *e;
    uint32_t buf = 0;
    int cnt = 0;
    bool bad = false;

    int get(int n) {
        while (cnt < n) {
            if (p >= e) {
                bad = true;
                return 0;
            }
            buf |= (uint32_t)*p++ << cnt;
            cnt += 8;
        }
        int v = (int)(buf & ((1u << n) - 1));
        buf >>= n;
        cnt -= n;
        return v;
    }
};

struct Huff {
    int count[16] = {}, sym[320] = {};

    bool build(const uint8_t* len, int n) {
        memset(count, 0, sizeof count);
        for (int i = 0; i < n; i++)
            count[len[i]]++;
        int left = 1, off[16] = {};
        for (int i = 1; i < 16; i++) {
            left = left * 2 - count[i];
            if (left < 0)
                return false;
        }
        for (int i = 1; i < 15; i++)
            off[i + 1] = off[i] + count[i];
        for (int i = 0; i < n; i++)
            if (len[i])
                sym[off[len[i]]++] = i;
        return true;
    }

    int decode(Bits& b) const {
        int code = 0, first = 0, idx = 0;
        for (int l = 1; l < 16; l++) {
            code |= b.get(1);
            if (b.bad)
                return -1;
            if (code - count[l] < first)
                return sym[idx + code - first];
            idx += count[l];
            first = (first + count[l]) << 1;
            code <<= 1;
        }
        return -1;
    }
};

uint32_t crc32(const std::string& s) {
    uint32_t c = ~0u;
    for (uint8_t b : s) {
        c ^= b;
        for (int k = 0; k < 8; k++)
            c = c >> 1 ^ (0xedb88320u & (0u - (c & 1)));
    }
    return ~c;
}

uint32_t le(const std::string& s, size_t o, int n) {
    uint32_t v = 0;
    for (int i = 0; i < n; i++)
        v |= (uint32_t)(uint8_t)s[o + i] << (8 * i);
    return v;
}
} // namespace

bool inflateRaw(const uint8_t* src, size_t n, std::string& out, size_t maxOut) {
    static const short LB[] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                               31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258},
                       LX[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0},
                       DB[] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
                               193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577},
                       DX[] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    static const uint8_t ord[] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    Bits b{src, src + n};
    out.clear();
    for (int last = 0; !last;) {
        last = b.get(1);
        int type = b.get(2);
        if (b.bad || type == 3)
            return false;
        if (type == 0) {
            b.buf = 0;
            b.cnt = 0;
            if (b.e - b.p < 4)
                return false;
            size_t l = b.p[0] | b.p[1] << 8, inv = b.p[2] | b.p[3] << 8;
            b.p += 4;
            if (l != (~inv & 0xffff) || (size_t)(b.e - b.p) < l || out.size() + l > maxOut)
                return false;
            out.append((const char*)b.p, l);
            b.p += l;
            continue;
        }
        Huff L, D;
        uint8_t len[320] = {};
        if (type == 1) {
            for (int i = 0; i < 288; i++)
                len[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            L.build(len, 288);
            memset(len, 5, 30);
            D.build(len, 30);
        } else {
            int nl = b.get(5) + 257, nd = b.get(5) + 1, nc = b.get(4) + 4;
            if (b.bad || nl > 286 || nd > 30)
                return false;
            for (int i = 0; i < nc; i++)
                len[ord[i]] = (uint8_t)b.get(3);
            if (b.bad || !L.build(len, 19))
                return false;
            memset(len, 0, sizeof len);
            for (int i = 0; i < nl + nd;) {
                int s = L.decode(b);
                if (s < 0)
                    return false;
                if (s < 16) {
                    len[i++] = (uint8_t)s;
                    continue;
                }
                if (s == 16 && i == 0)
                    return false;
                uint8_t v = s == 16 ? len[i - 1] : 0;
                int r = s == 16 ? 3 + b.get(2) : s == 17 ? 3 + b.get(3) : 11 + b.get(7);
                if (b.bad || i + r > nl + nd)
                    return false;
                while (r--)
                    len[i++] = v;
            }
            if (!len[256] || !D.build(len + nl, nd) || !L.build(len, nl))
                return false;
        }
        for (;;) {
            int s = L.decode(b);
            if (s < 0)
                return false;
            if (s == 256)
                break;
            if (s < 256) {
                if (out.size() >= maxOut)
                    return false;
                out.push_back((char)s);
                continue;
            }
            s -= 257;
            if (s >= 29)
                return false;
            size_t l = LB[s] + b.get(LX[s]);
            int d = D.decode(b);
            if (d < 0 || d >= 30)
                return false;
            size_t dist = DB[d] + b.get(DX[d]);
            if (b.bad || dist > out.size() || out.size() + l > maxOut)
                return false;
            for (size_t q = out.size() - dist; l--; q++)
                out.push_back(out[q]);
        }
    }
    return !b.bad;
}

// ------------------------------------------------------------------------------------------------ archives
static const size_t MAX_UNPACKED = (size_t)1 << 30;

// Drops the top folder. Anything that could leave the install folder makes the whole archive invalid.
static bool cleanName(const std::string& in, std::string& out) {
    size_t c = in.find('/');
    out = c == std::string::npos ? "" : in.substr(c + 1);
    if (in.empty() || in[0] == '/')
        return false;
    std::stringstream ss(in);
    for (std::string part; std::getline(ss, part, '/');) {
        if (part.empty() || part == "." || part == ".." || part.back() == '.' || part.back() == ' ')
            return false;
        for (char ch : part)
            if ((uint8_t)ch < 32 || strchr("\\:*?\"<>|", ch))
                return false;
    }
    return true;
}

static bool unzip(const std::string& z, std::vector<PackEntry>& out, std::string& err, bool keepTop) {
    err = "ZIP beschädigt";
    size_t e = z.size() < 22 ? std::string::npos : z.rfind(std::string("PK\5\6", 4));
    if (e == std::string::npos || e + 22 > z.size())
        return false;
    size_t n = le(z, e + 10, 2), p = le(z, e + 16, 4), total = 0;
    for (size_t i = 0; i < n; i++) {
        if (p + 46 > z.size() || le(z, p, 4) != 0x02014b50)
            return false;
        size_t method = le(z, p + 10, 2), crc = le(z, p + 16, 4), cs = le(z, p + 20, 4), us = le(z, p + 24, 4),
               nl = le(z, p + 28, 2), xl = le(z, p + 30, 2), cl = le(z, p + 32, 2), attr = le(z, p + 38, 4),
               lo = le(z, p + 42, 4);
        if (p + 46 + nl > z.size())
            return false;
        PackEntry f;
        std::string raw = z.substr(p + 46, nl);
        p += 46 + nl + xl + cl;
        if (!cleanName(raw, f.name))
            return false;
        if (keepTop)
            f.name = raw;
        if (raw.back() == '/' || f.name.empty())
            continue;
        if ((attr >> 16 & 0xf000) == 0xa000) // symbolic link
            return false;
        if (lo + 30 > z.size() || le(z, lo, 4) != 0x04034b50)
            return false;
        size_t d = lo + 30 + le(z, lo + 26, 2) + le(z, lo + 28, 2);
        total += us;
        if (d > z.size() || cs > z.size() - d || total > MAX_UNPACKED)
            return false;
        if (method == 0)
            f.data = z.substr(d, cs);
        else if (method != 8 || !inflateRaw((const uint8_t*)z.data() + d, cs, f.data, us))
            return false;
        if (f.data.size() != us || crc32(f.data) != (uint32_t)crc)
            return false;
        f.exec = (attr >> 16 & 0111) != 0;
        out.push_back(std::move(f));
    }
    err.clear();
    return !out.empty();
}

static bool untar(const std::string& g, std::vector<PackEntry>& out, std::string& err) {
    err = "tar.gz beschädigt";
    if (g.size() < 26 || g[2] != 8)
        return false;
    int fl = g[3];
    size_t p = 10;
    if (fl & 4)
        p += 2 + le(g, p, 2);
    for (int bit : {8, 16})
        if (fl & bit) {
            p = g.find('\0', p);
            if (p == std::string::npos)
                return false;
            p++;
        }
    if (fl & 2)
        p += 2;
    if (p + 8 > g.size())
        return false;
    std::string t;
    if (!inflateRaw((const uint8_t*)g.data() + p, g.size() - 8 - p, t, MAX_UNPACKED) ||
        (uint32_t)t.size() != le(g, g.size() - 4, 4) || crc32(t) != le(g, g.size() - 8, 4))
        return false;
    std::string longName;
    for (size_t o = 0; o + 512 <= t.size() && t[o];) {
        auto field = [&](int at, int n) {
            std::string s = t.substr(o + at, n);
            return s.substr(0, s.find('\0'));
        };
        size_t size = strtoull(field(124, 12).c_str(), nullptr, 8);
        char type = t[o + 156];
        size_t body = o + 512;
        if (size > t.size() - body)
            return false;
        std::string name = field(0, 100), prefix = !strncmp(&t[o + 257], "ustar\0", 6) ? field(345, 155) : "";
        if (!prefix.empty())
            name = prefix + "/" + name;
        int mode = (int)strtol(field(100, 8).c_str(), nullptr, 8);
        o = body + (size + 511) / 512 * 512;
        if (type == 'L') { // GNU: the next entry's long name
            longName = t.substr(body, size);
            longName = longName.substr(0, longName.find('\0'));
            continue;
        }
        if (type == 'x') { // pax: "<len> path=<name>\n"
            for (size_t q = body; q < body + size;) {
                size_t l = strtoull(&t[q], nullptr, 10), sp = t.find(' ', q);
                if (!l || l > body + size - q || sp >= q + l)
                    return false;
                std::string kv = t.substr(sp + 1, q + l - sp - 2);
                if (!kv.compare(0, 5, "path="))
                    longName = kv.substr(5);
                q += l;
            }
            continue;
        }
        if (type == 'g')
            continue;
        if (!longName.empty())
            name.swap(longName);
        longName.clear();
        while (name.size() > 1 && name.back() == '/')
            name.pop_back();
        PackEntry f;
        if (!cleanName(name, f.name))
            return false;
        if (type == '5')
            continue;
        if (type != '0' && type != 0) // links and devices have no business in a game package
            return false;
        f.data = t.substr(body, size);
        f.exec = (mode & 0111) != 0;
        if (!f.name.empty())
            out.push_back(std::move(f));
    }
    err.clear();
    return !out.empty();
}

bool unpack(const std::string& a, std::vector<PackEntry>& out, std::string& err, bool keepTop) {
    out.clear();
    if (!a.compare(0, 2, "PK"))
        return unzip(a, out, err, keepTop);
    if (!a.compare(0, 2, "\x1f\x8b"))
        return untar(a, out, err);
    err = "Unbekanntes Archiv";
    return false;
}

// ------------------------------------------------------------------------------------------------ versions
int compareVersions(const std::string& a, const std::string& b) {
    int x[3] = {}, y[3] = {};
    sscanf(a.c_str(), "%d.%d.%d", x, x + 1, x + 2);
    sscanf(b.c_str(), "%d.%d.%d", y, y + 1, y + 2);
    for (int i = 0; i < 3; i++)
        if (x[i] != y[i])
            return x[i] < y[i] ? -1 : 1;
    return 0;
}

bool parseSums(const std::string& sums, const std::string& suffix, Release& r) {
    std::stringstream ss(sums);
    const std::string pre = "torqueline-";
    for (std::string l; std::getline(ss, l);) {
        while (!l.empty() && (l.back() == '\r' || l.back() == ' '))
            l.pop_back();
        size_t s = l.find(' ');
        if (s != 64 || l.find_first_not_of("0123456789abcdef") != 64)
            continue;
        std::string f = l.substr(l.find_first_not_of(" *", 64));
        if (f.size() <= pre.size() + suffix.size() || f.compare(0, pre.size(), pre) ||
            f.compare(f.size() - suffix.size(), suffix.size(), suffix))
            continue;
        std::string v = f.substr(pre.size(), f.size() - pre.size() - suffix.size());
        int a[3], n = 0;
        if (v.size() > 20 || sscanf(v.c_str(), "%d.%d.%d%n", a, a + 1, a + 2, &n) != 3 || n != (int)v.size() ||
            v.find_first_not_of("0123456789.") != std::string::npos)
            continue;
        r = {v, f, l.substr(0, 64)};
        return true;
    }
    return false;
}

// ------------------------------------------------------------------------------------------------ files
static fs::path U(const std::string& s) { return fs::u8path(s); }

static bool exists(const std::string& p) {
    std::error_code e;
    return fs::symlink_status(U(p), e).type() != fs::file_type::not_found && !e;
}

static bool moveTo(const std::string& a, const std::string& b) { // virus scanners like to hold fresh files for a moment
    std::error_code e;
    for (int i = 0; i < 25; i++) {
        fs::rename(U(a), U(b), e);
        if (!e)
            return true;
        if (!exists(a))
            break;
        std::this_thread::sleep_for(std::chrono::milliseconds(80));
    }
    logf("cannot move %s: %s", a.c_str(), e.message().c_str());
    return false;
}

static bool wipe(const std::string& p) {
    std::error_code e;
    fs::remove_all(U(p), e);
    return !exists(p);
}

static bool putFile(const std::string& p, const std::string& d, bool exec) {
    std::error_code e;
    fs::create_directories(U(p).parent_path(), e);
#ifdef _WIN32
    FILE* f = _wfopen(U(p).c_str(), L"wb");
#else
    FILE* f = fopen(p.c_str(), "wb");
#endif
    if (!f)
        return false;
    bool ok = fwrite(d.data(), 1, d.size(), f) == d.size() && !fflush(f);
#ifdef _WIN32
    ok = ok && !_commit(_fileno(f)); // on disk before the swap starts, so a power cut cannot leave empty files
#else
    ok = ok && !fsync(fileno(f));
#endif
    ok = !fclose(f) && ok;
    if (exec)
        fs::permissions(U(p), fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec, fs::perm_options::add, e);
    return ok;
}

static bool inUse(const std::string& exe) { // a running program cannot be opened for writing
#ifdef _WIN32
    FILE* f = _wfopen(U(exe).c_str(), L"r+b");
    if (f)
        fclose(f);
    return !f && exists(exe);
#else
    int f = open(exe.c_str(), O_WRONLY | O_CLOEXEC);
    if (f >= 0)
        close(f);
    return f < 0 && errno == ETXTBSY;
#endif
}

// ------------------------------------------------------------------------------------------------ swap
// <dir>/.update/new      unpacked new version
// <dir>/.update/old      previous version, kept until the next update
// <dir>/.update/journal  exists only while files are being moved: "1 name" = replaces something, "0 name" = is new
static bool rollback(const std::string& dir, const std::vector<std::pair<bool, std::string>>& items) {
    const std::string u = dir + "/.update/";
    bool ok = true;
    int n = 0;
    for (auto it = items.rbegin(); it != items.rend(); ++it) {
        std::string live = dir + "/" + it->second, old = u + "old/" + it->second;
        if (it->first ? !exists(old) : exists(u + "new/" + it->second) || !exists(live))
            continue; // was not touched yet
        if (exists(live))
            ok = moveTo(live, u + "trash" + std::to_string(n++)) && ok;
        if (it->first)
            ok = moveTo(old, live) && ok;
    }
    for (int i = 0; i < n; i++)
        wipe(u + "trash" + std::to_string(i));
    return ok;
}

bool recoverUpdate(const std::string& dir) {
    const std::string u = dir + "/.update/";
    std::string j;
    if (!readFile(u + "journal", j))
        return true;
    std::vector<std::pair<bool, std::string>> items;
    std::stringstream ss(j);
    bool done = true;
    for (std::string l; std::getline(ss, l);)
        if (l.size() > 2) {
            items.push_back({l[0] == '1', l.substr(2)});
            done = done && !exists(u + "new/" + l.substr(2));
        }
    if (!done && !rollback(dir, items)) {
        logf("update: rollback incomplete");
        return false;
    }
    logf("update: interrupted swap %s", done ? "was complete" : "undone");
    wipe(u + "journal");
    wipe(u + "new");
    return true;
}

static bool swapIn(const UpdateJob& J, const std::vector<PackEntry>& files, int stopAfter, bool& simulatedCut) {
    const std::string u = J.dir + "/.update/";
    std::set<std::string> names;
    for (auto& f : files) {
        size_t c = f.name.find('/');
        std::string top = f.name.substr(0, c);
        if (top == "mods") { // packs belong to the player: only add those that are missing
            size_t d = c == std::string::npos ? c : f.name.find('/', c + 1);
            top = f.name.substr(0, d);
            if (exists(J.dir + "/" + top))
                continue;
        }
        if (top != J.launcher)
            names.insert(top);
    }
    std::vector<std::pair<bool, std::string>> items;
    for (auto& n : names)
        items.push_back({exists(J.dir + "/" + n), n});
    items.push_back({exists(J.dir + "/" + J.launcher), J.launcher}); // last: it is what repairs an interrupted swap
    if (!wipe(u + "old"))
        return false;
    makeDirs(u + "old/mods");
    makeDirs(J.dir + "/mods");
    std::string j;
    for (auto& i : items)
        j += (i.first ? "1 " : "0 ") + i.second + "\n";
    if (!putFile(u + "journal.tmp", j, false) || !moveTo(u + "journal.tmp", u + "journal"))
        return false;
    int moves = 0;
    auto cut = [&] {
        return simulatedCut = moves++ == stopAfter;
    };
    bool ok = true;
    for (auto& i : items) {
        std::string live = J.dir + "/" + i.second;
        if (cut())
            return false;
        if (i.first && !moveTo(live, u + "old/" + i.second)) {
            ok = false;
            break;
        }
        if (cut())
            return false;
        if (!moveTo(u + "new/" + i.second, live)) {
            ok = false;
            break;
        }
    }
    if (cut())
        return false;
    if (!ok && !rollback(J.dir, items))
        return false; // the journal stays: the next start tries again
    return wipe(u + "journal") && ok;
}

UpdateResult runUpdate(const UpdateJob& J, const UpdateHooks& h, std::string& err) {
    const std::string u = J.dir + "/.update/";
    err.clear();
    auto fail = [&](const std::string& e) {
        err = e;
        logf("update failed: %s", e.c_str());
        return UpdateResult::Failed;
    };
    h.status("Suche nach Updates ...");
    std::string sums;
    Release r;
    if (!h.get(J.url + "/latest/download/SHA256SUMS.txt", sums, 1 << 16, false))
        return UpdateResult::Offline;
    if (!parseSums(sums, J.suffix, r)) {
        logf("update: no package for this system in the newest release");
        return UpdateResult::UpToDate;
    }
    logf("installed %s, newest %s", J.current.c_str(), r.version.c_str());
    if (compareVersions(r.version, J.current) <= 0)
        return UpdateResult::UpToDate;
    std::string skip;
    if (readFile(u + "skip", skip) && skip == r.sha) { // did not start on this computer; wait for the next release
        logf("update: %s is on the skip list", r.version.c_str());
        return UpdateResult::UpToDate;
    }
    for (int i = 0; inUse(J.dir + "/" + J.game); i++) { // a virus scanner may hold the file for a moment, a running game stays
        if (i == 30) {
            logf("update: %s is in use", J.game.c_str());
            return UpdateResult::GameRunning;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    makeDirs(J.dir + "/.update");
    if (!putFile(J.dir + "/.update.test", "", false) || !wipe(J.dir + "/.update.test") || !putFile(u + "test", "", false) ||
        !wipe(u + "test")) {
        logf("update: %s is not writable", J.dir.c_str());
        return UpdateResult::NotWritable;
    }
    h.status("Lade Version " + r.version + " ...");
    std::string pkg;
    if (!h.get(J.url + "/download/v" + r.version + "/" + r.file, pkg, (size_t)512 << 20, true))
        return fail("Download abgebrochen");
    h.status("Prüfe Version " + r.version + " ...");
    if (sha256(pkg) != r.sha)
        return fail("Prüfsumme stimmt nicht");
    std::vector<PackEntry> files;
    if (!unpack(pkg, files, err))
        return fail(err);
    auto has = [&](const std::string& n) {
        return std::any_of(files.begin(), files.end(), [&](const PackEntry& f) { return f.name == n; });
    };
    if (!has(J.game) || !has(J.launcher) || !has("data/shaders/common.glsl"))
        return fail("Paket unvollständig");
    if (!wipe(u + "new"))
        return fail("Ordner .update ist blockiert");
    for (auto& f : files)
        if (!putFile(u + "new/" + f.name, f.data, f.exec))
            return fail("Kein Platz auf dem Datenträger?");
    for (auto& n : {J.game, J.launcher})
        if (h.versionOf(u + "new/" + n) != r.version) {
            putFile(u + "skip", r.sha, false);
            wipe(u + "new");
            return fail("Version " + r.version + " startet auf diesem PC nicht");
        }
    if (!h.commit()) {
        wipe(u + "new");
        return UpdateResult::Skipped;
    }
    h.status("Installiere Version " + r.version + " ...");
    bool cut = false;
    bool ok = swapIn(J, files, h.testStopAfter, cut);
    if (cut)
        return UpdateResult::Failed;
    if (!exists(u + "journal"))
        wipe(u + "new");
    if (!ok)
        return fail("Dateien sind blockiert, alte Version wiederhergestellt");
    wipe(u + "skip");
    logf("updated to %s", r.version.c_str());
    return UpdateResult::Updated;
}
} // namespace tl
