#pragma once
// A ROAD'S TUNNEL (2026-12-28, the owner: "maybe also add a tunnel instead of a deep carve"). A stretch of a road's line (sector_roads.h
// Bore, `bore <from> <to> <0|1> <0|1>` in a `ways` file) runs through the mountain: the land over it stays whole.
//
//   WHAT IS SEEN: a lined tube (kerbs and walkways, white panels, a vault of cast concrete, lamps, a green way out every 120 m) and a stone
//   portal at each mouth, made of the line like the rest of the road (mesh_text).
//   THE HOLE: the land is one height a point, so it cannot have a mouth in it. The picture of the ground leaves it out inside the tube's
//   outline at a portal (shaders/tunnel_mouth.glsl; the nearest mouths go to the shaders: vk_engine/places/tunnels.cpp). From inside
//   nothing of the land is in the way: its underside is never drawn.
//   WHAT IS STOOD ON: for whoever is in the tube the ground there is the road's bed (Tubes::ground), for whoever walks over the mountain
//   it is the mountain. The tube's walls are triangles for the physics like the road (tunnel_triangles).
#include "engine/sector_roads.h"

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace vibe::sector_roads {

// Its outline, metres from the road's edge and over it: a walkway, a wall, and a vault over both.
constexpr float kWalk = 0.95f, kKerb = 0.16f, kWallTop = 2.9f, kVault = 3.3f, kWallOut = 1.02f;
constexpr float kTubeTop = kWallTop + kVault;            // 6.2 m
constexpr float kPortalTop = 8.3f, kPortalHalf = 7.6f;   // the portal's wall: how high over the road, and how wide it stays that high; its wings go down from there at 45 degrees
constexpr float kPortalWing = 5.0f;
constexpr float kPortalBack = 1.3f;                      // m behind the portal's plane before the mountain begins again: the land's samples lie 1.2 m apart, nearer it would stand out through the wall

std::vector<Mouth> mouths(const Line& l);
bool bored(const Line& l, float u);                          // (u: metres from its first point)
// The line without its tunnels, or only those: whole lines, cut where the portals stand. `more`: so many metres more of each.
std::vector<Line> open_parts(const Line& l, float more = 0.0f);
std::vector<Line> bored_parts(const Line& l);

// How high the ground behind a portal may be (over the road's edge there) at a point: the top of its wall, and up from there; `aside`: how
// far it lies from the road's middle. false: the point does not lie behind this portal.
bool portal_ground(const Mouth& m, float x, float z, float& most, float& aside);
bool tunnel_material(std::string_view name);      // one of a tunnel's own (sector_roads_land.h kTunnelLines): what has it lies in the mountain

std::string tunnel_col(const Line& l);      // its lamps (`lightin`) and its roof (`shelter`: no rain in it), for the place's sidecar
void tunnel_triangles(const Line& l, const std::function<glm::vec3(glm::vec3)>& to, std::vector<glm::vec3>& out);

// THE TUNNELS NEAR HERE while the game runs, in the chart's coordinates. Made anew when places come or go, and swapped in whole: a car's
// ground is worked out on other threads.
struct Tubes {
    Field f;
    std::vector<Mouth> mouths;
    // The ground at (x, z) for somebody at height `y`: `h` (the land's), or the bed of the road under it while he is in the tube.
    float ground(float x, float z, float h, float y) const {
        float d, road;
        if (!f.near_edge(x, z, d, road) || y > road + kPortalTop - 1.0f || y < road - 12.0f) return h;
        if (d > 3.2f) return std::min(h, road + kPortalTop);      // (behind its walls no higher than they are: the physics' grid rounds a floor beside a mountain of 200 m by half a metre)
        return std::min(h, road - kOver);      // (also where the land only begins to rise over it, at the mouth: a step of 2 m there kicked the wheels and the view)
    }
    bool over(float x, float z, float y) const { float d, road; return f.near_edge(x, z, d, road) && y > road + kPortalTop - 1.0f; }      // on the mountain, with the road under it
    bool in(glm::vec3 p) const { float d, road; return f.near_edge(p.x, p.z, d, road) && d < kWallOut && p.y > road - 1.0f && p.y < road + kTubeTop; }
};
class NearTubes {
public:
    void set(std::shared_ptr<const Tubes> t) { any_.store(t != nullptr && !t->f.empty()); at_.store(std::move(t)); }
    void who(float y) { who_.store(y, std::memory_order_relaxed); }      // (the player's height, once a frame)
    float ground(float x, float z, float h) const {
        if (!any_.load(std::memory_order_relaxed)) return h;
        const std::shared_ptr<const Tubes> t = at_.load();
        return t ? t->ground(x, z, h, who_.load(std::memory_order_relaxed)) : h;
    }
    bool over(float x, float z, float y) const { const std::shared_ptr<const Tubes> t = get(); return t && t->over(x, z, y); }
    std::shared_ptr<const Tubes> get() const { return any_.load(std::memory_order_relaxed) ? at_.load() : nullptr; }
private:
    std::atomic<bool> any_{false};
    std::atomic<float> who_{0.0f};
    std::atomic<std::shared_ptr<const Tubes>> at_;
};
NearTubes& near_tubes();

}  // namespace vibe::sector_roads
