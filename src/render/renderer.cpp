#include "renderer.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>
#include <cstring>
#include "core/jobs.h"
#include "core/profiler.h"
#include "core/util.h"

namespace tl {
// Mesa's llvmpipe never returns from some anisotropic lookups (seen with 23.2), so software renderers go without.
static void anisotropy(uint target, float n) {
    static const bool software = [] {
        const char* r = (const char*)glGetString(GL_RENDERER);
        return r && (strstr(r, "llvmpipe") || strstr(r, "softpipe"));
    }();
    if (!software)
        glTexParameterf(target, GL_TEXTURE_MAX_ANISOTROPY, n);
}

constexpr int MATN = 1024, MATL = 7, MATMIPS = 11, CELLSEG = 32;
constexpr size_t INST_BYTES = 12u << 20;

int Shader::u(const char* n) {
    auto i = loc.find(n);
    if (i != loc.end())
        return i->second;
    int l = glGetUniformLocation(id, n);
    loc[n] = l;
    return l;
}

void GfxSettings::preset(int q) {
    static const int S[] = {0, 1, 2, 3};
    shadows = S[q];
    grass = q;
    trees = q;
    ssao = q > 0;
    bloom = 1;
    motionBlur = q > 1 ? .6f : 0;
    scale = q == 0 ? .75f : 1;
}

// ------------------------------------------------------------ shaders with a binary cache
static uint64_t fnv(const std::string& s, uint64_t h = 1469598103934665603ull) {
    for (unsigned char c : s) {
        h ^= c;
        h *= 1099511628211ull;
    }
    return h;
}

static std::string preprocess(const std::string& f, int depth = 0) {
    std::string s, o;
    if (depth > 4 || !readFile(dataDir() + "/shaders/" + f, s)) {
        logf("shader file missing: %s", f.c_str());
        return "";
    }
    size_t p = 0;
    while (p < s.size()) {
        size_t e = s.find('\n', p);
        if (e == std::string::npos)
            e = s.size();
        std::string l = s.substr(p, e - p);
        if (l.rfind("#include", 0) == 0) {
            size_t a = l.find('"'), b = l.rfind('"');
            o += preprocess(l.substr(a + 1, b - a - 1), depth + 1);
        } else
            o += l + "\n";
        p = e + 1;
    }
    return o;
}

bool Renderer::build(const char* name, const char* vs, const char* fs, const char* defs) {
    std::string head = std::string("#version 330 core\n") + defs + "\n", v = head + preprocess(vs), f = head + preprocess(fs);
    uint64_t h = fnv(v + f + bin_);
    char fn[64];
    snprintf(fn, sizeof fn, "/shadercache/%016llx.bin", (unsigned long long)h);
    std::string path = userDir() + fn, blob;
    Shader s;
    s.id = glCreateProgram();
    int ok = 0;
    if (binOk_ && readFile(path, blob) && blob.size() > 4) {
        uint fmt;
        memcpy(&fmt, blob.data(), 4);
        glProgramBinary(s.id, fmt, blob.data() + 4, (int)blob.size() - 4);
        glGetProgramiv(s.id, GL_LINK_STATUS, &ok);
        while (glGetError()) {
        }
    }
    if (!ok) {
        glDeleteProgram(s.id);
        s.id = glCreateProgram();
        auto comp = [&](uint t, const std::string& src) {
            uint o = glCreateShader(t);
            const char* p = src.c_str();
            glShaderSource(o, 1, &p, nullptr);
            glCompileShader(o);
            int c = 0;
            glGetShaderiv(o, GL_COMPILE_STATUS, &c);
            if (!c) {
                char b[4096];
                glGetShaderInfoLog(o, sizeof b, nullptr, b);
                logf("shader %s: %s", name, b);
            }
            glAttachShader(s.id, o);
            return o;
        };
        uint a = comp(GL_VERTEX_SHADER, v), b = comp(GL_FRAGMENT_SHADER, f);
        if (binOk_)
            glProgramParameteri(s.id, GL_PROGRAM_BINARY_RETRIEVABLE_HINT, 1);
        glLinkProgram(s.id);
        glGetProgramiv(s.id, GL_LINK_STATUS, &ok);
        if (!ok) {
            char l[4096];
            glGetProgramInfoLog(s.id, sizeof l, nullptr, l);
            logf("link %s: %s", name, l);
            return false;
        }
        glDeleteShader(a);
        glDeleteShader(b);
        if (binOk_) {
            int n = 0;
            glGetProgramiv(s.id, GL_PROGRAM_BINARY_LENGTH, &n);
            if (n > 0) {
                std::string o((size_t)n + 4, 0);
                uint fmt = 0;
                glGetProgramBinary(s.id, n, nullptr, &fmt, &o[4]);
                memcpy(&o[0], &fmt, 4);
                writeFile(path, o.data(), o.size());
            }
        }
    }
    uint bi = glGetUniformBlockIndex(s.id, "Frame");
    if (bi != ~0u)
        glUniformBlockBinding(s.id, bi, 0);
    glUseProgram(s.id);
    static const std::pair<const char*, int> units[] = {
        {"tHeight", 0}, {"tInset", 1},  {"tNormal", 2}, {"tInsetN", 3}, {"tSplat", 4}, {"tRoad", 5},  {"tRoadInfo", 6},
        {"tAlb", 7},    {"tNrm", 8},    {"tShadow", 9}, {"tLeaf", 10},  {"tImpC", 11}, {"tImpN", 12}, {"tFont", 13},
        {"tBike", 12}, {"tMap", 14},   {"tNoise", 15}, {"tSrc", 0},    {"tHdr", 0},    {"tDepth", 1}, {"tAo", 2},    {"tBloom", 3}};
    for (auto& q : units) {
        int l = glGetUniformLocation(s.id, q.first);
        if (l >= 0)
            glUniform1i(l, q.second);
    }
    sh_[name] = s;
    return true;
}

Shader& Renderer::sh(const char* n) {
    Shader& s = sh_[n];
    glUseProgram(s.id);
    return s;
}

void Renderer::bindTex(int u, uint t, uint x) {
    glActiveTexture(GL_TEXTURE0 + u);
    glBindTexture(t, x);
}

static uint tex2(int w, int h, uint inf, uint fmt, uint type, const void* d, uint filt, uint wrap, bool mip = false) {
    uint t;
    glGenTextures(1, &t);
    glActiveTexture(GL_TEXTURE0 + 15);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, (int)inf, w, h, 0, fmt, type, d);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, (int)filt);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, (int)(mip ? GL_LINEAR_MIPMAP_LINEAR : filt));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, (int)wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, (int)wrap);
    if (mip) {
        glGenerateMipmap(GL_TEXTURE_2D);
        anisotropy(GL_TEXTURE_2D, 4);
        while (glGetError()) {
        }
    } else
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    return t;
}

static uint fbo(uint color, uint depth) {
    uint f;
    glGenFramebuffers(1, &f);
    glBindFramebuffer(GL_FRAMEBUFFER, f);
    if (color)
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
    if (depth)
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        logf("incomplete framebuffer");
    return f;
}

void Renderer::targets(int w, int h) {
    w = std::max(320, w);
    h = std::max(180, h);
    if (w == rw_ && h == rh_)
        return;
    rw_ = w;
    rh_ = h;
    uint ts[] = {tHdr_, tDepth_, tAo_, tAo2_, tLdr_}, fs[] = {fHdr_, fAo_, fAo2_, fLdr_};
    glDeleteTextures(5, ts);
    glDeleteFramebuffers(4, fs);
    glDeleteTextures(6, tB_);
    glDeleteFramebuffers(6, fB_);
    tHdr_ = tex2(w, h, GL_R11F_G11F_B10F, GL_RGB, GL_HALF_FLOAT, nullptr, GL_LINEAR, GL_CLAMP_TO_EDGE);
    tDepth_ = tex2(w, h, GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr, GL_NEAREST, GL_CLAMP_TO_EDGE);
    fHdr_ = fbo(tHdr_, tDepth_);
    tAo_ = tex2(w / 2, h / 2, GL_R8, GL_RED, GL_UNSIGNED_BYTE, nullptr, GL_LINEAR, GL_CLAMP_TO_EDGE);
    fAo_ = fbo(tAo_, 0);
    tAo2_ = tex2(w / 2, h / 2, GL_R8, GL_RED, GL_UNSIGNED_BYTE, nullptr, GL_LINEAR, GL_CLAMP_TO_EDGE);
    fAo2_ = fbo(tAo2_, 0);
    tLdr_ = tex2(w, h, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, GL_LINEAR, GL_CLAMP_TO_EDGE);
    fLdr_ = fbo(tLdr_, 0);
    for (int i = 0; i < 6; i++) {
        bw_[i] = std::max(2, w >> (i + 1));
        bh_[i] = std::max(2, h >> (i + 1));
        tB_[i] = tex2(bw_[i], bh_[i], GL_R11F_G11F_B10F, GL_RGB, GL_HALF_FLOAT, nullptr, GL_LINEAR, GL_CLAMP_TO_EDGE);
        fB_[i] = fbo(tB_[i], 0);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

GpuMesh Renderer::upload(const MeshData& m) {
    GpuMesh g;
    if (m.v.empty())
        return g;
    Vec3 a, b;
    m.bounds(a, b);
    g.center = (a + b) * .5f;
    for (auto& v : m.v)
        g.radius = std::max(g.radius * (&v != &m.v[0]), length(v.p - g.center));
    g.count = (int)m.i.size();
    glGenVertexArrays(1, &g.vao);
    glBindVertexArray(g.vao);
    glGenBuffers(1, &g.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, g.vbo);
    glBufferData(GL_ARRAY_BUFFER, (std::ptrdiff_t)(m.v.size() * sizeof(Vtx)), m.v.data(), GL_STATIC_DRAW);
    glGenBuffers(1, &g.ibo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (std::ptrdiff_t)(m.i.size() * 4), m.i.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, 0, sizeof(Vtx), (void*)0);
    glVertexAttribPointer(1, 4, 0x1400, 1, sizeof(Vtx), (void*)12);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, 1, sizeof(Vtx), (void*)16);
    glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, 1, sizeof(Vtx), (void*)20);
    for (uint i = 0; i < 4; i++)
        glEnableVertexAttribArray(i);
    if (m.uv.size() == m.v.size()) {
        glGenBuffers(1, &g.uvbo);
        glBindBuffer(GL_ARRAY_BUFFER, g.uvbo);
        glBufferData(GL_ARRAY_BUFFER, (std::ptrdiff_t)(m.uv.size() * sizeof(Vec3)), m.uv.data(), GL_STATIC_DRAW);
        glVertexAttribPointer(11, 3, GL_FLOAT, 0, sizeof(Vec3), (void*)0);
        glEnableVertexAttribArray(11);
    }
    glBindVertexArray(0);
    return g;
}

