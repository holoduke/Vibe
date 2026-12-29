// TAAU on macOS: the upscaler of the frame (taau.frag includes this under VIBE_METAL; elsewhere that is FSR or DLSS).
// The projection moves by a part of a render pixel every frame (upscale_inputs.h jitter_ndc), so in a few dozen frames
// the render pixels' centres pass over every pixel of the window. Each window pixel keeps what it has and takes this
// frame's samples in by how near to its own centre they fell. It reads the scene colour itself (the sky is in it).
//
//   binding 0 scene colour, 1 last frame's output, 2 depth, 3 the block, 4 motion (uv, current - previous, no offset in it)
layout(location = 0) out vec4 outColor;
layout(set = 0, binding = 0) uniform sampler2D cur_lr;
layout(set = 0, binding = 1) uniform sampler2D prev_full;
layout(set = 0, binding = 2) uniform sampler2D depth_lr;
layout(set = 0, binding = 3) uniform TaauUBO {
    vec4 lr_viewport;       // x:lrW, y:lrH, z:1/lrW, w:1/lrH
    vec4 full_viewport;     // x:fullW, y:fullH, z:1/fullW, w:1/fullH
    vec4 params;            // xy: where a render pixel samples the scene, from its centre (render pixels), z: history valid
} taau;
layout(set = 0, binding = 4) uniform sampler2D motion_lr;

const float kNew      = 0.14;    // the share of a sample that falls on the pixel's centre
const float kNewLeast = 0.02;    // ... of a frame that has none near it
const float kBoxStill = 1.75;    // the history's box (standard deviations) of a picture that stands ...
const float kBoxMove  = 1.0;     // ... and of one that moves

// Weighed by brightness: one glint may not outvote the frames around it.
vec3 tm(vec3 c)     { return c / (1.0 + max(c.r, max(c.g, c.b))); }
vec3 tm_inv(vec3 c) { return c / max(1.0 - max(c.r, max(c.g, c.b)), 1.0 / 65.0); }
vec3 to_ycc(vec3 c) { return vec3(dot(c, vec3(0.25, 0.5, 0.25)), 0.5 * (c.r - c.b), dot(c, vec3(-0.25, 0.5, -0.25))); }
vec3 to_rgb(vec3 y) { return vec3(y.x + y.y - y.z, y.x + y.z, y.x - y.y - y.z); }

// Catmull-Rom in five bilinear taps: a history read between its pixels every frame stays sharp.
vec3 history_at(vec2 uv) {
    vec2 size = taau.full_viewport.xy, p = uv * size, c = floor(p - 0.5) + 0.5, f = p - c;
    vec4 wx = history_cubic_weights(f.x), wy = history_cubic_weights(f.y);
    vec2 w0 = vec2(wx.x, wy.x), w12 = vec2(wx.y + wx.z, wy.y + wy.z), w3 = vec2(wx.w, wy.w);
    vec2 t0 = (c - 1.0) / size, t12 = (c + vec2(wx.z, wy.z) / w12) / size, t3 = (c + 2.0) / size;
    vec4 s = vec4(textureLod(prev_full, vec2(t12.x, t0.y),  0.0).rgb, 1.0) * (w12.x * w0.y)
           + vec4(textureLod(prev_full, vec2(t0.x,  t12.y), 0.0).rgb, 1.0) * (w0.x  * w12.y)
           + vec4(textureLod(prev_full, t12,                0.0).rgb, 1.0) * (w12.x * w12.y)
           + vec4(textureLod(prev_full, vec2(t3.x,  t12.y), 0.0).rgb, 1.0) * (w3.x  * w12.y)
           + vec4(textureLod(prev_full, vec2(t12.x, t3.y),  0.0).rgb, 1.0) * (w12.x * w3.y);
    return max(s.rgb / s.a, vec3(0.0));
}

void main() {
    vec2  uv = gl_FragCoord.xy * taau.full_viewport.zw;
    vec2  at = uv * taau.lr_viewport.xy;                       // this pixel's centre, in render pixels
    ivec2 last = ivec2(taau.lr_viewport.xy) - 1;
    ivec2 mid = ivec2(floor(at - taau.params.xy));             // the render pixel whose sample is the nearest
    float up = taau.full_viewport.x * taau.lr_viewport.z;      // window pixels per render pixel

    vec3  soft = vec3(0.0), fine = vec3(0.0), m1 = vec3(0.0), m2 = vec3(0.0), lo = vec3(1e9), hi = vec3(-1e9);
    float soft_w = 0.0, fine_w = 0.0, near_d = 2.0;
    ivec2 near_q = clamp(mid, ivec2(0), last);
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) {
            ivec2 q = clamp(mid + ivec2(i, j), ivec2(0), last);
            vec3  c = to_ycc(tm(finite_clamp(texelFetch(cur_lr, q, 0).rgb, 64.0)));
            vec2  d = vec2(mid + ivec2(i, j)) + 0.5 + taau.params.xy - at;
            float d2 = dot(d, d), ws = exp(-2.3 * d2), wf = exp(-1.6 * d2 * up * up);
            soft += c * ws; soft_w += ws;
            fine += c * wf; fine_w += wf;
            m1 += c; m2 += c * c; lo = min(lo, c); hi = max(hi, c);
            float z = dz_std(texelFetch(depth_lr, q, 0).r);
            if (z < near_d) { near_d = z; near_q = q; }        // (an outline moves with what is in front)
        }
    soft /= soft_w;
    vec2 motion = texelFetch(motion_lr, near_q, 0).rg, prev_uv = uv - motion;
    if (taau.params.z < 0.5 || non_finite(motion.x) || non_finite(motion.y) ||
        any(lessThan(prev_uv, vec2(0.0))) || any(greaterThan(prev_uv, vec2(1.0)))) {
        outColor = vec4(tm_inv(max(to_rgb(soft), vec3(0.0))), 0.0);
        return;
    }
    vec3 hist = to_ycc(tm(finite_clamp(history_at(prev_uv), 64.0)));

    // What the history may be: near this frame's colours round the pixel. Wide while the picture stands: a twig is in
    // some of the frames only, and what it left behind is right.
    float speed = length(motion * taau.full_viewport.xy), moving = smoothstep(0.1, 2.0, speed);
    m1 /= 9.0;
    vec3 dev = sqrt(max(m2 / 9.0 - m1 * m1, vec3(0.0))) * mix(kBoxStill, kBoxMove, moving);
    vec3 a = max(m1 - dev, lo - (hi - lo) * 0.25 * (1.0 - moving)), b = min(m1 + dev, hi + (hi - lo) * 0.25 * (1.0 - moving));
    vec3 to = hist - 0.5 * (a + b), r = abs(to) / max(0.5 * (b - a), vec3(1e-4));
    float out_by = max(r.x, max(r.y, r.z));
    if (out_by > 1.0) hist = 0.5 * (a + b) + to / out_by;      // (towards the middle, not per channel: no wrong hues)

    // This frame's share: how much of a sample fell on the pixel; more where the history had to give way.
    float share = max(kNew * min(fine_w, 1.0), kNewLeast);
    share = mix(share, max(share, 0.12), moving);
    share = mix(share, max(share, 0.35), smoothstep(1.0, 4.0, out_by) * (0.3 + 0.7 * moving));
    vec3 now = mix(soft, fine / max(fine_w, 1e-5), smoothstep(0.05, 0.5, fine_w));
    outColor = vec4(tm_inv(max(to_rgb(mix(hist, now, share)), vec3(0.0))), 0.0);
}
