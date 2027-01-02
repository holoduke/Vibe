// THE GUNS PEOPLE HOLD, IN THE RAY-TRACED SCENE (2027-01-02). A gun is drawn at view x offset x root (places/props.cpp
// draw_viewmodel): the frame its holder aims in, what his animator does with it (recoil, reload, a low carry), the model's
// place in the hands. Here the same three, for everybody whose body has a traced copy this frame (body_rt.cpp): an officer
// who aims throws the shadow of an officer who aims, and a polished floor shows it.
//
// A gun does not bend: one structure for each kind, of the very meshes that are drawn, built once at the start.
// The magazine that goes from pouch to gun while reloading stays in the gun here.

#include "engine/vk_engine.h"
#include "engine/vk_engine/hud_mode.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/state/multiplayer.h"
#include "engine/vk_engine/state/tps.h"
#include "engine/vk_engine/systems/car_seats.h"
#include "engine/vk_engine/systems/gun_rt.h"
#include "engine/vk_engine/systems/hud.h"
#include "engine/vk_engine/systems/speedboats.h"

#include "engine/log.h"
#include "engine/vk_initializers.h"

#include <cstdlib>

namespace vibe {

void GunRtSys::add(int slot, const std::vector<const Mesh*>& parts, const glm::mat4& root) {
    static const bool off = std::getenv("VIBE_NO_GUN_RT") != nullptr;      // VIBE_NO_GUN_RT=1: people's guns are not in the ray-traced scene, as before 2027-01-02 (to compare)
    if (off || !eng.rt_initialized_ || slot < 0 || slot >= int(std::size(gun_)) || gun_[slot].as) return;
    std::vector<VkAccelerationStructureGeometryKHR> geom;
    std::vector<VkAccelerationStructureBuildRangeInfoKHR> range;
    std::vector<uint32_t> count;
    uint32_t tris = 0;
    for (const Mesh* m : parts) {
        if (!m || !m->vertex_buffer || m->index_count < 3) continue;
        VkAccelerationStructureGeometryKHR g{};
        g.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
        g.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
        g.flags = VK_GEOMETRY_OPAQUE_BIT_KHR | VK_GEOMETRY_NO_DUPLICATE_ANY_HIT_INVOCATION_BIT_KHR;
        auto& tri = g.geometry.triangles;
        tri.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
        tri.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
        tri.vertexData.deviceAddress = buffer_device_address(eng.device_, m->vertex_buffer);
        tri.vertexStride = sizeof(Vertex);
        tri.maxVertex = m->vertex_count - 1;
        tri.indexType = VK_INDEX_TYPE_UINT32;
        tri.indexData.deviceAddress = buffer_device_address(eng.device_, m->index_buffer);
        geom.push_back(g);
        VkAccelerationStructureBuildRangeInfoKHR r{};
        r.primitiveCount = m->index_count / 3;
        range.push_back(r);
        count.push_back(r.primitiveCount);
        tris += r.primitiveCount;
    }
    if (geom.empty()) return;
    VkAccelerationStructureBuildGeometryInfoKHR bgi{};
    bgi.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
    bgi.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
    bgi.flags = blas_data_access_flag() | VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
    bgi.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
    bgi.geometryCount = uint32_t(geom.size());
    bgi.pGeometries = geom.data();
    VkAccelerationStructureBuildSizesInfoKHR sizes{};
    sizes.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR;
    g_rt.get_as_build_sizes(eng.device_, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &bgi, count.data(), &sizes);
    const uint32_t families[2] = { eng.graphics_queue_family_, eng.compute_queue_family_ };
    const auto make = [&](VkDeviceSize size, VkBufferUsageFlags usage, VmaAllocation& alloc) {
        VkBufferCreateInfo bci{};
        bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bci.size = size;
        bci.usage = usage | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
        bci.sharingMode = eng.compute_queue_distinct_ ? VK_SHARING_MODE_CONCURRENT : VK_SHARING_MODE_EXCLUSIVE;
        bci.queueFamilyIndexCount = eng.compute_queue_distinct_ ? 2u : 0u;
        bci.pQueueFamilyIndices = eng.compute_queue_distinct_ ? families : nullptr;
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        VkBuffer b = VK_NULL_HANDLE;
        vk_check(vmaCreateBuffer(eng.allocator_, &bci, &aci, &b, &alloc, nullptr), "gun rt buffer");
        return b;
    };
    Gun& g = gun_[slot];
    g.root = root;
    g.buf = make(sizes.accelerationStructureSize, VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR, g.alloc);
    VkAccelerationStructureCreateInfoKHR ci{};
    ci.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR;
    ci.buffer = g.buf;
    ci.size = sizes.accelerationStructureSize;
    ci.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
    vk_check(g_rt.create_as(eng.device_, &ci, nullptr, &g.as), "gun rt structure");
    bgi.dstAccelerationStructure = g.as;
    VmaAllocation scratch_alloc = nullptr;
    const VkBuffer scratch = make(sizes.buildScratchSize + kAsScratchPad, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, scratch_alloc);
    bgi.scratchData.deviceAddress = scratch_device_address(eng.device_, scratch);
    vkinit::one_time_submit(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_, [&](VkCommandBuffer cb) {
        const VkAccelerationStructureBuildRangeInfoKHR* p = range.data();
        g_rt.cmd_build_as(cb, 1, &bgi, &p);
    });
    vmaDestroyBuffer(eng.allocator_, scratch, scratch_alloc);
    g.addr = as_device_address(eng.device_, g.as);
    log::infof("[body] gun %d in the ray-traced scene: %u triangles, %.1f MB", slot, tris, double(sizes.accelerationStructureSize) / 1048576.0);
}

void GunRtSys::destroy() {
    for (Gun& g : gun_) {
        if (g.as) g_rt.destroy_as(eng.device_, g.as, nullptr);
        if (g.buf) vmaDestroyBuffer(eng.allocator_, g.buf, g.alloc);
        g = Gun{};
    }
    held.clear();
}

void GunRtSys::hold(const MpAvatar* who, bool own, bool npc) {
    // (which gun and where: as draw_viewmodel has it)
    int slot;
    glm::mat4 at, prev;
    if (own) {
        const bool third = eng.tps_ && eng.tps_->on && eng.tps_->body_ok;
        if (eng.weapon_ == 1 || eng.holstered_ || eng.flashlight_on_ || eng.jeep_driving() || eng.jeep_ride_ >= 0 ||
            eng.sys<SpeedboatsSys>().boat_driving() || eng.sys<CarSeatsSys>().car_entry_busy()) return;
        if (third ? eng.tps_->av.unarmed : !eng.sys<HudSys>().hud_set().viewmodel || eng.aim_zoom_ > 0.0f) return;      // (aimed through the sight his gun is drawn a little aside)
        slot = eng.weapon_;
        at = third ? eng.tps_->av.view_inv * eng.tps_->av.weapon_offset : eng.current_frame_view_.inv_view * eng.body_weapon_offset_;
        prev = own_frame_ + 1u == uint64_t(eng.frame_number_) ? own_prev_ : at;
        own_prev_ = at;
        own_frame_ = uint64_t(eng.frame_number_);
    } else {
        if (!who || who->corpse || who->seated || who->unarmed || !who->animator || (!npc && (who->st.weapon == 1 || (who->st.weapon & 3) == 3))) return;
        slot = who->pistol ? 3 : npc ? 2 : who->st.weapon == 4 || who->st.weapon == 2 ? int(who->st.weapon) : 0;
        at = who->view_inv * who->weapon_offset;
        prev = who->held_frame + 1u == uint64_t(eng.frame_number_) ? who->held : at;      // (as it was drawn last frame)
    }
    if (slot < 0 || slot >= int(std::size(gun_)) || !gun_[slot].addr) return;
    held.push_back({ at * gun_[slot].root, prev * gun_[slot].root, gun_[slot].addr });
}

} // namespace vibe
