// The police cars' light bars and stickers.
// (One of the files of the cars: jeep.cpp is the driving itself, vehicles/car_shared.h what they share.)
#include "engine/vk_engine/vehicles/car_shared.h"
#include "engine/vk_engine/systems/car_seats.h"
#include "engine/vk_engine/systems/packages.h"

namespace vibe {
namespace {

// =======================================================================================
// THE POLICE (until 2026-12-10 "the military police", in olive drab). Two of the NPC engine's cars are the police's
// (npc.cpp make_driver), and the hunt adds more: drawn with the police car's model (assets/police: white, a yellow-and-
// navy check band, POLICE - tools/police/make_police.py) with a light bar on the roof. They patrol with the traffic; now and
// then the siren goes on - then they drive fast, the bar flashes blue and red, and the others
// make way (all of that is the NPC engine's: View::style says which car is the police's and
// whether its siren is on, on every machine).
//   the bar    three small parts made here (a base and two lamps), drawn on the roof of the
//              model lent to a police car; the lamps are lit in turn while the siren is on
//              and throw a glow (jeep_fx);
//   the siren  engine/siren_synth.h makes the sound - wail and yelp, no recording - and
//              siren_audio_tick plays it from the car.
// Hooks: VIBE_LOG_TRAFFIC=1 (who pulls out to pass, who is back, sirens on and off, what is
// heard: each siren's distance and gain every half second), VIBE_TEST_SIREN=1 (every siren on;
// =stay: and the eye is put beside one and stays - with VIBE_TEST_HOLD), VIBE_NO_SIREN=1 (no sound), VIBE_SIREN_GAIN=<x>,
// VIBE_NPC_CAM=police / passing (the eye goes with a police car / a car that is passing).
// The bar's three boxes in its own frame (the roof's middle at 0): middle and half size.
const glm::vec3 kBarC[3] = { { 0.0f, 0.03f, 0.0f }, { -0.30f, 0.10f, 0.0f }, { 0.30f, 0.10f, 0.0f } };
const glm::vec3 kBarH[3] = { { 0.58f, 0.03f, 0.15f }, { 0.24f, 0.05f, 0.12f }, { 0.24f, 0.05f, 0.12f } };
const glm::vec3 kBarLamp[2] = { { 0.05f, 0.16f, 1.0f }, { 1.0f, 0.05f, 0.04f } };      // blue on the left, red on the right
}  // namespace

void CarSeatsSys::police_init() {
    if (!eng.cars_x_ || eng.npc_cars_.empty()) return;
    std::vector<CastleMeshGpu> made;
    for (int p = 0; p < 3; ++p) {
        game::LevelMesh lm;
        for (int k = 0; k < 3; ++k)
            for (int s = -1; s <= 1; s += 2) {
                glm::vec3 n(0.0f), u(0.0f), v(0.0f);
                n[k] = float(s); u[(k + 1) % 3] = 1.0f; v[(k + 2) % 3] = 1.0f;
                const float hu = kBarH[p][(k + 1) % 3], hv = kBarH[p][(k + 2) % 3];
                const glm::vec3 o = kBarC[p] + n * kBarH[p][k];
                glm::vec3 a = o - u * hu - v * hv, b = o + u * hu - v * hv, c = o + u * hu + v * hv, d = o - u * hu + v * hv;
                if (glm::dot(glm::cross(b - a, d - a), n) < 0.0f) std::swap(b, d);
                const uint32_t i0 = uint32_t(lm.verts.size());
                lm.verts.push_back({ a, n, 0.0f, 0.0f }); lm.verts.push_back({ b, n, 1.0f, 0.0f });
                lm.verts.push_back({ c, n, 1.0f, 1.0f }); lm.verts.push_back({ d, n, 0.0f, 1.0f });
                lm.idx.insert(lm.idx.end(), { i0, i0 + 1, i0 + 2, i0, i0 + 2, i0 + 3 });
            }
        lm.tex_albedo = lm.tex_normal = -1;
        lm.tint = lm.fallback = p == 0 ? glm::vec3(0.03f, 0.03f, 0.035f) : kBarLamp[p - 1] * 0.45f;
        if (p > 0) { lm.emissive = kBarLamp[p - 1]; lm.full_emissive = true; }
        lm.relief = 0.0f;
        lm.bmin = kBarC[p] - kBarH[p]; lm.bmax = kBarC[p] + kBarH[p];
        made.push_back(eng.sys<PackagesSys>().make_mesh_part(lm));
    }
    eng.sys<PackagesSys>().build_mesh_part_blas(made);
    for (auto& g : made) eng.jeep_owned_.push_back(g);
    const glm::mat4 away = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -20000.0f, 0.0f));
    for (int k = 0; k < 2 + npc::Medic::kFleet + 4; ++k) {   // (the two police cars' and the ambulances': npc/medic.h; 4 for the players' ambulances: car_work_tick)
        CarTrafficState::Bar b;
        b.first = eng.jeep_draw_.size();
        for (int p = 0; p < 3; ++p) {
            CastleMeshGpu g = made[size_t(p)];
            g.xf = g.xf_prev = away; g.bmin = g.bmax = glm::vec3(0.0f, -20000.0f, 0.0f); g.emissive = glm::vec4(0.0f);
            eng.jeep_draw_.push_back(g);
        }
        eng.cars_x_->bars.push_back(b);
    }
}

