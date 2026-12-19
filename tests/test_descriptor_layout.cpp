#include "engine/vk_engine/descriptor_layout.h"

#include <catch2/catch_test_macros.hpp>
#include <set>

using namespace vibe::descriptors;

TEST_CASE("descriptor pools count array elements and ignore empty slots", "[descriptor]") {
    std::array<VkDescriptorSetLayoutBinding, 4> layout{};
    layout[0] = {0, VK_DESCRIPTOR_TYPE_SAMPLER, 2, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    layout[2] = {31, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 120, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    layout[3] = {66, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    auto sizes = pool_sizes(layout);
    REQUIRE(sizes.size() == 2);
    CHECK(sizes[0].type == VK_DESCRIPTOR_TYPE_SAMPLER);
    CHECK(sizes[0].descriptorCount == 3);
    CHECK(sizes[1].type == VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE);
    CHECK(sizes[1].descriptorCount == 120);
}

TEST_CASE("deferred lighting includes the shared shelter map and all filter resources", "[descriptor]") {
    const auto layout = deferred_bindings(37);
    std::set<uint32_t> ids;
    for (const auto& b : layout) {
        REQUIRE(b.descriptorCount > 0);
        REQUIRE(ids.insert(b.binding).second);
        CHECK((b.stageFlags & VK_SHADER_STAGE_FRAGMENT_BIT) != 0);
        if (b.binding == kWeatherShelter) {
            CHECK(b.descriptorType == VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER);
            CHECK(b.descriptorCount == 1);
        } else {
            CHECK((b.stageFlags & VK_SHADER_STAGE_COMPUTE_BIT) != 0);
        }
    }
    for (uint32_t slot = 0; slot < 52; ++slot) CHECK(ids.contains(slot));
    CHECK(ids.contains(66));
    const auto sizes = pool_sizes(layout);
    auto count = [&](VkDescriptorType type) {
        for (const auto& size : sizes) if (size.type == type) return size.descriptorCount;
        return 0u;
    };
    CHECK(count(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER) == 37 + 18);
    CHECK(count(VK_DESCRIPTOR_TYPE_STORAGE_BUFFER) == 9);
    CHECK(count(VK_DESCRIPTOR_TYPE_STORAGE_IMAGE) == 23);
    CHECK(count(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER) == 1);
    CHECK(count(VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR) == 1);
}
