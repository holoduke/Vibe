#version 460
// THE LIGHT OF DAY AND THE LIGHT OF A TUNNEL (2026-12-28, the owner: "from outside it should look dark inside, and when inside, outside
// overexposed"; vk_engine/places/tunnels.cpp TunnelsSys::light). By day the land is ten times and more as bright as what lamps can do; the
// game's lamps are as bright as its sun, so that one sees by them. Here the two are told apart: what lies in a tunnel is darkened, less
// where daylight still falls in, and the whole is lifted by as much as the eye has got used to it (`gain`: 1 outside, 1 / the tunnel's
// share after a second or so inside). So the mouth is a dark hole with small lights in it from outside, and from inside a white one.
// Which side a pixel is on: whether the line of sight to it goes through a mouth's opening. Multiplied into the scene's colour before the
// upscaler, by its own pixels, so its edges are as smooth as every other.
#include "depth_conv.glsl"
layout(location = 0) out vec4 outColor;
layout(set = 0, binding = 1) uniform sampler2D u_depth;
layout(push_constant) uniform PC {
    mat4 inv;           // clip -> from the eye, the camera's own turn in it
    vec4 view;          // x y: 1 / the picture's size, z: 1 = the eye is in a tunnel, w: how far daylight reaches in (m)
    vec4 eye;           // xyz, w: a tunnel's share of the light of day
    vec4 gain;          // x: what the eye makes of it, y: how much more the day outside is than an eye used to the tunnel can hold
    vec4 mouth[4];      // (as scene.tunnel_mouth, tunnel_mouth.glsl)
} pc;

// Where the line of sight goes through mouth `i` before `far`: 1 into the mountain, -1 out of it, 0 not at all; `at` metres from the eye.
float through(int i, vec3 d, float far_, out float at) {
    vec4 a = pc.mouth[2 * i], b = pc.mouth[2 * i + 1]; at = 0.0;
    if (b.w < 0.5) return 0.0;
    vec3  q = pc.eye.xyz - a.xyz; float s = dot(d.xz, b.xy);
    if (abs(s) < 1e-6) return 0.0;
    at = -dot(q.xz, b.xy) / s;
    if (at <= 0.0 || at >= far_) return 0.0;
    vec3  h = q + d * at; float k = abs(h.x * b.y - h.z * b.x) / a.w;
    if (k >= 1.0 || h.y < -0.6 || h.y > b.z + 3.32 * sqrt(1.0 - k * k)) return 0.0;
    return s > 0.0 ? 1.0 : -1.0;
}

void main() {
    float z = texelFetch(u_depth, ivec2(gl_FragCoord.xy), 0).r;
    bool  sky = dz_std(z) >= 0.9999999;
    vec2  ndc = gl_FragCoord.xy * pc.view.xy * 2.0 - 1.0;
    vec4  p = pc.inv * vec4(ndc, sky ? dz_buf(0.5) : z, 1.0);
    vec3  r = p.xyz / p.w; float t = length(r); vec3 d = r / max(t, 1e-6); if (sky) t = 1e6;
    float a0, a1, w0 = through(0, d, t, a0), w1 = through(1, d, t, a1), k = pc.eye.w, m = 1.0;
    if (pc.view.z > 0.5) {
        if (w0 > -0.5 && w1 > -0.5) {
            float n = 1e6;
            for (int i = 0; i < 2; ++i) if (pc.mouth[2 * i + 1].w > 0.5) n = min(n, abs(dot((pc.eye.xyz + r - pc.mouth[2 * i].xyz).xz, pc.mouth[2 * i + 1].xy)) + 0.25 * length((pc.eye.xyz + r - pc.mouth[2 * i].xyz).xz));
            m = k + (1.0 - k) * exp(-n / pc.view.w);
        } else m = pc.gain.y;
    } else {
        bool in0 = w0 > 0.5 && !(w1 < -0.5 && a1 > a0), in1 = w1 > 0.5 && !(w0 < -0.5 && a0 > a1);      // (not: in at the one and out at the other)
        if (in0 || in1) {
            int i = in0 ? 0 : 1; vec3 q = pc.eye.xyz + r - pc.mouth[2 * i].xyz;
            m = k + (1.0 - k) * exp(-(abs(dot(q.xz, pc.mouth[2 * i + 1].xy)) + 0.25 * length(q.xz)) / pc.view.w);
        }
    }
    outColor = vec4(vec3(m * pc.gain.x), 1.0);
}
