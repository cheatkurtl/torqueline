#include "sim_tricks.h"
#include <cmath>
#include "core/math.h"

namespace tl {
static const TrickDef kTrick[TK_COUNT] = {
    {"", 0, 0, TrickMode::None},
    {"Superman", 500, 700, TrickMode::Air},
    {"Superman Seat Grab", 750, 850, TrickMode::Air},
    {"Nac-Nac", 350, 500, TrickMode::Air},
    {"Lazy Boy", 600, 750, TrickMode::Air},
    {"Heelclicker", 450, 600, TrickMode::Air},
    {"No-Hander", 400, 650, TrickMode::Air},
    {"Can-Can", 300, 450, TrickMode::Air},
    {"Cliffhanger", 700, 900, TrickMode::Air},
    {"Kiss of Death", 900, 1000, TrickMode::Air},
    {"One-Hander", 200, 350, TrickMode::Air},
    {"Cordova", 850, 900, TrickMode::Air},
    {"No-Foot Can-Can", 450, 600, TrickMode::Air},
    {"Seat-Stander Wheelie", 350, 260, TrickMode::Wheelie},
    {"No-Hander Wheelie", 400, 300, TrickMode::Wheelie},
    {"Flamingo Wheelie", 400, 300, TrickMode::Wheelie},
    {"No-Footer Wheelie", 250, 180, TrickMode::Wheelie},
    {"One-Foot Wheelie", 150, 110, TrickMode::Wheelie},
    {"One-Hand Wheelie", 200, 150, TrickMode::Wheelie},
    {"High-Chair Wheelie", 350, 240, TrickMode::Wheelie},
    {"No-Footer Stoppie", 350, 400, TrickMode::Stoppie},
    {"One-Foot Stoppie", 250, 300, TrickMode::Stoppie},
    {"High-Chair Stoppie", 500, 500, TrickMode::Stoppie},
    {"One-Hand Stoppie", 300, 350, TrickMode::Stoppie},
    {"Tail-Grab Stoppie", 450, 450, TrickMode::Stoppie},
    {"Freihändig", 80, 60, TrickMode::Cruise},
    {"Christ", 200, 130, TrickMode::Cruise}};

const TrickDef& trickDef(int id) { return kTrick[id > 0 && id < TK_COUNT ? id : 0]; }

int stickSector(float x, float y) {
    if (x * x + y * y < .3f)
        return -1;
    return ((int)std::lround(std::atan2(x, y) / (PI / 4)) + 8) % 8;
}

int trickFor(TrickMode m, int s, bool mod) {
    static const uint8_t air[8] = {TK_SUPERMAN,    TK_SEATGRAB, TK_NACNAC, TK_LAZYBOY,
                                   TK_HEELCLICKER, TK_NOHANDER, TK_CANCAN, TK_CLIFFHANGER};
    static const uint8_t airMod[8] = {TK_KISS,    TK_KISS,    TK_ONEHANDER, TK_ONEHANDER,
                                      TK_CORDOVA, TK_CORDOVA, TK_NOFOOTCAN, TK_NOFOOTCAN};
    static const uint8_t wh[8] = {TK_W_STAND, TK_W_NOHAND,  TK_W_FLAMINGO, TK_W_NOFOOT,
                                  TK_NONE,    TK_W_ONEFOOT, TK_W_ONEHAND,  TK_W_HIGHCHAIR};
    static const uint8_t st[8] = {TK_NONE,        TK_S_NOFOOT,  TK_S_ONEFOOT, TK_S_ONEFOOT,
                                  TK_S_HIGHCHAIR, TK_S_ONEHAND, TK_S_ONEHAND, TK_S_TAILGRAB};
    if (s < 0)
        return TK_NONE;
    switch (m) {
    case TrickMode::Air:
        return mod ? airMod[s] : air[s];
    case TrickMode::Wheelie:
        return wh[s];
    case TrickMode::Stoppie:
        return st[s];
    case TrickMode::Cruise:
        return s == 6 ? TK_C_NOHAND : s == 2 ? TK_C_CHRIST : TK_NONE;
    default:
        return TK_NONE;
    }
}
} // namespace tl
