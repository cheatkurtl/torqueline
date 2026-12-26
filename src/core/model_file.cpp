#include "model_file.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include "launcher/update.h"
#include "util.h"

namespace tl {
static const size_t MAX_TRIS = 3000000, MAX_PIXELS = (size_t)8192 * 8192;

// ------------------------------------------------------------------------------------------------ PNG
static uint32_t be32(const uint8_t* p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

static bool png(const std::string& f, Image& o) {
    const uint8_t* d = (const uint8_t*)f.data();
    size_t n = f.size(), p = 8;
    int w = 0, h = 0, bits = 0, type = 0;
    std::string z;
    std::vector<uint8_t> pal, tr;
    while (p + 12 <= n) {
        size_t len = be32(d + p);
        if (len > n - p - 12)
            return false;
        const uint8_t* c = d + p + 8;
        std::string id = f.substr(p + 4, 4);
        if (id == "IHDR") {
            if (len < 13)
                return false;
            uint32_t ww = be32(c), hh = be32(c + 4);
            if (!ww || !hh || ww > 16384 || hh > 16384 || (size_t)ww * hh > MAX_PIXELS || c[12]) // interlaced: not supported
                return false;
            w = (int)ww;
            h = (int)hh;
            bits = c[8];
            type = c[9];
        } else if (id == "PLTE")
            pal.assign(c, c + len);
        else if (id == "tRNS")
            tr.assign(c, c + len);
        else if (id == "IDAT")
            z.append((const char*)c, len);
        else if (id == "IEND")
            break;
        p += len + 12;
    }
    int ch = type == 0 || type == 3 ? 1 : type == 2 ? 3 : type == 4 ? 2 : type == 6 ? 4 : 0;
    bool okBits = bits == 8 || (bits == 16 && type != 3) || ((bits == 1 || bits == 2 || bits == 4) && ch == 1);
    if (!w || !ch || !okBits || z.size() < 6)
        return false;
    size_t row = ((size_t)w * ch * bits + 7) / 8, bpp = std::max(1, ch * bits / 8);
    std::string raw;
    if (!inflateRaw((const uint8_t*)z.data() + 2, z.size() - 2, raw, (row + 1) * h) || raw.size() < (row + 1) * h)
        return false;
    o.w = w;
    o.h = h;
    o.px.assign((size_t)w * h * 4, 255);
    std::vector<uint8_t> prev(row), cur(row);
    for (int y = 0; y < h; y++) {
        const uint8_t* s = (const uint8_t*)raw.data() + (row + 1) * y;
        int ft = *s++;
        if (ft > 4)
            return false;
        for (size_t x = 0; x < row; x++) {
            int a = x >= bpp ? cur[x - bpp] : 0, b = prev[x], c = x >= bpp ? prev[x - bpp] : 0, add = 0;
            if (ft == 1)
                add = a;
            else if (ft == 2)
                add = b;
            else if (ft == 3)
                add = (a + b) / 2;
            else if (ft == 4) {
                int q = a + b - c, pa = std::abs(q - a), pb = std::abs(q - b), pc = std::abs(q - c);
                add = pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
            }
            cur[x] = (uint8_t)(s[x] + add);
        }
        uint8_t* t = &o.px[(size_t)w * 4 * y];
        for (int x = 0; x < w; x++, t += 4) {
            int v[4];
            for (int k = 0; k < ch; k++) {
                size_t i = (size_t)x * ch + k;
                v[k] = bits == 8 ? cur[i] : bits == 16 ? cur[i * 2] : cur[i * bits / 8] >> (8 - bits - i * bits % 8) & ((1 << bits) - 1);
            }
            if (type == 3) {
                size_t i = (size_t)v[0];
                for (int k = 0; k < 3; k++)
                    t[k] = i * 3 + 2 < pal.size() ? pal[i * 3 + k] : 0;
                t[3] = i < tr.size() ? tr[i] : 255;
            } else {
                int g = bits < 8 ? v[0] * 255 / ((1 << bits) - 1) : v[0];
                t[0] = (uint8_t)g;
                t[1] = (uint8_t)(ch > 2 ? v[1] : g);
                t[2] = (uint8_t)(ch > 2 ? v[2] : g);
                t[3] = (uint8_t)(ch == 2 ? v[1] : ch == 4 ? v[3] : 255);
            }
        }
        std::swap(prev, cur);
    }
    return true;
}

// ------------------------------------------------------------------------------------------------ JPEG (baseline and progressive)
namespace {
struct Jpg {
    struct Huff {
        uint8_t count[17] = {}, val[256] = {};
        bool ok = false;
    };

    struct Comp {
        int id = 0, h = 1, v = 1, q = 0, bw = 0, bh = 0, dc = 0, td = 0, ta = 0; // bw, bh: stored blocks
        std::vector<int16_t> c;
    };

    const uint8_t* d;
    size_t n, p = 0;
    uint32_t acc = 0;
    int bits = 0, eob = 0;
    Huff hf[2][4];
    uint16_t qt[4][64] = {};
    std::vector<Comp> comp;
    int w = 0, h = 0, hm = 1, vm = 1, restart = 0, adobe = -1;
    bool prog = false;

    int bit() {
        if (!bits) {
            int b = 0;
            if (p < n) {
                b = d[p];
                if (b != 0xff)
                    p++;
                else if (p + 1 < n && d[p + 1] == 0)
                    p += 2;
                else
                    b = 0; // marker: feed zeros
            }
            acc = (uint32_t)b;
            bits = 8;
        }
        return acc >> --bits & 1;
    }

    int get(int k) {
        int v = 0;
        while (k--)
            v = v << 1 | bit();
        return v;
    }

    int ext(int k) {
        if (!k)
            return 0;
        int v = get(k);
        return v < 1 << (k - 1) ? v - (1 << k) + 1 : v;
    }

    int sym(const Huff& t) {
        int code = 0, first = 0, idx = 0;
        for (int l = 1; l <= 16; l++) {
            code |= bit();
            int c = t.count[l];
            if (code - first < c)
                return t.val[idx + code - first];
            idx += c;
            first = (first + c) << 1;
            code <<= 1;
        }
        return -1;
    }

    static const uint8_t* zz() {
        static const uint8_t z[64] = {0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,  12, 19, 26, 33, 40, 48,
                                      41, 34, 27, 20, 13, 6,  7,  14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23,
                                      30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};
        return z;
    }

    bool block(Comp& c, int16_t* b, int ss, int se, int ah, int al) {
        const uint8_t* z = zz();
        const Huff& A = hf[1][c.ta];
        if (ss == 0) {
            if (ah)
                b[0] = (int16_t)(b[0] | bit() << al);
            else {
                int t = sym(hf[0][c.td]);
                if (t < 0 || t > 15)
                    return false;
                c.dc = clampi(c.dc + ext(t));
                b[0] = (int16_t)clampi(c.dc * (1 << al));
            }
            if (prog)
                return true;
            ss = 1;
        }
        if (!ah) {
            if (eob) {
                eob--;
                return true;
            }
            for (int k = ss; k <= se; k++) {
                int rs = sym(A);
                if (rs < 0)
                    return false;
                int r = rs >> 4, s = rs & 15;
                if (!s) {
                    if (r == 15) {
                        k += 15;
                        continue;
                    }
                    if (prog)
                        eob = (1 << r) - 1 + get(r);
                    break;
                }
                k += r;
                if (k > 63)
                    return false;
                b[z[k]] = (int16_t)clampi(ext(s) * (1 << al));
            }
            return true;
        }
        int one = 1 << al, k = ss; // refinement of coefficients already sent
        auto refine = [&](int16_t& x) {
            if (bit() && !(x & one))
                x = (int16_t)(x + (x > 0 ? one : -one));
        };
        if (!eob)
            for (; k <= se; k++) {
                int rs = sym(A);
                if (rs < 0)
                    return false;
                int r = rs >> 4, s = rs & 15, val = 0;
                if (s)
                    val = bit() ? one : -one;
                else if (r < 15) {
                    eob = (1 << r) + get(r);
                    break;
                }
                for (; k <= se; k++) {
                    int16_t& x = b[z[k]];
                    if (x)
                        refine(x);
                    else if (r-- == 0) {
                        x = (int16_t)val;
                        break;
                    }
                }
            }
        if (eob) {
            for (; k <= se; k++)
                if (b[z[k]])
                    refine(b[z[k]]);
            eob--;
        }
        return true;
    }

    static int clampi(int v) { return std::clamp(v, -32768, 32767); }

    bool scan(const uint8_t* s, size_t len) {
        if (len < 1 || comp.empty())
            return false;
        int cnt = s[0];
        if (cnt < 1 || cnt > (int)comp.size() || len < (size_t)4 + cnt * 2)
            return false;
        std::vector<Comp*> cs;
        for (int i = 0; i < cnt; i++) {
            Comp* f = nullptr;
            for (auto& c : comp)
                if (c.id == s[1 + i * 2])
                    f = &c;
            if (!f)
                return false;
            f->td = s[2 + i * 2] >> 4 & 3;
            f->ta = s[2 + i * 2] & 3;
            cs.push_back(f);
        }
        const uint8_t* t = s + 1 + cnt * 2;
        int ss = t[0], se = t[1], ah = t[2] >> 4, al = t[2] & 15;
        if (!prog) {
            ss = 0;
            se = 63;
            ah = al = 0;
        }
        if (ss > se || se > 63 || al > 13 || (prog && ss == 0 && se != 0) || (ss && cnt != 1))
            return false;
        bits = eob = 0;
        for (auto& c : comp)
            c.dc = 0;
        int mx = (w + 8 * hm - 1) / (8 * hm), my = (h + 8 * vm - 1) / (8 * vm);
        const bool single = cnt == 1;
        if (single) {
            mx = ((w * cs[0]->h + hm - 1) / hm + 7) / 8;
            my = ((h * cs[0]->v + vm - 1) / vm + 7) / 8;
        }
        int left = restart;
        for (int y = 0; y < my; y++)
            for (int x = 0; x < mx; x++) {
                if (restart && !left--) {
                    bits = eob = 0;
                    while (p + 1 < n && !(d[p] == 0xff && d[p + 1] >= 0xd0 && d[p + 1] <= 0xd7)) {
                        if (d[p] == 0xff && d[p + 1] != 0 && d[p + 1] != 0xff)
                            return true;
                        p++;
                    }
                    p += 2;
                    for (auto& c : comp)
                        c.dc = 0;
                    left = restart - 1;
                }
                for (Comp* c : cs)
                    for (int v = 0; v < (single ? 1 : c->v); v++)
                        for (int u = 0; u < (single ? 1 : c->h); u++) {
                            size_t bx = (size_t)(single ? x : x * c->h + u), by = (size_t)(single ? y : y * c->v + v);
                            if (bx >= (size_t)c->bw || by >= (size_t)c->bh)
                                return false;
                            if (!block(*c, &c->c[(by * c->bw + bx) * 64], ss, se, ah, al))
                                return false;
                        }
            }
        bits = 0;
        return true;
    }

    static void idct(const int16_t* in, const uint16_t* q, uint8_t* out, size_t stride) {
        static const std::array<float, 64> T = [] {
            std::array<float, 64> t{};
            for (int x = 0; x < 8; x++)
                for (int u = 0; u < 8; u++)
                    t[(size_t)(x * 8 + u)] = (float)((u ? .5 : .35355339059) * std::cos((2 * x + 1) * u * 3.14159265358979 / 16));
            return t;
        }();
        float a[64], b[64];
        for (int i = 0; i < 64; i++)
            a[i] = (float)in[i] * q[i];
        for (int y = 0; y < 8; y++)
            for (int x = 0; x < 8; x++) {
                float s = 0;
                for (int u = 0; u < 8; u++)
                    s += a[y * 8 + u] * T[(size_t)(x * 8 + u)];
                b[y * 8 + x] = s;
            }
        for (int x = 0; x < 8; x++)
            for (int y = 0; y < 8; y++) {
                float s = 128.5f;
                for (int u = 0; u < 8; u++)
                    s += b[u * 8 + x] * T[(size_t)(y * 8 + u)];
                out[(size_t)y * stride + x] = (uint8_t)clampf(s, 0, 255);
            }
    }

    bool decode(Image& o) {
        p = 2;
        bool any = false;
        while (p + 4 <= n) {
            if (d[p] != 0xff) {
                p++;
                continue;
            }
            int m = d[p + 1];
            if (m == 0xff) {
                p++;
                continue;
            }
            if (m == 0 || (m >= 0xd0 && m <= 0xd8) || m == 1) {
                p += 2;
                continue;
            }
            if (m == 0xd9)
                break;
            size_t len = (size_t)d[p + 2] << 8 | d[p + 3];
            if (len < 2 || p + 2 + len > n)
                break;
            const uint8_t *s = d + p + 4, *e = d + p + 2 + len;
            p += 2 + len;
            if (m == 0xdb)
                while (s < e) {
                    int pq = *s >> 4, tq = *s & 3;
                    s++;
                    if (e - s < (pq ? 128 : 64))
                        return false;
                    for (int i = 0; i < 64; i++, s += pq ? 2 : 1)
                        qt[tq][zz()[i]] = (uint16_t)(pq ? s[0] << 8 | s[1] : s[0]);
                }
            else if (m == 0xc4)
                while (e - s >= 17) {
                    Huff& t = hf[*s >> 4 & 1][*s & 3];
                    int sum = 0;
                    for (int i = 1; i <= 16; i++)
                        sum += t.count[i] = s[i];
                    s += 17;
                    if (sum > 256 || e - s < sum)
                        return false;
                    memcpy(t.val, s, (size_t)sum);
                    s += sum;
                }
            else if (m == 0xc0 || m == 0xc1 || m == 0xc2) {
                if (e - s < 6 || !comp.empty() || s[0] != 8)
                    return false;
                prog = m == 0xc2;
                h = s[1] << 8 | s[2];
                w = s[3] << 8 | s[4];
                int c = s[5];
                if (!w || !h || w > 16384 || h > 16384 || (size_t)w * h > MAX_PIXELS || (c != 1 && c != 3 && c != 4) || e - s < 6 + c * 3)
                    return false;
                for (int i = 0; i < c; i++) {
                    Comp k;
                    k.id = s[6 + i * 3];
                    k.h = s[7 + i * 3] >> 4;
                    k.v = s[7 + i * 3] & 15;
                    k.q = s[8 + i * 3] & 3;
                    if (k.h < 1 || k.h > 4 || k.v < 1 || k.v > 4)
                        return false;
                    hm = std::max(hm, k.h);
                    vm = std::max(vm, k.v);
                    comp.push_back(k);
                }
                for (auto& k : comp) {
                    k.bw = (w + 8 * hm - 1) / (8 * hm) * k.h;
                    k.bh = (h + 8 * vm - 1) / (8 * vm) * k.v;
                    k.c.assign((size_t)k.bw * k.bh * 64, 0);
                }
            } else if (m == 0xdd && e - s >= 2)
                restart = s[0] << 8 | s[1];
            else if (m == 0xee && e - s >= 12 && !memcmp(s, "Adobe", 5))
                adobe = s[11];
            else if (m == 0xda) {
                if (!scan(s, (size_t)(e - s)))
                    return false;
                any = true;
            } else if (m == 0xc3 || (m >= 0xc5 && m <= 0xcf && m != 0xc8 && m != 0xcc))
                return false; // lossless, arithmetic: not supported
        }
        if (!any)
            return false;
        std::vector<std::vector<uint8_t>> pl;
        for (auto& c : comp) {
            std::vector<uint8_t> t((size_t)c.bw * c.bh * 64);
            for (int y = 0; y < c.bh; y++)
                for (int x = 0; x < c.bw; x++)
                    idct(&c.c[((size_t)y * c.bw + x) * 64], qt[c.q], &t[(size_t)y * 8 * c.bw * 8 + (size_t)x * 8], (size_t)c.bw * 8);
            pl.push_back(std::move(t));
            c.c = {};
        }
        o.w = w;
        o.h = h;
        o.px.resize((size_t)w * h * 4);
        auto u8 = [](float f) { return (uint8_t)clampf(f + .5f, 0, 255); };
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                float v[4] = {0, 128, 128, 255};
                for (size_t i = 0; i < comp.size(); i++)
                    v[i] = pl[i][(size_t)(y * comp[i].v / vm) * comp[i].bw * 8 + (size_t)(x * comp[i].h / hm)];
                uint8_t* t = &o.px[((size_t)y * w + x) * 4];
                float r = v[0] + 1.402f * (v[2] - 128), g = v[0] - .344136f * (v[1] - 128) - .714136f * (v[2] - 128),
                      b = v[0] + 1.772f * (v[1] - 128);
                if (comp.size() >= 3 && (adobe == 0)) {
                    r = v[0];
                    g = v[1];
                    b = v[2];
                }
                if (comp.size() == 4) { // CMYK is stored inverted
                    r *= v[3] / 255;
                    g *= v[3] / 255;
                    b *= v[3] / 255;
                }
                t[0] = u8(r);
                t[1] = u8(g);
                t[2] = u8(b);
                t[3] = 255;
            }
        return true;
    }
};
} // namespace

bool decodeImage(const std::string& f, Image& o) {
    if (f.size() > 24 && !f.compare(0, 4, "\x89PNG"))
        return png(f, o);
    if (f.size() > 24 && (uint8_t)f[0] == 0xff && (uint8_t)f[1] == 0xd8) {
        Jpg j;
        j.d = (const uint8_t*)f.data();
        j.n = f.size();
        return j.decode(o);
    }
    return false;
}

Image resized(const Image& s, int w, int h) { // box filter down, nearest up
    Image o;
    o.w = w;
    o.h = h;
    o.px.resize((size_t)w * h * 4);
    if (s.px.empty())
        return o;
    for (int y = 0; y < h; y++) {
        int y0 = (int)((int64_t)y * s.h / h), y1 = std::max(y0 + 1, (int)((int64_t)(y + 1) * s.h / h));
        for (int x = 0; x < w; x++) {
            int x0 = (int)((int64_t)x * s.w / w), x1 = std::max(x0 + 1, (int)((int64_t)(x + 1) * s.w / w));
            uint32_t a[4] = {}, n = 0;
            for (int j = y0; j < y1; j++)
                for (int i = x0; i < x1; i++, n++)
                    for (int k = 0; k < 4; k++)
                        a[k] += s.px[((size_t)j * s.w + i) * 4 + k];
            for (int k = 0; k < 4; k++)
                o.px[((size_t)y * w + x) * 4 + k] = (uint8_t)(a[k] / n);
        }
    }
    return o;
}

// ------------------------------------------------------------------------------------------------ JSON
namespace {
struct Js {
    enum Type { Null, Bool, Num, Str, Arr, Obj } t = Null;
    double num = 0;
    std::string str;
    std::vector<Js> arr;
    std::map<std::string, Js> obj;

