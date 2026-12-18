#pragma once
#include "npc/regional.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace vibe {

// GH-08. The passenger service follows a timed route. Its runway speed v
// is stale on the connector and during pushback, so read actual displacement
// and the load needed to change speed. No changes to the traffic simulation.
struct RegionalPower {
    using Flight = npc::Regional;
    static constexpr float idle = .235f;
    struct Engine {
        glm::vec3 at{}, velocity{};
        float n1 = 0;                       // fraction of rated fan speed
    } engine[2];
    glm::vec3 forward{}, centre{};
    float speed = 0, acceleration = 0, turn = 0, reverse = 0, apu = 0;
    bool live = false;

    void step(const Flight& f, float dt) {
        if (f.phase == Flight::Away) { *this = {}; return; }
        if (dt <= 0) return;
        dt = std::min(dt,.05f);             // same cap as tick_spacejet
        const float sy = std::sin(f.yaw), cy = std::cos(f.yaw);
        const float sp = std::sin(f.pitch), cp = std::cos(f.pitch);
        const glm::vec3 nose{sy*cp,sp,-cy*cp}, right{cy,0,sy}, up{-sy*sp,cp,cy*sp};
        const auto delta = f.p-centre;
        const bool first = !live || glm::length(delta)>20.f;
        const float movement = first ? 0.f : glm::length(delta)/dt;
        const float smooth = 1.f-std::exp(-dt/.22f);
        const float previous = speed;
        speed += (movement-speed)*smooth;
        acceleration += (std::clamp((speed-previous)/dt,-6.f,4.f)-acceleration)*smooth;
        const float turning = first ? 0 : std::min(1.f,glm::length(nose-forward)/(.25f*dt));
        turn += (turning-turn)*smooth;
        centre = f.p;
        forward = nose;
        live = true;
        const float thrust = demand(f);
        const float reverser = f.phase == Flight::Roll ? Flight::ease((f.v-18.f)/12.f) : 0;
        reverse += (reverser-reverse)*(1.f-std::exp(-dt*2.f));
        const float aux = f.phase == Flight::Stand || (f.phase == Flight::Push && f.t<11.f) ? 1.f : 0.f;
        apu += (aux-apu)*(1.f-std::exp(-dt*1.6f));

        for (int i=0;i<2;++i) {
            auto& e=engine[i];
            // Nacelle centres in make_regional.py. A turn gives the two
            // sources slightly different velocities, even when reversing.
            const auto at = centre + right*(i ? 1.65f : -1.65f) + up*2.54f - forward*4.7f;
            if (first) e.velocity = {};
            else e.velocity += ((at-e.at)/dt-e.velocity)*(1.f-std::exp(-dt*10.f));
            e.at = at;

            // Ground crew tow the aircraft backwards. Start the right
            // engine first, then the left, while both throttles stay at idle.
            float target = thrust;
            if (f.phase == Flight::Push)
                target = idle * Flight::ease((f.t-(i ? 0.f : 3.8f))/5.8f);
            target *= i ? 1.002f : .998f;
            const float tau = target==0 ? 2.45f : target>e.n1 ? 1.15f : 1.65f;
            if (first) e.n1 = target;
            else e.n1 += (target-e.n1)*(1.f-std::exp(-dt/tau));
        }
    }

private:
    float demand(const Flight& f) const {
        using R = Flight;
        switch (f.phase) {
        case R::Away: case R::Stand: case R::Push: return 0;
        case R::Approach: return .32f + .22f*R::ease((f.p.x-1120.f)/155.f);
        case R::Missed: return 1.f;
        case R::Roll: return idle + .43f*R::ease((f.v-18.f)/12.f);
        case R::Depart: return acceleration<-.7f || (speed<.1f && f.v<.1f) ? idle : .985f;
        case R::Climb: return .98f-.11f*R::ease((f.p.y-R::ground-90.f)/340.f);
        default:
            // Breakaway thrust falls back once rolling. Use less power
            // while slowing than when accelerating through the same speed.
            if (speed<.12f || acceleration<-.55f) return idle;
            return idle + .009f*std::min(speed,14.f) + .043f*turn
                 + .133f*std::clamp(acceleration,0.f,1.f);
        }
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
