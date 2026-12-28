// PORT SHORESIDE'S OWN LIFE (2026-12-22; the owner: "make it much more realistic and alive ... proper animations and
// sounds"): what the harbour sounds like, placed where it comes from and driven by the same clocks as what moves
// (engine/harbor_crane.h), and the welder's sparks. The files: assets/sounds/harbor/ (generated; loops cross-faded).
//   the quay       water, gulls, ropes: a bed at the water's edge nearest the listener
//   the crane      its motors and wheels with the trolley's and the hoist's speed; the box set down
//   the forklifts  with their speed
//   the cargo ship her horn as she comes in through the heads and before she leaves
//   the trades     the nearest welder (npc.h kWorkWeld) and his sparks, the nearest fitter with a hammer
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/cargo_ship.h"
#include "yachts_city.h"
#include "engine/vk_engine/state/speedboat.h"
#include "engine/cargo_ship.h"
#include "engine/globe.h"
#include "engine/gpu_particles.h"
#include "engine/harbor_crane.h"
#include "engine/log.h"
#include "engine/world_sound.h"
#include "npc/npc.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <utility>

namespace vibe {
namespace {
constexpr glm::vec3 kPort = speedboat::kPlace;
struct Life {
    uint32_t quay = 0, crane = 0, lift[2]{}, weld = 0, hammer = 0;
    float crane_v = 0.0f, last = -1.0f, sparks = 0.0f;
    glm::vec3 weld_at{ 0.0f }, hammer_at{ 0.0f };
} L;
} // namespace

// WHO DRIVES: a worker on each forklift's seat, one in the crane's cab (tools/harbor/harbor_kit.py has the seats). Views after
// the NPC world's own (npc::kMaxViews on, as the story's passengers), moved by the machines' clocks - so the same on every machine.
void YachtsCity::harbor_people_views(std::vector<npc::View>& views) const {
    if (!globe::current().home || glm::distance(glm::vec2(eng.player_.position.x, eng.player_.position.z), glm::vec2(kPort.x, kPort.z)) > 330.0f) return;
    static const bool off = std::getenv("VIBE_NO_NPC") != nullptr;
    if (off || views.empty()) return;
    npc::View none;
    none.kind = npc::Kind::Person; none.hidden = true; none.car = npc::kNoCar; none.pos = glm::vec3(0.0f, -20000.0f, 0.0f);
    while (views.size() < size_t(npc::kMaxViews)) { none.id = uint16_t(views.size()); views.push_back(none); }
    using Part = harbor_crane::Part;
    const float t = eng.anim_time_;
    const glm::vec3 seat[3] = { { 2.0f, 0.95f, -19.67f + harbor_crane::shuttle(Part::LiftA, t).south }, { 15.0f, 0.95f, -19.67f + harbor_crane::shuttle(Part::LiftB, t).south },
                                { 46.45f + harbor_crane::pose(t).travel, 16.16f, -50.70f } };
    for (int i = 0; i < 3; ++i) {
        npc::View v;
        v.id = uint16_t(views.size()); v.kind = npc::Kind::Person; v.pose = npc::Pose::Sit; v.style = npc::kStyleOperator;
        v.look = uint8_t((int(npc::Dress::Worker) << 4) | (3 + 4 * i)); v.car = npc::kNoCar;
        v.pos = kPort + seat[i]; v.aim = v.pos; v.yaw = i == 2 ? 1.5707963f : 0.0f; v.speed = 0.0f;
        views.push_back(v);
    }
}

// The machine's own frame: x to the driver's right, y up, z forward, from the place `harbor_people_views` puts him (the middle of
// the cushion's top). The measures are harbor_kit.py's: forklift() - the wheel, the floor plate - and the crane cab's two consoles.
// (2026-12-28: they played a car driver's clip, the arms held straight out into the air over a wheel that stands much lower.)
bool YachtsCity::harbor_seat(const npc::View& v, glm::mat4& hip, glm::vec3& hand_l, glm::vec3& hand_r, anim::SeatExtras& more) const {
    if (v.pose != npc::Pose::Sit || v.style != npc::kStyleOperator || v.car != npc::kNoCar || npc::dress_of(v.look) != npc::Dress::Worker) return false;
    const glm::vec3 right(std::cos(v.yaw), 0.0f, std::sin(v.yaw)), up(0.0f, 1.0f, 0.0f), fwd(std::sin(v.yaw), 0.0f, -std::cos(v.yaw));
    auto at = [&](float x, float y, float z) { return v.pos + x * right + y * up + z * fwd; };
    auto seat = [&](float z) { hip = glm::mat4(glm::vec4(right, 0.0f), glm::vec4(up, 0.0f), glm::vec4(-fwd, 0.0f), glm::vec4(at(0.0f, 0.10f, z), 1.0f)); };
    auto feet = [&](float x, float floor, float z) {
        more.feet = true;
        more.heel_l = at(-x, floor, z); more.ball_l = at(-x - 0.03f, floor + 0.01f, z + 0.17f);
        more.heel_r = at(x, floor, z);  more.ball_r = at(x + 0.03f, floor + 0.01f, z + 0.17f);
    };
    if (v.pos.y > kPort.y + 5.0f) {      // the crane's cab: a hand on each lever, the feet before the seat
        seat(0.02f); feet(0.13f, -0.36f, 0.36f);
        hand_l = at(-0.50f, 0.52f, 0.17f); hand_r = at(0.50f, 0.52f, 0.17f);
        return true;
    }
    // (he sits on the front of the cushion: the wheel is 70 cm from its middle)
    seat(0.13f); feet(0.13f, -0.495f, 0.56f);
    more.wheel = true; more.hub = at(0.0f, 0.225f, 0.70f); more.axis = glm::normalize(-0.88f * fwd + 0.47f * up);
    const glm::vec3 rim_up = glm::normalize(0.47f * fwd + 0.88f * up);
    hand_l = more.hub - 0.162f * right + 0.02f * rim_up; hand_r = more.hub + 0.162f * right + 0.02f * rim_up;
    return true;
}

void YachtsCity::harbor_life_tick(float dt) {
    if (!eng.world_sound_ || !eng.audio_) return;
    const glm::vec3 ear = eng.player_.eye_position();
    const float away = glm::distance(glm::vec2(ear.x, ear.z), glm::vec2(kPort.x, kPort.z));
    const bool close_by = globe::current().home && away < 900.0f;
    auto voice = [&](uint32_t& h, ClipID clip, const sound_space::Shape& sh, bool on, glm::vec3 at, glm::vec3 vel, float level, float pitch) {
        if (!on || level < 0.003f) { if (h) eng.world_sound_->source_stop(h); h = 0; return; }
        if (!h) h = eng.world_sound_->source_start(clip, sh, true, 0.0f);
        if (h) eng.world_sound_->source_update(h, at, vel, level, pitch);
    };
    // the files, once somebody comes near - or takes a boat anywhere
    const bool boats = eng.speedboats_ != nullptr;
    bool at_boats = false;      // (Gannet Rock's two lie 4 km from the port)
    if (boats && !eng.speedboats_->clips) for (const auto& o : eng.speedboats_->boats) at_boats = at_boats || glm::distance(ear, glm::vec3(o.b.body[3])) < 250.0f;
    if ((close_by || at_boats) && boats && !eng.speedboats_->clips) {
        static const std::pair<ClipID, const char*> kFiles[] = {
            { ClipID::BoatIdle, "boat_idle" }, { ClipID::BoatRun, "boat_run" }, { ClipID::BoatWash, "boat_wash" }, { ClipID::BoatSlap, "boat_slap" }, { ClipID::BoatStart, "boat_start" },
            { ClipID::QuayCrane, "crane" }, { ClipID::QuayContainer, "container" }, { ClipID::QuayHorn, "horn" }, { ClipID::QuayAmbience, "quay" },
            { ClipID::QuayForklift, "forklift" }, { ClipID::QuayWeld, "weld" }, { ClipID::QuayHammer, "hammer" } };
        int n = 0; std::error_code ec;
        for (const auto& [id, name] : kFiles) {
            const std::string path = std::string("assets/sounds/harbor/") + name + ".ogg";
            if (std::filesystem::exists(path, ec)) { eng.audio_->load_clip(id, path); ++n; } else log::warnf("[harbour] %s missing - silent", path.c_str());
        }
        eng.speedboats_->clips = true;
        log::infof("[harbour] %d sounds", n);
    }
    if (!boats || !eng.speedboats_->clips) return;
    const float t = eng.anim_time_, step = 0.1f;
    // ---- the quay: the edge of the land (its east side and the pontoons' heads) nearest the ear
    const glm::vec3 edge(kPort.x + 41.0f, kPort.y - 2.0f, std::clamp(ear.z, kPort.z - 96.0f, kPort.z + 78.0f));
    voice(L.quay, ClipID::QuayAmbience, { 14.0f, 9000.0f, 320.0f }, close_by, edge, {}, 0.55f, 1.0f);
    // ---- the crane
    using Part = harbor_crane::Part;
    const auto p0 = harbor_crane::pose(t), p1 = harbor_crane::pose(t + step);
    const float vx = (p1.travel - p0.travel) / step, vy = (p1.lift - p0.lift) / step;
    const float busy = std::clamp(std::abs(vx) / 1.6f + std::abs(vy) / 0.7f, 0.0f, 1.0f);
    L.crane_v += (busy - L.crane_v) * std::min(1.0f, dt * 3.0f);
    const glm::vec3 trolley = kPort + glm::vec3(46.95f + p0.travel, 18.5f, -43.0f);
    voice(L.crane, ClipID::QuayCrane, { 16.0f, 5200.0f, 420.0f }, close_by, trolley, { vx, vy, 0.0f }, 0.95f * L.crane_v, 0.80f + 0.25f * L.crane_v);
    const auto passed = [&](float period, float at) {      // (this frame crossed `at` seconds of a cycle)
        if (L.last < 0.0f || t < L.last || t - L.last > 1.0f) return false;
        const float a = std::fmod(L.last - at + 1000.0f * period, period), b = std::fmod(t - at + 1000.0f * period, period);
        return b < a;
    };
    // (set down on the stack at 28 s of its minute, taken up again at 32; on the ship again at the minute)
    if (close_by && (passed(60.0f, 27.7f) || passed(60.0f, 59.6f))) eng.world_sound_->play_at(ClipID::QuayContainer, trolley - glm::vec3(0.0f, 9.0f, 0.0f), 1.5f, 0.05f, 0.05f);
    // ---- the forklifts
    for (int i = 0; i < 2; ++i) {
        const Part r = i ? Part::LiftB : Part::LiftA;
        const auto a = harbor_crane::shuttle(r, t), b = harbor_crane::shuttle(r, t + step);
        const float v = (b.south - a.south) / step;
        voice(L.lift[i], ClipID::QuayForklift, { 5.0f, 6000.0f, 150.0f }, close_by, kPort + glm::vec3(i ? 15.0f : 2.0f, 1.0f, -20.0f + a.south), { 0.0f, 0.0f, v },
              0.14f + 0.42f * std::clamp(std::abs(v) / 4.5f, 0.0f, 1.0f), 0.82f + 0.07f * std::abs(v));
    }
    // ---- the cargo ship's horn: coming up to the heads, and a quarter of a minute before she casts off
    if (globe::current().home && away < 1500.0f && (passed(cargo_ship::kPeriod, cargo_ship::kHornIn) || passed(cargo_ship::kPeriod, cargo_ship::kHornOut)))
        eng.world_sound_->play_at(ClipID::QuayHorn, glm::vec3(eng.sys<CargoShipSys>().cargo_ship_at()) + glm::vec3(26.0f, 20.0f, 0.0f), 2.6f, 0.0f, 0.0f);
    L.last = t;
    // ---- the trades
    const npc::View *weld = nullptr, *fit = nullptr; float wd = 160.0f, fd = 160.0f;
    if (close_by) for (const npc::View& v : eng.npc_views_) {
        if (v.hidden || v.kind != npc::Kind::Person || v.pose != npc::Pose::Work) continue;
        const float d = glm::distance(v.pos, ear);
        if (v.style == npc::kWorkWeld && d < wd) { wd = d; weld = &v; }
        if (v.style == npc::kWorkFit && d < fd) { fd = d; fit = &v; }
    }
    if (weld) L.weld_at = weld->pos + glm::vec3(std::sin(weld->yaw) * 0.62f, 0.32f, -std::cos(weld->yaw) * 0.62f);
    if (fit) L.hammer_at = fit->pos + glm::vec3(std::sin(fit->yaw) * 0.5f, 1.4f, -std::cos(fit->yaw) * 0.5f);
    // (he welds a run of 4 - 7 s and looks at it for two)
    const float run = std::fmod(t, 8.7f); const bool arc = weld && run < 6.4f;
    voice(L.weld, ClipID::QuayWeld, { 4.0f, 9000.0f, 160.0f }, arc, L.weld_at, {}, 0.55f, 1.0f);
    voice(L.hammer, ClipID::QuayHammer, { 6.0f, 9000.0f, 240.0f }, fit != nullptr, L.hammer_at, {}, 0.55f, 1.0f);
    if (arc && wd < 130.0f && dt > 0.0f && gpup::on()) {
        gpup::Burst b; b.kind = gpup::Spark; b.count = gpup::take_rate(L.sparks, 150.0f, dt); b.pos = L.weld_at; b.pos_jit = glm::vec3(0.015f);
        b.vel = glm::vec3(0.0f, 1.7f, 0.0f); b.vel_jit = 2.1f; b.size = 0.006f; b.life = 0.7f; b.life_jit = 0.5f; b.color = glm::vec3(1.0f, 0.72f, 0.38f); b.opacity = 1.6f; b.floor_y = L.weld_at.y - 0.32f;
        if (b.count) gpup::emit(b);
        gpup::Burst g; g.kind = gpup::Flame; g.count = eng.frame_number_ % 2 == 0 ? 1 : 0; g.pos = L.weld_at; g.size = 0.035f; g.size_jit = 0.5f; g.life = 0.06f; g.color = glm::vec3(0.0f); g.opacity = 2.2f; g.floor_y = b.floor_y;
        if (g.count) gpup::emit(g);
    }
}

} // namespace vibe