    const Js& operator[](const char* k) const {
        static const Js none;
        auto i = obj.find(k);
        return i == obj.end() ? none : i->second;
    }

    const Js& at(size_t i) const {
        static const Js none;
        return i < arr.size() ? arr[i] : none;
    }

    int integer(int def = -1) const { return t == Num && num >= -1 && num < 2e9 ? (int)num : def; }

    float real(float def) const { return t == Num && std::isfinite(num) && std::fabs(num) < 1e9 ? (float)num : def; }
};

struct JsParser {
    const std::string& s;
    size_t p = 0;

    void ws() {
        while (p < s.size() && strchr(" \t\r\n", s[p]) && s[p])
            p++;
    }

    bool string(std::string& o) {
        for (p++; p < s.size() && s[p] != '"'; p++) {
            if (s[p] != '\\') {
                o += s[p];
                continue;
            }
            if (++p >= s.size())
                return false;
            char c = s[p];
            if (c == 'u') {
                if (p + 4 >= s.size())
                    return false;
                unsigned v = (unsigned)strtoul(s.substr(p + 1, 4).c_str(), nullptr, 16);
                p += 4;
                if (v < 128)
                    o += (char)v;
                else if (v < 2048) {
                    o += (char)(0xc0 | v >> 6);
                    o += (char)(0x80 | (v & 63));
                } else {
                    o += (char)(0xe0 | v >> 12);
                    o += (char)(0x80 | (v >> 6 & 63));
                    o += (char)(0x80 | (v & 63));
                }
            } else
                o += c == 'n' ? '\n' : c == 't' ? '\t' : c == 'r' ? '\r' : c == 'b' ? '\b' : c == 'f' ? '\f' : c;
        }
        return p < s.size() && ++p;
    }

