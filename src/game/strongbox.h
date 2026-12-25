#pragma once
// THE METAL BOX IN THE OLD CABIN (2026-12-25; the owner: "we can open it. make an animation when we open the box. a shot is shown from
// above, we see the contents. in this box is a pistol. use E to open it"). The rules alone: how the latches and the lid move, when the
// camera hangs over it, what Use does. The engine's side: vk_engine/places/strongbox.cpp. Tests: tests/test_strongbox.cpp.
#include <algorithm>
#include <cmath>

namespace vibe::game {

struct Strongbox {
    static constexpr float kLatch = .30f;        // s: the latches spring up, then the lid is lifted
    static constexpr float kLift = .95f;
    static constexpr float kFall = .42f;         // it falls shut faster than it is lifted
    static constexpr float kOpenDeg = 104.f;
    static constexpr float kGlide = .75f;        // s: the camera's way to its place over the box, and back
    static constexpr float kAfter = .85f;        // s the empty cloth is still seen after the pistol is taken

    bool  open = false;      // what it is, or is on its way to
    float t = 9.f;           // s since it was opened or shut
    bool  look = false;      // the camera is over it (or on its way there)
    float cam = 0.f;         // 0 the player's eye .. 1 over the box
    float leave = -1.f;      // s until the look ends by itself (< 0: it does not)

    bool busy() const { return look || cam > 0.f; }
    float view() const { return cam * cam * cam * (cam * (cam * 6.f - 15.f) + 10.f); }

    static float ease(float u) { u = std::clamp(u, 0.f, 1.f); return u * u * (3.f - 2.f * u); }
    // Degrees the lid is up. Lifted by a hand; it goes past its rest, is held by its hinge and rocks once.
    float lid_deg() const {
        if (!open) { const float u = std::clamp(t / kFall, 0.f, 1.f); return kOpenDeg * (1.f - u * u); }
        const float u = (t - kLatch) / kLift;
        if (u <= 0.f) return 0.f;
        if (u < 1.f) return kOpenDeg * ease(u * (.55f + .45f * u));
        const float s = t - kLatch - kLift;
        return kOpenDeg - 3.4f * std::exp(-6.f * s) * std::abs(std::sin(11.f * s));
    }
    // Degrees the latches are up: they snap over and hang loose; pressed down again after the lid is shut.
    float latch_deg() const {
        if (open) return 128.f * ease(t / .16f) - 9.f * std::exp(-9.f * t) * std::sin(34.f * t);
        return 128.f * (1.f - ease((t - kFall) / .18f));
    }
    bool shown() const { return open && t > kLatch + .55f * kLift; }      // what lies in it is seen: it can be taken

    enum class Did { Nothing, Opened, Looked, Took, Left, Shut };
    // Use, at the box or with the camera over it. `pistol`: it still lies there.
    Did use(bool pistol) {
        if (look) {
            if (!shown() || leave >= 0.f) return Did::Nothing;      // (the lid is still on its way; he has it already)
            if (pistol) { leave = kAfter; return Did::Took; }
            look = false;
            return Did::Left;
        }
        if (cam > 0.f) return Did::Nothing;
        if (!open) { open = true; t = 0.f; look = true; leave = -1.f; return Did::Opened; }
        if (pistol) { look = true; leave = -1.f; return Did::Looked; }
        open = false; t = 0.f;
        return Did::Shut;
    }
    // `away`: he wants to walk on. True on the frame the lid comes down on the box.
    bool step(float dt, bool away) {
        dt = std::clamp(dt, 0.f, .1f);
        const float before = t;
        t = std::min(t + dt, 9.f);
        if (look && away && shown()) look = false;
        if (leave >= 0.f && (leave -= dt) <= 0.f) { leave = -1.f; look = false; }
        if (!look) leave = -1.f;
        cam = std::clamp(cam + (look ? dt : -dt) / kGlide, 0.f, 1.f);
        return !open && before < kFall && t >= kFall;
    }
};

}  // namespace vibe::game
