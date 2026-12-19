// Ground colour in linear light. Shared with grass blades, the terrain and stones.
#ifndef GROUND_COVER_GLSL
#define GROUND_COVER_GLSL

// Green turf (red/green ~0.6) supports moss. Brown soil and red sand do not.
float grass_ground_dead(vec3 g) {
    return smoothstep(0.66f, 0.95f, g.r / max(g.g, 1e-4f));
}

// Worn coverage already excludes the clay share. Only the remaining turf
// can grow an outcrop collar or raise the soil above a rut or crack.
float stone_turf(float plate, float worn) {
    return max(0.0f, 1.0f - plate - worn);
}

// Carry the sampled soil all the way through the stain on bare ground.
// Green sites keep their usual mix of soil thrown up by rain and turf.
vec3 stone_stain(vec3 earth, vec3 ground, float bare) {
    return mix(earth, ground, mix(0.6f, 1.0f, bare));
}

#endif
