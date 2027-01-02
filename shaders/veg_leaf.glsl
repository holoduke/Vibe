#include "forest_transition.glsl"
#include "veg_draw.glsl"
// Leaf cut-out for canopy / bush meshes (vertex material 2 / 3).
// The crowns are built from displaced blobs. A 3D cellular pattern places
// one elongated "leaf" per ~15 cm cell; where the blob surface passes
// between leaves the pixel is discarded, so a crown reads as a mass of
// separate leaves with gaps (deeper foliage or sky showing through)
// instead of a smooth ball. Shared by cube.frag (colour / G-buffer) and
// veg_depth.frag (depth prepass) - both MUST take the same decision or the
// prepass depth would block the pixels behind the holes.
//   rp   rest position (world space BEFORE wind sway, so the pattern is
//        glued to the crown and does not swim while it moves)
//   wp   actual world position, n = interpolated normal, cam = camera pos
const float kVegLeafCells = 6.5;        // cells per metre
float veg_leaf_h(vec3 p) {
    p = fract(p * vec3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return fract((p.x + p.y) * p.z);
}
vec3 veg_leaf_h3(vec3 p) {
    p = fract(p * vec3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return fract((p.xxy + p.yxx) * p.zyx);
}
// Nearest leaf: returns its normalised distance (< 1 = on the leaf) and
// its per-leaf random triple in `id`. 2x2x2 cell search.
float veg_leaf_cell(vec3 rp, out vec3 id) {
    vec3 p = rp * kVegLeafCells;
    vec3 ip = floor(p - 0.5);
    float best = 1e9;
    id = vec3(0.5);
    for (int k = 0; k < 8; ++k) {
        vec3 c = ip + vec3(float(k & 1), float((k >> 1) & 1), float((k >> 2) & 1));
        vec3 h = veg_leaf_h3(c);
        vec3 v = p - (c + 0.5 + (h - 0.5) * 0.7);
        vec3 a = normalize(h.yzx - 0.5 + vec3(0.0, 1e-3, 0.0));   // long axis of the leaf
        float av = dot(v, a);
        float r  = 0.40 + 0.20 * h.z;
        float d  = (dot(v, v) - 0.62 * av * av) / (r * r);
        if (d < best) { best = d; id = h; }
    }
    return best;
}
// Keep the nearest cell for shading when we had to search for it.
bool veg_leaf_cut(vec3 rp, vec3 wp, vec3 n, vec3 cam, out vec4 cell) {
    cell = vec4(0.0, 0.0, 0.0, -1.0);
    vec3  to_cam = cam - wp;
    float dist = length(to_cam);
    // Leaves are ~10 cm: beyond ~60 m the gaps are sub-pixel shimmer, so
    // they close up (the leaves grow until they merge).
    float near_k = 1.0 - smoothstep(34.0, 62.0, dist);
    if (near_k <= 0.0) return false;
    // More open toward the silhouette, denser where the surface faces the
    // viewer (there the gaps would only show the inside of the same clump).
    float facing = abs(dot(normalize(n), to_cam / max(dist, 1e-3)));
    float open = mix(1.0, 0.72, smoothstep(0.25, 0.9, facing));
    // One of the eight centres is within 0.5 + 0.35 on each
    // axis. Its radius is at least 0.4. Below this bound a gap
    // is impossible, even before the long-axis correction.
    if (open * near_k * near_k < 0.073) return false;
    vec3 id;
    float d = veg_leaf_cell(rp, id);
    cell = vec4(id, d);
    return d * open * near_k * near_k > 1.0;
}

#include "veg_void.glsl"      // (the air between the boughs, and its noise)

// Leaf card (vertex material 7, the EZ-Tree style leaf quads). `uv` runs
// 0..1 across and 0 (attachment) .. 1 (tip) along the card; floor(kind) is
// 0 for a broadleaf spray, 1 for a needle spray. Returns false where the
// card is empty. `shade`: -1 on the twig, else 0 (leaf edge) .. 1 (midrib).
bool veg_card(vec2 uv, float kind, out float shade) {
    vec2 p = vec2(uv.x - 0.5, uv.y);
    shade = 0.5;
    bool twig = abs(p.x) < 0.012 && p.y < 0.84;
    if (kind < 1.0) {
        // Eight leaves alternating along a twig, plus a terminal one.
        float best = 1e9;
        for (int i = 0; i < 8; ++i) {
            float fi = float(i);
            bool  term = (i == 7);
            float side = ((i & 1) == 0) ? 1.0 : -1.0;
            float ang  = term ? 0.0 : side * (0.98 - 0.05 * fi);
            vec2  base = vec2(0.0, term ? 0.78 : 0.08 + 0.10 * fi);
            float len  = term ? 0.22 : 0.42 - 0.022 * fi;
            vec2  d = vec2(sin(ang), cos(ang));
            vec2  q = p - base;
            float l = dot(q, d) / len;
            if (l <= 0.0 || l >= 1.0) continue;
            float w = (q.x * d.y - q.y * d.x) / len;
            float prof = 0.27 * sin(3.14159 * pow(l, 0.72));
            best = min(best, abs(w) / max(prof, 1e-4));
        }
        if (best < 1.0) { shade = 1.0 - best; return true; }
    } else {
        // Needles: two fans of thin blades along the twig. They widen with
        // the pixel footprint so a distant spray closes up instead of
        // dissolving into sub-pixel shimmer.
        const float a = 0.62, P = 0.055;
        float hw = 0.011 + 0.8 * fwidth(uv.y);
        for (int s = 0; s < 2; ++s) {
            float sg = (s == 0) ? 1.0 : -1.0;
            float n = p.x / (sg * sin(a));
            if (n <= 0.0) continue;
            float t = p.y - n * cos(a);
            float len = 0.36 * (1.0 - 0.55 * smoothstep(0.45, 0.86, t));
            if (t < 0.02 || t > 0.86 || n > len) continue;
            float d = abs(fract(t / P) - 0.5) * P * sin(a);
            if (d < hw) { shade = 1.0 - d / hw; return true; }
        }
    }
    if (twig) { shade = -1.0; return true; }
    return false;
}

// Each twig occupies one of 4 x 4 atlas cells. Keep the original UV
// derivatives through the dither and edge clamp. The old scalar inset
// stretched the edge along BOTH axes even for a long, narrow footprint.
// (a card of n x n sprays - veg.vert: its uv runs to n. The derivatives come in as the uv's and go out as the spray's.)
// They must not stand in rows: every far crown had a grid of dots at its rim (2026-12-31). The rows wave and slide against each other
// - by nothing at the card's edge, so no spray is cut - and each spray is turned by quarters. card.z = atlas cell + tone + 16 x (n - 1).
// The spray under a point of such a card: its place in the rows, and in .zw the point on it (-0.5 .. 0.5).
vec4 veg_card_spray(vec2 uv, float n, float k) {
    vec2 room = 0.3 * uv * (n - uv) / n;
    uv.y += room.y * sin(1.5 * uv.x + k);
    float row = floor(uv.y);
    uv.x += room.x * sin(2.4 * row + 1.7 * k);
    vec2 t = vec2(floor(uv.x), row);
    return vec4(t, uv - t - 0.5);
}
// ... and its own three numbers (-0.5 .. 0.5; nothing for a card of one spray, which has the card's). One shade and one tilt for sixteen sprays made
// a crown at 50 m a pale haze; each with its own, it is a mass of leaves again at no more triangles (2027-01-02, "sharper leaves").
vec3 veg_spray_own(vec3 card) {
    float n = floor(card.z * 0.0625) + 1.0;
    if (n < 1.5 || card.z >= kVegTwig) return vec3(0.0);
    float k = floor(fract(card.z) * 64.0);
    return fract(sin(dot(vec3(veg_card_spray(card.xy, n, k).xy, k), vec3(41.41, 17.93, 3.77))) * vec3(43758.5453, 22578.146, 19642.349)) - 0.5;
}
vec3 veg_card_tile(vec3 card, inout vec2 dx, inout vec2 dy) {
    float n = floor(card.z * 0.0625) + 1.0;
    card.z = mod(card.z, 16.0);
    if (n < 1.5) return card;
    float k = floor(fract(card.z) * 64.0);                      // (this card's number: veg.vert sets it to the middle of a step)
    vec4 sp = veg_card_spray(card.xy, n, k);
    vec2 t = sp.xy, p = sp.zw;
    float h = 8.0 * fract(sin(dot(vec3(t, k), vec3(12.9898, 78.233, 37.719))) * 43758.5453);
    if (mod(h, 2.0) >= 1.0) { p.x = -p.x; dx.x = -dx.x; dy.x = -dy.x; }
    if (mod(h, 4.0) >= 2.0) { p = vec2(-p.y, p.x); dx = vec2(-dx.y, dx.x); dy = vec2(-dy.y, dy.x); }
    if (h >= 4.0) { p = -p; dx = -dx; dy = -dy; }
    return vec3(p + 0.5, card.z);
}
// A BARE TWIG (2026-12-31): what a leaf card shows once its tree has let its leaves go. The limbs stopped where the leaves began, and a wood in winter
// was a stand of spikes. Drawn, not photographed: a bent stem, side twigs left and right of it by turns, and twiglets on those, each found by folding the
// card onto the nearest one - sharp from a hand's breadth, and nothing to load. Lines thinner than a pixel are a pixel wide and there are as
// many fewer of them, each shrinking back at a distance of its own: the crown keeps its density and does not turn into dots.
// (precise: the depth pass and the colour pass each work this out and must come to the same pixels.)
// card.z = kVegTwig + (as veg_card_tile): the card is ONE twig however many sprays it stood for.
// (n: across the line, on the card: a card seen from its side is a pixel or two wide, and one width for every direction filled it from edge to edge)
vec2 veg_twig_line(float d, float w, vec2 n, vec2 dx, vec2 dy, float h) {      // x coverage, y how much of its length is left
    precise float px = max(0.8 * (abs(dot(n, dx)) + abs(dot(n, dy))), 1e-5);
    if (px > 0.12) return vec2(0.0);
    precise float share = clamp(2.7 * w / px, 0.0, 1.0);
    precise vec2 r = vec2(clamp((max(w, 0.27 * px) - d) / px + 0.5, 0.0, 1.0), smoothstep(0.75 * h, 0.75 * h + 0.25, share));
    return r;
}
vec4 veg_twig(vec3 card, vec2 dx, vec2 dy) {
    card.z -= kVegTwig;
    precise float n = 1.0 / (floor(card.z * 0.0625) + 1.0);
    precise float k = floor(fract(card.z) * 64.0);                      // (this card's number)
    precise vec2 p = card.xy * n;
    dx *= n; dy *= n;
    // (a card seen from its side: its side twigs fall over each other in stripes - it keeps its stem)
    precise float face = smoothstep(0.03, 0.10, abs(dx.x * dy.y - dx.y * dy.x) / max(dot(dx, dx) + dot(dy, dy), 1e-12));
    precise float x = p.x - 0.5 - p.y * 0.13 * sin(2.4 * p.y + 1.7 * k), y = p.y;
    precise vec4 hk = fract(sin(k * vec4(12.9898, 78.233, 37.719, 4.581) + 1.0) * 43758.5453);
    // the stem
    precise vec2 s0 = veg_twig_line(abs(x), mix(0.0046, 0.0014, y), vec2(1.0, 0.0), dx, dy, 0.3 * hk.x);
    precise float a = y < 0.72 + 0.26 * s0.y ? s0.x : 0.0;
    // the side twigs, 42 degrees off it and bent up: which of them passes nearest here
    precise float right = step(0.0, x), ax = abs(x);
    precise float q = y - ax * (0.92 + 0.9 * ax);
    const float gap = 0.155;
    precise float off = 0.13 + 0.078 * right, i = clamp(floor((q - off) / gap + 0.5), 0.0, 5.0);
    precise vec4 h = fract(sin((i * 2.0 + right + 7.0 * k + 1.0) * vec4(12.9898, 78.233, 37.719, 4.581)) * 43758.5453);
    precise float root = off + i * gap + (h.x - 0.5) * 0.06, l = ax * 1.42;
    precise float d1 = (q - root + ax * 0.34 * (h.w - 0.5) + 0.006 * sin(26.0 * l + 9.0 * h.x)) * 0.70;      // (each at an angle of its own, none quite straight)
    precise float len = (0.52 - 0.36 * root) * (0.55 + 0.6 * h.y);
    precise vec2 across = vec2(0.71 - 1.42 * right, 0.70);
    precise vec2 s1 = veg_twig_line(abs(d1), mix(0.0030, 0.0011, clamp(l / len, 0.0, 1.0)), across, dx, dy, h.z);
    s1.y *= face;
    if (l < len * s1.y) a = max(a, s1.x);
    // the twiglets on it
    precise float fore = step(0.0, d1), ad = abs(d1), q2 = l - ad * 1.05;
    const float gap2 = 0.072;
    precise float off2 = 0.055 + 0.036 * fore, j = max(floor((q2 - off2) / gap2 + 0.5), 0.0);
    precise vec4 h2 = fract(sin((j * 2.0 + fore + 11.0 * i + 5.0 * right + 3.0 * k + 2.0) * vec4(12.9898, 78.233, 37.719, 4.581)) * 43758.5453);
    precise float root2 = off2 + (j + (h2.x - 0.5) * 0.5) * gap2;
    precise vec2 s2 = veg_twig_line(abs(q2 - root2 + 0.3 * (h2.w - 0.5) * ad) * 0.69, 0.0011, 0.707 * (across + (1.0 - 2.0 * fore) * vec2(across.y, -across.x) * (2.0 * right - 1.0)), dx, dy, h2.z);
    if (root2 < len * s1.y * 0.96 && ad * 1.45 < 0.105 * (0.35 + h2.y) * s2.y) a = max(a, s2.x);
    // (young wood: brown to a reddish grey, the older stem darker)
    return vec4(mix(vec3(0.115, 0.090, 0.072), vec3(0.150, 0.105, 0.086), clamp(l * 3.0, 0.0, 1.0)) * (0.75 + 0.5 * hk.y), a);
}
vec4 veg_card_sample(sampler2D atlas, vec3 card, vec2 dx, vec2 dy) {
    if (card.z >= kVegTwig) return veg_twig(card, dx, dy);
    // A card of many sprays ends where its last ones are cut off. Its outermost pixels all came from the same line of the picture, solid where the card
    // itself was full of holes: a bright frame hung in the trees, and a card seen from its side was a bright stroke (2027-01-02).
    float rim = 1.0, many = floor(card.z * 0.0625) + 1.0;
    if (many > 1.5) {
        vec2 in_px = min(card.xy, many - card.xy) / max(abs(dx) + abs(dy), vec2(1e-6));
        rim = clamp(0.8 * min(in_px.x, in_px.y), 0.0, 1.0);
    }
    card = veg_card_tile(card, dx, dy);
    vec2 span = abs(dx) + abs(dy);
    float width = max(span.x, span.y);
    // Keep the close bias (-0.7), resolve a little more structure on
    // mid-sized sprays, then back off for subpixel twigs to limit shimmer.
    float mid = smoothstep(0.018, 0.06, width) * (1.0 - smoothstep(0.14, 0.32, width));
    float scale = 0.61557 - 0.13 * mid;
    // Keep even the coarsest trilinear footprint inside the current
    // species. Bound gradients for grazing and collapsing triangles.
    scale = min(scale, 0.125 / max(width, 1e-6));
    vec2 margin = clamp(max(0.5 * span, vec2(0.25 * width)), 0.006, 0.2);
    vec2 uv = clamp(card.xy, margin, 1.0 - margin);
    float cell = floor(card.z);
    vec2 tile = vec2(2.0 * mod(floor(cell * 0.25), 2.0) + mod(cell, 2.0), mod(floor(cell * 0.5), 2.0) + 2.0 * floor(cell * 0.125));
    vec2 grad = vec2(0.25, -0.25) * scale;
    vec4 c = textureGrad(atlas, (tile + vec2(uv.x, 1.0 - uv.y)) * vec2(0.25), dx * grad, dy * grad);
    c.a *= rim;
    return c;
}

// ---- Baked tree impostors (src/engine/vk_engine/veg_impostor.cpp) ----
// the reference game's impostors (its impostor shader, read from the compiled shaders; our code):
// every tree archetype is baked from kImpN x kImpN directions laid out on a hemi-octahedron,
// one kImpTile px tile each, orthographic, framed on the sphere round the tree's middle -
//   colour atlas : rgb colour, a coverage
//   second atlas : rg the surface normal in the tree's own space (octahedral), b depth along
//                  the view (0.5 = the plane through the middle, 1 = a radius nearer),
//                  a 1 for leaves, 0 for wood
// The atlas holds one block of kImpN x kImpN tiles per archetype, the blocks in rows of
// kImpCols. Looking up a pixel: the view ray is cut with the plane through the tree's middle
// that faces the camera; that point is projected into the three baked views round the
// direction to the camera, and they are blended - only in the middle fifth between two views,
// so most of the time one view is shown sharp. Their depths move the point off the plane: the
// card gets a real depth (it cuts into the ground and other trees as the tree would).
#include "tree_atlas.glsl"

vec2 veg_imp_enc(vec3 n) {                    // direction (y up, y >= 0) -> -1..1 square
    n.y = max(n.y, 0.0);
    n /= abs(n.x) + abs(n.y) + abs(n.z);
    return vec2(n.x + n.z, n.x - n.z);
}
vec3 veg_imp_dir(vec2 e) {
    vec2 t = vec2(e.x + e.y, e.x - e.y) * 0.5;
    return normalize(vec3(t.x, 1.0 - abs(t.x) - abs(t.y), t.y));
}
vec3 veg_oct_dec(vec2 e) {                    // full octahedral (the baked normal)
    e = e * 2.0 - 1.0;
    vec3 n = vec3(e.x, 1.0 - abs(e.x) - abs(e.y), e.y);
    float t = max(-n.y, 0.0);
    n.x += n.x >= 0.0 ? -t : t;
    n.z += n.z >= 0.0 ? -t : t;
    return normalize(n);
}
// (a baked view's right and up: veg_impostor.cpp imp_axes - keep in step)
void veg_imp_axes(vec3 f, out vec3 rt, out vec3 up) {
    rt = normalize(cross(vec3(0.0, 1.0, 0.0), f) + vec3(1e-6, 0.0, 0.0));
    up = cross(f, rt);
}
// (a number for each corner of the cell i: 00, 10, 01, 11)
vec4 veg_hash4(vec2 i) {
    const vec2 k = vec2(12.9898, 78.233);
    float a = dot(i, k);
    return fract(sin(vec4(a, a + k.x, a + k.y, a + k.x + k.y)) * 43758.5453);
}
// wpos: the pixel on the card. base / ssy (size, y squash, turn) / info (block, the baked
// sphere's radius, its middle's height): the tree. px: the pixel's footprint on the card (m).
// For coverage alone the caller may pass need_surface=false and ignore all outputs.
// False: nothing of the tree here. col: its colour; nrm: the baked normal, world space; leaf:
// 1 on leaves; surf: the surface point in the world (for the depth).
bool veg_imp_sample(sampler2D colT, sampler2D auxT, vec3 wpos, vec3 cam, vec3 base, vec3 ssy, vec3 info, float px, float kind,
                    bool need_surface, out vec3 col, out vec3 nrm, out float leaf, out vec3 surf) {
    col = vec3(0.0); nrm = vec3(0.0, 1.0, 0.0); leaf = 0.0; surf = wpos;
    float c = cos(ssy.z), sn = sin(ssy.z);
    vec3  sc = vec3(ssy.x, ssy.x * ssy.y, ssy.x);
    vec3  a = cam - base, b = wpos - base;
    vec3  camL = vec3(c * a.x + sn * a.z, a.y, -sn * a.x + c * a.z) / sc;
    vec3  posL = vec3(c * b.x + sn * b.z, b.y, -sn * b.x + c * b.z) / sc;
    vec3  c0 = vec3(0.0, info.z, 0.0);
    float R  = max(info.y, 1e-3);
    vec3  vd = normalize(camL - c0);
    vec3  d  = posL - camL;
    float t  = dot(c0 - camL, vd) / min(dot(d, vd), -1e-6);
    vec3  p  = camL + d * t - c0;                                  // on the plane through the middle
    if (dot(p, p) > R * R) return false;

    vec2  g  = (veg_imp_enc(vd) * 0.5 + 0.5) * (kImpN - 1.0);
    vec2  ij = min(floor(g), vec2(kImpN - 2.0));
    // Give neighbouring views more time to exchange fine branches during
    // a close pass. Keep the narrow, often single-view lookup in the distance.
    float lod_raw = log2(px / (2.0 * R * ssy.x) * kImpTile + 1e-6);
    float band = mix(0.34, 0.20, smoothstep(1.5, 3.25, lod_raw));
    vec2  fr = clamp((g - ij - 0.5) / band + 0.5, 0.0, 1.0);
    vec2  fs = fr * fr * (3.0 - 2.0 * fr);
    vec3  w  = vec3(min(1.0 - fs.x, 1.0 - fs.y), abs(fs.x - fs.y), min(fs.x, fs.y));
    vec2  fc[3] = vec2[3](ij, ij + (fs.x > fs.y ? vec2(1.0, 0.0) : vec2(0.0, 1.0)), ij + 1.0);

    vec2 resident = vec2(textureSize(colT, 0));
    vec2 asz = tree_atlas_size(resident);
    float colBase = tree_first_mip(resident.x);
    float auxBase = tree_first_mip(float(textureSize(auxT, 0).x));
    float blk = floor(info.x + 0.5);
    vec2  org = vec2(mod(blk, kImpCols), floor(blk / kImpCols)) * kImpN;       // the block's first tile
    // (the mip by hand: the uv jumps between views. Never past 4 - a tile is 6 texels there, and
    //  the margin below keeps the taps inside it; it was 2, and a tree a few pixels tall was read
    //  from a 24-texel tile at a handful of scattered points: it flickered and lost its thin parts.)
    // Avoid double-softening the supersampled bake during the mesh
    // handoff. Preserve the original filter for tiny distant silhouettes.
    float sharpen = 0.38 * (1.0 - smoothstep(2.0, 3.5, lod_raw));
    float lod = clamp(lod_raw - sharpen, 0.0, 4.0);
    // The cut follows the mip, as in the reference game: a small mip's coverage is an average
    // over leaves and the gaps between them, and cut at 0.5 a far crown shrinks and a far wood
    // thins out. 0.5 up to mip 2, 0.3 from mip 4 on.
    // Silhouettes disagree between adjacent views. At a three-way
    // blend a branch present in only one view can otherwise fail the
    // alpha test in every view as the eye moves past it.
    float split = 1.0 - dot(w, w);
    float cut = 0.5 - 0.1 * clamp(lod_raw - 2.0, 0.0, 2.0);
    // The alternate forest stores three 5-bit cuts in the flat kind.
    // Follow the actual sampled mip, including a lower resident base.
    uint tag = uint(fract(kind) * 131072.0 + 0.5);
    if (tag != 0u) {
        uint code = tag - 1u;
        vec3 cuts = (48.0 + 3.0 * vec3((uvec3(code) >> uvec3(0,5,10)) & 31u)) / 255.0;
        vec3 ramp = clamp(max(lod, colBase) - vec3(1,2,3), 0.0, 1.0);
        cut = 0.5 + dot(cuts - vec3(0.5, cuts.xy), ramp);
    }
    cut *= 1.0 - 0.44 * split;
    // (keeps the taps inside the tile. Past mip 2 half a texel of the coarser mip in use is enough -
    //  a tile is 96 = 3 x 32 texels, so the mips up to 5 never mix two tiles - and a wider margin
    //  cut the top and the foot off a small far tree and smeared its edge: a pillar.)
    // A depth-only invocation must use the same safe footprint as colour.
    float footprint = max(lod, max(colBase, auxBase));
    float m = (footprint <= 2.0 ? 0.5 + exp2(footprint) : mix(4.5, 8.0, smoothstep(2.75, 3.0, footprint))) / kImpTile;
    float al = 0.0, lf = 0.0;
    vec3  off = vec3(0.0), nn = vec3(0.0);
    // AIR IN THE SPRAYS (2026-12-31). A texel of the bake is a hand's breadth to half a metre of leaves AND the sky between them: 0.4 - 0.8 covered. Cut
    // at one height those came out as solid, round-edged blobs, a fir as a pile of dark pebbles. A grain that stands still in the baked view
    // pulls the picture a texel or two this way and that and moves the coverage up and down where it is neither full nor empty: as much is drawn,
    // its edges torn into pieces the size of a twig. Gone where a twig is under a pixel.
    float grain = 1.0 - smoothstep(0.5, 1.5, lod_raw);
    for (int k = 0; k < 3; ++k) {
        if (w[k] <= 0.001) continue;
        vec3 f = veg_imp_dir(fc[k] / (kImpN - 1.0) * 2.0 - 1.0), rt, up;
        veg_imp_axes(f, rt, up);
        vec2 uv = vec2(dot(rt, p), -dot(up, p)) / (2.0 * R) + 0.5;
        if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) continue;
        float n = 0.0;
        if (grain > 0.0) {
            vec2 q = uv * (kImpTile / 2.2) * (kind < 1.5 ? vec2(0.7, 1.8) : vec2(1.0)) + fc[k] * 41.0, i = floor(q), s = q - i;      // (a conifer's twigs lie flat)
            s = s * s * (3.0 - 2.0 * s);
            vec4 h = veg_hash4(i), h2 = fract(h * 91.7);
            n = mix(mix(h.x, h.y, s.x), mix(h.z, h.w, s.x), s.y) * 2.0 - 1.0;
            uv += vec2(n, mix(mix(h2.x, h2.y, s.x), mix(h2.z, h2.w, s.x), s.y) * 2.0 - 1.0) * (grain * 2.6 / kImpTile);
        }
        vec2 auv = (org + fc[k] + clamp(uv, m, 1.0 - m)) * kImpTile / asz;
        vec4 tc = textureLod(colT, auv, max(lod - colBase, 0.0));
        tc.a = clamp(tc.a + grain * n * 3.0 * tc.a * (1.0 - tc.a), 0.0, 1.0);
        if (kind < 1.5) tc.a *= 1.0 - grain * 0.36 * (1.0 - n);      // (sky between its needles, which the bake closed)
        float wa = w[k] * tc.a;
        al  += wa;
        // Even if all other views were opaque, they cannot recover the
        // missing coverage of this view. The atlas is UNORM, the weights
        // sum to one. Allow a small guard for floating-point rounding.
        if (w[k] - wa > 1.00001 - cut) return false;
        if (!need_surface && al >= cut) return true;
        if (!need_surface || wa == 0.0) continue;
        // Outside a view transition the sole sample decides the cut.
        // Skip the auxiliary atlas entirely for empty silhouette pixels.
        if (w[k] == 1.0 && wa < cut) return false;
        vec4 ta = textureLod(auxT, auv, max(lod - auxBase, 0.0));
        col += wa * tc.rgb;
        off += wa * (ta.b - 0.5) * 2.0 * R * f;
        nn  += wa * veg_oct_dec(ta.rg);
        lf  += wa * ta.a;
    }
    if (al < cut) return false;                                     // (the game's cut, by mip)
    if (!need_surface) return true;
    col /= al; off /= al; lf /= al;
    leaf = lf;
    vec3 sl = (p + c0 + off) * sc;
    surf = base + vec3(c * sl.x - sn * sl.z, sl.y, sn * sl.x + c * sl.z);
    vec3 nl = normalize(nn / vec3(1.0, ssy.y, 1.0) + vec3(0.0, 1e-5, 0.0));
    nrm = vec3(c * nl.x - sn * nl.z, nl.y, sn * nl.x + c * nl.z);
    return true;
}
// Both raster passes compare depth for equality. Keep this calculation
// identical, including the endpoints and the conservative depth bound.
float veg_card_depth(mat4 vp, vec3 surf, float raster, float relief) {
    if (relief <= 0.0) return raster;
    precise vec4 clip = vp * vec4(surf, 1.0);
    precise float baked = clip.z / clip.w;
    precise float z = relief >= 1.0 ? baked : raster + (baked - raster) * relief;
    return dz_farther(raster, z);
}

// Winter: the leaf trees' cards lose their leaf texels as the mesh loses its leaves.
bool veg_imp_bare(vec3 surf, float leafy, float kind, float winter) {
    if (leafy < 0.5 || kind < 1.5 || winter <= 0.0) return false;
    float tone = fract(sin(dot(floor(surf * 4.0), vec3(12.9898, 78.233, 37.719))) * 43758.5453);
    return smoothstep(tone * 0.6, tone * 0.6 + 0.4, winter) > 0.5;      // (veg.vert: when this leaf has let go)
}

// TWO LEVELS OF A PLANT BLENDING, AND A PLANT FADING IN OR OUT (2026-12-03; veg_cull.comp,
// engine/veg_lod.h). info = veg.vert's vVegInfo: .x the share of the pixels the finer level
// keeps (0: no blend), .y = (1: this IS the finer level) + 2 x (the hidden share of the plant, in
// 32 steps). One stable noise per pixel that moves through 8 patterns with the frames - the
// temporal filter turns it into a smooth blend. The coarse level keeps the pixels n >= f, the
// fine one n < f. Tree pairs get a small overlap (veg_cull.comp). Both passes
// call this with the same numbers (the colour pass tests depth EQUAL).
// (2026-12-31: only wood, rocks and a plant fading in or out still go by pixels. The picture's filter did NOT turn it into a smooth
//  blend: every tree between 60 and 150 m, half mesh and half card, wore a woven net of dots. Leaves go a whole spray at a time - veg.vert -
//  and the far card comes in by twigs that stand still on the tree - veg_imp_cut -; the two shares overlap, so no crown thins out half way.)
// The far card: false where it is not there yet. wpos: on the card; base, size: the tree's; radius: its baked sphere's.
bool veg_imp_cut(vec4 info, vec3 wpos, vec3 base, float radius) {
    if (info.x <= 0.0) return false;
    float share = veg_share(info.y - 2.0 * floor(info.y * 0.5 + 0.01), info.x);
    if (share >= 1.0) return false;
    vec2 to = normalize(base.xz - scene.camera_pos.xz + vec2(1e-4, 0.0));
    vec3 d = wpos - base;
    vec2 q = vec2(d.x * -to.y + d.z * to.x, d.y) / (0.05 * radius) + fract(base.xz * 0.37) * 64.0;
    vec2 i = floor(q), w = q - i;
    w = w * w * (3.0 - 2.0 * w);
    vec4 h = veg_hash4(i);
    float n = mix(mix(h.x, h.y, w.x), mix(h.z, h.w, w.x), w.y);
    return smoothstep(0.12, 0.88, n) >= share;
}
bool veg_fade_cut(vec4 info, vec2 frag, float frame) {
    float hide = floor(info.y * 0.5 + 0.01);
    if (info.x == 0.0 && hide < 0.5) return false;
    float n = fract(52.9829189 * fract(dot(frag + 5.588238 * frame, vec2(0.06711056, 0.00583715))));
    if (info.x < 0.0) {
        if (wood_outside(info.x,n)) return true;
    } else if (info.x > 0.0) {
        bool fine = info.y - 2.0 * hide > 0.5;
        if (fine ? (n >= info.x) : (n < info.x)) return true;
    }
    // (a second number out of the first: among the pixels one level keeps, still evenly spread)
    return hide > 0.5 && fract(n * 9.0 + 0.4142) < hide / 32.0;
}
