#include "mesh.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>
#include "world/world.h"

namespace tl {
static const Mat RUBBER{{.17f, .17f, .175f}, .88f}, BLACK{{.2f, .2f, .21f}, .55f}, MATTE{{.26f, .26f, .27f}, .8f},
    STEEL{{.75f, .76f, .78f}, .32f, 1}, ALU{{.86f, .87f, .88f}, .38f, 1}, DARKMET{{.42f, .42f, .44f}, .42f, 1},
    CAST{{.50f, .50f, .52f}, .55f, .8f}, CHROME{{.93f, .93f, .94f}, .12f, 1}, TITAN{{.72f, .66f, .60f}, .3f, 1},
    GOLD{{.90f, .70f, .34f}, .3f, 1}, SEATM{{.21f, .21f, .22f}, .82f}, GLASS{{.10f, .11f, .13f}, .06f},
    LAMP{{1, .96f, .88f}, .15f, 0, 1, 4}, TAILL{{.95f, .08f, .06f}, .25f, 0, .55f}, PLATE{{.96f, .96f, .95f}, .45f},
    INK{{.12f, .12f, .13f}, .5f}, ORANGE{{.95f, .55f, .12f}, .3f};

static uint8_t u8(float v) { return (uint8_t)std::lround(sat(v) * 255); }

static Mat paint(int slot, float rough = .28f) {
    Mat m;
    m.slot = slot;
    m.rough = rough;
    return m;
}

static MeshData buildWheel(const BikeSpec& s, int w) {
    MeshData m;
    const WheelSpec& q = s.wheel[w];
    float R = q.radius,
          rim = std::max(.20f, R - (s.tyre == Tyre::Knobby || s.tyre == Tyre::Trial ? .078f
                                    : s.category == Category::Adventure             ? .075f
                                                                                    : .062f)),
          hw = q.width * .5f;
    bool knob = s.tyre == Tyre::Knobby || s.tyre == Tyre::Trial,
         wire = knob || s.category == Category::Adventure || s.category == Category::Supermoto;
    Vec3 X{1, 0, 0};
    std::vector<Vec2> t;
    const int N = 14;
    float bead = std::min(hw, q.crown * 1.02f);
    for (int i = 0; i <= N; i++) {
        float a = -PI * .5f + PI * i / N, prof = std::cos(a);
        float rr = rim + (R - (knob ? .012f : 0) - rim) * (.12f + .88f * std::pow(std::max(prof, 0.f), .62f));
        t.push_back({rr, -std::sin(a) * (bead * (.80f + .2f * prof)) * -1.f});
    }
    std::reverse(t.begin(), t.end());
    m.lathe({}, X, t, RUBBER, 64);
    if (knob) {
        int n = s.tyre == Tyre::Trial ? 54 : 44;
        float kh = s.tyre == Tyre::Trial ? .006f : .0135f;
        for (int i = 0; i < n; i++)
            for (int k = 0; k < 5; k++) {
                if (s.tyre != Tyre::Trial && ((i + k) & 1))
                    continue;
                float a = (i + .5f * (k & 1)) * 2 * PI / n, u = (k - 2) / 2.f, cr = u * 58 * DEG;
                float rad = R - .012f - q.crown * (1 - std::cos(cr)) * .8f, x = std::sin(cr) * bead * .98f;
                Vec3 rd{0, std::cos(a), std::sin(a)}, out = normalize(rd * std::cos(cr * .85f) + X * std::sin(cr * .85f));
                Mat3 b;
                b.y = out;
                b.z = cross(X, rd);
                b.x = cross(b.y, b.z);
                Mat km = RUBBER;
                km.c = {.21f, .21f, .215f};
                m.box(b, rd * rad + X * x + out * (kh * .5f), {bead * .20f, kh, PI * R / n * .56f}, km, .0025f);
            }
    } else
        for (int i = 0; i < 26; i++)
            for (int sd = -1; sd <= 1; sd += 2) {
                if (s.tyre == Tyre::Slick)
                    break;
                float a = i * 2 * PI / 26;
                for (int k = 0; k < 3; k++) {
                    float cr = (18 + k * 16) * DEG * sd, aa = a + k * .05f;
                    Vec3 rd{0, std::cos(aa), std::sin(aa)};
                    Mat gm = RUBBER;
                    gm.c = {.08f, .08f, .08f};
                    Mat3 b;
                    b.y = normalize(rd * std::cos(cr) + X * std::sin(cr));
                    b.z = cross(X, rd);
                    b.x = cross(b.y, b.z);
                    m.box(b,
                          rd * (R + .0006f - (R - rim) * .88f * (1 - std::pow(std::cos(cr), .62f))) +
                              X * (std::sin(cr) * bead * .96f),
                          {bead * .13f, .0012f, .004f}, gm);
                }
            }
    Mat rm = wire ? (s.category == Category::Motocross || s.category == Category::Supermoto || (s.category == Category::Enduro && s.year >= 2012) ? BLACK : ALU)
                  : (s.category == Category::Superbike ? paint(3, .35f) : DARKMET);
    if (wire)
        rm.metal = .7f;
    float rw = hw * .62f;
    m.lathe({}, X,
            {{rim + .012f, -rw},
             {rim + .006f, -rw * .92f},
             {rim - .010f, -rw * .55f},
             {rim - .016f, 0},
             {rim - .010f, rw * .55f},
             {rim + .006f, rw * .92f},
             {rim + .012f, rw},
             {rim + .004f, 0}},
            rm, 56, true);
    float hub = wire ? .030f : .042f, hx = w ? .075f : .055f;
    m.cyl({-hx, 0, 0}, {hx, 0, 0}, hub, hub, wire ? paint(1, .35f) : rm, 20);
    m.cyl({-hx - .03f, 0, 0}, {hx + .03f, 0, 0}, .012f, .012f, STEEL, 12);
    if (wire)
        for (int i = 0; i < 36; i++) {
            float a = i * 2 * PI / 36, b = a + ((i & 2) ? .42f : -.42f), x = (i & 1) ? hx * .8f : -hx * .8f;
            m.cyl({x, std::cos(b) * hub, std::sin(b) * hub}, {x * .1f, std::cos(a) * (rim - .012f), std::sin(a) * (rim - .012f)},
                  .0019f, .0019f, STEEL, 4, false);
        }
    else {
        int n = s.category == Category::Superbike ? 7 : 5;
        for (int i = 0; i < n; i++)
            for (int k = -1; k <= 1; k += 2) {
                float a = i * 2 * PI / n, a2 = a + k * .15f;
                Vec3 p0{0, std::cos(a) * hub * .8f, std::sin(a) * hub * .8f},
                    p1{0, std::cos(a2) * (rim - .008f), std::sin(a2) * (rim - .008f)};
                Mat3 b = basisZ(p1 - p0, X);
                m.box(b, (p0 + p1) * .5f, {.0085f, hw * .26f, length(p1 - p0) * .5f}, rm, .003f);
            }
    }
    auto disc = [&](float x, float r) {
        Mat d = STEEL;
        d.rough = .28f;
        m.lathe({x, 0, 0}, X, {{r, -.0025f}, {r, .0025f}, {r * .72f, .0025f}, {r * .72f, -.0025f}}, d, 48, true);
        for (int i = 0; i < 6; i++) {
            float a = i * PI / 3;
            m.cyl({x, std::cos(a) * hub, std::sin(a) * hub}, {x, std::cos(a + .25f) * r * .74f, std::sin(a + .25f) * r * .74f},
                  .006f, .005f, BLACK, 6, false);
        }
        for (int i = 0; i < 24; i++) {
            float a = i * 2 * PI / 24, r2 = r * ((i & 1) ? .80f : .92f);
            m.cyl({x - .0032f, std::cos(a) * r2, std::sin(a) * r2}, {x + .0032f, std::cos(a) * r2, std::sin(a) * r2}, .005f,
                  .005f, BLACK, 6);
        }
    };
    bool twin = !(knob || s.category == Category::Supermoto);
    if (w == 0) {
        float r = twin ? .160f : s.category == Category::Supermoto ? .155f : s.category == Category::Trial ? .092f : .130f;
        disc(hx + .018f, r);
        if (twin)
            disc(-hx - .018f, r);
    } else {
        disc(-hx - .012f, s.category == Category::Trial ? .080f : .110f);
        Mat sp = GOLD;
        sp.rough = .4f;
        m.lathe({hx + .016f, 0, 0}, X, {{.105f, -.003f}, {.105f, .003f}, {.078f, .003f}, {.078f, -.003f}}, sp, 44, true);
        for (int i = 0; i < 44; i++) {
            float a = i * 2 * PI / 44;
            m.box(basisZ(Vec3{0, std::cos(a), std::sin(a)}, X), Vec3{hx + .016f, std::cos(a) * .107f, std::sin(a) * .107f},
                  {.0035f, .0028f, .004f}, sp);
        }
        for (int i = 0; i < 6; i++) {
            float a = i * PI / 3;
            m.cyl({hx + .016f, std::cos(a) * hub, std::sin(a) * hub}, {hx + .016f, std::cos(a) * .08f, std::sin(a) * .08f}, .007f,
                  .006f, sp, 6, false);
        }
    }
    return m;
}

// A moulded plastic part: closed outline in side view (t = along the wheelbase, y = height), domed outwards, with a rolled edge.
// `x` gives the distance from the centre line at a point of the outline.
struct PanelPt {
    float z, y;
};

using PanelX = std::function<float(float, float)>;

static PanelX panel(MeshData& m, const std::vector<PanelPt>& o, int side, const PanelX& x, float dome, const Mat& mt) {
    const int K = (int)o.size(), S = K * 8;
    std::vector<PanelPt> c((size_t)S);
    PanelPt mid{0, 0};
    for (int i = 0; i < S; i++) { // rounded corners: cubic B-spline blended towards the given points
        const PanelPt &a = o[(size_t)((i / 8 + K - 1) % K)], &b = o[(size_t)(i / 8)], &d = o[(size_t)((i / 8 + 1) % K)],
                      &e = o[(size_t)((i / 8 + 2) % K)];
        const float t = (i % 8) / 8.f, t2 = t * t, t3 = t2 * t;
        const float w0 = (1 - 3 * t + 3 * t2 - t3) / 6, w1 = (4 - 6 * t2 + 3 * t3) / 6, w2 = (1 + 3 * t + 3 * t2 - 3 * t3) / 6, w3 = t3 / 6;
        const float bz = a.z * w0 + b.z * w1 + d.z * w2 + e.z * w3, by = a.y * w0 + b.y * w1 + d.y * w2 + e.y * w3;
        c[(size_t)i] = {lerpf(lerpf(b.z, d.z, t), bz, .55f), lerpf(lerpf(b.y, d.y, t), by, .55f)};
        mid.z += c[(size_t)i].z / S;
        mid.y += c[(size_t)i].y / S;
    }
    static constexpr int RINGS = 9;
    static const float ring[RINGS][2] = {{.985f, -.010f}, {1.f, -.003f}, {.985f, .002f}, {.93f, .20f}, {.82f, .46f}, {.66f, .70f}, {.46f, .87f}, {.24f, .97f}, {.004f, 1.f}};
    std::vector<Vec3> p;
    for (auto& g : ring)
        for (int i = 0; i < S; i++) {
            const PanelPt& q = c[(size_t)i];
            const float z = lerpf(mid.z, q.z, g[0]), y = lerpf(mid.y, q.y, g[0]), h = g[1] < .01f ? g[1] : .002f + g[1] * dome;
            p.push_back({side * (x(z, y) + h), y, z});
        }
    // orientation of the outline decides which way round the grid faces outwards
    float area = 0;
    for (int i = 0; i < S; i++)
        area += c[(size_t)i].z * c[(size_t)((i + 1) % S)].y - c[(size_t)((i + 1) % S)].z * c[(size_t)i].y;
    m.grid(p, RINGS, S, true, true, [&](int, int) { return mt; }, (area > 0) == (side > 0));
    return [c, mid, x, dome](float z, float y) { // distance from the centre line on the finished surface
        const float a = std::atan2(y - mid.y, z - mid.z), d = std::hypot(y - mid.y, z - mid.z);
        float edge = 1e9f; // outline in this direction
        for (size_t i = 0; i < c.size(); i++) {
            const PanelPt &p0 = c[i], &p1 = c[(i + 1) % c.size()];
            const float dx = std::cos(a), dy = std::sin(a), ex = p1.z - p0.z, ey = p1.y - p0.y, den = dx * ey - dy * ex;
            if (std::fabs(den) < 1e-9f)
                continue;
            const float t = ((p0.z - mid.z) * ey - (p0.y - mid.y) * ex) / den, u = ((p0.z - mid.z) * dy - (p0.y - mid.y) * dx) / den;
            if (t > 0 && u >= 0 && u <= 1)
                edge = std::min(edge, t);
        }
        const float g = sat(d / edge);
        float h = 0;
        for (int i = 2; i + 1 < RINGS; i++)
            if (g <= ring[i][0] && g >= ring[i + 1][0])
                h = lerpf(ring[i][1], ring[i + 1][1], (ring[i][0] - g) / (ring[i][0] - ring[i + 1][0]));
        if (g < ring[RINGS - 1][0])
            h = 1;
        return x(z, y) + .002f + h * dome;
    };
}

// Water-cooled single for the dirt bikes: cast cases, bolted covers, cylinder with studs, and what a two- or four-stroke wears on top.
// ec = crankcase centre, cb = cylinder foot, cd = cylinder axis, h = cylinder height, rad = lower end of the radiators (one side, +x)
static void dirtEngine(MeshData& c, Vec3 ec, Vec3 cb, Vec3 cd, float h, bool two, Vec3 radTop, Vec3 radLow) {
    Mat cast = CAST, dark = DARKMET, alu = ALU, cover = two ? BLACK : DARKMET;
    cast.c = {.60f, .60f, .61f};
    cast.rough = .62f;
    alu.rough = .45f;
    cover.rough = .42f;
    const Mat3 cy = basisZ(cd, {1, 0, 0}); // x = across the bike, z = up the cylinder
    auto bolt = [&](Vec3 p, float k, float r = .0055f) { // hexagon head with a washer, pointing sideways
        c.cyl(p, p + Vec3{k * .0015f, 0, 0}, r * 1.45f, r * 1.45f, alu, 10);
        c.cyl(p + Vec3{k * .0015f, 0, 0}, p + Vec3{k * .0065f, 0, 0}, r, r * .92f, STEEL, 6);
    };
    auto ring = [&](Vec3 p, float k, float r, int n, float turn = 0) {
        for (int i = 0; i < n; i++) {
            const float a = turn + i * 2 * PI / n;
            bolt(p + Vec3{0, std::sin(a) * r, std::cos(a) * r}, k);
        }
    };
    // cases: two halves with a joint in the middle, outline of crank, clutch and gearbox
    const std::vector<PanelPt> shape{{ec.z + .165f, ec.y - .015f}, {ec.z + .150f, ec.y + .060f}, {ec.z + .095f, ec.y + .095f}, {ec.z + .005f, ec.y + .092f},
                                     {ec.z - .090f, ec.y + .080f}, {ec.z - .185f, ec.y + .055f}, {ec.z - .205f, ec.y - .010f}, {ec.z - .150f, ec.y - .065f},
                                     {ec.z - .030f, ec.y - .105f}, {ec.z + .095f, ec.y - .105f}, {ec.z + .150f, ec.y - .070f}};
    c.loft({{ec.z - .19f, ec.y + .015f, .070f, .055f, 4}, {ec.z - .08f, ec.y + .000f, .078f, .088f, 4}, {ec.z + .08f, ec.y - .006f, .078f, .096f, 4}, {ec.z + .155f, ec.y - .006f, .070f, .060f, 4}},
           cast, 20);
    for (int k = -1; k <= 1; k += 2) {
        panel(c, shape, k, [](float, float) { return .072f; }, .018f, cast);
        for (auto& q : {PanelPt{.148f, .040f}, PanelPt{.128f, -.078f}, PanelPt{-.020f, -.092f}, PanelPt{-.140f, -.050f}, PanelPt{-.188f, .020f}, PanelPt{-.090f, .068f}})
            bolt(ec + Vec3{k * .076f, q.y, q.z}, (float)k, .005f);
        for (int i = 0; i < 5; i++) // stiffening ribs from the cylinder foot down to the crank
            c.box(ec + Vec3{k * .088f, .068f - .004f * std::abs(i - 2), .010f + i * .024f}, {.006f, .024f, .0022f}, cast, .001f);
    }
    // right (-x): clutch cover with raised rim, water pump, kick shaft
    const Vec3 cl = ec + Vec3{0, -.004f, -.030f}, pump = ec + Vec3{0, -.050f, .092f};
    c.cyl(cl + Vec3{-.080f, 0, 0}, cl + Vec3{-.112f, 0, 0}, .088f, .084f, cast, 40);
    c.cyl(cl + Vec3{-.112f, 0, 0}, cl + Vec3{-.124f, 0, 0}, .072f, .069f, cover, 40);
    c.cyl(cl + Vec3{-.124f, 0, 0}, cl + Vec3{-.128f, 0, 0}, .060f, .052f, cover, 40);
    c.cyl(cl + Vec3{-.128f, 0, 0}, cl + Vec3{-.131f, 0, 0}, .024f, .022f, dark, 28);
    for (int i = 0; i < 6; i++) { // spokes pressed into the lid
        const float a = i * PI / 3 + .3f;
        c.box(basisZ(Vec3{0, std::sin(a), std::cos(a)}, {1, 0, 0}), cl + Vec3{-.1275f, std::sin(a) * .038f, std::cos(a) * .038f}, {.0022f, .0035f, .014f}, dark, .001f);
    }
    ring(cl + Vec3{-.112f, 0, 0}, -1, .0785f, 8, .2f);
    c.cyl(pump + Vec3{-.080f, 0, 0}, pump + Vec3{-.108f, 0, 0}, .040f, .036f, cast, 28);
    c.cyl(pump + Vec3{-.108f, 0, 0}, pump + Vec3{-.116f, 0, 0}, .024f, .020f, cast, 24);
    ring(pump + Vec3{-.107f, 0, 0}, -1, .031f, 4, .6f);
    c.tube({pump + Vec3{-.110f, .010f, .012f}, pump + Vec3{-.112f, .050f, .060f}, Vec3{-radLow.x, radLow.y - .03f, radLow.z - .02f}, Vec3{-radLow.x, radLow.y + .012f, radLow.z}},
           .0115f, BLACK, 12); // cold water in
    // left (+x): ignition cover, chain sprocket guard with slots, gear shaft, starter motor
    const Vec3 ig = ec + Vec3{0, -.008f, .062f}, sg = ec + Vec3{0, .012f, -.130f};
    c.cyl(ig + Vec3{.080f, 0, 0}, ig + Vec3{.108f, 0, 0}, .074f, .069f, cast, 36);
    c.cyl(ig + Vec3{.108f, 0, 0}, ig + Vec3{.118f, 0, 0}, .056f, .050f, cover, 36);
    c.cyl(ig + Vec3{.118f, 0, 0}, ig + Vec3{.120f, 0, 0}, .034f, .031f, dark, 28);
    ring(ig + Vec3{.107f, 0, 0}, 1, .063f, 6, .4f);
    panel(c, {{sg.z + .058f, sg.y + .040f}, {sg.z + .010f, sg.y + .056f}, {sg.z - .050f, sg.y + .038f}, {sg.z - .058f, sg.y - .016f}, {sg.z - .012f, sg.y - .050f}, {sg.z + .050f, sg.y - .036f}}, 1,
          [](float, float) { return .094f; }, .012f, BLACK);
    for (int i = 0; i < 4; i++)
        c.box(toMat3(axisAngle({1, 0, 0}, .5f)), sg + Vec3{.1055f, .002f, -.030f + i * .019f}, {.0015f, .020f - .003f * std::abs(i - 1), .0032f}, dark, .001f);
    c.cyl(ec + Vec3{.045f, .088f, -.060f}, ec + Vec3{-.060f, .088f, -.060f}, .026f, .026f, dark, 22); // starter behind the cylinder
    c.cyl(ec + Vec3{.045f, .088f, -.060f}, ec + Vec3{.056f, .088f, -.060f}, .029f, .024f, cast, 22);
    // cylinder: foot flange with nuts, jacket, dark gasket lines
    auto up = [&](float t) { return cb + cd * (h * t); };
    c.box(cy, up(.045f), {.066f, .070f, h * .035f}, cast, .010f);
    c.box(cy, up(.085f), {.062f, .066f, .0012f}, dark);
    c.box(cy, up(.30f), {.057f, .061f, h * .215f}, cast, .024f);
    for (float t : {.17f, .30f, .43f}) // cast webs around the water jacket
        c.box(cy, up(t), {.0605f, .0645f, .0028f}, cast, .002f);
    for (int k = -1; k <= 1; k += 2)
        for (int q = -1; q <= 1; q += 2) {
            const Vec3 e = cy.x * (k * .056f) + cy.y * (q * .059f);
            c.cyl(up(.08f) + e, up(.125f) + e, .0075f, .0075f, STEEL, 6);
        }
    const Vec3 fwd = cy.y.z > 0 ? cy.y : cy.y * -1.f;
    if (two) {
        // exhaust valve housing, exhaust flange, domed head, plug
        c.box(cy, up(.43f) + fwd * .046f, {.050f, .030f, .024f}, cast, .008f);
        for (int k = -1; k <= 1; k += 2) {
            c.cyl(up(.43f) + fwd * .046f + Vec3{k * .050f, 0, 0}, up(.43f) + fwd * .046f + Vec3{k * .060f, 0, 0}, .019f, .017f, cover, 22);
            bolt(up(.43f) + fwd * .046f + Vec3{k * .060f, 0, 0}, (float)k, .0045f);
        }
        c.box(cy, up(.525f), {.062f, .066f, .0014f}, dark);
        c.cyl(up(.53f), up(.60f), .064f, .062f, cast, 36);
        c.cyl(up(.60f), up(.66f), .062f, .040f, cast, 36);
        for (int i = 0; i < 6; i++) {
            const float a = i * PI / 3 + .5f;
            const Vec3 e = cy.x * (std::cos(a) * .053f) + cy.y * (std::sin(a) * .053f);
            c.cyl(up(.585f) + e, up(.645f) + e, .0068f, .0062f, STEEL, 6);
        }
        c.cyl(up(.65f), up(.70f), .012f, .010f, STEEL, 6);
        c.cyl(up(.69f), up(.80f), .0115f, .0095f, BLACK, 14);
        c.tube({up(.78f), up(.86f) - fwd * .02f, up(.80f) - fwd * .09f, up(.60f) - fwd * .13f}, .0038f, BLACK, 7);
        c.cyl(up(.60f) + fwd * .040f, up(.70f) + fwd * .055f, .016f, .015f, cast, 18); // hot water out
        for (int k = -1; k <= 1; k += 2)
            c.tube({up(.68f) + fwd * .052f, up(.76f) + fwd * .075f + Vec3{k * .030f, 0, 0}, Vec3{k * radTop.x, radTop.y - .02f, radTop.z - .045f}, Vec3{k * radTop.x, radTop.y, radTop.z}}, .0115f, BLACK, 12);
    } else {
        // head with cam box and valve cover, chain tunnel on the left, oil filter on the right
        c.box(cy, up(.525f), {.063f, .067f, .0014f}, dark);
        c.box(cy, up(.63f), {.064f, .066f, h * .095f}, cast, .014f);
        for (int i = 0; i < 3; i++)
            c.box(cy, up(.57f + i * .055f), {.067f, .069f, .0024f}, cast, .001f);
        c.box(cy, up(.735f), {.066f, .070f, .0014f}, dark);
        c.box(cy, up(.82f), {.060f, .068f, h * .075f}, cover, .018f);
        c.box(cy, up(.905f), {.026f, .054f, h * .018f}, cover, .006f);
        for (int k = -1; k <= 1; k += 2)
            for (int q = -1; q <= 1; q += 2) {
                const Vec3 e = cy.x * (k * .046f) + cy.y * (q * .052f);
                c.cyl(up(.88f) + e, up(.915f) + e, .0070f, .0065f, STEEL, 6);
            }
        c.box(cy, up(.42f) + Vec3{.062f, 0, 0}, {.011f, .036f, h * .36f}, cast, .006f);
        c.cyl(up(.66f) + Vec3{.064f, 0, 0}, up(.66f) + Vec3{.076f, 0, 0}, .021f, .019f, cover, 22);
        bolt(up(.66f) + Vec3{.076f, 0, 0}, 1);
        const Vec3 of = ec + Vec3{-.078f, .055f, .085f};
        c.cyl(of, of + Vec3{-.030f, 0, 0}, .024f, .022f, cast, 22);
        ring(of + Vec3{-.030f, 0, 0}, -1, .014f, 3);
        c.cyl(up(.62f) + fwd * .055f, up(.66f) + fwd * .082f, .015f, .014f, cast, 18);
        for (int k = -1; k <= 1; k += 2)
            c.tube({up(.655f) + fwd * .078f, up(.72f) + fwd * .092f + Vec3{k * .030f, 0, 0}, Vec3{k * radTop.x, radTop.y - .02f, radTop.z - .045f}, Vec3{k * radTop.x, radTop.y, radTop.z}}, .0115f, BLACK, 12);
    }
    // intake: rubber boot, throttle body with cable wheel, clamps, boot to the air box
    const Vec3 in = up(two ? .24f : .64f) - fwd * .055f, dir = normalize(fwd * -1.f + Vec3{0, two ? .22f : .10f, 0});
    auto along = [&](float d) { return in + dir * d; };
    c.box(basisZ(dir, {1, 0, 0}), along(.004f), {.036f, .030f, .007f}, cast, .006f);
    c.cyl(along(.010f), along(.038f), .025f, .025f, BLACK, 20);
    c.cyl(along(.038f), along(.095f), .029f, .029f, alu, 24);
    c.cyl(along(.095f), along(.150f), .027f, .038f, BLACK, 20);
    for (float d : {.014f, .036f, .098f})
        c.cyl(along(d), along(d + .006f), .0275f, .0275f, STEEL, 24);
    c.cyl(along(.066f) + Vec3{.028f, 0, 0}, along(.066f) + Vec3{.044f, 0, 0}, .018f, .018f, dark, 20);
    c.box(along(.066f) + Vec3{-.034f, .004f, 0}, {.012f, .017f, .017f}, BLACK, .004f);
    c.tube({along(.066f) + Vec3{.040f, .016f, 0}, along(.05f) + Vec3{.055f, .09f, .03f}, Vec3{.040f, radTop.y + .03f, radTop.z - .10f}}, .0035f, BLACK, 6); // throttle cable
}

BikeModel buildBike(const Bike& bk) {
    const BikeSpec& s = bk.spec;
    BikeModel o;
    o.wheel[0] = buildWheel(s, 0);
    o.wheel[1] = buildWheel(s, 1);
    const Category C = s.category;
    const bool mx = C == Category::Motocross, en = C == Category::Enduro, sm = C == Category::Supermoto,
               sb = C == Category::Superbike, nk = C == Category::Naked, ad = C == Category::Adventure, tr = C == Category::Trial,
               st = C == Category::Stunt;
    const bool dirt = mx || en || sm;
    // Catalogue machines wear one of six own body designs that follow the fashion of their time: round and full first, sharp and slim later.
    struct Era {
        float shroud, drop, slim, tail, lamp, sharp, can;
    };

    static const Era kEra[] = {{.92f, 1.12f, 1.14f, -.012f, 1.16f, 2.1f, 1.12f}, {.96f, 1.06f, 1.08f, -.006f, 1.10f, 2.3f, 1.08f},
                               {1.f, 1.f, 1.f, .004f, 1.f, 2.8f, 1.f},           {1.04f, .95f, .96f, .012f, .94f, 3.1f, .96f},
                               {1.09f, .90f, .90f, .020f, .88f, 3.5f, .92f},     {1.14f, .84f, .86f, .030f, .80f, 4.2f, .86f}};
    const int yr = s.year, era = s.family.empty() ? 2 : yr < 2004 ? 0 : yr < 2008 ? 1 : yr < 2012 ? 2 : yr < 2017 ? 3 : yr < 2024 ? 4 : 5;
    const Era& E = kEra[era];
    o.dirtRider = dirt || ad || tr;
    const float H = s.cgHeight, wb = s.wheelbase, b = wb * s.frontWeight, Rf = s.wheel[0].radius, ws = s.wheel[1].width;
    auto Y = [&](float y) {
        return y - H;
    };
    auto Z = [&](float t) {
        return -b + t * wb;
    };
    auto P = [&](float x, float y, float t) {
        return Vec3{x, Y(y), Z(t)};
    };
    const float seat = s.seatHeight;
    Vec3 head = bk.headPoint(), ax = bk.headAxis(), fwdP{0, -ax.z, ax.y};
    Vec3 wF = bk.localWheelCenter(0, bk.sag(0));
    float headY = head.y + H;
    (void)headY;
    MeshData &c = o.chassis, &f = o.steer, &l = o.lower, &g = o.swing;
    const bool two = s.strokes == 2;
    // --- swingarm
    o.swingPivot = P(0, tr ? .36f : .44f, tr ? .36f : .37f);
    Vec3 rw = bk.localWheelCenter(1, bk.sag(1));
    o.swingLen = length(rw - o.swingPivot);
    float L = o.swingLen, sx = ws * .5f + .032f;
    Mat sa = sb || st ? BLACK : ALU;
    if (sb || st)
        sa.metal = .6f;
    for (int k = -1; k <= 1; k += 2) {
        g.loft({{.03f, 0, .017f, .038f, 4, k * (sx - .02f)},
                {-L * .35f, .006f, .016f, .042f, 4, k * sx},
                {-L * .8f, .002f, .014f, .030f, 4, k * sx},
                {-L - .035f, 0, .013f, .026f, 4, k * sx}},
               sa, 12);
        g.cyl({k * (sx + .014f), 0, -L}, {k * (sx + .024f), 0, -L}, .018f, .018f, STEEL, 6);
    }
    g.box({0, .005f, -L * .16f}, {sx - .01f, .032f, .035f}, sa, .012f);
    g.cyl({-.11f, 0, 0}, {.11f, 0, 0}, .022f, .022f, DARKMET, 14);
    {
        float cx = sx - .036f;
        Mat ch = DARKMET;
        ch.rough = .5f;
        for (int k = 0; k < 2; k++) {
            float ys = k ? -1.f : 1.f;
            Vec3 a{cx, ys * .036f, .055f}, e{cx, ys * .104f, -L};
            int n = 34;
            for (int i = 0; i < n; i++) {
                Vec3 p = lerp(a, e, (i + .5f) / n);
                g.box(basisZ(e - a, {0, 1, 0}), p, {.0055f, .0058f, L / n * .42f}, ch);
            }
        }
        g.box({cx, .058f, -L * .30f}, {.014f, .006f, L * .22f}, BLACK, .003f);
    }
    g.box({-sx + .022f, .045f, -L + .03f}, {.016f, .03f, .036f}, BLACK, .008f); // caliper
    // --- fork: upper follows steering, lower follows the wheel
    float fx = s.wheel[0].width * .5f + .050f;
    Vec3 off = wF - head;
    float along = dot(off, ax), perp = dot(off, fwdP);
    bool usd = !tr;
    Mat outer = usd ? (sb || nk ? GOLD : dirt ? ALU : BLACK) : BLACK, inner = CHROME;
    if (sm)
        outer = GOLD;
    float top = .10f, tl2 = usd ? along + .30f : along + .14f;
    for (int k = -1; k <= 1; k += 2) {
        Vec3 q = fwdP * (perp * .92f) + Vec3{k * fx, 0, 0};
        f.cyl(q + ax * top, q + ax * tl2, .0265f, .0275f, outer, 18);
        f.cyl(q + ax * (top + .012f), q + ax * top, .016f, .024f, paint(1, .3f), 14);
        f.cyl(q + ax * tl2, q + ax * (tl2 - .016f), .031f, .030f, BLACK, 18);
        Vec3 lq = Vec3{k * fx, 0, 0} - fwdP * (perp * .08f);
        l.cyl(lq + ax * -.02f, lq + ax * (usd ? .38f : .34f), usd ? .0215f : .026f, usd ? .0215f : .026f, usd ? inner : outer,
              16);
        l.box(basisZ(fwdP, ax), lq + ax * -.005f, {.022f, .042f, .032f}, ALU, .01f);
        if (dirt || tr) {
            const int A = 12, B = 13;
            std::vector<Vec3> gp;
            for (int i = 0; i < A; i++) {
                const float v = i / (A - 1.f), h = lerpf(-.030f, .335f, v), rr = lerpf(.046f, .036f, smooth(0, .7f, v)) + .006f * std::sin(v * PI);
                for (int j = 0; j < B; j++) {
                    const float a = lerpf(-1.75f, 1.75f, j / (B - 1.f)) * (1 - .30f * smooth(.75f, 1, v)); // 0 = straight ahead
                    gp.push_back(lq + ax * h + fwdP * (std::cos(a) * rr * 1.12f + .004f) + Vec3{std::sin(a) * rr, 0, 0});
                }
            }
            const Mat gm = paint(mx ? 2 : 1, .32f);
            l.grid(gp, A, B, false, false, [&](int, int) { return gm; });
            l.grid(gp, A, B, false, false, [&](int, int) { return gm; }, true);
            l.box(basisZ(fwdP, ax), lq + ax * .20f + fwdP * .046f, {.012f, .070f, .0015f}, paint(3, .35f), .001f);
        }
        bool cal = !(dirt || tr) || k > 0;
        if (cal) {
            Vec3 cp = lq + fwdP * -.075f + ax * (tr ? .05f : .085f) + Vec3{-k * .012f, 0, 0};
            l.box(basisZ(ax, {1, 0, 0}), cp, {.026f, .022f, .052f}, sb || st ? paint(1, .35f) : BLACK, .01f);
        }
    }
    l.cyl({-fx, 0, 0}, {fx, 0, 0}, .011f, .011f, STEEL, 10);
    if (dirt)
        l.tube({Vec3{fx, 0, 0} - fwdP * (perp * .08f + .07f) + ax * .10f, Vec3{fx + .02f, 0, 0} - fwdP * .06f + ax * .24f, Vec3{fx + .006f, 0, 0} - fwdP * .035f + ax * .36f}, .0045f, BLACK, 6);
    Mat trip = DARKMET;
    for (float h : {.055f, -.135f})
        f.box(basisZ(fwdP, ax), fwdP * (perp * .55f) + ax * h, {fx + .022f, .015f, perp * .55f + .035f}, trip, .010f);
    // --- handlebar
    float gx, gy, gz;
    if (sb) {
        gx = .31f;
        gy = .015f;
        gz = -.075f;
    } else if (st) {
        gx = .37f;
        gy = .19f;
        gz = -.14f;
    } else if (nk) {
        gx = .37f;
        gy = .15f;
        gz = -.12f;
    } else if (ad) {
        gx = .42f;
        gy = .25f;
        gz = -.18f;
    } else if (tr) {
        gx = .39f;
        gy = .22f;
        gz = -.08f;
    } else {
        gx = .395f;
        gy = .19f;
        gz = -.09f;
    }
    for (int k = 0; k < 2; k++) {
        float d = k ? -1.f : 1.f;
        Vec3 e{d * gx, gy, gz}, in{d * (gx - .13f), gy - .006f, gz + .022f};
        o.grip[k] = {d * (gx - .06f), gy - .003f, gz + .010f};
        Mat gr = RUBBER;
        if (dirt)
            gr.c = {.3f, .3f, .3f};
        f.cyl(in, e, .0165f, .0165f, gr, 12);
        f.cyl(e, e + Vec3{d * .012f, 0, -.002f}, .02f, .014f, paint(3, .4f), 12);
        if (sb) {
            f.cyl(fwdP * (perp * .92f) + Vec3{d * fx, 0, 0} + ax * .02f, in, .015f, .012f, ALU, 10);
        } else
            f.tube({Vec3{d * .035f, .075f, perp * .55f}, Vec3{d * .10f, .078f, perp * .52f - .01f},
                    Vec3{d * .185f, gy - .012f, gz + .035f}, in},
                   .0125f, dirt ? paint(3, .35f) : BLACK, 10);
        Mat lv = ALU;
        f.tube({in + Vec3{0, -.004f, .018f}, in + Vec3{d * .05f, -.006f, .062f}, in + Vec3{d * .155f, -.010f, .060f}}, .0055f, lv,
               7);
        f.box(in + Vec3{-d * .012f, .004f, .012f}, {.020f, .015f, .020f}, BLACK, .006f);
        if (en || ad) {
            const int A = 7, B = 13; // shield in front of the fingers: long outer end, bent around the lever
            std::vector<Vec3> hg;
            for (int i = 0; i < A; i++)
                for (int j = 0; j < B; j++) {
                    const float v = i / (A - 1.f) * 2 - 1, u = j / (B - 1.f), up = lerpf(.030f, .034f, u) + .030f * smooth(0, .45f, u) * (1 - smooth(.55f, 1, u) * .7f), dn = lerpf(.022f, .066f, smooth(0, .75f, u)) * (1 - .45f * smooth(.80f, 1, u));
                    hg.push_back({d * (gx - .185f + .235f * u), gy + .006f + (v > 0 ? v * up : v * dn), gz + .125f - .060f * u * u - .013f * v * v});
                }
            f.grid(hg, A, B, false, false, [&](int, int) { return paint(en ? 1 : 2, .35f); }, d > 0);
            for (int i = 0; i < 3; i++) // vents
                f.box(toMat3(axisAngle({0, 1, 0}, d * -.35f)), {d * (gx - .085f + i * .024f), gy + .012f - i * .006f, gz + .121f - .060f * std::pow((.100f + i * .024f) / .235f, 2.f)}, {.0075f, .0045f, .003f}, INK, .001f);
            for (auto& q : hg)
                q.z -= .004f;
            f.grid(hg, A, B, false, false, [&](int, int) { return BLACK; }, d < 0);
            f.tube({e + Vec3{d * .010f, 0, 0}, e + Vec3{d * .022f, .002f, .045f}, e + Vec3{-d * .03f, .004f, .092f}, in + Vec3{-d * .03f, .004f, .075f},
                        in + Vec3{-d * .045f, 0, .015f}},
                   .0065f, ALU, 8);
        }
        if (nk || ad || sb) {
            Vec3 mb = in + Vec3{-d * .01f, .02f, .02f}, mt = sb ? Vec3{d * .30f, .20f, .28f} : mb + Vec3{d * .10f, .17f, .02f};
            if (!sb) {
                f.tube({mb, mb + Vec3{d * .02f, .10f, .02f}, mt}, .005f, BLACK, 6);
                f.sphere(mt + Vec3{d * .02f, .01f, 0}, {.058f, .036f, .014f}, BLACK, 14, 8);
                f.sphere(mt + Vec3{d * .02f, .01f, -.004f}, {.052f, .031f, .012f}, CHROME, 14, 8);
            }
        }
    }
    if (dirt) {
        f.cyl({-.10f, gy + .035f, gz + .05f}, {.10f, gy + .035f, gz + .05f}, .024f, .024f, paint(1, .7f), 14);
        f.cyl({-.15f, gy + .02f, gz + .045f}, {.15f, gy + .02f, gz + .045f}, .007f, .007f, BLACK, 8);
    }
    if (!mx && !tr && !sm) {
        Mat scr = GLASS;
        scr.c = {.12f, .22f, .30f};
        scr.emis = .05f;
        Mat3 dr = toMat3(axisAngle({1, 0, 0}, -.7f));
        f.box(dr, {0, .11f, perp * .9f + .01f}, {.075f, .012f, .048f}, BLACK, .008f);
        f.box(dr, Vec3{0, .11f, perp * .9f + .01f} + dr.y * .0125f, {.066f, .001f, .040f}, scr);
    }
    // --- front fender
    if (dirt || tr) {
        float y0 = -.165f, z0 = perp;
        auto pt = [&](float t, float) {
            return paint(t > .86f && mx ? 3 : 1, .35f);
        };
        f.loft({{z0 - .22f, y0 - .035f, .050f, .014f, 3},
                {z0 - .10f, y0 + .008f, .066f, .022f, 2.6f},
                {z0 + .02f, y0 + .026f, .078f, .024f, 2.4f},
                {z0 + .20f, y0 + .016f, .076f, .021f, 2.4f},
                {z0 + .36f, y0 - .022f, .062f, .015f, 2.6f},
                {z0 + .47f, y0 - .062f, .040f, .007f, 3}},
               paint(1), 16, true, pt, 4);
    } else {
        float R = Rf + .022f;
        std::vector<Vec3> p;
        int A = 13, S = 9;
        for (int i = 0; i < A; i++) {
            float a = lerpf(-38, 102, i / float(A - 1)) * DEG;
            for (int k = 0; k < S; k++) {
                float u = (k / float(S - 1) - .5f) * 2, w = s.wheel[0].width * .5f + .012f;
                float r = R + .012f - u * u * .042f;
                p.push_back({-u * w * -1.f, std::cos(a) * r, -std::sin(a) * r + 0.f});
            }
        }
        l.grid(p, A, S, false, false, [&](int, int) { return paint(ad ? 2 : 1, .3f); }, false);
        l.grid(p, A, S, false, false, [&](int, int) { return BLACK; }, true);
        if (ad)
            f.loft({{perp - .05f, -.03f, .075f, .022f, 3},
                    {perp + .22f, -.045f, .060f, .016f, 3},
                    {perp + .42f, -.10f, .022f, .007f, 3}},
                   paint(1), 14);
    }
    if (mx || sm || en) {
        Mat3 pr = toMat3(axisAngle({1, 0, 0}, -.30f));
        Vec3 pc{0, .055f, perp + .075f};
        if (en) {
            const float u = E.lamp;
            std::vector<Vec3> g;
            const int A = 9, B = 13;
            for (int i = 0; i < A; i++) { // shield: wide shoulders, narrow chin, curved around the fork
                const float v = i / (A - 1.f), hw = (v < .35f ? lerpf(.052f, .112f, v / .35f) : lerpf(.112f, .070f, (v - .35f) / .65f)) * u;
                for (int j = 0; j < B; j++) {
                    const float q = j / (B - 1.f) * 2 - 1;
                    g.push_back({q * hw, lerpf(-.115f, .165f, v) * u + .012f * (1 - q * q) * v, perp + .118f - .055f * std::pow(std::fabs(q), 2.4f) - .055f * std::fabs(v - .38f)});
                }
            }
            f.grid(g, A, B, false, false, [&](int i, int j) { return i >= 6 && std::abs(j - 6) < 5 ? paint(3, .35f) : paint(1, .32f); }, true);
            for (auto& q : g)
                q.z -= .004f;
            f.grid(g, A, B, false, false, [&](int, int) { return BLACK; }, false);
            f.loft({{perp + .085f, -.018f, .066f * u, .052f * u, E.sharp}, {perp + .124f, -.018f, .060f * u, .046f * u, E.sharp}}, BLACK, 20);
            f.box({0, .062f * u, perp + .112f}, {.036f * u, .0022f, .003f}, INK, .001f);
            if (era < 3)
                f.sphere({0, -.018f, perp + .120f}, {.050f * u, .040f * u, .018f}, LAMP, 18, 8);
            else { // two stacked light bars
                for (int k = -1; k <= 1; k += 2)
                    f.box({0, -.018f + k * .017f, perp + .127f}, {.042f * u, .0075f, .004f}, LAMP, .003f);
            }
            o.headlight = head + Vec3{0, .03f, perp + .14f};
        } else {
            f.box(pr, pc, {.108f, .112f, .007f}, paint(3, .4f), .006f);
            f.digits(s.number, pr, pc + pr.z * .009f, .13f, INK);
            o.headlight = head + Vec3{0, .02f, perp + .1f};
        }
    }
    // --- engine
    const bool single = dirt && s.cylinders == 1; // twins keep the general engine
    float ey = tr ? .37f : .39f, et = .455f;
    Vec3 ec = P(0, ey, et);
    Mat eb = two ? CAST : DARKMET;
    if (!single)
        c.loft({{ec.z - .20f, ec.y + .02f, .085f, .070f, 3.2f},
                {ec.z - .10f, ec.y + .01f, .115f, .105f, 3.2f},
                {ec.z + .06f, ec.y - .005f, .118f, .108f, 3.2f},
                {ec.z + .16f, ec.y - .02f, .090f, .080f, 3.2f}},
               eb, 20);
    float cw = s.cylinders >= 3 ? .19f : .145f;
    for (int k = single ? 3 : -1; k <= 1; k += 2) {
        c.cyl(ec + Vec3{k * .10f, -.01f, .06f}, ec + Vec3{k * cw, -.01f, .06f}, .092f, .080f, CAST, 28);
        c.cyl(ec + Vec3{k * cw, -.01f, .06f}, ec + Vec3{k * (cw + .006f), -.01f, .06f}, .070f, .066f,
              k > 0 ? paint(1, .35f) : DARKMET, 28);
        for (int j = 0; j < 8; j++) {
            float a = j * PI / 4;
            c.cyl(ec + Vec3{k * (cw - .012f), -.01f + std::sin(a) * .083f, .06f + std::cos(a) * .083f},
                  ec + Vec3{k * (cw + .001f), -.01f + std::sin(a) * .083f, .06f + std::cos(a) * .083f}, .006f, .006f, STEEL, 6);
        }
        c.cyl(ec + Vec3{k * .09f, .035f, -.10f}, ec + Vec3{k * (cw - .015f), .035f, -.10f}, .062f, .055f, CAST, 22);
    }
    int nc = s.cylinders;
    float tilt = nc >= 3 ? .45f : nc == 2 && ad ? .30f : .14f;
    Vec3 cd{0, std::cos(tilt), std::sin(tilt)};
    float cwid = nc == 1 ? .062f : nc == 2 ? .110f : nc == 3 ? .155f : .185f, chh = tr ? .20f : single ? .30f : nc == 1 ? .27f : .225f;
    Vec3 cb = ec + Vec3{0, .075f, .055f};
    int fins = two || nc == 1 ? 6 : 4;
    if (single)
        dirtEngine(c, ec, cb, cd, chh, two, P(.066f, seat - .105f, .705f), P(.066f, seat - .268f, .728f));
    else {
    for (int i = 0; i < fins; i++)
        c.box(basisZ(cd, {1, 0, 0}), cb + cd * (.02f + i * chh * .52f / fins), {.066f, cwid, .0065f}, CAST, .003f);
    c.box(basisZ(cd, {1, 0, 0}), cb + cd * (chh * .28f), {.055f, cwid - .008f, chh * .30f}, eb, .012f);
    c.box(basisZ(cd, {1, 0, 0}), cb + cd * (chh * .76f), {.068f, cwid + .004f, chh * .20f}, two ? CAST : BLACK, .016f);
    c.box(basisZ(cd, {1, 0, 0}), cb + cd * (chh * .98f), {.052f, cwid - .008f, .014f}, paint(two ? 1 : 2, .4f), .012f);
    }
    // --- exhaust, right side
    Mat pipe = two ? STEEL : TITAN;
    Vec3 port = cb + cd * (chh * (single ? (two ? .30f : .60f) : .72f)) + Vec3{0, 0, single ? .055f : .065f};
    if (single) { // flange, held by springs
        c.cyl(port, port + Vec3{0, -.004f, .016f}, .034f, .032f, CAST, 24);
        for (int k = -1; k <= 1; k += 2)
            c.cyl(port + Vec3{k * .031f, 0, .006f}, port + Vec3{k * .030f, -.012f, .055f}, .0042f, .0042f, STEEL, 8);
    }
    if (two && !tr) {
        const std::vector<Vec3> way{port, port + Vec3{-.01f, -.03f, .09f}, P(-.055f, ey + .02f, .745f), P(-.110f, ey - .10f, .70f), P(-.150f, ey - .085f, .60f),
                                    P(-.158f, ey + .02f, .52f), P(-.150f, ey + .12f, .42f), P(-.138f, seat - .26f, .24f)};
        static const float rad[] = {.022f, .027f, .040f, .056f, .060f, .046f, .027f, .023f};
        const int N = 56, S = 18; // smooth path with a changing radius
        std::vector<Vec3> q;
        auto at = [&](float u) {
            const int n = (int)way.size() - 1, i = std::min((int)(u * n), n - 1);
            const float t = u * n - i;
            const Vec3 &p1c = way[(size_t)i], &p2c = way[(size_t)i + 1], p0 = i ? way[(size_t)i - 1] : p1c * 2.f - p2c,
                       p3c = i + 2 <= n ? way[(size_t)i + 2] : p2c * 2.f - p1c;
            return (p1c * 2.f + (p2c - p0) * t + (p0 * 2.f - p1c * 5.f + p2c * 4.f - p3c) * (t * t) + (p1c * 3.f - p0 - p2c * 3.f + p3c) * (t * t * t)) * .5f;
        };
        for (int i = 0; i < N; i++) {
            const float u = i / (N - 1.f), k = u * 7;
            const int j = std::min((int)k, 6);
            const float rr = lerpf(rad[j], rad[j + 1], smooth(0, 1, k - j));
            const Vec3 dir = normalize(at(std::min(u + .01f, 1.f)) - at(std::max(u - .01f, 0.f))), sd = normalize(cross(dir, std::fabs(dir.y) > .95f ? Vec3{1, 0, 0} : Vec3{0, 1, 0})),
                       up = cross(sd, dir);
            for (int m = 0; m < S; m++) {
                const float a = m * 2 * PI / S;
                q.push_back(at(u) + sd * (std::cos(a) * rr) + up * (std::sin(a) * rr));
            }
        }
        Mat pm = pipe;
        pm.rough = .24f;
        c.grid(q, N, S, true, false, [&](int, int) { return pm; }, true);
        for (float u : {.30f, .46f, .60f}) { // weld seams
            const Vec3 d = normalize(at(u + .01f) - at(u - .01f));
            const float k = u * 7;
            const int j = (int)k;
            const float rr = lerpf(rad[j], rad[j + 1], smooth(0, 1, k - j)) + .0012f;
            c.cyl(at(u) - d * .0025f, at(u) + d * .0025f, rr, rr, DARKMET, 20, false);
        }
    } else
        for (int i = 0; i < nc; i++) {
            float x = nc == 1 ? -.01f : (i - (nc - 1) * .5f) * (cwid * 1.7f / std::max(1, nc - 1));
            Vec3 p{x, port.y, port.z};
            if (dirt || tr)
                c.tube({p, p + Vec3{-.035f, -.03f, .075f}, P(-.115f, ey + .08f, .60f), P(-.128f, ey + .15f, .42f),
                        P(-.135f, seat - .26f, .24f)},
                       .021f, pipe, 12);
            else
                c.tube({p, p + Vec3{0, -.05f, .075f}, P(x * .9f, .22f, .66f), P(x * .5f, .145f, .54f), P(-.035f, .145f, .42f)},
                       .0195f, pipe, 12);
        }
    if (dirt || tr) {
        Vec3 a = P(-.138f, seat - .26f, .24f), e = P(-.150f, seat - .155f, tr ? .08f : -.02f);
        Mat can = tr ? DARKMET : ALU;
        if (sm)
            can = BLACK;
        Mat3 bb = basisZ(e - a, {0, 1, 0});
        (void)bb;
        const float cr = E.can;
        c.cyl(a, lerp(a, e, .16f), .024f, .048f * cr, can, 18, false);
        c.cyl(lerp(a, e, .16f), lerp(a, e, .92f), .048f * cr, .046f * cr, can, 20, false);
        c.cyl(lerp(a, e, .92f), e, .046f * cr, .026f, BLACK, 18);
        o.exhaust = e;
    } else {
        Vec3 a = P(-.05f, .15f, .42f), m2 = P(-.13f, .23f, .22f),
             e = sb || st ? P(-.165f, .40f, .02f)
                 : nk     ? P(-.155f, .27f, .06f)
                          : P(-.185f, .56f, -.04f);
        c.tube({P(-.02f, .145f, .44f), a, m2, lerp(m2, e, .4f)}, .029f, pipe, 14);
        Mat can = ad ? STEEL : BLACK;
        Vec3 q = lerp(m2, e, .32f);
        c.cyl(q, lerp(q, e, .15f), .030f, .056f, can, 20, false);
        c.cyl(lerp(q, e, .15f), lerp(q, e, .9f), .056f, .054f, can, 22, false);
        c.cyl(lerp(q, e, .9f), e, .054f, .032f, TITAN, 20);
        c.cyl(e, e + normalize(e - q) * .002f, .026f, .026f, INK, 14);
        o.exhaust = e;
    }
    // --- frame
    Vec3 hd = head + ax * -.03f, piv = o.swingPivot;
    Mat fr = en && !s.family.empty() ? BLACK : mx || en || sm || tr ? (mx ? ALU : paint(two ? 3 : 1, .35f)) : BLACK;
    if (sb || nk || st) {
        Mat bm = nk ? BLACK : ALU;
        if (st)
            bm = BLACK;
        for (int k = -1; k <= 1; k += 2)
            c.loft({{piv.z - .02f, piv.y, .018f, .085f, 5, k * .125f},
                    {piv.z + .13f, piv.y + .14f, .020f, .070f, 5, k * .150f},
                    {hd.z - .20f, hd.y - .06f, .022f, .065f, 5, k * .125f},
                    {hd.z - .01f, hd.y - .005f, .024f, .070f, 5, k * .040f}},
                   bm, 12, true, nullptr, 4);
    } else {
        for (int k = -1; k <= 1; k += 2) {
            c.tube({hd, hd + Vec3{k * .055f, -.05f, -.12f}, P(k * .095f, seat - .16f, .52f), P(k * .098f, .62f, .385f),
                    Vec3{k * .092f, piv.y, piv.z}},
                   .0185f, fr, 10);
            c.tube({hd + ax * -.09f, P(k * .06f, .55f, .70f), P(k * .085f, ey - .13f, .60f), P(k * .085f, ey - .14f, .42f),
                    Vec3{k * .085f, piv.y - .02f, piv.z}},
                   .0155f, fr, 10);
        }
    }
    c.cyl(head + ax * -.125f, head + ax * .045f, .032f, .032f, DARKMET, 16);
    for (int k = -1; k <= 1; k += 2)
        c.tube({P(k * .075f, seat - .13f, .42f), P(k * .070f, seat - .075f, .22f), P(k * .045f, seat - .045f, sb ? .10f : .04f)},
               .011f, dirt ? ALU : BLACK, 8); // subframe
    c.cyl(piv + Vec3{0, .30f, -.02f}, piv + Vec3{0, .02f, -.06f}, .024f, .022f, STEEL, 12);
    {
        std::vector<Vec3> sp;
        for (int i = 0; i <= 70; i++) {
            float a = i * .6283f;
            sp.push_back(piv + Vec3{std::cos(a) * .036f, .27f - i * .0032f, -.025f - (i * .0006f) + std::sin(a) * .036f});
        }
        c.tube(sp, .0055f, sb || nk ? paint(1, .4f) : paint(3, .4f), 6, false);
    }
    if (!tr) {
        for (int k = -1; k <= 1; k += dirt ? 2 : 4) {
            float rx = dirt ? k * .066f : 0;
            Mat rad = BLACK;
            rad.rough = .75f;
            Mat3 rr = toMat3(axisAngle({1, 0, 0}, -.18f));
            Vec3 rc = dirt ? P(rx, seat - .185f, .715f) : P(0, .52f, .735f);
            Vec3 hh = dirt ? Vec3{.034f, .092f, .016f} : Vec3{.17f, .12f, .016f};
            c.box(rr, rc, hh, ALU, .005f);
            for (int i = 0; i < 9; i++)
                c.box(rr, rc + rr.y * ((i - 4) * hh.y * .21f) + rr.z * .0165f, {hh.x * .94f, hh.y * .06f, .001f}, rad);
        }
    }
    // --- pegs, gear lever, brake pedal
    float py = sb ? .40f : nk || st ? .33f : tr ? .35f : dirt ? .40f : .34f, pt = sb ? .335f : st ? .36f : .395f;
    for (int k = 0; k < 2; k++) {
        float d = k ? -1.f : 1.f;
        o.peg[k] = P(d * .205f, py, pt);
        c.cyl(P(d * .10f, py, pt), P(d * .15f, py, pt), .013f, .013f, BLACK, 8);
        c.box(P(d * .195f, py, pt), {.045f, .008f, dirt || ad || tr ? .024f : .012f}, STEEL, .004f);
        c.tube({P(d * .135f, py + .02f, pt - .01f), P(d * .15f, py + .02f, pt + .05f), P(d * .165f, py + .03f, pt + .115f)},
               .006f, ALU, 6);
        c.cyl(P(d * .155f, py + .032f, pt + .115f), P(d * .20f, py + .032f, pt + .115f), .008f, .008f, BLACK, 8);
    }
    // --- bodywork per category
    Vec3 tailp;
    Mat p1 = paint(1), p2 = paint(2), p3 = paint(3);
    float hy = head.y;
    auto stripe = [&](float t, float a) {
        float u = std::fabs(std::sin(a));
        return paint(u < .34f && t > .25f ? 3 : 1, .28f);
    };
    (void)stripe;
    if (dirt) {
        Mat tank = p2;
        if (en) { // unpainted plastic: the fuel level shows through
            tank = PLATE;
            tank.c = {.62f, .60f, .48f};
            tank.rough = .5f;
        }
        c.loft({{Z(.30f), Y(seat - .055f), .060f, .040f, 3.4f},
                {Z(.44f), Y(seat - .075f), .072f, .055f, 3.4f},
                {Z(.60f), Y(seat - .055f), .080f, .062f, 3.f},
                {hd.z - .035f, Y(seat + .005f), .052f, .045f, 3.f}},
               tank, 18);
        c.cyl(P(0, seat + .012f, .66f), P(0, seat + .040f, .67f), .030f, .028f, p3, 16);
        c.loft({{Z(.47f), Y(seat - .115f), .055f, .030f, 3}, {Z(.55f), Y(seat - .135f), .070f, .052f, 3}, {Z(.63f), Y(seat - .125f), .066f, .050f, 3}, {Z(.69f), Y(seat - .090f), .050f, .030f, 3}}, tank, 18);
        for (int i = 0; i < 10; i++) { // grip of the filler cap
            const float a = i * PI / 5;
            c.box(P(std::sin(a) * .029f, seat + .034f, .668f) + Vec3{0, 0, std::cos(a) * .029f}, {.003f, .009f, .003f}, p3, .001f);
        }
        c.tube({P(0, seat + .042f, .67f), P(.004f, seat + .085f, .70f), P(.006f, seat + .060f, .77f)}, .0036f, BLACK, 7);
        // skid plate with drain slots
        c.loft({{Z(.40f), Y(ey - .150f), .095f, .008f, 5}, {Z(.56f), Y(ey - .152f), .102f, .009f, 5}, {Z(.625f), Y(ey - .128f), .092f, .009f, 5}, {Z(.665f), Y(ey - .075f), .074f, .008f, 5}}, sm ? BLACK : mx ? BLACK : ALU, 16);
        for (int i = 0; i < 4; i++)
            for (int k = -1; k <= 1; k += 2)
                c.box(P(k * .045f, ey - .1625f, .43f + i * .038f), {.022f, .0012f, .006f}, INK, .001f);
        Mat sg = SEATM;
        c.loft(
            {{Z(-.055f), Y(seat + .004f), .060f, .020f, 3},
             {Z(.06f), Y(seat - .012f), .080f, .042f, 2.8f},
             {Z(.30f), Y(seat - .034f), .072f, .050f, 2.8f},
             {Z(.52f), Y(seat - .012f), .058f, .044f, 2.8f},
             {Z(.68f), Y(seat + .026f), .040f, .018f, 3}},
            sg, 18, true, [&](float t, float a) { return !en && std::sin(a) > .55f && std::fmod(t * 16, 1.f) < .22f ? p3 : sg; }, 6);
        // Own body design: shroud over the radiator, a slim side panel with a number field, two-tone graphics.
        for (int k = -1; k <= 1; k += 2) {
            const float w = E.slim, d = E.drop, fz = E.shroud;
            auto wide = [&](float z, float y) { // narrow at the knees, wide in front of the radiators
                const float t = (z + b) / wb;
                (void)y;
                return (lerpf(.086f, .152f, smooth(.42f, .80f, t)) + .010f * smooth(.30f, .0f, t)) * w;
            };
            auto O = [&](std::initializer_list<PanelPt> q) {
                std::vector<PanelPt> v;
                for (auto& e : q)
                    v.push_back({Z(e.z), Y(seat + e.y)});
                return v;
            };
            const float f0 = .50f + .40f * fz; // front tip
            const Mat dk = BLACK;
            auto lay = [](const PanelX& s0, float up) { // a sticker: follows the part below
                return [s0, up](float z, float y) { return s0(z, y) + up; };
            };
            auto screw = [&](const PanelX& s0, float t, float y) { // countersunk bolt in a collar
                const float X = s0(Z(t), Y(seat + y));
                c.cyl(P(k * (X - .001f), seat + y, t), P(k * (X + .0022f), seat + y, t), .0092f, .0080f, dk, 14);
                c.cyl(P(k * (X + .0022f), seat + y, t), P(k * (X + .0042f), seat + y, t), .0052f, .0045f, STEEL, 6);
            };
            auto slot = [&](const PanelX& s0, float t, float y, float len, float lean) { // moulded louvre: dark gap under a raised lip
                const float X = s0(Z(t), Y(seat + y));
                const Mat3 m = toMat3(axisAngle({1, 0, 0}, lean));
                c.box(m, P(k * (X + .0004f), seat + y, t), {.0030f, .0042f, len}, INK, .001f);
                c.box(m, P(k * (X + .0030f), seat + y + .0052f, t), {.0026f, .0020f, len * .96f}, MATTE, .0012f);
            };
            // inner support and radiator guard: closes the view behind the shroud
            panel(c, O({{.60f, -.090f}, {.74f, -.085f}, {.785f, -.150f}, {.770f, -.262f}, {.735f, -.300f}, {.690f, -.285f}, {.640f, -.200f}}), k,
                  [&](float, float) { return .104f * w; }, .006f, dk);
            for (int i = 0; i < 6; i++) // slats in front of the radiator
                c.box(toMat3(axisAngle({1, 0, 0}, .35f)), P(k * .066f, seat - .105f - i * .031f, .748f), {.036f, .0026f, .011f}, dk, .0015f);
            for (int q = -1; q <= 1; q += 2)
                c.box(toMat3(axisAngle({1, 0, 0}, -.18f)), P(k * (.066f + q * .037f), seat - .183f, .745f), {.0035f, .098f, .012f}, dk, .002f);
            // shroud: one large part with a second, lower blade
            const PanelX sh = panel(c, O({{.485f, -.022f}, {.60f, .000f}, {.72f, -.004f}, {.80f, -.040f}, {f0, -.112f * d}, {f0 - .028f, -.168f * d}, {.79f, -.212f * d}, {.70f, -.262f * d}, {.640f, -.255f * d}, {.600f, -.175f * d}, {.50f, -.118f}}),
                                    k, wide, .018f, p1);
            panel(c, O({{.655f, -.235f * d}, {.735f, -.225f * d}, {.800f, -.196f * d}, {.765f, -.268f * d}, {.715f, -.335f * d}, {.672f, -.330f * d}}), k,
                  [&](float z, float y) { return wide(z, y) - .004f; }, .012f, p1);
            panel(c, O({{.585f, -.070f}, {.70f, -.072f}, {.80f, -.100f * d}, {f0 - .045f, -.140f * d}, {.78f, -.170f * d}, {.69f, -.190f * d}, {.635f, -.170f * d}}), k, lay(sh, .0014f), .0004f, p2);
            panel(c, O({{.60f, -.040f}, {.71f, -.042f}, {.80f, -.074f}, {f0 - .070f, -.108f * d}, {.77f, -.094f}, {.69f, -.062f}}), k, lay(sh, .0018f), .0004f, p3);
            screw(sh, .665f, -.022f);
            screw(sh, .690f, -.232f * d);
            screw(sh, .515f, -.075f);
            // side panel with the air box behind it
            const PanelX sp = panel(c, O({{-.055f, -.014f + E.tail}, {.08f, -.040f}, {.22f, -.058f}, {.38f, -.066f}, {.525f, -.064f}, {.548f, -.118f}, {.500f, -.190f}, {.420f, -.268f}, {.300f, -.300f}, {.195f, -.240f}, {.060f, -.115f}}),
                                    k, wide, .014f, p1);
            panel(c, O({{.055f, -.066f}, {.16f, -.074f}, {.30f, -.084f}, {.325f, -.120f}, {.300f, -.205f}, {.240f, -.222f}, {.140f, -.150f}}), k, lay(sp, .0014f), .0004f, p3);
            panel(c, O({{.345f, -.090f}, {.470f, -.088f}, {.505f, -.118f}, {.440f, -.190f}, {.385f, -.245f}, {.330f, -.262f}, {.325f, -.215f}, {.350f, -.140f}}), k, lay(sp, .0014f), .0004f, p2);
            for (int i = 0; i < 4; i++)
                slot(sp, .405f - i * .008f, -.125f - i * .024f, .026f - i * .003f, .0f);
            screw(sp, .475f, -.076f);
            screw(sp, .318f, -.278f);
            screw(sp, .070f, -.054f);
            // frame guard: rubber-studded plate along the spar, where the boot grips
            const PanelX fg = panel(c, O({{.385f, -.335f}, {.425f, -.320f}, {.432f, -.420f}, {.415f, -.530f}, {.375f, -.560f}, {.345f, -.520f}, {.372f, -.430f}}), k, [](float, float) { return .106f; }, .008f, dk);
            for (int i = 0; i < 7; i++)
                for (int j = 0; j < 2; j++) {
                    const float t = .392f + j * .018f - (i > 4 ? (i - 4) * .008f : 0), y = -.355f - i * .025f;
                    c.sphere(P(k * fg(Z(t), Y(seat + y)), seat + y, t), {.0022f, .0042f, .0042f}, MATTE, 6, 4);
                }
            Mat3 nb;
            nb.x = {0, 0, k > 0 ? -1.f : 1.f};
            nb.y = {0, 1, 0};
            nb.z = {(float)k, 0, 0};
            if (mx || sm)
                c.digits(s.number, nb, P(k * (sp(Z(.215f), Y(seat - .135f)) + .0060f), seat - .135f, .215f), .085f, INK);
            else if (const size_t nd = s.family.find_first_not_of("0123456789"); nd >= 2 && nd <= 4) // capacity class from the model name
                c.digits(s.family.substr(0, nd), nb, P(k * (sp(Z(.225f), Y(seat - .125f)) + .0060f), seat - .125f, .225f), .056f, INK);
        }
        if (en) { // side stand, folded up; plate holder and indicators under the tail
            c.tube({P(.105f, .335f, .36f), P(.135f, .355f, .20f), P(.150f, .345f, .08f)}, .010f, ALU, 8);
            c.box(P(.152f, .343f, .06f), {.020f, .006f, .024f}, ALU, .003f);
            c.loft({{Z(-.215f), Y(seat - .085f), .020f, .007f, 3}, {Z(-.155f), Y(seat + .002f + E.tail), .032f, .012f, 3}}, BLACK, 10);
            c.box(toMat3(axisAngle({1, 0, 0}, .45f)), P(0, seat - .125f, -.225f), {.060f, .058f, .003f}, PLATE, .003f);
            for (int k = -1; k <= 1; k += 2) {
                c.cyl(P(k * .028f, seat - .035f, -.165f), P(k * .080f, seat - .035f, -.17f), .005f, .005f, BLACK, 6);
                c.sphere(P(k * .092f, seat - .035f, -.17f), {.015f, .010f, .012f}, ORANGE, 10, 6);
            }
        }
        c.loft({{Z(-.205f), Y(seat + .044f + E.tail), .040f, .008f, 3},
                {Z(-.10f), Y(seat + .022f + E.tail * .6f), .066f * E.slim, .021f, 2.6f},
                {Z(.06f), Y(seat - .020f), .075f, .018f, 3},
                {Z(.20f), Y(seat - .055f), .070f, .018f, 3}},
               p1, 16, true, nullptr, 4);
        tailp = P(0, seat + .02f, -.16f);
        if (en || sm) {
            c.loft({{Z(-.196f), Y(seat + .020f + E.tail), .030f, .014f, 3}, {Z(-.10f), Y(seat - .004f + E.tail * .6f), .044f, .020f, 3}}, BLACK, 14);
            c.box(P(0, seat + .020f + E.tail, -.198f), {.026f, .009f, .006f}, TAILL, .004f);
        }
        o.seat = P(0, seat, .30f);
        o.torsoLean = .28f;
    } else if (sb) {
        c.loft(
            {{Z(.42f), Y(seat - .02f), .075f, .05f, 3},
             {Z(.52f), Y(seat + .055f), .125f, .105f, 2.6f},
             {Z(.66f), Y(seat + .07f), .135f, .105f, 2.6f},
             {Z(.78f), Y(seat + .045f), .095f, .075f, 2.6f}},
            p1, 24, true, [&](float t, float a) { return std::sin(a) < -.1f ? p2
                                                         : t > .9f          ? p2
                                                                            : p1; }, 6);
        c.cyl(P(0, seat + .165f, .64f), P(0, seat + .180f, .64f), .036f, .034f, DARKMET, 20);
        c.loft({{Z(.17f), Y(seat + .035f), .115f, .022f, 3},
                {Z(.30f), Y(seat - .012f), .13f, .022f, 3},
                {Z(.44f), Y(seat - .004f), .078f, .024f, 3}},
               SEATM, 18, true, nullptr, 5);
        c.loft(
            {{Z(-.14f), Y(seat + .135f), .026f, .016f, 2.6f},
             {Z(-.05f), Y(seat + .115f), .070f, .040f, 2.6f},
             {Z(.08f), Y(seat + .070f), .105f, .058f, 2.6f},
             {Z(.18f), Y(seat + .010f), .115f, .052f, 2.6f},
             {Z(.34f), Y(seat - .055f), .095f, .040f, 2.6f}},
            p1, 20, true, [&](float t, float a) { return std::sin(a) < -.2f              ? p2
                                                         : t < .42f && std::sin(a) > .6f ? p3
                                                                                         : p1; }, 5);
        c.box(P(0, seat + .118f, -.118f), {.036f, .010f, .012f}, TAILL, .004f);
        tailp = P(0, seat + .12f, -.14f);
        float ny = hy + .02f, nz = head.z + .10f;
        c.loft(
            {{nz - .16f, ny - .02f, .205f, .115f, 2.6f},
             {nz + .02f, ny - .025f, .190f, .120f, 2.5f},
             {nz + .16f, ny - .065f, .140f, .085f, 2.4f},
             {nz + .275f, ny - .125f, .060f, .036f, 2.2f},
             {nz + .305f, ny - .142f, .014f, .010f, 2}},
            p1, 26, false,
            [&](float t, float a) { return std::sin(a) < -.45f                         ? p2
                                           : t > .55f && std::fabs(std::cos(a)) < .35f ? p3
                                                                                       : p1; }, 6);
        Mat gl = GLASS;
        c.loft({{nz - .10f, ny + .115f, .150f, .075f, 2.2f},
                {nz + .02f, ny + .075f, .145f, .080f, 2.2f},
                {nz + .15f, ny + .005f, .105f, .050f, 2.2f}},
               gl, 20, false, nullptr, 5);
        for (int k = -1; k <= 1; k += 2) {
            c.loft(
                {{nz + .13f, ny - .075f, .034f, .014f, 2.4f, k * .088f}, {nz + .215f, ny - .100f, .022f, .010f, 2.4f, k * .064f}},
                LAMP, 12);
            c.loft(
                {{Z(.40f), Y(.36f), .008f, .10f, 3, k * .150f},
                 {Z(.54f), Y(.42f), .016f, .235f, 3, k * .186f},
                 {Z(.70f), Y(.50f), .018f, .265f, 3, k * .205f},
                 {Z(.80f), Y(.64f), .016f, .190f, 3, k * .200f},
                 {Z(.88f), Y(.76f), .010f, .10f, 3, k * .185f}},
                p1, 18, true, [&](float t, float a) { return std::sin(a) < -.35f ? p2
                                                             : t < .30f          ? p3
                                                                                 : p1; }, 6);
            Mat3 nb;
            nb.x = {0, 0, k > 0 ? -1.f : 1.f};
            nb.y = {0, 1, 0};
            nb.z = {(float)k, 0, 0};
            c.digits(s.number, nb, P(k * .2265f, .50f, .685f), .13f, PLATE);
            c.box(P(k * .245f, .60f, .80f), {.030f, .006f, .05f}, BLACK, .004f);
        } // winglets
        c.loft({{Z(.36f), Y(.17f), .10f, .045f, 3},
                {Z(.52f), Y(.155f), .155f, .055f, 3},
                {Z(.68f), Y(.21f), .165f, .060f, 3},
                {Z(.76f), Y(.28f), .12f, .05f, 3}},
               p2, 18, true, nullptr, 5);
        o.headlight = {0, ny - .09f, nz + .25f};
        o.seat = P(0, seat, .28f);
        o.torsoLean = .92f;
    } else if (nk || st) {
        c.loft(
            {{Z(.42f), Y(seat - .02f), .070f, .05f, 3},
             {Z(.52f), Y(seat + .045f), .125f, .095f, 2.6f},
             {Z(.66f), Y(seat + .065f), .142f, .100f, 2.6f},
             {Z(.80f), Y(seat + .025f), .085f, .07f, 2.6f}},
            p1, 24, true, [&](float t, float a) { return std::sin(a) < -.15f             ? p2
                                                         : std::fabs(std::sin(a)) < .25f ? p3
                                                                                         : p1; },
            6);
        c.cyl(P(0, seat + .150f, .64f), P(0, seat + .165f, .64f), .034f, .032f, DARKMET, 20);
        for (int k = -1; k <= 1; k += 2)
            c.loft({{Z(.56f), Y(seat - .06f), .010f, .055f, 3, k * .125f},
                    {Z(.70f), Y(seat - .07f), .018f, .10f, 3, k * .160f},
                    {Z(.82f), Y(seat - .13f), .012f, .055f, 3, k * .175f}},
                   p2, 14, true, nullptr, 5);
        c.loft({{Z(.10f), Y(seat + .060f), .095f, .026f, 3},
                {Z(.20f), Y(seat + .020f), .115f, .030f, 3},
                {Z(.32f), Y(seat - .012f), .125f, .025f, 3},
                {Z(.45f), Y(seat - .002f), .075f, .024f, 3}},
               SEATM, 18, true, nullptr, 5);
        c.loft({{Z(-.06f), Y(seat + .085f), .030f, .020f, 2.6f},
                {Z(.06f), Y(seat + .040f), .080f, .036f, 2.6f},
                {Z(.20f), Y(seat - .025f), .105f, .040f, 2.6f},
                {Z(.34f), Y(seat - .06f), .09f, .035f, 2.6f}},
               p1, 18, true, nullptr, 5);
        c.box(P(0, seat + .078f, -.052f), {.036f, .010f, .012f}, TAILL, .004f);
        tailp = P(0, seat + .08f, -.07f);
        if (st) {
            for (int k = -1; k <= 1; k += 2)
                c.tube({P(k * .10f, .55f, .10f), P(k * .11f, .50f, -.16f), P(k * .06f, .46f, -.26f)}, .014f, p3, 10);
            c.cyl(P(-.07f, .46f, -.26f), P(.07f, .46f, -.26f), .016f, .016f, p3, 10);
            for (int k = -1; k <= 1; k += 2)
                c.tube({P(k * .10f, .60f, .62f), P(k * .26f, .52f, .64f), P(k * .26f, .36f, .54f), P(k * .11f, .32f, .46f)},
                       .014f, p3, 10);
        }
        f.loft({{perp + .02f, -.045f, .10f, .085f, 2.6f},
                {perp + .10f, -.055f, .098f, .085f, 2.6f},
                {perp + .155f, -.07f, .062f, .055f, 2.6f}},
               p1, 20);
        f.loft({{perp + .10f, -.045f, .080f, .032f, 2.6f},
                {perp + .150f, -.055f, .060f, .024f, 2.6f},
                {perp + .166f, -.058f, .044f, .016f, 2.6f}},
               LAMP, 16);
        f.loft({{perp - .0f, .065f, .075f, .012f, 2.4f}, {perp + .06f, .045f, .08f, .025f, 2.4f}}, GLASS, 14);
        c.loft({{Z(.42f), Y(.18f), .085f, .028f, 3}, {Z(.64f), Y(.19f), .115f, .040f, 3}, {Z(.72f), Y(.26f), .07f, .03f, 3}}, p1,
               14);
        o.headlight = head + Vec3{0, -.055f, perp + .17f};
        o.seat = P(0, seat, .30f);
        o.torsoLean = st ? .24f : .36f;
    } else if (ad) {
        c.loft(
            {{Z(.42f), Y(seat - .02f), .080f, .06f, 3},
             {Z(.52f), Y(seat + .05f), .150f, .120f, 2.6f},
             {Z(.66f), Y(seat + .06f), .190f, .145f, 2.6f},
             {Z(.80f), Y(seat + .03f), .125f, .105f, 2.6f}},
            p1, 24, true, [&](float t, float a) { return std::sin(a) < -.1f ? p2
                                                         : t < .2f          ? p2
                                                                            : p1; }, 6);
        for (int k = -1; k <= 1; k += 2) {
            c.loft({{Z(.56f), Y(seat - .10f), .012f, .10f, 3, k * .175f},
                    {Z(.72f), Y(seat - .08f), .020f, .15f, 3, k * .205f},
                    {Z(.84f), Y(seat - .10f), .012f, .09f, 3, k * .190f}},
                   p2, 14, true, nullptr, 5);
            c.tube({P(k * .12f, .62f, .76f), P(k * .27f, .56f, .70f), P(k * .28f, .34f, .60f), P(k * .13f, .27f, .48f)}, .014f,
                   STEEL, 10);
            Mat pn = ALU;
            pn.rough = .5f;
            c.box(P(k * .285f, seat - .20f, -.01f), {.105f, .165f, .21f}, pn, .018f);
            c.box(P(k * .285f, seat - .035f, -.01f), {.109f, .012f, .214f}, BLACK, .008f);
        }
        c.loft({{Z(-.02f), Y(seat + .055f), .115f, .028f, 3},
                {Z(.16f), Y(seat + .040f), .13f, .034f, 3},
                {Z(.22f), Y(seat - .008f), .14f, .030f, 3},
                {Z(.36f), Y(seat - .012f), .13f, .03f, 3},
                {Z(.47f), Y(seat + .005f), .085f, .028f, 3}},
               SEATM, 18, true, nullptr, 5);
        c.tube({P(-.10f, seat + .06f, .08f), P(-.115f, seat + .085f, -.08f), P(0, seat + .085f, -.13f),
                P(.115f, seat + .085f, -.08f), P(.10f, seat + .06f, .08f)},
               .011f, BLACK, 8);
        c.box(P(0, seat + .02f, -.10f), {.05f, .014f, .012f}, TAILL, .004f);
        tailp = P(0, seat + .02f, -.12f);
        c.loft({{Z(.40f), Y(ey - .135f), .12f, .010f, 4},
                {Z(.60f), Y(ey - .115f), .13f, .012f, 4},
                {Z(.70f), Y(ey - .03f), .11f, .012f, 4}},
               ALU, 12);
        float ny = hy + .03f, nz = head.z + perp;
        c.loft({{nz - .08f, ny - .01f, .16f, .10f, 2.6f},
                {nz + .06f, ny - .02f, .145f, .10f, 2.6f},
                {nz + .15f, ny - .05f, .095f, .065f, 2.6f}},
               p1, 22, true, nullptr, 5);
        for (int k = -1; k <= 1; k += 2)
            c.sphere({k * .058f, ny - .035f, nz + .115f}, {.050f, .042f, .032f}, LAMP, 16, 8);
        std::vector<Vec3> w;
        for (int r = 0; r < 6; r++)
            for (int k = 0; k < 9; k++) {
                float u = (k - 4) / 4.f, v = r / 5.f;
                w.push_back({u * (.17f - .03f * v), ny + .07f + v * .30f, nz + .07f - v * .15f - u * u * .06f});
            }
        Mat gl = GLASS;
        gl.c = {.25f, .28f, .32f};
        c.grid(w, 6, 9, false, false, [&](int, int) { return gl; });
        c.grid(w, 6, 9, false, false, [&](int, int) { return gl; }, true);
        o.headlight = {0, ny - .03f, nz + .16f};
        o.seat = P(0, seat, .32f);
        o.torsoLean = .16f;
    } else { // trial: almost nothing there
        c.loft(
            {{Z(-.12f), Y(seat + .055f), .030f, .006f, 3},
             {Z(.02f), Y(seat + .015f), .058f, .012f, 3},
             {Z(.20f), Y(seat - .05f), .065f, .020f, 3},
             {Z(.42f), Y(seat - .055f), .055f, .032f, 3},
             {Z(.58f), Y(seat + .02f), .060f, .055f, 2.6f},
             {Z(.72f), Y(seat + .10f), .050f, .045f, 2.6f}},
            p1, 18, true, [&](float t, float a) { return std::sin(a) < -.1f   ? p2
                                                         : t > .4f && t < .6f ? p3
                                                                              : p1; }, 6);
        Mat3 pr = toMat3(axisAngle({1, 0, 0}, -.3f));
        f.box(pr, {0, .02f, perp + .07f}, {.07f, .075f, .008f}, p1, .006f);
        f.digits(s.number, pr, Vec3{0, .02f, perp + .07f} + pr.z * .010f, .09f, PLATE);
        c.box(P(0, ey - .125f, .46f), {.085f, .012f, .17f}, ALU, .008f);
        tailp = P(0, seat + .03f, -.1f);
        o.headlight = head + Vec3{0, .02f, perp + .1f};
        o.seat = P(0, seat + .02f, .30f);
        o.torsoLean = .30f;
    }
    if (nk || ad) {
        c.box(P(0, seat - .12f, -.10f), {.012f, .10f, .006f}, BLACK);
        c.box(P(0, seat - .20f, -.13f), {.09f, .055f, .004f}, PLATE);
        for (int k = -1; k <= 1; k += 2)
            c.sphere(P(k * .10f, seat - .06f, -.09f), {.016f, .014f, .03f}, ORANGE, 10, 6);
    }
    o.tail = tailp;
    return o;
}

// ---------------------------------------------------------------- rider. Each part points along +Y from its joint; +Z is its front.
RiderModel buildRider(bool dirt) {
    RiderModel r;
    Mat jersey = paint(1, .85f), pants = paint(2, .85f), acc = paint(3, .8f), leather = paint(1, .42f), leather2 = paint(2, .42f),
        glove = BLACK, boot = dirt ? PLATE : BLACK;
    glove.rough = .7f;
    Mat a = dirt ? jersey : leather, b = dirt ? pants : leather2;
    float k = dirt ? 1.10f : 1.f;
    auto limb = [](MeshData& m, std::vector<Sec> s, const Mat& mt, const std::function<Mat(float, float)>& p = nullptr) {
        MeshData t;
        t.loft(s, mt, 16, true, p, 4);
        Mat3 rot;
        rot.x = {-1, 0, 0};
        rot.y = {0, 0, 1};
        rot.z = {0, 1, 0};
        m.append(t, mat4(rot, {}));
    }; // loft Z -> limb Y, loft Y -> limb front Z
    using namespace dim;
    limb(r.part[RP_PELVIS],
         {{-.12f, 0, .125f * k, .090f, 2.4f},
          {-.04f, -.008f, .165f * k, .118f, 2.5f},
          {.06f, 0, .155f * k, .105f, 2.5f},
          {.15f, .004f, .135f * k, .092f, 2.5f}},
         b);
    limb(r.part[RP_CHEST],
         {{-.06f, 0, .135f * k, .090f, 2.5f},
          {.08f, .004f, .145f * k, .098f, 2.5f},
          {.20f, .008f, .175f * k, .115f, 2.6f},
          {.32f, .002f, .190f * k, .115f, 2.6f},
          {.41f, -.008f, .150f * k, .085f, 2.4f},
          {.47f, -.006f, .062f, .060f, 2}},
         a, [&](float t, float an) {
             return t > .45f && t < .62f ? acc : t < .12f ? b : (std::fabs(std::cos(an)) > .93f ? b : a);
         });
    if (!dirt)
        limb(r.part[RP_CHEST],
             {{.20f, -.105f, .030f, .020f, 2.4f},
              {.30f, -.150f, .058f, .042f, 2.4f},
              {.42f, -.125f, .050f, .046f, 2.4f},
              {.47f, -.075f, .030f, .020f, 2.4f}},
             leather2);
    else {
        Mat nb = BLACK;
        r.part[RP_CHEST].lathe({0, .435f, 0}, {0, 1, 0}, {{.135f, -.012f}, {.150f, .012f}, {.112f, .024f}, {.095f, 0}}, nb, 26,
                               true);
    }
    MeshData& h = r.part[RP_HEAD];
    Mat hs = paint(3, .22f), h1 = paint(1, .22f);
    if (dirt) {
        h.sphere({0, .135f, -.004f}, {.120f, .135f, .140f}, hs, 26, 18);
        limb(h, {{.02f, .085f, .070f, .060f, 2.6f}, {.055f, .125f, .074f, .066f, 2.6f}, {.095f, .110f, .078f, .060f, 2.6f}}, h1);
        for (int i = -1; i <= 1; i++)
            h.box({i * .032f, .055f, .186f}, {.010f, .018f, .006f}, INK);
        Mat3 v = toMat3(axisAngle({1, 0, 0}, -.18f));
        MeshData pk;
        pk.loft({{.0f, 0, .108f, .012f, 3}, {.09f, .006f, .100f, .012f, 3}, {.175f, -.002f, .070f, .007f, 3}}, h1, 16);
        h.append(pk, mat4(v, {0, .215f, .07f}));
        Mat gog = GLASS;
        gog.c = {.32f, .24f, .10f};
        gog.metal = .6f;
        h.sphere({0, .140f, .062f}, {.098f, .052f, .085f}, gog, 22, 12);
        Mat strap = BLACK;
        h.lathe({0, .140f, -.004f}, {0, 1, 0}, {{.1215f, -.018f}, {.1225f, .018f}, {.115f, 0}}, strap, 30, true);
    } else {
        h.sphere({0, .135f, -.004f}, {.122f, .138f, .145f}, hs, 28, 20);
        limb(h, {{.025f, .055f, .088f, .088f, 2.6f}, {.07f, .060f, .098f, .092f, 2.6f}, {.10f, .055f, .100f, .088f, 2.6f}}, hs);
        Mat vis = GLASS;
        vis.metal = .5f;
        h.sphere({0, .148f, .020f}, {.1135f, .056f, .131f}, vis, 26, 14);
        h.lathe({0, .215f, -.004f}, {0, 1, 0}, {{.098f, -.012f}, {.087f, .012f}, {.080f, 0}}, h1, 28, true);
        limb(h, {{.17f, -.120f, .030f, .012f, 2.4f}, {.23f, -.105f, .036f, .020f, 2.4f}, {.255f, -.08f, .020f, .012f, 2.4f}}, h1);
    }
    h.cyl({0, -.09f, -.005f}, {0, .05f, 0}, .055f, .055f, BLACK, 14);
    limb(r.part[RP_UARM],
         {{-.045f, 0, .058f * k, .060f * k, 2},
          {.03f, 0, .064f * k, .064f * k, 2},
          {.15f, 0, .054f * k, .056f * k, 2},
          {UARM, 0, .044f * k, .046f * k, 2},
          {UARM + .03f, 0, .034f, .036f, 2}},
         a, [&](float t, float) { return t > .30f && t < .46f ? acc : a; });
    limb(r.part[RP_FARM],
         {{-.035f, -.003f, .040f * k, .044f * k, 2},
          {.05f, 0, .046f * k, .048f * k, 2},
          {.16f, 0, .036f * k, .038f * k, 2},
          {FARM, 0, .029f, .031f, 2}},
         a, [&](float t, float) { return t < .30f && !dirt ? acc : a; });
    limb(r.part[RP_HAND],
         {{-.05f, 0, .034f, .032f, 2.4f},
          {0, .004f, .042f, .026f, 2.6f},
          {.05f, .010f, .044f, .022f, 2.6f},
          {.085f, .004f, .040f, .024f, 2.6f}},
         glove);
    r.part[RP_HAND].tube({{0, .06f, .030f}, {0, .095f, .028f}, {0, .105f, -.004f}, {0, .080f, -.026f}}, .021f, glove, 8);
    limb(r.part[RP_THIGH],
         {{-.07f, 0, .078f * k, .088f * k, 2.2f},
          {.05f, 0, .088f * k, .096f * k, 2.2f},
          {.22f, .004f, .074f * k, .080f * k, 2.2f},
          {THIGH, .006f, .056f * k, .060f * k, 2.2f},
          {THIGH + .035f, .004f, .040f, .046f, 2.2f}},
         b, [&](float t, float an) { return t > .38f && t < .56f && std::fabs(std::cos(an)) > .4f ? acc : b; });
    limb(r.part[RP_SHIN],
         {{-.045f, .012f, .054f * k, .058f * k, 2.2f},
          {.03f, .010f, .060f * k, .062f * k, 2.2f},
          {.10f, -.004f, .058f, .062f, 2.2f},
          {.20f, -.008f, .055f, .060f, 2.4f},
          {.34f, -.004f, .046f, .052f, 2.4f},
          {SHIN, 0, .044f, .050f, 2.4f}},
         b, [&](float t, float) { return t > .36f ? boot : b; });
    if (dirt)
        for (int i = 0; i < 3; i++)
            r.part[RP_SHIN].box({.054f, .20f + i * .075f, .01f}, {.008f, .011f, .03f}, i == 1 ? acc : BLACK, .004f);
    else
        r.part[RP_SHIN].sphere({0, -.01f, .035f}, {.045f, .055f, .04f}, acc, 14, 8);
    MeshData& bt = r.part[RP_BOOT];
    bt.loft({{-.075f, -.035f, .036f, .042f, 3},
             {-.02f, -.020f, .043f, .058f, 3},
             {.06f, -.038f, .047f, .042f, 3},
             {.14f, -.050f, .048f, .030f, 3},
             {.185f, -.056f, .034f, .020f, 3}},
            boot, 16, true, nullptr, 4);
    bt.loft({{-.08f, -.082f, .040f, .010f, 4}, {.05f, -.084f, .046f, .010f, 4}, {.18f, -.080f, .036f, .008f, 4}}, RUBBER, 12);
    if (dirt)
        bt.box({0, -.052f, .185f}, {.034f, .018f, .012f}, STEEL, .006f);
    return r;
}

// ---------------------------------------------------------------- vegetation. aM = (u, v, flutter, leaf flag)
static void leafCard(MeshData& m, Vec3 c, Vec3 u, Vec3 w, Vec3 nrm, int cell, Vec3 col, float ao) {
    Mat k;
    k.c = col;
    k.ao = ao;
    float U = (cell & 1) * .5f, V = (cell >> 1) * .5f;
    Vec3 P[4] = {c - u - w, c + u - w, c + u + w, c - u + w};
    float uv[4][2] = {{U + .004f, V + .004f}, {U + .496f, V + .004f}, {U + .496f, V + .496f}, {U + .004f, V + .496f}};
    uint32_t q = (uint32_t)m.v.size();
    for (int i = 0; i < 4; i++) {
        m.vert(P[i], normalize(nrm + (P[i] - c) * .5f), k);
        auto& x = m.v.back();
        x.m[0] = u8(uv[i][0]);
        x.m[1] = u8(uv[i][1]);
        x.m[2] = i > 1 ? 255 : 60;
        x.m[3] = 255;
    }
    m.i.insert(m.i.end(), {q, q + 1, q + 2, q, q + 2, q + 3});
}

MeshData buildTree(int kind, TreeVtxInfo& inf) {
    MeshData m;
    Rng r(91 + kind * 7);
    Mat bark;
    bark.c = {.36f, .29f, .23f};
    auto fix = [&] {
        for (auto& x : m.v)
            if (x.m[3] != 255)
                x.m[2] = x.m[3] = 0;
    };
    if (kind == TREE_PINE) {
        float H = 11;
        m.cyl({0, -.3f, 0}, {0, H * .55f, 0}, .19f, .10f, bark, 8, false);
        m.cyl({0, H * .55f, 0}, {0, H * .97f, 0}, .10f, .02f, bark, 6, false);
        fix();
        int L = 13;
        for (int i = 0; i < L; i++) {
            float t = i / float(L - 1), y = lerpf(1.5f, H * .95f, t),
                  R = lerpf(2.35f, .35f, std::pow(t, .85f)) * r.range(.88f, 1.1f);
            int n = i > L - 4 ? 4 : 6;
            for (int k = 0; k < n; k++) {
                float a = (k + (i & 1) * .5f + r.range(-.15f, .15f)) * 2 * PI / n;
                Vec3 d{std::cos(a), 0, std::sin(a)}, dn = normalize(d + Vec3{0, -.38f - .15f * (1 - t), 0}), sd{-d.z, 0, d.x};
                leafCard(m, Vec3{0, y, 0} + dn * R * .5f, sd * (R * .46f), dn * (R * .54f),
                         normalize(d * .75f + Vec3{0, .75f, 0}), 0, {.27f, .37f, .22f}, .45f + .5f * t + .05f);
            }
        }
        leafCard(m, {0, H * .97f, 0}, {.3f, 0, 0}, {0, .55f, 0}, {0, .6f, .8f}, 0, {.29f, .39f, .23f}, 1);
    } else if (kind == TREE_BROAD) {
        float H = 8.6f;
        m.cyl({0, -.3f, 0}, {.12f, 3.1f, .05f}, .23f, .15f, bark, 9, false);
        for (int i = 0; i < 6; i++) {
            float a = i * 1.05f + r.f() * .5f;
            m.cyl({.12f, 2.5f + i * .12f, .05f}, {std::cos(a) * 1.6f, 4.6f + r.f() * 1.6f, std::sin(a) * 1.6f}, .085f, .03f, bark,
                  6, false);
        }
        fix();
        Vec3 cc{0, 5.7f, 0}, rad{2.75f, 2.7f, 2.75f};
        for (int i = 0; i < 74; i++) {
            float z = 1 - 2 * (i + .5f) / 74, a = i * 2.39996f, q = std::sqrt(1 - z * z);
            Vec3 d{std::cos(a) * q, z, std::sin(a) * q};
            float rr = r.range(.68f, 1.02f) * (1 + .16f * std::sin(a * 2 + z * 4));
            Vec3 p = cc + d * rad * rr;
            if (p.y < 2.6f)
                continue;
            Mat3 b = basisZ(normalize(d + Vec3{r.range(-.7f, .7f), r.range(-.4f, .4f), r.range(-.7f, .7f)}), {0, 1, 0});
            float ro = r.f() * 6.28f, s = r.range(.85f, 1.2f);
            leafCard(m, p, (b.x * std::cos(ro) + b.y * std::sin(ro)) * s, (b.y * std::cos(ro) - b.x * std::sin(ro)) * s,
                     normalize(d + Vec3{0, .25f, 0}), 1, {.37f, .44f, .22f},
                     clampf(.48f + .42f * (p.y - 3) / 5 + .1f * (rr - .7f), .35f, 1));
        }
        (void)H;
    } else if (kind == TREE_BUSH) {
        for (int i = 0; i < 16; i++) {
            float a = i * 2.4f, q = std::sqrt((i + .5f) / 16) * .75f;
            Vec3 d{std::cos(a) * q, .35f + .45f * (1 - q), std::sin(a) * q};
            Mat3 b = basisZ(normalize(Vec3{d.x, .3f, d.z} + Vec3{r.range(-.4f, .4f), 0, r.range(-.4f, .4f)}), {0, 1, 0});
            leafCard(m, d, b.x * .48f, b.y * .44f, normalize(Vec3{d.x, .8f, d.z}), i % 3 ? 1 : 2, {.36f, .42f, .22f},
                     .55f + .4f * d.y);
        }
    } else {
        Mat rk;
        rk.c = {.50f, .48f, .45f};
        rk.rough = .92f;
        const int S = 12, R = 8;
        std::vector<Vec3> p;
        for (int k = 0; k <= R; k++)
            for (int s = 0; s < S; s++) {
                float a = -PI / 2 + PI * k / R, b = s * 2 * PI / S;
                Vec3 d{std::cos(a) * std::cos(b), std::sin(a), std::cos(a) * std::sin(b)};
                float n =
                    1 + .22f * vnoise(d.x * 1.7f + 5, d.y * 1.7f + d.z * 2.1f, 5) + .10f * vnoise(d.x * 4, d.z * 4 + d.y * 3, 6);
                p.push_back(d * Vec3{.75f, .52f, .62f} * n + Vec3{0, .16f, 0});
            }
        m.grid(p, R + 1, S, true, false, [&](int, int) { return rk; }, true);
        fix();
    }
    Vec3 a, b;
    m.bounds(a, b);
    inf.hw = std::max({-a.x, b.x, -a.z, b.z});
    inf.h = b.y;
    return m;
}

std::vector<uint8_t> leafTexture(int n) { // 2 x 2 atlas: needles, broad leaves, thin leaves
    std::vector<uint8_t> t((size_t)n * n * 4, 0);
    Rng r(4242);
    int c = n / 2;
    auto dot2 = [&](int cx, int cy, int cell, float v) {
        int ox = (cell & 1) * c, oy = (cell >> 1) * c;
        if (cx < 1 || cy < 1 || cx >= c - 1 || cy >= c - 1)
            return;
        uint8_t* p = &t[((size_t)(oy + cy) * n + ox + cx) * 4];
        p[0] = u8(v * .98f);
        p[1] = u8(v);
        p[2] = u8(v * .88f);
        p[3] = 255;
    };
    for (size_t i = 0; i < t.size(); i += 4) {
        t[i] = 150;
        t[i + 1] = 160;
        t[i + 2] = 130;
    }
    auto leaf = [&](float x, float y, float a, float len, float w, int cell, float v) {
        float ca = std::cos(a), sa = std::sin(a);
        for (float u = 0; u < 1; u += .4f / len) {
            float hw = w * std::pow(std::sin(PI * std::pow(u, .8f)), .8f);
            for (float q = -hw; q <= hw; q += .45f) {
                float shade = v * (.82f + .18f * u) * (std::fabs(q) < .7f && w > 3 ? 1.15f : 1.f) * (q > 0 ? 1.f : .9f);
                dot2((int)(x + ca * u * len - sa * q), (int)(y + sa * u * len + ca * q), cell, shade);
            }
        }
    };
    float S = c / 256.f;
    for (int i = 0; i < 26; i++) {
        float t2 = i / 25.f, y = c * (.97f - t2 * .92f), sp = c * .46f * (1 - t2 * .75f);
        y = c - y;
        for (int sd = -1; sd <= 1; sd += 2) {
            float a = sd > 0 ? .55f : PI - .55f;
            for (float q = 0; q < sp; q += 5 * S) {
                float x = c * .5f + std::cos(a) * q, yy = y + std::sin(a) * q * .55f;
                for (int k = -1; k <= 1; k++)
                    leaf(x, yy, a + k * .75f, 24 * S * r.range(.7f, 1.1f), 2.1f * S, 0, r.range(.55f, 1.f));
            }
        }
    }
    leaf(c * .5f, 2, PI / 2, c * .95f, 3 * S, 0, .45f);
    for (int i = 0; i < 230; i++) {
        float a = r.f() * 2 * PI, q = std::sqrt(r.f()) * c * .40f;
        leaf(c * .5f + std::cos(a) * q, c * .5f + std::sin(a) * q, a + r.range(-1.2f, 1.2f), 34 * S * r.range(.7f, 1.2f), 9 * S,
             1, r.range(.5f, 1.f));
    }
    for (int i = 0; i < 120; i++)
        leaf(c * r.range(.25f, .75f), c * r.range(0, .3f), PI / 2 + r.range(-.7f, .7f), c * r.range(.3f, .68f), 4.5f * S, 2,
             r.range(.5f, 1.f));
    return t;
}

// ---------------------------------------------------------------- props: unit box (half size 1) scaled per instance, or real size when noted in renderer
MeshData buildProp(int kind, int v) {
    MeshData m;
    Mat wood{{.52f, .40f, .28f}, .85f}, conc{{.66f, .65f, .63f}, .9f}, white{{.90f, .90f, .89f}, .5f},
        red{{.80f, .12f, .10f}, .5f}, galv{{.72f, .74f, .76f}, .45f, .85f};
    switch (kind) {
    case OBS_RAIL:
        m.loft({{-2.02f, .62f, .012f, .155f, 5, 0}, {2.02f, .62f, .012f, .155f, 5, 0}}, galv, 12);
        m.box({.022f, .62f, 0}, {.012f, .045f, 2.02f}, galv);
        m.box({-.05f, .28f, 0}, {.045f, .45f, .05f}, galv);
        break;
    case OBS_POST:
        m.box({0, .5f, 0}, {.06f, .52f, .035f}, white, .015f);
        m.box({0, .80f, 0}, {.0615f, .08f, .0365f}, INK);
        {
            Mat rf{{.98f, .60f, .12f}, .3f, 0, .12f};
            if (v)
                rf.c = {.97f, .97f, .97f};
            m.box({0, .80f, 0}, {.028f, .055f, .038f}, rf);
        }
        break;
    case OBS_BALE: {
        Mat hay{{.80f, .68f, .38f}, .95f};
        m.box({0, .45f, 0}, {.45f, .47f, 1.08f}, hay, .07f);
        for (int i = -1; i <= 1; i += 2)
            m.box({0, .45f, i * .45f}, {.46f, .475f, .012f}, v ? red : wood);
        break;
    }
    case OBS_TYREWALL:
        for (int i = 0; i < 2; i++)
            for (int k = 0; k < 4; k++)
                m.lathe({0, .13f + k * .25f, (i - .5f) * 1.06f}, {0, 1, 0},
                        {{.30f, -.10f}, {.46f, -.12f}, {.52f, -.06f}, {.52f, .06f}, {.46f, .12f}, {.30f, .10f}},
                        k == 1 || k == 3 ? (v ? red : white) : RUBBER, 16, true);
        break;
    case OBS_CONE: {
        Mat o{{.98f, .42f, .08f}, .5f};
        m.box({0, .015f, 0}, {.14f, .015f, .14f}, o, .01f);
        m.cyl({0, .03f, 0}, {0, .23f, 0}, .095f, .058f, o, 16);
        m.cyl({0, .23f, 0}, {0, .33f, 0}, .058f, .038f, white, 16);
        m.cyl({0, .33f, 0}, {0, .47f, 0}, .038f, .014f, o, 16);
        break;
    }
    case OBS_LOG: {
        Mat bk{{.40f, .31f, .23f}, .95f};
        std::vector<Vec3> p;
        for (int k = 0; k < 10; k++)
            for (int s = 0; s < 14; s++) {
                float a = s * 2 * PI / 14, n = 1 + .05f * vnoise(k * .9f, a * 2 + v, 3);
                p.push_back({(k / 9.f - .5f) * 2, (1 + std::sin(a) * n), std::cos(a) * n});
            }
        m.grid(p, 10, 14, true, false, [&](int, int) { return bk; });
        for (int e = -1; e <= 1; e += 2)
            m.cyl({e * .995f, 1, 0}, {e * 1.003f, 1, 0}, .97f, .97f, wood, 14);
        break;
    }
    case OBS_ROCK: {
        Mat rk{{.52f, .50f, .47f}, .92f};
        std::vector<Vec3> p;
        for (int k = 0; k <= 9; k++)
            for (int s = 0; s < 18; s++) {
                float a = (k / 9.f) * PI / 2, b = s * 2 * PI / 18;
                float n = 1 + .02f * vnoise(std::cos(b) * 3 + v, std::sin(b) * 3 + k * .5f, 8);
                p.push_back({std::cos(a) * std::cos(b) * n, std::sin(a) * 2 * n, std::cos(a) * std::sin(b) * n});
            }
        m.grid(
            p, 10, 18, true, false,
            [&](int k, int s) {
                Mat q = rk;
                q.c = q.c * (.9f + .14f * hash01(k, s, v));
                return q;
            },
            true);
        break;
    }
    case OBS_BOX:
        m.box({0, 1, 0}, {1, 1, 1}, v ? conc : wood);
        break;
    case OBS_RAMP: {
        const int n = v ? 12 : 1;
        auto h = [&](float t) {
            return v ? 2 * t * t : 2 * t;
        };
        Mat ply{{.70f, .56f, .38f}, .8f}, sd = v ? red : BLACK;
        for (int i = 0; i < n; i++) {
            float a = i / float(n), b = (i + 1) / float(n), za = a * 2 - 1, zb = b * 2 - 1;
            m.quad({1, h(a), za}, {-1, h(a), za}, {-1, h(b), zb}, {1, h(b), zb}, ply);
            m.quad({1, 0, za}, {1, h(a), za}, {1, h(b), zb}, {1, 0, zb}, sd);
            m.quad({-1, h(a), za}, {-1, 0, za}, {-1, 0, zb}, {-1, h(b), zb}, sd);
        }
        m.quad({1, 0, 1}, {1, 2, 1}, {-1, 2, 1}, {-1, 0, 1}, sd);
        break;
    }
    case OBS_CONTAINER: {
        Mat c{{.16f, .34f, .56f}, .55f, .1f};
        if (v % 3 == 1)
            c.c = {.72f, .26f, .16f};
        if (v % 3 == 2)
            c.c = {.24f, .46f, .32f};
        m.box({0, 1, 0}, {.985f, 1, .99f}, c);
        for (int i = 0; i < 24; i++)
            for (int s = -1; s <= 1; s += 2)
                m.box({s * .99f, 1, (i - 11.5f) / 12.2f}, {.012f, .93f, .018f}, c);
        for (int x = -1; x <= 1; x += 2)
            for (int z = -1; z <= 1; z += 2)
                m.box({x * .965f, 1, z * .985f}, {.04f, 1.004f, .016f}, DARKMET);
        break;
    }
    case OBS_HOUSE: {
        static const Vec3 wl[] = {{.93f, .90f, .82f}, {.90f, .82f, .66f}, {.86f, .88f, .88f},
                                  {.88f, .74f, .62f}, {.95f, .94f, .90f}, {.78f, .82f, .74f}};
        Mat w;
        w.c = wl[v % 6];
        w.rough = .9f;
        Mat roof{{.60f, .30f, .22f}, .85f};
        if (v % 3 == 1)
            roof.c = {.38f, .36f, .37f};
        m.box({0, .78f, 0}, {1, .80f, 1}, w);
        m.box({0, .06f, 0}, {1.012f, .08f, 1.010f}, conc);
        float e = 1.50f, t = 2.35f;
        m.tri({1, 1.56f, 1}, {0, t - .06f, 1}, {-1, 1.56f, 1}, w);
        m.tri({-1, 1.56f, -1}, {0, t - .06f, -1}, {1, 1.56f, -1}, w);
        for (int s = -1; s <= 1; s += 2) {
            Vec3 a{s * 1.14f, e - .06f, -1.09f}, b{s * 1.14f, e - .06f, 1.09f}, c{0, t, 1.09f}, d{0, t, -1.09f};
            if (s > 0) {
                m.quad(a, d, c, b, roof);
                m.quad(a + Vec3{0, -.05f, 0}, b + Vec3{0, -.05f, 0}, c + Vec3{0, -.05f, 0}, d + Vec3{0, -.05f, 0}, wood);
            } else {
                m.quad(b, c, d, a, roof);
                m.quad(b + Vec3{0, -.05f, 0}, a + Vec3{0, -.05f, 0}, d + Vec3{0, -.05f, 0}, c + Vec3{0, -.05f, 0}, wood);
            }
        }
        Mat gl = GLASS;
        gl.c = {.22f, .27f, .32f};
        Mat lit = gl;
        lit.c = {.95f, .75f, .42f};
        lit.emis = .30f;
        lit.slot = 4;
        auto win = [&](Vec3 c, Vec3 h, bool l2, bool xs) {
            Vec3 g = xs ? Vec3{.004f, .02f, .018f} : Vec3{.025f, .02f, .004f};
            m.box(c, h + g, white);
            m.box(c, h + (xs ? Vec3{.010f, 0, 0} : Vec3{0, 0, .010f}), l2 ? lit : gl);
        };
        for (int fl = 0; fl < 2; fl++)
            for (int i = 0; i < 3; i++)
                for (int s = -1; s <= 1; s += 2) {
                    win({s * 1.f, .45f + fl * .66f, (i - 1) * .58f}, {.004f, .15f, .10f}, (i + fl + v + s) % 3 == 0, true);
                    if (i < 2 && !(fl == 0 && s > 0 && i == 0))
                        win({(i - .5f) * .95f, .45f + fl * .66f, s * 1.f}, {.14f, .15f, .003f}, (i + fl + v) % 2 == 0, false);
                }
        m.box({-.475f, .36f, 1.f}, {.13f, .30f, .008f}, wood);
        m.box({.45f, 2.2f, -.4f}, {.09f, .30f, .06f}, Mat{{.62f, .36f, .28f}, .9f});
        break;
    }
    case OBS_TOWER: { // unit box, stretched by the renderer: variants 0-5 six floors, 6-11 fourteen, 12-15 thirty
        static const Vec3 wall[] = {{.46f, .50f, .54f}, {.72f, .68f, .60f}, {.52f, .30f, .24f}, {.80f, .80f, .78f}, {.24f, .27f, .31f}, {.62f, .56f, .46f}};
        Mat w{wall[v % 6], .85f};
        Mat gl = GLASS;
        gl.c = v % 6 == 0 || v % 6 == 4 ? Vec3{.16f, .24f, .30f} : Vec3{.13f, .17f, .21f};
        gl.rough = .12f;
        Mat lit = gl;
        lit.c = v & 1 ? Vec3{.60f, .46f, .28f} : Vec3{.42f, .45f, .48f};
        lit.emis = .07f;
        lit.slot = 4;
        const bool ribbon = v % 3 == 0 || v % 6 == 4;
        const int F = v < 6 ? 6 : v < 12 ? 14 : 30, C = ribbon ? 6 : v < 6 ? 8 : 9;
        m.box({0, 1, 0}, {.985f, 1, .985f}, w);
        for (int f = 0; f < F; f++) {
            const float y = (f + .52f) * 2 / F, hy = (ribbon ? .72f : .56f) / F;
            for (int k = 0; k < C; k++) {
                const float t = (k + .5f) * 2 / C - 1, ht = (ribbon ? .94f : .60f) / C * .97f;
                for (int s = 0; s < 4; s++) {
                    const bool on = ((f * 7 + k * 13 + s * 5 + v * 3 + f * k) % 11) < 4;
                    const float o = s & 1 ? -.989f : .989f;
                    m.box(s < 2 ? Vec3{o, y, t} : Vec3{t, y, o}, s < 2 ? Vec3{.004f, hy, ht} : Vec3{ht, hy, .004f}, on ? lit : gl);
                }
            }
        }
        m.box({0, 2.0f, 0}, {1.0f, .012f, 1.0f}, conc);
        m.box({.3f, 2.03f, -.2f}, {.26f, .035f, .30f}, DARKMET);
        break;
    }
    case OBS_SLAB:
        m.box({0, 1, 0}, {1, 1, 1}, v ? Mat{{.60f, .52f, .44f}, .9f} : Mat{{.44f, .44f, .43f}, .92f});
        break;
    case OBS_LAMP: { // metres
        m.cyl({0, 0, 0}, {0, 6.6f, 0}, .075f, .05f, DARKMET, 8);
        m.cyl({0, 6.6f, 0}, {0, 7.1f, 1.7f}, .045f, .035f, DARKMET, 6);
        m.box({0, 7.08f, 1.9f}, {.13f, .05f, .34f}, DARKMET);
        Mat l{{1.f, .82f, .55f}, .4f, 0, .5f, 4};
        m.box({0, 7.02f, 1.9f}, {.10f, .02f, .28f}, l);
        break;
    }
    case OBS_CRANE: { // metres
        Mat p{{.86f, .52f, .08f}, .55f, .2f};
        for (int x = -1; x <= 1; x += 2)
            for (int z = -1; z <= 1; z += 2)
                m.box({x * 3.6f, 9, z * 3.6f}, {.35f, 9, .35f}, p);
        m.box({0, 18, 0}, {4.2f, .5f, 4.2f}, p);
        m.box({0, 20, 0}, {1.6f, 1.6f, 1.6f}, white);
        m.box({-9, 24, 0}, {17, .5f, .7f}, p);
        m.box({6, 22.5f, 0}, {1.4f, 1.2f, 1.1f}, DARKMET);
        m.box({0, 23, 0}, {.4f, 3.4f, .4f}, p);
        m.cyl({-20, 24, 0}, {-20, 10, 0}, .05f, .05f, DARKMET, 6);
        m.box({-20, 9.5f, 0}, {.6f, .5f, .6f}, DARKMET);
        break;
    }
    case OBS_STAND: {
        for (int i = 0; i < 9; i++) {
            float t = i / 9.f;
            m.box({1 - (t * 2 + .11f), t * .72f, 0}, {.11f, .06f + t * .04f, 1}, conc);
            static const Vec3 cl[] = {{.85f, .2f, .15f}, {.2f, .4f, .8f}, {.95f, .85f, .3f},
                                      {.9f, .9f, .9f},   {.2f, .6f, .3f}, {.15f, .15f, .2f}};
            for (int k = 0; k < 42; k++)
                if (hash01(i, k, v) > .3f) {
                    Mat p;
                    p.c = cl[hash2(i, k, v + 7) % 6];
                    p.rough = .9f;
                    float z = (k - 20.5f) / 21.5f, x = 1 - (t * 2 + .11f), y = t * .72f + .10f;
                    m.box({x, y + .05f, z}, {.032f, .055f, .014f}, p);
                    Mat sk{{.80f, .62f, .50f}, .8f};
                    m.box({x, y + .125f, z}, {.018f, .022f, .008f}, sk);
                }
        }
        for (int k = -2; k <= 2; k++)
            m.box({-.96f, 1, k * .48f}, {.02f, 1.05f, .012f}, galv);
        Mat rf = v & 1 ? red : white;
        m.box(toMat3(axisAngle({0, 0, 1}, .10f)), {-.1f, 2.02f, 0}, {1.0f, .02f, 1.02f}, rf);
        break;
    }
    case OBS_BANNER: {
        Mat tr = galv;
        for (int s = -1; s <= 1; s += 2) {
            for (int q = 0; q < 4; q++)
                m.box({s * (1 + ((q & 1) ? .02f : -.02f)), 1, (q & 2) ? .8f : -.8f}, {.006f, 1, .08f}, tr);
            for (int i = 0; i < 9; i++)
                m.box({s * 1.f, .1f + i * .22f, 0}, {.022f, .008f, .9f}, tr);
        }
        m.box({0, 1.86f, 0}, {1.02f, .17f, .5f}, paint(1, .5f));
        for (int i = 0; i < 28; i++)
            for (int j = 0; j < 2; j++)
                m.box({(i - 13.5f) / 14, 1.72f + j * .035f, 0}, {.036f, .0175f, .53f}, (i + j) & 1 ? INK : PLATE);
        break;
    }
    default:
        m.box({0, 1, 0}, {1, 1, 1}, conc);
    }
    return m;
}
} // namespace tl
