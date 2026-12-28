// PLACES ON THE PLANET, SEEN FROM HIGH UP AND FROM SPACE (far_sectors.glsl; vk_engine/places/far_sectors.cpp; compose_planet.glsl
// planet_surface): what is nearly a texture - each place's card laid on the land in the size of its cells that a pixel can hold - and
// its lights, which are seen from much further off than its roofs: never under a few pixels wide, fainter the further.
// A pixel with no place near it reads one word of the grid.
#include "far_sectors.glsl"

// col: the land's own colour there, what covers it comes back; the return: x light, y how much of the land is covered.
vec2 far_sectors_land(vec3 Nf, float foot, float snow, inout vec3 col) {
    if ((lfx.far_cards.x | lfx.far_cards.y) == 0u) return vec2(0.0);
    FsHead H = FsHead(lfx.far_cards.xy);
    vec3 d = Nf - H.g.xyz;
    if (dot(d, d) > 0.05) return vec2(0.0);
    vec2 p = vec2(dot(d, H.east.xyz), dot(d, H.south.xyz)) * 6360000.0;
    float side = H.east.w;
    vec2 g = p / H.g.w + 0.5 * side;
    if (any(lessThan(g, vec2(0.0))) || any(greaterThanEqual(g, vec2(side)))) return vec2(0.0);
    uint in_ = FsWords(fs_plus(lfx.far_cards.xy, H.off.x)).w[uint(g.y) * uint(side) + uint(g.x)];
    int n = min(int(in_ & 15u), 6);
    if (n == 0) return vec2(0.0);
    FsWords list = FsWords(fs_plus(lfx.far_cards.xy, H.off.y));
    FsCards cards = FsCards(fs_plus(lfx.far_cards.xy, H.off.z));
    FsCells cells = FsCells(fs_plus(lfx.far_cards.xy, H.off.w));
    float light = 0.0, open_ = 1.0;
    for (int k = 0; k < n; ++k) {
        FsCard c = cards.c[list.w[(in_ >> 4) + uint(k)]];
        vec2 q = p - c.place.xy;
        float all = uintBitsToFloat(c.at.z);
        // THE LIGHTS of the whole of it, as one glow
        if (all > 0.0) {
            float wide = max(0.45 * c.place.w, 1.6 * foot);
            float r2 = dot(q, q) / (wide * wide);
            // (as bright as its lit panes would be over that much ground, but for the eye, which finds a point of light long before
            //  it has a pixel's size)
            if (r2 < 9.0) light += exp(-r2 * 1.6) * min(1.25 * sqrt(sqrt(all) / wide), 1.0);
        }
        // ITS ROOFS AND YARDS
        if (dot(q, q) > 1.2 * c.place.w * c.place.w + 4.0 * foot * foot) continue;
        vec2 m = vec2(dot(q, c.axes.xy), dot(q, c.axes.zw));
        int sizes = int(c.at.y >> 16), nx = int(c.at.y & 255u), nz = int((c.at.y >> 8) & 255u);
        float cell = c.grid.z;
        uint first = c.at.x;
        for (int s = 1; s < sizes && cell < 0.8 * foot; ++s) { first += uint(nx * nz); nx = (nx + 1) / 2; nz = (nz + 1) / 2; cell *= 2.0; }
        // (a place smaller than a pixel: its share of the pixel)
        float wide = max(cell, foot), part = cell * cell / (wide * wide);
        vec2 u = (m - c.grid.xy) / cell - 0.5;
        if (wide > cell) u = u * (cell / wide);
        ivec2 i0 = ivec2(floor(u));
        vec2 f = u - vec2(i0);
        vec3 sum = vec3(0.0); float cover = 0.0, lit = 0.0;
        for (int t = 0; t < 4; ++t) {
            ivec2 e = i0 + ivec2(t & 1, t >> 1);
            if (e.x < 0 || e.y < 0 || e.x >= nx || e.y >= nz) continue;
            uvec2 w = cells.c[first + uint(e.y * nx + e.x)];
            float b = ((t & 1) == 1 ? f.x : 1.0 - f.x) * ((t >> 1) == 1 ? f.y : 1.0 - f.y);
            vec4 top = fs_top(w);
            sum += top.rgb * (top.a * b); cover += top.a * b; lit += fs_light(w) * b;
        }
        if (cover > 0.001) {
            vec3 roof = mix(sum / cover, vec3(0.80, 0.83, 0.88), 0.85 * snow);
            float a = pow(clamp(cover * part, 0.0, 1.0), 0.7) * open_;      // (as the blocks: more than its share)
            col = mix(col, roof, a);
            open_ *= 1.0 - a;
        }
        light += 1.5 * lit * part;
    }
    return vec2(light, 1.0 - open_);
}