    bool value(Js& o, int depth = 0) {
        ws();
        if (p >= s.size() || depth > 64)
            return false;
        char c = s[p];
        if (c == '"') {
            o.t = Js::Str;
            return string(o.str);
        }
        if (c == '{' || c == '[') {
            const char end = c == '{' ? '}' : ']';
            o.t = c == '{' ? Js::Obj : Js::Arr;
            p++;
            for (;;) {
                ws();
                if (p >= s.size())
                    return false;
                if (s[p] == end) {
                    p++;
                    return true;
                }
                if (s[p] == ',') {
                    p++;
                    continue;
                }
                if (c == '[') {
                    o.arr.emplace_back();
                    if (!value(o.arr.back(), depth + 1))
                        return false;
                } else {
                    std::string k;
                    if (s[p] != '"' || !string(k))
                        return false;
                    ws();
                    if (p >= s.size() || s[p++] != ':' || !value(o.obj[k], depth + 1))
                        return false;
                }
            }
        }
        for (const char* w : {"true", "false", "null"})
            if (!s.compare(p, strlen(w), w)) {
                p += strlen(w);
                o.t = *w == 'n' ? Js::Null : Js::Bool;
                o.num = *w == 't';
                return true;
            }
        size_t e = p;
        while (e < s.size() && strchr("+-.0123456789eE", s[e]) && s[e])
            e++;
        if (e == p || e - p > 60)
            return false;
        o.t = Js::Num;
        o.num = strtod(s.substr(p, e - p).c_str(), nullptr);
        p = e;
        return true;
    }
};
} // namespace

static std::string lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z')
            c += 32;
    return s;
}

