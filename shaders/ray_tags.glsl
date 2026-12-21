#ifndef VIBE_RAY_TAGS_GLSL
#define VIBE_RAY_TAGS_GLSL
// Instance record offsets shared by rt.cpp, lighting and weather. Zero
// denotes ordinary geometry. A card's tag also applies to its tree trunk.
const uint kBodyRayTag = 1u;
const uint kLeafRayTag = 2u;
// The original eight atlas cells, the same cells on mixed tree geometry,
// then detached groups whose only geometry is the leaf range.
const uint kTreeRayTag = kLeafRayTag + 8u;
const uint kSprayRayTag = kTreeRayTag + 8u;
const uint kWoodRayTag = kSprayRayTag + 8u;
const uint kCrownRayTag = 128u; // add the first triangle in the shared surface table
#endif
