// Bruna, home coordinates. RG is a 16-bit elevation in 1/32 m steps,
// B is distance to the pass in eighths of a metre and A feathers the apron.
// Decode *after* filtering: the height is a linear combination of R and G.
layout(set=0, binding=81) uniform sampler2D u_bruna;
#include "bruna_relief.glsl"
const vec2 brunaSize = vec2(brunaSurveySide,brunaRows);
// The rim reaches 1020.9 m in world coordinates. Leave room for relief.
const float brunaCeiling = 1100.;
const vec2 brunaCentre = vec2(-3064.635, 2984.268);
vec3 brunaField(vec2 p) {
    if (p.x >= -360. || p.y <= 340. || p.x <= -7100. || p.y >= 6960.) return vec3(0.,32.,0.);
    vec2 uv = ((p-vec2(-7140.,108.))/3. + .5)/brunaSize;
#if defined(VIBE_BAKE) || defined(VIBE_GROUND) || defined(VIBE_HIT)
    // The sampler blends in 1/256 of a texel: stairs 1.2 cm wide in a 3 m
    // survey. A slope taken over 2 cm on a steep face turns those into a
    // net of lines. Blend exactly where a pass takes a slope.
    vec2 q = uv*brunaSize-.5;
    ivec2 i = ivec2(floor(q));
    q -= vec2(i);
    vec4 m = mix(mix(texelFetch(u_bruna,i,0),texelFetch(u_bruna,i+ivec2(1,0),0),q.x),
                 mix(texelFetch(u_bruna,i+ivec2(0,1),0),texelFetch(u_bruna,i+ivec2(1,1),0),q.x),q.y);
#else
    vec4 m = textureLod(u_bruna,uv,0.);
#endif
    return vec3(dot(m.rg,vec2(2040.,7.96875)),m.b*31.875,m.a);
}
