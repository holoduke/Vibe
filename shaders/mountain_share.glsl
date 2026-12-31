// mountain_share.glsl - where the mountains' own rock is (mountain_face.glsl), and its mean tone: for everything that colours the ground.
// Needs before it: scene_ubo.glsl, bruna_field.glsl.
#ifndef MOUNTAIN_SHARE_GLSL
#define MOUNTAIN_SHARE_GLSL
const vec3 kMountainRock = vec3(0.121, 0.116, 0.111);      // (the mean of mf_tone)
// How much of a mountain this height is; the volcano's cone has rock of its own (volcanic_rock.glsl brunaBare).
float mountain_share(vec3 p) {
    float k = smoothstep(100.0, 150.0, p.y);
    if (k > 0.0 && scene.globe_info.x <= 0.5) k *= smoothstep(2550.0, 3400.0, distance(p.xz, brunaCentre));
    return k;
}
#endif
