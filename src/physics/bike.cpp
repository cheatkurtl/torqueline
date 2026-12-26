#include "bike.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include <cstring>

namespace tl {
const char* surfaceName(int s) {
    static const char* n[] = {"Asphalt", "Schotter", "Erde", "Gras", "Fels", "Sand", "Matsch"};
    return s >= 0 && s < SURF_COUNT ? n[s] : "?";
}

static const char* kCat[] = {"Motocross", "Enduro", "Supermoto", "Superbike", "Naked", "Adventure", "Trial", "Stunt"};

const char* categoryName(Category c) { return kCat[(int)c]; }

// ---- Tyre data -------------------------------------------------------------------------------------------------
struct SurfTyre {
    float mu[(int)Tyre::Count];
    float kappaPk, alphaPk, C, crr, wet;
};

// mu columns: Slick Sport Street Dual Knobby Trial.  C close to 1 = progressive, forgiving slide (loose ground); higher = snappy.
static const SurfTyre kSurf[SURF_COUNT] = {
    /*asphalt*/ {{1.55f, 1.38f, 1.20f, 1.05f, .92f, .98f}, .10f, .125f, 1.42f, .013f, .62f},
    /*gravel */ {{.46f, .50f, .56f, .68f, .80f, .80f}, .26f, .26f, 1.20f, .034f, .92f},
    /*dirt   */ {{.42f, .50f, .58f, .78f, 1.02f, 1.00f}, .24f, .25f, 1.18f, .038f, .74f},
    /*grass  */ {{.34f, .40f, .47f, .64f, .84f, .86f}, .24f, .25f, 1.22f, .050f, .66f},
    /*rock   */ {{.80f, .84f, .84f, .86f, .88f, 1.18f}, .15f, .17f, 1.30f, .018f, .66f},
    /*sand   */ {{.30f, .34f, .40f, .55f, .82f, .70f}, .34f, .32f, 1.12f, .085f, 1.05f},
    /*mud    */ {{.20f, .24f, .30f, .44f, .66f, .62f}, .32f, .30f, 1.14f, .080f, .85f}};

static inline float mfB(float C) { return std::tan(PI * .5f / C); }

// ---- Spec ------------------------------------------------------------------------------------------------------
float BikeSpec::torqueAt(float rpm) const {
    if (curveRpm.empty())
        return 0;
    if (rpm <= curveRpm.front())
        return curveNm.front() * clampf(rpm / curveRpm.front(), .3f, 1.f);
    for (size_t i = 1; i < curveRpm.size(); i++)
        if (rpm < curveRpm[i])
            return lerpf(curveNm[i - 1], curveNm[i], (rpm - curveRpm[i - 1]) / (curveRpm[i] - curveRpm[i - 1]));
    return curveNm.back() * clampf(1 - (rpm - curveRpm.back()) / 1500.f, 0.f, 1.f);
}

float BikeSpec::peakPower() const {
    float p = 0;
    for (float r = 1000; r <= redline; r += 100)
        p = std::max(p, torqueAt(r) * r * PI / 30 / 1000);
    return p;
}

float BikeSpec::topGearSpeed() const { return redline * PI / 30 / (primary * gears.back() * finalDrive) * wheel[1].radius; }

static bool parseColor(const std::string& s, Vec3& c) {
    unsigned r, g, b;
    if (sscanf(s.c_str(), "%2x%2x%2x", &r, &g, &b) != 3)
        return false;
    auto l = [](unsigned v) {
        return std::pow(v / 255.f, 2.2f);
    };
    c = {l(r), l(g), l(b)};
    return true;
}

void BikeSpec::fromIni(const Ini& i) {
    brand = i.str("bike.brand", brand);
    model = i.str("bike.model", model);
    year = i.integer("bike.year", year);
    number = i.str("bike.number", number);
    std::string c = i.str("bike.category");
    for (int k = 0; k < (int)Category::Count; k++)
        if (c == kCat[k])
            category = (Category)k;
    static const char* tn[] = {"slick", "sport", "street", "dual", "knobby", "trial"};
    std::string t = i.str("tyre.type");
    for (int k = 0; k < (int)Tyre::Count; k++)
        if (t == tn[k])
            tyre = (Tyre)k;
    auto N = [&](const char* k, float& v) {
        v = i.num(k, v);
    };
    N("chassis.mass", mass);
    N("chassis.rider_mass", riderMass);
    N("chassis.wheelbase", wheelbase);
    N("chassis.cg_height", cgHeight);
    N("chassis.front_weight", frontWeight);
    N("chassis.seat_height", seatHeight);
    N("chassis.rake", rake);
    N("chassis.trail", trail);
    N("chassis.steer_lock", steerLock);
    N("chassis.anti_squat", antiSquat);
    N("chassis.cda", cdA);
    auto in = i.nums("chassis.inertia");
    if (in.size() == 3)
        inertia = {in[0], in[1], in[2]};
    const char* s[2] = {"front", "rear"};
    for (int w = 0; w < 2; w++) {
        std::string p = std::string(s[w]) + ".";
        auto wh = i.nums(p + "wheel");
        if (wh.size() == 5)
            wheel[w] = {wh[0], wh[1], wh[2], wh[3], wh[4]}; // radius crown width inertia unsprung
        auto su = i.nums(p + "suspension");
        if (su.size() == 5)
            susp[w] = {su[0], su[1], su[2], su[3], su[4]}; // travel k preload comp reb
        brake[w] = i.num(p + "brake", brake[w]);
    }
    curveRpm = i.nums("engine.rpm", curveRpm);
    curveNm = i.nums("engine.nm", curveNm);
    curveNm.resize(curveRpm.size(), curveNm.empty() ? 0 : curveNm.back());
    N("engine.idle", idle);
    N("engine.redline", redline);
    N("engine.inertia", crankInertia);
    N("engine.engine_brake", engineBrake);
    crankReverse = i.flag("engine.crank_reverse", crankReverse);
    gears = i.nums("drivetrain.gears", gears);
    N("drivetrain.primary", primary);
    N("drivetrain.final", finalDrive);
    cylinders = i.integer("audio.cylinders", cylinders);
    strokes = i.integer("audio.strokes", strokes);
    N("audio.displacement", displacement);
    firing = i.nums("audio.firing", firing);
    N("audio.exhaust_len", exhaustLen);
    N("audio.volume", exhaustVol);
    N("audio.brightness", exhaustBright);
    N("model.turn", modelTurn);
    modelZUp = i.str("model.up", modelZUp ? "z" : "y") == "z";
    parseColor(i.str("livery.primary"), color);
    parseColor(i.str("livery.secondary"), color2);
    parseColor(i.str("livery.accent"), color3);
}

std::vector<BikeSpec> loadBikes(const std::string& data, const std::vector<std::string>& modDirs) {
    std::vector<BikeSpec> v;
    auto valid = [](const BikeSpec& b) {
        for (float g : b.gears)
            if (!(g > .1f && g < 20))
                return false;
        for (size_t i = 0; i < b.curveRpm.size(); i++)
            if (!(b.curveNm[i] >= 0 && b.curveNm[i] < 2000) || (i && !(b.curveRpm[i] > b.curveRpm[i - 1])))
                return false;
        if (!(b.primary > .1f && b.finalDrive > .1f && b.redline > b.idle && b.idle > 300 && b.redline < 30000))
            return false;
        if (!(b.inertia.x > 0 && b.inertia.y > 0 && b.inertia.z > 0 && b.frontWeight > .2f && b.frontWeight < .8f))
            return false;
        return b.curveRpm.size() > 1 && !b.gears.empty() && b.mass > 20 && b.wheelbase > .5f && b.wheel[0].radius > .1f &&
               b.wheel[1].radius > .1f && b.wheel[0].inertia > 0 && b.wheel[1].inertia > 0 && b.susp[0].k > 0 &&
               b.susp[1].k > 0 && b.cgHeight > .2f && b.crankInertia > 0;
    };
    auto add = [&](const std::string& dir) {
        for (auto& f : listDir(dir, false, ".ini")) {
            Ini i;
            i.load(dir + "/" + f);
            std::string id = f.substr(0, f.size() - 4);
            BikeSpec b;
            memset(b.wheel, 0, sizeof b.wheel);
            memset(b.susp, 0, sizeof b.susp);
            BikeSpec* t = nullptr;
            for (auto& e : v)
                if (e.id == id)
                    t = &e;
            if (t)
                b = *t;
            else if (i.has("bike.base")) // a mod only names the machine whose engine and chassis it borrows
                for (auto& e : v)
                    if (e.id == i.str("bike.base"))
                        b = e;
            b.id = id;
            b.fromIni(i);
            if (i.has("model.file")) {
                b.modelFile = dir + "/../" + i.str("model.file");
                b.family = "mod:" + id;
            }
            if (!valid(b)) {
                logf("bike %s/%s rejected: incomplete spec", dir.c_str(), f.c_str());
                continue;
            }
            if (t)
                *t = b;
            else
                v.push_back(b);
        }
    };
    add(data + "/bikes");
    for (auto& mods : modDirs)
        for (auto& m : listDir(mods, true)) {
            Ini p;
            if (p.load(mods + "/" + m + "/pack.ini") && !p.flag("pack.enabled", true))
                continue;
            add(mods + "/" + m + "/bikes");
            logf("mod pack loaded: %s", m.c_str());
        }
    std::stable_sort(v.begin(), v.end(), [](const BikeSpec& a, const BikeSpec& b) { return (int)a.category < (int)b.category; });
    return v;
}

// A catalogue line holds what a data sheet says. Everything else comes from the hand-tuned enduro with the same stroke count, scaled.
static bool fromCatalog(const std::string& line, const std::vector<BikeSpec>& base, BikeSpec& b) {
    std::vector<std::string> f(1);
    for (char c : line)
        if (c == ',')
            f.emplace_back();
        else if (c != '\r')
            f.back() += c;
    if (f.size() < 13)
        return false;
    auto num = [&](int i) {
        return (float)atof(f[(size_t)i].c_str());
    };
    const int year = (int)num(3), strokes = (int)num(5), ng = (int)num(10);
    const float cc = num(4), ps = num(6), kg = num(7), seat = num(8) / 1000, wb = num(9) / 1000;
    if (!(year > 1900 && year < 2100 && cc > 40 && cc < 3000 && ps > 1 && ps < 400 && kg > 40 && kg < 500 && seat > .5f &&
          seat < 1.2f && wb > .9f && wb < 2 && ng >= 1 && ng <= 7))
        return false;
    const int cyl = f.size() > 13 ? (int)num(13) : 0;
    const BikeSpec* t = nullptr;
    float best = 1e9f;
    auto search = [&](bool anyStroke) { // same class first; the engine layout decides over sheer size
        for (auto& k : base) {
            const float d = std::fabs(std::log(k.displacement / cc)) + (cyl && k.cylinders != cyl ? .8f : 0);
            if (f[11] == categoryName(k.category) && (anyStroke || k.strokes == strokes) && d < best) {
                best = d;
                t = &k;
            }
        }
    };
    search(false);
    if (!t)
        search(true);
    if (!t)
        return false;
    b = *t;
    b.brand = f[0];
    b.model = f[1];
    b.family = f[2];
    b.year = year;
    b.estimated = f[12];
    b.id.clear();
    for (char c : f[0] + "_" + f[1] + "_" + f[3])
        b.id += isalnum((unsigned char)c) ? (char)tolower((unsigned char)c) : '_';
    b.displacement = cc;
    b.strokes = strokes;
    if (cyl >= 1 && cyl <= 4)
        b.cylinders = cyl;
    // engine: small ones rev higher, then the torque curve is scaled to the stated power
    const float rev = std::pow(t->displacement / cc, strokes == 2 ? .28f : .36f) * (strokes == 4 && year < 2008 ? .93f : 1.f);
    for (auto& r : b.curveRpm)
        r *= rev;
    b.redline *= rev;
    b.idle *= std::sqrt(rev);
    b.crankInertia *= std::pow(cc / t->displacement, .8f);
    const float k = ps / 1.35962f / b.peakPower();
    for (auto& n : b.curveNm)
        n *= k;
    // gearbox: same spread over the stated number of gears, final drive for a sensible top speed
    std::vector<float> g;
    const float a = t->gears.front(), z = t->gears.back();
    for (int i = 0; i < ng; i++) {
        const float u = ng > 1 ? i / (ng - 1.f) : 0;
        g.push_back(1 / lerpf(1 / a, 1 / z, std::pow(u, .92f)));
    }
    if (ng != (int)t->gears.size()) // same count: keep the hand-tuned ratios
        b.gears = g;
    const float top = t->category == Category::Enduro ? (92 + 8.2f * std::sqrt(ps)) / 3.6f
                                                      : t->topGearSpeed() * std::pow(ps / 1.35962f / t->peakPower(), .33f);
    b.finalDrive *= b.topGearSpeed() / std::min(top, 97.f);
    // chassis
    const float m = (kg + 7 + b.riderMass) / (t->mass + b.riderMass); // data sheets state the dry weight; fuel and fluids add about 7 kg
    b.mass = kg + 7;
    b.inertia = t->inertia * m;
    b.seatHeight = seat;
    b.wheelbase = wb;
    b.cgHeight = t->cgHeight + (seat - t->seatHeight) * .5f;
    for (auto& q : b.susp) {
        q.k *= m;
        q.preload *= m;
        q.comp *= m;
        q.reb *= m;
    }
    b.exhaustLen = t->exhaustLen * std::pow(cc / t->displacement, .15f);
    b.number = std::to_string(year % 100);
    return true;
}

std::vector<BikeSpec> loadCatalog(const std::string& data, const std::vector<BikeSpec>& base) {
    std::vector<BikeSpec> v;
    for (auto& f : listDir(data + "/catalog", false, ".csv")) {
        std::string s, line;
        readFile(data + "/catalog/" + f, s);
        s += '\n';
        for (char c : s) {
            if (c != '\n') {
                line += c;
                continue;
            }
            BikeSpec b;
            if (!line.empty() && line[0] != '#') {
                if (fromCatalog(line, base, b))
                    v.push_back(b);
                else
                    logf("catalogue %s: line rejected: %s", f.c_str(), line.c_str());
            }
            line.clear();
        }
    }
    return v;
}

void Setup::clampAll() {
    for (int w = 0; w < 2; w++) {
        spring[w] = clampf(spring[w], .7f, 1.4f);
        comp[w] = clampf(comp[w], .5f, 2);
        reb[w] = clampf(reb[w], .5f, 2);
    }
    final = clampf(final, .8f, 1.25f);
    brakeBias = clampf(brakeBias, -.3f, .3f);
    engineMap = clampf(engineMap, .5f, 1);
    steerDamper = clampf(steerDamper, .3f, 3);
    if (tyre < -1 || tyre >= (int)Tyre::Count)
        tyre = -1;
}

void Setup::save(Ini& i, const std::string& s) const {
    i.set(s + ".spring_f", spring[0]);
    i.set(s + ".spring_r", spring[1]);
    i.set(s + ".comp_f", comp[0]);
    i.set(s + ".comp_r", comp[1]);
    i.set(s + ".reb_f", reb[0]);
    i.set(s + ".reb_r", reb[1]);
    i.set(s + ".final", final);
    i.set(s + ".bias", brakeBias);
    i.set(s + ".map", engineMap);
    i.set(s + ".damper", steerDamper);
    i.set(s + ".tyre", tyre);
}

void Setup::load(const Ini& i, const std::string& s) {
    spring[0] = i.num(s + ".spring_f", 1);
    spring[1] = i.num(s + ".spring_r", 1);
    comp[0] = i.num(s + ".comp_f", 1);
    comp[1] = i.num(s + ".comp_r", 1);
    reb[0] = i.num(s + ".reb_f", 1);
    reb[1] = i.num(s + ".reb_r", 1);
    final = i.num(s + ".final", 1);
    brakeBias = i.num(s + ".bias", 0);
    engineMap = i.num(s + ".map", 1);
    steerDamper = i.num(s + ".damper", 1);
    tyre = i.integer(s + ".tyre", -1);
    clampAll();
}

// ---- Bike ------------------------------------------------------------------------------------------------------
void Bike::init(const BikeSpec& sp, const Setup& su) {
    spec = sp;
    setup = su;
    setup.clampAll();
    tyre_ = setup.tyre < 0 ? sp.tyre : (Tyre)setup.tyre;
    mass_ = sp.mass + sp.riderMass;
    I_ = sp.inertia;
    invI_ = {1 / I_.x, 1 / I_.y, 1 / I_.z};
    float eps = sp.rake * DEG, b = sp.wheelbase * sp.frontWeight, a = sp.wheelbase - b, h = sp.cgHeight;
    wc_[0] = {0, sp.wheel[0].radius - h, a};
    wc_[1] = {0, sp.wheel[1].radius - h, -b};
    axis_[0] = {0, std::cos(eps), -std::sin(eps)};
    axis_[1] = normalize(Vec3{0, 1, .12f});
    headAxis_ = {0, std::cos(eps), -std::sin(eps)};
    // Fork offset follows from rake, radius and trail: trail = (R sin(eps) - offset) / cos(eps)
    forkOff_ = sp.wheel[0].radius * std::sin(eps) - sp.trail * std::cos(eps);
    Vec3 perp{0, std::sin(eps), std::cos(eps)};
    head_ = wc_[0] - perp * forkOff_ + headAxis_ * .62f;
    balance_ = std::atan2(b, h);
    for (int w = 0; w < 2; w++) {
        k_[w] = sp.susp[w].k * setup.spring[w];
        preload_[w] = sp.susp[w].preload;
        comp_[w] = sp.susp[w].comp * setup.comp[w];
        reb_[w] = sp.susp[w].reb * setup.reb[w];
        float load = mass_ * GRAV * (w == 0 ? sp.frontWeight : 1 - sp.frontWeight) * axis_[w].y;
        sag_[w] = clampf((load - preload_[w]) / k_[w], .005f, sp.susp[w].travel * .6f);
        preload_[w] = load - k_[w] * sag_[w];
    }
}

void Bike::reset(Vec3 p, float hd, float v) {
    s = BikeState{};
    flip_ = flipAng_ = 0;
    flipUsed_ = false;
    landed_ = 0;
    settle_ = false;
    betaF_ = 0;
    slopeF_ = 0;
    leanI_ = 0;
    loadF_ = mass_ * GRAV * .4f;
    s.pos = p + Vec3{0, spec.cgHeight, 0};
    s.q = axisAngle({0, 1, 0}, hd);
    s.vel = rotate(s.q, {0, 0, v});
    s.gear = 1;
    for (int w = 0; w < 2; w++) {
        s.wheel[w].x = sag_[w];
        s.wheel[w].spin = v / spec.wheel[w].radius;
        s.wheel[w].grounded = true;
        s.wheel[w].load = mass_ * GRAV * .5f;
    }
    if (v > 3)
        for (int g = 1; g <= (int)spec.gears.size(); g++) {
            s.gear = g;
            if (s.wheel[1].spin * gearRatio(g) * 30 / PI < spec.redline * .75f)
                break;
        }
    s.rpm = std::max(spec.idle, s.wheel[1].spin * gearRatio(s.gear) * 30 / PI);
    thr_ = bf_ = br_ = lean_ = body_ = 0;
    clutchPos_ = v > 3 ? 1.f : 0.f;
    gBody_ = {0, GRAV, 0};
    shiftHeld_ = false;
    pendingGear_ = 0;
    tcCut_ = 1;
    absRel_[0] = absRel_[1] = 1;
    autoShiftHold_ = 0;
    gripTime_ = limT_ = 0;
}

float Bike::gearRatio(int g) const {
    return g < 1 || g > (int)spec.gears.size() ? 0 : spec.primary * spec.gears[g - 1] * spec.finalDrive * setup.final;
}

float Bike::lean() const { return std::atan2(rotate(s.q, {1, 0, 0}).y, rotate(s.q, {0, 1, 0}).y); }

float Bike::pitch() const { return std::asin(clampf(rotate(s.q, {0, 0, 1}).y, -1, 1)); }

float Bike::heading() const {
    Vec3 f = rotate(s.q, {0, 0, 1});
    return std::atan2(f.x, f.z);
}

float Bike::stickForCurvature(float k) const {
    float v = std::fabs(forwardSpeed()), w = smooth(2.2f, 5.5f, v);
    float hi = std::atan(v * v * k / GRAV) / (std::max(leanMax_, .3f) * lerpf(.35f, 1.f, smooth(3, 12, v))),
          lo = std::atan(k * spec.wheelbase) / (spec.steerLock * DEG * lerpf(1, .45f, sat(v / 5)));
    return clampf(lerpf(lo, hi, w), -1, 1);
}

Vec3 Bike::localWheelCenter(int w, float x) const { return wc_[w] + axis_[w] * (x - sag_[w]); }

float Bike::timeToLand(const IGround& g) const {
    if (!airborne())
        return 0;
    float t = 0;
    for (int i = 0; i < 3; i++) {
        float x = s.pos.x + s.vel.x * t, z = s.pos.z + s.vel.z * t;
        float h = s.pos.y - spec.cgHeight - g.ground(x, z, s.pos.y).h;
        t = (s.vel.y + std::sqrt(std::max(0.f, s.vel.y * s.vel.y + 2 * GRAV * std::max(0.f, h)))) / GRAV;
    }
    return clampf(t, 0, 12);
}

bool Bike::startFlip(float dir, float theta, float tl) {
    if (assists.trick > .3f && (tl < .2f || 2 * PI / std::max(.05f, tl - .12f) > 9.2f))
        return false; // not enough air for a full turn: the rider does not even try
    flip_ = sgn(dir);
    flipUsed_ = true;
    flipAng_ = 0;
    flipTo_ = 2 * PI - theta * flip_;
    return true;
}

void Bike::step(const Controls& in, const IGround& world, float dt) {
    const bool crashed = s.crash != Crash::None;
    if (in.flip == 0)
        flipUsed_ = false;
    landed_ = flip_ != 0 ? 1.5f : std::max(0.f, landed_ - dt);
    if (crashed)
        s.crashTime += dt;
    const Mat3 R = toMat3(s.q);
    const Vec3 wB = mulT(R, s.omega), vB = mulT(R, s.vel);
    const float v = length(s.vel), phi = std::atan2(R.x.y, R.y.y), theta = std::asin(clampf(R.z.y, -1, 1));
    // --- rider hands & feet: finite reaction speed
    thr_ = damp(thr_, crashed ? 0 : sat(in.throttle), 22, dt);
    bf_ = damp(bf_, crashed ? 0 : sat(in.brakeF), 20, dt);
    br_ = damp(br_, crashed ? 0 : sat(in.brakeR), 24, dt);
    lean_ = damp(lean_, crashed ? 0 : clampf(in.lean, -1, 1), 11, dt);
    body_ = damp(body_, crashed ? 0 : clampf(in.body, -1, 1), 9, dt);
    float thr = thr_ * setup.engineMap, brkF = bf_, brkR = br_;
    // --- rider body: spring-driven mass, its reaction force is felt by the bike (pre-loading, bunny hops, whips)
    Vec3 tgt{flip_ != 0 ? 0.f : clampf(-phi * .14f - lean_ * .06f, -.18f, .18f),
             (in.standing ? .10f : 0) - (in.tuck ? .10f : 0) - std::fabs(body_) * .02f, body_ * (body_ < 0 ? .30f : .20f)};
    const bool wantUp = body_ < -.35f || in.wheelie; // unintended wheelie: the rider throws weight forward by reflex
    if (!crashed && !wantUp && !s.wheel[0].grounded && s.wheel[1].grounded)
        tgt.z += assists.balance * clampf(-wB.x * .16f + std::max(0.f, theta - std::max(0.f, slopeF_) - .25f) * .5f, 0, .26f);
    if (crashed)
        tgt = {};
    Vec3 ra = (tgt - s.riderOff) * 180.f - s.riderVel * 24.f;
    {
        float l = length(ra);
        if (l > 22)
            ra *= 22 / l;
    }
    s.riderVel += ra * dt;
    s.riderOff += s.riderVel * dt;
    const float mr = crashed ? 0 : spec.riderMass;
    const Vec3 riderPos{s.riderOff.x, .28f + s.riderOff.y, -.1f + s.riderOff.z};
    Vec3 F{}, T{}; // body frame accumulators
    auto addF = [&](Vec3 f, Vec3 at) {
        F += f;
        T += cross(at, f);
    };
    const Vec3 upB = mulT(R, {0, 1, 0});
    addF(upB * (-mass_ * GRAV), {});
    if (!crashed) {
        T += cross(s.riderOff, gBody_ * -mr);
        Vec3 re = ra * -mr;
        F += Vec3{0, re.y, 0} * .8f;
        T += cross(riderPos, Vec3{re.x, 0, re.z * .5f}) * .6f;
    }

    // --- steering geometry
    WheelState* W = s.wheel;
    const Mat3 steerR = toMat3(axisAngle(headAxis_, s.steer));
    const float wet = world.wetness();
    const float cosE = headAxis_.y;
    const float vLong = vB.z;
    float Ftyre[2] = {0, 0}, TsteerTyre = 0;
    Vec3 fcB[2], cpB[2];
    const SurfTyre* st[2];
    float mu[2], kg[2], gam[2];
    // --- brakes: request -> torque, with bias, ABS, fade
    float brakeT[2] = {brkF * spec.brake[0] * (1 + setup.brakeBias), brkR * spec.brake[1] * (1 - setup.brakeBias)};
    for (int w = 0; w < 2; w++) {
        float hot = smooth(620, 900, W[w].brakeTemp);
        brakeT[w] *= (1 - .35f * hot) * absRel_[w];
    }
    float tyreTq[2];
    for (int w = 0; w < 2; w++) {
        WheelState& k = W[w];
        const WheelSpec& ws = spec.wheel[w];
        Vec3 c = localWheelCenter(w, k.x), ax{1, 0, 0};
        if (w == 0) {
            Vec3 rel = c - head_;
            c = head_ + steerR * rel;
            ax = steerR * ax;
        }
        Vec3 cw = s.pos + R * c, aw = R * ax;
        k.center = cw;
        k.axle = aw;
        // --- contact patch: the tyre is a torus, sampled along its circumference so it can climb edges and bridge gaps
        GroundHit g0 = world.ground(cw.x, cw.z, cw.y);
        float Rr = ws.radius - ws.crown;
        Vec3 n0 = g0.n, dn = n0 * -1.f + aw * dot(n0, aw);
        float dl = length(dn);
        Vec3 down = dl > .05f ? dn / dl : R.y * -1.f;
        Vec3 fw = cross(aw, down * -1.f);
        float best = 0, wsum = 0;
        Vec3 nAvg{}, pAvg{};
        float sv[SURF_COUNT] = {};
        if ((cw.y - g0.h) * n0.y < ws.radius * 1.9f)
            for (int i = -5; i <= 5; i++) {
                float a = i * 11.5f * DEG;
                Vec3 p = cw + (down * std::cos(a) + fw * std::sin(a)) * Rr;
                GroundHit g = i == 0 && std::fabs(p.x - cw.x) + std::fabs(p.z - cw.z) < 1e-3f ? g0 : world.ground(p.x, p.z, cw.y);
                float pen = (g.h - p.y) * g.n.y + ws.crown;
                if (pen <= 0)
                    continue;
                float q = pen * pen;
                wsum += q;
                nAvg += g.n * q;
                pAvg += (p - g.n * (ws.crown - pen)) * q;
                best = std::max(best, pen);
                sv[g.surf] += q;
            }
        st[w] = &kSurf[k.surf];
        mu[w] = 1;
        kg[w] = 0;
        gam[w] = 0;
        tyreTq[w] = 0;
        k.load = 0;
        bool was = k.grounded;
        k.grounded = false;
        k.slipLat = k.slipLong = 0;
        k.sat = 0;
        float fAxis = 0;
        if (wsum > 0) {
            Vec3 n = normalize(nAvg), p = pAvg / wsum;
            int sb = 0;
            for (int i = 1; i < SURF_COUNT; i++)
                if (sv[i] > sv[sb])
                    sb = i;
            k.surf = (Surface)sb;
            k.normal = n;
            k.contact = p;
            k.grounded = true;
            const SurfTyre& t = kSurf[sb];
            st[w] = &t;
            Vec3 pb = mulT(R, p - s.pos);
            Vec3 vc = s.vel + R * (cross(wB, pb) + axis_[w] * k.v);
            const bool tar = sb == SURF_ASPHALT || sb == SURF_ROCK;
            float kt = (tar ? 165000.f : 105000.f), ct = tar ? 700.f : 1100.f;
            float Fn = std::max(0.f, kt * std::min(best, ws.crown * 1.6f) - ct * dot(vc, n));
            Fn = std::min(Fn, 26000.f);
            Vec3 lon = normalize(cross(aw, n), R.z), lat = cross(n, lon);
            k.fwd = lon;
            float vx = dot(vc, lon), vy = dot(vc, lat);
            float gamma = std::asin(clampf(dot(aw, n), -1, 1)), Re = Rr + ws.crown * std::cos(gamma);
            float sx = k.spin * Re - vx; // +sx = driving slip
            float warm = tyre_ == Tyre::Slick
                             ? lerpf(.80f, 1.f, smooth(35, 75, k.tyreTemp)) * lerpf(1.f, .9f, smooth(115, 150, k.tyreTemp))
                             : lerpf(.95f, 1.f, smooth(20, 50, k.tyreTemp)) * lerpf(1.f, .86f, smooth(105, 150, k.tyreTemp));
            float wetK = lerpf(1.f, t.wet * (tyre_ == Tyre::Slick && tar ? .55f : 1.f), wet);
            float M = t.mu[(int)tyre_] * wetK * (tar ? warm : 1.f) * clampf(1.08f - .000035f * Fn, .7f, 1.08f);
            mu[w] = M;
            gam[w] = gamma;
            float C = t.C, B = mfB(C), rl = tar ? .11f : .16f, avx = std::fabs(vx);
            // transient slip: behaves as a spring at standstill, as a slip ratio at speed
            k.kappa = (k.kappa + dt * sx / rl) / (1 + dt * avx / rl);
            k.alpha = (k.alpha - dt * vy / rl) / (1 + dt * avx / rl);
            float lim = 4.f * (1 + avx * .1f);
            k.kappa = clampf(k.kappa, -lim * t.kappaPk, lim * t.kappaPk);
            k.alpha = clampf(k.alpha, -lim * t.alphaPk, lim * t.alphaPk);
            float ld = .035f * (1 - smooth(1, 7, avx));
            kg[w] = .92f * t.alphaPk / (M * B * C);
            float ex = (k.kappa + sx * ld) / t.kappaPk,
                  ey = (k.alpha - vy * ld - kg[w] * std::tan(clampf(gamma, -1.05f, 1.05f))) / t.alphaPk;
            float rho = std::sqrt(ex * ex + ey * ey);
            float g = rho > 1e-5f ? std::sin(C * std::atan(B * rho)) / rho : B * C;
            float Fx = M * Fn * g * ex, Fy = M * Fn * g * ey;
            k.load = Fn;
            k.slipLong = sx;
            k.slipLat = vy;
            k.sat = rho;
            float roll = t.crr * Fn * clampf(vx * 3, -1, 1);
            Vec3 f = n * Fn + lon * (Fx - roll) + lat * Fy;
            Ftyre[w] = Fx;
            Vec3 fb = mulT(R, f);
            fcB[w] = fb;
            cpB[w] = pb;
            tyreTq[w] = -Fx * Re;
            // the axle carries no moment about itself: longitudinal force acts at hub height, the rest arrives via brake/chain reaction
            fAxis = dot(fb, axis_[w]);
            Vec3 perp = fb - axis_[w] * fAxis;
            Vec3 lonB = mulT(R, lon);
            F += perp;
            T += cross(pb, perp);
            T += cross(c - pb, lonB * dot(perp, lonB));
            T += cross(Vec3{pb.x - c.x, 0, 0}, axis_[w] * fAxis); // contact patch wanders sideways over the tyre crown
            if (w == 0) {
                TsteerTyre = dot(cross(pb - head_, fb), headAxis_);
            }
            // temperatures (lumped)
            float heat = (std::fabs(Fx * sx) + std::fabs(Fy * vy)) * .00042f + avx * Fn * 2.2e-6f;
            k.tyreTemp += dt * (heat - (k.tyreTemp - 22) * (.010f + avx * .00035f));
            if (!was)
                s.impact = std::max(s.impact, Fn);
        } else {
            k.kappa *= .99f;
            k.alpha *= .99f;
            k.airTime += dt;
        }
        if (k.grounded)
            k.airTime = 0;
        // --- suspension: progressive spring, asymmetric damping with high-speed blow-off, hydraulic bump stop
        const float tr = spec.susp[w].travel;
        float x = k.x, cmp = std::max(0.f, x - tr * .82f),
              fs = preload_[w] + k_[w] * x + k_[w] * .35f * x * x / tr + cmp * cmp * k_[w] * 90;
        if (x < 0)
            fs = preload_[w] * sat(1 + x / .012f) + x * 90000.f;
        float d = k.v > 0 ? comp_[w] * k.v / (1 + std::fabs(k.v) * .32f) : reb_[w] * k.v / (1 + std::fabs(k.v) * .12f);
        if (cmp > 0)
            d += k.v * reb_[w] * 1.4f;
        if (x < .004f)
            d += k.v * 900;
        float fas = w == 1 && k.grounded ? Ftyre[1] * spec.antiSquat : 0;
        float fsus = fs + d; // chain pull / swingarm angle extends the rear under power
        float total = fsus + fas;
        addF(axis_[w] * total, w == 1 ? Vec3{0, wc_[1].y, wc_[1].z} : wc_[0]);
        k.v += (fAxis - total) / ws.unsprung * dt;
        k.x += k.v * dt;
        if (k.x > tr) {
            k.x = tr;
            if (k.v > 0) { // solid contact: hand the momentum over
                addF(axis_[w] * std::min(k.v * ws.unsprung / dt + std::max(0.f, fAxis - total), 30000.f), wc_[w]);
                k.v = 0;
            }
        }
        if (k.x < -.012f) {
            k.x = -.012f;
            k.v = std::max(k.v, 0.f);
        }
    }
    // --- engine, clutch, gearbox
    const int ng = (int)spec.gears.size();
    float we = s.rpm * PI / 30, G = s.shiftTimer > 0 ? 0 : gearRatio(s.gear);
    autoShiftHold_ = std::max(0.f, autoShiftHold_ - dt);
    bool su = in.shiftUp, sd = in.shiftDown;
    if (assists.autoShift && !crashed && s.shiftTimer <= 0 && autoShiftHold_ <= 0 && W[1].grounded) {
        float rel = s.rpm / spec.redline, gs = std::fabs(vLong) / spec.wheel[1].radius * 30 / PI;
        bool spinning = W[1].slipLong > 4 + v * .2f;
        if (s.gear < ng && rel > lerpf(.62f, .955f, thr_) && !spinning &&
            gs * gearRatio(s.gear) > spec.redline * lerpf(.5f, .85f, thr_)) {
            su = !shiftHeld_ &&
                 !(body_ < -.35f && !W[0].grounded && rel < .985f); /* no gear change in the middle of a held wheelie */
        } else if (s.gear > 1 && gs * gearRatio(s.gear - 1) < spec.redline * lerpf(.44f, .74f, std::max(thr_, bf_ * .8f)))
            sd = !shiftHeld_;
        if (su || sd)
            autoShiftHold_ = su ? .35f : .22f;
    }
    if ((su || sd) && !shiftHeld_ && s.shiftTimer <= 0 && !crashed) {
        int t = std::clamp(s.gear + (su ? 1 : -1), 1, ng);
        if (t != s.gear) {
            float over = std::fabs(W[1].spin) * gearRatio(t) * 30 / PI;
            if (over < spec.redline * 1.08f) {
                s.gear = t;
                s.shiftTimer = su ? .055f : .075f;
                pendingGear_ = su ? 1 : -1;
            }
        }
    }
    shiftHeld_ = in.shiftUp || in.shiftDown;
    const bool shifting = s.shiftTimer > 0;
    s.shiftTimer -= dt;
    float te = thr;
    loadF_ = damp(loadF_, W[0].load, 7, dt);
    { // traction control: ease the throttle when the rear exceeds its useful slip
        const float rain =
            st[1]->mu[0] > .7f ? wet : 0; // wet tarmac needs a tighter leash: past the peak the rear has no side grip left
        float ex = W[1].grounded
                       ? W[1].slipLong / (lerpf(2.2f, 1.4f, rain) + std::fabs(vLong) * st[1]->kappaPk * lerpf(1.35f, 1.1f, rain))
                       : 0;
        if (W[1].grounded && W[1].slipLong > 0 && st[1]->mu[0] > .7f && std::fabs(phi) > .25f)
            ex = std::max(ex, W[1].sat * .95f); /* cornering: combined slip counts */
        float target = assists.tc && ex > 1 ? clampf(1 - (ex - 1) * lerpf(.75f, 1.6f, rain), .06f, 1) : 1;
        tcCut_ = damp(tcCut_, target, target < tcCut_ ? 60.f : 7.f, dt);
        te *= tcCut_;
    }
    if (assists.balance > 0 && W[1].grounded && vLong > 4)
        te *= 1 - .85f * assists.balance *
                      smooth(.38f, .85f, std::fabs(std::atan2(vB.x, vLong))); // a rider rolls off before a slide becomes a spin
    const float pr = wB.x * -1.f;                                             // + = nose rising
    float slope = 0;
    if (W[1].grounded) {
        Vec3 f = normalize(Vec3{R.z.x, 0, R.z.z}, {0, 0, 1});
        slope = -std::atan2(dot(W[1].normal, f), std::max(.2f, W[1].normal.y));
    }
    slopeF_ = damp(slopeF_, slope, 14, dt);
    const float thetaG = theta - std::max(0.f, slopeF_); // pitch relative to the ground: a climb is not a wheelie
    if (assists.antiWheelie && !in.wheelie && W[1].grounded && std::fabs(phi) > .12f && vLong > 2)
        te *= lerpf(1.f, sat(loadF_ / (mass_ * GRAV * spec.frontWeight * .30f)),
                    .8f * smooth(.12f, .35f, std::fabs(phi))); // leaned over, the front must keep steering authority
    if (assists.antiWheelie && !in.wheelie && !W[0].grounded && W[1].grounded)
        te *= clampf(1.f - (thetaG + pr * .25f - .06f) * 5.f, 0, 1);
    if (!wantUp && !W[0].grounded && W[1].grounded)
        te *= 1 - assists.balance * smooth(.35f, .75f, thetaG + pr * .3f);
    if (assists.wheelieAid && W[1].grounded && !crashed && thetaG > .10f && body_ < -.35f &&
        thr_ > .05f) { // hold the balance point while the player keeps the rider back
        float goal = std::min(balance_ * .80f, .86f) - (1 - thr_) * .22f, e = goal - thetaG - pr * .42f;
        te = std::min(te, clampf(.20f + e * 2.6f, 0, 1));
        brkR = std::max(brkR, clampf(-e * 1.6f - .08f, 0, .8f));
        brakeT[1] = std::max(brakeT[1], brkR * spec.brake[1]);
    }
    if (!crashed && assists.trick > 0 && vLong > 1.5f) { // the rider's trained pull and push: weak bikes get up, strong ones stay up
        float on = assists.trick * smooth(1.5f, 4.f, vLong), M = mass_ * GRAV * spec.wheelbase;
        if (in.wheelie && W[1].grounded) {
            float e = std::min(balance_ * .80f, .80f) - thetaG - pr * .38f;
            T.x -= on * clampf(e * M * 2.2f, -M * .5f, M * .75f);
        } else if (in.stoppie && W[0].grounded) {
            float e = -.50f - theta - pr * .38f;
            T.x -= on * clampf(e * M * 2.2f, -M * .75f, M * .5f);
        }
    }
    if (s.rpm > spec.redline)
        limT_ = .035f;
    s.limiter = limT_ > 0;
    limT_ -= dt;
    if (s.limiter || (shifting && pendingGear_ > 0))
        te = 0;
    if (shifting && pendingGear_ < 0)
        te = std::max(te, .45f); // auto-blip
    float full = spec.torqueAt(s.rpm),
          fric = spec.curveNm[spec.curveNm.size() / 2] * spec.engineBrake * (.35f + 1.15f * s.rpm / spec.redline);
    float tm = te <= 0 ? 0 : 1 - std::pow(1 - te, 1.35f);
    float Te = tm * (full + fric) - fric;
    if (s.rpm < spec.idle)
        Te += (spec.idle - s.rpm) * .0035f * full + fric;
    if (assists.tc && W[1].grounded && G > 0 && te > 0 && std::fabs(phi) > .15f &&
        st[1]->mu[0] > .7f) { // predictive friction circle: only as much drive as the lean angle leaves over
        float use = std::tan(std::min(std::fabs(phi), 1.2f)) / std::max(.3f, mu[1]),
              Fx = mu[1] * mass_ * GRAV * .62f * std::sqrt(std::max(.03f, 1 - use * use)) * .78f;
        float lim = (Fx * spec.wheel[1].radius / (G * .95f) + fric) / (full + fric);
        if (tm > lim) {
            tm = std::max(lim, .02f);
            Te = tm * (full + fric) - fric;
            te = std::min(te, tm);
        }
    }
    s.throttle = te;
    if (shifting && assists.autoClutch) {
        float want = std::fabs(W[1].spin) * gearRatio(s.gear);
        Te = clampf((want - we) * spec.crankInertia / .014f, -6 * full, 3 * full);
    } // rev matching: the new gear engages without a jolt
    // clutch: manual lever, or an automatic one that slips below launch rpm and never stalls
    float cl = 1 - sat(in.clutch);
    if (assists.autoClutch) {
        float bite = lerpf(spec.idle * 1.25f, std::min(spec.redline * .52f, spec.idle * 3.6f), thr_);
        float en = smooth(spec.idle * 1.02f, bite, s.rpm);
        if (std::fabs(W[1].spin) * G * 30 / PI > spec.idle * 1.35f)
            en = 1;
        cl = std::min(cl, en);
    }
    clutchPos_ = shifting ? 0 : damp(clutchPos_, cl, cl > clutchPos_ ? 14.f : 60.f, dt);
    float cap = 2.f * *std::max_element(spec.curveNm.begin(), spec.curveNm.end()) * clutchPos_ * clutchPos_;
    if (crashed)
        cap = 0;
    float Tc = 0;
    const float Ie = spec.crankInertia, Iw = spec.wheel[1].inertia;
    if (G > 0 && cap > 0) {
        float dw = we - G * W[1].spin;
        float inv = 1 / Ie + G * G / Iw;
        Tc = clampf((dw / dt + Te / Ie - G * (tyreTq[1]) / Iw) / inv, -cap, cap);
        s.clutchSlip = dw;
    }
    float dwe = (Te - Tc) / Ie;
    s.rpm = clampf((we + dwe * dt) * 30 / PI, 0, spec.redline * 1.35f);
    float Tdrive = Tc * G * .95f;
    s.load = clampf(Tc / std::max(5.f, full), -1, 1);
    T.x -= Tdrive * (Tc > 0 ? 1 : .95f) + Ie * dwe * (spec.crankReverse ? -1 : 1);
    // --- wheel spin + brake (stick/slip safe) and reactions on the chassis
    for (int w = 0; w < 2; w++) {
        WheelState& k = W[w];
        float I = spec.wheel[w].inertia, tq = tyreTq[w] + (w ? Tdrive : 0) - k.spin * .02f;
        float ns = k.spin + tq / I * dt, bt = 0, need = ns * I / dt, mx = brakeT[w];
        if (crashed)
            mx = 30;
        bt = clampf(need, -mx, mx);
        k.spin = ns - bt / I * dt;
        k.angle = wrapPi(k.angle + k.spin * dt);
        T.x += bt; // caliper drags the chassis forward with the wheel
        k.brakeTemp += dt * (std::fabs(bt * k.spin) * .00075f - (k.brakeTemp - 25) * (.012f + v * .0016f));
        float vr = std::max(std::fabs(vLong), .5f), lock = -k.slipLong / vr;
        bool slip = assists.abs && k.grounded && vLong > 2.5f && lock > st[w]->kappaPk * 1.25f;
        bool lift = assists.abs && w == 0 && vLong > 4 && !W[1].grounded && in.body < .35f && theta < -.05f;
        absRel_[w] = damp(absRel_[w], slip || lift ? .12f : 1.f, slip || lift ? 70.f : 16.f, dt);
    }
    // --- gyroscopic coupling of wheels and crank with the chassis
    Vec3 ax0 = steerR * Vec3{1, 0, 0};
    float H0 = W[0].spin * spec.wheel[0].inertia,
          H1 = W[1].spin * spec.wheel[1].inertia + s.rpm * PI / 30 * Ie * (spec.crankReverse ? -1.f : 1.f);
    T -= cross(wB, ax0 * H0 + Vec3{H1, 0, 0});
    T -= cross(wB, Vec3{I_.x * wB.x, I_.y * wB.y, I_.z * wB.z});

    // --- rider: balance through steering. The rider asks for a roll acceleration, works out the front tyre force that produces it, and points the wheel there.
    float steerTgt = 0;
    const float h = spec.cgHeight, wHi = smooth(2.2f, 5.5f, std::fabs(vLong)), maxLean = 62 * DEG;
    const bool fg = W[0].grounded, rg = W[1].grounded;
    Vec3 fh = normalize(Vec3{R.z.x, 0, R.z.z}, {0, 0, 1}), lh = cross({0, 1, 0}, fh);
    float phiD = dot(s.omega, fh);
    float gripLim = std::atan((fg ? std::min(mu[0], mu[1]) : mu[1]) * (st[0] == &kSurf[SURF_ASPHALT] ? .96f : .92f) *
                              lerpf(1.f, .80f, assists.balance));
    leanMax_ = std::min(maxLean, gripLim);
    float phiT = clampf(lean_ * leanMax_, -maxLean, maxLean) * lerpf(.35f, 1.f, smooth(3, 12, v));
    if (!crashed) {
        float hs = smooth(30, 80, v), kp = lerpf(34, 28, hs), kd = lerpf(9.5f, 8.6f, hs), err = phiT - phi;
        leanI_ = fg && rg && v > 5 ? clampf(leanI_ + err * (bf_ > .12f ? 18.f : 3.f) * dt, -5, 5) : damp(leanI_, 0, 6, dt);
        float phiA = clampf(kp * err - kd * phiD + leanI_, -26, 26);
        if (fg && vLong > .5f) {
            float cphi = std::max(.3f, std::cos(phi));
            float aLat = GRAV * std::tan(clampf(phi, -1.2f, 1.2f)) - (I_.z + mass_ * h * h) / (mass_ * h * cphi) * phiA * .55f;
            Vec3 vf = s.vel + cross(s.omega, W[0].contact - s.pos);
            float beta = std::atan2(dot(vf, lh), std::max(1.f, dot(vf, fh)));
            beta = betaF_ = damp(betaF_, beta, lerpf(1000.f, 11.f, std::pow(smooth(8, 40, v), .3f)),
                                 dt); // hands do not follow tank-slapper frequencies: the tyre itself damps those
            float r = clampf(aLat / (GRAV * mu[0]), -.93f, .93f), C = st[0]->C, rho = std::tan(std::asin(r) / C) / mfB(C);
            float a = -rho * st[0]->alphaPk + kg[0] * std::tan(clampf(gam[0], -1.05f, 1.05f));
            float dHi = beta + std::atan(a), dLo = -lean_ * spec.steerLock * DEG * lerpf(1, .45f, sat(v / 5));
            float dg = lerpf(dLo, dHi, wHi);
            steerTgt = std::atan(std::tan(clampf(dg, -.9f, .9f)) * cphi / cosE);
        } else if (fg)
            steerTgt = -lean_ * spec.steerLock * DEG;
        else
            steerTgt = -lean_ * .12f;
        // what steering alone cannot do: feet at walking pace, body weight on one wheel, body english in the air
        float need = (I_.z + mass_ * h * h) * phiA - mass_ * GRAV * h * std::sin(phi) * .9f, lim = 0;
        s.footDown = false;
        if (fg || rg) {
            flip_ = 0;
            settle_ = landed_ > 0; // hard flip landings bounce: keep the bike level through the hop as well
        }
        if (fg || rg) {
            float lo = 1 - smooth(2.f, 12.f, std::fabs(vLong));
            bool one = !(fg && rg);
            s.footDown = std::fabs(vLong) < 1.6f && spec.category != Category::Trial ? true : std::fabs(vLong) < .25f;
            lim = lo * (s.footDown ? 900.f : 420.f) + (one                  ? 330.f
                                                       : st[1]->mu[0] > .7f ? 45.f
                                                                            : 140.f /* weighting the pegs, inside foot out */);
            lim *= .35f + .65f * assists.balance;
            if (one && (in.wheelie || in.stoppie))
                lim += 900 * assists.trick;
            T.z += clampf(need, -lim, lim);
            if (assists.stability >
                0) { // training wheels for beginners and AI riders: an invisible hand on roll, yaw and pitch, off in the realistic presets
                float m = assists.stability * 650, y = std::atan2(vB.x, std::max(vLong, 2.f));
                T.z += clampf((I_.z + mass_ * h * h * .5f) * phiA * .8f, -m, m);
                if (v > 4)
                    T.y += assists.stability * smooth(.10f, .40f, std::fabs(y)) * clampf(y * 900 - wB.y * 40, -320, 320);
                if (one)
                    T.x += assists.stability * clampf(pr * 80, -260, 260);
            }
            if (!wantUp && body_ < .35f && ((one && (rg || brkF < .3f)) || s.impact > 4000))
                T.x += clampf(pr * 95 + (!rg ? clampf(theta + .05f, -1, 0) * 240 : 0), -300, 300) *
                       assists.balance; // arms and legs soak up pitch after landings
            if (one && v > 2) {
                float yr = -GRAV * std::tan(clampf(phi, -.8f, .8f)) / std::max(v, 4.f);
                T.y += clampf((yr - dot(s.omega, {0, 1, 0})) * 90, -70, 70);
            }
        } else if (flip_ != 0 || (in.flip != 0 && !flipUsed_ && startFlip(in.flip, theta, timeToLand(world)))) {
            // flip: a controlled spin that finishes level and in time for the landing
            const float tl = timeToLand(world);
            flipAng_ += pr * flip_ * dt;
            float rem = flipTo_ - flipAng_;
            if (in.flip * flip_ <= 0 && flipAng_ < .5f)
                rem = 0; // let go right away: called off
            float want = std::min(clampf(rem / std::max(.12f, tl - .20f), 3.8f, 9.5f), std::max(rem, 0.f) * 7 + .15f);
            T.x -= clampf((want * flip_ - pr) * I_.x * 16, -2200, 2200);
            T.z -= std::asin(clampf(R.x.y, -1, 1)) * R.y.y * I_.z * 40 + wB.z * I_.z * 9;
            T.y -= wB.y * I_.y * 6;
            if (rem < .12f) {
                if (in.flip * flip_ > 0 && tl > 2 * PI / 9.f + .15f)
                    flipAng_ -= 2 * PI; // still high enough: another one
                else {
                    flip_ = 0;
                    settle_ = true;
                }
            }
        } else { // airborne: limited torque, so a whip must be started early and brought back in time
            float rollT = clampf((lean_ * .95f - phi) * 5.5f - wB.z * 5.5f, -13, 13) * I_.z * 1.5f;
            T.z += clampf(rollT, -330, 330);
            Vec3 vh{s.vel.x, 0, s.vel.z};
            float slipYaw = length(vh) > 3 ? wrapPi(std::atan2(vh.x, vh.z) - heading()) : 0;
            T.y += clampf((slipYaw - lean_ * .45f) * 55 - wB.y * 16, -70, 70);
            float vp = length(vh) > 2 ? std::atan2(s.vel.y, length(vh)) : 0;
            float pT = -body_ * 78 + assists.balance * clampf((clampf(vp * .75f, -.5f, .5f) - theta) * 210 - pr * 62, -170, 170);
            if (settle_) { // meet the ground parallel, rear wheel a touch first
                const float tl = timeToLand(world);
                const Vec3 n = world.ground(s.pos.x + s.vel.x * tl, s.pos.z + s.vel.z * tl, s.pos.y).n;
                const float lie = -std::atan2(dot(n, fh), std::max(.2f, n.y));
                pT = assists.trick * clampf((clampf(lie, -.8f, .8f) + .05f - theta) * 1100 - pr * 300, -1100, 1100) - body_ * 78;
            }
            T.x -= pT;
        }
        if (assists.stability >
            0) { // safety net: past the angle the tyres can hold, the beginner aid catches the fall (squared: next to nothing in "Sport")
            float over = std::fabs(phi) - (leanMax_ + .09f);
            if (over > 0 && flip_ == 0)
                T.z -= sgn(phi) * assists.stability * assists.stability *
                       clampf(over * 7000 + sgn(phi) * wB.z * 260, 0, mass_ * 7.5f);
        }
        // paddling with the feet
        if (std::fabs(vLong) < 1.8f && (fg || rg)) {
            if (in.paddleBack && thr_ < .05f)
                F.z -= mass_ * 1.6f * sat((vLong + 1.1f) * 3);
        }
    }
    {
        float Hz = W[0].spin * spec.wheel[0].inertia;
        Vec3 gy = cross(wB, ax0) * -Hz;
        float tyreT = clampf(TsteerTyre, -160, 160);
        float rider = crashed ? 0 : clampf((steerTgt - s.steer) * 7000, -240, 240) - s.steerVel * 42;
        float lock = spec.steerLock * DEG, stop = s.steer > lock    ? (lock - s.steer) * 6000
                                                  : s.steer < -lock ? (-lock - s.steer) * 6000
                                                                    : 0;
        float Is = .85f;
        s.steerVel +=
            (rider + tyreT * .55f + dot(gy, headAxis_) * .5f - s.steerVel * (9 + .35f * v) * setup.steerDamper + stop) / Is * dt;
        s.steerVel = clampf(s.steerVel, -14, 14);
        s.steer += s.steerVel * dt;
        s.steer = clampf(s.steer, -lock - .05f, lock + .05f);
    }

    // --- aerodynamics
    {
        float A = spec.cdA * (in.tuck ? .82f : 1.f) * (in.standing ? 1.12f : 1.f);
        addF(vB * (-.6f * A * v), {0, .08f, 0});
        T -= wB * .6f;
    }
    // --- hard parts touching the world: bars, pegs, tail, engine, head
    {
        const float hw = spec.category == Category::Superbike ? .33f : .39f;
        float top = spec.cgHeight, R0 = spec.wheel[0].radius;

        struct P {
            Vec3 p;
            float r;
            bool rider;
        };

        const P pts[] = {{{hw, .32f, wc_[0].z - .55f}, .04f, false},
                         {{-hw, .32f, wc_[0].z - .55f}, .04f, false},
                         {{.26f, -.30f, -.12f}, .05f, false},
                         {{-.26f, -.30f, -.12f}, .05f, false},
                         {{0, -top + R0 * .95f, .04f}, .10f, false},
                         {{0, .22f, wc_[1].z + .02f}, .09f, false},
                         {{0, .86f, .05f}, .16f, true},
                         {{.2f, .55f, -.1f}, .16f, true},
                         {{-.2f, .55f, -.1f}, .16f, true},
                         {{0, .3f, wc_[0].z - .35f}, .08f, false}};
        auto hit = [&](Vec3 pb, Vec3 n, float dep, float mu_, bool rider) {
            Vec3 vp = s.vel + R * cross(wB, pb);
            float vn = dot(vp, n);
            float fn = clampf(dep * 70000 - vn * 1600, 0, 24000);
            Vec3 vt = vp - n * vn;
            float vl = length(vt);
            Vec3 f = n * fn - (vl > 1e-3f ? vt / vl : Vec3{}) * (mu_ * fn * sat(vl * 4));
            addF(mulT(R, f), pb);
            if (!crashed && fn > 0) {
                // a square landing on the skid plate is forgiven a bit longer while the trick help is on
                const float hard = 7.f + (pb.y < 0 && dot(n, R.y) > .93f ? 4.5f * assists.trick : 0.f);
                if (rider || -vn > hard)
                    s.crash = -vn > 7 ? Crash::Impact : Crash::LowSide;
            }
            return -vn;
        };
        for (auto& c : pts) {
            if (crashed && c.rider)
                continue;
            Vec3 pw = s.pos + R * c.p;
            GroundHit g = world.ground(pw.x, pw.z, pw.y + .3f);
            float dep = (g.h - pw.y) * g.n.y + c.r;
            if (dep > 0)
                hit(c.p, g.n, dep, g.surf == SURF_ASPHALT ? .42f : .6f, c.rider);
            SolidHit sh;
            if (world.solid(pw, c.r, sh)) {
                float vi = hit(c.p, sh.n, sh.depth, .4f, false);
                if (!crashed && vi > 4.5f)
                    s.crash = Crash::Impact;
            }
        }
        for (int w = 0; w < 2; w++) {
            SolidHit sh;
            if (world.solid(W[w].center, spec.wheel[w].radius * .85f, sh)) {
                Vec3 c = mulT(R, W[w].center - s.pos);
                float vi = hit(c, sh.n, sh.depth, .5f, false);
                if (!crashed && vi > 5.5f)
                    s.crash = Crash::Impact;
            }
        }
    }
    // --- integrate (semi-implicit Euler)
    {
        float l = length(F) / mass_;
        if (l > 600)
            F *= 600 / l;
        float lt = length(T);
        if (lt > 14000)
            T *= 14000 / lt;
    }
    gBody_ = lerp(gBody_, F / mass_ + upB * GRAV, .06f);
    s.vel += R * F * (dt / mass_);
    Vec3 nw{wB.x + T.x * invI_.x * dt, wB.y + T.y * invI_.y * dt, wB.z + T.z * invI_.z * dt};
    {
        float l = length(nw);
        if (l > 25)
            nw *= 25 / l;
    }
    s.omega = R * nw;
    s.pos += s.vel * dt;
    float ang = length(s.omega);
    if (ang > 1e-7f)
        s.q = normalize(axisAngle(s.omega / ang, ang * dt) * s.q);
    s.airTime = airborne() ? s.airTime + dt : 0;
    s.impact *= 1 - 12 * dt;
    // --- fallen over?
    if (!crashed) {
        gripTime_ = rg && fg ? gripTime_ + dt : 0;
        if (std::fabs(phi) > 72 * DEG && !airborne())
            s.crash = std::fabs(phiD) > 6 ? Crash::HighSide : Crash::LowSide;
        if (theta > 80 * DEG && rg)
            s.crash = Crash::Loop;
        if (theta < -72 * DEG && fg)
            s.crash = Crash::Loop;
        if (s.crash != Crash::None)
            s.crashTime = 0;
    }
    if (!(length2(s.pos) < 1e12f) || !(length2(s.vel) < 1e8f)) {
        s = BikeState{};
        s.crash = Crash::Impact;
        s.pos = {0, 500, 0};
    } // NaN guard: never let a bad state escape
}
} // namespace tl
