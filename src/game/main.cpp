// temporary viewer
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "core/jobs.h"
#include "core/util.h"
#include "platform/platform.h"
#include "render/renderer.h"
#include "rider.h"
using namespace tl;
int main(int argc, char** argv) {
    logInit(""); jobsInit(); WindowCfg wc; wc.hidden = true; if (!platOpen(wc)) { logf("no window"); return 1; } Renderer R; GfxSettings g; g.preset(2); g.dynamicRes = false; g.scale = 1; if (!R.init(1280, 720, g)) { logf("init failed"); return 1; }
    World w; w.generate(); if (!R.loadWorld(&w)) return 1; auto bikes = loadBikes(dataDir(), ""); int bi = argc > 1 ? atoi(argv[1]) : 1; float az = argc > 2 ? atof(argv[2]) : 40, dist = argc > 3 ? atof(argv[3]) : 3.2f, el = argc > 4 ? atof(argv[4]) : 12; const char* out = argc > 5 ? argv[5] : "shot.png"; float tod = argc > 6 ? atof(argv[6]) : 10.5f;
    Bike b; b.init(bikes[bi]); b.reset(w.spawn, w.spawnHeading); for (int i = 0; i < 1000; i++) b.step({}, w); BikeModel m = buildBike(b); GpuMesh gm[6] = {R.upload(m.chassis), R.upload(m.steer), R.upload(m.lower), R.upload(m.wheel[0]), R.upload(m.wheel[1]), R.upload(m.swing)}; RiderModel rm = buildRider(m.dirtRider); GpuMesh rg[RP_COUNT]; for (int i = 0; i < RP_COUNT; i++) rg[i] = R.upload(rm.part[i]); RiderAnim an; for (int i = 0; i < 60; i++) an.update(b, m, b.s, 0, 0, 0, false, false, .016f); BikePose p = bikePose(b, m, b.s);
    double t0 = nowSec(); float ms = 0; for (int f = 0; f < 400 && (f < 60 || !R.streamingDone()); f++) { Input in; platPump(in); Frame F; F.env.tod = tod; float a = b.heading() + az * DEG; F.cam.target = b.s.pos + Vec3{0, .15f, 0}; F.cam.pos = F.cam.target + Vec3{std::sin(a) * std::cos(el * DEG), std::sin(el * DEG), std::cos(a) * std::cos(el * DEG)} * dist; F.cam.fov = 45 * DEG; F.time = f * .016f; MeshInst mi; auto c = [](Vec3 q) { return Vec4{q.x, q.y, q.z, 0}; }; mi.c1 = c(b.spec.color); mi.c2 = c(b.spec.color2); mi.c3 = c(b.spec.color3); mi.c1.w = 1; const Mat4* pm[6] = {&p.chassis, &p.steer, &p.lower, &p.wheel[0], &p.wheel[1], &p.swing}; for (int i = 0; i < 6; i++) { mi.m = *pm[i]; F.items.push_back({&gm[i], mi}); } for (int i = 0; i < RIDER_MATS; i++) { mi.m = an.pose.m[i]; F.items.push_back({&rg[riderPart(i)], mi}); } double t = nowSec(); R.render(F, 1280, 720); glFinish(); ms = (nowSec() - t) * 1000; platSwap(); if (f % 60 == 0) logf("frame %d: %.1f ms, streamed %d", f, ms, R.stats.streamed); }
    logf("%.1f s, last %.2f ms, nodes %d trees %d near %d props %d draws %d tris %dk err %x", nowSec() - t0, ms, R.stats.nodes, R.stats.trees, R.stats.treesNear, R.stats.props, R.stats.draws, R.stats.tris / 1000, glGetError()); R.screenshot(out, 1280, 720); return 0;
}