uint Renderer::uploadTex(const TexSet& s) {
    uint t = 0;
    glGenTextures(1, &t);
    bindTex(12, GL_TEXTURE_2D_ARRAY, t);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, s.size, s.size, s.layers, 0, GL_RGBA, GL_UNSIGNED_BYTE, s.px.data());
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    return t;
}

void Renderer::destroyTex(uint& t) {
    if (t)
        glDeleteTextures(1, &t);
    t = 0;
}

void Renderer::destroy(GpuMesh& m) {
    if (!m.vao)
        return;
    glDeleteVertexArrays(1, &m.vao);
    glDeleteBuffers(1, &m.vbo);
    glDeleteBuffers(1, &m.ibo);
    if (m.uvbo)
        glDeleteBuffers(1, &m.uvbo);
    m = GpuMesh{};
}

// Ring buffer for all per-frame instance data: written unsynchronised, orphaned on wrap, never stalls the GPU.
size_t Renderer::stream(const void* d, size_t n) {
    glBindBuffer(GL_ARRAY_BUFFER, inst_);
    if (n > INST_BYTES)
        n = INST_BYTES;
    if (instPos_ + n > INST_BYTES) {
        glBufferData(GL_ARRAY_BUFFER, INST_BYTES, nullptr, GL_STREAM_DRAW);
        instPos_ = 0;
    }
    void* p = glMapBufferRange(GL_ARRAY_BUFFER, (std::ptrdiff_t)instPos_, (std::ptrdiff_t)n,
                               GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_RANGE_BIT | GL_MAP_UNSYNCHRONIZED_BIT);
    if (p) {
        memcpy(p, d, n);
        glUnmapBuffer(GL_ARRAY_BUFFER);
    }
    size_t o = instPos_;
    instPos_ += (n + 255) & ~size_t(255);
    return o;
}

void Renderer::bindInst(size_t off, int kind) { // 0 mesh (mat4 + 3 vec4), 1 tree (2 vec4), 2 particle (3 vec4)
    int n = kind == 0 ? 7 : kind == 1 ? 2 : 3, st = n * 16;
    for (int i = 0; i < n; i++) {
        glEnableVertexAttribArray(4 + i);
        glVertexAttribPointer(4 + i, 4, GL_FLOAT, 0, st, (void*)(off + i * 16));
        glVertexAttribDivisor(4 + i, 1);
    }
}

void Renderer::full() {
    glBindVertexArray(emptyVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

void Renderer::gpuBegin(const char* n) {
    gqCur_ = -1;
    for (size_t i = 0; i < gq_.size(); i++)
        if (!strcmp(gq_[i].name, n))
            gqCur_ = (int)i;
    if (gqCur_ < 0) {
        GpuQ q;
        q.name = n;
        glGenQueries(4, q.q);
        gq_.push_back(q);
        gqCur_ = (int)gq_.size() - 1;
    }
    GpuQ& q = gq_[gqCur_];
    int k = frame_ & 3;
    if (q.used[k]) {
        int av = 0;
        glGetQueryObjectiv(q.q[k], GL_QUERY_RESULT_AVAILABLE, &av);
        if (av) {
            uint64_t t = 0;
            glGetQueryObjectui64v(q.q[k], GL_QUERY_RESULT, &t);
            auto& r = prof().row(n, true);
            r.acc = t * 1e-6;
            r.gpu = r.gpu * .9 + r.acc * .1;
        }
    }
    glBeginQuery(GL_TIME_ELAPSED, q.q[k]);
    q.used[k] = true;
}

void Renderer::gpuEnd() { glEndQuery(GL_TIME_ELAPSED); }

// ------------------------------------------------------------ font atlas: distance to pen strokes, so text stays sharp at any size
constexpr int FC = 16, FCELL = 64;
static std::vector<uint32_t> gCps;
std::vector<float> gFontAdv;
static std::unordered_map<uint32_t, int> gGlyph;

Vec4 fontUV(uint32_t cp) {
    auto i = gGlyph.find(cp);
    int k = i == gGlyph.end() ? 0 : i->second;
    float s = 1.f / FC;
    return {(k % FC) * s, (k / FC) * s, s, s};
} // cell spans x -pad..1.2, y -.36..1.0

static std::vector<uint8_t> fontAtlas() {
    gCps.clear();
    for (uint32_t c = 32; c < 127; c++)
        gCps.push_back(c);
    for (uint32_t c : {0xC4u, 0xD6u, 0xDCu, 0xE4u, 0xF6u, 0xFCu, 0xDFu, 0xB0u, 0xB7u, 0xD7u, 0x2022u, 0x2013u, 0x25B6u})
        gCps.push_back(c);
    int N = FC * FCELL;
    std::vector<uint8_t> t((size_t)N * N, 0);
    for (size_t k = 0; k < gCps.size(); k++) {
        gGlyph[gCps[k]] = (int)k;
        auto& st = glyphStrokes(gCps[k]);
        int ox = (int)(k % FC) * FCELL, oy = (int)(k / FC) * FCELL;
        for (int y = 0; y < FCELL; y++)
            for (int x = 0; x < FCELL; x++) {
                Vec2 p{(x + .5f) / FCELL * 1.36f - FONT_PAD, 1.f - (y + .5f) / FCELL * 1.36f};
                float d = 1;
                for (auto& s : st) {
                    Vec2 e = s.b - s.a, q = p - s.a;
                    float l = dot(e, e), u = l > 0 ? sat(dot(q, e) / l) : 0;
                    d = std::min(d, length(q - e * u));
                }
                t[(size_t)(oy + y) * N + ox + x] = (uint8_t)(sat(.5f + (.045f - d) * 3.4f) * 255);
            }
    }
    return t;
}

bool Renderer::init(int w, int h, const GfxSettings& s) {
    if (!glLoad())
        return false;
    gpuName = std::string((const char*)glGetString(GL_RENDERER)) + " / GL " + (const char*)glGetString(GL_VERSION);
    logf("GPU: %s", gpuName.c_str());
    bin_ = gpuName;
    makeDirs(userDir() + "/shadercache");
    int nf = 0;
    if (glGetProgramBinary && glProgramBinary && glProgramParameteri)
        glGetIntegerv(GL_NUM_PROGRAM_BINARY_FORMATS, &nf);
    while (glGetError()) {
    }
    binOk_ = nf > 0;
    gfx = s;
    scale_ = s.scale;
    double t0 = nowSec();

    struct D {
        const char *n, *v, *f, *d;
    };

    const D ds[] = {{"terrain", "terrain.vert", "terrain.frag", ""},
                    {"mesh", "mesh.vert", "mesh.frag", ""},
                    {"meshT", "mesh.vert", "mesh.frag", "#define PICTURES"},
                    {"depth", "depth.vert", "depth.frag", ""},
                    {"tree", "tree.vert", "tree.frag", ""},
                    {"treeD", "tree.vert", "tree.frag", "#define DEPTH"},
                    {"treeB", "tree.vert", "tree.frag", "#define BAKE"},
                    {"imp", "impostor.vert", "impostor.frag", ""},
                    {"impD", "impostor.vert", "impostor.frag", "#define DEPTH"},
                    {"grass", "grass.vert", "grass.frag", ""},
                    {"sky", "full.vert", "sky.frag", ""},
                    {"water", "water.vert", "water.frag", ""},
                    {"part", "particle.vert", "particle.frag", ""},
                    {"skid", "skid.vert", "skid.frag", ""},
                    {"ssao", "full.vert", "ssao.frag", ""},
                    {"blur", "full.vert", "blur4.frag", ""},
                    {"down", "full.vert", "down.frag", ""},
                    {"up", "full.vert", "up.frag", ""},
                    {"comp", "full.vert", "composite.frag", ""},
                    {"fxaa", "full.vert", "fxaa.frag", ""},
                    {"ui", "ui.vert", "ui.frag", ""}};
    for (auto& d : ds)
        if (!build(d.n, d.v, d.f, d.d))
            return false;
    logf("shaders ready in %.2f s (%s)", nowSec() - t0, binOk_ ? "binary cache on" : "no binary cache");
    glGenVertexArrays(1, &emptyVao_);
    glGenBuffers(1, &ubo_);
    glBindBuffer(GL_UNIFORM_BUFFER, ubo_);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(UBO), nullptr, GL_STREAM_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, ubo_);
    glGenBuffers(1, &inst_);
    glBindBuffer(GL_ARRAY_BUFFER, inst_);
    glBufferData(GL_ARRAY_BUFFER, INST_BYTES, nullptr, GL_STREAM_DRAW);
    auto vao = [&](const void* v, size_t nv, const std::vector<uint32_t>& ix, int comps) {
        uint a, b, c;
        glGenVertexArrays(1, &a);
        glBindVertexArray(a);
        glGenBuffers(1, &b);
        glBindBuffer(GL_ARRAY_BUFFER, b);
        glBufferData(GL_ARRAY_BUFFER, (std::ptrdiff_t)nv, v, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, comps, GL_FLOAT, 0, comps * 4, nullptr);
        if (!ix.empty()) {
            glGenBuffers(1, &c);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, c);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, (std::ptrdiff_t)(ix.size() * 4), ix.data(), GL_STATIC_DRAW);
        }
        return a;
    };
    {
        std::vector<Vec2> v;
        std::vector<uint32_t> ix;
        for (int z = 0; z <= CELLSEG; z++)
            for (int x = 0; x <= CELLSEG; x++)
                v.push_back({x / (float)CELLSEG, z / (float)CELLSEG});
        for (int z = 0; z < CELLSEG; z++)
            for (int x = 0; x < CELLSEG; x++) {
                uint32_t a = z * (CELLSEG + 1) + x, b = a + 1, c = a + CELLSEG + 1, d = c + 1;
                if ((x + z) & 1)
                    ix.insert(ix.end(), {a, c, b, b, c, d});
                else
                    ix.insert(ix.end(), {a, c, d, a, d, b});
            }
        gridN_ = (uint)ix.size();
        gridVao_ = vao(v.data(), v.size() * 8, ix, 2);
    }
    {
        float q[] = {0, 0, 1, 0, 0, 1, 1, 1};
        quadVao_ = vao(q, sizeof q, {}, 2);
        float i[] = {-1, 0, 1, 0, -1, 1, 1, 1};
        impVao_ = vao(i, sizeof i, {}, 2);
        float p[] = {-1, -1, 1, -1, -1, 1, 1, 1};
        partVao_ = vao(p, sizeof p, {}, 2);
    }
    {
        std::vector<Vec4> v;
        Rng r(8);
        for (int b = 0; b < 6; b++) {
            float ox = r.range(-.15f, .15f), oz = r.range(-.15f, .15f), hh = r.range(.24f, .46f), w2 = r.range(.010f, .016f),
                  lx = r.range(-.12f, .12f), lz = r.range(.05f, .16f), a = r.f() * 6.28f, c = std::cos(a), s2 = std::sin(a);
            auto P = [&](float side, float t) {
                float x = side * w2 * (1 - t * .75f) + lx * t * t, z = lz * t * t;
                return Vec4{ox + x * c - z * s2, hh * t, oz + x * s2 + z * c, (float)b};
            };
            Vec4 a0 = P(-1, 0), a1 = P(1, 0), m0 = P(-1, .55f), m1 = P(1, .55f), tp = P(0, 1);
            for (auto& q : {a0, a1, m1, a0, m1, m0, m0, m1, tp})
                v.push_back(q);
        }
        grassCount_ = (int)v.size();
        grassVao_ = vao(v.data(), v.size() * 16, {}, 4);
    }
    glGenVertexArrays(1, &uiVao_);
    glBindVertexArray(uiVao_);
    glGenBuffers(1, &uiVbo_);
    glBindBuffer(GL_ARRAY_BUFFER, uiVbo_);
    for (uint i = 0; i < 3; i++) {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, 4, GL_FLOAT, 0, 48, (void*)(size_t)(i * 16));
    }
    glGenVertexArrays(1, &skidVao_);
    glBindVertexArray(skidVao_);
    glGenBuffers(1, &skidVbo_);
    glBindBuffer(GL_ARRAY_BUFFER, skidVbo_);
    for (uint i = 0; i < 2; i++) {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, 4, GL_FLOAT, 0, 32, (void*)(size_t)(i * 16));
    }
    glBindVertexArray(0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    auto fa = fontAtlas();
    tFont_ = tex2(FC * FCELL, FC * FCELL, GL_R8, GL_RED, GL_UNSIGNED_BYTE, fa.data(), GL_LINEAR, GL_CLAMP_TO_EDGE);
    std::vector<uint8_t> lf(leafTexture(512));
    tLeaf_ = tex2(512, 512, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, lf.data(), GL_LINEAR, GL_CLAMP_TO_EDGE, true);
    for (int k = 0; k < TREE_KINDS; k++)
        treeMesh_[k] = upload(buildTree(k, tinfo_[k]));
    for (int k = 0; k < OBS_KINDS; k++)
        for (int v = 0; v < (k == OBS_HOUSE || k == OBS_STAND ? 6 : k == OBS_TOWER ? 16 : k == OBS_CONTAINER ? 3 : 2); v++)
            prop_[k * 16 + v] = upload(buildProp(k, v));
    applySettings(s);
    outW_ = w;
    outH_ = h;
    targets((int)(w * scale_), (int)(h * scale_));
    genMaterials();
    return true;
}

