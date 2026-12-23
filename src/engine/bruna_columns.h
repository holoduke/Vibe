#pragma once

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include "engine/bruna_flows.h"
#include "engine/bruna_vent.h"
#include "engine/forest_stand.h"
#include "game/level.h"

namespace vibe::volcano::columns {

constexpr int shafts=7, variants=shafts+3;
constexpr float cap=4.8f, root=-1.85f, radius=.8f;
constexpr float fragment_radius=1.55f;
constexpr float cell=96.f;
inline float section_length(int variant) {
    return variant==shafts ? .17f : variant==shafts+1 ? .34f : .23f;
}

// Cooling joints run the full height. A few transverse fractures and
// missing corners interrupt them. Each face has its own sharp normal.
inline game::LevelMesh mesh(int variant,int texture) {
    game::LevelMesh m;
    const bool fallen=variant>=shafts;
    m.tex_albedo=m.tex_normal=texture;
    m.triplanar=true;
    m.uv_scale=.33f;
    m.relief=.46f;
    const auto noise=[&](int i,int j) { return stand::lattice(variant*37+i,613+j); };
    const float rust=variant==2 || variant==shafts ? 1.f : noise(71,3);
    m.tint=glm::mix(glm::vec3(.26f,.26f,.28f),glm::vec3(.43f,.29f,.22f),rust*rust);
    m.fallback=m.tint*.15f;
    const int sides=variant==1 ? 5 : variant==5 ? 7 : 6;
    const float split=1.94f+1.77f*noise(31,2);
    const float lip=cap-.08f;
    const float heights[]={root,.1f,split-.10f,split,split+.07f,lip,cap};
    using V=glm::vec3;
    V ring[7][7];
    for (int i=0;i<sides;++i) {
        const float angle=6.2831853f*(i+.43f+.14f*noise(i,1))/sides;
        const float x=std::cos(angle), z=std::sin(angle);
        const float width=.565f+.09f*noise(i,2);
        const float notch=.1f*(noise(i,3)-.5f)+.10f*x;
        const float chip=.04f+.67f*std::pow(noise(i,4),3.f);
        const float tilt=(.54f*noise(31,4)-.27f)*z+(.42f*noise(32,4)-.21f)*x;
        for (int j=0;j<7;++j) {
            const float taper=j==6 ? .91f-chip*.67f : j==3 ? .71f+.22f*noise(i,6) : 1.f;
            const float r=width*taper*(.96f+.08f*noise(i,10+j));
            const float y=j>=5 ? std::max(split+.29f,heights[j]+tilt-(j==5 ? chip : .04f*chip)) :
                          heights[j]+(j>=2 ? notch : 0.f);
            ring[j][i]={x*r+.019f*y,y,z*r+.012f*y};
        }
    }
    // A fallen piece is a short section of the same prism, resting on
    // one facet. Transform before building normals and bounds.
    const auto fragment=[variant](V v) {
        const float shear=variant==shafts+1 ? .06f : -.39f;
        return V((v.y-1.6f)*section_length(variant)+shear*v.z,-v.x,v.z+.026f*v.y);
    };
    const auto face=[&](V a,V b,V c) {
        if (fallen) { a=fragment(a); b=fragment(b); c=fragment(c); }
        const V n=glm::normalize(glm::cross(b-a,c-a));
        for (V v : {a,b,c}) {
            m.idx.push_back(uint32_t(m.verts.size()));
            m.verts.push_back({v,n,0,0});
            m.bmin=glm::min(m.bmin,v);
            m.bmax=glm::max(m.bmax,v);
        }
    };
    for (int i=0;i<sides;++i) {
        const int next=(i+1)%sides;
        for (int j=0;j<6;++j) {
            face(ring[j][i],ring[j+1][i],ring[j+1][next]);
            face(ring[j][i],ring[j+1][next],ring[j][next]);
        }
        face(ring[6][i],V(.09f,cap+.02f,.06f),ring[6][next]);
        face(ring[0][i],ring[0][next],V(0,root,0));
    }
    return m;
}

struct Column {
    glm::vec3 pos;
    float yaw, scale;
    int variant;
    bool fallen() const { return variant>=shafts; }
    float reach() const { return (fallen() ? fragment_radius : radius)*scale; }
};

// One outcrop at most in a streaming cell. Look for an exposed section of
// a thick flow. Prefer a road cut if the pass crosses that section.
template<class Emit>
inline void place(int ix,int iz,Emit emit) {
    const glm::vec2 centre=cell*(glm::vec2(ix,iz)+.5f);
    if (glm::distance(centre,glm::vec2(x,z))>2900.f) return;
    const auto pick=[&](int i,int j) { return stand::lattice(179*ix+i,119*iz+j); };
    glm::vec2 anchor{},down{};
    float best=0;
    for (int k=0;k<8;++k) {
        const auto p=centre+cell*.67f*(glm::vec2(pick(k,1),pick(k,2))-.5f);
        const float bed=cold::cover(p.x,p.y);
        if (bed<.54f) continue;
        const auto s=sample(p.x,p.y);
        if (s.weight<1 || s.road<12.f || s.height<170.f) continue;
        const glm::vec2 d(sample(p.x-6,p.y).height-sample(p.x+6,p.y).height,
                          sample(p.x,p.y-6).height-sample(p.x,p.y+6).height);
        const float slope=glm::length(d)/12.f;
        if (slope<.31f || slope>1.45f) continue;
        const bool cut=s.road<31.f;
        const auto dir=glm::normalize(d);
        // A cut exposes the uphill bank. Keep the outside of a hairpin
        // open, even where an old flow crosses underneath the road.
        if (cut && sample(p.x+6*dir.x,p.y+6*dir.y).road>=s.road) continue;
        if (!cut && pick(9,8)>.35f) continue;
        const float score=bed-.48f*std::abs(slope-.8f)+(cut ? 1.f : 0.f);
        if (score>best) { best=score; anchor=p; down=dir; }
    }
    if (best<=0.f) return;
    const glm::vec2 across(down.y,-down.x);
    const float yaw=std::atan2(down.x,down.y);
    const int half=5+int(5*pick(10,9));
    const float size=.79f+.46f*pick(11,10);
    const float breach=half*(1.55f*pick(12,11)-.775f);
    // Strips of adjoining prisms step down toward the valley. Align the
    // flat sides across the slope and stagger the next row by half a joint.
    for (int i=-half;i<=half;++i) for (int row=-1;row<=3;++row) {
        const float u=float(i)/half;
        const float end=1.f-u*u;
        const float fault=stand::vnoise(ix*17.f+.31f*i,iz*7.f+.4f*row+.3f);
        const float gap=stand::smoothstep(.0f,2.7f,std::abs(i-breach+.52f*row));
        const bool fallen=row>=2;
        if (fallen && pick(i,34+row)>(row==2 ? .66f : .31f)) continue;
        if (!fallen && row!=0 && pick(i,32+row)>.32f+.57f*end) continue;
        // Debris fans out below the breach. Small chips travel farther.
        const float along=fallen ? 1.8f+1.6f*(row-2)+4.2f*pick(i,82+row) : .90f*row;
        const float lateral=fallen ? glm::mix(float(i),breach,.32f)+3.6f*(pick(i,96+row)-.5f) :
                                     1.01f*i+.51f*row;
        const auto p=anchor+size*(lateral*across+(along+1.2f*end+1.1f*fault)*down);
        const auto s=sample(p.x,p.y);
        const float scale=fallen ? (row==2 ? .28f+.40f*pick(i,39) : .13f+.19f*pick(i,80)) :
                                  size*(.91f+.18f*pick(i,44+row));
        const float r=scale*(fallen ? fragment_radius : radius);
        if (s.weight<1 || s.road<10.f+r || cold::cover(p.x,p.y)<.39f ||
            touches_lava(p.x,p.y,r+2.f)) continue;
        if (fallen) {
            // Fragments roll onto a long side across the local slope.
            // Sample the ends and flanks separately. A circular footprint
            // would bury the whole prism on the steepest banks.
            const float dx=sample(p.x-1,p.y).height-sample(p.x+1,p.y).height;
            const float dz=sample(p.x,p.y-1).height-sample(p.x,p.y+1).height;
            const int kind=shafts+int((variants-shafts)*pick(i,91+row));
            const float length=3.f*section_length(kind);
            const float turn=std::atan2(dx,dz)+(length>.95f ? 1.25f : 4.7f)*(pick(i,88+row)-.5f);
            const float cs=std::cos(turn)*scale, sn=std::sin(turn)*scale;
            const float low=std::min({sample(p.x+cs*length,p.y-sn*length).height,
                                      sample(p.x-cs*length,p.y+sn*length).height,
                                      sample(p.x+.53f*sn,p.y+.53f*cs).height,
                                      sample(p.x-.53f*sn,p.y-.53f*cs).height});
            const float y=std::min(s.height+.04f*scale,low+.39f*scale);
            if (y<s.height-.31f*scale) continue;
            emit(Column{{p.x,y,p.y},turn,scale,kind});
            continue;
        }
        // A breached section exposes shorter stumps. End the tops where
        // they meet the slope behind them, so the band grows out of the hill.
        const float broken=pick(i,50+row);
        const float backing=sample(p.x-down.x*5.f,p.y-down.y*5.f).height;
        const float ledge=.39f+end*(.72f+3.35f*fault)*(.23f+.77f*gap);
        const float height=std::min(scale*(ledge-.55f*row+.79f*broken),backing-s.height+.38f*broken);
        const float low=std::min({sample(p.x-r,p.y).height,sample(p.x+r,p.y).height,
                                  sample(p.x,p.y-r).height,sample(p.x,p.y+r).height});
        const float y=std::min(s.height+height-scale*cap,low-scale*root-.35f);
        if (y+scale*cap<s.height+.3f) continue;
        emit(Column{{p.x,y,p.y},yaw+.21f*(pick(i,60+row)-.5f),scale,int(shafts*pick(i,70+row))});
    }
}
} // namespace vibe::volcano::columns
