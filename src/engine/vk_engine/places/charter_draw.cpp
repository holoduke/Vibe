// WHAT IS SEEN OF THE CHARTER'S AIRCRAFT (systems/charter.h): the GH-08's model (tools/airfield/make_regional.py), its flaps, spoilers, rudders, legs and wheels
// where npc/jet_body.h has them, the door and the stairs, each aircraft in a colour of its own; the lamps on it, its landing light, the hot air behind the fans.
#include "engine/vk_engine/systems/charter.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/place_materials.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_engine/state/tier_pool.h"
#include "engine/vk_engine/settings_types.h"

#include "engine/globe.h"
#include "engine/log.h"
#include "engine/resource.h"

#include <GLFW/glfw3.h>
#include <glm/gtc/matrix_transform.hpp>
#include <cstdio>
#include <cstring>

namespace vibe {
namespace {
using R = npc::Regional;
using J = npc::CharterJet;
// (the first letters of a group's name in the model; in the order of the enum)
constexpr const char* kGroups[] = { "jet", "air", "cls", "fll", "flr", "spl", "spr", "all", "alr", "elv", "rud", "fnl", "fnr", "g0u", "g0s", "g0w", "g1u", "g1s", "g1w", "g2u", "g2s", "g2w", "bay" };
enum { Body, Stairs, DoorLeaf, FlapL, FlapR, SpoilL, SpoilR, AilL, AilR, Elev, Rud, FanL, FanR, Gear0, GearLast = Gear0 + 8, Bays, kGroupN };
constexpr float kReach = 9000.0f, kDetail = 900.0f;      // m: farther off it is not drawn (four pixels); small things to here
constexpr float kRad = 3.14159265f / 180.0f;
// Each one's own colour, where the first has red.
constexpr glm::vec3 kColour[npc::CharterLine::kJets] = { { 0.0f, 0.0f, 0.0f }, { 0.010f, 0.235f, 0.285f }, { 0.185f, 0.050f, 0.330f } };
glm::mat4 about(const glm::vec3& at, const glm::vec3& along, float angle) {
    return glm::translate(glm::mat4(1.0f), at) * glm::rotate(glm::mat4(1.0f), angle, along) * glm::translate(glm::mat4(1.0f), -at);
}
glm::mat4 place(const J& j) { glm::mat4 m(glm::mat3_cast(j.turn)); m[3] = glm::vec4(j.p, 1.0f); return m; }
float ease(float x) { return R::ease(x); }
// (car_lights_fx.cpp's, which is that file's own: the light of the day on the ground, lux, for the sun's height)
float daylight_lux(float sun_deg, float direct) {
    if (sun_deg > 0.0f) {
        const float s = std::sin(glm::radians(sun_deg));
        return 400.0f + (100000.0f * s * (0.25f + 0.75f * direct) + 18000.0f * std::sqrt(s));
    }
    if (sun_deg > -6.0f) return 3.0f * std::pow(400.0f / 3.0f, (sun_deg + 6.0f) / 6.0f);
    return std::max(0.25f, 3.0f * std::pow(0.1f, (-6.0f - sun_deg) / 6.0f));
}
}

bool CharterSys::here() const { return globe::current().home; }
bool CharterSys::dark() const {
    const float n = eng.env_->night;
    return n >= 0.0f ? n > 0.25f : (eng.env_->sun_elev > -999.0f ? eng.env_->sun_elev : eng.rt_.sun_pitch_deg) < 6.0f;
}

void CharterSys::make() {
    if (tried_ || !eng.scene_desc_set_) return;
    tried_ = true;
    joints_.assign(kGroupN, {});
    int nth = 0;
    std::vector<CastleMeshGpu> made;
    for (auto& g : game::load_mesh_groups(res::where("asset:airfield/regional.mesh").c_str())) {
        if (g.mesh.idx.empty() || g.name.size() < 5) continue;
        int group = -1;
        for (int k = 0; k < kGroupN; ++k) if (g.name.compare(0, 3, kGroups[k]) == 0) group = k;
        if (group < 0) { log::warnf("[charter] the model's group %s is nobody's", g.name.c_str()); continue; }
        const std::string finish = g.name.substr(4);
        dress_group(g.mesh, finish);
        // Enamel over the hull. The glass pass derives absorption from the tint.
        if (finish == "g_white" || finish == "g_red") g.mesh.tex_normal = g.mesh.tex_albedo = -6;
        // (what moves on the wings and the tail is grey: white on white nobody sees it go)
        if (finish == "g_white" && group >= FlapL && group <= Elev) g.mesh.tint = { 0.50f, 0.53f, 0.56f };
        if (finish == "g_glass_t") g.mesh.tint = { .027f, .035f, .055f };
        g.mesh.bmin = glm::vec3(1e9f); g.mesh.bmax = glm::vec3(-1e9f);
        for (const auto& v : g.mesh.verts) { g.mesh.bmin = glm::min(g.mesh.bmin, v.p); g.mesh.bmax = glm::max(g.mesh.bmax, v.p); }
        made.push_back(TierPool::add(eng, "charter_" + std::to_string(nth++), g.mesh));      // (its coarsest tier now, the rest when one is near)
        parts_.push_back({ {}, group, finish == "g_red", (group >= FanL && group != Bays) || group == Stairs || finish == "g_chrome" || finish == "g_brushed", finish == "g_light", finish == "g_glass_t" });
    }
    if (!made.empty()) eng.sys<PackagesSys>().build_mesh_part_blas(made);
    for (size_t i = 0; i < made.size(); ++i) parts_[i].g = made[i];
    if (eng.tier_pool_) for (Part& p : parts_) eng.tier_pool_->bind(p.g);
    if (FILE* fp = std::fopen(res::where("asset:airfield/regional.txt").c_str(), "r")) {
        char line[200], name[8];
        while (std::fgets(line, sizeof line, fp)) {
            Joint j;
            if (std::sscanf(line, "line %7s %f %f %f %f %f %f", name, &j.at.x, &j.at.y, &j.at.z, &j.along.x, &j.along.y, &j.along.z) != 7) continue;
            for (int k = 0; k < kGroupN; ++k) if (std::strcmp(name, kGroups[k]) == 0) joints_[size_t(k)] = j;
        }
        std::fclose(fp);
    } else log::warnf("[charter] assets airfield/regional.txt missing: nothing moves on the aircraft (tools/airfield/make_regional.py)");
    log::infof("[charter] the aircraft: %zu parts", parts_.size());
}

void CharterSys::destroy() {
    boards_destroy();
    drawn_.clear();
    std::vector<CastleMeshGpu> all;
    for (Part& p : parts_) all.push_back(p.g);
    parts_.clear();
    eng.sys<PackagesSys>().destroy_mesh_parts(all);
}

void CharterSys::parts(std::vector<const CastleMeshGpu*>& out) {
    if (!here() || parts_.empty()) return;
    if (drawn_frame_ != eng.frame_number_) {
        drawn_frame_ = eng.frame_number_;
        drawn_.clear();
        const glm::vec3 eye = eng.player_.eye_position();
        for (int k = 0; k < npc::CharterLine::kJets; ++k) {
            const J& j = line.jet[k];
            const float d = std::min(glm::distance(j.p, eye), glm::distance(j.p, eng.current_frame_view_.eye_pos));      // (the film's eye may be elsewhere)
            Was& was = was_[k];
            if (d > kReach) { was.frame = ~0ull; continue; }
            const auto& b = j.body;
            const glm::mat4 M = place(j);
            glm::mat4 m[kGroupN];
            for (auto& x : m) x = M;
            const auto turn = [&](int g, float angle) { if (angle != 0.0f) m[g] = M * about(joints_[size_t(g)].at, joints_[size_t(g)].along, angle); };
            const bool parked = j.phase == R::Stand;
            // Flaps go back as they go down; the rest turns about its line.
            for (int s = 0; s < 2; ++s) if (b.flap > 0.001f) {
                const auto& q = joints_[size_t(FlapL + s)];
                m[FlapL + s] = M * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -0.03f, 0.20f) * std::min(1.0f, 1.6f * b.flap)) * about(q.at, q.along, 36.0f * kRad * b.flap);
            }
            // (The pilot's hand is light: in calm air he asks for a twentieth of what there is, one degree, and nobody saw them work. A surface goes further for the
            //  first of it, as the gearing of a real one does; and into a turn the plates on the wing that goes down come up a little with it.)
            const auto geared = [](float x) { return std::copysign(std::pow(std::abs(x), 0.62f), x); };
            const float roll = parked ? 0.0f : glm::clamp((std::abs(b.aileron) - 0.07f) / 0.6f, 0.0f, 1.0f) * float(b.flying());
            turn(SpoilL, -kRad * std::max(52.0f * b.spoiler, b.aileron < 0.0f ? 30.0f * roll : 0.0f)); turn(SpoilR, -kRad * std::max(52.0f * b.spoiler, b.aileron > 0.0f ? 30.0f * roll : 0.0f));
            turn(AilL, 23.0f * kRad * geared(b.aileron)); turn(AilR, -23.0f * kRad * geared(b.aileron));
            // (without pressure in its pipes the elevator hangs; it comes up as the engines start)
            const float hangs = parked ? ease((j.t - 14.0f) / 9.0f) : j.state == J::TaxiOut ? 1.0f - ease(j.going / 1.8f) : 0.0f;
            turn(Elev, (9.0f * hangs - 22.0f * b.elevator * (1.0f - hangs)) * kRad);
            turn(Rud, 23.0f * kRad * geared(b.rudder));
            for (int s = 0; s < 2; ++s) turn(FanL + s, fan_[k][s]);
            // The legs: the mains fold up to the middle, the nose leg forward; the piston slides; the wheels go round.
            const float up = ease(1.0f - b.gear);
            for (int l = 0; l < 3; ++l) {
                const Joint &fold = joints_[size_t(Gear0 + 3 * l)], &axle = joints_[size_t(Gear0 + 3 * l + 2)];
                glm::mat4 leg = M;
                if (up > 0.0f) leg = leg * about(fold.at, fold.along, (l == 0 ? 97.0f : l == 1 ? -87.0f : 87.0f) * kRad * up);
                if (l == 0 && b.steer != 0.0f && up <= 0.0f) leg = leg * about(fold.at, glm::vec3(0, 1, 0), -b.steer);
                const float slide = parked ? 0.0f : std::clamp(b.leg[l].squat - npc::JetBody::kHang[l], -npc::JetBody::kHang[l], 0.24f);
                m[Gear0 + 3 * l] = leg;
                const glm::mat4 low = leg * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, slide * (1.0f - up), 0.0f));
                m[Gear0 + 3 * l + 1] = low;
                m[Gear0 + 3 * l + 2] = low * about(axle.at, axle.along, -std::fmod(b.leg[l].turned, 6.2831853f));
            }
            // The door goes out a hand's width and aft along the hull; the stairs run out of the sill and down, their rails with them.
            const float t = j.t, end = R::visit - 1.0f;
            float open = 0.0f, stair = 0.0f;
            if (parked) {
                open = ease(t / 1.4f) * (1.0f - ease((t - end) / 1.3f));
                stair = ease((t - 1.0f) / 2.4f) * (1.0f - ease((t - end + 0.95f) / 0.95f));
            }
            m[DoorLeaf] = M * glm::translate(glm::mat4(1.0f), glm::vec3(0.115f * std::min(1.0f, 5.0f * open), 0.0f, 1.16f * ease((open - 0.18f) / 0.82f)));
            const glm::vec3 sill(0.99f, 1.44f, -5.0f);
            m[Stairs] = M * glm::translate(glm::mat4(1.0f), sill) * glm::scale(glm::mat4(1.0f), glm::vec3(std::max(stair, 0.02f), std::max(stair, 0.02f), 1.0f)) * glm::translate(glm::mat4(1.0f), -sill);

            const bool followed = was.frame + 1 == eng.frame_number_ && was.m.size() == kGroupN && glm::distance(glm::vec3(was.m[0][3]), j.p) < 50.0f;
            const bool night = dark();
            for (const Part& p : parts_) {
                if ((p.fine && d > kDetail) || (p.group == Stairs && stair <= 0.0f) || (p.group >= Gear0 && up > 0.985f)) continue;
                CastleMeshGpu g = p.g;
                g.xf = m[p.group];
                g.xf_prev = followed ? was.m[size_t(p.group)] : g.xf;
                g.articulated = true;      // (never in the shadows that are kept)
                g.bmin = j.p - glm::vec3(12.0f); g.bmax = j.p + glm::vec3(12.0f);
                if (p.red && k) g.tint = g.fallback = kColour[k];
                if (p.glass && j.passenger) g.tint = { 0.42f, 0.45f, 0.48f };      // (from inside one sees out well)
                if (p.lit && j.phase != R::Stand) g.emissive = glm::vec4(glm::vec3(1.0f, 0.96f, 0.88f) * (night ? 6.0f : 2.2f), 1.0f);
                drawn_.push_back(g);
                if (eng.tier_pool_) eng.tier_pool_->near_by(g, d, eng.frame_number_);
            }
            was.m.assign(m, m + kGroupN); was.frame = eng.frame_number_;
        }
    }
    for (const CastleMeshGpu& g : drawn_) out.push_back(&g);
}

