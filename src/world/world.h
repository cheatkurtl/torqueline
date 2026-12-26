// The 8 x 8 km open world. Fully procedural and deterministic: generated in parallel at start-up, nothing to ship or stream from disk.
#pragma once
#include <atomic>
#include <string>
#include <vector>
#include "core/math.h"
#include "physics/bike.h"

namespace tl {
constexpr int WN = 4096;
constexpr float WCELL = 2.f, WSIZE = WN * WCELL, WHALF = WSIZE * .5f; // base grid: 2 m
constexpr int INSET_N = 1024;
constexpr float INSET_CELL = .5f, INSET_SIZE = INSET_N * INSET_CELL;
constexpr int INSET_COUNT = 3; // detail tiles: 0.5 m
constexpr float WATER_Y = 18.f;

enum RoadType : uint8_t { ROAD_NONE, ROAD_HIGHWAY, ROAD_GRAVEL, ROAD_TRAIL, ROAD_CIRCUIT, ROAD_MX, ROAD_SM, ROAD_PLAZA };

float roadHalfWidth(int type);

struct PathPt {
    Vec3 p;
    Vec2 dir;
    float s = 0, curv = 0 /*+ = left*/;
    uint8_t type = 0;
};

struct Path {
    std::string name;
    std::vector<PathPt> pts;
    bool closed = false;
    float len = 0;
    uint8_t type = 0;
    float halfWidth = 4;
    PathPt at(float s) const;
    float project(float x, float z, float& lat, int& hint) const;
};

enum ObsKind : uint8_t {
    OBS_BOX,
    OBS_RAMP,
    OBS_ROCK,
    OBS_LOG,
    OBS_HOUSE,
    OBS_RAIL,
    OBS_POST,
    OBS_BALE,
    OBS_TYREWALL,
    OBS_CONTAINER,
    OBS_STAND,
    OBS_BANNER,
    OBS_CONE,
    OBS_TOWER, // city building, variant = facade
    OBS_SLAB,  // raised pavement of a city block
    OBS_LAMP,  // street light
    OBS_CRANE, // harbour crane
    OBS_KINDS
};

struct Obstacle {
    Vec3 p;
    float yaw;
    Vec3 half;
    ObsKind kind;
    uint8_t variant;
    bool ride, solid;
}; // ride: wheels roll over it, solid: collides

enum TreeKind : uint8_t { TREE_PINE, TREE_BROAD, TREE_BUSH, TREE_ROCK, TREE_KINDS };

struct TreeInst {
    Vec3 p;
    float scale, yaw;
    uint8_t kind;
    float tint;
};
enum class EventKind : uint8_t { Race, TimeTrial, Trial, Stunt };

struct EventDef {
    std::string id, name;
    EventKind kind;
    Category cat;
    int path = -1;
    int laps = 3, rivals = 5;
    Vec3 start;
    float heading = 0;
    float gate = 6;
};

struct Inset {
    float x0, z0;
    std::vector<float> h;
};

class World : public IGround {
  public:
    void generate(uint32_t seed = 7, std::atomic<int>* progress = nullptr);
    GroundHit ground(float x, float z, float yRef) const override;
    bool solid(Vec3 p, float r, SolidHit& out) const override;

    float wetness() const override { return wet; }

    float height(float x, float z, Vec3* n = nullptr) const;                           // terrain only, matches the vertex shader
    float roadEdge(float x, float z, float* lat = nullptr, int* type = nullptr) const; // >0 inside a road, metres to its edge
    Surface surface(float x, float z, float slopeY) const;
    void trees(int cx, int cz, std::vector<TreeInst>& out) const; // 64 m cells
    float forest(float x, float z) const;

    static bool inTown(float x, float z) { return std::fabs(x + 330) < 466 && std::fabs(z + 2760) < 328; } // Sundhafen

    float maxHeightCell(int lvl, int x, int z) const {
        int n = WN >> (lvl + 5);
        x = std::clamp(x, 0, n - 1);
        z = std::clamp(z, 0, n - 1);
        return hmax[lvl][z * n + x];
    }

    float minHeightCell(int lvl, int x, int z) const {
        int n = WN >> (lvl + 5);
        x = std::clamp(x, 0, n - 1);
        z = std::clamp(z, 0, n - 1);
        return hmin[lvl][z * n + x];
    }

    bool visible(Vec3 eye, Vec3 bmin, Vec3 bmax) const; // conservative terrain horizon test
    const Obstacle* obstaclesNear(float x, float z, int& n) const;
    Vec3 respawnPoint(Vec3 p, float& heading) const;
    int findEvent(const std::string& id) const;
    float wet = 0;
    std::vector<float> H;
    std::vector<int16_t> road;     /* RG16: lateral, edge */
    std::vector<uint8_t> roadInfo; /* RGBA8: cos sin type wear */
    std::vector<uint8_t> splat;    /* RGBA8 2048: rock dirt sand forest */
    Inset inset[INSET_COUNT];
    std::vector<Path> paths;
    std::vector<Obstacle> obs;
    std::vector<EventDef> events;
    std::vector<std::vector<Vec3>> trialSections;
    std::vector<uint8_t> mapRGB;
    int mapN = 1024;
    Vec3 spawn;
    float spawnHeading = 0;
    Vec3 citySpawn; // market square of Sundhafen, heading east
    double genSeconds = 0;
    uint32_t seed = 7;

  private:
    std::vector<float> hmax[8], hmin[8];
    std::vector<std::vector<int>> obsGrid;
    std::vector<Obstacle> obsFlat;
    std::vector<int> obsStart;
    float natural(float x, float z) const;
    void bakePath(const Path& p, float blend, std::vector<float>& dist);
    void buildObsGrid();
    Path route(const std::string& name, std::vector<Vec2> nodes, uint8_t type) const;
    Path loop(const std::string& name, const std::vector<Vec2>& cp, Vec2 c, uint8_t type) const;
    void finishPath(Path& p, float smoothLen, float maxGrade) const;
    void buildInsets();
    void place(ObsKind k, float x, float z, float yaw, Vec3 half, int variant, bool ride, bool solid, float sink = 0);
};
} // namespace tl