static std::string folder(const std::string& path) {
    size_t s = path.find_last_of("/\\");
    return s == std::string::npos ? "." : path.substr(0, s);
}

// A file named inside a model may only point into the folder of that model.
static bool sideFile(const std::string& dir, std::string name, std::string& out) {
    std::string n;
    for (size_t i = 0; i < name.size(); i++)
        if (name[i] == '%' && i + 2 < name.size()) {
            n += (char)strtoul(name.substr(i + 1, 2).c_str(), nullptr, 16);
            i += 2;
        } else
            n += name[i] == '\\' ? '/' : name[i];
    if (n.empty() || n[0] == '/' || n.find("..") != std::string::npos || n.find(':') != std::string::npos ||
        n.find('\0') != std::string::npos)
        return false;
    if (readFile(dir + "/" + n, out))
        return true;
    size_t s = n.rfind('/'); // exporters often leave a stale folder in front
    return s != std::string::npos && readFile(dir + "/" + n.substr(s + 1), out);
}

static bool base64(const std::string& s, size_t p, std::string& o) {
    uint32_t a = 0;
    int n = 0;
    for (; p < s.size() && s[p] != '='; p++) {
        char c = s[p];
        int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
        if (v < 0)
            return false;
        a = a << 6 | (uint32_t)v;
        if ((n += 6) >= 8)
            o += (char)(a >> (n -= 8) & 255);
    }
    return true;
}

