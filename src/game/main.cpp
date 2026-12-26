#include <cstdio>
#include <string>
#include <cstdlib>
#include <cstring>
#include "app.h"
#include "core/jobs.h"
#include "core/util.h"

int main(int argc, char** argv) {
    using namespace tl;
    CmdLine c;
    auto val = [&](int& i) {
        return i + 1 < argc ? argv[++i] : "";
    };
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--shot") {
            c.shot = val(i);
            c.hidden = true;
        } else if (a == "--event")
            c.event = val(i);
        else if (a == "--bike")
            c.bike = val(i);
        else if (a == "--screen")
            c.screen = val(i);
        else if (a == "--replay")
            c.replay = val(i);
        else if (a == "--cam")
            c.cam = atoi(val(i));
        else if (a == "--quality")
            c.quality = atoi(val(i));
        else if (a == "--weather")
            c.weather = atoi(val(i));
        else if (a == "--tod")
            c.tod = (float)atof(val(i));
        else if (a == "--at")
            c.at = (float)atof(val(i));
        else if (a == "--bench")
            c.bench = (float)atof(val(i));
        else if (a == "--orbit")
            c.azimuth = (float)atof(val(i));
        else if (a == "--dist")
            c.dist = (float)atof(val(i));
        else if (a == "--size") {
            if (sscanf(val(i), "%dx%d", &c.w, &c.h) != 2)
                c.w = c.h = 0;
        } else if (a == "--hidden")
            c.hidden = true;
        else if (a == "--trick")
            c.trick = atoi(val(i));
        else if (a == "--accept-update") // tests: answer the update question with yes
            c.acceptUpdate = true;
        else if (a == "--ai")
            c.ai = true;
        else if (a == "--mute")
            c.mute = true;
        else if (a == "--smoke")
            c.smoke = c.hidden = true;
        else if (a == "--nohud")
            c.nohud = true;
        else if (a == "--fullscreen")
            c.fullscreen = true;
        else if (a == "--version") {
            printf("Torqueline %s\n", TL_VERSION);
            return 0;
        } else {
            printf(
                "Torqueline %s\n\n  --event <id|free>   start directly (mx_race, ring_tt, stunt, ...)\n  --bike <id>         --cam 0..5   --tod 0..24   --weather 0..3   --quality 0..3\n  --size 1920x1080    --fullscreen --mute\n  --replay <file>     open a replay\n  --ai                let the AI ride\n  --bench <seconds>   measure frame times\n  --shot <png> --at <s>   render one picture without a window\n  --smoke             visit every screen and event, then exit\n",
                TL_VERSION);
            return a == "--help" || a == "-h" ? 0 : 2;
        }
    }
    logInit(userDir() + "/torqueline.log");
    logf("Torqueline %s", TL_VERSION);
    jobsInit();
    int r;
    {
        static App app;
        r = app.run(c);
    }
    jobsShutdown();
    return r;
}
