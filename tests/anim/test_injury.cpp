#include <catch2/catch_test_macros.hpp>

#include "anim/character_animator.h"
#include "anim/fall_reaction.h"
#include "anim/vehicle_impact.h"
#include "game/npc_injury.h"
#include "fixtures.h"

using namespace vibe;
using namespace vibe::anim;

TEST_CASE("the exact contact and posture determine the fall before ragdoll", "[anim][injury][fall]") {
    using Z = bodyhit::Zone;
    using G = reaction::Group;
    bool reached[reaction::count]{};
    for (uint32_t id=1; id<=150; ++id) {
        auto check = [&](Z zone,G group,float dir=-1.f,float speed=0.f,bool seated=false,bool low=false) {
            const bodyhit::Site site{zone,id%2==0};
            const auto select = [&](bodyhit::Site s) {
                return reaction::choose(s,0.f,dir,speed,seated,low,id);
            };
            const int n=select(site);
            REQUIRE(n==select(bodyhit::Site::decode(site.wire())));
            REQUIRE(n/3==int(group));
            reached[n]=true;
        };
        check(Z::Head,G::Head);
        check(Z::Chest,G::Chest);
        check(Z::Chest,G::Back,1);
        check(Z::Chest,G::Flank,0);
        check(Z::Abdomen,G::Belly);
        check(Z::LeftArm,G::Shoulder);
        check(Z::RightHand,G::Hand);
        check(Z::RightThigh,G::Thigh);
        check(Z::RightShin,G::Shin);
        check(Z::LeftFoot,G::Shin);
        const int foot=reaction::choose({Z::RightFoot},0.f,-1.f,0.f,false,false,id);
        CHECK(foot%3!=2);
        check(Z::Chest,G::Run,-1,4);
        check(Z::Chest,G::Seat,-1,0,true);
        check(Z::Chest,G::Low,-1,0,false,true);
    }
    for (int i=0;i<reaction::count;++i) {
        CAPTURE(i);
        CHECK(reached[i]);
        const auto& take=reaction::takes[i];
        CHECK(reaction::duration(take,440)!=reaction::duration(take,441));
    }
}

TEST_CASE("each fall has distinct skeletal motion and keeps the rig lengths on both sides", "[anim][injury][fall]") {
    fx::SetFixture f;
    const auto& rig=f.set.runtime->rig();
    const auto& sk=f.set.runtime->skeleton();
    std::vector<std::array<glm::vec3,4>> poses;
    for (int i=0;i<reaction::count;++i) for (float side:{-1.f,1.f}) {
        const auto& take=reaction::takes[i];
        CAPTURE(take.name,side);
        CharacterAnimator a(f.set);
        CharacterAnimationInput in;
        in.dt=1.f/60.f; in.held=HeldItem::None; in.aiming=false;
        for (int frame=0;frame<8;++frame) a.update(in);
        in.fall_take=i;
        in.fall_side=side;
        const int steps=int(std::ceil(take.seconds/in.dt));
        float stretch=0, jump=0;
        std::vector<glm::vec3> prev;
        for (const auto& m:a.model()) prev.emplace_back(m[3]);
        for (int frame=0;frame<=steps;++frame) {
            in.fall_phase=float(frame)/steps;
            a.update(in);
            const auto m=a.model();
            for (int j=1;j<sk.size();++j) {
                const int parent=sk.parents[j];
                if (parent<0 || j==rig[Role::Hips]) continue;
                const glm::vec3 p(m[j][3]);
                const float length=glm::distance(p,glm::vec3(m[parent][3]));
                stretch=std::max(stretch,std::abs(length-glm::length(sk.rest_local(j))));
                jump=std::max(jump,glm::distance(prev[j],p));
                prev[j]=p;
            }
        }
        REQUIRE(a.debug().invalid_poses==0);
        CHECK(stretch<.001f);
        CHECK(jump<.2f);
        if (side<0) continue;
        std::array<glm::vec3,4> sample{};
        int k=0;
        for (Role r:{Role::Head,Role::RightHand,Role::LeftHand,Role::RightLeg})
            sample[k++]=glm::vec3(a.model()[rig[r]][3]);
        for (const auto& other:poses) {
            float delta=0;
            for (int j=0;j<4;++j) delta+=glm::distance(sample[j],other[j]);
            CHECK(delta>.015f);
        }
        poses.push_back(sample);
    }
}

