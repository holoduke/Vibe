// THE EQUIPMENT KIT'S ATLAS (2026-12-04): one baked picture for the launch site's instruments and
// fittings - dial faces, nameplates, tags, a flange's bolt circle, a weld bead, a jacket's seam
// (tools/rocket/gse_kit.py paints it; shaders/gse_kit.glsl reads it; docs/ARCHITECTURE.md "The tank
// farm's instruments").
//
// WHERE IT IS BOUND. The 53 scene texture slots are all taken, and one more would change the count in
// every shader that declares the arrays (the ground's, the lighting pass's, the ray-marched
// terrain's). So the atlas is NOT a slot: it is a texture of its own, a 2D array of two layers, at the
// scene set's binding 68. Only the mesh pass's fragment shader (cube.frag) declares it; a mesh part
// asks for it with texture index -26 (rocket.cpp kMats `gse_kit`) and its uv is the place in the atlas.
//   layer 0: colour (sRGB values in an UNORM picture; the shader takes them to linear), a = roughness
//   layer 1: the normal's x, y (tangent space, 0.5 = flat), b = metal, a = occlusion
// Files: assets/rocket/kit_c.png (colour), kit_n.png (normal x, y; b occlusion), kit_m.png (r
// roughness, g metal). Missing: a grey 4 x 4 picture - the binding must be valid.
// The sports centre adds another colour/normal pair to this binding when present.
// The old cabin's printed sheet is a third pair (layers 4 and 5; tools/shed/sheet.py, shaders/cabin_finish.glsl -84).
// Each pair with its mip chain takes 21.3 MiB as RGBA8. BLOCK-COMPRESSED since 2026-12-24 (a quarter of that): the first start
// with these pictures draws them as RGBA8 and packs them (BC7, every level) on a worker into cache/kit_atlas.bc7; later
// starts read that file and decode no picture. VIBE_KIT_RGBA8=1: as before.
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/ground.h"
#include "engine/vk_initializers.h"
#include "engine/log.h"
#include "engine/cache_dir.h"
#include "engine/jobs.h"
#include "engine/resource.h"
#include "engine/tex_cache.h"
#include "engine/tex_format.h"
#include "engine/tex_pack.h"
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

extern "C" {
    unsigned char* stbi_load(const char*, int*, int*, int*, int);
    void           stbi_image_free(void*);
}

namespace vibe {
namespace {
struct KitAtlas {
    VkImage image = VK_NULL_HANDLE; VmaAllocation alloc = nullptr;
    VkImageView view = VK_NULL_HANDLE; VkSampler sampler = VK_NULL_HANDLE;
};
KitAtlas g_kit;

// the next smaller level of an RGBA8 picture (a box of four)
std::vector<uint8_t> half(const std::vector<uint8_t>& s, uint32_t w, uint32_t h) {
    const uint32_t w2 = std::max(w / 2, 1u), h2 = std::max(h / 2, 1u);
    std::vector<uint8_t> d(size_t(w2) * h2 * 4);
    for (uint32_t y = 0; y < h2; ++y)
        for (uint32_t x = 0; x < w2; ++x)
            for (int c = 0; c < 4; ++c) {
                const uint32_t x0 = std::min(2 * x, w - 1), x1 = std::min(2 * x + 1, w - 1), y0 = std::min(2 * y, h - 1), y1 = std::min(2 * y + 1, h - 1);
                const uint32_t v = s[(size_t(y0) * w + x0) * 4 + c] + s[(size_t(y0) * w + x1) * 4 + c] + s[(size_t(y1) * w + x0) * 4 + c] + s[(size_t(y1) * w + x1) * 4 + c];
                d[(size_t(y) * w2 + x) * 4 + c] = uint8_t((v + 2) / 4);
            }
    return d;
}

// ---- the packed copy
const std::string& packed_path() { static const std::string p = cache_path("kit_atlas.bc7"); return p; }
constexpr double kPackedMinDb = 28.0;      // (a channel below this: all stay RGBA8. The worst, 30 dB, is the sports ground's own grain in its normals - 1.8 degrees; the colours are 38 and up)
struct PackedHead { char magic[4]; uint32_t w, h, layers, levels, bc7; uint64_t stamp, bytes; };
jobs::Group g_pack_job;
// What the pictures are: their sizes and times of writing.
uint64_t sources_stamp() {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](uint64_t v) { h = (h ^ v) * 1099511628211ull; h ^= h >> 29; };
    std::vector<std::string> files = { "assets/rocket/kit_c.png", "assets/rocket/kit_n.png", "assets/rocket/kit_m.png" };
    for (const char* uri : { "pkg:sports/surface.png", "pkg:sports/surface_n.png", "pkg:old_shed/sheet.png", "pkg:old_shed/sheet_n.png" }) files.push_back(res::resolve(uri));
    for (const std::string& p : files) {
        std::error_code ec;
        const auto size = p.empty() ? 0 : std::filesystem::file_size(p, ec);
        if (p.empty() || ec) { mix(1); continue; }
        mix(uint64_t(size));
        mix(uint64_t(std::filesystem::last_write_time(p, ec).time_since_epoch().count()));
    }
    return h;
}
}  // namespace

