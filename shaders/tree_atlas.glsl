#ifndef VIBE_TREE_ATLAS_GLSL
#define VIBE_TREE_ATLAS_GLSL

// The baker in veg_impostor.cpp always uses six columns of 8x8 views.
// texture_budget_cap can remove the first one or two mip levels. The
// colour and auxiliary images may cross that threshold independently.
const float kImpN = 8.0;
const float kImpTile = 96.0;
const float kImpCols = 6.0;
const float kTreeAtlasWidth = kImpN * kImpTile * kImpCols;

float tree_first_mip(float width) {
    return width >= kTreeAtlasWidth ? 0.0 : (width >= 0.5 * kTreeAtlasWidth ? 1.0 : 2.0);
}

// Tile coordinates and margins are in original texels at every budget.
vec2 tree_atlas_size(vec2 resident) {
    return resident * (kTreeAtlasWidth / resident.x);
}

#endif
