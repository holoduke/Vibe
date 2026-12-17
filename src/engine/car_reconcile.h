#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <array>
#include <cstdint>

namespace vibe {

// One short history per predicted driver contact. Planar velocity and yaw
// are linear in the contact impulse. Replay just their difference so the
// recorded tyre, ground and other vehicles' increments stay intact.
class CarReconcile {
    struct Frame { float dt=0; glm::vec3 change{0}; };
    std::array<Frame,128> frames{};
    size_t count=0;
    float elapsed=0, quiet=0;
    bool started=false, confirmed=false, settled=false;
    glm::vec3 target{0}, remaining{0};
    glm::vec2 offset{0};
    uint32_t sequence=0;
    template<class Vector> static Vector limit(Vector v,float cap) {
        const float len=glm::length(v);
        return len>cap ? v*(cap/len):v;
    }
    void replay() {
        settled=true;
        float weight=0;
        for (size_t i=0;i<count;++i) weight+=glm::length(glm::vec2(frames[i].change));
        glm::vec3 difference(0);
        for (size_t i=0;i<count;++i) {
            const auto& f=frames[i];
            const float share=weight>.001f ? glm::length(glm::vec2(f.change))/weight:0;
            difference+=target*share-f.change;
            offset+=glm::vec2(difference)*f.dt;
        }
        if (weight<=.001f) difference+=target;
        // A rotating/deformed cage can legitimately differ from the host
        // footprint. Never impart another full blow on a late correction.
        const float maxDelta=weight>.001f ? std::min(5.f,1.f+.25f*weight):5.f;
        remaining=glm::vec3(limit(glm::vec2(difference),maxDelta),
                             std::clamp(difference.z,-.55f,.55f));
        offset=limit(offset,.20f);
    }
public:
    bool idle() const { return started && elapsed>.82f; }
    void record(glm::vec2 dv,float dw) {
        if (idle() || (settled && elapsed>.30f && quiet>.09f)) *this={};
        if (settled) { quiet=0; return; }
        started=true; quiet=0;
        if (count<frames.size()) frames[count].change+=glm::vec3(dv,dw);
    }
    bool confirm(uint32_t seq,float age,glm::vec2 dv,float dw,bool clearance) {
        if (!seq || seq<=sequence || age<-.12f || age>.72f || settled ||
            (started && std::abs(elapsed-age)>.23f)) return false;
        sequence=seq;
        // A clearance just before entry may arrive after local contact.
        if (clearance && (!started || confirmed || elapsed-age<.05f)) return false;
        confirmed=true;
        target=clearance ? glm::vec3(0):glm::vec3(dv,dw);
        if (!started) { started=true; elapsed=std::max(0.f,age); }
        return true;
    }
    struct Correction { glm::vec2 dv{0}, shift{0}; float yaw=0; };
    Correction step(float dt) {
        if (!started || dt<=0) return {};
        elapsed+=dt; quiet+=dt;
        if (!settled && count<frames.size()) frames[count++].dt=dt;
        if (confirmed && !settled && elapsed>=.12f && (quiet>.035f || elapsed>.24f) && count>2) replay();
        if (!settled) return {};
        const float blend=std::min(1.f,dt*22.f);
        Correction out{limit(glm::vec2(remaining)*blend,dt*48.f),limit(offset*blend,dt*2.f),remaining.z*blend};
        offset-=out.shift;
        remaining-=glm::vec3(out.dv,out.yaw);
        return out;
    }
};
} // namespace vibe
