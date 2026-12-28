// tunnel_mouth.glsl - THE HOLE IN THE LAND AT A TUNNEL'S PORTAL (engine/sector_tunnel.h; vk_engine/places/tunnels.cpp fills
// scene.tunnel_mouth). The land is one height a point: at a portal it stands as a steep face across the opening. Whoever finds the
// ground in the patches' depth picture asks this first and takes no ground there, so that what stands behind it - the tube - is seen.
// Two records of two rows: the road's middle under the portal, half the opening's width; the way into the mountain (x z), how high its
// walls are, 1 = there is one. The numbers are the tube's (kWallTop, kVault) with a hand of its lining's thickness.
#ifndef VIBE_TUNNEL_MOUTH_GLSL
#define VIBE_TUNNEL_MOUTH_GLSL
bool tunnel_hole(vec3 p) {
    if (scene.tunnel_mouth[1].w < 0.5) return false;
    for (int i = 0; i < 2; ++i) {
        vec4 a = scene.tunnel_mouth[2 * i], b = scene.tunnel_mouth[2 * i + 1];
        if (b.w < 0.5) break;
        vec3 q = p - a.xyz;
        float v = dot(q.xz, b.xy), x = abs(q.x * b.y - q.z * b.x), k = x / (a.w + 0.30);
        if (v > 0.02 && v < 40.0 && k < 1.0 && q.y > -0.30 && q.y < b.z + 3.55 * sqrt(1.0 - k * k)) return true;
    }
    return false;
}
#endif
