#pragma once
#include "game/level.h"
#include <glm/geometric.hpp>
#include <glm/common.hpp>
#include <array>
#include <cstdint>
#include <string_view>

namespace vibe::car_plate {

// Registration is a property of the vehicle. A parked commuter can change
// draw slots and later become a player's car without changing its number.
// Two letters from a 16-letter alphabet and four digits. The multiplier
// is coprime to 2560000, so distinct inputs cannot alias. A float carries
// these integers exactly to the plate material in both mesh draw paths.
constexpr uint32_t serial(uint16_t key, bool traffic) {
    const uint32_t id = uint32_t(key) + (traffic ? 65536u : 0u);
    return (id * 15401u + 873461u) % 2560000u;
}

constexpr int material = -20; // normal slot. Albedo -19 uses the road signs' retroreflection.
template<class Draws, class Car>
void assign(Draws& draws, const Car& car, uint16_t key, bool traffic) {
    const float code = float(serial(key, traffic));
    const size_t count = car.n_parts();
    for (size_t i = 0; i < count; ++i) {
        auto& draw = draws[car.draw_first+i];
        if (draw.tex_normal == material) draw.uv_scale = code;
    }
}

struct Mount {
    float y, z, width = .52f, height = .122f, x = 0.f;
};
struct Pair { Mount front, rear; };

// Surfaces in body.mesh coordinates, including the bumper accessories
// of the two reinforced vehicles. Positive Z is the tail.
constexpr Pair mounts(std::string_view path) {
    const auto name = path.substr(path.find_last_of("/\\") + 1);
    if (name == "strada") return {{.267f,-2.35f,.48f,.10f},{.477f,2.300f,.49f,.107f}};
    if (name == "faro")   return {{.336f,-2.104f,.48f,.10f},{.706f,1.938f,.49f,.107f}};
    if (name == "quill")  return {{.308f,-2.40f,.48f,.10f},{.648f,2.426f,.49f,.107f}};
    if (name == "mesa")   return {{.461f,-2.338f,.48f,.10f},{.779f,2.258f,.49f,.107f}};
    if (name == "luma")   return {{.236f,-2.169f,.44f,.094f},{.416f,2.113f,.46f,.104f}};
    if (name == "jeep")      return {{.510f,-1.900f,.46f,.112f}, {.490f,1.909f,.302f,.110f,.350f}};
    if (name == "sportscar") return {{.356f,-2.382f,.474f,.112f}, {.518f,2.207f}};
    if (name == "hatchback") return {{.335f,-2.121f,.51f,.105f}, {.725f,1.900f,.49f,.106f}};
    if (name == "saloon" || name == "police") return {{.412f,-2.337f}, {.610f,2.486f}};
    if (name == "estate")    return {{.412f,-2.367f}, {.728f,2.465f,.524f,.109f}};
    if (name == "muscle")    return {{.455f,-2.296f}, {.464f,2.534f}};
    if (name == "roadster")  return {{.253f,-2.079f,.418f,.092f}, {.480f,2.108f,.416f,.098f}};
    if (name == "suv") {
        if (path.ends_with("military_police/suv")) return {{.49f,-2.507f}, {.79f,2.396f}};
        return {{.552f,-2.325f,.483f,.103f}, {.79f,2.396f}};
    }
    if (name == "pickup")    return {{.443f,-2.560f}, {.568f,2.814f}};
    if (name == "bries") return {{.553f,-2.428f,.442f,.100f}, {.624f,2.248f,.442f,.100f}};
    if (name == "storm") return {{.374f,-2.584f,.442f,.100f}, {.928f,2.370f,.442f,.100f}};
    if (name == "van" || name == "ambulance") {
        if (path.ends_with("armoured/van")) return {{.49f,-2.777f}, {.655f,2.670f,.49f,.114f}};
        return {{.620f,-2.564f,.49f,.114f}, {.655f,2.670f,.49f,.114f}};
    }
    if (name == "truck" || name == "tipper" || name == "towtruck")
        return {{.89f,-2.829f}, {.753f,3.30f}};
    if (name == "bus")       return {{.430f,-4.515f,.52f,.107f}, {.451f,4.575f,.54f,.116f}};
    if (name == "tug")       return {{.318f,-2.202f}, {.318f,2.202f}};
    if (name == "refueller") return {{.576f,-4.500f}, {.333f,4.750f}};
    if (name == "crashtender") return {{.631f,-4.350f}, {.495f,6.545f,.52f,.112f}};
    // The purpose-built bangers, open-wheel racers, racing coupes and
    // the road roller have no registration mounts.
    return {};
}

// A thin rounded holder with a lip and an inset printed face. Each end
// belongs to its own host panel, including when a bumper breaks away.
inline game::MeshGroup make(const Mount& at) {
    game::MeshGroup group;
    group.name = at.z > 0.f ? "registration_rear" : "registration_front";
    auto& m = group.mesh;
    m.tex_albedo = -19;
    m.tex_normal = material;
    m.clean = true;
    m.relief = 0.f;
    m.show_m = 95.f;
    m.tint = m.fallback = glm::vec3(.76f);
    const float sign = at.z > 0.f ? 1.f : -1.f;
    const glm::vec3 outward(0.f, 0.f, sign);
    const auto vertex = [&](float x, float y, float d, glm::vec3 normal, bool face) {
        const glm::vec3 p(at.x + sign*x, at.y + y, at.z + sign*d);
        // The rear face uses the second UV strip for the amber backing.
        m.verts.push_back({p, normal, face ? x/at.width + (sign > 0 ? 2.5f : .5f) : -1.f, face ? y/at.height + .5f : -1.f});
        m.bmin = glm::min(m.bmin, p);
        m.bmax = glm::max(m.bmax, p);
    };
    const float w = .5f*at.width, h = .5f*at.height, r = .009f;
    const std::array<glm::vec2,8> rim = {{{-w+r,-h},{w-r,-h},{w,-h+r},{w,h-r},
                                          {w-r,h},{-w+r,h},{-w,h-r},{-w,-h+r}}};
    for (auto v : rim) vertex(v.x, v.y, .008f, outward, true);
    for (uint32_t i = 1; i < 7; ++i) m.idx.insert(m.idx.end(), {0u, i, i+1});
    // The back can show after a collision or at a curved bumper.
    for (auto v : rim) vertex(v.x, v.y, -.014f, -outward, false);
    for (uint32_t i = 9; i < 15; ++i) m.idx.insert(m.idx.end(), {8u, i+1, i});
    for (unsigned i = 0; i < rim.size(); ++i) {
        const auto a=rim[i], b=rim[(i+1)%rim.size()];
        const auto n=glm::normalize(glm::vec3(sign*(b.y-a.y), a.x-b.x, 0.f));
        const auto k=uint32_t(m.verts.size());
        vertex(a.x,a.y,-.014f,n,false); vertex(b.x,b.y,-.014f,n,false);
        vertex(b.x,b.y, .008f,n,false); vertex(a.x,a.y, .008f,n,false);
        m.idx.insert(m.idx.end(), {k,k+1,k+2,k,k+2,k+3});
    }
    return group;
}
} // namespace vibe::car_plate
