#pragma once
// The city's own code behind the engine's BusBoardsSys (engine/vk_engine/systems/bus_boards.h: what each function is asked): bus_boards.cpp.
#include "engine/vk_engine/systems/bus_boards.h"
#include "game/level.h"

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace vibe {
using BusBoardsCity = VulkanEngine::Sys<struct BusBoardsCityTag>;

template<> struct VulkanEngine::Sys<BusBoardsCityTag> final : BusBoardsSys {      // (a member of the engine: it may use its private parts)
    using BusBoardsSys::BusBoardsSys;

    void tick(float dt) override;
    void parts(std::vector<const CastleMeshGpu*>& out) const override;
    void destroy() override;

    enum Ink : int { White, Green, Dim, North, South, Black, kInks };      // (North, South: the two ways round, a colour each)
    struct Glyph { float adv = 0.0f; std::vector<glm::vec2> tri; };
    // One text for all boards of a kind: `at`: where such a board's face is (its lower left corner, x to the reader's right, y up, z to him).
    struct Page {
        int bay = 0;                    // 0: all departures; -1: the clock's hands; else what a bay's own sign says
        std::string text;               // what it says (it is written anew when that changes)
        std::vector<glm::mat4> at;
        std::vector<CastleMeshGpu> ink; // its own meshes, and a record of them for every board
        std::vector<CastleMeshGpu> shown;
    };
    bool ready = false;
    float look = 0.0f;
    std::vector<Glyph> font;            // by character code; its capitals are 1 high
    std::vector<Page> pages;
    void  setup();
    void  write(Page& p, const std::vector<std::pair<int, game::LevelMesh>>& ink);
    float put(game::LevelMesh& m, std::string_view s, float x, float y, float cap, float align = 0.0f) const;      // (align 0 left, 0.5 middle, 1 right)
};
} // namespace vibe
