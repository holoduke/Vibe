#pragma once
#include "engine/ar_focus.h"
#include "engine/car_access.h"
#include "engine/vk_engine/ui/hud_style.h"
#include "npc/npc.h"
#include "npc/car_kinds.h"
#include "npc/response.h"
#include <cstdio>
#include <string>

namespace vibe::arhud {
struct Card {
    std::string type, title, first, second, third;
    std::string status{}, hint{};
    ImU32 tint = 0;
    float progress = 0;
    bool unlocked = false;
};
inline Card resident(const npc::View& v, int face = -1) {
    // Names and age are presentation only. The persistent record owns the
    // household, workplace and flat. Unregistered visitors use their view ID.
    constexpr const char* names[] = {"Alex","Avery","Ari","Cameron","Drew","Eden","Ellis","Frankie",
        "Harper","Hollis","Jamie","Jules","Kai","Lee","Lou","Morgan","Nico","Noa","Quinn","Remy",
        "Robin","Rowan","Sam","Sasha","Sidney","Sky","Taylor","Toni","Val","Charlie","Casey","Ash"};
    constexpr const char* families[] = {"Mora","Vermeer","Cruz","Park","Leone","Shah","Novak","Dubois",
        "Reyes","Silva","Martin","Klein","Koster","James","Walker","Moretti","Rowe","Haddad",
        "Hart","Nunes","Bell","de Wit","Tan","Costa","Lind","Santos","Aalto","Nagy","Khan","Seo","Chen","Brooks"};
    constexpr const char* jobs[] = {"Teacher","Accountant","Marine biologist","Architect","Chef","Surveyor","Baker","Hotel manager",
        "Electrician","Photographer","Mechanic","Librarian","Designer","Harbor pilot","Nurse","Tour guide"};
    constexpr const char* streets[] = {"Cedar Walk","Harbor Road","West Quay","Cove Lane","Market Square","Beacon Hill","Palm Court","Bay Street"};
    const auto& c = v.civic;
    const auto key = mix(c.resident ? c.resident : 0x80000000u + v.id);
    const auto family = mix(c.home ? c.home : key);
    const auto* job = jobs[mix(c.job ? c.job : key)%16];
    const auto dress = npc::dress_of(v.look);
    if (npc::is_police(v.look)) job="Police officer";
    else if (npc::is_pilot(v.look)) job="Pilot";
    else if (npc::is_shop_staff(v.look)) job="Shop assistant";
    else if (dress==npc::Dress::Medic) job="Paramedic";
    else if (dress==npc::Dress::Worker) job="Industrial worker";
    else if (dress==npc::Dress::Technician) job="Technician";
    else if (dress==npc::Dress::Garrison || dress==npc::Dress::Soldier) job="Military personnel";
    else if (dress==npc::Dress::Beach && (v.look&128)) job=(v.look&8) ? "Bartender" : "Lifeguard";
    // Apparent age by cast.txt tile identity. Duty and leisure pairs share an age.
    static constexpr unsigned years[] = {
        35,31,34,32,28,30,27,42,55,39,25,48,32,61,55,39,46,43,52,31,36,29,33,
        35,35,43,43,37,37,33,33,32,32,27,27,38,26,29,32,27,25,47,38,30,51,43,36,41,27,33,44,39,26,31
    };
    const unsigned age = face >= 0 && unsigned(face) < sizeof(years)/sizeof(*years)
        ? years[face] - 2u + (key>>8)%5u : 26u + ((key>>8)%18u);
    constexpr const char* districts[] = {"North Quay","Shoreside","East Bay","Old Town","Harbor Heights","Cedar Hills"};
    std::string home = c.apartment ? "Tower  /  Apt "+std::to_string(c.apartment)
        : c.home ? std::to_string(1+((c.home-1)/8)%240)+" "+streets[(c.home-1)%8] : std::string(districts[(key>>16)%6]);
    const char* activity = v.pose == npc::Pose::Walk ? "Walking" : v.pose == npc::Pose::Run ? "Running" :
        v.pose == npc::Pose::Sit ? "Seated" : v.pose == npc::Pose::Work ? "Working" :
        v.style==13 ? "Dancing" : v.style==14 ? "DJ set" : "Standing";
    using Reaction=npc::town::Reaction;
    if (c.reaction==Reaction::Talk || c.reaction==Reaction::Listen) activity="In conversation";
    else if (c.reaction==Reaction::Greet) activity="Greeting";
    else if (c.reaction==Reaction::Queue) activity="In line";
    else if (c.reaction==Reaction::Bump) activity="Startled";
    std::string social=activity;
    using Group=npc::town::Group;
    if (c.group==Group::Family) social+="  /  With family";
    if (c.group==Group::Friends) social+="  /  With friends";
    if (c.group==Group::Couple) social+="  /  With partner";
    return {c.resident ? "RESIDENT" : "VISITOR",
        std::string(names[key%32])+" "+families[family%32],
        std::to_string(age)+" yrs    /    "+job, "Home    "+home,social};
}
inline Card vehicle(const Target& t) {
    struct Car { const char *name, *body; };
    static constexpr Car types[] = {
        {"Veloce S9","Sports coupe"},{"Orlen Astra","Saloon"},{"Arden Ridge","Pickup"},
        {"Miro Pico","Hatchback"},{"Orlen Via","Estate"},{"Arden Vista","SUV"},
        {"Vale Cargo","Panel van"},{"Veloce Alba","Roadster"},{"Vale Atlas","Truck"},
        {"Vale Responder","Ambulance"},{"Vale Quarry","Tipper"},{"Vale Metro","Shuttle bus"},
        {"Canyon V8","Muscle car"},{"Arden Trail","Off-road vehicle"},
        {"Vale Recovery","Tow truck"},{"Vale Compact","Road roller"},{"Orlen Interceptor","Police patrol"},
        {"Arden Sentinel","Military police"},{"Vale Bastion","Armoured carrier"},
        {"Veloce Strada","Wedge coupe"},{"Miro Faro R","Rally hatchback"},
        {"Orlen Quill","Sport estate"},{"Arden Mesa","Trail SUV"},{"Veloce Luma","Open speedster"},
        {"Utility vehicle","Fleet vehicle"}};
    static_assert(npc::kStrada==npc::kArmourModel+1 && std::size(types)==npc::kRoadModelEnd+1);
    const auto& car=types[t.model>=0 && t.model<npc::kRoadModelEnd ? t.model : int(npc::kRoadModelEnd)];
    const float speed = std::abs(t.speed);
    const char* owner=t.model==npc::kMilitaryModel ? "Military Police" : t.model==npc::kArmourModel ? "Island Army" :
        t.patrol ? "Island Police" : t.model==npc::kBus ? "Island Transit" :
        t.model==npc::kAmbulance ? "Medical Services" : t.vehicle_id==-2 ? "Your vehicle" :
        t.vehicle_id==-3 ? "Other player" : "Private registration";
    return {"VEHICLE",car.name,t.patrol && t.model<npc::kMilitaryModel ? "Police patrol" : car.body,
        std::to_string(int(speed*3.6f+.5f))+" km/h   /   "+(speed>.35f ? "Moving" : "Stationary"),owner};
}
inline void show_access(Card& card, const car_access::Target& target, bool on_foot,
                        const std::string& key, float progress) {
    using car_access::Mode;
    const auto mode = target.mode;
    const bool ready = on_foot && target.within();
    card.tint = IM_COL32(255,132,126,255);
    card.status = "LOCKED";
    card.hint = "No access";
    if (mode == Mode::Open || mode == Mode::Passenger) {
        card.unlocked = true;
        card.status = mode == Mode::Open ? "UNLOCKED" : "PASSENGER";
        card.tint = IM_COL32(128,244,192,255);
        card.hint = ready ? key + (mode == Mode::Open ? "  Drive" : "  Ride") : on_foot ? "Move closer" : "";
    } else if (mode == Mode::Hackable) {
        card.tint = IM_COL32(255,201,101,255);
        card.progress = ready ? progress : 0.f;
        card.status = card.progress > 0 ? "HACKING" : "HACKABLE";
        card.hint = !on_foot ? "" : !ready ? "Move closer" : card.progress > 0 ?
                    std::to_string(int(card.progress*100))+"%" : "Hold "+key+"  /  1.5 s";
    } else if (mode == Mode::Moving) {
        card.hint = "Moving";
    } else if (mode == Mode::Unavailable || mode == Mode::None) {
        card.hint = "Unavailable";
    }
}
struct Site { glm::vec3 point; const char *name,*category,*detail; };
inline constexpr Site sites[] = {
    {{1795,70.8f,4182},"Cafe Mare","Coffee & bakery","Hotel terrace"},
    {{1813,70.8f,4182},"Tide Bar","Cocktail bar","Hotel terrace"},
    {{1831,70.8f,4182},"Chandlery","Seafood bistro","Hotel terrace"},
    {{1849,70.8f,4182},"Port Market","Fresh produce","Hotel terrace"},
    {{2251,31,4451},"Marea","Container vessel","Berth 02"},
    {{2234,43,4425},"Port Shoreside","Gantry crane","Freight terminal"}};
inline void waypoint(ImDrawList* dl, ImFont* font,float w,float h,const Scan& scan,glm::vec2 dest) {
    const glm::vec2 delta=dest-glm::vec2(scan.eye.x,scan.eye.z);
    const auto clip=scan.vp*glm::vec4(delta.x,0,delta.y,0);
    const float s=hud::scale(h);
    const float x=clip.w>.01f ? std::clamp(clip.x/clip.w,-.82f,.82f) : (clip.x<0 ? -.82f : .82f);
    const ImVec2 c((1+x)*w*.5f,h*.205f);
    const ImU32 pink=IM_COL32(255,170,214,254);
    const float a=std::atan2(clip.x*scan.aspect,clip.w);
    auto point=[&](float theta,float r){return ImVec2(c.x+std::sin(theta)*r*s,c.y-std::cos(theta)*r*s);};
    dl->AddCircleFilled(c,18*s,IM_COL32(12,21,30,190),24);
    dl->AddTriangleFilled(point(a,12),point(a+2.55f,10),point(a-2.55f,10),pink);
    char metres[32];
    std::snprintf(metres,sizeof(metres),"%.0f m",double(glm::length(delta)));
    hud::text(dl,font,18*s,{c.x-font->CalcTextSizeA(18*s,1e6f,0,metres).x*.5f,c.y+19*s},pink,metres);
}
inline void draw(ImDrawList* dl, ImFont* font, ImFont* bold, float w, float h,
                 const Card* card, ImVec2 anchor, float distance, float now) {
    const float s=std::min({hud::scale(h),h/400.f,w/550.f});
    const ImU32 white=hud::kText, accent=IM_COL32(128,244,218,250);
    const ImVec2 mid(w*.5f,h*.5f);
    const float r=(card ? 25.f : 34.f)*s;
    for (int i=0;i<4;++i) {
        const float a=1.5707963f*i;
        dl->PathArcTo(mid,r,a+.46f,a+1.11f,10);
        dl->PathStroke(card?accent:white,0,1.65f*s);
    }
    const float a=std::fmod(now*2.7f,6.2831853f);
    dl->PathArcTo(mid,r+5*s,a,a+.78f,12);
    dl->PathStroke(accent,0,2*s);
    const float x=w*.5f-54*s,y=h*.086f;
    dl->AddRectFilled({x,y},{x+108*s,y+29*s},IM_COL32(9,18,23,176),14*s);
    dl->AddCircleFilled({x+15*s,y+14*s},(3.2f+.45f*std::sin(now*3))*s,accent,12);
    hud::text(dl,font,15*s,{x+27*s,y+6*s},white,"AR   /   LIVE");
    if (!card) return;
    const float width=std::min(w*.39f,340*s);
    const float left=std::min(w-width-16*s,mid.x+std::max(80*s,w*.112f));
    const float height=(card->status.empty() ? 178.f : 221.f)*s;
    const float top=std::clamp(anchor.y-119*s,.18f*h,.76f*h-height);
    dl->AddLine(anchor,{left-25*s,top+36*s},accent,1.2f*s);
    dl->AddLine({left-25*s,top+36*s},{left,top+36*s},accent,1.2f*s);
    dl->AddCircle(anchor,5*s,accent,16,1.8f*s);
    dl->AddRectFilled({left,top},{left+width,top+height},IM_COL32(9,17,23,199),9*s);
    dl->AddRect({left,top},{left+width,top+height},IM_COL32(192,240,240,90),9*s);
    auto line=[&](ImFont* f,float y0,float px,ImU32 col,const std::string& str) {
        const float measured=f->CalcTextSizeA(px*s,1e6f,0,str.c_str()).x;
        const float size=px*s*std::min(1.f,(width-36*s)/std::max(1.f,measured));
        hud::text(dl,f,size,{left+18*s,top+y0*s},col,str.c_str());
    };
    line(font,13,16,accent,card->type);
    char range[32];
    std::snprintf(range,sizeof(range),"%.1f m",double(distance));
    hud::text(dl,font,16*s,{left+width-77*s,top+13*s},white,range);
    line(bold,38,30,white,card->title);
    line(font,76,19,white,card->first);
    line(font,103,19,hud::kSoft,card->second);
    dl->AddLine({left+18*s,top+135*s},{left+width-18*s,top+135*s},hud::kLine,1.f);
    line(font,146,17,accent,card->third);
    if (card->status.empty()) return;
    const float cy=top+196*s, cx=left+26*s, edge=left+width-18*s;
    const ImU32 tint=card->tint;
    dl->AddRectFilled({left+9*s,cy-18*s},{left+width-9*s,cy+17*s},IM_COL32(3,10,16,175),5*s);
    const float shackle=cx+(card->unlocked ? 7.f : 0.f)*s;
    dl->PathArcTo({shackle,cy-3*s},4.2f*s,3.141593f,6.283186f,10);
    dl->PathStroke(tint,0,2*s);
    dl->AddLine({shackle-4.2f*s,cy-3*s},{shackle-4.2f*s,cy},tint,2*s);
    dl->AddRectFilled({cx-7*s,cy-2*s},{cx+7*s,cy+8*s},tint,2*s);
    dl->AddCircleFilled({cx,cy+2.5f*s},1.6f*s,IM_COL32(9,17,23,255),8);
    auto fit = [&](const std::string& word,float space) {
        return 17*s*std::min(1.f,space/std::max(1.f,font->CalcTextSizeA(17*s,1e6f,0,word.c_str()).x));
    };
    const float label_size=fit(card->status,width*.52f-44*s);
    hud::text(dl,font,label_size,{left+44*s,cy-label_size*.52f},tint,card->status.c_str());
    const float hint_size=fit(card->hint,width*.48f-24*s);
    const float tw=font->CalcTextSizeA(hint_size,1e6f,0,card->hint.c_str()).x;
    hud::text(dl,font,hint_size,{edge-tw,cy-hint_size*.52f},white,card->hint.c_str());
    if (card->progress>0) {
        const float x0=left+18*s;
        dl->AddLine({x0,cy+15*s},{edge,cy+15*s},hud::kLine,2*s);
        dl->AddLine({x0,cy+15*s},{x0+(edge-x0)*card->progress,cy+15*s},tint,2*s);
    }
}
} // namespace vibe::arhud