void GroundSys::init_kit_atlas() {
    KitAtlas& K = g_kit;
    struct Lv { uint32_t w, h; size_t off[6]; };
    std::vector<Lv> lv;
    std::vector<uint8_t> all;
    uint32_t count = 0;
    const uint64_t stamp = sources_stamp();
    const bool pack = !std::getenv("VIBE_KIT_RGBA8");
    bool packed = false, keep_plain = !pack;
    PackedHead ph{};
    if (std::ifstream f(packed_path(), std::ios::binary); pack && f && f.read(reinterpret_cast<char*>(&ph), sizeof(ph)) &&
        std::memcmp(ph.magic, "KIT2", 4) == 0 && ph.stamp == stamp) {
        keep_plain = !ph.bc7;
        if (ph.bc7 && ph.w && ph.h && ph.w <= 8192 && ph.h <= 8192 && ph.layers >= 2 && ph.layers <= 6 && ph.levels <= 14) {
            size_t at = 0;
            for (uint32_t m = 0; m < ph.levels; ++m) {
                Lv l{ std::max(ph.w >> m, 1u), std::max(ph.h >> m, 1u), {} };
                const size_t one = size_t((l.w + 3) / 4) * ((l.h + 3) / 4) * 16;
                for (uint32_t i = 0; i < ph.layers; ++i) { l.off[i] = at; at += one; }
                lv.push_back(l);
            }
            if (at == ph.bytes) {
                all.resize(at);
                packed = bool(f.read(reinterpret_cast<char*>(all.data()), std::streamsize(at)));
            }
            if (packed) count = ph.layers;
            else { lv.clear(); all.clear(); }
        }
    }
    int w = int(ph.w), h = int(ph.h);
    bool ok = packed;
    if (!packed) {
    w = h = 0;
    int c = 0, wn = 0, hn = 0, wm = 0, hm = 0;
    unsigned char* pc = ::stbi_load("assets/rocket/kit_c.png", &w, &h, &c, 4);
    unsigned char* pn = ::stbi_load("assets/rocket/kit_n.png", &wn, &hn, &c, 4);
    unsigned char* pm = ::stbi_load("assets/rocket/kit_m.png", &wm, &hm, &c, 4);
    ok = pc && pn && pm && w == wn && h == hn && w == wm && h == hm && w > 0 && h > 0;
    if (!ok) { w = h = 4; log::warnf("[kit] assets/rocket/kit_c.png / kit_n.png / kit_m.png missing or of different sizes - the equipment's atlas is plain grey (blender -b --python tools/rocket/make_rocket.py)"); }
    std::vector<uint8_t> L0(size_t(w) * h * 4), L1(size_t(w) * h * 4);
    for (size_t i = 0; i < size_t(w) * h; ++i) {
        if (ok) {
            L0[i * 4 + 0] = pc[i * 4 + 0]; L0[i * 4 + 1] = pc[i * 4 + 1]; L0[i * 4 + 2] = pc[i * 4 + 2]; L0[i * 4 + 3] = pm[i * 4 + 0];
            L1[i * 4 + 0] = pn[i * 4 + 0]; L1[i * 4 + 1] = pn[i * 4 + 1]; L1[i * 4 + 2] = pm[i * 4 + 1]; L1[i * 4 + 3] = pn[i * 4 + 2];
        } else {
            L0[i * 4 + 0] = L0[i * 4 + 1] = L0[i * 4 + 2] = 128; L0[i * 4 + 3] = 150;
            L1[i * 4 + 0] = L1[i * 4 + 1] = 128; L1[i * 4 + 2] = 0; L1[i * 4 + 3] = 255;
        }
    }
    if (pc) ::stbi_image_free(pc);
    if (pn) ::stbi_image_free(pn);
    if (pm) ::stbi_image_free(pm);
    // Both sports maps already use the channel layout above. Keep the two-layer fallback
    // for installations without this package. The shader checks the layer count.
    std::vector<std::vector<uint8_t>> layers;
    layers.emplace_back(std::move(L0));
    layers.emplace_back(std::move(L1));
    // (a pair is taken whole or not at all; returns whether it came in)
    const auto add_pair = [&](std::initializer_list<const char*> uris) {
        const size_t before = layers.size();
        for (const char* uri : uris) {
            const auto path = res::resolve(uri);
            if (path.empty()) break;
            int sw = 0, sh = 0;
            auto* data = ::stbi_load(path.c_str(), &sw, &sh, &c, 4);
            if (data && sw == w && sh == h) layers.emplace_back(data, data + size_t(w) * h * 4);
            if (data) ::stbi_image_free(data);
        }
        if (layers.size() == before + 2) return true;
        layers.resize(before);
        return false;
    };
    // The shader finds a pair by its place: the cabin's sheet stands behind the sports centre's, so it needs those layers first.
    if (add_pair({"pkg:sports/surface.png", "pkg:sports/surface_n.png"})) add_pair({"pkg:old_shed/sheet.png", "pkg:old_shed/sheet_n.png"});
    count = uint32_t(layers.size());
    if (ok && !keep_plain) {      // packed for the next start, on a worker (seconds of its time)
        auto px = std::make_shared<std::vector<std::vector<uint8_t>>>(layers);
        jobs::run_long(g_pack_job, [px, w, h, stamp] {
            PackedHead head{ { 'K', 'I', 'T', '2' }, uint32_t(w), uint32_t(h), uint32_t(px->size()), 0, 1, stamp, 0 };
            std::vector<std::vector<uint8_t>> mips;
            double worst = 99.0;
            for (auto& image : *px) {
                texfmt::Quality q;
                mips.push_back(texfmt::encode_mips(image.data(), w, h, false, texpack::kFormatBC7, head.levels, q, 2, 2));
                log::infof("[kit] layer %zu packed: %.1f / %.1f / %.1f / %.1f dB", mips.size() - 1, q.psnr[0], q.psnr[1], q.psnr[2], q.psnr[3]);
                worst = std::min(worst, q.worst);
                std::vector<uint8_t>().swap(image);
            }
            head.bc7 = worst >= kPackedMinDb ? 1 : 0;
            std::vector<uint8_t> out;
            size_t at = 0;
            for (uint32_t m = 0; head.bc7 && m < head.levels; ++m) {      // (level by level, the layers side by side: as it is copied)
                const size_t one = size_t((std::max(head.w >> m, 1u) + 3) / 4) * ((std::max(head.h >> m, 1u) + 3) / 4) * 16;
                for (const auto& l : mips) {
                    if (at + one > l.size()) return;
                    out.insert(out.end(), l.begin() + std::ptrdiff_t(at), l.begin() + std::ptrdiff_t(at + one));
                }
                at += one;
            }
            head.bytes = out.size();
            std::error_code ec;
            std::filesystem::create_directories(cache_root(), ec);
            const std::string tmp = packed_path() + ".tmp";
            bool good = false;
            if (std::ofstream f(tmp, std::ios::binary); f) {
                f.write(reinterpret_cast<const char*>(&head), sizeof(head));
                f.write(reinterpret_cast<const char*>(out.data()), std::streamsize(out.size()));
                good = f.good();
            }
            if (good) std::filesystem::rename(tmp, packed_path(), ec);
            log::infof("[kit] mesh atlas packed for the next start: %.1f MB, worst channel %.1f dB%s", double(out.size()) / 1048576.0, worst,
                       head.bc7 ? "" : " - too poor, it stays RGBA8");
        });
    }
    {
        uint32_t lw = uint32_t(w), lh = uint32_t(h);
        all.reserve(size_t(w) * h * 4 * count * 4 / 3 + 1024);
        for (;;) {
            Lv l{ lw, lh, {} };
            for (uint32_t i = 0; i < count; ++i) {
                l.off[i] = all.size();
                all.insert(all.end(), layers[i].begin(), layers[i].end());
            }
            lv.push_back(l);
            if (lw == 1 && lh == 1) break;
            for (auto& image : layers) image = half(image, lw, lh);
            lw = std::max(lw / 2, 1u); lh = std::max(lh / 2, 1u);
        }
    }
    }
    const VkFormat format = packed ? VK_FORMAT_BC7_UNORM_BLOCK : VK_FORMAT_R8G8B8A8_UNORM;
    VkImageCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D; ici.format = format;
    ici.extent = { uint32_t(w), uint32_t(h), 1 };
    ici.mipLevels = uint32_t(lv.size()); ici.arrayLayers = count; ici.samples = VK_SAMPLE_COUNT_1_BIT; ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE; ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    vk_check(vmaCreateImage(eng.allocator_, &ici, &aci, &K.image, &K.alloc, nullptr), "kit atlas image");
    VkImageViewCreateInfo vci{};
    vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vci.image = K.image; vci.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY; vci.format = format;
    vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, uint32_t(lv.size()), 0, count };
    vk_check(vkCreateImageView(eng.device_, &vci, nullptr, &K.view), "kit atlas view");
    VkSamplerCreateInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    si.magFilter = si.minFilter = VK_FILTER_LINEAR; si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.anisotropyEnable = VK_TRUE; si.maxAnisotropy = 8.0f; si.maxLod = VK_LOD_CLAMP_NONE;
    vk_check(vkCreateSampler(eng.device_, &si, nullptr, &K.sampler), "kit atlas sampler");

    VkBuffer stage = VK_NULL_HANDLE; VmaAllocation stage_alloc = nullptr; VmaAllocationInfo info{};
    VkBufferCreateInfo bci{};
    bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO; bci.size = all.size(); bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    VmaAllocationCreateInfo sci{};
    sci.usage = VMA_MEMORY_USAGE_AUTO;
    sci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    vk_check(vmaCreateBuffer(eng.allocator_, &bci, &sci, &stage, &stage_alloc, &info), "kit atlas staging");
    std::memcpy(info.pMappedData, all.data(), all.size());
    vmaFlushAllocation(eng.allocator_, stage_alloc, 0, VK_WHOLE_SIZE);
    vkinit::one_time_submit(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_, [&](VkCommandBuffer cb) {
        vkinit::transition_image(cb, K.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        std::vector<VkBufferImageCopy> cp;
        for (size_t m = 0; m < lv.size(); ++m)
            for (uint32_t l = 0; l < count; ++l) {
                VkBufferImageCopy r{};
                r.bufferOffset = lv[m].off[l];
                r.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, uint32_t(m), l, 1 };
                r.imageExtent = { lv[m].w, lv[m].h, 1 };
                cp.push_back(r);
            }
        vkCmdCopyBufferToImage(cb, stage, K.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, uint32_t(cp.size()), cp.data());
        vkinit::transition_image(cb, K.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    });
    vmaDestroyBuffer(eng.allocator_, stage, stage_alloc);

    VkDescriptorImageInfo ii{ K.sampler, K.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet wr{};
    wr.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    wr.dstSet = eng.scene_desc_set_;
    wr.dstBinding = 68;
    wr.descriptorCount = 1;
    wr.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    wr.pImageInfo = &ii;
    vkUpdateDescriptorSets(eng.device_, 1, &wr, 0, nullptr);
    if (ok) log::infof("[kit] mesh atlas: %d x %d, %u layers, %zu levels, %.1f MB%s", w, h, count, lv.size(), double(all.size()) / 1048576.0, packed ? " (packed)" : "");
}

void GroundSys::destroy_kit_atlas() {
    jobs::wait(g_pack_job);
    KitAtlas& K = g_kit;
    if (K.sampler) vkDestroySampler(eng.device_, K.sampler, nullptr);
    if (K.view) vkDestroyImageView(eng.device_, K.view, nullptr);
    if (K.image) vmaDestroyImage(eng.allocator_, K.image, K.alloc);
    K = KitAtlas{};
}

}  // namespace vibe
