#pragma once
#include "npc/npc.h"
#include "npc/nav_query.h"
#include "engine/hotel_cast.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <vector>

namespace vibe::solstice {
inline bool live(float hour) { return hour >= 19.f || hour < 1.f; }
enum : uint8_t { Bar = 81, Table, Keys, Guitar, Drums };
inline bool ours(const npc::View& v) {
    return v.kind == npc::Kind::Person && v.id >= npc::kMaxViews && v.style >= Bar && v.style <= Drums;
}
struct Phase {
    float reach, grasp, lift, sip;
};
inline Phase drink(float t) {
    auto pulse = [t](float a,float b,float c,float d) {
        return glm::smoothstep(a,b,t)*(1.f-glm::smoothstep(c,d,t));
    };
    return {pulse(.1f,.88f,5.25f,6.1f), pulse(.85f,1.14f,4.91f,5.22f),
            pulse(1.2f,2.52f,3.54f,4.85f), pulse(2.56f,2.91f,3.16f,3.51f)};
}
// Pivot about the near edge of the rim, so it stays at the lips
// while the base rises. Local +Z points back toward the drinker.
inline glm::vec3 sip_center(glm::vec3 rest, glm::vec3 mouth, Phase q) {
    const float a = .72f*q.sip;
    const float s = std::sin(a), c = std::cos(a);
    const glm::vec3 rim(0.f, .061f*c - .038f*s, .061f*s + .038f*c);
    auto p = glm::mix(rest, mouth - rim, q.lift);
    p.y += .064f*std::sin(q.lift*3.14159265f);
    return p;
}
// The stage and furniture are authored in tools/tower/restaurant.py.
struct Room {
    hotel_cast::Cast cast;
    bool nearby = false, evening = false;
    glm::vec3 origin{};
    double beat = 0;
    glm::vec3 at(float x,float y,float z) const { return origin+glm::vec3(x,z,-y); }
    struct Escape {
        uint32_t request = 0;
        std::vector<glm::vec3> path;
        size_t next = 0;
        glm::vec3 feet{};
        float retry = 0;
        float wait = 0;
        bool moving = false;
    };
    std::array<Escape,16> exits{};
    float alarm = -1;
    void frighten(glm::vec3 sound) {
        const auto d = sound - at(12,8,1);
        if (nearby && alarm < 0 && std::abs(d.y) < 6.f && glm::length(d) < 32.f) alarm = 0;
    }
    void evacuate(npc::View& v, size_t i, npc::NavQuery* nav, float dt) {
        auto& e = exits[i];
        const float t = alarm - .12f * float((i*7)%16);
        if (t < 0) return;
        const bool seated = v.pose == npc::Pose::Sit;
        const glm::vec3 seat = v.pos;
        const auto facing = glm::vec3(std::sin(v.yaw), 0.f, -std::cos(v.yaw));
        const auto floor = origin.y + (i >= 13 ? .49f : .024f);
        const auto start = glm::vec3(seat.x, floor, seat.z) - facing * (seated ? .57f : 0.f);
        const auto goal = at(21.f + float(i%4)*.68f, -5.8f + float(i/4)*.66f, 0.f);
        if (nav && e.path.empty()) {
            if (!e.request && t >= e.retry) e.request = nav->request_path(start, goal, .3f);
            if (e.request && nav->path_ready(e.request, e.path)) {
                e.request = 0;
                e.retry = t + 2;
                if (e.path.size() < 2 || glm::distance(e.path.back(), goal) > 1.5f ||
                    glm::distance(e.path.front(), start) > 1.75f) e.path.clear();
                else { e.feet = e.path.front(); e.next = 1; }
            }
        }
        // Keep the seat as the hip target while the stand-up clip moves
        // the guest to the nearest walkable point alongside the chair.
        v.style = 0;
        v.mood = uint8_t(npc::Mood::Flee);
        v.pos = e.path.empty() ? start : e.feet;
        v.pose = npc::Pose::Stand;
        if (seated && t < 1.55f) {
            v.act = npc::Act::StandUp;
            v.act_t = t * npc::kActTime[int(v.act)] / 1.55f;
            v.aim = seat;
            return;
        }
        if (e.path.empty()) return;
        // Yield to the guest already ahead in a shared aisle. Read the
        // previous positions for guests not yet stepped this frame.
        const auto forward = e.next < e.path.size() ? e.path[e.next] - e.feet : glm::vec3(0);
        const float span = glm::length(forward);
        float speed = 3.15f + float(i%3)*.18f;
        e.moving = e.next < e.path.size();
        if (span > .001f) {
            for (const auto& other : exits) {
                if (!other.moving || &other == &e) continue;
                const auto offset = other.feet - e.feet;
                const float along = glm::dot(offset, forward) / span;
                if (along <= .01f || along > 1.4f) continue;
                const float side2 = glm::dot(offset, offset) - along*along;
                if (side2 > .55f*.55f) continue;
                speed = std::min(speed, std::max(0.f, (along - .64f)*5.f));
            }
        }
        // Two crossing paths can face each other. Stagger the restart.
        e.wait = speed < .2f ? e.wait + dt : 0.f;
        if (e.wait > .48f + .06f*float(i)) speed = 1.1f;
        if (speed < .1f) return;
        float budget = std::min(dt, .1f) * speed;
        while (e.next < e.path.size()) {
            const auto leg = e.path[e.next] - e.feet;
            const float length = glm::length(leg);
            if (length > budget) {
                e.feet += leg * (budget / length);
                v.yaw = std::atan2(leg.x, -leg.z);
                v.pose = speed > 2.1f ? npc::Pose::Run : npc::Pose::Walk;
                v.speed = speed;
                break;
            }
            e.feet = e.path[e.next++];
            budget -= length;
        }
        v.pos = e.feet;
        e.moving = e.next < e.path.size();
    }
    void guests(std::vector<npc::View>& views, npc::NavQuery* nav = nullptr, float dt = 0) {
        if (alarm >= 0) {
            alarm += dt;
            if (!nearby && alarm > 30) { exits = {}; alarm = -1; }
        }
        size_t slot = 0;
        if (!nearby) return;
        npc::View blank;
        blank.kind=npc::Kind::Person; blank.hidden=true; blank.pos={0,-20000,0};
        while (views.size()<size_t(npc::kMaxViews)) { blank.id=uint16_t(views.size()); views.push_back(blank); }
        auto add = [&](int style, int look, glm::vec3 p, float yaw, glm::vec3 aim) {
            npc::View v;
            v.kind=npc::Kind::Person; v.id=uint16_t(views.size()); v.car=npc::kNoCar;
            v.pose=style==Guitar ? npc::Pose::Stand : npc::Pose::Sit;
            v.style=uint8_t(style); v.look=uint8_t(look); v.yaw=yaw; v.pos=p; v.aim=aim;
            if (alarm >= 0) evacuate(v, slot, nav, dt);
            ++slot;
            views.push_back(v);
        };
        for (int i : {0,2,3,5,7}) {
            const float y=2.89f+1.24f*i;
            // Mix evening clothes with office wear. Bit 3 selects the
            // bar wardrobe for a non-staff resort guest.
            const int look = i%2 ? (0x78 | i) : 64+i;
            add(Bar,look,at(4.02f,y,.85f),-1.5707963f,at(3.51f,y+.154f,1.2f));
        }
        auto pair = [&](float x,float y,int first) {
            for (int i : {first,first+2}) {
                const float t=.78539816f+1.5707963f*i, dx=std::cos(t), dy=std::sin(t);
                add(Table,32+i,at(x+dx*1.019f,y+dy*1.019f,.53f),std::atan2(-dx,-dy),
                    at(x+.598f*dx+.215f*dy,y+.598f*dy-.215f*dx,.851f));
            }
        };
        pair(11.81f,2.77f,0); pair(6.76f,8.52f,1); pair(16.66f,9.12f,0); pair(15.21f,2.77f,1);
        if (!evening) return;
        add(Keys,65,at(9.88f,13.27f,.982f),0,at(9.88f,13.84f,1.24f));
        add(Guitar,68,at(12.05f,14.56f,.49f),3.14159265f,at(12.05f,14.276f,1.47f));
        add(Drums,34,at(14.68f,15.46f,1.f),3.14159265f,at(14.68f,14.89f,1.175f));
    }
};
Room& room();      // (the game's one: one_of_each.cpp)
}

