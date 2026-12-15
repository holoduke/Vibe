#pragma once

namespace vibe::game::story {
struct HotelArrival {
    enum Phase { Off, FreeWalk, Descending, Lobby } phase = Off;

    // The lift reports its departure stop while travelling and -1 on foot.
    bool exit(int stop, bool moving) {
        if (phase == Off) return false;
        if (moving) phase = stop == 1 ? Descending : FreeWalk;
        else if (phase == Descending) phase = stop == 0 ? Lobby : FreeWalk;
        else if (phase == Lobby && stop < 0) { phase = Off; return true; }
        else if (stop > 0) phase = FreeWalk;
        return false;
    }
};
}