TEST_CASE("A knockdown waits for firm ground and a clear road, then recovers without adding gunshot wounds","[injury][pedestrian][getup]") {
    using namespace vibe::game;
    for (unsigned id=0;id<60;++id) {
        auto soft=Fall::begin(id,4.f);
        auto bruised=Fall::begin(id,5.5f);
        auto sore=Fall::begin(id,7.2f);
        CHECK(soft.outcome()==FallOutcome::Walk);
        CHECK(bruised.outcome()==FallOutcome::Brace);
        CHECK(sore.outcome()==FallOutcome::Limp);
        CHECK(Fall::begin(id,12.f).outcome()==FallOutcome::Aid);
        CHECK_FALSE(soft.sample(.05f,.3f,-8.f,8.f,false,true));
        CHECK(soft.outcome()==FallOutcome::Aid);
        CHECK_FALSE(soft.motion(Landing::Side).active());
        for (int i=0;i<80;i++) {
            CHECK_FALSE(sore.sample(.05f,2.f,0,0,false,true));
            CHECK_FALSE(sore.sample(.05f,2.f,0,0,true,false));
            CHECK_FALSE(sore.sample(.05f,2.f,0,1.3f,true,true));
            CHECK_FALSE(soft.sample(.05f,2.f,0,0,true,true));
        }
        bool up=false;
        for (int i=0;i<60;i++) up=sore.sample(.05f,4.f,0,0,true,true);
        REQUIRE(up);
        NpcInjury injury;
        injury.stand(id,4,sore,Landing::Back,-1);
        CHECK(injury.person(id,4));
        CHECK_FALSE(injury.person(id,3));
        CHECK(injury.hits==0);
        CHECK(injury.gait.rise.active());
        injury.tick(injury.gait.rise.duration+.1f);
        CHECK(injury.gait.low==0.f);
        CHECK(injury.gait.pace()<1.6f);
        injury.tick(24.f);
        CHECK_FALSE(injury.active());
        injury.stand(id,4,bruised,Landing::Front,1);
        injury.tick(injury.gait.rise.duration+.01f);
        CHECK_FALSE(injury.active());
        injury.stand(id,4,sore,Landing::Side,1);
        CHECK_FALSE(injury.fatal(injury.identity,false));
        CHECK(injury.hits==1);
        CHECK_FALSE(injury.gait.rise.active());
        bruised.sample(.05f,1.f,0,14.f,true,true);
        CHECK(bruised.outcome()==FallOutcome::Aid);
    }
}

TEST_CASE("A late observer catches up without replaying the stand or resetting the stepping foot","[anim][pedestrian][getup]") {
    const auto fall=game::Fall::begin(17,7.2f);
    auto cue=fall.cue(game::Landing::Back,-1,38);
    const auto rise=cue.motion();
    game::NpcInjury observer;
    cue.elapsed=.48f*rise.duration;
    observer.follow(4,7,cue);
    CHECK(std::abs(observer.gait.rise.progress()-.48f)<.001f);
    CHECK(observer.gait.side==-1.f);
    CHECK(observer.gait.rise.landing==game::Landing::Back);
    const float start=observer.gait.rise.time;
    cue.elapsed=0;
    observer.follow(4,7,cue);
    CHECK(observer.gait.rise.time==start);
    cue.elapsed=rise.duration+1;
    observer.follow(4,7,cue);
    REQUIRE_FALSE(observer.gait.rise.active());
    CHECK(observer.gait.low==0);
    observer.travel(0,0,.1f);
    observer.travel(.12f,0,.1f);
    const float phase=observer.gait.phase;
    REQUIRE(phase>0);
    observer.follow(4,7,cue);
    CHECK(observer.gait.phase==phase);
    game::NpcInjury late;
    cue.elapsed=rise.duration+rise.limp-.825f;
    late.follow(4,7,cue);
    CHECK_FALSE(late.gait.rise.active());
    CHECK(late.gait.style==observer.gait.style);
    CHECK(late.gait.side==observer.gait.side);
    CHECK(std::abs(late.gait.weight-.5f)<.001f);
    late.tick(.83f);
    CHECK_FALSE(late.active());
    cue.serial++;
    cue.elapsed=.1f;
    observer.follow(4,7,cue);
    CHECK(observer.gait.rise.active());
    CHECK(observer.gait.phase==0.f);
}

