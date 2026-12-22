#include <catch2/catch_test_macros.hpp>
#include "engine/vk_engine/people/fishing_rig.h"
#include "engine/hold_probe.h"
#include "engine/mh_people.h"
#include "anim/skeleton_def.h"
#include <fstream>

namespace {
void check_contacts(vibe::sports_pose::Body body,glm::vec3 scale) {
    namespace sp=vibe::npc::sports;
    namespace pose=vibe::sports_pose;
    pose::Gear gear;
    for (int c=sp::court;c<=sp::net_court;++c) for (int i=0;i<sp::count(c);++i) {
        auto s=sp::strike(c,i);
        if (!sp::swings(s.kind)) continue;
        const float t=i*sp::interval(c), end=i&1?-1.f:1.f;
        float clock=sp::phase(t-(c-sp::court)*.79f);
        REQUIRE(pose::solve(body,scale,c,clock,end,3,gear));
        auto at=glm::vec3(gear.hand[1]*glm::vec4(0,pose::sweet,-sp::radius,1));
        auto root=sp::position({0,0,end*sp::depth},end>0?0.f:3.14159265f,c,clock);
        auto world=root+at*glm::vec3(end,1,end);
        auto ball=sp::ball(c,t);
        CAPTURE(c,i,scale.y,at.x,at.y,at.z);
        CHECK(glm::distance(world,ball)<.032f);
        if (s.kind==sp::Shot::Backhand) {
            auto handle=glm::vec3(gear.hand[1]*glm::vec4(0,.093f,0,1));
            CHECK(glm::distance(handle,glm::vec3(gear.hand[0][3]))<.025f);
        }
    }
}
}

TEST_CASE("West Court rigs keep shoes on the floor and meet the ball with the strings", "[sports][anim]") {
    namespace sp=vibe::npc::sports;
    namespace an=vibe::anim;
    namespace pose=vibe::sports_pose;
    an::SkeletonDef sk;
    REQUIRE(an::load_qchar_skeleton(VIBE_SOURCE_DIR "/assets/character/soldier_fp.qchar",sk));
    an::scale_skeleton(sk,an::eye_height_scale(sk,1.66f));
    auto rig=an::make_rig(sk);
    std::vector<glm::vec3> p(sk.size());
    std::vector<glm::mat3> r(sk.size());
    pose::Body body{sk,rig,sk.rest_pos,p,r};
    pose::Gear gear;
    for (float height : {.93f,1.f,1.06f}) check_contacts(body,{1,height,1});
    for (int style=sp::treadmill;style<=sp::court;++style) {
        float max_step=0, min_floor=1.f, max_error=0, worst=0;
        int bone=0;
        auto prev=p;
        for (int k=0;k<=1440;++k) {
            REQUIRE(pose::solve(body,{1,1,1},style,k/120.f,1.f,7,gear));
            for (int j=1;j<sk.size();++j) {
                int parent=sk.parents[j];
                if (j==rig[an::Role::Hips]) continue;
                float error=glm::distance(p[j],p[parent]+r[parent]*(sk.rest_pos[j]-sk.rest_pos[parent]));
                REQUIRE(std::isfinite(error));
                max_error=std::max(max_error,error);
                if (k>0 && glm::distance(p[j],prev[j])>max_step) {
                    max_step=glm::distance(p[j],prev[j]); worst=k/120.f; bone=j;
                }
            }
            for (auto role : {an::Role::LeftFoot,an::Role::RightFoot,an::Role::LeftToe,an::Role::RightToe}) {
                int j=rig[role];
                min_floor=std::min(min_floor,p[j].y-sk.rest_pos[j].y);
            }
            prev=p;
        }
        CAPTURE(style,worst,bone);
        CHECK(min_floor>-.002f);
        CHECK(max_error<.0005f);
        CHECK(max_step<.13f);
    }
}

