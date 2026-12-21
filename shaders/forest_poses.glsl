// The fade buffer ends in a bounded pool of eight-bone poses. An owner
// survives across frames while the cull pass continues to touch it. A full
// probe chain leaves the ordinary per-vertex wind path in charge.
const uint poseCount=4096u, poseStride=9u, liveBit=0x80000000u;
uint poseOffset(uint s) {
    return uint(fade.length())-poseCount*poseStride+s*poseStride;
}
uint archCount() { return uint(arch.length())/(((pc.flags&16384u)!=0u)?20u:4u); }

void agePose(uint slot) {
    if (slot>=poseCount) return;
    uint at=poseOffset(slot);
    uint old=0u;
    if ((pc.flags&8192u)==0u) old=fade[at];
    fade[at]=(old&liveBit)!=0u?old&~liveBit:0u;
}
uint claimPose(uint placement) {
    uint key=placement+1u;
    uint start=(key*2654435761u)>>20;
    // Search for an existing owner before attempting any free slot.
    uint empty=0u;
    for (uint j=0u;j<8u;++j) {
        uint p=poseOffset((start+j)&(poseCount-1u));
        uint current=atomicAdd(fade[p],0u);
        if (current==key) { atomicOr(fade[p],liveBit); return p; }
        if (current==0u) empty|=1u<<j;
    }
    while (empty!=0u) {
        uint j=uint(findLSB(empty)); empty&=empty-1u;
        uint p=poseOffset((start+j)&(poseCount-1u));
        if (atomicCompSwap(fade[p],0u,key|liveBit)==0u) return p;
    }
    return 0u;
}

vec2 poseWave(vec2 t) {
    vec2 k=abs(fract(t)*2.-1.);
    return k*k*(3.-2.*k)-.5;
}
vec2 poseSignal(vec3 local,VegInstance plant,float yScale) {
    vec3 q=local*plant.pos_scale.w;
    float c=cos(plant.rot_arch_phase.x),s=sin(plant.rot_arch_phase.x);
    vec3 rel=vec3(c*q.x-s*q.z,q.y*yScale,s*q.x+c*q.z);
    float phase=plant.rot_arch_phase.z+dot(rel,vec3(.9,.6,1.3))*.35;
    vec2 t=vec2(pc.wind_time,pc.prev_wind)*.5+plant.pos_scale.x+phase;
    vec2 a=poseWave(t+.5),o=4.*a*poseWave(.5*t+.5);
    vec2 k=1.-abs(o);
    return .5*(o*k*k+sign(o)*(1.-k*k)+2.*a);
}
void writePose(uint key,uint a,VegInstance plant,float yScale,float metres,float strength) {
    if ((pc.flags&16384u)==0u) return;
    uint ref=uint(visible.length())+uint(inst.length())+key;
    fade[ref]=0u;
    if (metres>62. || strength<=0.) return;
    uint model=4u*archCount()+16u*a;
    if (arch[model+8u].w<0.) return;
    uint p=claimPose(key);
    if (p==0u) return;
    fade[ref]=p;
    float error=arch[model+8u].w*plant.pos_scale.w*max(yScale,1.)*pc.tree_pixels*strength;
    float limit=clamp(error/2.5,8.,33.);
    float merge=smoothstep(limit-4.,limit,metres);
    // Merged bones share the same two clocks, also in the motion-vector pass.
    for (uint k=0u;k<8u;++k) {
        vec4 bone=arch[model+k];
        vec4 parent=arch[model+8u+k];
        vec2 signal=vec2(0.);
        if (bone.w>0.) {
            if (merge<1.) signal=poseSignal(bone.xyz,plant,yScale);
            if (merge>0.) signal=mix(signal,poseSignal(parent.xyz,plant,yScale),merge);
        }
        fade[p+1u+k]=packSnorm2x16(signal);
    }
}
