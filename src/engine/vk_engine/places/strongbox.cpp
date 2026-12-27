// THE METAL BOX IN THE OLD CABIN (2026-12-25; the owner: "in the shed near the volcano make a metal box. we can open it. make an
// animation when we open the box. a shot is shown from above, we see the contents. in this box is a pistol. use E to open it").
// The rules - the latches, the lid, the camera's way, what Use does - are game/strongbox.h (tests/test_strongbox.cpp). This file:
// where it stands, its moving parts, the camera over it, the pistol in it (the game's own model, taken like a stand's), the prompt.
// The model: tools/shed/make_box.py -> levels/city/places/old_shed/box.mesh; its materials are the package's (place.pkg).
//
// THE LANTERN (2026-12-25, the owner: "in the shed near volcano there is light. but under the shed the light is there as well. if we are
// further away it suddently goes away. make it just dark in the shed. add a small lantarr which we can turn on with e"). The cabin has no
// lights of its own any more. The lantern on its tie beam (make_shed.py) is lit and put out with Use: one small lamp with real shadows, so
// the boards hold its light in; it dims over 60 .. 130 m instead of going out, and stays lit when he walks away.
// Each machine has its own: nothing of it goes over the network. The pistol taken is saved (game/inventory.h); the lid is not.
// Hooks: VIBE_TEST_LANTERN=<frame> lights the lantern at that frame.
//        VIBE_TEST_BOX=<frame>[,<frame of a second Use>] stands the player before it and presses Use at that frame.
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/hud.h"
#include "engine/vk_engine/systems/rest.h"
#include "engine/vk_engine/systems/pilot.h"
#include "engine/vk_engine/systems/strongbox.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/systems/speedboats.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/player/gun_fx_api.h"
#include "engine/vk_engine/state/strongbox.h"
#include "engine/vk_engine/state/lights.h"
#include "engine/vk_engine/ui/hud_style.h"
#include "engine/place_package.h"
#include "engine/resource.h"
#include "engine/world_places.h"
#include "engine/log.h"
#include "engine/audio.h"
#include "engine/world_sound.h"
#include "game/level.h"
#include "game/strongbox.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <future>
#include <vector>

