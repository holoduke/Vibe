#pragma once
#include "engine/car_voice.h"
#include <string_view>

namespace vibe::car_voice {

// Acoustic design values for the game fleet. Petrol geometry and firing order
// come from the corresponding .mr file. Diesels use the four-stroke model below.
struct Motor {
    std::string_view kind;
    float rated, pipe_hz;
    const char* order = nullptr;  // even firing, one digit per diesel cylinder
    float litres = 0, compression = 0;
    bool diesel() const { return order != nullptr; }
};
inline constexpr Motor motors[] = {
    {"saloon",6500,116}, {"police",6500,132}, {"jeep",4600,96},
    {"roadster",6800,148}, {"estate",6000,101}, {"hatchback",6600,138},
    {"suv",5400,92}, {"pickup",4800,85}, {"banger",6200,143},
    {"sportscar",9000,172}, {"muscle",6000,81}, {"apex8",12000,195}, {"comet27",8100,142},
    {"truck",4400,83,"153624",4.5f,17.5f}, {"towtruck",3000,70,"153624",7.2f,17},
    {"bus",2800,56,"153624",12.8f,16.5f}, {"tipper",2800,76,"153624",6.7f,17.3f},
    {"refueller",2600,61,"153624",11.8f,17}, {"crashtender",2800,68,"15486372",16.4f,16},
    {"tug",3000,91,"1342",4.4f,18}, {"roller",2600,98,"1342",3.6f,18.5f},
    {"van",4800,125,"1342",2.3f,16}, {"ambulance",4800,111,"1342",2.8f,16.5f}
};
inline const Motor* motor(std::string_view path) {
    path.remove_prefix(path.find_last_of("/\\") + 1);
    path = path.substr(0, path.find('.'));
    for (const auto& m : motors) if (m.kind == path) return &m;
    return nullptr;
}

struct Stems { float pipe = 0, bay = 0, intake = 0; };

// Reduced-order compression ignition for audio only. Track injections in
// crank angle, with a pilot and main pressure rise, then release each charge
// to the manifold at exhaust valve opening. No torque feedback to the wheels.
struct Diesel {
    static constexpr float sr = 44100;
    const Motor& m;
    int count, next = 0;
    float phase = 0, knock = 0, puff = 0, breath = 0;
    float compressed, expansion, temperature;
    struct Charge { float angle = 200, fuel = 0, delay = 0, release = 0; };
    Charge charge[8]{};
    Biquad block, pipe, shell, air, low, dc;
    uint32_t seed = 5761;
    float noise() { seed = seed * 1664525u + 1013904223u; return float(int32_t(seed)) / 2147483648.f; }
    explicit Diesel(const Motor& model) : m(model), count(int(std::string_view(m.order).size())) {
        // Approximate polytropic compression and expansion to the exhaust
        // valve angle (140 degrees after TDC). Pressures in bar, T in K.
        compressed = std::pow(m.compression,1.34f);
        temperature = 315.f*compressed/m.compression;
        expansion = std::pow(1.f+.883f*(m.compression-1.f),1.29f);
        block.band(1750.f - 190.f * m.litres / count, 3.4f, sr);
        shell.band(390 + 2*m.pipe_hz, 2.2f, sr);
        pipe.band(m.pipe_hz, 1.3f, sr);
        air.band(410, 1.6f, sr);
        low.low(680, .75f, sr);
        dc.high(32, .7f, sr);
    }
    Stems sample(float rpm, float load, float boost, bool firing, float damage, float leak) {
        const float degrees = rpm * (6.f/sr);
        phase += degrees * (count / 720.f);
        if (phase >= 1) {
            phase -= 1;
            const int id = m.order[next] - '1';
            next = (next+1)%count;
            // Cylinder imbalance and intermittent loss of injection under damage.
            const float fuel = firing && noise() > damage*damage*1.35f-1 ?
                (.32f+.68f*load) * (1+.025f*id+.055f*noise()) : 0;
            const float delay_ms = .72f*std::exp(2600.f*(1/temperature-1/820.f))/(1+.25f*boost);
            charge[id] = {0,fuel,std::clamp(delay_ms*rpm*.006f,1.f,16.f),0};
            knock += .23f*fuel;
        }
        for (int i=0; i<count; ++i) {
            auto& c = charge[i];
            const float prev = c.angle;
            c.angle += degrees;
            if (prev < c.delay && c.angle >= c.delay) {
                const float rise = c.fuel*(83.f+26.f*boost);
                const float peak = compressed*(1+.6f*boost)+rise;
                knock += rise*(.010f+.00035f*c.delay);
                c.release = (peak/expansion - (1.f+.6f*boost))*.32f;
            }
            if (prev < 140 && c.angle >= 140)
                puff += c.release*(.93f+.07f*noise());
            if (prev < 360 && c.angle >= 360) breath += .23f+.77f*load;
        }
        knock *= .985f; puff *= .994f; breath *= .991f;
        const float gas = puff * (1+.22f*noise());
        const float burn = knock * noise();
        const float body = dc.run(low.run(gas));
        return { .63f*body + .54f*pipe.run(body) + .28f*leak*(gas-body-puff),
                 .42f*block.run(burn) + .33f*shell.run(burn),
                 .45f*air.run(breath*(1+.35f*noise())) };
    }
};

// Shaft orders follow wheel speed independently of engine speed during a
// shift. A torque reversal takes up lash once, with hysteresis at coast.
struct Mechanics {
    float mesh = 0, diff = 0, crank = 0, shock = 0, slip = 0, prev = 0;
    int gear = 0, direction = 0;
    float bite = 1, transmitted = 0, braking = 0;
    Biquad case_ring, clutch, pipe;
    uint32_t seed = 299;
    void prepare(float hz) {
        case_ring.band(325, 4, 44100); clutch.band(720, .8f, 44100); pipe.band(hz,1.3f,44100);
    }
    void update(int g, float load, float speed, float engagement = -1, float torque = 0) {
        const bool coupled = engagement >= 0;
        const float previous = bite;
        bite = coupled ? std::clamp(engagement,0.f,1.f) : 1.f;
        transmitted = coupled ? std::clamp(torque,-1.f,1.f) : load;
        braking = std::clamp(-transmitted*6.f,0.f,1.f);
        if (gear && g != gear) { slip = coupled ? .25f : 1.f; shock = .35f; }
        gear = g;
        if (previous < .12f && bite >= .12f && speed > .5f) shock = .55f;
        const int sign = coupled ? (torque > .075f ? 1 : torque < -.018f ? -1 : direction)
                                 : (load > .22f ? 1 : load < .09f ? -1 : direction);
        if (direction && sign != direction && speed > 1 && bite > .1f) shock = 1;
        direction = sign;
    }
    static float wave(float& p, float hz) {
        p += hz/44100.f; p -= std::floor(p); return std::sin(6.2831853f*p);
    }
    float sample(float rpm, float wheel_hz, float final_drive, float load, float damage, float gate) {
        seed = seed * 1664525u + 1013904223u;
        const float n = float(int32_t(seed))/2147483648.f;
        shock *= .9984f; slip *= .99976f;
        float pinion = wheel_hz * final_drive;
        const float w = wave(mesh, (std::min)(pinion*17,8500.f));
        const float d = wave(diff, (std::min)(pinion*11,7200.f));
        const float rot = wave(crank,rpm/60);
        const float knock = (std::max)(0.f,rot-.82f)*damage*damage;
        const float drive = (std::min)(1.f,wheel_hz*.7f) * (1-slip);
        const float friction = 4*bite*(1-bite)*std::abs(transmitted);
        return drive * ((gear<0?.026f:.006f)*w*(.28f+std::abs(transmitted))*bite + .004f*d*(.4f+.5f*load+1.6f*braking))
             + case_ring.run(n*(shock*.39f+knock*3.f))
             + clutch.run(n*(slip*.11f+friction*.085f+gate*.043f))
             + .008f*rot*load;
    }
    float exhaust(float x, float leak) {
        const float edge = x-prev; prev=x;
        return x + .19f*pipe.run(x) + leak*(.36f*x + 1.9f*edge);
    }
};
} // namespace vibe::car_voice
