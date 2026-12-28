// PLACES SEEN FROM FAR AWAY: the one buffer both far pictures read (vk_engine/places/far_sectors.cpp makes it on a worker, keep in
// step; docs/systems/places.md "Places seen from far away"). A place is a CARD (engine/sector_card.h): cells a few metres wide with
// the colour from above, how much of the cell it fills, how high it stands, its walls' colour and its light at night; and the same
// card with cells twice as wide, and again, down to a single cell.
//   far_sectors.vert / .frag   the simple model: a block for every cell, from where the real models end to where the marched land does
//   compose_planet.glsl        the texture: patches of colour on the planet, with their lights
#ifndef FAR_SECTORS_GLSL
#define FAR_SECTORS_GLSL

struct FsCard {
    vec4 place;      // xy its middle in the window (metres east and south of the window's own), z the height of its ground, w how far it reaches
    vec4 axes;       // its own east and south in the window's
    vec4 grid;       // xy the grid's corner from its middle (m), z a cell (m), w a step of height (m)
    uvec4 at;        // x its first cell (in cells), y nx | nz << 8 | how many sizes << 16, z the light of all of it (m2 of lit panes, a float's bits), w 0
};
layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer FsHead {
    vec4  g;         // xyz the window's middle on the planet, w a grid cell (m)
    vec4  east;      // w: grid cells a side
    vec4  south;     // w: how many cards
    uvec4 off;       // bytes from the head: x the grid, y the list, z the cards, w the cells
};
layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer FsWords { uint w[]; };
layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer FsCards { FsCard c[]; };
layout(buffer_reference, std430, buffer_reference_align = 8) readonly buffer FsCells { uvec2 c[]; };

uvec2 fs_plus(uvec2 a, uint b) { uint c; uint lo = uaddCarry(a.x, b, c); return uvec2(lo, a.y + c); }

// A cell: x the colour from above (8 bits a channel, the root) and how much of the cell it fills; y the walls' colour (5 6 5 bits),
// the height in steps, the light (the root).
vec4  fs_top(uvec2 q)   { vec4 v = unpackUnorm4x8(q.x); return vec4(v.rgb * v.rgb, v.a); }
vec3  fs_wall(uvec2 q)  { vec3 v = vec3(q.y & 31u, (q.y >> 5) & 63u, (q.y >> 11) & 31u) / vec3(31.0, 63.0, 31.0); return v * v; }
float fs_high(uvec2 q)  { return float((q.y >> 16) & 255u); }
float fs_light(uvec2 q) { float v = float(q.y >> 24) / 255.0; return v * v; }
#endif
