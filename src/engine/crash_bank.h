#pragma once
// WHICH CRASH IS HEARD (2026-12-23; the owner: "car crash sounds are all the same"). assets/sounds/crash/: eight light, eight
// middling and eight heavy crashes, six knocks and four scrapes, made from recordings of real crashes, slams and crushed car bodies
// (tools/sound/make_crashes.py). The speed at which the two met picks the severity - near a border either of the two - and
// none of a kind comes back before four others have been heard. No engine types; tests/test_crash_bank.cpp [crash_bank].
#include <algorithm>
#include <cstdint>
#include <string>

namespace vibe::crash_bank {

enum Kind { Light, Mid, Heavy, Knock, Scrape, Kinds };
inline constexpr int kCount[Kinds] = { 8, 8, 8, 6, 4 };
inline constexpr int kFirst[Kinds] = { 0, 8, 16, 24, 30 };
inline constexpr int kFiles = 34;
inline constexpr float kMid = 8.0f, kHeavy = 14.0f, kSoft = 1.5f;     // m/s; the border's half width

inline std::string file(int i) {
    static const char* const kName[Kinds] = { "light", "mid", "heavy", "knock", "scrape" };
    int k = Kinds - 1; while (i < kFirst[k]) --k;
    return std::string("assets/sounds/crash/") + kName[k] + "_" + std::to_string(i - kFirst[k] + 1) + ".ogg";
}
// (u 0 .. 1: chance)
inline Kind severity(float closing, float u) {
    const float v = closing + (2.0f * u - 1.0f) * kSoft;
    return v < kMid ? Light : v < kHeavy ? Mid : Heavy;
}

struct Bank {
    uint8_t last[Kinds][4];
    int n[Kinds]{};
    Bank() { for (auto& k : last) for (auto& v : k) v = 255; }
    // The next of a kind: any but the last few heard (four, or for a small kind half of it).
    int pick(Kind k, uint32_t rnd) {
        const int keep = (std::min)(4, kCount[k] / 2);
        int free = kCount[k] - (std::min)(n[k], keep), at = int(rnd % uint32_t(free));
        for (int i = 0; i < kCount[k]; ++i) {
            bool heard = false;
            for (int j = 0; j < keep; ++j) heard = heard || last[k][j] == i;
            if (heard || at-- > 0) continue;
            last[k][n[k]++ % keep] = uint8_t(i);
            return kFirst[k] + i;
        }
        return kFirst[k];
    }
};

}  // namespace vibe::crash_bank