TEST_CASE("Both fishing techniques keep soles planted, the rod in hand and the line continuous", "[sports][anim][fishing]") {
    namespace an=vibe::anim;
    namespace sp=vibe::npc::sports;
    namespace pose=vibe::sports_pose;
    an::SkeletonDef sk;
    REQUIRE(an::load_qchar_skeleton(VIBE_SOURCE_DIR "/assets/character/soldier_fp.qchar",sk));
    an::scale_skeleton(sk,an::eye_height_scale(sk,1.66f));
    auto rig=an::make_rig(sk);
    std::vector<glm::vec3> p(sk.size());
    std::vector<glm::mat3> r(sk.size());
    pose::Body body{sk,rig,sk.rest_pos,p,r};
    for (auto style:{sp::angling,sp::spinning}) for (float height:{.93f,1.f,1.06f}) {
        CAPTURE(style,height);
        pose::Gear gear,first;
        float biggest=0,slip=0,line_step=0;
        glm::vec3 bobber{};
        auto prev=p;
        bool caught=false;
        for (int frame=0;frame<=1800;++frame) {
            REQUIRE(pose::solve(body,{1,height,1},style,12.f*frame/1800,1,7,gear));
            if (!frame) first=gear;
            pose::FishingRig tackle(gear);
            caught|=tackle.caught;
            REQUIRE(glm::distance(tackle.shaft[0],glm::vec3(gear.hand[1][3]))<.101f);
            REQUIRE(std::isfinite(tackle.bobber[3].x+tackle.bobber[3].y+tackle.bobber[3].z));
            if (frame) {
                for (int j=0;j<sk.size();++j) biggest=std::max(biggest,glm::distance(p[j],prev[j]));
                line_step=std::max(line_step,glm::distance(bobber,glm::vec3(tackle.bobber[3])));
            }
            for (auto role:{an::Role::LeftFoot,an::Role::RightFoot,an::Role::LeftToe,an::Role::RightToe})
                REQUIRE(p[rig[role]].y>=sk.rest_pos[rig[role]].y-.002f);
            const float t=gear.fishing_time;
            if (t>5 && t<15) REQUIRE(std::abs(tackle.bobber[3].y+1.2f)<.05f);
            if (t>12.8f && t<26.f)
                slip=std::max(slip,glm::distance(tackle.knob,glm::vec3(gear.hand[0][3])));
            prev=p;
            bobber=tackle.bobber[3];
        }
        CHECK(caught);
        CHECK(biggest<.16f);
        CHECK(line_step<.55f);
        CHECK(slip<.09f);
        CHECK(glm::distance(glm::vec3(first.hand[1][3]),glm::vec3(gear.hand[1][3]))<.001f);
    }
}

TEST_CASE("Football strikes, saves and runs stay grounded and keep limb lengths", "[sports][anim][football]") {
    namespace fb=vibe::npc::football;
    namespace an=vibe::anim;
    namespace pose=vibe::sports_pose;
    using enum fb::Move;
    an::SkeletonDef sk;
    REQUIRE(an::load_qchar_skeleton(VIBE_SOURCE_DIR "/assets/character/soldier_fp.qchar",sk));
    an::scale_skeleton(sk,an::eye_height_scale(sk,1.66f));
    auto rig=an::make_rig(sk);
    std::vector<glm::vec3> p(sk.size()),prev;
    std::vector<glm::mat3> r(sk.size());
    pose::Body body{sk,rig,sk.rest_pos,p,r};
    pose::Gear gear;
    for (auto move:{Run,Dribble,Pass,Shoot,Trap,DiveLeft,DiveRight,Cheer,Guard}) {
        float error=0,gap=0,floor=1;
        int joint=0;
        bool keeper=move==Guard || move==DiveLeft || move==DiveRight;
        for (int k=0;k<120;++k) {
            REQUIRE(pose::solve(body,{1,1,1},fb::pitch,int(move)+k/120.f,1,7,gear,
                                move==Run?6.4f:4.7f,keeper,{.12f,.35f,-.5f}));
            for (int j=1;j<sk.size();++j) {
                if (j==rig[an::Role::Hips]) continue;
                int parent=sk.parents[j];
                float e=glm::distance(p[j],p[parent]+r[parent]*(sk.rest_pos[j]-sk.rest_pos[parent]));
                if (!std::isfinite(e)) FAIL("Invalid football rig");
                error=std::max(error,e);
                if (k && glm::distance(p[j],prev[j])>gap) { joint=j; gap=glm::distance(p[j],prev[j]); }
            }
            for (auto role:{an::Role::LeftFoot,an::Role::RightFoot,an::Role::LeftToe,an::Role::RightToe})
                floor=std::min(floor,p[rig[role]].y-sk.rest_pos[rig[role]].y);
            if (move==Pass || move==Shoot) {
                auto boot=p[rig[an::Role::RightFoot]];
                if (k==26) CHECK(boot.z>.23f);
                if (k==52) CHECK(boot.z<-.32f);
                CHECK(p[rig[an::Role::LeftFoot]].y<.15f);
            }
            if (move==Run || move==Dribble) {
                auto upper=p[rig[an::Role::RightForeArm]]-p[rig[an::Role::RightArm]];
                auto forearm=p[rig[an::Role::RightHand]]-p[rig[an::Role::RightForeArm]];
                CHECK(std::abs(glm::dot(glm::normalize(upper),glm::normalize(forearm)))<.7f);
            }
            prev=p;
        }
        CAPTURE(int(move),joint);
        CHECK(error<.0005f);
        CHECK(gap<.15f);
        CHECK(floor>-.002f);
    }
}

