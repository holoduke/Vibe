#pragma once

namespace vibe::settings_io {
// A moving sun can keep the settings busy forever. Keep a separate deadline
// for the player's position and for retrying a failed checkpoint.
class Autosave {
    float age = 0, quiet = 0, retry = 0;
public:
    bool due(float dt, bool changed, bool dirty) {
        age += dt;
        quiet = changed || !dirty ? 0.f : quiet + dt;
        if (retry > 0) {
            retry -= dt;
            if (retry > 0) return false;
            age = 60.f; // stay due if the previous writer is still running
        }
        return age >= 60.f || quiet >= .5f;
    }

    void saved() { age = quiet = retry = 0; }
    void failed() { retry = 5.f; }
};
} // namespace vibe::settings_io
