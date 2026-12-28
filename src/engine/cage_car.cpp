// THE CAGE-DRIVEN CAR (cage_car.h).
#include "engine/cage_car.h"
#include "engine/car_abs.h"
#include "engine/car_air.h"
#include "engine/electric_drive.h"
#include "engine/car_runout.h"
#include "engine/car_landing.h"
#include "engine/car_steering.h"
#include "engine/car_edge_sweep.h"
#include "engine/car_contact_rays.h"
#include "engine/car_tyre_contact.h"
#include "engine/road_ride.h"
#include "engine/fn_part.h"

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/norm.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>

namespace vibe::cage_car {

namespace {
constexpr float kTwoPi = 6.28318530718f;
glm::mat3 outer(glm::vec3 a, glm::vec3 b) { return glm::mat3(a * b.x, a * b.y, a * b.z); }       // a b^T
bool finite3(glm::vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
// The engine's torque for a share of its top speed (the same curve as PhysicsWorld's vehicle).
float torque_curve(float pk, float r) {
    pk = std::clamp(pk, 0.15f, 0.85f);
    const float x[4] = { 0.0f, pk, pk + (1.0f - pk) * 0.6f, 1.0f };
    const float y[4] = { 0.80f - 0.23f * pk, 1.0f, 0.93f, 0.60f + 0.28f * (pk - 0.35f) / 0.5f };
    r = std::clamp(r, 0.0f, 1.0f);
    for (int i = 0; i < 3; ++i)
        if (r <= x[i + 1]) return y[i] + (y[i + 1] - y[i]) * (r - x[i]) / std::max(x[i + 1] - x[i], 1e-4f);
    return y[3];
}
std::atomic<float> g_body_grip{ 1.0f };
constexpr float kDigMax = 1.0f;          // the most a hard blow adds to a body point's grip (body_grip_mu)
constexpr float kDigFade = 0.4f;         // s: how long that takes to go
}  // namespace

void  set_body_grip(float s) { g_body_grip.store(std::clamp(std::isfinite(s) ? s : 1.0f, 0.0f, 3.0f), std::memory_order_relaxed); }
float body_grip() { return g_body_grip.load(std::memory_order_relaxed); }
float body_grip_mu(float g, float flat, float dig, float old_mu, float s) {
    const float rule = 0.9f * std::pow(std::clamp(g, 0.05f, 1.5f), 1.5f) * (1.0f - 0.3f * std::clamp(flat, 0.0f, 1.0f)) + kDigMax * std::clamp(dig, 0.0f, 1.0f);
    return std::clamp(old_mu + s * (rule - old_mu), 0.0f, 3.0f);
}


tyre::Params brush_tyre(const PhysicsWorld::VehicleDesc& d, bool rear, float load_ref, float mu) {
    tyre::Params tp;
    tp.radius = d.wheel_radius; tp.load_ref = load_ref;
    tp.load_power = std::max(d.load_sensitivity, 0.0f);
    // A SOFT ROAD TYRE (2026-12-04, the comparison bench tests/test_car_compare.cpp): about 19 of its load per radian
    // of slip angle at real weight (under the game's heavier fall the same push per angle is 19 x 9.81 / gravity of
    // the load it carries here), front and rear alike - so it grips best at 10 - 15 degrees and turns in over a
    // quarter of a second, and it keeps nearly all of that grip sliding on past the peak (a wide top, not a cliff).
    // Before: 60 a radian at the front and 79 at the rear - the peak at 3 degrees, the car on rails until it let go
    // at once; with the stiffness the steering's lock at speed was too small to show any slip, and a slide came with
    // no warning. VIBE_OLD_TYRE_FEEL=1: as before (60 / 1.32, the slide's fall as below without the * 0.3 and + 0.05).
    static const bool old_feel = std::getenv("VIBE_OLD_TYRE_FEEL") != nullptr;
    const float flat = std::clamp(d.flat_slide, 0.0f, 1.0f);
    tp.slide_fade = std::clamp(0.05f + 1.2f * d.slide_drop, 0.0f, 0.6f) * (1.0f - 0.5f * flat) * (old_feel ? 1.0f : 0.3f);
    tp.slide_ratio = std::min(1.0f, 0.94f + 0.04f * flat + (old_feel ? 0.0f : 0.05f));
    if (old_feel) tp.stiff_lat = 60.0f * (rear ? 1.32f : 1.0f);
    else tp.stiff_lat = 19.0f * 9.81f / std::clamp(d.gravity, 4.0f, 30.0f);
    tp.mu = mu;
    tp.mu = mu / tyre::peak_share(tp);
    return tp;
}

float brush_peak_angle(const PhysicsWorld::VehicleDesc& d) {
    const float grav = std::clamp(d.gravity, 4.0f, 30.0f);
    const tyre::Params tp = brush_tyre(d, false, 4000.0f, d.grip * 1.08f * 9.81f / grav);
    const tyre::Surface road;
    float best = 0.0f, at = 0.0f;
    for (int i = 1; i <= 120; ++i) {
        const float a = 0.005f * float(i);
        const float f = std::abs(tyre::force(tp, road, tp.load_ref, 0.0f, std::tan(a), 0.0f, 20.0f * std::tan(a)).fy);
        if (f > best * 1.002f) { best = f; at = a; }
    }
    return at;
}

namespace {
// (a switch in the environment set to 0: the way it was before, for a comparison)
bool env_off(const char* name) { const char* e = std::getenv(name); return e && e[0] == '0'; }
}  // namespace

std::vector<OutlinePoint> outline(const std::vector<glm::vec3>& nodes) {
    std::vector<OutlinePoint> o;
    if (nodes.size() < 8 || nodes.size() % 4 != 0) return o;
    const int S = int(nodes.size() / 4);
    float top = -1e9f;      // (the cabin only: the stations whose roof is within 15 cm of the top - the bonnet and the boot
                            //  keep their corners, so a blow at either end meets what it met before)
    for (int s = 0; s < S; ++s) top = std::max(top, nodes[size_t(4 * s + 2)].y);
    for (int s = 0; s < S; ++s) {
        const glm::vec3* q = &nodes[size_t(4 * s)];          // lower left, lower right, upper left, upper right
        if (q[2].y - q[0].y < 0.2f || q[2].y < top - 0.15f) continue;
        const auto at = [&](glm::vec4 w) { return w[0] * q[0] + w[1] * q[1] + w[2] * q[2] + w[3] * q[3]; };
        // the belt line, either side: 40 % of the way up, out at the lower corner's width
        for (int side = 0; side < 2; ++side) {
            OutlinePoint p; p.station = s;
            p.w[side] = 0.6f; p.w[2 + side] = 0.4f;
            p.off = glm::vec3(q[side].x - at(p.w).x, 0.0f, 0.0f);
            o.push_back(p);
        }
        // the roof's crown: three points across it, up to 4 cm over the corners (the mesh's top)
        for (int i = -1; i <= 1; ++i) {
            const float u = 0.5f * float(i), t = 0.5f * (u + 1.0f);
            OutlinePoint p; p.station = s;
            p.w[2] = 1.0f - t; p.w[3] = t;
            p.off = glm::vec3(0.0f, 0.04f * (1.0f - u * u), 0.0f);
            o.push_back(p);
        }
    }
    return o;
}

std::vector<glm::vec3> outline_points(const std::vector<glm::vec3>& nodes) {
    std::vector<glm::vec3> r = nodes;
    for (const OutlinePoint& p : outline(nodes)) {
        const glm::vec3* q = &nodes[size_t(4 * p.station)];
        r.push_back(p.w[0] * q[0] + p.w[1] * q[1] + p.w[2] * q[2] + p.w[3] * q[3] + p.off);
    }
    return r;
}

std::vector<glm::vec3> Car::contact_points_world() const {
    std::vector<glm::vec3> r = nodes_world();
    for (const OutlinePoint& p : outline_) {
        const size_t b = size_t(4 * p.station);
        if (b + 3 >= ns_) continue;
        r.push_back(org_ + p.w[0] * x_[b] + p.w[1] * x_[b + 1] + p.w[2] * x_[b + 2] + p.w[3] * x_[b + 3] + R_ * p.off);
    }
    return r;
}

void Car::tyre_service() {
    wake();
    for (int w=0;w<4;++w) {
        fit_[w].flat=false;
        corner_[w].replace_tyre(tune_.active ? tune_.psi/30.f:1.f);
        ts_[w]={};
        telemetry_.tyre[w]={};
        hold_[w]=1.f;
    }
}

void Car::track_setup(const TrackSetup& setup,float draft,Stint* report) {
    tune_=setup;
    draft_=setup.active ? std::clamp(draft,0.f,1.f):0.f;
    if (!report) return;
    *report=telemetry_;
    report->draft=draft_;
    report->torque=steering_nm_;
    report->cut=tc_cut_;
    report->brake_release=1.f-*std::min_element(abs_,abs_+4);
    for (int w=0;w<4;++w)
        report->tyre[w]={corner_[w].tread,30.f*corner_[w].pressure,corner_[w].wear,corner_[w].spot.peak,
            corner_[w].band(0),corner_[w].band(1),corner_[w].band(2),corner_[w].carcass,
            wheel_[w].load,wheel_[w].slip,corner_[w].disc,
            telemetry_.tyre[w].along,telemetry_.tyre[w].across,telemetry_.tyre[w].sliding};
}

void Car::init(const Params& p, const glm::mat4& pose) {
    hits_.clear();
    prev_touch_.clear();
    bent_=shape_dirty_=false;
    morph_t_=0;
    morph_.clear();
    tune_={}; draft_=0;
    telemetry_={}; steering_nm_=tc_cut_=fuel_mass_=0;
    for (auto& loss:aero_loss_) loss=0;
    static std::atomic<uint64_t> next_id{1};
    contact_id_ = next_id.fetch_add(1, std::memory_order_relaxed);
    // A reused chassis starts clean. Only the new vehicle's saved wheel
    // history and missing-parts mask may carry damage into this simulation.
    for (int w=0;w<4;++w) {
        fit_[w]={}; corner_[w]={}; hub_[w]={}; wheel_[w]={}; kerb_[w]={};
        off_[w]=false;
        scale_[w]=surf_grip_[w]=1;
        wspin_[w]=Iw_[w]=surf_drag_[w]=0;
    }
    skin_={};
    P_ = p;
    rack_={};
    fwd_=right_=steer_=brake_=hand_=pedal_=0;
    burnout_=false;
    panels_={};
    if (p.panel_dynamics) panels_.init(p.nodes,p.d.mass,p.d.structure);
    {
        static const bool old_outline = std::getenv("VIBE_OLD_OUTLINE") != nullptr;      // VIBE_OLD_OUTLINE=1: the car touches the world with its cage's corners only (no belt line, no crowned roof)
        outline_ = old_outline ? std::vector<OutlinePoint>{} : outline(P_.nodes);
    }
    const auto& d = P_.d;
    x0_ = P_.nodes;
    ns_ = x0_.size();
    // A staggered wheel layout must have the same weight distribution
    // when mirrored. Both steering pickups define the axle centre.
    const float zf = .5f*(d.wheel_pos[0].z+d.wheel_pos[1].z);
    const float zr = .5f*(d.wheel_pos[2].z+d.wheel_pos[3].z);
    const float ty = d.com_height, tz = zr + (zf - zr) * d.front_weight;
    // THE CORE (2026-12-04, round 3): with all its mass on the shell's 32 corners the car turned like a hollow
    // box - its roll inertia was 1.2 - 2.2 times a solid box of its size (pitch and yaw 1.1 - 1.5): a kerb or a
    // blow at the sill rolled it too little. A real car's mass is spread through it (engine, axles, seats,
    // people), so part of it is moved into one hidden point per station, at the centre line and the height of
    // the centre of mass, held at a fixed mix of that station's four corners (solve_core). How much: what
    // brings the roll inertia to core_roll times a solid box of the body (the body's box from the cage's
    // corners, as car_damage::build_cage sets them in from it). VIBE_CAR_CORE=0 / core_roll 0: none.
    const int S = int(ns_ / 4);
    core_w_.clear();
    const char* ce = std::getenv("VIBE_CAR_CORE");      // VIBE_CAR_CORE=0: no hidden core mass in the driven car (all on the shell, as before 2026-12-04)
    if (P_.core_roll > 0.0f && !(ce && ce[0] == '0') && ns_ % 4 == 0 && S >= 2) {
        for (int s = 0; s < S; ++s) {
            const glm::vec3* q = &x0_[size_t(4 * s)];
            const float yl = 0.5f * (q[0].y + q[1].y), yu = 0.5f * (q[2].y + q[3].y);
            const float t = yu - yl > 1e-3f ? std::clamp((ty - yl) / (yu - yl), 0.0f, 1.0f) : 0.0f;
            core_w_.push_back(glm::vec4(0.5f * (1.0f - t), 0.5f * (1.0f - t), 0.5f * t, 0.5f * t));
        }
        for (int s = 0; s < S; ++s) {
            const glm::vec4 cw = core_w_[size_t(s)];
            glm::vec3 p(0.0f);
            for (int k = 0; k < 4; ++k) p += cw[k] * x0_[size_t(4 * s + k)];
            x0_.push_back(p);
        }
    }
    M_ = std::max(d.mass, 100.0f);
    // THE MASS in the points: as much where the car is heavy - low (engine, frame, axles) and
    // toward the end the weight sits over - so that its centre is at com_height and front_weight.
    // (a weight per point: its share x (1 + a (y - mean) + b (z - mean)), a and b found by a few Newton steps,
    //  every weight kept within 0.25 .. 4 of its share: a centre of mass the points cannot reach is got as
    //  near as that allows - never a point of almost no mass, which a blow would throw at any speed)
    std::vector<float> w;
    std::vector<float> density(x0_.size(),1.f);
    for (size_t i=ns_;i<x0_.size();++i)
        density[i]=car_structure::station_mass(d.structure,i-ns_,x0_.size()-ns_);
    const auto fit = [&](float core) {      // (core: the share of the mass in the core points; returns the roll inertia)
        const size_t N = x0_.size();
        w.assign(N, 1.0f);
        float ym = 0.0f, zm = 0.0f;
        for (size_t i = 0; i < ns_; ++i) { ym += x0_[i].y; zm += x0_[i].z; }
        ym /= float(ns_); zm /= float(ns_);
        const float bs = (N > ns_ ? 1.0f - core : 1.0f) / float(ns_), bc = N > ns_ ? core / float(N - ns_) : 0.0f;
        float ca = 0.0f, cb = 0.0f;
        for (int it = 0; it < 12; ++it) {
            for (size_t i = 0; i < N; ++i) w[i] = density[i] * (i < ns_ ? bs : bc) * std::clamp(1.0f + ca * (x0_[i].y - ym) + cb * (x0_[i].z - zm), 0.25f, 4.0f);
            float sw = 0.0f, my = 0.0f, mz = 0.0f, vy = 0.0f, vz = 0.0f;
            for (size_t i = 0; i < N; ++i) { sw += w[i]; my += w[i] * x0_[i].y; mz += w[i] * x0_[i].z; }
            my /= sw; mz /= sw;
            for (size_t i = 0; i < N; ++i) { vy += w[i] * (x0_[i].y - my) * (x0_[i].y - my); vz += w[i] * (x0_[i].z - mz) * (x0_[i].z - mz); }
            vy = std::max(vy / sw, 1e-4f); vz = std::max(vz / sw, 1e-4f);
            ca += (ty - my) / vy * 0.8f; cb += (tz - mz) / vz * 0.8f;
        }
        float sw = 0.0f;
        for (float v : w) sw += v;
        m_.resize(N); im_.resize(N);
        c0_ = glm::vec3(0.0f);
        for (size_t i = 0; i < N; ++i) { m_[i] = M_ * w[i] / sw; im_[i] = 1.0f / m_[i]; c0_ += m_[i] * x0_[i]; }
        c0_ /= M_;
        float roll = 0.0f;      // (about the car's length, through the centre of mass)
        for (size_t i = 0; i < N; ++i) { const glm::vec3 r = x0_[i] - c0_; roll += m_[i] * (r.x * r.x + r.y * r.y); }
        return roll;
    };
    core_share_ = 0.0f;
    if (x0_.size() > ns_) {
        // the body's box: the cage's corners are set in from it by build_cage (the sills 0.15 of its height up,
        // the roof 4 cm down); the widest corner is the body's side
        glm::vec3 lo = x0_[0], hi = x0_[0];
        for (size_t i = 0; i < ns_; ++i) { lo = glm::min(lo, x0_[i]); hi = glm::max(hi, x0_[i]); }
        const float W = hi.x - lo.x, H = (hi.y - lo.y + 0.04f) / 0.85f;
        const float want = P_.core_roll * M_ * (W * W + H * H) / 12.0f;
        // (the roll inertia is near linear in the core's share: two fits find the share, a third is kept)
        const float r0 = fit(0.0f), r5 = fit(0.5f);
        core_share_ = r0 - r5 > 1e-3f ? std::clamp(0.5f * (r0 - want) / (r0 - r5), 0.0f, 0.75f) : 0.0f;
        if (core_share_ <= 0.0f) { x0_.resize(ns_); core_w_.clear(); }
    }
    fit(core_share_);
    const size_t N = x0_.size();
    rest_.resize(P_.beams.size());
    for (size_t b = 0; b < P_.beams.size(); ++b) rest_[b] = std::max(glm::distance(x0_[P_.beams[b].first], x0_[P_.beams[b].second]), 0.01f);
    rest0_ = rest_;
    // WHAT A BEAM YIELDS AT IS A FORCE, set by the car's weight (2026-12-04): the structure gives way at
    // crush_g times the car's weight, carried by crush_paths beams side by side - so a beam's yield strain
    // is that force over its stiffness and length, never above the 1.2 % every beam had before. At one
    // strain for all, a stiff shell (2e7 N/m and more) held several times its crash energy as a spring
    // and gave it back: 0.42 of the speed out of a wall at 60 km/h, a dent of 4 cm.
    yield_.assign(P_.beams.size(), kYieldStrain);
    trip_ = !env_off("VIBE_CAR_TRIP"); trips_ = 0;
    trip_pivot_ = !env_off("VIBE_CAR_PIVOT");      // VIBE_CAR_PIVOT=0: a kerb stops the wheel's foot sideways only (the car turned about its middle and hopped, as before 2026-12-04 round 3)
    shove_ = !env_off("VIBE_CAR_SHOVE");
    for (bool& b : ghad_) b = false;
    for (bool& b : held_) b = false;
    crush_ = P_.crush_g > 0.0f && !env_off("VIBE_CAR_CRUSH");
    if (crush_) {
        const float fy = P_.crush_g * 9.81f * M_ / std::max(P_.crush_paths, 1.0f);
        // (crashes round 4: the crumple zones - a beam whose middle lies beyond an axle gives way at crush_end of the load.)
        const float zf = std::min(P_.d.wheel_pos[0].z, P_.d.wheel_pos[1].z), zr = std::max(P_.d.wheel_pos[2].z, P_.d.wheel_pos[3].z);
        const float end = std::clamp(P_.crush_end, 0.1f, 1.0f);
        for (size_t b = 0; b < yield_.size(); ++b) {
            const float zm = 0.5f * (P_.nodes[P_.beams[b].first].z + P_.nodes[P_.beams[b].second].z);
            const bool zone = zm < zf || zm > zr;
            const float f = zone ? fy * end : fy;
            yield_[b] = std::clamp(f / (std::max(P_.chassis_k, 1.0f) * rest0_[b]), std::min(P_.crush_min * (zone ? end : 1.0f), kYieldStrain), kYieldStrain);      // (the floor too: at the cars' stiffness the ends sat on it)
        }
    }
    for (auto& patch:patches_) patch={};
    engine_station_=core_w_.size()>=4 && d.rear_engine ? core_w_.size()-2:1;
    engine_slack_=0;
    gearbox_station_=core_w_.size()>=5 && d.rear_engine ? core_w_.size()-3:2;
    gearbox_slack_=coupling_loss_=0;
    stays_=crush_ ? car_structure::reinforcements(d.structure,x0_,ns_):std::vector<car_structure::Stay>{};
    bends_.clear();
    folds_.assign(ns_,0.f);
    if (crush_ && ns_>=12 && ns_%4==0) {
        bends_.resize(ns_);
        const float gauge=std::clamp(d.structure.rail_depth/.155f,.8f,1.35f);
        for (size_t i=4;i+4<ns_;++i)
            bends_[i].init(x0_[i-4],x0_[i],x0_[i+4],(i&2) ? .65f+.45f*d.structure.pillar_stop:gauge);
    }
    for (int w=0;w<4;++w) arms_[w]=bent_steer_[w]=0;
    stops_=car_structure::build(d.structure,x0_,ns_);
    // The outermost bumper rows may fold even on a cab-over.
    std::erase_if(stops_,[&](const auto& link) {
        return link.kind!=car_structure::Stop::Fold && (link.a<4 || link.b>=ns_-4);
    });
    // A folded box section flattens before its opposite walls bear
    // against each other. Use the residual depth for self-contact.
    for (auto& link:stops_) if (link.kind==car_structure::Stop::Fold) link.span*=.2f;
    members_.resize(P_.beams.size());
    for (size_t i=0;i<members_.size();++i) {
        const auto [a,b]=P_.beams[i];
        const bool same=a/4==b/4,roof=(a&2)&&(b&2);
        members_[i].member=same && (a^b)==2 ? Member::Pillar :
                    same && (a^b)==1 ? (roof ? Member::Roof:Member::Sill) :
                    a%4==b%4 ? (roof ? Member::Roof:Member::Rail):Member::Brace;
        members_[i].path=crush_ ? car_structure::crush_path(d.structure,d.rear_engine,ns_,a,b,
            (x0_[a].z-x0_[b].z)/rest0_[i]) : car_structure::CrushPath{};
    }
    brace_.assign(rest_.size(),0);
    // Only the diagonal ties in the end bays may tear. The perimeter,
    // continuous rails, pillars and suspension supports remain connected.
    for (size_t i=0; i<brace_.size(); ++i) {
        const auto [a,b]=P_.beams[i];
        if (ns_>=12 && a/4!=b/4 && a%4!=b%4 &&
            (a<4 || b<4 || a>=ns_-4 || b>=ns_-4)) brace_[i]=1;
    }
    crash_yield_.clear();
    {   // (round 6: its own crumple zone's length - crumple::end_length of the cage's length)
        float lo = 1e9f, hi = -1e9f;
        for (const glm::vec3& p : P_.nodes) { lo = std::min(lo, p.z); hi = std::max(hi, p.z); }
        zone_end_ = crumple::end_length(hi > lo ? hi - lo : 4.4f);
    }
    over_.assign(ns_, 0.0f);
    dig_.assign(ns_, 0.0f);
    over_b_.assign(P_.beams.size(), 0.0f);
    x_.resize(N); v_.assign(N, glm::vec3(0.0f));
    // (the points are kept relative to an origin near them - org_, moved with the car every step: in
    //  world co-ordinates a kilometre and more from home a float holds a tenth of a millimetre, and a
    //  substep's movement at a crawl is less than that - the car could not start to move)
    org_ = glm::vec3(pose[3]);
    for (size_t i = 0; i < N; ++i) x_[i] = glm::vec3(pose * glm::vec4(x0_[i], 1.0f)) - org_;
    // THE WHEELS: each hangs on the two lower points of its side at the stations either side of it
    grav_ = std::clamp(d.gravity, 4.0f, 30.0f);
    mu_ = d.grip * 1.08f * 9.81f / grav_;          // (the grip in m/s2 the numbers say, under any gravity: as Jolt's vehicle)
    const float com_z = c0_.z;
    for (int wi = 0; wi < 4; ++wi) {
        const auto rail=pickup(x0_.data(),S,d.wheel_pos[wi]);
        opening_[wi].bind(x0_,S,d.wheel_pos[wi],d.wheel_radius);
        rub_[wi]=0;
        wn_[wi][0]=rail.a; wn_[wi][1]=rail.b;
        ww_[wi][0]=1.f-rail.t; ww_[wi][1]=rail.t;
        const glm::vec3 mount = d.wheel_pos[wi] + glm::vec3(0.0f, d.suspension_rest, 0.0f);
        woff_[wi] = mount - (ww_[wi][0] * x0_[size_t(wn_[wi][0])] + ww_[wi][1] * x0_[size_t(wn_[wi][1])]);
        // the spring, as for Jolt's vehicle (physics_world.cpp vehicle_create)
        const bool front = wi < 2;
        const float share_f = std::clamp((zr - com_z) / (zr - zf), 0.3f, 0.7f);
        const float m_w = 0.5f * M_ * (front ? share_f : 1.0f - share_f);
        const float om = kTwoPi * d.suspension_hz * std::sqrt(grav_ / 9.81f);
        const float sag = grav_ / (om * om);
        kw_[wi] = m_w * om * om;
        cw_[wi] = 2.0f * d.suspension_damping * m_w * om;
        minl_[wi] = d.suspension_rest - d.suspension_travel_up;
        maxl_[wi] = d.suspension_rest + sag;
        float preload = 0.0f;
        if (d.long_travel) { maxl_[wi] = d.suspension_rest + std::max(d.suspension_travel_down, 0.02f); preload = std::max(0.0f, sag - std::max(d.suspension_travel_down, 0.02f)); }
        nat_[wi] = maxl_[wi] + preload;
        load0_[wi] = m_w * grav_;
        wheel_[wi].len = d.suspension_rest;
        // The game can sample water, tyre surfaces and suspension before
        // the first step. An identity transform applies those forces at
        // the world origin, kilometres away from the newly serviced car.
        wheel_[wi].xf=glm::translate(pose,d.wheel_pos[wi]);
        // THE BRUSH TYRE (tyre_brush.h): sized so that its peak is the grip the tyre before it had (mu_ x the
        // load), its numbers given at the weight this wheel carries; what it loses sliding fast is the kind's
        // slide_drop (and a little for every tyre); all-terrain tyres (flat_slide) hold on past the peak.
        tp_[wi] = brush_tyre(d, wi >= 2, std::max(load0_[wi], 100.0f), mu_);
        ts_[wi] = tyre::State{}; hold_[wi] = 1.0f; abs_[wi] = 1.0f;
    }
    // THE HANDBRAKE'S MOST (2026-12-05): 0.8 of the torque that holds a rear wheel still at its standing load (its
    // grip x load x radius) - the kinds' handbrake_torque was 2 - 4 times that (the saloon's 5600 Nm 3.7 times), so the
    // rear axle was locked solid at the first touch and the car spun. Now on a straight the rear wheels drag (the car
    // slows at about 0.4 g, not the brakes' 1.1 - 1.4) and in a bend, where the inner rear wheel carries less, that
    // wheel locks and the tail steps out (test_car_limits [car_hand]). The reference's is about half of it.
    // VIBE_OLD_HANDBRAKE=1: the kind's own torque, the clutch in, the axles held together.
    // On rear-heavy cars with racing tyres, sizing only by static
    // grip lets a handbrake turn scrub away almost all the exit speed.
    // Limit the two rear brakes together to about 0.44 g of drag.
    hand_max_ = std::min(.8f*mu_*load0_[2],.22f*M_*9.81f)*d.wheel_radius;
    declutched_ = false;
    wI_ = 0.5f * std::max(d.wheel_mass, 5.0f) * d.wheel_radius * d.wheel_radius;
    clutch_ = 1; shaft_load_ = 0; idle_coupling_ = 0;
    gear_ = 1; rpm_ = d.engine_idle_rpm; shift_t_ = -1.0f; over_t_ = 0.0f;
    q_ = glm::quat_cast(glm::mat3(pose));
    frame();
    asleep_ = false; still_t_ = 0.0f;
    good_ = pose;
}

void Car::input(float forward, float right, float brake, float handbrake, float pedal,
                const car_response::SteeringInput* driver) {
    if (driver) {
        if (!rack_.active) {
            rack_.position=right_;
            rack_.duration=0;
        }
        if (driver->value!=rack_.axis.value || right!=rack_.bias || !rack_.active) wake();
        rack_.active=true;
        rack_.axis=*driver;
        rack_.bias=right;
    } else {
        if (std::abs(right-right_)>.01f || rack_.active) wake();
        rack_.active=false;
        right_=std::clamp(right,-1.f,1.f);
    }
    if (std::abs(forward - fwd_) > 0.01f || (brake > 0.01f && std::abs(brake - brake_) > 0.01f)) wake();
    fwd_ = std::clamp(forward, -1.0f, 1.0f);
    brake_ = std::clamp(brake, 0.0f, 1.0f);
    hand_ = std::clamp(handbrake, 0.0f, 1.0f);
    pedal_ = std::clamp(pedal < 0.0f ? std::max(forward, 0.0f) : pedal, 0.0f, 1.0f);
    if (tune_.active && tune_.limit>0) {
        float excess=glm::length(v_cm_)-tune_.limit;
        if (excess>0) {
            fwd_=pedal_=0;
            brake_=std::max(brake_,std::min(.55f,.13f*excess));
        }
    }
}

void Car::set_surface(const float grip[4], const float drag[4], const PhysicsWorld::WheelFit* fit) {
    if (fit) panels_.restore(fit[0].impressions);
    for (int w=0;w<4;++w) {
        const auto shape=fit ? fit[w]:PhysicsWorld::WheelFit{};
        if (shape.flat!=fit_[w].flat || shape.transmission!=fit_[w].transmission ||
            shape.hub_bend!=fit_[w].hub_bend || shape.arm_peak!=fit_[w].arm_peak) wake();
        arms_[w]=std::max(arms_[w],shape.arm_peak);
        if (fit && !corner_[w].seeded) {
            corner_[w].seed(shape.history);
            scale_[w]=corner_[w].supported_scale();
        }
        if (fit_[w].flat && !shape.flat && !(shape.history.failures & WheelHistory::burst)) {
            corner_[w].replace_tyre(tune_.active ? tune_.psi/30.f:1.f);
            ts_[w]={};
            telemetry_.tyre[w]={};
            hold_[w]=1.f;
        }
        if (shape.hub_bend!=glm::vec3(0)) corner_[w].restore(shape.hub_bend);
        fit_[w]=shape;
        // Keep road properties independent of tyre pressure. A puncture
        // changes the contact and rolling resistance as the air escapes.
        surf_grip_[w]=std::clamp(grip[w],.05f,2.f);
        surf_drag_[w]=std::clamp(drag[w],0.f,2.f);
    }
}

// The rigid frame from the points: the centre of mass, the rotation that fits the points as built
// best (its polar part: an iteration warm-started from the last), the velocity and the spin.
void Car::frame() {
    const size_t N = x_.size();
    c_ = glm::vec3(0.0f); v_cm_ = glm::vec3(0.0f);
    for (size_t i = 0; i < N; ++i) { c_ += m_[i] * x_[i]; v_cm_ += m_[i] * v_[i]; }
    c_ /= M_; v_cm_ /= M_;
    glm::mat3 A(0.0f);
    for (size_t i = 0; i < N; ++i) A += m_[i] * outer(x_[i] - c_, x0_[i] - c0_);
    for (int it = 0; it < 12; ++it) {
        const glm::mat3 R = glm::mat3_cast(q_);
        const glm::vec3 om = (glm::cross(R[0], A[0]) + glm::cross(R[1], A[1]) + glm::cross(R[2], A[2])) *
                             (1.0f / (std::abs(glm::dot(R[0], A[0]) + glm::dot(R[1], A[1]) + glm::dot(R[2], A[2])) + 1e-9f));
        const float wl = glm::length(om);
        if (!(wl > 1e-9f)) break;
        q_ = glm::normalize(glm::angleAxis(wl, om / wl) * q_);
    }
    R_ = glm::mat3_cast(q_);
    glm::vec3 L(0.0f);
    glm::mat3 I(0.0f);
    for (size_t i = 0; i < N; ++i) {
        const glm::vec3 r = x_[i] - c_;
        L += m_[i] * glm::cross(r, v_[i]);
        I += m_[i] * (glm::dot(r, r) * glm::mat3(1.0f) - outer(r, r));
    }
    Iinv_ = glm::inverse(I);
    w_ = Iinv_ * L;
}

glm::mat4 Car::pose() const {
    glm::mat4 m(R_);
    m[3] = glm::vec4(org_ + c_ - R_ * c0_, 1.0f);
    return m;
}

// Measure the lower arm against the pillar above it in body space.
// Common translation, suspension travel and a rigid roll cancel out.
void Car::update_hardpoints() {
    if (ns_<12 || ns_%4) return;
    auto moved=[&](size_t i) { return glm::transpose(R_)*(x_[i]-c_)-(x0_[i]-c0_); };
    // Measure the local step between stations. Global translation and
    // the car's angle on a bank do not count as a torn wing mount.
    for (size_t side=0;side<2;++side) {
        const auto rear=ns_-4+side;
        const auto mid=ns_/8*4+side;
        const auto nose=glm::length(moved(side)-moved(side+4));
        const auto tail=glm::length(moved(rear)-moved(rear-4));
        const auto sill=moved(mid)-.5f*(moved(mid-4)+moved(mid+4));
        aero_loss_[0]=std::max(aero_loss_[0],glm::smoothstep(.055f,.38f,nose));
        aero_loss_[1]=std::max(aero_loss_[1],glm::smoothstep(.07f,.40f,tail));
        aero_loss_[2]=std::max(aero_loss_[2],glm::smoothstep(.045f,.22f,glm::length(sill)));
    }
    const float radius=std::max(.15f,P_.d.wheel_radius);
    for (int w=0;w<4;++w) {
        glm::vec3 shear(0);
        for (int k=0;k<2;++k) {
            const size_t j=wn_[w][k];
            shear+=ww_[w][k]*(moved(j)-moved(j+2));
        }
        corner_[w].strain(shear,radius);
        const float closure=opening_[w].closure(x_);
        rub_[w]=glm::smoothstep(.28f,.80f,closure);
        if (!off_[w]) Wheelhouse::trap(corner_[w],closure,w<2);
        const float damage=pickup_strain(shear,radius);
        if (damage<=arms_[w]) continue;
        arms_[w]=damage;
        const float side=P_.d.wheel_pos[w].x<0 ? -1.f:1.f;
        bent_steer_[w]=damage*std::clamp((side*shear.z+.45f*shear.x)/radius,-.65f,.65f);
    }
    if (core_w_.size()<4) return;
    const size_t j=engine_station_*4;
    const float twist=glm::length(moved(j)-moved(j+1));
    const auto fore=P_.d.rear_engine ? ns_-4:0;
    const float intrusion=(P_.d.rear_engine ? -1.f:1.f)*
        .5f*(moved(fore).z+moved(fore+1).z-moved(j).z-moved(j+1).z);
    const float torn=std::max(glm::smoothstep(.24f,.45f,twist),glm::smoothstep(.38f,.62f,intrusion));
    // On a heavy chassis the station carries payload as well as the
    // powertrain. Only the engine's share gets the full mount travel.
    engine_slack_=std::max(engine_slack_,.19f*torn*std::min(1.f,2400.f/M_));
    if (core_w_.size()>=5) {
        const auto box=4*gearbox_station_;
        const auto relative=.5f*(moved(box)+moved(box+1)-moved(j)-moved(j+1));
        const float stretch=std::max(0.f,(P_.d.rear_engine ? -1.f:1.f)*relative.z);
        const float shear=glm::length(glm::vec2(relative));
        coupling_loss_=std::max(coupling_loss_,glm::smoothstep(.105f,.245f,std::hypot(shear,stretch)));
        gearbox_slack_=std::max(gearbox_slack_,.125f*glm::smoothstep(.15f,.44f,glm::length(relative)));
    }
}

float Car::wheel_angle(int wi) const {
    const auto& wheels=P_.d.wheel_pos;
    const float control=wi<2 ? car_response::front_angle(steer_,wheels[wi].x,
        std::abs(wheels[wi+2].z-wheels[wi].z),std::abs(glm::dot(v_cm_,R_[2]))):0.f;
    const auto& c=corner_[wi];
    return control*(1.f-std::max(c.tie,glm::smoothstep(.45f,.92f,arms_[wi])))+bent_steer_[wi]+c.toe+hub_[wi].steer;
}

float Car::engine_travel() const {
    if (core_w_.size()<4) return 0.f;
    glm::vec3 offset=x_[ns_+engine_station_];
    for (size_t k=0;k<4;++k) offset-=core_w_[engine_station_][int(k)]*x_[engine_station_*4+k];
    return glm::length(offset);
}

// Where wheel `wi` hangs (relative to the origin): on its two points - the chassis' flex moves it -
// but only a quarter of the way from where the rigid frame says: a bent cage turns a wheel a little,
// it does not tear it off its line.
glm::vec3 Car::mount_of(int wi) const {
    const glm::vec3 on_nodes = ww_[wi][0] * x_[size_t(wn_[wi][0])] + ww_[wi][1] * x_[size_t(wn_[wi][1])] + R_ * woff_[wi];
    const glm::vec3 rigid = c_ + R_ * (P_.d.wheel_pos[wi] + glm::vec3(0.0f, P_.d.suspension_rest, 0.0f) - c0_);
    const auto offset=on_nodes-rigid;
    // A folded lower arm follows its crushed attachment further inboard.
    auto mount=rigid+rail_shift(offset,arms_[wi]);
    mount+=R_[0]*hub_[wi].offset-R_[1]*hub_[wi].drop;
    const auto& corner=corner_[wi];
    // Once a ball joint gives way the hub can slide across the road.
    // On a tilted wreck its sideways motion must not jack the chassis
    // up by driving the tyre through the ground along the body axis.
    const float loose=WheelHistory::collapse(std::max(corner.lower,corner.upper));
    if (loose>0.f && ghit_[wi])
        mount-=gn_[wi]*(loose*hub_[wi].offset*glm::dot(R_[0],gn_[wi]));
    if (corner.severity>0) mount+=R_*hub_shift(corner.bend,P_.d.wheel_radius);
    return mount;
}

void Car::apply_at(int wi, glm::vec3 J) {
    for (int k = 0; k < 2; ++k) { const size_t n = size_t(wn_[wi][k]); v_[n] += J * (ww_[wi][k] * im_[n]); }
}

void Car::read_motion(PhysVehicleState& s) const {
    s.body=pose(); s.velocity=velocity(); s.angular_velocity=angular_velocity();
    for (int w=0;w<4;++w) {
        const auto& wheel=wheel_[w];
        s.rolling_scale[w]=scale_[w];
        // (the unevenness is felt, not drawn: the body bounces on it, the tyre is shown on the road it is seen to stand on)
        s.wheel[w]=wheel.xf; s.wheel[w][3].y-=raised_[w]; s.wheel_contact[w]=wheel.contact;
        s.wheel_spin[w]=wheel.spin; s.wheel_slip[w]=wheel.slip; s.suspension[w]=wheel.len;
    }
    s.steer=steer_; s.rpm=rpm_; s.gear=gear_; s.shifting=shifting();
    s.active=!asleep_; s.clutch=clutch_; s.shaft_load=shaft_load_; s.flex=flex();
}

bool Car::read_history(WheelHistory (&out)[4],car_lattice::Record& panels) const {
    panels=panels_.record();
    bool any=panels[0].mm!=0;
    for (int w=0;w<4;++w) {
        out[w]=corner_[w];
        any |= out[w].changed();
    }
    return any;
}

float Car::ratio_of(int g) const {
    if (g<=0) return -3.4f;
    const auto& gears=P_.d.gears;
    if (gears.empty()) return g==1 ? 3.6f:g==2 ? 2.1f:g==3 ? 1.4f:1.f;
    return gears[std::min(size_t(g),gears.size())-1];
}

void Car::drive_links(float (&link)[4]) const {
    // A pulled joint stops transmitting in both directions. An open or
    // torque-biasing diff needs reaction on both outputs. A locker can
    // still load one shaft, limited here to its original torque share.
    for (int w=0;w<4;++w)
        link[w]=(off_[w] || arms_[w]>=.94f || (corner_[w].failures & WheelHistory::shaft)) ?
            0.f:std::clamp(fit_[w].transmission,0.f,1.f-coupling_loss_);
    if (!P_.d.locked_diff) for (int l:{0,2})
        link[l]=link[l+1]=std::min(link[l],link[l+1]);
}

void Car::start_motion(glm::vec3 velocity, float yaw_rate, glm::vec2 pitch_roll) {
    wake();
    frame();
    const glm::vec3 omega(pitch_roll.x, yaw_rate, pitch_roll.y);
    for (size_t i = 0; i < x_.size(); ++i) v_[i] = velocity + glm::cross(omega, x_[i] - c_);
    for (int i = 0; i < 4; ++i)
        wspin_[i] = glm::dot(velocity + glm::cross(omega, mount_of(i) - c_), -R_[2]) / std::max(rolling_radius(i), 0.01f);
    // A moving handover brings the crank and shafts with it. Initialise
    // their inertia now so the first physics tick cannot add a flywheel's
    // worth of energy or apply a spurious clutch impulse to the wheels.
    const auto& d=P_.d;
    const float fd=burnout_ ? 0.f:std::clamp(d.front_drive,0.f,1.f);
    const float reduction=ratio_of(gear_)*d.final_drive;
    float share[4],connected=0,spin=0;
    drive_links(share);
    for (int w=0;w<4;++w) {
        share[w]*=.5f*(w<2 ? fd:1.f-fd);
        connected+=share[w];
        spin+=share[w]*wspin_[w];
    }
    const float revs=connected>0 ? std::abs(spin*reduction)*60.f/(kTwoPi*connected):0.f;
    idle_coupling_=revs>d.engine_idle_rpm ? 1.f:0.f;
    clutch_=declutched_ ? 0.f:idle_coupling_*(shift_t_>=0 ? d.clutch_in(shift_t_):1.f);
    if (clutch_==1.f) rpm_=std::min(revs,std::max(d.engine_idle_rpm,d.engine_max_rpm));
    for (int w=0;w<4;++w)
        Iw_[w]=wI_+std::max(d.engine_inertia,0.f)*reduction*reduction*share[w]*clutch_;
    frame();
}

Car::PairStats Car::step_pair(float dt, World& world, Car& b, World& bw) {
    Car* cars[]{this,&b};
    World* worlds[]{&world,&bw};
    return step_group(dt,cars,worlds,2).edge[0][1];
}

Car::GroupStats Car::step_group(float dt, Car* const* cars, World* const* worlds, size_t count) {
    GroupStats result;
    if (count<2 || count>kMaxGroup || !cars || !worlds || !(dt>0)) return result;
    float limit=dt;
    for (size_t i=0;i<count;++i) {
        if (!cars[i] || !worlds[i] || cars[i]->x_.empty()) return result;
        for (size_t j=0;j<i;++j) if (cars[j]==cars[i]) return result;
        limit=std::min(limit,cars[i]->P_.substep);
    }
    // A settled queue sleeps as one unit. Driver input, an impulse or a
    // newly promoted approaching vehicle wakes the entire contact group.
    bool sleeping=true;
    float quiet=1.5f;
    for (size_t i=0;i<count;++i) {
        cars[i]->skin_.fresh.clear();
        sleeping &= cars[i]->asleep_;
        quiet=std::min(quiet,cars[i]->still_t_);
    }
    if (sleeping) {
        for (size_t i=0;i<count;++i) cars[i]->cool_at_rest(dt);
        return result;
    }
    // Limit relative travel to 23 mm per sample during a fast approach.
    // The whole connected group must share this clock.
    // A rotating corner can close a gap while the centres separate.
    // The peak speed belongs to one chassis and is shared by all its pairs.
    float sweep[kMaxGroup]{};
    for (size_t i=0;i<count;++i) {
        const auto& c=*cars[i];
        if (glm::dot(c.w_,c.w_)<25.f) continue;
        for (const auto& p:c.P_.nodes)
            sweep[i]=std::max(sweep[i],glm::length(glm::cross(c.w_,c.R_*p)));
    }
    for (size_t i=0;i<count;++i) for (size_t j=0;j<i;++j) {
        const auto delta=cars[i]->com()-cars[j]->com();
        const float closing=glm::dot(delta,cars[j]->velocity()-cars[i]->velocity())/
                            std::max(glm::length(delta),.01f);
        const float approach=std::max(0.f,closing)+sweep[i]+sweep[j];
        if (approach>0) limit=std::min(limit,.023f/approach);
    }
    // At 30 Hz a pair closing at 120 m/s covers four metres in one
    // tick. The old ceiling of 96 allowed 42 mm of travel and skipped
    // the whole 37 mm crush stroke. Normal driving keeps its old cost.
    const int steps=std::clamp(int(std::ceil(dt/std::max(limit,1e-4f))),1,192);
    const float h=dt/float(steps);
    StepStart start[kMaxGroup];
    bool reverse[kMaxGroup][kMaxGroup]{};
    for (size_t i=0;i<count;++i) {
        cars[i]->asleep_=false;
        cars[i]->still_t_=quiet;
        cars[i]->prepare_step(dt,*worlds[i],start[i]);
        for (size_t j=0;j<i;++j) {
            const auto d=cars[i]->com()-cars[j]->com();
            reverse[j][i]=(std::abs(d.z)>=std::abs(d.x) ? d.z:d.x)<0;
            const Patch* a = cars[j]->patch_for(cars[i]->contact_id_);
            const Patch* b = cars[i]->patch_for(cars[j]->contact_id_);
            // Both ends must have survived. Teleport, repair or an intervening
            // solo step invalidates a contact even if its old slot still exists.
            if (!a || !b) continue;
            result.edge[j][i].glancing=a->glancing;
            result.edge[j][i].spatial=a->spatial;
            result.edge[j][i].centred=a->centred;
            if (glm::dot(a->normal,a->normal)<.9f) continue;
            result.edge[j][i].staggered=a->staggered;
            const auto p=cars[j]->com()+cars[j]->R_*a->here;
            const auto q=cars[i]->com()+cars[i]->R_*b->here;
            if (glm::distance(p,q)>.08f) continue;
            auto& stats=result.edge[j][i];
            stats.anchor=.5f*(p+q);
            stats.anchor_normal=reverse[j][i] ? -a->normal:a->normal;
        }
    }
    // Prepare the end crumple zones only on contact.
    auto load_profile = [](Car& c,bool frontal) {
        c.crash_yield_ = c.yield_;
        const auto& w = c.P_.d.wheel_pos;
        // Payload raises inertia but does not reinforce the bumper skin.
        // Limit the mass contribution at the outermost cross members.
        const float skin = std::min(1.0f,3000.0f/c.M_);
        // As the first bay packs down, the next rail starts folding
        // at the kink on its own side. Stop at this vehicle's bulkhead.
        float fold[4]{};
        const bool secondBay=frontal && c.ns_>=12 && c.P_.d.structure.bulkhead*float(c.ns_/4-1)>=1.5f;
        if (secondBay) for (int k=0;k<4;++k) {
            const float length=c.x0_[k+4].z-c.x0_[k].z;
            const float remaining=glm::dot(c.x_[k+4]-c.x_[k],c.R_[2]);
            if (length>.05f) fold[k]=glm::smoothstep(.26f,.48f,1.f-remaining/length);
        }
        for (size_t i=0; i<c.P_.beams.size(); ++i) {
            const auto [a0,b0] = c.P_.beams[i];
            const float z = 0.5f*(c.x0_[a0].z+c.x0_[b0].z);
            const bool edge = a0<4 || b0<4 || a0>=c.ns_-4 || b0>=c.ns_-4;
            // Give the fasteners first, then the rails. Densification
            // raises resistance once the available stroke is nearly spent.
            const float shortened=1-c.rest_[i]/c.rest0_[i];
            const float pack=1+.38f*glm::smoothstep(.26f,.49f,shortened);
            const float end = (edge ? std::min(0.26f,0.40f*skin) : 0.40f)
                              *pack*(c.brace_[i] ? .85f : 1.f);
            if (z < std::min(w[0].z,w[1].z)) c.crash_yield_[i] *= end;
            else if (secondBay && std::min(a0,b0)/4==1 && c.members_[i].path.onset>0.f) {
                const float kink=.5f*(fold[a0%4]+fold[b0%4]);
                c.crash_yield_[i]*=glm::mix(1.f,.48f*pack,kink);
            }
            if (z > std::max(w[2].z,w[3].z)) c.crash_yield_[i] *= end*crumple::kTailStiff;
        }
        c.yield_.swap(c.crash_yield_);
    };
    // The struck side gives locally at the door and sill. Keep the
    // far-side rails and both axles at their usual strength.
    auto load_side = [](Car& c,glm::vec3 hit,const PairStats& stats) {
        if (std::abs(glm::dot(stats.normal,c.R_[0]))<0.85f || std::abs(hit.x)<0.2f) return;
        const auto& w=c.P_.d.wheel_pos;
        for (size_t i=0;i<c.P_.beams.size();++i) {
            const auto [a0,b0]=c.P_.beams[i];
            const auto a=c.x0_[a0], end=c.x0_[b0];
            const float z=0.5f*(a.z+end.z);
            if (z<w[0].z || z>w[2].z || std::max(a.x*hit.x,end.x*hit.x)<=0) continue;
            // A long chassis has wider bays between pillars. Measure the
            // distance to the loaded span so its braces share the crush.
            const float bay=std::max(0.0f,std::abs(end.z-a.z)-0.85f);
            const float local=1.0f-glm::smoothstep(0.55f,1.35f,std::abs(z-hit.z)-0.5f*bay);
            // Payload adds inertia, but does not proportionally stiffen
            // the sheet and braces spanning a single side panel.
            const float panel=0.12f*std::min(1.0f,3000.0f/c.M_);
            c.yield_[i]*=glm::mix(1.0f,panel,local);
        }
    };
    bool loaded[kMaxGroup]{};
    FrontLoad front[kMaxGroup][kMaxGroup]{};
    for (int step=0;step<steps;++step) {
        for (size_t i=0;i<count;++i) {
            auto& c=*cars[i];
            c.sweep_.assign(c.x_.begin(),c.x_.begin()+c.ns_);
            c.substep(h, step);
        }
        // Compute both bounds once per substep in local coordinates. A
        // wheel may reach another car well before the folded sill does.
        ContactBounds box[kMaxGroup];
        for (size_t i=0;i<count;++i) {
            const auto& c=*cars[i];
            auto& a=box[i];
            a.lo=a.hi=c.x_[0];
            for (size_t k=1;k<c.ns_;++k) {
                a.lo=glm::min(a.lo,c.x_[k]); a.hi=glm::max(a.hi,c.x_[k]);
            }
            // Allow for node corrections from earlier pairs this substep.
            a.lo-=glm::vec3(.08f); a.hi+=glm::vec3(.08f);
            a.outer_lo=a.lo; a.outer_hi=a.hi;
            const float width=.5f*c.P_.d.wheel_width;
            for (int w=0;w<4;++w) if (!c.off_[w]) {
                const auto p=c.mount_of(w)-c.R_[1]*c.wheel_[w].len;
                const float r=c.P_.d.wheel_radius*c.corner_[w].contact_scale(c.scale_[w]);
                const float reach=std::sqrt(width*width+r*r)+.08f;
                a.outer_lo=glm::min(a.outer_lo,p-reach);
                a.outer_hi=glm::max(a.outer_hi,p+reach);
            }
        }
        for (size_t i=0;i<count;++i) for (size_t j=i+1;j<count;++j) {
            const auto shift=cars[j]->org_-cars[i]->org_;
            if (glm::any(glm::lessThan(box[i].outer_hi,box[j].outer_lo+shift)) ||
                glm::any(glm::lessThan(box[j].outer_hi+shift,box[i].outer_lo))) {
                result.edge[i][j].glancing=false;
                result.edge[i][j].spatial=false;
                result.edge[i][j].centred=false;
                continue;
            }
            auto& stats=result.edge[i][j];
            const bool flip=reverse[i][j];
            const size_t first=flip ? j:i, second=flip ? i:j;
            cars[first]->solve_tyres(*cars[second],h,stats,box[first],box[second]);
            cars[first]->solve_pair(*cars[second],h,stats,front[i][j],step);
            if (stats.impulse<=0) continue;
            for (size_t k : {first,second}) if (!loaded[k]) {
                load_profile(*cars[k],front[i][j].impulse>0.f);
                load_side(*cars[k],k==first ? stats.skin_a:stats.skin_b,stats);
                loaded[k]=true;
            }
        }
    }
    for (size_t i=0;i<count;++i) {
        auto& car=*cars[i];
        if (loaded[i]) car.yield_.swap(car.crash_yield_);
        car.finish_step(dt,start[i]);
        for (auto& patch:car.patches_) patch={};
    }
    for (size_t i=0;i<count;++i) for (size_t j=i+1;j<count;++j) {
        auto& stats=result.edge[i][j];
        // Use the centre of pressure for the mark, impact sound and debris.
        // Leave the actual impulse, peak and contact cache untouched. A
        // wheel or side strike must still win when it carries most of the load.
        const auto& nose=front[i][j];
        if (nose.impulse>.5f*stats.impulse && glm::dot(nose.normal,nose.normal)>1e-10f) {
            stats.skin_a=nose.a/nose.impulse;
            stats.skin_b=nose.b/nose.impulse;
            stats.point=cars[reverse[i][j] ? j:i]->org_+nose.point/nose.impulse;
            stats.normal=glm::normalize(nose.normal);
            stats.slip=nose.slip/nose.impulse;
        }
        if (reverse[i][j]) {
            stats.transfer=-stats.transfer;
            std::swap(stats.moment_a,stats.moment_b);
            stats.normal=-stats.normal;
            stats.anchor_normal=-stats.anchor_normal;
            std::swap(stats.skin_a,stats.skin_b);
        }
        // Cache geometry only. New impulses always use live closing speed.
        // A brief gap between dented panels can interrupt contact even while
        // their end boxes overlap. Keep the outline selection until they clear.
        if (stats.contacts || stats.glancing || stats.spatial) {
            auto remember = [&](size_t here, size_t there, glm::vec3 normal) {
                Car& c = *cars[here];
                auto& patch = c.patches_[there];
                patch.peer = cars[there]->contact_id_;
                patch.glancing = stats.glancing;
                patch.spatial = stats.spatial;
                // A folded nose can rebound without impulse for a tick.
                // Keep its paired rails while the same outlines overlap.
                patch.centred = stats.centred;
                if (!stats.contacts) return;
                patch.here = glm::transpose(c.R_)*(stats.anchor-c.com());
                patch.normal = normal;
                patch.staggered = stats.staggered;
            };
            remember(i,j,stats.anchor_normal);
            remember(j,i,-stats.anchor_normal);
        }
    }
    return result;
}

// Contact between tyre sidewalls, especially at an exposed front corner.
// The footprint is a short cylinder on the actual suspension. Resolve the
// impulse through the two attachment points on each chassis.
void Car::solve_tyres(Car& b,float h,PairStats& stats,const ContactBounds& aBox,const ContactBounds& bBox) {
    const auto shift=b.org_-org_;
    const float ra=P_.d.wheel_radius,rb=b.P_.d.wheel_radius;
    if (ra<=0 || rb<=0) return;
    auto hub=[](const Car& c,int w) { return c.mount_of(w)-c.R_[1]*c.wheel_[w].len; };
    auto axis=[](const Car& c,int w) {
        const auto& fit=c.fit_[w];
        const auto& corner=c.corner_[w];
        const float cant=corner.fold_angle(c.P_.d.wheel_pos[w].x)-c.hub_[w].camber;
        return c.R_*Runout::contact_axis(c.wheel_angle(w),cant,c.wheel_[w].roll,corner.rim,fit.toe,fit.camber);
    };
    auto extent=[](float radius,float width,float cosine) {
        return .5f*width*std::abs(cosine)+radius*std::sqrt(std::max(0.f,1.f-cosine*cosine));
    };
    // A tilted tyre can touch at its shoulder beyond the tread radius.
    const float reach=std::hypot(ra,.5f*P_.d.wheel_width)+std::hypot(rb,.5f*b.P_.d.wheel_width);
    unsigned pairedA=0, pairedB=0;
    glm::vec3 partner[4];
    for (int j=0;j<4;++j) partner[j]=shift+hub(b,j);
    for (int i=0;i<4;++i) {
        if (off_[i]) continue;
        const auto p=hub(*this,i);
        for (int j=0;j<4;++j) {
            if (b.off_[j]) continue;
            const auto q=partner[j],d=q-p;
            const float dist2=glm::dot(d,d);
            if (dist2>reach*reach || dist2<1e-5f) continue;
            const auto a0=axis(*this,i),a1=axis(b,j);
            const float treadA=ra*corner_[i].contact_scale(scale_[i]);
            const float treadB=rb*b.corner_[j].contact_scale(b.scale_[j]);
            float depth=1e6f;
            glm::vec3 normal(0);
            for (auto test:{a0,a1,d,glm::cross(a0,a1),d-a0*glm::dot(d,a0),d-a1*glm::dot(d,a1)}) {
                const float len=glm::length(test);
                if (len<1e-4f) continue;
                test/=len;
                const float along=glm::dot(test,d);
                const float overlap=extent(treadA,P_.d.wheel_width,glm::dot(a0,test))+
                    extent(treadB,b.P_.d.wheel_width,glm::dot(a1,test))-std::abs(along);
                if (overlap<depth) { depth=overlap; normal=along<0 ? -test:test; }
            }
            if (depth<=0) continue;
            // Do not load the same patch twice through the body and tyre.
            // A protruding tyre or one exposed by a folded rail can carry
            // the impact directly. Check the live lower rail on its side.
            auto exposed=[&](const Car& c,int w,glm::vec3 center,glm::vec3 dir,glm::vec3 axle,float radius) {
                if (c.P_.d.structure.model=="apex8") return true;
                const float outer=glm::dot(center,dir)+extent(radius,c.P_.d.wheel_width,glm::dot(axle,dir));
                for (size_t k=c.wn_[w][0]%4;k<c.ns_;k+=4)
                    if (glm::dot(c.x_[k],dir)>outer+.02f) return false;
                return true;
            };
            if (!exposed(*this,i,p,normal,a0,treadA) || !exposed(b,j,q-shift,-normal,a1,treadB)) continue;
            glm::vec3 rel(0);
            float inv=0;
            for (int k=0;k<2;++k) {
                const size_t u=wn_[i][k],v=b.wn_[j][k];
                const float wa=ww_[i][k],wb=b.ww_[j][k];
                rel+=wa*v_[u]-wb*b.v_[v];
                inv+=wa*wa/tied_m(u)+wb*wb/b.tied_m(v);
            }
            const float closing=glm::dot(rel,normal);
            if (closing<=0 || inv<=0) continue;
            // The tyre and links yield before a small contact patch can
            // arrest either chassis. Limit the load by the weaker axle.
            const float tyre_health=std::min(scale_[i],b.scale_[j]);
            const float intact=1.f-.35f*std::max(arms_[i],b.arms_[j]);
            // Exposed tread can climb the other wheel. Spin transfers
            // through rub_treads with an equal and opposite reaction.
            const bool open=P_.d.structure.model=="apex8" || b.P_.d.structure.model=="apex8";
            const float limit=std::min(M_,b.M_)*9.81f*(open ? 3.6f:1.5f)*tyre_health*intact;
            const float jn=car_response::tyre_impulse(h,depth,treadA+treadB,
                                                       closing,inv,limit);
            const auto armA = car_response::tread_arm(a0,normal,.5f*d,treadA);
            const auto armB = car_response::tread_arm(a1,-normal,-.5f*d,treadB);
            const auto friction = car_response::rub_treads(rel,normal,inv,jn,
                armA,wspin_[i],1.f/std::max(Iw_[i],.001f),
                armB,b.wspin_[j],1.f/std::max(b.Iw_[j],.001f));
            wspin_[i] += friction.spin_a;
            b.wspin_[j] += friction.spin_b;
            stats.tyre_work += friction.work;
            corner_[i].contact_rub(.5f*friction.work,load0_[i],glm::dot(a0,normal)*(i%2 ? 1.f:-1.f));
            b.corner_[j].contact_rub(.5f*friction.work,b.load0_[j],glm::dot(a1,-normal)*(j%2 ? 1.f:-1.f));
            // Each hub gets half the lost normal work, never the wheelspin.
            const float share=.5f*jn*(closing-.5f*inv*jn);
            corner_[i].strike(glm::transpose(R_)*-normal,share,closing,load0_[i],ra);
            b.corner_[j].strike(glm::transpose(b.R_)*normal,share,closing,b.load0_[j],rb);
            const auto J = jn*normal + friction.impulse;
            stats.exchange(J,mount_of(i)-c_,b.mount_of(j)-b.c_);
            for (int k=0;k<2;++k) {
                const size_t u=wn_[i][k],v=b.wn_[j][k];
                const auto da=-J*(ww_[i][k]/tied_m(u)),db=J*(b.ww_[j][k]/b.tied_m(v));
                tie_add(u,da,v_); b.tie_add(v,db,b.v_);
                tie_add(u,h*da,x_); b.tie_add(v,h*db,b.x_);
            }
            partner[j]=shift+hub(b,j);
            pairedA |= 1u<<i;
            pairedB |= 1u<<j;
            ++stats.wheel_contacts;
            ++stats.contacts;
            stats.impulse+=jn;
            if (jn>stats.strongest) {
                stats.strongest=jn;
                stats.point=org_+.5f*(p+q);
                stats.normal=normal;
                stats.skin_a=P_.d.wheel_pos[i]; stats.skin_b=b.P_.d.wheel_pos[j];
                stats.slip=friction.slip;
            }
        }
    }
    // Wheels can reach a sill through a lost wing, or the end of another
    // chassis after the bumper folds. Never load a hub twice in one substep.
    auto panels = [&](Car& wheel, Car& body, const ContactBounds& box, unsigned blocked, bool reverse) {
        const auto origin = wheel.org_ - body.org_;
        const float width = .5f*wheel.P_.d.wheel_width;
        for (int w=0; w<4; ++w) {
            if (wheel.off_[w] || (blocked & (1u<<w))) continue;
            const auto center=hub(wheel,w);
            const auto p=origin+center;
            const float radius=wheel.P_.d.wheel_radius*wheel.corner_[w].contact_scale(wheel.scale_[w]);
            const auto delta=p-glm::clamp(p,box.lo,box.hi);
            if (glm::dot(delta,delta)>width*width+radius*radius) continue;
            const auto axle=axis(wheel,w);
            const car_response::TyreSurface tyre{p,axle,radius,width};
            const auto hit=tyre.against(body.x_.data(),body.ns_,body.R_);
            if (hit.depth<=0) continue;
            const auto n=hit.normal;
            // Do not add a tyre impulse through an intact outer body.
            // Only the part of the patch ahead of the wheel's own sill
            // can load the other panel. Hand the load over to the frame
            // as it meets the sheet, even when the tread is still buried.
            float exposed=radius;
            const auto contact=hit.point-origin;
            for (size_t i=wheel.wn_[w][0]%4; i<wheel.ns_; i+=4)
                exposed=std::min(exposed,glm::dot(contact-wheel.x_[i],n));
            if (exposed<=0) continue;
            const float share=glm::smoothstep(0.f,.25f*radius,exposed);

            glm::vec3 rel(0), local(0);
            float inv=0;
            for (int k=0; k<2; ++k) {
                const auto i=wheel.wn_[w][k];
                const float weight=wheel.ww_[w][k];
                rel+=weight*wheel.v_[i];
                inv+=weight*weight/wheel.tied_m(i);
            }
            for (int k=0; k<3; ++k) {
                const auto i=hit.id[k];
                const float weight=hit.weight[k];
                rel-=weight*body.v_[i];
                inv+=weight*weight/body.tied_m(i);
                local+=weight*body.x0_[i];
            }
            const float closing=glm::dot(rel,n);
            if (closing<=0 || inv<=0) continue;
            const auto skin=car_skin::locate(hit.id,hit.weight,int(body.ns_/4));
            const auto patch=body.panels_.size() ? car_lattice::footprint(body.x0_,local,glm::transpose(body.R_)*n):car_lattice::Footprint{};
            const float recess=std::clamp(body.panels_.depth(patch),0.f,.016f);
            const float depth=hit.depth-body.skin_.sample(skin)-body.skin_.flex(skin)-recess;
            if (depth<=0) continue;
            const float health=wheel.scale_[w]*(1.f-.35f*wheel.arms_[w]);
            const float limit=1.5f*9.81f*std::min(wheel.M_,body.M_)*health;
            const float jn=share*car_response::tyre_impulse(h,depth,radius,closing,inv,limit);
            const auto arm=hit.spin_arm;
            const auto rub=car_response::rub_treads(rel,n,inv,jn,arm,wheel.wspin_[w],
                1.f/std::max(wheel.Iw_[w],.001f),glm::vec3(0),0,0);
            wheel.wspin_[w]+=rub.spin_a;
            wheel.corner_[w].contact_rub(.5f*rub.work,wheel.load0_[w],glm::dot(axle,n)*(w%2 ? 1.f:-1.f));
            const auto J=jn*n+rub.impulse;
            const auto hub_arm=wheel.mount_of(w)-wheel.c_;
            const auto panel_arm=hit.point-body.c_;
            if (reverse) stats.exchange(-J,panel_arm,hub_arm);
            else stats.exchange(J,hub_arm,panel_arm);
            for (int k=0; k<2; ++k) {
                const auto i=wheel.wn_[w][k];
                const auto dv=-J*(wheel.ww_[w][k]/wheel.tied_m(i));
                wheel.tie_add(i,dv,wheel.v_);
                wheel.tie_add(i,dv*h,wheel.x_);
            }
            for (int k=0; k<3; ++k) {
                const auto i=hit.id[k];
                const auto dv=J*(hit.weight[k]/body.tied_m(i));
                body.tie_add(i,dv,body.v_);
                body.tie_add(i,dv*h,body.x_);
            }
            const float loss=jn*(closing-.5f*inv*jn);
            wheel.corner_[w].strike(glm::transpose(wheel.R_)*-n,.5f*loss,closing,
                                     wheel.load0_[w],wheel.P_.d.wheel_radius);
            const float dent=body.skin_.compress(skin,int(body.ns_/4),.15f*loss);
            body.panels_.strike(patch,.12f*loss);
            if (dent>0) body.skin_.excite(skin,body.M_,.0007f*loss);
            if (dent>.001f)
                car_skin::record(body.skin_.fresh,{local,glm::transpose(body.R_)*n,dent});
            ++stats.contacts;
            ++stats.wheel_contacts;
            ++stats.wheel_panel_contacts;
            stats.impulse+=jn;
            stats.tyre_work+=rub.work;
            if (jn>stats.strongest) {
                stats.strongest=jn;
                stats.normal=reverse ? -n:n;
                stats.skin_a=reverse ? local:wheel.P_.d.wheel_pos[w];
                stats.skin_b=reverse ? wheel.P_.d.wheel_pos[w]:local;
                stats.point=body.org_+hit.point;
                stats.slip=rub.slip;
            }
        }
    };
    panels(*this,b,bBox,pairedA,false);
    panels(b,*this,aBox,pairedB,true);
}

// Intersect the live shell triangles along the least-overlap axis. Each contact
// carries the barycentric weights of BOTH triangles. No rigid car impulse or
// prescribed dent is added. The next beam solve transmits the load to the rails.
void Car::solve_pair(Car& b,float h,PairStats& stats,FrontLoad& front,int step) {
    const bool wasGlancing=stats.glancing;
    stats.glancing=false;
    if (ns_ < 8 || b.ns_ < 8 || ns_ % 4 || b.ns_ % 4) return;
    const glm::vec3 offset = b.org_ - org_;
    const glm::vec3 delta = offset + b.c_ - c_;
    auto range = [](const Car& car, glm::vec3 axis, float shift) {
        glm::vec2 r(1e9f, -1e9f);
        for (size_t i = 0; i < car.ns_; ++i) {
            const float p = glm::dot(car.x_[i], axis) + shift;
            r.x = std::min(r.x, p); r.y = std::max(r.y, p);
        }
        return r;
    };
    auto span = [&](glm::vec3 axis) {
        const auto a0 = range(*this, axis, 0.0f), b0 = range(b, axis, glm::dot(offset, axis));
        return glm::vec2(std::max(a0.x, b0.x), std::min(a0.y, b0.y));
    };
    float least = 1e9f;
    glm::vec3 n(0.0f);
    auto axis_test = [&](glm::vec3 axis) {
        const auto s = span(axis);
        const float overlap = s.y - s.x;
        if (overlap < least) { least = overlap; n = glm::dot(axis, delta) < 0.0f ? -axis : axis; }
        return overlap >= -0.003f;
    };
    // Two vehicles on the same road meet at the ends of their rails. A tall
    // body can have very little vertical overlap with a low nose. Choosing
    // that as the escape direction makes an ordinary rear hit lift the van.
    const glm::vec3 base_delta = delta + R_*c0_ - b.R_*b.c0_;
    const glm::vec3 road_up = glm::normalize(R_[1]+b.R_[1]+glm::vec3(0,1e-6f,0));
    // Tall equipment pitches around a higher centre. Keep the guard
    // engaged through that pitch instead of introducing a rail behind
    // the nose as the suspension drops back through the normal band.
    // Compare headings on the road so pitch cannot switch the guard
    // off while the suspension is still rebounding.
    const auto heading0=R_[2]-road_up*glm::dot(R_[2],road_up);
    const auto heading1=b.R_[2]-road_up*glm::dot(b.R_[2],road_up);
    const bool opposedHeavy=std::max(M_,b.M_)>4000.f &&
        glm::dot(heading0,heading1)<-.85f*glm::length(heading0)*glm::length(heading1);
    // On a rear impact, pitch can move the two body origins to
    // opposite sides of the height cutoff while their sills still
    // overlap. Preserve the loaded horizontal axis until separation.
    const bool loadedRear=glm::dot(heading0,heading1)>.94f*glm::length(heading0)*glm::length(heading1) &&
        std::abs(glm::dot(stats.anchor_normal,heading0))>.78f;
    bool level = R_[1].y > 0.85f && b.R_[1].y > 0.85f &&
                       std::abs(glm::dot(base_delta,road_up)) < (opposedHeavy || loadedRear ?.85f:.45f);
    if (level) {
        const auto heights = span(road_up);
        if (heights.y <= heights.x) return;
        for (auto axis : {R_[0], R_[2], b.R_[0], b.R_[2]})
            if (!axis_test(glm::normalize(axis-road_up*glm::dot(axis,road_up)))) return;
    } else {
        // Even a gap between the pitched bodies can close through
        // the height threshold before their road outlines separate.
        stats.spatial=true;
        for (int i = 0; i < 3; ++i) if (!axis_test(R_[i]) || !axis_test(b.R_[i])) return;
    }
    const auto flank=[&] {
        return std::abs(glm::dot(n,R_[2]))<0.7f || std::abs(glm::dot(n,b.R_[2]))<0.7f;
    };
    // Once one corner folds, the shortest path out can lie between
    // the two body axes. Follow the evolving diagonal contact plane
    // instead of jumping from the front face straight to the door.
    const bool oblique=glm::dot(R_[2],b.R_[2])<.8f;
    const float alignment=glm::dot(R_[2],b.R_[2]);
    const auto acrossCars=R_[0]+(alignment>0 ? b.R_[0]:-b.R_[0]);
    const float stagger=std::abs(glm::dot(base_delta,acrossCars))/std::max(.01f,glm::length(acrossCars));
    // Use yaw on the road plane. Pitch during a wall squeeze is not a glancing blow.
    const float yawCos=std::abs(glm::dot(heading0,heading1)) /
        std::max(.01f,glm::length(heading0)*glm::length(heading1));
    // Select the end supports on approach. Changing to the outer outline when
    // already compressed (e.g. as a pileup separates) creates a second impact.
    const bool approach=least<.06f || glm::dot(v_cm_-b.v_cm_,n)>2.f;
    // Keep an angled end strike on the exposed corner throughout
    // the initial fold, even when the vehicle centres line up.
    stats.glancing=wasGlancing || (level && approach && yawCos>.50f && (stagger>.30f || yawCos<.985f));
    bool offsetEnds=level && stats.glancing && yawCos>.50f;
    if (least>0.025f && R_[1].y>0.85f && b.R_[1].y>0.85f && (flank() || oblique || offsetEnds)) {
        glm::vec3 axis=glm::normalize(R_[0]-road_up*glm::dot(R_[0],road_up));
        const bool crossing=glm::dot(R_[2],b.R_[2])>=-0.5f;
        const float cosine=crossing ? 0.99619470f : 0.98480775f;
        const float sine=crossing ? 0.08715574f : 0.17364818f;
        for (int i=1;i<(crossing ? 36 : 18);++i) {
            axis=axis*cosine+glm::cross(road_up,axis)*sine;
            if (!axis_test(axis)) return;
        }
        if (flank() || offsetEnds) {
            for (float slope : {0.04366f,0.02182f,0.01091f,0.00545f,0.00273f}) {
                const auto base=n, tangent=glm::cross(road_up,base)*slope;
                if (!axis_test(glm::normalize(base+tangent)) || !axis_test(glm::normalize(base-tangent))) return;
            }
        }
        // A long flank can rotate through the gap between sampled
        // axes. Before separating the chassis, check both actual outlines.
        if (level && least>.045f && (flank() || yawCos<.95f)) {
            const auto across=glm::cross(road_up,n);
            const auto forward=n;
            for (const Car* car : {this,&b})
                if (!car_edge::outline_axes(car->x_.data(),car->ns_,across,forward,axis_test)) return;
        }
    }

    // When a body climbs or rolls, two crossing edges can have their
    // own separating direction. Projecting that contact onto the road
    // can bring the upper edge of a folded cab up against a distant
    // sill. Resolve it in 3D while the vehicles are at different heights.
    // Keep the 3D patch through rebound. Switching to a full-height
    // guard halfway through a roll would suddenly put a crossmember
    // behind the loaded face. Re-arm it only at a shallow approach.
    if (level && least<.035f) stats.spatial=false;
    // A pitched corner can also clear the sill on rebound without
    // reaching the roll threshold. Check the actual surfaces before
    // pushing already separating vehicles apart a second time.
    // A recovering roll can bring the centres slowly together even
    // while the corners are moving apart. If the end rails were never
    // loaded, don't introduce a guard behind that tilted corner.
    // Paired front rails protect an aligned nose only while that nose
    // is still the contact face. The departing flank can clear it.
    else if (level && least>.085f && (yawCos<.95f || (yawCos<.985f && (!stats.centred || flank()))) &&
             (glm::dot(v_cm_-b.v_cm_,n)<=0 ||
              (!offsetEnds && !stats.centred && !approach && glm::dot(R_[1],b.R_[1])<.98f)))
        stats.spatial=true;
    if (stats.spatial && least>.035f) {
        if (glm::dot(stats.anchor_normal,stats.anchor_normal)>.99f &&
            !axis_test(stats.anchor_normal)) return;
        if (level) for (int i=0;i<3;++i)
            if (!axis_test(R_[i]) || !axis_test(b.R_[i])) return;
        for (int i=0;i<3;++i) for (int j=0;j<3;++j) {
            const auto across=glm::cross(R_[i],b.R_[j]);
            const float length2=glm::dot(across,across);
            if (length2>1.e-6f && !axis_test(across/std::sqrt(length2))) return;
        }
        // The axles no longer follow the outer faces of a buckled body.
        // Follow the closest plane as the bent rails slide past each other.
        for (float slope:{.36f,.18f,.09f,.045f,.0225f,.01125f,.005625f}) {
            if (least<.003f) break;
            const auto base=n;
            const auto t=glm::normalize(glm::cross(base,std::abs(base.y)<.85f ?
                glm::vec3(0,1,0):glm::vec3(1,0,0)));
            const auto u=glm::cross(t,base);
            for (auto v:{t,-t,u,-u,t+u,t-u,u-t,-t-u})
                if (!axis_test(glm::normalize(base+slope*v))) return;
        }
        level=offsetEnds=false;
    }
    const glm::vec3 ref = std::abs(n.y) < 0.85f ? glm::vec3(0,1,0) : glm::vec3(1,0,0);
    const glm::vec3 horizontal=glm::normalize(glm::cross(ref,n));
    const glm::vec3 v=glm::cross(n,horizontal);
    // Traverse the contact patch from the same material edge when
    // left and right corner strikes are mirror images. Keep up fixed.
    const glm::vec3 u=offsetEnds && glm::dot(horizontal,base_delta)<0 ? -horizontal:horizontal;
    const auto su = span(u), sv = span(v);
    if (su.y <= su.x || sv.y <= sv.x) return;
    struct Face { size_t id[3]{}; glm::vec3 w{0}; float depth = -1e9f; };
    struct Sample { glm::vec2 uv; Face a, b; float ramp=0; };
    // A car backed against a solid face cannot roll away. Once its end
    // starts to collapse, the lower crossmembers carry the bulk of the
    // longitudinal load. Ignore ground, nearby proxies and speculative hits.
    auto backed=[](const Car& c,glm::vec3 push) {
        for (const auto& contact:c.cc_) {
            if (contact.other || contact.dyn>=0 || !contact.touching ||
                std::abs(contact.n.y)>.45f || glm::dot(contact.n,push)>-.75f) continue;
            if (glm::dot(contact.q-c.c_,push)>.5f) return true;
        }
        return false;
    };
    const bool squeeze=level && std::abs(glm::dot(n,R_[2]))>.85f &&
        std::abs(glm::dot(n,b.R_[2]))>.85f &&
        ((glm::dot(n,R_[2])<0 && backed(b,n)) || (glm::dot(n,b.R_[2])>0 && backed(*this,-n)));
    // Include the sill and top edge. A pair of interior rays can miss a low
    // bonnet passing under a tall vehicle until it has reached the windscreen.
    // A tipped car uses the 15 point grid, up to 32 corners per car,
    // an anchor and edge samples. The larger rail grid is level only.
    Sample samples[35+2*8+4*5+3+2*7+2]{}; // grid, corners, cross members, supports, side rails
    int count = 0;
    // Resolve the rolling crease at the lip of the bonnet against a
    // blocked vehicle. The normal road grid can straddle the entire fold.
    auto sample_at = [&](float x,float y) {
        samples[count++].uv = {glm::mix(su.x, su.y, x), glm::mix(sv.x, sv.y, y)};
    };
    if (squeeze) {
        for (float x : {.025f,.24f,.5f,.76f,.975f}) for (float y : {.015f,.12f,.30f,.50f,.70f,.88f,.985f})
            sample_at(x,y);
    } else {
        for (float x : {0.08f, 0.5f, 0.92f}) for (float y : {0.04f, 0.24f, 0.50f, 0.76f, 0.96f})
            sample_at(x,y);
    }
    // Follow the corners as they fold. A fixed grid alone can lose contact
    // with an overhanging rail as the bonnet pitches below the first row.
    const auto contact_band = span(n);
    // On a side or roof the exposed tip can point away from the
    // overlap centre. Moving its ray inwards may put it outside its
    // own projected triangles. Bind that end directly to the vertex.
    const bool tipped=std::min(R_[1].y,b.R_[1].y)<.70f;
    auto corners = [&](const Car& c, glm::vec3 shift, bool second) {
        const int stop = count + (tipped ? 32:8);
        for (size_t i=0; i<c.ns_ && count<stop; ++i) {
            const glm::vec3 p = c.x_[i]+shift;
            const float z = glm::dot(n,p);
            if (second ? z > contact_band.y+0.03f : z < contact_band.x-0.03f) continue;
            const glm::vec2 uv(glm::dot(u,p),glm::dot(v,p));
            const glm::vec2 q(glm::clamp(uv.x,su.x,su.y),glm::clamp(uv.y,sv.x,sv.y));
            if (glm::distance(q,uv)>0.025f) continue;
            auto& ray=samples[count++];
            if (tipped) {
                ray.uv=uv;
                (second ? ray.b:ray.a)=Face{{i,i,i},{1,0,0},second ? -z:z};
            } else ray.uv=glm::mix(q,glm::vec2(su.x+su.y,sv.x+sv.y)*0.5f,0.001f);
        }
    };
    corners(*this,glm::vec3(0),false);
    corners(b,offset,true);
    // Reproject the last loaded material patch onto both moving shells.
    // Only fill a hole in the contact grid, never double a nearby ray.
    if (glm::dot(stats.anchor_normal,n)>.92f) {
        const auto p=stats.anchor-org_;
        const glm::vec2 uv(glm::dot(u,p),glm::dot(v,p));
        bool inside=uv.x>su.x && uv.x<su.y && uv.y>sv.x && uv.y<sv.y;
        for (int i=0;i<count && inside;++i) inside=glm::distance(samples[i].uv,uv)>.12f;
        if (inside) samples[count++].uv=uv;
    }
    const car_contact::Rays rays(samples, count);
    auto project = [&](Car& c, glm::vec3 shift, bool second) {
        auto triangle = [&](size_t i, size_t j, size_t k) {
            const glm::vec3 p = c.x_[i] + shift, e = c.x_[j] - c.x_[i], f = c.x_[k] - c.x_[i];
            const float eu = glm::dot(e,u), ev = glm::dot(e,v), fu = glm::dot(f,u), fv = glm::dot(f,v);
            const glm::vec2 origin(glm::dot(p,u), glm::dot(p,v));
            rays.triangle(origin, eu, ev, fu, fv, [&](size_t sample, float a, float d) {
                auto& s = samples[sample];
                Face& face = second ? s.b : s.a;
                const float z = glm::dot(p + e*a + f*d, n) * (second ? -1.0f : 1.0f);
                if (z > face.depth) face = Face{{i,j,k}, {1.0f-a-d,a,d}, z};
            });
        };
        auto quad = [&](size_t a, size_t q, size_t r, size_t s) {
            triangle(a,q,s); triangle(a,s,r);
        };
        for (size_t i = 0; i + 4 < c.ns_; i += 4) {
            quad(i,i+2,i+4,i+6); quad(i+1,i+3,i+5,i+7);
            quad(i,i+1,i+4,i+5); quad(i+2,i+3,i+6,i+7);
        }
        for (size_t i : {size_t(0), c.ns_ - 4}) quad(i,i+1,i+2,i+3);
    };
    project(*this, glm::vec3(0), false);
    project(b, offset, true);
    if (!level && least>.02f) {
        car_edge::ProjectedEdges aEdges,bEdges;
        aEdges.build(x_.data(),ns_,glm::vec3(0),u,v,n,contact_band.x);
        bEdges.build(b.x_.data(),b.ns_,offset,u,v,-n,-contact_band.y);
        float existing=0;
        for (int i=0;i<count;++i) existing=std::max(existing,samples[i].a.depth+samples[i].b.depth);
        bool found=false;
        aEdges.deepest(bEdges,existing+.001f,[&](auto& e,auto& f,float t,float s,auto p,auto q) {
            samples[count]={{p.x,p.y},{{e.i,e.j,e.i},{1-t,t,0},p.z},{{f.i,f.j,f.i},{1-s,s,0},q.z}};
            found=true;
        });
        if (found) ++count;
    }
    const int surfaceSamples=count;
    // Classify the initial overlap before choosing the rail geometry.
    // Both noses may point towards the contact even in a 30 degree
    // crossing. Only opposed cars can load both bumper brackets at
    // once. Keep the exposed corner engaged on a glancing strike.
    if (level && least<.06f && yawCos>.95f && glm::dot(n,R_[2])<-.85f && glm::dot(n,b.R_[2])>.85f) {
        const auto across=R_[0]-b.R_[0];
        const float offset0=std::abs(glm::dot(base_delta,across))/std::max(.01f,glm::length(across));
        if (offset0<.30f) stats.centred=true;
    }
    // A cross member has thickness. On a level end impact it still engages
    // when the lower edges miss each other by less than a bumper height.
    if (level && std::abs(glm::dot(n,R_[2]))>0.85f && std::abs(glm::dot(n,b.R_[2]))>0.85f) {
        // In a head-on impact both bonnet rails can fold past the bumper.
        const bool frontal = glm::dot(n,R_[2])<0 && glm::dot(n,b.R_[2])>0;
        // A heavy shunt can fold either bumper past its own cross member.
        // Keep both rows engaged as the lower bumper tucks underneath.
        const bool rear=glm::dot(R_[2],b.R_[2])>.85f;
        const bool heavyRear=std::max(M_,b.M_)>4000.0f && rear;
        // A crest or dip can put a passenger car's sill above the other
        // bumper. Follow both crossmembers while their heights differ.
        // A centered hit is carried by the full depth of both bumper
        // brackets. Engage them from first touch, before either car is
        // pushed against a wall. Switching on a new height row later
        // would create a contact behind a panel that has already folded.
        // A slightly rotated end can still have both rails in the
        // contact band. Keep the rear guard through the whole range
        // used for aligned impacts, including the handover to the side.
        if (least<.06f && rear && (std::abs(glm::dot(base_delta,road_up))>.10f ||
            (yawCos>.95f && stagger<.32f)))
            stats.staggered=true;
        const bool staggered=heavyRear || (rear && stats.staggered);
        // Also test a low nose's top rail against the underside of a tall bed.
        for (int pair=0; pair<(staggered ? 4:frontal ? 2:1); ++pair)
        for (float f : {0.015f,0.25f,0.50f,0.75f,0.985f}) {
            const float across=glm::mix(su.x,su.y,f);
            auto rail=[&](const Car& c,glm::vec3 shift,float sign,Face& face) {
                const size_t row=pair<2 ? 2*pair : ((pair==2)==(sign>0) ? 2:0);
                const size_t end=row+(glm::dot(c.R_[2],n)*sign>0 ? c.ns_-4 : 0);
                // As the nose folds, the next cross member can become the
                // leading edge. Track it before it pierces the opposite floor.
                auto leading=[&](size_t k) {
                    if (frontal || staggered || rear) {
                        const size_t inner=end<4 ? k+4 : k-4;
                        if (sign*glm::dot(c.x_[inner]-c.x_[k],n)>0) return inner;
                    }
                    return k;
                };
                const size_t i=leading(end), j=leading(end+1);
                const glm::vec3 p=c.x_[i]+shift, d=c.x_[j]-c.x_[i];
                const float width=glm::dot(u,d);
                if (std::abs(width)<1e-4f) return 1e6f*sign;
                const float t=(across-glm::dot(p,u))/width;
                if (t<0 || t>1) {
                    // Capture the approaching corner before the centreline
                    // crosses the neighbouring rail. A rail has thickness.
                    if (!frontal || std::abs(width)*(t<0 ? -t:t-1)>.075f) return 1e6f*sign;
                    const size_t k=t<0 ? i:j;
                    const auto tip=c.x_[k]+shift;
                    face=Face{{k,k,k},{1,0,0},sign*glm::dot(tip,n)};
                    return glm::dot(tip,v);
                }
                face=Face{{i,j,i},{1-t,t,0},sign*glm::dot(p+t*d,n)};
                return glm::dot(p+t*d,v);
            };
            auto& s=samples[count];
            const float ha=rail(*this,glm::vec3(0),1,s.a), hb=rail(b,offset,-1,s.b);
            // A tall rear overhang has an underride bar. Keep its load path
            // engaged while a short nose is pitching underneath it.
            if (std::abs(ha-hb)<(frontal ? 1.25f : staggered && pair<2 ? 1.0f : staggered ? .85f:.40f)) {
                s.uv={across,(ha+hb)*0.5f};
                // Overlapping lips can slide past one another vertically.
                // Tilt only the mixed-height contact, never the whole pair.
                if (pair>=2 && !squeeze)
                    s.ramp=std::clamp(.24f*(hb-ha),-.12f,.12f)*glm::smoothstep(.06f,.24f,least);
                ++count;
            }
        }
    }
    // The projected hulls can first meet at a single corner, between
    // all shell rays. Once the upright bodies overlap in height, treat
    // the two rows of each end frame as a continuous vertical structure.
    // The projected support points approximate the load on its two rails.
    // Pitch alone should not turn an aligned rear hit into a side
    // impact between two distant support corners.
    const bool aligned=level && glm::dot(glm::normalize(glm::vec2(R_[2].x,R_[2].z)),
                                         glm::normalize(glm::vec2(b.R_[2].x,b.R_[2].z)))>.95f;
    // Measure lateral offset at the meeting of opposed noses. Measuring
    // out at the other vehicle's centre magnifies a small yaw on a long
    // body and can suddenly engage a distant corner after the rails fold.
    float lateral=std::max(std::abs(glm::dot(delta,R_[0])),std::abs(glm::dot(delta,b.R_[0])));
    if (level && glm::dot(R_[2],b.R_[2])<-.95f && !flank()) {
        const auto across=R_[0]-b.R_[0];
        lateral=std::abs(glm::dot(base_delta,across))/std::max(.01f,glm::length(across));
        // Keep a centred impact on its loaded cross members while the
        // noses remain opposed. A late support can appear inside a fold.
        // Use the actual nose widths. A wide cross member still has
        // both sides loaded after a few decimetres of lateral drift.
        const float width=std::min(std::abs(x0_[1].x-x0_[0].x),std::abs(b.x0_[1].x-b.x0_[0].x));
        const float overlap_band=std::min(.60f,.375f*width);
        if (stats.centred || lateral<overlap_band) lateral=0;
    }
    // When the two noses are opposed and the end rails span the
    // impact, their paired samples are the support. A hull extremum
    // could instead pick the far corner of an already inverted rail.
    // A deeply folded nose may unload for a step on rebound, losing
    // its cached impulse. Keep the matched rail support as long as
    // both cars are still aligned and sliding apart slowly.
    const bool unloading=glm::dot(R_[2],b.R_[2])<-.95f && least>.05f &&
        glm::dot(v_cm_-b.v_cm_,n)<2.f;
    const bool paired_front=(stats.centred || unloading) && level && glm::dot(n,R_[2])<-.85f && glm::dot(n,b.R_[2])>.85f &&
        su.y-su.x>.60f*std::min(std::abs(x0_[1].x-x0_[0].x),std::abs(b.x0_[1].x-b.x0_[0].x));
    // During a full-width impact the front guard of a heavy vehicle
    // spans both rails. Keep its leading support active as the top
    // and bottom of the smaller nose alternately fold under the guard.
    const bool guardFront=paired_front && std::max(M_,b.M_)>4000.f && stats.centred;
    // At the rear, a high crossmember can bear on either row of
    // the nose. Keep its leading edges loaded as the bumper folds.
    const bool rearGuard=aligned && !flank() && stats.staggered;
    // Load the exposed corner from first touch on a partial overlap.
    // Waiting for the full-width test can miss a crossmember that
    // folds behind the oncoming nose before the next sample.
    const bool offsetFront=level && !stats.centred && glm::dot(n,R_[2])<-.85f && glm::dot(n,b.R_[2])>.85f;
    if (guardFront || rearGuard || (offsetFront && offsetEnds && alignment<-.95f) ||
        (level && !paired_front && !(aligned && squeeze) && least>0.025f && (flank() || oblique || offsetEnds) &&
        lateral>0.30f)) {
        for (size_t row : {size_t(0),size_t(2),size_t(4)}) {
            if (row==4 && !guardFront && !offsetEnds && !flank() && glm::dot(R_[2],b.R_[2]) < -0.8f) break;
            auto support=[&](const Car& c,glm::vec3 shift,float sign) {
                Face face;
                for (size_t i=0;i<c.ns_;++i) {
                    if (row<4 && (i&2u)!=row) continue;
                    const float z=sign*glm::dot(n,c.x_[i]+shift);
                    if (z>face.depth) face=Face{{i,i,i},{1,0,0},z};
                }
                return face;
            };
            auto& s=samples[count];
            s.a=support(*this,glm::vec3(0),1);
            s.b=support(b,offset,-1);
            if (row==4 && (s.a.id[0]&2u)==(s.b.id[0]&2u)) continue;
            auto p=x_[s.a.id[0]], q=b.x_[s.b.id[0]]+offset;
            // A flat side may have two equally exposed pillars. Interpolate
            // along their common support line to avoid alternating the
            // impulse between the front and back of the passenger cell.
            if (rearGuard || (offsetEnds && !guardFront) || flank()) {
                auto distribute=[&](Face& face,const Car& c,glm::vec3 shift,float sign,glm::vec3 other) {
                    const size_t i=face.id[0];
                    const auto origin=c.x_[i]+shift;
                    const float wanted=glm::dot(other-origin,u);
                    float best=std::abs(wanted);
                    // A long chassis can flex several centimetres between
                    // pillars. Keep the point on its exposed support line
                    // when the leading pillar alone would apply a long lever.
                    // Once the guard bottoms out, its leading pillar
                    // must carry the load. Otherwise each side can give
                    // away another 45 mm and then snap back in one step.
                    float band=offsetEnds ? .015f:.012f;
                    if (!offsetEnds && std::max(M_,b.M_)>=10000.f && best>.35f)
                        band+=.033f*(1.f-glm::smoothstep(.030f,.065f,least));
                    for (size_t j=i&2u;j<c.ns_;j+=4) for (size_t k : {j,j+1}) {
                        const auto d=c.x_[k]-c.x_[i];
                        const float width=glm::dot(d,u);
                        if (std::abs(width)<1e-4f || wanted*width<=0 || -sign*glm::dot(d,n)>band) continue;
                        const float t=std::min(wanted/width,1.0f);
                        const float error=std::abs(wanted-width*t);
                        if (error>=best) continue;
                        best=error;
                        face=Face{{i,k,i},{1-t,t,0},sign*glm::dot(origin+t*d,n)};
                    }
                    return origin+(c.x_[face.id[1]]-c.x_[i])*face.w.y;
                };
                p=distribute(s.a,*this,glm::vec3(0),1,q);
                q=distribute(s.b,b,offset,-1,p);
            }
            s.uv={0.5f*glm::dot(p+q,u),0.5f*glm::dot(p+q,v)};
            ++count;
        }
    }
    // Side strikes need a local contact on the sill or waist rail.
    // Intersect both outlines at the same transverse coordinate so the
    // impulse cannot jump to the opposite end of a long vehicle.
    // A tall cab and a low bonnet can overlap between the bumper and
    // windscreen. Track both outlines while their end frames overlap
    // vertically, even if the upper cross members differ in height.
    const bool tallFront=std::max(M_,b.M_)>=10000.0f && glm::dot(n,R_[2])< -0.85f &&
                         glm::dot(n,b.R_[2])>0.85f;
    if (level && (offsetEnds || tallFront || flank() || (!aligned && std::abs(glm::dot(R_[2],b.R_[2]))<=0.8f))) {
        for (size_t row : {size_t(0),size_t(2)}) {
            for (float f : {0.005f,0.12f,0.30f,0.5f,0.70f,0.88f,0.995f}) {
                const float across=glm::mix(su.x,su.y,f);
                auto& s=samples[count];
                auto outline_at=[&](const Car& c,glm::vec3 shift,float sign) {
                    Face face;
                    auto edge=[&](size_t i,size_t j) {
                        const auto p=c.x_[i]+shift, d=c.x_[j]-c.x_[i];
                        const float width=glm::dot(d,u);
                        if (std::abs(width)<1e-5f) return;
                        const float target=across-glm::dot(p,u);
                        const float raw=target/width;
                        if (!tallFront && (raw<0 || raw>1)) return;
                        const float t=std::clamp(raw,0.f,1.f);
                        // The side of a tall cab has a rounded corner.
                        // Engage its end as the nose slides onto the flank.
                        if (tallFront && std::abs(target-width*t)>.035f) return;
                        const float z=sign*glm::dot(n,p+d*t);
                        if (z>face.depth) face=Face{{i,j,i},{1-t,t,0},z};
                    };
                    edge(row,row+1);
                    for (size_t i=row;i+4<c.ns_;i+=4) {
                        edge(i,i+4); edge(i+1,i+5);
                    }
                    edge(c.ns_-4+row,c.ns_-3+row);
                    return face;
                };
                s.a=outline_at(*this,glm::vec3(0),1);
                s.b=outline_at(b,offset,-1);
                if (s.a.depth+s.b.depth < -0.003f) continue;
                const auto p=glm::mix(x_[s.a.id[0]],x_[s.a.id[1]],s.a.w.y);
                const auto q=glm::mix(b.x_[s.b.id[0]],b.x_[s.b.id[1]],s.b.w.y)+offset;
                s.uv={across,0.5f*glm::dot(p+q,v)};
                ++count;
            }
        }
    }
    // A grazing edge can cross between rays. Only fill a missing patch,
    // otherwise a seam would receive the same impulse twice. Intersect the
    // two moving segments at coplanarity within the current microstep.
    bool covered=false;
    for (int i=0;i<count;++i) covered |= samples[i].a.depth+samples[i].b.depth>=-.003f;
    if (!covered) {
        auto edges=[](const Car& c, auto visit) {
            for (size_t i=0;i<c.ns_;++i) {
                if (!(i&1)) visit(i,i+1);
                if (!(i&2)) visit(i,i+2);
                if (i+4<c.ns_) visit(i,i+4);
            }
        };
        const car_edge::SweptRails rails(b.sweep_.data(), b.x_.data(), b.ns_);
        float earliest=2;
        edges(*this,[&](size_t i,size_t j) {
            const auto lo=glm::min(glm::min(x_[i],x_[j]),glm::min(sweep_[i],sweep_[j]))-offset;
            const auto hi=glm::max(glm::max(x_[i],x_[j]),glm::max(sweep_[i],sweep_[j]))-offset;
            rails.overlaps(lo,hi,[&](size_t k,size_t l) {
                const auto hit = car_edge::first_crossing(
                    {sweep_[i],sweep_[j],x_[i],x_[j]},
                    {offset+b.sweep_[k],offset+b.sweep_[l],offset+b.x_[k],offset+b.x_[l]}, earliest);
                if (hit.time >= earliest) return;
                const float r = hit.r, s = hit.s;
                const auto p=glm::mix(x_[i],x_[j],r),q=offset+glm::mix(b.x_[k],b.x_[l],s);
                if (glm::dot(p-q,n)<0) return;
                earliest=hit.time;
                samples[count]={{glm::dot(p,u),glm::dot(p,v)},
                    {{i,j,i},{1-r,r,0},glm::dot(p,n)},{{k,l,k},{1-s,s,0},-glm::dot(q,n)}};
            });
        });
        if (earliest<=1) ++count;
    }
    // A low nose can tuck underneath a high rear crossmember. Keep
    // the tighter clearance here until the loaded rails have folded.
    const bool underride=level && std::max(M_,b.M_)>4000.f &&
                         glm::dot(R_[2],b.R_[2])>.85f && std::abs(glm::dot(n,R_[2]))>.85f;
    // Less compliant travel against a heavy vehicle's side guard or
    // rear crossmember. Keep the deeper crush stroke for frontal impacts.
    const bool guard=underride || (level &&
        ((M_>4000.f && std::abs(glm::dot(n,R_[0]))>.85f) ||
         (b.M_>4000.f && std::abs(glm::dot(n,b.R_[0]))>.85f)));
    // A tall bed first loads the guard brackets. Their available stroke
    // depends on the rail section and disappears as the nose piles up.
    const float guardDepth=std::max(P_.d.structure.rail_depth,b.P_.d.structure.rail_depth);
    const float takeup=underride ? std::clamp(guardDepth*.045f,0.f,.012f)*
        (1.f-glm::smoothstep(.012f,.056f,least)):0.f;
    constexpr float guardStroke=.031f;
    const float stroke=(guard ? guardStroke:.037f)+takeup;
    // Once the upper sheet has folded, the opposed bumpers carry the
    // load nearer the sill. Use actual compression of the original ends.
    float transfer=0,rail=0,work=0,armImpulse=0;
    if (squeeze) {
        const auto origin=c_-R_*c0_,other=offset+b.c_-b.R_*b.c0_;
        auto reach=[&](const Car& c,float sign) {
            float end=0;
            for (size_t j=0;j<c.ns_;++j)
                end=std::max(end,sign*glm::dot(c.R_*c.x0_[j],n));
            return end;
        };
        const float crush=reach(*this,1)+reach(b,-1)-glm::dot(other-origin,n);
        // Once the rear axle unloads the same lever would keep
        // accelerating pitch as the striker climbs the folded nose.
        const float support=std::min(R_[1].y,b.R_[1].y);
        const float angular=glm::dot(glm::cross(v,n),w_-b.w_);
        // Above the sill's capacity the upper rails also take the load.
        const float share=1.f-.65f*glm::smoothstep(26.f,38.f,glm::dot(v_cm_-b.v_cm_,n));
        transfer=share*glm::smoothstep(.04f,.20f,crush)*glm::smoothstep(.975f,.995f,support)*
            (1.f-glm::smoothstep(2.15f,3.85f,angular));
        // As the trapped ends shorten, load transfers to the sill.
        // The effective height follows the two lower crossmembers.
        const float sill=std::clamp(.10f+.25f*(P_.d.structure.rail_depth+b.P_.d.structure.rail_depth),.14f,.25f);
        rail=.5f*glm::dot(origin+other,v)+sill;
    }
    const bool hooked=glm::dot(stats.anchor_normal,n)>.9f &&
        (broken_braces() || b.broken_braces());
    // The sample grid sees a flat rear bar even at its rounded ends.
    // Turn the contact normal up to 15 degrees towards the exposed end.
    // Fade this out as the actual contact plane turns onto the flank.
    // Use this same axis for closing speed, friction and normal impulse.
    const float shoulder=aligned && offsetEnds && !flank() && !squeeze ?
        .27f*glm::smoothstep(.30f,.85f,stagger)*glm::smoothstep(.85f,.97f,std::abs(glm::dot(n,R_[2]))) : 0.f;
    float hookLeft=hooked ? 3500.f*h:0;
    float patch=0;
    float deepest = 0.0f;
    const bool noses=level && glm::dot(n,R_[2])<-.85f && glm::dot(n,b.R_[2])>.85f;
    // Each constraint changes the next one's approach speed. Alternate
    // the first loaded rail so a square impact does not favour one corner.
    // The sheet still settles before the structural supports on each pass.
    const bool backwards=noses && stats.centred && !offsetEnds && (step&1);
    for (int order=0; order<count; ++order) {
        const int sample=backwards ? (order<surfaceSamples ? surfaceSamples:count+surfaceSamples)-1-order : order;
        const auto& s = samples[sample];
        const float initial = s.a.depth + s.b.depth;
        if (initial < -0.003f) continue;
        deepest = std::max(deepest, initial);
        glm::vec3 rel(0);
        glm::vec3 load_a(0),load_b(0);
        float inv = 0.0f,depth=-glm::dot(offset,n);
        for (int k = 0; k < 3; ++k) {
            const auto i = s.a.id[k], j = s.b.id[k];
            const auto point_a=x_[i]*s.a.w[k], point_b=b.x_[j]*s.b.w[k];
            load_a+=point_a;
            load_b+=point_b;
            depth+=glm::dot(n,point_a-point_b);
            rel += v_[i]*s.a.w[k] - b.v_[j]*s.b.w[k];
            inv += s.a.w[k]*s.a.w[k]/tied_m(i) + s.b.w[k]*s.b.w[k]/b.tied_m(j);
        }
        const auto axis=s.ramp==0 && shoulder==0 ? n:glm::normalize(n+s.ramp*v+shoulder*u);
        const float closing = glm::dot(rel,axis);
        if (depth < -0.003f || inv <= 0.0f) continue;
        const glm::vec3 tangent = rel - closing*axis;
        // A torn seam resists separation only while the same patch
        // overlaps. The impulse opposes slip and cannot pull a gap closed.
        if (hookLeft>0 && closing<0 && depth>.004f && depth<.06f &&
            glm::distance(stats.anchor-org_,u*s.uv.x+v*s.uv.y+n*(.5f*(s.a.depth-s.b.depth)))<.24f) {
            const float speed=glm::length(rel);
            const float resist=std::min(hookLeft,.35f*speed/inv);
            const auto drag=rel*(resist/std::max(speed,1e-6f));
            for (int k=0;k<3;++k) {
                const auto i=s.a.id[k],j=s.b.id[k];
                tie_add(i,-drag*(s.a.w[k]/tied_m(i)),v_);
                b.tie_add(j,drag*(s.b.w[k]/b.tied_m(j)),b.v_);
            }
            hookLeft-=resist;
            stats.hook_impulse+=resist;
            stats.exchange(drag,load_a-c_,load_b-b.c_);
        }
        // Compliant outer skin. Each sample damps relative velocity over a
        // few milliseconds. Resistance rises as the bumper foam bottoms out.
        // A ray within the contact tolerance may already be carrying
        // a real impulse before its two triangles cross.
        const bool surface=sample<surfaceSamples && closing>0;
        const auto pa=surface ? car_skin::locate(s.a.id,s.a.w,int(ns_/4)):car_skin::Patch{};
        const auto pb=surface ? car_skin::locate(s.b.id,s.b.w,int(b.ns_/4)):car_skin::Patch{};
        auto panel_at=[](const Car& car,const Face& f,glm::vec3 direction) {
            if (!car.panels_.size()) return car_lattice::Footprint{};
            glm::vec3 p(0);
            for (int k=0;k<3;++k) p+=car.x0_[f.id[k]]*f.w[k];
            return car_lattice::footprint(car.x0_,p,glm::transpose(car.R_)*direction);
        };
        const auto patch_a=panel_at(*this,s.a,-axis),patch_b=panel_at(b,s.b,axis);
        // The end frames carry offset frontal loads at the welded
        // rails. A local cosmetic recess there cannot move the rails.
        const float recess=offsetEnds && !flank() ? 0.f:
            std::clamp(panels_.depth(patch_a)+b.panels_.depth(patch_b),0.f,.013f);
        const float dent=skin_.sample(pa)+b.skin_.sample(pb)+recess;
        // Retain the structural hard stop. At shallow contact a dent
        // delays loading of the outer skin until the recess is closed.
        // In a rear shunt the opposed stiff bumper bars are already
        // carrying the load. Their extra travel is handled by the
        // squeeze solver, including when a wall stops the lead vehicle.
        const bool bars=squeeze || (aligned && !flank());
        const float deflection=skin_.flex(pa)+b.skin_.flex(pb);
        const float clearance=bars ? 0.f:std::max(0.f,dent+deflection)*(1.f-glm::smoothstep(.25f*stroke,stroke,depth));
        const float compression = std::clamp((depth-clearance)/stroke,0.0f,1.0f);
        // A fast approach should use the available stroke before the rails
        // lock. Limit the damping force in the soft part of the travel.
        const float relaxation = 0.015f*(1.0f-compression)*(1.0f+std::max(0.0f,closing)/12.0f);
        const float slip = glm::length(tangent);
        const bool end_contact=level && !flank();
        const float response=car_response::contact_response(h/(h+relaxation),closing,depth,stroke,slip,
            squeeze || hooked || !end_contact || std::abs(glm::dot(v_cm_-b.v_cm_,n))>10.f || s.ramp!=0,guard);
        const float jn = response*std::max(0.0f,closing)/inv;
        // A corner skating across the opposing bumper can slide before
        // the metal folds together. Keep the vertical bite of the rails,
        // including a nose riding up under a trapped car.
        // A flexible skin can overlap the original outline without
        // hooking the rails. Only the loaded part of the travel grips.
        float mu = end_contact ? .25f : car_response::friction(slip,depth-clearance,guard);
        if (end_contact && offsetEnds && !squeeze && !hooked && s.ramp == 0) {
            const float across = std::abs(glm::dot(tangent,u));
            const float scrape = std::min(mu,car_response::friction(across,depth,guard));
            mu = glm::mix(mu,scrape,across*across/std::max(slip*slip,1.e-6f));
        }
        const glm::vec3 J = jn*axis + tangent*std::min(1.0f/inv,mu*jn/std::max(slip,1e-6f));
        // Integrate the impulse in this substep, including the attached core.
        // Project any remaining drift at the loaded nodes only. This lets
        // the rails shorten without translating the entire car backwards.
        const float residual = std::clamp(depth-jn*inv*h-(underride?.012f:.016f),0.0f,(underride?3.5f:2.4f)*h);
        const glm::vec3 dx=J*h+n*(residual/inv);
        stats.correction += (residual/inv)*(1.0f/M_+1.0f/b.M_);
        for (int k = 0; k < 3; ++k) {
            const auto i = s.a.id[k], j = s.b.id[k];
            const float wa=-s.a.w[k]/tied_m(i), wb=s.b.w[k]/b.tied_m(j);
            tie_add(i,J*wa,v_); b.tie_add(j,J*wb,b.v_);
            tie_add(i,dx*wa,x_); b.tie_add(j,dx*wb,b.x_);
        }
        if (jn<=0) continue;
        if (surface || !flank()) {
            const float loss=jn*std::max(0.f,closing-.5f*inv*jn);
            // Share the lost work. A heavier frame transfers more of
            // the local crush to the lighter vehicle in a mismatch.
            const float share=std::clamp(b.M_/(M_+b.M_),.30f,.70f);
            panels_.strike(patch_a,.15f*share*loss);
            b.panels_.strike(patch_b,.15f*(1.f-share)*loss);
            auto buckle=[&](Car& car,Face f,car_skin::Patch patch,glm::vec3 inward) {
                const auto local=glm::transpose(car.R_)*inward;
                if (!surface) {
                    // A tall guard can carry the entire impulse while a
                    // low nose misses the triangle rays. Its mounts load
                    // the adjacent fascia, not the welded corner itself.
                    if (std::abs(local.z)<.8f) return;
                    const size_t base=local.z>0 ? 0:car.ns_-4;
                    float x=0,y=0;
                    for (int k=0;k<3;++k) {
                        x+=float(f.id[k]&1u)*f.w[k];
                        y+=float((f.id[k]>>1)&1u)*f.w[k];
                    }
                    x=std::clamp(x,.125f,.875f);
                    y=std::clamp(y,.20f,.80f);
                    if (x>=y) f={{base,base+1,base+3},{1-x,x-y,y}};
                    else f={{base,base+2,base+3},{1-y,y-x,x}};
                    patch=car_skin::locate(f.id,f.w,int(car.ns_/4));
                }
                const float d=car.skin_.compress(patch,int(car.ns_/4),(surface?.15f:.05f)*loss);
                if (d>0) car.skin_.excite(patch,car.M_,.0007f*loss);
                if (d<.001f) return;
                glm::vec3 point(0);
                for (int k=0;k<3;++k) point+=car.x0_[f.id[k]]*f.w[k];
                car_skin::record(car.skin_.fresh,{point,local,d});
            };
            buckle(*this,s.a,pa,-axis);
            buckle(b,s.b,pb,axis);
        }
        if (transfer>0) {
            armImpulse+=jn*transfer*std::clamp(s.uv.y-rail,0.f,.85f);
            work+=jn*(closing-.5f*inv*jn);
        }
        if (jn>patch) {
            patch=jn;
            stats.anchor_normal=n;
            stats.anchor=org_+u*s.uv.x+v*s.uv.y+n*(.5f*(s.a.depth-s.b.depth));
        }
        ++stats.contacts;
        if (jn>0) stats.exchange(J,load_a-c_,load_b-b.c_);
        stats.impulse += jn;
        vibe::fn_part([&] {
        if (noses || jn>stats.strongest) {
            glm::vec3 a(0),other(0);
            for (int k=0;k<3;++k) {
                a+=x0_[s.a.id[k]]*s.a.w[k];
                other+=b.x0_[s.b.id[k]]*s.b.w[k];
            }
            const auto point=u*s.uv.x+v*s.uv.y+n*(.5f*(s.a.depth-s.b.depth));
            if (noses) {
                front.impulse+=jn;
                front.a+=jn*a;
                front.b+=jn*other;
                front.point+=jn*point;
                front.normal+=jn*n;
                front.slip+=jn*slip;
            }
            if (jn>stats.strongest) {
                stats.strongest=jn;
                stats.slip=slip;
                stats.point=org_+point;
                stats.normal=n;
                stats.skin_a=a;
                stats.skin_b=other;
            }
        }
        });
    }
    vibe::fn_part([&] {
    if (armImpulse>0 && work>0) {
        // Shift the line of action of the normal impulse, conserving
        // linear and angular momentum. Only spend kinetic energy actually
        // removed by the closing contacts in this substep.
        const auto L=glm::cross(v,n)*armImpulse;
        frame();
        b.frame();
        const float a=.5f*glm::dot(L,(Iinv_+b.Iinv_)*L);
        const float d=glm::dot(L,w_-b.w_);
        const float budget=.65f*work;
        float scale=1;
        if (a+d>budget)
            scale=2*budget/(std::sqrt(d*d+4*a*budget)+d);
        auto apply=[](Car& c,glm::vec3 impulse) {
            const auto dw=c.Iinv_*impulse;
            for (size_t i=0;i<c.x_.size();++i)
                c.v_[i]+=glm::cross(dw,c.x_[i]-c.c_);
        };
        apply(*this,scale*L);
        apply(b,-scale*L);
        stats.moment_a+=scale*L;
        stats.moment_b-=scale*L;
    }
    });
    // When the front guard bottoms out, distribute the remaining
    // compression across both chassis. Translate all points equally
    // within each vehicle to avoid loading the springs on separation.
    // A deeply folded offset nose can lose a single rail as well.
    // Spread only the excess across the pair, with no separating speed.
    // A low nose caught under a heavy guard has no more clearance once
    // the bracket stroke is spent. Resolve excess overlap faster there
    // so the next vehicle in a pileup cannot push it through the guard.
    // At a crossing the nose can pass between adjacent stations as
    // the door folds. The continuous sill backs the skin after the
    // contact stroke and a small allowance for the recessed door.
    // At an oblique corner the end load can slide down the flank
    // before the vehicles turn broadside. Keep the same travel limit
    // through the gap between the end supports and the door.
    const bool sill=level ? (flank() && yawCos<(offsetEnds ? .95f:.8f))
                          : std::abs(n.y)<.8f;
    // A roof or bonnet trapped beneath another vehicle can keep
    // sinking after the local rail stroke is exhausted. Separate the
    // shells along the actual normal at suspension speed. Moving the
    // two centres in inverse mass ratio preserves their shared height.
    const bool stacked=!level && !sill;
    const float stop=rearGuard ? (underride ? guardStroke:.040f):sill ? stroke+.008f:.062f;
    vibe::fn_part([&] {
    if (squeeze && deepest>.052f) {
        // A wall reacts to the trapped car's share. Only move the
        // unblocked chassis out of the remaining overlap, without
        // adding velocity or preloading its springs.
        const bool blockA=backed(*this,-n),blockB=backed(b,n);
        if (blockA!=blockB) {
            const float gap=std::min(7.f*h,.38f*(deepest-.052f));
            auto& freeCar=blockA ? b:*this;
            const auto shift=glm::normalize(glm::vec3(n.x,0,n.z))*(blockA ? gap:-gap);
            for (auto& p:freeCar.x_) p+=shift;
            freeCar.c_+=shift;
            stats.correction+=gap;
        }
    } else if ((guardFront || rearGuard || offsetFront || sill || stacked) && !squeeze && deepest>stop) {
        const float fraction=underride || sill ? .60f:offsetFront ? .45f:.32f;
        const float speed=stacked ? .75f:underride || sill ? 12.f:6.f;
        const float gap=std::min(speed*h,fraction*(deepest-stop));
        const auto axis=stacked ? n:glm::normalize(glm::vec3(n.x,0,n.z));
        const auto da=axis*(gap*b.M_/(M_+b.M_)),db=axis*gap-da;
        for (auto& p:x_) p-=da;
        for (auto& p:b.x_) p+=db;
        c_-=da; b.c_+=db;
        stats.correction+=gap;
    }
    });
    stats.penetration = std::max(stats.penetration, deepest);
}

void Car::cool_at_rest(float dt) {
    // Sleeping skips the mechanical solver. Hot brakes still cool and a
    // torn line keeps draining, even while the driver holds the pedal.
    for (int w=0;w<4;++w) {
        auto& c=corner_[w];
        c.parked(dt,fit_[w].flat,tune_.active ? tune_.psi/30.f:1.f);
        if (c.failures & WheelHistory::hose)
            c.fluid=std::max(0.f,c.fluid-dt*.76f*brake_);
    }
}

void Car::step(float dt, World& world) {
    if (dt > 0) for (auto& patch : patches_) patch = {};
    skin_.fresh.clear();
    if (dt <= 0.0f || x_.empty()) return;
    if (asleep_) { cool_at_rest(dt); return; }
    StepStart start;
    prepare_step(dt, world, start);
    const int n_sub = std::clamp(int(std::ceil(dt / std::max(P_.substep, 1e-4f))), 1, 96);
    const float h = dt / float(n_sub);
    for (int s = 0; s < n_sub; ++s) substep(h, s);
    finish_step(dt, start);
}

void Car::record_hit(const Hit& hit) {
    if (hits_.size()<64) { hits_.push_back(hit); return; }
    // A long scrape can fill the event buffer before the car reaches
    // the end of the rail. Keep the strongest new impacts in that case.
    if (!hit.fresh) return;
    auto score=[](const Hit& h) { return h.fresh ? h.closing:0.f; };
    auto& least=*std::min_element(hits_.begin(),hits_.end(),
        [&](const Hit& a,const Hit& b){return score(a)<score(b);});
    if (hit.closing>score(least)) least=hit;
}

void Car::prepare_step(float dt, World& world, StepStart& start) {
    hits_.reserve(16);
    frame();
    {   // (the origin moved to the centre of mass)
        const glm::vec3 s = c_;
        org_ += s;
        for (auto& x : x_) x -= s;
        frame();
    }
    const glm::vec3 up = R_[1];
    const auto& d = P_.d;
    if (rack_.active) {
        // All steps, including coupled cars and a replay of a disputed contact,
        // use the current chassis velocity. Sampling input alone consumes no time.
        if (rack_.peak<0) rack_.peak=brush() ? brush_peak_angle(d):0.f;
        const float forward=-glm::dot(v_cm_,R_[2]);
        const auto lock=car_response::steering_lock(d,rack_.axis,rack_.duration,dt,
            forward,glm::dot(v_cm_,R_[0]),rack_.peak);
        const float rate=hand_>=.5f || burnout_ ? 1.f:
            car_response::recovery_rate(d,lock,forward,glm::dot(w_,up),pedal_);
        const auto turn=car_response::rack_motion(rack_.position,rack_.axis.value*key_lock(lock),
                                                  lock.speed,lock.slip,dt,rate);
        rack_.position=turn.end;
        right_=std::clamp(turn.mean+rack_.bias,-1.f,1.f);
    }
    // the ground under each wheel, once a step: a plane (held relative to the origin), raised and tilted by the road's unevenness there
    glm::vec3 flat[4]{}, level[4]{};      // (without it: what a kerb is looked for from)
    const float follow=road_ride::share(glm::length(v_cm_));
    for (int wi = 0; wi < 4; ++wi) {
        const glm::vec3 a = mount_of(wi);
        float t = 0.0f; glm::vec3 n(0.0f, 1.0f, 0.0f);
        ghit_[wi] = world.ray(org_ + a + up * 0.05f, -up, maxl_[wi] + d.wheel_radius + 0.35f, t, n);
        if (ghit_[wi]) { gp_[wi] = a + up * 0.05f - up * t; gn_[wi] = glm::length(n) > 0.5f ? glm::normalize(n) : glm::vec3(0.0f, 1.0f, 0.0f); }
        flat[wi]=gp_[wi]; level[wi]=gn_[wi];
        if (ghit_[wi] && fit_[wi].rough>0.f && gn_[wi].y>.7f) {
            const glm::vec3 at=org_+gp_[wi];
            const auto road=road_ride::at(at.x,at.z);
            const float k=fit_[wi].rough*follow*road_ride::strength(at.x,at.z);
            gp_[wi].y+=k*road.h;
            gn_[wi]=glm::normalize(glm::vec3(gn_[wi].x/gn_[wi].y-k*road.slope.x,1.f,gn_[wi].z/gn_[wi].y-k*road.slope.y));
        }
        if (!fit_[wi].rolling || !ghit_[wi] || !wheel_[wi].contact || off_[wi] || held_[wi] || gn_[wi].y<.7f || up.y<.7f) { tread_[wi].set=false; continue; }
        // (the ground's plane goes up as fast as the wheel's foot does: its slope along the way rolled is made so)
        const auto v=v_at(gp_[wi]);
        const glm::vec2 way(v.x,v.z), lean(-gn_[wi].x/gn_[wi].y,-gn_[wi].z/gn_[wi].y);
        const float fast=glm::dot(way,way), rate=glm::dot(way,lean), road=org_.y+gp_[wi].y;
        if (fast<4.f) { tread_[wi].set=false; continue; }
        auto& foot=tread_[wi];
        const float was=foot.y; const bool had=foot.set;
        foot.step(road,rate,dt);
        gp_[wi].y+=foot.y-road;
        const float climb=had ? (foot.y-was)/dt:rate;
        const auto tilt=lean+way*((climb-rate)/fast);
        gn_[wi]=glm::normalize(glm::vec3(-tilt.x,1.f,-tilt.y));
    }
    for (int wi=0;wi<4;++wi) {
        const bool stands=ghit_[wi] && wheel_[wi].contact;
        raised_[wi]=stands ? gp_[wi].y-flat[wi].y : raised_[wi]*std::max(0.f,1.f-12.f*dt);
    }
    // A KERB MET SIDEWAYS STOPS THE WHEEL (2026-12-04). A wheel here is a ray straight down: ground that
    // jumps up under it only pushed it up, so a car sliding sideways into a kerb hopped onto it and never
    // tripped. Where the ground under a wheel that stood on it is higher than the plane of the step before
    // says - a face, not a slope - the wheel's side has met that face: the speed of the wheel's foot along
    // its axle is taken out, as one blow without bounce at half the face's height, on the whole car (the
    // pivot a tripped car turns over). All of it from 14 cm (the rim is against the stone), none under 5 cm
    // (the tyre's wall climbs that); nothing along the wheel's rolling direction - it rolls up a kerb.
    // A WHEEL HELD AGAINST A KERB'S FACE (2026-12-04, round 3). The wheel is one ray down from its middle: once that
    // middle passed the face, the ray stood the wheel on the kerb's top at once - its spring squeezed 15 cm in one
    // step, met at the hard stop, and the car was thrown up and rolled back off the kerb (a hop, not a trip). A
    // tyre that slid sideways into a kerb still stands on the road beside it, its side against the stone: so a
    // wheel that tripped keeps the ground it had (the plane of the step before) and the face holds its foot - the
    // foot's speed into the face is taken out each step, no bounce - until the car's own turning has lifted the
    // foot over the kerb's top, the ground under it is no longer higher, or two seconds have gone.
    for (int wi = 0; wi < 4; ++wi) {
        if (!held_[wi]) continue;
        held_t_[wi] += dt;
        const glm::vec3 hp = held_p_[wi] - org_;
        const glm::vec3 foot = mount_of(wi) - up * (wheel_[wi].len + rolling_radius(wi));
        // (let go: the hanging wheel clears the kerb's top - it hopped over -, or the foot has come 0.3 m back from the face;
        //  both by the kerb as it was met, not by the ray: a car rolled over the kerb's edge looks past it, back at the road)
        const bool climbed = glm::dot(foot - (held_top_[wi] - org_), held_n_[wi]) > 0.03f;
        const bool back = glm::dot(foot - (held_q_[wi] - org_), held_dir_[wi]) < -0.30f;
        if (climbed || back || held_t_[wi] > 2.0f || off_[wi] || glm::dot(up, held_n_[wi]) < 0.5f) { held_[wi] = false; ghad_[wi] = false; continue; }
        gp_[wi] = hp; gn_[wi] = held_n_[wi]; ghit_[wi] = true;
        const glm::vec3 fd = held_dir_[wi];
        const glm::vec3 p = foot + held_n_[wi] * 0.07f;
        const float vin = glm::dot(v_at(p), fd);
        if (vin <= 0.0f) continue;
        const glm::vec3 rr = p - c_;
        const float kf = 1.0f / M_ + glm::dot(fd, glm::cross(Iinv_ * glm::cross(rr, fd), rr));
        const glm::vec3 J = fd * (-vin / std::max(kf, 1e-9f));
        const glm::vec3 dw = Iinv_ * glm::cross(rr, J);
        for (size_t i = 0; i < x_.size(); ++i) v_[i] += J / M_ + glm::cross(dw, x_[i] - c_);
        v_cm_ += J / M_; w_ += dw;
    }
    if (trip_) {
        // (hold wheel w on the road it stood on: its plane, the kerb's top as met, its foot at the face, the way in)
        const auto hold = [&](int w, glm::vec3 dir, float rise) {
            held_[w] = true; held_t_[w] = 0.0f;
            held_p_[w] = gorg_ + gwas_[w]; held_n_[w] = gnwas_[w]; held_dir_[w] = dir;
            held_top_[w] = org_ + gp_[w]; held_q_[w] = org_ + gp_[w] - gn_[w] * rise;
            gp_[w] = held_p_[w] - org_; gn_[w] = held_n_[w];
        };
        for (int wi = 0; wi < 4; ++wi) {
            if (!ghit_[wi] || !ghad_[wi] || !wheel_[wi].contact || off_[wi] || held_[wi]) continue;
            const glm::vec3 moved = (org_ - gorg_) + (gp_[wi] - gwas_[wi]);
            const float rise = glm::dot(moved, gnwas_[wi]);
            const float k = std::clamp((rise - 0.05f) / 0.09f, 0.0f, 1.0f);
            if (k <= 0.0f || gn_[wi].y < 0.7f || gnwas_[wi].y < 0.7f) continue;
            // If the tyre has already rolled onto this lip, a change
            // of toe during the blow must not trip it again sideways.
            const auto& lip=kerb_[wi];
            if (lip.height>0 && std::abs(lip.height-rise)<.02f &&
                glm::dot(moved,lip.toward)>std::abs(glm::dot(moved,glm::cross(gn_[wi],lip.toward)))) continue;
            glm::vec3 ax = R_[0];
            if (wi < 2 || arms_[wi]>0) ax = glm::angleAxis(wheel_angle(wi), up) * ax;
            ax -= gn_[wi] * glm::dot(ax, gn_[wi]);
            if (glm::length2(ax) < 0.25f) continue;      // (the car on its side: no wheel's side to meet)
            ax = glm::normalize(ax);
            // (where the blow acts: half way up the face; with the pivot (below) where the tyre stands on the road at the
            //  face's foot - the stone stops its side, the road still carries it: that is the point the car turns over)
            const glm::vec3 p = gp_[wi] - gn_[wi] * ((trip_pivot_ ? 1.0f : 0.5f) * rise);
            const float vs = glm::dot(v_at(p), ax);
            if (std::abs(vs) < 1.0f || glm::dot(moved, ax) * vs <= 0.0f) {      // (toward the face, and not at a crawl)
                // (the other wheel of that side met the kerb in the same step and has stopped this one's foot already:
                //  it is held against the face all the same - else it stood on the kerb's top at once, as above)
                if (trip_pivot_ && k > 0.5f && std::abs(glm::dot(moved, ax)) > 0.02f && std::abs(vs) < 1.0f) {
                    hold(wi, glm::dot(moved, ax) > 0.0f ? ax : -ax, rise);
                }
                continue;
            }
            const glm::vec3 rr = p - c_;
            const float ks = 1.0f / M_ + glm::dot(ax, glm::cross(Iinv_ * glm::cross(rr, ax), rr));
            glm::vec3 J = ax * (-k * vs / std::max(ks, 1e-9f));
            // THE FOOT IS THE PIVOT (2026-12-04, round 3): stopping the foot only sideways turned the car about
            // its centre of mass, so the kerb-side wheels were driven DOWN into the kerb at 4 - 5 m/s; their
            // springs met that at the hard stop and threw the car up and back - the roll was turned into a hop
            // (a saloon was not tipped by a 15 cm kerb below 58 km/h). The rim on the kerb's edge also holds the
            // foot up: the blow is solved for both ways at once - the foot's speed along the axle taken out (by
            // k), its speed down into the kerb taken out - so the car turns ABOUT the foot, its far side lifting,
            // as a tripped car does. (Only ever a push up: where the answer would pull the foot down, the
            // sideways part alone, as before. VIBE_CAR_PIVOT=0: the sideways part alone.)
            if (trip_pivot_) {
                const glm::vec3 u[2] = { ax, gn_[wi] };
                const glm::vec3 vp = v_at(p);
                const float a0 = glm::dot(vp, u[0]), a1 = glm::dot(vp, u[1]);
                const float want0 = (1.0f - k) * a0, want1 = std::max(a1, 0.0f);
                float K[2][2];
                for (int i2 = 0; i2 < 2; ++i2)
                    for (int j2 = 0; j2 < 2; ++j2) K[i2][j2] = glm::dot(u[i2], u[j2]) / M_ + glm::dot(u[i2], glm::cross(Iinv_ * glm::cross(rr, u[j2]), rr));
                const float det = K[0][0] * K[1][1] - K[0][1] * K[1][0];
                if (std::abs(det) > 1e-12f) {
                    const float b0 = want0 - a0, b1 = want1 - a1;
                    const float j0 = (K[1][1] * b0 - K[0][1] * b1) / det, j1 = (K[0][0] * b1 - K[1][0] * b0) / det;
                    if (j1 > 0.0f) J = u[0] * j0 + u[1] * j1;
                }
            }
            const glm::vec3 dw = Iinv_ * glm::cross(rr, J);
            for (size_t i = 0; i < x_.size(); ++i) v_[i] += J / M_ + glm::cross(dw, x_[i] - c_);
            v_cm_ += J / M_; w_ += dw;
            // Spend only the dissipated work of the first side strike.
            // Retaining the tyre against the kerb must not load it again.
            const float closing=k*std::abs(vs);
            if (closing>2.f) {
                const auto dv=J/M_+glm::cross(dw,rr);
                const float lost=-glm::dot(J,v_at(p)-.5f*dv);
                const float corner_energy=.5f*(load0_[wi]/grav_)*closing*closing;
                const auto inward=glm::transpose(R_)*(vs>0 ? -ax:ax);
                // Only a fraction reaches the joint through the sidewall.
                corner_[wi].strike(inward,.14f*std::min(lost,corner_energy),closing,load0_[wi],d.wheel_radius);
            }
            ++trips_;
            if (k > 0.5f && trip_pivot_) {      // (the rim is against the stone: the wheel keeps the road it stood on - above)
                hold(wi, vs > 0.0f ? ax : -ax, rise);
            }
            record_hit({org_+p,vs>0.f ? ax:-ax,k*std::abs(vs),0.f,true});
        }
    }
    // Sample in the steered wheel plane. A tyre rolling off a step
    // remains supported by the edge behind it until it clears the lip.
    for (int wi=0;wi<4;++wi) {
        const auto old=kerb_[wi];
        kerb_[wi]={};
        if (!ghit_[wi] || !wheel_[wi].contact || off_[wi] || held_[wi] ||
            glm::dot(up,gn_[wi])<.85f) continue;
        const auto normal=level[wi];
        const auto fw=glm::angleAxis(wheel_angle(wi),up)*(-R_[2]);
        const auto along=glm::normalize(fw-normal*glm::dot(fw,normal));
        const auto speed=v_at(gp_[wi]);
        const float rolling=glm::dot(speed,along);
        if (std::abs(rolling)<.25f && old.height==0) continue;
        if (std::abs(rolling)<std::abs(glm::dot(speed,glm::cross(normal,along)))) continue;
        auto toward=rolling<0 ? -along:along;
        const bool dropping=ghad_[wi] && glm::dot((gorg_-org_)+gwas_[wi]-gp_[wi],normal)>.02f;
        if (dropping || (old.height>0 && glm::dot(old.toward,toward)<0)) toward=-toward;
        kerb_[wi]=Kerb::find(flat[wi],normal,toward,rolling_radius(wi),std::min(.55f,dt*std::abs(rolling)),
            [&](glm::vec3 p,glm::vec3 dir,float len,float& t,glm::vec3& n) {
                return world.ray(org_+p,dir,len,t,n);
            });
    }
    for (int wi = 0; wi < 4; ++wi) { ghad_[wi] = ghit_[wi]; gwas_[wi] = gp_[wi]; gnwas_[wi] = gn_[wi]; }
    gorg_ = org_;
    // what the body touches, once a step: each held on the three points nearest it
    touch_now_.clear();
    raw_.clear();
    world.collide(*this, raw_);
    cc_.clear();
    // (the other cars of finite mass this step: their centres relative to the origin; what they hold at the start - crashes round 4)
    oc_.resize(others_.size());
    auto& ov0 = start.linear;
    auto& ow0 = start.angular;
    ov0.resize(others_.size());
    ow0.resize(others_.size());
    for (size_t o = 0; o < others_.size(); ++o) { oc_[o] = others_[o].com - org_; ov0[o] = others_[o].v; ow0[o] = others_[o].w; }
    for (float& d : dig_) d = std::max(0.0f, d - dt / kDigFade);      // (the digging in fades: body_grip_mu)
    for (const Contact& c : raw_) {
        if (!finite3(c.p) || !finite3(c.q) || !finite3(c.n) || glm::dot(c.n,c.n)<1.e-8f) continue;
        CContact k{};
        float best[3] = { 1e30f, 1e30f, 1e30f };
        int bi[3] = { 0, 0, 0 };
        for (size_t i = 0; i < ns_; ++i) {
            const float dd = glm::distance2(x_[i], c.p - org_);
            if (dd >= best[2]) continue;
            int j = 2;
            while (j > 0 && dd < best[j - 1]) { best[j] = best[j - 1]; bi[j] = bi[j - 1]; --j; }
            best[j] = dd; bi[j] = int(i);
        }
        float ws = 0.0f;
        for (int j = 0; j < 3; ++j) { k.node[j] = uint8_t(bi[j]); k.w[j] = 1.0f / (std::sqrt(best[j]) + 0.05f); ws += k.w[j]; }
        for (int j = 0; j < 3; ++j) { k.w[j] /= ws; k.off[j] = glm::transpose(R_) * (c.p - org_ - x_[k.node[j]]); }
        k.q = c.q - org_; k.n = glm::normalize(c.n); k.mu = c.friction;
        k.post=c.post;
        k.material=c.material;
        k.load=c.load;
        // (2026-12-04, VIBE_CAR_SHOVE=0 off) ANOTHER CAR SHOVES, IT DOES NOT LIFT: the up-and-down part of a
        //  car-to-car contact is a quarter of what the boxes say - a bonnet's slope or a wheel arch launched
        //  the car that met it. A STANDING FACE of the world (a wall, a rock's side) is slid along: its
        //  friction is 0.25 at most - at the ground's 0.5 a car that grazed a wall at 30 degrees lost half
        //  its speed along it and was turned into it.
        // (crashes round 4: a car of finite mass - its point of contact moves with it; the closing is against ITS point's speed)
        glm::vec3 vo(0.0f);
        if (c.other != 0) for (size_t o = 0; o < others_.size(); ++o) if (others_[o].key == c.other) {
            k.dyn = int(o);
            const float cy = std::cos(-others_[o].yaw), sy = std::sin(-others_[o].yaw);
            const glm::vec3 r = k.q - oc_[o];
            k.rq = glm::vec3(cy * r.x + sy * r.z, r.y, -sy * r.x + cy * r.z);      // (into its own yaw: rotated back by it)
            vo = others_[o].v + glm::cross(glm::vec3(0.0f, others_[o].w, 0.0f), glm::vec3(r.x, 0.0f, r.z));
            if (glm::dot(others_[o].axis, others_[o].axis) < 0.5f) {      // (the crash's way: set at the first touch)
                const glm::vec3 rel = v_cm_ - others_[o].v;
                const glm::vec3 rh(rel.x, 0.0f, rel.z);
                if (glm::dot(rh, rh) > 1.0f) others_[o].axis = glm::normalize(rh);
            }
            break;
        }
        // (round 4: a real crash is not flattened - a nose that rides up a bonnet or a boot lifts and pitches the car; a
        //  touch under 3 m/s still is: a bonnet's slope must not launch a car that brushes it)
        const float closing0 = -glm::dot(v_at(c.p - org_) - vo, glm::normalize(c.n));
        if (shove_) {
            if (c.other != 0 && std::abs(k.n.y) < 0.9f && (k.dyn < 0 || closing0 < 3.0f)) { k.n.y *= 0.25f; k.n = glm::normalize(k.n); }
            if (c.other == 0 && std::abs(k.n.y) < 0.5f) k.mu = std::min(k.mu, 0.25f);
        }
        if (k.dyn >= 0) k.mu = std::max(k.mu, 0.45f);      // (crushed metal into crushed metal hooks: car_crash::friction_at's knock)
         k.other = c.other; k.ground = c.ground; k.touching = c.depth > -0.03f;
        const glm::vec3 v = v_at(c.p - org_) - vo;
        const float closing = -glm::dot(v, k.n);
        const float slide=glm::length(v+k.n*closing);
        // A panel running along a wall has less bite than a corner
        // digging into it. Preserve the normal reaction and the grip
        // of a square hit, a low-speed rub or a tyre tripping on a kerb.
        if (shove_ && !c.other && std::abs(k.n.y)<.5f && slide>2.f) {
            const float skim=glm::smoothstep(2.f,6.f,slide/std::max(1.f,std::abs(closing)));
            const float sliding=c.post>=0 ? .38f*k.mu : car_response::friction(slide,0,false);
            k.mu=glm::mix(k.mu,std::min(k.mu,sliding),skim);
        }
        // THE BODY'S OWN GRIP (2026-12-07, cage_car.h body_grip_mu): on the ground (not a standing face) the
        // surface's, less on a panel lying flat, more where the point struck hard (it digs in and levers the car
        // over it). Before: the tyres' surface share x the ground's 0.5 everywhere (car_body_grip 0).
        if (k.ground && k.n.y >= 0.5f) {
            const float g = 0.25f * (surf_grip_[0] + surf_grip_[1] + surf_grip_[2] + surf_grip_[3]);
            const float s = body_grip();
            const float old_mu = k.mu * g;
            if (s > 0.0f) {
                const float skid=car_landing::skid_share(glm::dot(k.n,R_[1]),closing,slide);
                // A predicted contact must not prime the next real impact.
                // Sliding on the floor does not leave a corner dug in either.
                if (k.touching && closing > 2.0f) {
                    const float bite=(1.f-skid)*std::min(1.f,(closing-2.f)/6.f);
                    for (int j = 0; j < 3; ++j) dig_[k.node[j]] = std::max(dig_[k.node[j]],bite);
                }
                float dig = 0.0f;
                for (int j = 0; j < 3; ++j) dig += k.w[j] * dig_[k.node[j]];
                const float sq = std::max({ std::abs(glm::dot(k.n, R_[0])), std::abs(glm::dot(k.n, R_[1])), std::abs(glm::dot(k.n, R_[2])) });
                const float flat = std::clamp((sq - 0.9f) / 0.08f, 0.0f, 1.0f);      // (square on a face within ~12 deg)
                k.mu = body_grip_mu(g, flat, dig, old_mu, s);
                // Retain the surface and grip setting. Only sliding friction
                // changes, never the impulse supporting the car.
                if (skid>0.f) {
                    const float glide=.58f*body_grip_mu(g,1.f,0.f,old_mu,1.f);
                    k.mu=glm::mix(k.mu,std::min(k.mu,glide),skid*std::min(1.f,s));
                }
            } else k.mu = old_mu;
            k.body_mu = true;
        }
        Hit h; h.point = c.p; h.normal = -k.n; h.closing = closing; h.slide = slide; h.fresh = closing > 1.0f;
        {   // (a blow only where the body did not touch last step: a car that lies against something, or
            //  rocks in a wedge, is not dented again and again by its own contact - the damage bent the cage
            //  at every step of such a contact before)
            const glm::vec3 lp = glm::transpose(R_) * (c.p - org_ - c_);
            // The end of a wall can hit the same corner sliding along
            // its side. A new face or a different car is a separate blow.
            const auto ln=glm::transpose(R_)*k.n;
            if (h.fresh) for (const auto& q:prev_touch_) {
                if (q.other==c.other && glm::dot(q.normal,ln)>.6f &&
                    glm::distance2(q.point,lp)<.35f*.35f) { h.fresh=false; break; }
            }
            // (2026-12-05 review: only a real touch is held. A contact found ahead - the world's speculative
            //  contacts reach 0.6 m at speed - held the spot too, so the real blow a step later came "not
            //  fresh" and the damage fell back on "known by the speed it lost".)
            if (k.touching) touch_now_.push_back({lp,ln,c.other});
        } h.other = c.other; h.material = c.material;
        if (k.touching) {
            record_hit(h);
            if (h.fresh && closing>2.5f) blow_t_=.3f;
        } else if (h.fresh && !c.other && std::abs(k.n.y)<.5f) {
            // A standing face can take most of the approach speed before
            // the next collision query. Wait for the first actual load.
            k.pending_closing=closing;
            k.pending_slide=slide;
        }
        cc_.push_back(k);
    }
    prev_touch_.swap(touch_now_);
    // Thin walls can pass through a short bumper box as it folds.
    // While the front or rear still touches, let the rails progressively
    // take over. Measure intrusion from the undeformed end rather than
    // the currently deepest overlapping box (which can switch faces).
    const CContact* wall=nullptr;
    float intrusion=0;
    for (const auto& k:cc_) {
        if (!k.touching || k.ground || k.other || k.post!=0.f || std::abs(k.n.y)>.25f ||
            std::abs(glm::dot(R_[2],k.n))<.85f || glm::dot(c_-k.q,k.n)<=0) continue;
        const auto axis=glm::transpose(R_)*k.n;
        const float gap=glm::dot(c_-k.q,k.n);
        for (size_t i=0;i<ns_;++i) {
            const float depth=glm::dot(c0_-x0_[i],axis)-gap;
            if (depth>intrusion) { intrusion=depth; wall=&k; }
        }
    }
    if (wall && intrusion>.16f*zone_end_) {
        // One normal impulse per face, shared across the loaded width.
        // The moment arm turns an offset hit. Never reverse closing speed
        // or apply a second friction impulse along the parapet.
        const auto n=wall->n;
        const auto tangent=glm::normalize(glm::cross(glm::vec3(0,1,0),n));
        float lo=0,hi=0;
        for (const auto& k:cc_) {
            if (!k.touching || k.ground || k.other || k.post!=0.f ||
                glm::dot(k.n,n)<.98f || std::abs(glm::dot(k.q-wall->q,n))>.08f) continue;
            const float t=glm::dot(k.q-wall->q,tangent);
            lo=std::min(lo,t);
            hi=std::max(hi,t);
        }
        const auto at=wall->q+.5f*(lo+hi)*tangent;
        const auto arm=glm::cross(at-c_,n);
        const float closing=-glm::dot(v_at(at),n);
        if (closing>0) {
            const float left=std::max(.001f,.65f*zone_end_-intrusion);
            const float share=glm::smoothstep(.16f,.42f,intrusion/zone_end_);
            const float dv=closing*share*std::min(1.f,2.f*dt*closing/left);
            const float inverse=1.f/M_+glm::dot(arm,Iinv_*arm);
            impulse((dv/inverse)*n,org_+at);
        }
    }
    // (round 4: each contact on a car of finite mass carries its share of that car's crush load - OtherBody)
    for (size_t o = 0; o < others_.size(); ++o) {
        int cnt = 0, live = 0;
        for (const CContact& k : cc_) if (k.dyn == int(o)) { ++cnt; if (k.touching) ++live; }
        if (!cnt) continue;
        OtherBody& B = others_[o];
        B.cnt = std::max(live, 1);      // (round 7: the crush force shared by the contacts that touch - shared by all found, the ones only ahead took their part of it into nothing: a 124 km/h head-on met a quarter of its crush force for 50 ms)
        for (CContact& k : cc_) {
            if (k.dyn != int(o)) continue;
            const bool end = std::abs(k.rq.z) > B.half_l - 0.5f;
            if (!B.zoned) {      // (round 6: the two zones, at the first touch - its end or its door; the cage's nose, tail or side by the crash's way in its frame)
                B.zoned = true;
                const glm::vec3 ax = glm::dot(B.axis, B.axis) > 0.5f ? B.axis : glm::normalize(glm::vec3(k.n.x, 0.0f, k.n.z) * -1.0f + glm::vec3(1e-6f));
                // rq is in the initial WORLD axes. A rotated car's tail need not be along world Z.
                const glm::vec3 back = B.axis_of(B.back0);
                const float along = glm::dot(ax, R_[2]);
                const float face = -glm::dot(ax, back);
                const bool tail = face > 0.7f && glm::dot(other_q(k) - oc_[o], back) > 0.5f * B.half_l;
                B.zb = std::abs(face) > 0.7f ? crumple::end_zone(B.mass, 2.0f * B.half_l) : crumple::side_zone(B.mass);
                if (tail) B.zb.stiff = crumple::kTailStiff;
                if (B.zone_m > 0.0f) B.zb.length = B.zone_m;
                B.za = std::abs(along) > 0.6f ? crumple::Zone{ M_, zone_end_, along > 0.0f ? crumple::kTailStiff : 1.0f } : crumple::side_zone(M_);
                B.rear_load = tail && along < -0.7f && std::abs(c_.y - oc_[o].y) < 0.6f;
            }
            k.cap = B.crush_g * (end ? 1.0f : 2.2f) * 9.81f * B.mass / float(cnt);      // (round 4/5's rule: kept for the record; round 6's force is crumple::series_force in the substep)
            k.budget = B.zb.length;
            k.nd = k.n;
        }
    }
    // (round 6: A STRUCK CAR SLIDING SIDEWAYS INTO A KERB TRIPS - its wheels on the side it slides to are stopped by the step, the
    //  body goes on over them: car_tilt::kerb_trip. The ground is asked under its leading wheel line and a little beyond, once a step)
    for (size_t o = 0; o < others_.size(); ++o) {
        OtherBody& B = others_[o];
        if (B.tilt.lying) continue;
        const glm::vec3 ax = B.axis_of(B.right0), az = B.axis_of(B.back0);
        const float vl = glm::dot(B.v, ax);
        if (B.tripped) {      // (round 7: its wheels held at the kerb - what still pushes it across goes into the roll about them, step by step)
            if (vl * B.trip_dir > 0.5f && std::abs(B.tilt.roll) < 0.5f) {      // (until its wheels on that side are off the ground: then it goes over by what it has)
                const float w0 = B.tilt.wr; B.v += ax * (car_tilt::kerb_trip(B.tilt, B.tcar, vl, 0.5f) - vl); B.roll_kerb += B.tilt.wr - w0; }
            continue;
        }
        if (std::abs(vl) < car_tilt::kKerbSpeed) continue;
        const float sd = vl > 0.0f ? 1.0f : -1.0f;
        const glm::vec3 base = oc_[o] + org_ - glm::vec3(0.0f, B.tcar.com_h, 0.0f);
        float step_up = 0.0f;
        for (float zz : { -B.tcar.half_wb, B.tcar.half_wb }) {
            const glm::vec3 foot = base + ax * (sd * B.tcar.half_track) + az * zz, ahead = foot + ax * (sd * 0.3f);
            float t0 = 0.0f, t1 = 0.0f; glm::vec3 n0, n1;
            if (world.ray(foot + glm::vec3(0.0f, 0.6f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f), 1.2f, t0, n0) && world.ray(ahead + glm::vec3(0.0f, 0.6f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f), 1.2f, t1, n1))
                step_up = std::max(step_up, t0 - t1);
        }
        if (step_up > car_tilt::kKerbStep) { const float w0 = B.tilt.wr; B.v += ax * (car_tilt::kerb_trip(B.tilt, B.tcar, vl) - vl); B.tripped = true; B.trip_dir = vl > 0.0f ? 1.0f : -1.0f; B.roll_kerb += B.tilt.wr - w0; }
    }
}

void Car::finish_step(float dt, const StepStart& start) {
    const auto& ov0 = start.linear;
    const auto& ow0 = start.angular;
    for (size_t o = 0; o < others_.size(); ++o) {      // (what each other car was given this step: summed until taken)
        OtherBody& B = others_[o];
        B.com = oc_[o] + org_;
        OtherPush* P = nullptr;
        for (OtherPush& p : pushes_) if (p.key == B.key) P = &p;
        if (!P) { pushes_.push_back(OtherPush{}); P = &pushes_.back(); P->key = B.key; }
        P->dv += B.v - ov0[o]; P->dw += B.w - ow0[o];
        P->com = B.com; P->yaw = B.yaw;
        P->peak = std::max(P->peak, glm::length(B.v - ov0[o]));
        P->contacts = 0; for (const CContact& k : cc_) if (k.dyn == int(o)) ++P->contacts;
        P->crushed = B.crushed; P->unload = B.unload;
        P->tilt = B.tilt;
        P->crush_a = B.pc.a; P->crush_b = B.pc.b; P->overlap = std::max(P->overlap, B.overlap); P->fp0 = B.fp0; P->fp1 = B.fp1; P->roll_contact = B.roll_contact; P->roll_trip = B.roll_trip; P->roll_kerb = B.roll_kerb;
        {   // (round 6: where the contact on it is, and its way into it)
            glm::vec3 a(0.0f), n(0.0f); int c = 0;
            for (const CContact& k : cc_) if (k.dyn == int(o)) { a += other_q(k); n -= k.n; ++c; }
            if (c > 0 && glm::dot(n, n) > 1e-6f) { P->at = a / float(c) + org_; P->n_in = glm::normalize(n); }
        }
    }
    frame();
    if (bent_) update_hardpoints();
    // the wheels as drawn
    if (rack_.active) steer_=-std::clamp(rack_.position+rack_.bias,-1.f,1.f)*P_.d.max_steer;
    const glm::vec3 up2 = R_[1];
    for (int wi = 0; wi < 4; ++wi) {
        const glm::vec3 a = mount_of(wi);
        Wheel& W = wheel_[wi];
        W.spin = wspin_[wi];
        glm::mat4 m = glm::translate(glm::mat4(1.0f), org_ + a - up2 * W.len) * glm::mat4(R_);
        m=m*glm::rotate(glm::mat4(1),wheel_angle(wi),glm::vec3(0,1,0));
        const float fold=corner_[wi].fold_angle(P_.d.wheel_pos[wi].x);
        m=m*glm::rotate(glm::mat4(1),-hub_[wi].camber+fold,glm::vec3(0,0,1));
        W.xf=Runout::pose(m,W.roll,corner_[wi].rim);
    }
    compute_flex();
    // a car that stands still with nobody at the controls goes to sleep (costs nothing)
    const bool all_down = (wheel_[0].contact || off_[0]) && (wheel_[1].contact || off_[1]) && (wheel_[2].contact || off_[2]) && (wheel_[3].contact || off_[3]);
    if (glm::length(v_cm_) < 0.05f && glm::length(w_) < 0.05f && std::abs(fwd_) < 0.01f && all_down) still_t_ += dt; else still_t_ = 0.0f;
    if (still_t_ > 1.5f) { asleep_ = true; for (auto& v : v_) v = glm::vec3(0.0f); v_cm_ = w_ = glm::vec3(0.0f); for (float& s : wspin_) s = 0.0f; for (auto& W : wheel_) W.spin = 0.0f; }      // (the wheels' spin as reported too: a sleeping car showed its last spin for ever - tyre smoke and marks from a car standing still)
    // never anything not finite: put back on its frame as built
    blow_t_ = std::max(0.0f, blow_t_ - dt);
    if (!finite()) { teleport(good_); ++resets_; }
    else good_ = pose();
}

static const float kRamp = [] { const char* e = std::getenv("VIBE_CRASH_RAMP"); return e ? float(std::atof(e)) : 0.6f; }();      // VIBE_CRASH_RAMP=<x>: how steep the ramp of crushed metal gets (tan of its angle; 0 none) - crashes round 4; round 6: 0.6 (31 degrees) the default, 1 before - the crush lasts longer now and a high nose climbed right on to a low car

// (round 7: a car's front structure reaches kStructOver over its centre of mass - about its bonnet line; a high nose meeting it rides up
//  kStructRide (tan) at most.)
static constexpr float kStructOver = 0.30f, kStructRide = 0.12f;
// (round 7: WHERE A CRASH'S LOAD GOES IN, for its moments on the struck car: through its stiff structure - bumper beam, rails, sill, floor -,
//  low; its upper panels and glass carry little. A contact high on its door or bonnet tipped it as if the whole load went in there: a
//  60 km/h side hit rolled a car on flat ground at 9 rad/s from the contact alone (the [crash7] roll log), a head-on pitched it 25
//  degrees. The arm's height is held between its sill (0.3 m over the ground) and 0.15 m over its centre of mass.)
static glm::vec3 load_arm(glm::vec3 r, const OtherBody& B) {
    const float sill=0.3f-B.tcar.com_h;
    r.y=std::clamp(r.y,sill,0.15f);
    // Deep frontal crush transfers the load from the upper panels into
    // the lower rails. The same impulse now gives more nose-down pitch.
    if (!B.unload && B.crushed>.55f) {
        const auto back=B.axis_of(B.back0);
        const float frontal=glm::dot(B.axis,back);
        if (frontal>.83f && glm::dot(r,back)<-.4f*B.half_l) {
            const float transfer=glm::smoothstep(.55f,1.05f,B.crushed) *
                                 glm::smoothstep(.83f,.98f,frontal);
            r.y=glm::mix(r.y,sill,transfer);
        }
    }
    return r;
}

glm::vec3 Car::other_q(const CContact& c) const {
    const OtherBody& B = others_[size_t(c.dyn)];
    const float cy = std::cos(B.yaw), sy = std::sin(B.yaw);
    return oc_[size_t(c.dyn)] + glm::vec3(cy * c.rq.x + sy * c.rq.z, c.rq.y, -sy * c.rq.x + cy * c.rq.z);
}


// ROUND 8 (2026-12-15; docs/ARCHITECTURE.md "Crashes round 8"): THE CRUSH IS REAL AND NOTHING PASSES IT. Called every substep after the
// contacts, before the velocities are taken from the positions.
//  - The cage's own share of the pair's crush (OtherBody::da, from crumple::series_add) is put into its nodes: the ones facing the other
//    car (along the crash's way, within 1.1 m across of where the two touch) beyond a plane that moves in by that share - flattened onto
//    it, xp with them (no speed made), their beams taking the new lengths. So the cage's drawn shape (take_bent) IS its physical crush.
//  - THE HARD CONTACT: every shell node against the other car's box - its crushed face (the one facing the striker) moved in by ITS
//    crush pc.b, every other face where it is -, and the crushed face's corners against the cage's box; whatever is in is pushed out at
//    once along the face it is least deep behind, split by the two masses on the ground plan (the other takes no vertical: a push up
//    lifts the cage alone). No cap: what the zones could not take goes into the two bodies' motion - never into overlap.
// (the whole face that met the other car: the hard contact allows its crush on the other's WHOLE face, so the drawn crush must be as wide -
//  1.1 m across of the touch left the low roadster's corners whole and the drawn cars 0.4 m in each other while the physics had none)
static constexpr float kCrushReach = 3.0f;      // (round 8; round 9: the footprint instead - kTaper)
static constexpr float kTaper = 0.3f;           // (round 9: beyond the footprint the crush runs out over this, m)
static constexpr float kFlat = 0.15f;            // (round 9: the footprint's crush is whole this far beyond its edge)
static constexpr bool kFaceSamples = false;      // (round 9: points across the front face between its corners, held too - tried: they pushed the corner nodes 1.2 m in and lost momentum (a 30 km/h head-on 25 %); off)
void Car::crush_and_hold(float h, std::vector<glm::vec3>& xp) {
    (void)h;
    if (others_.empty()) return;
    static const bool off = [] { const char* e = std::getenv("VIBE_CRASH_SOFT"); return e && e[0] == '1'; }();      // VIBE_CRASH_SOFT=1: no hard contact and no crush in the nodes - round 7's crumple contact alone (the overlap still measured)
    for (size_t o = 0; o < others_.size(); ++o) {
        OtherBody& B = others_[o];
        if (glm::dot(B.axis, B.axis) < 0.5f) { B.da = 0.0f; continue; }
        const glm::vec3 ax = B.axis_of(B.right0), az = B.axis_of(B.back0);
        const glm::vec3 up(0.0f, 1.0f, 0.0f);
        // (where the two touch: the contacts on it)
        glm::vec3 cent(0.0f); int nc = 0;
        for (const CContact& k : cc_) if (k.dyn == int(o)) { cent += other_q(k); ++nc; }
        // -- ROUND 9: THE CRUSH FOLLOWS THE CONTACT. Across the face (t, level, square to the crash's way) the two cars overlap only over
        //    [u0, u1] - the footprint: there each car is crushed by its whole share, beyond it the crush tapers to nothing over kTaper (the
        //    metal pulled along, the bumper beam bending between its mounts), and the far side stays as built. Round 8 crushed the whole
        //    face, also where nothing struck it.
        const glm::vec3 n = glm::normalize(glm::vec3(B.axis.x, 0.0f, B.axis.z)), t(-n.z, 0.0f, n.x);
        float cmin = 1e9f, cmax = -1e9f;
        for (size_t i = 0; i < ns_; ++i) { const float u = glm::dot(x_[i], t); cmin = std::min(cmin, u); cmax = std::max(cmax, u); }
        const float pu = glm::dot(oc_[o], t), ph = std::abs(B.half_w * glm::dot(ax, t)) + std::abs(B.half_l * glm::dot(az, t));
        const float u0 = std::max(cmin, pu - ph), u1 = std::min(cmax, pu + ph);
        auto fu = [&](float u) { if (u1 <= u0) return 0.0f; const float d = u < u0 ? u0 - u : (u > u1 ? u - u1 : 0.0f); return std::clamp(1.0f - (d - kFlat) / kTaper, 0.0f, 1.0f); };      // (whole over the footprint and kFlat beyond it - a corner that sticks out a hand's width past the other car is crushed with it: the cage has corners only, the face is straight between them), then tapering
        if (u1 > u0) { B.fp0 = oc_[o] + t * (u0 - pu) + org_; B.fp1 = oc_[o] + t * (u1 - pu) + org_; }
        if (!off && B.da > 1e-6f && B.pc.a > 1e-4f && nc > 0 && u1 > u0) {      // (only while it is crushed further - where it is struck NOW: turning after the blow, the footprint swept the whole face)
            // (the cage as built, where it stands now: its face along n - the crush is counted from it, per point by its place across)
            // (as round 8: from the front as it is now, by this substep's share - counted from the face as built, the fitted frame moved with the crush and the zone came out half as deep and twice as hard)
            float face = -1e9f;
            for (size_t i = 0; i < ns_; ++i) face = std::max(face, glm::dot(x_[i], n));
            bool moved = false;
            for (size_t i = 0; i < ns_; ++i) {
                const float lim = face - B.da * fu(glm::dot(x_[i], t));
                const float pr = glm::dot(x_[i], n);
                if (pr <= lim) continue;
                const glm::vec3 d = n * (pr - lim);
                x_[i] -= d; xp[i] -= d; moved = true;
                over_[i] += glm::length(d);
            }
            if (moved) {
                for (size_t b = 0; b < rest_.size(); ++b) rest_[b] = std::clamp(glm::distance(x_[P_.beams[b].first], x_[P_.beams[b].second]), 0.5f * rest0_[b], 1.5f * rest0_[b]);
                if (!core_w_.empty()) solve_core();
                mark_bent();
            }
        }
        B.da = 0.0f;
        // -- the hard contact
        const glm::vec3 nfc = -glm::normalize(glm::vec3(B.axis.x, 0.0f, B.axis.z));      // (its crushed face's outward way: toward the striker)
        // its faces: outward normal, half size along it
        const glm::vec3 fn[5] = { ax, -ax, az, -az, up };
        const float fh[5] = { B.half_w, B.half_w, B.half_l, B.half_l, 0.0f };
        int crushed_face = 0; float best = -2.0f;
        for (int f = 0; f < 4; ++f) if (glm::dot(fn[f], nfc) > best) { best = glm::dot(fn[f], nfc); crushed_face = f; }
        const float allow = B.pc.b;
        const float ground = oc_[o].y - B.tcar.com_h;
        float worst = 0.0f;
        for (int it = 0; it < 4; ++it) {      // (three passes that push out, a fourth that only measures what is left)
            const bool apply = !off && it < 3;      // (VIBE_CRASH_SOFT: measured, not held)
            worst = 0.0f;
            // (the points held: every shell node, and - round 9 - points ACROSS its front face between its front corners: the face between
            //  two corners is a straight line in the drawn car too, and in an offset hit the other's corner met it there, between the nodes)
            struct Pt { size_t a, b; float s; };
            static thread_local std::vector<Pt> pts;
            pts.clear();
            for (size_t i = 0; i < ns_; ++i) pts.push_back({ i, i, 0.0f });
            if (kFaceSamples) {
                // (its front corners: on each side across, the two points furthest along the crash's way - low and high)
                size_t fl[2] = { 0, 0 }, fr[2] = { 0, 0 }; float bl[2] = { -1e9f, -1e9f }, br[2] = { -1e9f, -1e9f };
                const float um = 0.5f * (cmin + cmax);
                for (size_t i = 0; i < ns_; ++i) {
                    const float pr = glm::dot(x_[i], n);
                    size_t* idx = glm::dot(x_[i], t) < um ? fl : fr; float* bb = glm::dot(x_[i], t) < um ? bl : br;
                    if (pr > bb[0]) { bb[1] = bb[0]; idx[1] = idx[0]; bb[0] = pr; idx[0] = i; } else if (pr > bb[1]) { bb[1] = pr; idx[1] = i; }
                }
                for (int k = 0; k < 2; ++k) {
                    const size_t L = x_[fl[0]].y < x_[fl[1]].y ? (k == 0 ? fl[0] : fl[1]) : (k == 0 ? fl[1] : fl[0]);
                    const size_t R = x_[fr[0]].y < x_[fr[1]].y ? (k == 0 ? fr[0] : fr[1]) : (k == 0 ? fr[1] : fr[0]);
                    for (float sv : { 0.2f, 0.4f, 0.6f, 0.8f }) pts.push_back({ L, R, sv });
                }
            }
            // (its crushed face in along its width as the drawn one is: straight between its two corners, each crushed by the footprint)
            const float uL = pu - ph, uR = pu + ph, dL = allow * fu(uL), dR = allow * fu(uR);
            auto allow_at = [&](float u) { return uR > uL ? glm::mix(dL, dR, std::clamp((u - uL) / (uR - uL), 0.0f, 1.0f)) : allow; };
            for (const Pt& P : pts) {
                const glm::vec3 xpnt = glm::mix(x_[P.a], x_[P.b], P.s);
                const glm::vec3 r = xpnt - oc_[o];
                const float ly = xpnt.y - ground;
                const float allow_i = allow_at(glm::dot(xpnt, t));      // (round 9: its crushed face is in only over the footprint, tapering)
                if (ly < B.y_lo || ly > B.y_hi) continue;
                float dmin = 1e9f; int fmin = -1;
                bool inside = true;
                for (int f = 0; f < 5; ++f) {
                    const float d = f < 4 ? fh[f] - glm::dot(r, fn[f]) : B.y_hi - ly;
                    if (d <= 0.0f) { inside = false; break; }
                    const float e = d - (f == crushed_face ? allow_i : 0.0f);
                    if (e <= 0.0f) { inside = false; break; }      // (in the slab its crush took away: free)
                    if (f == 4 && (ly < B.tcar.com_h + kStructOver || (B.rear_load && !B.unload))) continue;
                    if (e < dmin) { dmin = e; fmin = f; }
                }
                if (!inside || fmin < 0) continue;
                worst = std::max(worst, dmin);
                if (!apply) continue;
                B.touch = true;      // (held by the hard contact is touching: the crush goes on - else an offset corner met a wall at 168 g)
                const glm::vec3 nf = fn[fmin];
                const float wa = 1.0f - P.s, wb = P.s;
                const float wn = P.a == P.b ? 1.0f / tied_m(P.a) : wa * wa / tied_m(P.a) + wb * wb / tied_m(P.b);
                float wp = 0.0f; float sm = 0.0f;
                if (fmin < 4) { sm = r.z * nf.x - r.x * nf.z; wp = 1.0f / B.mass + sm * sm / B.inertia; }
                // Split the rear impact impulse. A corner entering the box or a change in the
                // crushed outline can reveal old penetration. Separate it fully,
                // but only cancel the relative motion into this face this substep.
                const glm::vec3 prev = glm::mix(xp[P.a], xp[P.b], P.s);
                const float approach = (glm::dot(B.v, nf) + sm * B.w) * h - glm::dot(xpnt - prev, nf);
                const float lam = dmin / (wn + wp);
                const float impulse = B.rear_load ? std::clamp(approach, 0.0f, dmin) / (wn + wp) : lam;
                auto separate = [&](size_t i, float weight) {
                    tie_add(i, nf * (lam * weight / tied_m(i)), x_);
                    if (impulse < lam) tie_add(i, nf * ((lam - impulse) * weight / tied_m(i)), xp);
                };
                separate(P.a, wa);
                if (P.a != P.b) separate(P.b, wb);
                if (fmin < 4) {
                    const glm::vec3 dc = -nf * (lam / B.mass);
                    const float dyaw = -lam * sm / B.inertia;
                    oc_[o] += dc; B.yaw += dyaw;
                    const float fraction = impulse / lam;
                    B.v += dc * fraction / h;
                    B.w += dyaw * fraction / h;
                }
            }
            // With no penetration this pass moved neither car. Repeating
            // the same face and node tests cannot change the measured gap.
            if (worst == 0.f || !apply) break;
            // (round 8: the other car's crushed face's corners against the cage's own box were tried too - the two passes fought, pushed each
            //  other in turn and pumped speed in: a 60 % offset threw the struck car off at 50 m/s. The cage's points against its box alone.)
        }
        B.overlap = worst;      // (what the measuring pass still found: the hard contact's remainder)
    }
}

void Car::set_others(const std::vector<OtherBody>& o) {
    std::vector<OtherBody> next;
    for (const OtherBody& b : o) {
        if (!(b.mass > 1.0f) || !(b.inertia > 1.0f) || !finite3(b.com) || !finite3(b.v)) continue;
        OtherBody k = b;
        for (const OtherBody& was : others_) if (was.key == b.key) { k = was; k.mass = b.mass; k.inertia = b.inertia; }      // (known: it keeps what this cage gave it)
        next.push_back(k);
    }
    if (!next.empty() && asleep_) wake();
    others_.swap(next);
}

void Car::take_pushes(std::vector<OtherPush>& out) { out.swap(pushes_); pushes_.clear(); }

void Car::substep(float h, int index) {
    const bool first=index==0;
    skin_.advance(h);
    panels_.advance(h);
    const auto& d = P_.d;
    const float fuel=tune_.active ? .745f*std::max(0.f,tune_.fuel):0.f;
    if (std::abs(fuel-fuel_mass_)>.05f || (fuel==0 && fuel_mass_>0)) {
        const float total=std::max(d.mass,100.f)+fuel;
        const float ratio=total/M_;
        for (size_t i=0;i<m_.size();++i) { m_[i]*=ratio; im_[i]=1.f/m_[i]; }
        M_=total; fuel_mass_=fuel;
    }
    frame();
    vibe::fn_part([&] {
    for (int unit=0;unit<2;++unit) {
        const float slack=unit ? gearbox_slack_:engine_slack_;
        if (slack<=0) continue;
        // The remaining mounts carry the motor on a damped spring
        // inside solve_core's travel stop. Return the impulse to the
        // four cradle pickups, including the motor's share of inertia.
        const size_t station=unit ? gearbox_station_:engine_station_;
        const size_t core=ns_+station,base=station*4;
        const auto weights=core_w_[station];
        auto delta=x_[core],rate=v_[core];
        float inv=im_[core];
        for (int k=0;k<4;++k) {
            delta-=weights[k]*x_[base+k];
            rate-=weights[k]*v_[base+k];
            inv+=weights[k]*weights[k]*im_[base+k];
        }
        const float loss=glm::smoothstep(0.f,unit ? .125f:.19f,slack);
        // Broken mounts no longer centre the unit. It still bears on
        // the cradle's travel stops and drags against the loose supports.
        const float freq=54.f*(1.f-loss);
        const float drag=.84f*freq+h*freq*freq+4.f*loss;
        const auto J=(delta*(freq*freq)+rate*drag)*(h/(inv*(1+h*drag)));
        v_[core]-=im_[core]*J;
        for (int k=0;k<4;++k) v_[base+k]+=weights[k]*im_[base+k]*J;
    }
    });
    for (size_t o = 0; o < others_.size(); ++o) { oc_[o] += glm::vec3(others_[o].v.x, 0.0f, others_[o].v.z) * h; others_[o].yaw += others_[o].w * h; }      // (the other cars of finite mass move on: crashes round 4)
    for (OtherBody& B : others_) car_tilt::step(B.tilt, B.tcar, h);      // (crashes round 5: its pitch and roll)
    for (OtherBody& B : others_) {      // (round 5: its tyres scrub its sideways slide and trip it - car_tilt::trip; car_slide's scrub, 8 m/s2)
        const glm::vec3 ax = B.axis_of(B.right0);
        const float vl = glm::dot(B.v, ax);
        const float w0 = B.tilt.wr; B.v += ax * (car_tilt::trip(B.tilt, B.tcar, vl, h, car_tilt::kSlideMu) - vl); B.roll_trip += B.tilt.wr - w0;      // (car_slide's 8 m/s2 - car_tilt::kSlideMu)
    }
    for (OtherBody& B : others_) {      // (loading while the two close along the crash's way, unloading once they no longer do; a new approach loads again)
        if (glm::dot(B.axis, B.axis) < 0.5f) continue;
        const float cl = glm::dot(v_cm_ - B.v, B.axis);
        if (cl < 0.3f) B.unload = true; else if (cl > 2.0f) B.unload = false;
        if (!B.unload && cl > 0.0f && B.touch) { B.crushed += cl * h; const float a0 = B.pc.a; crumple::series_add(B.za, B.zb, B.pc, cl * h); B.da += B.pc.a - a0; }      // (only while they touch: the striker's own dent, morphed into its cage at the blow, opens a gap that is no crush of this one; round 6: shared by the two zones in series)
        B.touch = false;
    }
    const glm::vec3 up = R_[1], fwd_car = -R_[2];
    // ---- the driver: steering (the front wheels about the car's up), the gearbox, the engine
    steer_ = -right_ * d.max_steer;
    const float v_fwd = glm::dot(v_cm_, fwd_car);
    if (fwd_ < -0.05f && v_fwd < 1.0f) gear_ = -1;
    else if (fwd_ > 0.05f && gear_ < 0 && v_fwd > -1.0f) gear_ = 1;
    const int n_gears = d.gears.empty() ? 4 : int(d.gears.size());
    // A pinched selector loses the outboard ratios first. Let the
    // clutch open for the forced change instead of snapping the rpm.
    const float box=std::max(fit_[0].gearbox,glm::smoothstep(.065f,.125f,gearbox_slack_));
    const int available=box>.70f ? 1:box>.38f ? std::max(1,n_gears-2):n_gears;
    if (gear_>available) { gear_=available; shift_t_=0; over_t_=0; }
    const float fd0 = burnout_ ? 0.0f : std::clamp(d.front_drive, 0.0f, 1.0f);
    float link[4], speed[2], capacity[2];
    drive_links(link);
    for (int ax=0;ax<2;++ax) {
        const int l=2*ax, r=l+1;
        capacity[ax]=.5f*(link[l]+link[r]);
        speed[ax]=link[l]==link[r] ? .5f*(wspin_[l]+wspin_[r]) :
            (link[l]*wspin_[l]+link[r]*wspin_[r])/(link[l]+link[r]);
    }
    const float wf=speed[0], wr=speed[1];
    const float connected=fd0*capacity[0]+(1.f-fd0)*capacity[1];
    const bool broken=connected<=0.f;
    const float avg_w=broken ? 0.f:(fd0*capacity[0]*wf+(1.f-fd0)*capacity[1]*wr)/connected;
    const float idle = d.engine_idle_rpm, top = std::max(d.engine_max_rpm, idle + 100.0f);
    float spin_excess=0;
    if (tune_.active && tune_.tc>0 && v_fwd>3 && fwd_>0 && !burnout_) {
        for (int w=0;w<4;++w) if ((w<2 ? fd0:1-fd0)>.01f && link[w]>0 && wheel_[w].contact) {
            // Compare each driven wheel with its own path through a
            // corner. The outside wheel must turn faster even at zero slip.
            const auto forward=glm::angleAxis(wheel_angle(w),up)*fwd_car;
            const float road=std::max(3.f,glm::dot(v_at(mount_of(w)),forward));
            spin_excess=std::max(spin_excess,(wspin_[w]*rolling_radius(w)-road)/road);
        }
    }
    const float cut=std::clamp((spin_excess-.23f+.024f*tune_.tc)*3.f,0.f,.82f);
    tc_cut_+=std::min(1.f,h*(cut>tc_cut_ ? 35.f:8.f))*(cut-tc_cut_);
    const float thr = tune_.active && tune_.fuel==0 ? 0.f:std::abs(fwd_)*(1-tc_cut_);
    // Compare crank speed from the driven wheels with the speed the road
    // would give without slip. Hold an upshift request for a tenth of a second.
    const float wheel_rpm = std::abs(avg_w) * std::abs(ratio_of(gear_)) * d.final_drive * 60.0f / kTwoPi;
    // THE HANDBRAKE LETS THE ENGINE GO (2026-12-05): a driver pulling the handbrake on a car whose rear wheels are
    // driven has the clutch down (an automatic's clutch opens as the driven wheels stop). Before, the engine stayed on the
    // locked rear wheels: the box changed down to first on their stopped spin, and let go the wheels had to spin the
    // engine up in first gear at 60 km/h - a second brake after the handbrake. Now, while the handbrake is pulled on a car
    // whose rear axle is driven (not in a burnout - the throttle against the front brakes), the clutch is out and the gear
    // is held; let go, the clutch comes in over its usual time. VIBE_OLD_HANDBRAKE=1: as before (also the torque, below).
    static const bool old_hand = std::getenv("VIBE_OLD_HANDBRAKE") != nullptr;      // VIBE_OLD_HANDBRAKE=1: the handbrake as before 2026-12-05 (the kind's whole torque, the engine left on the locked rear wheels, the axles held together)
    const bool declutch = broken || (!old_hand && hand_ > 0.5f && !burnout_ && fd0 < 0.99f && capacity[1]>0.f);
    const bool reclutch = !declutch && declutched_;
    float clutch = 1.0f;
    if (reclutch && shift_t_ < 0.0f) shift_t_ = d.shift_time;      // (let go: the clutch comes in as after a change)
    declutched_ = declutch;
    if (declutch) { clutch = 0.0f; over_t_ = 0.0f; }
    else if (shift_t_ >= 0.0f) {
        shift_t_ += h;
        clutch = d.clutch_in(shift_t_);
        if (clutch >= 1.0f) shift_t_ = -1.0f;
    } else if (gear_ >= 1) {
        bool due=false;
        if (gear_<available && fwd_>=0.f && wheel_rpm>d.shift_up_rpm(pedal_)) {
            // Use the same connected shafts as avg_w. A collapsed tyre
            // makes more turns per metre even when it has perfect grip.
            const float turns=.5f*(fd0*(link[0]/scale_[0]+link[1]/scale_[1])+
                (1.f-fd0)*(link[2]/scale_[2]+link[3]/scale_[3]))/connected;
            const float road_w=std::abs(v_fwd)*turns/std::max(d.wheel_radius,.1f);
            due=d.road_asks_up(road_w*ratio_of(gear_)*d.final_drive*60.f/kTwoPi,pedal_);
        }
        // Check the speed throughout the tick, but start the change at its
        // boundary. A tick reported as open must not contain a powered launch.
        if (first && due && over_t_ >= .10f - 1e-6f) {
            ++gear_; shift_t_ = 0.0f; over_t_ = 0.0f; clutch = 0.0f;
        } else if (first && wheel_rpm < d.shift_down_rpm(pedal_) && gear_ > 1) {
            --gear_; shift_t_ = d.shift_time * 0.5f; over_t_ = 0.0f; clutch = d.clutch_in(shift_t_);
        } else over_t_ = due ? over_t_ + h : 0.0f;
    }
    // At closed throttle the automatic clutch opens below idle. A shove
    // can spin the wheels up long before the crank catches up. Use the
    // normal change interval and clutch bite for that rolling start.
    // A pedal request takes up drive immediately for a standing start.
    const float takeup=std::max(.1f,d.shift_time);
    const float pedal_bite=glm::smoothstep(0.f,.10f,thr);
    if (d.electric) idle_coupling_=1.f; // fixed reduction, no slipping clutch at a crawl
    else if (wheel_rpm<=idle) idle_coupling_=pedal_bite;
    else idle_coupling_=std::max(pedal_bite,std::min(1.f,idle_coupling_+h/(1.7f*takeup)));
    if (idle_coupling_<1.f)
        clutch=std::min(clutch,std::max(pedal_bite,d.clutch_in(1.7f*takeup*idle_coupling_)));
    const float ratio = ratio_of(gear_);
    // (below the clutch's bite the engine turns as the pedal says, the clutch slipping)
    const float rpm_e = d.electric ? (declutch ? 0.f : wheel_rpm) :
        (declutch ? idle + thr * 0.42f * (top - idle) : std::max(wheel_rpm, idle + thr * 0.42f * (top - idle)));
    float te = 0.0f;
    if (rpm_e < top && thr > 0.0f) {
        const float fraction = d.electric ? electric_drive::torque(rpm_e/top) : torque_curve(d.torque_peak, rpm_e/top);
        te = fraction * d.engine_torque * thr * clutch;
    }
    float t_axle = te * ratio * d.final_drive;
    telemetry_.fuel_flow=d.electric ? 0.f : .00048f+te*rpm_e*(kTwoPi/60.f)/10200000.f;
    const float overrun=d.electric ? electric_drive::regen(thr,wheel_rpm) : car_response::overrun(thr,wheel_rpm,idle,top);
    const float drag_torque=overrun*d.engine_torque*
                            std::abs(ratio)*d.final_drive*clutch;
    t_axle-=std::copysign(drag_torque,avg_w)*(tune_.active ? tune_.coast:1.f);
    // Report only transmitted torque to the audio and telemetry.
    // Divide out the signed gearing so reverse under power is positive too.
    // At a standing launch te already supplies the clutch torque. Only
    // synchronise the flywheel when picking up a moving driveline.
    const float bite = wheel_rpm>idle ? std::max(0.f, clutch - clutch_) : 0.f;
    clutch_ = clutch;
    const float axle_peak = d.engine_torque * ratio * d.final_drive;
    shaft_load_ = std::abs(axle_peak) > .01f ? (t_axle / axle_peak)*connected : 0.f;
    // The street differential sends drive to the slower wheel and drag
    // to the faster one. Track setups apply the plate impulse below,
    // once the reaction torque from both tyres is known.
    auto bias = [](float fast_over_slow, float lim) { return std::clamp((fast_over_slow - lim) / lim, 0.0f, 1.0f); };
    auto ratio_ws = [](float a, float b) { const float x = std::abs(a), y = std::abs(b); return (std::min(x, y) > 1.0f) ? std::max(x, y) / std::min(x, y) : 1.0f; };
    float fd = fd0;
    if (capacity[0]==1 && capacity[1]==1 && fd0 > 0.01f && fd0 < 0.99f && !d.locked_diff) {
        const float b = bias(ratio_ws(wf, wr), d.lsd_center);
        if ((wf-wr)*t_axle>0) fd = fd0 * (1.0f - b); else fd = fd0 + (1.0f - fd0) * b;
    }
    for (int ax = 0; ax < 2; ++ax) {
        const int l = 2 * ax, r = l + 1;
        const float share = t_axle * (ax == 0 ? fd : 1.0f - fd);
        const float b = d.locked_diff || tune_.active ? 0.0f : bias(ratio_ws(wspin_[l], wspin_[r]),d.lsd_ratio);
        const float transfer=std::copysign(.5f*std::abs(share)*b,wspin_[l]-wspin_[r]);
        drive_[l] = share * .5f - transfer;
        drive_[r] = share * .5f + transfer;
        drive_[l]*=link[l];
        drive_[r]*=link[r];
    }
    // Wheel speed cannot drag a disconnected crank through a gear change.
    // Let the flywheel coast against engine drag until the clutch bites.
    // A held handbrake still allows free revving. Transient wheel overspeed
    // slips at the limiter instead of sending the tach and audio past redline.
    const float drag = .15f*d.engine_torque*std::clamp(rpm_/top,0.f,1.f);
    const float coast = std::max(idle, rpm_ - h*drag*60.f/(kTwoPi*std::max(.05f,d.engine_inertia)));
    if (d.electric) {
        rpm_=std::min(rpm_e,top);
    } else if (broken) {
        // With no road load the crank accelerates on its own inertia.
        // Losing a shaft at speed must not instantly reset the revs.
        const float free_torque=thr*d.engine_torque*torque_curve(d.torque_peak,rpm_/top);
        const float delta=h*(free_torque-drag)*60.f/(kTwoPi*std::max(.05f,d.engine_inertia));
        rpm_=std::clamp(rpm_+delta,idle,top);
    } else {
        const float coupling = declutch ? 1.f : clutch;
        rpm_ = glm::mix(coast, rpm_, coupling);
        rpm_ += (std::min(rpm_e,top)-rpm_)*std::min(1.f,h*20.f)*coupling;
    }
    // ---- the wheels: springs, anti-roll bars, tyres
    float F[4] = { 0, 0, 0, 0 }, len[4], comp[4] = { 0, 0, 0, 0 };
    float stop_stroke[4]{};
    const bool use_brush = brush();
    float rack_moment=0;
    tyre::WheelGrip grip[4]{};
    struct YawBrake {
        glm::vec3 dir{0},arm{0};
        float available=0,speed=0;
    } yaw_brake[4];
    car_response::BrakeSample brake_sample[4]{};
    const auto disc_capacity=[&](int wheel) {
        return (wheel<2 ? 3950.f:3200.f)*std::clamp(d.mass/1450.f,.65f,2.f);
    };
    glm::vec3 mount[4];
    bool on[4] = { false, false, false, false };
    Runout rim[4];
    Kerb::Patch edge[4];
    float pinchWork[4]{},pinchSpeed[4]{};
    for (int wi = 0; wi < 4; ++wi) {
        // Bleed down over several ticks so a blowout never moves the
        // contact patch a full sidewall height in a single substep.
        auto& corner=corner_[wi];
        corner.unload(h);
        // A wheel torn away with a folded upright takes the hose and
        // shaft with it. Losing a rim alone can leave both intact.
        if (off_[wi] && std::max(corner.lower,corner.upper)>.76f)
            corner.failures|=WheelHistory::hose|WheelHistory::shaft;
        corner.hydraulics(h,brake_);
        hub_[wi].step(h,d.suspension_rest-wheel_[wi].len,d.wheel_pos[wi].x<0 ? -1.f:1.f,
                      d.wheel_radius,d.wheel_mass,corner);
        corner.track_shift=hub_[wi].offset;
        if (wi<2 && corner.tie>0) {
            const auto v=v_at(mount_of(wi));
            corner.caster(h,-glm::dot(v,R_[0]),glm::dot(v,fwd_car),
                          wheel_[wi].load/std::max(load0_[wi],1.f));
        }
        const float supported=corner.supported_scale();
        scale_[wi]+=std::clamp(supported-scale_[wi],-1.6f*h,1.6f*h);
        mount[wi] = mount_of(wi);
        len[wi] = maxl_[wi];
        if (!ghit_[wi] || off_[wi]) continue;              // (a wheel that came off: nothing holds that corner up)
        const float den = glm::dot(up, gn_[wi]);
        if (den < 0.25f) continue;
        const float t = glm::dot(mount[wi] - gp_[wi], gn_[wi]) / den;
        const float softness=std::clamp(2.f-corner.pressure,.8f,1.45f);
        const float squash=.007f*std::clamp(wheel_[wi].load/std::max(load0_[wi],1.f)-1.f,-.6f,1.3f)*softness;
        rim[wi]=Runout::sample(wheel_[wi].roll,rolling_radius(wi),corner.rim);
        const auto speed=v_at(mount[wi]);
        const float advance=glm::dot(speed,kerb_[wi].toward);
        edge[wi]=kerb_[wi].roll(mount[wi]-up*t,rolling_radius(wi)-rim[wi].loss,advance*h);
        float l = t - rolling_radius(wi) + rim[wi].loss+corner.spot.loss()+squash-edge[wi].lift/den;
        if (l >= maxl_[wi]) continue;
        const auto reaction=gn_[wi]-edge[wi].slope*kerb_[wi].toward;
        const float rate = glm::dot(speed, reaction) / den+rim[wi].arm*wspin_[wi];
        // (speed-sensitive damping: more of it as the car goes faster - the long-travel kinds do not float on the road)
        const float cw = cw_[wi] * (1.0f + d.damping_speed * std::min(glm::length(v_cm_) / 30.0f, 1.0f));
        // Firmer rebound damps body heave. High piston speeds open the
        // compression valve, so sharp edges do not kick the chassis up.
        const float valve=glm::smoothstep(.8f,3.8f,-rate);
        const float rebound=glm::smoothstep(.04f,.6f,rate);
        const float damper=cw*(1.f+.09f*rebound-.16f*valve)*(1.f-.38f*arms_[wi])*(fit_[wi].rolling ? valve_share(rate):1.f);
        const float spring=tune_.active ? tune_.spring:1.f;
        // A blown damper loses its hydraulic resistance, but the loaded
        // tyre, bushes and seals still dissipate suspension motion. Scale
        // that residual by corner mass and spring rate. Never stiffen a
        // healthy setup or apply a force to an airborne wheel.
        const float loss=std::max(.60f*corner.damper,corner.strut);
        const float passive=loss>0.f ? std::min(damper,.40f*std::sqrt(kw_[wi]*load0_[wi]/grav_)):0.f;
        const float damping=-std::max(damper*(1.f-loss),passive)*rate;
        // A collapsed arm can leave the vehicle riding on the bump stop.
        // On short-travel suspension the tyre can deflect farther than
        // the entire stop stroke. Feeding back last step's load there
        // alternates between a free wheel and a fully compressed stop.
        const float zone=std::max(.33f*d.suspension_travel_up,.01f);
        const float failed=std::max({loss,corner.lower,corner.upper});
        const float compliance=.007f*softness;
        const float geometric=t-rolling_radius(wi)+rim[wi].loss+corner.spot.loss()-edge[wi].lift/den;
        const bool coupled=failed>0.f && geometric-.6f*compliance<minl_[wi]+zone;
        // The elastomer dissipates energy even with the damper torn
        // away. Its resistance grows with penetration. On rebound the
        // stop can unload completely but cannot pull the wheel upward.
        const float bump=std::max(0.f,d.bump_stop)*3.f*load0_[wi];
        const float resistance=coupled ? .8f*failed*std::sqrt(bump*load0_[wi]/(zone*grav_)):0.f;
        const auto reaction_force=[&](float length) {
            const float compression=nat_[wi]-length-.045f*corner.spring;
            float f=kw_[wi]*(1.f-.46f*corner.spring)*(spring*compression+(1.f-spring)*(nat_[wi]-d.suspension_rest))
                +damping;
            f*=1.f-.72f*corner.lower*corner.lower;
            const float k=std::clamp((minl_[wi]+zone-length)/zone,0.f,1.5f);
            f+=std::max(0.f,(bump*k-resistance*rate)*k);
            if (length<minl_[wi]) {
                const float depth=minl_[wi]-length;
                const float engage=coupled ? std::min(depth/compliance,1.f):1.f;
                f+=40.f*kw_[wi]*depth-4.f*cw_[wi]*std::min(rate,0.f)*engage;
            }
            return f;
        };
        if (coupled) {
            // The strut load falls with extension, while the force
            // needed to flatten the tyre increases. Bracket their match
            // between the unloaded and fully squashed tyre radii.
            float lo=geometric-.6f*compliance,hi=geometric+1.3f*compliance;
            for (int j=0;j<10;++j) {
                const float mid=.5f*(lo+hi);
                if (reaction_force(mid)>load0_[wi]*(1.f+(mid-geometric)/compliance)) lo=mid;
                else hi=mid;
            }
            l=.5f*(lo+hi);
            if (l>=maxl_[wi]) continue;
        }
        on[wi]=true;
        len[wi]=std::max(l,minl_[wi]-.05f);
        const float f=reaction_force(l);
        if (l < minl_[wi]) {
            static const auto landing=car_landing::rule_from_env();
            stop_stroke[wi]=car_landing::overload_stroke(landing,-rate*den,wheel_[wi].len,len[wi],minl_[wi]);
        }
        F[wi] = std::clamp(f, 0.0f, 8.0f * load0_[wi]);          // (8 times its weight at most: a wheel pushed far past its stop by a bad landing or being put into the ground does not fire the car up)
        comp[wi] = nat_[wi] - l;
        if (edge[wi].slope>0 && advance>0 && rate<0) {
            // Only dissipative work during the climb can damage the
            // joint. Exclude heave, elastic spring energy and rebound.
            const float climb=std::min(-rate,advance*edge[wi].slope);
            pinchSpeed[wi]=climb*den/glm::length(reaction);
            pinchWork[wi]=climb*h*std::min(F[wi],damping)*
                kerb_[wi].pinch(d.wheel_radius,corner.pressure,pinchSpeed[wi]);
        }
    }
    for (int ax = 0; ax < 2; ++ax) {
        const int l = 2 * ax, r = l + 1;
        if (!on[l] || !on[r]) continue;
        // Either end link coming away unloads the whole anti-roll bar.
        const float disconnected=std::max({arms_[l],arms_[r],corner_[l].lower,corner_[r].lower});
        const float bar=d.antiroll*(ax==0 ? 1.f:P_.antiroll_rear)*(1.f-disconnected);
        // A bar transfers load. It cannot add lift when one side goes light.
        const float k=std::clamp(bar*(comp[l]-comp[r]),-F[l],F[r]);
        F[l] = std::max(0.0f, F[l] + k); F[r] = std::max(0.0f, F[r] - k);
    }
    // With four intact supports the struts feed the rails. As a failed
    // arm or flat drops one side, transfer the support moment to the
    // remaining contact patches. A rail outside that footprint would
    // otherwise lever the chassis back up on every rocking cycle.
    // Measure both axes. Both ends of a whole axle can collapse together.
    const auto [low,high]=std::minmax_element(std::begin(scale_),std::end(scale_));
    const float transfer=glm::smoothstep(.04f,.25f,*high-*low);
    // Even with four full tyres, bent mounts can leave a small permanent
    // pitch. Near rest the road reacts normal to the surface, so that
    // pitch cannot drive the wreck along the road. Gravity is unchanged.
    const float settling=bent_ ? 1.f-glm::smoothstep(.5f,2.f,glm::length(v_cm_)):0.f;
    const float normalShare=std::max(transfer,settling);
    static const bool no_abs = std::getenv("VIBE_CAR_ABS") != nullptr && std::getenv("VIBE_CAR_ABS")[0] == '0';
    const bool abs_on=P_.abs>0 && !no_abs && (!tune_.active || tune_.abs_level>0) && brake_>.01f && !burnout_;
    // Apply this step's impacts before sampling the two diagonal circuits.
    for (int wi=0;wi<4;++wi) {
        if (pinchWork[wi]>0) {
            const auto normal=glm::normalize(gn_[wi]-edge[wi].slope*kerb_[wi].toward);
            corner_[wi].strike(glm::transpose(R_)*normal,pinchWork[wi],pinchSpeed[wi],load0_[wi],d.wheel_radius);
        }
        if (stop_stroke[wi]>0)
            corner_[wi].bottom_out(stop_stroke[wi]*F[wi],load0_[wi],d.suspension_travel_up,d.wheel_radius);
    }
    float service[4];
    for (int i=0;i<4;++i) {
        const auto& c=corner_[i];
        service[i]=off_[i] ? 0.f:(1.f-c.brake)*std::min(c.fluid,corner_[3-i].fluid)*c.brake_factor();
    }
    // A ruptured hose or a hot, damaged brake can pull just like split
    // road grip. Account for the driver's turn and reverse travel.
    float brake_yaw=0,split_braking=0,brake_fault=0;
    if (abs_on && hand_<.01f && d.stability>0 && std::abs(v_fwd)>4.f && tyre::stability_on()) {
        const float road=std::max(std::abs(surf_grip_[0]-surf_grip_[1]),std::abs(surf_grip_[2]-surf_grip_[3]));
        const float hardware=std::max(std::abs(service[0]-service[1]),std::abs(service[2]-service[3]));
        const float active=glm::smoothstep(4.f,10.f,std::abs(v_fwd))*glm::smoothstep(.1f,.6f,brake_);
        brake_fault=glm::smoothstep(.1f,.45f,hardware)*active;
        split_braking=glm::smoothstep(.1f,.45f,road)*active;
    }
    if (split_braking>0.f) {
        const float base=std::max(.8f,std::abs(d.wheel_pos[2].z-d.wheel_pos[0].z));
        const float error=glm::dot(w_,up)-steer_*v_fwd/base;
        brake_yaw=v_fwd>0 ? error:-error;
    }
    vibe::fn_part([&] {
    for (int wi = 0; wi < 4; ++wi) {
        Wheel& W = wheel_[wi];
        W.contact = on[wi]; W.len = len[wi]; W.load = F[wi];
        const float radius=rolling_radius(wi)-rim[wi].loss;
        const float initial_spin=wspin_[wi];
        // the wheel's spin: the drive, the brakes
        // (THE FLYWHEEL: through the clutch the engine's inertia is on the driven wheels, by the square of the
        //  gearing - a low gear spins up slowly and the engine holds the wheels back, as the studied car's
        //  drivetrain trades its energy between the engine and the wheels)
        // The centre differential biases torque, but the crank still
        // follows the fixed axle ratios used by avg_w. Switching its
        // reflected inertia between moving shafts loses momentum.
        const float share_w = (wi < 2 ? fd0 : 1.0f - fd0) * 0.5f * link[wi];
        const float reduction = ratio * d.final_drive;
        const float reflected = std::max(d.engine_inertia, 0.f) * reduction * reduction * share_w;
        const float Iw = wI_ + reflected * clutch;
        // The crank keeps its own momentum when the clutch opens or a shaft
        // breaks. On re-engagement, match just the newly coupled inertia to
        // wheel speed, with a finite clutch torque even on a forced downshift.
        if (bite > 0.f && reflected > 0.f) {
            const float sync = rpm_ * (kTwoPi / 60.f) / reduction;
            const float impulse = reflected * bite * (sync - wspin_[wi]);
            const float limit = 1.5f * std::abs(axle_peak) * share_w * clutch * h;
            wspin_[wi] += std::clamp(impulse, -limit, limit) / Iw;
        }
        Iw_[wi] = Iw;
        // The same lever drives the damper above and returns the
        // normal reaction here. A loaded wheel has to climb out of
        // its dent. The brakes can hold it against that torque.
        wspin_[wi] += (drive_[wi]+F[wi]*rim[wi].arm) / Iw * h;
        const float full_brake=d.brake_torque*tune_.brake_share(wi<2,P_.brake_rear);
        const float request=full_brake*brake_;
        // The airborne path skips the contact sample. A pedal release or
        // disabling ABS must still clear the last cut before braking again.
        if (!abs_on) abs_[wi]=1.f;
        const int opposite=wi^1;
        const float pull=(wi%2 ? -brake_yaw:brake_yaw);
        const bool strong_side=split_braking>0.f && on[wi] && on[opposite] &&
                               surf_grip_[wi]>surf_grip_[opposite]+.1f;
        if (strong_side && pull>.025f && request>0) {
            const float relief=split_braking*glm::smoothstep(.025f,.115f,pull);
            const float balanced=mu_*glm::mix(surf_grip_[opposite],surf_grip_[wi],.45f)*F[wi]*radius;
            abs_[wi]=std::min(abs_[wi],glm::mix(1.f,std::clamp(balanced/request,.05f,1.f),relief));
        }
        const float pressure=abs_[wi]*service[wi];
        float tb=request*pressure;
        if (burnout_) tb = wi < 2 ? d.brake_torque*service[wi] : 0.0f;
        if (!off_[wi]) {
            if (wi >= 2) tb += (old_hand ? d.handbrake_torque : std::min(d.handbrake_torque, hand_max_)) * hand_;
            tb+=corner_[wi].bind_torque(load0_[wi],radius);
        }
        const float brakes=tb,spin_before=wspin_[wi];
        auto& corner=corner_[wi];
        const float arch=std::max(rub_[wi],fit_[wi].arch_rub);
        const float rub=off_[wi] || arch<=0 ? 0.f : corner.arch_torque(arch,load0_[wi],radius,
            (d.suspension_rest-len[wi])/std::max(.01f,d.suspension_travel_up),wheel_angle(wi));
        // A collapsed wheel drags on the shoulder carrying its weight.
        // Keep the reaction separate from braking and from rubbing the arch.
        float tread=1.f,sidewall=0.f,tilt=0.f;
        if (on[wi] && std::max(corner.lower,corner.upper)>.76f) {
            const float cant=corner.fold_angle(d.wheel_pos[wi].x)-hub_[wi].camber;
            const auto axle=Runout::contact_axis(wheel_angle(wi),cant,W.roll,corner.rim,fit_[wi].toe,fit_[wi].camber);
            tilt=-glm::dot(R_*axle,gn_[wi]);
            tread=corner.tread_support(tilt);
            sidewall=.14f*(1.f-tread)*F[wi]*radius;
        }
        tb+=rub+sidewall+.18f*corner.deflation()*F[wi]*radius;
        // THE ROLLING RESISTANCE (2026-12-05): a tyre that rolls loses energy in its flexing rubber - a torque against its
        // spin of Crr x the weight it carries x its radius, with the usual road tyre's Crr (2.5 bar):
        // 0.005 + (0.01 + 0.0095 (v / 100 km/h)^2) / 2.5 - 0.009 at a crawl, 0.013 at 100, 0.024 at 200 km/h. The weight
        // is the real one (the load under 14.2 m/s2 x 9.81 / 14.2, as the grip's). Before, a car on the road met only the
        // air: the saloon went 287 km/h. ON LOOSE GROUND THE SOIL'S DRAG IS THE ROLLING RESISTANCE (the ground rows' `rolling`,
        // surf_drag_: sinking in and pushing the soil, the tyre's own flexing in it), so there it is the soil's alone, never
        // both. The spin, not the ground speed, sets the speed term (the rubber flexes as often as the wheel turns): a rear
        // wheel spinning at 300 km/h on a gravel pad met Crr 0.03 on top of the soil's and the car drifted on the pad where the
        // reference's holds (the comparison bench's gravel lines, 2026-12-05). VIBE_OLD_ROLLING=1: none.
        {
            static const bool old_rolling = std::getenv("VIBE_OLD_ROLLING") != nullptr;      // VIBE_OLD_ROLLING=1: no rolling resistance on the road (as before 2026-12-05)
            if (on[wi] && !old_rolling) {
                const float vk = std::abs(wspin_[wi]) * radius * 3.6f / 100.0f;
                const float crr = (0.005f + (0.01f + 0.0095f * vk * vk) / 2.5f) * (9.81f / grav_);      // (of the load F, under 14.2)
                if (surf_drag_[wi] <= 0.0f) tb += crr * F[wi] * radius;
            }
        }
        if (tb > 0.0f) {
            const float dw = tb * h / Iw;
            wspin_[wi] = std::abs(wspin_[wi]) <= dw ? 0.0f : wspin_[wi] - (wspin_[wi] > 0.0f ? dw : -dw);
        }
        corner_[wi].brake_heat(h,v_fwd,Iw,spin_before,wspin_[wi],tb>0.f ? brakes/tb:0.f,disc_capacity(wi));
        const float travel=rub+sidewall>0.f ? Corner::spin_work(Iw,spin_before,wspin_[wi])/tb:0.f;
        const float rub_work=rub*travel;
        if (sidewall>0.f) corner.contact_rub(sidewall*travel,load0_[wi],d.wheel_pos[wi].x<0 ? -tilt:tilt);
        if (!on[wi]) {
            telemetry_.tyre[wi]={};
            corner.spot.rotate(h,wspin_[wi]);
            corner.surface.drain(h);
            corner_[wi].advance(h,0,load0_[wi],v_fwd,fit_[wi].flat,tune_.active ? tune_.psi/30.f:1.f,0,0,rub_work);
            wspin_[wi] *= 1.0f - std::min(1.0f, 0.3f * h); W.slip = 0.0f; ts_[wi] = tyre::State{}; hold_[wi] = 0.0f; continue; }
        const auto slope=edge[wi].slope*kerb_[wi].toward;
        // Intact joints support small strut deflections. As the body
        // pitches, remove the longitudinal component so a landing cannot
        // drive the car forward.
        const auto along=glm::cross(R_[0],gn_[wi]);
        const float pitch=glm::dot(up,along);
        const float freeRoll=glm::smoothstep(.01f,.04f,std::abs(pitch));
        const auto plane=up-along*(freeRoll*pitch/glm::dot(along,along));
        const auto strut=plane/std::max(.70f,glm::dot(plane,up));
        // When an axle collapses, the road supports the vehicle at the
        // remaining patches. A force along the tilted chassis would push
        // an unpowered wreck sideways even on level ground. Match the
        // load along the strut and leave side force to tyre friction.
        const auto road=gn_[wi]/std::max(.70f,glm::dot(gn_[wi],up));
        const auto support=(glm::mix(strut,road,normalShare)-slope)*(F[wi]*h);
        apply_at(wi,support);
        // the tyre: one grip to spend along and across (the friction circle), as impulses that would
        // stop the contact patch sliding, limited by it - Coulomb's rule, no slip curve to go stiff
        glm::vec3 cp = mount[wi] - up * (len[wi] + radius);
        if (edge[wi].reach>0)
            cp+=kerb_[wi].toward*edge[wi].reach+up*(kerb_[wi].height-edge[wi].lift);
        glm::vec3 v = v_at(cp);
        if (d.tyre_node_speed) {     // (the tyre slips by its own two points' speed - the chassis' flex and all - as the studied car's wheels do)
            const glm::vec3 pn = ww_[wi][0] * x_[size_t(wn_[wi][0])] + ww_[wi][1] * x_[size_t(wn_[wi][1])];
            v = ww_[wi][0] * v_[size_t(wn_[wi][0])] + ww_[wi][1] * v_[size_t(wn_[wi][1])] + glm::cross(w_, cp - pn);
        }
        const glm::vec3 n = edge[wi].reach>0 ? glm::normalize(gn_[wi]-slope):gn_[wi];
        glm::vec3 fw = fwd_car;
        if (wi < 2 || arms_[wi]>0 || fit_[wi].toe!=0 || hub_[wi].steer!=0 || rim[wi].toe!=0) {
            // The common front rack pull is already in the driver's
            // steering command. Resolve the residual toe on each tyre.
            const float common=wi<2 ? .5f*(fit_[0].toe+fit_[1].toe):0.f;
            const float angle=wheel_angle(wi)-(fit_[wi].toe-common)+rim[wi].toe;
            fw=fwd_car*std::cos(angle)+glm::cross(up,fwd_car)*std::sin(angle);
        }
        glm::vec3 fl = fw - n * glm::dot(fw, n);
        fl = glm::length(fl) > 1e-4f ? glm::normalize(fl) : fwd_car;
        const glm::vec3 sd = glm::cross(n, fl);
        const float vl = glm::dot(v, fl), vs = glm::dot(v, sd);
        const glm::vec3 rr = cp - c_;
        const float kl = 1.0f / M_ + glm::dot(fl, glm::cross(Iinv_ * glm::cross(rr, fl), rr));
        const float ks = 1.0f / M_ + glm::dot(sd, glm::cross(Iinv_ * glm::cross(rr, sd), rr));
        const float slip_l = vl - wspin_[wi] * radius;
        float jl = -slip_l / (kl + radius * radius / Iw);
        float js = -vs / ks * 0.85f;
        // THE BRUSH TYRE (2026-12-04; tyre_brush.h; docs/ARCHITECTURE.md "The brush tyre"): a force from the
        // slips, not an impulse that stops the patch - the curve with its peak, the loss of cornering under power
        // and brakes, the aligning torque and the share of the patch that holds all come from the one model.
        // The default tyre, also used by the race entrants.
        glm::vec3 twist(0.0f);
        float roll_j = 0.0f;
        const float wet=fit_[wi].water*(1.f-tune_.dry);
        const float depth=wet*(tune_.active && tune_.compound==2 ? .65f:1.f);
        const float loading=F[wi]/std::max(1.f,load0_[wi]);
        const float film=corner_[wi].contact_grip(h,fit_[wi].loose,depth,vl,wspin_[wi]*radius,vs,loading)
            *air::surface(tune_,wet,corner_[wi].wear);
        const float side=d.wheel_pos[wi].x<0 ? -1.f:1.f;
        const float camber=fit_[wi].camber+hub_[wi].camber+rim[wi].camber;
        const float lean=(tune_.active ? .032f:0.f)-side*(tread<1.f ? tilt:camber)+.018f*side*vs;
        const float condition=film*corner_[wi].traction(lean)*tread;
        if (use_brush) {
            tp_[wi].radius=radius;
            tyre::In ti;
            ti.pressure=corner_[wi].pressure;
            ti.load = F[wi]; ti.v_lon = vl; ti.v_lat = vs; ti.v_roll = wspin_[wi] * radius; ti.dt = h;
            // The camber fit leans toward the right. On a bank measure
            // relative to the contact normal, including the steered axle.
            const float bank=glm::dot(glm::cross(up,fw),n);
            ti.lean=tread<1.f ? tilt : (camber==0.f ? bank : bank*std::cos(camber)+glm::dot(up,n)*std::sin(camber));
            ti.inv_mass_lon = kl + radius * radius / Iw; ti.inv_mass_lat = ks;
            auto surface=tyre::surface_from(surf_grip_[wi],surf_drag_[wi]);
            // Grip loss moves the onset of sliding and the pneumatic
            // trail as well as limiting the final force.
            surface.grip_hold*=condition;
            surface.grip_slide*=condition;
            surface.stiffness*=std::sqrt(std::max(.01f,condition));
            const tyre::Out to = tyre::step(tp_[wi],surface,ts_[wi],ti);
            float fx=to.fx;
            // Reserve side force before the stronger brake pulls the
            // car around. The unloaded rear needs a larger fraction of
            // its grip to match the correcting force at the front.
            if (strong_side && pull>.01f && vl*fx<0.f) {
                const float side_share=(wi<2 ? .55f:.82f)*split_braking*glm::smoothstep(.01f,.095f,pull);
                const float limit=to.grip*std::sqrt(1.f-side_share*side_share);
                fx=std::clamp(fx,-limit,limit);
            }
            jl=fx*h*((burnout_ && wi>=2) ? .55f:1.f);
            js = to.fy * h;
            twist = n * (to.mz * h);
            roll_j = to.f_roll * h;
            hold_[wi] = to.hold;
            grip[wi] = {fx, to.grip, -glm::dot(sd, R_[0]), to.fy};
            if (std::abs(vl)>2.f) {
                // A locked wheel cannot accept another brake command.
                // Keep the driver's demand and ABS pressure reduction.
                const float rolling=wspin_[wi]*radius;
                const float spare=(full_brake-request)*pressure/radius;
                yaw_brake[wi]={vl>0.f ? -fl:fl,rr,spare*glm::smoothstep(.5f,.85f,rolling/vl),
                               std::min(std::abs(rolling),std::abs(vl))};
            }
        }
        if (tread<1.f) {
            // As the wreck rolls on the shoulder, one edge compresses
            // before the other. Let that shift the reaction across the
            // footprint. The moment opposes roll and cannot carry the
            // body past zero roll speed, even at a hard stop.
            const float rate=glm::dot(w_,fl);
            const float arm=.25f*d.wheel_width*(1.f-tread);
            const float roll=arm*F[wi]*h*std::clamp(rate/.10f,-1.f,1.f);
            const float inverse=glm::dot(fl,Iinv_*fl);
            if (inverse>0.f) twist-=fl*std::copysign(std::min(std::abs(roll),.25f*std::abs(rate)/inverse),rate);
        }
        float mu = mu_ * surf_grip_[wi]*condition;
        if (d.load_sensitivity > 0.0f) mu *= std::pow(std::clamp(F[wi] / std::max(load0_[wi], 1.0f), 0.25f, 3.0f), -d.load_sensitivity);
        // (past the grip's peak a sliding tyre holds a little less - up to slide_drop of it, by how fast the
        //  patch slides: 0.6 .. 4 m/s - and gets it back as the slide slows: a slide is caught, not endless)
        const float vsl = std::sqrt(slip_l * slip_l + vs * vs);
        // (2026-12-04: over 0.8 .. 5.5 m/s, was 0.6 .. 4 - the grip goes more gradually as the slide grows)
        static const bool old_drop = std::getenv("VIBE_OLD_SLIDE") != nullptr;
        const float t_drop = old_drop ? std::clamp((vsl - 0.6f) / 3.4f, 0.0f, 1.0f) : std::clamp((vsl - 0.8f) / 4.7f, 0.0f, 1.0f);
        const float maxj = mu * F[wi] * h * (1.0f - d.slide_drop * t_drop * t_drop * (3.0f - 2.0f * t_drop));
        const float lw = (burnout_ && wi >= 2) ? 1.0f / 0.55f : 1.0f;             // (a burnout: the rear tyres bite less along)
        // (the grip is shared along and across - but what a spinning or locked wheel spends along takes
        //  away at most 45 % of what it holds across, as the rigid vehicle's tyre does: full throttle in a
        //  low gear does not turn the car round on a straight road)
        float slide = 0.0f;
        if (use_brush) slide = std::clamp((0.375f - hold_[wi]) / 0.375f, 0.0f, 1.0f);      // (past the peak: under three bristles of eight still hold)
        else {
        const float js_max = maxj * (1.0f - 0.45f * std::clamp(std::abs(jl) * lw / std::max(maxj, 1e-6f) - 0.0f, 0.0f, 1.0f));
        if (std::abs(js) > js_max) { slide = 1.0f - js_max / std::abs(js); js = js > 0.0f ? js_max : -js_max; }
        const float jl_max = std::sqrt(std::max(maxj * maxj - js * js, 0.30f * maxj * maxj)) / lw;
        if (std::abs(jl) > jl_max) { slide = std::max(slide, 1.0f - jl_max / std::abs(jl)); jl = jl > 0.0f ? jl_max : -jl_max; }
        hold_[wi] = 1.0f;
        }
        if (tune_.active) {
            // The gauge follows tyre force in wheel coordinates and
            // excludes rolling resistance and the chassis yaw assist.
            auto& gauge=telemetry_.tyre[wi];
            const float budget=use_brush ? grip[wi].limit*h:maxj;
            const float scale=1.f/std::max(budget,1.e-5f);
            const float blend=std::min(1.f,38.f*h);
            gauge.along+=blend*(jl*scale-gauge.along);
            gauge.across+=blend*(-js*scale-gauge.across);
            gauge.sliding+=blend*(slide-gauge.sliding);
        }
        const float work=std::max(0.f,-jl*slip_l-js*vs);
        auto& tyre=corner_[wi];
        tyre.spot.step(h,wspin_[wi],vl,radius,work,load0_[wi]);
        const float compound=tune_.active ? (tune_.compound==1 ? 1.42f:tune_.compound==2 ? 1.65f-wet:1.f):1.f;
        tyre.advance(h,work*compound,load0_[wi],vl,fit_[wi].flat,tune_.active ? tune_.psi/30.f:1.f,
                     lean,F[wi]/std::max(1.f,load0_[wi]),rub_work);
        if (tyre.pressure<.58f && std::abs(js)>.86f*F[wi]*h && std::abs(vs)>3.f)
            tyre.failures|=WheelHistory::burst;
        if (wi<2) rack_moment+=(1.f-tyre.tie)*(glm::dot(twist,n)/h+.031f*js/h
            +side*(.014f*jl/h+tyre.spot.loss()*F[wi]));
        hub_[wi].lateral=glm::dot(fl*jl+sd*js,R_[0])/h;
        apply_at(wi, fl * jl + sd * js);
        {   // (the tyre's force acts at the ground, not at the points it is put on: the moment of the
            //  difference - what rolls the body in a bend and pitches it under the brakes - over the whole cage)
            const glm::vec3 pn = ww_[wi][0] * x_[size_t(wn_[wi][0])] + ww_[wi][1] * x_[size_t(wn_[wi][1])];
            const glm::vec3 dw = Iinv_ * (glm::cross(cp - pn, fl * jl + sd * js + transfer*support) + twist);
            for (size_t i = 0; i < x_.size(); ++i) v_[i] += glm::cross(dw, x_[i] - c_);
        }
        wspin_[wi] -= jl * radius / Iw;
        wspin_[wi] = std::clamp(wspin_[wi], -400.0f, 400.0f);
        // Use the road speed in this steered wheel's own direction. Hold
        // that reference until the two sides of the axle have coupled.
        if (abs_on && std::abs(vl)>2.f) {
            brake_sample[wi]={initial_spin,radius/vl,request*service[wi]*h/Iw};
        } else abs_[wi]=1.f;
        // the ground's drag (sand, mud, snow)
        if (use_brush) apply_at(wi, fl * roll_j);          // (the brush tyre's own rolling resistance: the same drag, by the load it carries now)
        else if (surf_drag_[wi] > 0.0f && std::abs(vl) > 0.01f)
            apply_at(wi, -fl * ((vl > 0.0f ? 1.0f : -1.0f) * std::min(std::abs(vl) / 1.5f, 1.0f) * surf_drag_[wi] * load0_[wi] * h));
        W.slip = std::max(std::abs(slip_l) / std::max(std::abs(vl), 2.0f), slide * 0.5f);
    }
    });
    // A LOCKED DIFFERENTIAL (VehicleDesc::locked_diff, as the studied car's): the driven wheels' spins are
    // pulled to their average - a wheel in the air does not take all the drive.
    // (2026-12-04: ACROSS EACH DRIVEN AXLE IT IS A SHAFT - the two wheels' spins made one, the faster giving its
    //  momentum to the slower: the reaction torque between them is whatever holds them together, as a locked
    //  differential's is. Pulled together at 60 /s only, the tyres - which set each wheel to its own road speed every
    //  substep - won, and the lock gave no turning moment at all in a bend: no understeer, a tail as free as an open
    //  differential's. Between the axles of a four-wheel drive it stays the pull below. VIBE_OLD_DIFF=1: as before.)
    static const bool old_diff = std::getenv("VIBE_OLD_DIFF") != nullptr;
    steering_nm_+=std::min(1.f,h*64.f)*(std::clamp(rack_moment/15.f,-12.f,12.f)-steering_nm_);
    if (tune_.active && !d.locked_diff) for (int l:{0,2}) {
        const int r=l+1;
        if ((l==0 ? fd0:1-fd0)<.01f || !link[l] || !link[r]) continue;
        const float il=1.f/std::max(Iw_[l],.001f),ir=1.f/std::max(Iw_[r],.001f);
        const float torque=drive_[l]+drive_[r];
        const float j=car_response::diff_impulse(h,wspin_[l]-wspin_[r],il+ir,
            tune_.preload*std::min(link[l],link[r]),tune_.differential,torque,torque*avg_w<0);
        wspin_[l]-=j*il; wspin_[r]+=j*ir;
    }
    if (d.locked_diff && !old_diff) {
        for (int ax = 0; ax < 2; ++ax) {
            const int l = 2 * ax, r = l + 1;
            if ((ax == 0 ? fd0 : 1.0f - fd0) <= 0.01f || link[l]==0 || link[r]==0) continue;
            const float Il = std::max(Iw_[l], 1e-3f), Ir = std::max(Iw_[r], 1e-3f);
            const float w = (Il * wspin_[l] + Ir * wspin_[r]) / (Il + Ir);
            wspin_[l] = wspin_[r] = w;
        }
    }
    // (2026-12-05: not while the handbrake is pulled - as a rally car's handbrake frees its centre coupling: held together,
    //  the locked rear wheels stopped the front ones too, and the handbrake was the full brake, 0.99 g against 0.99)
    if (d.locked_diff && (old_hand || hand_ <= 0.5f)) {
        float sum = 0.0f, n = 0.0f;
        for (int wi = 0; wi < 4; ++wi) if ((wi < 2 ? fd0 : 1.0f - fd0) > 0.01f && link[wi]>0) { sum += wspin_[wi]; n += 1.0f; }
        if (n > 1.0f) for (int wi = 0; wi < 4; ++wi) if ((wi < 2 ? fd0 : 1.0f - fd0) > 0.01f && link[wi]>0) wspin_[wi] += (sum / n - wspin_[wi]) * std::min(1.0f, 60.0f * h);
    }
    // Measure wheel deceleration after the differential. A locked axle
    // can still keep a wheel rolling when the opposite brake has failed.
    const float abs_target=P_.abs_slip*(tune_.active ? 1.36f-.12f*tune_.abs_level:1.f);
    for (int wi=0;wi<4;++wi) {
        const auto& sample=brake_sample[wi];
        if (sample.spin_to_roll!=0) {
            const float slip=car_response::braking_slip(abs_target,wi<2,steer_,use_brush ? ts_[wi].tan_a:0.f);
            abs_[wi]=sample.pressure(abs_[wi],wspin_[wi],slip,h,P_.abs,use_brush && hand_<.01f);
        }
        // The drawn wheel and its next contact use the same material angle.
        auto& roll=wheel_[wi].roll;
        roll-=h*wspin_[wi];
        if (std::abs(roll)>.5f*kTwoPi) roll=std::remainder(roll,kTwoPi);
    }
    // ---- gravity and the air
    // THE WEIGHT ALONG A SLOPE IS THE REAL ONE (2026-12-04, the owner: "make cars better handlable on steep slopes.
    // they dont want to go up"). A car falls at 14.2 m/s2 here (VehicleDesc::gravity: it lands sooner and floats
    // less), and its springs and tyres are sized so that the sag and the grip in m/s2 stay what the numbers say.
    // But on a slope ALL of that fall pulled it back down the hill: 1.45 times what a real car's weight does,
    // against an engine and tyres that are a real car's - a jeep that should climb 45 degrees on grip was done at
    // 36, a rear-driven road car at under 20, and in second gear nothing climbed 24. So, with wheels on the ground,
    // the part of the fall that lies ALONG the ground (under those wheels) is the real 9.81's; the part INTO the
    // ground stays as it was (the springs carry what they were sized for), and in the air it falls as before.
    // VIBE_OLD_SLOPE=1: as before.
    glm::vec3 g(0.0f, -grav_, 0.0f);
    {
        static const bool old_slope = std::getenv("VIBE_OLD_SLOPE") != nullptr;
        glm::vec3 ns(0.0f); int nc = 0;
        for (int wi = 0; wi < 4; ++wi) if (on[wi]) { ns += gn_[wi]; ++nc; }
        if (!old_slope && nc >= 2 && grav_ > 9.81f && glm::dot(ns, ns) > 1e-6f) {
            const glm::vec3 nrm = glm::normalize(ns);
            const glm::vec3 along = g - nrm * glm::dot(g, nrm);
            g -= along * (1.0f - 9.81f / grav_);
        }
    }
    // A SLIDE CAN BE CAUGHT, a little more than before (the same day: "make them a bit easier to control when
    // sliding. just a bit"): while tyres slide, the car's turning about its own up is damped by up to 0.5 a second
    // (all four sliding: a spin winds down a little sooner, the tail comes back a little more willingly).
    {
        static const bool old_slide = std::getenv("VIBE_OLD_SLIDE") != nullptr;
        float sl = 0.0f; int nc = 0;
        for (int wi = 0; wi < 4; ++wi) if (on[wi]) { sl += std::min(wheel_[wi].slip, 1.0f); ++nc; }
        if (!old_slide && nc > 0 && sl > 0.0f) {
            const glm::vec3 dw = up * (-glm::dot(w_, up) * std::min(0.5f * (sl / float(nc)) * h, 0.5f));
            for (size_t i = 0; i < x_.size(); ++i) v_[i] += glm::cross(dw, x_[i] - c_);
        }
    }
    // THE STABILITY HELPER (2026-12-04; tyre_brush.h stability_yaw; with the brush tyre): a turn about the car's
    // up, against the axle that slides sideways more than the other - the rear axle's speed across the car
    // against the front axle's across its steered wheels. Not with the handbrake or in a burnout (a slide asked
    // for), not at a crawl (a doughnut), by the wheels on the ground. VehicleDesc::stability per kind;
    // VIBE_CAR_STAB=0: none.
    stab_now_ = 0.0f;
    vibe::fn_part([&] {
    if (use_brush && d.stability > 0.0f && hand_ < 0.5f && !burnout_ && tyre::stability_on()) {
        // A ray touching the road should not switch on a quarter of
        // the controller in a single step as the suspension extends.
        float support = 0.f;
        for (int wi = 0; wi < 4; ++wi)
            support += glm::smoothstep(0.f, std::max(.15f * load0_[wi], 1.f), F[wi]) *
                (1.f-corner_[wi].surface.lift)*(1.f-.24f*corner_[wi].surface.dirt);
        const glm::vec3 across_f = R_[0] * std::cos(steer_) - R_[2] * std::sin(steer_);
        const float v_rear = glm::dot(v_at(0.5f * (mount[2] + mount[3])), R_[0]);
        const float v_front = glm::dot(v_at(0.5f * (mount[0] + mount[1])), across_f);
        tyre::Stability st;
        st.strength = d.stability*drift_assist(steer_,v_rear,v_fwd,thr,1.f-fd0);
        // (2026-12-04, with the soft tyre: a dead band of 1 m/s, 5 rad/s2 per m/s past it, 5 at most - a key's left-right
        //  at 100 slides about 10 degrees and settles in a second, as the reference game's car does; the round-3 numbers
        //  (0.2, 8, 7) were for the stiff tyre and held the soft one straight. VIBE_OLD_TYRE_FEEL=1: those.)
        static const bool old_feel = std::getenv("VIBE_OLD_TYRE_FEEL") != nullptr;
        if (old_feel) { st.band = 0.2f; st.linear = 8.0f; }
        else {
            // Once the rack returns to centre after a fast direction
            // change, catch the residual yaw earlier. Leave the normal
            // dead band during a turn or a deliberate power slide.
            const float straight=1.f-glm::smoothstep(.08f,.45f,std::abs(v_fwd*steer_));
            const float recovery=straight*glm::smoothstep(12.f,24.f,v_fwd)*
                                 (1.f-glm::smoothstep(.65f,.95f,thr));
            st.band=1.f-.26f*recovery;
            st.linear=5.f;
            st.cap=5.f;
        }
        // A failed circuit pulls for the whole stop. Intervene earlier
        // using the remaining lateral grip, still limited by combined slip.
        const float imbalance=std::max(split_braking,brake_fault);
        st.band=glm::mix(st.band,.04f,imbalance)-.028f*brake_fault;
        st.linear=glm::mix(st.linear,12.f,imbalance)+8.f*brake_fault;
        const float yaw = glm::dot(w_, up);
        stab_now_ = tyre::stability_yaw(st, v_rear, v_front, yaw, glm::length(v_cm_), thr, support);
        if (stab_now_ != 0.0f) {
            const float base = std::abs(glm::dot(0.5f*(mount[2]+mount[3]-mount[0]-mount[1]), fwd_car));
            const float stop = std::abs(yaw) / h;
            const float request=std::clamp(stab_now_,-stop,stop);
            tyre::BrakeReserve reserve;
            stab_now_=tyre::limit_yaw(request,grip,base,glm::dot(up,Iinv_*up),&reserve);
            glm::vec3 dw=up*(stab_now_*h), dv(0);
            // When one axle runs out of lateral grip, brake only a
            // rolling wheel that opposes the spin. Apply the whole
            // impulse at road height so recovery costs speed and pitches
            // the chassis. Brake torque balances the tyre's spin torque.
            for (int i=0;i<4;++i) {
                const auto& brake=yaw_brake[i];
                const float available=std::min(reserve.force[i],brake.available);
                if (available<=0.f) continue;
                const auto angular=Iinv_*glm::cross(brake.arm,brake.dir);
                const float gain=glm::dot(up,angular);
                const float need=request-stab_now_;
                if (gain*need<=0.f) continue;
                const float force=std::min(available,need/gain);
                dv+=brake.dir*(force*h/M_);
                dw+=angular*(force*h);
                stab_now_+=gain*force;
                corner_[i].add_brake_work(force*h*brake.speed,disc_capacity(i));
            }
            for (size_t i = 0; i < x_.size(); ++i) v_[i] += dv+glm::cross(dw, x_[i] - c_);
        }
    }
    });
    const float sp = glm::length(v_cm_), vf = glm::dot(v_cm_, fwd_car);
    const float zf=d.wheel_pos[0].z-c0_.z,zr=d.wheel_pos[2].z-c0_.z;
    telemetry_.nose=std::max(aero_loss_[0],fit_[0].spoiler_loss);
    telemetry_.tail=std::max(aero_loss_[1],fit_[2].spoiler_loss);
    telemetry_.floor=aero_loss_[2];
    const auto load=air::forces(d.downforce,d.drag,vf,zr/std::max(.5f,zr-zf),
        d.suspension_rest-.5f*(len[0]+len[1]),d.suspension_rest-.5f*(len[2]+len[3]),
        draft_,telemetry_.nose,telemetry_.tail,telemetry_.floor,tune_);
    telemetry_.front_n=load.front; telemetry_.rear_n=load.rear;
    const auto aero=(-up*(load.front+load.rear)-v_cm_*(load.drag*sp))/M_;
    const auto pitch=Iinv_*(R_[0]*((zf*load.front+zr*load.rear)*h));
    for (size_t i=0;i<x_.size();++i) v_[i]+=(g+aero)*h+glm::cross(pitch,x_[i]-c_);
    // ---- a position step; the beams and the contacts as constraints with compliance (XPBD)
    const size_t N = x_.size();
    static thread_local std::vector<glm::vec3> xp;
    // (a dent being taken: the points moved toward it, no speed - before the step's positions are kept)
    vibe::fn_part([&] {
    if (morph_t_ > 0.0f && morph_.size() == N) {
        const float k = std::min(1.0f, h / morph_t_);
        glm::vec3 c(0.0f);
        std::vector<glm::vec3> want(N);
        for (size_t i = 0; i < N; ++i) { want[i] = c_ + R_ * (morph_[i] - c0_); c += m_[i] * want[i]; }
        c /= M_;
        for (size_t i = 0; i < N; ++i) x_[i] += (want[i] + (c_ - c) - x_[i]) * k;
        // A stored shape may exceed the admissible strain of a beam.
        // Project those extremes before keeping xp. Otherwise motion back
        // to the rest-length limit becomes velocity during reconstruction.
        for (int pass=0;pass<3;++pass) {
            for (size_t b=0;b<rest_.size();++b) {
                if (brace_[b]==2) continue;
                const auto [i,j]=P_.beams[b];
                const auto delta=x_[j]-x_[i];
                const float length=glm::length(delta);
                const float legal=std::clamp(length,.5f*rest0_[b],1.5f*rest0_[b]);
                if (length==legal || length<1e-6f) continue;
                const auto correction=delta*((length-legal)/(length*(im_[i]+im_[j])));
                x_[i]+=im_[i]*correction;
                x_[j]-=im_[j]*correction;
            }
            if (!core_w_.empty()) solve_core();
        }
        // (the beams take the lengths the points have now: always one shape, nothing to spring from)
        for (size_t b = 0; b < rest_.size(); ++b) rest_[b] = std::clamp(glm::distance(x_[P_.beams[b].first], x_[P_.beams[b].second]), 0.5f * rest0_[b], 1.5f * rest0_[b]);
        morph_t_ -= h;
    }
    });
    static thread_local std::vector<glm::vec3> vpre;
    vpre = v_;
    xp = x_;
    for (size_t i = 0; i < N; ++i) x_[i] += v_[i] * h;
    const float alpha = 1.0f / (std::max(P_.chassis_k, 1.0f) * h * h);
    for (size_t i=4;i+4<bends_.size();++i)
        folds_[i]=bends_[i].solve(&xp[i],&x_[i],&im_[i],alpha);
    // A BEAM NEVER PUSHES HARDER THAN ITS YIELD (2026-12-04): what this substep would strain it past its
    // yield, it takes as a new length before it is solved - all of it, not a quarter after the fact. Before,
    // a beam met at crash speed (a centimetre a substep) pushed back with its whole spring for that
    // substep, many times its yield: the car stopped in two frames at 80-100 g whatever its yield was.
    // Each bay uses its measured dimensions and the vehicle's initial
    // yield load. Once a pillar kinks it loses column strength, while
    // packed rails and sills resist further shortening.
    auto yield_limit=[&](size_t b,bool compressing) {
        float initial=yield_[b];
        const float crush=1-rest_[b]/rest0_[b];
        // A kink reduces column strength in the neighbouring bays.
        // Packed metal still bears load once there is no stroke left.
        const auto [a,c]=P_.beams[b];
        if (compressing && a%4==c%4 && !bends_.empty()) {
            const float hinge=std::max(folds_[a],folds_[c]);
            initial*=1.f-.28f*hinge*(1.f-glm::smoothstep(.24f,.45f,crush));
        }
        // Use each rail's own permanent shortening. An offset hit can
        // pack one corner solid while the other can still fold freely.
        const auto& path=members_[b].path;
        if (compressing && path.onset>0) return initial*path.resistance(crush);
        if (crush<.12f) return initial;
        const float fold=glm::smoothstep(.12f,.34f,crush);
        switch (members_[b].member) {
        case Member::Pillar: {
            // A roof loaded from above buckles a yielded pillar further.
            // Floor and pillar compression stops still protect the cell.
            const float inverted=glm::smoothstep(.10f,.85f,-R_[1].y);
            const float weak=1.f-glm::smoothstep(.40f,.76f,P_.d.structure.pillar_stop);
            return initial*(1-(.46f+.13f*inverted*weak)*fold);
        }
        case Member::Roof: return initial*(1-.31f*fold*std::min(1.f,3000.f/M_));
        case Member::Rail: {
            // The first concertina buckles easily. Successive folds stack
            // against the crossmember, progressively increasing resistance.
            float packed=glm::smoothstep(.29f,.54f,crush);
            return initial*(1-.09f*fold*(1-packed)+.23f*packed);
        }
        case Member::Sill: return initial*(1+.12f*fold);
        case Member::Brace: return initial;
        }
        return initial;
    };
    if (crush_)
        for (size_t b = 0; b < P_.beams.size(); ++b) {
            const float L = glm::distance(x_[P_.beams[b].first], x_[P_.beams[b].second]);
            if (brace_[b]==2) continue;
            if (brace_[b]==1 && L>1.31f*rest0_[b]) {
                brace_[b]=2;
                rest_[b]=L;
                const float tear=.20f*rest0_[b];
                over_b_[b]+=tear;
                over_[P_.beams[b].first]+=tear;
                over_[P_.beams[b].second]+=tear;
                mark_bent();
                continue;
            }
            const float lim = yield_limit(b,L<rest_[b]) * rest0_[b];
            const float over = std::abs(L - rest_[b]) - lim;
            if (over <= 0.0f) continue;
            const float was = rest_[b];
            rest_[b] = std::clamp(L > rest_[b] ? L - lim : L + lim, 0.5f * rest0_[b], 1.5f * rest0_[b]);
            const float moved = std::abs(rest_[b] - was);
            // (the overload counted as before: there a beam's excess was counted again every substep while a
            //  quarter of it went - four times the length it gave in all)
            if (moved > 0.0f) {
                over_[P_.beams[b].first] += 4.0f * moved;
                over_[P_.beams[b].second] += 4.0f * moved;
                over_b_[b] += 4.0f * moved;
                mark_bent();
            }
        }
    vibe::fn_part([&] {
    for (int it = 0; it < 2; ++it) {
        // Alternate sweeps through the unloaded frame to avoid giving the
        // last side solved a permanent steering bias. During a crush
        // keep the order of the plastic projections above.
        const bool backwards=it && (index&1) && !bent_ && cc_.empty();
        for (size_t j=0;j<P_.beams.size();++j) {
            const size_t b=backwards ? P_.beams.size()-1-j:j;
            if (brace_[b]==2) continue;
            const size_t ia = P_.beams[b].first, ib = P_.beams[b].second;
            const glm::vec3 dd = x_[ib] - x_[ia];
            const float L = glm::length(dd);
            if (L < 1e-6f) continue;
            const glm::vec3 nn = dd / L;
            const float dl = -(L - rest_[b]) / (im_[ia] + im_[ib] + alpha);
            x_[ia] -= im_[ia] * dl * nn;
            x_[ib] += im_[ib] * dl * nn;
        }
        for (const auto& stay:stays_) {
            const auto a=stay.a,b=stay.b;
            stay.solve(xp[b]-xp[a],x_[a],x_[b],im_[a],im_[b],alpha);
        }
        for (const auto& link:stops_) {
            const size_t a=link.a,b=link.b;
            car_structure::limit(link,xp[b]-xp[a],x_[a],x_[b],im_[a],im_[b],alpha);
        }
        if (bent_) for (int w=0;w<4;++w) if (!off_[w])
            opening_[w].solve(xp,x_,im_,alpha,corner_[w]);
        if (!core_w_.empty()) solve_core();      // (the hidden core held at its station's corners)
    }
    });
    // THE DENTS ARE THE CAGE'S OWN (2026-11-27): a beam strained past its yield (1.2 %) keeps the excess -
    // its rest length moves by a quarter of the excess over the yield each substep (as the studied car's
    // beams do), within 0.5 .. 1.5 of how it was built. The
    // energy of that is gone, as a bent panel's is; nothing is moved. The damage reads the bent shape
    // from here (take_bent) - it no longer pushes its own dents into the simulation.
    for (size_t b = 0; b < P_.beams.size(); ++b) {
        const float L = glm::distance(x_[P_.beams[b].first], x_[P_.beams[b].second]);
        if (brace_[b]==2) continue;
        const float e = (L - rest_[b]) / rest0_[b];
        const float ey = yield_limit(b,e<0);
        if (std::abs(e) <= ey) continue;
        const float excess = (L - rest_[b]) - (e > 0.0f ? ey : -ey) * rest0_[b];
        rest_[b] = std::clamp(rest_[b] + 0.25f * excess, 0.5f * rest0_[b], 1.5f * rest0_[b]);
        over_[P_.beams[b].first] += std::abs(excess); over_[P_.beams[b].second] += std::abs(excess); over_b_[b] += std::abs(excess);      // (the overload: pieces near it lose hit points - take_overload)
        mark_bent();
    }
    for (OtherBody& B : others_) { if (B.act > 0) B.cnt = B.act; B.act = 0; }      // (round 7: the crush force shared by the contacts that pushed in the substep before)
    static thread_local std::vector<float> corr;
    corr.assign(cc_.size(), 0.0f);
    // Several shell samples may hit the same post in one substep. Keep
    // the largest local transfer at each hub rather than loading it once
    // per triangle. The contact solve already removed the energy.
    struct HubStrike { float work=0, closing=0; glm::vec3 n{0}; };
    HubStrike arch[4]{};
    glm::vec3 out_sum(0.0f); int out_n = 0;
    vibe::fn_part([&] {
    for (size_t k = 0; k < cc_.size(); ++k) {
        CContact& c = cc_[k];
        glm::vec3 xc(0.0f);
        for (int j = 0; j < 3; ++j) xc += c.w[j] * (x_[c.node[j]] + R_ * c.off[j]);
        // (what was already inside at the substep's start is pushed out at 1.5 m/s at most (as a physics engine's own depenetration: never a lift of metres in half a second, which was height - energy - put in): a car put into
        //  the ground, or pressed deep in a crash, comes out of it - it is not fired out of it)
        // THE WAY OUT IS RIGID (2026-12-04, round 3): only what the point moved in during this substep is undone at the
        // point; the push out of what was inside already (the 1.5 m/s) moves the whole car, as a change of place, given
        // no speed (below). Pushed out at the point alone, it strained the beams round it every substep, and the cage
        // gave that back as speed: a dented car lying against a wall was spun up to 4 rad/s and 7 m/s along it (54 kJ
        // from nothing), a car in a wedge pressed down onto its bump stops (test_cage_crash, bent+marks).
        glm::vec3 xc0(0.0f);
        for (int j = 0; j < 3; ++j) xc0 += c.w[j] * (xp[c.node[j]] + R_ * c.off[j]);
        if (c.dyn >= 0) {
            // TWO BODIES (crashes round 4): the correction split by the cage's points' and the other car's inverse masses -
            // the cage's points by the mass a push on each meets (tied_m), the other a plate on the ground plan (its
            // horizontal part; the vertical is its tyres'). Equal and opposite: what the points gain the plate loses.
            OtherBody& B = others_[size_t(c.dyn)];
            const glm::vec3 q = other_q(c);
            // (its crumple zone: what went in is kept - no push out -, the push is at most its crush load until the zone
            //  is used up; and the deeper in, the more the crushed metal is a ramp: the normal tilted up)
            const float pen0 = -glm::dot(xc0 - q, c.n);
            c.nd = c.n;
            // (ROUND 7: ITS FRONT STRUCTURE - bumper beam, crash boxes, rails: an underride guard up to its bonnet line, struct_top above its
            //  ground, kStructOver over its centre of mass - holds a higher nose: the contact there is turned to the crash's way, the nose
            //  crumples into it and rides up a little (kStructRide). Over it - the bonnet, the windscreen - the crushed metal is a ramp as before.
            //  Round 6: a jeep's nose climbed every low car it met head-on, 0.2 - 0.4 m up, and lay 1 - 1.3 m into it.)
            const float hq = other_q(c).y - oc_[size_t(c.dyn)].y + B.tcar.com_h;
            const bool structure = hq < B.tcar.com_h + kStructOver;
            if (structure && !B.unload && glm::dot(B.axis, B.axis) > 0.5f && (c.n.y >= 0.5f || std::abs(c.n.y) < 0.5f)) {
                // A lighter car gives way before its frame can lift the heavier nose.
                // Taper the artificial ramp quadratically so a hard, centred hit
                // doesn't unload one front corner and spin the striker sideways.
                const float support = std::min(1.0f, (B.mass * B.mass) / (M_ * M_));
                const float ride = kStructRide * support;
                c.nd = glm::normalize(-B.axis + glm::vec3(0.0f, ride, 0.0f));
            }
            else if (std::abs(c.n.y) < 0.5f && B.pc.b > 0.05f && B.pc.b < c.budget) c.nd = glm::normalize(c.n + glm::vec3(0.0f, kRamp * std::min(1.0f, (B.pc.b - 0.05f) / 0.35f), 0.0f));      // (round 6: by ITS crush - the metal that is crushed is its)
            // (a contact facing UP on it while the two load - a high nose over a low boot or bonnet, where the least overlap of the two
            //  shapes is upward: the striker stood on it and slid in over it, 2026-12-14 run crash4_dbg - is the crushed metal it climbs:
            //  a ramp at 30 degrees against the crash's way (45 drove a 90 km/h nose right over a low car). It pushes the other along and lifts the climber - an override)
            if (!structure && c.n.y >= 0.5f && !B.unload && glm::dot(B.axis, B.axis) > 0.5f)
                c.nd = B.pc.b < c.budget ? glm::normalize(-B.axis * 1.73f + glm::vec3(0.0f, 1.0f, 0.0f)) : -B.axis;      // (round 5: past its zone it is the hard part - the cabin, a pillar -: held, not climbed over; a 90 km/h nose went right over a low car)
            // A boot lid can supply a nearly vertical box normal during bumper overlap.
            // Carry the load through the rear rails. The suspension still reacts to the
            // height of the impulse and an off-centre hit still has its yaw moment.
            if (B.rear_load && !B.unload && glm::dot(B.axis, B.axis) > 0.5f)
                c.nd = -B.axis;
            const glm::vec3 nn = c.nd;
            // (round 5: an UPWARD contact turned to the crash's way has its point on the top face, at the cage point's own place - a
            //  distance along the new normal says nothing there: it resists the two points' RELATIVE motion along it instead - a 60 km/h
            //  head-on went 1.5 m in over a bonnet)
            const bool turned = c.n.y >= 0.5f && nn.y < 0.5f * c.n.y;
            const glm::vec3 rq3 = q - oc_[size_t(c.dyn)];
            const glm::vec3 vbp = glm::vec3(B.v.x, 0.0f, B.v.z) + B.w * glm::vec3(rq3.z, 0.0f, -rq3.x);
            const float C = turned ? glm::dot(xc - xc0, nn) - glm::dot(vbp, nn) * h
                                   : glm::dot(xc - q, nn) - std::min(0.0f, glm::dot(xc0 - q, nn));
            if (C >= 0.0f) continue;
            ++B.act;
            const glm::vec3 r = q - oc_[size_t(c.dyn)];
            const glm::vec3 nh(nn.x, 0.0f, nn.z);
            const float s = r.z * nn.x - r.x * nn.z;
            float den = glm::dot(nh, nn) / B.mass + s * s / B.inertia;
            for (int j = 0; j < 3; ++j) den += c.w[j] * c.w[j] / tied_m(c.node[j]);
            float lam = -C / std::max(den, 1e-9f);
            {   // (round 6: the force through the two crumple zones in series - engine/crumple.h: force = lam / h2, shared by its contacts;
                //  past both zones and the bottoming the cabins: rigid. Crushed metal does not spring back: unloading, 15 % of it at most)
                const float F = crumple::series_force(B.za, B.zb, B.pc);
                if (F < 1e11f) lam = std::min(lam, (B.unload ? 0.15f : 1.0f) * F / float(std::max(B.cnt, 1)) * h * h);
            }
            for (int j = 0; j < 3; ++j) tie_add(c.node[j], nn * (c.w[j] * lam / tied_m(c.node[j])), x_);
            B.touch = true;
            const glm::vec3 dc = -nh * (lam / B.mass);
            const float dyaw = -lam * s / B.inertia;
            oc_[size_t(c.dyn)] += dc; B.yaw += dyaw;
            {   // (round 5: the contact's moment about its centre tips it - pitch about its width, roll about its length)
                glm::vec3 F = -nn * (lam / h); F.y = 0.0f;      // (round 7: the up and down of the contact is its tyres' and the ground's - the plate takes none of it, so its moment had no mass against it: a contact under its sill lifted a 60 km/h side hit over at 9 rad/s)
                const glm::vec3 L = glm::cross(load_arm(q - oc_[size_t(c.dyn)], B), F);
                const glm::vec3 ax = B.axis_of(B.right0), az = B.axis_of(B.back0);
                { const float w0 = B.tilt.wr; car_tilt::impulse(B.tilt, B.tcar, glm::dot(L, ax), glm::dot(L, az)); B.roll_contact += B.tilt.wr - w0; }
            }
            B.v += dc / h; B.w += dyaw / h;
            corr[k] = lam * den;
            continue;
        }
        // Static obstacles load the panel under the contact. A narrow
        // post can sink between two rails while the adjacent metal wraps
        // around it. Stop at the backing beam and keep the floor rigid.
        const bool roof=glm::dot(R_[1],c.n)<-.6f;
        const bool panel=panels_.size() && !c.other && (roof || (!c.ground && std::abs(c.n.y)<.8f));
        car_lattice::Footprint patch;
        if (panel) {
            // Follow the same material as the contact's three anchors
            // fold inwards. A roof landing can cave in the top sheet.
            glm::vec3 material(0);
            for (int j=0;j<3;++j) material+=c.w[j]*(x0_[c.node[j]]+c.off[j]);
            patch=car_lattice::footprint(x0_,material,glm::transpose(R_)*c.n);
        }
        // A wide wall bears directly on both rails. Only an isolated
        // obstacle can enter the recess between them. Measure width
        // along the contact tangent, ignoring height and future hits.
        bool narrow=panel && !roof && c.post!=0.f;
        if (narrow && c.post<0.f) {
            const glm::vec3 tangent(c.n.z,0,-c.n.x);
            for (const auto& other:cc_) {
                if (!other.touching || other.ground || other.other || glm::dot(other.n,c.n)<.78f) continue;
                if (std::abs(glm::dot(other.q-c.q,tangent))>.52f) {narrow=false; break;}
            }
        }
        const float pole=narrow ? std::max(0.f,c.post):0.f;
        const float recess=narrow ? std::clamp(panels_.depth(patch),0.f,.065f+.04f*pole):0.f;
        const float C0 = glm::dot(xc0 - c.q, c.n)+recess;
        const float target = std::min(0.0f, C0 + 1.5f * h);
        float here = target;
        if (C0 < 0.0f) { if (target > C0) { out_sum += c.n * (target - C0); ++out_n; } here = C0; }
        const float C = glm::dot(xc - c.q, c.n)+recess-here;
        if (C >= 0.0f) continue;
        if (c.pending_closing>0) {
            // This substep reached the face. Keep the pre-impact speed and
            // mark the spot as held for the next step, just like a hit
            // that was already touching at the initial collision query.
            record_hit({org_+xc,-c.n,c.pending_closing,c.pending_slide,true,0,c.material});
            prev_touch_.push_back({glm::transpose(R_)*(xc-c_),glm::transpose(R_)*c.n,0});
            if (c.pending_closing>2.5f) blow_t_=.3f;
            c.pending_closing=0;
        }
        // A wall pushes the outer nodes and their attached core mass.
        // Use the same effective mass for the normal and friction solves
        // so an off-centre scrape cannot over-brake a heavy corner.
        const bool wall=!c.other && !c.ground;
        float inv[3],den=0;
        for (int j=0;j<3;++j) {
            inv[j]=wall ? 1.f/tied_m(c.node[j]):im_[c.node[j]];
            den+=c.w[j]*c.w[j]*inv[j];
        }
        const float lam = -C / std::max(den, 1e-9f);
        if (panel && -C>h*1.6f) {
            const float work=.10f*c.load*lam*(-C)/(h*h);
            panels_.strike(patch,work*(1.f+.42f*pole));
            if (pole>0) {
                // Continue the crease along the post above and below
                // the hit, leaving the shoulders of the panel proud.
                const auto up=glm::transpose(R_)*glm::vec3(0,.19f,0);
                glm::vec3 p(0);
                for (int j=0;j<3;++j) p+=c.w[j]*(x0_[c.node[j]]+c.off[j]);
                for (auto point:{p+up,p-up})
                    panels_.strike(car_lattice::footprint(x0_,point,glm::transpose(R_)*c.n),work*.28f*pole);
            }
        }
        if (!c.other && !c.ground && std::abs(c.n.y)<.8f && -C>h*2.5f) {
            const float work=.5f*lam*(-C)/(h*h);
            for (int w=0;w<4;++w) if (!off_[w]) {
                const glm::vec3 hub=mount_of(w)-R_[1]*wheel_[w].len;
                const float energy=Corner::arch_work(glm::transpose(R_)*(xc-hub),P_.d.wheel_radius,work);
                if (energy>arch[w].work) arch[w]={energy,-C/h,glm::transpose(R_)*c.n};
            }
        }
        for (int j = 0; j < 3; ++j) {
            const size_t n = c.node[j];
            const glm::vec3 d = c.n * (c.w[j] * inv[j] * lam);
            tie_add(n, d, x_);      // (the core goes with its corner: tied_m)
        }
        corr[k] = -C;
    }
    });
    for (int w=0;w<4;++w) if (arch[w].work>0)
        corner_[w].strike(arch[w].n,arch[w].work,arch[w].closing,load0_[w],P_.d.wheel_radius);
    if (out_n > 0) { const glm::vec3 dl = out_sum / float(out_n); for (size_t i = 0; i < N; ++i) { x_[i] += dl; xp[i] += dl; } }      // (the way out, rigid: no speed)
    crush_and_hold(h, xp);      // (round 8: the crush into the nodes, the hard contact with the cars of finite mass)
    for (auto& stay:stays_) stay.yield(glm::distance(x_[stay.a],x_[stay.b]));
    // ---- the velocities from the positions; friction where it touches; the chassis' damping
    for (size_t i = 0; i < N; ++i) v_[i] = (x_[i] - xp[i]) / h;
    if (settling>0.f && cc_.empty()) {
        // With no external contacts the beam projections can only
        // redistribute momentum. At low speed, rounding a tiny movement
        // on a long chassis to float coordinates can bias every substep.
        // Keep the net impulse from the tyres, springs and gravity.
        glm::vec3 drift(0.f);
        for (size_t i=0;i<N;++i) drift+=m_[i]*(v_[i]-vpre[i]);
        drift*=settling/M_;
        for (auto& v:v_) v-=drift;
    }
    vibe::fn_part([&] {
    for (size_t k = 0; k < cc_.size(); ++k) {
        if (corr[k] <= 0.0f) continue;
        const CContact& c = cc_[k];
        glm::vec3 vc(0.0f);
        for (int j=0;j<3;++j) vc+=c.w[j]*v_[c.node[j]];
        if (c.dyn >= 0) {
            // (two bodies, round 4: no bounce and friction on the speed of the cage's point AGAINST the other car's point; the
            //  impulse split by the inverse masses, equal and opposite)
            OtherBody& B = others_[size_t(c.dyn)];
            const glm::vec3 r = other_q(c) - oc_[size_t(c.dyn)];
            auto vb_at = [&] { return glm::vec3(B.v.x, 0.0f, B.v.z) + B.w * glm::vec3(r.z, 0.0f, -r.x); };
            const glm::vec3 rel = vc - vb_at();
            glm::vec3 vc0(0.0f);
            for (int j = 0; j < 3; ++j) vc0 += c.w[j] * vpre[c.node[j]];
            const float vn = glm::dot(rel, c.nd), vn_allowed = std::max(0.0f, glm::dot(vc0 - vb_at(), c.nd));
            const glm::vec3 vt = rel - c.nd * vn;
            const float vtl = glm::length(vt);
            glm::vec3 dv(0.0f);
            if (vn > vn_allowed) dv -= c.nd * (vn - vn_allowed);
            if (vtl > 1e-4f) dv -= vt * (std::min(vtl, c.mu * corr[k] / h) / vtl);
            const float dl = glm::length(dv);
            if (dl < 1e-6f) continue;
            const glm::vec3 u = dv / dl, uh(u.x, 0.0f, u.z);
            const float s = r.z * u.x - r.x * u.z;
            float den = glm::dot(uh, u) / B.mass + s * s / B.inertia;
            for (int j = 0; j < 3; ++j) den += c.w[j] * c.w[j] / tied_m(c.node[j]);
            const glm::vec3 P = dv / std::max(den, 1e-9f);      // (on the cage; -P on the other)
            for (int j = 0; j < 3; ++j) tie_add(c.node[j], P * (c.w[j] / tied_m(c.node[j])), v_);
            B.v -= glm::vec3(P.x, 0.0f, P.z) / B.mass;
            B.w -= (r.z * P.x - r.x * P.z) / B.inertia;
            {
                const glm::vec3 L = glm::cross(load_arm(other_q(c) - oc_[size_t(c.dyn)], B), glm::vec3(-P.x, 0.0f, -P.z));      // (round 7: as above - the vertical is its tyres')
                const glm::vec3 ax = B.axis_of(B.right0), az = B.axis_of(B.back0);
                { const float w0 = B.tilt.wr; car_tilt::impulse(B.tilt, B.tcar, glm::dot(L, ax), glm::dot(L, az)); B.roll_contact += B.tilt.wr - w0; }
            }
            continue;
        }
        const float vn = glm::dot(vc, c.n);
        const glm::vec3 vt = vc - c.n * vn;
        const float vtl = glm::length(vt);
        glm::vec3 dv(0.0f);
        // NO BOUNCE, NO PUSH-OUT SPEED: the contact may leave the point moving out of what it touches
        // no faster than it was before this substep (0 if it was coming in). Pushing a point out of a
        // penetration is a correction of where it is, not a velocity - kept as velocity it was energy
        // put in at every substep a car lay in something (a wedge, a dented corner in the ground).
        glm::vec3 vc0(0.0f);
        for (int j = 0; j < 3; ++j) vc0 += c.w[j] * vpre[c.node[j]];
        const float vn_allowed = std::max(0.0f, glm::dot(vc0, c.n));
        if (vn > vn_allowed) dv -= c.n * (vn - vn_allowed);
        // (on the ground the body's friction is the ground's - the wheels' surfaces' grip - and soft ground
        //  bleeds its sliding speed away, as sand and mud do: the studied car's ground contact per point)
        //  (2026-12-07: a contact facing up has its own, set once a step - body_grip_mu)
        const float mu_c = c.body_mu ? c.mu : c.ground ? c.mu * 0.25f *(surf_grip_[0] + surf_grip_[1] + surf_grip_[2] + surf_grip_[3]) : c.mu;
        if (vtl>1e-4f) {
            // Friction and soil resistance share a single stop. Applying
            // both independently could reverse the slide on a hard landing.
            const float soil=c.ground ? 5.f*(surf_drag_[0]+surf_drag_[1]+surf_drag_[2]+surf_drag_[3])*h:0.f;
            dv-=vt*std::clamp(mu_c*corr[k]/(h*vtl)+soil,0.f,1.f);
        }
        float weights[3],sum=0;
        for (int j=0;j<3;++j) {
            weights[j]=!c.other && !c.ground ? c.w[j]/tied_m(c.node[j]):c.w[j];
            sum+=weights[j]*c.w[j];
        }
        for (int j = 0; j < 3; ++j) {
            const size_t n = c.node[j];
            const glm::vec3 dvn = dv * (weights[j] / std::max(sum, 1e-9f));
            // (the core was moved with its corner out of what it touches (tie_add): the speed of that move is taken
            //  from it as from the corner - kept, it was speed put in: 2026-12-04 round 3, test_cage_crash)
            tie_add(n, dvn, v_);
        }
    }
    });
    // (the rigid motion as it is now, after this substep's forces: only what moves against it is damped)
    glm::vec3 c2(0.0f), vc2(0.0f), L2(0.0f);
    for (size_t i = 0; i < N; ++i) { c2 += m_[i] * x_[i]; vc2 += m_[i] * v_[i]; }
    c2 /= M_; vc2 /= M_;
    for (size_t i = 0; i < N; ++i) L2 += m_[i] * glm::cross(x_[i] - c2, v_[i]);
    const glm::vec3 w2 = Iinv_ * L2;
    const float damp = std::min(1.0f, P_.chassis_damp * h);
    for (size_t i = 0; i < N; ++i) {
        v_[i] += (vc2 + glm::cross(w2, x_[i] - c2) - v_[i]) * damp;
        const float l2 = glm::length2(v_[i]);
        if (l2 > 150.0f * 150.0f) v_[i] *= 150.0f / std::sqrt(l2);
    }
    // SAFETY NET (a second line, after the causes above were removed): the cage's own shaking - what its
    // points move against its rigid motion - is held under the energy of 2.5 m/s for the whole car; more
    // is taken out, not let grow. Counted in watchdog() (tests, VIBE_LOG_CAGE).
    {
        double e_int = 0.0;
        for (size_t i = 0; i < N; ++i) { const glm::vec3 dvv = v_[i] - (vc2 + glm::cross(w2, x_[i] - c2)); e_int += 0.5 * double(m_[i]) * double(glm::dot(dvv, dvv)); }
        const double cap = 0.5 * double(M_) * 2.5 * 2.5;
        if (e_int > cap && blow_t_ <= 0.0f) {      // (not in the moment after a blow: that is the crush that dents it)
            const float s = float(std::sqrt(cap / e_int));
            for (size_t i = 0; i < N; ++i) { const glm::vec3 r = vc2 + glm::cross(w2, x_[i] - c2); v_[i] = r + (v_[i] - r) * s; }
            ++watchdog_;
        }
    }
}

void Car::teleport(const glm::mat4& pose) {
    hits_.clear();
    prev_touch_.clear();
    for (auto& patch:patches_) patch={};
    frame();
    for (size_t i = 0; i < x_.size(); ++i) {
        glm::vec3 local = glm::transpose(R_) * (x_[i] - c_) + c0_;          // (the shape it has now, dents and all)
        if (!finite3(local)) local = x0_[i];
        x_[i] = glm::vec3(pose * glm::vec4(local, 1.0f)) - glm::vec3(pose[3]);
        v_[i] = glm::vec3(0.0f);
    }
    org_ = glm::vec3(pose[3]);
    for (float& s : wspin_) s = 0.0f;
    for (auto& corner:corner_) corner.end_strike();
    for (bool& b : held_) b = false;
    for (tyre::State& s : ts_) s = tyre::State{};
    for (float& a : abs_) a = 1.0f;
    std::fill(dig_.begin(), dig_.end(), 0.0f);
    morph_t_ = 0.0f; morph_.clear();         // (a dent still being taken is not carried into the new place: it morphed a reset car back into it)
    q_ = glm::quat_cast(glm::mat3(pose));
    frame();
    for (int w=0;w<4;++w) {
        Wheel& wheel=wheel_[w];
        wheel.xf=glm::translate(glm::mat4(1.f),org_+mount_of(w)-R_[1]*wheel.len)*glm::mat4(R_);
        wheel.contact=false;
        wheel.spin=wheel.slip=0;
    }
    wake();
}

void Car::shift(glm::vec3 dd) { org_ += dd; good_[3] += glm::vec4(dd, 0.0f); }

void Car::impulse(glm::vec3 J, glm::vec3 at) {
    frame();
    const glm::vec3 dw = Iinv_ * glm::cross(at - org_ - c_, J);
    for (size_t i = 0; i < x_.size(); ++i) v_[i] += J / M_ + glm::cross(dw, x_[i] - c_);
    wake();
}

void Car::angular_impulse(glm::vec3 L) {
    frame();
    const glm::vec3 dw = Iinv_ * L;
    for (size_t i = 0; i < x_.size(); ++i) v_[i] += glm::cross(dw, x_[i] - c_);
    wake();
}

size_t Car::broken_braces() const {
    return std::count(brace_.begin(),brace_.end(),2);
}

void Car::set_shape(const std::vector<float>& rest, const std::vector<glm::vec3>& shell) {
    if (rest.size() != rest_.size()) return;
    const auto local=with_core(shell);
    if (local.size()!=x_.size() || !std::all_of(local.begin(),local.end(),finite3)) return;
    morph_t_=0;
    morph_.clear();
    bent_=shape_dirty_=false;
    for (size_t i=0;i<ns_;++i)
        if (glm::distance(shell[i],x0_[i])>1e-5f) { bent_=true; break; }
    skin_={};
    if (P_.panel_dynamics) panels_.init(P_.nodes,M_,P_.d.structure);
    frame();
    glm::vec3 c(0.0f);
    std::vector<glm::vec3> nx(x_.size());
    for (size_t i = 0; i < x_.size(); ++i) { nx[i] = c_ + R_ * (local[i] - c0_); c += m_[i] * nx[i]; }
    c /= M_;
    for (size_t i = 0; i < x_.size(); ++i) x_[i] = nx[i] + (c_ - c);
    // THE BEAMS TAKE THE SHAPE'S OWN LENGTHS, not the damage's yielded rest lengths: those come out of
    // a few dozen relaxation steps with points held still and lengths clamped, and are not one shape
    // the points can take - given to stiff beams they fought each other every substep, and the
    // position-based step turned the fight into motion that grew until the car was thrown off
    // ("harder and harder till it flies away", 2026-11-27). The shape's own lengths always fit.
    // Saved lengths indicate failed ties only. Never preload a spring.
    for (size_t b = 0; b < rest_.size(); ++b) {
        const float l = glm::distance(local[P_.beams[b].first], local[P_.beams[b].second]);
        if (std::isfinite(l) && l > 0.01f) rest_[b] = l;
        if (brace_[b]) brace_[b]=(rest[b]>=1.31f*rest0_[b] || l>=1.31f*rest0_[b]) ? 2:1;
    }
    for (int w=0;w<4;++w) {
        arms_[w]=bent_steer_[w]=0;
        corner_[w]={};
        hub_[w]={};
        scale_[w]=1;
    }
    engine_slack_=0;
    gearbox_slack_=coupling_loss_=0;
    for (auto& stay:stays_) {
        stay.torn=false; stay.rest=stay.original;
        stay.yield(glm::distance(local[stay.a],local[stay.b]));
    }
    for (auto& loss:aero_loss_) loss=0;
    frame();
    update_hardpoints();
    wake();
}

float Car::max_beam_strain() const {
    float m = 0.0f;
    for (size_t b = 0; b < P_.beams.size(); ++b)
        if (brace_[b]!=2) m = std::max(m, std::abs(glm::distance(x_[P_.beams[b].first], x_[P_.beams[b].second]) - rest_[b]) / rest_[b]);
    return m;
}

bool Car::finite() const {
    for (size_t i = 0; i < x_.size(); ++i) if (!finite3(x_[i]) || !finite3(v_[i])) return false;
    return finite3(c_) && std::isfinite(skin_.energy());
}

}  // namespace vibe::cage_car

namespace vibe::cage_car {

// THE CHASSIS' LIVE FLEX, for the drawn body (cube.vert "A DRIVEN CAR'S LIVE FLEX"): in the car's
// rigid frame, each station's roll against how it was built (left to right, sill and roof pairs)
// fitted by a line along the car - the twist, radians per metre - and each station's height
// against how it was built fitted by a parabola - the bend, metres per metre squared - both about
// the centre of mass's z.
void Car::compute_flex() {
    const size_t N = ns_;
    const int S = int(N / 4);
    flex_ = glm::vec4(0.0f, 0.0f, c0_.z, c0_.y);
    if (S < 3) return;
    const glm::mat3 Rt = glm::transpose(R_);
    float sz = 0.0f, st = 0.0f, szz = 0.0f, szt = 0.0f;
    glm::mat3 A(0.0f); glm::vec3 b(0.0f);
    for (int s = 0; s < S; ++s) {
        glm::vec3 l[4], r[4];
        for (int k = 0; k < 4; ++k) { l[k] = Rt * (x_[size_t(4 * s + k)] - c_) + c0_; r[k] = x0_[size_t(4 * s + k)]; }
        const float th = 0.5f * ((std::atan2(l[1].y - l[0].y, l[1].x - l[0].x) - std::atan2(r[1].y - r[0].y, r[1].x - r[0].x)) +
                                 (std::atan2(l[3].y - l[2].y, l[3].x - l[2].x) - std::atan2(r[3].y - r[2].y, r[3].x - r[2].x)));
        float dy = 0.0f, z = 0.0f;
        for (int k = 0; k < 4; ++k) { dy += 0.25f * (l[k].y - r[k].y); z += 0.25f * r[k].z; }
        z -= c0_.z;
        sz += z; st += th; szz += z * z; szt += z * th;
        const glm::vec3 row(1.0f, z, z * z);
        A += glm::mat3(row * row.x, row * row.y, row * row.z);
        b += row * dy;
    }
    const float n = float(S);
    const float den = szz - sz * sz / n;
    const float twist = den > 1e-6f ? (szt - sz * st / n) / den : 0.0f;
    const float detA = glm::determinant(A);
    const float bend = std::abs(detA) > 1e-9f ? (glm::inverse(A) * b).z : 0.0f;
    if (std::isfinite(twist) && std::isfinite(bend)) flex_ = glm::vec4(std::clamp(twist, -0.2f, 0.2f), std::clamp(bend, -0.2f, 0.2f), c0_.z, c0_.y);
}

}  // namespace vibe::cage_car

namespace vibe::cage_car {

float Car::energy(bool beams) const {
    double e = skin_.energy()+panels_.energy();
    for (size_t i = 0; i < x_.size(); ++i) e += 0.5 * m_[i] * double(glm::dot(v_[i], v_[i])) + m_[i] * grav_ * double(org_.y + x_[i].y);
    for (int w = 0; w < 4; ++w) {
        e += 0.5 * double(Iw_[w] > 0.0f ? Iw_[w] : wI_) * double(wspin_[w]) * double(wspin_[w]);
        { const double c = double(nat_[w] - wheel_[w].len); e += 0.5 * double(kw_[w]) * c * c; }      // (in the air too: a preloaded spring holds its preload)
    }
    for (size_t b = 0; beams && b < P_.beams.size(); ++b) {
        if (brace_[b]==2) continue;
        const double dl = double(glm::distance(x_[P_.beams[b].first], x_[P_.beams[b].second]) - rest_[b]);
        e += 0.5 * double(P_.chassis_k) * dl * dl;
    }
    return float(e);
}

}  // namespace vibe::cage_car

namespace vibe::cage_car {

bool Car::take_bent(std::vector<glm::vec3>& local, std::vector<float>& rest) {
    if (!shape_dirty_ || morph_t_ > 0.0f) return false;
    shape_dirty_ = false;
    const glm::mat3 Rt = glm::transpose(R_);
    local.resize(ns_);
    for (size_t i = 0; i < ns_; ++i) local[i] = Rt * (x_[i] - c_) + c0_;
    rest = rest_;
    for (size_t i=0;i<rest.size();++i) if (brace_[i]==2) rest[i]=1.32f*rest0_[i];
    return true;
}

}  // namespace vibe::cage_car

namespace vibe::cage_car {

bool Car::take_overload(std::vector<float>& per_point, std::vector<glm::vec3>& local, std::vector<float>* per_beam) {
    bool any = false;
    for (float o : over_) any |= o > 0.0f;
    if (!any) return false;
    per_point = over_;
    std::fill(over_.begin(), over_.end(), 0.0f);
    if (per_beam) *per_beam = over_b_;
    std::fill(over_b_.begin(), over_b_.end(), 0.0f);
    const glm::mat3 Rt = glm::transpose(R_);
    local.resize(ns_);
    for (size_t i = 0; i < ns_; ++i) local[i] = Rt * (x_[i] - c_) + c0_;
    return true;
}

}  // namespace vibe::cage_car

namespace vibe::cage_car {

// A CORNER AND ITS SHARE OF THE HIDDEN CORE (2026-12-04, round 3): the core is held at a mix of its station's corners,
// so what moves one corner from outside - a contact, a blow - moves the core by the corner's weight in that mix: the
// corner's mass as a push meets it is its own and that share of the core's.
float Car::tied_m(size_t n) const {
    const size_t s = n / 4;
    return (n < ns_ && s < core_w_.size()) ? m_[n] + core_w_[s][int(n % 4)] * m_[ns_ + s] : m_[n];
}
void Car::tie_add(size_t n, glm::vec3 d, std::vector<glm::vec3>& to) const {
    to[n] += d;
    const size_t s = n / 4;
    if (n < ns_ && s < core_w_.size()) to[ns_ + s] += core_w_[s][int(n % 4)] * d;
}

void Car::local_impulse(
glm::vec3 J, glm::vec3 at, float radius) {
    if (!finite3(J) || !finite3(at) || radius <= 0.0f) return;
    const glm::vec3 p = at - org_;
    std::vector<float> w(x_.size(), 0.0f);
    float ws = 0.0f;
    for (size_t i = 0; i < ns_; ++i) {
        const float d = glm::distance(x_[i], p);
        if (d >= radius) continue;
        const float k = 1.0f - d / radius;
        w[i] = k * k * tied_m(i); ws += w[i];
    }
    if (ws <= 0.0f) { impulse(J, at); return; }
    // (a corner moves with its share of the hidden core, as a contact moves it: on the light corner alone the same
    //  blow drove a door in twice as far - 0.84 m against 0.42 m, an equal car at 60 km/h, round 3)
    for (size_t i = 0; i < ns_; ++i) if (w[i] > 0.0f) tie_add(i, J * (w[i] / ws) / tied_m(i), v_);
    blow_t_ = 0.3f;
    wake();
}

}  // namespace vibe::cage_car

namespace vibe::cage_car {

void Car::morph_to(const std::vector<glm::vec3>& local, float seconds) {
    if (local.size() != ns_) return;
    bent_ = true;
    morph_ = with_core(local);      // (the shell's shape; the core follows it)
    morph_t_ = std::max(seconds, 1e-3f);
    wake();
}

}  // namespace vibe::cage_car

namespace vibe::cage_car {

// THE CORE'S SHAPE: the shell's points and, after them, each core point at its station's mix of corners.
std::vector<glm::vec3> Car::with_core(const std::vector<glm::vec3>& shell) const {
    std::vector<glm::vec3> o(shell);
    for (size_t s = 0; s < core_w_.size() && shell.size() == ns_; ++s) {
        glm::vec3 p(0.0f);
        for (int k = 0; k < 4; ++k) p += core_w_[s][k] * shell[4 * s + size_t(k)];
        o.push_back(p);
    }
    return o;
}

// THE CORE HELD (a position constraint, solved with the beams): each core point is where its mix of its station's
// four corners says. The correction is shared by the inverse masses, so it moves no centre of mass and adds no
// spin; the core follows a dent of its station and adds nothing that resists one.
void Car::solve_core() {
    for (size_t s = 0; s < core_w_.size(); ++s) {
        const size_t c = ns_ + s, b = 4 * s;
        const glm::vec4 cw = core_w_[s];
        glm::vec3 mix(0.0f);
        float den = im_[c];
        for (int k = 0; k < 4; ++k) { mix += cw[k] * x_[b + size_t(k)]; den += cw[k] * cw[k] * im_[b + size_t(k)]; }
        glm::vec3 C = x_[c] - mix;
        // A torn powertrain mount allows its existing core mass to move
        // independently until it bears against the surrounding structure.
        const float slack=s==engine_station_ ? engine_slack_:s==gearbox_station_ ? gearbox_slack_:0.f;
        if (slack>0) {
            const float travel=glm::length(C);
            // The cradle can slide along the folded rails. The tunnel
            // and subframe stop lateral and vertical movement sooner.
            const auto local=glm::transpose(R_)*C;
            const auto travel2=glm::length(local*glm::vec3(1.65f,1.35f,1.f));
            if (travel2<=slack || travel<1.e-7f) continue;
            C*=1.f-slack/travel2;
        }
        const glm::vec3 lam = C / std::max(den, 1e-12f);
        x_[c] -= im_[c] * lam;
        for (int k = 0; k < 4; ++k) x_[b + size_t(k)] += cw[k] * im_[b + size_t(k)] * lam;
    }
}

}  // namespace vibe::cage_car