TEST_CASE("A get-up starts from the actual landed skeleton and ends on the walking rig","[anim][pedestrian][getup]") {
    fx::SetFixture f;
    const auto& rig=f.set.runtime->rig();
    const auto& sk=f.set.runtime->skeleton();
    CharacterAnimator a(f.set);
    CharacterAnimationInput in;
    in.held=HeldItem::None;
    in.dt=1.f/60.f;
    in.grounded=true;
    in.injury.low=in.injury.weight=1;
    in.injury.style=4;
    a.update(in);
    game::LandingPose landed;
    const auto previous=a.model();
    std::vector<glm::vec3> position;
    for (size_t j=0;j<previous.size();++j) {
        const int parent=sk.parents[j];
        const glm::mat3 rotation(previous[j]);
        const bool hip=int(j)==rig[Role::Hips];
        landed.rotation.push_back(glm::quat_cast(parent<0 || hip ? rotation :
                                  glm::transpose(glm::mat3(previous[parent]))*rotation));
        position.emplace_back(previous[j][3]);
        if (hip) landed.hip=position.back();
    }
    game::NpcInjury injury;
    injury.stand(1,3,game::Fall::begin(1,4.f),game::Landing::Front,1);
    in.landing=&landed;
    for (int i=0;i<140;i++) {
        CAPTURE(i);
        in.injury=injury.gait;
        a.update(in);
        REQUIRE(a.debug().invalid_poses==0);
        const auto model=a.model();
        for (auto role : {Role::Hips,Role::Head,Role::LeftHand,Role::RightFoot}) {
            const int j=rig[role];
            const auto p=glm::vec3(model[j][3]);
            CAPTURE(j);
            CHECK(glm::distance(p,position[j])<(i==0 ? .003f:.16f));
            position[j]=p;
        }
        injury.tick(in.dt);
    }
    CHECK_FALSE(injury.active());
    CHECK(position[rig[Role::Hips]].y>.7f);
}

TEST_CASE("Game rig stands from either side with intact limbs, ground support and a gradual transfer of weight","[anim][pedestrian][injury][asset][getup]") {
    AnimationSet set;
    std::string why;
    if (!set.load((std::string(VIBE_SOURCE_DIR) + "/assets/character/soldier.qanim").c_str(), &why)) {
        SKIP("Game rig unavailable: " << why);
    }
    const auto& rig=set.runtime->rig();
    const auto& sk=set.runtime->skeleton();
    for (auto face : {game::Landing::Front, game::Landing::Side, game::Landing::Back})
    for (float side : {-1.f,1.f}) for (float speed : {4.f,5.5f,7.2f}) {
        CharacterAnimator a(set);
        CharacterAnimationInput in;
        in.held=HeldItem::None;
        in.dt=1.f/60.f;
        in.grounded=true;
        float slope=side*.09f;
        in.ground_height=[](void* u,float,float z) { return z * *static_cast<float*>(u); };
        in.ground_user=&slope;
        game::NpcInjury injury;
        injury.stand(2,7,game::Fall::begin(3,speed),face,side);
        const float duration=injury.gait.rise.duration;
        glm::vec3 previous{};
        auto point=[&](Role r) { return glm::vec3(a.model()[rig[r]][3]); };
        float lowest=10.f, contact=10.f, worstStep=0;
        int worst=0;
        for (int frame=0;frame<=100;++frame) {
            CAPTURE(int(face),side,speed,frame);
            in.injury=injury.gait;
            a.update(in);
            REQUIRE(a.debug().invalid_poses==0);
            const auto hip=point(Role::Hips);
            if (frame==0) CHECK(hip.y<.35f);
            if (frame==100) CHECK(hip.y>.68f);
            if (frame) worstStep=std::max(worstStep,glm::distance(hip,previous));
            previous=hip;
            for (Role r : {Role::LeftFoot,Role::RightFoot,Role::LeftHand,Role::RightHand,
                           Role::LeftLeg,Role::RightLeg,Role::LeftForeArm,Role::RightForeArm}) {
                const int j=rig[r];
                const float length=glm::distance(point(r),glm::vec3(a.model()[sk.parents[j]][3]));
                REQUIRE(std::abs(length-glm::length(sk.rest_local(j)))<.003f);
                const float clearance=point(r).y-slope*point(r).z;
                if (clearance<lowest) { lowest=clearance; worst=int(r); }
                if (frame<45 && (r==Role::LeftHand || r==Role::RightHand)) contact=std::min(contact,clearance);
            }
            injury.tick(duration*.01f);
        }
        CAPTURE(int(face),side,speed,worst);
        CHECK(lowest>-.025f);
        CHECK(contact<.15f);
        CHECK(worstStep<.075f);
    }
}

