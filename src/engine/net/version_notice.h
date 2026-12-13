// A GAME OF ANOTHER VERSION ON THE NETWORK (2026-12-13, protocol 60; docs/ARCHITECTURE.md "LAN: what each player
// is told"). Two releases that speak different protocols never join each other (net.cpp drops the other's beacon) -
// and until now only the log said so: two players stood side by side, each "searching for other players", and
// nothing on either screen said why. Each machine now remembers the other game's beacon and shows the words while
// that game is on the network (and kNoticeHoldS after its last beacon), on BOTH sides: each sees the other's.
// No sockets, no engine types: tests/test_netint.cpp ([netint]).
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>

namespace vibe::net {

constexpr double kNoticeHoldS = 6.0;      // the words stay this long after the other game's last beacon (it sends two a second)

struct VersionNotice {
    uint32_t id = 0;                      // the other game (the last one heard)
    int      theirs = 0;                  // the protocol it speaks
    double   last_s = -1e9;               // when its beacon last came
    // A beacon of a game that speaks protocol `ver` (not this one's) came. True: this game was not known yet - say it
    // in the log once.
    // (2026-12-13, the review: two such games took turns as "the last one heard" and each beacon of either was new - a
    //  line in the log twice a second. The last few are remembered each.)
    bool seen(uint32_t from, int ver, double now_s) {
        id = from; theirs = ver; last_s = now_s;
        Known* slot = &known[0];
        for (Known& k : known) {
            if (k.id == from && k.ver == ver) { const bool fresh = now_s - k.last_s > kNoticeHoldS; k.last_s = now_s; return fresh; }
            if (k.last_s < slot->last_s) slot = &k;
        }
        *slot = Known{ from, ver, now_s };
        return true;
    }
    struct Known { uint32_t id = 0; int ver = 0; double last_s = -1e9; };
    Known known[4];
    bool showing(double now_s) const { return id != 0 && now_s - last_s <= kNoticeHoldS && now_s >= last_s; }
    // The words for the screen (empty: nothing to say). `mine`: the protocol this game speaks.
    std::string text(int mine, double now_s) const {
        if (!showing(now_s)) return std::string();
        char b[200];
        std::snprintf(b, sizeof(b), "A game on this network runs another version (%s than this one): it cannot be joined, and it cannot join here. Both need the same release.",
                      theirs > mine ? "newer" : "older");
        return b;
    }
};

}  // namespace vibe::net
