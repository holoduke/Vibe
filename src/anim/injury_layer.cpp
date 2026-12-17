#include "anim/character_animator.h"

#include <algorithm>
#include <cmath>

namespace vibe::anim {
namespace {
constexpr glm::vec3 X(1,0,0), Y(0,1,0), Z(0,0,1);
constexpr float tau = 6.283185307f;
float smooth(float x) { x = std::clamp(x, 0.f, 1.f); return x*x*(3.f-2.f*x); }

// Local +Z travels towards the feet. Keep a planted hand fixed in the
// world as the root travels forward, then pick it up for the return.
struct Stroke { float back, lift; };
Stroke stroke(float phase, float stride, float contact) {
    phase -= std::floor(phase);
    if (phase < contact) return {(phase - .5f*contact)*stride, 0.f};
    const float s = (phase-contact)/(1.f-contact);
    return {(.5f-smooth(s))*contact*stride, std::sin(s*3.14159265f)};
}
}

void CharacterAnimator::injury_layer(const CharacterAnimationInput& in) {
    const auto& g = in.injury;
    const auto& rt = *set_.runtime;
    const auto& rig = rt.rig();
    const auto& sk = rt.skeleton();
    const int hips = rig[Role::Hips];
    const int thigh[2] = {rig[Role::LeftUpLeg], rig[Role::RightUpLeg]};
    const int knee[2] = {rig[Role::LeftLeg], rig[Role::RightLeg]};
    const int foot[2] = {rig[Role::LeftFoot], rig[Role::RightFoot]};
    const int arm[2] = {rig[Role::LeftArm], rig[Role::RightArm]};
    const int elbow[2] = {rig[Role::LeftForeArm], rig[Role::RightForeArm]};
    const int hand[2] = {rig[Role::LeftHand], rig[Role::RightHand]};
    if (hips < 0 || rig[Role::Spine] < 0) return;
    for (int i=0; i<2; ++i)
        if (std::min({thigh[i],knee[i],foot[i],arm[i],elbow[i],hand[i]}) < 0) return;

    auto pos = [&](int j) { return glm::vec3(model_[j][3]); };
    auto fk = [&] { rt.local_to_model(*ctx_, pose_, model_); };
    auto bend = [&](Role role, float radians, glm::vec3 axis) {
        if (rig[role] >= 0) rotate_in_model(rig[role], glm::angleAxis(radians,axis));
    };
    auto shift = [&](glm::vec3 delta) {
        const int parent = sk.parents[hips];
        pose_[hips].t += parent < 0 ? delta : glm::inverse(model_rotation(parent))*delta;
    };
    // A bridge edge or missing floor is not a step down into the valley.
    auto floor = [&](glm::vec3 p) {
        const float h = ground_at(in,p);
        return std::abs(h) < .48f ? h : 0.f;
    };

    const float weight = smooth(g.weight), down = smooth(g.low);
    const float angle = tau*g.phase;
    const float effort = smooth(glm::length(glm::vec2(in.velocity.x,in.velocity.z))/.26f);
    const float breath = std::sin(g.breath);
    const bool leg = g.site == game::WoundSite::Leg;
    const bool upper = g.site == game::WoundSite::Upper;
    const int hurt = g.side < 0.f ? 0 : 1;
    glm::vec3 planted[2]{};
    if (down < 1.f) {
        // Keep the walk's stance contacts. Take weight off the sore side,
        // shorten its recovery and let the other knee absorb the drop.
        const auto& l = g.limp();
        planted[0] = pos(foot[0]);
        planted[1] = pos(foot[1]);
        const float weak = smooth((planted[hurt].z-planted[1-hurt].z)*2.f+.5f);
        const float load = .28f + effort*(.48f*weak + .24f*std::sin(angle));
        const float dip = l.dip*(leg ? 1.15f : .76f)*load;
        const float tilt = weight*g.side*l.lean*(.52f+load);
        const float pitch = weight*(l.pitch*(.69f+.47f*load)+(upper || leg ? 0.f : .14f)+.024f*breath);
        shift(weight*glm::vec3(-g.side*(.024f+dip*.24f),-.021f-dip+.005f*breath, .031f));
        bend(Role::Hips, tilt*.39f,Z);
        bend(Role::Spine,-pitch*.65f,X);
        bend(Role::Spine1,-pitch*.35f,X);
        bend(Role::Spine2,tilt*.61f,Z);
        bend(Role::Neck,pitch*.45f,X);
        bend(Role::Head,-tilt*.52f,Z);
        fk();
        for (int i=0; i<2; ++i) {
            glm::vec3 target = planted[i];
            const float s = i ? 1.f : -1.f;
            if (i == hurt) {
                const float swing = weight*effort*(leg ? 1.f : .58f)*weak;
                target.z += l.drag*swing;
                target.x += .048f*s*swing;
                target.y += l.lift*swing;
            }
            const glm::vec3 pole(s*.16f,.1f,-1.f);
            fit_limb(thigh[i],knee[i],foot[i],target,&pole,false,.025f);
            planted[i] = pos(foot[i]);
        }
        // A free hand splints the wound. Leave grips alone for armed people.
        if (in.held == HeldItem::None && !in.hold_hands && !in.rest_hands) {
            const int i = upper ? 1-hurt : hurt;
            const glm::vec3 guard = upper ? pos(arm[hurt])+glm::vec3(-.052f*g.side,-.12f,-.135f)
                : pos(hips)+glm::vec3(g.side*(leg ? .14f : .063f),leg ? -.19f : .15f,-.185f);
            const glm::vec3 pole(i ? .8f : -.8f,-1.f,.7f);
            fit_limb(arm[i],elbow[i],hand[i],glm::mix(pos(hand[i]),guard,weight*l.reach),&pole);
            rotate_in_model(arm[1-i],glm::angleAxis((i ? -1.f : 1.f)*weight*(1.f-l.reach)*(.29f+load*.25f),Z));
            fk();
        }
        if (down <= 0.f) return;
        scratch_ = pose_;
    }

    // Build the crawl from the bind pose so a running or panic clip cannot
    // swing a limb through the floor. All targets use this rig's bone lengths.
    const auto& c = g.crawl();
    rt.rest_pose(pose_);
    fk();
    const float roll = std::sin(angle)*effort;
    const float bob = std::cos(2.f*angle)*effort;
    const float drag = c.drag*(leg ? 1.f : .76f);
    const float back = .11f + .035f*drag;
    const float hipY = floor({0,0,back}) + c.hips + .012f*bob + .008f*breath;
    const float chestY = floor({0,0,back-.48f}) + c.chest - .014f*bob + .012f*breath;
    const float incline = std::clamp((chestY-hipY)/.48f,-.58f,.58f);
    shift(glm::vec3(.033f*roll-g.side*.023f*drag,hipY,back)-pos(hips));
    bend(Role::Hips,-.25f*tau+incline,X);
    bend(Role::Hips,-.105f*roll,Y);
    bend(Role::Spine,.13f*roll,Y);
    bend(Role::Spine1,.08f*roll + g.side*.065f*drag,Z);
    bend(Role::Spine2,.14f*roll,Y);
    bend(Role::Neck,.47f-.28f*incline,X);
    bend(Role::Head,.40f+.035f*breath-.32f*incline,X);
    bend(Role::Head,.1f*roll-g.side*.09f,Y);
    fk();

    for (int i=0; i<2; ++i) {
        const float side = i ? 1.f : -1.f;
        const float phase = g.phase + .5f*i;
        const float trail = i == hurt ? drag : .04f;
        const float reach = (upper ? i==hurt : i!=hurt) ? c.reach : 1.f;
        const Stroke palm = stroke(phase,c.stride*g.build,.58f+.13f*(1.f-reach));
        const Stroke step = stroke(phase+.5f-.09f*trail,c.stride*g.build,.62f+.14f*trail);
        const float lift = effort*step.lift*(1.f-trail);
        const glm::vec3 hip = pos(thigh[i]);
        const float femur = glm::length(sk.rest_local(knee[i]));
        const float shin = glm::length(sk.rest_local(foot[i]));
        // A working knee moves underneath the pelvis, the injured knee
        // trails and skims the ground. Solve the lateral splay on its arc.
        glm::vec3 pad(hip.x+side*.1f, 0, hip.z+.16f+step.back*(1.f-trail)+.22f*trail);
        pad.y = floor(pad)+.083f+.084f*lift;
        const float dy = std::clamp(pad.y-hip.y,-.98f*femur,.98f*femur);
        const float radius = std::sqrt(std::max(.0001f,femur*femur-dy*dy));
        const float dz = std::clamp(pad.z-hip.z, .16f*radius, .975f*radius);
        const float spread = std::sqrt(std::max(.0001f,radius*radius-dz*dz));
        const glm::vec3 bendDir(side*spread,dy,dz);
        pad = hip+bendDir;
        glm::vec3 ankle(hip.x+side*(.04f+.13f*trail),0,pad.z+shin);
        ankle.y = floor(ankle)+.102f+.114f*lift;
        ankle = pad + shin*glm::normalize(ankle-pad);
        fit_limb(thigh[i],knee[i],foot[i],ankle,&bendDir,true);
        const glm::quat tucked = glm::angleAxis(-2.39f+.24f*lift,X);
        rotate_in_model(foot[i],tucked*glm::inverse(model_rotation(foot[i])));

        const float up = effort*palm.lift*(.052f+.055f*reach);
        const float low = smooth((.40f-c.chest)/.16f);
        glm::vec3 wrist(side*(c.width+.035f*palm.lift),0,
                        back-.57f-.17f*low+.14f*(1.f-reach)+palm.back*reach);
        wrist.y = floor(wrist)+.067f+up;
        const glm::vec3 pole(side*(.55f+low),-.64f*low,.96f-low*.59f);
        fit_limb(arm[i],elbow[i],hand[i],wrist,&pole,true,.03f);
        // Roll the elbow out when the forearm contacts a rising surface.
        const glm::vec3 joint = pos(elbow[i]);
        if (joint.y < floor(joint)+.054f) {
            const glm::vec3 out(side,0.f,.30f);
            fit_limb(arm[i],elbow[i],hand[i],wrist,&out,true,.03f);
        }
        const auto& h = set_.hand[i];
        const glm::vec3 rest = h.ok ? h.a0 : X*side;
        const glm::vec3 fingers = glm::normalize(glm::vec3(side*.12f,-.12f+up,-1.f));
        const glm::quat palmDown = quat_from_to(rest,fingers);
        rotate_in_model(hand[i],palmDown*glm::inverse(model_rotation(hand[i])));
    }
    fk();
    if (down >= 1.f) return;

    // Fold down through the knees, then transfer weight to the hands.
    // Blend in joint space so neither bones nor clothing stretch.
    for (size_t j=0; j<pose_.size(); ++j) {
        pose_[j].r = glm::slerp(scratch_[j].r,pose_[j].r,down);
        pose_[j].t = glm::mix(scratch_[j].t,pose_[j].t,down);
    }
    fk();
    for (int i=0; i<2; ++i) {
        const glm::vec3 front(i ? .15f : -.15f,.0f,-1.f);
        const float release = smooth((down-.28f)/.72f);
        glm::vec3 target = glm::mix(planted[i],pos(foot[i]),release);
        target.y = std::max(target.y,floor(target)+.09f);
        const glm::vec3 pole = glm::mix(front,pos(knee[i])-pos(thigh[i]),release);
        fit_limb(thigh[i],knee[i],foot[i],target,&pole);
    }
}
} // namespace vibe::anim
