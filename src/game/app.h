// The game client: main loop, screens, HUD, input mapping, sound and replay playback on top of Session.
#pragma once
#include <mutex>
#include <deque>
#include <functional>
#include <memory>
#include <unordered_map>
#include "audio/audio.h"
#include "fx.h"
#include "sim_mods.h"
#include "sim_session.h"
#include "ui.h"

namespace tl {
struct CmdLine {
    int trick = 0; // --trick <id>: show one body position in pictures
    std::string shot, event, bike, screen, replay;
    int cam = -1, quality = -1, weather = -1, w = 0, h = 0;
    float tod = -1, at = 6, bench = 0, azimuth = 1000, dist = 0;
    bool hidden = false, ai = false, mute = false, smoke = false, nohud = false, acceptUpdate = false, fullscreen = false;
};
enum class Scr {
    Main,
    Events,
    Garage,
    Setup,
    Settings,
    Gfx,
    Assist,
    Sound,
    Controls,
    View,
    Weather,
    Ride,
    Pause,
    Results,
    Map,
    Replays,
    Replay,
    Tele,
    Help,
    Update,
    Mods
};

struct Item {
    std::string label, value, hint;
    std::function<void()> ok;
    std::function<void(int)> adj;
    float bar = -1;
    bool on = true;
};

struct Paint {
    const char* name;
    Vec3 c[3];
};

constexpr int PAINTS = 9;
extern const Paint kPaint[PAINTS];

class App {
  public:
    int run(const CmdLine& c);

  private:
    struct BikeGpu {
        BikeModel m;
        GpuMesh g[6];
        uint tex = 0;
        std::unique_ptr<Bike> geo;
    };

    struct Msg {
        std::string t;
        Col c;
        float life;
        float size;
    };

    // life cycle
    bool boot();
    void frame(float dt);
    void shutdown();
    bool loadScreen();
    void smoke();
    void go(Scr s);
    void back();
    // game flow
    const BikeSpec& bikeSpec(const std::string& id) const;
    BikeGpu& bikeGpu(const BikeSpec& b); // builds the 3D model on first use
    BikeGpu& bikeGpu(const std::string& id) { return bikeGpu(bikeSpec(id)); }
    void applyPaint(BikeSpec& b);
    void toMenu();
    void freeRide(Vec3 p, float heading);
    void startEvent(int ev);
    void showBike();
    void openReplay(const Replay& r, Scr from);
    void saveReplay();
    void handleEvents();
    void ghostTick();
    Controls controls(float dt);
    void audio(float dt);
    void rumble(float dt);
    void udp();
    Environment env(float dt);
    void visFromSession(float dt);
    void visFromReplay(float dt);
    void visPost(BikeVis& v, float dt);
    void build(Frame& f, float dt);
    void sfx(Sfx s, float g = 1, Vec3 p = {}, bool at = false);
    // drawing
    void draw(float dt);
    void hud(float dt);
    void tacho(const BikeVis& v);
    void minimap(const BikeVis& v);
    void raceInfo();
    void teleOverlay();
    void profiler();
    void menu(const std::string& title, const std::string& sub, std::vector<Item> it, float x, float y, float w, float rowH = 50);
    void footer(const std::string& s);
    void eventsScreen();
    void garage();
    void setupScreen();
    void settings();
    void results();
    void mapScreen();
    void replays();
    void replayBar(float dt);
    void teleScreen();
    void help();
    void updateScreen();
    void modsScreen();
    void loadMods(); // (re)reads the mods folder and replaces the imported machines
    void takeDrops();
    std::vector<ModEntry> mods_;
    std::string modNote_;
    std::map<std::string, std::string> modErr_; // bike id -> why its model could not be used
    void lookForUpdate();
    void installUpdate();
    void bikeCard(float x, float y, float w);
    void header(const std::string& t, const std::string& s);
    std::string speedStr(float ms) const;
    bool hot(float x, float y, float w, float h) const;
    Item toggle(const char* l, bool& v, const char* hint = "");
    Item slider(const char* l, float& v, float a, float b, float step, const char* fmt, float mul, const char* hint = "");
    void say(const std::string& s, Col c = pal::text, float size = 40, float life = 2.2f);
    CmdLine cl_;
    Config cfg_;
    World w_;
    Renderer R_;
    Audio au_;
    Session ses_;
    Effects fx_;
    CameraRig cam_;
    Ui ui_;
    Input in_;
    Frame f_;
    std::vector<BikeSpec> bikes_; // hand-made machines first, then the catalogue
    size_t handMade_ = 0;
    std::string brand_;           // garage filter
    std::vector<std::string> recent_;
    std::unordered_map<std::string, std::unique_ptr<BikeGpu>> gpu_;
    GpuMesh rider_[2][RP_COUNT], pole_;
    std::vector<BikeVis> vis_;
    std::vector<Scr> stack_;
    Scr scr_ = Scr::Main;
    std::map<int, int> sel_;
    int bw_ = 1280, bh_ = 720;
    struct News { // filled by a background thread that may outlive the app
        std::mutex m;
        std::string version;
    };
    std::shared_ptr<News> news_ = std::make_shared<News>();
    std::string newVersion_;
    bool asked_ = false;
    bool quit_ = false, audioOn_ = false;
    bool skipDraw_ = false;
    int autoN_ = 0;
    void autoQuality();
    double now_ = 0;
    float t_ = 0;
    bool nUp_ = false, nDn_ = false, nLt_ = false, nRt_ = false, nOk_ = false, nBk_ = false;
    float rep_ = 0;
    int repDir_ = 0;
    int bind_ = -1;
    bool mouseMoved_ = false;
    float lmx_ = 0, lmy_ = 0;
    float lean_ = 0, thr_ = 0, bf_ = 0, br_ = 0, body_ = 0;
    bool stand_ = false, standSet_ = false, tuck_ = false;
    float wetNow_ = 0, rainNow_ = 0, cloud_ = .3f, tod_ = 10.5f;
    std::deque<Msg> msg_;
    float finT_ = 0, resT_ = 0, delta_ = 0;
    bool newBest_ = false;
    int curEv_ = -1;
    float shotT_ = 0;
    float rumL_ = 0, rumH_ = 0;
    std::string engineOf_[AUDIO_VOICES];
    float udpT_ = 0;
    bool prof_ = false, tele_ = false;
    float zoomTele_ = 20, teleOff_ = 0;
    float savedT_ = 0;
    std::string lastSaved_;
    std::vector<std::string> repFiles_;
    double lastSave_ = 0;
    bool dirtyCfg_ = false;
    float medalAnim_ = 0;
    int prevMedal_ = 0;
    int shotN_ = 0;
    Replay rp_, ghost_, cur_;
    float rt_ = 0, rs_ = 1;
    int rf_ = 0;
    bool rplay_ = true, hasGhost_ = false;
    Scr rfrom_ = Scr::Main;
    double ghostAcc_ = 0;
    float ghostBest_ = 0;
    std::vector<float> benchMs_;
};
} // namespace tl
