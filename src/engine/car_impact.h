#pragma once

#include <glm/geometric.hpp>
#include <glm/vec3.hpp>
#include <algorithm>
#include <array>
#include <cmath>

namespace vibe::car_impact {

// Normals point out of the vehicle towards the obstacle. Keep a broad
// bumper hit together while separating a second impact on another face.
constexpr float same_face=.60f;

struct Blow {
    glm::vec3 point,normal;
    float closing,slide;
    bool floor;
    float half_width=0;
    float floor_half_length=0;
};

struct Contacts {
    std::array<Blow,64> samples;
    unsigned count=0;

    void add(Blow hit) {
        const float length=glm::length(hit.normal);
        if (!(hit.closing>1.f && length>.001f)) return;
        hit.normal/=length;
        if (count<samples.size()) samples[count++]=hit;
        else {
            auto& least=*std::min_element(samples.begin(),samples.end(),
                [](const Blow& a,const Blow& b){return a.closing<b.closing;});
            if (hit.closing>least.closing) least=hit;
        }
    }

    // Take the strongest direction first. The remaining contacts can
    // only spend the approach velocity not already absorbed by that face.
    bool take(Blow& out,glm::vec3 right={1,0,0},glm::vec3 back={0,0,1}) {
        if (!count) return false;
        out=samples[0];
        for (unsigned i=1;i<count;++i)
            if (samples[i].closing>out.closing) out=samples[i];
        // A broadside can load both wheel arches along the car's length.
        // Use the body's axes even when the car has turned or rolled.
        const auto across=std::abs(glm::dot(out.normal,right))>.90f ? back:right;
        glm::vec3 sum(0);
        float weight=0,lo=0,hi=0,front=0,rear=0;
        unsigned kept=0;
        for (unsigned i=0;i<count;++i) {
            auto hit=samples[i];
            const float dot=glm::dot(out.normal,hit.normal);
            if (dot>same_face) {
                const auto offset=hit.point-out.point;
                // A trailing scuff cannot pull the centre of a hard
                // strike away from the loaded part of the panel.
                if (dot>.98f && hit.closing>=.6f*out.closing &&
                    std::abs(glm::dot(offset,out.normal))<.18f) {
                    sum+=offset*hit.closing;
                    weight+=hit.closing;
                    const float x=glm::dot(offset,across);
                    lo=std::min(lo,x);
                    hi=std::max(hi,x);
                    // A long ridge under the tunnel supports more than
                    // the midpoint of the reported floor contacts.
                    if (out.floor) {
                        const float z=glm::dot(offset,back);
                        front=std::min(front,z);
                        rear=std::max(rear,z);
                    }
                }
            } else {
                hit.closing-=std::max(0.f,dot)*out.closing;
                if (hit.closing>1.f) samples[kept++]=hit;
            }
        }
        count=kept;
        if (weight>0) {
            const auto offset=sum/weight;
            // Adjacent triangles can report one end more times. Keep
            // the measured endpoints even on a densely sampled arch.
            out.point+=offset+across*(.5f*(lo+hi)-glm::dot(offset,across));
            out.half_width=.5f*(hi-lo);
            if (out.floor) out.floor_half_length=.5f*(rear-front);
        }
        return true;
    }
};

// A crush pulse spans several physics steps. Track it in the car's
// frame so a turning chassis can't charge the same panel twice.
struct History {
    struct Pulse {
        glm::vec3 normal{0};
        float speed=0, left=0;
        float lo=0, hi=0;
    };
    std::array<Pulse,8> pulses{};
    void advance(float dt) {
        for (auto& p:pulses) p.left=std::max(0.f,p.left-dt);
    }
    float absorb(glm::vec3 local_normal,float speed,glm::vec3 point={0,0,0},float half_width=0) {
        // Look along the panel, ignoring penetration into it. Neighbouring
        // cage contacts can shift by a bay while the sheet folds. A strike
        // at the other wheel arch is independent even on the same side.
        const auto along=[](glm::vec3 n) { return std::abs(n.x)>std::abs(n.z) ? 2:0; };
        const float reach=std::max(0.f,half_width);
        const float x=point[along(local_normal)];
        Pulse* slot=nullptr;
        Pulse* oldest=&pulses[0];
        float best=-1.f;
        for (auto& p:pulses) {
            if (p.left<oldest->left) oldest=&p;
            if (p.left<=0) continue;
            const float similarity=glm::dot(p.normal,local_normal);
            if (similarity<=same_face) continue;
            const float site=point[along(p.normal)];
            const float gap=std::max({0.f,site-reach-p.hi,p.lo-site-reach});
            // A landing or a corner can switch axes as the car pitches.
            // Keep those contacts together until their original pulse ends.
            const bool panel=along(p.normal)==along(local_normal) &&
                std::abs(p.normal.y)<.5f && std::abs(local_normal.y)<.5f;
            if (panel && gap>.70f) continue;
            // A widening patch can cover two earlier strikes. Use the
            // larger peak already absorbed, independent of sample order.
            const float score=panel && gap==0.f ? 1.f:similarity-(panel ? gap:0.f);
            if (!slot || score>best || (score==best && p.speed>slot->speed)) {
                best=score;
                slot=&p;
            }
        }
        if (!slot) {
            *oldest={local_normal,speed,.30f,x-reach,x+reach};
            return speed;
        }
        // Follow a sliding contact without restarting its timer. Do not
        // let a faint trailing scuff join two separate heavy strikes.
        if (speed>=.6f*slot->speed && along(slot->normal)==along(local_normal)) {
            slot->lo=std::min(slot->lo,x-reach);
            slot->hi=std::max(slot->hi,x+reach);
        }
        if (speed<=slot->speed) return 0;
        const float delta=std::sqrt((speed-slot->speed)*(speed+slot->speed));
        if (delta>1.f) slot->speed=speed;
        return delta;
    }
};

// The loss of forward speed in a wall scrape includes tangential drag.
// Only motion into a supporting face can account for a missing blow.
struct Reaction {
    glm::vec3 normal{0},point{0};
    unsigned sites=0;
    float alignment=0;
    void consider(glm::vec3 outward,glm::vec3 lost_direction,glm::vec3 site) {
        const float match=glm::dot(outward,lost_direction);
        if (sites && glm::dot(normal,outward)>.999f && std::abs(match-alignment)<.001f) {
            point+=(site-point)/float(++sites);
        } else if (match>alignment) {
            normal=outward;
            alignment=match;
            point=site;
            sites=1;
        }
    }
    float closing(glm::vec3 before) const {
        return alignment>.35f ? std::max(0.f,glm::dot(before,normal)):0.f;
    }
};

// Project a cage anchor out to the skin while keeping the position
// along the wall. Low horizontal hits load the bumper below the rails.
inline glm::vec3 outline(glm::vec3 p,glm::vec3 d,float half_width,float nose,float tail) {
    if (std::abs(d.y)<.5f && p.y<1.f) p.y=std::min(p.y,.6f);
    if (std::abs(d.z)>=std::max(std::abs(d.x),std::abs(d.y)))
        p.z=d.z<0 ? std::min(p.z,nose):std::max(p.z,tail);
    else if (std::abs(d.x)>=std::abs(d.y))
        p.x=d.x<0 ? std::min(p.x,-half_width):std::max(p.x,half_width);
    return p;
}

} // namespace vibe::car_impact