static bool uri(const std::string& dir, const std::string& u, std::string& out) {
    if (!u.compare(0, 5, "data:")) {
        size_t c = u.find("base64,");
        return c != std::string::npos && base64(u, c + 7, out);
    }
    return sideFile(dir, u, out);
}

// ------------------------------------------------------------------------------------------------ glTF
namespace {
struct Gltf {
    Js j;
    std::vector<std::string> buf;
    size_t total = 0;

    // Reads accessor `a` as `want` floats per element.
    bool floats(int a, int want, std::vector<float>& o) const {
        const Js& c = j["accessors"].at((size_t)a);
        if (a < 0 || c.t != Js::Obj)
            return false;
        std::string ty = c["type"].str;
        int nc = ty == "SCALAR" ? 1 : ty == "VEC2" ? 2 : ty == "VEC3" ? 3 : ty == "VEC4" ? 4 : 0, ct = c["componentType"].integer();
        int sz = ct == 5120 || ct == 5121 ? 1 : ct == 5122 || ct == 5123 ? 2 : ct == 5125 || ct == 5126 ? 4 : 0;
        int n = c["count"].integer(0);
        if (nc < want || !sz || n < 0 || (size_t)n > MAX_TRIS * 3 || c["sparse"].t == Js::Obj)
            return false;
        const Js& v = j["bufferViews"].at((size_t)c["bufferView"].integer(0));
        int b = v["buffer"].integer();
        if (c["bufferView"].integer() < 0 || v.t != Js::Obj || b < 0 || (size_t)b >= buf.size())
            return false;
        size_t off = (size_t)std::max(0, v["byteOffset"].integer(0)) + (size_t)std::max(0, c["byteOffset"].integer(0)),
               st = (size_t)std::max(0, v["byteStride"].integer(0)), el = (size_t)nc * sz;
        if (!st)
            st = el;
        if (n && (st > 4096 || off > buf[b].size() || (size_t)(n - 1) * st + el > buf[b].size() - off))
            return false;
        bool norm = c["normalized"].num != 0;
        o.resize((size_t)n * want);
        const uint8_t* p = (const uint8_t*)buf[b].data() + off;
        for (int i = 0; i < n; i++)
            for (int k = 0; k < want; k++) {
                const uint8_t* q = p + (size_t)i * st + (size_t)k * sz;
                float f = 0;
                if (ct == 5126)
                    memcpy(&f, q, 4);
                else if (ct == 5125) {
                    uint32_t x;
                    memcpy(&x, q, 4);
                    f = (float)x;
                } else if (ct == 5123 || ct == 5122) {
                    uint16_t x;
                    memcpy(&x, q, 2);
                    f = ct == 5123 ? x / (norm ? 65535.f : 1) : std::max(-1e9f, (int16_t)x / (norm ? 32767.f : 1));
                } else
                    f = ct == 5121 ? *q / (norm ? 255.f : 1) : (int8_t)*q / (norm ? 127.f : 1);
                o[(size_t)i * want + k] = std::isfinite(f) && std::fabs(f) < 1e7f ? f : 0;
            }
        return true;
    }

    bool indices(int a, std::vector<uint32_t>& o) const { // floats lose precision above 2^24, so read them separately
        const Js& c = j["accessors"].at((size_t)a);
        if (c["componentType"].integer() != 5125) {
            std::vector<float> f;
            if (!floats(a, 1, f))
                return false;
            o.assign(f.begin(), f.end());
            return true;
        }
        std::vector<float> chk;
        if (!floats(a, 1, chk)) // same bounds check
            return false;
        const Js& v = j["bufferViews"].at((size_t)c["bufferView"].integer(0));
        size_t off = (size_t)std::max(0, v["byteOffset"].integer(0)) + (size_t)std::max(0, c["byteOffset"].integer(0)),
               st = (size_t)std::max(0, v["byteStride"].integer(0));
        o.resize(chk.size());
        for (size_t i = 0; i < o.size(); i++)
            memcpy(&o[i], buf[(size_t)v["buffer"].integer()].data() + off + i * (st ? st : 4), 4);
        return true;
    }

