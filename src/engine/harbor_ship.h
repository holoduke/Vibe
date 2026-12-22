#pragma once
#include "engine/physics_world.h"
#include "engine/harbor_crane.h"
#include <glm/gtc/matrix_transform.hpp>
#include <array>
#include <cmath>

namespace vibe::harbor {
using glm::vec2;
using glm::vec3;
using glm::mat4;

// Marea, berth 02. Metres in the harbour frame, bow towards -Z.
// The quay top is y=0 and the undisturbed sea is 4.18 m below it.
struct Ship {
    static constexpr vec3 origin{51,0,-46};
    static constexpr float level=-4.18f;
    static constexpr float mass=1900000.f;
    static constexpr int stations=6;
    static constexpr int hull=2, gangway=3, first_line=4;
    std::array<PhysicsWorld::StaticBox,18> boxes{};
    vec3 centre{};
    mat4 body{1}, previous{1};
    uint32_t id=0;
    bool visual=false;
    PhysicsWorld::BodyHandle handle=0;
    std::array<float,stations*2> heights{};
    vec2 flow{};

    Ship() {
        // Match harbor_kit.py coaster(): a tapered bow, the deckhouse and
        // twelve stacks. Merge vertically adjacent containers in each stack.
        boxes[0]={{0,-1.4f,4},{7.55f,3.6f,32}};
        for (int j=0;j<3;++j) boxes[1+j]={{0,-1.4f,-30.f-4*j},{6.f-2*j,3.6f,2}};
        boxes[4]={{0,5.1f,28.5f},{5,2.9f,4.5f}};
        boxes[5]={{0,9.25f,27.5f},{6.3f,1.25f,4.5f}};
        for (int i=0;i<4;++i) for (int j=0;j<3;++j) {
            const float h=(2.58f+2.59f*((i+j)%2))*.5f;
            boxes[6+i*3+j]={{2.7f*i-4.05f,2.2f+h,16.f-13*j},{1.165f,h,6}};
        }
        float weight=0;
        for (const auto& b:boxes) {
            const auto s=b.half_extents;
            const float volume=s.x*s.y*s.z;
            centre+=volume*b.center;
            weight+=volume;
        }
        centre/=weight;
    }
    void release(PhysicsWorld& world) {
        if (id) world.remove_body(id);
        id=0;
        handle=0;
    }
    template<class Sample>
    void advance(PhysicsWorld& world,vec3 base,float dt,bool sample,Sample& sea,vec2 wind) {
        const vec3 berth=base+origin;
        if (!id) {
            if (!visual) body=glm::translate(mat4(1),berth);
            previous=body;
            id=world.add_debris_compound(boxes.data(),boxes.size(),vec3(body[3]),
                                         glm::normalize(glm::quat_cast(body)),mass,{},{});
            if (!id) return;
            handle=world.handle_of(id);
            sample=true;
        }
        vec3 velocity,spin;
        if (!world.body_motion_h(handle,velocity,spin)) return;
        previous=body;
        world.get_body_world_matrix_h(handle,body);
        const auto point=[&](vec3 r){ return vec3(body*glm::vec4(r,1)); };
        const vec3 com=point(centre);
        const auto speed=[&](vec3 p){ return velocity+glm::cross(spin,p-com); };
        const auto push=[&](vec3 a,vec3 p){ world.apply_impulse_at_h(handle,(dt*mass)*a,p); };

        // Static displacement balances gravity at the mass centre. Apply
        // the change in pressure at widely spaced waterplane stations.
        // Added water inertia gives a heave period of about five seconds.
        push({0,world.gravity(),0},com);
        if (sample) flow={};
        for (int i=0;i<2*stations;++i) {
            const float x=(i&1)?4.5f:-4.5f;
            const float z=(float(i/2)-2.5f)*11.f;
            const vec3 p=point({x,level,z});
            if (sample) {
                const auto water=sea(p.x,p.z);
                heights[i]=water.y;
                flow+=water.current/float(2*stations);
            }
            const float lift=1.6f*(heights[i]-p.y)-1.48f*speed(p).y;
            push({0,lift/(2*stations),0},p);
        }
        // Opposed spring lines restrain surge and yaw. Apply the resultant
        // of each pair near the hull centreline, keeping heave independent.
        const vec2 drift=.11f*flow+.00012f*wind*glm::abs(wind);
        for (float end:{-22.f,22.f}) {
            const vec3 r{0,centre.y,end};
            const vec3 p=point(r), d=berth+r-p, v=speed(p);
            push(.5f*vec3(.62f*d.x-1.1f*v.x+drift.x,0,.4f*d.z-.9f*v.z+drift.y),p);
        }
    }

    mat4 transform(vec3 base) const {
        if (!id && !visual) return mat4(1);
        auto local=body;
        local[3]-=glm::vec4(base,0);
        return glm::translate(local,-origin);
    }

    // Gangway and line meshes were authored between two endpoints. Move
    // the ship end in all three axes and leave the quay end pinned.
    static mat4 attachment(const mat4& ship,int part) {
        if (part==hull) return ship;
        vec3 eye{43.7f,2.32f,-31.5f}, post{38.8f,.10f,-31.5f};
        if (part>=first_line) {
            constexpr float eyes[]={-23.945f,-24.055f,-66.945f,-67.055f};
            constexpr float posts[]={-16,-31,-61,-76};
            eye={43.05f,2.45f,eyes[part-first_line]};
            post={39.2f,.60f,posts[part-first_line]};
        }
        const vec3 delta=vec3(ship*glm::vec4(eye,1))-eye;
        mat4 m(1);
        m[0]+=glm::vec4(delta/(eye.x-post.x),0);
        m[3]-=glm::vec4(delta*(post.x/(eye.x-post.x)),0);
        return m;
    }

    // The box rests on the ship until picked up. Ease out its deck motion
    // as the spreader lifts clear. The upper ends of the wires stay on the trolley.
    static mat4 transfer(const mat4& ship,harbor_crane::Pose pose,bool hoist) {
        const float follow=pose.travel==0.f?1.f-glm::smoothstep(0.f,1.5f,pose.lift):0.f;
        const mat4 load=glm::translate(mat4(1),vec3(pose.travel,pose.lift,0))
                      *(mat4(1)*(1.f-follow)+ship*follow);
        if (!hoist) return load;
        const vec3 hook{46.95f,10.48f,-43};
        const vec3 top{pose.travel,0,0};
        const vec3 pull=vec3(load*glm::vec4(hook,1))-hook-top;
        mat4 cable(1);
        cable[1]-=glm::vec4(pull/(18.f-hook.y),0);
        cable[3]+=glm::vec4(top+pull*(18.f/(18.f-hook.y)),0);
        return cable;
    }
};
} // namespace vibe::harbor
