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
    vec4 m = textureLod(u_bruna,uv,0.);
    return vec3(dot(m.rg,vec2(2040.,7.96875)),m.b*31.875,m.a);
}
