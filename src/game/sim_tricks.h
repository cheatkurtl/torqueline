// Trick catalogue and stick-direction lookup. Eight directions, three situations (air, wheelie, stoppie) plus cruising.
#pragma once
#include <cstdint>

namespace tl {
enum TrickId : uint8_t {
    TK_NONE,
    TK_SUPERMAN, TK_SEATGRAB, TK_NACNAC, TK_LAZYBOY, TK_HEELCLICKER, TK_NOHANDER, TK_CANCAN, TK_CLIFFHANGER,
    TK_KISS, TK_ONEHANDER, TK_CORDOVA, TK_NOFOOTCAN,
    TK_W_STAND, TK_W_NOHAND, TK_W_FLAMINGO, TK_W_NOFOOT, TK_W_ONEFOOT, TK_W_ONEHAND, TK_W_HIGHCHAIR,
    TK_S_NOFOOT, TK_S_ONEFOOT, TK_S_HIGHCHAIR, TK_S_ONEHAND, TK_S_TAILGRAB,
    TK_C_NOHAND, TK_C_CHRIST,
    TK_COUNT
};
static_assert(TK_COUNT <= 32, "replays store the trick in five bits");

enum class TrickMode : uint8_t { None, Air, Wheelie, Stoppie, Cruise };

struct TrickDef {
    const char* name;
    float base, rate; // points for doing it, points per second held
    TrickMode mode;
};

const TrickDef& trickDef(int id);
int stickSector(float x, float y);                     // 0 up, clockwise to 7; -1 = centred
int trickFor(TrickMode m, int sector, bool modifier);  // TK_NONE when that direction has no trick
} // namespace tl
