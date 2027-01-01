// THE PHOTOGRAPHS OF THE SCANNED ROCKS (engine/cliff_assets.h; made by tools/rocks/make_scan_cliffs.py and its neighbours) on the GPU: for each
// its colour (BC1 sRGB, scene binding 85) and the scan's fine normal (BC5, binding 86), read by shaders/rock_breaker.glsl rk_scan.
// The form, the levels and the collision are the kit's as for every rock (rock_formations.cpp), the small bake's height, occlusion
// and tops rock_bake.cpp's; these two are what makes the wall a photograph from a few metres on.
//
// A file ("RKP1", then size, mips, layers, pieces, pieces with a layer of their own (u32), then every layer's colour, mip by mip, then
// every layer's normal) holds the pictures of one kit; engine/rock_pictures.h PhotoOrder is the order they get here. EACH IS A TEXTURE
// OF ITS OWN, uploaded with its small levels; the others come from the file when a rock that wears it is near (core/tex_stream_gpu.cpp asks
// rock_pictures_near, below). Whole they are 264 MB, and a few of them are ever near.
// Without the walls' file, or without the formats, gfx.scan says there are none and the rocks wear the tiling rock scan.
//   VIBE_NO_ROCK_SCANS=1   without them, to compare
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/rocks.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/state/rock_bake.h"
#include "engine/vk_engine/state/rock_formations.h"
#include "engine/globe.h"
#include "engine/log.h"
#include "engine/mesh.h"
#include "engine/rock_pictures.h"
#include "engine/stream_director.h"
#include "engine/tex_pack.h"
#include "engine/texture.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace vibe {

namespace {
constexpr uint32_t kPhotoTail = 256;      // the levels of a photograph that are always there: this many texels a side and less
constexpr uint32_t kFormat[2] = { texpack::kFormatBC1, texpack::kFormatBC5 };

struct PhotoFile { uint32_t size = 0, mips = 0, layers = 0, pieces = 0, own = 0; uint64_t bytes[2] = {}; };      // (bytes: a layer's)
bool photo_head(const char* path, PhotoFile& f) {
    FILE* fp = std::fopen(path, "rb");
    if (!fp) return false;
    char magic[4]; uint32_t h[5] = {};
    bool ok = std::fread(magic, 1, 4, fp) == 4 && std::memcmp(magic, "RKP1", 4) == 0 && std::fread(h, 4, 5, fp) == 5 &&
              h[0] >= 256 && h[0] <= 4096 && (h[0] & (h[0] - 1)) == 0 && h[1] >= 1 && h[1] <= 11 && (h[0] >> (h[1] - 1)) >= 4 && h[2] >= 1 && h[2] <= uint32_t(rockf::kPhotoSlots);
    if (ok) {
        f = { h[0], h[1], h[2], h[3], h[4], {} };
        for (int k = 0; k < 2; ++k) f.bytes[k] = texpack::mip_offset(f.size, f.size, f.mips, kFormat[k]);
        ok = std::fseek(fp, 0, SEEK_END) == 0 && uint64_t(std::ftell(fp)) == 24 + f.layers * (f.bytes[0] + f.bytes[1]);
    }
    std::fclose(fp);
    return ok;
}
}

