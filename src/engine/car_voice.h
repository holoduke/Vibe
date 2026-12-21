#pragma once
// THE DRIVEN CAR'S VOICE (2026-12-12, agent "carsnd"): what the player's own engine is told to do from
// one frame to the next, and the few sounds that are made beside the simulated engine. Plain numbers,
// no audio library: jeep.cpp (car_audio_tick) steps the rules on the game thread, live_engine.cpp runs
// the filters and the small synthesisers on the engine's own thread; tests/test_car_voice.cpp checks both.
//
// THE RULES (OwnEngine::step, once a frame):
//   START      the player takes the wheel: the starter turns the crank at about 200 rpm with no spark for
//              kCrankS (the simulated cylinders' compression is the chug), the starter's whine over it;
//              then the spark comes on, the engine catches and flares to 1.6 x its idle, and settles.
//   STOP       the player lets go of the wheel: no spark, the crank runs down from where it was to
//              nothing in about a second (the simulated engine coasts to a stop); then it is silent.
//   IDLE       standing, foot off: the idle wanders a little (+-2.5 %, a slow random walk), as a real one does.
//   SHIFTS     the gear the car's box REALLY has (VehicleState::gear: the physics' own change). Up: the
//              throttle comes off for the change and back on (and with the pedal down the spark is cut for
//              the first third: the crisp cut of a fast change); down: a blip of the throttle.
//   LIMITER    governed engines ease off the fuel near rated speed. Road cars soften
//              before a sustained cut. Sports cars keep the fast ignition cut.
//   OVERRUN    the pedal lifted at high revs: for a second and a half afterfire pops are likely (how likely
//              by the kind of car: `Kind::pops`); the engine thread places them, through the exhaust.
//   TURBO      only for a kind whose engine has one (`Kind::turbo`): the boost builds with revs and load
//              (spool), whistles, and a lift with boost up is a blow-off.
// The engine's speed itself is always the physics' (the driving model's rpm): these rules only shape the
// sound's rpm where the model has none to give (the start, the stop, the idle's wander, the limiter's bounce).
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vibe::car_voice {

// ---------------------------------------------------------------------------------------
// The rules.
constexpr float kCrankS      = 0.65f;      // the starter turns it this long before it catches
constexpr float kCrankRpm    = 210.0f;     // ... at this speed
constexpr float kCatchS      = 0.95f;      // from the catch to the idle
constexpr float kFlare       = 1.6f;       // ... flaring to this x the idle first
constexpr float kStopTauS    = 0.32f;      // the run-down: rpm e-folds this fast
constexpr float kWander      = 0.025f;     // the idle's wander, at the most (a share of the idle)
constexpr float kLimitOn     = 0.975f;     // the limiter bounces from this share of the top speed (pedal down) ...
constexpr float kLimitOff    = 0.95f;      // ... and stops under this
constexpr float kOverrunS    = 1.6f;       // pops are likely this long after a lift
constexpr float kOverrunRpm  = 0.50f;      // ... from at least this share of the top speed
constexpr float kBlipS       = 0.18f;      // a change down's blip

enum class RevStyle { Sport, Road, Commercial, Heavy };

// A single pass-by keeps its full level. As several rivals come alongside,
// share the extra sound power so the driver's own shifts remain clear.
inline float field_gain(float nearby) {
    return 1.f/std::sqrt(1.f+.50f*std::max(0.f,nearby-1.f));
}

struct Kind {
    float idle_rpm = 800.0f, max_rpm = 6000.0f;
    float shift_time = 0.3f;
    float pops = 0.3f;             // 0 none (a diesel) .. 1 a lot (a muscle car's open pipes)
    bool  turbo = false;
    RevStyle rev = RevStyle::Sport;
};

// What the engine's thread is told (LiveEngine::Control is the same numbers).
struct Out {
    float rpm = 0.0f, throttle = 0.0f;
    bool  spark = false;           // false: ignition off (cranking, a cut, switched off)
    bool  limiter = false;
    float starter = 0.0f;          // the starter's whine 0..1
    float pops = 0.0f;             // afterfire likelihood 0..1
    float spool = 0, gate = 0;
    float boost = 0.0f;            // turbo boost 0..1
    uint32_t blowoff = 0;          // counts one up for each blow-off
    bool  audible = false;         // the engine makes a sound at all (not Off)
};

struct In {
    float dt = 0.016f;
    float clutch = -1, shaft_load = 0;
    bool shifting = false;
    bool  boosting = false;   // the game boost button also spools the compressor
    bool  on = false;              // the player sits at the wheel (the engine is wanted)
    float rpm = 0.0f;              // the physics' engine speed
    float pedal = 0.0f;            // the driver's throttle 0..1
    int   gear = 0;                // the physics' gear (index; forward gears 0 ..)
};

// Exhaust drives a rotor with inertia. The plenum fills downstream of
// the compressor, with a bypass opening progressively at rated pressure.
struct Turbo {
    float rotor = 0, pressure = 0, gate = 0;
    void step(float dt, float speed, float fuel, bool heavy) {
        const float drive = fuel * std::clamp((speed-.16f)/.56f,0.f,1.f);
        const float target = 1.18f*std::sqrt(drive)*(1-.18f*gate);
        const float tau = target > rotor ? (heavy?.48f:.28f) : .33f;
        rotor += (target-rotor)*(1-std::exp(-dt/tau));
        const float p = rotor*rotor*(.22f+.78f*fuel);
        pressure += (p-pressure)*(1-std::exp(-dt/.105f));
        pressure = std::clamp(pressure,0.f,1.f);
        gate += (std::clamp((pressure-.82f)*6.f,0.f,1.f)-gate)*(1-std::exp(-dt/.08f));
    }
};

class OwnEngine {
public:
    enum Phase : int { Off, Cranking, Catching, Running, Stopping };
    Phase phase() const { return phase_; }
    float phase_time() const { return t_; }

    // Begin running at once (a car whose engine already runs when it is first heard: a test, a respawn).
    void run_now() { phase_ = Running; t_ = 0.0f; }

    Out step(const Kind& k, const In& in) {
        const float dt = std::clamp(in.dt, 0.0f, 0.1f);
        Out o;
        o.blowoff = blowoff_;
        // the phase
        if (in.on && (phase_ == Off || phase_ == Stopping)) { phase_ = Cranking; t_ = 0.0f; }
        else if (!in.on && (phase_ == Cranking || phase_ == Catching || phase_ == Running)) { phase_ = Stopping; t_ = 0.0f; stop_from_ = (std::max)(rpm_out_, kCrankRpm); }
        t_ += dt;
        const float idle = (std::max)(k.idle_rpm, 300.0f);
        const float phys = std::clamp(std::abs(in.rpm), idle*.9f, (std::max)(k.max_rpm, idle));
        switch (phase_) {
        case Off:
            o.rpm = 0.0f; o.audible = false; o.spark = false;
            rpm_out_ = 0.0f; last_gear_ = -100;
            return o;
        case Cranking: {
            // (the crank's speed swings with each compression: a slow wobble round the starter's speed)
            o.rpm = kCrankRpm * (1.0f + 0.12f * std::sin(t_ * 6.2831853f * 3.1f));
            o.spark = false; o.throttle = 0.0f;
            o.starter = std::clamp(t_ / 0.05f, 0.0f, 1.0f);
            o.audible = true;
            if (t_ >= kCrankS) { phase_ = Catching; t_ = 0.0f; }
            break;
        }
        case Catching: {
            const float flare = idle * kFlare;
            if (t_ < 0.25f) o.rpm = kCrankRpm + (flare - kCrankRpm) * smooth(t_ / 0.25f);
            else o.rpm = flare + (phys - flare) * smooth((t_ - 0.25f) / (kCatchS - 0.25f));
            o.spark = true;
            o.throttle = t_ < 0.25f ? 0.30f : (std::max)(in.pedal, 0.30f * (1.0f - smooth((t_ - 0.25f) / 0.3f)));
            if (in.shifting && in.clutch >= 0) o.throttle *= std::clamp(in.clutch,0.f,1.f);
            o.starter = std::clamp(1.0f - t_ / 0.12f, 0.0f, 1.0f);
            o.audible = true;
            if (t_ >= kCatchS) { phase_ = Running; t_ = 0.0f; last_gear_ = in.gear; }
            break;
        }
        case Stopping: {
            o.rpm = stop_from_ * std::exp(-t_ / kStopTauS);
            // (the last turns are uneven: a cylinder's compression stops the crank, the next lets it on)
            if (o.rpm < 220.0f) o.rpm *= 1.0f + 0.18f * std::sin(t_ * 6.2831853f * 2.2f);
            o.spark = false; o.throttle = 0.0f;
            o.audible = true;
            if (o.rpm < 35.0f || t_ > 4.0f) { phase_ = Off; o.audible = false; o.rpm = 0.0f; }
            break;
        }
        case Running: {
            o.audible = true; o.spark = true;
            const bool heavy = k.rev == RevStyle::Heavy;
            const bool governed = heavy || k.rev == RevStyle::Commercial;
            float rpm = phys;
            float thr = std::clamp(in.pedal, 0.0f, 1.0f);
            // THE IDLE wanders a little
            wander_t_ -= dt;
            if (wander_t_ <= 0.0f) { wander_to_ = kWander * noise(); wander_t_ = 0.35f + 0.5f * (0.5f + 0.5f * noise()); }
            wander_ += (wander_to_ - wander_) * (1.0f - std::exp(-dt / 0.45f));
            const float at_idle = std::clamp(1.0f - (rpm / idle - 1.05f) / 0.2f, 0.0f, 1.0f) * (thr < 0.05f ? 1.0f : 0.0f);
            rpm *= 1.0f + wander_ * at_idle;
            // A CHANGE OF GEAR (the physics' own)
            if (last_gear_ == -100) last_gear_ = in.gear;
            if (in.gear != last_gear_) {
                if (in.gear > last_gear_ && last_gear_ >= 0) { shift_t_ = 0.0f; shift_dur_ = (std::max)(k.shift_time, 0.12f); shift_hard_ = thr > 0.6f; }
                else if (in.gear < last_gear_ && in.gear >= 0) blip_t_ = 0.0f;
                last_gear_ = in.gear;
            }
            if (shift_t_ >= 0.0f) {
                const float f = shift_t_ / shift_dur_;
                if (in.clutch < 0) thr *= smooth((f - 0.55f) / 0.45f);
                if (!governed && shift_hard_ && f < 0.35f && in.clutch <= 0.f) { o.spark = false; o.pops = 0.6f * k.pops; }
                shift_t_ += dt;
                if (shift_t_ > shift_dur_) shift_t_ = -1.0f;
            }
            // The physical box may still be open when the nominal shift
            // duration ends. Hold off power until its actual bite point.
            if (in.clutch >= 0 && in.shifting) thr *= std::clamp(in.clutch,0.f,1.f);
            if (blip_t_ >= 0.0f) {
                thr = (std::max)(thr, (governed ? 0.32f : 0.75f) * (1.0f - blip_t_ / kBlipS));
                blip_t_ += dt;
                if (blip_t_ > kBlipS) blip_t_ = -1.0f;
            }
            // THE LIMITER
            const float top = (std::max)(k.max_rpm, idle * 2.0f);
            const float ratio = rpm / top;
            if (governed) {
                // Ease into rated speed with a continuous slope. Let the load
                // fall while the crank holds speed, with no repeating cuts.
                const float knee = heavy ? 0.91f : 0.945f;
                const float range = 1.0f - knee;
                const float excess = (std::max)(ratio - knee, 0.0f) / range;
                if (excess > 0.0f) rpm = top * (knee + range * std::tanh(excess));
                const float trim = smooth(excess) * (heavy ? 0.58f : 0.42f);
                const float target = thr * (1.0f - trim);
                // Smooth unloading on shifts and returning to power. The
                // driver's lift still takes effect immediately.
                const float tau = heavy ? 0.105f : 0.065f;
                if (fuel_ < 0.0f) fuel_ = target;
                fuel_ += (target - fuel_) * (1.0f - std::exp(-dt / tau));
                thr = fuel_ = (std::min)(fuel_, (std::max)(in.pedal, thr));
                limiting_ = false;
            } else {
                // Don't chatter on the brief RPM peak just before an
                // automatic upshift. Only a held redline triggers a road cut.
                const bool road = k.rev == RevStyle::Road;
                if (thr < 0.4f || ratio < kLimitOff) limiting_ = false;
                if (thr > 0.6f && ratio >= (road ? 0.99f : kLimitOn)) {
                    at_limit_ += dt;
                    if (!road || at_limit_ >= 0.14f) limiting_ = true;
                } else at_limit_ = 0.0f;
                if (road) thr *= 1.0f - 0.22f * smooth((ratio - 0.95f) / 0.05f);
            }
            o.limiter = limiting_;
            // OVERRUN: a lift from the pedal at high revs
            if (pedal_prev_ > 0.45f && in.pedal < 0.15f && rpm > kOverrunRpm * top) overrun_ = 1.0f;
            if (in.pedal > 0.3f) overrun_ = 0.0f;
            overrun_ = (std::max)(0.0f, overrun_ - dt / kOverrunS);
            const float high = std::clamp((rpm / top - 0.35f) / 0.4f, 0.0f, 1.0f);
            o.pops = (std::max)(o.pops, k.pops * overrun_ * high);
            // On a trailing throttle the wheels drive the crank. Keep the
            // first lift transient, then cut fuel. Restore before idle, and
            // immediately on reapplying power, declutching or blipping.
            const bool driven = in.clutch > .85f && in.shaft_load < -.012f
                             && thr < .035f && in.pedal < .035f && !in.shifting;
            const float resume = idle * 1.32f;
            if (!driven || rpm < resume) coast_s_ = 0;
            else if (coast_s_ > 0 || rpm > idle * 1.7f) coast_s_ += dt;
            if (coast_s_ >= .12f) { o.spark = false; thr = 0; }
            // THE TURBO
            if (k.turbo || in.boosting || turbo_.rotor > .001f) {
                if (pedal_prev_ - in.pedal > 0.5f && turbo_.pressure > 0.45f) ++blowoff_;
                const float fuel = in.clutch < 0 ? thr : .6f*thr+.4f*std::clamp(in.shaft_load,0.f,1.f);
                turbo_.step(dt, rpm/top + (in.boosting ? .35f : 0.f),
                            in.boosting ? (std::max)(thr,.9f) : k.turbo ? fuel : 0.f, heavy);
                o.boost = turbo_.pressure; o.spool = turbo_.rotor; o.gate = turbo_.gate;
            }
            o.rpm = rpm; o.throttle = thr;
            o.blowoff = blowoff_;
            break;
        }
        }
        if (phase_ != Running) {
            coast_s_ = 0; turbo_ = {}; fuel_ = -1.0f; at_limit_ = 0.0f; limiting_ = false;
            shift_t_ = blip_t_ = -1.0f;
        }
        pedal_prev_ = in.pedal;
        rpm_out_ = o.rpm;
        return o;
    }

private:
    static float smooth(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }
    float noise() { rng_ = rng_ * 1664525u + 1013904223u; return float(int32_t(rng_)) * (1.0f / 2147483648.0f); }
    Phase phase_ = Off;
    float t_ = 0.0f, stop_from_ = 0.0f, rpm_out_ = 0.0f, pedal_prev_ = 0.0f;
    float wander_ = 0.0f, wander_to_ = 0.0f, wander_t_ = 0.0f;
    int   last_gear_ = -100;
    float shift_t_ = -1.0f, shift_dur_ = 0.3f, blip_t_ = -1.0f;
    bool  shift_hard_ = false, limiting_ = false;
    Turbo turbo_;
    float coast_s_ = 0, overrun_ = 0.0f;
    float fuel_ = -1.0f, at_limit_ = 0.0f;
    uint32_t blowoff_ = 0;
    uint32_t rng_ = 0x9E3779B9u;
};

// What a kind of car is to these rules (by its folder's name): how much it pops, whether it has a turbo.
// (No engine script models a turbo; the diesels - bus, lorry, tipper, van, ambulance - are turbo-diesels in
// life, so they get the spool and the whistle, and pop not at all. The sporting engines pop the most.)
inline Kind kind_of(const char* dir, float idle_rpm, float max_rpm, float shift_time) {
    Kind k; k.idle_rpm = idle_rpm; k.max_rpm = max_rpm; k.shift_time = shift_time;
    auto is = [&](const char* s) { const char* a = dir; const char* b = s; while (*a && *b && *a == *b) { ++a; ++b; } return !*a && !*b; };
    if (is("bus") || is("truck") || is("tipper") || is("towtruck") || is("refueller") ||
        is("crashtender") || is("roller") || is("tug")) {
        k.rev = RevStyle::Heavy; k.pops = 0.0f; k.turbo = !is("roller") && !is("tug");
    } else if (is("van") || is("ambulance")) {
        k.rev = RevStyle::Commercial; k.pops = 0.0f; k.turbo = true;
    } else if (is("muscle") || is("banger") || is("sportscar") || is("apex8") || is("comet27") || is("strada")) k.pops = 0.9f;
    else if (is("faro") || is("luma")) k.pops = .68f;
    else if (is("roadster")) k.pops = 0.5f;
    else { k.rev = RevStyle::Road; k.pops = is("hatchback") || is("jeep") ? 0.5f : 0.25f; }       // (the saloon, the estate, the pickup, the suv: a burble, a rare pop)
    return k;
}

// ---------------------------------------------------------------------------------------
// Filters for the engine's thread (no allocation, no branch a sample).
struct Biquad {            // RBJ: band-pass (0 dB peak) or low-pass
    float b0 = 0, b1 = 0, b2 = 0, a1 = 0, a2 = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    void band(float hz, float q, float sr) {
        const float w = 6.2831853f * hz / sr, al = std::sin(w) / (2.0f * q), a0 = 1.0f + al;
        b0 = al / a0; b1 = 0.0f; b2 = -al / a0; a1 = -2.0f * std::cos(w) / a0; a2 = (1.0f - al) / a0;
    }
    void low(float hz, float q, float sr) {
        const float w = 6.2831853f * hz / sr, al = std::sin(w) / (2.0f * q), cw = std::cos(w), a0 = 1.0f + al;
        b0 = (1.0f - cw) * 0.5f / a0; b1 = (1.0f - cw) / a0; b2 = b0; a1 = -2.0f * cw / a0; a2 = (1.0f - al) / a0;
    }
    void high(float hz, float q, float sr) {
        const float w = 6.2831853f * hz / sr, al = std::sin(w) / (2.0f * q), cw = std::cos(w), a0 = 1.0f + al;
        b0 = (1.0f + cw) * 0.5f / a0; b1 = -(1.0f + cw) / a0; b2 = b0; a1 = -2.0f * cw / a0; a2 = (1.0f - al) / a0;
    }
    float run(float x) {
        const float y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1; x1 = x; y2 = y1; y1 = y;
        return y;
    }
};

// CABIN OR OUTSIDE (LiveEngine: Control::cabin, followed over 0.3 s). The simulated engine gives two
// signals: the EXHAUST (its pulses through the exhaust's impulse response - what is heard behind the
// car) and the INTAKE (the air drawn in, per simulation step - what the driver hears through the
// firewall). Outside: the exhaust forward, a little intake. From the seat: the exhaust through the body
// (dull, quieter), a low boom (the cabin's own resonance, ~75 Hz) and a panel's hum (~190 Hz), and the
// intake more. out = mix(outside, cabin, c).
struct CabinShaper {
    Biquad ex_lo1, ex_lo2, boom, panel, in_lo;
    float c = 0.0f;
    void prepare(float sr) {
        ex_lo1.low(650.0f, 0.707f, sr); ex_lo2.low(650.0f, 0.707f, sr);
        boom.band(75.0f, 1.4f, sr); panel.band(190.0f, 4.0f, sr); in_lo.low(2500.0f, 0.707f, sr);
    }
    // (c_want 0 outside .. 1 cabin; k: the follower's coefficient a sample)
    float run(float exhaust, float intake, float c_want, float k) {
        c += (c_want - c) * k;
        const float outside = exhaust + kOutIntake * intake;
        const float dull = ex_lo2.run(ex_lo1.run(exhaust));
        const float cabin = kInExhaust * dull + kInBoom * boom.run(dull) + kInPanel * panel.run(dull) + kInIntake * in_lo.run(intake);
        return outside + (cabin - outside) * c;
    }
    static constexpr float kOutIntake = 0.20f;     // outside: the intake's share
    static constexpr float kInExhaust = 0.45f;     // the cabin: the exhaust through the body ...
    static constexpr float kInBoom    = 0.70f;     // ... its boom
    static constexpr float kInPanel   = 0.30f;     // ... a panel's hum
    static constexpr float kInIntake  = 0.60f;     // ... and the intake
};

// THE SMALL SOUNDS beside the engine (made on its thread, added to what it gives): the starter's
// whine, the turbo's whistle, a blow-off. Levels are in the engine's own scale (its loud parts near 0.4).
struct Extras {
    float sr = 44100.0f;
    float ph1 = 0.0f, ph2 = 0.0f, ph3 = 0.0f, bov_env = 0.0f, bov_amp = 0.0f, boost_s = 0.0f, starter_s = 0.0f;
    Biquad whine_n, turbo_n, bov_n;
    uint32_t rng = 0x1234567u;
    void prepare(float rate) { sr = rate; whine_n.band(900.0f, 3.0f, sr); bov_n.band(2200.0f, 0.7f, sr); turbo_n.band(5000.0f, 8.0f, sr); }
    float noise() { rng = rng * 1664525u + 1013904223u; return float(int32_t(rng)) * (1.0f / 2147483648.0f); }
    void blowoff(float amount) { bov_env = 1.0f; bov_amp = amount; }
    // starter 0..1, crank rpm, cylinders (its compression rhythm), boost 0..1
    float run(float starter, float rpm, int cylinders, float boost) {
        const float k = 1.0f / (0.02f * sr);
        starter_s += (starter - starter_s) * k; boost_s += (boost - boost_s) * k;
        float v = 0.0f;
        // the starter: its pinion's whine (1.5 x the crank's rpm in Hz) and a buzz, beaten by each compression
        const float f1 = 1.5f * (std::max)(rpm, 60.0f);
        ph1 += f1 / sr; ph1 -= std::floor(ph1);
        ph2 += float((std::max)(cylinders, 1)) * rpm / 120.0f / sr; ph2 -= std::floor(ph2);
        const float beat = 0.55f + 0.45f * std::abs(std::sin(3.14159265f * ph2));
        v += starter_s * 0.25f * beat * (std::sin(6.2831853f * ph1) + 0.45f * std::sin(12.566371f * ph1) + 0.8f * whine_n.run(noise()));
        // the turbo: a whistle that climbs with the boost, and its rush
        const float ft = 2600.0f + 5200.0f * boost_s;
        ph3 += ft / sr; ph3 -= std::floor(ph3);
        v += boost_s * boost_s * (0.030f * std::sin(6.2831853f * ph3) + 0.05f * turbo_n.run(noise()));
        // a blow-off: a short rush of air
        if (bov_env > 1.0e-4f) { v += bov_env * bov_amp * 0.22f * bov_n.run(noise()); bov_env *= std::exp(-1.0f / (0.11f * sr)); }
        return v;
    }
};

}  // namespace vibe::car_voice
