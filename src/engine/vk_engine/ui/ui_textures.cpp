// THE LETTERS' PICTURE, WITHOUT A WAIT (2026-12-29; docs/systems/performance.md "What stuttered in a drive").
//
// The UI library draws each letter in a size it was not used in before into its font atlas and asks for that part to be
// uploaded. Its own Vulkan code does it with a submit of its own and then waits for the whole queue (its FIXME): 8 - 12 ms
// of the frame, each time a new text, size or sign came on screen. Here the upload goes into the frame's own command
// buffer, before the UI is drawn, from a buffer that is freed when the frame is over; a picture that is new (the atlas
// grew) is made here too, in the library's own record, so that its code draws and frees it as ever.
// The record (ImGui_ImplVulkan_Texture) is private to imgui_impl_vulkan.cpp and laid out again below: for the version it
// was read from only - with any other the library does its own uploads, as before.
#include "engine/vk_engine/systems/hud.h"
#include "engine/vk_engine/internal.h"
#include "engine/log.h"

#include <imgui.h>
#include <backends/imgui_impl_vulkan.h>

#include <cstring>

namespace vibe {

#if IMGUI_VERSION_NUM == 19310
namespace {

struct BackendTexture {      // (= ImGui_ImplVulkan_Texture)
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImage image = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkDescriptorSet set = VK_NULL_HANDLE;
};

bool make_picture(VkPhysicalDevice gpu, VkDevice dev, ImTextureData* tex) {
    BackendTexture t;
    const auto fail = [&] {
        if (t.view) vkDestroyImageView(dev, t.view, nullptr);
        if (t.image) vkDestroyImage(dev, t.image, nullptr);
        if (t.memory) vkFreeMemory(dev, t.memory, nullptr);
        return false;
    };
    VkImageCreateInfo ici{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    ici.imageType = VK_IMAGE_TYPE_2D; ici.format = VK_FORMAT_R8G8B8A8_UNORM;
    ici.extent = { uint32_t(tex->Width), uint32_t(tex->Height), 1 };
    ici.mipLevels = ici.arrayLayers = 1; ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (vkCreateImage(dev, &ici, nullptr, &t.image) != VK_SUCCESS) return fail();
    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(dev, t.image, &req);
    VkPhysicalDeviceMemoryProperties props;
    vkGetPhysicalDeviceMemoryProperties(gpu, &props);
    VkMemoryAllocateInfo mai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    mai.allocationSize = req.size; mai.memoryTypeIndex = ~0u;
    for (uint32_t i = 0; i < props.memoryTypeCount && mai.memoryTypeIndex == ~0u; ++i)
        if ((req.memoryTypeBits & (1u << i)) && (props.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) mai.memoryTypeIndex = i;
    if (mai.memoryTypeIndex == ~0u || vkAllocateMemory(dev, &mai, nullptr, &t.memory) != VK_SUCCESS || vkBindImageMemory(dev, t.image, t.memory, 0) != VK_SUCCESS) return fail();
    VkImageViewCreateInfo vci{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
    vci.image = t.image; vci.viewType = VK_IMAGE_VIEW_TYPE_2D; vci.format = ici.format;
    vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    if (vkCreateImageView(dev, &vci, nullptr, &t.view) != VK_SUCCESS) return fail();
    t.set = ImGui_ImplVulkan_AddTexture(t.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    if (!t.set) return fail();
    tex->SetTexID(ImTextureID(t.set));
    tex->BackendUserData = IM_NEW(BackendTexture)(t);      // (the library frees it with its own allocator)
    return true;
}

}  // namespace

void HudSys::ui_textures_upload(VkCommandBuffer cmd) {
    ImDrawData* dd = ImGui::GetDrawData();
    if (!dd || !dd->Textures) return;
    for (ImTextureData* tex : *dd->Textures) {
        const bool fresh = tex->Status == ImTextureStatus_WantCreate;
        if ((!fresh && tex->Status != ImTextureStatus_WantUpdates) || tex->Format != ImTextureFormat_RGBA32) continue;
        const int x = fresh ? 0 : tex->UpdateRect.x, y = fresh ? 0 : tex->UpdateRect.y;
        const int w = fresh ? tex->Width : tex->UpdateRect.w, h = fresh ? tex->Height : tex->UpdateRect.h;
        if (w <= 0 || h <= 0) continue;
        const size_t pitch = size_t(w) * size_t(tex->BytesPerPixel);
        VkBufferCreateInfo bci{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
        bci.size = pitch * size_t(h); bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO;
        aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        VkBuffer stage = VK_NULL_HANDLE; VmaAllocation alloc = nullptr; VmaAllocationInfo info{};
        if (vmaCreateBuffer(eng.allocator_, &bci, &aci, &stage, &alloc, &info) != VK_SUCCESS || !info.pMappedData) continue;      // (the library's own way takes over)
        eng.retire_buffer(stage, alloc);
        if (fresh && !make_picture(eng.physical_device_, eng.device_, tex)) continue;
        for (int r = 0; r < h; ++r) std::memcpy(static_cast<char*>(info.pMappedData) + pitch * size_t(r), tex->GetPixelsAt(x, y + r), pitch);
        vmaFlushAllocation(eng.allocator_, alloc, 0, VK_WHOLE_SIZE);
        const VkImage image = static_cast<BackendTexture*>(tex->BackendUserData)->image;
        const auto turn = [&](VkImageLayout from, VkImageLayout to, VkAccessFlags sa, VkAccessFlags da, VkPipelineStageFlags ss, VkPipelineStageFlags ds) {
            VkImageMemoryBarrier b{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
            b.srcAccessMask = sa; b.dstAccessMask = da; b.oldLayout = from; b.newLayout = to;
            b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b.image = image; b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
            vkCmdPipelineBarrier(cmd, ss, ds, 0, 0, nullptr, 0, nullptr, 1, &b);
        };
        // (the frames before this one still read it: the barrier waits for them on the GPU, nobody waits here)
        turn(fresh ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT,
             VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkBufferImageCopy c{};
        c.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        c.imageOffset = { x, y, 0 }; c.imageExtent = { uint32_t(w), uint32_t(h), 1 };
        vkCmdCopyBufferToImage(cmd, stage, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
        turn(VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
             VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        tex->SetStatus(ImTextureStatus_OK);
    }
}
#else
void HudSys::ui_textures_upload(VkCommandBuffer) {}
#endif

} // namespace vibe
