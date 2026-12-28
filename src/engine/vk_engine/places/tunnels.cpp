// The tunnels near the camera: systems/tunnels.h, engine/sector_tunnel.h.
#include "engine/vk_engine/systems/tunnels.h"
#include "engine/sector_tunnel.h"
#include "engine/vk_engine/scene_ubo.h"
#include "engine/vk_engine/state/compose.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_initializers.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>

namespace vibe {

void TunnelsSys::fill(SceneUBO& d) {
    constexpr float kSeen = 1500.0f;      // m (further than a road's near model is drawn)
    for (glm::vec4& v : mouth) v = glm::vec4(0.0f);
    if (const auto t = sector_roads::near_tubes().get()) {
        const glm::vec3 eye = eng.current_frame_view_.eye_pos;
        std::array<const sector_roads::Mouth*, 2> best{}; std::array<float, 2> at{ kSeen, kSeen };
        for (const sector_roads::Mouth& m : t->mouths) {
            const float q = glm::distance(eye, m.at);
            if (q < at[0]) { at[1] = at[0]; best[1] = best[0]; at[0] = q; best[0] = &m; } else if (q < at[1]) { at[1] = q; best[1] = &m; }
        }
        for (int i = 0; i < 2; ++i) if (best[size_t(i)]) {
            const sector_roads::Mouth& m = *best[size_t(i)];
            mouth[2 * i] = glm::vec4(m.at, m.half + sector_roads::kWallOut); mouth[2 * i + 1] = glm::vec4(m.in, sector_roads::kWallTop, 1.0f);
        }
    }
    std::copy(std::begin(mouth), std::end(mouth), std::begin(d.tunnel_mouth));
}

bool TunnelsSys::rect(const glm::mat4& rel_proj, glm::vec3 eye, uint32_t w, uint32_t h, int32_t out[4]) const {
    glm::vec2 lo(1e9f), hi(-1e9f); bool any = false;
    for (int i = 0; i < 2; ++i) if (mouth[2 * i + 1].w > 0.5f) {
        const glm::vec3 at(mouth[2 * i]); const glm::vec2 in(mouth[2 * i + 1]), side(-in.y, in.x); const float X = mouth[2 * i].w + 0.6f;
        int behind = 0;
        glm::vec2 a(1e9f), b(-1e9f);
        for (int k = 0; k < 8; ++k) {
            const glm::vec2 o = side * (k & 1 ? X : -X) + in * (k & 2 ? 14.0f : -2.0f);
            const glm::vec4 c = rel_proj * glm::vec4(at + glm::vec3(o.x, k & 4 ? sector_roads::kTubeTop + 0.6f : -0.6f, o.y) - eye, 1.0f);
            if (c.w < 0.05f) { ++behind; continue; }
            const glm::vec2 q = (glm::vec2(c) / c.w * 0.5f + 0.5f) * glm::vec2(float(w), float(h));
            a = glm::min(a, q); b = glm::max(b, q);
        }
        if (behind == 8) continue;
        if (behind) { a = glm::vec2(0.0f); b = glm::vec2(float(w), float(h)); }
        lo = glm::min(lo, a); hi = glm::max(hi, b); any = true;
    }
    if (!any || hi.x < 0.0f || hi.y < 0.0f || lo.x > float(w) || lo.y > float(h)) return false;
    out[0] = int32_t(std::max(lo.x - 2.0f, 0.0f)); out[1] = int32_t(std::max(lo.y - 2.0f, 0.0f));
    out[2] = int32_t(std::min(hi.x + 2.0f, float(w))); out[3] = int32_t(std::min(hi.y + 2.0f, float(h)));
    return true;
}

void TunnelsSys::light(VkCommandBuffer cmd, const glm::mat4& from_clip) {
    constexpr float kShare = 0.065f, kReach = 4.0f;      // a tunnel's light against a clear day's; m, how far daylight reaches in
    constexpr float kToDark = 0.85f, kToLight = 0.42f;    // s: how long the eye takes, a good half of the way
    static const bool off = std::getenv("VIBE_NO_TUNNEL_EYE") != nullptr;      // VIBE_NO_TUNNEL_EYE=1: a tunnel's lamps against the sun as they are
    if (off || !eng.compose_->tunnel_pipeline) return;
    const glm::vec3 eye = eng.current_frame_view_.eye_pos;
    const float night = glm::clamp(eng.env_->night >= 0.0f ? eng.env_->night : 1.0f - glm::smoothstep(4.0f, 16.0f, eng.rt_.sun_pitch_deg), 0.0f, 1.0f);
    const float share = std::exp(std::log(kShare) * (1.0f - night));
    const auto t = mouth[1].w > 0.5f ? sector_roads::near_tubes().get() : nullptr;
    bool in = t && t->in(eye - glm::vec3(0.0f, 0.3f, 0.0f));
    float near_mouth = 1e6f;
    for (int i = 0; i < 2; ++i) if (mouth[2 * i + 1].w > 0.5f) {
        const glm::vec3 q = eye - glm::vec3(mouth[2 * i]); const float d = glm::length(q);
        if (d < near_mouth) near_mouth = d;
        // (the opening is the border, as for the pixels: for some metres before it the road still counts as the tunnel's, by the land's height)
        if (d < 20.0f && q.x * mouth[2 * i + 1].x + q.z * mouth[2 * i + 1].y <= 0.0f) in = false;
    }
    const float want = in ? -std::log(share + (1.0f - share) * std::exp(-1.25f * near_mouth / kReach)) : 0.0f, now_ = std::log(gain);
    const double at = glfwGetTime();      // (the clock of the lamps and the water: a film holds it too)
    const float dt = seen_at < 0.0 ? 1e3f : float(at - seen_at);
    const bool jumped = glm::distance(eye, seen_from) > 25.0f + 120.0f * dt;      // (put somewhere else: no eye to get used to it)
    gain = std::exp(jumped ? want : now_ + (want - now_) * (1.0f - std::exp(-dt / (want > now_ ? kToDark : kToLight))));
    seen_from = eye; seen_at = at;
    if (share > 0.97f || (!in && gain < 1.01f && near_mouth > 900.0f)) return;

    struct PC { glm::mat4 inv; glm::vec4 view, eye, gain, mouth[4]; } pc{};
    const VkExtent2D e = eng.render_extent_;
    pc.inv = from_clip; pc.view = { 1.0f / float(e.width), 1.0f / float(e.height), in ? 1.0f : 0.0f, kReach }; pc.eye = glm::vec4(eye, share); pc.gain.x = gain; pc.gain.y = 1.0f + 0.9f * (1.0f - share) * glm::smoothstep(8.0f, 40.0f, near_mouth);
    std::copy(std::begin(mouth), std::end(mouth), std::begin(pc.mouth));
    vkinit::transition_image(cmd, eng.scene_color_image_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    const auto att = vkinit::color_attachment_info(eng.scene_color_view_, nullptr, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    const VkRenderingInfo ri{ .sType = VK_STRUCTURE_TYPE_RENDERING_INFO, .pNext = nullptr, .flags = 0, .renderArea = { {0, 0}, e }, .layerCount = 1, .viewMask = 0,
                              .colorAttachmentCount = 1, .pColorAttachments = &att, .pDepthAttachment = nullptr, .pStencilAttachment = nullptr };
    vkCmdBeginRendering(cmd, &ri);
    const VkViewport vp{ 0.0f, 0.0f, float(e.width), float(e.height), 0.0f, 1.0f }; const VkRect2D sc{ {0, 0}, e };
    vkCmdSetViewport(cmd, 0, 1, &vp); vkCmdSetScissor(cmd, 0, 1, &sc);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, eng.compose_->tunnel_pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, eng.compose_->pipeline_layout, 0, 1, &eng.compose_->desc_sets[eng.history_write_slot_], 0, nullptr);
    vkCmdPushConstants(cmd, eng.compose_->pipeline_layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    vkCmdEndRendering(cmd);
    vkinit::transition_image(cmd, eng.scene_color_image_, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

void TunnelsSys::keep_view(glm::vec3& cam, glm::vec3 car) const {
    const auto t = sector_roads::near_tubes().get();
    float d, y;
    if (!t || !t->in(car + glm::vec3(0.0f, 0.5f, 0.0f)) || !t->f.near_edge(cam.x, cam.z, d, y)) return;
    // (still before the mouth the car has just driven into: how far it is BESIDE the opening counts, not how far behind it - that pulled the view 6 m onto the car)
    for (const sector_roads::Mouth& m : t->mouths) {
        const glm::vec2 q(cam.x - m.at.x, cam.z - m.at.z);
        if (const float v = glm::dot(q, m.in); v < 0.0f && v > -20.0f && glm::length(q) < 25.0f) d = std::abs(q.x * m.in.y - q.y * m.in.x) - m.half;
    }
    cam.y = std::min(cam.y, y + sector_roads::kTubeTop - 1.0f);
    if (d > 0.4f) { const glm::vec3 to = car - cam; const float len = std::max(glm::length(glm::vec2(to.x, to.z)), 0.1f), k = std::min((d - 0.4f) / len, 1.0f); cam.x += to.x * k; cam.z += to.z * k; }
}

void TunnelsSys::keep_in(glm::vec3& pos, glm::vec3& vel) const {
    const auto t = sector_roads::near_tubes().get();
    float d, y;
    if (!t || !t->in(pos - glm::vec3(0.0f, 0.9f, 0.0f)) || !t->f.near_edge(pos.x, pos.z, d, y)) return;
    constexpr float kMost = 0.62f;      // m from the road's edge (the wall stands at 0.95)
    if (d <= kMost) return;
    float dx, dz, q;
    if (!t->f.near_edge(pos.x + 0.1f, pos.z, dx, q) || !t->f.near_edge(pos.x, pos.z + 0.1f, dz, q)) return;
    glm::vec2 n(dx - d, dz - d); const float len = glm::length(n);
    if (len < 1e-5f) return;
    n /= len;
    pos.x -= n.x * (d - kMost); pos.z -= n.y * (d - kMost);
    if (const float v = vel.x * n.x + vel.z * n.y; v > 0.0f) { vel.x -= n.x * v; vel.z -= n.y * v; }
}

}  // namespace vibe
