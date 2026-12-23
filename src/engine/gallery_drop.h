#pragma once
#include "engine/gallery_damage.h"
#include "engine/physics_world.h"
#include <glm/gtc/quaternion.hpp>

namespace vibe::gallery_targets {

// One transient Jolt body per detached panel. The panel retains the final
// transform after sleep, including any tilt against the stand or its plinth.
struct Drop {
    uint32_t body = 0, patch = 0;
    float age = 0.f, last_y = 0.f;

    void stop(PhysicsWorld* world, Panel& panel) {
        if (world && body) world->remove_body(body);
        if (world && patch) world->remove_body(patch);
        *this = {};
        panel.sling = glm::mat4(1.f);
        panel.moving = false;
    }

    template<class Ground>
    bool step(PhysicsWorld& world, Panel& panel, int id, glm::vec3 origin, float dt, Ground ground) {
        const auto c=centre(id);
        if (!body) {
            const auto start=origin+glm::vec3(panel.pose*glm::vec4(c,1));
            const PhysicsWorld::StaticBox box{{0,0,0},half(id)};
            body=world.add_debris_compound(&box,1,start,glm::quat_cast(panel.pose),steel(id) ? 20.f : 7.f,
                                            panel.launch,panel.spin);
            if (!body) { stop(&world,panel); return false; }
            // The analytic lane floor does not always have a physics mesh.
            // Use the same temporary ground layer as broken roadside props.
            constexpr int n=16;
            constexpr float cell=.5f;
            const auto corner=glm::vec2(start.x,start.z)-glm::vec2((n-1)*cell*.5f);
            std::array<float,n*n> heights;
            for (int z=0;z<n;++z) for (int x=0;x<n;++x)
                heights[z*n+x]=ground(corner.x+cell*x,corner.y+cell*z);
            patch=world.add_ground_patch(heights.data(),n,corner,cell);
            return false;
        }
        age+=dt;
        glm::mat4 xf;
        if (!world.get_body_world_matrix(body,xf) || !std::isfinite(xf[3].x+xf[3].y+xf[3].z)) {
            stop(&world,panel);
            return false;
        }
        xf[3]-=glm::vec4(origin,0);
        panel.pose=glm::translate(xf,-c);
        panel.sling=about({c.x,2.04f,c.z},panel.swing*std::exp(-age*3.f)*std::cos(age*5.f),{1,0,0});
        const float vy=world.get_linear_velocity(body).y;
        const bool bounce=last_y< -1.35f && vy-last_y>1.3f;
        last_y=vy;
        if (!world.is_body_active(body) || age>10.f) stop(&world,panel);
        return bounce;
    }
};

} // namespace vibe::gallery_targets