TEST_CASE("Tennis steps, toss and racket paths stay continuous on both ends", "[sports][anim]") {
    namespace an=vibe::anim;
    namespace sp=vibe::npc::sports;
    namespace pose=vibe::sports_pose;
    an::SkeletonDef sk;
    REQUIRE(an::load_qchar_skeleton(VIBE_SOURCE_DIR "/assets/character/soldier_fp.qchar",sk));
    an::scale_skeleton(sk,an::eye_height_scale(sk,1.66f));
    auto rig=an::make_rig(sk);
    std::vector<glm::vec3> p(sk.size());
    std::vector<glm::mat3> r(sk.size());
    pose::Body body{sk,rig,sk.rest_pos,p,r};
    pose::Gear gear;
    for (int c=sp::court;c<=sp::net_court;++c) for (float end : {1.f,-1.f}) {
        glm::vec3 last_tip{},last_hand{},last_elbow[2]{};
        float tip_step=0,hand_step=0,elbow_step=0,held=0,foot_gap=1,min_y=1;
        float tip_time=0,hand_time=0,elbow_time=0,held_time=0;
        for (int i=0;i<=1440;++i) {
            float t=i/120.f;
            float clock=sp::phase(t-(c-sp::court)*.79f);
            REQUIRE(pose::solve(body,{1,1,1},c,clock,end,3,gear));
            auto tip=glm::vec3(gear.hand[1]*glm::vec4(0,pose::sweet+.166f,0,1));
            auto hand=glm::vec3(gear.hand[0][3]);
            auto distance=[&](glm::vec3 v,glm::vec3& prev,float& peak,float& when) {
                if (i && glm::distance(v,prev)>peak) { peak=glm::distance(v,prev); when=t; }
                prev=v;
            };
            distance(tip,last_tip,tip_step,tip_time);
            distance(hand,last_hand,hand_step,hand_time);
            distance(p[rig[an::Role::LeftForeArm]],last_elbow[0],elbow_step,elbow_time);
            distance(p[rig[an::Role::RightForeArm]],last_elbow[1],elbow_step,elbow_time);
            foot_gap=std::min(foot_gap,p[rig[an::Role::RightFoot]].x-p[rig[an::Role::LeftFoot]].x);
            for (auto role : {an::Role::LeftFoot,an::Role::RightFoot,an::Role::LeftToe,an::Role::RightToe}) {
                int j=rig[role];
                min_y=std::min(min_y,p[j].y-sk.rest_pos[j].y);
            }
            if (c==sp::serve_court && end>0 && t>=9.f && t<=sp::release) {
                auto palm=sp::position({0,0,sp::depth},0,c,clock)+hand+glm::vec3(0,sp::radius,0);
                float gap=glm::distance(sp::ball(c,t),palm);
                if (gap>held) { held=gap; held_time=t; }
            }
        }
        CAPTURE(c,end,tip_time,hand_time,elbow_time,held_time);
        CHECK(tip_step<.16f);
        CHECK(hand_step<.09f);
        CHECK(elbow_step<.10f);
        CHECK(foot_gap>.12f);
        CHECK(min_y>-.002f);
        CHECK(held<.025f);
    }
}

TEST_CASE("Training outfits use their own limb lengths at West Court", "[sports][anim]") {
    namespace an=vibe::anim;
    namespace sp=vibe::npc::sports;
    namespace pose=vibe::sports_pose;
    an::SkeletonDef sk;
    REQUIRE(an::load_qchar_skeleton(VIBE_SOURCE_DIR "/assets/character/soldier_fp.qchar",sk));
    float size=an::eye_height_scale(sk,1.66f);
    an::scale_skeleton(sk,size);
    const auto rig=an::make_rig(sk);
    auto check=[&](const std::string& file,float scale,bool tennis) {
        CAPTURE(file,scale);
        std::vector<glm::vec3> joints;
        REQUIRE(vibe::hold_probe::read_joints(file,size,joints));
        REQUIRE(int(joints.size())>=sk.size());
        std::vector<glm::vec3> p(sk.size());
        std::vector<glm::mat3> r(sk.size());
        pose::Gear gear;
        pose::Body wearer{sk,rig,joints,p,r};
        for (int style : {sp::treadmill,sp::curl,sp::squat}) {
            REQUIRE(pose::solve(wearer,glm::vec3(scale),style,.4f,1.f,5,gear));
            for (auto role : {an::Role::LeftFoot,an::Role::RightFoot}) {
                int j=rig[role];
                CHECK(p[j].y>=joints[j].y-.002f);
            }
        }
        if (tennis) check_contacts(wearer,glm::vec3(scale));
    };
    for (int build=1;build<=6;++build)
        check(std::string(VIBE_SOURCE_DIR "/assets/character/people_body_shorts_b")+std::to_string(build)+".qchar",1.f,true);
    for (const std::string name : {"finn","trey","sanne","zuri","nina"}) {
        const auto base=std::string(VIBE_SOURCE_DIR "/assets/people_mh/mh_")+name;
        std::ifstream input(base+".rig");
        std::string field;
        float eye=0;
        while (input>>field) if (field=="eye_m") { input>>eye; break; }
        REQUIRE(eye>0);
        check(base+"_body_lod0.qchar",vibe::mhp::drawn_scale(eye,vibe::mhp::kPlayerEyeMade,1.012f,1.66f),name!="sanne");
    }
}
