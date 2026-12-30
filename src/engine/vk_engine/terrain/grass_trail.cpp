// The trail: where people and cars have just been, as two textures round the player.
//
// Grass that is walked or driven through leans away and comes back up by itself. For that the
// plants have to know, cheaply and for any number of walkers, where something pushed and which
// way - also a moment AFTER it has passed. This is how the reference game does it (its
// interaction shader GenerateTrailInteractionCS and GenerateTrailHeightAndDeformedTrailCS, read
// from the compiled shaders; this is our own code for it): top-down textures that follow the
// player, drawn again every frame from the last ones.
//
//   256 x 256 texels of 25 cm (a 64 m square).
//   The trail, RGBA16F (scene binding 41; last frame's at 42):
//     .xy  the direction things were pushed in (world x, z; unit length where .w > 0)
//     .z   crushed vegetation in the worn soil (0 intact .. 1 laid flat)
//     .w   how much the plants here are down (0 = standing, 1 = fully pushed over)
//   The heights, RG32F (scene binding 43; last frame's at 44):
//     .x   the underside of the body that pushed here (world y), .y its top
//          (nothing: +1e5, -1e5). A blade reacts only when its root lies between them - less
//          a metre, plus 20 cm: nothing bends under a bridge that is being crossed.
//   Every frame (grass_trail_update, before the world is drawn; shaders/grass_trail.frag and
//   grass_trail_h.frag):
//     - the old pictures are shifted by however many whole texels the window moved,
//     - .w falls off with a half-life of 0.56 s, .z follows the soil's much slower recovery,
//     - every "pusher" (the player on foot, cars, the world's people and their cars: the
//       nearest twelve, a person 0.6 m, a car 2.1 m) stamps a disc: .w climbs under it at the
//       game's rate (faster the faster it moves), direction outward from its middle, turned
//       toward the way it moves; and its underside and top go into the heights, which are
//       kept for as long as the trail is.
//   (The game finds the bodies in a top-down picture of everything that moves; here they are
//   a list.)
//
// Who reads them: scatter.vert (the grass: tuft_cd.glsl - every blade turns about its root
// away from the push). The window's place goes to it in the plant draws' push constants
// (grass_trail_window).
//
// VIBE_NO_GRASS_TRAIL=1: plants stand even above a stored tyre rut.
// VIBE_TEST_TRAIL_R=<m>: the player's disc that wide (test shots with a standing camera).
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/ground.h"
#include "engine/vk_engine/systems/party.h"
#include "engine/vk_engine/systems/car_stream.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/state/taa.h"
#include "engine/vk_engine/state/post_fx.h"
#include "engine/vk_engine/state/jeep.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_initializers.h"
#include "engine/vk_pipelines.h"
#include "npc/npc.h"
#include "engine/soil_tracks.h"
#include "engine/northbank_surface.h"
#include "engine/road_walk.h"
#include "engine/highway.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <string>

