// Deferred binding 8. Two VkDispatchIndirectCommands, tile dimensions,
// sizes, active filters, history validity. One producer per visible pixel.
// Data: combined tile flags, two compact lists, two pixel masks per frame.
// The mask is indexed by 8x4 blocks so unused bits cannot leak across rows.
layout(set=0, binding=8, std430) buffer FilterTiles {
    uint lamps; uint ly; uint lz; uint side;
    uint reflections; uint ry; uint rz; uint cols;
    uint count; uint words; uint enabled; uint history;
    uint data[];
} ft;

uint ft_word(ivec2 p, uint kind, uint frame) {
    uint m = (uint(p.y) / 4u) * ((uint(scene.viewport.x) + 7u) / 8u) + uint(p.x) / 8u;
    return 3u * ft.count + ((frame & 1u) * 2u + kind) * ft.words + m;
}
uint ft_bit(ivec2 p) { return 1u << (uint(p.x & 7) + 8u * uint(p.y & 3)); }
bool ft_valid(ivec2 p, uint kind, bool prev) {
    if (prev && ft.history == 0u) return false;
    return (ft.data[ft_word(p, kind, uint(scene.rt_flags.w) ^ uint(prev))] & ft_bit(p)) != 0u;
}

#ifdef FILTER_PRODUCER
void ft_mark(ivec2 p, uint kind) {
    // At most one contender per 32 contributing pixels reaches the
    // tile flag. Only the first block in a tile appends an indirect job.
    if (atomicOr(ft.data[ft_word(p, kind, uint(scene.rt_flags.w))], ft_bit(p)) != 0u) return;
    uint tile = uint(p.y) / ft.side * ft.cols + uint(p.x) / ft.side;
    uint flag = 1u << kind;
    if ((atomicOr(ft.data[tile], flag) & flag) != 0u) return;
    uint i = kind == 0u ? atomicAdd(ft.lamps, 1u) : atomicAdd(ft.reflections, 1u);
    ft.data[(kind + 1u) * ft.count + i] = tile;
}
#else
layout(set = 0, binding = 11) uniform sampler2D u_motion;
#ifndef RF_SORT      // (a ray generation program has no work groups)
ivec2 ft_pixel(uint kind) {
    uint tile = ft.data[(kind + 1u) * ft.count + gl_WorkGroupID.x];
    uint n = ft.side / 8u;
    uvec2 sub = uvec2(gl_WorkGroupID.z % n, gl_WorkGroupID.z / n);
    return ivec2(uvec2(tile % ft.cols, tile / ft.cols) * ft.side + sub * 8u + gl_LocalInvocationID.xy);
}
#endif

// The motion buffer is current minus previous UV with the projection jitter
// removed. Use camera reprojection for static surfaces and missing vectors.
// As in light_vis_join, an independently moving surface tests its own depth.
vec2 ft_previous(ivec2 p, vec4 clip, float depth, out float expected, out bool moving) {
    vec2 uv = (vec2(p) + 0.5) * scene.viewport.zw;
    vec2 cam = clip.w > 1e-3 ? clip.xy / clip.w * 0.5 + 0.5 : vec2(-2.0);
    vec2 mv = texelFetch(u_motion, p, 0).rg;
    vec2 obj = uv - mv - scene.restir_params.zw;
    moving = mv != vec2(0) && length((cam - obj) * scene.viewport.xy) > 1.5;
    expected = moving ? depth : clip.w;
    return moving ? obj : cam;
}
#endif
