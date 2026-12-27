#pragma once
// places/bus_boards.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

#include <string>
#include <utility>
#include <vector>

namespace vibe {

using BusBoardsSys = VulkanEngine::Sys<struct BusBoardsSysTag>;

template<> struct VulkanEngine::Sys<BusBoardsSysTag> : SysBase {
    using SysBase::SysBase;

    // THE BUS STATION'S BOARDS: what is written on them just now (their cases, headings and lines are the place's own mesh).
    void tick(float dt);
    void parts(std::vector<const CastleMeshGpu*>& out) const;      // (signals_parts)
    void destroy();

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
   private:
    bool ready = false;
    float look = 0.0f;
    std::vector<Glyph> font;            // by character code; its capitals are 1 high
    std::vector<Page> pages;
    void  setup();
    void  write(Page& p, const std::vector<std::pair<int, game::LevelMesh>>& ink);
    float put(game::LevelMesh& m, std::string_view s, float x, float y, float cap, float align = 0.0f) const;      // (align 0 left, 0.5 middle, 1 right)
};

} // namespace vibe