namespace vibe {

namespace {
constexpr uint32_t kTrailN     = 256;       // texels a side
constexpr float    kTrailTexel = 0.25f;     // metres a texel
constexpr VkFormat kTrailFormat  = VK_FORMAT_R16G16B16A16_SFLOAT;
constexpr VkFormat kHeightFormat = VK_FORMAT_R32G32_SFLOAT;
constexpr int      kTrailPushers = 12;      // (three matrices of the push-constant block)

bool trail_enabled() {
    static const bool off = std::getenv("VIBE_NO_GRASS_TRAIL") != nullptr;
    return !off && globe::current().home;
}

// The heights' own objects (the engine has one trail; the trail's are members of the engine).
struct TrailHeights {
    VkImage        image[2] = {};           // [0] this frame's (binding 43), [1] last frame's (44)
    VmaAllocation  alloc[2] = {};
    VkImageView    view[2] = {};
    VkSampler      sampler = VK_NULL_HANDLE;
    VkPipeline     pipeline = VK_NULL_HANDLE;
    VkShaderModule frag = VK_NULL_HANDLE;
} g_th;

void make_image(VkDevice dev, VmaAllocator al, VkFormat fmt, VkImage& img, VmaAllocation& alloc, VkImageView& view) {
    VkImageCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = fmt;
    ici.extent = { kTrailN, kTrailN, 1 };
    ici.mipLevels = 1; ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    vk_check(vmaCreateImage(al, &ici, &aci, &img, &alloc, nullptr), "grass trail image");
    VkImageViewCreateInfo vci{};
    vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vci.image = img;
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vci.format = fmt;
    vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    vk_check(vkCreateImageView(dev, &vci, nullptr, &view), "grass trail view");
}
}  // namespace

void GroundSys::init_grass_trail() {
    VkSamplerCreateInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    si.magFilter = VK_FILTER_LINEAR; si.minFilter = VK_FILTER_LINEAR;
    si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    vk_check(vkCreateSampler(eng.device_, &si, nullptr, &eng.grass_trail_sampler_), "grass trail sampler");
    si.magFilter = VK_FILTER_NEAREST; si.minFilter = VK_FILTER_NEAREST;        // (heights are not blended across a body's edge)
    vk_check(vkCreateSampler(eng.device_, &si, nullptr, &g_th.sampler), "grass trail height sampler");
    for (int l = 0; l < 4; ++l) {
        const bool h = l >= 2;
        VkImage& img = h ? g_th.image[l - 2] : eng.grass_trail_image_[l];
        VkImageView& view = h ? g_th.view[l - 2] : eng.grass_trail_view_[l];
        make_image(eng.device_, eng.allocator_, h ? kHeightFormat : kTrailFormat, img, h ? g_th.alloc[l - 2] : eng.grass_trail_alloc_[l], view);
        // (empty and readable from the start: the bindings must be valid before the first frame)
        vkinit::one_time_submit(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_, [&](VkCommandBuffer cb) {
            vkinit::transition_image(cb, img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            VkClearColorValue zero{};
            if (h) { zero.float32[0] = 1e5f; zero.float32[1] = -1e5f; }
            VkImageSubresourceRange all{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
            vkCmdClearColorImage(cb, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero, 1, &all);
            vkinit::transition_image(cb, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        });
        VkDescriptorImageInfo ii{};
        ii.sampler = h ? g_th.sampler : eng.grass_trail_sampler_;
        ii.imageView = view;
        ii.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkWriteDescriptorSet w{};
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = eng.scene_desc_set_;
        w.dstBinding = 41 + uint32_t(l);
        w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w.pImageInfo = &ii;
        vkUpdateDescriptorSets(eng.device_, 1, &w, 0, nullptr);
    }
    std::string sd = VIBE_SHADER_DIR;
    eng.grass_trail_frag_ = vkpipe::load_shader_module(eng.device_, sd + "/grass_trail.frag.spv");
    g_th.frag = vkpipe::load_shader_module(eng.device_, sd + "/grass_trail_h.frag.spv");
    vkpipe::GraphicsPipelineConfig cfg{};
    cfg.vert = eng.taa_->vert_module;            // (the full-screen triangle)
    cfg.layout = eng.pipeline_layout_;
    cfg.cull = VK_CULL_MODE_NONE;
    cfg.depth_test = false;
    cfg.depth_write = false;
    if (eng.grass_trail_frag_) {
        cfg.frag = eng.grass_trail_frag_;
        cfg.color_format = kTrailFormat;
        eng.grass_trail_pipeline_ = vkpipe::build_graphics_pipeline(eng.device_, cfg);
    }
    if (g_th.frag) {
        cfg.frag = g_th.frag;
        cfg.color_format = kHeightFormat;
        g_th.pipeline = vkpipe::build_graphics_pipeline(eng.device_, cfg);
    }
    if (!eng.grass_trail_pipeline_ || !g_th.pipeline) log::warnf("[grass-trail] shader or pipeline missing - plants will not bend");
    else log::info("grass trail built (64 m round the player, 25 cm a texel)");
}

void GroundSys::destroy_grass_trail() {
    if (eng.grass_trail_pipeline_) vkDestroyPipeline(eng.device_, eng.grass_trail_pipeline_, nullptr);
    if (eng.grass_trail_frag_)     vkDestroyShaderModule(eng.device_, eng.grass_trail_frag_, nullptr);
    if (eng.grass_trail_sampler_)  vkDestroySampler(eng.device_, eng.grass_trail_sampler_, nullptr);
    if (g_th.pipeline) vkDestroyPipeline(eng.device_, g_th.pipeline, nullptr);
    if (g_th.frag)     vkDestroyShaderModule(eng.device_, g_th.frag, nullptr);
    if (g_th.sampler)  vkDestroySampler(eng.device_, g_th.sampler, nullptr);
    for (int l = 0; l < 2; ++l) {
        if (eng.grass_trail_view_[l])  vkDestroyImageView(eng.device_, eng.grass_trail_view_[l], nullptr);
        if (eng.grass_trail_image_[l]) vmaDestroyImage(eng.allocator_, eng.grass_trail_image_[l], eng.grass_trail_alloc_[l]);
        eng.grass_trail_view_[l] = VK_NULL_HANDLE; eng.grass_trail_image_[l] = VK_NULL_HANDLE; eng.grass_trail_alloc_[l] = nullptr;
        if (g_th.view[l])  vkDestroyImageView(eng.device_, g_th.view[l], nullptr);
        if (g_th.image[l]) vmaDestroyImage(eng.allocator_, g_th.image[l], g_th.alloc[l]);
    }
    g_th = TrailHeights{};
    eng.grass_trail_pipeline_ = VK_NULL_HANDLE; eng.grass_trail_frag_ = VK_NULL_HANDLE; eng.grass_trail_sampler_ = VK_NULL_HANDLE;
}

// The window as the plant shaders need it: xy = the world x, z of its corner, z = 1 / its side
// in metres, w = 1 when there is a trail to read.
glm::vec4 GroundSys::grass_trail_window() const {
    return glm::vec4(eng.grass_trail_org_.x, eng.grass_trail_org_.y, 1.0f / (float(kTrailN) * kTrailTexel),
                     eng.grass_trail_pipeline_ && g_th.pipeline && trail_enabled() ? 1.0f : 0.0f);
}

// Once a frame, before anything that reads the trail is drawn.
void GroundSys::grass_trail_update(VkCommandBuffer cmd) {
    if (eng.grass_trail_pipeline_ == VK_NULL_HANDLE || g_th.pipeline == VK_NULL_HANDLE) return;
    if (eng.sys<PartySys>().party_sealed()) return;      // (no plant to be seen from a cellar)
    const float dt = std::clamp(eng.anim_time_ - eng.grass_trail_time_, 0.0f, 0.25f);
    eng.grass_trail_time_ = eng.anim_time_;

    // ---- The window: centred on the player, moved in whole texels (so the old pictures are
    // shifted without being blurred) ----
    const glm::vec3 eye = eng.player_.eye_position();
    const glm::vec2 prev_org = eng.grass_trail_org_;
    const float half = 0.5f * float(kTrailN) * kTrailTexel;
    eng.grass_trail_org_ = glm::floor((glm::vec2(eye.x, eye.z) - glm::vec2(half)) / kTrailTexel) * kTrailTexel;

    // ---- The pushers: xz, velocity xz; underside, top; radius. The nearest twelve. ----
    struct Pusher { glm::vec4 p; glm::vec2 h; float r; float d2; bool player_car = false; bool air = false; int walker = -1; };
    std::vector<Pusher> all;
    auto add = [&](glm::vec3 p, glm::vec2 vel, float r, float bottom, float top) {
        const float dx = p.x - eye.x, dz = p.z - eye.z;
        // ([marks2 2026-12-05] out to 256 m (soil_tracks.h kStampReach) for the tyre tracks in the world's tiles; the plants'
        //  pushers and the fine window take the nearest only)
        if (std::abs(dx) > soil_tracks::kStampReach || std::abs(dz) > soil_tracks::kStampReach) return;
        all.push_back({ glm::vec4(p.x, p.z, vel.x, vel.y), glm::vec2(bottom, top), r, dx * dx + dz * dz });
    };
    constexpr float kPerson = 0.6f, kCar = 2.1f;        // (0.6 m: the game's radius for its player)
    if (trail_enabled()) {
        // The player on foot (not in a car's seat).
        if (!eng.body_seated_) {
            // (VIBE_TEST_TRAIL_R=<m>: a wider disc, to see the plants round a standing camera go down)
            static const float test_r = std::getenv("VIBE_TEST_TRAIL_R") ? float(std::atof(std::getenv("VIBE_TEST_TRAIL_R"))) : 0.0f;
            add(eye, glm::vec2(eng.player_.velocity.x, eng.player_.velocity.z), test_r > 0.0f ? test_r : kPerson, eye.y - 1.7f, eye.y + 0.1f);
            all.back().walker = npc::kMaxViews;
            // [2026-12-06] in the air (a jump, a fall, free flight) the player leaves no footprints: free flight goes at
            // kilometres a second high up, and a frame's "footprint" was a line of hundreds of metres pressed into the soil
            // field - frames of seconds on the way to space (soil_field.h stamp_one)
            if (!all.empty() && (eng.fly_mode_ || (!eng.player_.on_ground && eng.player_.position.y - 0.9f - eng.sys<CarGroundSys>().people_ground(eye.x, eye.z) > 0.5f))) all.back().air = true;
        }
        // Cars: a disc under the body; their speed from where they were a frame ago.
        static std::vector<glm::vec3> cars_prev;
        std::vector<glm::vec3> cars;
        eng.sys<CarStreamSys>().jeep_positions(cars);
        for (size_t i = 0; i < cars.size(); ++i) {
            const glm::vec3& p = cars[i];
            glm::vec2 vel(0.0f);
            if (cars_prev.size() == cars.size() && dt > 1e-4f) {
                vel = glm::vec2(p.x - cars_prev[i].x, p.z - cars_prev[i].z) / dt;
                if (glm::dot(vel, vel) > 80.0f * 80.0f) vel = glm::vec2(0.0f);      // (put somewhere else, not driven there)
            }
            add(p, vel, kCar, p.y - 1.2f, p.y + 1.0f);
            if (!all.empty() && all.back().r == kCar && all.back().p.x == p.x && all.back().p.y == p.z) all.back().player_car = true;      // ([ruts] its wheels are stamped one by one)
        }
        cars_prev = cars;
        // The people and cars of the world (npc_world.cpp).
        for (const npc::View& v : eng.npc_views_) {
            if (v.hidden) continue;
            const glm::vec2 fw(std::sin(v.yaw), -std::cos(v.yaw));
            const bool car = v.kind == npc::Kind::Car;
            const size_t before = all.size();
            add(v.pos, fw * v.speed, car ? kCar : kPerson, v.pos.y - 0.2f, v.pos.y + (car ? 1.6f : 1.8f));
            if (!car && all.size() > before && v.id < npc::kMaxViews) all.back().walker = v.id;
        }
    }
    std::sort(all.begin(), all.end(), [](const Pusher& a, const Pusher& b) { return a.d2 < b.d2; });
    // Keep the distance order for tyre tracks below. In the grass window
    // reserve the first eight variable-radius slots for nearby vehicles,
    // preferring moving objects over parked cars and seated crowds.
    const Pusher* selected[kTrailPushers] = {};
    int n = 0, vehicles = 0;
    for (bool active : {true, false}) {
        for (const Pusher& p : all) {
            if (n == kTrailPushers || p.d2 > 48.f * 48.f) break;
            if (p.air) continue;
            const bool moving = p.d2 < 9.f || p.p.z*p.p.z + p.p.w*p.p.w > .04f;
            if (moving != active) continue;
            if (p.r > 1.f && vehicles == 8) continue;
            if (p.r > 1.f) ++vehicles;
            selected[n++] = &p;
        }
    }
    std::partition(selected, selected + n, [](const Pusher* p) { return p->r > 1.f; });
    glm::vec4 push[kTrailPushers] = {}, push_h[kTrailPushers] = {};
    float     radius[8] = {};
    for (int i = 0; i < n; ++i) {
        const Pusher& P = *selected[i];
        push[i] = P.p;
        push_h[i] = glm::vec4(P.p.x, P.p.y, P.h.x, P.h.y);
        if (i < 8) radius[i] = P.r;
    }

    // ---- Draw them: into [0], reading last frame's [1]; then keep a copy as the next "last".
    // The trail first: the heights read this frame's trail. ----
    const VkImageLayout RO = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, CA = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    const VkImageLayout TS = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, TD = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    PushConstants pc{};          // (as the two shaders read the block)
    pc.color = glm::vec4(eng.grass_trail_org_, prev_org);
    pc.emissive = glm::vec4(dt, float(n), kTrailTexel, float(kTrailN));
    pc.tex_params = glm::vec4(radius[0], radius[1], radius[2], radius[3]);
    pc.grass_params = glm::vec4(radius[4], radius[5], radius[6], radius[7]);
    for (int pass = 0; pass < 2; ++pass) {
        VkImage*     img  = pass == 0 ? eng.grass_trail_image_ : g_th.image;
        VkImageView* view = pass == 0 ? eng.grass_trail_view_ : g_th.view;
        const glm::vec4* src = pass == 0 ? push : push_h;
        vkinit::transition_image(cmd, img[0], RO, CA);
        VkClearValue cv{};
        VkRenderingAttachmentInfo att = vkinit::color_attachment_info(view[0], &cv, CA);
        VkRenderingInfo ri{};
        ri.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
        ri.renderArea = { {0, 0}, { kTrailN, kTrailN } };
        ri.layerCount = 1;
        ri.colorAttachmentCount = 1;
        ri.pColorAttachments = &att;
        vkCmdBeginRendering(cmd, &ri);
        VkViewport vp{};
        vp.width = float(kTrailN); vp.height = float(kTrailN); vp.minDepth = 0.0f; vp.maxDepth = 1.0f;
        vkCmdSetViewport(cmd, 0, 1, &vp);
        VkRect2D sc{ {0, 0}, { kTrailN, kTrailN } };
        vkCmdSetScissor(cmd, 0, 1, &sc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pass == 0 ? eng.grass_trail_pipeline_ : g_th.pipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, eng.pipeline_layout_, 0, 1, &eng.scene_desc_set_, 0, nullptr);
        for (int i = 0; i < 4; ++i) { pc.mvp[i] = src[i]; pc.model[i] = src[4 + i]; pc.prev_mvp[i] = src[8 + i]; }
        vkCmdPushConstants(cmd, eng.pipeline_layout_, kPushConstantStages, 0, sizeof(PushConstants), &pc);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRendering(cmd);

        vkinit::transition_image(cmd, img[0], CA, TS);
        vkinit::transition_image(cmd, img[1], RO, TD);
        VkImageCopy r{};
        r.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        r.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        r.extent = { kTrailN, kTrailN, 1 };
        vkCmdCopyImage(cmd, img[0], TS, img[1], TD, 1, &r);
        vkinit::transition_image(cmd, img[1], TD, RO);
        vkinit::transition_image(cmd, img[0], TS, RO);
    }

    // ---- Tracks in snow and sand (post_fx.cpp post_fx_tracks): from EVERY body in the window
    // (not only the twelve the plants see), nearest first: a car's four wheels (from its heading,
    // while it moves), a walker only when a foot lands
    // and the parts of a body that fell (ragdoll.cpp), where they lie on the ground. Each a short
    // capsule back along this frame's move, so a fast car leaves an unbroken rut. ----
    {
        std::vector<glm::vec4> trk;
        const size_t cap = 2 * size_t(PostFxState::kTrkMaxStamps);
        // (`press`: the wear it adds to the SOIL a pass - tyre tracks in earth, grass and mud: engine/soil_tracks.h)
        auto stamp = [&](glm::vec2 p, glm::vec2 back, float r, float depth, float press = 0.0f, float most = 0.0f) {
            if (trk.size() + 2 > cap) return;
            trk.push_back(glm::vec4(p, back));
            trk.push_back(glm::vec4(r, depth, press, most));      // ([ruts] z: the soil's wear a pass - 0 on a hard road: no tile either -, w: the most wear)
        };
        // The fallen first (few, and they lie still: a hollow the shape of the body).
        for (size_t k = 0; eng.physics_ && k < eng.corpses_.size(); ++k) {
            const Corpse& c = eng.corpses_[k];
            if (!c.rag) continue;
            for (int part = 0; part < kCorpseParts; ++part) {
                glm::vec3 p = c.p0[part]; glm::quat q = c.q0[part];
                eng.physics_->ragdoll_part(c.rag, size_t(part), p, q);
                if (std::abs(p.x - eye.x) > half || std::abs(p.z - eye.z) > half) continue;
                const float r = std::max(c.rad[part], 0.06f);
                // (a part lying on the ground - within its radius and a little of it - presses its capsule in; one held up does not)
                if (p.y - r - eng.sys<CarGroundSys>().people_ground(p.x, p.z) > 0.12f) continue;
                const glm::vec3 ax = (q * glm::inverse(c.q0[part])) * c.half0[part];       // (half the capsule's axis, as corpse_bolt_hits)
                // (in deep snow it lies in a hole down to the ground)
                const float deep = std::max(0.6f * r, snow_at(p.x, p.z, p.y - r));
                stamp(glm::vec2(p.x + ax.x, p.z + ax.z), glm::vec2(2.0f * ax.x, 2.0f * ax.z), snow_feet::mouth(r * 1.15f, deep), deep);
            }
        }
        int hard_n = 0, asked_n = 0; double hard_us = 0.0;      // ([marks3] cars on a hard road / asked, the time the asking took)
        // [ruts 2026-12-05] WHAT KIND OF GROUND a wheel presses (engine/soil_tracks.h press_of: how much a pass, how deep at
        // most): a bridge's deck, a paved pad, the castle road's paving or a road's asphalt - none; the haul road - firm; the
        // race track, the hill track - loose; the open land - a field. Wet (standing water) presses deeper: mud.
        const float puddle = eng.env_ ? eng.env_->ws.puddle : 0.0f;
        // [paving 2026-12-05] the paved places that are no road line - drive pads, the footprints the grass is cut out of
        // (aprons, the launch pad, forecourts, car parks): soil_tracks.h Paving, the drawing's own rectangles
        static soil_tracks::Paving paving;
        static size_t paving_n[2] = { size_t(-1), size_t(-1) };
        static uint64_t paving_gen = ~0ull;      // (the lists are the chart's: pkg_lists_gen counts when they are written again)
        if (paving_n[0] != eng.drive_pads_.size() || paving_n[1] != eng.home_grass_cuts_.size() || paving_gen != eng.sys<PackagesSys>().pkg_lists_gen()) {
            paving_gen = eng.sys<PackagesSys>().pkg_lists_gen();
            paving.pads.clear(); paving.cuts.clear();
            for (const DrivePad& p : eng.drive_pads_) paving.pads.push_back({ p.x0, p.z0, p.x1, p.z1 });
            for (const glm::vec4& c : eng.home_grass_cuts_) paving.cuts.push_back({ std::min(c.x, c.z), std::min(c.y, c.w), std::max(c.x, c.z), std::max(c.y, c.w) });
            paving_n[0] = eng.drive_pads_.size(); paving_n[1] = eng.home_grass_cuts_.size();
        }
        // (2026-12-28: a place's road is a road too. As open land the asphalt took a rut under every wheel, and the front wheels hopped 1 to 2 cm
        //  over the rims of what they had just pressed, ten times a second: the owner, "the car is jumping". y: the wheel's foot)
        auto ground_at = [&](float x, float z, float y = -1e9f) {
            if (sector_road_paved(x, z, y)) return soil_tracks::Ground::Hard;
            // The vegetation cut under the gravel bed also covers the
            // raked top. Only the concrete strips are hard here.
            if (northbank::gravel_at(x,z)>0.f) return soil_tracks::Ground::Gravel;
            bool hard = false, dirt = false, deck = false;
            float wk = 1.0f, road_d = 1e30f;
            if (highway::ready()) {
                float dh = 0.0f;
                deck = highway::deck(x, z, dh);
                dirt = !deck && highway::on_dirt(x, z);
                if (dirt) { float d = 0.0f, h = 0.0f, sa = 0.0f; int line = -1; if (highway::nearest(x, z, 64.0f, d, h, sa, line) && line >= 0) wk = highway::line_width(line); }
                else if (!deck) road_d = highway::distance(x, z);
            }
            if (!deck && !dirt && on_dirt_road(x, z)) { dirt = true; wk = highway::kDirtK; }
            const bool pad = !deck && paving.pad_at(x, z);
            hard = soil_tracks::hard_ground(deck, dirt, road_d, pad, !deck && !pad && !dirt && paving.cut_at(x, z));
            const Road& R = eng.castle_road_;
            if (!hard && R.pts.size() >= 2 && x >= R.paved_bb_min.x - 1.0f && z >= R.paved_bb_min.y - 1.0f && x <= R.paved_bb_max.x + 1.0f && z <= R.paved_bb_max.y + 1.0f) {
                float best = 1e30f;
                for (size_t k = 0; k + 1 < R.pts.size(); ++k) {
                    const glm::vec2 a(R.pts[k].x, R.pts[k].z), ab = glm::vec2(R.pts[k + 1].x, R.pts[k + 1].z) - a;
                    const float u = glm::clamp(glm::dot(glm::vec2(x, z) - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
                    best = std::min(best, glm::length(glm::vec2(x, z) - (a + ab * u)));
                }
                hard = best < R.half_width + 0.2f;
            }
            return soil_tracks::ground_kind(hard, dirt, wk);
        };
        // THE LEGS OF THE PEOPLE NEAR BY, in snow (snow_feet.cpp): theirs need no print a stride.
        snow_feet_marks(trk, cap, dt, [&](float x, float z, float y) { return ground_at(x, z, y) == soil_tracks::Ground::Hard; });
        const bool snowed = eng.env_ && eng.env_->snow > 0.05f;
        const auto legs_of = [&](int walker) {
            const uint32_t who = walker == npc::kMaxViews ? ~0u : uint32_t(walker) + 1u;
            return snowed && std::any_of(legs.begin(), legs.end(), [&](const snow_feet::Legs& l) { return l.who == who; });
        };
        // (a wheel goes down to the ground: 10 cm of it on a road or where little lies, all of it in a drift)
        const auto rut = [&](glm::vec2 p, float ground) { return snowed ? std::max(0.10f, 0.9f * snow_at(p.x, p.y, ground)) : 0.10f; };
        // [ruts 2026-12-05] THE PLAYERS' CARS: each wheel where it is on the car (its body and wheel_pos - the place the physics
        // has it, the same on every machine from the car's replicated pose), at any distance (the other player's ruts must be
        // in this machine's field too: soil_field.h "the same on every machine"), while it touches the ground.
        {
            static std::vector<std::array<glm::vec2, 4>> wprev;
            static std::vector<uint8_t> wok;
            wprev.resize(eng.jeep_all_.size()); wok.resize(eng.jeep_all_.size(), 0);
            for (size_t c = 0; c < eng.jeep_all_.size(); ++c) {
                const JeepState& J = *eng.jeep_all_[c];
                if (!J.posed) { wok[c] = 0; continue; }
                std::array<glm::vec2, 4> now{};
                const float r = std::clamp(0.5f * J.wheel_width, 0.10f, 0.22f);
                const bool live = J.driving || J.net_driven;
                uint8_t contacts = 0;
                bool moved = false;
                for (int k = 0; k < 4; ++k) {
                    if (live && !J.st.wheel_contact[k]) continue;
                    const glm::vec3 w = live ? glm::vec3(J.st.wheel[k][3])
                                            : glm::vec3(J.st.body * glm::vec4(J.wheel_pos[k], 1.0f));
                    contacts |= uint8_t(1u << k);
                    now[size_t(k)] = glm::vec2(w.x, w.z);
                    const glm::vec2 back = now[size_t(k)] - wprev[c][size_t(k)];
                    const float bl = glm::length(back);
                    if (!(wok[c] & (1u << k)) || bl < 1e-4f || bl > 3.0f) continue;  // landing, standing or teleport
                    moved = true;
                    if (w.y - J.wheel_radius - eng.sys<CarGroundSys>().car_ground(w.x, w.z) > 0.25f) continue;      // (in the air over a jump: no rut)
                    const auto ground = ground_at(w.x, w.z, w.y - J.wheel_radius);
                    const float slip = live ? J.tyre_scrub[k] : 0.f;
                    float up = 1.f, lift = 0.f;
                    if (slip > 0.08f && ground == soil_tracks::Ground::Field) {
                        // Only sliding on open land needs the rock test. Use the same slope as tyre grip.
                        const float h = world_ground_height(w.x, w.z, eng.rt_.water_level, 9);
                        const float dx = world_ground_height(w.x + 1.f, w.z, eng.rt_.water_level, 9) - h;
                        const float dz = world_ground_height(w.x, w.z + 1.f, eng.rt_.water_level, 9) - h;
                        up = 1.f / std::sqrt(1.f + dx * dx + dz * dz);
                        lift = w.y - J.wheel_radius - h;
                    }
                    const auto pass = soil_tracks::tyre_pass(ground, puddle, r, slip, up, lift);
                    hard_n += pass.soil.press <= 0.0f ? 1 : 0;
                    const float deep = rut(now[size_t(k)], w.y - J.wheel_radius);
                    stamp(now[size_t(k)], back, pass.radius + snow_feet::kBank * (deep - 0.10f), deep, pass.soil.press, pass.soil.cap);
                }
                asked_n += moved ? 1 : 0;
                wprev[c] = now; wok[c] = contacts;
            }
        }
        // How deep the player stands in it: his pace, the powder at his boots.
        {
            const glm::vec3 p = eng.player_.position;
            const float feet = p.y - game::Player::kHalfExtents.y;
            float deep = 0.0f;
            if (snowed && !eng.body_seated_ && !eng.fly_mode_ && eng.player_.on_ground) {
                const float g = eng.sys<CarGroundSys>().people_ground(p.x, p.z);
                if (feet < g + 0.25f && ground_at(p.x, p.z, feet) != soil_tracks::Ground::Hard) deep = std::max(snow_at(p.x, p.z, g) - std::max(feet - g, 0.0f), 0.0f);
            }
            snow_underfoot += (deep - snow_underfoot) * std::min(dt * 8.0f, 1.0f);
        }
        int n_fine = -1;      // ([marks2] the stamps for the fine window: those of the bodies within it - the nearest come first)
        for (const Pusher& B : all) {
            if (B.player_car) continue;      // ([ruts] stamped above, wheel by wheel)
            if (B.air) continue;             // (the player off the ground: no prints)
            if (n_fine < 0 && B.d2 > 2.0f * half * half) n_fine = int(trk.size() / 2);
            const glm::vec2 pos(B.p.x, B.p.y), vel(B.p.z, B.p.w);
            const float sp = glm::length(vel);
            const glm::vec2 back = vel * dt;
            // [marks3 2026-12-05] a body on a hard road (asphalt, its paving, a ramp, a bridge's deck) claims no tile of the
            // soil's tracks in the world: the highway's traffic had the 64 slots full in seconds (soil_tracks.h claims_tile).
            // [ruts 2026-12-05] and wears no soil: the kind of ground under the car says how much a pass presses.
            soil_tracks::Press pr{ 0.0f, 0.0f };
            if (B.r > 1.0f && sp >= 0.3f) {
                const auto q0 = std::chrono::steady_clock::now();
                pr = soil_tracks::press_of(ground_at(pos.x, pos.y), puddle);
                hard_n += pr.press <= 0.0f ? 1 : 0; ++asked_n;
                hard_us += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - q0).count();
            }
            if (B.r > 1.0f) {
                if (sp < 0.3f) continue;
                const glm::vec2 fw = vel / sp, rt(-fw.y, fw.x);
                for (int k = 0; k < 4; ++k) {
                    const glm::vec2 w = pos + fw * ((k < 2) ? 1.3f : -1.3f) + rt * ((k & 1) ? 0.78f : -0.78f);
                    const float deep = rut(w, B.h.x + 0.2f);
                    stamp(w, back, 0.15f + snow_feet::kBank * (deep - 0.10f), deep, pr.press, pr.cap);   // (a tyre's width, 10 cm deep in snow)
                }
            } else {
                // Plant one sole per stride. Never sweep both feet from frame to frame.
                if (B.walker < 0) continue;
                struct Gait { glm::vec2 last{}; uint64_t frame = 0; bool left = false; };
                static Gait gait[npc::kMaxViews + 1]{};
                auto& g = gait[B.walker];
                const glm::vec2 delta = pos - g.last;
                const float d2 = glm::dot(delta, delta);
                const bool reset = g.frame + 1 != eng.frame_number_ || !g.frame || d2 > 25.f;
                g.frame = eng.frame_number_;
                if (reset) { g.last = pos; continue; }
                const float stride = glm::clamp(.45f + .09f * sp, .55f, 1.25f);
                if (d2 < stride * stride) continue;
                const auto forward = glm::normalize(delta);
                const glm::vec2 right(-forward.y, forward.x);
                const auto sole = pos + right * (g.left ? -.11f : .11f);
                g.left = !g.left;
                g.last = pos;
                // The player has detailed heel and toe relief in the terrain shader.
                const bool own = B.walker == npc::kMaxViews || legs_of(B.walker);
                const float depth = own ? 0.f : snowed ? std::max(.045f, .8f * snow_at(sole.x, sole.y, B.h.x)) : .045f;
                stamp(sole + forward * .085f, forward * .17f, depth > .06f ? snow_feet::mouth(.09f, depth) : .055f, depth,
                      soil_tracks::kFootPress, soil_tracks::wear_for_depth(.02f));
            }
        }
        if (static const bool lg = std::getenv("VIBE_LOG_TRACKS") != nullptr; lg && eng.frame_number_ % 120 == 0) {      // VIBE_LOG_TRACKS=1: every 120 frames the tracks' stamps - bodies, wheel stamps, the nearest car's speed (soil marks)
            int wheels = 0; float near_sp = -1.0f, near_d2 = 1e30f;
            for (size_t i = 0; i + 1 < trk.size(); i += 2) if (trk[i + 1].z > soil_tracks::kFootPress) ++wheels;
            for (const Pusher& B : all) if (B.r > 1.0f && B.d2 < near_d2) { near_d2 = B.d2; near_sp = glm::length(glm::vec2(B.p.z, B.p.w)); }
            log::infof("[tracks] frame %d: %zu bodies, %zu stamps (%d wheels), nearest car %.1f m off at %.1f m/s, dt %.4f, eye (%.1f, %.1f); %d of %d moving cars on a hard road (no tile), %.0f us to ask",
                       int(eng.frame_number_), all.size(), trk.size() / 2, wheels, double(std::sqrt(near_d2)), double(near_sp), double(dt), double(eye.x), double(eye.z), hard_n, asked_n, hard_us);
        }
        eng.pfx_->trk_n_fine = n_fine < 0 ? int(trk.size() / 2) : n_fine;
        eng.post_fx_tracks(cmd, trk, eye);
    }
}

}  // namespace vibe