namespace vibe {
namespace {
constexpr const char* kPlace = "old_shed";
constexpr float kDraw = 32.f, kRead = 90.f;                         // m: drawn, read (the cabin's `inside` goes out at 55, behind its walls)
constexpr float kHingeZ = -.150f, kHingeY = .1905f;                 // make_box.py: the lid's line, the latches' line
constexpr float kLatchZ = .158f, kLatchY = .212f;
// On the wooden chest in the corner by the door, whose lid slopes 4 degrees (make_shed.py: at(-1.72,1.22), hinge (0,.20,.385)).
glm::mat4 box_frame(glm::vec3 at) {
    glm::mat4 m = glm::translate(glm::mat4(1.f), at + glm::vec3(-1.72f, .385f, -1.42f));
    m = glm::rotate(m, glm::radians(-4.f), glm::vec3(1, 0, 0));
    return glm::rotate(glm::translate(m, glm::vec3(0.f, .0245f, .200f)), glm::radians(3.f), glm::vec3(0, 1, 0));
}
glm::mat4 about(float y, float z, float deg) {
    return glm::translate(glm::mat4(1.f), glm::vec3(0, y, z)) * glm::rotate(glm::mat4(1.f), glm::radians(deg), glm::vec3(1, 0, 0)) *
           glm::translate(glm::mat4(1.f), glm::vec3(0, -y, -z));
}
}  // namespace

struct VulkanEngine::StrongboxState {
    enum Part : int { Body, Lid, Latch, In };
    game::Strongbox box;
    std::future<std::vector<game::MeshGroup>> reading;
    bool asked = false, near_ = false, look = false;                 // look: he can use it now (the prompt)
    std::vector<CastleMeshGpu> parts, draw;
    std::vector<int> part;
    glm::mat4 frame{1.f}, lid{1.f}, latch{1.f};
    glm::vec3 at{0.f};
    glm::vec3 eye{0.f}; float yaw = 0.f, pitch = 0.f;                // where he looked from: the camera leaves from there and comes back
    bool away = false, was_holstered = false, took = false;
    // the lantern
    bool lit = false, at_lantern = false;                            // at_lantern: he can use it now
    float glow = 0.f, flicker = 1.f, far_k = 1.f;                    // glow: 0 out .. 1 burning
    std::vector<CastleMeshGpu> flame;                                // made when it is first lit
};
constexpr glm::vec3 kFlame{ -.15f, 1.735f, -.02f };                 // make_shed.py: the lantern at (-.15, .02, 1.60), its burner 11 cm up

// The flame: a drop 5 cm high, bright in the middle.
static game::LevelMesh flame_mesh() {
    game::LevelMesh m;
    const float r[] = { .0035f, .0085f, .0105f, .0085f, .0045f, .0004f }, y[] = { 0.f, .007f, .016f, .028f, .040f, .052f };
    m.bmin = glm::vec3(1e9f); m.bmax = glm::vec3(-1e9f);
    for (int i = 0; i < 6; ++i) for (int k = 0; k < 12; ++k) {
        const float a = 6.2831853f * float(k) / 12.f;
        const glm::vec3 n(std::cos(a), .2f, std::sin(a)), p(std::cos(a) * r[i], y[i], std::sin(a) * r[i] * .55f);
        m.verts.push_back({ p, glm::normalize(n), 0.f, 0.f });
        m.bmin = glm::min(m.bmin, p); m.bmax = glm::max(m.bmax, p);
    }
    for (uint32_t i = 0; i < 5; ++i) for (uint32_t k = 0; k < 12; ++k) {
        const uint32_t a = i * 12 + k, b = i * 12 + (k + 1) % 12;
        m.idx.insert(m.idx.end(), { a, a + 12, b, b, a + 12, b + 12 });
    }
    m.tex_albedo = m.tex_normal = -1; m.relief = 0.f; m.clean = true;
    m.tint = m.fallback = glm::vec3(1.f, .62f, .24f);
    m.emissive = glm::vec3(9.f, 5.0f, 1.7f); m.full_emissive = m.lit_by_day = true;
    return m;
}

void StrongboxSys::strongbox_destroy() {
    if (!eng.strongbox_) return;
    if (eng.strongbox_->reading.valid()) eng.strongbox_->reading.wait();
    eng.sys<PackagesSys>().destroy_mesh_parts(eng.strongbox_->parts); eng.sys<PackagesSys>().destroy_mesh_parts(eng.strongbox_->flame);
    delete eng.strongbox_; eng.strongbox_ = nullptr;
}

bool  StrongboxSys::strongbox_busy() const { return eng.strongbox_ && eng.strongbox_->box.busy(); }
float StrongboxSys::strongbox_look() const { return eng.strongbox_ ? eng.strongbox_->box.view() : 0.f; }
void  StrongboxSys::strongbox_walk_away() { if (eng.strongbox_) eng.strongbox_->away = true; }

// While he looks in: a soft light as if the door stood behind him - the corner is the darkest place of the cabin, and the lens is over the box.
static glm::vec3 g_box_light{0.f}, g_box_mid{0.f};
static glm::vec4 g_lantern{0.f};                                     // where it burns, and how strongly (0: out)
void strongbox_light_add_(float look) {
    if (g_lantern.w > .002f) {
        LightIn L;
        L.pos = glm::vec3(g_lantern); L.reach = 7.f; L.falloff = 3.f; L.size = .035f; L.flags = kVlShadow | kVlFine;
        L.col = glm::vec3(1.f, .60f, .27f) * (3.4f * g_lantern.w);
        light_list_add(L);
    }
    if (look <= .01f) return;
    LightIn L;
    L.pos = g_box_light; L.reach = 2.6f; L.falloff = 2.f; L.size = .28f; L.flags = kVlShadow | kVlFine;
    L.col = glm::vec3(1.f, .90f, .76f) * (5.0f * look);
    L.dir = glm::normalize(g_box_mid - g_box_light); L.cos_outer = std::cos(glm::radians(48.f)); L.cos_inner = std::cos(glm::radians(20.f));
    light_list_add(L);
}

void StrongboxSys::strongbox_tick(float dt) {
    g_lantern.w = 0.f;
    if (!globe::current().home) return;
    static const places::Place* pl = places::home().find(kPlace);
    if (!pl || !pl->has_at) return;
    const glm::vec3 eye = eng.player_.eye_position();
    const float far_ = glm::distance(eye, pl->at);
    if (!eng.strongbox_) { if (far_ > kRead) return; eng.strongbox_ = new StrongboxState(); }
    StrongboxState& S = *eng.strongbox_;
    S.at = pl->at;
    if (!S.asked && far_ < kRead) {
        S.asked = true;
        if (const auto* pk = place_package::open(kPlace))
            S.reading = std::async(std::launch::async, [path = res::resolve(pk->uri("box.mesh"))] { return game::load_mesh_groups(path.c_str()); });
    }
    if (S.reading.valid() && S.reading.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        const auto* pk = place_package::open(kPlace);
        for (auto& g : S.reading.get()) {
            const size_t dot = g.name.find('.');
            const std::string set = g.name.substr(0, dot), mat = dot == std::string::npos ? g.name : g.name.substr(dot + 1);
            if (const auto* m = pk ? pk->material("", mat) : nullptr) {
                g.mesh.tex_albedo = g.mesh.tex_normal = m->tex; g.mesh.tint = g.mesh.fallback = m->tint;
            }
            g.mesh.relief = 0.f;
            S.parts.push_back(eng.sys<PackagesSys>().make_mesh_part(g.mesh));
            S.parts.back().articulated = true;
            S.part.push_back(set == "lid" ? StrongboxState::Lid : set == "latch" ? StrongboxState::Latch : set == "in" ? StrongboxState::In : StrongboxState::Body);
        }
        eng.sys<PackagesSys>().build_mesh_part_blas(S.parts);
        if (S.parts.empty()) log::warn("[box] assets/places/old_shed/box.mesh missing (blender -b --python tools/shed/make_box.py)");
    }
    static const char* light_at = std::getenv("VIBE_TEST_LANTERN");  // VIBE_TEST_LANTERN=<frame>: tests - the old cabin's lantern is lit at that frame
    if (light_at && int(eng.frame_number_) == std::atoi(light_at)) S.lit = true;
    S.glow += glm::clamp((S.lit ? 1.f : 0.f) - S.glow, -5.f * dt, 2.2f * dt);
    S.flicker = 1.f + .035f * std::sin(eng.anim_time_ * 7.3f) * std::sin(eng.anim_time_ * 3.1f + 1.f) + .02f * std::sin(eng.anim_time_ * 19.f);
    S.far_k = 1.f - glm::smoothstep(60.f, 130.f, far_);
    g_lantern = glm::vec4(S.at + kFlame, S.glow * S.flicker * S.far_k);
    if (S.lit && S.flame.empty()) { S.flame.push_back(eng.sys<PackagesSys>().make_mesh_part(flame_mesh())); S.flame[0].articulated = true; }
    if (!S.flame.empty()) {
        auto& f = S.flame[0];
        f.xf_prev = f.xf;
        f.xf = glm::scale(glm::translate(glm::mat4(1.f), S.at + kFlame - glm::vec3(0.f, .018f, 0.f)), glm::vec3(.6f + .4f * S.glow, (.25f + .75f * S.glow) * (2.f - S.flicker), .6f + .4f * S.glow));
        f.bmin = S.at + kFlame - glm::vec3(.1f); f.bmax = S.at + kFlame + glm::vec3(.1f);
    }
    S.draw.clear(); S.look = false; S.at_lantern = false;
    S.near_ = far_ < kDraw && !S.parts.empty();
    if (!S.near_) { S.box.look = false; S.box.cam = 0.f; return; }

    const bool was_busy = S.box.busy();
    if (eng.state_ == State::Playing && S.box.step(dt, S.away) && eng.world_sound_) eng.world_sound_->play_at(ClipID::Door2, S.at + glm::vec3(-1.72f, .6f, -1.2f), .55f);
    S.away = false;
    if (was_busy && !S.box.busy()) {                                  // back at his own eyes: what he took is in his hand
        eng.holstered_ = S.took ? false : S.was_holstered;
        S.took = false;
    }
    S.frame = box_frame(S.at);
    const glm::mat4 lid = S.frame * about(kHingeY, kHingeZ, -S.box.lid_deg());
    // (the latches hang on the lid's rim: they go up with it)
    const glm::mat4 latch = lid * about(kLatchY, kLatchZ, -S.box.latch_deg());
    const glm::vec3 mid(S.frame * glm::vec4(0, .2f, 0, 1));
    for (size_t i = 0; i < S.parts.size(); ++i) {
        if (S.part[i] == StrongboxState::In && S.box.lid_deg() <= 0.f) continue;       // (shut: nobody sees it)
        CastleMeshGpu g = S.parts[i];
        const bool l = S.part[i] == StrongboxState::Lid, t = S.part[i] == StrongboxState::Latch;
        g.xf = l ? lid : t ? latch : S.frame;
        g.xf_prev = S.lid == glm::mat4(1.f) ? g.xf : l ? S.lid : t ? S.latch : S.frame;
        g.bmin = mid - glm::vec3(.6f); g.bmax = mid + glm::vec3(.6f);
        S.draw.push_back(g);
    }
    S.lid = lid; S.latch = latch;

    g_box_mid = mid; g_box_light = glm::vec3(S.frame * glm::vec4(-.42f, .95f, .48f, 1.f));
    // Within reach, looked at, and in the same room: the walls are 4 cm of board.
    const glm::vec3 in = eye - S.at, to = mid - eye;
    const float d = glm::length(to);
    S.look = !S.box.busy() && !eng.jeep_driving() && eng.jeep_ride_ < 0 && !eng.sys<PilotSys>().pilot_flying() && !eng.sys<SpeedboatsSys>().boat_driving() && !eng.fly_mode_ && !eng.terrain_edit_mode_ && !eng.sys<RestSys>().seat_busy() && !eng.sys<RestSys>().sleep_busy() &&
             std::abs(in.x) < 2.07f && std::abs(in.z) < 1.60f && in.y > 0.f && in.y < 2.4f && d < 2.1f && glm::dot(eng.player_.forward(), to / std::max(d, 1e-3f)) > .80f;

    const glm::vec3 up = S.at + kFlame - eye;
    const float ld = glm::length(up);
    S.at_lantern = !S.look && !S.box.busy() && !eng.jeep_driving() && eng.jeep_ride_ < 0 && !eng.sys<PilotSys>().pilot_flying() && !eng.sys<SpeedboatsSys>().boat_driving() && !eng.fly_mode_ && !eng.terrain_edit_mode_ && !eng.sys<RestSys>().seat_busy() && !eng.sys<RestSys>().sleep_busy() &&
                   std::abs(in.x) < 2.07f && std::abs(in.z) < 1.60f && in.y > 0.f && in.y < 2.4f && ld < 2.0f && glm::dot(eng.player_.forward(), up / std::max(ld, 1e-3f)) > .80f;

    static const char* test = std::getenv("VIBE_TEST_BOX");           // VIBE_TEST_BOX=<frame>[,<frame>]: tests - before the cabin's metal box, Use pressed at those frames
    if (test) {
        const int f = int(eng.frame_number_), a = std::atoi(test);
        const char* c = std::strchr(test, ',');
        const int b = c ? std::atoi(c + 1) : -1;
        if (f >= a - 30 && f <= a && !S.box.busy()) {
            const glm::vec3 stand = S.at + glm::vec3(-1.05f, .95f, -.45f);
            eng.player_.position = eng.prev_player_position_ = stand; eng.player_.velocity = glm::vec3(0.f);
            const glm::vec3 v = mid - eng.player_.eye_position();
            eng.player_.yaw = std::atan2(v.x, -v.z); eng.player_.pitch = std::atan2(v.y, glm::length(glm::vec2(v.x, v.z)));
        }
        if (f == a) S.look = true;
        if (f == a || f == b) strongbox_use();
    }
    if (S.box.busy()) { eng.player_.yaw = S.yaw; eng.player_.pitch = S.pitch; }        // (his head waits where it was)
}

bool StrongboxSys::strongbox_use() {
    if (!eng.strongbox_ || eng.state_ != State::Playing) return false;
    StrongboxState& S = *eng.strongbox_;
    if (S.at_lantern) {
        S.lit = !S.lit;
        if (eng.world_sound_) eng.world_sound_->play_at(ClipID(int(ClipID::ReloadFirst) + 7), S.at + kFlame, .22f);
        log::infof("[box] the lantern %s", S.lit ? "lit" : "out");
        return true;
    }
    if (!S.box.busy() && !S.look) return false;
    const bool began = !S.box.busy();
    const auto did = S.box.use(eng.inventory_.box_pistol());
    const glm::vec3 mid(S.frame * glm::vec4(0, .2f, 0, 1));
    using Did = game::Strongbox::Did;
    if (did == Did::Opened || did == Did::Looked) {
        if (began) { S.eye = eng.player_.eye_position(); S.yaw = eng.player_.yaw; S.pitch = eng.player_.pitch; S.was_holstered = eng.holstered_; S.took = false; }
        eng.holstered_ = true; eng.airstrike_click_ = false;
        if (did == Did::Opened && eng.world_sound_) {
            eng.world_sound_->play_at(ClipID(int(ClipID::ReloadFirst) + 7), mid, .8f);         // (a catch springing: the pistol's bolt)
            eng.world_sound_->play_at(ClipID::Door1, mid, .35f);
        }
    } else if (did == Did::Took && eng.inventory_.take_box_pistol()) {
        eng.weapon_ = 3; S.took = true; eng.flashlight_on_ = false;
        eng.body_reload_left_ = eng.fire_cooldown_ = eng.recoil_timer_ = eng.muzzle_flash_timer_ = 0.f;
        auto& ammo = gunfx_player_ammo(gunfx::player_slot(3));
        ammo.left = ammo.size;
        if (eng.audio_) eng.audio_->play_local(ClipID(int(ClipID::ReloadFirst) + 6), .6f, .02f, 1.f);
    }
    static const char* const kSay[] = { "nothing", "opened", "looked into", "the pistol taken", "left", "shut" };
    log::infof("[box] %s", kSay[int(did)]);
    return true;
}

// Over the box, looking down into it, the lid at the top of the picture. True: `eye` and `view` are the frame's.
bool StrongboxSys::strongbox_view(glm::vec3& eye, glm::mat4& view, float& fov) const {
    if (!strongbox_busy()) return false;
    const StrongboxState& S = *eng.strongbox_;
    const float k = S.box.view();
    if (k <= 0.f) return false;
    const glm::vec3 look(S.frame * glm::vec4(0.f, .06f, -.012f, 1.f));
    // It sinks a little nearer while the lid goes up.
    const float settle = 1.f - std::exp(-1.1f * std::min(S.box.t, 6.f));
    const glm::vec3 over(S.frame * glm::vec4(.03f, 1.02f - .13f * settle, .22f, 1.f));
    const glm::mat4 from = glm::inverse(view);
    const glm::quat q0 = glm::quat_cast(glm::mat3(from));
    const glm::quat q1 = glm::quatLookAt(glm::normalize(look - over), glm::vec3(S.frame * glm::vec4(0, 0, -1, 0)));
    eye = glm::mix(eye, over, k) + glm::vec3(0.f, .10f * std::sin(3.14159265f * k), 0.f);
    view = glm::inverse(glm::translate(glm::mat4(1.f), eye) * glm::mat4_cast(glm::slerp(q0, q1, k)));
    fov = glm::mix(fov, 34.f, k);
    return true;
}

void StrongboxSys::strongbox_parts(std::vector<const CastleMeshGpu*>& out) const {
    if (!eng.strongbox_) return;
    for (const CastleMeshGpu& g : eng.strongbox_->draw) out.push_back(&g);
    if (eng.strongbox_->glow > .02f && eng.strongbox_->far_k > .02f) for (const CastleMeshGpu& g : eng.strongbox_->flame) out.push_back(&g);
}
uint64_t StrongboxSys::strongbox_signature() const {
    if (!eng.strongbox_ || eng.strongbox_->draw.empty()) return 0;
    return 1u + uint64_t(eng.strongbox_->box.lid_deg() * 64.f) + (uint64_t(eng.strongbox_->box.latch_deg() * 16.f + 256.f) << 20);
}

// The pistol on its cloth, until it is taken: on its right side, its barrel to the left.
void StrongboxSys::strongbox_draw(VkCommandBuffer cmd, const glm::mat4& vp) {
    if (!eng.strongbox_ || eng.strongbox_->draw.empty() || !eng.strongbox_->box.open || !eng.inventory_.box_pistol()) return;
    const StrongboxState& S = *eng.strongbox_;
    glm::mat4 lay(1.f);
    lay[0] = glm::vec4(0, -1, 0, 0); lay[1] = glm::vec4(0, 0, -1, 0); lay[2] = glm::vec4(1, 0, 0, 0);
    const glm::mat4 m = S.frame * glm::translate(glm::mat4(1.f), glm::vec3(-.045f, .0185f, .030f)) *
                        glm::rotate(glm::mat4(1.f), glm::radians(14.f), glm::vec3(0, 1, 0)) * lay * weapon_pad_root(3);
    for (const auto& p : eng.pistol_gltf_[0]) {
        if (p.sight_dot) continue;
        VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &p.mesh.vertex_buffer, &offset);
        vkCmdBindIndexBuffer(cmd, p.mesh.index_buffer, 0, VK_INDEX_TYPE_UINT32);
        PushConstants pc{};
        pc.model = m; pc.mvp = vp * m; pc.prev_mvp = eng.prev_view_proj_ * m;
        pc.color = p.base_color; pc.tex_params = glm::vec4(-1.f, -1.f, 1.f, -1.f);
        vkCmdPushConstants(cmd, eng.pipeline_layout_, kPushConstantStages, 0, sizeof(pc), &pc);
        vkCmdDrawIndexed(cmd, p.mesh.index_count, 1, 0, 0, 0);
    }
}