void Renderer::applySettings(const GfxSettings& s) {
    if (s.scale != gfx.scale || !s.dynamicRes)
        scale_ = s.scale;
    gfx = s;
    static const int N[] = {1024, 1024, 2048, 3072};
    int n = N[std::clamp(gfx.shadows, 0, 3)];
    if (n != shadowN_) {
        shadowN_ = n;
        glDeleteTextures(1, &tShadow_);
        glDeleteFramebuffers(3, fShadow_);
        glGenTextures(1, &tShadow_);
        bindTex(9, GL_TEXTURE_2D_ARRAY, tShadow_);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT24, n, n, 3, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
        glGenFramebuffers(3, fShadow_);
        for (int i = 0; i < 3; i++) {
            glBindFramebuffer(GL_FRAMEBUFFER, fShadow_[i]);
            glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, tShadow_, 0, i);
            uint none = GL_NONE;
            glDrawBuffers(1, &none);
            glReadBuffer(GL_NONE);
            glClear(GL_DEPTH_BUFFER_BIT);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        frame_ = 0;
    }
}

// ------------------------------------------------------------ materials: synthesised on worker threads, streamed coarse-to-fine
static float tv(float x, float y, int P, uint32_t s) {
    float fx = std::floor(x), fy = std::floor(y);
    int ix = (int)fx, iy = (int)fy;
    float u = x - fx, v = y - fy;
    u = u * u * (3 - 2 * u);
    v = v * v * (3 - 2 * v);
    auto H = [&](int a, int b) {
        return hash01(((a % P) + P) % P, ((b % P) + P) % P, s);
    };
    return lerpf(lerpf(H(ix, iy), H(ix + 1, iy), u), lerpf(H(ix, iy + 1), H(ix + 1, iy + 1), u), v);
}

static float tf(float u, float v, int P, int oct, uint32_t s) {
    float r = 0, a = .5f, n = 0;
    for (int i = 0; i < oct; i++) {
        r += a * tv(u * P, v * P, P, s + i);
        n += a;
        a *= .5f;
        P *= 2;
    }
    return r / n;
}

static float worley(float u, float v, int P, uint32_t s, float& id, float& f2) {
    float x = u * P, y = v * P;
    int ix = (int)std::floor(x), iy = (int)std::floor(y);
    float b = 9;
    f2 = 9;
    for (int j = -1; j <= 1; j++)
        for (int i = -1; i <= 1; i++) {
            int cx = ((ix + i) % P + P) % P, cy = ((iy + j) % P + P) % P;
            float dx = ix + i + hash01(cx, cy, s) - x, dy = iy + j + hash01(cx, cy, s + 1) - y, d = dx * dx + dy * dy;
            if (d < b) {
                f2 = b;
                b = d;
                id = hash01(cx, cy, s + 2);
            } else
                f2 = std::min(f2, d);
        }
    f2 = std::sqrt(f2);
    return std::sqrt(b);
}

