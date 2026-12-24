// Secondary surfaces only. Ordinary shadow and visibility queries keep
// their old cost. A negative w asks for the existing instance colour.
#include "forest_surface_index.glsl"
#include "forest_material.glsl"
layout(buffer_reference,std430,buffer_reference_align=16) readonly buffer ForestSurfaces {
    uint triangles;
    uint side;
    uint sampleStart;
    uint sampleCount;
    vec4 axis[3];
    uint data[];
};
vec4 forest_hit = vec4(-1.0);
float forest_grove_seed=-2.0;
struct GroveRecord {
    vec4 x,y,z;
    uint face;
    float season, inverseStretch;
    uint spare;
};
layout(buffer_reference,std430,buffer_reference_align=16) readonly buffer GroveRecords {
    GroveRecord trees[];
};

uint forest_word(uint face, vec2 bary, vec3 ray, out uint material) {
    material=0u;
    if (all(equal(crownDeviceAddress,uvec2(0)))) return 0u;
    ForestSurfaces table = ForestSurfaces(crownDeviceAddress);
    if (face >= table.triangles) return 0u;
    uint n = table.side;
    uint index = face*n*n + forest_surface_index(bary.x,bary.y,n);
    uint block = (index >> 5u)*2u;
    uint mask = table.data[block], bit = 1u << (index & 31u);
    if ((mask & bit)==0u) return 0u; // boundary ties or forced opaque
    uint sampleIndex = table.data[block+1u] + uint(bitCount(mask & (bit-1u)));
    if (sampleIndex >= table.sampleCount) return 0u;
    // A ray entering along the camera-to-tree direction sees the front
    // bake. Use the actual projection axis even for a grouped placement.
    bool back=dot(ray,table.axis[(face/2u)%3u].xyz)>0.;
    uint offset=table.sampleStart+4u*sampleIndex+(back?2u:0u);
    material=table.data[offset+1u];
    return table.data[offset];
}

// Full octahedron with Y up, in the same local frame as the raster bake.
vec3 forest_local_normal(uint word) {
    vec2 p = unpackUnorm4x8(word).zw*2.0-1.0;
    vec3 n = vec3(p.x,1.0-abs(p.x)-abs(p.y),p.y);
    float t = max(-n.y,0.0);
    n.xz += mix(vec2(t),vec2(-t),greaterThanEqual(p,vec2(0.0)));
    return n;
}

// The existing vegetation mesh stores the raw material ID or the packed
// branch angle and arc length in the last float of each 32-byte vertex.
layout(buffer_reference,std430,buffer_reference_align=4) readonly buffer TreeIndices { uint idx[]; };
layout(buffer_reference,std430,buffer_reference_align=4) readonly buffer TreeVertices { float v[]; };

void forest_solid_hit(rayQueryEXT rq, float distanceToHit) {
    if (all(equal(treeVertices,uvec2(0))) || all(equal(treeIndices,uvec2(0)))) return;
    vec3 src = lp_mats[g_rq_inst].tex.yzw;
    uvec2 base = floatBitsToUint(src.xy);
    uint start = base.y + uint(g_rq_prim)*3u;
    if (base.x>=treeCounts.x || start>=treeCounts.y || treeCounts.y-start<3u) return;
    TreeIndices ib = TreeIndices(treeIndices);
    uvec3 tri = uvec3(ib.idx[start],ib.idx[start+1u],ib.idx[start+2u]);
    if (any(greaterThanEqual(tri,uvec3(treeCounts.x-base.x)))) return;
    TreeVertices vb = TreeVertices(treeVertices);
    uvec3 at = (tri + base.x)*8u + 7u;
    float material = vb.v[at.x];
    int id = int(material+0.5);
    // Solid leaf blades and needles are mixed in with the opaque wood.
    if (id!=0 && id!=8) {
        if (id==1) forest_hit = vec4(0.075,0.16,0.08,1.0);
        if (id==2) forest_hit = vec4(0.16,0.28,0.07,1.0);
        if (id==3) forest_hit = vec4(0.14,0.24,0.08,1.0);
        if (id==6) forest_hit = vec4(0.17,0.31,0.07,1.0);
        return;
    }
    vec2 uv;
    if (id==8 && material<8.0) {
        vec2 b = rayQueryGetIntersectionBarycentricsEXT(rq,true);
        float h = length(rayQueryGetIntersectionObjectToWorldEXT(rq,true)[1]);
        vec3 ring = forest_bark_ring(material,h,src.z)*(1.0-b.x-b.y)
                  + forest_bark_ring(vb.v[at.y],h,src.z)*b.x
                  + forest_bark_ring(vb.v[at.z],h,src.z)*b.y;
        uv = vec2(atan(ring.y,ring.x)*0.15915494,ring.z);
    } else {
        // Unmapped trunks and roots use a stable projection as a fallback.
        vec3 p = rayQueryGetIntersectionObjectRayOriginEXT(rq,true) +
                 distanceToHit*rayQueryGetIntersectionObjectRayDirectionEXT(rq,true);
        uv = vec2(p.x+0.63*p.z,p.y)*0.55;
    }
    float lod = clamp(1.0+log2(max(distanceToHit,1.0)),3.0,9.0);
    vec3 bark = textureLod(u_lp_albedo[16],uv,lod).rgb*vec3(0.95,0.90,0.84);
    float ridge = smoothstep(0.055,0.32,dot(bark,vec3(0.2126,0.7152,0.0722)));
    forest_hit = vec4(bark*mix(0.61,1.03,ridge),0.0);
}

