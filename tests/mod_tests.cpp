// Imported motorcycles: model reader, picture decoder, splitting into moving parts, the mods folder, damaged files.
// "mod_tests decode <picture> <out.raw>" writes RGBA pixels, "mod_tests make <file.glb>" writes the test bike.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <random>
#include <string>
#include "core/model_file.h"
#include "core/util.h"
#include "game/sim_mods.h"
using namespace tl;
static int gFail = 0, gRun = 0;
#define CHECK(c)                                                                                                                 \
    do {                                                                                                                         \
        gRun++;                                                                                                                  \
        if (!(c)) {                                                                                                              \
            gFail++;                                                                                                             \
            printf("  FAIL mods:%d %s\n", __LINE__, #c);                                                                         \
        }                                                                                                                        \
    } while (0)

// A 2 x 2 PNG (red, green / blue, white) with a stored deflate block.
static std::string png2() {
    std::string raw("\0\xff\0\0\0\xff\0\0\0\0\xff\xff\xff\xff", 14), z("\x78\x01\x01\x0e\0\xf1\xff", 7);
    z += raw + std::string(4, 0);
    auto be = [](uint32_t v) {
        return std::string{(char)(v >> 24), (char)(v >> 16), (char)(v >> 8), (char)v};
    };
    auto chunk = [&](const char* id, const std::string& d) {
        return be((uint32_t)d.size()) + id + d + std::string(4, 0);
    };
    return "\x89PNG\r\n\x1a\n" + chunk("IHDR", be(2) + be(2) + std::string("\x08\x02\0\0\0", 5)) + chunk("IDAT", z) + chunk("IEND", "");
}

struct Glb {
    std::string bin, nodes, meshes, acc, views;
    int n = 0;

    void part(const char* name, const std::vector<Vec3>& p, const std::vector<uint32_t>& ix, int mat) {
        auto view = [&](const void* d, size_t len) {
            views += (views.empty() ? "" : ",") + std::string("{\"buffer\":0,\"byteOffset\":") + std::to_string(bin.size()) +
                     ",\"byteLength\":" + std::to_string(len) + "}";
            bin.append((const char*)d, len);
        };
        std::vector<float> uv;
        for (auto& v : p) {
            uv.push_back(v.x);
            uv.push_back(v.y);
        }
        view(p.data(), p.size() * 12);
        view(uv.data(), uv.size() * 4);
        view(ix.data(), ix.size() * 4);
        std::string k = std::to_string(n * 3), k1 = std::to_string(n * 3 + 1), k2 = std::to_string(n * 3 + 2);
        std::string cnt = std::to_string(p.size()), sep = n ? "," : "";
        acc += sep + "{\"bufferView\":" + k + ",\"componentType\":5126,\"count\":" + cnt + ",\"type\":\"VEC3\"},{\"bufferView\":" + k1 +
               ",\"componentType\":5126,\"count\":" + cnt + ",\"type\":\"VEC2\"},{\"bufferView\":" + k2 +
               ",\"componentType\":5125,\"count\":" + std::to_string(ix.size()) + ",\"type\":\"SCALAR\"}";
        meshes += sep + "{\"primitives\":[{\"attributes\":{\"POSITION\":" + k + ",\"TEXCOORD_0\":" + k1 + "},\"indices\":" + k2 +
                  ",\"material\":" + std::to_string(mat) + "}]}";
        nodes += sep + "{\"name\":\"" + name + "\",\"mesh\":" + std::to_string(n) + "}";
        n++;
    }

    void tube(const char* name, Vec3 a, Vec3 b, float r, int mat, int seg = 20) {
        Mat3 m = basisZ(b - a, std::fabs(normalize(b - a).y) > .9f ? Vec3{0, 0, 1} : Vec3{0, 1, 0});
        std::vector<Vec3> p;
        std::vector<uint32_t> ix;
        for (int e = 0; e < 2; e++)
            for (int i = 0; i < seg; i++) {
                float t = 2 * PI * i / seg;
                p.push_back((e ? b : a) + (m.x * std::cos(t) + m.y * std::sin(t)) * r);
            }
        p.push_back(a);
        p.push_back(b);
        uint32_t s = (uint32_t)seg;
        for (uint32_t i = 0; i < s; i++) {
            uint32_t j = (i + 1) % s;
            for (uint32_t q : {i, j, i + s, j, j + s, i + s, 2 * s, j, i, 2 * s + 1, i + s, j + s})
                ix.push_back(q);
        }
        part(name, p, ix, mat);
    }

    std::string file() {
        std::string pic = png2();
        size_t at = bin.size();
        bin += pic;
        while (bin.size() % 4)
            bin += '\0';
        std::string j = "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,\"scenes\":[{\"nodes\":[";
        for (int i = 0; i < n; i++)
            j += (i ? "," : "") + std::to_string(i);
        j += "]}],\"nodes\":[" + nodes + "],\"meshes\":[" + meshes + "],\"accessors\":[" + acc + "],\"bufferViews\":[" + views +
             ",{\"buffer\":0,\"byteOffset\":" + std::to_string(at) + ",\"byteLength\":" + std::to_string(pic.size()) +
             "}],\"images\":[{\"bufferView\":" + std::to_string(n * 3) +
             ",\"mimeType\":\"image/png\"}],\"textures\":[{\"source\":0}],\"materials\":["
             "{\"pbrMetallicRoughness\":{\"baseColorFactor\":[0.03,0.03,0.03,1],\"metallicFactor\":0}},"
             "{\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":0},\"metallicFactor\":0,\"roughnessFactor\":0.4}},"
             "{\"pbrMetallicRoughness\":{\"baseColorFactor\":[0.6,0.6,0.62,1],\"metallicFactor\":1,\"roughnessFactor\":0.3}}],"
             "\"buffers\":[{\"byteLength\":" +
             std::to_string(bin.size()) + "}]}";
        while (j.size() % 4)
            j += ' ';
        auto le = [](size_t v) {
            uint32_t x = (uint32_t)v;
            return std::string((const char*)&x, 4);
        };
        return "glTF" + le(2) + le(28 + j.size() + bin.size()) + le(j.size()) + "JSON" + j + le(bin.size()) + std::string("BIN\0", 4) + bin;
    }
};

