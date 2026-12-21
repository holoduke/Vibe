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
float brunaHeight(vec2 p, vec3 cone) {
    vec2 d=p-brunaCentre;
    float gain=brunaGain(d,cone.x,cone.y);
    if (gain<=0.) return cone.x;
    vec2 q=brunaFineXY(d,cone.x)+vec2(.5,float(brunaSurveySide)+.5);
    float h=textureLod(u_bruna,q/brunaSize,0.).r*255.;
    return cone.x+(h-128.)*(brunaRange/127.)*gain;
}
// Only rays that can enter the mountain's footprint need the higher
// ceiling. Limit the search along rising rays to the height of the rim.
bool brunaRay(vec3 ro, vec3 rd, float reach) {
    if (rm_far_chart()) return false;
    vec2 v = brunaCentre - ro.xz;
    float end = min(reach, max(0.,brunaCeiling-ro.y)/max(rd.y,1.e-6));
    if (rd.y <= 0.) end = reach;
    float t = clamp(dot(v,rd.xz)/max(1.e-6,dot(rd.xz,rd.xz)),0.,end);
    vec2 q = v-t*rd.xz;
    return dot(q,q) < 3890.*3890.;
}