void Renderer::genMaterials() {
    for (auto* pt : {&tAlb_, &tNrm_}) {
        glGenTextures(1, pt);
        bindTex(7, GL_TEXTURE_2D_ARRAY, *pt);
        static const uint8_t avg[MATL][4] = {{78, 88, 44, 128},    {112, 88, 64, 128}, {120, 116, 110, 128}, {178, 152, 112, 128},
                                             {132, 124, 112, 128}, {78, 78, 80, 128},  {92, 72, 48, 128}};
        for (int l = 0, n = MATN; l < MATMIPS; l++, n = std::max(1, n / 2)) {
            std::vector<uint8_t> z((size_t)n * n * 4 * MATL);
            for (int k = 0; k < MATL; k++)
                for (int i = 0; i < n * n; i++) {
                    uint8_t* p = &z[((size_t)k * n * n + i) * 4];
                    if (pt == &tAlb_)
                        for (int c = 0; c < 4; c++)
                            p[c] = avg[k][c];
                    else {
                        p[0] = p[1] = 128;
                        p[2] = 217;
                        p[3] = 255;
                    }
                }
            glTexImage3D(GL_TEXTURE_2D_ARRAY, l, pt == &tAlb_ ? (int)GL_SRGB8_ALPHA8 : (int)GL_RGBA8, n, n, MATL, 0, GL_RGBA,
                         GL_UNSIGNED_BYTE, z.data());
        }
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        anisotropy(GL_TEXTURE_2D_ARRAY, 8);
        while (glGetError()) {
        }
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_BASE_LEVEL, 5);
    }
    streamLevel_ = MATMIPS;
    for (int m = 0; m < MATL; m++) {
        mats_.emplace_back(new MatJob);
        MatJob* J = mats_.back().get();
        jobAsync(
            [J, m] {
                const int N = MATN;
                std::vector<float> h((size_t)N * N);
                std::vector<Vec3> col((size_t)N * N);
                std::vector<float> ro((size_t)N * N, .9f);
                auto lp = [](Vec3 a, Vec3 b, float t) {
                    return lerp(a, b, sat(t));
                };
                for (int y = 0; y < N; y++)
                    for (int x = 0; x < N; x++) {
                        float u = (x + .5f) / N, v = (y + .5f) / N;
                        size_t i = (size_t)y * N + x;
                        float H = 0, id = 0, f2;
                        Vec3 c;
                        float R = .9f;
                        switch (m) {
                        case 0: {
                            float n = tf(u, v, 6, 5, 11);
                            H = .25f * n;
                            c = lp({.20f, .19f, .10f}, {.30f, .33f, .14f}, n * 1.4f - .2f);
                            break;
                        }
                        case 1: {
                            float n = tf(u, v, 5, 7, 21), w = worley(u, v, 38, 24, id, f2),
                                  st = id > .62f ? sat(1 - w * 2.6f) : 0, w2 = worley(u, v, 110, 27, id, f2),
                                  s2 = id > .5f ? sat(1 - w2 * 2.4f) : 0;
                            H = n * .55f + std::sqrt(st) * .35f + s2 * .10f;
                            c = lp({.30f, .215f, .14f}, {.55f, .43f, .31f}, n * 1.5f - .3f);
                            c = lp(c, {.60f, .54f, .47f}, st * .7f);
                            R = .95f;
                            break;
                        }
                        case 2: {
                            float n = tf(u, v, 4, 8, 31), wx = tf(u, v, 5, 5, 34) - .5f,
                                  st = .5f + .5f * std::sin((v * 9 + wx * 5.5f + n * 1.6f) * 2 * PI),
                                  rd = 1 - std::fabs(tf(u + .06f * wx, v, 6, 7, 37) * 2 - 1),
                                  fr = smooth(.90f, .985f, 1 - std::fabs(tf(u, v, 5, 6, 36) * 2 - 1));
                            H = n * .45f + std::pow(rd, 3.f) * .45f + st * .16f - fr * .22f;
                            c = lp({.31f, .30f, .29f}, {.62f, .59f, .55f}, n * .9f + rd * .35f + st * .14f - .25f);
                            c = c * (1 - .45f * fr);
                            float mo = smooth(.55f, .75f, tf(u, v, 5, 5, 39));
                            c = lp(c, {.34f, .37f, .22f}, mo * .45f);
                            R = .88f;
                            break;
                        }
                        case 3: {
                            float n = tf(u, v, 4, 5, 41),
                                  rp = .5f + .5f * std::sin((v * 22 + n * 2.2f + .7f * tf(u, v, 6, 3, 44)) * 2 * PI),
                                  g = tv(u * 400, v * 400, 400, 45);
                            H = rp * .45f + n * .4f + g * .06f;
                            c = lp({.60f, .49f, .34f}, {.80f, .69f, .50f}, n * .8f + rp * .22f + g * .18f - .1f);
                            R = .93f;
                            break;
                        }
                        case 4: {
                            float w = worley(u, v, 46, 51, id, f2), e = sat((f2 - w) * 3.2f), i1 = id,
                                  w2 = worley(u, v, 100, 54, id, f2), e2 = sat((f2 - w2) * 3);
                            float n = tf(u, v, 6, 5, 57);
                            bool big = i1 > .35f;
                            H = big ? .35f + .65f * std::sqrt(e) : .4f * e2;
                            c = lp({.38f, .35f, .31f}, {.70f, .66f, .60f}, (big ? i1 : id) * .8f + n * .4f - .15f) *
                                (.55f + .45f * (big ? e : e2));
                            R = .92f;
                            break;
                        }
                        case 5: {
                            float w = worley(u, v, 150, 61, id, f2), e = sat(1.2f - w * 1.7f), i1 = id, n = tf(u, v, 5, 5, 64);
                            H = .5f + .42f * e * (.5f + i1 * .5f);
                            c = lp({.225f, .225f, .235f}, {.37f, .37f, .375f}, n * .55f + i1 * e * .55f);
                            c = c * 1.12f;
                            R = .80f - .08f * e;
                            break;
                        }
                        default: {
                            float n = tf(u, v, 6, 6, 71);
                            H = .3f * n;
                            c = lp({.20f, .145f, .09f}, {.34f, .26f, .17f}, n * 1.4f - .2f);
                        }
                        }
                        h[i] = H;
                        col[i] = c;
                        ro[i] = R;
                    }
                if (m == 0 || m == 6) {
                    Rng r(700 + m);
                    int cnt = m == 0 ? 26000 : 5200;
                    for (int k = 0; k < cnt; k++) {
                        float x = r.f() * N, y = r.f() * N, a = r.f() * 2 * PI, L = m == 0 ? r.range(16, 46) : r.range(12, 26),
                              w = m == 0 ? r.range(.9f, 1.9f) : r.range(3, 7), z = k / (float)cnt * .55f + .3f;
                        Vec3 c = m == 0 ? lerp({.24f, .30f, .11f}, {.52f, .56f, .26f}, r.f())
                                        : lerp({.36f, .22f, .10f}, {.62f, .44f, .22f}, r.f());
                        if (m == 0 && r.f() < .16f)
                            c = {.62f, .56f, .34f};
                        if (m == 6 && r.f() < .25f) {
                            w = 1.2f;
                            L = r.range(20, 60);
                            c = {.36f, .28f, .20f};
                        }
                        float bend = r.range(-.02f, .02f), ca = std::cos(a), sa = std::sin(a);
                        for (float t = 0; t < L; t += .6f) {
                            a += bend;
                            ca = std::cos(a);
                            sa = std::sin(a);
                            x += ca * .6f;
                            y += sa * .6f;
                            float q = t / L, hw = m == 0 ? w * (1 - q * .8f) : w * std::sin(PI * sat(q + .03f));
                            for (float s = -hw; s <= hw; s += .6f) {
                                int X = ((int)(x - sa * s) % N + N) % N, Y = ((int)(y + ca * s) % N + N) % N;
                                size_t i = (size_t)Y * N + X;
                                float hh = z + q * .15f;
                                if (hh < h[i] - .05f)
                                    continue;
                                h[i] = hh;
                                col[i] = c * ((m == 0 ? .55f + .5f * q : .8f) + (std::fabs(s) < .7f ? .1f : 0) + z * .2f);
                                ro[i] = m == 0 ? .75f : .85f;
                            }
                        }
                    }
                }
                J->mips.resize(MATMIPS);
                Mip& M = J->mips[0];
                M.a.resize((size_t)N * N * 4);
                M.n.resize((size_t)N * N * 4);
                static const float bump[MATL] = {5, 7, 11, 5, 9, 2.6f, 6};
                auto enc = [](float c) {
                    return (uint8_t)(std::pow(sat(c), 1 / 1.0f) * 255);
                };
                for (int y = 0; y < N; y++)
                    for (int x = 0; x < N; x++) {
                        size_t i = (size_t)y * N + x;
                        float dx = h[(size_t)y * N + (x + 1) % N] - h[(size_t)y * N + (x + N - 1) % N],
                              dy = h[(size_t)((y + 1) % N) * N + x] - h[(size_t)((y + N - 1) % N) * N + x];
                        Vec3 n = normalize(Vec3{-dx * bump[m], -dy * bump[m], 1.6f}, {0, 0, 1});
                        uint8_t* a = &M.a[i * 4];
                        a[0] = enc(col[i].x);
                        a[1] = enc(col[i].y);
                        a[2] = enc(col[i].z);
                        a[3] = enc(h[i]);
                        uint8_t* b = &M.n[i * 4];
                        b[0] = (uint8_t)(n.x * 127 + 128);
                        b[1] = (uint8_t)(n.y * 127 + 128);
                        b[2] = enc(ro[i]);
                        b[3] = 255;
                    }
                for (int l = 1; l < MATMIPS; l++) {
                    int n = N >> l, s = n * 2;
                    Mip &A = J->mips[l - 1], &B = J->mips[l];
                    B.a.resize((size_t)n * n * 4);
                    B.n.resize((size_t)n * n * 4);
                    for (int y = 0; y < n; y++)
                        for (int x = 0; x < n; x++)
                            for (int c = 0; c < 4; c++) {
                                auto P = [&](std::vector<uint8_t>& q) {
                                    return (uint8_t)((q[((size_t)y * 2 * s + x * 2) * 4 + c] +
                                                      q[((size_t)y * 2 * s + x * 2 + 1) * 4 + c] +
                                                      q[((size_t)(y * 2 + 1) * s + x * 2) * 4 + c] +
                                                      q[((size_t)(y * 2 + 1) * s + x * 2 + 1) * 4 + c] + 2) /
                                                     4);
                                };
                                B.a[((size_t)y * n + x) * 4 + c] = P(A.a);
                                B.n[((size_t)y * n + x) * 4 + c] = P(A.n);
                            }
                }
                J->ready.store(true, std::memory_order_release);
            },
            &matCount_);
    }
}

void Renderer::pumpStream() { // upload budget: 512 KiB per frame
    stats.streamed = 0;
    if (streamLevel_ <= 0 || matCount_.load() > 0)
        return;
    int budget = 512 * 1024;
    while (budget > 0 && streamLevel_ > 0) {
        int l = streamLevel_ - 1, n = std::max(1, MATN >> l), rows = std::clamp(budget / (n * 8), 1, n - streamRow_);
        Mip& M = mats_[streamLayer_]->mips[l];
        bindTex(7, GL_TEXTURE_2D_ARRAY, tAlb_);
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY, l, 0, streamRow_, streamLayer_, n, rows, 1, GL_RGBA, GL_UNSIGNED_BYTE,
                        &M.a[(size_t)streamRow_ * n * 4]);
        bindTex(8, GL_TEXTURE_2D_ARRAY, tNrm_);
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY, l, 0, streamRow_, streamLayer_, n, rows, 1, GL_RGBA, GL_UNSIGNED_BYTE,
                        &M.n[(size_t)streamRow_ * n * 4]);
        budget -= rows * n * 8;
        stats.streamed += rows * n * 8;
        streamRow_ += rows;
        if (streamRow_ >= n) {
            streamRow_ = 0;
            if (++streamLayer_ >= MATL) {
                streamLayer_ = 0;
                streamLevel_ = l;
                if (l <= 5)
                    for (auto t : {tAlb_, tNrm_}) {
                        bindTex(7, GL_TEXTURE_2D_ARRAY, t);
                        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_BASE_LEVEL, l);
                    }
            }
        }
    }
    if (streamLevel_ <= 0) {
        mats_.clear();
        logf("material streaming complete at %.1f s", nowSec());
    }
}

