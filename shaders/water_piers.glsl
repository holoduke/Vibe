// water_work.h. No assumptions about the current outside this window.
// A full mask is also the fallback for small lists and the reference path.
uvec2 water_pier_mask(vec2 p, float speed) {
    vec4 grid = scene.pier_domain;
    vec2 cell = (p - grid.xy) * grid.z;
    if (speed > grid.w || any(lessThan(cell, vec2(0))) || any(greaterThanEqual(cell, vec2(16))))
        return uvec2(0xffffffffu);
    ivec2 c = ivec2(cell);
    uvec4 pair = scene.pier_cells[8 * c.y + c.x / 2];
    return (c.x & 1) == 0 ? pair.xy : pair.zw;
}
