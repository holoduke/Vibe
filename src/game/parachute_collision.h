#pragma once

#include "game/collision.h"
#include "game/parachute_cloth.h"

namespace vibe::game::parachute {

struct Obstacle {
    glm::vec3 lo, hi;
    float radius = 0; // zero for a building, otherwise a vertical cylinder

    // Clip to the height interval first. A round trunk must not catch
    // a line that only crosses the corner of its surrounding box.
    bool sweep(glm::vec3 from, glm::vec3 to, float padding, glm::vec3& surface, glm::vec3& normal) const {
        float t;
        if (!collision::segment_aabb(from,to,lo-padding,hi+padding,t)) return false;
        surface = glm::mix(from,to,t);
        if (radius > 0) {
            const auto center = (lo+hi)*.5f;
            const glm::vec2 s(from.x-center.x,from.z-center.z), v(to.x-from.x,to.z-from.z);
            const float r = radius+padding;
            if (glm::dot(s+v*t,s+v*t) > r*r) {
                const float a = glm::dot(v,v), b = glm::dot(s,v);
                const float d = b*b-a*(glm::dot(s,s)-r*r);
                if (a < 1e-10f || d < 0.f) return false;
                const float enter = (-b-std::sqrt(d))/a;
                if (enter < t || enter > 1.f) return false;
                surface = glm::mix(from,to,enter);
                if (surface.y < lo.y-padding || surface.y > hi.y+padding) return false;
            }
            const glm::vec2 radial(surface.x-center.x,surface.z-center.z);
            const float length = glm::length(radial);
            const float top = hi.y+padding-surface.y, bottom = surface.y-lo.y+padding;
            if (std::min(top,bottom) < r-length) {
                normal = {0,top<bottom ? 1.f : -1.f,0};
                surface += normal*std::min(top,bottom);
            } else {
                normal = length > 1e-6f ? glm::vec3(radial.x,0,radial.y)/length : glm::vec3(1,0,0);
                surface += normal*(r-length);
            }
            return true;
        }
        float depth = 1e10f;
        for (int k = 0; k < 3; ++k) {
            const float a = surface[k]-lo[k]+padding, b = hi[k]+padding-surface[k];
            if (std::min(a,b) >= depth) continue;
            depth = std::min(a,b);
            normal = glm::vec3(0);
            normal[k] = a < b ? -1.f : 1.f;
        }
        surface += normal*depth;
        return true;
    }
};

// The walker caches the nearby static boxes and trunks. Reject them
// against the sweep of the cloth and its lines before visiting any nodes.
enum class Contact { Clear, Brush, Snag };
inline Contact collide(Flight& f, Canopy& cloth, glm::vec3& velocity, const Suspension& prev,
                       const Suspension& now, std::span<const collision::AABB> boxes,
                       std::span<const collision::AABB> rounds) {
    if (!f.active || cloth.packed || f.lines < .025f) return Contact::Clear;
    glm::vec3 lo = glm::min(prev.origin,now.origin), hi = glm::max(prev.origin,now.origin);
    for (const auto& n : cloth.node) {
        const auto a = prev.world(n.last), b = now.world(n.p);
        lo = glm::min(lo,glm::min(a,b));
        hi = glm::max(hi,glm::max(a,b));
    }
    lo -= .13f;
    hi += .13f;
    int hits = 0;
    bool snag = false;
    glm::vec3 push(0);
    using C = Canopy;
    auto visit = [&](const Obstacle& o) {
        if (snag || glm::any(glm::greaterThan(o.lo,hi)) || glm::any(glm::lessThan(o.hi,lo))) return;
        glm::vec3 point, normal;
        // A trapped inner suspension line unloads the whole wing. Use
        // attachment points on the reinforced ribs of the lower skin.
        for (int i : {12,16,20,24}) {
            const auto shoulder = now.origin + now.span*(i < 18 ? -.19f : .19f);
            for (int j : {1,5}) {
                const auto end = now.world(cloth.node[C::index(i,j,1)].p);
                if (o.sweep(shoulder,end,.025f,point,normal)) {
                    push += normal;
                    snag = true;
                    return;
                }
            }
        }
        for (auto& n : cloth.node) {
            const auto p = now.world(n.p);
            if (!o.sweep(prev.world(n.last),p,.115f,point,normal)) continue;
            // Keep the tangential motion. Moving the previous Verlet
            // position too avoids launching the cloth off the surface.
            const float depth = glm::dot(point-p,normal);
            if (depth <= 0.f) continue;
            n.last = n.p = now.local(p+normal*(depth+.002f));
            push += normal;
            if (++hits >= 40 || depth > .75f) { snag = true; return; }
        }
    };
    for (const auto group : {boxes,rounds}) {
        for (const auto& b : group) {
            if (snag) break;
            const float r = b.round ? .5f*(b.max.x-b.min.x) : 0.f;
            visit({b.min,b.max,r});
            // Tree generation gives the walker the bottom 60% of the
            // trunk, rooted half a metre below the soil. Approximate
            // the branches above it with a narrower upper crown.
            const float h = (b.max.y-b.min.y-.5f)/.6f;
            if (!b.round || h < 3.f || h < 10.f*r) continue;
            const auto base = glm::vec3((b.min.x+b.max.x)*.5f,b.min.y+.5f,(b.min.z+b.max.z)*.5f);
            const float width = std::clamp(.14f*h,.55f,2.4f);
            for (int tier = 0; tier < 2; ++tier) {
                const float w = tier ? width*.57f : width;
                visit({base+glm::vec3(-w,h*(tier ? .8f : .45f),-w),
                       base+glm::vec3(w,h*(tier ? 1.f : .8f),w),w});
            }
        }
    }
    if (!snag && !hits) return Contact::Clear;
    const auto normal = push/std::max(.001f,glm::length(push));
    velocity -= normal*std::min(0.f,glm::dot(velocity,normal))*(snag ? .8f : .24f);
    if (snag) {
        f.active = false;
        return Contact::Snag;
    }
    f.fill = std::max(.0f,f.fill-.004f);
    f.bank_rate -= .06f*glm::dot(normal,now.span);
    return Contact::Brush;
}

} // namespace vibe::game::parachute