TEST_CASE("Injured locomotion follows distance, recovers in stages and belongs to one identity", "[anim][injury]") {
    game::NpcInjury a;
    unsigned styles = 0;
    for (unsigned id=1; id<128; ++id) {
        REQUIRE_FALSE(a.fatal((id<<8)|19, false, .49f, -.16f));
        CHECK(a.gait.side == -1.f);
        CHECK(a.gait.site == game::WoundSite::Leg);
        CHECK(a.gait.low == 0.f);
        styles |= 1u << a.gait.style;
    }
    CHECK(styles == 255);
    a.tick(1.f);
    CHECK(a.gait.pace() < 1.75f);
    CHECK_FALSE(a.fatal(a.identity, false));
    a.tick(1.f);
    CHECK(a.gait.low == 1.f);
    CHECK(a.gait.pace() < .9f);
    a.travel(0,0,.1f);
    const float phase = a.gait.phase;
    a.travel(0,0,.1f);
    CHECK(a.gait.phase == phase);
    a.travel(.1f,0,.1f);
    CHECK(a.gait.phase != phase);
    a.tick(14.5f);
    CHECK(a.gait.low == 0.f);
    CHECK(a.gait.weight == 1.f);
    a.tick(3.f);
    CHECK(a.hits == 0);
    CHECK(a.gait.weight == 0.f);
}

TEST_CASE("Crawl choices survive different frame rates and an arm injury does not force one crawl","[anim][injury]") {
    using Voice=game::NpcInjury::CrawlVoice;
    constexpr bodyhit::Site arm{bodyhit::Zone::LeftArm};
    unsigned seen=0;
    for (unsigned id=1; id<128; ++id) {
        game::NpcInjury a;
        const unsigned who=(id<<8)|22;
        REQUIRE_FALSE(a.fatal(who,false,1.f,0.f,arm));
        CHECK(a.gait.style==5);
        const auto choice=a.gait.crawl_style;
        REQUIRE(choice<8);
        seen|=1u<<choice;
        a.tick(3.f);
        a.travel(0,0,.1f);
        CHECK(a.crawl_voice()==Voice::None);
        REQUIRE_FALSE(a.fatal(who,false,1.f,0.f,arm));
        CHECK(a.gait.crawl_style==choice);
    }
    CHECK(seen==255);
    for (int fps:{30,60,120}) for (bool moving:{true,false}) {
        game::NpcInjury a;
        for (int i=0;i<2;++i) REQUIRE_FALSE(a.fatal(137,false,1.f,0.f,arm));
        float prev=0.f;
        int calls=0;
        for (int i=0; i<19*fps; ++i) {
            const float dt=1.f/fps;
            a.tick(dt);
            a.travel(0,moving ? -.45f*i*dt : 0.f,dt);
            auto voice=a.crawl_voice();
            if (voice==Voice::None) continue;
            REQUIRE(a.gait.low==1.f);
            CHECK(voice==(moving && calls!=1 ? Voice::Pull : Voice::Breath));
            const float t=(i+1)*dt;
            CHECK(t-prev>2.25f);
            prev=t;
            ++calls;
            CHECK(a.crawl_voice()==Voice::None);
        }
        CHECK(calls==3);
    }
}