void RocksSys::init_rock_scans(int first, int n) {
    RockBakeState& B = *eng.rock_bake_;
    B.scan = glm::vec4(0.0f);
    bool ok = n > 0 && !std::getenv("VIBE_NO_ROCK_SCANS");
    for (VkFormat f : { VK_FORMAT_BC1_RGB_SRGB_BLOCK, VK_FORMAT_BC5_UNORM_BLOCK }) {
        VkFormatProperties fp{};
        vkGetPhysicalDeviceFormatProperties(eng.physical_device_, f, &fp);
        ok = ok && (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT);
    }
    PhotoFile walls;
    if (ok) {
        ok = photo_head(rockf::kScanPhoto, walls) && int(walls.pieces) == n && walls.own <= walls.pieces && walls.own + (walls.pieces - walls.own + 3) / 4 == walls.layers;
        if (!ok) log::warnf("[rocks] %s missing or not understood - the scanned rocks have no photographs (tools/rocks/make_scan_cliffs.py makes it)", rockf::kScanPhoto);
    }
    const rockf::PhotoOrder order{ first, n, int(walls.own) };
    const struct { const char* file; const char* without; int slot, count; } kits[] = {
        { rockf::kScanPhoto, "", 0, order.stones() },
        { rockf::kStonePhoto, "the small stones are plain (tools/rocks/make_stones.py makes it)", order.stones(), 1 },
        { rockf::kFacePhoto, "the mountains' steep ground is plain (tools/rocks/mountain_face.py makes it)", order.face(), 1 },
        { rockf::kBoulderPhoto, "the boulders are plain (tools/rocks/scan_boulders.py makes it)", order.boulders(), order.cuts() - order.boulders() },
        { rockf::kCutPhoto, "the rock cut for a road is plain (tools/rocks/cut_faces.py makes it)", order.cuts(), rockf::kCutPhotos } };
    double whole = 0.0;
    if (ok && order.count() <= rockf::kPhotoSlots) {
        GpuAsyncBatch batch(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_);
        for (auto& p : B.photo) p.assign(size_t(order.count()), TextureSlot{});
        for (const auto& kit : kits) {
            PhotoFile f;
            bool there = photo_head(kit.file, f) && f.size == walls.size && int(f.layers) == kit.count;
            for (int i = 0; there && i < kit.count; ++i)
                for (int k = 0; there && k < 2; ++k) {
                    TextureStreamSource s;
                    s.path = kit.file; s.label = k ? "rock photographs: fine normal" : "rock photographs: colour";
                    s.width = s.height = f.size; s.mips = f.mips; s.pformat = kFormat[k]; s.format = k ? VK_FORMAT_R8G8B8A8_UNORM : VK_FORMAT_R8G8B8A8_SRGB;
                    s.at = 24 + (k ? f.layers * f.bytes[0] : 0) + uint64_t(i) * f.bytes[k];
                    there = rock_picture(s, kPhotoTail, B.photo[k][size_t(kit.slot + i)]);
                    whole += double(f.bytes[k]);
                }
            if (!there) { log::warnf("[rocks] %s missing or not understood - %s", kit.file, kit.without); }
        }
        B.scan = glm::vec4(float(first), float(n), float(walls.own), float(walls.size));
        log::infof("[rocks] the scanned rocks' photographs: %u wall pieces from %d on; with the small stones', the mountains' and the boulders' %d pictures of %u, a texture each: %.0f MB whole, their levels by need",
                   walls.pieces, first, order.count(), walls.size, whole / 1048576.0);
    }
    VkSamplerCreateInfo si{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
    si.magFilter = si.minFilter = VK_FILTER_LINEAR;
    si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.anisotropyEnable = VK_TRUE;
    si.maxAnisotropy = 8.0f;                           // (a wall is mostly seen along itself)
    si.maxLod = VK_LOD_CLAMP_NONE;
    vk_check(vkCreateSampler(eng.device_, &si, nullptr, &B.scan_sampler), "rock photographs' sampler");
    B.scan_sampler_ci = si;
    // (every slot is written: one without a picture gets the ground's rock - a kit's file that is missing - and is else never read)
    for (int k = 0; k < 2; ++k) {
        std::vector<VkDescriptorImageInfo> each(size_t(rockf::kPhotoSlots), VkDescriptorImageInfo{ B.scan_sampler, (k ? eng.normal_textures_ : eng.albedo_textures_)[7].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL });
        for (size_t i = 0; i < B.photo[k].size(); ++i) if (B.photo[k][i].view) each[i].imageView = B.photo[k][i].view;
        VkWriteDescriptorSet w{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        w.dstSet = eng.scene_desc_set_; w.dstBinding = 85 + uint32_t(k); w.descriptorCount = uint32_t(each.size());
        w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w.pImageInfo = each.data();
        vkUpdateDescriptorSets(eng.device_, 1, &w, 0, nullptr);
    }
}

glm::vec4 RocksSys::rock_scan_block() const { return eng.rock_bake_ ? eng.rock_bake_->scan : glm::vec4(0.0f); }

// WHO IS NEAREST: for every picture the distance to the nearest rock that wears it times how densely it lies there (repeats a metre) - what
// texstream::lod_for makes the level of that is needed. Measured to the camera, and in a film to where the next shot's lens will stand.
void RocksSys::rock_pictures_near(glm::vec3 eye, rockf::PictureNeed& need) const {
    need = {};
    if (!eng.rock_bake_) return;
    const glm::vec4 scan = eng.rock_bake_->scan;
    const rockf::PhotoOrder order{ int(scan.x), int(scan.y), int(scan.z) };
    const director::Second& next = director::the().second;
    if (eng.rockf_) {
        const RockfState& R = *eng.rockf_;
        const auto& kit = rockf::kit();      // (the cut banks behind the kits have no pictures: PictureNeed::touch leaves them out)
        const auto touch = [&](const rockf::Inst& in, glm::vec3 from) {
            if (in.piece < 0 || size_t(in.piece) >= kit.size()) return;
            need.touch(order, in.piece, glm::distance(from, glm::clamp(from, in.lo, in.hi)) * kit[size_t(in.piece)].uv_per_m / std::max(in.scale, 0.01f));
        };
        for (const auto& c : R.candidates) if (c.index < R.all.size()) touch(R.all[c.index], eye);
        if (next.on) for (const rockf::Inst& in : R.all) if (glm::distance(next.at, glm::clamp(next.at, in.lo, in.hi)) < 250.0f) touch(in, next.at);
    }
    // The boulders scattered over the home land (the plants' pipeline; cube.frag): eight pieces, made about two metres wide.
    // (two thousand among a quarter of a million plants: found once)
    struct Lying { glm::vec3 at; float size; int piece; };
    static std::vector<Lying> lying;
    static size_t of = 0;
    if (of != eng.veg_inst_cpu_.size()) {
        of = eng.veg_inst_cpu_.size();
        lying.clear();
        int first = 0;
        while (size_t(first) < eng.veg_arch_.size() && eng.veg_arch_[size_t(first)].species != 3) ++first;
        for (const VegInstance& v : eng.veg_inst_cpu_)
            if (const int a = int(v.rot_arch_phase.y + 0.5f); size_t(a) < eng.veg_arch_.size() && eng.veg_arch_[size_t(a)].species == 3)
                lying.push_back({ glm::vec3(v.pos_scale), std::max(v.pos_scale.w, 0.05f), rockf::kScattered[(a - first) % rockf::kScatteredCount].piece });
    }
    if (globe::current().home)
        for (const Lying& b : lying)
            need.touch(order, b.piece, std::max(next.nearest(eye, [&](glm::vec3 e) { return glm::distance(e, b.at); }) - 1.2f * b.size, 0.0f) * 0.7f / b.size, false);
}

void RocksSys::destroy_rock_scans() {
    RockBakeState& B = *eng.rock_bake_;
    for (auto& p : B.photo)
        for (const TextureSlot& t : p)
            if (t.image) { texture_stream_forget(t.image); vkDestroyImageView(eng.device_, t.view, nullptr); vmaDestroyImage(eng.allocator_, t.image, t.alloc); }
    if (B.scan_sampler) vkDestroySampler(eng.device_, B.scan_sampler, nullptr);
}

} // namespace vibe
