// Head, brake and landing lights, tyre marks, dust and exhaust, snow on and under the cars, pressed grass.
// (One of the files of the cars: jeep.cpp is the driving itself, vehicles/car_shared.h what they share.)
#include "engine/road_walk.h"
#include "engine/sector_tunnel.h"
#include "engine/vk_engine/vehicles/car_shared.h"
#include "engine/vk_engine/systems/car_lamps.h"
#include "engine/vk_engine/systems/car_crash.h"

namespace vibe {
namespace {

// How much light falls on the ground from the sky by day, in lux, for the sun's height (degrees)
// and the cloud's share of the direct light (1 clear): a clear noon ~100,000, sunset ~400, the end
// of civil twilight (-6) ~3, night under 0.3. What a car's head light is measured against.
float daylight_lux(float sun_deg, float direct) {
    if (sun_deg > 0.0f) {
        const float s = std::sin(glm::radians(sun_deg));
        return 400.0f + (100000.0f * s * (0.25f + 0.75f * direct) + 18000.0f * std::sqrt(s));
    }
    if (sun_deg > -6.0f) return 3.0f * std::pow(400.0f / 3.0f, (sun_deg + 6.0f) / 6.0f);
    return std::max(0.25f, 3.0f * std::pow(0.1f, (-6.0f - sun_deg) / 6.0f));
}
}  // namespace

// Tyre marks and smoke: where a tyre slides over the ground - sideways in a drift, or spinning
// or locked along it - it lays rubber on a hard surface and throws up smoke (dust off-road).
void CarLampsSys::jeep_marks(JeepState& J, float dt) {
    if (dt <= 0.0f) return;
    const glm::mat4& B = J.st.body;
    const glm::vec3 up = glm::normalize(glm::vec3(B[1]));
    const glm::vec3 com(B * glm::vec4(0.0f, J.tune.com_height, 0.0f, 1.0f));
    J.squeal = 0.0f;
    const bool own_tread = &J==eng.jeep_ && J.driving && eng.cars_x_;
    if (own_tread) for (auto& axle : eng.cars_x_->tread) axle.contact={};
    // (a burnout: the rear tyres spin on the spot - thick smoke that hangs, three times as much, bigger puffs)
    const bool burn = J.burnout && J.driving;
    const auto* damage = eng.cdmg_ ? eng.cdmg_->car(J, false) : nullptr;
    const auto* pieces = damage && damage->model ? &damage->model->pieces : nullptr;
    if (!pieces && eng.cdmg_) {  // A clean car can still have wider tyres on the rear axle.
        auto model = eng.cdmg_->models.find(J.dir);
        if (model != eng.cdmg_->models.end() && model->second) pieces = &model->second->pieces;
    }
    const float water = eng.env_ ? std::clamp(std::max(eng.env_->wet, eng.env_->rain * 1.5f), 0.f, 1.f) : 0.f;
    for (int w = 0; w < 4; ++w) {
        const glm::vec3 c(J.st.wheel[w][3]);
        const glm::vec3 axle = glm::normalize(glm::vec3(J.st.wheel[w][0]));
        const glm::vec3 fw = glm::normalize(glm::cross(up, axle));
        const glm::vec3 v = J.st.velocity + glm::cross(J.st.angular_velocity, c - com);
        const float v_lat = std::abs(glm::dot(v, axle)), v_long = std::abs(glm::dot(v, fw));
        const float radius=rolling_radius(J.st,w,J.wheel_radius);
        const float slip = std::abs(std::abs(J.st.wheel_spin[w]) * radius - v_long);
        float k = 0.0f;
        // (sideways: by the tyre's slip ANGLE - past where it grips best, 8 degrees - and not
        //  by sideways speed alone: at 100 km/h a tyre cornering well inside its grip already
        //  moves 2 - 3 m/s sideways, and every turn of the wheel at speed drew marks and smoke)
        const float ang = std::atan2(v_lat, std::max(v_long, 2.5f));
        if (J.st.wheel_contact[w]) k = std::max(glm::smoothstep(0.19f, 0.34f, ang) * glm::smoothstep(1.2f, 2.5f, v_lat), glm::smoothstep(2.2f, 7.0f, slip));
        J.tyre_scrub[w] = k;
        const glm::vec3 g = c - up * (radius - 0.035f);
        const bool hard = !on_dirt_road(g.x,g.z) &&
                          paved_contact(g,sector_roads::near_tubes().ground(g.x,g.z,world_ground_height(g.x,g.z,eng.rt_.water_level,9)));
        if (own_tread && J.st.wheel_contact[w]) {
            const auto rubber=tyre::Scrub::contact(hard && J.surf_kind[w]==0,ang,v_lat,v_long,
                                                   std::abs(J.st.wheel_spin[w])*radius);
            J.squeal=std::max(J.squeal,rubber.squeal);
            eng.cars_x_->tread[w/2].contact.include(rubber);
        }
        // Tyre deposits use signed slip. Leave the sound, smoke and terrain
        // response on their own curves. Wet pavement takes less rubber.
        const bool present = !damage || !(damage->st.lost & (1u << (car_damage::kWheelBit + w)));
        const float width = pieces ? pieces->tyre_width(w) : J.wheel_width;
        const glm::vec3 halfAxle = axle * (.48f * width);
        const float mark = present && J.st.wheel_contact[w]
            ? tyre_mark::deposit(ang, v_lat, glm::dot(v, fw), J.st.wheel_spin[w] * radius)
              * (hard ? 1.f - .58f * water : 1.f) : 0.f;
        eng.gpu_decal_tyre(&J, w, g, halfAxle, up, mark, hard);
        // Keep the forward renderer's strip history ready for a live settings change.
        auto& M = J.marks[w];
        if (!M.empty() && M.back().a > 0.f && glm::distance(M.back().p, g) > tyre_mark::kMaxStep)
            M.push_back({ M.back().p, M.back().side, 0.f });
        if (mark >= .055f && hard) {
            if (M.empty() || M.back().a <= 0.f || glm::distance(M.back().p, g) > .3f)
                M.push_back({ g, halfAxle, mark });
        } else if (!M.empty() && M.back().a > 0.f) M.push_back({ g, halfAxle, 0.f });
        if (M.size() > 700) M.erase(M.begin(), M.begin() + 150);
        // (DUST OFF THE WHEELS on unmade ground - 2026-12-04: car_tyre_smoke puts it into the smoke volume, one fluid with the tyre
        //  smoke, as its own heavy tan kind; GPU particles only where the volume does not reach or is off)
        eng.sys<CarCrashSys>().car_tyre_smoke(J, w, g, axle, up, v, dt, hard);       // (burnt rubber by the tyre's heat, as GPU particles: car_smoke.cpp; the puffs below only without them)
        if (k > 0.22f && !gpup::on()) {
            J.puff_acc += dt * k * (hard ? 22.0f : 16.0f) * (burn && w >= 2 ? 3.0f : 1.0f);
            while (J.puff_acc >= 1.0f) {
                J.puff_acc -= 1.0f;
                if (J.puffs.size() >= (burn ? 480u : 220u)) break;
                JeepState::Puff p;
                p.p = g + up * 0.12f + glm::vec3(rnd01() - 0.5f, 0.0f, rnd01() - 0.5f) * 0.25f;
                p.v = v * 0.18f + glm::vec3(rnd01() - 0.5f, 0.9f + rnd01() * 0.8f, rnd01() - 0.5f) * 0.9f;
                p.v += axle * ((J.wheel_pos[w].x < 0.0f ? -1.0f : 1.0f) * (glm::dot(axle, glm::vec3(B[0])) < 0.0f ? -1.0f : 1.0f) * (0.7f + 0.8f * rnd01()));      // (thrown out from under the car, to its side)
                p.age = 0.0f; p.life = (hard ? 1.9f : 1.2f) * (0.7f + 0.6f * rnd01());
                p.size = 0.28f + 0.2f * rnd01(); p.seed = rnd01() * 40.0f;
                p.bright = hard ? 1.0f : 0.62f;
                if (burn && w >= 2) { p.life *= 1.7f; p.size += 0.15f; p.v.y += 0.35f; }
                J.puffs.push_back(p);
            }
        }
    }
    // SMOKE STAYS OUTSIDE THE CAR. A puff grows to a metre and more and drifts; the body is in
    // its way. One that would be inside the body's box (between the wheels' outer faces, nose to
    // tail, floor to roof) is put out at the nearer side and loses its speed towards the car.
    const glm::mat4 Binv = glm::inverse(B);
    float hx, z0, z1; J.body_box(hx, z0, z1);
    for (auto& p : J.puffs) {
        if (p.engine) continue;                  // (the bonnet's smoke rises from the car itself)
        const glm::vec3 l(Binv * glm::vec4(p.p, 1.0f));
        if (std::abs(l.x) >= hx || l.z <= z0 || l.z >= z1 || l.y >= 2.1f || l.y < 0.0f) continue;
        const float side = l.x < 0.0f ? -1.0f : 1.0f;
        const glm::vec3 out = glm::normalize(glm::vec3(B[0])) * side;
        p.p += out * (hx - std::abs(l.x));
        const float in = glm::dot(p.v - J.st.velocity, -out);
        if (in > 0.0f) p.v += out * in;
    }
    // (the puffs age, drift and go in jeep_after_sim, for every car every frame - not here)
}

// A car's beam: the lit car nearest the camera (one beam at a time, like the torch).
// THE AIRCRAFT'S LANDING LIGHT (L while flying: pilot.cpp): the same kind of light as a car's head
// lights and through the same slot - a cone from under the nose, aimed a little down, narrower
// and reaching further (a landing light is a spot of some hundred thousand candela). Against
// the day it is weighed as the car's is.
bool CarLampsSys::pilot_landing_light(glm::vec4& pos, glm::vec4& dir, glm::vec4& col) const {
    if (!eng.pilot_lights_ || !eng.pilot_id_ || !eng.spacejet_) return false;
    const SpacejetFlight* f = nullptr;
    for (const auto& o : eng.spacejet_->flights) if (o.pilot == 1 && !o.dead) { f = &o; break; }
    if (!f) return false;
    const float S = eng.spacejet_->base_scale * f->scale;
    const glm::vec3 fw = glm::normalize(f->fwd), up = glm::normalize(f->up);
    const float sun_deg = eng.env_->sun_elev > -999.0f ? eng.env_->sun_elev : eng.rt_.sun_pitch_deg;
    const float k = std::min(1.0f, 14.0f / daylight_lux(sun_deg, eng.env_->cloud_direct));
    if (k < 2e-4f) return false;
    pos = glm::vec4(f->pos + fw * (4.2f * S) - up * (0.55f * S), 600.0f);
    dir = glm::vec4(glm::normalize(fw - up * 0.07f), std::cos(glm::radians(16.0f)));
    col = glm::vec4(glm::vec3(1.0f, 0.97f, 0.92f) * (140.0f * k), std::cos(glm::radians(7.0f)));
    return true;
}
// ... and its navigation lights, as glow lights (descriptors.cpp, with the exhausts'): pairs of
// (position, reach) and (colour, 0).
void CarLampsSys::pilot_nav_lights(std::vector<glm::vec4>& out) const {
    if (!eng.pilot_lights_ || !eng.pilot_id_ || !eng.spacejet_) return;
    for (const auto& f : eng.spacejet_->flights) {
        if (f.pilot != 1 || f.dead) continue;
        const float S = eng.spacejet_->base_scale * f.scale;
        const glm::vec3 fw = glm::normalize(f.fwd), up = glm::normalize(f.up), rt = glm::normalize(glm::cross(fw, up));
        const struct { glm::vec3 p, c; } L[3] = {
            { f.pos - rt * (2.7f * S) - fw * (1.2f * S), glm::vec3(1.0f, 0.06f, 0.04f) },
            { f.pos + rt * (2.7f * S) - fw * (1.2f * S), glm::vec3(0.05f, 1.0f, 0.20f) },
            { f.pos - fw * (5.6f * S) + up * (0.5f * S), glm::vec3(1.0f, 1.0f, 1.0f) } };
        for (const auto& l : L) { out.push_back(glm::vec4(l.p, 5.0f)); out.push_back(glm::vec4(l.c * 0.9f, 0.0f)); }
    }
}

bool CarLampsSys::jeep_headlights(glm::vec4& pos, glm::vec4& dir, glm::vec4& col) const {

    if (!globe::current().home) return false;
    const JeepState* best = nullptr; float bd = 350.0f;
    for (const JeepState* c : eng.jeep_all_) {
        if (!c->posed || !c->lights_on || !c->head_power()) continue;
        const float d = glm::distance(glm::vec3(c->st.body[3]), eng.player_.eye_position()) - (c == eng.jeep_ && c->driving ? 1000.0f : 0.0f);
        if (d < bd) { bd = d; best = c; }
    }
    if (!best) return false;
    const glm::mat4& B = best->st.body;
    const glm::vec3 f = -glm::normalize(glm::vec3(B[2])), up = glm::normalize(glm::vec3(B[1]));
    const glm::vec3 p = glm::vec3(B * glm::vec4(best->beam_origin(), 1.0f)) + f * 0.12f;
    // Dipped: aimed a little down, wide and flat - the shape is the shader's (scene_ubo.glsl
    // car_beam_pattern: a sharp cut-off just under the horizon, a wide spread, the brightest
    // part just under the cut), asked for by col.w > 1.5.
    pos = glm::vec4(p, 270.0f);        // (was 95 m: the road was dark a few car lengths ahead)
    dir = glm::vec4(glm::normalize(f - up * 0.030f), std::cos(glm::radians(40.0f)));
    // HOW BRIGHT AGAINST THE DAY (2026-11-27: "car lights during the day are way too bright, it
    // lights the entire grass field"). A dipped beam puts some tens of lux on the road ahead;
    // the sun and sky put 400 lux on the ground at sunset and up to 100,000 at noon. The beam's
    // strength here (52) is the one that looks right at night, where the eye is adapted to a
    // few lux; against the day it is that times (a few lux / the day's lux): at noon about a
    // ten-thousandth - not seen on the ground at all, as by day; at sunset a hundredth; in the
    // dusk it comes up to full. VIBE_CAR_BEAM_DAY=1: as before (full strength by day too).
    static const bool kOld = std::getenv("VIBE_CAR_BEAM_DAY") != nullptr;
    const float sun_deg = eng.env_->sun_elev > -999.0f ? eng.env_->sun_elev : eng.rt_.sun_pitch_deg;
    const float k = kOld ? 1.0f : std::min(1.0f, 5.0f / daylight_lux(sun_deg, eng.env_->cloud_direct));
    if (k < 2e-4f) return false;       // (nothing that would show: the slot is the torch's again)
    col = glm::vec4(glm::vec3(1.0f, 0.96f, 0.88f) * (52.0f * k * best->head_power()), kOld ? std::cos(glm::radians(13.0f)) : 2.0f);
    if (kOld) dir.w = std::cos(glm::radians(34.0f));
    return true;
}

// Hot air behind running cars (lens_fx.cpp: the heat shimmer): one source a car, at the tail
// low down, stronger the harder the engine works. Returns whether the camera is in a car's
// cabin (the driver's nearest view: no rain on the lens there).
bool CarLampsSys::jeep_heat_sources(std::vector<glm::vec4>& out, glm::vec3 eye) const {
    if (!globe::current().home) return false;
    auto add = [&](const JeepState* c) {
        if (!c || !c->posed || !c->snd_running) return;
        const glm::mat4& B = c->st.body;
        const glm::vec3 tail = 0.5f * (c->tail[0] + c->tail[1]);
        const glm::vec3 at = c->pipes.empty() ? glm::vec3(c->tail[1].x * 0.55f, 0.42f, tail.z + 0.35f) : c->pipes.back().p + c->pipes.back().dir * 0.3f;
        const glm::vec3 p = glm::vec3(B * glm::vec4(at, 1.0f));
        if (glm::distance(p, eye) > 70.0f) return;
        const float rpm = glm::clamp(c->snd_rpm / std::max(c->tune.engine_max_rpm, 1000.0f), 0.0f, 1.0f);
        // (2026-12-03, "the exhaust is a bit too much, specially when driving and behind it": it was 0.55 + 0.9 rpm + 0.5 load at any
        //  speed. Now faint at idle, by the load, and torn away by the car's own wake as it moves - engine/car_smoke.h exhaust_step)
        (void)rpm;
        const float k = eng.sys<CarCrashSys>().car_exhaust_shimmer(c);
        if (k < 0.04f) return;
        out.push_back(glm::vec4(p + glm::vec3(0.0f, 0.25f, 0.0f), 0.55f));
        out.push_back(glm::vec4(k, 1.6f, 2.0f, 9.0f));
    };
    for (const JeepState* c : eng.jeep_all_) add(c);
    for (const NpcCar& nc : eng.npc_cars_)
        if (nc.agent >= 0 && std::find(eng.jeep_all_.begin(), eng.jeep_all_.end(), nc.car) == eng.jeep_all_.end()) add(nc.car);
    return eng.jeep_ && eng.jeep_->driving && eng.jeep_->cam_mode == 3;       // (2026-11-27: the seat view; the near chase view was taken for the cabin before there was one)
}

// Evening: when a car that drives has its lights on. The clock's lantern factor when the day
// runs (it comes up through the dusk), else the sun's height: on from when the sun is under
// about 12 degrees.
bool CarLampsSys::cars_need_lights() const {
    const float night = eng.env_->night >= 0.0f ? eng.env_->night : 1.0f - glm::smoothstep(4.0f, 16.0f, eng.rt_.sun_pitch_deg);
    return night > 0.10f || eng.rt_.sun_pitch_deg < 12.0f;
}

void CarLampsSys::jeep_fx(std::vector<Vertex>& marks, std::vector<Vertex>& puffs, std::vector<Vertex>& glow, glm::vec3 eye, glm::vec3 R, glm::vec3 U) {
    if (!globe::current().home) return;
    // (a head lamp's glow by day: a third of the night's - a lamp that is on shows, it does not blaze; the dusk brings it up)
    const float head_day = 0.35f + 0.65f * glm::smoothstep(0.001f, 0.2f, std::min(1.0f, 5.0f / daylight_lux(eng.env_->sun_elev > -999.0f ? eng.env_->sun_elev : eng.rt_.sun_pitch_deg, eng.env_->cloud_direct)));
    // A LAMP FAR OFF IS A DIMMER POINT, NOT A CONSTANT BLOB (2026-12-01, the owner: "car lights glow a
    // bit too much, especially the red lights"): the glow was max(r, 0.012 d) - from 20 m on a disc of
    // about five render pixels at full brightness at any distance (1.2 m wide at 100 m). Now never under
    // three render pixels (stable under the upscaler's jitter) and, beyond `far_m` metres, its brightness
    // falls with 1/d^2 (fx.cpp point_glow, the same rule). VIBE_TEST_GLOW_OLD=1: as it was.
    static const bool glow_old = std::getenv("VIBE_TEST_GLOW_OLD") != nullptr;
    const float px_ang = 1.678f / std::max(1.0f, static_cast<float>(eng.render_extent_.height));
    auto flare = [&](glm::vec3 p, glm::vec3 out, float r, glm::vec3 tint, float far_m) {
        const glm::vec3 to = eye - p;
        const float d = glm::length(to);
        const float facing = d > 1e-3f ? glm::dot(to / d, out) : 0.0f;       // (a lamp shines to its own side)
        if (facing < 0.05f || d > 900.0f) return;
        const float k = glm::smoothstep(0.05f, 0.5f, facing);
        const float fall = glow_old || d <= far_m ? 1.0f : (far_m / d) * (far_m / d);
        if (fall < 0.004f) return;
        const float rr = (glow_old ? std::max(r, 0.012f * d) : std::max(r, d * px_ang * 3.0f)) * (0.6f + 0.4f * k);
        const glm::vec3 t = tint * (k * fall), a = R * rr, b = U * rr;
        const Vertex q0{ p - a - b, t, { -1.0f, -1.0f } }, q1{ p + a - b, t, { 1.0f, -1.0f } };
        const Vertex q2{ p + a + b, t, { 1.0f, 1.0f } }, q3{ p - a + b, t, { -1.0f, 1.0f } };
        glow.insert(glow.end(), { q0, q1, q2, q0, q2, q3 });
    };
    // (every car's lamps, the traffic's too: a sprite per lit cluster in its own outline - car_lamps.cpp, 2026-12-03)
    car_lamps_glare(glow, eye, R, U, head_day);
    // (the police cars' light bars: the lamp that is lit, seen from all round)
    if (eng.cars_x_)
        for (const CarTrafficState::Bar& b : eng.cars_x_->bars)
            for (int s = 0; s < 2 && b.agent >= 0; ++s)
                if (b.lit[s]) { const glm::vec3 to = eye - b.lamp[s]; if (glm::dot(to, to) > 1e-4f) flare(b.lamp[s], glm::normalize(to), 0.50f, (s == 0 || b.blue ? glm::vec3(0.10f, 0.28f, 1.0f) : glm::vec3(1.0f, 0.06f, 0.05f)) * 3.4f, 120.0f); }
    for (const JeepState* c : eng.jeep_all_) {
        if (c->posed) {
            const glm::mat4& B = c->st.body;
            const glm::vec3 f = -glm::normalize(glm::vec3(B[2]));
            for (int s = 0; s < 2; ++s) {
            }
        }
        for (int w = 0; w < 4 && !eng.gpu_decals_on(); ++w) {          // (the GPU decal store lays them instead: gpu_decal_tyre)
            const auto& M = c->marks[w];
            for (size_t i = 0; i + 1 < M.size(); ++i) {
                if (M[i].a <= 0.0f) continue;                       // (the end of one mark: a gap to the next)
                const glm::vec3 step = M[i + 1].p - M[i].p;
                const float scale = glm::length(step) * glm::length(M[i].side);
                if (scale < 1.e-6f) continue;
                const glm::vec3 t(std::abs(glm::dot(step, M[i].side)) / scale, 0.f, 0.f);
                const Vertex q0{ M[i].p - M[i].side, t, { M[i].a, -1.0f } }, q1{ M[i].p + M[i].side, t, { M[i].a, 1.0f } };
                const Vertex q2{ M[i + 1].p + M[i + 1].side, t, { M[i + 1].a, 1.0f } }, q3{ M[i + 1].p - M[i + 1].side, t, { M[i + 1].a, -1.0f } };
                marks.insert(marks.end(), { q0, q1, q2, q0, q2, q3 });
            }
        }
        // SMOKE IS NOT DRAWN INTO THE CAR. A puff is a flat round picture turned to the eye, grown
        // to a metre and a half: one at a rear wheel reached right across the car, and from behind
        // everything ahead of it - the seats, the driver - stood in smoke. A puff is drawn no wider
        // than its distance from the body's box allows (jeep_marks keeps its middle outside): small
        // at the tyre, full size once the car has left it behind or it has drifted clear.
        float hx, z0, z1; c->body_box(hx, z0, z1);
        const glm::mat4 Binv = c->puffs.empty() || !c->posed ? glm::mat4(1.0f) : glm::inverse(c->st.body);
        for (const auto& p : c->puffs) {
            const float f = p.age / p.life;
            const float a = 0.34f * std::min(1.0f, p.age * 9.0f) * (1.0f - f) * (1.0f - f);
            float size = p.size;
            if (c->posed && !p.engine) {
                const glm::vec3 l(Binv * glm::vec4(p.p, 1.0f));
                const glm::vec3 o(std::max(std::abs(l.x) - hx, 0.0f), std::max(std::max(-l.y, l.y - 1.6f), 0.0f), std::max(std::max(z0 - l.z, l.z - z1), 0.0f));
                size = std::min(size, glm::length(o) + 0.30f);
            }
            const glm::vec3 t(a, p.bright, p.seed);
            const glm::vec3 r = R * size, u = U * size;
            const Vertex q0{ p.p - r - u, t, { -1.0f, -1.0f } }, q1{ p.p + r - u, t, { 1.0f, -1.0f } };
            const Vertex q2{ p.p + r + u, t, { 1.0f, 1.0f } }, q3{ p.p - r + u, t, { -1.0f, 1.0f } };
            puffs.insert(puffs.end(), { q0, q1, q2, q0, q2, q3 });
        }
    }
}


// The cars the grass lies down under (scene UBO car_press, grass_raymarch.frag): the one driven
// here and the nearest other that moves or was just left. Behind a car the grass is still down
// over the stretch it drove in the last second and a half (25 m at most): a straight stretch
// behind where it faces now - in a bend the far end of it lies a little beside the real track.
void CarLampsSys::jeep_grass_press(glm::vec4 out[4]) const {
    for (int i = 0; i < 4; ++i) out[i] = glm::vec4(0.0f);
    if (!globe::current().home) return;                        // (cars stand in home's chart)
    const glm::vec3 eye = eng.player_.eye_position();
    const JeepState* pick[2] = { nullptr, nullptr };
    float best[2] = { 1e9f, 1e9f };
    for (const JeepState* c : eng.jeep_all_) {
        if (!c->posed) continue;
        const float d = glm::distance(glm::vec3(c->st.body[3]), eye);
        if (d > 250.0f) continue;
        for (int k = 0; k < 2; ++k)
            if (d < best[k]) {
                if (k == 0) { best[1] = best[0]; pick[1] = pick[0]; }
                best[k] = d; pick[k] = c;
                break;
            }
    }
    for (int k = 0; k < 2; ++k) {
        const JeepState* c = pick[k];
        if (!c) continue;
        const glm::mat4& B = c->st.body;
        glm::vec2 f(-B[2].x, -B[2].z);
        const float fl = glm::length(f);
        if (fl < 1e-3f || B[1].y < 0.3f) continue;             // (on its side or roof: nothing under it)
        f /= fl;
        const float half_w = 0.5f * std::abs(c->wheel_pos[1].x - c->wheel_pos[0].x) + 0.5f * c->wheel_width + 0.12f;
        const float half_l = 0.5f * std::abs(c->wheel_pos[2].z - c->wheel_pos[0].z) + c->wheel_radius + 0.35f;
        const glm::vec3 mid(B * glm::vec4(0.0f, 0.0f, 0.5f * (c->wheel_pos[0].z + c->wheel_pos[2].z), 1.0f));
        const float along = glm::dot(glm::vec2(c->st.velocity.x, c->st.velocity.z), f);      // (reversing: no stretch behind)
        out[2 * k]     = glm::vec4(mid.x, mid.z, f.x, f.y);
        out[2 * k + 1] = glm::vec4(half_w, half_l, glm::clamp(along * 1.5f, 0.0f, 25.0f), 1.0f);
    }
}
void CarLampsSys::cars_snow_tick(float dt) {
    if (dt <= 0.0f) return;
    VIBE_CAR_WEATHER_IN(in)
    for (JeepState* c : eng.jeep_all_) {
        if (!c->posed) continue;
        car_weather_tick(*c, glm::length(c->st.velocity), dt, eng.physics_.get(), in, eng.env_->ws_rate);
    }
}

// The cars' snow for the scene block (scene_ubo.glsl car_snow): the eight posed cars nearest the
// eye within 300 m, two vec4 each - [0] xy the middle (world xz), zw the way it faces; [1] x half
// its width, y half its length, z its floor's height (world y), w the share of its snow left.
// An unused slot has x = 0 (the shader stops there). A car not in the list keeps all its snow.
void CarLampsSys::jeep_snow_fill(glm::vec4 out[16]) const {
    for (int i = 0; i < 16; ++i) out[i] = glm::vec4(0.0f);
    if (!globe::current().home) return;
    const glm::vec3 eye = eng.player_.eye_position();
    std::vector<std::pair<float, const JeepState*>> near_;
    auto add = [&](const JeepState* c) {
        if (!c || !c->posed) return;          // (every car near: each carries its own wetness too)
        const float d = glm::distance(glm::vec3(c->st.body[3]), eye);
        if (d < 300.0f) near_.push_back({ d, c });
    };
    for (const JeepState* c : eng.jeep_all_) add(c);
    for (const NpcCar& nc : eng.npc_cars_) if (nc.agent >= 0) add(nc.car);
    std::sort(near_.begin(), near_.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (size_t k = 0; k < near_.size() && k < 8; ++k) {
        const JeepState* c = near_[k].second;
        const glm::mat4& B = c->st.body;
        glm::vec2 f(-B[2].x, -B[2].z);
        const float fl = glm::length(f);
        f = fl > 1e-3f ? f / fl : glm::vec2(0.0f, -1.0f);
        float hx, z0, z1; c->body_box(hx, z0, z1);
        const glm::vec3 mid(B * glm::vec4(0.0f, 0.0f, 0.5f * (z0 + z1), 1.0f));
        out[2 * k]     = glm::vec4(mid.x, mid.z, f.x, f.y);
        out[2 * k + 1] = glm::vec4(hx + 0.05f, 0.5f * (z1 - z0) + 0.05f, mid.y,
                                   // (w: its snow as a share of the ground's, 0 .. 0.999, plus its own wetness x 255 in the whole part - scene_ubo.glsl car_snow_at, car_wet_at)
                                   std::min(c->snow / std::max(eng.env_->snow, 1e-3f), 0.999f) + std::floor(glm::clamp(c->wet, 0.0f, 1.0f) * 255.0f));
    }
}

}  // namespace vibe