bool Renderer::loadWorld(World* w) {
    {
        std::vector<uint8_t> n(256 * 256);
        Rng r(77);
        for (auto& v : n)
            v = (uint8_t)(r.f() * 255.99f);
        tNoise_ = tex2(256, 256, GL_R8, GL_RED, GL_UNSIGNED_BYTE, n.data(), GL_LINEAR, GL_REPEAT);
    }
    w_ = w;
    tH_ = tex2(WN, WN, GL_R32F, GL_RED, GL_FLOAT, w->H.data(), GL_LINEAR, GL_CLAMP_TO_EDGE);
    tSplat_ = tex2(2048, 2048, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, w->splat.data(), GL_LINEAR, GL_CLAMP_TO_EDGE, true);
    tRoad_ = tex2(WN, WN, GL_RG16_SNORM, GL_RG, GL_SHORT, w->road.data(), GL_LINEAR, GL_CLAMP_TO_EDGE);
    tInfo_ = tex2(WN, WN, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, w->roadInfo.data(), GL_LINEAR, GL_CLAMP_TO_EDGE);
    tMap_ = tex2(w->mapN, w->mapN, GL_RGB8, GL_RGB, GL_UNSIGNED_BYTE, w->mapRGB.data(), GL_LINEAR, GL_CLAMP_TO_EDGE, true);
    auto enc = [](float g) {
        g = clampf(g, -2, 2);
        return (uint8_t)std::lround((sgn(g) * std::sqrt(std::fabs(g) * .5f) * .5f + .5f) * 255);
    }; // slope, square-root coded: precise near flat
    {
        std::vector<uint8_t> n((size_t)WN * WN * 2);
        parallelFor(WN, 32, [&](int a, int b) {
            for (int z = a; z < b; z++)
                for (int x = 0; x < WN; x++) {
                    auto H = [&](int X, int Z) {
                        return w->H[(size_t)std::clamp(Z, 0, WN - 1) * WN + std::clamp(X, 0, WN - 1)];
                    };
                    size_t i = ((size_t)z * WN + x) * 2;
                    n[i] = enc((H(x - 1, z) - H(x + 1, z)) / 4);
                    n[i + 1] = enc((H(x, z - 1) - H(x, z + 1)) / 4);
                }
        });
        tN_ = tex2(WN, WN, GL_RG8, GL_RG, GL_UNSIGNED_BYTE, n.data(), GL_LINEAR, GL_CLAMP_TO_EDGE, true);
    }
    auto arr = [&](uint& t, uint inf, uint fmt, uint type, int unit) {
        glGenTextures(1, &t);
        bindTex(unit, GL_TEXTURE_2D_ARRAY, t);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, (int)inf, INSET_N, INSET_N, INSET_COUNT, 0, fmt, type, nullptr);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    };
    arr(tInset_, GL_R32F, GL_RED, GL_FLOAT, 1);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_LEVEL, 0);
    arr(tInsetN_, GL_RG8, GL_RG, GL_UNSIGNED_BYTE, 3);
    for (int k = 0; k < INSET_COUNT; k++) {
        auto& in = w->inset[k];
        insetU_[k] = {in.x0, in.z0, 0, 0};
        bindTex(1, GL_TEXTURE_2D_ARRAY, tInset_);
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, k, INSET_N, INSET_N, 1, GL_RED, GL_FLOAT, in.h.data());
        std::vector<uint8_t> n((size_t)INSET_N * INSET_N * 2);
        for (int z = 0; z < INSET_N; z++)
            for (int x = 0; x < INSET_N; x++) {
                auto H = [&](int X, int Z) {
                    return in.h[(size_t)std::clamp(Z, 0, INSET_N - 1) * INSET_N + std::clamp(X, 0, INSET_N - 1)];
                };
                size_t i = ((size_t)z * INSET_N + x) * 2;
                n[i] = enc(H(x - 1, z) - H(x + 1, z));
                n[i + 1] = enc(H(x, z - 1) - H(x, z + 1));
            }
        bindTex(3, GL_TEXTURE_2D_ARRAY, tInsetN_);
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, k, INSET_N, INSET_N, 1, GL_RG, GL_UNSIGNED_BYTE, n.data());
    }
    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    anisotropy(GL_TEXTURE_2D_ARRAY, 4);
    while (glGetError()) {
    }
    // forest: every tree of the map in one static buffer, 256 m chunks
    const int C = 32;
    std::vector<std::vector<TreeGpu>> tmp(C * C);
    chunks_.assign(C * C, {});
    parallelFor(C * C, 4, [&](int a, int b) {
        std::vector<TreeInst> v;
        for (int i = a; i < b; i++) {
            int cx = (i % C - C / 2) * 4, cz = (i / C - C / 2) * 4;
            TreeChunk& q = chunks_[i];
            q.mn = {1e9f, 1e9f, 1e9f};
            q.mx = -q.mn;
            for (int z = 0; z < 4; z++)
                for (int x = 0; x < 4; x++) {
                    w->trees(cx + x, cz + z, v);
                    for (auto& t : v) {
                        TreeGpu g;
                        g.a = {t.p.x, t.p.y, t.p.z, t.scale};
                        g.b = {t.yaw, t.tint, (float)t.kind, 1};
                        tmp[i].push_back(g);
                        q.mn = vmin(q.mn, t.p - Vec3{4, 1, 4});
                        q.mx = vmax(q.mx, t.p + Vec3{4, 15, 4});
                    }
                }
        }
    });
    trees_.clear();
    for (int i = 0; i < C * C; i++) {
        chunks_[i].first = (int)trees_.size();
        chunks_[i].count = (int)tmp[i].size();
        trees_.insert(trees_.end(), tmp[i].begin(), tmp[i].end());
    }
    glGenBuffers(1, &treeVbo_);
    glBindBuffer(GL_ARRAY_BUFFER, treeVbo_);
    glBufferData(GL_ARRAY_BUFFER, (std::ptrdiff_t)(trees_.size() * sizeof(TreeGpu)), trees_.data(), GL_STATIC_DRAW);
    logf("forest: %zu trees, %.1f MB", trees_.size(), trees_.size() * sizeof(TreeGpu) / 1048576.0);
    float x0 = 1e9f, z0 = 1e9f, x1 = -1e9f, z1 = -1e9f;
    for (int z = 0; z < WN; z += 8)
        for (int x = 0; x < WN; x += 8)
            if (w->H[(size_t)z * WN + x] < WATER_Y) {
                float a = x * 2 - WHALF, b = z * 2 - WHALF;
                x0 = std::min(x0, a);
                x1 = std::max(x1, a);
                z0 = std::min(z0, b);
                z1 = std::max(z1, b);
            }
    waterRect_ = {x0 - 40, z0 - 40, x1 + 40, z1 + 40};
    propItems_.clear();
    for (auto& o : w->obs) {
        DrawItem d;
        d.mesh = &prop_[o.kind * 16 + (o.kind == OBS_TOWER ? o.variant & 15
                                       : o.kind == OBS_HOUSE || o.kind == OBS_STAND ? o.variant % 6
                                       : o.kind == OBS_CONTAINER                  ? o.variant % 3
                                                                                  : o.variant & 1)];
        Mat3 r = toMat3(axisAngle({0, 1, 0}, o.yaw));
        Vec3 s = o.half;
        Vec3 up = {0, 1, 0};
        if (o.kind == OBS_RAIL || o.kind == OBS_POST || o.kind == OBS_BALE || o.kind == OBS_TYREWALL || o.kind == OBS_CONE ||
            o.kind == OBS_LAMP || o.kind == OBS_CRANE) {
            s = {1, 1, 1};
            if (o.kind != OBS_CONE && o.kind != OBS_POST && o.kind != OBS_LAMP && o.kind != OBS_CRANE) {
                Vec3 f = r.z;
                float a = w->height(o.p.x + f.x * 1.5f, o.p.z + f.z * 1.5f),
                      b = w->height(o.p.x - f.x * 1.5f, o.p.z - f.z * 1.5f);
                r = basisZ(Vec3{f.x * 3, a - b, f.z * 3}, up);
            }
        }
        d.inst.m = mat4(r, o.p, s);
        static const Vec3 bc[] = {{.75f, .03f, .02f}, {.02f, .12f, .55f}, {.02f, .30f, .08f}, {.8f, .3f, .01f}};
        Vec3 q = bc[o.variant & 3];
        d.inst.c1 = {q.x, q.y, q.z, 0};
        propItems_.push_back(d);
    }
    bakeImpostors();
    return true;
}

void Renderer::bakeImpostors() {
    const int CW = 256, W = CW * 8, H = CW * TREE_KINDS;
    tImpC_ = tex2(W, H, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, GL_LINEAR, GL_CLAMP_TO_EDGE);
    tImpN_ = tex2(W, H, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, GL_LINEAR, GL_CLAMP_TO_EDGE);
    uint td = tex2(W, H, GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr, GL_NEAREST, GL_CLAMP_TO_EDGE);
    uint f = fbo(tImpC_, td);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + 1, GL_TEXTURE_2D, tImpN_, 0);
    uint db[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT0 + 1};
    glDrawBuffers(2, db);
    glViewport(0, 0, W, H);
    glClearColor(0, 0, 0, 0);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_CULL_FACE);
    bindTex(10, GL_TEXTURE_2D, tLeaf_);
    u_ = UBO{};
    sh("treeB");
    TreeGpu g;
    g.a = {0, 0, 0, 1};
    g.b = {0, .5f, 0, 1};
    size_t off = stream(&g, sizeof g);
    for (int k = 0; k < TREE_KINDS; k++)
        for (int v = 0; v < 8; v++) {
            float a = v * PI / 4, hw = tinfo_[k].hw, h = tinfo_[k].h;
            Vec3 d{std::sin(a), 0, std::cos(a)};
            u_.vp = ortho(-hw, hw, 0, h, .1f, 60) * lookAt(d * 30, {}, {0, 1, 0});
            glBindBuffer(GL_UNIFORM_BUFFER, ubo_);
            glBufferData(GL_UNIFORM_BUFFER, sizeof(UBO), &u_, GL_STREAM_DRAW);
            glViewport(v * CW, k * CW, CW, CW);
            glBindVertexArray(treeMesh_[k].vao);
            glBindBuffer(GL_ARRAY_BUFFER, inst_);
            bindInst(off, 1);
            glDrawElementsInstanced(GL_TRIANGLES, treeMesh_[k].count, GL_UNSIGNED_INT, nullptr, 1);
        }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &f);
    glDeleteTextures(1, &td);
    for (uint t : {tImpC_, tImpN_}) {
        bindTex(11, GL_TEXTURE_2D, t);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 5);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glGenerateMipmap(GL_TEXTURE_2D);
    }
}

// ------------------------------------------------------------ per frame
static void frustum(const Mat4& m, Vec4* p) {
    for (int i = 0; i < 6; i++) {
        int r = i / 2;
        float s = i & 1 ? -1.f : 1.f;
        Vec4 q{m.at(0, 3) + s * m.at(0, r), m.at(1, 3) + s * m.at(1, r), m.at(2, 3) + s * m.at(2, r),
               m.at(3, 3) + s * m.at(3, r)};
        float l = 1 / std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z);
        p[i] = {q.x * l, q.y * l, q.z * l, q.w * l};
    }
}

static bool boxIn(const Vec4* p, Vec3 a, Vec3 b, int n = 6) {
    for (int i = 0; i < n; i++) {
        Vec3 v{p[i].x > 0 ? b.x : a.x, p[i].y > 0 ? b.y : a.y, p[i].z > 0 ? b.z : a.z};
        if (p[i].x * v.x + p[i].y * v.y + p[i].z * v.z + p[i].w < 0)
            return false;
    }
    return true;
}

static bool ballIn(const Vec4* p, Vec3 c, float r) {
    for (int i = 0; i < 6; i++)
        if (p[i].x * c.x + p[i].y * c.y + p[i].z * c.z + p[i].w < -r)
            return false;
    return true;
}