    bool node(int id, const Mat4& up, const std::string& name, int depth, ModelFile& out) {
        const Js& n = j["nodes"].at((size_t)id);
        if (id < 0 || n.t != Js::Obj || depth > 64 || ++total > 200000)
            return true;
        Mat4 m;
        if (n["matrix"].arr.size() == 16)
            for (size_t i = 0; i < 16; i++)
                m.m[i] = n["matrix"].at(i).real(0);
        else {
            const Js &t = n["translation"], &r = n["rotation"], &s = n["scale"];
            Quat q;
            q.x = r.at(0).real(0);
            q.y = r.at(1).real(0);
            q.z = r.at(2).real(0);
            q.w = r.at(3).real(1);
            m = mat4(toMat3(normalize(q)), {t.at(0).real(0), t.at(1).real(0), t.at(2).real(0)},
                     {s.at(0).real(1), s.at(1).real(1), s.at(2).real(1)});
        }
        m = up * m;
        std::string nm = name + "/" + lower(n["name"].str);
        const Js& me = j["meshes"].at((size_t)std::max(0, n["mesh"].integer()));
        if (n["mesh"].integer() >= 0)
            for (auto& pr : me["primitives"].arr) {
                if (pr["mode"].integer(4) != 4)
                    continue;
                if (pr["extensions"]["KHR_draco_mesh_compression"].t == Js::Obj)
                    return false;
                ModelMesh o;
                o.name = nm + "/" + lower(me["name"].str);
                o.mat = pr["material"].integer();
                std::vector<float> p, nr, uv;
                const Js& at = pr["attributes"];
                if (!floats(at["POSITION"].integer(), 3, p))
                    continue;
                if (at["NORMAL"].t != Js::Num || !floats(at["NORMAL"].integer(), 3, nr) || nr.size() != p.size())
                    nr.clear();
                if (at["TEXCOORD_0"].t != Js::Num || !floats(at["TEXCOORD_0"].integer(), 2, uv) || uv.size() / 2 != p.size() / 3)
                    uv.clear();
                Vec3 c0{m.m[0], m.m[1], m.m[2]}, c1{m.m[4], m.m[5], m.m[6]}, c2{m.m[8], m.m[9], m.m[10]};
                Vec3 n0 = cross(c1, c2), n1 = cross(c2, c0), n2 = cross(c0, c1); // inverse transpose up to scale
                float det = dot(c0, n0);
                for (size_t i = 0; i < p.size() / 3; i++) {
                    ModelVtx v;
                    v.p = xform(m, {p[i * 3], p[i * 3 + 1], p[i * 3 + 2]});
                    if (!nr.empty())
                        v.n = normalize((n0 * nr[i * 3] + n1 * nr[i * 3 + 1] + n2 * nr[i * 3 + 2]) * (det < 0 ? -1.f : 1.f));
                    if (!uv.empty()) {
                        v.u = uv[i * 2];
                        v.v = uv[i * 2 + 1];
                    }
                    o.v.push_back(v);
                }
                if (pr["indices"].t == Js::Num) {
                    if (!indices(pr["indices"].integer(), o.i))
                        continue;
                } else
                    for (uint32_t i = 0; i < o.v.size(); i++)
                        o.i.push_back(i);
                o.i.resize(o.i.size() / 3 * 3);
                bool ok = !o.i.empty();
                for (uint32_t i : o.i)
                    ok &= i < o.v.size();
                if (ok) {
                    if (nr.empty())
                        o.v[0].n = {0, 0, 0};
                    for (auto& v : o.v)
                        if (nr.empty())
                            v.n = {0, 0, 0};
                    out.mesh.push_back(std::move(o));
                    if (out.tris() > MAX_TRIS)
                        return false;
                }
            }
        for (auto& c : n["children"].arr)
            if (!node(c.integer(), m, nm, depth + 1, out))
                return false;
        return true;
    }
};
} // namespace