TEST_CASE("Game rig: crawlers use different hand timing and maintain support over a cycle","[anim][injury][asset]") {
    AnimationSet set;
    std::string why;
    if (!set.load((std::string(VIBE_SOURCE_DIR)+"/assets/character/soldier.qanim").c_str(),&why))
        SKIP("Game rig unavailable: " << why);
    const auto& rig=set.runtime->rig();
    int widest=0,narrowest=60;
    for (float slope:{-.12f,0.f,.12f}) for (int style=0; style<8; ++style) {
        CharacterAnimator a(set);
        CharacterAnimationInput in;
        in.dt=1.f/60.f;
        in.held=HeldItem::None;
        in.injury.low=in.injury.weight=1.f;
        in.injury.site=game::WoundSite::Leg;
        in.injury.crawl_style=static_cast<unsigned char>(style);
        in.ground_height=[](void* u,float,float z){return z * *static_cast<float*>(u);};
        in.ground_user=&slope;
        in.velocity=in.desired_velocity=glm::vec3(0,0,-in.injury.crawl().speed);
        float low=1.f,unsupported=0.f,peak[2]{};
        int raised[2]{};
        for (int frame=0;frame<60;++frame) {
            in.injury.phase=frame/60.f;
            a.update(in);
            REQUIRE(a.debug().invalid_poses==0);
            auto height=[&](Role role) {
                const glm::vec3 p(a.model()[rig[role]][3]);
                return p.y-p.z*slope;
            };
            const float palms[2]={height(Role::LeftHand),height(Role::RightHand)};
            for (int i=0;i<2;++i) {
                const auto& hand=set.hand[i];
                REQUIRE(hand.ok);
                const auto j=rig[i ? Role::RightHand : Role::LeftHand];
                const auto normal=glm::mat3(a.model()[j])*hand.n0;
                CHECK(glm::dot(normal,glm::normalize(glm::vec3(0,-1,slope)))>.95f);
            }
            for (int i=0;i<2;++i) if (palms[i]>peak[i]) { peak[i]=palms[i]; raised[i]=frame; }
            unsupported=std::max(unsupported,std::min(palms[0],palms[1]));
            low=std::min({low,palms[0],palms[1],height(Role::LeftLeg),height(Role::RightLeg),
                          height(Role::LeftForeArm),height(Role::RightForeArm)});
        }
        const int gap=std::abs(raised[0]-raised[1]);
        const int lag=std::min(gap,60-gap);
        CAPTURE(slope,style,lag,low,unsupported);
        CHECK(low>-.02f);
        CHECK(unsupported<.16f);
        if (slope==0.f) {
            widest=std::max(widest,lag);
            narrowest=std::min(narrowest,lag);
            std::printf("[crawl] style %d peak separation %d frames, support %.3f m\n",style,lag,unsupported);
        }
    }
    CHECK(widest>=27);
    CHECK(narrowest<=7);
}

TEST_CASE("Game rig: a resting crawler supports its weight on sloping ground", "[anim][injury][asset]") {
    AnimationSet set;
    std::string why;
    if (!set.load((std::string(VIBE_SOURCE_DIR) + "/assets/character/soldier.qanim").c_str(), &why)) {
        SKIP("Game rig unavailable: " << why);
    }
    const auto& rig = set.runtime->rig();
    CharacterAnimator a(set);
    CharacterAnimationInput in;
    in.held = HeldItem::None;
    in.dt = 1.f/60.f;
    in.grounded = true;
    in.injury.low = in.injury.weight = 1.f;
    in.injury.phase = .87f; // stop halfway through a hand recovery
    in.ground_height = [](void* u, float, float z) { return z * *static_cast<float*>(u); };
    for (float slope : {-.13f,0.f,.13f}) {
        in.ground_user = &slope;
        for (int style=0; style<8; ++style) {
            CAPTURE(style,slope);
            in.injury.style = static_cast<unsigned char>(style);
            a.update(in);
            REQUIRE(a.debug().invalid_poses == 0);
            for (Role r : {Role::LeftHand,Role::RightHand,Role::LeftLeg,Role::RightLeg}) {
                const auto p = glm::vec3(a.model()[rig[r]][3]);
                const float clearance = p.y-slope*p.z;
                CAPTURE(int(r),clearance);
                CHECK(clearance > -.02f);
                CHECK(clearance < .16f);
            }
        }
    }
}

