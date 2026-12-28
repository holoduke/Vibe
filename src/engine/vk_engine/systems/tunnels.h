#pragma once
// The tunnels near the camera (engine/sector_tunnel.h): their mouths for the shaders, and nobody walks out through a tube's wall.
#include "engine/vk_engine.h"

namespace vibe {
struct SceneUBO;
using TunnelsSys = VulkanEngine::Sys<struct TunnelsSysTag>;
template<> struct VulkanEngine::Sys<TunnelsSysTag> : SysBase {
    using SysBase::SysBase;
    void fill(SceneUBO& d);                                   // scene.tunnel_mouth (shaders/tunnel_mouth.glsl)
    bool rect(const glm::mat4& rel_proj, glm::vec3 eye, uint32_t w, uint32_t h, int32_t out[4]) const;      // where on the screen the mouths lie: nothing hides behind the land there
    void keep_in(glm::vec3& pos, glm::vec3& vel) const;       // the player, against a tube's wall
    void keep_view(glm::vec3& cam, glm::vec3 car) const;      // the view behind a car that is in a tube: under its vault, between its walls
    // By day a tunnel is dark to who looks in and the day white to who looks out; the eye gets used to it (shaders/tunnel_light.frag).
    void light(VkCommandBuffer cmd, const glm::mat4& from_clip);
    glm::vec4 mouth[4]{};
    float gain = 1.0f;                                        // what the eye makes of it now
    glm::vec3 seen_from{0.0f}; double seen_at = -1.0;
};
}  // namespace vibe