// The ray-tracing structure is built again while one that moves is near.
uint64_t CharterSys::signature() const {
    if (!here() || parts_.empty()) return 0;
    const glm::vec3 eye = eng.player_.eye_position();
    uint64_t n = 0;
    for (const J& j : line.jet) if (const float d = glm::distance(j.p, eye); d < 2400.0f) n = n * 31u + (j.phase == R::Stand && j.t > 4.0f && j.t < R::visit - 3.0f ? 1u : eng.frame_number_ + 2u);
    return n;
}

// ---------------------------------------------------------------------------------------------- lamps
void CharterSys::lamps_of(const J& j, int k, float now, glm::vec3 eye, std::vector<Lamp>& out) const {
    const glm::mat4 M = place(j);
    const auto at = [&](float x, float y, float z) { return glm::vec3(M * glm::vec4(x, y, z, 1.0f)); };
    const bool runs = j.n1[0] > 0.05f || j.n1[1] > 0.05f || j.phase != R::Stand;
    const glm::vec3 white(1.0f, 0.97f, 0.92f);
    out.push_back({ at(-8.10f, 2.06f, 3.10f), glm::vec3(1.0f, 0.05f, 0.03f) * 2.4f, 0.12f, 5.0f });
    out.push_back({ at(8.10f, 2.06f, 3.10f), glm::vec3(0.04f, 1.0f, 0.22f) * 2.4f, 0.12f, 5.0f });
    out.push_back({ at(0.0f, 5.62f, 9.0f), glm::vec3(1.0f) * 1.6f, 0.10f, 4.0f });
    if (!runs) return;
    const float ph = 0.41f * float(k);
    if (std::fmod(now + ph, 1.15f) < 0.15f) {      // (the red beacons on its back and under its belly)
        out.push_back({ at(0.0f, 3.84f, 0.61f), glm::vec3(1.0f, 0.05f, 0.03f) * 5.5f, 0.20f, 11.0f });
        out.push_back({ at(0.0f, 0.93f, 1.6f), glm::vec3(1.0f, 0.05f, 0.03f) * 4.0f, 0.18f, 9.0f });
    }
    const bool runway = j.phase == R::Approach || j.phase == R::Missed || j.phase == R::Roll || j.phase == R::Depart || j.phase == R::Climb || j.phase == R::Cruise;
    if (const float t = std::fmod(now + 2.0f * ph, 1.3f); runway && (t < 0.05f || (t > 0.14f && t < 0.19f)))
        for (float s : { -1.0f, 1.0f }) out.push_back({ at(8.12f * s, 2.07f, 3.3f), glm::vec3(1.0f) * 10.0f, 0.24f, 13.0f });
    // Head lights: on the nose leg while it is down, two in the wing's roots when it comes and goes.
    const glm::vec3 to = glm::normalize(eye - j.p + glm::vec3(0.0f, 0.01f, 0.0f)), nose = glm::vec3(M * glm::vec4(0, 0, -1, 0));
    const float seen = glm::smoothstep(0.10f, 0.98f, glm::dot(to, nose));      // (they look ahead: from behind there is nothing of them)
    if (seen <= 0.0f) return;
    const bool flood = runway && j.phase != R::Cruise;
    if (j.wheels > 0.95f) for (float s : { -1.0f, 1.0f }) out.push_back({ at(0.143f * s, 1.02f, -5.70f), white * (flood ? 9.0f : 4.0f) * seen, 0.12f, 0.0f });
    if (flood) for (float s : { -1.0f, 1.0f }) out.push_back({ at(1.05f * s, 1.44f, 0.10f), white * 11.0f * seen, 0.16f, 0.0f });
}
void CharterSys::lamps(glm::vec3 eye, const std::function<void(glm::vec3, float, glm::vec3)>& blob, float now) const {      // (the eye is the view's, not the player's: a film's flies along)
    if (!here()) return;
    static std::vector<Lamp> L;
    const float night = dark() ? 1.0f : 0.55f;
    for (int k = 0; k < npc::CharterLine::kJets; ++k) {
        const float d = glm::distance(line.jet[k].p, eye);
        if (d > 14000.0f || (d > 5000.0f && !dark())) continue;
        L.clear();
        lamps_of(line.jet[k], k, now, eye, L);
        for (const Lamp& l : L) blob(l.p, std::max(l.r, d * (l.c.b > 8.0f ? 0.0026f : 0.0015f)), l.c * night);      // (far off a lamp is still a point)
    }
}
void CharterSys::lights(std::vector<glm::vec4>& out) const {
    if (!here() || !dark()) return;
    static std::vector<Lamp> L;
    const float now = float(glfwGetTime());
    for (int k = 0; k < npc::CharterLine::kJets; ++k) {
        if (k == line.aboard() || glm::distance(line.jet[k].p, eng.player_.eye_position()) > 300.0f) continue;      // (not in at the windows and through the hull of his own)
        L.clear();
        lamps_of(line.jet[k], k, now, eng.player_.eye_position(), L);
        for (const Lamp& l : L) if (l.reach > 0.0f) { out.push_back(glm::vec4(l.p, l.reach)); out.push_back(glm::vec4(l.c * 0.35f, 0.0f)); }
    }
}
bool CharterSys::beam(glm::vec4& pos, glm::vec4& dir, glm::vec4& col) const {
    if (!here()) return false;
    const glm::vec3 eye = eng.player_.eye_position();
    const J* best = nullptr; float bd = 700.0f;
    for (const J& j : line.jet) if (const float d = glm::distance(j.p, eye); j.phase != R::Stand && j.phase != R::Cruise && j.above < 260.0f && d < bd) { bd = d; best = &j; }
    if (!best) return false;
    const float sun = eng.env_->sun_elev > -999.0f ? eng.env_->sun_elev : eng.rt_.sun_pitch_deg;
    const float k = std::min(1.0f, 14.0f / daylight_lux(sun, eng.env_->cloud_direct));
    if (k < 2e-4f) return false;
    const bool strong = best->phase != R::Push && best->phase != R::LineUp && best->phase != R::Apron && best->phase != R::Exit && best->phase != R::Backtrack && best->phase != R::Turn;
    const glm::vec3 nose = best->turn * glm::vec3(0, 0, -1), up = best->turn * glm::vec3(0, 1, 0);
    pos = glm::vec4(best->world({ 0.0f, 1.02f, -5.75f }), strong ? 620.0f : 170.0f);
    dir = glm::vec4(glm::normalize(nose - up * (strong ? 0.075f : 0.10f)), std::cos(glm::radians(strong ? 17.0f : 25.0f)));
    col = glm::vec4(glm::vec3(1.0f, 0.97f, 0.92f) * ((strong ? 170.0f : 55.0f) * k), std::cos(glm::radians(strong ? 7.0f : 11.0f)));
    return true;
}
// Behind the nozzles, as behind the field's own aircraft (airfield.cpp airfield_heat_sources).
void CharterSys::heat(std::vector<glm::vec4>& out, glm::vec3 eye) const {
    if (!here()) return;
    for (const J& j : line.jet) {
        if (glm::distance(j.p, eye) > 250.0f || j.n1[0] < 0.12f) continue;
        for (float s : { -1.0f, 1.0f }) {
            out.push_back(glm::vec4(j.world({ 1.65f * s, 2.54f, 7.6f + 1.6f * j.n1[0] }), 0.7f + 0.6f * j.n1[0]));
            out.push_back(glm::vec4(0.18f + 0.34f * j.n1[0], 0.4f, 0.6f, 6.0f));
        }
    }
}

}  // namespace vibe
