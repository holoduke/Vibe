// Loose stone and pioneer plants on Mount Bruna. tuft_place.comp reads the
// surveyed fields and the tests read the same rule through bruna_stones.h.
#ifdef __cplusplus
#pragma once
#include <glm/glm.hpp>
namespace vibe::volcano::litter {
using glm::clamp;
using glm::max;
using glm::mix;
using glm::smoothstep;
#define LITTER_FN inline
#else
#define LITTER_FN
#endif

// The ground under one candidate.
struct BrunaGround {
    float height;    // home metres
    float up;        // y of the slope's normal
    float land;      // how much of the survey applies, 0..1
    float road;      // survey distance to the pass (m)
    float geology;   // -1 runoff channel .. 0 .. 1 core of an old flow
    float lava;      // distance to the liquid surface (m)
    float drift;     // summer snow lying here, 0..1
    float woods;     // woodland cover, 0..1
    float patchy;    // slow noise, 0..1
    float lake;      // over the water of Lake Bruna (m), large away from it
};

// Hand over from the island's own rule between the foothills and the cone.
LITTER_FN float brunaLitterShare(BrunaGround g) {
    return smoothstep(.15f,.60f,g.land)*smoothstep(92.f,150.f,g.height);
}
// How stony the slope is. Clinker breaks off the levees of an old flow,
// gullies collect what washes down and steep ash lets go of its stones on
// the gentler ground below. Thin gravel covers the ash between them.
LITTER_FN float brunaLitter(BrunaGround g) {
    float levee=smoothstep(.03f,.20f,g.geology)*(1.f-smoothstep(.42f,.80f,g.geology));
    float bed=smoothstep(.42f,.80f,g.geology);
    float gully=smoothstep(.12f,.55f,-g.geology);
    float talus=smoothstep(.60f,.74f,g.up)*(1.f-smoothstep(.84f,.95f,g.up));
    float w=.10f+.26f*g.patchy;
    w=max(w,(.38f+.34f*g.patchy)*levee);
    w=max(w,.30f*bed);
    w=max(w,(.34f+.30f*g.patchy)*gully);
    w=max(w,(.22f+.36f*g.patchy)*talus);
    w*=smoothstep(.42f,.58f,g.up);             // a cliff holds none
    w*=smoothstep(5.4f,9.f,g.road);            // swept off the pass
    w*=smoothstep(.8f,4.f,g.lava);
    w*=1.f-.92f*smoothstep(.12f,.70f,g.drift);
    w*=1.f-.72f*smoothstep(.10f,.50f,g.woods);
    // The washed pumice beach keeps only a few. The bed has its own again.
    w*=1.f-.65f*smoothstep(-.6f,.2f,g.lake)*(1.f-smoothstep(1.2f,3.5f,g.lake))*smoothstep(.72f,.92f,g.up);
    return clamp(w,0.f,1.f);
}
// How far a stone has to stand out of the ground to be there at all (m). The old snow is drawn 2 to 11 cm thick over the ground
// (volcanic_ground.glsl g_bruna_snow_h): what stood out by less lay under it unseen, and in the evening sun its shadow still
// fell a metre long over clean snow (2026-12-30).
LITTER_FN float brunaShows(float drift) { return .115f*smoothstep(.12f,.42f,drift); }
// Cushion plants and a few grasses hold on above the trees, in the shelter
// of the levees and gullies. The bare core of a flow and the hot rim of the
// crater stay empty.
LITTER_FN float brunaPioneer(BrunaGround g) {
    float shelter=max(smoothstep(.02f,.14f,g.geology)*(1.f-smoothstep(.24f,.46f,g.geology)),
                      smoothstep(.06f,.34f,-g.geology));
    float band=smoothstep(120.f,190.f,g.height)*(1.f-smoothstep(640.f,880.f,g.height));
    return .62f*g.land*band*smoothstep(.3f,1.2f,g.lake)*mix(.22f,1.f,shelter)*smoothstep(.34f,.68f,g.patchy)
         *smoothstep(.66f,.84f,g.up)*smoothstep(7.f,11.f,g.road)
         *smoothstep(30.f,90.f,g.lava)*(1.f-smoothstep(.05f,.35f,g.drift));
}
// How many hold on in the lee of a boulder: also on open ash, and higher up.
LITTER_FN float brunaLee(BrunaGround g) {
    float band=smoothstep(120.f,190.f,g.height)*(1.f-smoothstep(760.f,930.f,g.height));
    return .80f*g.land*band*smoothstep(.3f,1.2f,g.lake)*(1.f-smoothstep(.30f,.60f,g.geology))
         *smoothstep(.60f,.78f,g.up)*smoothstep(7.f,10.f,g.road)
         *smoothstep(30.f,90.f,g.lava)*(1.f-smoothstep(.05f,.35f,g.drift));
}

#undef LITTER_FN
#ifdef __cplusplus
} // namespace vibe::volcano::litter
#endif
