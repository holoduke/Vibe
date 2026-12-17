#ifndef VIBE_RAY_TAGS_GLSL
#define VIBE_RAY_TAGS_GLSL
// Instance record offsets shared by rt.cpp, lighting and weather. Zero
// denotes ordinary geometry. A card's tag also applies to its tree trunk.
const uint kBodyRayTag = 1u;
const uint kLeafRayTag = 2u;
#endif
