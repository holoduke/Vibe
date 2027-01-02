// water_bed.glsl - the bed under rivers, the stream and lakes from photo-scanned sets (2026-11-26).
// After the reference game: its bed is its ordinary ground layers continuing under the water,
// plus a "growth" set (moss / weed: colour, normal, height, roughness) tiled at 8 m and 3.15 m on
// submerged up-facing ground. Here four CC0 scans (assets/terrain_pbr/LICENSE.md), texture slots
// 43..46 (vk_engine.h kTexBed; u_nheight: height in r, roughness in g - wb_read):
//   43 river stones (Rocks024S)   - where the water runs fast
//   44 silt / wet sand (Ground083) - slow and deep water
//   45 rock with moss (Rock046S)   - where the bed is steep
//   46 growth (Moss001)            - on up-facing bed below ~0.35 m (shore_wet.glsl sw_growth's mask)
// Laid with the ground's anti-tiling (rm_at), chart-independent (TILE_CELL), blended by height (the
// higher material shows where two meet). (The code-made pebbles and weed it replaced, and the switch
// back to them, left the water's program on 2027-01-01: they cost every water pixel though never drawn.)
// Needs: u_albedo / u_normal (terrain_raymarch.frag), rm_at (terrain_rm_shading_helpers.glsl),
// shore_wet.glsl (sw_growth).
#ifndef VIBE_WATER_BED_GLSL
#define VIBE_WATER_BED_GLSL

const int kWbSlot = 43;
// tile sizes (m) and the relief (m) from a set's joints to its tops
const vec4 kWbCell = vec4(1.7, 2.6, 3.4, 3.15);
const vec4 kWbAmp  = vec4(0.05, 0.012, 0.06, 0.02);
// Where each scan's joints and tops lie in its height map (measured 2026-11-27 over the 1K
// Displacement.jpg files: 5th percentile / top; the scans sit round mid grey, so read raw a third
// of the range was a pedestal under every stone - the bank strip stood 8 - 12 cm proud of the
// ground as a slab, its front drawn out into a torn wall by the screen-space displacement).
//   Rocks024S p5 102 p50 125 max 203; Ground083 p5 116 p50 150 p95 184; Rock046S p5 82 max 223;
//   Moss001 p5 69 p50 111 p95 159.
const vec4 kWbLo = vec4(0.40, 0.45, 0.32, 0.27);
const vec4 kWbHi = vec4(0.80, 0.80, 0.87, 0.75);
const float kWbHmax = 0.06;      // (the tallest relief of the sets: the bed's march starts this high)
// A set's relief in metres over the surface it lies on (0 in its joints) from its height 0..1 -
// THE one rule for the bed seen through the water, the bed seen from under it and the dry bank
// strip, so the stones run through the waterline at the same height.
float wb_relief(int i, float h01) {
    return kWbAmp[i] * clamp((h01 - kWbLo[i]) / (kWbHi[i] - kWbLo[i]), 0.0, 1.0);
}

struct WbW { vec4 w; float lod; int n; };      // the four sets' weights before the height blend, and the mip


// The sets' weights at a point of the bed: speed of the water (m/s), depth under the surface (m),
// the ground's up component, and growth (0..1, sw_growth's mask: moss over the others).
WbW wb_weights(vec2 xz, float speed, float below, float ny, float px) {
    WbW W;
    float steep = 1.0 - smoothstep(0.55, 0.80, ny);
    float n = tile_noise2(xz, 0.21, vec2(13.0, 7.0));       // (patches: a gravel bar here, a silt pocket there)
    float fast = smoothstep(0.25, 1.0, speed + 0.5 * (n - 0.5));
    float deep = smoothstep(1.2, 3.5, below);
    float stones = fast * (1.0 - 0.7 * deep);
    W.w = vec4(stones * (1.0 - steep), (1.0 - stones) * (1.0 - steep), steep, 0.0);
    W.lod = log2(max(px / kWbCell.x * 1024.0, 1.0));
    W.n = min(3, scene.water_wet.flags + 3);      // (3 - from the scene, so the loops are not unrolled)
    return W;
}

