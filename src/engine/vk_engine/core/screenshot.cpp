// Frame capture path. capture_screenshot() blits the current swapchain
// image into the readback_buffer_ (host-mapped); write_ppm() encodes that
// buffer as a P6 PPM file. Used by the --screenshot CLI flag and (later
// hopefully) any in-game screenshot key.

#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/state/join_shots.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <future>
#include <vector>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#pragma warning(push, 0)
#include <stb_image_write.h>      // (tinygltf's copy, as stb_image.h elsewhere - not a file out of a vendor SDK's samples)
#pragma warning(pop)

namespace vibe {

void VulkanEngine::capture_screenshot(VkCommandBuffer cmd, VkImage src,
                                      VkExtent2D extent, VkImageLayout pre_layout) {
    vkinit::transition_image(cmd, src, pre_layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);

    VkBufferImageCopy region{};
    region.bufferOffset = 0;
    region.bufferRowLength = 0;
    region.bufferImageHeight = 0;
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.mipLevel = 0;
    region.imageSubresource.baseArrayLayer = 0;
    region.imageSubresource.layerCount = 1;
    region.imageOffset = {0, 0, 0};
    region.imageExtent = { extent.width, extent.height, 1 };

    vkCmdCopyImageToBuffer(cmd, src, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                           readback_buffer_, 1, &region);

    vkinit::transition_image(cmd, src, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, pre_layout);
    // Make the copy visible to the host read in write_ppm (after the fence).
    VkMemoryBarrier2 hb{ VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 };
    hb.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    hb.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    hb.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    hb.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo hdi{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    hdi.memoryBarrierCount = 1; hdi.pMemoryBarriers = &hb;
    vkCmdPipelineBarrier2(cmd, &hdi);
}

// One frame more of a film: raw pictures into an ffmpeg (on the PATH) that runs as long as the game does, 60 a second of the game's own
// time (VIBE_SHOT_CLOCK=1). Almost without loss: a cut encodes it again.
static void film_frame(const std::string& path, uint32_t w, uint32_t h, const std::vector<uint8_t>& rgb) {
    struct Pipe { FILE* f = nullptr; ~Pipe() { if (f) _pclose(f); } };
    static Pipe pipe; static bool tried = false;
    if (!tried) {
        tried = true;
        const std::string cmd = "ffmpeg -nostdin -hide_banner -loglevel error -y -f rawvideo -pix_fmt rgb24 -s " + std::to_string(w) + "x" + std::to_string(h) +
                                " -framerate 60 -i pipe:0 -vf scale=out_color_matrix=bt709:out_range=tv -colorspace bt709 -color_primaries bt709 -color_trc bt709 -c:v libx264 -preset veryfast -crf 12 -pix_fmt yuv420p \"" + path + "\"";
        pipe.f = _popen(cmd.c_str(), "wb");
        log::infof("[film] %s: %s", path.c_str(), pipe.f ? "started" : "ffmpeg could not be started");
    }
    if (pipe.f && std::fwrite(rgb.data(), 1, rgb.size(), pipe.f) != rgb.size()) { log::errorf("[film] ffmpeg stopped"); _pclose(pipe.f); pipe.f = nullptr; }
}

// One row of the picture as it was shown, as 8-bit sRGB.
static void rgb_row(const uint8_t* src, uint32_t w, uint32_t y, bool hdr, float paper, uint8_t* row) {
    for (uint32_t x = 0; x < w; ++x) {
        const uint8_t* px = src + (y * w + x) * 4;
        if (hdr) {
            // A2B10G10R10 PQ / BT.2020 -> nits -> paper-white-relative
            // BT.709 -> sRGB (highlights above paper white clip).
            uint32_t v; std::memcpy(&v, px, 4);
            float c[3] = { float(v & 1023u) / 1023.0f, float((v >> 10) & 1023u) / 1023.0f,
                           float((v >> 20) & 1023u) / 1023.0f };
            for (float& e : c) {
                float p = std::pow(e, 1.0f / 78.84375f);
                float n = std::max(p - 0.8359375f, 0.0f) / (18.8515625f - 18.6875f * p);
                e = std::pow(n, 1.0f / 0.1593017578125f) * 10000.0f / paper;
            }
            float r =  1.6605f * c[0] - 0.5876f * c[1] - 0.0728f * c[2];
            float g = -0.1246f * c[0] + 1.1329f * c[1] - 0.0083f * c[2];
            float b = -0.0182f * c[0] - 0.1006f * c[1] + 1.1187f * c[2];
            float o[3] = { r, g, b };
            for (int k = 0; k < 3; ++k) {
                float l = std::clamp(o[k], 0.0f, 1.0f);
                float s = l <= 0.0031308f ? l * 12.92f : 1.055f * std::pow(l, 1.0f / 2.4f) - 0.055f;
                row[x * 3 + k] = static_cast<uint8_t>(s * 255.0f + 0.5f);
            }
            continue;
        }
        row[x * 3 + 0] = px[2];  // R from BGRA's B-position
        row[x * 3 + 1] = px[1];
        row[x * 3 + 2] = px[0];
    }
}

// A PHOTO (F12) is turned into a file on a worker: 1.6 s for 3440 x 1369 on the frame thread, a freeze at every photo.
static void photo_in_background(std::string path, uint32_t w, uint32_t h, std::vector<uint8_t> raw, bool hdr, float paper) {
    static std::vector<std::future<void>> jobs;      // (waited for when the game ends)
    std::erase_if(jobs, [](auto& j) { return j.wait_for(std::chrono::seconds(0)) == std::future_status::ready; });
    if (jobs.size() >= 4) { jobs.front().wait(); jobs.erase(jobs.begin()); }      // (19 MB each)
    jobs.push_back(std::async(std::launch::async, [path = std::move(path), w, h, raw = std::move(raw), hdr, paper] {
        std::vector<uint8_t> all(size_t(w) * h * 3);
        for (uint32_t y = 0; y < h; ++y) rgb_row(raw.data(), w, y, hdr, paper, all.data() + size_t(y) * w * 3);
        if (stbi_write_png(path.c_str(), int(w), int(h), 3, all.data(), int(w) * 3)) log::infof("[screenshot] photo written: %s (%ux%u)", path.c_str(), w, h);
        else log::errorf("failed to write screenshot: %s", path.c_str());
    }));
}

void VulkanEngine::write_ppm(const std::string& path, uint32_t w, uint32_t h, bool background) {
    vmaInvalidateAllocation(allocator_, readback_alloc_, 0, VK_WHOLE_SIZE);   // non-coherent memory
    VmaAllocationInfo info{};
    vmaGetAllocationInfo(allocator_, readback_alloc_, &info);
    void* mapped = info.pMappedData;
    if (!mapped) {
        log::errorf("readback buffer has no mapped pointer");
        return;
    }
    const VkDeviceSize need = static_cast<VkDeviceSize>(w) * h * 4;
    if (need > readback_size_) {
        log::errorf("readback buffer too small: have %llu, need %llu",
                    static_cast<unsigned long long>(readback_size_),
                    static_cast<unsigned long long>(need));
        return;
    }

    const bool png = path.size() > 4 && path.compare(path.size() - 4, 4, ".png") == 0;
    const bool film = path.size() > 4 && path.compare(path.size() - 4, 4, ".mp4") == 0;      // (--screenshot-burst into one film: no 6 MB picture a frame on the disk)
    if (png && background) {
        const uint8_t* m = static_cast<const uint8_t*>(mapped);
        photo_in_background(path, w, h, std::vector<uint8_t>(m, m + need), hdr_active_, std::max(80.0f, rt_.hdr_paper_nits));
        return;
    }
    std::vector<uint8_t> all;
    if (png || film) all.resize(size_t(w) * h * 3);
    std::ofstream out;
    if (!png && !film) {
        out.open(path, std::ios::binary);
        if (!out) {
            log::errorf("failed to open screenshot path: %s", path.c_str());
            return;
        }
        out << "P6\n" << w << " " << h << "\n255\n";
    }

    const uint8_t* src = static_cast<const uint8_t*>(mapped);
    const float paper = std::max(80.0f, rt_.hdr_paper_nits);
    std::vector<uint8_t> row(w * 3);
    for (uint32_t y = 0; y < h; ++y) {
        rgb_row(src, w, y, hdr_active_, paper, row.data());
        if (png || film) std::memcpy(all.data() + size_t(y) * w * 3, row.data(), row.size());
        else out.write(reinterpret_cast<const char*>(row.data()),
                       static_cast<std::streamsize>(row.size()));
    }
    if (film) { film_frame(path, w, h, all); return; }
    if (png) join_shots::measure(all.data(), w, h, current_frame_view_.vp, path);      // (a road join's picture: its two patches, to the log)
    if (png && !stbi_write_png(path.c_str(), int(w), int(h), 3, all.data(), int(w) * 3))
        log::errorf("failed to write screenshot: %s", path.c_str());
    log::infof("screenshot written: %s (%ux%u)  brushes=%zu  dyn=%zu  proj=%zu  spark=%zu",
               path.c_str(), w, h,
               world_.brushes.size(), dyn_props_.size(),
               projectiles_.size(), particles_.size());
}

} // namespace vibe
