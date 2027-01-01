// The rock kits' bakes (tools/rocks: scan_boulders.py, make_scan_cliffs.py, make_formations.py) on
// the GPU, and the BREAKER pattern every steep rock face shares.
//   A PIECE'S BAKE, three layers: (normal x, normal z), (normal y, height), (occlusion, the ground's weight on
//     tops) - the piece's own axes, its own unwrap (the mesh's uv). A texture of its own (scene binding 76,
//     shaders/rock_pictures.glsl), 512 or 1024 a side as its kit was made, uploaded with its small levels; the
//     others come when a rock that wears it is near (core/tex_stream_gpu.cpp).
//   THE BREAKER, two layers (binding 63): (strata tone, stain tone), (relief, cracks); a tile is 24 m.
// What the shaders may use is told in the ground effects' block (gfx.rock: ground_fx.cpp
// reads rock_bake_block()). Switches, each takes one part away:
//   VIBE_NO_ROCK_TOPS=1     the ground's material on tops and ledges
//   VIBE_NO_ROCK_BAKE=1     the baked normal and height (occlusion and the tops' weight stay)
//   VIBE_NO_ROCK_BREAKER=1  the breaker pattern and the colour strip by altitude
//   VIBE_NO_ROCK_ACCUM=1    snow lying on up faces with a crisp edge, near detail roughness
// The bindings are always valid: without a file (or without the format) a 4 x 4 stand-in.
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/rocks.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/state/rock_bake.h"
#include "engine/log.h"
#include "engine/rock_pictures.h"
#include "engine/tex_pack.h"
#include "engine/tex_stream.h"
#include "engine/texture.h"
#include "engine/mesh.h"
#include "engine/vk_initializers.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace vibe {

// The levels of a picture that are always there, as a texture of its own; the finer ones come by need. All tails together: one submit (GpuAsyncBatch).
bool RocksSys::rock_picture(const TextureStreamSource& s, uint32_t tail, TextureSlot& out) {
    TextureStreamStaged st = texture_stream_read(eng.device_, eng.allocator_, s, uint32_t(texstream::tail_level(s.width, s.height, s.mips, tail)));
    const Texture2D t = texture_stream_upload(eng.device_, eng.allocator_, eng.graphics_queue_, eng.graphics_queue_family_, s, st, nullptr);
    if (t.ok) out = { t.image, t.alloc, t.view };
    return t.ok;
}

namespace {
// A bake file ("RKB1", then size, layers, mips, pieces (u32), a number a piece, then every layer, mip by mip): what its head says.
struct BakeFile { uint32_t size = 0, layers = 0, mips = 0, pieces = 0; uint64_t at = 0, layer_bytes = 0; };
bool bake_head(const char* path, BakeFile& f) {
    FILE* fp = std::fopen(path, "rb");
    if (!fp) return false;
    char magic[4]; uint32_t h[4] = {};
    bool ok = std::fread(magic, 1, 4, fp) == 4 && std::memcmp(magic, "RKB1", 4) == 0 && std::fread(h, 4, 4, fp) == 4 &&
              h[0] >= 64 && h[0] <= 4096 && (h[0] & (h[0] - 1)) == 0 && h[3] <= 64 && h[1] == h[3] * 3 + 2 && h[2] >= 1 && h[2] <= 8 && (h[0] >> (h[2] - 1)) >= 4;
    if (ok) {
        f = { h[0], h[1], h[2], h[3], 20 + 4 * uint64_t(h[3]), texpack::mip_offset(h[0], h[0], h[2], texpack::kFormatBC5) };
        ok = std::fseek(fp, 0, SEEK_END) == 0 && uint64_t(std::ftell(fp)) == f.at + f.layer_bytes * f.layers;
    }
    std::fclose(fp);
    return ok;
}
constexpr uint32_t kBakeTail = 128;      // the levels of a bake that are always there: this many texels a side and less
}

