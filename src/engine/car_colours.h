#pragma once

#include "npc/car_kinds.h"
#include <glm/vec3.hpp>

namespace vibe::car_colour {

// Linear base coat values. Leave the bright sky reflections, flake
// highlights and the darkening at grazing angles to the paint shader.
inline constexpr glm::vec3
    porcelain{.745f,.758f,.756f}, ivory{.721f,.683f,.581f}, chalk{.620f,.623f,.592f},
    frost{.663f,.711f,.742f}, pearl{.714f,.705f,.665f}, linen{.624f,.579f,.493f},
    silver{.462f,.485f,.511f}, platinum{.409f,.402f,.376f}, pewter{.262f,.279f,.291f},
    titanium{.193f,.202f,.211f}, flint{.139f,.143f,.136f}, graphite{.068f,.075f,.086f},
    carbon{.035f,.040f,.048f}, ink{.014f,.018f,.024f}, obsidian{.019f,.017f,.018f},
    basalt{.081f,.073f,.067f}, clay{.316f,.275f,.222f}, champagne{.499f,.419f,.305f},
    sandstone{.448f,.346f,.217f}, bronze{.211f,.131f,.071f}, cocoa{.090f,.051f,.036f},
    copper{.393f,.112f,.035f}, amber{.692f,.331f,.024f}, ember{.639f,.092f,.018f},
    vermilion{.596f,.030f,.014f}, scarlet{.501f,.013f,.017f}, garnet{.289f,.014f,.026f},
    oxblood{.123f,.013f,.019f}, mulberry{.087f,.022f,.041f}, aubergine{.061f,.029f,.058f},
    midnight{.013f,.028f,.068f}, atlantic{.024f,.063f,.133f}, cobalt{.021f,.088f,.311f},
    lapis{.017f,.136f,.466f}, denim{.064f,.144f,.249f}, fjord{.157f,.248f,.321f},
    glacier{.317f,.432f,.505f}, slate{.093f,.127f,.159f}, storm{.204f,.250f,.268f},
    petrol{.016f,.105f,.122f}, lagoon{.022f,.210f,.225f}, pine{.015f,.070f,.046f},
    spruce{.029f,.101f,.081f}, eucalyptus{.105f,.164f,.147f}, sage{.233f,.301f,.242f},
    olive{.087f,.103f,.061f}, moss{.128f,.153f,.090f}, dune{.359f,.290f,.184f};

// Rows follow the nine road classes. Each column is the complete paint
// slot, including the ones that select a different body (e.g. muscle
// cars use saloon slots 1, 5, 9, 13 and 17). No draw order or random
// state enters the selection. The finish stays with the same slot.
inline constexpr glm::vec3 traffic[][21] = {
    // Sports coupe and Strada
    {graphite, scarlet, porcelain, titanium, cobalt, silver, amber,
     garnet, slate, ember, carbon, chalk, ink, midnight,
     petrol, pearl, flint, copper, pine, obsidian, aubergine},
    // Saloon and muscle coupe
    {silver, obsidian, porcelain, flint, midnight, garnet, chalk,
     champagne, pewter, ember, graphite, slate, ivory, atlantic,
     oxblood, carbon, ink, titanium, spruce, basalt, pearl},
    // Pickup
    {pewter, porcelain, ink, olive, denim, graphite, sandstone,
     bronze, silver, scarlet, frost, clay, chalk, pine,
     garnet, titanium, ivory, midnight, cocoa, carbon, platinum},
    // Hatchback and Faro
    {silver, ink, ivory, storm, lapis, graphite, vermilion,
     lagoon, glacier, amber, pewter, sage, porcelain, garnet,
     midnight, copper, chalk, frost, eucalyptus, carbon, denim},
    // Estate and Quill
    {platinum, ink, porcelain, eucalyptus, atlantic, carbon, chalk,
     champagne, storm, oxblood, silver, flint, ivory, spruce,
     petrol, titanium, obsidian, fjord, graphite, slate, pearl},
    // SUV, Mesa and jeep
    {pearl, dune, ivory, slate, copper, pine, ink,
     graphite, silver, chalk, platinum, olive, porcelain, midnight,
     denim, carbon, sandstone, garnet, titanium, flint, moss},
    // Panel van
    {silver, porcelain, chalk, flint, atlantic, graphite, ivory,
     champagne, storm, vermilion, frost, slate, linen, pewter,
     denim, titanium, ink, platinum, spruce, carbon, pearl},
    // Roadster and Luma
    {slate, vermilion, ivory, olive, lapis, silver, ink,
     copper, titanium, scarlet, petrol, chalk, porcelain, graphite,
     garnet, glacier, pine, mulberry, cobalt, obsidian, champagne},
    // Truck cabs. Slot 20 is reserved for the recovery truck.
    {pewter, porcelain, ivory, olive, denim, silver, scarlet,
     frost, slate, amber, titanium, flint, chalk, spruce,
     atlantic, platinum, ink, garnet, graphite, basalt, pearl},
};
static_assert(sizeof(traffic)/sizeof(*traffic)==npc::kTruck+1);

inline glm::vec3 road(uint8_t look) {
    const int kind=npc::car_kind(look);
    return kind<=npc::kTruck ? traffic[kind][npc::car_paint_slot(look)] : porcelain;
}

// Startup cars are keyed by their original RGB triple. Repainting a
// car must not change its network key, registration or saved identity.
struct Factory {
    glm::vec3 key, tint;
    constexpr Factory(glm::vec3 original, glm::vec3 colour) : key(original), tint(colour) {}
    constexpr Factory(glm::vec3 original) : Factory(original,original) {}
    constexpr Factory(float r,float g,float b) : Factory(glm::vec3(r,g,b)) {}
};

} // namespace vibe::car_colour