// One set at uv, laid out so that its tile does not repeat (road_at.glsl rm_at: the same cells, turns and borders), read as it goes: a cell,
// its maps, the next cell. (2027-01-01: with the layout worked out first and its three arrays kept for each read the water's program
// held 80 numbers more here than anywhere else, in every pixel.) n: the slope (xy as stored, tangent space), height (z) and roughness
// (w); a: the colour. The height and the roughness share a texture, u_nheight (world_textures.cpp load_terrain_pbr_overrides).
void wb_read(int i, vec2 uv, float lod, bool colour, out vec4 n, out vec3 a) {
    n = vec4(0.0); a = vec3(0.0);
    vec2 p = uv * 0.5;
    if (scanNeedsWarp(p, lod < 7.0))
        p += (vec2(noise2(uv * 0.61 + 3.7), noise2(uv * 0.61 + 21.3)) - 0.5) * 0.30;
    vec2 c = floor(p), f = p - c;
    vec2 wn = lod < 7.0 ? 0.5 * (1.0 - smoothstep(0.0, 0.09, min(f, 1.0 - f))) : vec2(0.0);
    RM_ONE_COPY for (int j = 0; j < 3; ++j) {
        float w = j == 0 ? (1.0 - wn.x) * (1.0 - wn.y) + wn.x * wn.y : j == 1 ? wn.x * (1.0 - wn.y) : wn.y * (1.0 - wn.x);
        if (j > 0 && wn[j - 1] <= 0.004) continue;
        vec2  cell = c + (j == 1 ? vec2(f.x < 0.5 ? -1.0 : 1.0, 0.0) : j == 2 ? vec2(0.0, f.y < 0.5 ? -1.0 : 1.0) : vec2(0.0));
        float h = tile_h21(cell - 32.0 * floor(cell / 32.0) + 0.37), k = floor(h * 4.0);
        vec2  cs = k < 0.5 ? vec2(1.0, 0.0) : (k < 1.5 ? vec2(0.0, 1.0) : (k < 2.5 ? vec2(-1.0, 0.0) : vec2(0.0, -1.0)));
        vec2  q = vec2(cs.x * uv.x - cs.y * uv.y, cs.y * uv.x + cs.x * uv.y) + vec2(fract(h * 7.13), fract(h * 13.7));
        vec2  hr = textureLod(u_nheight[kWbSlot + i], q, lod).rg;
        vec2  v = vec2(0.0);
        if (colour) {
            v  = textureLod(u_normal[kWbSlot + i], q, lod).xy - 0.5;
            a += textureLod(u_albedo[kWbSlot + i], q, lod).rgb * w;
        }
        n += vec4(vec2(cs.x * v.x + cs.y * v.y, cs.x * v.y - cs.y * v.x) + 0.5, hr) * w;
    }
}
// One set's height (0..1) at xz.
float wb_h1(int i, vec2 xz, float cell, float lod) {
    vec4 n; vec3 a;
    wb_read(i, xz / TILE_CELL(cell), lod, false, n, a);
    return n.z;
}
// The bed's height (m) over its base at xz with the weights fixed: the height blend of the sets.
float wb_height(vec2 xz, WbW W) {
    // (the dominant set only: three anti-tiled reads per step of the march made the terrain shader
    //  too large for the optimizer - "ID overflow")
    int d = W.w.x >= W.w.y ? (W.w.x >= W.w.z ? 0 : 2) : (W.w.y >= W.w.z ? 1 : 2);
    return wb_relief(d, wb_h1(d, xz, kWbCell[d], max(W.lod + log2(kWbCell.x / kWbCell[d]), 0.0)));
}

