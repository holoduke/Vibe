#include "bruna_field.glsl"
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