TEST_CASE("A vehicle contact carries the stride but rejects a discontinuous joint", "[anim][pedestrian][impact]") {
    fx::SetFixture f;
    const auto& rig=f.set.runtime->rig();
    CharacterAnimator a(f.set);
    CharacterAnimationInput in;
    in.held=HeldItem::None;
    in.dt=1.f/60.f;
    in.grounded=true;
    in.velocity=in.desired_velocity=glm::vec3(0,0,-1.7f);
    impact::Parts previous{}, now{};
    float swing=0.f;
    for (int i=0;i<65;++i) {
        in.position+=in.velocity*in.dt;
        a.update(in);
        REQUIRE(impact::sample(rig,a.model(),glm::mat3(1.f),now));
        if (i>10) {
            const auto v=impact::carry(previous,now,in.dt,in.velocity);
            CHECK(v[0]==in.velocity);
            swing=std::max(swing,glm::distance(v[9],v[10]));
            for (auto part:v) REQUIRE(glm::distance(part,in.velocity)<3.81f);
        }
        previous=now;
    }
    CHECK(swing>.2f);
    now[5].z+=1.f;
    now[6].y+=.02f;
    const auto v=impact::carry(previous,now,in.dt,in.velocity);
    CHECK(v[5]==in.velocity);
    CHECK(v[6].y>1.f);
    CHECK(impact::carry(previous,now,.5f,in.velocity)[6]==in.velocity);
}

TEST_CASE("A low bumper sweeps the nearest leg first without extra thrust", "[anim][pedestrian][impact]") {
    impact::Parts centres{},v{};
    centres[9].x=-.12f;
    centres[10].x=.12f;
    for (float side : {-1.f,1.f}) {
        v.fill(glm::vec3(0));
        impact::sweep(v.data(),centres.data(),glm::vec3(side*20,0,0),.8f);
        CHECK(v[9].x>v[7].x);
        CHECK(v[7].x>0.f);
        CHECK(v[9]==-v[10]);
        CHECK(v[7]==-v[8]);
    }
    v.fill(glm::vec3(0));
    impact::sweep(v.data(),centres.data(),glm::vec3(14,0,0),2.2f);
    CHECK(v[9]==glm::vec3(0));
}

TEST_CASE("The near arm guards first and yields to contact and recovery", "[anim][pedestrian][impact]") {
    auto reach=[](float age,bool near_arm,float speed) {
        return impact::brace(age,1.f/60,near_arm,1.f,{0,1,0},{1,0,0},{0,0,-1},{.2f,-.3f,0},{0,0,speed});
    };
    CHECK(reach(.08f,true,0).y>0.f);
    CHECK(reach(.08f,false,0)==glm::vec3(0));
    CHECK(reach(.20f,true,0).x<0.f);
    CHECK(reach(.20f,false,0).x>0.f);
    CHECK(reach(.20f,false,7)==glm::vec3(0));
    CHECK(reach(.55f,true,0)==glm::vec3(0));
}

TEST_CASE("Evasive loading lowers the hips without sliding the support feet", "[anim][pedestrian]") {
    fx::SetFixture f;
    const auto& rig=f.set.runtime->rig();
    for (float side : {-1.f,1.f}) {
        CharacterAnimator idle(f.set), dodging(f.set);
        CharacterAnimationInput in;
        in.held=HeldItem::None;
        in.dt=1.f/60.f;
        in.grounded=true;
        for (int tick=0;tick<36;++tick) {
            in.traffic={};
            idle.update(in);
            if (tick>=28) {
                in.traffic.weight=float(tick-27)/8.f;
                in.traffic.time=float(tick-27)*in.dt;
                in.traffic.prepare=.18f;
                in.traffic.urgency=.55f;
                in.traffic.side=side;
                in.traffic.danger={0,1};
            }
            dodging.update(in);
        }
        auto delta=[&](Role role) {
            const int j=rig[role];
            return glm::vec3(dodging.model()[j][3])-glm::vec3(idle.model()[j][3]);
        };
        CHECK(delta(Role::Hips).y<-.06f);
        CHECK(delta(Role::Hips).x*side<-.025f);
        CHECK(glm::length(delta(Role::LeftFoot))<.015f);
        CHECK(glm::length(delta(Role::RightFoot))<.015f);
        CHECK(dodging.debug().invalid_poses==0);
    }
}

