#pragma once
#include <cstdint>

namespace vibe::npc::social {
enum class Intent : uint8_t { Travel, Pass, Yield, Follow, Together, Wait };
inline const char* name(Intent i) {
    switch (i) {
        case Intent::Pass: return "pass";
        case Intent::Yield: return "yield";
        case Intent::Follow: return "follow";
        case Intent::Together: return "together";
        case Intent::Wait: return "wait";
        default: return "travel";
    }
}
struct Cue {
    Intent intent=Intent::Travel;
    uint8_t neighbours=0;
    int16_t peer=-1;
    float shoulder=0.f; // signed proximity, local right positive
    float score=0.f;
    float bump=0.f, queue=0.f;
};
}
