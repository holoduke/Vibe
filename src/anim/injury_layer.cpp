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
    // Keep the planted velocity at both ends of the return. The toe and
    // palm clear the floor with zero vertical speed at liftoff and landing.
    const float arch=std::sin(s*3.14159265f);
    return {(phase-.5f*contact-smooth(s))*stride, arch*arch};
}
}

// Borrow the planted feet and stride of the regular locomotion pose.
// Twist away, duck or open a hand to balance, then relax into the walk.
void CharacterAnimator::traffic_layer(const CharacterAnimationInput& in) {
    const auto& rig=set_.runtime->rig();
    auto fk=[&] { set_.runtime->local_to_model(*ctx_,pose_,model_); };
    const auto& p=in.traffic;
    const float w=smooth(p.weight), side=p.side*w;
    struct Gesture { float turn, roll, pitch, guard, reach; };
    static constexpr Gesture gestures[]={
        {.23f,.16f,.12f,.29f,.22f}, {.39f,.20f,.22f,.13f,.42f},
        {.30f,.11f,.30f,.36f,.18f}, {.14f,.22f,.08f,.18f,.28f},
        {.44f,.14f,.15f,.31f,.29f}, {.27f,.25f,.19f,.15f,.36f}
    };
    const auto& g=gestures[p.style%6];
    auto bend=[&](Role role,float angle,glm::vec3 axis) {
        if (rig[role]>=0) rotate_in_model(rig[role],glm::angleAxis(angle,axis));
    };
    // At walking speed the hips are carried away first. The shoulders lag,
    // then pass the hips as the first recovery step catches the weight.
    const float t=p.time;
    const float load=p.struck ? w*std::clamp(glm::length(p.impulse)/3.f,0.f,1.f) : 0.f;
    const float catch_up=smooth((t-.085f)/.17f);
    const float recoil=load*(1.f-1.68f*catch_up)*(1.f-smooth((t-.27f)/.24f));
    const glm::vec2 right(std::cos(in.facing_yaw),std::sin(in.facing_yaw));
    const glm::vec2 push=p.impulse/std::max(.01f,glm::length(p.impulse));
    const float across=glm::dot(push,right), ahead=glm::dot(push,glm::vec2(right.y,-right.x));
    // Compress onto the outside leg before pushing across the lane.
    // Keep both animated ankle positions and orientations through the dip.
    const bool avoiding=!p.struck && p.prepare>0;
    const float plant=avoiding ? w*(1.f-smooth((t-p.prepare)/.19f)) : 0.f;
    const float launch=avoiding ? w*smooth((t-p.prepare)/.13f)*(1.f-smooth((t-p.prepare-.14f)/.28f)) : 0.f;
    const float lean=p.side*glm::dot(right,glm::vec2(p.danger.y,-p.danger.x));
    if (plant>.001f && in.grounded && in.injury.weight<=0.f) {
        const auto& sk=set_.runtime->skeleton();
        const int hips=rig[Role::Hips];
        const int thighs[]={rig[Role::LeftUpLeg],rig[Role::RightUpLeg]};
        const int knees[]={rig[Role::LeftLeg],rig[Role::RightLeg]};
        const int feet[]={rig[Role::LeftFoot],rig[Role::RightFoot]};
        if (std::min({hips,thighs[0],thighs[1],knees[0],knees[1],feet[0],feet[1]})>=0) {
            const glm::vec3 ankles[]={glm::vec3(model_[feet[0]][3]),glm::vec3(model_[feet[1]][3])};
            const glm::quat rotations[]={model_rotation(feet[0]),model_rotation(feet[1])};
            const auto shift=plant*glm::vec3(-.042f*lean,-.068f-.032f*p.urgency,.021f);
            const int parent=sk.parents[hips];
            pose_[hips].t+=parent<0 ? shift : glm::inverse(model_rotation(parent))*shift;
            fk();
            for (int i=0;i<2;++i) {
                const glm::vec3 pole(i ? .15f:-.15f,.03f,-1.f);
                fit_limb(thighs[i],knees[i],feet[i],ankles[i],&pole);
                rotate_in_model(feet[i],rotations[i]*glm::inverse(model_rotation(feet[i])));
            }
            fk();
        }
    }
    bend(Role::Spine,side*g.roll+.20f*across*recoil+lean*(.10f*plant-.11f*launch),Z);
    bend(Role::Spine1,-w*(p.struck ? g.pitch-.22f:g.pitch)+.23f*ahead*recoil-.13f*plant-.07f*launch,X);
    bend(Role::Spine2,side*g.turn*(1.f-.4f*load*(1.f-catch_up)),Y);
    bend(Role::Neck,-side*(g.turn+.22f)+.16f*side*launch,Y);
    bend(Role::Head,-w*.10f-.11f*load*catch_up,X);
    fk();
    if (in.held!=HeldItem::None || in.hold_hands || in.rest_hands) return;
    for (int i=0;i<2;++i) {
        const float sign=i ? 1.f:-1.f;
        const int arm=rig[i ? Role::RightArm:Role::LeftArm];
        const int elbow=rig[i ? Role::RightForeArm:Role::LeftForeArm];
        const int hand=rig[i ? Role::RightHand:Role::LeftHand];
        if (arm<0 || elbow<0 || hand<0) continue;
        const bool guard=sign==p.side;
        glm::vec3 goal=glm::vec3(model_[arm][3])+(guard
            ? glm::vec3(sign*.09f,g.guard-.25f,-.33f)
            : glm::vec3(sign*g.reach,-.27f,p.struck ? .06f:-.13f));
        if (avoiding) {
            // Forearm up on the side of the car, other arm swings wide as
            // the takeoff leg unloads, then both return to the running pose.
            const float shield=plant+.62f*launch;
            if (guard) goal+=glm::vec3(-sign*.09f,.18f,-.08f)*shield;
            else goal+=glm::vec3(sign*.16f,.12f,.25f)*launch;
        }
        if (p.struck) {
            const float open=load*smooth((t-.035f)/.14f)*(1.f-smooth((t-.23f)/.32f));
            goal+=open*(guard ? glm::vec3(-sign*.08f,.095f,-.06f)
                              : glm::vec3(sign*.12f,.18f,-.16f));
        }
        const glm::vec3 pole(sign*.75f,-.72f,.52f);
        fit_limb(arm,elbow,hand,glm::mix(glm::vec3(model_[hand][3]),goal,w*(guard ? .89f:.69f)),&pole,false,.02f);
    }
    fk();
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

    const bool rising=g.rise.active();
    const float weight=rising && g.rise.limp==0 ? 0.f : smooth(g.weight);
    const float down=rising ? 0.f : smooth(g.low);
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
        if (down <= 0.f && !rising) return;
        scratch_ = pose_;
    }

    // Build the crawl from the bind pose so a running or panic clip cannot
    // swing a limb through the floor. All targets use this rig's bone lengths.
    if (rising) {
        // Three starts. Face up: sit into a rear hand plant. Face down:
        // push on both palms and draw one foot forward. On a side: post
        // on one arm, turn onto a knee and counterbalance with the other.
        const auto& rise=g.rise;
        const float u=rise.progress();
        const bool back=rise.landing==game::Landing::Back;
        const bool sideOn=rise.landing==game::Landing::Side;
        const bool sore=rise.outcome==game::FallOutcome::Limp;
        const bool cautious=rise.outcome==game::FallOutcome::Brace;
        auto ramp=[&](float a,float b) { return smooth((u-a)/(b-a)); };
        const float post=ramp(.12f,.40f);
        const float plant=ramp(back?.29f:.23f,.51f);
        const float lift=ramp(.43f,sore?.86f:.79f);
        const float finish=ramp(.71f,1.f);
        const float check=sore ? ramp(.67f,.77f)*(1.f-ramp(.78f,.94f)) : 0.f;
        const float support=g.side*(sore?.095f:.058f);
        const float turn=g.side*(sideOn?.52f:back?.32f:.12f)*(1.f-lift);
        const float startY=back?.15f:sideOn?.21f:.25f;
        const float level=startY+(.405f-startY)*post+.45f*lift-.085f*check;
        const float lean=(back?.69f:sideOn?-.59f:-1.43f)*(1.f-post) -
                         (.76f*post+.18f*plant)*(1.f-lift) - .16f*lift;
        const float width=.23f+.022f*float(g.style&3);
        rt.rest_pose(pose_);
        fk();
        const glm::vec3 pelvis(-support*(plant+.45f*check),level+.008f*breath,
                               (back?.22f:.09f)*(1.f-lift));
        shift(pelvis-pos(hips));
        bend(Role::Hips,lean,X);
        bend(Role::Hips,turn*.56f,Y);
        bend(Role::Spine,turn*.44f,Y);
        bend(Role::Spine1,g.side*((sideOn?.39f:.09f)*(1.f-plant)+.12f*check),Z);
        bend(Role::Spine2,-.12f*(1.f-lift),X);
        bend(Role::Neck,-lean*.39f,X);
        bend(Role::Head,-lean*.27f-.18f*check,X);
        bend(Role::Head,-turn*.62f,Y);
        fk();
        for (int i=0;i<2;++i) {
            const bool lead=i!=hurt;
            const float s=i ? 1.f:-1.f;
            const float step=lead ? plant : ramp(.48f,sore?.82f:.76f);
            const float startZ=back ? (lead?-.36f:-.55f) : (lead?.55f:.64f);
            glm::vec3 sole(s*(.19f-.062f*step),0,glm::mix(startZ,lead?-.145f:.115f,step));
            sole.y=floor(sole)+.096f+.095f*std::sin(step*.5f*tau);
            const glm::vec3 pole(s*(.35f+.62f*(1.f-step)),back?.47f:.03f*(1.f-step),-1.f);
            fit_limb(thigh[i],knee[i],foot[i],sole,&pole,true,.025f);
            const float tuck=back ? 0.f : (1.f-step)*-2.22f;
            rotate_in_model(foot[i],glm::angleAxis(tuck,X)*glm::inverse(model_rotation(foot[i])));

            const bool push=lead || (!sideOn && !back);
            const float release=push ? ramp(lead?.34f:.28f,lead?.62f:.49f) : 1.f;
            glm::vec3 palm(s*width,0,back?.38f:sideOn?-.12f:-.47f);
            palm.y=floor(palm)+.068f;
            const bool clutch=(sore && !lead) || (cautious && lead);
            const glm::vec3 balance=pos(arm[i])+glm::vec3(s*(.28f+.14f*plant),-.18f,-.33f);
            const glm::vec3 brace=glm::mix(pos(knee[i]),pos(thigh[i]),.31f)+glm::vec3(s*.056f,.062f,-.088f);
            const glm::vec3 target=glm::mix(palm,clutch ? brace : balance,release);
            const glm::vec3 out(s*.94f,-.25f,.76f);
            fit_limb(arm[i],elbow[i],hand[i],target,&out,true,.024f);
            const auto& h=set_.hand[i];
            const auto palmDown=quat_from_to(h.ok ? h.a0:X*s,glm::normalize(glm::vec3(s*.16f,-.11f,-1.f)));
            rotate_in_model(hand[i],palmDown*glm::inverse(model_rotation(hand[i])));
        }
        fk();
        // Blend rotations down each chain. Linear skin-matrix blending
        // collapses elbows on a half turn and shortens the supporting arm.
        const float engage=ramp(0.f,back?.34f:.28f);
        if (engage<1 && in.landing && in.landing->rotation.size()>=pose_.size()) {
            const int parent=sk.parents[hips];
            const glm::quat toLocal=parent<0 ? glm::quat(1,0,0,0) : glm::inverse(model_rotation(parent));
            shift((in.landing->hip-pos(hips))*(1.f-engage));
            for (size_t j=0;j<pose_.size();++j) {
                if (int(j)!=hips && sk.parents[j]<0) continue;
                auto from=in.landing->rotation[j];
                if (int(j)==hips) from=toLocal*from;
                pose_[j].r=glm::slerp(from,pose_[j].r,engage);
            }
        }
        if (finish>0) for (size_t j=0;j<pose_.size();++j) {
            pose_[j].r=glm::slerp(pose_[j].r,scratch_[j].r,finish);
            pose_[j].t=glm::mix(pose_[j].t,scratch_[j].t,finish);
        }
        fk();
        return;
    }

    const auto& c = g.crawl();
    rt.rest_pose(pose_);
    fk();
    // The sound, travel speed and push through the shoulders follow the
    // leading hand. A paired pull has one surge per stride instead of two.
    const float cycle = c.single_pull() ? angle : 2.f*angle;
    const float roll = -g.side*std::sin(angle)*effort;
    const float load = std::sin(cycle-.45f)*effort;
    const float bob = std::cos(cycle)*effort;
    const float low = smooth((.40f-c.chest)/.16f);
    const float bank = g.side*c.bank*(.65f+.35f*load);
    const float drag = c.drag*(leg ? 1.f : .76f);
    const float back = .11f + .035f*drag;
    const float hipY = floor({0,0,back}) + c.hips + c.push*bob + .008f*breath;
    const float chestY = floor({0,0,back-.48f}) + c.chest + c.push*load + .012f*breath;
    const float incline = std::clamp((chestY-hipY)/.48f,-.58f,.58f);
    shift(glm::vec3(c.sway*roll-.22f*bank,hipY,back-c.push*load)-pos(hips));
    bend(Role::Hips,-.25f*tau+incline,X);
    bend(Role::Hips,-2.3f*c.sway*roll,Y);
    bend(Role::Hips,bank,Z);
    bend(Role::Spine,2.7f*c.sway*roll,Y);
    bend(Role::Spine1,.08f*roll-.48f*bank,Z);
    bend(Role::Spine2,(.09f+.12f*low)*roll,Y);
    bend(Role::Neck,.47f-.28f*incline,X);
    bend(Role::Head,.40f+.035f*breath-.32f*incline+.092f*load,X);
    bend(Role::Head,.1f*roll-g.side*.09f+.045f*std::sin(g.breath*.6f),Y);
    fk();

    for (int i=0; i<2; ++i) {
        const float side = i ? 1.f : -1.f;
        const float phase = g.phase - (i==hurt ? c.lag : 0.f);
        const float trail = i == hurt ? drag : .04f;
        const float reach = upper && i==hurt ? std::min(c.reach,.54f) :
                            !upper && i!=hurt ? c.reach : 1.f;
        const Stroke palm = stroke(phase,c.stride*g.build,c.plant+.13f*(1.f-reach));
        // The knees alternate even when both elbows pull together.
        const float knee_phase=g.phase-(i==hurt ? .5f : 0.f)+c.knee-.09f*trail;
        const Stroke step = stroke(knee_phase,c.stride*g.build,.62f+.14f*trail);
        const float lift = effort*step.lift*(1.f-trail);
        const glm::vec3 hip = pos(thigh[i]);
        const float femur = glm::length(sk.rest_local(knee[i]));
        const float shin = glm::length(sk.rest_local(foot[i]));
        // A working knee moves underneath the pelvis, the injured knee
        // trails and skims the ground. Solve the lateral splay on its arc.
        glm::vec3 pad(hip.x+side*.1f, 0, hip.z+.14f+.065f*low+step.back*(1.f-trail)+.24f*trail);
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

        // A low pull slides the forearm forward. A higher crawl clears
        // the whole palm. Keep the bracing hand low on the paired return.
        const float brace = c.single_pull() && i==hurt ? .38f : 1.f;
        const float up = effort*palm.lift*(.052f+.055f*reach)*(1.f-.68f*low)*brace;
        glm::vec3 wrist(side*(c.width+(.034f+.04f*low)*palm.lift*effort)-.13f*bank,0,
                        back-.57f-.17f*low+.20f*(1.f-reach)+palm.back*reach);
        const float support=floor(wrist);
        wrist.y = support+.048f+up;
        const glm::vec3 pole(side*(.55f+low),-.72f*low,.96f-low*.59f);
        fit_limb(arm[i],elbow[i],hand[i],wrist,&pole,true,.03f);
        // Roll the elbow out when the forearm contacts a rising surface.
        const glm::vec3 joint = pos(elbow[i]);
        if (joint.y < floor(joint)+.054f) {
            const glm::vec3 out(side,0.f,.30f);
            fit_limb(arm[i],elbow[i],hand[i],wrist,&out,true,.03f);
        }
        const auto& h = set_.hand[i];
        // Aiming the fingers alone leaves the wrist free to roll onto its
        // edge. Align the palm as well, using a hand-sized patch of ground.
        const auto slope=[&](glm::vec3 axis) {
            return std::clamp((floor(wrist+.16f*axis)-support)/.16f,-.45f,.45f);
        };
        const float slope_x=in.lod<2 ? slope(X) : 0.f;
        const float slope_z=in.lod<2 ? slope(Z) : 0.f;
        const float spread_fingers=side*(.10f+.12f*low);
        const glm::vec3 fingers=glm::normalize(glm::vec3(spread_fingers,
            slope_x*spread_fingers-slope_z-.15f+up,-1.f));
        glm::quat palmDown;
        if (h.ok) {
            const glm::vec3 normal(slope_x,-1.f,slope_z);
            const auto palm=glm::normalize(normal-fingers*glm::dot(fingers,normal));
            const glm::mat3 target(fingers,palm,glm::cross(fingers,palm));
            palmDown=glm::quat_cast(target*glm::transpose(glm::mat3(h.a0,h.n0,h.b0)));
        } else palmDown=quat_from_to(X*side,fingers);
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