void forest_read_hit(rayQueryEXT rq, uint tag, vec3 dir, float distanceToHit) {
    forest_grove_seed=-2.0;
    if (tag>=kCrownRayTag) {
        const uint groveBase=1u<<22u;
        mat3 normalFrame=mat3(1.0);
        if (tag>=groveBase) {
            if (all(equal(groveAddress,uvec2(0)))) return;
            uint at=tag-groveBase+uint(rayQueryGetIntersectionGeometryIndexEXT(rq,true));
            GroveRecord g=GroveRecords(groveAddress).trees[at];
            normalFrame=mat3(g.x.xyz,g.y.xyz*g.inverseStretch,g.z.xyz);
            tag=kCrownRayTag+g.face;
            forest_grove_seed=g.season;
        }
        uint prim = uint(g_rq_prim);
        if (prim>=6u) return;
        uint material;
        // For a group, normalFrame is also the inverse linear placement
        // transform up to a positive uniform factor.
        vec3 localRay=normalFrame*rayQueryGetIntersectionObjectRayDirectionEXT(rq,true);
        uint word = forest_word(tag-kCrownRayTag+prim,rayQueryGetIntersectionBarycentricsEXT(rq,true),localRay,material);
        if (word==0u) return;
        vec3 rgb = vec3((uvec3(word)>>uvec3(0,5,10)) & 31u)/31.0;
        vec3 linear = mix(pow((rgb+0.055)/1.055,vec3(2.4)),rgb/12.92,lessThanEqual(rgb,vec3(0.04045)));
        uint kind=(material>>20u)&31u;
        vec2 uv=vec2(uvec2(material,material>>10u)&1023u)/1023.0;
        float visibility=float(material>>25u)/127.0;
        float mip=clamp(log2(max(distanceToHit,1.0)),2.0,6.0);
        if (kind>=1u && kind<=16u) {
            vec4 source=leaf_photo_uv(kind-1u,uv,mip);
            linear=mix(linear,source.rgb*forest_card_tint(kind-1u),0.38*smoothstep(0.12,0.65,source.a));
        } else if (kind==17u) {
            linear=mix(linear,textureLod(u_lp_albedo[16],uv,mip+1.0).rgb,0.55);
        }
        if (kind!=0u) linear*=mix(0.55,1.0,visibility);
        forest_hit = vec4(linear,kind==0u?float((word>>15)&1u):float(kind!=17u));
        // Transform a normal by the inverse transpose, including height
        // variation. Hit positions remain on the actual traced triangles.
        vec3 n = normalize(forest_local_normal(word)*normalFrame*mat3(rayQueryGetIntersectionWorldToObjectEXT(rq,true)));
        g_rq_ng = dot(n,dir)>0.0 ? -n : n;
        g_rq_ng_ok = true;
        return;
    }
    bool spray = tag<kWoodRayTag && (tag>=kSprayRayTag || rayQueryGetIntersectionGeometryIndexEXT(rq,true)==1);
    if (spray) {
        uint cell = (tag-kTreeRayTag)&15u;
        vec2 b = rayQueryGetIntersectionBarycentricsEXT(rq,true);
        float lod = clamp(log2(max(distanceToHit,1.0)),1.5,6.0);
        vec4 photo = leaf_photo(cell,uint(g_rq_prim),b,lod);
        if (photo.a<=0.01) return; // distant solid-card mode
        forest_hit = vec4(photo.rgb*forest_card_tint(cell),1.0);
    } else if (tag<=kWoodRayTag) {
        forest_solid_hit(rq,distanceToHit);
    }
}