TEST_CASE("A walker can brace or look back in each traffic pose without stretching the rig", "[anim][pedestrian][injury]") {
    fx::SetFixture f;
    const auto& rig=f.set.runtime->rig();
    const auto& sk=f.set.runtime->skeleton();
    CharacterAnimator a(f.set);
    CharacterAnimationInput in;
    in.held=HeldItem::None;
    in.dt=1.f/60.f;
    in.grounded=true;
    for (bool contact:{true,false}) for (float side:{-1.f,1.f}) for (int style=0;style<6;++style) {
        CAPTURE(contact,side,style);
        in.velocity=in.desired_velocity=glm::vec3(0,0,contact ? -1.6f:-4.f);
        for (int tick=0;tick<36;++tick) {
            in.position+=in.velocity*in.dt;
            in.traffic={std::min({1.f,tick/6.f,(35-tick)/12.f}),side,uint8_t(style),contact};
            in.traffic.time=tick*in.dt;
            in.traffic.prepare=contact ? 0.f:.16f;
            in.traffic.urgency=.8f;
            in.traffic.danger={0,1};
            in.traffic.impulse={side*1.3f,style%2 ? 2.f:-2.f};
            a.update(in);
            REQUIRE(a.debug().invalid_poses==0);
            for (Role r:{Role::Head,Role::LeftHand,Role::RightHand,Role::LeftForeArm,Role::RightForeArm,Role::LeftFoot,Role::RightFoot}) {
                const int j=rig[r];
                const auto p=glm::vec3(a.model()[j][3]);
                const auto parent=glm::vec3(a.model()[sk.parents[j]][3]);
                REQUIRE(std::abs(glm::distance(p,parent)-glm::length(sk.rest_local(j)))<.003f);
            }
        }
    }
}

TEST_CASE("Every injury style produces grounded, articulated poses on both sides", "[anim][injury]") {
    fx::SetFixture f;
    const auto& rig = f.set.runtime->rig();
    const auto& sk = f.set.runtime->skeleton();
    CharacterAnimator a(f.set);
    CharacterAnimationInput in;
    in.held = HeldItem::None;
    in.dt = 1.f/60.f;
    in.grounded = true;
    in.velocity = in.desired_velocity = glm::vec3(0,0,-.52f);
    auto point = [&](Role r) { return glm::vec3(a.model()[rig[r]][3]); };
    for (int style=0; style<8; ++style) for (float side : {-1.f,1.f}) {
        in.injury.style = static_cast<unsigned char>(style);
        in.injury.weight = 1.f;
        in.injury.side = side;
        in.injury.low = 0.f;
        a.update(in);
        CHECK(point(Role::Head).y > 1.f);
        for (int frame=0; frame<60; ++frame) {
            CAPTURE(style, side, frame);
            in.injury.phase = float(frame)/60.f;
            in.injury.low = std::min(1.f, float(frame)/12.f);
            in.position += in.dt*in.velocity;
            a.update(in);
            REQUIRE(a.debug().invalid_poses == 0);
            for (Role r : {Role::LeftFoot,Role::RightFoot,Role::LeftHand,Role::RightHand,
                           Role::LeftLeg,Role::RightLeg,Role::LeftForeArm,Role::RightForeArm}) {
                const int j = rig[r];
                const float length = glm::distance(point(r), glm::vec3(a.model()[sk.parents[j]][3]));
                REQUIRE(std::abs(length - glm::length(sk.rest_local(j))) < .002f);
            }
            if (in.injury.low < 1.f) continue;
            REQUIRE(point(Role::Hips).y < .55f);
            REQUIRE(point(Role::Head).y < .87f);
            REQUIRE(point(Role::Head).z < point(Role::Hips).z-.4f);
            REQUIRE(std::min(point(Role::LeftHand).y,point(Role::RightHand).y) < .14f);
            for (Role r : {Role::LeftFoot,Role::RightFoot,Role::LeftHand,Role::RightHand,
                           Role::LeftLeg,Role::RightLeg,Role::LeftForeArm,Role::RightForeArm}) {
                CAPTURE(int(r));
                REQUIRE(point(r).y > -.01f);
            }
        }
    }
}