void RocksSys::init_rock_bake() {
    if (!eng.rock_bake_) eng.rock_bake_ = new RockBakeState();
    RockBakeState& B = *eng.rock_bake_;
    B.switches = (std::getenv("VIBE_NO_ROCK_TOPS") ? 0 : 1) | (std::getenv("VIBE_NO_ROCK_BAKE") ? 0 : 2) |
                 (std::getenv("VIBE_NO_ROCK_BREAKER") ? 0 : 4) | (std::getenv("VIBE_NO_ROCK_ACCUM") ? 0 : 8);
    const VkFormat fmt = VK_FORMAT_BC5_UNORM_BLOCK;
    VkFormatProperties fp{};
    vkGetPhysicalDeviceFormatProperties(eng.physical_device_, fmt, &fp);
    const bool fmt_ok = (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT) != 0;
    GpuAsyncBatch batch(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_);

    // THE BREAKER: whole, always (2.7 MB).
    BakeFile br;
    const bool ok = fmt_ok && !std::getenv("VIBE_NO_ROCK_BAKE_FILE") && bake_head(rockf::kBreakerBake, br);
    TextureSlot pattern;
    if (ok) {
        TextureStreamSource s;
        s.path = rockf::kBreakerBake; s.label = "the rock breaker's pattern"; s.width = s.height = br.size; s.mips = br.mips; s.pformat = texpack::kFormatBC5;
        s.format = VK_FORMAT_R8G8B8A8_UNORM; s.at = br.at + br.layer_bytes * (br.layers - 2); s.layers = 2;
        rock_picture(s, br.size, pattern);
    } else
        log::warnf("[rocks] %s %s - the rocks have no bake and steep rock no breaker pattern (tools/rocks/make_scan_cliffs.py makes it)", rockf::kBreakerBake,
                   fmt_ok ? "missing or not understood" : "cannot be used: no two-channel block format on this GPU");
    B.size = ok ? int(br.size) : 4;

    // THE PIECES, kit after kit in the order their meshes are read (rock_formations_gpu.cpp): a piece's number is its place in all of them together,
    // so the kits behind one whose bake is missing are not taken either.
    const bool cliffs = !std::getenv("VIBE_NO_CLIFF_WALLS");
    const bool river = !std::getenv("VIBE_NO_RIVER_BIG_ROCKS");
    const bool worn = river && !std::getenv("VIBE_NO_WORN_ROCKS");
    const bool sand = worn && !std::getenv("VIBE_NO_SANDSTONE");
    struct LayerKit { const char* path; const char* name; bool enabled; };
    const LayerKit kits[] = {
        {rockf::kBoulderBake, "boulder", true},
        {"assets/shore/shore_bake.bin", "shore", !std::getenv("VIBE_NO_SHORE_KIT")},
        {rockf::kScanBake, "cliff", cliffs},
        {rockf::kVaryBake, "mountain wall", cliffs && rockf::cliff_vary_there()},      // (rock_cliffs.cpp load_cliff_kit read its meshes right after the cliffs')
        {rockf::kCutBake, "road cutting", cliffs && rockf::cliff_cut_there()},
        {"assets/rocks/river_bake.bin", "river rock", river},
        {"assets/rocks/worn_bake.bin", "water-worn", worn},
        {"assets/rocks/sand_bake.bin", "sandstone", sand},      // (its third layer's second channel is the colour's key, not the tops' weight: rock_form.glsl rf_sand_colour)
        {"assets/river/banks_bake.bin", "river bluff", sand},
    };
    int scan_first = 0, scan_n = 0;                        // (the scanned cliff walls' pieces: rock_scans.cpp has their photographs)
    double whole = 0.0;
    for (const auto& [path, name, wanted] : kits) {
        if (!ok || !wanted) continue;
        BakeFile k;
        const int first = int(B.bake.size());
        bool there = bake_head(path, k) && first + int(k.pieces) <= rockf::kPieceSlots;
        for (uint32_t i = 0; there && i < k.pieces; ++i) {
            TextureStreamSource s;
            s.path = path; s.label = std::string("rock bake: ") + name; s.width = s.height = k.size; s.mips = k.mips; s.pformat = texpack::kFormatBC5;
            s.format = VK_FORMAT_R8G8B8A8_UNORM; s.at = k.at + k.layer_bytes * 3 * i; s.layers = 3;
            TextureSlot t;
            there = rock_picture(s, kBakeTail, t);
            if (there) B.bake.push_back(t);
        }
        if (!there) { log::warnf("[rocks] %s missing or not understood - those pieces and the kits' after them have no bake", path); break; }
        if (path == rockf::kScanBake) { scan_first = first; scan_n = int(k.pieces); }
        whole += double(k.layer_bytes) * 3.0 * k.pieces;
    }

    VkImageCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = VK_FORMAT_R8G8B8A8_UNORM;
    ici.extent = { 4, 4, 1 };
    ici.mipLevels = 1;
    ici.arrayLayers = 3;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    if (!pattern.image) {                                  // (the stand-in: flat grey)
        vk_check(vmaCreateImage(eng.allocator_, &ici, &aci, &pattern.image, &pattern.alloc, nullptr), "rock bake stand-in");
        VkImageViewCreateInfo vci{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        vci.image = pattern.image; vci.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY; vci.format = ici.format;
        vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 3 };
        vk_check(vkCreateImageView(eng.device_, &vci, nullptr, &pattern.view), "rock bake stand-in view");
        vkinit::one_time_submit(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_, [&](VkCommandBuffer cb) {
            VkImageMemoryBarrier b{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
            b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED; b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b.image = pattern.image; b.subresourceRange = vci.subresourceRange;
            b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
            const VkClearColorValue grey{ { 0.5f, 0.5f, 0.5f, 1.0f } };
            vkCmdClearColorImage(cb, pattern.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &grey, 1, &vci.subresourceRange);
            b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
        });
    }
    B.image = pattern.image; B.alloc = pattern.alloc; B.view = pattern.view;
    VkSamplerCreateInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    si.magFilter = si.minFilter = VK_FILTER_LINEAR;
    si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    si.anisotropyEnable = VK_TRUE;
    si.maxAnisotropy = 4.0f;
    si.maxLod = VK_LOD_CLAMP_NONE;
    vk_check(vkCreateSampler(eng.device_, &si, nullptr, &B.sampler), "rock bake sampler");
    B.sampler_ci = si;

    // The tops picture: empty until rockf_tops_poll fills it.
    {
        VkImageCreateInfo ti = ici;
        ti.format = VK_FORMAT_R32G32_SFLOAT;
        ti.extent = { uint32_t(kRockTopsN), uint32_t(kRockTopsN), 1 };
        ti.mipLevels = 1; ti.arrayLayers = 1;
        vk_check(vmaCreateImage(eng.allocator_, &ti, &aci, &B.tops_image, &B.tops_alloc, nullptr), "rock tops image");
        VkImageViewCreateInfo tv{};
        tv.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        tv.image = B.tops_image; tv.viewType = VK_IMAGE_VIEW_TYPE_2D; tv.format = ti.format;
        tv.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vk_check(vkCreateImageView(eng.device_, &tv, nullptr, &B.tops_view), "rock tops view");
        VkSamplerCreateInfo ts{};
        ts.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        ts.magFilter = ts.minFilter = VK_FILTER_NEAREST;
        ts.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        ts.addressModeU = ts.addressModeV = ts.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        vk_check(vkCreateSampler(eng.device_, &ts, nullptr, &B.tops_sampler), "rock tops sampler");
        vkinit::one_time_submit(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_, [&](VkCommandBuffer cb) {
            VkImageMemoryBarrier b{};
            b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED; b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b.image = B.tops_image; b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
            b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
            VkClearColorValue z{};
            VkImageSubresourceRange r{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
            vkCmdClearColorImage(cb, B.tops_image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &z, 1, &r);
            b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
        });
    }
    VkDescriptorImageInfo ii{ B.sampler, B.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet w{};
    w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    w.dstSet = eng.scene_desc_set_; w.dstBinding = 63; w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w.pImageInfo = &ii;
    vkUpdateDescriptorSets(eng.device_, 1, &w, 0, nullptr);
    std::vector<VkDescriptorImageInfo> each(size_t(rockf::kPieceSlots), ii);      // (a slot without a piece: the breaker's, never read)
    for (size_t i = 0; i < B.bake.size(); ++i) each[i].imageView = B.bake[i].view;
    w.dstBinding = 76; w.descriptorCount = uint32_t(each.size()); w.pImageInfo = each.data();
    vkUpdateDescriptorSets(eng.device_, 1, &w, 0, nullptr);
    init_rock_scans(scan_first, scan_n);
    init_sea_rocks();
    if (ok) log::infof("[rocks] the breaker pattern and the bakes of %zu pieces, a texture each: %.0f MB whole, their levels by need (tex_stream_gpu.cpp); switches %d", B.bake.size(), whole / 1048576.0, B.switches);
}

// (x pieces with a bake - 0: none, nothing of it may be read -, y the switches, w the breaker's size: the largest bakes' too, which their detail fades by)
glm::vec4 RocksSys::rock_bake_block() const {
    if (!eng.rock_bake_) return glm::vec4(0.0f);
    const RockBakeState& B = *eng.rock_bake_;
    return glm::vec4(float(B.bake.size()), float(B.switches), 0.0f, float(B.size));
}

VkImageView RocksSys::rock_tops_view() const { return eng.rock_bake_ ? eng.rock_bake_->tops_view : VK_NULL_HANDLE; }
VkSampler   RocksSys::rock_tops_sampler() const { return eng.rock_bake_ ? eng.rock_bake_->tops_sampler : VK_NULL_HANDLE; }

// The tops picture sent to the GPU (a blocking upload of 1.2 MB: only when the window moves on
// or the formations in it change - rockf_tops_poll).
void RocksSys::rock_tops_upload(const float* rg) {
    if (!eng.rock_bake_ || !eng.rock_bake_->tops_image) return;
    RockBakeState& B = *eng.rock_bake_;
    const VkDeviceSize bytes = VkDeviceSize(kRockTopsN) * kRockTopsN * 8;
    VkBuffer stage = VK_NULL_HANDLE; VmaAllocation sa = nullptr;
    VkBufferCreateInfo bci{};
    bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.size = bytes; bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    VmaAllocationCreateInfo bac{};
    bac.usage = VMA_MEMORY_USAGE_AUTO;
    bac.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VmaAllocationInfo info{};
    vk_check(vmaCreateBuffer(eng.allocator_, &bci, &bac, &stage, &sa, &info), "rock tops staging");
    std::memcpy(info.pMappedData, rg, size_t(bytes));
    vmaFlushAllocation(eng.allocator_, sa, 0, VK_WHOLE_SIZE);
    // (not waited for: it drained the graphics queue every 16 m; the staging goes when it is done - mesh.h)
    VmaAllocator al = eng.allocator_;
    gpu_async_submit(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_, [&](VkCommandBuffer cb) {
        VkImageMemoryBarrier b{};
        b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        b.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL; b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = B.tops_image; b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        b.srcAccessMask = VK_ACCESS_SHADER_READ_BIT; b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
        VkBufferImageCopy r{};
        r.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        r.imageExtent = { uint32_t(kRockTopsN), uint32_t(kRockTopsN), 1 };
        vkCmdCopyBufferToImage(cb, stage, B.tops_image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
        b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    }, [al, stage, sa]() { vmaDestroyBuffer(al, stage, sa); });
}

void RocksSys::destroy_rock_bake() {
    if (!eng.rock_bake_) return;
    RockBakeState& B = *eng.rock_bake_;
    destroy_rock_scans();
    destroy_sea_rocks();
    if (B.tops_sampler) vkDestroySampler(eng.device_, B.tops_sampler, nullptr);
    if (B.tops_view) vkDestroyImageView(eng.device_, B.tops_view, nullptr);
    if (B.tops_image) vmaDestroyImage(eng.allocator_, B.tops_image, B.tops_alloc);
    for (const TextureSlot& t : B.bake) { texture_stream_forget(t.image); vkDestroyImageView(eng.device_, t.view, nullptr); vmaDestroyImage(eng.allocator_, t.image, t.alloc); }
    if (B.sampler) vkDestroySampler(eng.device_, B.sampler, nullptr);
    if (B.view) vkDestroyImageView(eng.device_, B.view, nullptr);
    if (B.image) vmaDestroyImage(eng.allocator_, B.image, B.alloc);
    delete eng.rock_bake_;
    eng.rock_bake_ = nullptr;
}

}  // namespace vibe
