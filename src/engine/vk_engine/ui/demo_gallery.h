#pragma once

#include "engine/texture.h"
#include "engine/log.h"
#include <stb_image.h>
#include "game/menu_nav.h"
#include "game/showcase_camera.h"
#include <imgui.h>
#include <backends/imgui_impl_vulkan.h>

namespace vibe::demo_gallery {

inline constexpr int count = int(std::size(showcase::menu));
inline constexpr int columns = game::menu::demo_columns;
inline constexpr int rows = (count + columns - 1) / columns;
static_assert(count == 8 && columns == 4, "Repack assets/hud/demo_previews.jpg when changing the film grid");

// The photo sheet belongs to the ImGui context. It borrows the HUD's linear
// sampler and stays resident between visits. A missing sheet leaves playable titles.
struct Previews {
    Texture2D texture{};
    VkDescriptorSet set{};
    float white = -1.f;

    // The HDR UI pass maps the white vertex tint to PQ(paper). Supply the
    // photo in the same colour space, relative to that tint. Convert only on
    // upload, with lookups for the transfer curves rather than per-pixel powers.
    static void encode_hdr(unsigned char* px, int n, float paper) {
        float linear[256];
        for (int i = 0; i < 256; ++i) {
            const float s = i / 255.f;
            linear[i] = s <= .04045f ? s / 12.92f : std::pow((s + .055f) / 1.055f, 2.4f);
        }
        auto pq = [paper](float channel) {
            const float p = std::pow(channel * paper / 10000.f, .1593017578125f);
            return std::pow((.8359375f + 18.8515625f * p) / (1.f + 18.6875f * p), 78.84375f);
        };
        const float tint = std::max(1.f, std::round(pq(1.f) * 255.f)) / 255.f;
        uint8_t lut[4096];
        for (int i = 0; i < 4096; ++i) lut[i] = uint8_t(std::min(1.f, pq(i / 4095.f) / tint) * 255.f + .5f);
        auto code = [&](float c) { return lut[int(std::clamp(c, 0.f, 1.f) * 4095.f + .5f)]; };
        for (int i = 0; i < n; ++i, px += 4) {
            // Linear sRGB to BT.2020.
            const float r = linear[px[0]], g = linear[px[1]], b = linear[px[2]];
            px[0] = code(.6274f*r + .3293f*g + .0433f*b);
            px[1] = code(.0691f*r + .9195f*g + .0114f*b);
            px[2] = code(.0164f*r + .0880f*g + .8956f*b);
        }
    }

    ImTextureID get(VkDevice device, VmaAllocator alloc, VkQueue queue, uint32_t family, VkSampler sampler, float paper) {
        if (white != paper && sampler) {
            if (set) {
                // A display mode change may leave the old descriptors in flight.
                vkQueueWaitIdle(queue);
                release(device, alloc);
            }
            white = paper;
            int w = 0, h = 0;
            constexpr auto path = "assets/hud/demo_previews.jpg";
            auto* pixels = stbi_load(path, &w, &h, nullptr, STBI_rgb_alpha);
            if (!pixels) {
                log::warn("[demo] Cannot read assets/hud/demo_previews.jpg");
                return 0;
            }
            if (paper > 0) encode_hdr(pixels, w*h, paper);
            texture = upload_texture_from_pixels(device, alloc, queue, family, pixels, w, h,
                                                  VK_FORMAT_R8G8B8A8_UNORM, path, false);
            stbi_image_free(pixels);
            if (texture.ok)
                set = ImGui_ImplVulkan_AddTexture(sampler, texture.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        }
        return ImTextureID(uintptr_t(set));
    }

    void release(VkDevice device, VmaAllocator alloc) {
        if (set) ImGui_ImplVulkan_RemoveTexture(set);
        if (texture.ok) destroy_texture_2d(device, alloc, texture);
        *this = {};
    }
};
inline Previews previews;

struct Grid {
    float scale, left, top, gap, width, photo, height, bottom;
    Grid(float w, float h) {
        scale = std::min(h / 1080.f, w / 1460.f);
        const float span = std::min(w - 240.f * scale, 1800.f * scale);
        left = (w - span) * .5f;
        gap = 24.f * scale;
        width = (span - (columns - 1) * gap) / columns;
        photo = width * (9.f / 16.f);
        height = photo + 70.f * scale;
        top = h * .49f - (rows * height + (rows - 1) * gap) * .5f;
        bottom = top + rows * height + (rows - 1) * gap;
    }
    void bounds(int i, ImVec2& a, ImVec2& b) const {
        a = {left + (i % columns) * (width + gap), top + (i / columns) * (height + gap)};
        b = {a.x + width, a.y + height};
    }
};

} // namespace vibe::demo_gallery