void StrongboxSys::strongbox_hud() {
    if (!eng.strongbox_ || eng.state_ != State::Playing) return;
    const StrongboxState& S = *eng.strongbox_;
    const bool pistol = eng.inventory_.box_pistol();
    const char* t = nullptr;
    if (S.box.look) { if (S.box.shown() && S.box.leave < 0.f && S.box.cam >= 1.f) t = pistol ? "TAKE THE PISTOL" : "STEP BACK"; }
    else if (S.at_lantern) t = S.lit ? "PUT OUT THE LANTERN" : "LIGHT THE LANTERN";
    else if (S.look) t = !S.box.open ? "OPEN THE BOX" : pistol ? "LOOK IN THE BOX" : "SHUT THE BOX";
    if (!t) return;
    const ImGuiIO& io = ImGui::GetIO();
    hud::key_prompt(ImGui::GetForegroundDrawList(), eng.font_hud_ ? eng.font_hud_ : ImGui::GetFont(), hud::scale(io.DisplaySize.y), io.DisplaySize.x * .5f,
                    io.DisplaySize.y * (S.box.look ? .86f : .62f), eng.sys<HudSys>().bind_label(Action::Use).c_str(), t);
}

}  // namespace vibe
void strongbox_light_add(float look) { vibe::strongbox_light_add_(look); }      // (lights.cpp declares it at file scope)