void Renderer::env(const Environment& e) {
    float a = e.tod >= 5 && e.tod <= 21 ? (e.tod - 5) / 16 * PI : -(e.tod > 21 ? e.tod - 21 : e.tod + 3) / 8 * PI,
          /* 5:00 to 21:00 daylight */ el = std::sin(a) * .86f;
    Vec3 sun = normalize(Vec3{std::cos(a), el, .42f});
    float day = smooth(-.10f, .16f, sun.y), night = 1 - smooth(-.16f, .06f, sun.y), low = 1 - smooth(.05f, .42f, sun.y);
    if (sun.y < -.03f) {
        sun = normalize(Vec3{-std::cos(a) * .7f, .62f, -.35f});
    }
    sunDir = sun;
    float cl = std::max(e.clouds, e.rain * .95f), dim = lerpf(1, .16f, smooth(.45f, 1, cl));
    Vec3 sc = lerp({1.f, .94f, .85f}, {1.f, .50f, .22f}, low);
    float in = 5.4f * day * dim;
    if (day < .02f) {
        sc = {.55f, .68f, 1.f};
        in = .10f * lerpf(1, .5f, cl);
    } else if (night > 0)
        in = std::max(in * (1 - night), .04f);
    u_.sun = {sun.x, sun.y, sun.z, in};
    u_.sunCol = {sc.x, sc.y, sc.z, 0};
    Vec3 z = lerp({.115f, .27f, .66f}, {.16f, .22f, .44f}, low), h = lerp({.52f, .70f, .95f}, {.98f, .56f, .32f}, low * .85f);
    Vec3 grey = Vec3{.50f, .54f, .60f} * lerpf(1, .62f, e.rain);
    z = lerp(z, grey * .75f, smooth(.4f, 1, cl)) * day;
    h = lerp(h, grey, smooth(.4f, 1, cl)) * day;
    z += Vec3{.005f, .009f, .021f} * night;
    h += Vec3{.011f, .017f, .031f} * night;
    Vec3 g = (h * .22f + Vec3{sc.x * in, sc.y * in, sc.z * in} * .035f) * Vec3{1.f, .92f, .74f};
    u_.zen = {z.x, z.y, z.z, 0};
    u_.hor = {h.x, h.y, h.z, 0};
    u_.gnd = {g.x, g.y, g.z, 0};
    u_.fog = {lerpf(.000085f, .0011f, e.rain) + .00008f * low, .0042f, 60, e.wet};
    float wa = 1.1f;
    u_.wind = {std::cos(wa), std::sin(wa), e.wind, 385};
    float lum = std::max(.012f, (z.y + h.y) * .5f + in * .18f);
    u_.misc = {night, cl, clampf(1.42f / std::pow(lum, .62f), .9f, 15.f), e.rain};
    u_.city = {w_ ? w_->citySpawn.y : 0, 0, 0, 0};
}

void Renderer::drawItems(const std::vector<DrawItem>& v, Shader&,
                         const Vec4* pl) { // sort-free batching: group equal meshes, one instanced call each
    static std::vector<std::pair<const GpuMesh*, int>> order;
    order.clear();
    for (int i = 0; i < (int)v.size(); i++) {
        if (!v[i].mesh || !v[i].mesh->count)
            continue;
        if (pl) {
            const Mat4& m = v[i].inst.m;
            float s = std::sqrt(std::max({m.m[0] * m.m[0] + m.m[1] * m.m[1] + m.m[2] * m.m[2],
                                          m.m[4] * m.m[4] + m.m[5] * m.m[5] + m.m[6] * m.m[6],
                                          m.m[8] * m.m[8] + m.m[9] * m.m[9] + m.m[10] * m.m[10]}));
            if (!ballIn(pl, xform(m, v[i].mesh->center), v[i].mesh->radius * s))
                continue;
        }
        order.push_back({v[i].mesh, i});
    }
    std::sort(order.begin(), order.end());
    static std::vector<MeshInst> b;
    size_t i = 0;
    while (i < order.size()) {
        size_t j = i;
        b.clear();
        while (j < order.size() && order[j].first == order[i].first)
            b.push_back(v[order[j++].second].inst);
        size_t off = stream(b.data(), b.size() * sizeof(MeshInst));
        if (order[i].first->tex)
            bindTex(12, GL_TEXTURE_2D_ARRAY, order[i].first->tex);
        glBindVertexArray(order[i].first->vao);
        glBindBuffer(GL_ARRAY_BUFFER, inst_);
        bindInst(off, 0);
        glDrawElementsInstanced(GL_TRIANGLES, order[i].first->count, GL_UNSIGNED_INT, nullptr, (int)b.size());
        stats.draws++;
        stats.tris += order[i].first->count / 3 * (int)b.size();
        i = j;
    }
}

void Renderer::gatherTerrain() {
    nodes_.clear();
    Vec3 eye{u_.cam.x, u_.cam.y, u_.cam.z};
    const int TOP = 9; // 16 m * 2^9 = 8192 m
    std::function<bool(int, int, int)> rec = [&](int l, int x, int z) {
        float s = 16.f * (1 << l), x0 = x * s - WHALF, z0 = z * s - WHALF;
        int hl = std::max(0, l - 2), q = l < 2 ? 2 - l : 0;
        Vec3 a{x0, w_->minHeightCell(hl, x >> q, z >> q), z0}, b{x0 + s, w_->maxHeightCell(hl, x >> q, z >> q), z0 + s};
        float range = 52.f * (1 << l);
        auto dist = [&] {
            float dx = std::max({a.x - eye.x, 0.f, eye.x - b.x}), dy = std::max({a.y - eye.y, 0.f, eye.y - b.y}),
                  dz = std::max({a.z - eye.z, 0.f, eye.z - b.z});
            return std::sqrt(dx * dx + dy * dy + dz * dz);
        };
        float d = dist();
        if (l < TOP && d > range)
            return false;
        if (!boxIn(planes_, a, b, 5))
            return true;
        if (l >= 2 && l <= 5 && d > 200 && !w_->visible(eye, a, b)) {
            stats.occluded++;
            return true;
        }
        if (l == 0 || d > range * .5f) {
            nodes_.push_back({x0, z0, s, range});
            return true;
        }
        for (int k = 0; k < 4; k++)
            if (!rec(l - 1, x * 2 + (k & 1), z * 2 + (k >> 1)))
                nodes_.push_back({x0 + (k & 1) * s * .5f, z0 + (k >> 1) * s * .5f, s * .5f, range * .5f});
        return true;
    };
    rec(TOP, 0, 0);
    std::sort(nodes_.begin(), nodes_.end(), [&](const Vec4& a, const Vec4& b) {
        auto D = [&](const Vec4& n) {
            float dx = n.x + n.z * .5f - eye.x, dz = n.y + n.z * .5f - eye.z;
            return dx * dx + dz * dz;
        };
        return D(a) < D(b);
    });
    stats.nodes = (int)nodes_.size();
}

void Renderer::drawTerrain() {
    {
        Vec3 e{u_.cam.x, 0, u_.cam.z};
        auto d = [&](const Vec4& n) {
            float x = std::max({n.x - e.x, 0.f, e.x - n.x - n.z}), z = std::max({n.y - e.z, 0.f, e.z - n.y - n.z});
            return x * x + z * z;
        };
        std::sort(nodes_.begin(), nodes_.end(), [&](const Vec4& a, const Vec4& b) { return d(a) < d(b); });
    }
    Shader& s = sh("terrain");
    glUniform4fv(s.u("uInset"), 3, &insetU_[0].x);
    size_t off = stream(nodes_.data(), nodes_.size() * 16);
    glBindVertexArray(gridVao_);
    glBindBuffer(GL_ARRAY_BUFFER, inst_);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, 0, 16, (void*)off);
    glVertexAttribDivisor(1, 1);
    glEnable(GL_CULL_FACE);
    glDrawElementsInstanced(GL_TRIANGLES, (int)gridN_, GL_UNSIGNED_INT, nullptr, (int)nodes_.size());
    glDisable(GL_CULL_FACE);
    stats.draws++;
    stats.tris += (int)gridN_ / 3 * (int)nodes_.size();
}

static float treeNear(int q) {
    static const float n[] = {28, 42, 62, 90};
    return n[q];
}

static float treeFar(int q) {
    static const float f[] = {700, 1200, 2000, 3200};
    return f[q];
}

void Renderer::drawTrees(int part) {
    Vec3 eye{u_.cam.x, u_.cam.y, u_.cam.z};
    float R = treeNear(gfx.trees), fade = R * .22f, F = treeFar(gfx.trees);
    if (part == 0) {
        stats.treesNear = 0;
        Shader& t = sh("tree");
        (void)t;
        bindTex(10, GL_TEXTURE_2D, tLeaf_);
        for (int k = 0; k < TREE_KINDS; k++) {
            static std::vector<TreeGpu> vis;
            vis.clear();
            for (auto& g : near_[k])
                if (ballIn(planes_, Vec3{g.a.x, g.a.y + 5 * g.a.w, g.a.z}, 7 * g.a.w))
                    vis.push_back(g);
            if (vis.empty())
                continue;
            std::sort(vis.begin(), vis.end(), [&](const TreeGpu& a, const TreeGpu& b) {
                auto d = [&](const TreeGpu& g) {
                    float x = g.a.x - eye.x, z = g.a.z - eye.z;
                    return x * x + z * z;
                };
                return d(a) < d(b);
            });
            size_t off = stream(vis.data(), vis.size() * sizeof(TreeGpu));
            glBindVertexArray(treeMesh_[k].vao);
            glBindBuffer(GL_ARRAY_BUFFER, inst_);
            bindInst(off, 1);
            glDrawElementsInstanced(GL_TRIANGLES, treeMesh_[k].count, GL_UNSIGNED_INT, nullptr, (int)vis.size());
            stats.draws++;
            stats.treesNear += (int)vis.size();
            stats.tris += treeMesh_[k].count / 3 * (int)vis.size();
        }
        return;
    }
    Shader& s = sh("imp");
    Vec4 im[4];
    for (int k = 0; k < 4; k++)
        im[k] = {tinfo_[k].hw, tinfo_[k].h, 0, 0};
    glUniform4fv(s.u("uImp"), 4, &im[0].x);
    glUniform4f(s.u("uFadeR"), R - fade, fade, F, 0);
    bindTex(11, GL_TEXTURE_2D, tImpC_);
    bindTex(12, GL_TEXTURE_2D, tImpN_);
    glBindVertexArray(impVao_);
    glBindBuffer(GL_ARRAY_BUFFER, treeVbo_);
    stats.trees = 0;
    int runA = -1, runN = 0;
    auto flush = [&] {
        if (runN) {
            bindInst((size_t)runA * sizeof(TreeGpu), 1);
            glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, runN);
            stats.draws++;
            stats.trees += runN;
            stats.tris += runN * 2;
        }
        runN = 0;
    };
    for (auto& c : chunks_) {
        if (!c.count)
            continue;
        float dx = std::max({c.mn.x - eye.x, 0.f, eye.x - c.mx.x}), dz = std::max({c.mn.z - eye.z, 0.f, eye.z - c.mx.z});
        if (dx * dx + dz * dz > F * F || !boxIn(planes_, c.mn, c.mx, 5) || !w_->visible(eye, c.mn, c.mx)) {
            flush();
            continue;
        }
        if (!runN)
            runA = c.first;
        runN += c.count;
    }
    flush();
}

