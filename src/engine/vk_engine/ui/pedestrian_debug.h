#pragma once
#include "npc/npc.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>

namespace vibe {
// Read the displayed views and published paths only. Never inspect a live
// agent from the render thread or consume the simulation's profiling counters.
inline void pedestrian_debug(const npc::World* world, const std::vector<npc::View>& live,
                             glm::vec3 eye,float yaw) {
    static bool visible=std::getenv("VIBE_AI_DEBUG")!=nullptr;
    const auto& io=ImGui::GetIO();
    if (io.KeyCtrl && io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_I,false)) visible=!visible;
    if (!visible || !world) return;
    // Record only while inspecting. Keep published decisions, never
    // references to simulation objects or the full set of car views.
    struct Frame {
        int step;
        glm::vec3 pos;
        float yaw;
        npc::town::Stats stats;
        std::vector<npc::View> people;
    };
    static std::deque<Frame> history;
    static size_t back=0;
    static const npc::World* source=nullptr;
    const int step=world->step_count();
    if (source!=world || (!history.empty() && (step<history.back().step || (!back && step-history.back().step>20)))) {
        source=world; history.clear(); back=0;
    }
    if (history.empty() || (!back && step-history.back().step>=5)) {
        Frame f{step,eye,yaw,world->town_stats(),{}};
        for (const auto& v:live) if (!v.hidden && v.kind==npc::Kind::Person &&
            glm::distance(v.pos,eye)<18.f && f.people.size()<96) f.people.push_back(v);
        history.push_back(std::move(f));
        if (history.size()>61) history.pop_front();
    }
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) back=std::min(back+1,history.size()-1);
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_RightArrow) && back) --back;
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_End)) back=0;
    const auto& frame=history[history.size()-1-back];
    const auto& views=back?frame.people:live;
    if (back) { eye=frame.pos; yaw=frame.yaw; }
    auto* dl=ImGui::GetForegroundDrawList();
    const float size=std::min(350.f,std::min(io.DisplaySize.x,io.DisplaySize.y)*.52f);
    const ImVec2 origin(io.DisplaySize.x-size-18.f,90.f);
    auto at=[&](float x,float y){return ImVec2(origin.x+x,origin.y+y);};
    const ImVec2 centre=at(size*.5f,size*.5f+28.f);
    const glm::vec2 f(std::sin(yaw),-std::cos(yaw)), r(-f.y,f.x), me(eye.x,eye.z);
    const float scale=size/32.f;
    auto map=[&](glm::vec2 p) {
        const auto d=p-me;
        return ImVec2(centre.x+scale*glm::dot(d,r),centre.y-scale*glm::dot(d,f));
    };
    constexpr ImU32 white=IM_COL32(234,241,247,255), mint=IM_COL32(81,225,182,255);
    dl->AddRectFilled(origin,at(size,size+275),IM_COL32(12,21,30,234),9.f);
    dl->AddText(at(12,10),white,"PEDESTRIANS    15 m    Ctrl+Shift+I");
    if (world->replica()) {
        dl->AddText(at(12,38),white,"Decisions available on the host");
        return;
    }
    const npc::View* focus=nullptr;
    float best=1e9f;
    dl->PushClipRect(at(0,28),at(size,size+28),true);
    for (int d:{5,10,15}) dl->AddCircle(centre,d*scale,IM_COL32(90,122,142,95));
    dl->AddTriangleFilled({centre.x,centre.y-6},{centre.x-4,centre.y+4},{centre.x+4,centre.y+4},white);
    for (const auto& v:views) {
        if (v.hidden || v.kind!=npc::Kind::Person || std::abs(v.pos.y-eye.y)>4.f) continue;
        const glm::vec2 p(v.pos.x,v.pos.z);
        const float distance=glm::distance(p,me);
        if (distance>15.f) continue;
        const auto& cue=v.pedestrian;
        const float priority=distance+(cue.neighbours?0.f:20.f)+(cue.peer!=-1?0.f:10.f);
        if (priority<best) { best=priority; focus=&v; }
        const auto pt=map(p);
        const auto color=cue.peer!=-1 ? IM_COL32(255,185,84,255) : cue.neighbours ? mint : IM_COL32(159,178,192,220);
        npc::WalkAhead ahead{};
        if (!back && world->walk_ahead(v.id,ahead)) {
            auto last=pt;
            for (int j=0;j<ahead.n;++j) {
                const auto next=map(ahead.pos[j]);
                dl->AddLine(last,next,color,1.8f);
                last=next;
            }
        }
        dl->AddCircleFilled(pt,3.5f,color);
        if (cue.peer!=-1) dl->AddText({pt.x+5,pt.y-13},color,npc::social::name(cue.intent));
    }
    if (focus) {
        const auto& v=*focus;
        const auto& cue=v.pedestrian;
        const auto pt=map({v.pos.x,v.pos.z});
        dl->AddCircle(pt,7.f,white);
        const int link=v.civic.partner>=0 ? v.civic.partner : cue.peer;
        if (link>=0) for (const auto& peer:views) if (peer.id==link && !peer.hidden) {
            dl->AddLine(pt,map({peer.pos.x,peer.pos.z}),white); break;
        }
        char text[120];
        std::snprintf(text,sizeof(text),"#%u  %s   %.2f m/s   score %.2f",unsigned(v.id),
                      npc::social::name(cue.intent),double(v.speed),double(cue.score));
        dl->PopClipRect();
        dl->AddText(at(12,size+37),white,text);
        if (cue.peer<-1)
            std::snprintf(text,sizeof(text),"Nearby %d   player   shoulder %+.2f",
                          int(cue.neighbours),double(cue.shoulder));
        else
            std::snprintf(text,sizeof(text),"Nearby %d   peer %d   shoulder %+.2f",
                          int(cue.neighbours),int(cue.peer),double(cue.shoulder));
        dl->AddText(at(12,size+56),mint,text);
    } else {
        dl->PopClipRect();
        dl->AddText(at(12,size+37),white,"No pedestrians in range");
    }
    const auto stats=back?frame.stats:world->town_stats();
    char row[128];
    std::snprintf(row,sizeof(row),"Residents %d   active %d   deferred %d",
                  stats.population,stats.active,stats.deferred);
    dl->AddText(at(12,size+76),white,row);
    std::snprintf(row,sizeof(row),"Chats %d   queuing %d   friends %d",stats.chats,stats.queues,stats.friends);
    dl->AddText(at(12,size+94),mint,row);
    constexpr const char* phases[]={"idle","inviting","active","leaving"};
    std::snprintf(row,sizeof(row),"%s   %s   %.0f s",stats.festival?"Street festival":npc::town::event_name(stats.event),
                  phases[int(stats.phase)],double(stats.remaining));
    dl->AddText(at(12,size+112),white,row);
    std::snprintf(row,sizeof(row),"Groups %d   stories %d   scans %d/%d   late %d",
                  stats.groups,stats.stories,stats.checks,stats.budget,stats.skipped);
    dl->AddText(at(12,size+149),white,row);
    std::snprintf(row,sizeof(row),"Tower %d home / %d tenants   unit %d",
                  stats.indoors,stats.tenants,focus?focus->civic.apartment:0);
    dl->AddText(at(12,size+168),mint,row);
    std::snprintf(row,sizeof(row),"Sales %d   missed %d   alerts %d",stats.sales,stats.misses,stats.anomalies);
    dl->AddText(at(12,size+187),white,row);
    std::snprintf(row,sizeof(row),"%s  %.1fs   Ctrl + arrows / End",back?"Replay":"Live",
                  back?(history.back().step-frame.step)*npc::kStep:0.);
    dl->AddText(at(12,size+206),mint,row);
    std::snprintf(row,sizeof(row),"Lit %d   deliveries %d   closed %d   crowd %d",stats.lit,stats.deliveries,stats.closed,stats.audience);
    dl->AddText(at(12,size+225),white,row);
    std::snprintf(row,sizeof(row),"Overlap %d   jumps %d   hovering %d",stats.overlaps,stats.jumps,stats.hovering);
    dl->AddText(at(12,size+244),mint,row);
    if (stats.save_error) dl->AddText(at(12,size+130),IM_COL32(255,154,90,255),"Check town save file");
    else if (focus && focus->civic.resident) {
        std::snprintf(row,sizeof(row),"Resident %u   reputation %+d   energy %.0f%%",
                      unsigned(focus->civic.resident),int(focus->civic.reputation),100.*focus->civic.energy);
        dl->AddText(at(12,size+130),mint,row);
    }
}
}
