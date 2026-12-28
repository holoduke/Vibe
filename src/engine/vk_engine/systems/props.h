#pragma once
// places/props.cpp, places/objects.cpp, places/shop_goods.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using PropsSys = VulkanEngine::Sys<struct PropsSysTag>;

template<> struct VulkanEngine::Sys<PropsSysTag> : SysBase {
    using SysBase::SysBase;

    void  init_doors();
    void  update_doors(float dt);
    void  draw_doors(VkCommandBuffer cmd, const glm::mat4& vp,
                     const glm::mat4& prev_vp);
    void init_viewmodel();
    void destroy_viewmodel();
    void draw_viewmodel(VkCommandBuffer cmd, const glm::mat4& vp,
                        const glm::mat4& view_inv);
    void draw_weapon_stands(VkCommandBuffer cmd, const glm::mat4& vp);
    void spawn_random_box();
    void rebuild_tick_aabbs();
    void rebuild_dyn_render_cache();
    void      shop_poll();
    void      shop_parts(std::vector<const CastleMeshGpu*>& out) const;
    bool      shop_owns(const CastleMeshGpu* g) const;
    void      shop_destroy();
    int  objects_add_kind(const char* name, std::vector<game::LevelMesh>& meshes, bool collide);
    int  objects_add_layer(float cell_m, float load_r, ObjFill fill);
    void objects_test_setup();
    void objects_poll();
    void objects_ground_changed(glm::vec2 lo, glm::vec2 hi);      // other ground lies there now (a place's own, come or gone): what stands on it is laid again
    void objects_craters();      // (objects_poll) a crater came, was dug or went: its stones
    const std::vector<ObjDraw>& objects_visible(float lod_scale, float half_h, float lod_px);
    const std::vector<ObjDraw>& objects_near_rt() const;
    uint32_t  objects_rt_revision() const;      // counts up when that list is another
    void objects_destroy();
};

} // namespace vibe