static bool gltf(const std::string& path, const std::string& f, ModelFile& out, std::string& err) {
    Gltf g;
    const std::string dir = folder(path);
    std::string text, bin;
    err = "Datei beschädigt";
    if (!f.compare(0, 4, "glTF")) {
        size_t p = 12;
        while (p + 8 <= f.size()) {
            uint32_t len, type;
            memcpy(&len, f.data() + p, 4);
            memcpy(&type, f.data() + p + 4, 4);
            if (len > f.size() - p - 8)
                return false;
            if (type == 0x4e4f534a)
                text = f.substr(p + 8, len);
            else if (type == 0x004e4942 && bin.empty())
                bin = f.substr(p + 8, len);
            p += 8 + (size_t)len;
        }
    } else
        text = f;
    JsParser jp{text};
    if (!jp.value(g.j) || g.j.t != Js::Obj)
        return false;
    for (auto& e : g.j["extensionsRequired"].arr)
        if (e.str == "KHR_draco_mesh_compression" || e.str == "EXT_meshopt_compression") {
            err = "Modell ist komprimiert (Draco/Meshopt): bitte ohne Kompression exportieren";
            return false;
        }
    for (auto& b : g.j["buffers"].arr) {
        std::string d;
        if (b["uri"].t == Js::Str) {
            if (!uri(dir, b["uri"].str, d)) {
                err = "Zusatzdatei fehlt: " + b["uri"].str.substr(0, 60);
                return false;
            }
        } else
            d = bin;
        g.buf.push_back(std::move(d));
    }
    std::vector<Image> img;
    std::vector<int> used; // glTF image -> out.image
    const auto& imgs = g.j["images"].arr;
    auto load = [&](int i, Image& o) {
        const Js& m = g.j["images"].at((size_t)i);
        std::string d;
        if (m["uri"].t == Js::Str) {
            if (!uri(dir, m["uri"].str, d))
                return false;
        } else {
            const Js& v = g.j["bufferViews"].at((size_t)std::max(0, m["bufferView"].integer()));
            int b = v["buffer"].integer();
            if (m["bufferView"].integer() < 0 || b < 0 || (size_t)b >= g.buf.size())
                return false;
            size_t off = (size_t)std::max(0, v["byteOffset"].integer(0)), len = (size_t)std::max(0, v["byteLength"].integer(0));
            if (off > g.buf[(size_t)b].size() || len > g.buf[(size_t)b].size() - off)
                return false;
            d = g.buf[(size_t)b].substr(off, len);
        }
        return decodeImage(d, o);
    };
    auto source = [&](const Js& t) {
        int i = t["index"].integer();
        int s = i < 0 ? -1 : g.j["textures"].at((size_t)i)["source"].integer();
        return s >= 0 && (size_t)s < imgs.size() ? s : -1;
    };
    used.assign(imgs.size(), -1);
    for (auto& m : g.j["materials"].arr) {
        ModelMat o;
        const Js &p = m["pbrMetallicRoughness"], &sg = m["extensions"]["KHR_materials_pbrSpecularGlossiness"];
        const Js& c = sg.t == Js::Obj ? sg["diffuseFactor"] : p["baseColorFactor"];
        o.color = {c.at(0).real(1), c.at(1).real(1), c.at(2).real(1)};
        o.alpha = c.at(3).real(1);
        o.rough = sg.t == Js::Obj ? 1 - sg["glossinessFactor"].real(1) * .7f : p["roughnessFactor"].real(1);
        o.metal = sg.t == Js::Obj ? 0 : p["metallicFactor"].real(1);
        int mr = source(p["metallicRoughnessTexture"]);
        if (mr >= 0) { // one average per material is enough for the engine's lighting
            Image t;
            if (load(mr, t)) {
                double r = 0, b = 0;
                for (size_t i = 0; i < t.px.size(); i += 4) {
                    r += t.px[i + 1];
                    b += t.px[i + 2];
                }
                o.rough *= (float)(r / (t.px.size() / 4) / 255);
                o.metal *= (float)(b / (t.px.size() / 4) / 255);
            } else
                o.metal = 0;
        }
        const Js& e = m["emissiveFactor"];
        o.emis = std::max({e.at(0).real(0), e.at(1).real(0), e.at(2).real(0)}) > .5f && source(m["emissiveTexture"]) < 0 ? .3f : 0;
        o.cut = m["alphaMode"].str == "MASK" || m["alphaMode"].str == "BLEND";
        int s = source(sg.t == Js::Obj ? sg["diffuseTexture"] : p["baseColorTexture"]);
        if (s >= 0) {
            if (used[(size_t)s] == -1) {
                Image t;
                used[(size_t)s] = -2;
                if (load(s, t)) {
                    used[(size_t)s] = (int)out.image.size();
                    out.image.push_back(std::move(t));
                } else
                    logf("%s: picture %d not readable", path.c_str(), s);
            }
            o.image = std::max(-1, used[(size_t)s]);
        }
        out.mat.push_back(o);
    }
    err = "Modell zu groß oder komprimiert";
    const Js& sc = g.j["scenes"].at((size_t)std::max(0, g.j["scene"].integer(0)));
    if (sc.t == Js::Obj) {
        for (auto& r : sc["nodes"].arr)
            if (!g.node(r.integer(), {}, "", 0, out))
                return false;
    } else
        for (size_t i = 0; i < g.j["nodes"].arr.size(); i++)
            if (!g.node((int)i, {}, "", 0, out))
                return false;
    return true;
}

