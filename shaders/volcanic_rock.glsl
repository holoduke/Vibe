#include "range.glsl"          // (the long range has a climate of its own: rangeClimateY)
#include "bruna_field.glsl"
#include "bruna_snow.glsl"
#include "lava_stream_flow.glsl"
#include "land_map.glsl"       // (hollows keep old snow, crests are swept)
// Replace the continuous cover on the cone with the ground's local drifts.
float brunaBare(vec3 p) {
    if (scene.globe_info.x>.5 || p.y<108.) return 0.;
    float d=distance(p.xz,brunaCentre);
    return (1.-smoothstep(2550.,3400.,d))*smoothstep(108.,159.,p.y);
}
float brunaSnow(vec3 p,float aspect) {
    float y=rangeClimateY(p.y,p.xz);
    if (y<=kSnowLowest) return 0.;
    // (as the ground round it: a stone out on a crest is swept clear)
    return snow_summer(y-snow_line_lie(land_lie(p.xz)),.5,aspect)*(1.-brunaBare(p));
}
// Apply after the soil on the rock top. Only exposed, upward-facing
// volcanic stone needs the pass distance and the drainage field.
void brunaRockDrift(vec3 p,vec3 n,inout vec3 colour) {
    if (p.y<=kSnowLowest || n.y<=.52 || brunaBare(p)<=0.) return;
    vec3 field=brunaField(p.xz);
    if (field.z<=0. || field.y<=7.) return;
    vec4 basin=textureLod(u_bruna_crust,(p.xz-vec2(-7140.,108.))/6912.,0.);
    vec2 fromVent=p.xz-brunaCentre+vec2(56.,28.);
    float vent=length(fromVent);
    // No snow lasts beside a lava stream (volcanic_ground.glsl brunaStreams, the same metres): none on its stones either.
    float thaw=smoothstep(7.,30.,lavaStream(fromVent).edge);
    if (thaw<=0.) return;
    float drainage=max(0.,(128.-basin.b*255.)/127.);
    float drift=brunaRetention(snow_summer(p.y,.5,n.z),n.y,n.z,vent,field.y,drainage,basin.g);
    drift=brunaCover(drift,p.y,n.y,n.z,vent,field.y,drainage,basin.g);
    vec3 snow=brunaIce(.37+.41*(1.-drift)+.45*(basin.r-.54));
    snow=mix(snow,vec3(.735,.765,.81),brunaSummit(p.y)*smoothstep(.35,.9,drift));
    colour=mix(colour,snow,.9*thaw*drift*smoothstep(0.,.44,field.z));
}