void CarSeatsSys::police_place(float dt) {
    if (!eng.cars_x_) return;
    CarTrafficState& X = *eng.cars_x_;
    X.flash_t += dt;
    static const bool lg = std::getenv("VIBE_LOG_TRAFFIC") != nullptr;
    // (the log: what changed about a car since the last frame)
    for (size_t i = 0; i < eng.npc_views_.size() && i < 100; ++i) {
        const npc::View& v = eng.npc_views_[i];
        const uint8_t st = v.kind == npc::Kind::Car && !v.hidden ? v.style : uint8_t(0);
        const uint8_t ch = uint8_t(st ^ X.style_was[i]);
        if (lg && ch) {
            if (ch & npc::kCarOvertaking) log::infof("[traffic] car %d %s at (%.0f, %.0f), %.1f m/s%s", int(i), (st & npc::kCarOvertaking) ? "pulls out to pass" : "is back in its lane", v.pos.x, v.pos.z, double(v.speed), (st & npc::kCarPolice) ? " (police)" : "");
            if (ch & npc::kCarSiren) log::infof("[traffic] police car %d: siren %s at (%.0f, %.0f), %.0f m from the eye", int(i), (st & npc::kCarSiren) ? "ON" : "off", v.pos.x, v.pos.z, double(glm::distance(v.pos, eng.player_.eye_position())));
        }
        X.style_was[i] = st;
    }
    if (lg && eng.npc_ && !eng.npc_->replica() && eng.frame_number_ % 600 == 0) {
        const npc::World::Traffic t = eng.npc_->traffic();
        log::infof("[traffic] on the road: %d slow, %d speeders, %d police (%d with the siren on), %d passing now; overtakes so far %d, given up %d; the fastest drives %.1f m/s",
                   t.slow, t.speeders, t.police, t.sirens, t.overtaking, t.overtakes, t.given_up, double(t.fastest));
        // (what stands on the road for the traffic, and who is held up by it: npc.cpp "A JAM")
        std::istringstream ds(eng.npc_->describe_road());
        for (std::string ln; std::getline(ds, ln);) log::infof("[traffic]   %s", ln.c_str());
    }
    // ---- the light bars: one on each police car that is shown
    const glm::mat4 away = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -20000.0f, 0.0f));
    std::vector<int> was;
    for (CarTrafficState::Bar& b : X.bars) { was.push_back(b.agent); b.agent = -1; b.lit[0] = b.lit[1] = false; }
    size_t k = 0;
    for (const NpcCar& nc : eng.npc_cars_) {
        if (k >= X.bars.size()) break;
        if (nc.agent < 0 || !nc.car->posed || size_t(nc.agent) >= eng.npc_views_.size()) continue;
        const npc::View& v = eng.npc_views_[size_t(nc.agent)];
        if (v.kind != npc::Kind::Car || v.hidden || !(v.style & (npc::kCarPolice | npc::kCarAmbulance))) continue;      // (and the ambulances': npc/medic.h)
        const JeepState& J = *nc.car;
        CarTrafficState::Bar& b = X.bars[k];
        b.agent = nc.agent; b.siren = (v.style & (npc::kCarSiren | npc::kCarLights)) != 0;      /* (kCarLights: at a scene, the bar flashes and the siren is silent) */ b.blue = (v.style & npc::kCarAmbulance) != 0;
        float top = 0.0f;
        for (size_t i = 0; i < J.n_body && i < J.local.size(); ++i) top = std::max(top, J.local[i].second.y);
        // The whip aerials extend above the roof skin on both reserve cars.
        if (J.dir==npc::kMilitaryDir) top=1.73f;
        if (J.dir==npc::kArmourDir) top=2.30f;
        const glm::mat4 on_roof = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, top - 0.012f, J.seat.z + 0.12f));
        const glm::mat4 M = J.st.body * on_roof, Mp = was[k] == nc.agent ? J.body_prev * on_roof : M;
        // (the siren on: the two lamps in turn, each a double flash)
        if (b.siren) {
            const float ph = X.flash_t * 1.7f - std::floor(X.flash_t * 1.7f);
            const float sub = ph * 8.0f - std::floor(ph * 8.0f);
            b.lit[0] = ph < 0.5f && sub < 0.62f;
            b.lit[1] = ph >= 0.5f && sub < 0.62f;
        }
        for (int p = 0; p < 3; ++p) {
            CastleMeshGpu& g = eng.jeep_draw_[b.first + size_t(p)];
            g.xf_prev = Mp; g.xf = M;
            world_aabb_of_box(M * glm::translate(glm::mat4(1.0f), kBarC[p]), kBarH[p], g.bmin, g.bmax);
            if (p > 0) g.emissive = b.lit[p - 1] ? glm::vec4(kBarLamp[b.blue ? 0 : p - 1] * 9.0f, 2.0f) : glm::vec4(0.0f);
        }
        for (int s = 0; s < 2; ++s) b.lamp[s] = glm::vec3(M * glm::vec4(kBarC[s + 1] + glm::vec3(0.0f, 0.06f, 0.0f), 1.0f));
        ++k;
    }
    // (the players' ambulances with the siren on - their driver's G: car_work_tick - flash blue the same way)
    for (size_t pi = 0; pi < eng.jeep_all_.size() && k < X.bars.size(); ++pi) {
        const JeepState& J = *eng.jeep_all_[pi];
        if (!J.posed || !J.siren || dir_kind(J.dir) != npc::kAmbulance) continue;
        CarTrafficState::Bar& b = X.bars[k];
        b.agent = 100000 + int(pi); b.siren = true; b.blue = true;
        float top = 0.0f;
        for (size_t i = 0; i < J.n_body && i < J.local.size(); ++i) top = std::max(top, J.local[i].second.y);
        const glm::mat4 on_roof = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, top - 0.012f, J.seat.z + 0.12f));
        const glm::mat4 M = J.st.body * on_roof, Mp = was[k] == b.agent ? J.body_prev * on_roof : M;
        const float ph = X.flash_t * 1.7f - std::floor(X.flash_t * 1.7f);
        const float sub = ph * 8.0f - std::floor(ph * 8.0f);
        b.lit[0] = ph < 0.5f && sub < 0.62f;
        b.lit[1] = ph >= 0.5f && sub < 0.62f;
        for (int p = 0; p < 3; ++p) {
            CastleMeshGpu& g = eng.jeep_draw_[b.first + size_t(p)];
            g.xf_prev = Mp; g.xf = M;
            world_aabb_of_box(M * glm::translate(glm::mat4(1.0f), kBarC[p]), kBarH[p], g.bmin, g.bmax);
            if (p > 0) g.emissive = b.lit[p - 1] ? glm::vec4(kBarLamp[0] * 9.0f, 2.0f) : glm::vec4(0.0f);
        }
        for (int s = 0; s < 2; ++s) b.lamp[s] = glm::vec3(M * glm::vec4(kBarC[s + 1] + glm::vec3(0.0f, 0.06f, 0.0f), 1.0f));
        ++k;
    }
    for (size_t i = k; i < X.bars.size(); ++i)
        for (int p = 0; p < 3; ++p) {
            CastleMeshGpu& g = eng.jeep_draw_[X.bars[i].first + size_t(p)];
            g.xf = g.xf_prev = away; g.bmin = g.bmax = glm::vec3(0.0f, -20000.0f, 0.0f); g.emissive = glm::vec4(0.0f);
        }
}

}  // namespace vibe
