// state/height_maps.h: the home tile's two height maps on the card, no larger than what they are read for.
#include "engine/vk_engine/state/height_maps.h"

#include "engine/globe.h"
#include "engine/cpu_prof.h"
#include "engine/jobs.h"
#include "engine/log.h"
#include "engine/queue_thread.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/terrain_data.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace vibe {

bool VulkanEngine::HeightMaps::sparse_ok = false;

bool VulkanEngine::HeightMaps::whole() {
    static const bool w = std::getenv("VIBE_HEIGHT_MAPS_WHOLE") != nullptr;      // VIBE_HEIGHT_MAPS_WHOLE=1: the home tile's two height maps whole on the card, as before
    return w;
}

VulkanEngine::HeightMaps& VulkanEngine::HeightMaps::of(VulkanEngine& E) {
    if (!E.height_maps_) E.height_maps_ = new HeightMaps();
    return *E.height_maps_;
}

bool VulkanEngine::HeightMaps::make_delta_image(VulkanEngine& E, int side) {
    HeightMaps& S = of(E);
    if (!sparse_ok || whole()) return false;
    VkImageCreateInfo ici{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    ici.flags = VK_IMAGE_CREATE_SPARSE_BINDING_BIT | VK_IMAGE_CREATE_SPARSE_RESIDENCY_BIT;
    ici.imageType = VK_IMAGE_TYPE_2D; ici.format = VK_FORMAT_R32_SFLOAT;
    ici.extent = { uint32_t(side), uint32_t(side), 1 }; ici.mipLevels = 1; ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT; ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE; ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    uint32_t n = 0;
    vkGetPhysicalDeviceSparseImageFormatProperties(E.physical_device_, ici.format, ici.imageType, ici.samples, ici.usage, ici.tiling, &n, nullptr);
    if (n == 0) return false;
    VkImage img = VK_NULL_HANDLE;
    if (vkCreateImage(E.device_, &ici, nullptr, &img) != VK_SUCCESS) return false;
    VkMemoryRequirements mr{};
    vkGetImageMemoryRequirements(E.device_, img, &mr);
    n = 0;
    vkGetImageSparseMemoryRequirements(E.device_, img, &n, nullptr);
    std::vector<VkSparseImageMemoryRequirements> sr(n);
    vkGetImageSparseMemoryRequirements(E.device_, img, &n, sr.data());
    // (one plain colour aspect in square blocks, its one level not in the mip tail: anything else is not worth a second way)
    if (n != 1 || sr[0].formatProperties.aspectMask != VK_IMAGE_ASPECT_COLOR_BIT || sr[0].imageMipTailFirstLod == 0 ||
        sr[0].formatProperties.imageGranularity.width != sr[0].formatProperties.imageGranularity.height) {
        vkDestroyImage(E.device_, img, nullptr);
        return false;
    }
    S.sparse = true; S.side = side; S.block = int(sr[0].formatProperties.imageGranularity.width);
    S.across = (side + S.block - 1) / S.block; S.page = mr.alignment; S.mem_types = mr.memoryTypeBits;
    S.held.assign(size_t(S.across) * size_t(S.across), 0);
    E.terrain_height_image_ = img;
    E.terrain_height_alloc_ = nullptr;
    return true;
}

bool VulkanEngine::HeightMaps::hold(VulkanEngine& E, const std::vector<int>& blocks) {
    HeightMaps& S = of(E);
    if (blocks.empty()) return true;
    VkMemoryRequirements mr{ S.page * blocks.size(), S.page, S.mem_types };
    VmaAllocationCreateInfo aci{};
    aci.requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    VmaAllocation a = nullptr;
    VmaAllocationInfo ai{};
    if (vmaAllocateMemory(E.allocator_, &mr, &aci, &a, &ai) != VK_SUCCESS) return false;
    std::vector<VkSparseImageMemoryBind> b;
    for (size_t i = 0; i < blocks.size(); ++i) {
        const int x = blocks[i] % S.across * S.block, z = blocks[i] / S.across * S.block;
        VkSparseImageMemoryBind m{};
        m.subresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        m.offset = { x, z, 0 };
        m.extent = { uint32_t(std::min(S.block, S.side - x)), uint32_t(std::min(S.block, S.side - z)), 1 };
        m.memory = ai.deviceMemory; m.memoryOffset = ai.offset + S.page * i;
        b.push_back(m);
    }
    const VkSparseImageMemoryBindInfo ii{ E.terrain_height_image_, uint32_t(b.size()), b.data() };
    VkBindSparseInfo bi{ VK_STRUCTURE_TYPE_BIND_SPARSE_INFO };
    bi.imageBindCount = 1; bi.pImageBinds = &ii;
    VkFenceCreateInfo fci{ VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
    VkFence f = VK_NULL_HANDLE;
    vk_check(vkCreateFence(E.device_, &fci, nullptr, &f), "height blocks fence");
    queue_thread::check("height blocks");
    vk_check(vkQueueBindSparse(E.graphics_queue_, 1, &bi, f), "height blocks bind");
    vk_check(vkWaitForFences(E.device_, 1, &f, VK_TRUE, UINT64_MAX), "height blocks wait");
    vkDestroyFence(E.device_, f, nullptr);
    S.mem.push_back(a);
    for (int i : blocks) S.held[size_t(i)] = 1;
    S.held_n += int(blocks.size());
    return true;
}

namespace {
// A block's texels that are not all zero.
bool block_has(const float* d, int side, int block, int across, int i) {
    const int x0 = i % across * block, z0 = i / across * block, x1 = std::min(side, x0 + block), z1 = std::min(side, z0 + block);
    for (int z = z0; z < z1; ++z)
        for (int x = x0; x < x1; ++x) if (d[size_t(z) * size_t(side) + size_t(x)] != 0.0f) return true;
    return false;
}
struct Mapped { VkBuffer buf = VK_NULL_HANDLE; VmaAllocation alloc = nullptr; float* p = nullptr; };
Mapped stage_of(VmaAllocator al, VkDeviceSize bytes) {
    VkBufferCreateInfo bci{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    bci.size = bytes; bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
    aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    Mapped m;
    VmaAllocationInfo ai{};
    if (vmaCreateBuffer(al, &bci, &aci, &m.buf, &m.alloc, &ai) != VK_SUCCESS) return {};
    m.p = static_cast<float*>(ai.pMappedData);
    return m;
}
}  // namespace

void VulkanEngine::HeightMaps::upload_delta(VulkanEngine& E, const std::vector<float>& delta, VkImageLayout from) {
    HeightMaps& S = of(E);
    std::vector<int> fresh, all;
    for (int i = 0; i < int(S.held.size()); ++i) {
        if (!S.held[size_t(i)] && block_has(delta.data(), S.side, S.block, S.across, i)) fresh.push_back(i);
    }
    if (!fresh.empty()) {
        if (from != VK_IMAGE_LAYOUT_UNDEFINED) E.wait_gpu_frames_idle();      // (memory without contents must not be read)
        if (!hold(E, fresh)) log::warnf("[terrain] no memory for %zu blocks of the height delta", fresh.size());
    }
    for (int i = 0; i < int(S.held.size()); ++i) if (S.held[size_t(i)]) all.push_back(i);
    const VkDeviceSize one = VkDeviceSize(S.block) * S.block * sizeof(float);
    const Mapped st = all.empty() ? Mapped{} : stage_of(E.allocator_, one * all.size());
    std::vector<VkBufferImageCopy> c;
    if (st.p) {
        for (size_t k = 0; k < all.size(); ++k) {
            const int x0 = all[k] % S.across * S.block, z0 = all[k] / S.across * S.block;
            const int w = std::min(S.block, S.side - x0), h = std::min(S.block, S.side - z0);
            for (int z = 0; z < h; ++z)
                std::memcpy(st.p + k * size_t(S.block) * S.block + size_t(z) * S.block, &delta[size_t(z0 + z) * S.side + size_t(x0)], size_t(w) * sizeof(float));
            VkBufferImageCopy r{};
            r.bufferOffset = one * k; r.bufferRowLength = uint32_t(S.block); r.bufferImageHeight = uint32_t(S.block);
            r.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; r.imageSubresource.layerCount = 1;
            r.imageOffset = { x0, z0, 0 }; r.imageExtent = { uint32_t(w), uint32_t(h), 1 };
            c.push_back(r);
        }
        vmaFlushAllocation(E.allocator_, st.alloc, 0, VK_WHOLE_SIZE);
    }
    vkinit::one_time_submit(E.device_, E.graphics_queue_, E.graphics_queue_family_, [&](VkCommandBuffer cb) {
        vkinit::transition_image(cb, E.terrain_height_image_, from, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        if (!c.empty()) vkCmdCopyBufferToImage(cb, st.buf, E.terrain_height_image_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, uint32_t(c.size()), c.data());
        vkinit::transition_image(cb, E.terrain_height_image_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    });
    if (st.buf) vmaDestroyBuffer(E.allocator_, st.buf, st.alloc);
}

void VulkanEngine::HeightMaps::dug(VulkanEngine& E, int x0, int z0, int x1, int z1) {
    HeightMaps& S = of(E);
    if (!S.sparse || !E.terrain_height_image_) return;
    const auto& h = E.terrain_data_.heights;
    if (h.size() != size_t(S.side) * size_t(S.side)) return;
    const bool base = E.terrain_base_.fits(h);
    const auto at = [&](int x, int z) { const size_t i = size_t(z) * size_t(S.side) + size_t(x); return base ? h[i] - E.terrain_base_.at(i, h[i]) : h[i]; };
    std::vector<int> fresh;
    for (int bz = z0 / S.block; bz <= z1 / S.block; ++bz)
        for (int bx = x0 / S.block; bx <= x1 / S.block; ++bx) {
            if (S.held[size_t(bz) * S.across + size_t(bx)]) continue;
            bool any = false;
            for (int z = std::max(z0, bz * S.block); !any && z <= std::min(z1, (bz + 1) * S.block - 1); ++z)
                for (int x = std::max(x0, bx * S.block); !any && x <= std::min(x1, (bx + 1) * S.block - 1); ++x) any = at(x, z) != 0.0f;
            if (any) fresh.push_back(bz * S.across + bx);
        }
    if (fresh.empty()) return;
    // The first crater in a block: its memory, filled whole before a frame can read it.
    E.wait_gpu_frames_idle();
    if (!hold(E, fresh)) return;
    const size_t one = size_t(S.block) * size_t(S.block);
    const Mapped st = stage_of(E.allocator_, one * sizeof(float) * fresh.size());
    if (!st.p) return;
    std::vector<VkBufferImageCopy> c;
    for (size_t k = 0; k < fresh.size(); ++k) {
        const int bx = fresh[k] % S.across * S.block, bz = fresh[k] / S.across * S.block;
        const int w = std::min(S.block, S.side - bx), d = std::min(S.block, S.side - bz);
        for (int z = 0; z < d; ++z) for (int x = 0; x < w; ++x) st.p[k * one + size_t(z) * S.block + size_t(x)] = at(bx + x, bz + z);
        VkBufferImageCopy r{};
        r.bufferOffset = k * one * sizeof(float); r.bufferRowLength = uint32_t(S.block); r.bufferImageHeight = uint32_t(S.block);
        r.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; r.imageSubresource.layerCount = 1;
        r.imageOffset = { bx, bz, 0 }; r.imageExtent = { uint32_t(w), uint32_t(d), 1 };
        c.push_back(r);
    }
    vmaFlushAllocation(E.allocator_, st.alloc, 0, VK_WHOLE_SIZE);
    vkinit::one_time_submit(E.device_, E.graphics_queue_, E.graphics_queue_family_, [&](VkCommandBuffer cb) {
        vkinit::transition_image(cb, E.terrain_height_image_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        vkCmdCopyBufferToImage(cb, st.buf, E.terrain_height_image_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, uint32_t(c.size()), c.data());
        vkinit::transition_image(cb, E.terrain_height_image_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    });
    vmaDestroyBuffer(E.allocator_, st.buf, st.alloc);
    log::infof("[terrain] the height delta: %zu more block(s) for dug ground, %d in all", fresh.size(), S.held_n);
}

VulkanEngine::HeightMaps::Image VulkanEngine::HeightMaps::make_full_image(VulkanEngine& E, int side) {
    Image m;
    VkImageCreateInfo ici{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    ici.imageType = VK_IMAGE_TYPE_2D; ici.format = VK_FORMAT_R32_SFLOAT;
    ici.extent = { uint32_t(side), uint32_t(side), 1 }; ici.mipLevels = 1; ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT; ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE; ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    if (vmaCreateImage(E.allocator_, &ici, &aci, &m.image, &m.alloc, nullptr) != VK_SUCCESS) return {};
    VkImageViewCreateInfo vci{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
    vci.image = m.image; vci.viewType = VK_IMAGE_VIEW_TYPE_2D; vci.format = ici.format;
    vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    if (vkCreateImageView(E.device_, &vci, nullptr, &m.view) != VK_SUCCESS) { vmaDestroyImage(E.allocator_, m.image, m.alloc); return {}; }
    return m;
}

void VulkanEngine::HeightMaps::free_old(VulkanEngine& E) {
    HeightMaps& S = of(E);
    if (S.old.view) vkDestroyImageView(E.device_, S.old.view, nullptr);
    if (S.old.image) vmaDestroyImage(E.allocator_, S.old.image, S.old.alloc);
    S.old = {};
}

// Once a frame, before anything is recorded: the full map as the camera's distance from the tile asks. Read on a worker,
// copied beside the frames, exchanged when it is there. (2026-12-31: without a wait for the frames in flight - one frame of 12 ms and
// more on every way out of the tile and back. They may read the old map or the new: both are whole, and the old one lives on for them.)
void VulkanEngine::HeightMaps::tick(VulkanEngine& E, const glm::vec3& eye) {
    if (whole() || !E.terrain_height_full_image_ || E.terrain_data_.heights.empty()) return;
    HeightMaps& S = of(E);
    if (S.old.image && int(E.frame_number_) - S.old_at > kOldFrames) free_old(E);
    if (S.copying && S.copied && !S.old.image) {
        S.copying = S.copied = false;
        CPU_SCOPE("height-map swap");
        S.old = { E.terrain_height_full_image_, E.terrain_height_full_alloc_, E.terrain_height_full_view_ };
        S.old_at = int(E.frame_number_);
        E.terrain_height_full_image_ = S.coming.image; E.terrain_height_full_alloc_ = S.coming.alloc; E.terrain_height_full_view_ = S.coming.view;
        S.coming = {}; S.reduced = S.coming_small;
        ++E.height_full_gen_;
        E.sys<TerrainDataSys>().write_height_full_bindings();
        log::infof("[terrain] the full height map: %s", S.reduced ? "a quarter of the resolution (the tile is far)" : "whole");
        if (S.changes != S.coming_changes) E.sys<TerrainDataSys>().refresh_terrain_height_full_texture();      // (dug meanwhile)
        return;
    }
    if (S.copying) return;
    if (S.job.valid()) {
        if (S.job.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        const Stage st = S.job.get();
        const int side = S.coming_small ? E.terrain_data_.dim / kStep + 1 : E.terrain_data_.dim + 1;
        if (st.buf) S.coming = make_full_image(E, side);
        if (!S.coming.image) { if (st.buf) vmaDestroyBuffer(E.allocator_, st.buf, st.alloc); return; }
        S.copying = true;
        gpu_async_submit(E.device_, E.graphics_queue_, E.graphics_queue_family_, [&](VkCommandBuffer cb) {
            vkinit::transition_image(cb, S.coming.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            VkBufferImageCopy r{};
            r.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; r.imageSubresource.layerCount = 1;
            r.imageExtent = { uint32_t(side), uint32_t(side), 1 };
            vkCmdCopyBufferToImage(cb, st.buf, S.coming.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
            vkinit::transition_image(cb, S.coming.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        }, [al = E.allocator_, st, &S] { vmaDestroyBuffer(al, st.buf, st.alloc); S.copied = true; });
        return;
    }
    if (E.frame_number_ % 10 != 0) return;
    float d = 1e9f;
    if (globe::current().home) {
        const TerrainData& td = E.terrain_data_;
        const float far_x = std::max({ td.origin_x - eye.x, eye.x - td.origin_x - float(td.dim) * td.cell, 0.0f });
        const float far_z = std::max({ td.origin_z - eye.z, eye.z - td.origin_z - float(td.dim) * td.cell, 0.0f });
        d = glm::length(glm::vec3(far_x, std::max(eye.y - 400.0f, 0.0f), far_z));
    }
    if (E.terrain_mesh_.vertex_buffer) d = 0.0f;      // (the mesh terrain is drawn from it, as far as one sees)
    const bool want_small = S.reduced ? d > kNear : d > kFar;
    if (want_small == S.reduced) return;
    S.coming_small = want_small; S.coming_changes = S.changes;
    // (the tiles over home are taken as they are now; ground dug while the worker reads counts as a change and is sent again)
    S.job = std::async(std::launch::async, [&E, want_small] {
        jobs::Background bg(want_small ? jobs::Background::Normal : jobs::Background::Nearby);
        std::vector<float> buf;
        const std::vector<float>& h = E.sys<TerrainDataSys>().regions_home_heights(buf);
        const int W = E.terrain_data_.dim + 1, step = want_small ? kStep : 1, n = (W - 1) / step + 1;
        const Mapped m = stage_of(E.allocator_, VkDeviceSize(n) * n * sizeof(float));
        if (!m.p) return Stage{};
        for (int z = 0; z < n; ++z) {
            const float* row = &h[size_t(z) * step * size_t(W)];
            if (step == 1) std::memcpy(m.p + size_t(z) * n, row, size_t(n) * sizeof(float));
            else for (int x = 0; x < n; ++x) m.p[size_t(z) * n + size_t(x)] = row[x * step];
        }
        vmaFlushAllocation(E.allocator_, m.alloc, 0, VK_WHOLE_SIZE);
        return Stage{ m.buf, m.alloc };
    });
}

void VulkanEngine::HeightMaps::destroy(VulkanEngine& E) {
    if (!E.height_maps_) return;
    HeightMaps& S = *E.height_maps_;
    if (S.job.valid()) { const Stage st = S.job.get(); if (st.buf) vmaDestroyBuffer(E.allocator_, st.buf, st.alloc); }
    if (S.copying) gpu_async_reap(E.device_, true);
    free_old(E);
    if (S.coming.view) vkDestroyImageView(E.device_, S.coming.view, nullptr);
    if (S.coming.image) vmaDestroyImage(E.allocator_, S.coming.image, S.coming.alloc);
    if (S.sparse && E.terrain_height_image_) { vkDestroyImage(E.device_, E.terrain_height_image_, nullptr); E.terrain_height_image_ = VK_NULL_HANDLE; }
    for (VmaAllocation a : S.mem) vmaFreeMemory(E.allocator_, a);
    delete E.height_maps_;
    E.height_maps_ = nullptr;
}

}  // namespace vibe
