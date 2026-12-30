#pragma once
#include "npc/regional.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace vibe {

// What is heard of a GH-08: where its two engines are and how fast they turn. The fans themselves, their
// lag and the throttle that asks for it are the flight model's (npc/jet_body.h); nothing is guessed here.
struct RegionalPower {
    using Flight = npc::Regional;
    static constexpr float idle = .235f;
    struct Engine {
        glm::vec3 at{}, velocity{};
        float n1 = 0;                       // fraction of rated fan speed
    } engine[2];
    glm::vec3 forward{};
    float speed = 0, reverse = 0, apu = 0;
    bool live = false;

    void step(const Flight& f, float dt) {
        if (f.phase == Flight::Away) { *this = {}; return; }
        if (dt <= 0) return;
        dt = std::min(dt,.05f);             // same cap as tick_spacejet
        forward = f.turn*glm::vec3(0,0,-1);
        speed = glm::length(f.velocity);
        reverse = f.reverse;
        // The auxiliary unit gives the cabin its power until an engine of its own does.
        const float aux = f.phase == Flight::Stand || (f.phase == Flight::Push && f.n1[0]<.9f*idle) ? 1.f : 0.f;
        apu += (aux-apu)*(1.f-std::exp(-dt*1.6f));
        for (int i=0;i<2;++i) {
            auto& e=engine[i];
            // Nacelle centres in make_regional.py. A turn gives the two
            // sources slightly different velocities, even when reversing.
            const auto at = f.world({i ? 1.65f : -1.65f,2.54f,4.7f});
            if (!live || glm::distance(at,e.at)>20.f) e.velocity = f.velocity;
            else e.velocity += ((at-e.at)/dt-e.velocity)*(1.f-std::exp(-dt*10.f));
            e.at = at;
            e.n1 = f.n1[i]*(i ? 1.002f : .998f);      // (two fans never turn quite alike: a slow beat)
        }
        live = true;
    }
};

// Audio-thread state of one small turbofan. Every component runs continuously
// with shaft speed. No file I/O, allocation or random pitch resets in a block.
class RegionalFan {
public:
    static constexpr int rate = 44100;
    static constexpr float maxRpm = 8450.f;
    struct Input { float n1, aim, reverse, auxiliary; };
    explicit RegionalFan(uint32_t seed, float n1 = 0) : noise_(seed), n_(n1) {}

    static float level(float n1) {
        // A steeper curve over the narrow ground range lets a short
        // burst of taxi power carry over the ambient apron sounds.
        const float load = std::max(n1-RegionalPower::idle,0.f);
        return .026f*npc::Regional::ease(n1/RegionalPower::idle)
             + (.25f-.052f*npc::Regional::ease((n1-.45f)/.5f))*load;
    }
    void render(float* out, size_t frames, Input in) {
        for (size_t i=0;i<frames;++i) {
            // Smooth the control frames. Mechanical lag lives in RegionalPower
            // so even muted or distant engines keep the correct fan speed.
            n_ += .002f*(in.n1-n_);
            aim_ += .001f*(in.aim-aim_);
            aux_ += .001f*(in.auxiliary-aux_);
            reverse_ += .001f*(in.reverse-reverse_);
            const float a = noise(), b = noise();
            flutter_ += .00085f*(a-flutter_);
            drift_ += .00032f*(b-drift_);
            const float flutter = std::clamp(72.f*flutter_,-2.f,2.f);

            // Turbulent core, exhaust mixing noise, then the brighter bypass
            // air. The aft lobe grows with thrust. Reverse thrust redirects
            // the flow outward on the landing roll.
            bass_ += .016f*(a-bass_);
            dc_ += .0026f*(bass_-dc_);
            jet_ += .089f*(a-jet_);
            bypass_ += .54f*(b-bypass_);
            intake_ += .12f*(b-intake_);
            const float core = 21.f*(bass_-dc_);
            const float roar = 10.4f*(jet_-bass_);
            const float air = 3.75f*(bypass_-intake_);
            const float ahead = .5f+.5f*aim_;
            const float aft = 1.f-.52f*ahead+.29f*reverse_;
            const float exhaust = ((.56f+.26f*n_)*core + (.42f+.35f*n_)*roar)
                                 * (1.f+.11f*flutter)*aft;
            const float rush = (.33f+.19f*ahead+.24f*reverse_-.14f*n_)*air;

            // The GH-08 inlet has 23 blades. The high-pressure compressor
            // idles faster than the fan. Low-level side bands follow the shaft.
            const float shaft = n_*(maxRpm/60.f)*(1.f+.078f*drift_);
            const float rotation = tone(fan_,shaft);
            const float blades = sine(23.f*fan_) + .21f*sine(46.f*fan_);
            const float whine = tone(compressor_,(1340.f+2530.f*n_)*(1.f+.055f*drift_));
            const float intake = (.44f+.71f*ahead) *
                ((.31f-.18f*n_)*blades*(1.f+.26f*rotation+.09f*flutter)
                + .10f*rotation + (.075f-.04f*n_)*whine);
            // The auxiliary unit can run independently during the gate stop.
            const float aux = aux_*.014f*(.55f*air+.41f*roar+.15f*tone(auxPhase_,1810.f+93.f*drift_));
            const float sample = level(n_)*(exhaust+rush+intake) + aux;
            out[i] = sample / (1.f+.53f*std::abs(sample));
        }
    }

private:
    uint32_t noise_;
    float n_=0, aim_=0, reverse_=0, aux_=0, fan_=0, compressor_=0, auxPhase_=0;
    float flutter_=0, drift_=0, bass_=0, dc_=0, jet_=0, bypass_=0, intake_=0;
    float noise() {
        noise_ = noise_*1664525u+1013904223u;
        return float(noise_ >> 8)*(1.f/8388608.f)-1.f;
    }
    static float sine(float phase) {
        const float x=phase-std::floor(phase+.5f);
        const float y=8.f*x*(1.f-2.f*std::abs(x));
        return y*(.775f+.225f*std::abs(y));
    }
    static float tone(float& phase,float hz) {
        phase += hz/rate;
        if (phase>=1.f) phase-=1.f;
        return sine(phase);
    }
};

} // namespace vibe
