#include <catch2/catch_test_macros.hpp>
#include "engine/vk_engine/people/sports_pose.h"
#include "engine/hold_probe.h"
#include "engine/mh_people.h"
#include "anim/skeleton_def.h"
#include <fstream>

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
    for (int c=sp::court;c<sp::court+3;++c) for (int i=0;i<8;++i) {
        float t=sp::phase(i*sp::shot-(c-sp::court)*.79f);
        const auto s=sp::strike(c,i);
        for (float height : {.93f,1.f,1.06f}) {
            REQUIRE(pose::solve(body,{1,height,1},c,t,i&1?-1.f:1.f,3,gear));
            auto at=glm::vec3(gear.hand[1]*glm::vec4(0,pose::sweet,0,1));
            const glm::vec3 expected(s.hand*sp::reach,s.height,-sp::forward+sp::radius);
            CAPTURE(c,i,height,at.x,at.y,at.z);
            CHECK(glm::distance(at,expected)<.032f);
        }
    }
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
        if (!tennis) return;
        for (int i=0;i<8;++i) {
            REQUIRE(pose::solve(wearer,glm::vec3(scale),sp::court,i*sp::shot,i&1?-1.f:1.f,5,gear));
            auto at=glm::vec3(gear.hand[1]*glm::vec4(0,pose::sweet,0,1));
            const auto s=sp::strike(sp::court,i);
            const glm::vec3 expected(s.hand*sp::reach,s.height,-sp::forward+sp::radius);
            CAPTURE(i);
            CHECK(glm::distance(at,expected)<.032f);
        }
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