void Renderer::drawGrass() {
    if (!gfx.grass)
        return;
    static const float D[] = {0, 24, 38, 58}, SP[] = {1, .46f, .36f, .30f};
    float dist = D[gfx.grass], sp = SP[gfx.grass];
    const int N = 24;
    float T = sp * N;
    Shader& s = sh("grass");
    glUniform4fv(s.u("uInset"), 3, &insetU_[0].x);
    glUniform1i(s.u("uN"), N);
    glBindVertexArray(grassVao_);
    Vec3 eye{u_.cam.x, u_.cam.y, u_.cam.z};
    int cx = (int)std::floor(eye.x / T), cz = (int)std::floor(eye.z / T), r = (int)(dist / T) + 1;
    int loc = s.u("uTile");
    for (int z = cz - r; z <= cz + r; z++)
        for (int x = cx - r; x <= cx + r; x++) {
            float X = x * T, Z = z * T, dx = std::max({X - eye.x, 0.f, eye.x - X - T}),
                  dz = std::max({Z - eye.z, 0.f, eye.z - Z - T});
            if (dx * dx + dz * dz > dist * dist)
                continue;
            float y = w_->height(X + T * .5f, Z + T * .5f);
            if (std::fabs(y - eye.y) > dist + 6 ||
                !boxIn(planes_, {X - .6f, y - T * .7f, Z - .6f}, {X + T + .6f, y + T * .7f + .6f, Z + T + .6f}, 5))
                continue;
            glUniform4f(loc, X, Z, sp, dist);
            glDrawArraysInstanced(GL_TRIANGLES, 0, grassCount_, N * N);
            stats.draws++;
            stats.tris += grassCount_ / 3 * N * N;
        }
}

void Renderer::shadows(const Frame& f) {
    static const float SPL[4][3] = {{14, 14, 14}, {14, 50, 50}, {13, 52, 210}, {15, 64, 300}};
    const float* sp = SPL[gfx.shadows];
    int casc = gfx.shadows == 0 ? 1 : gfx.shadows == 1 ? 2 : 3;
    u_.split = {sp[0], sp[1], sp[2], 1.f / shadowN_};
    Vec3 L{u_.sun.x, u_.sun.y, u_.sun.z}, eye = f.cam.pos, fw = normalize(f.cam.target - eye, {0, 0, 1});
    float asp = (float)rw_ / rh_, th = std::tan(f.cam.fov * .5f);
    float nr = .1f;
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.6f, 3.f);
    glViewport(0, 0, shadowN_, shadowN_);
    glEnable(GL_DEPTH_CLAMP);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(1);
    for (int c = 0; c < casc; c++) {
        float fr = sp[c];
        float cz = (nr + fr) * .5f, ex = std::sqrt((fr - cz) * (fr - cz) + fr * fr * th * th * (1 + asp * asp));
        nr = fr;
        if (!(c == 0 || frame_ < 4 || f.cam.cut || (c == 1 && frame_ % 2 == 0) || (c == 2 && frame_ % 4 == 1)))
            continue; // distant cascades refresh at a lower rate
        if (c)
            ex *= 1.10f;
        ex = std::ceil(ex * 8) / 8;
        Vec3 ctr = eye + fw * cz;
        Mat4 V = lookAt({}, -L, std::fabs(L.y) > .95f ? Vec3{0, 0, 1} : Vec3{0, 1, 0});
        Vec3 q = xform(V, ctr);
        float tx = 2 * ex / shadowN_;
        q.x = std::floor(q.x / tx) * tx;
        q.y = std::floor(q.y / tx) * tx;
        Mat4 M = ortho(q.x - ex, q.x + ex, q.y - ex, q.y + ex, -q.z - ex - 90, -q.z + ex + 30) * V;
        u_.sh[c] = M;
        Vec4 pl[6];
        frustum(M, pl);
        glBindFramebuffer(GL_FRAMEBUFFER, fShadow_[c]);
        glClear(GL_DEPTH_BUFFER_BIT);
        Shader& s = sh("depth");
        glUniformMatrix4fv(s.u("uLVP"), 1, 0, M.m);
        if (c < 2)
            drawItems(f.items, s, pl);
        static std::vector<DrawItem> pr;
        pr.clear();
        float lim = fr + ex;
        for (auto& d : propItems_) {
            float dx = d.inst.m.m[12] - eye.x, dz = d.inst.m.m[14] - eye.z;
            if (dx * dx + dz * dz < lim * lim)
                pr.push_back(d);
        }
        drawItems(pr, s, pl);
        if (gfx.shadows > 0) {
            float R = treeNear(gfx.trees), fade = R * .22f;
            if (c < 2) {
                Shader& t = sh("treeD");
                glUniformMatrix4fv(t.u("uLVP"), 1, 0, M.m);
                bindTex(10, GL_TEXTURE_2D, tLeaf_);
                for (int k = 0; k < TREE_KINDS; k++) {
                    static std::vector<TreeGpu> v;
                    v.clear();
                    for (auto& g : near_[k])
                        if (ballIn(pl, Vec3{g.a.x, g.a.y + 5 * g.a.w, g.a.z}, 6.5f * g.a.w))
                            v.push_back(g);
                    if (v.empty())
                        continue;
                    size_t off = stream(v.data(), v.size() * sizeof(TreeGpu));
                    glBindVertexArray(treeMesh_[k].vao);
                    glBindBuffer(GL_ARRAY_BUFFER, inst_);
                    bindInst(off, 1);
                    glDrawElementsInstanced(GL_TRIANGLES, treeMesh_[k].count, GL_UNSIGNED_INT, nullptr, (int)v.size());
                    stats.draws++;
                }
            }
            if (c > 0) {
                Shader& s2 = sh("impD");
                glUniformMatrix4fv(s2.u("uLVP"), 1, 0, M.m);
                Vec4 im[4];
                for (int k = 0; k < 4; k++)
                    im[k] = {tinfo_[k].hw, tinfo_[k].h, 0, 0};
                glUniform4fv(s2.u("uImp"), 4, &im[0].x);
                glUniform4f(s2.u("uFadeR"), c == 2 ? 0 : R - fade * .5f, 1, 5000, 0);
                bindTex(11, GL_TEXTURE_2D, tImpC_);
                glBindVertexArray(impVao_);
                glBindBuffer(GL_ARRAY_BUFFER, treeVbo_);
                for (auto& k : chunks_) {
                    if (!k.count || !boxIn(pl, k.mn, k.mx))
                        continue;
                    bindInst((size_t)k.first * sizeof(TreeGpu), 1);
                    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, k.count);
                    stats.draws++;
                }
            }
        }
    }
    for (int c = casc; c < 3; c++)
        u_.sh[c] = u_.sh[casc - 1];
    glDisable(GL_DEPTH_CLAMP);
    glDisable(GL_POLYGON_OFFSET_FILL);
}

void Renderer::post(const Frame& f, int w, int h) {
    glDisable(GL_DEPTH_TEST);
    glDepthMask(0);
    glDisable(GL_BLEND);
    gpuBegin("Post");
    bindTex(1, GL_TEXTURE_2D, tDepth_);
    glViewport(0, 0, rw_ / 2, rh_ / 2);
    glBindFramebuffer(GL_FRAMEBUFFER, fAo_);
    if (gfx.ssao && f.world) {
        Shader& s = sh("ssao");
        glUniform2f(s.u("uProj"), .12f, 9500);
        full();
        glBindFramebuffer(GL_FRAMEBUFFER, fAo2_);
        Shader& b = sh("blur");
        bindTex(0, GL_TEXTURE_2D, tAo_);
        glUniform2f(b.u("uPx"), 2.f / rw_, 2.f / rh_);
        full();
    } else {
        glBindFramebuffer(GL_FRAMEBUFFER, fAo2_);
        glClearColor(1, 1, 1, 1);
        glClear(GL_COLOR_BUFFER_BIT);
    }
    if (gfx.bloom) {
        Shader& d = sh("down");
        uint src = tHdr_;
        int sw = rw_, shh = rh_;
        for (int i = 0; i < 6; i++) {
            glViewport(0, 0, bw_[i], bh_[i]);
            glBindFramebuffer(GL_FRAMEBUFFER, fB_[i]);
            bindTex(0, GL_TEXTURE_2D, src);
            glUniform2f(d.u("uPx"), 1.f / sw, 1.f / shh);
            glUniform1f(d.u("uFirst"), i == 0);
            full();
            src = tB_[i];
            sw = bw_[i];
            shh = bh_[i];
        }
        Shader& u = sh("up");
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        for (int i = 5; i > 0; i--) {
            glViewport(0, 0, bw_[i - 1], bh_[i - 1]);
            glBindFramebuffer(GL_FRAMEBUFFER, fB_[i - 1]);
            bindTex(0, GL_TEXTURE_2D, tB_[i]);
            glUniform2f(u.u("uPx"), 1.f / bw_[i], 1.f / bh_[i]);
            full();
        }
        glDisable(GL_BLEND);
    }
    glViewport(0, 0, rw_, rh_);
    glBindFramebuffer(GL_FRAMEBUFFER, fLdr_);
    Shader& c = sh("comp");
    bindTex(0, GL_TEXTURE_2D, tHdr_);
    bindTex(1, GL_TEXTURE_2D, tDepth_);
    bindTex(2, GL_TEXTURE_2D, tAo2_);
    bindTex(3, GL_TEXTURE_2D, tB_[0]);
    float mb = f.cam.cut || !havePrev_ ? 0 : gfx.motionBlur * clampf((1 / 60.f) / std::max(f.dt, .004f), .3f, 1.6f);
    glUniform4f(c.u("uPost"), mb, gfx.bloom ? .030f : 0, f.env.rain * sat(.35f + f.speed / 50), f.speed);
    full();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, w, h);
    Shader& x = sh("fxaa");
    bindTex(0, GL_TEXTURE_2D, tLdr_);
    glUniform2f(x.u("uPx"), 1.f / rw_, 1.f / rh_);
    glUniform1f(x.u("uSharp"), rw_ < w ? .55f : .28f);
    full();
    gpuEnd();
}

void Renderer::ui(const Frame& f, int w, int h) {
    if (f.ui.empty())
        return;
    gpuBegin("UI");
    Shader& s = sh("ui");
    glUniform2f(s.u("uScreen"), (float)w, (float)h);
    bindTex(13, GL_TEXTURE_2D, tFont_);
    if (tMap_)
        bindTex(14, GL_TEXTURE_2D, tMap_);
    glBindVertexArray(uiVao_);
    glBindBuffer(GL_ARRAY_BUFFER, uiVbo_);
    glBufferData(GL_ARRAY_BUFFER, (std::ptrdiff_t)(f.ui.size() * sizeof(UiVtx)), f.ui.data(), GL_STREAM_DRAW);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    glDrawArrays(GL_TRIANGLES, 0, (int)f.ui.size());
    glDisable(GL_BLEND);
    gpuEnd();
}

