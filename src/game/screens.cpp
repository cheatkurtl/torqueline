// Everything the player sees on top of the 3D picture.
#include <cstring>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <functional>
#include <string>
#include <vector>
#include <ctime>
#include "app.h"
#include "core/profiler.h"
#include "core/util.h"

namespace tl {
static std::string fmt(const char* f, double v) {
    char b[64];
    snprintf(b, sizeof b, f, v);
    return b;
}

static const char* kMedal[] = {"–", "Bronze", "Silber", "Gold"};

static Col medalCol(int m) { return m == 3 ? pal::gold : m == 2 ? pal::silver : m == 1 ? pal::bronze : pal::dim; }

static const char* kKind[] = {"Rennen", "Zeitfahren", "Trial", "Stunt"};
static const char* kWeather[] = {"Klar", "Bewölkt", "Leichter Regen", "Gewitterregen"};
static const char* kTyre[] = {"Slick", "Sport", "Straße", "Enduro", "Stollen", "Trial"};

static std::string clock24(float t) {
    int m = (int)(t * 60 + .5f) % 1440;
    char b[16];
    snprintf(b, sizeof b, "%02d:%02d", m / 60, m % 60);
    return b;
}

std::string App::speedStr(float v) const { return fmt("%.0f", std::fabs(v) * (cfg_.metric ? 3.6f : 2.23694f)); }

bool App::hot(float x, float y, float w, float h) const {
    float mx = in_.mx / ui_.S, my = in_.my / ui_.S;
    return mx >= x && mx < x + w && my >= y && my < y + h;
}

void App::header(const std::string& t, const std::string& s) {
    ui_.gradV(0, 0, ui_.W, 190, {.01f, .012f, .018f, .80f}, {.01f, .012f, .018f, 0});
    ui_.quad({80, 62}, {96, 62}, {88, 106}, {72, 106}, pal::acc);
    ui_.text(112, 64, 58, t, pal::text, 0, .05f);
    if (!s.empty())
        ui_.text(114, 122, 25, s, pal::dim);
}

void App::footer(const std::string& s) {
    ui_.gradV(0, ui_.H - 90, ui_.W, 90, {.01f, .012f, .018f, 0}, {.01f, .012f, .018f, .85f});
    ui_.text(80, ui_.H - 44, 23, s, pal::dim);
    ui_.text(ui_.W - 80, ui_.H - 44, 23,
             in_.pad.connected ? "A Auswählen   B Zurück" : "Enter Auswählen   Esc Zurück   Pfeile Ändern", pal::dim, 2);
}

Item App::toggle(const char* l, bool& v, const char* h) {
    Item i;
    i.label = l;
    i.value = v ? "An" : "Aus";
    i.hint = h;
    auto f = [this, &v] {
        v = !v;
        dirtyCfg_ = true;
    };
    i.ok = f;
    i.adj = [f](int) {
        f();
    };
    return i;
}

Item App::slider(const char* l, float& v, float a, float b, float st, const char* f, float mul, const char* h) {
    Item i;
    i.label = l;
    i.value = fmt(f, v * mul);
    i.hint = h;
    i.bar = sat((v - a) / (b - a));
    i.adj = [this, &v, a, b, st](int d) {
        v = clampf(std::round((v + d * st) / st) * st, a, b);
        dirtyCfg_ = true;
    };
    return i;
}

void App::menu(const std::string& title, const std::string& sub, std::vector<Item> it, float x, float y, float w, float rh) {
    int& s = sel_[(int)scr_];
    const int n = (int)it.size();
    if (!n)
        return;
    s = std::clamp(s, 0, n - 1);
    if (nUp_) {
        s = (s + n - 1) % n;
        sfx(Sfx::Click, .25f);
    }
    if (nDn_) {
        s = (s + 1) % n;
        sfx(Sfx::Click, .25f);
    }
    int rows = std::max(1, std::min(n, (int)((ui_.H - y - 150) / rh))), top = std::clamp(s - rows / 2, 0, n - rows);
    if (!title.empty())
        header(title, sub);
    ui_.rect(x - 14, y - 14, w + 28, rows * rh + 28, pal::panel, 14);
    bool click = false;
    for (int k = 0; k < rows; k++) {
        int i = top + k;
        float yy = y + k * rh;
        Item& t = it[i];
        bool h = hot(x, yy, w, rh);
        if (h && mouseMoved_)
            s = i;
        if (h && in_.mhit[0] && s == i)
            click = true;
        bool on = i == s;
        if (on) {
            ui_.rect(x, yy + 2, w, rh - 4, {1.f, .42f, .08f, .20f}, 8);
            ui_.rect(x, yy + 8, 5, rh - 16, pal::acc, 2.5f);
        }
        Col c = !t.on ? pal::dim.fade(.5f) : on ? pal::text : pal::dim;
        float ty = yy + rh * .5f - 10;
        ui_.text(x + 22, ty, 28, t.label, c, 0, on ? .04f : .025f);
        if (t.bar >= 0) {
            float bx = x + w - 330, bw = 190;
            ui_.rect(bx, yy + rh * .5f - 3, bw, 6, {1, 1, 1, .12f}, 3);
            ui_.rect(bx, yy + rh * .5f - 3, std::max(6.f, bw * t.bar), 6, on ? pal::acc : pal::dim, 3);
            ui_.disc({bx + bw * t.bar, yy + rh * .5f}, on ? 8 : 6, on ? pal::text : pal::dim);
            ui_.text(x + w - 20, ty, 26, t.value, c, 2);
            if (on && in_.mb[0] && hot(bx - 12, yy, bw + 24, rh) && t.adj) {
                float want = sat((in_.mx / ui_.S - bx) / bw);
                if (want > t.bar + .02f)
                    t.adj(1);
                else if (want < t.bar - .02f)
                    t.adj(-1);
                click = false;
            }
        } else if (!t.value.empty()) {
            if (t.adj && on) {
                float vw = Ui::width(t.value, 26);
                ui_.text(x + w - 20, ty, 26, ">", pal::acc, 2);
                ui_.text(x + w - 46, ty, 26, t.value, c, 2);
                ui_.text(x + w - 60 - vw, ty, 26, "<", pal::acc, 2);
            } else
                ui_.text(x + w - 20, ty, 26, t.value, c, 2);
        }
    }
    if (n > rows) {
        float h = rows * rh;
        ui_.rect(x + w + 5, y, 4, h, {1, 1, 1, .08f}, 2);
        ui_.rect(x + w + 5, y + h * top / n, 4, h * rows / n, pal::dim, 2);
    }
    if (!it[s].hint.empty()) {
        ui_.rect(x - 14, y + rows * rh + 22, Ui::width(it[s].hint, 23) + 28, 40, pal::panel, 8);
        ui_.text(x, y + rows * rh + 34, 23, it[s].hint, pal::dim);
    }
    Item t = it[s];
    if (!t.on)
        return;
    if ((nOk_ || click) && t.ok) {
        sfx(Sfx::Accept, .35f);
        nOk_ = false;
        t.ok();
    } else if ((nLt_ || nRt_) && t.adj) {
        sfx(Sfx::Click, .3f);
        t.adj(nRt_ ? 1 : -1);
    } else if (click && t.adj)
        t.adj(1);
}

void App::updateScreen() {
    if (cl_.acceptUpdate)
        return installUpdate();
    const float w = 760, x = (ui_.W - w) * .5f, y = 330;
    ui_.rect(x - 40, y - 40, w + 80, 420, {.03f, .035f, .045f, .96f}, 18);
    ui_.rect(x - 40, y - 40, 8, 420, pal::acc, 4);
    ui_.text(x, y, 52, "Neues Update verfügbar", pal::text, 0, .05f);
    ui_.text(x, y + 74, 28, "Version " + newVersion_ + "   (installiert: " TL_VERSION ")", pal::text);
    ui_.text(x, y + 116, 24, "Spielstände und Einstellungen bleiben erhalten.", pal::dim);
    std::vector<Item> it(2);
    it[0].label = "Jetzt installieren und neu starten";
    it[0].ok = [this] { installUpdate(); };
    it[1].label = "Später";
    it[1].ok = [this] { back(); };
    menu("", "", it, x + 14, y + 190, w - 28, 58);
}

void App::modsScreen() {
    std::vector<Item> it;
    auto add = [&](const std::string& l, const std::string& v, const char* h, std::function<void()> f) {
        Item i;
        i.label = l;
        i.value = v;
        i.hint = h;
        i.ok = f;
        it.push_back(i);
    };
    add("Mods-Ordner öffnen", "", "Dateien hineinkopieren, danach neu einlesen", [this] {
        makeDirs(userDir() + "/mods");
        if (!cl_.hidden)
            platOpenFolder(userDir() + "/mods");
    });
    add("Neu einlesen", "", "", [this] {
        loadMods();
        showBike();
        modNote_ = fmt("%.0f Einträge gefunden", (double)mods_.size());
    });
    for (auto& m : mods_) {
        size_t s = m.ini.rfind('/');
        std::string id = m.ok ? m.ini.substr(s + 1, m.ini.size() - s - 5) : "";
        const BikeSpec* b = nullptr;
        for (auto& k : bikes_)
            if (m.ok && k.id == id && !k.modelFile.empty())
                b = &k;
        Item i;
        i.label = m.name.size() > 34 ? m.name.substr(0, 33) + "…" : m.name;
        if (!b) {
            i.value = m.ok ? "Paket ohne 3D-Modell" : m.note;
            i.on = false;
            it.push_back(i);
            continue;
        }
        Ini ini;
        ini.load(m.ini);
        const std::string base = ini.str("bike.base");
        auto& all = modBases();
        size_t at = 0;
        for (size_t k = 0; k < all.size(); k++)
            if (base == all[k].first)
                at = k;
        auto e = modErr_.find(id);
        i.value = e != modErr_.end() ? e->second : base.empty() ? "eigene Fahrwerte" : std::string("fährt wie ") + all[at].second;
        i.ok = [this, id, brand = b->brand] {
            cfg_.bike = id;
            dirtyCfg_ = true;
            brand_.clear();
            showBike();
            go(Scr::Garage);
        };
        if (!base.empty())
            i.adj = [this, at, path = m.ini](int d) {
                auto& l = modBases();
                Ini n;
                n.load(path);
                n.set("bike.base", std::string(l[(at + l.size() + (size_t)(d > 0 ? 1 : l.size() - 1)) % l.size()].first));
                n.save(path);
                loadMods();
                showBike();
            };
        it.push_back(i);
    }
    menu("Mods", "Motorrad als GLB oder ZIP auf das Fenster ziehen   Links / rechts: Fahrverhalten   Enter: auswählen", it, 90, 200, 1150, 46);
    if (!modNote_.empty())
        ui_.text(90, ui_.H - 110, 28, modNote_, pal::acc);
}

void App::draw(float dt) {
    const Scr at = scr_;
    bool inGame = scr_ == Scr::Ride || scr_ == Scr::Results || scr_ == Scr::Replay;
    if (!inGame && scr_ != Scr::Main && scr_ != Scr::Garage && scr_ != Scr::Setup) {
        bool fromMain = !stack_.empty() && stack_[0] == Scr::Main;
        ui_.rect(0, 0, ui_.W, ui_.H, {.012f, .015f, .022f, fromMain ? .55f : .66f});
    }
    switch (scr_) {
    case Scr::Main: {
        ui_.gradH(0, 0, ui_.W * .62f, ui_.H, {.008f, .010f, .016f, .86f}, {.008f, .010f, .016f, 0});
        ui_.quad({92, 120}, {120, 120}, {104, 186}, {76, 186}, pal::acc);
        ui_.text(140, 124, 84, "TORQUELINE", pal::text, 0, .06f);
        ui_.text(142, 206, 26, "Open-World-Motorradsimulation", pal::dim);
        int md = 0, gold = 0;
        for (auto& m : cfg_.medal) {
            md += m.second > 0;
            gold += m.second == 3;
        }
        if (newVersion_.empty()) {
            std::lock_guard<std::mutex> l(news_->m);
            newVersion_ = news_->version;
        }
        if (!newVersion_.empty() && !asked_) {
            asked_ = true;
            go(Scr::Update);
            break;
        }
        std::vector<Item> it;
        auto add = [&](const char* l, const char* h, std::function<void()> f) {
            Item i;
            i.label = l;
            i.hint = h;
            i.ok = f;
            it.push_back(i);
        };
        add("Freie Fahrt", "8 × 8 km offene Welt: Straßen, Pässe, Trails, Stuntpark",
            [this] { freeRide(w_.spawn, w_.spawnHeading); });
        add("Sundhafen", "Direkt in die Stadt: Hochhäuser, Hafen, Marktplatz", [this] { freeRide(w_.citySpawn, PI / 2); });
        add("Events", "Rennen, Zeitfahren, Trial und Stunt-Show", [this] { go(Scr::Events); });
        add("Garage", "Motorrad wählen und Fahrwerk abstimmen", [this] { go(Scr::Garage); });
        add("Mods", "Eigene Motorräder einfügen (GLB, OBJ, ZIP)", [this] {
            modNote_.clear();
            go(Scr::Mods);
        });
        add("Wetter und Tageszeit", "", [this] { go(Scr::Weather); });
        add("Replays", "", [this] {
            repFiles_.clear();
            go(Scr::Replays);
        });
        add("Einstellungen", "Grafik, Steuerung, Fahrhilfen, Ton", [this] { go(Scr::Settings); });
        add("Hilfe", "Steuerung und Fahrtechnik", [this] { go(Scr::Help); });
        if (!newVersion_.empty())
            add("Neues Update installieren", "Das Spiel wird danach neu gestartet", [this] { installUpdate(); });
        add("Beenden", "", [this] { quit_ = true; });
        menu("", "", it, 90, 280, 470, 54);
        bikeCard(ui_.W - 560, ui_.H - 330, 480);
        ui_.text(ui_.W - 80, 70, 26,
                 fmt("%.0f", md) + " / " + fmt("%.0f Medaillen", (double)w_.events.size()) + fmt("   %.0f × Gold", gold),
                 pal::dim, 2);
        break;
    }
    case Scr::Events:
        eventsScreen();
        break;
    case Scr::Garage:
        garage();
        break;
    case Scr::Setup:
        setupScreen();
        break;
    case Scr::Settings:
    case Scr::Gfx:
    case Scr::Assist:
    case Scr::Sound:
    case Scr::Controls:
    case Scr::View:
    case Scr::Weather:
        settings();
        break;
    case Scr::Ride:
        hud(dt);
        break;
    case Scr::Results:
        results();
        break;
    case Scr::Map:
        mapScreen();
        break;
    case Scr::Replays:
        replays();
        break;
    case Scr::Replay:
        replayBar(dt);
        break;
    case Scr::Tele:
        teleScreen();
        break;
    case Scr::Update:
        updateScreen();
        break;
    case Scr::Mods:
        modsScreen();
        break;
    case Scr::Help:
        help();
        break;
    case Scr::Pause: {
        const EventDef* e = ses_.event();
        std::vector<Item> it;
        auto add = [&](const char* l, std::function<void()> f, bool on = true) {
            Item i;
            i.label = l;
            i.ok = f;
            i.on = on;
            it.push_back(i);
        };
        add("Weiterfahren", [this] { back(); });
        if (e)
            add("Neu starten", [this] { startEvent(curEv_); });
        else
            add("Karte und Schnellreise", [this] { go(Scr::Map); });
        add("Fahrwerk abstimmen", [this] { go(Scr::Setup); });
        add("Telemetrie auswerten", [this] { go(Scr::Tele); });
        add("Replay ansehen", [this] { openReplay(ses_.replay, Scr::Pause); });
        add("Wetter und Tageszeit", [this] { go(Scr::Weather); }, !e);
        add("Einstellungen", [this] { go(Scr::Settings); });
        add("Hilfe", [this] { go(Scr::Help); });
        if (e)
            add("Event verlassen", [this] {
                Vec3 p = ses_.player().bike.s.pos;
                float h = ses_.player().bike.heading();
                freeRide(p, h);
            });
        add("Hauptmenü", [this] { toMenu(); });
        menu("Pause", e ? e->name : "Freie Fahrt", it, 90, 210, 520, 56);
        break;
    }
    }
    if (scr_ != Scr::Ride) {
        float y = 210;
        for (auto& m : msg_) {
            m.life -= dt;
            if (scr_ == Scr::Replay || scr_ == Scr::Results)
                ui_.text(ui_.W * .5f, y, 28, m.t, m.c.fade(sat(m.life * 3)), 1);
            y += 40;
        }
        while (!msg_.empty() && msg_.front().life <= 0)
            msg_.pop_front();
    }
    if (cfg_.fpsShow && !prof_)
        ui_.text(ui_.W - 24, 18, 22, fmt("%.0f fps", 1000 / std::max(.1f, prof().average())), pal::dim, 2);
    if (prof_)
        profiler();
    if (scr_ == at && nBk_ && bind_ < 0 && scr_ != Scr::Ride && scr_ != Scr::Main && scr_ != Scr::Results) {
        nBk_ = false;
        if (cfg_.setups.size() < 200)
            dirtyCfg_ = true;
        back();
    }
}

// ------------------------------------------------------------------------------------------------ HUD
void App::tacho(const BikeVis& v) {
    const BikeSpec& b = v.geo->spec;
    Vec2 c{ui_.W - 210, ui_.H - 200};
    const float A0 = -2.35f, A1 = 1.45f;
    float mx = std::ceil(b.redline * 1.08f / 1000) * 1000, r = sat(v.s.rpm / mx), red = b.redline / mx;
    auto ang = [&](float t) {
        return lerpf(A0, A1, t);
    };
    ui_.disc(c, 168, {.02f, .025f, .032f, .62f});
    ui_.arc(c, 138, 152, A0, A1, {1, 1, 1, .10f});
    ui_.arc(c, 138, 152, ang(red), A1, {1.f, .20f, .16f, .75f});
    bool sh = v.s.rpm > b.redline * .93f;
    Col rc = v.s.limiter || (sh && std::fmod(t_, .12f) < .06f) ? pal::bad : sh ? pal::gold : pal::acc;
    ui_.arc(c, 136, 154, A0, ang(r), rc);
    int st = mx > 9000 ? 2 : 1;
    for (int k = 0; k * 1000 <= mx + 1; k++) {
        float a = ang(k * 1000 / mx), s = std::sin(a), q = -std::cos(a);
        float in = k % st ? 128.f : 124.f;
        ui_.line({c.x + s * in, c.y + q * in}, {c.x + s * 134, c.y + q * 134}, k % st ? 1.5f : 2.5f, {1, 1, 1, .5f});
        if (k % st == 0)
            ui_.text(c.x + s * 108, c.y + q * 108 - 7, 20, fmt("%.0f", k), pal::dim, 1);
    }
    ui_.text(c.x, c.y - 48, 92, speedStr(length(v.s.vel)), pal::text, 1, .055f);
    ui_.text(c.x, c.y + 32, 22, cfg_.metric ? "km/h" : "mph", pal::dim, 1);
    std::string g = v.s.gear > 0 ? fmt("%.0f", v.s.gear) : "N";
    ui_.text(c.x, c.y + 66, 60, g, v.s.shiftTimer > 0 ? pal::acc : pal::text, 1, .05f);
    // lean: horizon that tilts with the bike
    float ln = -std::asin(clampf(-toMat3(v.s.q).x.y, -1, 1));
    Vec2 l{c.x - 250, c.y + 82};
    ui_.rect(l.x - 70, c.y - 48, 140, 190, {.02f, .025f, .032f, .62f}, 14);
    ui_.arc(l, 54, 58, -1.15f, 1.15f, {1, 1, 1, .16f});
    ui_.arc(l, 53, 59, 0, -ln, std::fabs(ln) > 50 * DEG ? pal::bad : pal::blue);
    float s = std::sin(-ln), q = std::cos(ln);
    ui_.line({l.x, l.y}, {l.x + s * 50, l.y - q * 50}, 5, pal::text);
    ui_.text(l.x, l.y + 14, 28, fmt("%.0f°", std::fabs(ln) / DEG), pal::text, 1);
    float thr = v.s.throttle, bf = 0, br = 0;
    if (scr_ == Scr::Ride) {
        bf = ses_.player().ctl.brakeF;
        br = ses_.player().ctl.brakeR;
        thr = ses_.player().ctl.throttle;
    }
    auto bar = [&](float x, float val, Col k) {
        ui_.rect(x, c.y - 36, 12, 48, {1, 1, 1, .10f}, 4);
        float h = 48 * sat(val);
        if (h > 1)
            ui_.rect(x, c.y + 12 - h, 12, h, k, 4);
    };
    bar(l.x - 36, bf, pal::bad);
    bar(l.x - 18, br, {1.f, .5f, .35f, 1});
    bar(l.x + 24, thr, pal::good);
    for (int k = 0; k < 2; k++) {
        float t = v.s.wheel[k].sat;
        Col k1 = !v.s.wheel[k].grounded ? Col{1, 1, 1, .15f} : t > 1 ? pal::bad : t > .8f ? pal::gold : pal::good;
        ui_.rect(c.x + (k ? -34 : 6), c.y + 112, 28, 7, k1, 3);
    } // grip lights: rear left, front right
}

void App::minimap(const BikeVis& v) {
    const float R = 135, X = 60 + R, Y = ui_.H - 60 - R;
    Mat3 M = toMat3(v.s.q);
    float h = std::atan2(M.z.x, M.z.z), sp = length(v.s.vel), view = lerpf(230, 520, smooth(10, 60, sp));
    Vec2 f{std::sin(h), std::cos(h)}, r{-std::cos(h), std::sin(h)};
    auto uv = [&](float sx, float sy) {
        float x = v.s.pos.x + (r.x * sx - f.x * sy) * view, z = v.s.pos.z + (r.y * sx - f.y * sy) * view;
        return Vec2{(x + WHALF) / WSIZE, (z + WHALF) / WSIZE};
    };
    ui_.rect(X - R - 3, Y - R - 3, 2 * R + 6, 2 * R + 6, {0, 0, 0, .55f}, 6);
    ui_.map({X - R, Y - R}, {X + R, Y - R}, {X + R, Y + R}, {X - R, Y + R}, uv(-1, -1), uv(1, -1), uv(1, 1), uv(-1, 1),
            {.95f, .95f, .95f, .88f});
    auto to = [&](Vec3 p, bool clampIt, Vec2& o) {
        Vec2 d{p.x - v.s.pos.x, p.z - v.s.pos.z};
        float sx = dot(d, r) / view, sy = -dot(d, f) / view;
        float m = std::max(std::fabs(sx), std::fabs(sy));
        if (m > .95f) {
            if (!clampIt)
                return false;
            sx *= .95f / m;
            sy *= .95f / m;
        }
        o = {X + sx * R, Y + sy * R};
        return true;
    };
    Vec2 q;
    if (const Path* p = ses_.path()) {
        Vec2 last;
        bool have = false;
        float s0 = ses_.player().s;
        for (int k = -8; k <= 90; k++) {
            float s = s0 + k * 12.f;
            if (!p->closed && (s < 0 || s > p->len)) {
                have = false;
                continue;
            }
            Vec2 o;
            if (to(p->at(p->closed ? std::fmod(s + p->len, p->len) : s).p, false, o)) {
                if (have)
                    ui_.line(last, o, 4, k > 0 ? pal::acc : pal::dim);
                last = o;
                have = true;
            } else
                have = false;
        }
    } else if (ses_.trialGates()) {
        for (size_t k = 0; k < ses_.trialGates()->size(); k++)
            if (to((*ses_.trialGates())[k], true, q))
                ui_.disc(q, (int)k == ses_.gate ? 7 : 4, (int)k == ses_.gate ? pal::acc : pal::dim);
    } else
        for (auto& e : w_.events)
            if (to(e.start, false, q)) {
                ui_.disc(q, 8, {0, 0, 0, .7f});
                ui_.disc(q, 6,
                         e.kind == EventKind::Race        ? pal::acc
                         : e.kind == EventKind::TimeTrial ? pal::blue
                         : e.kind == EventKind::Trial     ? pal::good
                                                          : Col{.8f, .35f, 1, 1});
            }
    for (size_t i = 1; i < vis_.size(); i++)
        if (to(vis_[i].s.pos, false, q)) {
            ui_.disc(q, 6, {0, 0, 0, .8f});
            ui_.disc(q, 4.5f, vis_[i].ghost ? pal::blue : pal::text);
        }
    ui_.tri({X, Y - 12}, {X + 8, Y + 9}, {X, Y + 4}, pal::acc);
    ui_.tri({X, Y - 12}, {X, Y + 4}, {X - 8, Y + 9}, pal::acc);
    float n = -h;
    Vec2 np{X + std::sin(PI - h) * 0, Y};
    (void)n;
    (void)np;
}

void App::raceInfo() {
    const EventDef& e = *ses_.event();
    const Agent& a = ses_.player();
    float x = 60, y = 50;
    ui_.rect(x - 20, y - 20, 330, e.kind == EventKind::Race ? 178 : 158, {.02f, .025f, .032f, .62f}, 12);
    double t = std::max(0.0, ses_.lapTime());
    if (e.kind == EventKind::Race || e.kind == EventKind::TimeTrial) {
        if (e.kind == EventKind::Race) {
            ui_.text(x, y, 70, fmt("%.0f", a.place), pal::text, 0, .055f);
            ui_.text(x + 8 + Ui::width(fmt("%.0f", a.place), 70), y + 20, 30, "/ " + fmt("%.0f", (double)ses_.agents.size()),
                     pal::dim);
        } else
            ui_.text(x, y + 6, 30, "Zeitfahren", pal::dim);
        ui_.text(x + 290, y + 6, 30, "Runde " + fmt("%.0f", std::min(a.lap + 1, e.laps)) + "/" + fmt("%.0f", e.laps), pal::text,
                 2);
        float yy = y + (e.kind == EventKind::Race ? 68 : 48);
        ui_.text(x, yy, 40, a.done ? fmtTime(a.finish) : t > 0 ? fmtTime(t) : "0:00.000", pal::text, 0, .04f);
        ui_.text(x, yy + 42, 23,
                 "Beste " +
                     fmtTime(a.bestLap > 0 ? a.bestLap
                             : hasGhost_   ? ghostBest_
                                           : 0) +
                     "   Gold " + fmtTime(ses_.medalTime[2]),
                 pal::dim);
        if (hasGhost_ && ses_.phase == Phase::Running && t > 2) {
            char b[32];
            snprintf(b, sizeof b, "%+.2f", delta_);
            ui_.rect(ui_.W * .5f - 80, 46, 160, 46, {.02f, .025f, .032f, .6f}, 10);
            ui_.text(ui_.W * .5f, 58, 32, b, delta_ <= 0 ? pal::good : pal::bad, 1, .04f);
        }
        if (e.kind == EventKind::Race) {
            std::vector<const Agent*> o;
            for (auto& k : ses_.agents)
                o.push_back(&k);
            std::sort(o.begin(), o.end(), [](const Agent* p, const Agent* q) { return p->place < q->place; });
            float ry = y + 180;
            for (size_t i = 0; i < o.size(); i++) {
                bool me = o[i] == &a;
                ui_.rect(x - 20, ry, 330, 32, me ? Col{1.f, .42f, .08f, .32f} : Col{.02f, .025f, .032f, .45f}, 5);
                ui_.text(x - 6, ry + 8, 22, fmt("%.0f", o[i]->place), pal::text);
                ui_.rect(x + 24, ry + 8, 6, 16,
                         {std::sqrt(o[i]->col[0].x), std::sqrt(o[i]->col[0].y), std::sqrt(o[i]->col[0].z), 1}, 2);
                ui_.text(x + 40, ry + 8, 22, o[i]->name, me ? pal::text : pal::dim);
                if (!me && !o[i]->done && !a.done) {
                    char b[32];
                    snprintf(b, sizeof b, "%+.0f m", o[i]->total - a.total);
                    ui_.text(x + 296, ry + 8, 20, b, pal::dim, 2);
                }
                ry += 35;
            }
        }
    } else if (e.kind == EventKind::Trial) {
        ui_.text(x, y, 30, e.name, pal::dim);
        ui_.text(x, y + 42, 42, fmtTime(ses_.clock > 0 ? ses_.clock : .001), pal::text, 0, .04f);
        ui_.text(x, y + 92, 28, fmt("Strafpunkte %.0f", ses_.penalties) + fmt("   Tor %.0f", ses_.gate),
                 ses_.penalties ? pal::bad : pal::good);
    } else {
        double left = std::max(0.0, 90 - ses_.clock);
        ui_.text(x, y, 30, "Stunt-Show", pal::dim);
        ui_.text(x, y + 42, 42, fmt("%.1f s", left), left < 10 ? pal::bad : pal::text, 0, .04f);
        ui_.text(x, y + 92, 28, fmt("%.0f Punkte", ses_.tricks.score) + "   Gold 12000", pal::gold);
    }
}

void App::hud(float dt) {
    if (cl_.nohud || vis_.empty() || !vis_[0].geo)
        return;
    const BikeVis& v = vis_[0];
    if (cfg_.hud) {
        tacho(v);
        if (cfg_.minimap)
            minimap(v);
        if (ses_.event())
            raceInfo();
    }
    if (tele_)
        teleOverlay();
    if (ses_.phase == Phase::Countdown) {
        int n = (int)std::ceil(ses_.countdown);
        if (n >= 1 && n <= 3) {
            float fr = ses_.countdown - std::floor(ses_.countdown);
            ui_.text(ui_.W * .5f, 300 - fr * 14, 190 + fr * 50, fmt("%.0f", n), pal::text.fade(sat(fr * 2.5f)), 1, .06f);
        } else if (n > 3 && ses_.event()) {
            ui_.text(ui_.W * .5f, 300, 64, ses_.event()->name, pal::text, 1, .05f);
        }
    }
    const TrickState& t = ses_.tricks;
    if (t.combo + t.pending > 60 || t.wheelie > .45f) {
        float y = ui_.H * .66f;
        ui_.text(ui_.W * .5f, y, 54, t.label, pal::gold, 1, .05f);
        char b[64];
        snprintf(b, sizeof b, "%.0f × %d", t.combo + t.pending, std::max(1, t.mult));
        ui_.text(ui_.W * .5f, y + 54, 36, b, pal::text, 1);
        float left = 1 - sat(t.idle / COMBO_TIME); // time to link the next trick
        ui_.rect(ui_.W * .5f - 150, y + 98, 300, 6, {1, 1, 1, .14f}, 3);
        ui_.rect(ui_.W * .5f - 150 * left, y + 98, 300 * left, 6, left < .35f ? pal::bad : pal::gold, 3);
        if (t.chain.size() > 1) {
            std::string c;
            for (auto& n : t.chain)
                c += (c.empty() ? "" : "  +  ") + n;
            ui_.text(ui_.W * .5f, y - 34, 24, c, pal::text, 1);
        }
        if (t.last == 0 && t.wheelie > .45f) {
            snprintf(b, sizeof b, "%.1f s   %.0f m", t.wheelie, t.curDist);
            ui_.text(ui_.W * .5f, y + 112, 26, b, pal::dim, 1);
        }
    }
    float y = 230;
    for (auto& m : msg_) {
        m.life -= dt;
        ui_.text(ui_.W * .5f, y, m.size, m.t, m.c.fade(sat(m.life * 3)), 1, .045f);
        y += m.size + 16;
    }
    while (!msg_.empty() && msg_.front().life <= 0)
        msg_.pop_front();
    if (ses_.phase == Phase::Free) {
        const Vec3 p = ses_.player().bike.s.pos;
        for (size_t i = 0; i < w_.events.size(); i++)
            if (length2(w_.events[i].start - p) < 9 * 9) {
                const EventDef& e = w_.events[i];
                ui_.rect(ui_.W * .5f - 330, ui_.H - 190, 660, 96, pal::panel, 12);
                ui_.text(ui_.W * .5f, ui_.H - 172, 32, e.name, pal::text, 1);
                ui_.text(ui_.W * .5f, ui_.H - 132, 24,
                         std::string(kKind[(int)e.kind]) + (in_.pad.connected ? "   A: Starten" : "   Enter: Starten"), pal::acc,
                         1);
                if (nOk_ && ses_.player().bike.speed() < 6) {
                    startEvent((int)i);
                    return;
                }
                break;
            }
    }
    if (ses_.path()) {
        const Agent& a = ses_.player();
        PathPt q = ses_.path()->at(a.s);
        float d = dot(Vec3{q.dir.x, 0, q.dir.y}, a.bike.s.vel);
        if (d < -3 && ses_.phase == Phase::Running && std::fmod(t_, .8f) < .5f)
            ui_.text(ui_.W * .5f, 170, 48, "FALSCHE RICHTUNG", pal::bad, 1, .05f);
        else if (std::fabs(a.lat) > 14 && ses_.phase == Phase::Running && !a.done)
            ui_.text(ui_.W * .5f, 180, 28,
                     std::string(in_.pad.connected ? std::string("Back") : keyName(cfg_.key[A_RESET])) + ": zur\xC3\xBC"
                                                                                                         "ck auf die Strecke",
                     pal::gold, 1);
    }
    if (cfg_.firstRun && t_ < 60 && curEv_ < 0)
        ui_.text(ui_.W * .5f, ui_.H - 56, 24,
                 "F1 Hilfe    " + std::string(keyName(cfg_.key[A_THROTTLE])) + " Gas    " + keyName(cfg_.key[A_BRAKEF]) +
                     " Bremse    " + keyName(cfg_.key[A_LEFT]) + "/" + keyName(cfg_.key[A_RIGHT]) + " Neigen    " +
                     keyName(cfg_.key[A_MAP]) + " Karte",
                 pal::dim, 1);
}

static void graph(Ui& u, float x, float y, float w, float h, const char* name, const std::deque<TelSample>& s, size_t a, size_t b,
                  float lo, float hi, const std::function<float(const TelSample&)>& f, Col c, bool label = true) {
    if (b <= a + 2)
        return;
    int n = std::min<int>((int)(w / 2.5f), (int)(b - a));
    Vec2 l;
    for (int i = 0; i < n; i++) {
        const TelSample& t = s[a + (b - a - 1) * (size_t)i / std::max(1, n - 1)];
        Vec2 p{x + w * i / (n - 1.f), y + h - h * sat((f(t) - lo) / (hi - lo))};
        if (i)
            u.line(l, p, 2, c);
        l = p;
    }
    if (label)
        u.text(x + 6, y + 6, 18, name, c);
}

void App::teleOverlay() {
    const auto& s = ses_.telemetry.s;
    size_t b = s.size(), a = b > 600 ? b - 600 : 0;
    float x = ui_.W - 520, y = 60, w = 460, h = 62;
    const BikeSpec& k = ses_.player().bike.spec;
    ui_.rect(x - 14, y - 12, w + 28, 5 * (h + 12) + 14, {.02f, .025f, .032f, .72f}, 10);

    struct G {
        const char* n;
        float lo, hi;
        std::function<float(const TelSample&)> f;
        Col c;
    };

    const G g[] = {{"Tempo", 0, std::max(40.f, k.topGearSpeed()), [](const TelSample& t) { return t.speed; }, pal::text},
                   {"Drehzahl", 0, k.redline * 1.05f, [](const TelSample& t) { return t.rpm; }, pal::acc},
                   {"Schräglage", -60, 60, [](const TelSample& t) { return t.lean; }, pal::blue},
                   {"Federweg vorn", 0, k.susp[0].travel, [](const TelSample& t) { return t.suspF; }, pal::good},
                   {"Reifennutzung hinten", 0, 1.5f, [](const TelSample& t) { return t.slipR; }, pal::gold}};
    for (int i = 0; i < 5; i++) {
        float yy = y + i * (h + 12);
        ui_.line({x, yy + h}, {x + w, yy + h}, 1, pal::line);
        graph(ui_, x, yy, w, h, g[i].n, s, a, b, g[i].lo, g[i].hi, g[i].f, g[i].c);
    }
    graph(
        ui_, x, y + 3 * (h + 12), w, h, "", s, a, b, 0, k.susp[1].travel, [](const TelSample& t) { return t.suspR; }, pal::dim,
        false);
}

void App::profiler() {
    Profiler& p = prof();
    float x = 60, y = 260, w = 520;
    int n = 0;
    for (auto& r : p.rows)
        n += r.cpu > .01 || r.gpu > .01;
    ui_.rect(x - 16, y - 16, w + 32, 250 + n * 24, {.02f, .025f, .032f, .86f}, 10);
    char b[128];
    snprintf(b, sizeof b, "%.1f ms   %.0f fps   p99 %.1f ms   GPU %.1f ms", p.average(), 1000 / std::max(.01f, p.average()),
             p.percentile(.99f), R_.stats.gpuMs);
    ui_.text(x, y, 24, b);
    float gy = y + 34, gh = 80;
    for (int i = 0; i < 240; i++) {
        float m = p.hist[(p.pos + i) % 240], h = gh * sat(m / 40);
        ui_.rect(x + i * w / 240.f, gy + gh - h, w / 240.f, h, m > 33.4f ? pal::bad : m > 16.8f ? pal::gold : pal::good);
    }
    ui_.line({x, gy + gh - gh * 16.7f / 40}, {x + w, gy + gh - gh * 16.7f / 40}, 1, {1, 1, 1, .4f});
    snprintf(b, sizeof b, "%d Draws  %dk Dreiecke  %d Bäume (%d nah)", R_.stats.draws, R_.stats.tris / 1000, R_.stats.trees,
             R_.stats.treesNear);
    ui_.text(x, gy + gh + 14, 20, b, pal::dim);
    snprintf(b, sizeof b, "%d Knoten  %d verdeckt  %d Partikel  Skala %.2f  Audio %.1f %%", R_.stats.nodes, R_.stats.occluded,
             (int)fx_.count(), R_.stats.scale, au_.cpuLoad() * 100);
    ui_.text(x, gy + gh + 38, 20, b, pal::dim);
    float yy = gy + gh + 72;
    ui_.text(x + 380, yy, 18, "CPU ms", pal::dim, 2);
    ui_.text(x + 500, yy, 18, "GPU ms", pal::dim, 2);
    yy += 22;
    for (auto& r : p.rows) {
        if (r.cpu <= .01 && r.gpu <= .01)
            continue;
        ui_.text(x, yy, 20, r.name, pal::text);
        if (r.cpu > .001)
            ui_.text(x + 380, yy, 20, fmt("%.2f", r.cpu), pal::dim, 2);
        if (r.gpu > .001)
            ui_.text(x + 500, yy, 20, fmt("%.2f", r.gpu), pal::dim, 2);
        yy += 24;
    }
}

// ------------------------------------------------------------------------------------------------ menu screens
void App::bikeCard(float x, float y, float w) {
    const BikeSpec& b = bikeSpec(cfg_.bike);
    ui_.rect(x - 20, y - 20, w + 40, 250, pal::panel, 14);
    ui_.text(x, y, 26, b.brand, pal::acc);
    ui_.text(x, y + 32, 44, b.model, pal::text, 0, .045f);
    ui_.text(x + w, y, 24, categoryName(b.category) + (b.family.empty() ? std::string() : "  " + std::to_string(b.year)), pal::dim, 2);

    struct Q {
        const char* n;
        float v;
        std::string t;
    };

    float ps = b.peakPower() * 1.35962f;
    const Q q[] = {{"Leistung", ps / 220, fmt("%.0f PS", ps)},
                   {"Gewicht", 1 - (b.mass - 60) / 220, fmt("%.0f kg", b.mass)},
                   {"Endtempo", b.topGearSpeed() / 90, fmt("%.0f km/h", b.topGearSpeed() * 3.6f)},
                   {"Federweg", b.susp[0].travel / .32f, fmt("%.0f mm", b.susp[0].travel * 1000)}};
    float yy = y + 92;
    for (auto& k : q) {
        ui_.text(x, yy, 22, k.n, pal::dim);
        ui_.rect(x + 130, yy + 5, w - 270, 7, {1, 1, 1, .10f}, 3.5f);
        ui_.rect(x + 130, yy + 5, (w - 270) * clampf(k.v, .04f, 1), 7, pal::acc, 3.5f);
        ui_.text(x + w, yy, 22, k.t, pal::text, 2);
        yy += 32;
    }
}

void App::garage() {
    if (cl_.nohud) // pictures of the machine only
        return;
    ui_.gradH(0, 0, ui_.W * .5f, ui_.H, {.008f, .010f, .016f, .75f}, {.008f, .010f, .016f, 0});
    const BikeSpec& now = bikeSpec(cfg_.bike);
    std::vector<std::string> brands;
    for (auto& b : bikes_)
        if (std::find(brands.begin(), brands.end(), b.brand) == brands.end())
            brands.push_back(b.brand);
    std::sort(brands.begin(), brands.end());
    int& s = sel_[(int)Scr::Garage];
    auto pickBike = [this](const BikeSpec& b) {
        cfg_.bike = b.id;
        dirtyCfg_ = true;
        showBike();
    };
    // One row per model line; left and right walk through its model years.
    std::vector<std::vector<const BikeSpec*>> lines;
    auto collect = [&](const std::string& brand) {
        lines.clear();
        for (auto& b : bikes_) {
            if (b.brand != brand)
                continue;
            if (!b.family.empty() && !lines.empty() && lines.back()[0]->family == b.family)
                lines.back().push_back(&b);
            else
                lines.push_back({&b});
        }
    };
    if (brand_.empty()) { // first visit: open on the current machine
        brand_ = now.brand;
        collect(brand_);
        for (size_t i = 0; i < lines.size(); i++)
            for (auto* b : lines[i])
                if (b->id == now.id)
                    s = (int)i + 2;
    }
    collect(brand_);
    std::vector<Item> it;
    {
        Item i;
        i.label = "Marke";
        i.value = brand_;
        i.adj = [this, brands, pickBike](int d) {
            size_t n = brands.size(), k = (size_t)(std::find(brands.begin(), brands.end(), brand_) - brands.begin());
            brand_ = brands[(k + n + (size_t)(d > 0 ? 1 : n - 1)) % n];
            for (auto& b : bikes_)
                if (b.brand == brand_) {
                    pickBike(b);
                    break;
                }
        };
        it.push_back(i);
        Item p;
        p.label = "Farbe";
        int k = cfg_.paint.count(now.id) ? std::clamp(cfg_.paint[now.id], 0, PAINTS - 1) : 0;
        p.value = kPaint[k].name;
        p.adj = [this, k](int d) {
            for (auto& b : bikes_)
                if (b.id == cfg_.bike) {
                    cfg_.paint[b.id] = (k + d + PAINTS) % PAINTS;
                    if (b.family.empty() && cfg_.paint[b.id] == 0) // back to the colours of its own file
                        for (auto& o : loadBikes(dataDir()))
                            if (o.id == b.id) {
                                b.color = o.color;
                                b.color2 = o.color2;
                                b.color3 = o.color3;
                            }
                    applyPaint(b);
                }
            dirtyCfg_ = true;
            showBike();
        };
        if (!now.modelFile.empty()) { // imported machines carry their own paint; here they can be turned around instead
            p.label = "Modell drehen";
            p.value = fmt("%.0f°", now.modelTurn);
            p.adj = [this, id = now.id](int d) {
                for (auto& m : mods_)
                    if (m.ok && m.ini.find("/" + id + ".ini") != std::string::npos) {
                        Ini i;
                        i.load(m.ini);
                        i.set("model.turn", (int)std::fmod(i.num("model.turn", 0) + (d > 0 ? 90 : 270), 360.f));
                        i.save(m.ini);
                        loadMods();
                        showBike();
                        return;
                    }
            };
        }
        it.push_back(p);
    }
    for (auto& l : lines) {
        size_t at = 0;
        bool mine = false;
        for (size_t k = 0; k < l.size(); k++)
            if (l[k]->id == now.id) {
                at = k;
                mine = true;
            }
        if (!mine)
            at = l.size() - 1;
        const BikeSpec* b = l[at];
        Item i;
        i.label = b->model;
        i.value = b->family.empty() ? std::string(categoryName(b->category)) : std::to_string(b->year);
        i.ok = [this, b, pickBike] {
            if (cfg_.bike != b->id)
                pickBike(*b);
            go(Scr::Setup);
        };
        if (l.size() > 1)
            i.adj = [l, at, pickBike](int d) {
                pickBike(*l[(at + l.size() + (size_t)(d > 0 ? 1 : l.size() - 1)) % l.size()]);
            };
        it.push_back(i);
    }
    menu("Garage", "Links / rechts: Baujahr   Enter: Fahrwerk abstimmen", it, 90, 200, 640, 46);
    if (scr_ == Scr::Garage && s >= 2 && s - 2 < (int)lines.size()) { // the highlighted line is the one on the stand
        bool mine = false;
        for (auto* b : lines[(size_t)s - 2])
            mine |= b->id == cfg_.bike;
        if (!mine && bikeSpec(cfg_.bike).brand == brand_)
            pickBike(*lines[(size_t)s - 2].back());
    }
    bikeCard(ui_.W - 560, ui_.H - 370, 480);
    const BikeSpec& b = bikeSpec(cfg_.bike);
    float x = ui_.W - 580, y = 190, w = 520, h = 210;
    ui_.rect(x, y, w, h + 50, pal::panel, 14);
    float mt = 1, mp = 1;
    for (float r = b.idle; r <= b.redline; r += 100) {
        mt = std::max(mt, b.torqueAt(r));
        mp = std::max(mp, b.torqueAt(r) * r);
    }
    Vec2 l1, l2;
    for (int i = 0; i <= 60; i++) {
        float r = lerpf(b.idle, b.redline, i / 60.f), px = x + 24 + (w - 48) * i / 60.f;
        Vec2 a{px, y + h - (h - 50) * b.torqueAt(r) / mt}, c{px, y + h - (h - 50) * b.torqueAt(r) * r / mp};
        if (i) {
            ui_.line(l1, a, 3, pal::blue);
            ui_.line(l2, c, 3, pal::acc);
        }
        l1 = a;
        l2 = c;
    }
    ui_.text(x + 24, y + h + 20, 20, fmt("Drehmoment max. %.0f Nm", mt), pal::blue);
    ui_.text(x + w - 24, y + h + 20, 20, fmt("%.0f U/min", b.redline), pal::dim, 2);
    ui_.text(x + 24, y + 16, 20, "Leistung und Drehmoment", pal::dim);
    footer(b.brand + " " + b.model + "  " + std::to_string(b.year) + "  " + fmt("%.0f ccm", b.displacement) +
           (b.estimated.empty()                             ? ""
            : b.estimated == "all"                          ? "   Alle Daten geschätzt"
            : b.estimated.find("kg") != std::string::npos ? "   Leistung und Gewicht geschätzt"
                                                          : "   Leistung geschätzt"));
}

void App::setupScreen() {
    const BikeSpec& b = bikeSpec(cfg_.bike);
    Setup& s = cfg_.setups[b.id];
    std::vector<Item> it;
    it.push_back(slider("Federrate vorn", s.spring[0], .7f, 1.4f, .02f, "%.0f %%", 100,
                        "Härter: weniger Eintauchen beim Bremsen, weniger Grip auf Wellen"));
    it.push_back(slider("Federrate hinten", s.spring[1], .7f, 1.4f, .02f, "%.0f %%", 100,
                        "Härter: mehr Traktion beim Beschleunigen, weniger Komfort"));
    it.push_back(slider("Druckstufe vorn", s.comp[0], .5f, 2, .05f, "%.0f %%", 100, "Dämpfung beim Einfedern"));
    it.push_back(slider("Druckstufe hinten", s.comp[1], .5f, 2, .05f, "%.0f %%", 100,
                        "Mehr Druckstufe hilft gegen Durchschlagen nach Sprüngen"));
    it.push_back(slider("Zugstufe vorn", s.reb[0], .5f, 2, .05f, "%.0f %%", 100, "Dämpfung beim Ausfedern"));
    it.push_back(
        slider("Zugstufe hinten", s.reb[1], .5f, 2, .05f, "%.0f %%", 100, "Zu wenig: Das Heck kickt nach Absprungkanten"));
    it.push_back(
        slider("Übersetzung", s.final, .8f, 1.25f, .01f, "%.0f %%", 100, "Größer: mehr Beschleunigung, weniger Endtempo"));
    it.push_back(slider("Bremsbalance", s.brakeBias, -.3f, .3f, .02f, "%+.0f %%", 100, "Plus: mehr Bremskraft vorn"));
    it.push_back(
        slider("Motorkennfeld", s.engineMap, .5f, 1, .05f, "%.0f %%", 100, "Weniger hilft bei Nässe und auf losem Boden"));
    it.push_back(slider("Lenkungsdämpfer", s.steerDamper, .3f, 3, .1f, "%.0f %%", 100, "Beruhigt die Front bei hohem Tempo"));
    {
        Item i;
        i.label = "Reifen";
        i.value = s.tyre < 0 ? std::string("Serie (") + kTyre[(int)b.tyre] + ")" : kTyre[s.tyre];
        i.hint = "Slick: nur trockener Asphalt. Stollen: loser Boden. Serie: bei Regen Sport statt Slick";
        i.adj = [this, &s](int d) {
            s.tyre = (s.tyre + 1 + d + 7) % 7 - 1;
            dirtyCfg_ = true;
        };
        it.push_back(i);
    }
    {
        Item i;
        i.label = "Zurücksetzen";
        i.ok = [this, &s] {
            s = Setup{};
            dirtyCfg_ = true;
        };
        it.push_back(i);
    }
    Setup before = s;
    menu("Abstimmung", b.brand + " " + b.model, it, 90, 190, 760, 50);
    if (memcmp(&before, &s, sizeof s)) {
        Bike& k = ses_.player().bike;
        if (k.spec.id == b.id && !ses_.player().ai) {
            BikeState keep = k.s;
            Assists as = k.assists;
            k.init(k.spec, s);
            k.assists = as;
            k.s = keep;
        }
    }
    footer("Änderungen gelten sofort und werden je Motorrad gespeichert");
}

void App::eventsScreen() {
    std::vector<Item> it;
    for (size_t i = 0; i < w_.events.size(); i++) {
        const EventDef& e = w_.events[i];
        Item t;
        t.label = e.name;
        t.value = kKind[(int)e.kind];
        t.ok = [this, i] {
            startEvent((int)i);
        };
        it.push_back(t);
    }
    menu("Events", "", it, 90, 170, 700, 52);
    if (scr_ != Scr::Events)
        return;
    const EventDef& e = w_.events[std::clamp(sel_[(int)Scr::Events], 0, (int)w_.events.size() - 1)];
    float x = 860, y = 156, w = ui_.W - x - 80;
    ui_.rect(x, y, w, 760, pal::panel, 14);
    ui_.text(x + 30, y + 28, 44, e.name, pal::text, 0, .045f);
    ui_.text(x + 30, y + 84, 26,
             std::string(kKind[(int)e.kind]) + "  ·  " + categoryName(e.cat) +
                 (e.laps > 1 ? fmt("  ·  %.0f Runden", e.laps) : "") + (e.rivals ? fmt("  ·  %.0f Gegner", e.rivals) : ""),
             pal::dim);
    std::vector<Vec3> pts;
    if (e.kind == EventKind::Trial)
        pts = w_.trialSections[e.path];
    else if (e.path >= 0) {
        const Path& p = w_.paths[e.path];
        for (int k = 0; k <= 160; k++)
            pts.push_back(p.at(p.len * std::min(k / 160.f, .9999f)).p);
    }
    Vec2 mn{1e9f, 1e9f}, mx{-1e9f, -1e9f};
    for (auto& p : pts) {
        mn = {std::min(mn.x, p.x), std::min(mn.y, p.z)};
        mx = {std::max(mx.x, p.x), std::max(mx.y, p.z)};
    }
    if (pts.empty()) {
        mn = {e.start.x - 150, e.start.z - 150};
        mx = {e.start.x + 150, e.start.z + 150};
    }
    Vec2 c = (mn + mx) * .5f;
    float sz = std::max({mx.x - mn.x, mx.y - mn.y, 60.f}) * .58f;
    float S = std::min(w - 60, 430.f) * .5f, cx = x + w * .5f, cy = y + 350;
    auto uv = [&](float a, float b) {
        return Vec2{(c.x + a * sz + WHALF) / WSIZE, (c.y + b * sz + WHALF) / WSIZE};
    };
    ui_.map({cx - S, cy - S}, {cx + S, cy - S}, {cx + S, cy + S}, {cx - S, cy + S}, uv(-1, -1), uv(1, -1), uv(1, 1), uv(-1, 1),
            {.75f, .75f, .75f, 1});
    for (size_t k = 1; k < pts.size(); k++) {
        auto q = [&](Vec3 p) {
            return Vec2{cx + (p.x - c.x) / sz * S, cy + (p.z - c.y) / sz * S};
        };
        ui_.line(q(pts[k - 1]), q(pts[k]), 4, pal::acc);
    }
    ui_.disc({cx + (e.start.x - c.x) / sz * S, cy + (e.start.z - c.y) / sz * S}, 9, pal::text);
    auto b = cfg_.best.find(e.id);
    int m = cfg_.medal.count(e.id) ? cfg_.medal.at(e.id) : 0;
    std::string bs = b == cfg_.best.end()         ? "noch keine Wertung"
                     : e.kind == EventKind::Stunt ? fmt("%.0f Punkte", b->second)
                     : e.kind == EventKind::Trial ? fmt("%.0f Strafpunkte", b->second)
                                                  : fmtTime(b->second);
    ui_.text(x + 30, y + 620, 28, "Bestwert  " + bs, pal::text);
    ui_.disc({x + 44, y + 688}, 14, medalCol(m));
    ui_.text(x + 72, y + 678, 28, m ? kMedal[m] : "keine Medaille", medalCol(m));
    if (e.path >= 0 && e.kind != EventKind::Trial)
        ui_.text(x + w - 30, y + 620, 26, fmt("%.2f km", w_.paths[e.path].len / 1000), pal::dim, 2);
    footer("Passt dein Motorrad nicht zur Klasse, bekommst du ein passendes gestellt");
}

void App::settings() {
    std::vector<Item> it;
    std::string title = "Einstellungen";
    auto link = [&](const char* l, Scr s, const char* h) {
        Item i;
        i.label = l;
        i.hint = h;
        i.ok = [this, s] {
            go(s);
        };
        it.push_back(i);
    };
    auto pick = [&](const char* l, int& v, int n, const char* const* names, const char* h,
                    std::function<void()> after = nullptr) {
        Item i;
        i.label = l;
        i.value = v < n ? names[v] : "Eigene";
        i.hint = h;
        i.adj = [this, &v, n, after](int d) {
            v = ((v >= n ? 0 : v) + d + n) % n;
            dirtyCfg_ = true;
            if (after)
                after();
        };
        it.push_back(i);
    };
    GfxSettings before = cfg_.gfx;
    float x = 90, w = 820;
    switch (scr_) {
    case Scr::Settings:
        link("Grafik", Scr::Gfx, "Qualität, Auflösung, Bildrate");
        link("Fahrhilfen", Scr::Assist, "Von Einsteiger bis Profi");
        link("Steuerung", Scr::Controls, "Tasten, Empfindlichkeit, Vibration");
        link("Ton", Scr::Sound, "");
        link("Ansicht und Spiel", Scr::View, "Kamera, HUD, Gegner, Telemetrie");
        w = 520;
        break;
    case Scr::Gfx: {
        title = "Grafik";
        static const char* q[] = {"Niedrig", "Mittel", "Hoch", "Ultra"};
        static const char* lv[] = {"Aus", "Niedrig", "Mittel", "Hoch"};
        static const char* lt[] = {"Niedrig", "Mittel", "Hoch", "Ultra"};
        pick("Voreinstellung", cfg_.quality, 4, q, "Setzt alle Werte darunter", [this] {
            bool v = cfg_.gfx.vsync, f = cfg_.gfx.fullscreen, d = cfg_.gfx.dynamicRes;
            int t = cfg_.gfx.targetFps;
            cfg_.gfx.preset(cfg_.quality);
            cfg_.gfx.vsync = v;
            cfg_.gfx.fullscreen = f;
            cfg_.gfx.dynamicRes = d;
            cfg_.gfx.targetFps = t;
        });
        auto cust = [this] {
            cfg_.quality = 4;
        };
        {
            Item i = toggle("Vollbild", cfg_.gfx.fullscreen, "Auch mit F11");
            it.push_back(i);
        }
        it.push_back(toggle("VSync", cfg_.gfx.vsync));
        it.push_back(
            toggle("Dynamische Auflösung", cfg_.gfx.dynamicRes, "Hält die Zielbildrate, indem die 3D-Auflösung angepasst wird"));
        {
            Item i;
            i.label = "Zielbildrate";
            i.value = fmt("%.0f fps", cfg_.gfx.targetFps);
            i.adj = [this](int d) {
                static const int f[] = {30, 60, 75, 90, 120, 144, 165, 240};
                int k = 0;
                for (int j = 0; j < 8; j++)
                    if (f[j] <= cfg_.gfx.targetFps)
                        k = j;
                cfg_.gfx.targetFps = f[std::clamp(k + d, 0, 7)];
                dirtyCfg_ = true;
            };
            it.push_back(i);
        }
        it.push_back(slider("3D-Auflösung", cfg_.gfx.scale, .5f, 1.5f, .05f, "%.0f %%", 100));
        pick("Schatten", cfg_.gfx.shadows, 4, lv, "", cust);
        pick("Gras", cfg_.gfx.grass, 4, lv, "", cust);
        pick("Bäume", cfg_.gfx.trees, 4, lt, "Entfernung der 3D-Bäume", cust);
        {
            Item i;
            i.label = "Umgebungsverdeckung";
            i.value = cfg_.gfx.ssao ? "An" : "Aus";
            i.adj = [this](int) {
                cfg_.gfx.ssao ^= 1;
                cfg_.quality = 4;
                dirtyCfg_ = true;
            };
            it.push_back(i);
        }
        {
            Item i;
            i.label = "Lichtschein";
            i.value = cfg_.gfx.bloom ? "An" : "Aus";
            i.adj = [this](int) {
                cfg_.gfx.bloom ^= 1;
                cfg_.quality = 4;
                dirtyCfg_ = true;
            };
            it.push_back(i);
        }
        it.push_back(slider("Bewegungsunschärfe", cfg_.gfx.motionBlur, 0, 1, .1f, "%.0f %%", 100));
        break;
    }
    case Scr::Assist: {
        title = "Fahrhilfen";
        static const char* p[] = {"Einsteiger", "Sport", "Profi"};
        static const char* ph[] = {"Stabilitätshilfe, Automatik, ABS, Traktionskontrolle, Wheelie-Bremse",
                                   "ABS und Traktionskontrolle, fast ungefilterte Physik",
                                   "Ohne Stabilit\xC3\xA4tshilfe, ABS und Traktionskontrolle. Schalten von Hand"};
        int pv = cfg_.assist;
        pick("Stufe", cfg_.assist, 3, p, pv < 3 ? ph[pv] : "Eigene Mischung", [this] { cfg_.applyAssist(cfg_.assist); });
        Assists& a = cfg_.as;
        auto T = [&](const char* l, bool& v, const char* h) {
            Item i = toggle(l, v, h);
            auto f = i.adj;
            i.adj = [this, f](int d) {
                f(d);
                cfg_.assist = 3;
            };
            i.ok = [i] {
                i.adj(1);
            };
            it.push_back(i);
        };
        it.push_back(slider("Stabilität", a.stability, 0, 1, .05f, "%.0f %%", 100,
                            "Unsichtbare Hand gegen Umfallen und Überschlag. 0 = reine Physik"));
        it.push_back(slider("Fahrerbalance", a.balance, 0, 1, .05f, "%.0f %%", 100, "Wie gut der Fahrer von selbst gegenlenkt"));
        it.push_back(slider("Trick-Hilfe", a.trick, 0, 1, .05f, "%.0f %%", 100,
                            "Hält Wheelie und Stoppie, dreht Saltos fertig und beendet Tricks vor der Landung"));
        T("Schaltautomatik", a.autoShift, "");
        T("Automatische Kupplung", a.autoClutch, "Aus: Der Motor kann abwürgen");
        T("ABS", a.abs, "");
        T("Traktionskontrolle", a.tc, "");
        T("Wheelie-Bremse", a.antiWheelie, "Nimmt Gas weg, wenn das Vorderrad steigt");
        T("Wheelie-Hilfe", a.wheelieAid, "Hält den Balancepunkt, solange du das Gewicht nach hinten nimmst");
        T("Gewicht automatisch", cfg_.autoBody, "");
        T("Automatisch aufstehen", cfg_.autoStand, "Im Gelände und in der Luft");
        break;
    }
    case Scr::Sound:
        title = "Ton";
        w = 700;
        it.push_back(slider("Gesamt", cfg_.master, 0, 1, .05f, "%.0f %%", 100));
        it.push_back(slider("Motor", cfg_.engine, 0, 1, .05f, "%.0f %%", 100));
        it.push_back(slider("Umgebung", cfg_.effects, 0, 1, .05f, "%.0f %%", 100));
        if (!audioOn_)
            footer("Kein Audiogerät gefunden");
        break;
    case Scr::View: {
        title = "Ansicht und Spiel";
        pick("Kamera", cfg_.cam, CAM_ORBIT, kCamName, "", [this] { cam_.mode = cfg_.cam; });
        it.push_back(slider("Sichtfeld", cfg_.fov, .7f, 1.4f, .05f, "%.0f %%", 100));
        it.push_back(slider("Kamerawackeln", cfg_.shake, 0, 1.5f, .1f, "%.0f %%", 100));
        it.push_back(toggle("HUD", cfg_.hud));
        it.push_back(toggle("Minikarte", cfg_.minimap));
        it.push_back(toggle("Automatische Updates", cfg_.autoUpdate, "Meldet beim Start, wenn es eine neue Version gibt"));
        it.push_back(toggle("Bildrate anzeigen", cfg_.fpsShow, "Der ausführliche Profiler liegt auf F3"));
        {
            Item i = toggle("Einheiten", cfg_.metric);
            i.value = cfg_.metric ? "km/h" : "mph";
            it.push_back(i);
        }
        it.push_back(slider("Stärke der Gegner", cfg_.difficulty, 0, 1, .05f, "%.0f %%", 100));
        {
            Item i = toggle("UDP-Telemetrie", cfg_.udp, "Sendet 60 Pakete je Sekunde an den eigenen PC (127.0.0.1)");
            auto f = i.adj;
            i.adj = [this, f](int d) {
                f(d);
                if (cfg_.udp)
                    platUdpOpen("127.0.0.1", cfg_.udpPort);
            };
            i.ok = [i] {
                i.adj(1);
            };
            it.push_back(i);
        }
        break;
    }
    case Scr::Weather: {
        title = "Wetter und Tageszeit";
        pick("Wetter", cfg_.weather, 4, kWeather, "Nässe senkt den Grip auf allen Belägen");
        {
            Item i = slider("Uhrzeit", cfg_.tod, 0, 24, .5f, "%.1f", 1);
            i.value = clock24(cfg_.tod);
            auto f = i.adj;
            i.adj = [this, f](int d) {
                f(d);
                if (cfg_.tod >= 24)
                    cfg_.tod = 0;
                tod_ = cfg_.tod;
            };
            it.push_back(i);
        }
        {
            Item i = slider("Zeitablauf", cfg_.dayspeed, 0, 120, 10, "%.0f×", 1, "0 hält die Uhr an");
            it.push_back(i);
        }
        break;
    }
    case Scr::Controls: {
        title = "Steuerung";
        if (bind_ >= 0) {
            for (int k = 1; k < K_COUNT; k++)
                if (in_.hit[k]) {
                    if (k != K_ESC) {
                        for (int j = 0; j < A_COUNT; j++)
                            if (j != bind_) {
                                if (cfg_.key[j] == k)
                                    cfg_.key[j] = cfg_.key[bind_];
                                if (cfg_.key2[j] == k)
                                    cfg_.key2[j] = 0;
                            }
                        cfg_.key[bind_] = k;
                        dirtyCfg_ = true;
                    }
                    bind_ = -1;
                    in_.hit[k] = false;
                    nOk_ = nBk_ = nUp_ = nDn_ = nLt_ = nRt_ = false;
                    break;
                }
            if (bind_ >= 0)
                nOk_ = nBk_ = nUp_ = nDn_ = nLt_ = nRt_ = false;
        }
        it.push_back(slider("Neigungsempfindlichkeit", cfg_.leanSens, .5f, 1.5f, .05f, "%.0f %%", 100));
        it.push_back(slider("Totzone Stick", cfg_.deadzone, 0, .4f, .01f, "%.0f %%", 100));
        it.push_back(slider("Vibration", cfg_.rumble, 0, 1, .1f, "%.0f %%", 100));
        for (int a = 0; a < A_COUNT; a++) {
            Item i;
            i.label = kActName[a];
            i.value = bind_ == a
                          ? "Taste drücken ..."
                          : std::string(keyName(cfg_.key[a])) + (cfg_.key2[a] ? std::string(" / ") + keyName(cfg_.key2[a]) : "");
            i.ok = [this, a] {
                bind_ = a;
            };
            it.push_back(i);
        }
        {
            Item i;
            i.label = "Tasten zurücksetzen";
            i.ok = [this] {
                cfg_.resetKeys();
                dirtyCfg_ = true;
            };
            it.push_back(i);
        }
        break;
    }
    default:
        break;
    }
    menu(title, "", it, x, 170, w, 50);
    if (scr_ != Scr::Sound || audioOn_)
        footer("");
    const GfxSettings& g = cfg_.gfx;
    if (g.vsync != before.vsync)
        platVsync(g.vsync);
    if (g.fullscreen != before.fullscreen)
        platFullscreen(g.fullscreen);
    if (g.shadows != before.shadows || g.grass != before.grass || g.trees != before.trees || g.ssao != before.ssao ||
        g.bloom != before.bloom || g.motionBlur != before.motionBlur || g.scale != before.scale ||
        g.dynamicRes != before.dynamicRes || g.targetFps != before.targetFps)
        R_.applySettings(g);
    if (!ses_.agents.empty() && !cl_.ai)
        ses_.player().bike.assists = cfg_.as;
}

void App::results() {
    medalAnim_ += 1 / 60.f;
    ui_.rect(0, 0, ui_.W, ui_.H, {.01f, .012f, .018f, .50f});
    const Result& r = ses_.result;
    const EventDef* e = ses_.event();
    if (!e) {
        toMenu();
        return;
    }
    header(e->name, "Ergebnis");
    float x = ui_.W * .5f - 60, y = 190, w = ui_.W - x - 90;
    ui_.rect(x, y, w, 640, pal::panel, 14);
    float pop = 1 + .25f * std::exp(-medalAnim_ * 5) * std::cos(medalAnim_ * 14);
    Vec2 m{x + 130, y + 130};
    Col mc = medalCol(r.medal);
    ui_.disc(m, 76 * pop, mc);
    ui_.ring(m, 58 * pop, 63 * pop, {0, 0, 0, .25f});
    ui_.text(m.x, m.y - 28, 80 * pop, r.medal ? fmt("%.0f", 4 - r.medal) : "–", {.05f, .06f, .07f, 1}, 1, .06f);
    ui_.text(x + 240, y + 80, 52, r.medal ? std::string(kMedal[r.medal]) + "medaille" : "Keine Medaille", mc, 0, .05f);
    if (newBest_)
        ui_.text(x + 240, y + 146, 28, "Neuer persönlicher Bestwert", pal::good);
    float yy = y + 250;
    auto row = [&](const std::string& a, const std::string& b) {
        ui_.text(x + 40, yy, 28, a, pal::dim);
        ui_.text(x + w - 40, yy, 28, b, pal::text, 2);
        ui_.line({x + 40, yy + 34}, {x + w - 40, yy + 34}, 1, pal::line);
        yy += 48;
    };
    if (e->kind == EventKind::Race) {
        std::vector<const Agent*> o;
        for (auto& k : ses_.agents)
            o.push_back(&k);
        std::sort(o.begin(), o.end(), [](const Agent* a, const Agent* b) { return a->place < b->place; });
        for (auto* k : o)
            row(fmt("%.0f.  ", k->place) + k->name, k->done ? fmtTime(k->finish) : "unterwegs");
    } else if (e->kind == EventKind::TimeTrial) {
        row("Beste Runde", fmtTime(r.best));
        row("Gesamtzeit", fmtTime(r.time));
        row("Gold", fmtTime(ses_.medalTime[2]));
        row("Silber", fmtTime(ses_.medalTime[1]));
        row("Bronze", fmtTime(ses_.medalTime[0]));
    } else if (e->kind == EventKind::Trial) {
        row("Strafpunkte", fmt("%.0f", r.penalties));
        row("Zeit", fmtTime(r.time));
        row("Gold / Silber / Bronze", "1 / 5 / 10");
    } else {
        row("Punkte", fmt("%.0f", r.score));
        row("Längster Wheelie", fmt("%.1f s", ses_.tricks.bestWheelie));
        row("Beste Combo", fmt("%.0f", ses_.tricks.bestCombo));
        row("Gold / Silber / Bronze", "12000 / 6000 / 2500");
    }
    std::vector<Item> it;
    auto add = [&](const char* l, std::function<void()> f) {
        Item i;
        i.label = l;
        i.ok = f;
        it.push_back(i);
    };
    add("Nochmal", [this] { startEvent(curEv_); });
    add("Replay ansehen", [this] { openReplay(ses_.replay, Scr::Results); });
    add("Replay speichern", [this] { saveReplay(); });
    add("Telemetrie auswerten", [this] { go(Scr::Tele); });
    add("Nächstes Event", [this] { startEvent((curEv_ + 1) % (int)w_.events.size()); });
    add("Freie Fahrt ab hier", [this] {
        Vec3 p = ses_.player().bike.s.pos;
        freeRide(p, ses_.player().bike.heading());
    });
    add("Hauptmenü", [this] { toMenu(); });
    menu("", "", it, 90, 204, 480, 56);
}

void App::mapScreen() {
    header("Karte", "Schnellreise zu einem Startpunkt");
    std::vector<Item> it;
    auto tp = [this](Vec3 p, float h) {
        freeRide(p, h);
    };
    {
        Item i;
        i.label = "Stuntpark (Startplatz)";
        i.ok = [this, tp] {
            tp(w_.spawn, w_.spawnHeading);
        };
        it.push_back(i);
    }
    for (auto& e : w_.events) {
        Item i;
        i.label = e.name;
        i.value = kKind[(int)e.kind];
        i.ok = [tp, &e] {
            tp(e.start, e.heading);
        };
        it.push_back(i);
    }
    menu("", "", it, 90, 180, 660, 50);
    if (scr_ != Scr::Map)
        return;
    float S = 860, x = ui_.W - S - 80, y = 110;
    ui_.rect(x - 4, y - 4, S + 8, S + 8, {0, 0, 0, .6f}, 6);
    ui_.map({x, y}, {x + S, y}, {x + S, y + S}, {x, y + S}, {0, 0}, {1, 0}, {1, 1}, {0, 1}, {.92f, .92f, .92f, 1});
    auto to = [&](Vec3 p) {
        return Vec2{x + (p.x + WHALF) / WSIZE * S, y + (p.z + WHALF) / WSIZE * S};
    };
    int s = sel_[(int)Scr::Map];
    for (size_t i = 0; i < w_.events.size(); i++) {
        auto& e = w_.events[i];
        Vec2 q = to(e.start);
        bool on = (int)i + 1 == s;
        ui_.disc(q, on ? 15 : 10, {0, 0, 0, .75f});
        ui_.disc(q, on ? 12 : 7.5f,
                 e.kind == EventKind::Race        ? pal::acc
                 : e.kind == EventKind::TimeTrial ? pal::blue
                 : e.kind == EventKind::Trial     ? pal::good
                                                  : Col{.8f, .35f, 1, 1});
        if (on) {
            float tw = Ui::width(e.name, 24);
            float tx = clampf(q.x, x + tw / 2 + 14, x + S - tw / 2 - 14);
            ui_.rect(tx - tw / 2 - 10, q.y - 50, tw + 20, 30, {0, 0, 0, .8f}, 6);
            ui_.text(tx, q.y - 43, 24, e.name, pal::text, 1);
        }
    }
    if (!vis_.empty()) {
        Vec2 q = to(vis_[0].s.pos);
        ui_.ring(q, 9, 13, pal::text);
        ui_.disc(q, 6, pal::acc);
    }
    footer("Orange Rennen   Blau Zeitfahren   Grün Trial   Violett Stunt");
}

void App::replays() {
    std::string d = userDir() + "/replays";
    if (repFiles_.empty()) {
        repFiles_ = listDir(d, false, ".tqr");
        std::sort(repFiles_.rbegin(), repFiles_.rend());
        if (repFiles_.empty())
            repFiles_.push_back("");
    }
    std::vector<Item> it;
    {
        Item i;
        i.label = "Letzte Fahrt";
        i.hint = "Bis zu zwölf Minuten werden immer mitgeschnitten";
        i.on = ses_.replay.frames() > 120;
        i.ok = [this] {
            openReplay(ses_.replay, Scr::Replays);
        };
        it.push_back(i);
    }
    for (auto& f : repFiles_)
        if (!f.empty()) {
            Item i;
            i.label = f.substr(0, f.size() - 4);
            std::string p = d + "/" + f;
            i.ok = [this, p] {
                Replay r;
                if (r.load(p))
                    openReplay(r, Scr::Replays);
                else
                    say("Datei ist beschädigt", pal::bad, 28);
            };
            it.push_back(i);
        }
    menu("Replays", "Mit F5 speicherst du die laufende Fahrt", it, 90, 190, 820, 50);
    footer("Ordner: " + d);
}

void App::replayBar(float dt) {
    if (nBk_) {
        nBk_ = false;
        back();
        return;
    }
    auto K = [&](int k) {
        return in_.hit[k];
    };
    if (K(K_SPACE) || (in_.padHit & PB_A)) {
        if (rt_ >= rp_.duration())
            rt_ = 0;
        rplay_ = !rplay_;
    }
    if (K(K_C) || (in_.padHit & PB_Y)) {
        cam_.mode = (cam_.mode + 1) % CAM_COUNT;
        cam_.cut();
    }
    if (rp_.riders.size() > 1 && (K(K_TAB) || (in_.padHit & PB_X))) {
        rf_ = (rf_ + 1) % (int)rp_.riders.size();
        cam_.cut();
    }
    if (nUp_ && in_.wheel == 0)
        rs_ = std::min(4.f, rs_ * 2);
    if (nDn_ && in_.wheel == 0)
        rs_ = std::max(.125f, rs_ * .5f);
    float scrub =
        (in_.key[K_RIGHT] || (in_.pad.buttons & PB_RIGHT) ? 1.f : 0) - (in_.key[K_LEFT] || (in_.pad.buttons & PB_LEFT) ? 1.f : 0);
    if (scrub != 0) {
        rt_ = clampf(rt_ + scrub * dt * 12, 0, rp_.duration());
        fx_.clear();
        for (auto& v : vis_)
            v.anim.reset();
    }
    static float idle = 0;
    idle = mouseMoved_ || scrub != 0 || nUp_ || nDn_ || !rplay_ ? 0 : idle + dt;
    if (cl_.nohud || idle > 4)
        return;
    float a = 1 - smooth(3.3f, 4, idle), x = 90, w = ui_.W - 180, y = ui_.H - 110;
    ui_.gradV(0, y - 70, ui_.W, 180, {.01f, .012f, .018f, 0}, {.01f, .012f, .018f, .85f * a});
    float d = std::max(.01f, rp_.duration());
    if (in_.mb[0] && hot(x, y - 14, w, 34)) {
        rt_ = sat((in_.mx / ui_.S - x) / w) * d;
        fx_.clear();
        for (auto& v : vis_)
            v.anim.reset();
    }
    ui_.rect(x, y, w, 6, pal::text.fade(.2f * a), 3);
    ui_.rect(x, y, std::max(6.f, w * rt_ / d), 6, pal::acc.fade(a), 3);
    ui_.disc({x + w * rt_ / d, y + 3}, 10, pal::text.fade(a));
    char b[160];
    snprintf(b, sizeof b, "%s / %s   %s   %.3g×", fmtTime(rt_ + .0001).c_str(), fmtTime(d).c_str(),
             rplay_ ? "läuft" : "angehalten", rs_);
    ui_.text(x, y + 28, 25, b, pal::text.fade(a));
    ui_.text(x + w * .5f, y + 28, 25,
             (rf_ < (int)rp_.riders.size() ? rp_.riders[rf_].name : "") + std::string("  ·  ") + kCamName[cam_.mode],
             pal::acc.fade(a), 1);
    ui_.text(x + w, y + 28, 22, "Leertaste Pause   C Kamera   Tab Fahrer   Pfeile Spulen/Tempo   F5 Speichern", pal::dim.fade(a),
             2);
}

void App::teleScreen() {
    header("Telemetrie", "Links/Rechts verschieben, Hoch/Runter zoomen, Enter exportiert CSV");
    const auto& s = ses_.telemetry.s;
    if (s.size() < 50) {
        ui_.text(ui_.W * .5f, 500, 32, "Noch keine Daten aufgezeichnet", pal::dim, 1);
        return;
    }
    float total = s.back().t - s.front().t;
    if (nUp_)
        zoomTele_ = std::max(4.f, zoomTele_ / 1.4f);
    if (nDn_)
        zoomTele_ = std::min(360.f, zoomTele_ * 1.4f);
    float span = std::min(zoomTele_, total);
    if (nLt_)
        teleOff_ += span * .2f;
    if (nRt_)
        teleOff_ -= span * .2f;
    teleOff_ = clampf(teleOff_, 0, std::max(0.f, total - span));
    size_t b = s.size() - (size_t)(teleOff_ * 100), n = (size_t)(span * 100), a = b > n ? b - n : 0;
    b = std::min(b, s.size());

    struct G {
        const char* n;
        float lo, hi;
        std::function<float(const TelSample&)> f;
        Col c;
        const char* n2;
        std::function<float(const TelSample&)> f2;
        Col c2;
        const char* u;
    };

    const BikeSpec& k = ses_.player().bike.spec;
    const G g[] = {
        {"Tempo",
         0,
         std::max(30.f, k.topGearSpeed()) * 3.6f,
         [](const TelSample& t) { return t.speed * 3.6f; },
         pal::text,
         nullptr,
         nullptr,
         {},
         "km/h"},
        {"Gas", 0, 1.05f, [](const TelSample& t) { return t.throttle; }, pal::good, "Bremse vorn",
         [](const TelSample& t) { return t.brakeF; }, pal::bad, ""},
        {"Drehzahl", 0, k.redline * 1.05f, [](const TelSample& t) { return t.rpm; }, pal::acc, nullptr, nullptr, {}, "U/min"},
        {"Schräglage", -65, 65, [](const TelSample& t) { return t.lean; }, pal::blue, "Nicken",
         [](const TelSample& t) { return t.pitch; }, pal::gold, "°"},
        {"Federweg vorn", 0, .33f, [](const TelSample& t) { return t.suspF; }, pal::good, "hinten",
         [](const TelSample& t) { return t.suspR; }, pal::dim, "m"},
        {"Reifennutzung vorn", 0, 1.6f, [](const TelSample& t) { return t.slipF; }, pal::blue, "hinten",
         [](const TelSample& t) { return t.slipR; }, pal::acc, ""},
        {"Längs-g", -1.6f, 1.6f, [](const TelSample& t) { return t.gLong; }, pal::good, "Quer-g",
         [](const TelSample& t) { return t.gLat; }, pal::blue, "g"}};
    float x = 90, w = ui_.W - 180, y = 170, h = 100;
    float mx = in_.mx / ui_.S;
    const TelSample* cur = mx > x && mx < x + w && b > a + 2 ? &s[a + (size_t)((b - a - 1) * (mx - x) / w)] : &s[b - 1];
    for (auto& q : g) {
        ui_.rect(x, y, w, h, pal::panel, 6);
        if (q.lo < 0)
            ui_.line({x, y + h * .5f}, {x + w, y + h * .5f}, 1, pal::line);
        graph(ui_, x, y, w, h, q.n, s, a, b, q.lo, q.hi, q.f, q.c);
        if (q.f2) {
            graph(ui_, x, y, w, h, "", s, a, b, q.lo, q.hi, q.f2, q.c2, false);
            ui_.text(x + 14 + Ui::width(q.n, 18), y + 6, 18, q.n2, q.c2);
        }
        float v = q.f(*cur);
        ui_.text(x + w - 8, y + 6, 20, fmt(q.hi > 20 ? "%.0f " : "%.2f ", v) + q.u, q.c, 2);
        y += h + 12;
    }
    if (mx > x && mx < x + w)
        ui_.line({mx, 170}, {mx, y - 12}, 1, {1, 1, 1, .4f});
    if (nOk_) {
        nOk_ = false;
        std::string p = userDir() + "/telemetry";
        makeDirs(p);
        p += "/" + std::to_string((long long)time(nullptr)) + ".csv";
        lastSaved_ = ses_.telemetry.csv(p) ? "Gespeichert: " + p : "Speichern fehlgeschlagen";
    }
    footer(lastSaved_);
}

void App::help() {
    header("Hilfe", "Steuerung und Fahrtechnik");
    float x = 90, y = 180;
    ui_.rect(x - 14, y - 14, 860, 770, pal::panel, 14);
    static const char* pad[A_COUNT] = {"RT",
                                       "LT",
                                       "A",
                                       "Linker Stick",
                                       "Linker Stick",
                                       "Stick hoch",
                                       "Stick runter",
                                       "RB",
                                       "LB",
                                       "B",
                                       "X",
                                       "Stick drücken",
                                       "Y",
                                       "Back",
                                       "R-Stick drücken",
                                       "Kreuz hoch",
                                       "Kreuz links",
                                       "R-Stick hoch",
                                       "R-Stick runter",
                                       "R-Stick links",
                                       "R-Stick rechts",
                                       "LB in der Luft",
                                       "RB in der Luft"};
    ui_.text(x + 10, y, 22, "Aktion", pal::acc);
    ui_.text(x + 380, y, 22, "Tastatur", pal::acc);
    ui_.text(x + 640, y, 22, "Gamepad", pal::acc);
    for (int a = 0; a < A_COUNT; a++) {
        float yy = y + 34 + a * 28;
        ui_.text(x + 10, yy, 22, kActName[a]);
        ui_.text(x + 380, yy, 22,
                 std::string(keyName(cfg_.key[a])) + (cfg_.key2[a] ? std::string(" / ") + keyName(cfg_.key2[a]) : ""), pal::dim);
        ui_.text(x + 640, yy, 22, pad[a], pal::dim);
    }
    ui_.text(x + 10, y + 700, 22, "F3 Profiler   F5 Replay speichern   F11 Vollbild   F12 Screenshot", pal::dim);
    float X = x + 890, W = ui_.W - X - 76;
    ui_.rect(X, y - 14, W, 770, pal::panel, 14);
    static const char* tip[][2] = {{"Kurven", "Vor der Kurve bremsen, dann neigen, ab dem Scheitel sanft ans Gas."},
                                   {"Wheelie", "Trick runter halten. Dazu eine Richtung drücken: freihändig, stehend, High Chair."},
                                   {"Stoppie", "Beim Fahren Trick hoch halten."},
                                   {"Springen", "Am Absprung am Gas bleiben. In der Luft hebt Gas die Nase."},
                                   {"Lufttricks", "Acht Richtungen auf den Tricktasten, mit Ducken vier weitere. Vor der Landung loslassen."},
                                   {"Gelände", "Stehen, Gas halten, das Heck arbeiten lassen."},
                                   {"Drift", "Auf losem Boden neigen und mit Gas das Heck herausdrücken."},
                                   {"Combo", "Vor Ablauf des Balkens den nächsten Trick zeigen. Neue Tricks erhöhen den Faktor."},
                                   {"Regen", "Früher bremsen und das Motorkennfeld in der Garage senken."}};
    float yy = y + 12;
    for (auto& t : tip) {
        ui_.text(X + 28, yy, 26, t[0], pal::acc);
        std::string line, word, src = std::string(t[1]) + " ";
        yy += 32;
        for (char c : src) {
            if (c == ' ') {
                if (Ui::width(line + word, 22) > W - 56) {
                    ui_.text(X + 28, yy, 22, line, pal::text);
                    yy += 28;
                    line.clear();
                }
                line += word + " ";
                word.clear();
            } else
                word += c;
        }
        ui_.text(X + 28, yy, 22, line, pal::text);
        yy += 40;
    }
    footer("");
}
} // namespace tl
