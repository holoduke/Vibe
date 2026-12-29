#version 460
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require
// THE SIMPLE MODEL OF A PLACE FAR AWAY (far_sectors.glsl; vk_engine/places/far_sectors.cpp): a block for every cell of its card, out of
// nothing but the card - an instance is a cell, its 18 vertices the three sides of the block that can be seen. One draw a place; the
// cells come far to near, so that each block covers the ones behind it. A block thinner than a pixel is drawn a pixel thick and as
// much fainter: nothing flickers.
#include "far_sectors.glsl"

layout(push_constant) uniform PC {
    mat4  mvp;
    vec4  origin;        // xyz the place's middle in the engine's coordinates, w a cell (m)
    vec4  axes;          // its east and south there
    vec4  grid;          // xy the grid's corner, z a step of height, w one pixel's angle
    vec4  eye;           // xyz, w: nothing nearer than this (m): the real models stand there
    uvec4 cells;         // xy the address of its first cell of this size, z nx | nz << 8, w bits: 1 east to west, 2 south to north, 4 the columns first
    vec4  light;         // x how much of the windows' light is on, y snow
    vec4  far;           // x how far the land is marched at this height (m; compose.frag's `fl`): from there on the planet's own picture has the place
} pc;

layout(location = 0) out vec3 vWorld;
layout(location = 1) flat out vec3 vNormal;
layout(location = 2) flat out vec3 vColor;
layout(location = 3) flat out vec2 vCover;       // x how much of the pixel's width it fills, y its light
layout(location = 4) out vec3 vRooms;            // a tower's side: xy along the wall and up it (m), z how much it is a tower (0: its light is one spark)

void main() {
    gl_Position = vec4(0.0, 0.0, -1.0, 1.0);     // (nothing)
    vWorld = vec3(0.0); vNormal = vec3(0.0, 1.0, 0.0); vColor = vec3(0.0); vCover = vec2(0.0); vRooms = vec3(0.0);
    int nx = int(pc.cells.z & 255u), nz = int(pc.cells.z >> 8);
    bool cols = (pc.cells.w & 4u) != 0u;
    int a = gl_InstanceIndex % (cols ? nz : nx), b = gl_InstanceIndex / (cols ? nz : nx);
    ivec2 c = cols ? ivec2(b, a) : ivec2(a, b);
    if ((pc.cells.w & 1u) != 0u) c.x = nx - 1 - c.x;
    if ((pc.cells.w & 2u) != 0u) c.y = nz - 1 - c.y;
    uvec2 q = FsCells(pc.cells.xy).c[c.y * nx + c.x];
    if ((q.x >> 24) == 0u) return;

    vec4  top = fs_top(q);
    float cell = pc.origin.w;
    vec2  m = pc.grid.xy + (vec2(c) + 0.5) * cell;
    vec2  ax = pc.axes.xy, az = pc.axes.zw;
    vec3  mid = pc.origin.xyz + vec3(ax.x * m.x + az.x * m.y, 0.0, ax.y * m.x + az.y * m.y);
    vec3  to = pc.eye.xyz - mid;
    float d = length(to);
    float near = smoothstep(pc.eye.w, pc.eye.w * 1.06 + 1.0, d);
    near *= 1.0 - smoothstep(0.80, 0.95, d / pc.far.x);
    if (near <= 0.0) return;
    float px = d * pc.grid.w, high = fs_high(q) * pc.grid.z;
    // (a cell more than half full is drawn whole: a runway or a long roof is one surface, not a row of tiles. A few pixels wide, one a third
    //  full is as well, and lets the land through instead)
    float a0 = clamp(top.a, 0.02, 1.0), from = mix(0.14, 0.30, smoothstep(6.0, 18.0, cell / px));
    float g = mix(sqrt(a0), 1.001, smoothstep(from, 2.0 * from, a0));
    float half_ = 0.5 * cell * g;
    float fill = near * pow(min(a0 / (g * g), 1.0), 0.6);
    // (a roof smaller than a pixel: more of the pixel than its share - as the eye finds a light spot on dark land long before it is a
    //  pixel wide. By its share alone a village of twenty houses was nowhere to be seen from 6 km)
    float wide = max(half_, 0.5 * px);  fill *= pow(half_ / wide, 0.45);
    float tall = max(high, 0.9 * px);
    // the side: 0 the top, 1 the one toward the eye across, 2 along
    int side = gl_VertexIndex / 6;
    vec2 e = vec2(dot(to.xz, ax), dot(to.xz, az));                          // the eye from the block's middle, in the place's own axes
    vec2 s = vec2(e.x < 0.0 ? -1.0 : 1.0, e.y < 0.0 ? -1.0 : 1.0);
    if (side == 0 && to.y < tall) return;
    if (side == 1 && abs(e.x) < wide) return;
    if (side == 2 && abs(e.y) < wide) return;
    const vec2 kQ[6] = vec2[6](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 k = kQ[gl_VertexIndex % 6];
    float foot = -min(3.0, 0.5 * high + 0.5);                               // (into the ground a little: the far land is not the place's own to the metre)
    vec3 l, n;
    if (side == 0)      { l = vec3(k.x * wide, high, k.y * wide); n = vec3(0.0, 1.0, 0.0); }
    else if (side == 1) { l = vec3(s.x * wide, k.y < 0.0 ? foot : foot + max(tall - foot, 0.0), k.x * wide); n = vec3(s.x, 0.0, 0.0); }
    else                { l = vec3(k.x * wide, k.y < 0.0 ? foot : foot + max(tall - foot, 0.0), s.y * wide); n = vec3(0.0, 0.0, s.y); }
    if (side != 0) fill *= clamp((high + 0.15) / tall, 0.0, 1.0);
    vec3 w = mid + vec3(ax.x * l.x + az.x * l.z, l.y, ax.y * l.x + az.y * l.z);
    vWorld = w;
    vNormal = normalize(vec3(ax.x * n.x + az.x * n.z, n.y, ax.y * n.x + az.y * n.z));
    vec3 wall = fs_wall(q);
    vColor = side == 0 || dot(wall, wall) < 1e-5 ? top.rgb : wall;
    if (side == 0) vColor = mix(vColor, vec3(0.80, 0.83, 0.88), 0.85 * pc.light.y);
    // its light: that of its lit panes together (m2), as a point of light is seen - by the root of its share of the pixel, not by the share
    float spark = clamp(1.7 * cell * sqrt(fs_light(q)) / max(wide, 1.0), 0.0, 1.0);
    // A TOWER (2026-12-29): its light is spread over a wall far higher than its cell is wide. Taken as one spark a block of towers was a
    // single white slab in the night from 6 km; it is so much light to each m2 of the wall, and far_sectors.frag puts the lit rooms in it.
    float tower = smoothstep(24.0, 34.0, high);
    // (and stronger the further off: a skyline is found by the eye long after its windows are too small to be told apart)
    float wall_l = mix(1.3, 4.0, smoothstep(5000.0, 22000.0, d)) * fs_light(q) * cell / max(high, 1.0) * pow(min(half_ / (0.5 * px), 1.0), 0.45);
    spark = mix(spark * (side == 0 ? 0.6 : 1.0), side == 0 ? 0.0 : wall_l, tower);
    vRooms = vec3(side == 1 ? m.y + l.z : m.x + l.x + 517.0, l.y, side == 0 ? 0.0 : tower);
    vCover = vec2(clamp(fill, 0.0, 1.0), near * spark * pc.light.x);
    gl_Position = pc.mvp * vec4(w, 1.0);
}