void Renderer::resetDynamic(float ms) { // GPU-time driven resolution with hysteresis; steps are coarse so re-allocation is rare
    if (!gfx.dynamicRes)
        return;
    float bud = 1000.f / gfx.targetFps;
    slow_ = ms > bud * .96f ? slow_ + 1 : 0;
    fast_ = ms < bud * .70f ? fast_ + 1 : 0;
    if (slow_ > 24 && scale_ > .5f) {
        scale_ = std::max(.5f, scale_ - .1f);
        slow_ = fast_ = 0;
    }
    if (fast_ > 240 && scale_ < gfx.scale - .01f) {
        scale_ = std::min(gfx.scale, scale_ + .1f);
        slow_ = fast_ = 0;
    }
}

void Renderer::render(Frame& f, int ow, int oh) {
    if (ow < 8 || oh < 8)
        return;
    stats.draws = stats.tris = stats.occluded = stats.props = 0;
    outW_ = ow;
    outH_ = oh;
    targets((int)(ow * scale_ + .5f), (int)(oh * scale_ + .5f));
    stats.scale = scale_;
    pumpStream();
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    if (!w_ || !f.world) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, ow, oh);
        glClearColor(.018f, .02f, .026f, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        ui(f, ow, oh);
        frame_++;
        return;
    }
    env(f.env);
    Vec3 eye = f.cam.pos;
    Mat4 V = lookAt(eye, f.cam.target, f.cam.up), P = perspective(f.cam.fov, (float)rw_ / rh_, .12f, 9500);
    u_.vp = P * V;
    u_.view = V;
    u_.inv = inverse(u_.vp);
    u_.prev = havePrev_ && !f.cam.cut ? lastVP_ : u_.vp;
    lastVP_ = u_.vp;
    havePrev_ = true;
    u_.cam = {eye.x, eye.y, eye.z, f.time};
    u_.res = {(float)rw_, (float)rh_, 1.f / rw_, 1.f / rh_};
    u_.head = {f.headPos.x, f.headPos.y, f.headPos.z, f.headPower};
    Vec3 hd = normalize(f.headDir, {0, 0, 1});
    u_.headDir = {hd.x, hd.y, hd.z, .90f};
    frustum(u_.vp, planes_);
    {
        PROF("Culling");
        gatherTerrain();
        float R = treeNear(gfx.trees);
        for (auto& v : near_)
            v.clear();
        for (auto& c : chunks_) {
            if (!c.count || c.mn.x > eye.x + R || c.mx.x < eye.x - R || c.mn.z > eye.z + R || c.mx.z < eye.z - R)
                continue;
            for (int i = c.first; i < c.first + c.count; i++) {
                TreeGpu g = trees_[i];
                float dx = g.a.x - eye.x, dz = g.a.z - eye.z, d = dx * dx + dz * dz;
                if (d > R * R)
                    continue;
                d = std::sqrt(d);
                g.b.w = 1 - sat((d - R * .78f) / (R * .22f));
                near_[(int)g.b.z].push_back(g);
            }
        }
    }
    {
        PROF("Schatten");
        gpuBegin("Schatten");
        shadows(f);
        gpuEnd();
    }
    glBindBuffer(GL_UNIFORM_BUFFER, ubo_);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(UBO), &u_, GL_STREAM_DRAW);
    glBindFramebuffer(GL_FRAMEBUFFER, fHdr_);
    glViewport(0, 0, rw_, rh_);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(1);
    glClear(GL_DEPTH_BUFFER_BIT);
    bindTex(0, GL_TEXTURE_2D, tH_);
    bindTex(1, GL_TEXTURE_2D_ARRAY, tInset_);
    bindTex(2, GL_TEXTURE_2D, tN_);
    bindTex(3, GL_TEXTURE_2D_ARRAY, tInsetN_);
    bindTex(4, GL_TEXTURE_2D, tSplat_);
    bindTex(5, GL_TEXTURE_2D, tRoad_);
    bindTex(6, GL_TEXTURE_2D, tInfo_);
    bindTex(7, GL_TEXTURE_2D_ARRAY, tAlb_);
    bindTex(8, GL_TEXTURE_2D_ARRAY, tNrm_);
    bindTex(9, GL_TEXTURE_2D_ARRAY, tShadow_);
    {
        PROF("Objekte");
        gpuBegin("Objekte");
        static std::vector<DrawItem> own, foreign; // only imported models pay for the picture lookup
        own.clear();
        foreign.clear();
        for (auto& d : f.items)
            (d.mesh && d.mesh->tex ? foreign : own).push_back(d);
        if (!foreign.empty())
            drawItems(foreign, sh("meshT"), planes_);
        Shader& s = sh("mesh");
        drawItems(own, s, planes_);
        static std::vector<DrawItem> pr;
        pr.clear();
        float night = u_.misc.x;
        for (auto& d : propItems_) {
            float dx = d.inst.m.m[12] - eye.x, dz = d.inst.m.m[14] - eye.z,
                  r = d.mesh->radius * std::max({length(Vec3{d.inst.m.m[0], d.inst.m.m[1], d.inst.m.m[2]}),
                                                 length(Vec3{d.inst.m.m[8], d.inst.m.m[9], d.inst.m.m[10]}), 1.f}),
                  lim = 130 + r * 190;
            if (dx * dx + dz * dz > lim * lim)
                continue;
            pr.push_back(d);
            pr.back().inst.c1.w = night;
        }
        stats.props = (int)pr.size();
        drawItems(pr, s, planes_);
        gpuEnd();
    }
    bindTex(15, GL_TEXTURE_2D, tNoise_); // near occluders first, so the costly ground shader only runs where it stays visible
    {
        PROF("Gras");
        gpuBegin("Gras");
        drawGrass();
        gpuEnd();
    }
    {
        PROF("Wald nah");
        gpuBegin("Wald nah");
        drawTrees(0);
        gpuEnd();
    }
    {
        PROF("Terrain");
        gpuBegin("Terrain");
        drawTerrain();
        gpuEnd();
    }
    {
        PROF("Wald fern");
        gpuBegin("Wald fern");
        drawTrees(1);
        gpuEnd();
    }
    gpuBegin("Himmel/FX");
    glDepthMask(0);
    sh("sky");
    full();
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    Vec4 wr = waterRect_;
    if (boxIn(planes_, {wr.x, WATER_Y - 1, wr.y}, {wr.z, WATER_Y + 1, wr.w}, 5)) {
        Shader& s = sh("water");
        glUniform4f(s.u("uRect"), wr.x, wr.y, wr.z, wr.w);
        glDepthMask(1);
        glBindVertexArray(quadVao_);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glDepthMask(0);
    }
    if (!f.skid.empty()) {
        sh("skid");
        glBindVertexArray(skidVao_);
        glBindBuffer(GL_ARRAY_BUFFER, skidVbo_);
        glBufferData(GL_ARRAY_BUFFER, (std::ptrdiff_t)(f.skid.size() * sizeof(SkidVtx)), f.skid.data(), GL_STREAM_DRAW);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(-2, -6);
        glDrawArrays(GL_TRIANGLES, 0, (int)f.skid.size());
        glDisable(GL_POLYGON_OFFSET_FILL);
    }
    if (!f.particles.empty()) {
        std::sort(f.particles.begin(), f.particles.end(),
                  [&](const ParticleInst& a, const ParticleInst& b) { return length2(a.p - eye) > length2(b.p - eye); });
        size_t off = stream(f.particles.data(), f.particles.size() * sizeof(ParticleInst));
        sh("part");
        glBindVertexArray(partVao_);
        glBindBuffer(GL_ARRAY_BUFFER, inst_);
        bindInst(off, 2);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (int)f.particles.size());
    }
    glDisable(GL_BLEND);
    gpuEnd();
    {
        PROF("Post");
        post(f, ow, oh);
    }
    ui(f, ow, oh);
    double g = 0;
    for (auto& r : prof().rows)
        if (r.isGpu)
            g += r.acc;
    stats.gpuMs = stats.gpuMs * .9f + (float)g * .1f;
    if (frame_ > 30)
        resetDynamic((float)g);
    frame_++;
}

void Renderer::shutdown() {
    while (matCount_.load() > 0)
        jobWait(matCount_);
}

static uint32_t crcT(const uint8_t* d, size_t n, uint32_t c = 0) {
    static uint32_t t[256];
    static bool in = false;
    if (!in) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t k = i;
            for (int j = 0; j < 8; j++)
                k = k & 1 ? 0xEDB88320u ^ (k >> 1) : k >> 1;
            t[i] = k;
        }
        in = true;
    }
    c = ~c;
    while (n--)
        c = t[(c ^ *d++) & 255] ^ (c >> 8);
    return ~c;
}

bool Renderer::screenshot(const std::string& path, int w, int h) { // PNG with stored deflate blocks: no zlib needed
    std::vector<uint8_t> px((size_t)w * h * 3);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    std::vector<uint8_t> raw;
    raw.reserve(px.size() + h);
    for (int y = h - 1; y >= 0; y--) {
        raw.push_back(0);
        raw.insert(raw.end(), px.begin() + (size_t)y * w * 3, px.begin() + (size_t)(y + 1) * w * 3);
    }
    std::string o("\x89PNG\r\n\x1a\n", 8);
    auto be = [](uint32_t v) {
        return std::string{(char)(v >> 24), (char)(v >> 16), (char)(v >> 8), (char)v};
    };
    auto chunk = [&](const char* t, const std::string& d) {
        std::string q = std::string(t, 4) + d;
        o += be((uint32_t)d.size()) + q + be(crcT((const uint8_t*)q.data(), q.size()));
    };
    chunk("IHDR", be(w) + be(h) + std::string("\x08\x02\x00\x00\x00", 5));
    std::string z("\x78\x01", 2);
    uint32_t a = 1, b = 0;
    for (uint8_t c : raw) {
        a = (a + c) % 65521;
        b = (b + a) % 65521;
    }
    for (size_t p = 0; p < raw.size(); p += 65535) {
        size_t n = std::min<size_t>(65535, raw.size() - p);
        z += (char)(p + n >= raw.size());
        z += (char)(n & 255);
        z += (char)(n >> 8);
        z += (char)(~n & 255);
        z += (char)((~n >> 8) & 255);
        z.append((const char*)&raw[p], n);
    }
    z += be(b << 16 | a);
    chunk("IDAT", z);
    chunk("IEND", "");
    return writeFile(path, o.data(), o.size());
}
} // namespace tl