// ------------------------------------------------------------------------------------------------ OBJ
static bool obj(const std::string& path, const std::string& f, ModelFile& out, std::string& err) {
    const std::string dir = folder(path);
    std::map<std::string, int> mats, pics;
    std::vector<Vec3> P, N;
    std::vector<Vec2> T;
    ModelMesh cur;
    std::map<std::array<int, 3>, uint32_t> seen;
    std::string name;
    size_t tris = 0;
    auto flush = [&] {
        std::string n = cur.name;
        int m = cur.mat;
        if (!cur.i.empty())
            out.mesh.push_back(std::move(cur));
        cur = ModelMesh{};
        cur.name = n;
        cur.mat = m;
        seen.clear();
    };
    auto rest = [](const std::string& l, size_t p) {
        size_t a = l.find_first_not_of(" \t", p), b = l.find_last_not_of(" \t\r");
        return a == std::string::npos || b < a ? std::string() : l.substr(a, b - a + 1);
    };
    auto lines = [](const std::string& s, auto fn) {
        for (size_t p = 0; p < s.size();) {
            size_t e = s.find('\n', p);
            if (e == std::string::npos)
                e = s.size();
            if (!fn(s.substr(p, e - p)))
                return false;
            p = e + 1;
        }
        return true;
    };
    auto nums = [](const char* s, float* v, int n) {
        for (int i = 0; i < n; i++) {
            char* e;
            float x = strtof(s, &e);
            if (e == s)
                return;
            v[i] = std::isfinite(x) && std::fabs(x) < 1e7f ? x : 0;
            s = e;
        }
    };
    auto mtl = [&](const std::string& file) {
        std::string s;
        if (!sideFile(dir, file, s))
            return;
        ModelMat* m = nullptr;
        lines(s, [&](const std::string& l0) {
            std::string l = rest(l0, 0);
            float v[3] = {.6f, .6f, .6f};
            if (!l.compare(0, 7, "newmtl ")) {
                mats[rest(l, 7)] = (int)out.mat.size();
                out.mat.emplace_back();
                m = &out.mat.back();
            } else if (!m)
                return true;
            else if (!l.compare(0, 3, "Kd ")) {
                nums(l.c_str() + 3, v, 3);
                m->color = {v[0], v[1], v[2]};
            } else if (!l.compare(0, 3, "Pr "))
                nums(l.c_str() + 3, &m->rough, 1);
            else if (!l.compare(0, 3, "Pm "))
                nums(l.c_str() + 3, &m->metal, 1);
            else if (!l.compare(0, 3, "Ns ")) {
                nums(l.c_str() + 3, v, 1);
                m->rough = std::sqrt(2 / (std::max(0.f, v[0]) + 2));
            } else if (!l.compare(0, 2, "d "))
                nums(l.c_str() + 2, &m->alpha, 1);
            else if (!l.compare(0, 7, "map_Kd ")) {
                std::string p = rest(l, 7);
                if (p[0] == '-') // options such as "-s 1 1 1": the file is the last word
                    p = p.substr(p.rfind(' ') + 1);
                if (!pics.count(p)) {
                    std::string d;
                    Image im;
                    pics[p] = -1;
                    if (sideFile(dir, p, d) && decodeImage(d, im)) {
                        pics[p] = (int)out.image.size();
                        out.image.push_back(std::move(im));
                    } else
                        logf("%s: picture %s not readable", path.c_str(), p.c_str());
                }
                m->image = pics[p];
                if (m->image >= 0)
                    m->color = {1, 1, 1};
            }
            return true;
        });
    };
    bool ok = lines(f, [&](const std::string& l0) {
        std::string l = rest(l0, 0);
        float v[3] = {};
        if (!l.compare(0, 2, "v ")) {
            nums(l.c_str() + 2, v, 3);
            P.push_back({v[0], v[1], v[2]});
        } else if (!l.compare(0, 3, "vn ")) {
            nums(l.c_str() + 3, v, 3);
            N.push_back(normalize(Vec3{v[0], v[1], v[2]}));
        } else if (!l.compare(0, 3, "vt ")) {
            nums(l.c_str() + 3, v, 2);
            T.push_back({v[0], 1 - v[1]});
        } else if (!l.compare(0, 2, "o ") || !l.compare(0, 2, "g ")) {
            flush();
            cur.name = lower(rest(l, 2));
        } else if (!l.compare(0, 7, "usemtl ")) {
            flush();
            auto i = mats.find(rest(l, 7));
            cur.mat = i == mats.end() ? -1 : i->second;
        } else if (!l.compare(0, 7, "mtllib "))
            mtl(rest(l, 7));
        else if (!l.compare(0, 2, "f ")) {
            std::vector<uint32_t> face;
            const char* s = l.c_str() + 2;
            while (*s) {
                while (*s == ' ' || *s == '\t')
                    s++;
                std::array<int, 3> k{0, 0, 0};
                const char* s0 = s;
                for (size_t q = 0; q < 3; q++) {
                    char* e;
                    long x = strtol(s, &e, 10);
                    long lim = (long)(q == 0 ? P.size() : q == 1 ? T.size() : N.size());
                    if (e != s) {
                        x = x < 0 ? lim + x + 1 : x;
                        k[q] = x >= 1 && x <= lim ? (int)x : 0;
                    }
                    s = e;
                    if (*s != '/')
                        break;
                    s++;
                }
                if (s == s0)
                    break;
                if (!k[0])
                    return true;
                auto it = seen.find(k);
                if (it == seen.end()) {
                    ModelVtx x;
                    x.p = P[(size_t)k[0] - 1];
                    x.n = k[2] ? N[(size_t)k[2] - 1] : Vec3{0, 0, 0};
                    if (k[1]) {
                        x.u = T[(size_t)k[1] - 1].x;
                        x.v = T[(size_t)k[1] - 1].y;
                    }
                    it = seen.emplace(k, (uint32_t)cur.v.size()).first;
                    cur.v.push_back(x);
                }
                face.push_back(it->second);
            }
            for (size_t i = 2; i < face.size(); i++, tris++)
                for (uint32_t q : {face[0], face[i - 1], face[i]})
                    cur.i.push_back(q);
        }
        return tris <= MAX_TRIS;
    });
    flush();
    err = "Modell zu groß";
    return ok;
}

size_t ModelFile::tris() const {
    size_t n = 0;
    for (auto& m : mesh)
        n += m.i.size() / 3;
    return n;
}

bool loadModel(const std::string& path, ModelFile& out, std::string& err) {
    std::string f, ext = lower(path.substr(std::min(path.size(), path.rfind('.') + 1)));
    out = ModelFile{};
    if (!readFile(path, f)) {
        err = "Datei nicht lesbar";
        return false;
    }
    bool ok = ext == "obj" ? obj(path, f, out, err) : ext == "glb" || ext == "gltf" ? gltf(path, f, out, err) : (err = "Format unbekannt", false);
    if (!ok)
        return false;
    if (out.mesh.empty()) {
        err = "Datei enthält kein Modell";
        return false;
    }
    for (auto& m : out.mesh) { // missing normals: average of the faces
        if (m.mat >= (int)out.mat.size())
            m.mat = -1;
        std::vector<Vec3> s(m.v.size(), Vec3{0, 0, 0});
        for (size_t i = 0; i < m.i.size(); i += 3) {
            Vec3 a = m.v[m.i[i]].p, n = cross(m.v[m.i[i + 1]].p - a, m.v[m.i[i + 2]].p - a);
            for (size_t k = 0; k < 3; k++)
                s[m.i[i + k]] = s[m.i[i + k]] + n;
        }
        for (size_t i = 0; i < m.v.size(); i++)
            if (length2(m.v[i].n) < .25f)
                m.v[i].n = normalize(s[i]);
    }
    err.clear();
    return true;
}
} // namespace tl
