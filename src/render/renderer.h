#pragma once
#include <atomic>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include "gl_api.h"
#include "mesh.h"
#include "world/world.h"

namespace tl {
struct GfxSettings {
    float scale = 1;
    bool dynamicRes = true;
    int targetFps = 60;
    int shadows = 2, grass = 2, trees = 2, ssao = 1, bloom = 1;
    float motionBlur = .6f;
    bool vsync = true, fullscreen = false;
    void preset(int q);
};

struct GpuMesh {
    uint vao = 0, vbo = 0, ibo = 0, uvbo = 0, tex = 0; // tex: owned by whoever uploaded it
    int count = 0;
    float radius = 1;
    Vec3 center;
};

struct MeshInst {
    Mat4 m;
    Vec4 c1{.5f, .5f, .5f, 0}, c2{.1f, .1f, .1f, 0}, c3{.9f, .9f, .9f, 0};
}; // c1.w lamps on, c2.w dirt

struct DrawItem {
    const GpuMesh* mesh;
    MeshInst inst;
};

struct ParticleInst {
    Vec3 p;
    float size;
    Vec4 c;
    Vec3 stretch;
    float kind;
};

struct SkidVtx {
    Vec4 p, c;
};

struct UiVtx {
    Vec4 p, c, s;
};

struct Environment {
    float tod = 10.5f, clouds = .3f, rain = 0, wet = 0, wind = .5f;
};

struct Camera {
    Vec3 pos, target;
    Vec3 up{0, 1, 0};
    float fov = 62 * DEG;
    bool cut = false;
};

struct Frame {
    Camera cam;
    Environment env;
    float time = 0, dt = .016f, speed = 0;
    std::vector<DrawItem> items;
    std::vector<ParticleInst> particles;
    std::vector<SkidVtx> skid;
    Vec3 headPos, headDir;
    float headPower = 0;
    std::vector<UiVtx> ui;
    bool world = true;
};

struct Shader {
    uint id = 0;
    std::unordered_map<std::string, int> loc;
    int u(const char* n);
};

struct RenderStats {
    int nodes = 0, trees = 0, treesNear = 0, props = 0, draws = 0, tris = 0, occluded = 0;
    float gpuMs = 0, scale = 1;
    int streamed = 0;
};

class Renderer {
  public:
    bool init(int w, int h, const GfxSettings& s);
    bool loadWorld(World* w);
    void render(Frame& f, int outW, int outH);
    void applySettings(const GfxSettings& s);
    void shutdown(); // render() consumes the frame lists
    GpuMesh upload(const MeshData& m);
    void destroy(GpuMesh& m);
    uint uploadTex(const TexSet& t);
    void destroyTex(uint& t);
    bool screenshot(const std::string& path, int w, int h);

    bool streamingDone() const { return streamLevel_ <= 0; }

    RenderStats stats;
    GfxSettings gfx;
    std::string gpuName;
    Vec3 sunDir;

  private:
    struct TreeChunk {
        Vec3 mn, mx;
        int first = 0, count = 0;
    };

    struct TreeGpu {
        Vec4 a, b;
    };

    Shader& sh(const char* name);
    bool build(const char* name, const char* vs, const char* fs, const char* defs = "");
    void targets(int w, int h);
    void env(const Environment& e);
    void shadows(const Frame& f);
    void props(const Frame& f);
    void gatherTerrain();
    void drawTerrain();
    void drawTrees(int part);
    void drawGrass();
    void post(const Frame& f, int w, int h);
    void ui(const Frame& f, int w, int h);
    void drawItems(const std::vector<DrawItem>& v, Shader& s, const Vec4* cullPlanes);
    size_t stream(const void* d, size_t n);
    void bindInst(size_t off, int kind);
    void bakeImpostors();
    void full();
    void genMaterials();
    void pumpStream();
    void gpuBegin(const char* n);
    void gpuEnd();
    void bindTex(int unit, uint target, uint tex);
    void resetDynamic(float ms);
    World* w_ = nullptr;
    std::map<std::string, Shader> sh_;
    std::string bin_;
    bool binOk_ = false;
    uint ubo_ = 0, inst_ = 0, emptyVao_ = 0, gridVao_ = 0, gridN_ = 0, quadVao_ = 0, impVao_ = 0, partVao_ = 0, grassVao_ = 0,
         treeVbo_ = 0, uiVao_ = 0, uiVbo_ = 0, skidVao_ = 0, skidVbo_ = 0;
    int grassCount_ = 0;
    size_t instPos_ = 0;
    uint tH_ = 0, tInset_ = 0, tN_ = 0, tInsetN_ = 0, tSplat_ = 0, tRoad_ = 0, tInfo_ = 0, tAlb_ = 0, tNrm_ = 0, tNoise_ = 0,
         tLeaf_ = 0, tImpC_ = 0, tImpN_ = 0, tFont_ = 0, tMap_ = 0, tShadow_ = 0, fShadow_[3] = {};
    uint fHdr_ = 0, tHdr_ = 0, tDepth_ = 0, fAo_ = 0, tAo_ = 0, fAo2_ = 0, tAo2_ = 0, fLdr_ = 0, tLdr_ = 0, fB_[6] = {},
         tB_[6] = {};
    int bw_[6] = {}, bh_[6] = {}, rw_ = 0, rh_ = 0, outW_ = 0, outH_ = 0, shadowN_ = 0;

    struct UBO {
        Mat4 vp, view, inv, prev, sh[3];
        Vec4 cam, sun, sunCol, zen, hor, gnd, fog, split, res, head, headDir, wind, misc, city;
    } u_;

    Vec4 planes_[6];
    Mat4 lastVP_;
    bool havePrev_ = false;
    int frame_ = 0;
    float scale_ = 1;
    float slow_ = 0, fast_ = 0;
    std::vector<Vec4> nodes_;
    std::vector<TreeChunk> chunks_;
    std::vector<TreeGpu> trees_, near_[TREE_KINDS];
    TreeVtxInfo tinfo_[TREE_KINDS];
    GpuMesh treeMesh_[TREE_KINDS];
    std::map<int, GpuMesh> prop_;
    std::vector<DrawItem> propItems_;
    Vec4 waterRect_;
    Vec4 insetU_[3];

    struct Mip {
        std::vector<uint8_t> a, n;
    };

    struct MatJob {
        std::vector<Mip> mips;
        std::atomic<bool> ready{false};
    };

    std::vector<std::unique_ptr<MatJob>> mats_;
    int streamLevel_ = 99, streamLayer_ = 0, streamRow_ = 0;
    std::atomic<int> matCount_{0};

    struct GpuQ {
        const char* name;
        uint q[4];
        bool used[4] = {};
    };

    std::vector<GpuQ> gq_;
    int gqCur_ = -1;
};

extern std::vector<float> gFontAdv;
Vec4 fontUV(uint32_t cp);
constexpr float FONT_PAD = .16f; // ui.cpp uses these
} // namespace tl
