#pragma once

#include "engine/ground_cells.h"
#include "engine/bruna_flows.h"
#include "engine/bruna_vent.h"
#include <algorithm>
#include <cmath>

namespace vibe::volcano::lava {

// Stretch patches along the fall of the cone. The slowly varying radius
// keeps a tongue together downhill while the finer noise breaks its edges.
inline float cover(float px, float pz, float ny, Sample land) {
    if (land.weight<=.25f || land.height<=110.f || ny<.60f || land.road<7.f) return 0.f;
    const float dx=px-x+56.f, dz=pz-z+28.f;
    const float r=std::sqrt(dx*dx+dz*dz);
    if (touches_lava(px,pz,3.f)) return 0.f; // leave the incandescent seams exposed
    const float bend=(gcell::noise(px,pz,.013f,67,13)-.5f)*22.f;
    const float d=630.f+.20f*r;
    const float flow=gcell::noise((dx*d-dz*bend)/r,(dz*d+dx*bend)/r,.034f,2,41);
    const float cracks=gcell::noise(px,pz,.072f,31,14);
    const float tongue=gcell::smooth(.36f,.72f,.68f*flow+.32f*cracks);
    const float slope=1.f-gcell::smooth(.82f,.995f,ny);
    const float bed=cold::cover(px,pz);
    const float rubble=gcell::smooth(.06f,.28f,bed)*(1.f-gcell::smooth(.44f,.83f,bed));
    const float broken=std::max(.20f+.80f*tongue,.51f*bed+.78f*rubble);
    return gcell::smooth(.25f,.85f,land.weight)*gcell::smooth(110.f,240.f,land.height)
         * gcell::smooth(7.f,15.f,land.road)*std::min(broken,1.f)*(.76f+.24f*slope);
}

struct Block {
    float x, z, radius, yaw, variant, burial;
};
struct Group {
    Block rocks[4]{};
    int count=0;
};

// One group per 5 m ground cell. Keep existing outcrops as the parent
// where present. Smaller fragments can spill over the cell boundary but
// stream with their parent, so neighbours never generate them twice.
inline Group group(float ix, float iz, float cover, const gcell::Outcrop& old) {
    Group result;
    if (cover<=0.f) return result;
    const auto pick=[&](float k) { return gcell::cell_rnd(ix,iz,gcell::cells(5.f),k); };
    if (old.r<=0.f && pick(33)<1.f-.88f*cover) return result;
    const float size=pick(34);
    const float cell=gcell::cell_size(5.f);
    const float px=old.r>0.f ? old.cx : (ix+.14f+.72f*pick(35))*cell;
    const float pz=old.r>0.f ? old.cz : (iz+.14f+.72f*pick(36))*cell;
    const float radius=old.r>0.f ? old.r*(1.f+.42f*cover*size)
                                 : .46f+(.60f+1.06f*cover)*size*size;
    const float yaw=old.r>0.f ? old.yaw : 6.2831853f*pick(37);
    result.rocks[result.count++]={px,pz,radius,yaw,pick(38),pick(39)};
    for (int k=0;k<3;++k) {
        const float seed=42.f+6.f*k;
        if (pick(seed)>cover*(1.15f-.26f*k)) continue;
        const float u=pick(seed+1);
        const float chip=std::min(.55f*radius,.16f+.53f*u*u);
        const float angle=yaw+2.0943951f*k+1.45f*pick(seed+2);
        const float reach=radius+chip+.12f+.94f*pick(seed+3);
        result.rocks[result.count++]={px+reach*std::cos(angle),pz+reach*std::sin(angle),
            chip,6.2831853f*pick(seed+4),pick(seed+5),u};
    }
    return result;
}

inline bool clear(const Block& rock, float footprint, Sample land) {
    return land.weight>.25f && land.height>110.f && land.road>=8.f+footprint &&
           !touches_lava(rock.x,rock.z,1.f+footprint);
}

// Bury the base even on the downhill side, without burying the same
// fraction again on top of the height lost on a sloping patch.
inline float base(float centre, float lowest, float top, float bottom, float burial) {
    // A boulder is round below: over the downhill rim its underside stands well clear of its lowest point. On a slope it goes
    // down by that too, or daylight and a shadow of its own lie under it.
    const float height=std::max(top-bottom,.05f);
    const float rim=.24f*height*std::clamp((centre-lowest)/(.35f*height),0.f,1.f);
    return std::min(centre-top*(.21f+.26f*burial),lowest-bottom-.055f-rim);
}

} // namespace vibe::volcano::lava
