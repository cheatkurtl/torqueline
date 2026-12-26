#include "app.h"
#include "launcher/net.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include <cstring>
#include <ctime>
#include <thread>
#include "core/jobs.h"
#include "core/profiler.h"
#include "core/util.h"
#include "platform/platform.h"

namespace tl {
static Vec4 c4(Vec3 c, float w = 0) { return {c.x, c.y, c.z, w}; }

static std::string fmt(const char* f, double v) {
    char b[64];
    snprintf(b, sizeof b, f, v);
    return b;
}

static bool pathRace(const Session& s) { return s.path() != nullptr; }

// Shipped packs first, then the user's own folder, so personal packs win.
static std::vector<std::string> modDirs() {
    std::string shipped = listDir(exeDir() + "/mods", true).empty() ? dataDir() + "/../mods" : exeDir() + "/mods";
    return {shipped, userDir() + "/mods"};
}

// ------------------------------------------------------------------------------------------------ start-up
bool App::boot() {
    cfg_.load();
    if (cl_.quality >= 0) {
        cfg_.quality = std::min(cl_.quality, 3);
        cfg_.gfx.preset(cfg_.quality);
    }
    if (cl_.cam >= 0)
        cfg_.cam = cl_.cam % CAM_COUNT;
    if (cl_.weather >= 0)
        cfg_.weather = std::min(cl_.weather, 3);
    if (cl_.tod >= 0)
        cfg_.tod = std::fmod(cl_.tod, 24.f);
    if (!cl_.bike.empty())
        cfg_.bike = cl_.bike;
    if (cl_.fullscreen)
        cfg_.gfx.fullscreen = true;
    const bool test = !cl_.shot.empty() || cl_.bench > 0 || cl_.smoke;
    WindowCfg wc;
    wc.w = cl_.w ? cl_.w : cfg_.winW;
    wc.h = cl_.h ? cl_.h : cfg_.winH;
    wc.hidden = cl_.hidden;
    wc.fullscreen = cfg_.gfx.fullscreen && !test;
    wc.vsync = cfg_.gfx.vsync && !test;
    if (!platOpen(wc)) {
        platMessage("Es konnte kein OpenGL-3.3-Fenster ge\xC3\xB6"
                    "ffnet werden. Bitte den Grafiktreiber aktualisieren.");
        return false;
    }
    GfxSettings g = cfg_.gfx;
    if (test)
        g.dynamicRes = false;
    if (cl_.hidden) {
        bw_ = wc.w;
        bh_ = wc.h;
    } else
        platSize(bw_, bh_);
    if (!R_.init(bw_, bh_, g)) {
        platMessage("Der Renderer konnte nicht gestartet werden. Details stehen in torqueline.log.");
        return false;
    }
    bikes_ = loadBikes(dataDir(), modDirs());
    if (bikes_.empty()) {
        platMessage("Keine Motorr\xC3\xA4"
                    "der gefunden: Der Ordner data/bikes fehlt.");
        return false;
    }
    std::stable_sort(bikes_.begin(), bikes_.end(),
                     [](const BikeSpec& a, const BikeSpec& b) { return (int)a.category < (int)b.category; });
    bikes_.erase(std::remove_if(bikes_.begin(), bikes_.end(), [](const BikeSpec& b) { return !b.modelFile.empty(); }), bikes_.end());
    handMade_ = bikes_.size();
    for (auto& b : loadCatalog(dataDir(), bikes_))
        bikes_.push_back(b);
    loadMods();
    for (auto& b : bikes_)
        applyPaint(b);
    if (!loadScreen())
        return false;
    au_.init();
    if (!cl_.mute && !cl_.hidden)
        audioOn_ = platAudioStart(AUDIO_RATE, [this](float* o, int n) { au_.render(o, n); });
    if (!audioOn_ && !cl_.mute && !cl_.hidden)
        logf("no audio device, running silent");
    if (cfg_.udp)
        platUdpOpen("127.0.0.1", cfg_.udpPort);
    ses_.init(&w_, &bikes_);
    tod_ = cfg_.tod;
    cam_.mode = cfg_.cam;
    return true;
}

bool App::loadScreen() {
    std::atomic<int> prog{0};
    std::atomic<bool> done{false};
    std::thread th([&] {
        w_.generate(7, &prog);
        done = true;
    });
    std::vector<BikeModel> models(handMade_);
    std::vector<Bike> geos(handMade_);
    std::atomic<int> mb{0};
    std::thread tm([&] {
        for (size_t i = 0; i < handMade_; i++) {
            geos[i].init(bikes_[i]);
            models[i] = buildBike(geos[i]);
            mb++;
        }
    });
    float shown = 0;
    double t0 = nowSec();
    int stage = 0;
    size_t up = 0;
    static const char* tips[] = {"Tipp: Gewicht zur\xC3\xBC"
                                 "ck und Vollgas hebt das Vorderrad.",
                                 "Tipp: In der Luft dreht Gas die Nase hoch, die Hinterbremse dreht sie runter.",
                                 "Tipp: Auf losem Boden lenkt das Hinterrad mit. Gas geben statt bremsen.",
                                 "Tipp: In der Kurve sanft ans Gas, dann bleibt das Hinterrad in der Spur."};
    const char* tip = tips[(unsigned)time(nullptr) % 4];
    while (true) {
        platPump(in_);
        if (in_.quit)
            quit_ = true;
        if (!cl_.hidden)
            platSize(bw_, bh_);
        if (stage == 0 && done) {
            th.join();
            if (!R_.loadWorld(&w_)) {
                tm.join();
                platMessage("Die Welt konnte nicht in den Grafikspeicher geladen werden.");
                return false;
            }
            stage = 1;
        }
        if (stage == 1 && (int)up < mb) {
            auto b = std::make_unique<BikeGpu>();
            BikeModel& m = models[up];
            const MeshData* p[6] = {&m.chassis, &m.steer, &m.lower, &m.wheel[0], &m.wheel[1], &m.swing};
            for (int i = 0; i < 6; i++)
                b->g[i] = R_.upload(*p[i]);
            b->geo = std::make_unique<Bike>(geos[up]);
            b->m = std::move(m);
            for (MeshData* q : {&b->m.chassis, &b->m.steer, &b->m.lower, &b->m.wheel[0], &b->m.wheel[1], &b->m.swing})
                *q = MeshData{};
            gpu_[bikes_[up].id] = std::move(b);
            up++;
        }
        if (stage == 1 && up == handMade_)
            break;
        float want = stage == 0 ? .02f + .75f * sat(prog / 100.f) : .78f + .22f * up / (float)handMade_;
        shown = std::max(shown, damp(shown, want, 8, .016f));
        Frame f;
        f.world = false;
        ui_.begin(bw_, bh_);
        ui_.gradV(0, 0, ui_.W, ui_.H, {.05f, .06f, .08f, 1}, {.012f, .014f, .020f, 1});
        ui_.quad({ui_.W * .5f - 340, 402}, {ui_.W * .5f - 306, 402}, {ui_.W * .5f - 326, 478}, {ui_.W * .5f - 360, 478},
                 pal::acc);
        ui_.text(ui_.W * .5f - 285, 405, 96, "TORQUELINE", pal::text, 0, .06f);
        ui_.rect(ui_.W * .5f - 360, 540, 720, 6, {1, 1, 1, .12f}, 3);
        ui_.rect(ui_.W * .5f - 360, 540, std::max(8.f, 720 * shown), 6, pal::acc, 3);
        ui_.text(ui_.W * .5f - 360, 566, 24,
                 stage == 0 ? "Welt wird erzeugt"
                            : "Motorr\xC3\xA4"
                              "der werden aufgebaut",
                 pal::dim);
        ui_.text(ui_.W * .5f, 980, 26, tip, pal::dim, 1);
        f.ui = std::move(ui_.v);
        R_.render(f, bw_, bh_);
        platSwap();
        if (stage == 0)
            platSleep(.010);
        if (quit_ && stage == 1)
            break;
    }
    tm.join();
    if (quit_)
        return false;
    for (int d = 0; d < 2; d++) {
        RiderModel r = buildRider(d == 1);
        for (int i = 0; i < RP_COUNT; i++)
            rider_[d][i] = R_.upload(r.part[i]);
    }
    MeshData pl;
    pl.cyl({0, 0, 0}, {0, 1, 0}, .05f, .05f, {{1, 1, 1}, .4f, 0, 3.f, 1}, 12);
    pole_ = R_.upload(pl);
    logf("loaded in %.1f s: world %.1f s, %d bikes, %d events", nowSec() - t0, w_.genSeconds, (int)bikes_.size(),
         (int)w_.events.size());
    return true;
}

void App::shutdown() {
    cfg_.cam = std::min(cam_.mode, (int)CAM_TV);
    if (cl_.shot.empty() && !cl_.smoke && cl_.bench <= 0)
        cfg_.save();
    if (audioOn_)
        platAudioStop();
    platRumble(0, 0);
    R_.shutdown();
    platClose();
}

// ------------------------------------------------------------------------------------------------ flow
const BikeSpec& App::bikeSpec(const std::string& id) const {
    for (auto& b : bikes_)
        if (b.id == id)
            return b;
    return bikes_[0];
}

App::BikeGpu& App::bikeGpu(const BikeSpec& s) {
    auto it = gpu_.find(s.id);
    if (it != gpu_.end())
        return *it->second;
    auto b = std::make_unique<BikeGpu>();
    b->geo = std::make_unique<Bike>();
    b->geo->init(s);
    b->m = buildBike(*b->geo);
    if (!s.modelFile.empty()) {
        std::string err;
        if (applyModel(*b->geo, b->m, err))
            modErr_.erase(s.id);
        else {
            logf("mod %s: %s", s.id.c_str(), err.c_str());
            modErr_[s.id] = err; // the built-in shape stays
        }
        if (b->m.tex) {
            b->tex = R_.uploadTex(*b->m.tex);
            b->m.tex.reset();
        }
    }
    MeshData* p[6] = {&b->m.chassis, &b->m.steer, &b->m.lower, &b->m.wheel[0], &b->m.wheel[1], &b->m.swing};
    for (int i = 0; i < 6; i++) {
        b->g[i] = R_.upload(*p[i]);
        b->g[i].tex = b->tex;
        *p[i] = MeshData{};
    }
    // Browsing the catalogue must not fill the graphics memory: keep the last dozen, drop older ones nobody is riding.
    recent_.push_back(s.id);
    for (size_t i = 0; recent_.size() > 12 && i + 4 < recent_.size();) {
        auto old = gpu_.find(recent_[i]);
        bool used = false;
        for (auto& v : vis_)
            used |= old != gpu_.end() && v.geo == old->second->geo.get();
        if (used) {
            i++;
            continue;
        }
        if (old != gpu_.end()) {
            for (auto& g : old->second->g)
                R_.destroy(g);
            R_.destroyTex(old->second->tex);
            gpu_.erase(old);
        }
        recent_.erase(recent_.begin() + (std::ptrdiff_t)i);
    }
    return *(gpu_[s.id] = std::move(b));
}

const Paint kPaint[PAINTS] = {{"Werk", {{}, {}, {}}},
                              {"Graphit und Limette", {{.045f, .05f, .06f}, {.02f, .02f, .022f}, {.45f, .85f, .08f}}},
                              {"Petrol und Sand", {{.01f, .20f, .22f}, {.05f, .06f, .07f}, {.80f, .66f, .42f}}},
                              {"Signalrot", {{.72f, .03f, .025f}, {.04f, .04f, .045f}, {.85f, .85f, .84f}}},
                              {"Orange", {{.93f, .15f, .005f}, {.035f, .035f, .04f}, {.85f, .85f, .84f}}},
                              {"Nachtblau", {{.015f, .05f, .24f}, {.75f, .75f, .74f}, {.90f, .62f, .05f}}},
                              {"Eisweiß", {{.80f, .82f, .84f}, {.05f, .06f, .08f}, {.03f, .35f, .62f}}},
                              {"Waldgrün", {{.02f, .16f, .05f}, {.05f, .05f, .05f}, {.85f, .80f, .62f}}},
                              {"Violett", {{.17f, .03f, .30f}, {.04f, .04f, .05f}, {.10f, .80f, .70f}}}};

void App::applyPaint(BikeSpec& b) {
    auto it = cfg_.paint.find(b.id);
    int k = it == cfg_.paint.end() ? 0 : std::clamp(it->second, 0, PAINTS - 1);
    if (k == 0 && b.family.empty())
        return; // hand-made machines bring their own colours
    if (k == 0) { // own scheme per capacity class, so the classes can be told apart from afar
        static const int own[] = {6, 2, 1, 5, 3, 7};
        const float c = b.displacement;
        k = b.category == Category::Enduro ? 4 : own[c < 140 ? 0 : c < 210 ? 1 : c < 270 ? 2 : c < 360 ? 3 : c < 460 ? 4 : 5];
    }
    b.color = kPaint[k].c[0];
    b.color2 = kPaint[k].c[1];
    b.color3 = kPaint[k].c[2];
}

void App::loadMods() {
    mods_ = scanMods(userDir() + "/mods");
    modErr_.clear();
    vis_.clear();
    f_.items.clear();
    bikes_.erase(std::remove_if(bikes_.begin(), bikes_.end(),
                                [&](const BikeSpec& b) {
                                    if (b.modelFile.empty())
                                        return false;
                                    auto g = gpu_.find(b.id);
                                    if (g != gpu_.end()) {
                                        for (auto& m : g->second->g)
                                            R_.destroy(m);
                                        R_.destroyTex(g->second->tex);
                                        gpu_.erase(g);
                                    }
                                    recent_.erase(std::remove(recent_.begin(), recent_.end(), b.id), recent_.end());
                                    return true;
                                }),
                 bikes_.end());
    for (auto& b : loadBikes(dataDir(), modDirs()))
        if (!b.modelFile.empty())
            bikes_.push_back(b);
}

void App::takeDrops() {
    if (in_.dropped.empty())
        return;
    if (scr_ == Scr::Ride || scr_ == Scr::Replay || scr_ == Scr::Results || (!stack_.empty() && stack_[0] != Scr::Main)) {
        say("Mods bitte im Hauptmenü einfügen", pal::acc, 34, 3);
        return;
    }
    bool any = false;
    int bad = 0;
    std::string note;
    for (auto& f : in_.dropped) {
        bool ok = addMod(userDir() + "/mods", f, note);
        any |= ok;
        bad += !ok;
    }
    modNote_ = in_.dropped.size() == 1 || !bad ? note : note + "  (" + std::to_string(bad) + " von " + std::to_string(in_.dropped.size()) + " abgelehnt)";
    if (any) {
        loadMods();
        showBike();
    }
    if (scr_ != Scr::Mods)
        go(Scr::Mods);
}

void App::showBike() {
    ses_.stop();
    const BikeSpec& b = bikeSpec(cfg_.bike);
    ses_.startFree(b, cfg_.setups[b.id], cfg_.as, w_.spawn, w_.spawnHeading);
    curEv_ = -1;
    hasGhost_ = false;
    fx_.clear();
}

void App::toMenu() {
    showBike();
    stack_.clear();
    scr_ = Scr::Main;
    cam_.cut();
}

void App::freeRide(Vec3 p, float h) {
    const BikeSpec& b = bikeSpec(cfg_.bike);
    cfg_.bike = b.id;
    ses_.stop();
    ses_.startFree(b, cfg_.setups[b.id], cfg_.as, p, h);
    curEv_ = -1;
    hasGhost_ = false;
    fx_.clear();
    stack_.clear();
    scr_ = Scr::Ride;
    cam_.cut();
    lean_ = thr_ = bf_ = br_ = body_ = 0;
    msg_.clear();
}

void App::startEvent(int ev) {
    if (ev < 0 || ev >= (int)w_.events.size())
        return;
    const EventDef& e = w_.events[ev];
    const BikeSpec* b = &bikeSpec(cfg_.bike);
    if (b->category != e.cat && !(e.kind == EventKind::Stunt))
        for (auto& k : bikes_)
            if (k.category == e.cat) {
                b = &k;
                break;
            }
    if (e.kind == EventKind::Stunt && b->category == Category::Superbike)
        for (auto& k : bikes_)
            if (k.category == e.cat) {
                b = &k;
                break;
            }
    cfg_.bike = b->id;
    w_.wet = wetNow_ = cfg_.weather == 2 ? .55f : cfg_.weather == 3 ? 1.f : 0; // the AI plans its line and tyres for this grip
    ses_.startEvent(ev, *b, cfg_.setups[b->id], cfg_.as, cfg_.difficulty, (uint32_t)(nowSec() * 1000) | 1);
    ses_.playerIsAi = cl_.ai;
    if (cl_.ai) {
        ses_.player().bike.assists.stability = 1;
        ses_.player().bike.assists.antiWheelie = true;
    }
    curEv_ = ev;
    fx_.clear();
    stack_.clear();
    scr_ = Scr::Ride;
    cam_.cut();
    finT_ = 0;
    newBest_ = false;
    msg_.clear();
    lean_ = thr_ = bf_ = br_ = body_ = 0;
    prevMedal_ = cfg_.medal.count(e.id) ? cfg_.medal[e.id] : 0;
    cur_.clear();
    ghostAcc_ = 0;
    hasGhost_ = e.kind == EventKind::TimeTrial && ghost_.load(userDir() + "/ghosts/" + e.id + ".tqr") && ghost_.frames() > 60;
    ghostBest_ = hasGhost_ ? ghost_.result : 0;
}

void App::openReplay(const Replay& r, Scr from) {
    if (r.frames() < 5) {
        say("Noch keine Aufnahme vorhanden", pal::dim);
        return;
    }
    rp_ = r;
    rt_ = 0;
    rs_ = 1;
    rf_ = 0;
    rplay_ = true;
    rfrom_ = from;
    vis_.clear();
    fx_.clear();
    scr_ = Scr::Replay;
    cam_.mode = CAM_TV;
    cam_.cut();
}

void App::saveReplay() {
    char n[96];
    time_t t = time(nullptr);
    tm l{};
    if (tm* q = localtime(&t))
        l = *q;
    strftime(n, sizeof n, "%Y-%m-%d_%H-%M-%S", &l);
    const Replay& r = scr_ == Scr::Replay ? rp_ : ses_.replay;
    std::string d = userDir() + "/replays";
    makeDirs(d);
    std::string f = std::string(n) + "_" + (r.event.empty() ? "frei" : r.event) + ".tqr";
    bool ok = r.save(d + "/" + f);
    say(ok ? "Replay gespeichert: " + f : "Replay konnte nicht gespeichert werden", ok ? pal::good : pal::bad, 28, 3);
}

void App::go(Scr s) {
    stack_.push_back(scr_);
    scr_ = s;
}

void App::back() {
    if (scr_ == Scr::Replay) {
        cam_.mode = std::min(cfg_.cam, (int)CAM_TV);
        scr_ = rfrom_;
        vis_.clear();
        fx_.clear();
        cam_.cut();
        return;
    }
    if (stack_.empty())
        return;
    scr_ = stack_.back();
    stack_.pop_back();
}

void App::say(const std::string& s, Col c, float size, float life) {
    msg_.push_back({s, c, life, size});
    while (msg_.size() > 4)
        msg_.pop_front();
}

void App::sfx(Sfx s, float g, Vec3 p, bool at) {
    float pan = 0;
    if (at) {
        Vec3 d = p - f_.cam.pos;
        float l = length(d);
        g *= 1 / (1 + l * .10f);
        Vec3 r = normalize(cross(f_.cam.target - f_.cam.pos, {0, 1, 0}));
        pan = l > .1f ? clampf(dot(d, r) / l, -1, 1) * .7f : 0;
        if (g < .02f)
            return;
    }
    au_.play(s, g, pan);
}

void App::handleEvents() {
    const bool ride = scr_ == Scr::Ride;
    for (auto& e : ses_.events) {
        bool me = e.agent == 0;
        switch (e.type) {
        case SimEv::Land:
            if (e.value > 1.2f) {
                sfx(Sfx::Thud, clampf(e.value * .16f, .1f, 1), e.pos, true);
                GroundHit g = w_.ground(e.pos.x, e.pos.z, e.pos.y + 1);
                if (e.value > 2.2f)
                    fx_.burst(e.pos, g.surf, e.value * .8f, false);
                if (me)
                    rumL_ = std::max(rumL_, clampf(e.value * .14f, 0, 1));
            }
            break;
        case SimEv::Crash:
            sfx(Sfx::Crash, me ? 1 : .8f, e.pos, true);
            fx_.burst(e.pos - Vec3{0, .4f, 0}, w_.ground(e.pos.x, e.pos.z, e.pos.y + 1).surf, 5, true);
            if (me) {
                rumL_ = rumH_ = 1;
                if (ride)
                    say("Sturz. " + std::string(keyName(cfg_.key[A_RESET])) +
                            " setzt dich zur\xC3\xBC"
                            "ck",
                        pal::dim, 30, 3);
            }
            break;
        case SimEv::Bump:
            sfx(Sfx::Thud, .5f, e.pos, true);
            break;
        case SimEv::Beep:
            sfx(Sfx::Beep, .7f);
            break;
        case SimEv::Go:
            sfx(Sfx::Go, .9f);
            say("LOS!", pal::good, 110, 1.0f);
            break;
        case SimEv::Shift:
            if (ride)
                sfx(Sfx::Shift, .35f);
            break;
        case SimEv::Lap:
            if (me) {
                say("Runde " + fmtTime(e.value), pal::text, 46, 3);
                sfx(Sfx::Accept, .4f);
            }
            break;
        case SimEv::BestLap:
            if (me) {
                say("Bestzeit " + fmtTime(e.value), pal::good, 50, 3);
                sfx(Sfx::Accept, .6f);
                if (hasGhost_ || (ses_.event() && ses_.event()->kind == EventKind::TimeTrial)) {
                    if (ghostBest_ <= 0 || e.value < ghostBest_) {
                        ghostBest_ = e.value;
                        ghost_ = cur_;
                        ghost_.result = e.value;
                        hasGhost_ = ghost_.frames() > 60;
                        if (!cl_.ai) {
                            makeDirs(userDir() + "/ghosts");
                            ghost_.save(userDir() + "/ghosts/" + ses_.event()->id + ".tqr");
                        }
                    }
                }
            }
            break;
        case SimEv::Checkpoint:
            if (me) {
                sfx(Sfx::Click, .4f);
                if (ses_.event() && pathRace(ses_) && hasGhost_) { /* delta is shown permanently */
                }
            }
            break;
        case SimEv::Finish: {
            finT_ = .001f;
            const EventDef* d = ses_.event();
            if (d && !cl_.ai) {
                float v = d->kind == EventKind::Stunt   ? ses_.result.score
                          : d->kind == EventKind::Trial ? (float)ses_.result.penalties
                                                        : (float)ses_.result.best;
                auto it = cfg_.best.find(d->id);
                bool better = it == cfg_.best.end() || (d->kind == EventKind::Stunt ? v > it->second : v < it->second);
                if (better && (d->kind == EventKind::Stunt || d->kind == EventKind::Trial || v > 0)) {
                    cfg_.best[d->id] = v;
                    newBest_ = true;
                }
                cfg_.medal[d->id] = std::max(prevMedal_, ses_.result.medal);
                cfg_.save();
            }
            sfx(Sfx::Cheer, .8f);
            say("ZIEL", pal::acc, 110, 2.0f);
        } break;
        case SimEv::Dab:
            if (me) {
                say(fmt("Fu\xC3\x9F"
                        "fehler: %.0f Strafpunkte",
                        e.value),
                    pal::bad, 34, 1.8f);
                sfx(Sfx::Beep, .3f);
            }
            break;
        case SimEv::Trick:
            if (me && ride) {
                if (e.value < 0)
                    say("Combo verloren", pal::bad, 34);
                else if (e.text == "Combo") {
                    if (e.value > 300) {
                        say(fmt("Combo +%.0f", e.value), pal::gold, 48, 2);
                        sfx(Sfx::Accept, .5f);
                    }
                }
            }
            break;
        case SimEv::Cut:
            if (me)
                say("Strecke abgek\xC3\xBC"
                    "rzt",
                    pal::bad, 34);
            break;
        case SimEv::Reset:
            if (me) {
                cam_.cut();
                if (!vis_.empty())
                    vis_[0].anim.reset();
                lean_ = thr_ = bf_ = 0;
            } else if (e.agent < (int)vis_.size())
                vis_[e.agent].anim.reset();
            break;
        default:
            break;
        }
    }
    ses_.events.clear();
}

void App::ghostTick() { // record the current lap for the ghost, 60 Hz
    const EventDef* e = ses_.event();
    if (!e || e->kind != EventKind::TimeTrial || ses_.phase != Phase::Running)
        return;
    static int lap = -1;
    const Agent& a = ses_.player();
    if (cur_.riders.empty() || lap != a.lap) {
        lap = a.lap;
        cur_.clear();
        ReplayRider r;
        r.bike = a.bike.spec.id;
        r.name = "Bestzeit";
        for (int c = 0; c < 9; c++)
            r.color[c] = c < 3 ? .55f : .85f;
        cur_.riders.push_back(r);
        cur_.event = e->id;
        ghostAcc_ = 0;
    }
    int want = (int)(ses_.lapTime() * REPLAY_HZ);
    int guard = 0;
    while (cur_.frames() <= want && guard++ < 12 && cur_.frames() < cur_.maxFrames - 1)
        cur_.push({packState(a.bike.s, a.ctl.standing, a.ctl.tuck)});
    if (hasGhost_) { // time gap: where was the ghost at this position?
        BikeState s;
        bool x, y;
        const Vec3 p = a.bike.s.pos;
        float best = 1e9f, bt = 0, lt = (float)ses_.lapTime();
        for (float t = std::max(0.f, lt - 6); t < lt + 6; t += .1f)
            if (t < ghost_.duration() && ghost_.sample(0, t, s, x, y)) {
                float d = length2(s.pos - p);
                if (d < best) {
                    best = d;
                    bt = t;
                }
            }
        if (best < 400)
            delta_ = damp(delta_, lt - bt, 4, .016f);
    }
}

// ------------------------------------------------------------------------------------------------ input
Controls App::controls(float dt) {
    Controls c;
    auto K = [&](Action a) {
        return in_.key[cfg_.key[a]] || (cfg_.key2[a] && in_.key[cfg_.key2[a]]);
    };
    auto H = [&](Action a) {
        return in_.hit[cfg_.key[a]] || (cfg_.key2[a] && in_.hit[cfg_.key2[a]]);
    };
    const Pad& p = in_.pad;
    const Bike& b = ses_.player().bike;
    float v = b.speed();
    auto dz = [&](float x) {
        float a = std::fabs(x);
        return a < cfg_.deadzone ? 0.f : sgn(x) * (a - cfg_.deadzone) / (1 - cfg_.deadzone);
    };
    auto ramp = [&](float& x, float to, float up, float dn) {
        float r = std::fabs(to) > std::fabs(x) && to * x >= 0 ? up : dn;
        x += clampf(to - x, -r * dt, r * dt);
    };
    float kl = (K(A_RIGHT) ? 1.f : 0) - (K(A_LEFT) ? 1.f : 0), lim = lerpf(1, .72f, smooth(20, 60, v));
    ramp(lean_, kl * lim, 2.6f, 4.8f);
    ramp(thr_, K(A_THROTTLE) ? 1.f : 0, 4.5f, 9);
    ramp(bf_, K(A_BRAKEF) ? .85f : 0, 3.4f, 9);
    ramp(br_, K(A_BRAKER) ? 1.f : 0, 5, 10); // keys become smooth levers
    float sx = dz(p.lx);
    c.lean = clampf((std::fabs(sx) > std::fabs(lean_) ? sgn(sx) * std::pow(std::fabs(sx), 1.35f) : lean_) * cfg_.leanSens, -1, 1);
    if (cfg_.assist == 0)
        c.lean *= .92f;
    c.throttle = std::max(thr_, std::pow(p.rt, 1.2f));
    c.brakeF = std::max(bf_, std::pow(p.lt, 1.3f));
    c.brakeR = std::max(br_, (p.buttons & PB_A) ? 1.f : 0.f);
    c.clutch = K(A_CLUTCH) || (p.buttons & PB_B) ? 1.f : 0;
    const bool up = b.airborne() && b.s.airTime > .08f; // in the air the shoulder buttons spin instead of shifting
    c.shiftUp = H(A_UP) || (!up && (in_.padHit & PB_RB));
    c.shiftDown = H(A_DOWN) || (!up && (in_.padHit & PB_LB));
    c.trickX = clampf((K(A_TRIGHT) ? 1.f : 0) - (K(A_TLEFT) ? 1.f : 0) + p.rx, -1, 1);
    c.trickY = clampf((K(A_TUP) ? 1.f : 0) - (K(A_TDOWN) ? 1.f : 0) + p.ry, -1, 1);
    c.flip = (K(A_FLIPB) || (up && (p.buttons & PB_LB)) ? 1.f : 0) - (K(A_FLIPF) || (up && (p.buttons & PB_RB)) ? 1.f : 0);
    float want = (K(A_FWD) ? 1.f : 0) - (K(A_BACK) ? 1.f : 0) + dz(p.ly);
    if (cfg_.autoBody && std::fabs(want) < .05f)
        want = b.airborne() ? 0 : clampf(c.throttle * .35f * (1 - smooth(8, 25, v)) - c.brakeF * .55f, -.6f, .5f);
    body_ = damp(body_, clampf(want, -1, 1), 9, dt);
    c.body = body_;
    if (H(A_STAND) || (in_.padHit & PB_X)) {
        stand_ = !stand_;
        standSet_ = true;
    }
    bool off =
        b.spec.category == Category::Motocross || b.spec.category == Category::Enduro || b.spec.category == Category::Trial;
    if (cfg_.autoStand && !standSet_)
        stand_ = off && ((v > 6 && std::fabs(b.lean()) < .38f && b.s.wheel[1].surf != SURF_ASPHALT) || b.airborne() ||
                         b.spec.category == Category::Trial);
    c.standing = stand_;
    if (standSet_ && v < .3f && cfg_.autoStand)
        standSet_ = false;
    c.tuck = K(A_TUCK) || (p.buttons & PB_LS);
    c.trickMod = c.tuck || (up && (p.buttons & PB_B));
    c.paddleBack = K(A_BRAKEF) && v < 1.2f && c.throttle < .05f;
    return c;
}

void App::rumble(float dt) {
    rumL_ = damp(rumL_, 0, 7, dt);
    rumH_ = damp(rumH_, 0, 9, dt);
    if (scr_ != Scr::Ride || cfg_.rumble <= 0 || !in_.pad.connected || !in_.focused) {
        platRumble(0, 0);
        return;
    }
    const BikeState& s = ses_.player().bike.s;
    float sl = 0;
    for (int i = 0; i < 2; i++)
        if (s.wheel[i].grounded)
            sl = std::max(sl, sat((s.wheel[i].sat - .85f) * 1.4f));
    float v = length(s.vel), rough = s.wheel[1].grounded && s.wheel[1].surf != SURF_ASPHALT ? sat(v / 22) * .16f : 0,
          eng = sat(s.rpm / 12000) * s.throttle * .06f + (s.limiter ? .25f : 0);
    platRumble(sat(rumL_ + rough * (.6f + .4f * vnoise(t_ * 22, 3))) * cfg_.rumble, sat(rumH_ + sl * .55f + eng) * cfg_.rumble);
}

void App::udp() {
    if (!cfg_.udp || ses_.telemetry.s.empty())
        return;

    struct {
        char id[4];
        TelSample s;
    } pk;

    memcpy(pk.id, "TQL1", 4);
    pk.s = ses_.telemetry.s.back();
    platUdpSend(&pk, sizeof pk);
}

// ------------------------------------------------------------------------------------------------ world state
Environment App::env(float dt) {
    static const float C[] = {.22f, .72f, .90f, .97f}, Rn[] = {0, 0, .45f, 1};
    int k = cfg_.weather;
    bool fast = t_ < .5f || dt == 0 || !cl_.shot.empty();
    cloud_ = fast ? C[k] : damp(cloud_, C[k], .5f, dt);
    rainNow_ = fast ? Rn[k] : damp(rainNow_, Rn[k], .5f, dt);
    float wt = k == 2 ? .55f : k == 3 ? 1.f : 0;
    wetNow_ = fast ? wt : damp(wetNow_, wt, .12f, dt);
    if (wetNow_ < .01f && wt == 0)
        wetNow_ = 0;
    w_.wet = wetNow_;
    if (scr_ == Scr::Ride && cfg_.dayspeed > 0) {
        tod_ = std::fmod(tod_ + dt * cfg_.dayspeed / 3600.f, 24.f);
    }
    Environment e;
    e.tod = tod_;
    e.clouds = cloud_;
    e.rain = rainNow_;
    e.wet = wetNow_;
    e.wind = .4f + rainNow_ * .8f;
    return e;
}

void App::visPost(BikeVis& v, float dt) {
    float sp = dot(v.s.vel, rotate(v.s.q, {0, 0, 1}));
    if (dt > 1e-5f)
        v.gLong = damp(v.gLong, clampf((sp - v.lastV) / dt / GRAV, -1.5f, 1.5f), 8, dt);
    v.lastV = sp;
    const BikeGpu& g = bikeGpu(v.geo->spec);
    if (v.s.crash != Crash::None && !v.ghost) {
        if (!v.anim.ragdoll())
            v.anim.startRagdoll(v.s);
        v.anim.stepRagdoll(w_, dt);
    } else {
        if (v.anim.ragdoll())
            v.anim.reset();
        float look = clampf(dot(v.s.omega, Vec3{0, 1, 0}) * -.45f, -.8f, .8f);
        v.anim.update(*v.geo, g.m, v.s, -look, v.lean, v.gLong, v.standing, v.tuck, dt);
    }
    int sf = v.s.wheel[1].surf;
    float w = w_.wet;
    if (sf != SURF_ASPHALT && v.s.wheel[1].grounded)
        v.dirt = std::min(1.f, v.dirt + dt * std::fabs(sp) * (.00035f + w * .0025f));
    else if (w > .4f)
        v.dirt = std::max(0.f, v.dirt - dt * .004f);
}

void App::visFromSession(float dt) {
    size_t n = ses_.agents.size(), tot = n + (hasGhost_ && ses_.phase == Phase::Running ? 1 : 0);
    if (vis_.size() != tot) {
        vis_.resize(tot);
    }
    const float rem = ses_.remainder();
    const bool still = scr_ != Scr::Ride && scr_ != Scr::Results;
    for (size_t i = 0; i < n; i++) {
        Agent& a = ses_.agents[i];
        BikeVis& v = vis_[i];
        const Bike* geo = bikeGpu(a.bike.spec).geo.get();
        if (v.geo != geo) {
            v = BikeVis{};
        }
        v.geo = geo;
        v.ghost = false;
        v.s = a.bike.s;
        v.s.pos += a.bike.s.vel * rem;
        if (cl_.trick > 0 && i == 0) { // picture of one body position
            v.s.trick = (uint8_t)cl_.trick;
            if (trickDef(cl_.trick).mode == TrickMode::Air) {
                v.s.pos.y += 2;
                v.s.wheel[0].grounded = v.s.wheel[1].grounded = false;
                v.s.wheel[0].x = v.s.wheel[1].x = 0;
            }
        }
        Vec3 w = rotate(v.s.q, v.s.omega);
        float wl = length(w);
        if (!still && wl > 1e-4f)
            v.s.q = normalize(axisAngle(w / wl, wl * rem) * v.s.q);
        for (int k = 0; k < 2; k++)
            v.s.wheel[k].angle += v.s.wheel[k].spin * rem;
        v.standing = a.ctl.standing;
        v.tuck = a.ctl.tuck;
        for (int k = 0; k < 3; k++)
            v.col[k] = a.col[k];
        v.lean = a.ctl.lean;
        visPost(v, dt);
    }
    if (tot > n) {
        BikeVis& v = vis_[n];
        bool st, tk;
        BikeState s;
        if (ghost_.sample(0, (float)ses_.lapTime(), s, st, tk)) {
            const BikeGpu& g = bikeGpu(ghost_.riders[0].bike);
            v.geo = g.geo.get();
            v.s = s;
            v.standing = st;
            v.tuck = tk;
            v.ghost = true;
            for (auto& c : v.col)
                c = {.35f, .65f, .95f};
            visPost(v, dt);
        }
    }
}

void App::visFromReplay(float dt) {
    vis_.resize(rp_.riders.size());
    float adv = rplay_ ? dt * rs_ : 0;
    rt_ += adv;
    float d = rp_.duration();
    if (rt_ >= d) {
        rt_ = d;
        rplay_ = false;
    }
    if (rt_ < 0)
        rt_ = 0;
    for (size_t i = 0; i < vis_.size(); i++) {
        BikeVis& v = vis_[i];
        bool st = false, tk = false;
        BikeState s;
        if (!rp_.sample((int)i, rt_, s, st, tk))
            continue;
        const BikeGpu& g = bikeGpu(rp_.riders[i].bike);
        v.geo = g.geo.get();
        for (int k = 0; k < 3; k++)
            v.col[k] = {rp_.riders[i].color[k * 3], rp_.riders[i].color[k * 3 + 1], rp_.riders[i].color[k * 3 + 2]};
        Vec3 cp = s.pos;
        for (int k = 0; k < 2; k++)
            if (s.wheel[k].grounded) {
                Vec3 c = xform(mat4(s.q, s.pos), g.geo->localWheelCenter(k, s.wheel[k].x));
                GroundHit h = w_.ground(c.x, c.z, c.y);
                s.wheel[k].contact = {c.x, h.h, c.z};
                s.wheel[k].normal = h.n;
            }
        (void)cp;
        v.s = s;
        v.standing = st;
        v.tuck = tk;
        visPost(v, adv);
    }
}

// ------------------------------------------------------------------------------------------------ frame assembly
void App::build(Frame& f, float dt) {
    const bool rep = scr_ == Scr::Replay;
    if (vis_.empty())
        return;
    BikeVis& me = vis_[rep ? std::min(rf_, (int)vis_.size() - 1) : 0];
    const float sdt = rep ? (rplay_ ? dt * rs_ : 0) : dt;
    bool menuCam = !rep && ses_.phase == Phase::Free && curEv_ < 0 &&
                   (scr_ == Scr::Main || scr_ == Scr::Garage || scr_ == Scr::Setup ||
                    (scr_ != Scr::Ride && !stack_.empty() && stack_[0] == Scr::Main));
    int keep = cam_.mode;
    if (menuCam) {
        cam_.mode = CAM_ORBIT;
        if (scr_ == Scr::Main || stack_.size() < 2)
            cam_.orbitYaw += dt * .10f;
        cam_.orbitDist = 3.6f;
        cam_.orbitPitch = .13f;
    }
    if (cl_.azimuth < 999) {
        cam_.mode = CAM_ORBIT;
        cam_.orbitYaw = me.geo ? std::atan2(rotate(me.s.q, {0, 0, 1}).x, rotate(me.s.q, {0, 0, 1}).z) + cl_.azimuth * DEG : 0;
        cam_.orbitDist = cl_.dist > 0 ? cl_.dist : 3.4f;
    }
    float lx = in_.pad.rx, ly = in_.pad.ry;
    if (cam_.mode == CAM_ORBIT && rep) {
        cam_.orbitYaw += lx * dt * 2.4f;
        cam_.orbitPitch = clampf(cam_.orbitPitch - ly * dt * 1.4f, -.1f, 1.4f);
        if (in_.mb[1] || in_.mb[0]) {
            cam_.orbitYaw -= in_.mdx * .005f;
            cam_.orbitPitch = clampf(cam_.orbitPitch + in_.mdy * .004f, -.1f, 1.4f);
        }
        cam_.orbitDist = clampf(cam_.orbitDist * std::pow(.9f, in_.wheel), 1.6f, 30);
    }
    if (scr_ == Scr::Ride && me.geo && length(me.s.vel) > 1.2f)
        lx = ly = 0; // while riding the right stick does tricks, standing still it looks around
    bool look = scr_ == Scr::Ride && (in_.key[cfg_.key[A_LOOK]] || (in_.pad.buttons & PB_RS));
    cam_.update(f.cam, me, w_, cfg_, std::max(dt, 1e-4f), lx, ly, look);
    if (menuCam) {
        Vec3 r = normalize(cross(f.cam.target - f.cam.pos, {0, 1, 0}));
        f.cam.target += r * -.62f;
        f.cam.pos += r * -.62f;
        cam_.mode = keep;
    }
    f.env = env(dt);
    f.time = t_;
    f.dt = std::max(dt, .001f);
    f.speed = length(me.s.vel);
    const bool onb = cam_.onboard() && !menuCam;
    bool lamps = f.env.tod < 6.2f || f.env.tod > 19.8f || f.env.rain > .3f;
    int pi = 0;
    for (auto& v : vis_) {
        if (!v.geo)
            continue;
        const BikeGpu& g = bikeGpu(v.geo->spec);
        if (length2(v.s.pos - f.cam.pos) > 900 * 900)
            continue;
        BikePose p = bikePose(*v.geo, g.m, v.s);
        MeshInst mi;
        mi.c1 = c4(v.col[0], lamps ? 1.f : 0.f);
        mi.c2 = c4(v.col[1], v.dirt);
        mi.c3 = c4(v.col[2]);
        const Mat4* pm[6] = {&p.chassis, &p.steer, &p.lower, &p.wheel[0], &p.wheel[1], &p.swing};
        for (int i = 0; i < 6; i++) {
            mi.m = *pm[i];
            f.items.push_back({&g.g[i], mi});
        }
        bool mine = &v == &me;
        for (int i = 0; i < RIDER_MATS; i++) {
            if (scr_ == Scr::Garage) // the machine alone, nothing in front of it
                break;
            if (mine && onb && (i == 2 || (cam_.mode == CAM_HELMET && i < 2)))
                continue;
            mi.m = v.anim.pose.m[i];
            f.items.push_back({&rider_[g.m.dirtRider ? 1 : 0][riderPart(i)], mi});
        }
        if (mine) {
            Mat3 R = toMat3(v.s.q);
            f.headPos = xform(p.steer, g.m.headlight);
            f.headDir = normalize(R.z - R.y * .10f);
            f.headPower = lamps && !g.m.dirtRider ? 1.f : lamps ? .75f : 0;
        }
        pi++;
        if (sdt > 0)
            fx_.emitBike(v, w_, sdt, f.cam.pos);
    }
    auto pole = [&](Vec3 p, float h, float r, Vec3 c) {
        MeshInst m;
        m.m = mat4(Mat3{}, p, {r, h, r});
        m.c1 = c4(c);
        m.c2 = c4(c);
        m.c3 = c4(c);
        f.items.push_back({&pole_, m});
    };
    auto gy = [&](Vec3 p) {
        p.y = w_.ground(p.x, p.z, p.y + 2).h;
        return p;
    };
    if (!rep) {
        if (const auto* tg = ses_.trialGates())
            for (int k = 0; k < (int)tg->size(); k++) {
                Vec3 q = (*tg)[k], a = (*tg)[std::max(0, k - 1)], b = (*tg)[std::min((int)tg->size() - 1, k + 1)], d = b - a;
                d.y = 0;
                d = normalize(d, {0, 0, 1});
                Vec3 s{d.z, 0, -d.x};
                Vec3 c = k == ses_.gate ? Vec3{1.f, .35f, .02f} : k < ses_.gate ? Vec3{.05f, .35f, .12f} : Vec3{.25f, .30f, .36f};
                for (float o : {-1.5f, 1.5f})
                    pole(gy(q + s * o), k == ses_.gate ? 1.5f : 1.0f, 1, c);
            }
        else if (const Path* p = ses_.path()) {
            const Agent& a = ses_.player();
            if (!a.done) {
                bool fin = a.cp >= CHECKPOINTS - 1;
                float s = fin ? (p->closed ? 0 : p->len - 8) : (a.cp + 1) * p->len / CHECKPOINTS;
                PathPt q = p->at(s);
                Vec3 n{q.dir.y, 0, -q.dir.x};
                for (float o : {-1.f, 1.f})
                    pole(gy(q.p + n * (o * (p->halfWidth + .7f))), 3.2f, 1.3f,
                         fin ? Vec3{.95f, .95f, .95f} : Vec3{1.f, .35f, .02f});
            }
        } else if (scr_ == Scr::Ride)
            for (auto& e : w_.events)
                if ((int)(&e - w_.events.data()) != curEv_ && length2(e.start - f.cam.pos) < 500 * 500)
                    pole(e.start, 7, 1.6f,
                         e.kind == EventKind::Race        ? Vec3{1.f, .32f, .03f}
                         : e.kind == EventKind::TimeTrial ? Vec3{.1f, .5f, 1.f}
                         : e.kind == EventKind::Trial     ? Vec3{.15f, .9f, .3f}
                                                          : Vec3{.8f, .2f, 1.f});
    }
    fx_.update(sdt, w_);
    fx_.rain(f.cam.pos, cam_.velocity, f.env.rain, dt);
    fx_.collect(f, f.cam.pos);
}

void App::audio(float dt) {
    AudioParams p;
    bool rep = scr_ == Scr::Replay, live = scr_ == Scr::Ride || scr_ == Scr::Results || rep;
    p.master = in_.focused || cl_.hidden ? cfg_.master : cfg_.master * .15f;
    p.engine = cfg_.engine;
    p.effects = cfg_.effects;
    p.paused = live && !(rep && !rplay_) ? 0.f : 1.f;
    Vec3 ey = f_.cam.pos, rt = normalize(cross(f_.cam.target - f_.cam.pos, {0, 1, 0})),
         fw = normalize(f_.cam.target - f_.cam.pos);
    int me = rep ? std::min(rf_, (int)vis_.size() - 1) : 0;
    for (int i = 0; i < (int)vis_.size() && i < AUDIO_VOICES; i++) {
        BikeVis& v = vis_[i];
        if (!v.geo || v.ghost)
            continue;
        if (engineOf_[i] != v.geo->spec.id) {
            engineOf_[i] = v.geo->spec.id;
            au_.setEngine(i, engineSpec(v.geo->spec));
        }
        VoiceParams& q = p.v[i];
        Vec3 d = v.s.pos - ey;
        float l = std::max(length(d), .1f);
        q.on = l < 260 ? 1.f : 0.f;
        q.rpm = v.s.rpm * (rep ? rs_ > 0 ? std::min(1.f, .35f + .65f * rs_) : 1 : 1);
        q.throttle = v.s.throttle;
        q.load = v.s.load;
        q.limiter = v.s.limiter ? 1.f : 0.f;
        q.dist = i == me && cam_.onboard() ? .6f : l;
        q.pan = i == me && cam_.onboard() ? 0 : clampf(dot(d, rt) / l, -1, 1) * .8f;
        q.behind = sat(-dot(d, fw) / l);
        float rv = dot(v.s.vel - cam_.velocity, d) / l;
        q.pitch = clampf(343.f / (343.f + clampf(rv, -90, 90)), .7f, 1.4f);
    }
    if (me >= 0 && me < (int)vis_.size()) {
        const BikeState& s = vis_[me].s;
        float v = length(s.vel);
        p.speed = cam_.onboard() || cam_.mode <= CAM_FAR ? v : v * .25f;
        for (int k = 0; k < 2; k++) {
            const WheelState& w = s.wheel[k];
            float sl = std::sqrt(w.slipLong * w.slipLong + w.slipLat * w.slipLat);
            p.skid[k] =
                w.grounded && w.surf == SURF_ASPHALT ? sat((w.sat - .92f) * 1.6f) * sat(sl * .3f) * (1 - w_.wet * .7f) : 0;
            p.slip[k] = sl;
            p.wload[k] = w.grounded ? sat(w.load / 2500) : 0;
            p.surf[k] = w.surf;
        }
        p.helmet = cam_.mode == CAM_HELMET ? 1.f : 0;
        p.chain = sat(v / 30);
        p.air = !s.wheel[0].grounded && !s.wheel[1].grounded ? 1.f : 0;
        p.brake = !rep && !ses_.agents.empty() ? ses_.player().ctl.brakeF * sat(v / 8) : 0;
    }
    p.rain = rainNow_;
    {
        float x = 0;
        SolidHit h;
        for (int k = 0; k < 4; k++) {
            float a = k * PI / 2;
            if (w_.solid(ey + Vec3{std::sin(a) * 6, .5f, std::cos(a) * 6}, 1.5f, h))
                x += .25f;
        }
        p.space = clampf(x + w_.forest(ey.x, ey.z) * .3f, 0, 1);
    }
    au_.setParams(p);
}

// ------------------------------------------------------------------------------------------------ main loop
void App::frame(float dt) {
    PROF("Frame");
    t_ += dt;
    {
        PROF("Eingabe");
        platPump(in_);
        if (in_.quit)
            quit_ = true;
        if (!cl_.hidden)
            platSize(bw_, bh_);
        takeDrops();
        if (bw_ < 16 || bh_ < 16) {
            platSleep(.05);
            return;
        }
    }
    {
        auto hit = [&](int k, uint32_t pb) {
            return in_.hit[k] || (in_.padHit & pb);
        };
        nOk_ = hit(K_ENTER, PB_A);
        nBk_ = hit(K_ESC, PB_B);
        int dir = in_.key[K_UP] || (in_.pad.buttons & PB_UP) || in_.pad.ly > .6f         ? 1
                  : in_.key[K_DOWN] || (in_.pad.buttons & PB_DOWN) || in_.pad.ly < -.6f  ? 2
                  : in_.key[K_LEFT] || (in_.pad.buttons & PB_LEFT) || in_.pad.lx < -.6f  ? 3
                  : in_.key[K_RIGHT] || (in_.pad.buttons & PB_RIGHT) || in_.pad.lx > .6f ? 4
                                                                                         : 0;
        int fire = 0;
        if (dir != repDir_) {
            repDir_ = dir;
            rep_ = .38f;
            fire = dir;
        } else if (dir) {
            rep_ -= dt;
            if (rep_ <= 0) {
                rep_ = .085f;
                fire = dir;
            }
        }
        nUp_ = fire == 1 || in_.wheel > 0;
        nDn_ = fire == 2 || in_.wheel < 0;
        nLt_ = fire == 3;
        nRt_ = fire == 4;
        mouseMoved_ = std::fabs(in_.mx - lmx_) + std::fabs(in_.my - lmy_) > 1;
        lmx_ = in_.mx;
        lmy_ = in_.my;
    }
    if (bind_ < 0) {
        if (in_.hit[K_F3])
            prof_ = !prof_;
        if (in_.hit[K_F11]) {
            cfg_.gfx.fullscreen = !cfg_.gfx.fullscreen;
            platFullscreen(cfg_.gfx.fullscreen);
        }
        if (in_.hit[K_F12]) {
            makeDirs(userDir() + "/screenshots");
            char n[64];
            snprintf(n, sizeof n, "/screenshots/%lld_%d.png", (long long)time(nullptr), shotN_++);
            if (R_.screenshot(userDir() + n, bw_, bh_))
                say("Screenshot gespeichert", pal::dim, 26);
        }
        if (in_.hit[K_F5] && (scr_ == Scr::Ride || scr_ == Scr::Results || scr_ == Scr::Replay))
            saveReplay();
        if (in_.hit[K_F1] && scr_ == Scr::Ride) {
            go(Scr::Help);
        }
    }
    const bool ride = scr_ == Scr::Ride;
    if (ride) {
        bool pr = in_.hit[K_ESC] || (in_.padHit & PB_START);
        if (pr || (!in_.focused && !cl_.hidden && cl_.shot.empty() && cl_.bench <= 0 && !cl_.smoke)) {
            go(Scr::Pause);
            nOk_ = nBk_ = false;
        }
        if (in_.hit[cfg_.key[A_CAM]] || (in_.padHit & PB_Y)) {
            cam_.mode = (cam_.mode + 1) % CAM_ORBIT;
            cfg_.cam = cam_.mode;
            say(std::string("Kamera: ") + kCamName[cam_.mode], pal::dim, 26, 1.2f);
        }
        if (in_.hit[cfg_.key[A_RESET]] || (in_.padHit & PB_BACK)) {
            if (ses_.phase == Phase::Running || ses_.phase == Phase::Free)
                ses_.respawn(0, false);
        }
        if (in_.hit[cfg_.key[A_MAP]] || (in_.padHit & PB_UP)) {
            if (curEv_ < 0)
                go(Scr::Map);
        }
        if (in_.hit[cfg_.key[A_TELE]] || (in_.padHit & PB_LEFT))
            tele_ = !tele_;
    }
    {
        PROF("Physik + KI");
        if (scr_ == Scr::Ride) {
            Controls c = controls(dt);
            if (cl_.ai && curEv_ < 0) {
                c = {};
                c.throttle = t_ < 3 ? .5f : .3f;
            }
            ses_.step(c, dt);
            ghostTick();
            if (cfg_.udp) {
                udpT_ += dt;
                if (udpT_ > 1 / 60.f) {
                    udpT_ = 0;
                    udp();
                }
            }
        } else if (scr_ == Scr::Results) {
            Controls c;
            c.brakeF = .4f;
            ses_.step(c, dt);
        } else if (curEv_ < 0 && ses_.phase == Phase::Free && !ses_.agents.empty() &&
                   (scr_ == Scr::Main || (!stack_.empty() && stack_[0] == Scr::Main))) {
            Controls c;
            c.brakeF = c.brakeR = 1;
            ses_.step(c, dt);
        }
    }
    handleEvents();
    if (scr_ == Scr::Ride && finT_ > 0) {
        finT_ += dt;
        if (finT_ > 2.8f) {
            scr_ = Scr::Results;
            stack_.clear();
            medalAnim_ = 0;
            sel_[(int)Scr::Results] = 0;
        }
    }
    {
        PROF("Animation");
        if (scr_ == Scr::Replay)
            visFromReplay(dt);
        else
            visFromSession(
                scr_ == Scr::Pause || scr_ == Scr::Map || scr_ == Scr::Tele || (!stack_.empty() && stack_[0] != Scr::Main) ? 0.f
                                                                                                                           : dt);
    }
    {
        PROF("Szene");
        f_.items.clear();
        f_.particles.clear();
        f_.skid.clear();
        build(f_, scr_ == Scr::Pause ? 0 : dt);
    }
    {
        PROF("Klang");
        audio(dt);
        rumble(dt);
    }
    {
        PROF("Oberfl\xC3\xA4"
             "che");
        ui_.begin(bw_, bh_);
        draw(dt);
        f_.ui = std::move(ui_.v);
    }
    if (!skipDraw_) {
        PROF("Render");
        R_.render(f_, bw_, bh_);
    }
}

static const char* const LAUNCHER =
#ifdef _WIN32
    "/torqueline-launcher.exe";
#else
    "/torqueline-launcher";
#endif

// Asks the release page in the background; the main menu shows the answer when it arrives. Nothing is sent but the request itself.
void App::lookForUpdate() {
    if (cl_.screen == "update")
        newVersion_ = "9.9.9"; // for screenshots
    const std::string dir = exeDir();
    if (!cfg_.autoUpdate || (cl_.hidden && !cl_.acceptUpdate) || cl_.smoke || cl_.bench > 0 || !fileExists(dir + "/data/shaders/common.glsl") || !fileExists(dir + LAUNCHER))
        return;
    std::thread([n = news_, dir] {
        std::string v = newerVersion(dir);
        std::lock_guard<std::mutex> l(n->m);
        n->version = v;
    }).detach();
}

void App::installUpdate() { // the launcher waits for this process to end, swaps the files and starts the new version
    if (startDetached(exeDir() + LAUNCHER, {"--update-now", "--wait", std::to_string(ownPid())}))
        quit_ = true;
    else
        say("Der Updater lässt sich nicht starten", pal::acc);
}

int App::run(const CmdLine& c) {
    cl_ = c;
    if (!boot()) {
        platClose();
        return quit_ ? 0 : 1;
    }
    toMenu();
    lookForUpdate();
    if (cl_.smoke) {
        smoke();
        int e = (int)glGetError();
        logf("smoke test %s", e ? "FAILED (GL error)" : "ok");
        shutdown();
        return e != 0;
    }
    if (!cl_.replay.empty()) {
        Replay r;
        if (r.load(cl_.replay))
            openReplay(r, Scr::Main);
        else
            logf("replay not readable: %s", cl_.replay.c_str());
    }
    if (!cl_.event.empty()) {
        int e = w_.findEvent(cl_.event);
        if (cl_.event == "free")
            freeRide(w_.spawn, w_.spawnHeading);
        else if (cl_.event == "city")
            freeRide(w_.citySpawn, PI / 2);
        else if (e >= 0)
            startEvent(e);
        else
            logf("unknown event %s", cl_.event.c_str());
    }
    auto openScreen = [&] {
        static const std::pair<const char*, Scr> m[] = {
            {"events", Scr::Events}, {"garage", Scr::Garage},     {"setup", Scr::Setup}, {"settings", Scr::Settings},
            {"gfx", Scr::Gfx},       {"controls", Scr::Controls}, {"map", Scr::Map},     {"replays", Scr::Replays},
            {"help", Scr::Help},     {"assist", Scr::Assist},     {"tele", Scr::Tele},   {"pause", Scr::Pause},
            {"view", Scr::View},      {"update", Scr::Update}, {"mods", Scr::Mods}};
        for (auto& e : m)
            if (cl_.screen == e.first)
                go(e.second);
    };
    bool pending = !cl_.screen.empty();
    if (pending && cl_.event.empty()) {
        openScreen();
        pending = false;
    }
    if (cl_.cam >= 0) {
        cam_.mode = cl_.cam % CAM_COUNT;
    }
    const bool test = !cl_.shot.empty() || cl_.bench > 0;
    double last = nowSec();
    float simT = 0;
    int settle = 0;
    double wall0 = last;
    while (!quit_) {
        double n = nowSec();
        float real = (float)(n - last);
        last = n;
        float dt = clampf(real, .0005f, .1f);
        if (!cl_.shot.empty()) {
            dt = 1 / 60.f;
            if (simT >= cl_.at)
                dt = 0;
        }
        simT += dt;
        skipDraw_ = !cl_.shot.empty() && simT < cl_.at - .5f;
        if (pending && simT >= cl_.at - .1f) { // with --event the screen opens once the ride has reached --at
            openScreen();
            pending = false;
        }
        double t0 = nowSec();
        frame(dt);
        if (!cl_.shot.empty() && simT >= cl_.at) {
            settle++;
            if ((R_.streamingDone() && settle > 12) || settle > 900) {
                glFinish();
                bool ok = R_.screenshot(cl_.shot, bw_, bh_);
                logf("shot %s: %s, %d draws, %dk tris, %d trees, scale %.2f", cl_.shot.c_str(), ok ? "ok" : "failed",
                     R_.stats.draws, R_.stats.tris / 1000, R_.stats.trees, R_.stats.scale);
                break;
            }
        }
        if (cl_.bench > 0) {
            if (n - wall0 > 5 || R_.streamingDone()) {
                if (benchMs_.empty()) {
                    wall0 = n - 5;
                }
                benchMs_.push_back(real * 1000);
            }
            if (!benchMs_.empty() && n - wall0 > 5 + cl_.bench)
                break;
        }
        prof().endFrame(real * 1000);
        {
            PROF("Swap");
            platSwap();
        }
        if (!test && !in_.focused)
            platSleep(.03);
        if (!test && !cfg_.gfx.vsync) {
            double lim = 1.0 / std::max(cfg_.gfx.targetFps, 30), left = lim - (nowSec() - t0);
            if (left > .0005)
                platSleep(left);
        }
        if (!test && cfg_.firstRun && cl_.quality < 0 && !cl_.smoke)
            autoQuality();
        if (dirtyCfg_ && n - lastSave_ > 3) {
            dirtyCfg_ = false;
            lastSave_ = n;
            cfg_.save();
        }
    }
    if (cl_.bench > 0 && !benchMs_.empty()) {
        auto v = benchMs_;
        std::sort(v.begin(), v.end());
        double s = 0;
        for (float x : v)
            s += x;
        logf(
            "BENCH %s cam %d %dx%d quality %d: %d frames, avg %.2f ms (%.0f fps), p50 %.2f, p95 %.2f, p99 %.2f, max %.2f | gpu %.2f ms, %d draws, %dk tris, audio %.1f %%",
            cl_.event.c_str(), cam_.mode, bw_, bh_, cfg_.quality, (int)v.size(), s / v.size(), 1000 * v.size() / s,
            v[v.size() / 2], v[v.size() * 95 / 100], v[v.size() * 99 / 100], v.back(), R_.stats.gpuMs, R_.stats.draws,
            R_.stats.tris / 1000, au_.cpuLoad() * 100);
        for (auto& r : prof().rows)
            logf("  %-14s cpu %6.2f  gpu %6.2f", r.name, r.cpu, r.gpu);
    }
    shutdown();
    return 0;
}

void App::autoQuality() { // first start only: watch the real GPU cost of the menu scene for a moment, then pick a preset
    if (autoN_ < 0 || scr_ != Scr::Main || !R_.streamingDone())
        return;
    if (++autoN_ < 120)
        return;
    autoN_ = -1;
    float ms = R_.stats.gpuMs / std::max(.25f, R_.stats.scale * R_.stats.scale);
    int q = ms < 5 ? 3 : ms < 15 ? 2 : ms < 27 ? 1 : 0;
    bool v = cfg_.gfx.vsync, f = cfg_.gfx.fullscreen, d = cfg_.gfx.dynamicRes;
    int t = cfg_.gfx.targetFps;
    cfg_.quality = q;
    cfg_.gfx.preset(q);
    cfg_.gfx.vsync = v;
    cfg_.gfx.fullscreen = f;
    cfg_.gfx.dynamicRes = d;
    cfg_.gfx.targetFps = t;
    R_.applySettings(cfg_.gfx);
    dirtyCfg_ = true;
    logf("auto quality: %.1f ms at full resolution, preset %d", ms, q);
}

void App::smoke() { // visits every screen and rides every event for a moment; used by CI and before releases
    auto run = [&](int n) {
        for (int i = 0; i < n; i++) {
            frame(1 / 60.f);
            platSwap();
        }
    };
    run(3);
    for (int s = 0; s <= (int)Scr::Mods; s++) {
        if (s == (int)Scr::Ride || s == (int)Scr::Replay || s == (int)Scr::Results)
            continue;
        toMenu();
        if (s)
            go((Scr)s);
        run(2);
    }
    cl_.ai = true;
    for (size_t e = 0; e < w_.events.size(); e++) {
        startEvent((int)e);
        for (int k = 0; k < 330; k++) {
            ses_.step({}, 1 / 60.);
        }
        handleEvents();
        for (int m = 0; m < CAM_COUNT; m++) {
            cam_.mode = m;
            run(2);
        }
        logf("event %s ok", w_.events[e].id.c_str());
    }
    tele_ = prof_ = true;
    run(3);
    openReplay(ses_.replay, Scr::Main);
    run(20);
    back();
    ses_.result.valid = true;
    for (int m = 0; m < 4; m++) {
        ses_.result.medal = m;
        scr_ = Scr::Results;
        run(2);
    }
    cl_.ai = false;
    for (size_t i = 0; i < bikes_.size(); i += i < handMade_ ? 1 : 7) {
        const BikeSpec& b = bikes_[i];
        cfg_.bike = b.id;
        showBike();
        scr_ = Scr::Garage;
        run(2);
    }
    for (int w = 0; w < 4; w++) {
        cfg_.weather = w;
        freeRide(w_.spawn, 0);
        run(4);
    }
    toMenu();
    run(2);
}
} // namespace tl