// k: size of the model, flip: rear end first
static std::string bikeGlb(float k, bool flip, bool names = false) {
    Glb g;
    auto V = [&](float x, float y, float z) {
        return Vec3{x, y, flip ? -z : z} * k;
    };
    const float R = .345f;
    g.tube(names ? "wheel_front" : "a", V(-.045f, R, .74f), V(.045f, R, .74f), R * k, 0, 48);
    g.tube(names ? "wheel_rear" : "b", V(-.06f, R, -.74f), V(.06f, R, -.74f), R * k, 0, 48);
    for (int w = 0; w < 2; w++) {
        const float z = w ? -.74f : .74f;
        for (int i = 0; i < 8; i++) { // tread knobs and disc bolts
            float c = std::cos(i * PI / 4), s = std::sin(i * PI / 4);
            g.tube("k", V(.02f, R + s * R * .97f, z + c * R * .97f), V(.03f, R + s * R * .97f, z + c * R * .97f), .006f * k, 0, 6);
            g.tube("k", V(.07f, R + s * .1f, z + c * .1f), V(.075f, R + s * .1f, z + c * .1f), .005f * k, 0, 6);
        }
        g.tube("k", V(.08f, R + .02f, z - .12f), V(.10f, R + .02f, z - .12f), .03f * k, 2, 8); // brake caliper stays
    }
    g.tube("c", V(.11f, R + .02f, .76f), V(.11f, .93f, .50f), .03f * k, 2);
    g.tube("d", V(-.11f, R + .02f, .76f), V(-.11f, .93f, .50f), .03f * k, 2);
    g.tube("e", V(-.41f, 1.13f, .40f), V(.41f, 1.13f, .40f), .015f * k, 0);
    g.tube("f", V(.09f, .44f, -.20f), V(.09f, R, -.74f), .03f * k, 2);
    g.tube("g", V(0, .85f, .28f), V(0, .93f, -.80f), .10f * k, 1);
    g.tube("h", V(0, .30f, .10f), V(0, .70f, .05f), .14f * k, 2);
    return g.file();
}

