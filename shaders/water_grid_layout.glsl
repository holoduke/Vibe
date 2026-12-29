// How the sea's projected grid lies on the screen: water_grid_cull.comp asks by it which tiles can be seen, water_grid_points.comp
// works out their points, water_grid.vert draws them. engine/vk_engine/water/water_grid.cpp makes one tile's index list and the
// buffers: keep the four together.
const ivec2 WG_TILE = ivec2(30, 16);      // cells of a tile
const int   WG_POINTS = 31 * 17;          // its points (a tile holds its own: neighbours may be left out)

// The open sea's level, as the ray's hit has it (water_level.glsl wl_blend at the sea: 1 m under the datum, the tide in). The grid stood
// at the level without the tide: far out, where its hit is taken as it is, up to 0.3 m beside the sea the colour was worked out for.
float wg_sea_level() { return scene.water_params.y + (SW_ON(8192) ? scene.water_sw2.z - 1.0 : 0.0); }
#ifdef WG_WITH_POINTS
// What the waves do to each point: x the push aside (x, z; two halves), y the height over the sea's level (a float).
layout(buffer_reference, std430, buffer_reference_align = 8) buffer WgPoints { uvec2 at[]; };
// (an address out of two floats, one at a time: from a vec2 at once the optimiser makes a pointer straight of the floats, which SPIR-V does not allow)
#define WG_ADDRESS(v) uvec2(floatBitsToUint((v).x), floatBitsToUint((v).y))
#endif

ivec2 wg_tiles(ivec2 cells) { return (cells + WG_TILE - 1) / WG_TILE; }
ivec2 wg_point(int tile, int v, ivec2 cells) {
    int across = wg_tiles(cells).x, line = WG_TILE.x + 1;
    return min(ivec2(tile % across, tile / across) * WG_TILE + ivec2(v % line, v / line), cells);
}

// A grid point's place on the screen (-1 .. 1 inside it). `border`: cells beyond the sides (x) and the bottom (y), STRETCHED
// (x 10 at the sides, x 20 at the bottom) so that a point pushed sideways by a crest never opens a gap at the frame's edge.
vec2 wg_ndc(vec2 ij, vec2 cells, vec2 border) {
    vec2 ndc = vec2((ij.x - border.x) / (cells.x - 2.0 * border.x), ij.y / (cells.y - border.y)) * 2.0 - 1.0;
    // (Vulkan's NDC: y down; the BOTTOM of the screen is y = +1 - the border rows are past it)
    if (abs(ndc.x) > 1.0) ndc.x = sign(ndc.x) * (1.0 + (abs(ndc.x) - 1.0) * 10.0);
    if (ndc.y > 1.0) ndc.y = 1.0 + (ndc.y - 1.0) * 20.0;
    return ndc;
}

// Where the sea's plane (height wl) meets the ray rd from cam; a ray at or above the horizon is laid at 20 km along its bearing.
vec2 wg_plane(vec3 cam, vec3 rd, float wl, out float t) {
    if (rd.y < -1e-4 && cam.y > wl) {
        t = min((wl - cam.y) / rd.y, 20000.0);
        return cam.xz + rd.xz * t;
    }
    vec2 hd = length(rd.xz) > 1e-5 ? normalize(rd.xz) : vec2(1.0, 0.0);
    t = 20000.0;
    return cam.xz + hd * t;
}
