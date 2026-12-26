#include "sim_mods.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>
#include "core/model_file.h"
#include "core/util.h"
#include "launcher/update.h"

namespace tl {
static std::string lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z')
            c += 32;
    return s;
}

static std::string extOf(const std::string& f) {
    size_t p = f.rfind('.');
    return p == std::string::npos ? "" : lower(f.substr(p + 1));
}

static std::string stem(const std::string& f) { return f.substr(0, f.rfind('.')); }

static bool isModel(const std::string& f) {
    std::string e = extOf(f);
    return e == "glb" || e == "gltf" || e == "obj";
}

static std::string slug(const std::string& n) {
    std::string o = "mod_";
    for (char c : lower(n))
        o += (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ? c : '_';
    return o.substr(0, 60);
}

static bool any(const std::string& s, std::initializer_list<const char*> w) {
    for (const char* k : w)
        if (s.find(k) != std::string::npos)
            return true;
    return false;
}

const std::vector<std::pair<const char*, const char*>>& modBases() {
    static const std::vector<std::pair<const char*, const char*>> b = {
        {"mx125t", "Motocross 125 Zweitakt"}, {"mx250f", "Motocross 250"},      {"mx450f", "Motocross 450"},
        {"en300", "Enduro 300 Zweitakt"},     {"en500", "Enduro 500"},          {"sm450", "Supermoto 450"},
        {"sm690", "Supermoto 690"},           {"nk700", "Naked Bike 700"},      {"nk900", "Naked Bike 900"},
        {"ss600", "Supersport 600"},          {"sb1000", "Superbike 1000"},     {"ad700", "Reiseenduro 700"},
        {"ad1250", "Reiseenduro 1250"},       {"tr300", "Trial 300"}};
    return b;
}

static const char* guessBase(const std::string& name) {
    std::string n = lower(name);
    const bool enduro = any(n, {"enduro", "exc", "xc-w", " te ", " fe ", "_te_", "_fe_"});
    if (any(n, {"trial"}))
        return "tr300";
    if (any(n, {"supermoto", "smc", "_sm_", " sm "}))
        return any(n, {"690", "701"}) ? "sm690" : "sm450";
    if (any(n, {"adventure", "africa", "tenere", "gs1", "1250", "1290"}))
        return any(n, {"1250", "1290", "1300", "1200"}) ? "ad1250" : "ad700";
    if (any(n, {"superbike", "panigale", "s1000", "cbr1000", "zx10", "zx-10", "gsx-r1000", "yzf-r1", "rsv4"}))
        return "sb1000";
    if (any(n, {"cbr", "ninja", "yzf-r", "gsx-r", "zx6", "zx-6"}))
        return "ss600";
    if (any(n, {"mt-09", "mt09", "duke", "naked", "street", "z900"}))
        return "nk900";
    if (any(n, {"mt-07", "mt07", "sv650", "z650"}))
        return "nk700";
    if (enduro)
        return any(n, {"450", "500", "350"}) ? "en500" : "en300";
    return any(n, {"125", "144"}) ? "mx125t" : any(n, {"250"}) ? "mx250f" : any(n, {"300"}) ? "en300" : "mx450f";
}

static void findModel(const std::string& root, const std::string& sub, int depth, std::string& best, int& rank) {
    for (auto& f : listDir(root + "/" + sub, false))
        if (isModel(f)) {
            std::string e = extOf(f);
            int r = e == "glb" ? 3 : e == "gltf" ? 2 : 1;
            if (r > rank) {
                rank = r;
                best = sub.empty() ? f : sub + "/" + f;
            }
        }
    if (depth < 4)
        for (auto& d : listDir(root + "/" + sub, true))
            findModel(root, sub.empty() ? d : sub + "/" + d, depth + 1, best, rank);
}

static bool writeBike(const std::string& pack, const std::string& name, const std::string& model, std::string& ini) {
    std::string label = name;
    for (char& c : label)
        if (c == '_')
            c = ' ';
    makeDirs(pack + "/bikes");
    ini = pack + "/bikes/" + slug(name) + ".ini";
    std::string t = "# Automatisch angelegt. Alle Werte: docs/MODDING.md\n[bike]\nbase = " + std::string(guessBase(name)) +
                    "\nbrand = Mods\nmodel = " + label + "\n[model]\nfile = " + model + "\nturn = 0\nup = y\n";
    return writeFile(ini, t.data(), t.size());
}

std::vector<ModEntry> scanMods(const std::string& dir) {
    std::vector<ModEntry> out;
    makeDirs(dir);
    for (auto& f : listDir(dir, false)) {
        std::string e = extOf(f), pack = dir + "/" + stem(f);
        ModEntry m;
        m.name = f;
        if (e == "pkz") {
            m.note = "MX-Bikes-Datei: verschlüsselt, nur in MX Bikes nutzbar";
            out.push_back(m);
        } else if (e == "zip" && listDir(pack, false).empty() && listDir(pack, true).empty()) {
            std::string z;
            std::vector<PackEntry> in;
            if (!readFile(dir + "/" + f, z) || !unpack(z, in, m.note, true)) {
                m.note = "ZIP nicht lesbar";
                out.push_back(m);
                continue;
            }
            bool found = false;
            for (auto& x : in)
                found |= isModel(x.name);
            if (!found) {
                m.note = "Kein Modell (GLB, glTF, OBJ) in der ZIP";
                out.push_back(m);
                continue;
            }
            for (auto& x : in) {
                std::string k = extOf(x.name);
                if (!isModel(x.name) && k != "bin" && k != "mtl" && k != "png" && k != "jpg" && k != "jpeg" && k != "ini" && k != "txt")
                    continue; // nothing that could run
                size_t s = x.name.rfind('/');
                makeDirs(pack + (s == std::string::npos ? "" : "/" + x.name.substr(0, s)));
                writeFile(pack + "/" + x.name, x.data.data(), x.data.size());
            }
        } else if (isModel(f) && listDir(pack + "/bikes", false).empty()) {
            std::string ini;
            writeBike(pack, stem(f), "../" + f, ini);
        }
    }
    for (auto& d : listDir(dir, true)) {
        ModEntry m;
        m.name = d;
        const std::string pack = dir + "/" + d;
        auto inis = listDir(pack + "/bikes", false, ".ini");
        if (inis.empty()) {
            std::string model;
            int rank = 0;
            findModel(pack, "", 0, model, rank);
            if (model.empty()) {
                m.note = "Kein Modell gefunden (GLB, glTF, OBJ)";
                out.push_back(m);
                continue;
            }
            m.ok = writeBike(pack, d, model, m.ini);
            m.note = m.ok ? "" : "Ordner ist schreibgeschützt";
        } else {
            m.ok = true;
            m.ini = pack + "/bikes/" + inis[0];
        }
        out.push_back(m);
    }
    return out;
}

bool addMod(const std::string& dir, const std::string& file, std::string& note) {
    size_t s = file.find_last_of("/\\");
    std::string n = file.substr(s == std::string::npos ? 0 : s + 1), e = extOf(n), d;
    if (e == "pkz") {
        note = "MX-Bikes-Dateien (.pkz) sind verschlüsselt und laufen nur in MX Bikes";
        return false;
    }
    if (e != "zip" && !isModel(n)) {
        note = "Bitte eine GLB-, OBJ- oder ZIP-Datei verwenden";
        return false;
    }
    if (e == "gltf" || e == "obj") {
        note = "glTF und OBJ bitte mit allen Bildern als ZIP einfügen";
        return false;
    }
    makeDirs(dir);
    if (!readFile(file, d) || !writeFile(dir + "/" + n, d.data(), d.size())) {
        note = "Datei konnte nicht kopiert werden";
        return false;
    }
    note = n + " eingefügt";
    return true;
}

// ------------------------------------------------------------------------------------------------ model -> bike
namespace {
struct Box {
    Vec3 a{1e9f, 1e9f, 1e9f}, b{-1e9f, -1e9f, -1e9f};

    void add(Vec3 p) {
        a = vmin(a, p);
        b = vmax(b, p);
    }

    Vec3 mid() const { return (a + b) * .5f; }

    Vec3 size() const { return b - a; }
};

struct Piece { // connected surface
    Box box;
    std::string name;
    uint32_t tris = 0;
    int part = 0;
};

enum { CHASSIS, STEER, LOWER, WHEEL_F, WHEEL_R, SWING };
} // namespace

static float distYZ(Vec3 p, Vec3 a, Vec3 b) { // distance to the segment a-b seen from the side
    Vec2 d{b.y - a.y, b.z - a.z}, q{p.y - a.y, p.z - a.z};
    float t = sat(dot(q, d) / std::max(1e-6f, dot(d, d)));
    return length(q - d * t);
}

bool applyModel(const Bike& bike, BikeModel& m, std::string& err) {
    ModelFile f;
    if (!loadModel(bike.spec.modelFile, f, err))
        return false;
    // --- orientation: y up, length along z
    Box all;
    for (auto& me : f.mesh)
        for (auto& v : me.v) {
            if (bike.spec.modelZUp) {
                v.p = {v.p.x, v.p.z, -v.p.y};
                v.n = {v.n.x, v.n.z, -v.n.y};
            }
            all.add(v.p);
        }
    if (!(length(all.size()) > 1e-6f)) {
        err = "Modell ist leer";
        return false;
    }
    auto spin = [&](float deg) {
        Quat q = axisAngle({0, 1, 0}, deg * DEG);
        all = Box{};
        for (auto& me : f.mesh)
            for (auto& v : me.v) {
                v.p = rotate(q, v.p);
                v.n = rotate(q, v.n);
                all.add(v.p);
            }
    };
    if (all.size().x > all.size().z)
        spin(90);
    // --- connected pieces, welded by position so seams in the texture do not tear them apart
    std::vector<std::vector<uint32_t>> id(f.mesh.size());
    std::vector<uint32_t> up;
    auto root = [&](uint32_t x) {
        while (up[x] != x)
            x = up[x] = up[up[x]];
        return x;
    };
    const float grid = 2e4f / std::max(1e-6f, all.size().z);
    for (size_t k = 0; k < f.mesh.size(); k++) {
        auto& me = f.mesh[k];
        std::unordered_map<uint64_t, uint32_t> seen;
        for (auto& v : me.v) {
            Vec3 q = (v.p - all.a) * grid;
            uint64_t key = (uint64_t)(int64_t)std::lround(q.x) << 42 ^ (uint64_t)(int64_t)std::lround(q.y) << 21 ^ (uint64_t)(int64_t)std::lround(q.z);
            auto it = seen.emplace(key, (uint32_t)up.size());
            if (it.second)
                up.push_back((uint32_t)up.size());
            id[k].push_back(it.first->second);
        }
        for (size_t i = 0; i < me.i.size(); i += 3) {
            uint32_t a = root(id[k][me.i[i]]), b = root(id[k][me.i[i + 1]]), c = root(id[k][me.i[i + 2]]);
            up[b] = a;
            up[root(c)] = a;
        }
    }
    std::vector<Piece> pc;
    std::vector<std::vector<uint32_t>> of(f.mesh.size()); // vertex -> piece
    auto collect = [&] {
        std::unordered_map<uint32_t, uint32_t> num;
        pc.clear();
        for (size_t k = 0; k < f.mesh.size(); k++) {
            of[k].assign(f.mesh[k].v.size(), 0);
            for (uint32_t i : f.mesh[k].i) {
                auto it = num.emplace(root(id[k][i]), (uint32_t)pc.size());
                if (it.second) {
                    pc.emplace_back();
                    pc.back().name = f.mesh[k].name;
                }
                of[k][i] = it.first->second;
                pc[it.first->second].box.add(f.mesh[k].v[i].p);
                pc[it.first->second].tris++;
            }
        }
    };
    collect();
    // --- which end is the front: the handlebar is the widest thing on a bike
    {
        auto frontSign = [&] {
            double z = 0, n = 0;
            float cx = all.mid().x, w = all.size().x * .5f;
            for (auto& me : f.mesh)
                for (auto& v : me.v)
                    if (std::fabs(v.p.x - cx) > w * .72f && v.p.y > all.a.y + all.size().y * .55f) {
                        z += v.p.z - all.mid().z;
                        n++;
                    }
            return n < 1 || z >= 0;
        };
        float t = bike.spec.modelTurn + (frontSign() ? 0.f : 180.f);
        if (std::fabs(std::fmod(t, 360.f)) > .01f) {
            spin(t);
            collect();
        }
    }
    // --- wheels: round, standing on the ground, one at each end
    auto named = [](const std::string& s, int w) {
        static const char* fr[] = {"front", "vorn", "_f_", "fwheel", "wheel_f", "f_wheel"};
        static const char* re[] = {"rear", "back", "hinten", "hinter", "_r_", "rwheel", "wheel_r", "r_wheel"};
        bool wheel = any(s, {"wheel", "tire", "tyre", "rim", "reifen", "felge", "rad_"}), hit = false;
        if (w == 0)
            for (auto k : fr)
                hit |= s.find(k) != std::string::npos;
        else
            for (auto k : re)
                hit |= s.find(k) != std::string::npos;
        return wheel && hit;
    };
    Vec3 ax[2];
    float rad[2] = {0, 0};
    const Vec3 S = all.size();
    for (int w = 0; w < 2; w++) {
        float best = 0;
        for (auto& p : pc) {
            Vec3 s = p.box.size();
            float d = std::max(s.y, s.z);
            if (d < S.z * .16f || d > S.z * .5f || std::fabs(s.y - s.z) > d * .06f || s.x > d * .6f || p.box.a.y > all.a.y + S.y * .10f)
                continue;
            if ((p.box.mid().z > all.mid().z) != (w == 0))
                continue;
            if (d > best) {
                best = d;
                ax[w] = p.box.mid();
                rad[w] = d * .5f;
            }
        }
    }
    const bool found = rad[0] > 0 && rad[1] > 0;
    if (!found) { // typical proportions
        logf("%s: wheels not separate, using typical proportions", bike.spec.modelFile.c_str());
        for (int w = 0; w < 2; w++) {
            rad[w] = S.z * .158f;
            ax[w] = {all.mid().x, all.a.y + rad[w], w ? all.a.z + rad[w] : all.b.z - rad[w]};
        }
    }
    // --- fit onto the machine: both axles land exactly on the axles of the physics
    const Vec3 tgt[2] = {bike.localWheelCenter(0, bike.sag(0)), bike.localWheelCenter(1, bike.sag(1))};
    Vec3 d0 = ax[0] - ax[1], d1 = tgt[0] - tgt[1];
    const float sc = std::hypot(d1.y, d1.z) / std::max(1e-6f, std::hypot(d0.y, d0.z));
    const float ang = std::atan2(d1.y, d1.z) - std::atan2(d0.y, d0.z), ca = std::cos(ang), sa = std::sin(ang);
    const float cx = (ax[0].x + ax[1].x) * .5f;
    auto fitV = [&](Vec3 v) { return Vec3{v.x, v.y * ca + v.z * sa, v.z * ca - v.y * sa}; };
    for (auto& me : f.mesh)
        for (auto& v : me.v) {
            v.p = fitV(v.p - Vec3{cx, ax[1].y, ax[1].z}) * sc + Vec3{0, tgt[1].y, tgt[1].z};
            v.n = fitV(v.n);
        }
    for (float& r : rad)
        r *= sc;
    collect();
    // --- what moves with what
    const Vec3 head = bike.headPoint(), hax = bike.headAxis(), perp{0, -hax.z, hax.y}, piv = m.swingPivot;
    std::vector<float> rmin[2], rmax[2];
    for (int w = 0; w < 2; w++) {
        rmin[w].assign(pc.size(), 1e9f);
        rmax[w].assign(pc.size(), 0);
    }
    std::vector<float> back(pc.size(), 1e9f), swMax(pc.size(), 0); // furthest behind the steering axis, furthest from the swingarm line
    for (size_t k = 0; k < f.mesh.size(); k++)
        for (size_t i = 0; i < f.mesh[k].v.size(); i++) {
            uint32_t c = of[k][i];
            Vec3 p = f.mesh[k].v[i].p;
            for (int w = 0; w < 2; w++) {
                float r = std::hypot(p.y - tgt[w].y, p.z - tgt[w].z);
                rmin[w][c] = std::min(rmin[w][c], r);
                rmax[w][c] = std::max(rmax[w][c], r);
            }
            back[c] = std::min(back[c], dot(p - head, perp));
            swMax[c] = std::max(swMax[c], distYZ(p, piv, tgt[1]));
        }
    // Knobs, nipples, disc bolts: equal small pieces spread evenly around an axle turn with the wheel, a brake caliper does not.
    for (int w = 0; w < 2 && found; w++) {
        std::unordered_map<uint64_t, std::vector<size_t>> ring;
        for (size_t c = 0; c < pc.size(); c++) {
            Vec3 q = pc[c].box.mid() - tgt[w];
            if (rmax[w][c] > rad[w] * 1.08f || std::fabs(q.x) > .16f)
                continue;
            uint64_t key = (uint64_t)pc[c].tris << 32 | (uint64_t)(uint32_t)std::lround(std::hypot(q.y, q.z) / rad[w] * 20) << 16 |
                           (uint64_t)(uint32_t)std::lround((q.x + 1) * 50);
            ring[key].push_back(c);
        }
        for (auto& r : ring) {
            Vec3 sum{0, 0, 0};
            for (size_t c : r.second)
                sum = sum + (pc[c].box.mid() - tgt[w]);
            sum = sum / (float)r.second.size();
            if (r.second.size() >= 3 && std::hypot(sum.y, sum.z) < rad[w] * .12f)
                for (size_t c : r.second)
                    pc[c].part = WHEEL_F + w;
        }
    }
    for (size_t c = 0; c < pc.size(); c++) {
        Piece& p = pc[c];
        Vec3 mid = p.box.mid();
        for (int w = 0; w < 2 && p.part == CHASSIS; w++) {
            if (named(p.name, w) && rmax[w][c] < rad[w] * 1.1f)
                p.part = WHEEL_F + w;
            if (!found || rmax[w][c] > rad[w] * 1.08f || std::fabs(mid.x) > .16f)
                continue;
            bool centred = std::hypot(mid.y - tgt[w].y, mid.z - tgt[w].z) < rad[w] * .06f;
            bool spoke = rmin[w][c] < rad[w] * .3f && rmax[w][c] > rad[w] * .72f && std::fabs(mid.x) < .055f && p.box.size().x < .10f;
            bool tread = rmin[w][c] > rad[w] * .74f && std::fabs(mid.x) < .09f;
            if (centred || spoke || tread)
                p.part = WHEEL_F + w;
        }
        if (p.part != CHASSIS)
            continue;
        if (rmax[0][c] < rad[0] * .85f) { // brake caliper, axle clamp
            p.part = LOWER;
            continue;
        }
        float along = dot(mid - head, hax);
        const float ahead = dot(mid - head, perp);
        const bool bars = along > .09f && back[c] > -.24f && ahead > -.12f, fork = back[c] > -.045f && ahead > 0,
                   fender = along < -.05f && ahead > .04f && back[c] > -.30f;
        if (any(p.name, {"fork", "gabel", "steer", "handlebar", "lenker", "triple"}) || bars || fork || fender)
            p.part = std::fabs(dot(mid - tgt[0], hax)) < .30f && std::hypot(mid.y - tgt[0].y, mid.z - tgt[0].z) < rad[0] * 1.1f ? LOWER : STEER;
        else if (any(p.name, {"swing", "schwinge"}) || (swMax[c] < .13f && rmin[1][c] < rad[1] * 1.1f) || rmax[1][c] < rad[1] * .75f)
            p.part = SWING;
    }
    for (int w = 0; w < 2; w++) { // the tread knobs, not the carcass, touch the ground
        float r = 0;
        for (size_t c = 0; c < pc.size(); c++)
            if (pc[c].part == WHEEL_F + w)
                r = std::max(r, rmax[w][c]);
        if (r > 0)
            rad[w] = r;
    }
    // --- pictures: one array of equal squares
    auto tex = std::make_shared<TexSet>();
    std::vector<int> layer(f.image.size(), 0);
    if (!f.image.empty()) {
        int big = 0;
        for (auto& i : f.image)
            big = std::max(big, std::max(i.w, i.h));
        size_t n = std::min<size_t>(f.image.size(), 32);
        tex->size = big > 1024 && n <= 6 ? 2048 : big > 512 && n <= 16 ? 1024 : big > 256 ? 512 : 256;
        for (size_t i = 0; i < n; i++) {
            Image r = resized(f.image[i], tex->size, tex->size);
            tex->px.insert(tex->px.end(), r.px.begin(), r.px.end());
            layer[i] = ++tex->layers;
            f.image[i] = Image{};
        }
    }
    // --- into the local frames the animation uses
    Mat3 sw = basisZ(piv - tgt[1], {0, 1, 0});
    MeshData part[6];
    std::vector<uint32_t> map;
    for (size_t k = 0; k < f.mesh.size(); k++) {
        auto& me = f.mesh[k];
        const ModelMat mt = me.mat >= 0 ? f.mat[(size_t)me.mat] : ModelMat{};
        if (mt.alpha < .1f)
            continue;
        Mat x;
        x.c = {std::sqrt(sat(mt.color.x)), std::sqrt(sat(mt.color.y)), std::sqrt(sat(mt.color.z))}; // the shader squares it
        x.rough = clampf(mt.rough, .08f, 1);
        x.metal = sat(mt.metal);
        x.emis = mt.emis;
        const float lay = mt.image >= 0 ? (float)layer[(size_t)mt.image] : 0;
        map.assign(me.v.size(), ~0u);
        for (uint32_t i : me.i) {
            int q = pc[of[k][i]].part;
            MeshData& o = part[q];
            if (map[i] == ~0u) {
                map[i] = (uint32_t)o.v.size();
                Vec3 p = me.v[i].p, n = me.v[i].n;
                if (q == STEER)
                    p = p - head;
                else if (q == LOWER)
                    p = p - tgt[0];
                else if (q == WHEEL_F || q == WHEEL_R) {
                    int w = q - WHEEL_F;
                    float s = bike.spec.wheel[w].radius / rad[w];
                    p = p - tgt[w];
                    p.y *= s;
                    p.z *= s;
                } else if (q == SWING) {
                    p = mulT(sw, p - piv);
                    n = mulT(sw, n);
                }
                auto b = [](float g) { return (int8_t)std::lround(clampf(g, -1, 1) * 127); };
                auto u = [](float g) { return (uint8_t)std::lround(sat(g) * 255); };
                Vtx t{};
                t.p = p;
                t.n[0] = b(n.x);
                t.n[1] = b(n.y);
                t.n[2] = b(n.z);
                t.c[0] = u(x.c.x);
                t.c[1] = u(x.c.y);
                t.c[2] = u(x.c.z);
                t.c[3] = 255;
                t.m[0] = u(x.rough);
                t.m[1] = u(x.metal);
                t.m[2] = u(x.emis);
                o.v.push_back(t);
                o.uv.push_back({me.v[i].u, me.v[i].v, lay > 0 ? lay + (mt.cut ? .25f : 0.f) : 0.f});
            }
            o.i.push_back(map[i]);
        }
    }
    size_t n[6];
    MeshData* dst[6] = {&m.chassis, &m.steer, &m.lower, &m.wheel[0], &m.wheel[1], &m.swing};
    for (int i = 0; i < 6; i++) {
        n[i] = part[i].i.size() / 3;
        *dst[i] = std::move(part[i]);
    }
    m.tex = tex->layers ? tex : nullptr;
    logf("mod %s: %zu tris (chassis %zu, steering %zu+%zu, wheels %zu/%zu, swingarm %zu), %d pictures", bike.spec.id.c_str(), f.tris(), n[0],
         n[1], n[2], n[3], n[4], n[5], tex->layers);
    return true;
}
} // namespace tl
