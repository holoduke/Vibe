#version 460
#extension GL_GOOGLE_include_directive : require
#include "depth_conv.glsl"
#include "scene_ubo.glsl"
layout(set=0,binding=29) uniform sampler2D u_scene_depth;
layout(location=0) in vec3 vWorld;
layout(location=1) in vec3 vTint;
layout(location=2) in vec2 vUv;
layout(location=0) out vec4 outColor;
layout(push_constant) uniform PC {
    mat4 mvp,model,prev_mvp;
    vec4 color,emissive,tex_params,grass_params;
} pc;
#include "fx_fog.glsl"

// Continuous lattice turbulence in the trail's advected cross section.
vec4 lattice(vec4 x) {
    x=fract(x*.1031);
    x*=x+33.33;
    return fract(x*(x+x));
}
float billow(vec3 p) {
    vec3 i=floor(p), f=fract(p);
    f=f*f*(3.-2.*f);
    vec4 h=dot(i,vec3(1,157,113))+vec4(0,1,157,158);
    vec4 s=mix(lattice(h),lattice(h+113.),f.z);
    return mix(mix(s.x,s.y,f.x),mix(s.z,s.w,f.x),f.y);
}
void main() {
    float z=dz_std(texelFetch(u_scene_depth,ivec2(gl_FragCoord.xy),0).r);
    float here=.05/max(1.-dz_std(gl_FragCoord.z),1e-7);
    float gap=.05/max(1.-z,1e-7)-here;
    float fade=smoothstep(0.,3.+.023*here,gap)*vUv.x;
    if (fade<.001) discard;
    vec3 view=normalize(vWorld-scene.camera_pos.xyz);
    vec3 light=normalize(scene.sun_direction.xyz);
    float time=pc.color.z;
    vec3 q=vWorld*.043-vec3(.029,.082,-.041)*time;
    float roll=billow(q);
    vec3 swirl=q*2.7+vec3(roll*1.9,-roll,roll*.5);
    float detail=billow(swirl);
    float grain=mix(billow(swirl*2.8),.5,smoothstep(450.,2400.,here));
    float cloud=.55*roll+.31*detail+.14*grain;
    float radius=abs(vUv.y+.28*(roll-.5)+.19*(detail-.5));
    float edge=(1.-smoothstep(.11+cloud*.48,.59+cloud*.48,radius))*
               (1.-smoothstep(.78,.998,abs(vUv.y)));
    float column=sqrt(max(0.,1.-radius*radius))*edge;
    float tau=fade*column*(.27+3.44*cloud*cloud);
    float alpha=1.-exp(-tau);
    float visibility;
    vec3 local;
    fxf_light(vWorld,view,visibility,local);
    float phase=.68+.62*pow(max(dot(view,light),0.),4.);
    float shadow=exp(-1.32*column*(.62*billow(q+light*.61)+.38*billow(swirl+light*.37)));
    vec3 sun=scene.sun_color.rgb*scene.sun_color.a*phase*shadow*visibility;
    vec3 ambient=scene.sky_color.rgb*(.43+.28*cloud)+local*.78+.036;
    vec3 radiance=vTint*(sun+ambient);
    outColor=vec4(fxf_fog(radiance*alpha,alpha,distance(scene.camera_pos.xyz,vWorld)),alpha);
}
