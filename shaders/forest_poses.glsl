// After per-plant references, a bitmap describes every free pose in the
// pool. Only the retirement dispatch returns slots to the free list.
const uint poseCount=4096u, poseStride=9u, liveBit=0x80000000u;
const uint freeWords=poseCount/32u;
uint poseOffset(uint s) {
    return uint(fade.length())-poseCount*poseStride+s*poseStride;
}
uint freeOffset() { return poseOffset(0u)-freeWords; }
uint archCount() { return uint(arch.length())/(((pc.flags&16384u)!=0u)?20u:4u); }

shared uint available[4];
void agePose(uint slot) {
    // All 128 lanes participate. Each workgroup emits four complete words.
    uint local=gl_LocalInvocationIndex;
    if (local<4u) available[local]=0u;
    barrier();
    bool reset=(pc.flags&8192u)!=0u;
    uint at=poseOffset(slot);
    uint old=0u;
    if (!reset) old=fade[at];
    uint owner=(old&liveBit)!=0u?old&~liveBit:0u;
    fade[at]=owner;
    if (owner==0u) atomicOr(available[local/32u],1u<<(local&31u));
    barrier();
    if (local<4u) fade[freeOffset()+4u*gl_WorkGroupID.x+local]=available[local];
    if (reset) {
        uint start=uint(visible.length())+uint(inst.length());
        for (uint i=slot;i<uint(inst.length());i+=poseCount) fade[start+i]=0u;
    }
}

uint claimPose(uint placement,uint previous) {
    uint key=placement+1u;
    // An expired reference can point to another plant after streaming.
    if (previous!=0u && atomicCompSwap(fade[previous],key,key|liveBit)==key)
        return previous;
    uint hash=key*2654435761u;
    uint start=hash>>25u;
    for (uint j=0u;j<freeWords;++j) {
        uint word=(start+j)&(freeWords-1u);
        uint at=freeOffset()+word;
        uint bits=atomicAdd(fade[at],0u);
        while (bits!=0u) {
            uint bit=uint(findLSB(bits));
            uint mask=1u<<bit;
            uint before=atomicAnd(fade[at],~mask);
            if ((before&mask)!=0u) {
                uint p=poseOffset(word*32u+bit);
                atomicExchange(fade[p],key|liveBit);
                return p;
            }
            bits=before;
        }
    }
    return 0u; // Full pool, use the vertex shader's analytic wind.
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
    uint model=4u*archCount()+16u*a;
    if (metres>62. || strength<=0. || arch[model+8u].w<0.) {
        fade[ref]=0u;
        return;
    }
    uint p=claimPose(key,fade[ref]);
    fade[ref]=p;
    if (p==0u) return;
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