static void put(const std::string& p, const std::string& d) { CHECK(writeFile(p, d.data(), d.size())); }

int main(int argc, char** argv) {
    if (argc == 4 && !strcmp(argv[1], "decode")) {
        std::string f;
        Image i;
        if (!readFile(argv[2], f) || !decodeImage(f, i))
            return 1;
        printf("%d %d\n", i.w, i.h);
        return writeFile(argv[3], i.px.data(), i.px.size()) ? 0 : 1;
    }
    if (argc == 3 && !strcmp(argv[1], "make")) {
        std::string f = bikeGlb(1, false);
        return writeFile(argv[2], f.data(), f.size()) ? 0 : 1;
    }
    const std::string dir = userDir() + "/modtest_" + std::to_string(std::random_device{}()), mods = dir + "/mods";
    makeDirs(mods);
    Image im;
    CHECK(decodeImage(png2(), im) && im.w == 2 && im.h == 2);
    CHECK(im.px == std::vector<uint8_t>({255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255}));
    auto bikes = loadBikes(dataDir());
    CHECK(!bikes.empty());
    const std::string pack = "/KTM_450_test";
    std::string err;
    for (int c = 0; c < 6; c++) { // any size, either direction, with and without helpful names
        put(mods + pack + ".glb", bikeGlb(c % 3 == 0 ? 1.f : c % 3 == 1 ? 100.f : .01f, c >= 3, c % 2));
        auto l = scanMods(mods);
        CHECK(l.size() == 1 && l[0].ok);
        const BikeSpec* s = nullptr;
        auto all = loadBikes(dataDir(), {mods});
        for (auto& b : all)
            if (b.id == "mod_ktm_450_test")
                s = &b;
        CHECK(all.size() == bikes.size() + 1 && s && !s->modelFile.empty() && s->brand == "Mods");
        if (!s)
            continue;
        for (auto& b : bikes)
            if (b.id == "mx450f")
                CHECK(b.mass == s->mass && b.gears == s->gears && b.curveNm == s->curveNm);
        Bike b;
        b.init(*s);
        BikeModel m;
        m.swingPivot = {0, .44f - s->cgHeight, -s->wheelbase * s->frontWeight + .37f * s->wheelbase};
        CHECK(applyModel(b, m, err));
        CHECK(m.wheel[0].i.size() == (48 + 16 * 6) * 12 && m.wheel[1].i.size() == (48 + 16 * 6) * 12);
        CHECK(m.lower.i.size() + m.steer.i.size() == (3 * 20 + 8) * 12);
        CHECK(m.swing.i.size() == (20 + 8) * 12);
        CHECK(m.chassis.i.size() == 2 * 20 * 12);
        CHECK(m.tex && m.tex->layers == 1 && m.tex->px.size() == (size_t)m.tex->size * m.tex->size * 4);
        for (int w = 0; w < 2; w++) {
            float r = 0;
            for (auto& v : m.wheel[w].v)
                r = std::max(r, std::hypot(v.p.y, v.p.z));
            CHECK(std::fabs(r - s->wheel[w].radius) < .004f);
        }
        float top = -9, zTop = 0;
        for (auto& v : m.steer.v)
            if (v.p.y > top) {
                top = v.p.y;
                zTop = std::fabs(v.p.x);
            }
        CHECK(top > .1f && zTop > .2f); // the handlebar turns with the fork
        for (auto& v : m.chassis.v)
            CHECK(std::isfinite(v.p.x + v.p.y + v.p.z));
    }
    { // edits by the player survive a second scan
        Ini i;
        const std::string p = mods + pack + "/bikes/mod_ktm_450_test.ini";
        CHECK(i.load(p) && i.str("bike.base") == "mx450f");
        i.set("bike.base", std::string("sb1000"));
        i.save(p);
        scanMods(mods);
        Ini j;
        CHECK(j.load(p) && j.str("bike.base") == "sb1000");
    }
    { // OBJ with material, negative indices, missing normals
        put(dir + "/t.mtl", "newmtl a\nKd 1 0 0\nmap_Kd t.png\n");
        put(dir + "/t.png", png2());
        put(dir + "/t.obj", "mtllib t.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nv 1 1 0\nvt 0 0\nusemtl a\nf 1/1 2/1 3/1\nf -3 -1 -2\nf 1 2 99\nf 1//5 2 3\n");
        ModelFile f;
        CHECK(loadModel(dir + "/t.obj", f, err) && f.tris() == 3 && f.image.size() == 1 && f.mesh[0].mat == 0);
        CHECK(!f.mesh.empty() && f.mesh[0].v[0].n.z > .99f);
        put(dir + "/u.obj", "mtllib ../../secret.mtl\nv 0 0 0\n");
        CHECK(!loadModel(dir + "/u.obj", f, err));
    }
    { // locked and useless files are named, never crash
        put(mods + "/MX1OEM_x.pkz", std::string(4000, '\x5a'));
        put(mods + "/kaputt.zip", "PK\5\6nope");
        makeDirs(mods + "/leer");
        int bad = 0;
        for (auto& e : scanMods(mods))
            bad += !e.ok && !e.note.empty();
        CHECK(bad == 3);
        std::string note;
        CHECK(!addMod(mods, dir + "/x.pkz", note) && note.find("MX") == 0);
        CHECK(!addMod(mods, dir + "/x.exe", note));
        CHECK(!addMod(mods, dir + "/missing.glb", note));
    }
    { // damaged files: random bytes, cut ends
        const std::string good = bikeGlb(1, false), pic = png2();
        uint32_t r = 12345;
        auto rnd = [&] {
            r ^= r << 13;
            r ^= r >> 17;
            return r ^= r << 5;
        };
        int fine = 0;
        for (int k = 0; k < 400; k++) {
            std::string f = good;
            for (uint32_t i = 0, n = 1 + rnd() % 6; i < n; i++)
                f[rnd() % (k % 2 ? 5000 : f.size())] = (char)rnd();
            if (k % 5 == 0)
                f.resize(rnd() % f.size());
            writeFile(dir + "/f.glb", f.data(), f.size());
            ModelFile m;
            fine += loadModel(dir + "/f.glb", m, err);
        }
        CHECK(fine > 0 && fine < 400);
        std::string jpg;
        readFile(dataDir() + "/../docs/images/garage.jpg", jpg); // absent in a release folder
        for (const std::string* src : {&pic, (const std::string*)&jpg})
            for (int k = 0; k < (src == &pic ? 2000 : 25) && !src->empty(); k++) {
                std::string f = *src;
                for (uint32_t i = 0, n = 1 + rnd() % 4; i < n; i++)
                    f[rnd() % (k % 2 ? std::min<size_t>(700, f.size()) : f.size())] = (char)rnd();
                Image t;
                if (decodeImage(f, t))
                    CHECK(t.px.size() == (size_t)t.w * t.h * 4);
            }
    }
    std::error_code ec;
    std::filesystem::remove_all(std::filesystem::u8path(dir), ec); // own folder of this run
    printf("%d checks, %d failed\n", gRun, gFail);
    return gFail != 0;
}
