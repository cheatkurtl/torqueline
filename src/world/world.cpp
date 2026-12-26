#include "world.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>
#include <cstring>
#include <queue>
#include "core/jobs.h"
#include "core/util.h"

namespace tl {
float roadHalfWidth(int t) {
    static const float w[] = {0, 4.2f, 3.1f, 1.5f, 6.5f, 4.6f, 4.2f, 30.f};
    return w[t & 7];
}

static float edgeOf(int16_t v) { return v * (12.f / 32767.f); }

// ---------------------------------------------------------------- paths
PathPt Path::at(float s) const {
    if (pts.empty())
        return {};
    int n = (int)pts.size();
    if (closed) {
        s = std::fmod(s, len);
        if (s < 0)
            s += len;
    } else
        s = clampf(s, 0, len);
    float step = len / (closed ? n : n - 1);
    float f = s / step;
    int i = (int)f;
    float t = f - i;
    i %= n;
    int j = closed ? (i + 1) % n : std::min(i + 1, n - 1);
    PathPt a = pts[i];
    const PathPt& b = pts[j];
    a.p = lerp(a.p, b.p, t);
    a.dir = a.dir + (b.dir - a.dir) * t;
    float l = length(a.dir);
    if (l > 1e-4f)
        a.dir = a.dir * (1 / l);
    a.curv = lerpf(a.curv, b.curv, t);
    a.s = s;
    return a;
}

float Path::project(float x, float z, float& lat, int& hint) const { // local search around hint; hint < 0 scans everything
    int n = (int)pts.size();
    auto d2 = [&](int i) {
        float dx = pts[i].p.x - x, dz = pts[i].p.z - z;
        return dx * dx + dz * dz;
    };
    int best = 0;
    float bd = 1e30f;
    if (hint < 0) {
        for (int i = 0; i < n; i++)
            if (d2(i) < bd) {
                bd = d2(i);
                best = i;
            }
    } else
        for (int k = -12; k <= 25; k++) {
            int i = hint + k;
            if (closed)
                i = (i % n + n) % n;
            else if (i < 0 || i >= n)
                continue;
            if (d2(i) < bd) {
                bd = d2(i);
                best = i;
            }
        }
    hint = best;
    const PathPt& p = pts[best];
    float dx = x - p.p.x, dz = z - p.p.z;
    float along = dx * p.dir.x + dz * p.dir.y;
    lat = dx * p.dir.y - dz * p.dir.x; // + = left of travel
    float s = p.s + along;
    if (closed) {
        if (s < 0)
            s += len;
        if (s >= len)
            s -= len;
    }
    return s;
}

static void resample(std::vector<Vec3>& p, bool closed, float step, float& len) {
    std::vector<Vec3> o;
    std::vector<float> s{0};
    int n = (int)p.size(), m = closed ? n : n - 1;
    for (int i = 0; i < m; i++) {
        Vec3 d = p[(i + 1) % n] - p[i];
        s.push_back(s.back() + std::sqrt(d.x * d.x + d.z * d.z));
    }
    len = s.back();
    int c = std::max(4, (int)std::round(len / step));
    int k = 0;
    for (int i = 0; i < (closed ? c : c + 1); i++) {
        float t = len * i / c;
        while (k < m - 1 && s[k + 1] < t)
            k++;
        float u = (t - s[k]) / std::max(1e-5f, s[k + 1] - s[k]);
        o.push_back(lerp(p[k], p[(k + 1) % n], sat(u)));
    }
    p = o;
}

static std::vector<Vec3> catmull(const std::vector<Vec2>& c, bool closed) {
    std::vector<Vec3> o;
    int n = (int)c.size();
    int m = closed ? n : n - 1;
    auto g = [&](int i) {
        return closed ? c[(i % n + n) % n] : c[std::clamp(i, 0, n - 1)];
    };
    for (int i = 0; i < m; i++) {
        Vec2 a = g(i - 1), b = g(i), d = g(i + 1), e = g(i + 2);
        for (int k = 0; k < 24; k++) {
            float t = k / 24.f, t2 = t * t, t3 = t2 * t;
            Vec2 q = (b * 2 + (d - a) * t + (a * 2 - b * 5 + d * 4 - e) * t2 + (b * 3 - a - d * 3 + e) * t3) * .5f;
            o.push_back({q.x, 0, q.y});
        }
    }
    if (!closed)
        o.push_back({c.back().x, 0, c.back().y});
    return o;
}

void World::finishPath(Path& p, float smoothLen, float maxGrade) const {
    std::vector<Vec3> v;
    for (auto& q : p.pts)
        v.push_back(q.p);
    resample(v, p.closed, 2.f, p.len);
    int n = (int)v.size();
    auto id = [&](int i) {
        return p.closed ? (i % n + n) % n : std::clamp(i, 0, n - 1);
    };
    for (auto& q : v)
        q.y = std::max(height(q.x, q.z), WATER_Y + 2.2f);
    int w = std::max(1, (int)(smoothLen / 2));
    for (int it = 0; it < 3; it++) {
        std::vector<float> y(n);
        double sum = 0;
        for (int k = -w; k <= w; k++)
            sum += v[id(k)].y;
        for (int i = 0; i < n; i++) {
            y[i] = (float)(sum / (2 * w + 1));
            sum += v[id(i + w + 1)].y - v[id(i - w)].y;
        }
        for (int i = 0; i < n; i++)
            v[i].y = y[i];
    }
    float dy = maxGrade * p.len / n;
    for (int it = 0; it < 2; it++) {
        for (int i = 1; i < n * (p.closed ? 2 : 1); i++)
            v[id(i)].y = clampf(v[id(i)].y, v[id(i - 1)].y - dy, v[id(i - 1)].y + dy);
        for (int i = n * (p.closed ? 2 : 1) - 2; i >= 0; i--)
            v[id(i)].y = clampf(v[id(i)].y, v[id(i + 1)].y - dy, v[id(i + 1)].y + dy);
    }
    if (!p.closed || p.type == ROAD_TRAIL)
        for (int it = 0; it < 2; it++) { // junctions and own switchbacks: meet at the same height
            std::vector<float> dl(n);
            std::vector<char> fx(n, 0);
            float hw = roadHalfWidth(p.type);
            for (int i = 0; i < n; i++) {
                if (roadEdge(v[i].x, v[i].z) > -hw * .6f) {
                    fx[i] = 1;
                    dl[i] = height(v[i].x, v[i].z) - v[i].y;
                    continue;
                }
                for (int j = 0; j < i - 24; j++) {
                    float dx = v[i].x - v[j].x, dz = v[i].z - v[j].z;
                    if (dx * dx + dz * dz < (2 * hw + 5) * (2 * hw + 5) && !(p.closed && j + n - i < 24)) {
                        fx[i] = 1;
                        dl[i] = v[j].y - v[i].y;
                        break;
                    }
                }
            }
            int last = -1;
            for (int i = 0; i <= n; i++) {
                if (i < n && !fx[i])
                    continue;
                for (int k = last + 1; k < i; k++) {
                    auto fade = [](int d) {
                        return 1 - smooth(0, 110, (float)d);
                    };
                    if (last < 0 && i >= n)
                        dl[k] = 0;
                    else if (last < 0)
                        dl[k] = dl[i] * fade(i - k);
                    else if (i >= n)
                        dl[k] = dl[last] * fade(k - last);
                    else {
                        float t = smooth(0, 1, float(k - last) / (i - last));
                        dl[k] = lerpf(dl[last] * std::max(1 - t, fade(k - last)), 0, t) + dl[i] * t;
                    }
                }
                last = i;
            }
            for (int i = 0; i < n; i++)
                v[i].y += dl[i];
            for (int k = 0; k < 6; k++) {
                auto c = v;
                for (int i = 1; i + 1 < n; i++)
                    if (!fx[i])
                        v[i].y = (c[i - 1].y + c[i].y * 2 + c[i + 1].y) * .25f;
            }
        }
    p.pts.assign(n, {});
    for (int i = 0; i < n; i++) {
        PathPt& q = p.pts[i];
        q.p = v[i];
        Vec3 d = v[id(i + 1)] - v[id(i - 1)];
        q.dir = {d.x, d.z};
        q.dir = q.dir * (1 / std::max(1e-5f, length(q.dir)));
        q.s = p.len * i / (p.closed ? n : n - 1);
        q.type = p.type;
    }
    for (int i = 0; i < n; i++) {
        Vec2 a = p.pts[id(i - 2)].dir, b = p.pts[id(i + 2)].dir;
        float cr = b.x * a.y - b.y * a.x, st = 4 * p.len / n;
        p.pts[i].curv = std::atan2(cr, dot(a, b)) / st;
    }
    p.halfWidth = roadHalfWidth(p.type);
}

Path World::loop(const std::string& name, const std::vector<Vec2>& cp, Vec2 c, uint8_t type) const {
    Path p;
    p.name = name;
    p.closed = true;
    p.type = type;
    std::vector<Vec2> q;
    for (auto v : cp)
        q.push_back(v + c);
    for (auto& v : catmull(q, true)) {
        PathPt t;
        t.p = v;
        p.pts.push_back(t);
    }
    finishPath(p, type == ROAD_CIRCUIT ? 60.f : 30.f, .07f);
    return p;
}

// A* over a 16 m grid: roads prefer gentle grades, avoid water, and re-use existing roads.
Path World::route(const std::string& name, std::vector<Vec2> nodes, uint8_t type) const {
    const int N = 512;
    const float C = WSIZE / N;
    std::vector<float> h(N * N), used(N * N, 0.f);
    parallelFor(N, 16, [&](int a, int b) {
        for (int z = a; z < b; z++)
            for (int x = 0; x < N; x++)
                h[z * N + x] = H[(z * 8 + 4) * WN + x * 8 + 4];
    });
    for (int z = 0; z < N; z++)
        for (int x = 0; x < N; x++) {
            float e = edgeOf(road[((z * 8 + 4) * WN + x * 8 + 4) * 2 + 1]);
            int t = roadInfo[((z * 8 + 4) * WN + x * 8 + 4) * 4 + 2] / 32;
            used[z * N + x] = t >= ROAD_CIRCUIT ? (e > -11.8f ? 90.f : 0.f) : (e > -6 ? -.3f : 0.f);
        }
    float pen = type == ROAD_HIGHWAY ? 210.f : type == ROAD_GRAVEL ? 90.f : 34.f;
    std::vector<Vec2> out;
    Path p;
    p.name = name;
    p.type = type;
    for (size_t k = 0; k + 1 < nodes.size(); k++) {
        auto cell = [&](Vec2 v) {
            return std::clamp((int)((v.y + WHALF) / C), 1, N - 2) * N + std::clamp((int)((v.x + WHALF) / C), 1, N - 2);
        };
        int s = cell(nodes[k]), e = cell(nodes[k + 1]);
        std::vector<float> g(N * N, 1e30f);
        std::vector<int> from(N * N, -1);
        using QE = std::pair<float, int>;
        std::priority_queue<QE, std::vector<QE>, std::greater<QE>> q;
        g[s] = 0;
        q.push({0, s});
        auto heur = [&](int i) {
            return std::hypot(float(i % N - e % N), float(i / N - e / N)) * .7f;
        };
        static const int O[16][2] = {{1, 0}, {-1, 0}, {0, 1},  {0, -1},  {1, 1}, {1, -1}, {-1, 1}, {-1, -1},
                                     {2, 1}, {2, -1}, {-2, 1}, {-2, -1}, {1, 2}, {1, -2}, {-1, 2}, {-1, -2}};
        while (!q.empty()) {
            auto t = q.top();
            q.pop();
            int i = t.second;
            if (i == e)
                break;
            if (t.first > g[i] + heur(i) + .01f)
                continue;
            int x = i % N, z = i / N;
            for (auto& o : O) {
                int X = x + o[0], Z = z + o[1];
                if (X < 6 || Z < 6 || X >= N - 6 || Z >= N - 6)
                    continue;
                int j = Z * N + X;
                float d = std::hypot((float)o[0], (float)o[1]), gr = std::fabs(h[j] - h[i]) / (d * C);
                float c = d * (1 + used[j] + pen * gr * gr + (h[j] < WATER_Y + 1.5f ? 14.f : 0));
                float ng = g[i] + std::max(.7f * d, c);
                if (ng < g[j]) {
                    g[j] = ng;
                    from[j] = i;
                    q.push({ng + heur(j), j});
                }
            }
        }
        std::vector<Vec2> seg;
        for (int i = e; i >= 0; i = from[i]) {
            seg.push_back({(i % N + .5f) * C - WHALF, (i / N + .5f) * C - WHALF});
            if (i == s)
                break;
        }
        std::reverse(seg.begin(), seg.end());
        if (!seg.empty()) {
            seg.front() = nodes[k];
            seg.back() = nodes[k + 1];
        }
        if (k && !seg.empty()) { // no dead-end spurs: leave the previous leg where the new one last touches it
            size_t bi = 0, bo = out.size() - 1;
            for (size_t i = 0; i < seg.size(); i++)
                for (size_t j = out.size() > 90 ? out.size() - 90 : 0; j < out.size(); j++)
                    if (length(seg[i] - out[j]) < 26 && i > bi) {
                        bi = i;
                        bo = j;
                    }
            if (bi > 0) {
                out.resize(std::max<size_t>(bo, 1));
                seg.erase(seg.begin(), seg.begin() + bi);
            } else
                seg.erase(seg.begin());
        }
        out.insert(out.end(), seg.begin(), seg.end());
    }
    int it = type == ROAD_HIGHWAY ? 14 : type == ROAD_GRAVEL ? 8 : 4;
    for (int i = 0; i < it; i++) {
        auto c = out;
        for (size_t j = 1; j + 1 < out.size(); j++)
            out[j] = (c[j - 1] + c[j] * 2 + c[j + 1]) * .25f;
    }
    std::vector<Vec2> thin;
    for (size_t i = 0; i < out.size(); i += 2)
        thin.push_back(out[i]);
    if (out.size() % 2 == 0)
        thin.push_back(out.back());
    for (auto& v : catmull(thin, false)) {
        PathPt t;
        t.p = v;
        p.pts.push_back(t);
    }
    finishPath(p,
               type == ROAD_HIGHWAY  ? 60.f
               : type == ROAD_GRAVEL ? 26.f
                                     : 10.f,
               type == ROAD_HIGHWAY  ? .11f
               : type == ROAD_GRAVEL ? .16f
                                     : .30f);
    return p;
}

// ---------------------------------------------------------------- terrain
float World::natural(float x, float z) const {
    float warp = fbm(x / 1400, z / 1400, 2, seed + 9) * 260;
    float m = smooth(300, 2700, z + warp + x * .12f),
          west = smooth(1800, 3600, -x + warp * .7f) * smooth(2600, 600, std::fabs(z + 200));
    float ridge = 0, a = .55f, fx = (x + warp) / 1500, fz = (z - warp) / 1500, prev = 1;
    for (int i = 0; i < 6; i++) {
        float n = 1 - std::fabs(vnoise(fx, fz, seed + 50 + i));
        n *= n;
        ridge += n * a * prev;
        prev = sat(n * 1.4f);
        a *= .5f;
        float t = fx * 1.6f + fz * 1.2f;
        fz = -fx * 1.2f + fz * 1.6f;
        fx = t;
    }
    float h = 62 + 30 * fbm(x / 800, z / 800, 3, seed) + 9 * fbm(x / 190, z / 190, 3, seed + 3) +
              1.1f * fbm(x / 34, z / 34, 2, seed + 5);
    h += m * (ridge * 560 + 40 * m);
    h += west * (45 + 24 * (1 - std::fabs(vnoise(x / 130 + z / 400, z / 260, seed + 21))) + ridge * 60);
    float dx = (x + 1900) / 1000, dz = (z + 2650) / 720;
    h -= 95 * std::exp(-(dx * dx + dz * dz));
    dx = (x - 2900) / 520;
    dz = (z - 1500) / 420;
    h -= 70 * std::exp(-(dx * dx + dz * dz)) * (1 - m * .5f);
    float e = std::max(std::fabs(x), std::fabs(z));
    h += smooth(WHALF - 480, WHALF, e) * 170;
    return std::max(h, 2.f);
}

// Uniform cubic B-spline: C2 smooth, so wheels never feel the grid. The vertex shader evaluates the same basis.
static inline void bsp(float t, float* w, float* d) {
    float i = 1 - t;
    w[0] = i * i * i / 6;
    w[1] = (3 * t * t * t - 6 * t * t + 4) / 6;
    w[3] = t * t * t / 6;
    w[2] = 1 - w[0] - w[1] - w[3];
    d[0] = -i * i * .5f;
    d[1] = (9 * t * t - 12 * t) / 6;
    d[3] = t * t * .5f;
    d[2] = -d[0] - d[1] - d[3];
}

static float sample(const float* h, int N, float u, float v, float cell, float& gx, float& gz) {
    int x = (int)std::floor(u), z = (int)std::floor(v);
    float wx[4], dx[4], wz[4], dz[4];
    bsp(u - x, wx, dx);
    bsp(v - z, wz, dz);
    float r = 0;
    gx = gz = 0;
    for (int j = 0; j < 4; j++) {
        const float* row = h + (size_t)std::clamp(z - 1 + j, 0, N - 1) * N;
        float a = 0, b = 0;
        for (int i = 0; i < 4; i++) {
            float q = row[std::clamp(x - 1 + i, 0, N - 1)];
            a += q * wx[i];
            b += q * dx[i];
        }
        r += a * wz[j];
        gx += b * wz[j];
        gz += a * dz[j];
    }
    gx /= cell;
    gz /= cell;
    return r;
}

float World::height(float x, float z, Vec3* n) const {
    float gx, gz, h = sample(H.data(), WN, (x + WHALF) / WCELL - .5f, (z + WHALF) / WCELL - .5f, WCELL, gx, gz);
    for (auto& t : inset) {
        if (t.h.empty())
            continue;
        float lx = x - t.x0, lz = z - t.z0;
        if (lx <= 0 || lz <= 0 || lx >= INSET_SIZE || lz >= INSET_SIZE)
            continue;
        float e = std::min(std::min(lx, lz), std::min(INSET_SIZE - lx, INSET_SIZE - lz)), w = sat(e / 12);
        float ax, az, a = sample(t.h.data(), INSET_N, lx / INSET_CELL - .5f, lz / INSET_CELL - .5f, INSET_CELL, ax, az);
        h = lerpf(h, a, w);
        gx = lerpf(gx, ax, w);
        gz = lerpf(gz, az, w);
        break;
    }
    if (n)
        *n = normalize(Vec3{-gx, 1, -gz});
    return h;
}

float World::roadEdge(float x, float z, float* lat, int* type) const {
    float u = clampf((x + WHALF) / WCELL - .5f, 0, WN - 1.01f), v = clampf((z + WHALF) / WCELL - .5f, 0, WN - 1.01f);
    int X = (int)u, Z = (int)v;
    u -= X;
    v -= Z;
    const int16_t* a = &road[((size_t)Z * WN + X) * 2];
    const int16_t* b = a + WN * 2;
    auto L = [&](int c) {
        return lerpf(lerpf(a[c], a[c + 2], u), lerpf(b[c], b[c + 2], u), v) * (12.f / 32767.f);
    };
    if (lat)
        *lat = L(0);
    if (type)
        *type = roadInfo[(((size_t)Z + (v > .5f)) * WN + X + (u > .5f)) * 4 + 2] / 32;
    return L(1);
}

void World::bakePath(const Path& p, float blend, std::vector<float>& dist) { // serial over paths, parallel over rows
    int n = (int)p.pts.size();
    float reach = 12 + blend;
    float minz = 1e9f, maxz = -1e9f;
    for (auto& q : p.pts) {
        minz = std::min(minz, q.p.z);
        maxz = std::max(maxz, q.p.z);
    }
    int z0 = std::clamp((int)((minz - 40 - blend + WHALF) / WCELL), 0, WN - 1),
        z1 = std::clamp((int)((maxz + 40 + blend + WHALF) / WCELL), 0, WN - 1);
    // bucket points by row so each worker only visits what touches its rows
    const int BH = 32;
    std::vector<std::vector<int>> bucket((WN + BH - 1) / BH);
    for (int i = 0; i < n; i++) {
        float r = roadHalfWidth(p.pts[i].type) + reach;
        int a = std::clamp((int)((p.pts[i].p.z - r + WHALF) / WCELL) / BH, 0, WN / BH - 1),
            b = std::clamp((int)((p.pts[i].p.z + r + WHALF) / WCELL) / BH, 0, WN / BH - 1);
        for (int k = a; k <= b; k++)
            bucket[k].push_back(i);
    }
    parallelFor(WN / BH, 1, [&](int ba, int bb) {
        std::vector<float> nd(WN * BH);
        std::vector<int> ni(WN * BH);
        for (int b = ba; b < bb; b++) {
            if (bucket[b].empty() || (b + 1) * BH < z0 || b * BH > z1)
                continue;
            std::fill(nd.begin(), nd.end(), 1e9f);
            for (int i : bucket[b]) {
                const PathPt& q = p.pts[i];
                float r = roadHalfWidth(q.type) + reach;
                int xa = std::max(0, (int)((q.p.x - r + WHALF) / WCELL)),
                    xb = std::min(WN - 1, (int)((q.p.x + r + WHALF) / WCELL)),
                    za = std::max(b * BH, (int)((q.p.z - r + WHALF) / WCELL)),
                    zb = std::min(b * BH + BH - 1, (int)((q.p.z + r + WHALF) / WCELL));
                for (int z = za; z <= zb; z++)
                    for (int x = xa; x <= xb; x++) {
                        float dx = (x + .5f) * WCELL - WHALF - q.p.x, dz = (z + .5f) * WCELL - WHALF - q.p.z,
                              d = dx * dx + dz * dz;
                        int k = (z - b * BH) * WN + x;
                        if (d < nd[k]) {
                            nd[k] = d;
                            ni[k] = i;
                        }
                    }
            }
            for (int k = 0; k < WN * BH; k++) {
                if (nd[k] > 1e8f)
                    continue;
                int x = k % WN, z = b * BH + k / WN;
                const PathPt& q = p.pts[ni[k]];
                float dx = (x + .5f) * WCELL - WHALF - q.p.x, dz = (z + .5f) * WCELL - WHALF - q.p.z;
                float along = dx * q.dir.x + dz * q.dir.y, lat = dx * q.dir.y - dz * q.dir.x;
                bool end = !p.closed && ((ni[k] == 0 && along < 0) || (ni[k] == n - 1 && along > 0));
                float hw = roadHalfWidth(q.type), ad = end ? std::sqrt(nd[k]) : std::fabs(lat), edge = hw - ad;
                size_t c = (size_t)z * WN + x;
                int j = std::clamp(ni[k] + (along > 0 ? 1 : -1), 0, n - 1);
                if (p.closed)
                    j = (ni[k] + (along > 0 ? 1 : -1) + n) % n;
                float y = lerpf(q.p.y, p.pts[j].p.y, sat(std::fabs(along) / 2));
                bool tar = q.type == ROAD_HIGHWAY || q.type == ROAD_CIRCUIT;
                float bank = clampf(q.curv * (tar ? 4.5f : 2.f), -.09f, .09f);
                y += clampf(-lat, -hw, hw) * bank * (q.type == ROAD_MX || q.type == ROAD_SM ? 0.f : 1.f);
                if (q.type == ROAD_HIGHWAY && edge < 0)
                    y -= .35f * smooth(0, 1.6f, -edge) * smooth(4.5f, 2.2f, -edge); // drainage ditch
                float w = 1 - smooth(1.2f, blend, -edge);
                if (edge > -blend) {
                    bool over = dist[c] > 0 && edge < dist[c];
                    float keep = dist[c] > -900 ? smooth(-blend, 0, dist[c]) : 0;
                    if (!over)
                        H[c] = lerpf(H[c], y, w * (edge > 0 ? 1 : 1 - keep));
                }
                if (edge > dist[c]) {
                    dist[c] = edge;
                    road[c * 2] = (int16_t)(clampf(lat, -12, 12) * (32767.f / 12));
                    road[c * 2 + 1] = (int16_t)(clampf(edge, -12, 12) * (32767.f / 12));
                    float ph = (q.s + along) * (2 * PI / 12);
                    uint8_t* I = &roadInfo[c * 4];
                    I[0] = (uint8_t)(127.5f + 127.f * std::cos(ph));
                    I[1] = (uint8_t)(127.5f + 127.f * std::sin(ph));
                    I[2] = q.type * 32 + 16;
                    I[3] = (uint8_t)(sat(std::fabs(q.curv) * 25) * 255);
                }
            }
        }
    });
}

void World::place(ObsKind k, float x, float z, float yaw, Vec3 half, int var, bool ride, bool sol, float sink) {
    Obstacle o;
    o.p = {x, height(x, z) - sink, z};
    o.yaw = yaw;
    o.half = half;
    o.kind = k;
    o.variant = (uint8_t)var;
    o.ride = ride;
    o.solid = sol;
    obs.push_back(o);
}

static constexpr int OG = 256;
static constexpr float OGC = WSIZE / OG;

void World::buildObsGrid() {
    std::vector<std::vector<int>> g(OG * OG);
    for (int i = 0; i < (int)obs.size(); i++) {
        float r = length(Vec2{obs[i].half.x, obs[i].half.z}) + 1.2f;
        int xa = (int)((obs[i].p.x - r + WHALF) / OGC), xb = (int)((obs[i].p.x + r + WHALF) / OGC),
            za = (int)((obs[i].p.z - r + WHALF) / OGC), zb = (int)((obs[i].p.z + r + WHALF) / OGC);
        for (int z = std::max(0, za); z <= std::min(OG - 1, zb); z++)
            for (int x = std::max(0, xa); x <= std::min(OG - 1, xb); x++)
                g[z * OG + x].push_back(i);
    }
    obsStart.assign(OG * OG + 1, 0);
    obsFlat.clear();
    for (int i = 0; i < OG * OG; i++) {
        obsStart[i] = (int)obsFlat.size();
        for (int k : g[i])
            obsFlat.push_back(obs[k]);
    }
    obsStart[OG * OG] = (int)obsFlat.size();
}

const Obstacle* World::obstaclesNear(float x, float z, int& n) const {
    int X = (int)((x + WHALF) / OGC), Z = (int)((z + WHALF) / OGC);
    if (X < 0 || Z < 0 || X >= OG || Z >= OG || obsStart.empty()) {
        n = 0;
        return nullptr;
    }
    int i = Z * OG + X;
    n = obsStart[i + 1] - obsStart[i];
    return obsFlat.data() + obsStart[i];
}

static float jumpProfile(float s, float L, int kind) { // height over distance for one obstacle of length L
    if (s <= 0 || s >= L)
        return 0;
    auto up = [](float x) {
        x = sat(x);
        return x * x * (1.6f - .6f * x);
    }; // take-off face: gets steeper towards the lip
    switch (kind) {
    case 0: {
        float u = std::min(8.f, L * .32f), dn = std::min(10.f, L * .40f), h = std::min(2.3f, L * .080f);
        return h * up(s / u) * smooth(L, L - dn, s);
    } // tabletop
    case 1: {
        float a = 1.75f * up(s / 7.5f), v = lerpf(1, .52f, smooth(7.6f, 11.5f, s)),
              z = lerpf(.52f, 1.02f, smooth(L - 13.5f, L - 9.5f, s));
        return s < 7.6f ? a : 1.75f * std::max(v, z) * smooth(L, L - 9.f, s);
    } // double with a filled saddle: jump it or roll it
    case 2: {
        float e = smooth(0, 6, s) * smooth(L, L - 6, s);
        return .46f * e * (1 - std::cos(s * 2 * PI / 4.8f)) * .5f;
    } // whoops
    case 3: {
        return (1.05f * up(s / 7) + .85f * smooth(L * .5f, L * .5f + 5, s)) * smooth(L, L - 10, s);
    } // step-up
    case 4: {
        float e = smooth(0, 5, s) * smooth(L, L - 5, s);
        return .80f * e * (1 - std::cos(s * 2 * PI / 10.f)) * .5f;
    } // rollers
    default: {
        return 2.0f * up(s / 8.5f) * smooth(L, L - 11, s);
    }
    }
} // finish-line table

void World::buildInsets() {
    for (int t = 0; t < INSET_COUNT; t++) {
        Inset& in = inset[t];
        std::vector<float> h((size_t)INSET_N * INSET_N);
        const Path* P = nullptr;
        for (auto& p : paths)
            if ((t == 0 && p.type == ROAD_MX) || (t == 1 && p.type == ROAD_SM))
                P = &p;

        struct Feat {
            float s, L;
            int k;
        };

        std::vector<Feat> feats;
        if (P) { // obstacles go wherever the track is straight for long enough
            Rng r(seed * 77 + t);
            int n = (int)P->pts.size();
            int run = 0, order = 0;
            static const int seqMx[] = {0, 1, 2, 3, 0, 4, 1, 5}, seqSm[] = {0, 4, 0};
            for (int i = 0; i <= n; i++) {
                const PathPt& q = P->pts[i % n];
                bool st = i < n && std::fabs(q.curv) < .022f && (t == 0 || q.type == ROAD_MX) && (i * 2.f > 34 || t == 1);
                if (st) {
                    run++;
                    continue;
                }
                float a = (i - run) * 2.f + (t ? 3 : 7), b = i * 2.f - (t ? 3 : 10);
                run = 0;
                while (b - a > (t ? 14 : 20)) {
                    int k = t ? seqSm[order++ % 3] : seqMx[order++ % 8];
                    float L = k == 0   ? r.range(20, 27)
                              : k == 1 ? r.range(25, 28)
                              : k == 2 ? std::min(b - a, 44.f)
                              : k == 3 ? 26
                              : k == 4 ? std::min(b - a, 36.f)
                                       : 27;
                    if (t)
                        L = std::min(16.f, b - a);
                    if (L > b - a) {
                        if (b - a < 20)
                            break;
                        k = 4;
                        L = b - a;
                    }
                    feats.push_back({a, L, k});
                    a += L + (t ? 5.f : 13.f);
                }
            }
        }
        parallelFor(INSET_N, 16, [&](int za, int zb) {
            for (int z = za; z < zb; z++)
                for (int x = 0; x < INSET_N; x++) {
                    float wx = in.x0 + (x + .5f) * INSET_CELL, wz = in.z0 + (z + .5f) * INSET_CELL;
                    float y = height(wx, wz);
                    if (P) {
                        float lat;
                        float e = roadEdge(wx, wz, &lat);
                        if (e > -9) {
                            int hint = -1;
                            float bd = 1e9f;
                            int n = (int)P->pts.size();
                            for (int i = 0; i < n; i += 4) {
                                float dx = P->pts[i].p.x - wx, dz = P->pts[i].p.z - wz, d = dx * dx + dz * dz;
                                if (d < bd) {
                                    bd = d;
                                    hint = i;
                                }
                            }
                            float s = P->project(wx, wz, lat, hint);
                            const PathPt& q = P->pts[hint];
                            float hw = roadHalfWidth(q.type), al = std::fabs(lat);
                            float w = 1 - smooth(hw - .3f, hw + 4.5f, al);
                            if (w > 0 && !(t == 1 && q.type != ROAD_MX)) {
                                float a = 0;
                                for (auto& f : feats)
                                    if (s > f.s && s < f.s + f.L)
                                        a = std::max(a, jumpProfile(s - f.s, f.L, f.k));
                                y += a * w;
                            }
                            if (q.type == ROAD_MX) {
                                float c = smooth(.028f, .07f, std::fabs(q.curv)), out = -lat * sgn(q.curv);
                                y += c * 1.35f * std::pow(sat((out - hw * .15f) / (hw * .9f)), 1.7f) *
                                     (1 - smooth(hw + 1.2f, hw + 5, out));
                                y += c * -.16f * std::exp(-(out - hw * .1f) * (out - hw * .1f));
                                y += .05f * vnoise(wx * .9f, wz * .9f, seed + 71) * sat(1 - smooth(hw - 1, hw + 1, al));
                            }
                        }
                    }
                    h[(size_t)z * INSET_N + x] = y;
                }
        });
        in.h.swap(h);
    }
}

Surface World::surface(float x, float z, float ny) const {
    int type;
    float e = roadEdge(x, z, nullptr, &type);
    if (e > 0)
        switch (type) {
        case ROAD_HIGHWAY:
        case ROAD_CIRCUIT:
        case ROAD_SM:
        case ROAD_PLAZA:
            return SURF_ASPHALT;
        case ROAD_GRAVEL:
            return SURF_GRAVEL;
        case ROAD_TRAIL:
        case ROAD_MX:
            return wet > .6f ? SURF_MUD : SURF_DIRT;
        default:
            break;
        }
    if (e > -1.2f && type == ROAD_CIRCUIT)
        return SURF_ASPHALT;
    if (e > -14 && type == ROAD_CIRCUIT)
        return e > -9 ? SURF_GRASS : SURF_GRAVEL;
    int X = std::clamp((int)((x + WHALF) / 4), 0, 2047), Z = std::clamp((int)((z + WHALF) / 4), 0, 2047);
    const uint8_t* s = &splat[((size_t)Z * 2048 + X) * 4];
    if (ny < .74f || s[0] > 150)
        return SURF_ROCK;
    if (s[2] > 128)
        return SURF_SAND;
    if (s[1] > 128)
        return SURF_DIRT;
    return SURF_GRASS;
}

float World::forest(float x, float z) const {
    int X = std::clamp((int)((x + WHALF) / 4), 0, 2047), Z = std::clamp((int)((z + WHALF) / 4), 0, 2047);
    return splat[((size_t)Z * 2048 + X) * 4 + 3] / 255.f;
}

// Trees are a pure function of position: rendering and collision agree without sharing any streamed state.
static bool treeAt(const World& w, int ix, int iz, TreeInst& t) {
    constexpr float C = 6.4f;
    float r = hash01(ix, iz, w.seed + 900);
    float x = (ix + .1f + .8f * hash01(ix, iz, w.seed + 901)) * C, z = (iz + .1f + .8f * hash01(ix, iz, w.seed + 902)) * C;
    if (std::fabs(x) > WHALF - 20 || std::fabs(z) > WHALF - 20)
        return false;
    float f = w.forest(x, z);
    if (r > f * .85f + .012f)
        return false;
    if (w.roadEdge(x, z) > -3.2f || w.inTown(x, z))
        return false;
    Vec3 n;
    float y = w.height(x, z, &n);
    if (y < WATER_Y + .6f)
        return false;
    float k = hash01(ix, iz, w.seed + 903), alt = smooth(120, 260, y + 60 * vnoise(x / 200, z / 200, w.seed + 4));
    if (n.y < .80f) {
        if (k > .25f)
            return false;
        t.kind = TREE_ROCK;
    } else
        t.kind = k < .07f ? TREE_ROCK : k < .26f ? TREE_BUSH : hash01(ix, iz, w.seed + 904) < .22f + alt ? TREE_PINE : TREE_BROAD;
    if (y > 430 && t.kind != TREE_ROCK)
        return false;
    t.p = {x, y - .12f, z};
    t.scale = .7f + .75f * hash01(ix, iz, w.seed + 905);
    t.yaw = hash01(ix, iz, w.seed + 906) * 2 * PI;
    t.tint = hash01(ix, iz, w.seed + 907);
    return true;
}

void World::trees(int cx, int cz, std::vector<TreeInst>& out) const {
    out.clear();
    int x0 = cx * 10, z0 = cz * 10;
    TreeInst t;
    for (int z = z0; z < z0 + 10; z++)
        for (int x = x0; x < x0 + 10; x++)
            if (treeAt(*this, x, z, t))
                out.push_back(t);
}

static bool obsHeight(const Obstacle& o, float x, float z, float& h, Vec3& n) {
    float dx = x - o.p.x, dz = z - o.p.z, c = std::cos(o.yaw), s = std::sin(o.yaw), lx = dx * c - dz * s, lz = dx * s + dz * c;
    Vec3 ln{0, 1, 0};
    float y = 0, ax = std::fabs(lx), az = std::fabs(lz);
    switch (o.kind) {
    case OBS_ROCK: {
        float u = lx / o.half.x, v = lz / o.half.z, q = 1 - u * u - v * v;
        if (q <= 0)
            return false;
        float r = std::sqrt(q);
        y = 2 * o.half.y * r;
        ln = normalize(
            Vec3{2 * o.half.y * u / (o.half.x * std::max(r, .15f)), 1, 2 * o.half.y * v / (o.half.z * std::max(r, .15f))});
        break;
    }
    case OBS_LOG: {
        float u = lz / o.half.z;
        if (std::fabs(u) >= 1 || ax > o.half.x)
            return false;
        float r = std::sqrt(1 - u * u);
        y = o.half.y * (1 + r);
        ln = normalize(Vec3{0, 1, o.half.y * u / (o.half.z * std::max(r, .15f))});
        break;
    }
    case OBS_RAMP: {
        if (ax > o.half.x || az > o.half.z)
            return false;
        float L = 2 * o.half.z, t = (lz + o.half.z) / L, H = 2 * o.half.y;
        if (o.variant == 0) {
            y = H * t;
            ln = normalize(Vec3{0, 1, -H / L});
        } else {
            y = H * t * t;
            ln = normalize(Vec3{0, 1, -2 * H * t / L});
        }
        break;
    } // 1 = curved kicker
    default:
        if (ax > o.half.x || az > o.half.z)
            return false;
        y = 2 * o.half.y;
    }
    h = o.p.y + y;
    n = {ln.x * c + ln.z * s, ln.y, -ln.x * s + ln.z * c};
    return true;
}

GroundHit World::ground(float x, float z, float yRef) const {
    GroundHit g;
    g.h = height(x, z, &g.n);
    int type;
    float e = roadEdge(x, z, nullptr, &type);
    g.surf = surface(x, z, g.n.y);
    float amp = 0;
    switch (g.surf) {
    case SURF_ASPHALT:
        amp = type == ROAD_HIGHWAY ? .003f : .0015f;
        break;
    case SURF_GRAVEL:
        amp = .009f;
        break;
    case SURF_DIRT:
        amp = type == ROAD_TRAIL && e > 0 ? .028f : .016f;
        break;
    case SURF_GRASS:
        amp = .022f;
        break;
    case SURF_ROCK:
        amp = .035f;
        break;
    default:
        amp = .012f;
    }
    g.h += amp * (vnoise(x * 1.7f, z * 1.7f, 11) + .5f * vnoise(x * 5.3f, z * 5.3f, 12));
    int n;
    const Obstacle* o = obstaclesNear(x, z, n);
    for (int i = 0; i < n; i++)
        if (o[i].ride) {
            float h;
            Vec3 nn;
            if (obsHeight(o[i], x, z, h, nn) && h > g.h && h < yRef + .12f) {
                g.h = h;
                g.n = nn;
                g.surf = o[i].kind == OBS_ROCK || o[i].kind == OBS_LOG ? SURF_ROCK : SURF_ASPHALT;
            }
        }
    return g;
}

bool World::solid(Vec3 p, float r, SolidHit& out) const {
    out.depth = 0;
    auto push = [&](Vec3 n, float d) {
        if (d > out.depth) {
            out.depth = d;
            out.n = n;
        }
    };
    constexpr float C = 6.4f;
    int ix = (int)std::floor(p.x / C), iz = (int)std::floor(p.z / C);
    TreeInst t;
    for (int z = iz - 1; z <= iz + 1; z++)
        for (int x = ix - 1; x <= ix + 1; x++) {
            if (!treeAt(*this, x, z, t) || t.kind == TREE_BUSH)
                continue;
            float R = (t.kind == TREE_ROCK   ? .62f
                       : t.kind == TREE_PINE ? .17f
                                             : .21f) *
                      t.scale,
                  h = t.kind == TREE_ROCK ? .7f * t.scale : 6.f;
            if (p.y - r > t.p.y + h)
                continue;
            float dx = p.x - t.p.x, dz = p.z - t.p.z, d = std::sqrt(dx * dx + dz * dz);
            if (d < R + r)
                push(d > 1e-3f ? Vec3{dx / d, 0, dz / d} : Vec3{1, 0, 0}, R + r - d);
        }
    int n;
    const Obstacle* o = obstaclesNear(p.x, p.z, n);
    for (int i = 0; i < n; i++) {
        if (!o[i].solid)
            continue;
        float dx = p.x - o[i].p.x, dz = p.z - o[i].p.z, c = std::cos(o[i].yaw), s = std::sin(o[i].yaw), lx = dx * c - dz * s,
              lz = dx * s + dz * c, top = o[i].p.y + 2 * o[i].half.y;
        if (o[i].ride ? p.y - r * .3f > top : p.y - r > top)
            continue;
        if (p.y + r < o[i].p.y - 1)
            continue;
        float px = o[i].half.x + r - std::fabs(lx), pz = o[i].half.z + r - std::fabs(lz);
        if (px <= 0 || pz <= 0)
            continue;
        if (o[i].ride && o[i].kind == OBS_RAMP) {
            if (lz < o[i].half.z * .55f)
                continue;
            float hh;
            Vec3 nn;
            if (obsHeight(o[i], p.x, p.z, hh, nn) && p.y > hh)
                continue;
        }
        Vec3 ln = px < pz ? Vec3{sgn(lx), 0, 0} : Vec3{0, 0, sgn(lz)};
        push({ln.x * c + ln.z * s, 0, -ln.x * s + ln.z * c}, std::min(px, pz));
    }
    return out.depth > 0;
}

bool World::visible(Vec3 eye, Vec3 a, Vec3 b)
    const { // march the sight line to the top of the box over the coarse MIN-height grid: only certain blockers count
    Vec3 c{(a.x + b.x) * .5f, b.y, (a.z + b.z) * .5f};
    float dx = c.x - eye.x, dz = c.z - eye.z, d = std::sqrt(dx * dx + dz * dz), r = std::max(b.x - a.x, b.z - a.z) * .75f;
    if (d < r + 160)
        return true;
    float px = -dz / d * r, pz = dx / d * r;
    for (int k = -1; k <= 1; k++) {
        float ex = c.x + px * k, ez = c.z + pz * k;
        int steps = (int)((d - r) / 64);
        bool blocked = false;
        for (int i = 1; i < steps && !blocked; i++) {
            float t = i * 64.f / d;
            int X = (int)((eye.x + (ex - eye.x) * t + WHALF) / 64), Z = (int)((eye.z + (ez - eye.z) * t + WHALF) / 64);
            blocked = minHeightCell(0, X, Z) > eye.y + (c.y - eye.y) * t + 1;
        }
        if (!blocked)
            return true;
    }
    return false;
}

Vec3 World::respawnPoint(Vec3 p, float& hd) const {
    float bd = 1e30f;
    Vec3 r = spawn;
    hd = spawnHeading;
    for (auto& q : paths)
        for (size_t i = 2; i + 2 < q.pts.size(); i += 3) {
            float dx = q.pts[i].p.x - p.x, dz = q.pts[i].p.z - p.z, d = dx * dx + dz * dz;
            if (d < bd) {
                bd = d;
                r = q.pts[i].p;
                hd = std::atan2(q.pts[i].dir.x, q.pts[i].dir.y);
            }
        }
    r.y = height(r.x, r.z);
    return r;
}

int World::findEvent(const std::string& id) const {
    for (size_t i = 0; i < events.size(); i++)
        if (events[i].id == id)
            return (int)i;
    return -1;
}

void World::generate(uint32_t sd, std::atomic<int>* prog) {
    double t0 = nowSec();
    seed = sd;
    auto P = [&](int v) {
        if (prog)
            *prog = v;
    };
    size_t NN = (size_t)WN * WN;
    H.assign(NN, 0);
    road.assign(NN * 2, 0);
    roadInfo.assign(NN * 4, 0);
    for (size_t i = 0; i < NN; i++)
        road[i * 2 + 1] = -32767;
    paths.clear();
    obs.clear();
    events.clear();
    trialSections.clear();
    std::vector<float> C((size_t)(WN / 2 + 1) * (WN / 2 + 1));
    const int CN = WN / 2 + 1;
    parallelFor(CN, 8, [&](int a, int b) {
        for (int z = a; z < b; z++)
            for (int x = 0; x < CN; x++)
                C[(size_t)z * CN + x] = natural(x * 4.f + 1 - WHALF, z * 4.f + 1 - WHALF);
    }); // 4 m source, 2 m grid
    parallelFor(WN, 32, [&](int a, int b) {
        for (int z = a; z < b; z++)
            for (int x = 0; x < WN; x++) {
                int X = x / 2, Z = z / 2;
                float u = (x & 1) * .5f, v = (z & 1) * .5f;
                float h = lerpf(lerpf(C[(size_t)Z * CN + X], C[(size_t)Z * CN + X + 1], u),
                                lerpf(C[(size_t)(Z + 1) * CN + X], C[(size_t)(Z + 1) * CN + X + 1], u), v);
                H[(size_t)z * WN + x] = h;
            }
    });
    P(20);

    // --- building sites: level the ground, keep a gentle large-scale tilt
    struct Site {
        Vec2 c;
        float rx, rz, blend, tilt;
    };

    const Vec2 cMx{-950, -650}, cCirc{1650, -1500}, cSm{820, 760}, cStunt{60, -160}, cTrial{-1250, 1050};
    std::vector<Site> sites{{cMx, 235, 215, 120, .30f},         {cCirc, 760, 520, 260, .32f},
                            {cSm, 200, 170, 110, .12f},         {cStunt, 95, 80, 90, 0},
                            {cTrial, 80, 80, 90, .8f},          {{-150, 420}, 130, 110, 120, .25f},
                            {{2500, 560}, 120, 120, 120, .25f}, {{-2500, -1250}, 130, 110, 120, .25f},
                            {{-2250, 1700}, 110, 110, 110, .3f}};
    const Vec2 cCity{-330, -2760}; // Sundhafen: 11 x 8 streets on the lake shore
    constexpr int CX = 11, CZ = 8;
    constexpr float BLK = 92;
    const float cityX = (CX - 1) * BLK / 2, cityZ = (CZ - 1) * BLK / 2;
    sites.push_back({cCity, cityX + 30, cityZ + 30, 170, 0});
    for (auto& s : sites) {
        int x0 = std::max(0, (int)((s.c.x - s.rx - s.blend + WHALF) / 2)),
            x1 = std::min(WN - 1, (int)((s.c.x + s.rx + s.blend + WHALF) / 2)),
            z0 = std::max(0, (int)((s.c.y - s.rz - s.blend + WHALF) / 2)),
            z1 = std::min(WN - 1, (int)((s.c.y + s.rz + s.blend + WHALF) / 2));
        double m = 0;
        int n = 0;
        for (int z = z0; z < z1; z += 8)
            for (int x = x0; x < x1; x += 8) {
                m += H[(size_t)z * WN + x];
                n++;
            }
        float avg = std::max((float)(m / n), WATER_Y + 6);
        parallelFor(z1 - z0, 16, [&](int a, int b) {
            for (int z = z0 + a; z < z0 + b; z++)
                for (int x = x0; x < x1; x++) {
                    float dx = std::max(0.f, std::fabs((x + .5f) * 2 - WHALF - s.c.x) - s.rx),
                          dz = std::max(0.f, std::fabs((z + .5f) * 2 - WHALF - s.c.y) - s.rz),
                          w = 1 - smooth(0, s.blend, std::sqrt(dx * dx + dz * dz));
                    float& h = H[(size_t)z * WN + x];
                    float wx = (x + .5f) * 2 - WHALF, wz = (z + .5f) * 2 - WHALF;
                    h = lerpf(h, avg + s.tilt * 9 * fbm(wx / 330, wz / 330, 2, seed + 31), w);
                }
        });
    }
    // --- closed courses
    std::vector<float> dist(NN, -1000.f);
    auto bake = [&](Path p, float blend) {
        bakePath(p, blend, dist);
        paths.push_back(std::move(p));
        return (int)paths.size() - 1;
    };
    {
        Path pl;
        pl.type = ROAD_PLAZA;
        pl.name = "Stuntpark";
        for (int i = -20; i <= 20; i++) {
            PathPt q;
            q.p = {cStunt.x + i * 2.f, 0, cStunt.y};
            pl.pts.push_back(q);
        }
        finishPath(pl, 60, .001f);
        bake(pl, 26);
    }
    int pMx = bake(loop("MX Park Kesselgrund",
                        {{-150, -150}, {-60, -165}, {60, -165}, {150, -150}, {172, -110}, {130, -80}, {40, -92},  {-40, -84},
                         {-66, -50},   {-30, -22},  {60, -30},  {140, -34},  {176, 0},    {150, 40},  {70, 34},   {10, 40},
                         {-10, 78},    {40, 104},   {130, 98},  {168, 128},  {140, 166},  {50, 160},  {-60, 166}, {-120, 150},
                         {-118, 100},  {-88, 50},   {-120, 10}, {-172, -20}, {-190, -90}},
                        cMx, ROAD_MX),
                   9);
    int pCi = bake(loop("Ringkurs Falkenau",
                        {{-520, -300}, {-200, -318}, {200, -322}, {470, -300}, {580, -220},  {540, -120}, {420, -90},
                         {330, -10},   {420, 90},    {560, 130},  {610, 240},  {520, 330},   {360, 320},  {240, 220},
                         {120, 130},   {0, 190},     {-60, 310},  {-200, 350}, {-320, 270},  {-300, 140}, {-190, 60},
                         {-210, -50},  {-340, -70},  {-470, 10},  {-600, -20}, {-650, -160}, {-610, -270}},
                        cCirc, ROAD_CIRCUIT),
                   26);
    Path sm = loop("Supermoto Arena", {{-130, -110}, {-20, -118}, {90, -110}, {140, -76}, {110, -40}, {40, -50},   {-10, -22},
                                       {30, 14},     {110, 2},    {150, 40},  {120, 96},  {40, 104},  {-10, 70},   {-60, 96},
                                       {-120, 110},  {-156, 70},  {-120, 30}, {-70, 8},   {-90, -36}, {-150, -50}, {-164, -90}},
                   cSm, ROAD_SM);
    {
        int n = (int)sm.pts.size();
        for (int i = 0; i < n; i++) {
            float f = (float)i / n;
            if (f > .52f && f < .70f)
                sm.pts[i].type = ROAD_MX;
        }
    }
    int pSm = bake(sm, 9);
    P(32);
    // --- public road network
    auto R = [&](const char* n, std::vector<Vec2> nodes, uint8_t t) {
        return bake(route(n, nodes, t), t == ROAD_HIGHWAY ? 24.f : t == ROAD_GRAVEL ? 14.f : 5.f);
    };
    // Sundhafen's street grid; every street is one straight road
    auto street = [&](const std::string& n, Vec2 a, Vec2 b) {
        Path p;
        p.name = n;
        p.type = ROAD_HIGHWAY;
        const float L = length(b - a);
        for (float s = 0; s <= L; s += 2) {
            PathPt q;
            Vec2 c = a + (b - a) * (s / L);
            q.p = {c.x, 0, c.y};
            p.pts.push_back(q);
        }
        finishPath(p, 30, .02f);
        bake(p, 12);
    };
    const char* ax[CX] = {"Kaistraße", "Speicherweg", "Reedergasse", "Lotsenstraße", "Markt West", "Sundallee",
                          "Markt Ost", "Gießerweg", "Turmstraße", "Lindenzeile", "Ostwall"};
    const char* az[CZ] = {"Südwall", "Werftstraße", "Möwenweg", "Rathausstraße", "Brückenstraße", "Seilergasse", "Glasweg", "Nordwall"};
    for (int i = 0; i < CX; i++)
        street(ax[i], {cCity.x - cityX + i * BLK, cCity.y - cityZ}, {cCity.x - cityX + i * BLK, cCity.y + cityZ});
    for (int i = 0; i < CZ; i++)
        street(az[i], {cCity.x - cityX, cCity.y - cityZ + i * BLK}, {cCity.x + cityX, cCity.y - cityZ + i * BLK});
    const Vec2 gateN{cCity.x + cityX, cCity.y + cityZ}, gateE{cCity.x + cityX, cCity.y - cityZ + 3 * BLK}, gateW{cCity.x - cityX, cCity.y + cityZ};
    Vec2 hub{60, -60}, vA{-150, 420}, vB{2500, 560}, vC{-2500, -1250}, vD{-2250, 1700};
    R("B 17 Süd", {hub, {560, -520}, {900, -960}, {1650, -2160}, {2700, -1500}, {2900, -400}, vB}, ROAD_HIGHWAY);
    P(38);
    R("B 17 Nord", {hub, vA, {700, 1080}, {1700, 1150}, vB}, ROAD_HIGHWAY);
    P(43);
    R("B 4", {hub, {-560, -330}, {-1500, -980}, vC, {-3000, 0}, vD}, ROAD_HIGHWAY);
    P(48);
    int pPass =
        R("Passstraße", {vA, {-300, 1500}, {250, 2200}, {900, 2750}, {1700, 2500}, {1950, 1700}, {1700, 1150}}, ROAD_HIGHWAY);
    P(54);
    R("Westroute", {vD, {-1500, 1300}, vA}, ROAD_HIGHWAY);
    P(58);
    int pGr = R("Almweg", {vD, {-1700, 2700}, {-600, 3000}, {250, 2200}}, ROAD_GRAVEL);
    R("Seeuferweg", {vC, {-2700, -2300}, {-1900, -3350}, {-800, -2700}, {0, -1800}, {560, -520}}, ROAD_GRAVEL);
    R("Steinbruch", {vB, {3300, 1300}, {3200, 2400}, {2300, 2900}, {1700, 2500}}, ROAD_GRAVEL);
    R("Waldweg", {{-560, -330}, {-800, 300}, {-1250, 940}, {-1500, 1300}}, ROAD_GRAVEL);
    P(64);
    int pEn = -1;
    {
        Path e = route("Enduro Wolfsschlucht",
                       {{-420, -1500},
                        {-900, -1750},
                        {-1450, -1500},
                        {-1750, -500},
                        {-1600, 350},
                        {-1000, 620},
                        {-500, 60},
                        {-330, -700},
                        {-420, -1500}},
                       ROAD_TRAIL);
        e.closed = true;
        finishPath(e, 8, .3f);
        pEn = bake(e, 5);
    }
    R("Gratpfad", {{-300, 1500}, {-900, 2050}, {-1500, 2350}, {-1700, 2700}}, ROAD_TRAIL);
    R("Hafenallee", {{560, -520}, gateN}, ROAD_HIGHWAY);
    R("Sundring", {gateE, {1000, -2650}, {1650, -2160}}, ROAD_HIGHWAY);
    R("Seestraße", {gateW, {-1000, -1700}, {-1500, -980}}, ROAD_HIGHWAY);
    R("Moorpfad", {{0, -1800}, {500, -2600}, {1300, -3000}, {2200, -2700}, {2700, -1500}}, ROAD_TRAIL);
    R("Zufahrt MX", {{-1500, -980}, {-1160, -660}}, ROAD_GRAVEL);
    R("Zufahrt Ring", {{900, -960}, {1020, -1740}}, ROAD_HIGHWAY);
    R("Zufahrt SM", {{700, 1080}, {650, 880}}, ROAD_HIGHWAY);
    P(72);
    // --- materials
    splat.assign((size_t)2048 * 2048 * 4, 0);
    parallelFor(2048, 16, [&](int a, int b) {
        for (int z = a; z < b; z++)
            for (int x = 0; x < 2048; x++) {
                float wx = (x + .5f) * 4 - WHALF, wz = (z + .5f) * 4 - WHALF;
                int i = std::min(x * 2 + 1, WN - 2), j = std::min(z * 2 + 1, WN - 2);
                auto h = [&](int X, int Z) {
                    return H[(size_t)Z * WN + X];
                };
                float gx = (h(i + 1, j) - h(i - 1, j)) / 4, gz = (h(i, j + 1) - h(i, j - 1)) / 4,
                      g = std::sqrt(gx * gx + gz * gz), y = h(i, j), n1 = fbm(wx / 60, wz / 60, 3, seed + 61),
                      n2 = fbm(wx / 420, wz / 420, 3, seed + 62);
                float dune = smooth(2000, 3300, -wx + 300 * n2) * smooth(1900, 700, std::fabs(wz + 200));
                float rock = smooth(.62f, .92f, g + n1 * .16f + smooth(330, 520, y) * .35f),
                      sand = std::max(smooth(WATER_Y + 2.6f, WATER_Y + 1.1f, y + n1), dune * smooth(-.35f, .1f, n2 + .25f)),
                      dirt = smooth(.18f, .42f, n1 * .6f + n2 * .35f + g * .25f - .02f);
                float fo = smooth(-.12f, .22f, n2 + n1 * .35f + smooth(120, 260, y) * .16f) * (1 - rock) * (1 - sand) *
                           smooth(500, 380, y) * smooth(.75f, .5f, g);
                for (auto& s : sites) {
                    float dx = std::max(0.f, std::fabs(wx - s.c.x) - s.rx), dz = std::max(0.f, std::fabs(wz - s.c.y) - s.rz);
                    fo *= smooth(4, 60, std::sqrt(dx * dx + dz * dz));
                }
                { // bare ground in town: no meadow between the houses
                    float dx = std::max(0.f, std::fabs(wx - cCity.x) - cityX - 8), dz = std::max(0.f, std::fabs(wz - cCity.y) - cityZ - 8),
                          town = 1 - smooth(0, 22, std::sqrt(dx * dx + dz * dz));
                    rock = std::max(rock, town);
                    dirt *= 1 - town;
                    sand *= 1 - town;
                }
                uint8_t* o = &splat[((size_t)z * 2048 + x) * 4];
                o[0] = (uint8_t)(sat(rock) * 255);
                o[1] = (uint8_t)(sat(dirt) * 255);
                o[2] = (uint8_t)(sat(sand) * 255);
                o[3] = (uint8_t)(sat(fo) * 255);
            }
    });
    P(80);
    Vec2 ic[INSET_COUNT] = {cMx, cSm, cStunt};
    for (int i = 0; i < INSET_COUNT; i++) {
        inset[i].h.clear();
        inset[i].x0 = std::floor((ic[i].x - INSET_SIZE / 2) / 2) * 2;
        inset[i].z0 = std::floor((ic[i].y - INSET_SIZE / 2) / 2) * 2;
    }
    buildInsets();
    P(88);
    // --- props
    Rng r(seed * 13 + 5);
    for (auto& p : paths)
        if (p.type == ROAD_HIGHWAY)
            for (size_t i = 12; i + 12 < p.pts.size(); i += 2) {
                const PathPt& q = p.pts[i];
                float yaw = std::atan2(q.dir.x, q.dir.y);
                for (int sd2 = -1; sd2 <= 1; sd2 += 2) {
                    Vec2 l{q.dir.y * sd2, -q.dir.x * sd2};
                    float ox = q.p.x + l.x * 5.3f, oz = q.p.z + l.y * 5.3f;
                    if (roadEdge(ox, oz) > -.8f || inTown(ox, oz))
                        continue;
                    float drop = height(q.p.x, q.p.z) - height(q.p.x + l.x * 13, q.p.z + l.y * 13);
                    bool curveOut = q.curv * sd2 < -.008f;
                    if (drop > 3.2f || (curveOut && drop > 1.6f))
                        place(OBS_RAIL, ox, oz, yaw, {.08f, .4f, 2.02f}, 0, false, true);
                    else if (i % 26 == 12)
                        place(OBS_POST, ox, oz, yaw, {.06f, .5f, .05f}, sd2 > 0, false, false);
                }
            }
    auto village = [&](Vec2 c, int n) {
        std::vector<Vec3> put;
        for (int k = 0; k < n * 30 && (int)put.size() < n; k++) {
            float x = c.x + r.range(-125, 125), z = c.y + r.range(-105, 105);
            float e = roadEdge(x, z);
            if (e > -10.5f || e < -90 || height(x, z) < WATER_Y + 1)
                continue;
            bool ok = true;
            for (auto& q : put)
                ok &= std::hypot(q.x - x, q.z - z) > 24;
            if (!ok)
                continue;
            float yaw = std::floor(r.f() * 4) * PI / 2 + r.range(-.12f, .12f);
            int v = (int)(r.f() * 6);
            place(OBS_HOUSE, x, z, yaw, {r.range(4.2f, 6.f), r.range(2.6f, 4.4f), r.range(5.f, 8.f)}, v, false, true, .4f);
            put.push_back({x, 0, z});
        }
    };
    { // Sundhafen: pavements, buildings rising towards the centre, street lights, cranes and containers at the quay
        const float half = BLK / 2 - roadHalfWidth(ROAD_HIGHWAY) - .05f;
        for (int bz = 0; bz < CZ - 1; bz++)
            for (int bx = 0; bx < CX - 1; bx++) {
                const float x = cCity.x - cityX + (bx + .5f) * BLK, z = cCity.y - cityZ + (bz + .5f) * BLK;
                const bool quay = bx == 0, square = (bx == 4 || bx == 5) && bz == 3;
                place(OBS_SLAB, x, z, 0, {half, .06f, half}, square, true, false);
                for (int k = 0; k < 8; k++) {
                    const float t = (k % 2 ? .5f : -.5f) * half;
                    const Vec2 e = k < 2 ? Vec2{t, half - .7f} : k < 4 ? Vec2{t, -half + .7f} : k < 6 ? Vec2{half - .7f, t} : Vec2{-half + .7f, t};
                    place(OBS_LAMP, x + e.x, z + e.y, k < 2 ? 0 : k < 4 ? PI : k < 6 ? PI / 2 : -PI / 2, {.12f, 3.6f, .12f}, 0, false, true);
                }
                if (square)
                    continue; // Marktplatz: room to ride
                if (quay) {
                    for (int k = 0; k < 9; k++)
                        for (int h = 0; h < 1; h++)
                            if (r.f() < .75f)
                                place(OBS_CONTAINER, x - 24 + (k % 3) * 9.f, z - 26 + (k / 3) * 24.f, 0, {1.22f, 1.3f, 6.1f}, (int)(r.f() * 3), false, true);
                    if (bz % 2 == 0)
                        place(OBS_CRANE, x + 18, z, 0, {4, 13, 4}, 0, false, true);
                    continue;
                }
                const float d = std::hypot((bx - 4.5f) / 5, (bz - 3.f) / 3.5f), tall = sat(1.15f - d);
                const int n = tall > .55f ? 1 : 2;
                for (int j = 0; j < n; j++)
                    for (int i = 0; i < n; i++) {
                        const float w = (half - 5) / n - (n > 1 ? 1.5f : 0), px = x + (i - (n - 1) * .5f) * (half - 3), pz = z + (j - (n - 1) * .5f) * (half - 3);
                        const float hx = w * r.range(.62f, .95f), hz = w * r.range(.62f, .95f);
                        const int floors = (int)(n == 1 ? 10 + 30 * tall * r.range(.55f, 1.f) : 3 + 9 * tall + r.f() * 4);
                        place(OBS_TOWER, px, pz, 0, {hx, floors * 1.65f, hz}, floors < 9 ? (int)(r.f() * 6) : floors < 19 ? 6 + (int)(r.f() * 6) : 12 + (int)(r.f() * 4), false, true);
                    }
            }
    }
    village(vA, 24);
    village(vB, 20);
    village(vC, 20);
    village(vD, 16);
    // stunt park: kickers, landing, container, flat boxes, cones
    {
        float x = cStunt.x, z = cStunt.y;
        place(OBS_RAMP, x - 34, z + 12, PI / 2, {2.2f, .8f, 2.6f}, 1, true, true);
        place(OBS_RAMP, x - 17, z + 12, -PI / 2, {2.6f, .8f, 4.f}, 0, true, true);
        place(OBS_RAMP, x + 12, z + 13, PI / 2, {2.4f, 1.3f, 5.f}, 0, true, true);
        place(OBS_CONTAINER, x + 23.1f, z + 13, PI / 2, {2.4f, 1.3f, 6.1f}, 1, true, true);
        place(OBS_RAMP, x + 34.2f, z + 13, -PI / 2, {2.4f, 1.3f, 5.f}, 0, true, true);
        place(OBS_BOX, x - 30, z - 14, 0, {4, .16f, 1.2f}, 0, true, true);
        place(OBS_BOX, x - 22, z - 14, 0, {4, .28f, 1.2f}, 0, true, true);
        for (int i = 0; i < 9; i++)
            place(OBS_CONE, x - 6 + i * 5.f, z - 12 + (i & 1) * 2.f, 0, {.14f, .24f, .14f}, 0, false, false);
        for (int i = 0; i < 3; i++)
            place(OBS_CONTAINER, x - 52, z - 22 + i * 16.f, PI / 2 * 0, {1.22f, 1.3f, 6.1f}, i, false, true);
    }
    // trial sections: boulders, logs, ledges
    for (int s = 0; s < 3; s++) {
        std::vector<Vec3> g;
        float bx = cTrial.x - 58 + s * 52.f, bz = cTrial.y - 60;
        for (int k = 0; k < 8; k++) {
            float x = bx + std::sin(k * 1.35f + s) * 9, z = bz + k * 15.f;
            g.push_back({x, height(x, z), z});
            if (k == 0)
                continue;
            float mx = (x + g[k - 1].x) * .5f, mz = (z + g[k - 1].z) * .5f, dir = std::atan2(x - g[k - 1].x, z - g[k - 1].z);
            int kind = (k + s) % 4;
            float d = .8f + s * .28f;
            if (kind == 0)
                for (int j = 0; j < 12; j++)
                    place(OBS_ROCK, mx + r.range(-3, 3), mz + r.range(-3.4f, 3.4f), r.f() * 6,
                          {r.range(.5f, 1.2f), r.range(.12f, .24f) * d, r.range(.5f, 1.2f)}, j, true, false, .04f);
            else if (kind == 1)
                for (int j = -1; j <= 1; j++)
                    place(OBS_LOG, mx + std::sin(dir) * j * 2.3f, mz + std::cos(dir) * j * 2.3f, dir, {2.6f, .15f * d, .16f * d},
                          j + 1, true, false, .02f);
            else if (kind == 2)
                place(OBS_BOX, mx, mz, dir, {2.4f, .15f * d, 1.8f}, 1, true, false);
            else
                for (int j = 0; j < 4; j++)
                    place(OBS_ROCK, mx + std::sin(dir) * (j - 1.5f) * 1.5f, mz + std::cos(dir) * (j - 1.5f) * 1.5f, dir,
                          {2.1f, .17f * d + .05f * j, 1.25f}, j, true, false, .03f);
        }
        trialSections.push_back(g);
    }
    auto along = [&](int p, float step, float off, ObsKind k, Vec3 half, float curvMin, bool sol) {
        const Path& q = paths[p];
        for (float s = 0; s < q.len; s += step) {
            PathPt t = q.at(s);
            if (std::fabs(t.curv) < curvMin)
                continue;
            float sd2 = t.curv > 0 ? -1.f : 1.f;
            Vec2 l{t.dir.y * sd2, -t.dir.x * sd2};
            float hw = roadHalfWidth(t.type), x = t.p.x + l.x * (hw + off), z = t.p.z + l.y * (hw + off);
            if (roadEdge(x, z) > -off * .7f)
                continue;
            place(k, x, z, std::atan2(t.dir.x, t.dir.y), half, (int)(s / step) & 1, false, sol);
        }
    };
    along(pMx, 2.6f, 5.6f, OBS_BALE, {.45f, .45f, 1.1f}, .035f, true);
    along(pSm, 2.2f, 3.2f, OBS_TYREWALL, {.45f, .5f, 1.05f}, .03f, true);
    along(pCi, 2.4f, 21, OBS_TYREWALL, {.5f, .55f, 1.15f}, .012f, true);
    for (int i = 0; i < 6; i++) {
        PathPt t = paths[pCi].at(20.f + i * 34);
        place(OBS_STAND, t.p.x - t.dir.y * 30, t.p.z + t.dir.x * 30, std::atan2(t.dir.x, t.dir.y), {5, 4.5f, 15}, i, false, true,
              .3f);
    }
    for (int p : {pMx, pCi, pSm, pEn}) {
        PathPt t = paths[p].at(8);
        float hw = roadHalfWidth(t.type) + 1.6f;
        place(OBS_BANNER, t.p.x, t.p.z, std::atan2(t.dir.x, t.dir.y), {hw, 2.6f, .3f}, p, false, false);
    }
    buildObsGrid();
    P(94);
    // --- hierarchy for LOD selection, culling and occlusion (64 m leaf)
    for (int l = 0; l < 8; l++) {
        int n = WN >> (l + 5);
        if (n < 1)
            break;
        hmax[l].assign((size_t)n * n, -1e9f);
        hmin[l].assign((size_t)n * n, 1e9f);
        if (!l)
            parallelFor(n, 4, [&](int a, int b) {
                for (int z = a; z < b; z++)
                    for (int x = 0; x < n; x++) {
                        float hi = -1e9f, lo = 1e9f;
                        for (int j = -2; j < 34; j++)
                            for (int i = -2; i < 34; i++) {
                                float h = H[(size_t)std::clamp(z * 32 + j, 0, WN - 1) * WN + std::clamp(x * 32 + i, 0, WN - 1)];
                                hi = std::max(hi, h);
                                lo = std::min(lo, h);
                            }
                        hmax[0][(size_t)z * n + x] = hi + 3.2f;
                        hmin[0][(size_t)z * n + x] = lo - .6f;
                    }
            });
        else
            for (int z = 0; z < n; z++)
                for (int x = 0; x < n; x++)
                    for (int k = 0; k < 4; k++) {
                        size_t c = (size_t)(z * 2 + k / 2) * n * 2 + x * 2 + (k & 1);
                        hmax[l][(size_t)z * n + x] = std::max(hmax[l][(size_t)z * n + x], hmax[l - 1][c]);
                        hmin[l][(size_t)z * n + x] = std::min(hmin[l][(size_t)z * n + x], hmin[l - 1][c]);
                    }
    }
    // --- map image
    mapRGB.assign((size_t)mapN * mapN * 3, 0);
    for (int z = 0; z < mapN; z++)
        for (int x = 0; x < mapN; x++) {
            int i = x * 4 + 2, j = z * 4 + 2;
            float h = H[(size_t)j * WN + i], l = sat(.55f + (H[(size_t)j * WN + std::max(0, i - 4)] - h) * .05f +
                                                     (h - H[(size_t)std::min(WN - 1, j + 4) * WN + i]) * .03f);
            const uint8_t* s = &splat[((size_t)(j / 2) * 2048 + i / 2) * 4];
            Vec3 c = lerp({.30f, .38f, .24f}, {.16f, .27f, .16f}, s[3] / 255.f);
            c = lerp(c, {.62f, .54f, .38f}, s[2] / 255.f);
            c = lerp(c, {.42f, .41f, .40f}, s[0] / 255.f);
            c = lerp(c, {.85f, .87f, .9f}, smooth(420, 520, h));
            c *= .6f + l * .7f;
            if (h < WATER_Y)
                c = {.12f, .26f, .36f};
            float e = -99;
            int ty = 0;
            for (int b = -2; b < 2; b++)
                for (int a = -2; a < 2; a++) {
                    size_t q = (size_t)(j + b) * WN + i + a;
                    float v = edgeOf(road[q * 2 + 1]);
                    if (v > e) {
                        e = v;
                        ty = roadInfo[q * 4 + 2] / 32;
                    }
                }
            if (e > 0)
                c = ty == ROAD_HIGHWAY                                        ? Vec3{.95f, .93f, .86f}
                    : ty == ROAD_CIRCUIT || ty == ROAD_SM || ty == ROAD_PLAZA ? Vec3{.98f, .55f, .2f}
                    : ty == ROAD_MX                                           ? Vec3{.95f, .38f, .2f}
                    : ty == ROAD_GRAVEL                                       ? Vec3{.78f, .68f, .5f}
                                                                              : Vec3{.62f, .5f, .32f};
            for (int k = 0; k < 3; k++)
                mapRGB[((size_t)z * mapN + x) * 3 + k] = (uint8_t)(sat((&c.x)[k]) * 255);
        }
    // --- events
    auto E = [&](const char* id, const char* n, EventKind k, Category c, int p, int laps, int rivals) {
        EventDef e;
        e.id = id;
        e.name = n;
        e.kind = k;
        e.cat = c;
        e.path = p;
        e.laps = laps;
        e.rivals = rivals;
        if (p >= 0) {
            PathPt t = paths[p].at(2);
            e.start = t.p;
            e.start.y = height(t.p.x, t.p.z);
            e.heading = std::atan2(t.dir.x, t.dir.y);
            e.gate = paths[p].halfWidth;
        }
        events.push_back(e);
    };
    E("mx_race", "MX Park Kesselgrund: Rennen", EventKind::Race, Category::Motocross, pMx, 3, 5);
    E("mx_tt", "MX Park Kesselgrund: Zeitfahren", EventKind::TimeTrial, Category::Motocross, pMx, 3, 0);
    E("ring_race", "Ringkurs Falkenau: Rennen", EventKind::Race, Category::Superbike, pCi, 3, 5);
    E("ring_tt", "Ringkurs Falkenau: Zeitfahren", EventKind::TimeTrial, Category::Superbike, pCi, 3, 0);
    E("sm_race", "Supermoto Arena: Rennen", EventKind::Race, Category::Supermoto, pSm, 4, 5);
    E("enduro", "Enduro Wolfsschlucht", EventKind::Race, Category::Enduro, pEn, 1, 3);
    E("pass", "Bergprüfung Passstraße", EventKind::TimeTrial, Category::Naked, pPass, 1, 0);
    E("alm", "Adventure Almweg", EventKind::TimeTrial, Category::Adventure, pGr, 1, 0);
    for (int i = 0; i < 3; i++) {
        EventDef e;
        e.id = "trial" + std::to_string(i + 1);
        e.name = "Trial Sektion " + std::to_string(i + 1);
        e.kind = EventKind::Trial;
        e.cat = Category::Trial;
        e.path = i;
        e.laps = 1;
        e.rivals = 0;
        e.start = trialSections[i][0];
        Vec3 d = trialSections[i][1] - e.start;
        e.heading = std::atan2(d.x, d.z);
        events.push_back(e);
    }
    {
        EventDef e;
        e.id = "stunt";
        e.name = "Stuntpark: 90-Sekunden-Show";
        e.kind = EventKind::Stunt;
        e.cat = Category::Stunt;
        e.start = {cStunt.x - 40, 0, cStunt.y};
        e.start.y = height(e.start.x, e.start.z);
        e.heading = PI / 2;
        e.laps = 1;
        e.rivals = 0;
        events.push_back(e);
    }
    spawn = {cStunt.x, height(cStunt.x, cStunt.y - 4), cStunt.y - 4};
    spawnHeading = PI / 2;
    citySpawn = {cCity.x - 2.2f * BLK, 0, cCity.y - cityZ + 3 * BLK - 2};
    citySpawn.y = height(citySpawn.x, citySpawn.z);
    genSeconds = nowSec() - t0;
    P(100);
}
} // namespace tl