// The bed's material at xz: colour (linear), tangent normal (x east, y north), roughness, height
// (m) and height 0..1 (for the growth's hollows and the displacement's height byte).
struct WbMat { vec3 alb; vec2 tn; float rough; float h; float hn; };
WbMat wb_material(vec2 xz, WbW W) {
    WbMat M;
    M.alb = vec3(0.0); M.tn = vec2(0.0); M.rough = 0.0; M.h = 0.0; M.hn = 0.5;
    vec4 hv = vec4(0.0);
    vec3 al[3]; vec4 nr[3]; float rg[3];
    for (int i = 0; i < W.n; ++i) {
        al[i] = vec3(0.0); nr[i] = vec4(0.5, 0.5, 0.0, 0.8); rg[i] = 0.8;
        if (W.w[i] < 0.02) continue;
        float li = max(W.lod + log2(kWbCell.x / kWbCell[i]), 0.0);
        wb_read(i, xz / TILE_CELL(kWbCell[i]), li, true, nr[i], al[i]);
        rg[i] = nr[i].w;
        hv[i] = nr[i].z;
    }
    vec4 hm = vec4(wb_relief(0, hv.x), wb_relief(1, hv.y), wb_relief(2, hv.z), 0.0);
    vec4 s = hm + W.w * 0.06;
    float m = max(max(s.x, s.y), s.z);
    vec4 b = max(s - (m - 0.02), vec4(0.0)) * step(vec4(0.02), W.w);
    b.w = 0.0;
    float bs = max(b.x + b.y + b.z, 1e-5);
    b /= bs;
    for (int i = 0; i < 3; ++i) {
        M.alb += al[i] * b[i];
        M.tn += (nr[i].xy * 2.0 - 1.0) * b[i];
        M.rough += rg[i] * b[i];
        M.h += hm[i] * b[i];
        M.hn += (hv[i] - 0.5) * b[i];
    }
    M.hn = clamp(M.hn, 0.0, 1.0);
    return M;
}
// The dominant set alone (the bank strip, terrain_rm_main_light.glsl: the full height blend of the
// three a second time ran the terrain shader past SPIR-V's id limit). rgb colour, a height 0..1;
// tn the tangent normal; hm the relief in metres (wb_relief: for the displacement's height byte).
vec4 wb_dominant(vec2 xz, WbW W, out vec2 tn, out float hm) {
    int d = W.w.x >= W.w.y ? (W.w.x >= W.w.z ? 0 : 2) : (W.w.y >= W.w.z ? 1 : 2);
    float li = max(W.lod + log2(kWbCell.x / kWbCell[d]), 0.0);
    vec4 nr; vec3 al;
    wb_read(d, xz / TILE_CELL(kWbCell[d]), li, true, nr, al);
    tn = nr.xy * 2.0 - 1.0;
    hm = wb_relief(d, nr.z);
    return vec4(al, nr.z);
}

// The growth: the moss scan at the reference's two scales (8 m and 3.15 m), darker and more olive
// under water, its own height; where the mask (shore_wet.glsl sw_growth) holds it covers the bed.
void wb_growth(inout WbMat M, vec2 xz, float lod, float growth) {
    if (growth > 0.0) {
        float lg = lod + log2(kWbCell.x / 3.15);
        vec4 nn = vec4(0.0); vec3 al = vec3(0.0);
        RM_ONE_COPY for (int k = 0; k < 2; ++k) {
            vec4 n1; vec3 a1;
            wb_read(3, k == 0 ? xz / TILE_CELL(3.15) : xz / TILE_CELL(8.0) + 0.37, max(lg - 1.34 * float(k), 0.0), true, n1, a1);
            nn += n1 * (k == 0 ? 0.6 : 0.4); al += a1 * (k == 0 ? 0.6 : 0.4);
        }
        vec4 a = vec4(al, nn.w);
        float l = dot(a.rgb, vec3(0.2126, 0.7152, 0.0722));
        vec3 gc = mix(vec3(l), a.rgb, 0.7) * vec3(0.80, 0.85, 0.55);      // (under water: less saturated, toward olive)
        M.alb = mix(M.alb, gc, growth);
        M.tn = mix(M.tn, nn.xy * 2.0 - 1.0, growth);
        M.rough = mix(M.rough, a.a, growth);
        M.h = mix(M.h, wb_relief(3, nn.z) + 0.008, growth);      // (a mat a little over the stones' joints)
        M.hn = clamp(mix(M.hn, 0.5 + 0.5 * nn.z, growth), 0.0, 1.0);
    }
}

#endif
