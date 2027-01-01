// The in-game HUD: health (bottom left), cash (top right), the weapon bar (bottom centre), the
// air strike's state under the crosshair, frame rate + clock + weather (top left).
// Drawn with ImGui draw lists in the HUD fonts loaded by init_imgui
// (ui_setup.cpp: font_hud_ / font_hud_big_, Bahnschrift from Windows).
// The look (colours, panels, text shadow) is ui/hud_style.h, shared by every HUD drawer.
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/hud.h"
#include "engine/vk_engine/systems/charter.h"
#include "engine/vk_engine/systems/story.h"
#include "engine/vk_engine/systems/talk.h"
#include "engine/vk_engine/systems/custody.h"
#include "engine/vk_engine/systems/car_seats.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/state/multiplayer.h"
#include "engine/vk_engine/state/car_traffic.h"
#include "engine/vk_engine/state/fsr3.h"
#include "engine/vk_engine/state/dlss.h"
#include "engine/vk_engine/hud_mode.h"
#include "engine/vk_engine/state/tps.h"
#include "engine/vk_engine/state/airfield.h"
#include "engine/police_station.h"
#include "engine/vk_engine/ui/hud_style.h"
#include "game/minigame.h"
#include "game/wanted.h"
#include "engine/net/net.h"
#include "npc/npc.h"
#include "engine/vk_engine/ui/ar_glasses.h"
#include "engine/vk_engine/state/people.h"
#include "engine/vk_engine/state/jeep.h"
#include <cstdlib>
#include "engine/vk_engine/ui/pedestrian_debug.h"
#include "engine/vk_engine/ui/encounters.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/town_voice.h"

#include <imgui.h>
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include "engine/vk_engine/player/gun_fx_api.h"   // the magazine readout (2026-12-13)
#include "engine/hurt_mark.h"

namespace vibe {

bool ar_destination(glm::vec2& point);
long long& player_cash();      // (race_game.cpp: the one wallet)
void wanted_local(int& stars, bool& searching, uint32_t self, bool authority);      // (wanted_world.cpp)
struct CustodyHud { float black = 0.0f, dim = 0.0f; std::string title, clock, prompt, line; };
bool custody_hud(CustodyHud& h);                                                     // (people/custody_world.cpp: arrested - the dimmed moment and its caption, the fade, the officer's words)

namespace {
// What the HUD remembers between frames (one local player).
struct GameHudMemo {
    game::encounter::Conversation conversation{uint32_t(glfwGetTimerValue())};
    bool ar_on = std::getenv("VIBE_TEST_AR") != nullptr;
    float shown_hp = -1.0f;        // the health bar's trailing part: eases down to the health after a blow
    float hit_t = -100.0f;         // when health last dropped
    int sel = -1;                  // the weapon bar's choice last frame (weapon, holstered, light)
    float sel_t = -100.0f;         // when it last changed: the bar shows for kBarShow s, then fades
    long long cash = 0;            // the wallet last frame
    bool cash_known = false;
    long long delta = 0;           // the last change of the wallet, shown under it as it fades
    float delta_t = -100.0f;
    hurt_mark::Ring hurt;          // where the shots that hit came from (engine/hurt_mark.h)
    uint32_t hits = 0;             // body_hit_seq_ last frame
    bool hits_known = false;
};
GameHudMemo& memo() { static GameHudMemo m; return m; }
// THE NOTICE (2026-12-09): one short line under the crosshair for a few seconds ("POLICE VEHICLE - LOCKED", a car
// towed) - hud_notice from anywhere on the main thread; the newest replaces the one shown.
struct Notice { std::string text; float until = -1.0f; };
Notice& notice() { static Notice n; return n; }
// Hit: a blade on the ring toward who fired, and the picture's edges flush, most on his side (engine/hurt_mark.h).
void draw_hurt(ImDrawList* dl, const hurt_mark::Ring& ring, glm::vec3 fwd, float W, float H) {
    const ImVec2 c(0.5f * W, 0.5f * H);
    glm::vec4 red(0.0f);
    for (const hurt_mark::Mark& k : ring.m) {
        const float a = hurt_mark::strength(k.age);
        if (a <= 0.0f) continue;
        const float b = hurt_mark::bearing(k.from, fwd);
        red = glm::max(red, hurt_mark::edges(b) * a);
        constexpr int kSeg = 14;
        constexpr float kHalf = 0.30f;                       // (rad: 17 degrees to either side, thinning to nothing)
        const float r0 = 0.205f * H, thick = 0.018f * H;
        for (int i = 0; i < kSeg; ++i) {
            const float u0 = -1.0f + 2.0f * float(i) / kSeg, u1 = -1.0f + 2.0f * float(i + 1) / kSeg;
            auto at = [&](float u, float out) {
                const float ang = b + u * kHalf, r = r0 + out * thick * (1.0f - u * u);
                return ImVec2(c.x + r * std::sin(ang), c.y - r * std::cos(ang));
            };
            const ImVec2 q[4] = { at(u0, 0.0f), at(u0, 1.0f), at(u1, 1.0f), at(u1, 0.0f) };
            dl->AddConvexPolyFilled(q, 4, hud::fade(hud::kBad, 0.85f * a));
        }
    }
    if (glm::max(glm::max(red.x, red.y), glm::max(red.z, red.w)) <= 0.0f) return;
    const float ex = 0.17f * W, ey = 0.20f * H;
    auto col = [](float k) { return IM_COL32(150, 12, 8, int(120.0f * glm::clamp(k, 0.0f, 1.0f))); };
    const ImU32 none = IM_COL32(150, 12, 8, 0);
    dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(ex, H), col(red.x), none, none, col(red.x));
    dl->AddRectFilledMultiColor(ImVec2(W - ex, 0), ImVec2(W, H), none, col(red.y), col(red.y), none);
    dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(W, ey), col(red.z), col(red.z), none, none);
    dl->AddRectFilledMultiColor(ImVec2(0, H - ey), ImVec2(W, H), none, none, col(red.w), col(red.w));
}
constexpr float kBarShow = 3.0f, kBarFade = 0.6f, kDeltaShow = 2.2f;
}  // namespace

void hud_notice(const char* text, float seconds) {
    notice().text = text ? text : "";
    notice().until = static_cast<float>(glfwGetTime()) + seconds;
}

void HudSys::draw_game_hud() {
    pedestrian_debug(eng.npc_.get(),eng.npc_views_,eng.player_.position,eng.player_.yaw);
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const float W = io.DisplaySize.x, H = io.DisplaySize.y;
    const float s = hud::scale(H);
    ImFont* fs = eng.font_hud_ ? eng.font_hud_ : ImGui::GetFont();
    ImFont* fb = eng.font_hud_big_ ? eng.font_hud_big_ : ImGui::GetFont();
    const float now = static_cast<float>(glfwGetTime());
    GameHudMemo& m = memo();
    eng.ar_vehicle_ = {};

    const ImU32 kDim    = IM_COL32(190, 196, 205, 220);
    auto size_of = [&](ImFont* f, float px, const char* t) { return f->CalcTextSizeA(px, 1e9f, 0.0f, t); };
    auto text = [&](ImFont* f, float px, ImVec2 p, ImU32 col, const char* t) { hud::text(dl, f, px, p, col, t); };
    // Letter-spaced small caps label (the frame rate's block).
    auto label = [&](ImVec2 p, ImU32 col, const char* t) { hud::spaced(dl, fs, 17.0f * s, p, col, t); };

    const HudSet hs = hud_set();
    if (!hs.cash) {
        m.conversation.stop(now);
        town_voice::update(eng.world_sound_.get(),0,{});
    }

    // ---------------- busted (people/custody_world.cpp): the picture dimmed to grey with the caption, then black under
    //                  everything else; the booking officer's words at the bottom ----------------
    if (CustodyHud ch; custody_hud(ch)) {
        if (ch.dim > 0.003f) dl->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(W, H), IM_COL32(96, 100, 104, int(150.0f * glm::clamp(ch.dim, 0.0f, 1.0f))));
        if (ch.black > 0.003f) dl->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(W, H), IM_COL32(0, 0, 0, int(255.0f * glm::clamp(ch.black, 0.0f, 1.0f))));
        const float a = 1.0f - glm::clamp(ch.black, 0.0f, 1.0f);
        float y = 0.40f * H;
        if (!ch.title.empty()) {
            const float size = 84.0f * s;
            const float tw = hud::spaced_w(fb, size, ch.title.c_str());
            const float x = 0.5f * (W - tw), mid = y + size * 0.53f;
            const float edge = std::min(W * 0.49f, tw * 0.5f + 134.0f * s);
            const ImU32 shade = hud::fade(IM_COL32(13, 16, 23, 218), a);
            for (float side : {-1.0f, 1.0f}) {
                const float end = W * 0.5f + side * edge;
                const float inner = W * 0.5f + side * (tw * 0.5f + 18.0f * s);
                dl->AddRectFilledMultiColor(ImVec2(std::min(end, W * 0.5f), y - 10*s),
                    ImVec2(std::max(end, W * 0.5f), y + size + 16*s),
                    side < 0 ? 0 : shade, side < 0 ? shade : 0, side < 0 ? shade : 0, side < 0 ? 0 : shade);
                dl->AddLine(ImVec2(inner, mid), ImVec2(end, mid), hud::fade(hud::kBad, a), 3*s);
            }
            hud::spaced(dl, fb, size, ImVec2(x, y + 4*s), hud::fade(IM_COL32(38, 6, 12, 255), a), ch.title.c_str());
            hud::spaced(dl, fb, size, ImVec2(x, y), hud::fade(IM_COL32(255, 91, 77, 255), a), ch.title.c_str());
            y += 118.0f * s;
        }
        if (!ch.clock.empty()) {
            const ImVec2 cw = size_of(fb, 56.0f * s, ch.clock.c_str());
            text(fb, 56.0f * s, ImVec2(0.5f * (W - cw.x), y), hud::fade(hud::kText, a), ch.clock.c_str());
            y += 66.0f * s;
        }
        if (!ch.prompt.empty()) {
            const float pw = hud::spaced_w(fs, 17.0f * s, ch.prompt.c_str());
            hud::spaced(dl, fs, 17.0f * s, ImVec2(0.5f * (W - pw), y), hud::fade(hud::kSoft, a), ch.prompt.c_str());
        }
        if (!ch.line.empty()) {
            const ImVec2 lw = size_of(fs, 22.0f * s, ch.line.c_str());
            text(fs, 22.0f * s, ImVec2(0.5f * (W - lw.x), 0.82f * H), hud::fade(hud::kText, a), ch.line.c_str());
        }
    } else if (eng.state_ == State::Playing && (hud_mode()==HudMode::OnFoot || hud_mode()==HudMode::Driving)) {
        // The glasses stay with the player even when death or arrest clears the inventory.
        if (!io.WantTextInput && !ImGui::IsAnyItemActive() && ImGui::IsKeyPressed(ImGuiKey_GraveAccent,false))
            m.ar_on = !m.ar_on;
        if (m.ar_on && W>0 && H>0) {
            const glm::vec3 eye=eng.current_frame_view_.eye_pos;
            arhud::Scan scan{eye,eng.last_view_proj_,W/H};
            for (size_t i=0;i<eng.npc_views_.size();++i) {
                const auto& v=eng.npc_views_[i];
                if (v.hidden) continue;
                if (v.kind==npc::Kind::Person)
                    scan.consider(v.pos+glm::vec3(0,v.pose==npc::Pose::Sit ? .63f : 1.15f,0),-1,int(i),v.speed);
                else if (v.kind==npc::Kind::Car) {
                    const bool patrol = (v.style & npc::kCarPolice)!=0;
                    const bool bus = (v.style & npc::kCarBus)!=0;
                    const int model = bus ? int(npc::kBus) : patrol ? npc::response_model(v.look) : npc::car_show_kind(v.look);
                    auto point = v.pos + glm::vec3(0,.84f,0);
                    // At the door of a long vehicle the centre can be off screen.
                    if (glm::distance(eye,v.pos)<12.f) {
                        const auto& size = npc::kCarKind[bus ? int(npc::kBus) : npc::car_kind(v.look)];
                        const float sn=std::sin(v.yaw), cs=std::cos(v.yaw);
                        const glm::mat4 body({cs,0,sn,0},{0,1,0,0},{-sn,0,cs,0},{v.pos,1});
                        const int chassis = npc::car_wire_kind(model);
                        const bool low = chassis==npc::kRoadster || chassis==npc::kSportsCar;
                        point=scan.car_point(body,{0,low ? .66f : .84f,0},
                                             {size.half_w*.78f,low ? .31f : .63f,size.half_l*.78f});
                    }
                    scan.consider(point,model,-1,v.speed,patrol,-1,int(i));
                }
            }
            for (size_t slot=0;slot<eng.jeep_all_.size();++slot) {
                const auto* c=eng.jeep_all_[slot];
                if (!c || !c->posed || (c==eng.jeep_ && eng.jeep_driving())) continue;
                const glm::vec3 centre(c->st.body[3]);
                if (glm::distance(centre,eye)>58.f) continue;
                float hx,z0,z1;
                c->body_box(hx,z0,z1);
                const int model=eng.sys<CarSeatsSys>().car_wire_kind(*c);
                // Open roadsters have no roof above the seats.
                const int chassis=npc::car_wire_kind(model);
                const bool low=chassis==npc::kRoadster || chassis==npc::kSportsCar;
                const auto point=scan.car_point(c->st.body,{0,c->wheel_pos[0].y+(low ? .38f : .65f),(z0+z1)*.5f},
                                                {hx*.8f,low ? .31f : .68f,(z1-z0)*.39f});
                scan.consider(point,model,-1,glm::length(c->st.velocity),model==npc::kPoliceCar,-1,c->net_mine ? -2 : c->net_owner ? -3 : -1,int(slot));
            }
            eng.sys<PackagesSys>().ar_parked(scan);
            for (size_t i=0;i<std::size(arhud::sites);++i)
                scan.consider(arhud::sites[i].point,-1,-1,0,false,int(i));
            arhud::Card data;
            ImVec2 anchor(W*.5f,H*.5f);
            float distance=0;
            for (int i=0;i<scan.count;++i) {
                const auto& t=scan.targets[i];
                if (!eng.sys<CustodySys>().sight_clear(eye,t.point,t.person>=0 ? .12f : t.place>=0 ? 1.1f : 1.4f)) continue;
                if (t.person>=0) {
                    const auto& v = eng.npc_views_[size_t(t.person)];
                    const auto look = people_look(((uint32_t(v.id)<<8) | uint32_t(v.look))+1u, uint8_t(npc::dress_of(v.look)));
                    data=arhud::resident(v, look.mh);
                }
                else if (t.place>=0) {
                    const auto& site=arhud::sites[t.place];
                    data={"PLACE",site.name,site.category,site.detail,"Island directory"};
                } else {
                    auto vehicle=t;
                    // In a full traffic pool a sibling body may have been lent to this car.
                    if (t.vehicle_id>=0 && !t.patrol && t.model!=npc::kBus)
                        for (const auto& c : eng.npc_cars_) if (c.agent==t.vehicle_id && c.car) {
                            vehicle.model=eng.sys<CarSeatsSys>().car_wire_kind(*c.car);
                            break;
                        }
                    data=arhud::vehicle(vehicle);
                    const auto access = t.fleet >= 0 ? eng.sys<CarSeatsSys>().fleet_access(t.fleet) :
                                        t.vehicle_id >= 0 ? eng.sys<CarSeatsSys>().npc_access(t.vehicle_id) :
                                        eng.sys<CarSeatsSys>().parked_access(t.point);
                    const bool on_foot = hud_mode()==HudMode::OnFoot && !eng.terrain_edit_mode_ &&
                                         !io.WantTextInput && !ImGui::IsAnyItemActive();
                    if (on_foot) {
                        eng.ar_vehicle_ = access;
                        eng.ar_vehicle_frame_ = eng.frame_number_;
                    }
                    arhud::show_access(data,access,on_foot,bind_label(Action::Use),
                                       eng.ar_hold_.pending.same(access) ? eng.ar_hold_.progress() : 0.f);
                    if (t.vehicle_id>=0 && !t.patrol && t.model!=npc::kBus) {
                        for (const auto& rider:eng.npc_views_) {
                            if (rider.kind!=npc::Kind::Person || !rider.hidden || rider.car!=eng.npc_views_[size_t(t.vehicle_id)].id || rider.seat!=0) continue;
                            data.third="Driver   "+arhud::resident(rider).title;
                            break;
                        }
                    }
                }
                const auto q=eng.last_view_proj_*glm::vec4(t.point,1);
                anchor={(q.x/q.w*.5f+.5f)*W,(q.y/q.w*.5f+.5f)*H};
                distance=t.distance;
                break;
            }
            glm::vec2 destination;
            if (ar_destination(destination))
                arhud::waypoint(dl,fs,W,H,scan,destination);
            arhud::draw(dl,fs,fb,W,H,distance>0 ? &data : nullptr,anchor,distance,now);
        }
    }

    // ---------------- hit: from where ----------------
    if (!m.hits_known) { m.hits = eng.body_hit_seq_; m.hits_known = true; }
    if (m.hits != eng.body_hit_seq_) { m.hits = eng.body_hit_seq_; hurt_mark::add(m.hurt, eng.body_hit_dir_); }
    hurt_mark::step(m.hurt, io.DeltaTime);
    draw_hurt(dl, m.hurt, eng.player_.forward(), W, H);

    // ---------------- health (bottom left): a small panel, the number, a thin bar ----------------
    if (hs.health) {
        const float hp = glm::clamp(eng.mp_->health, 0.0f, 100.0f);
        if (m.shown_hp < 0.0f || hp > m.shown_hp) m.shown_hp = hp;
        if (hp < m.shown_hp - 0.01f && now - m.hit_t > 0.45f) m.shown_hp = std::max(hp, m.shown_hp - io.DeltaTime * 60.0f);   // (the lost part runs out after a beat)
        static float last_hp = hp;
        if (hp < last_hp - 0.01f) m.hit_t = now;
        last_hp = hp;
        const float x0 = hud::kHealthLeft * s, y1 = H - hud::kHealthBottom * s, y0 = y1 - hud::kHealthH * s, x1 = x0 + 250.0f * s;
        const bool low = hp <= 30.0f;
        const float hit = glm::clamp(1.0f - (now - m.hit_t) / 0.6f, 0.0f, 1.0f);
        hud::panel(dl, ImVec2(x0, y0), ImVec2(x1, y1), s);
        if (hit > 0.0f) dl->AddRect(ImVec2(x0, y0), ImVec2(x1, y1), hud::fade(hud::kBad, hit), 6.0f * s, 0, 1.5f * s);
        const float pulse = low ? 0.6f + 0.4f * std::sin(now * 6.0f) : 1.0f;
        const ImU32 hc = low ? hud::fade(hud::kBad, pulse) : hud::kText;
        // a small heart
        const float cy = 0.5f * (y0 + y1), cx = x0 + 24.0f * s, r = 4.3f * s;
        const ImU32 cc = low ? hud::fade(hud::kBad, pulse) : hud::kSoft;
        dl->AddCircleFilled(ImVec2(cx - 0.8f * r, cy - 0.45f * r), r, cc, 16);
        dl->AddCircleFilled(ImVec2(cx + 0.8f * r, cy - 0.45f * r), r, cc, 16);
        dl->AddTriangleFilled(ImVec2(cx - 1.72f * r, cy - 0.1f * r), ImVec2(cx + 1.72f * r, cy - 0.1f * r), ImVec2(cx, cy + 1.75f * r), cc);
        char num[16];
        std::snprintf(num, sizeof(num), "%d", int(std::ceil(hp)));
        const ImVec2 ns = size_of(fb, 38.0f * s, num);
        text(fb, 38.0f * s, ImVec2(x0 + 44.0f * s, cy - 0.5f * ns.y), hc, num);
        // the bar: a hairline track, the health in white (red when low), the part just lost in red
        const float bx0 = x0 + 118.0f * s, bx1 = x1 - 18.0f * s, bh = 4.0f * s;
        const float f = hp / 100.0f, fl = m.shown_hp / 100.0f;
        dl->AddRectFilled(ImVec2(bx0, cy - 0.5f * bh), ImVec2(bx1, cy + 0.5f * bh), hud::kLine, 2.0f * s);
        if (fl > f) dl->AddRectFilled(ImVec2(bx0 + (bx1 - bx0) * f, cy - 0.5f * bh), ImVec2(bx0 + (bx1 - bx0) * fl, cy + 0.5f * bh), hud::fade(hud::kBad, 0.85f), 2.0f * s);
        if (f > 0.0f) dl->AddRectFilled(ImVec2(bx0, cy - 0.5f * bh), ImVec2(bx0 + (bx1 - bx0) * f, cy + 0.5f * bh), low ? hc : hud::kText, 2.0f * s);
    }

    // ---------------- cash (top right): the amount alone; a change shows as +$15 / -$3 under it ----------------
    if (hs.cash) {
        const long long cash = player_cash();
        if (!m.cash_known) { m.cash = cash; m.cash_known = true; }
        if (cash != m.cash) { m.delta = (now - m.delta_t < kDeltaShow ? m.delta : 0) + (cash - m.cash); m.delta_t = now; m.cash = cash; }
        const float since = now - m.delta_t;
        const std::string t = game::minigame::cash_text(cash);
        const float px = 30.0f * s;
        const ImVec2 ts = size_of(fb, px, t.c_str());
        const float x1 = W - 34.0f * s, y = 28.0f * s;
        // the amount: tinted for a moment after a change, and a small lift
        const float tick = glm::clamp(1.0f - since / 0.7f, 0.0f, 1.0f);
        const ImU32 tint = m.delta >= 0 ? hud::kGood : hud::kBad;
        const ImU32 col = hud::mix(hud::kText, tint, 0.65f * tick);
        text(fb, px, ImVec2(x1 - ts.x, y - 3.0f * s * tick), col, t.c_str());
        if (since < kDeltaShow && m.delta != 0) {
            const float a = glm::clamp((kDeltaShow - since) / 0.6f, 0.0f, 1.0f);
            const std::string d = (m.delta > 0 ? "+" : "") + game::minigame::cash_text(m.delta);
            const float dpx = 20.0f * s;
            const ImVec2 ds = size_of(fs, dpx, d.c_str());
            hud::text(dl, fs, dpx, ImVec2(x1 - ds.x, y + ts.y + 2.0f * s + 10.0f * s * glm::clamp(since / 0.3f, 0.0f, 1.0f) - 10.0f * s), tint, d.c_str(), a);
        }
    }

    // ---------------- WANTED (top right, under the cash): six stars, the level's filled; they flash while the police
    //                  search (nobody sees the player) - wanted_world.cpp, game/wanted.h ----------------
    if (hs.cash) {
        int stars = 0; bool searching = false;
        wanted_local(stars, searching, eng.net_ ? eng.net_->id() : 0u, !eng.npc_ || !eng.npc_->replica());
        auto& conversation = m.conversation;
        if (!stars && !eng.sys<StorySys>().story_active() && !eng.sys<TalkSys>().talk_active() && !eng.jeep_driving() && !eng.fly_mode_ && now > notice().until) {
            const auto eye = eng.player_.eye_position();
            conversation.tick(now, eng.rt_.time_of_day, eye, eng.npc_views_,
                [&](const npc::View& v, glm::vec3 head, game::encounter::Context& context, bool starting) {
                    if (eng.npc_gone_[v.id] > 0 || eng.npc_injury_[v.id].person(v.id, v.look)) return false;
                    const auto body = std::find_if(eng.npc_bodies_.begin(), eng.npc_bodies_.end(), [&](const MpAvatar& a) {
                        return a.present && a.id == uint32_t(v.id) + 1u;
                    });
                    if (body == eng.npc_bodies_.end() || body->die) return false;
                    if (!starting) return true;
                    if (!eng.sys<CustodySys>().sight_clear(eye, head, .15f)) {
                        // The bar's collision box can reach above the worktop. Honour the
                        // talk prompt when facing the bartender across that counter.
                        if (v.style != 12 || glm::distance(eye, head) > 2.65f ||
                            glm::dot(head - eye, eng.player_.forward()) <= 0.f || !eng.sys<TalkSys>().talk_offered()) return false;
                    }
                    context.female = people_look(body->person, body->dress).female;
                    context.street = (body->dress & kDressStreet) != 0 && !dress_is_club(body->dress);
                    if (v.pose == npc::Pose::Stand && eng.npc_ && v.style < 5) {
                        glm::vec3 kerb;
                        float yaw;
                        for (int i = 0; eng.npc_->bus_stop(i, kerb, yaw); ++i) {
                            if (glm::distance(kerb, v.pos) < 6.f) { context.bus = true; break; }
                        }
                    }
                    context.rain = v.pose == npc::Pose::Walk && eng.env_->rain > .15f &&
                                   eng.sys<CustodySys>().sight_clear(head, head + glm::vec3(0, 25.f, 0), .1f);
                    return true;
                });
        } else conversation.stop(now);
        // VIBE_TEST_SAY=<line>: the residents' lines from that one on, one every four seconds, two people in turn beside the player
        static const int say = std::getenv("VIBE_TEST_SAY") ? std::atoi(std::getenv("VIBE_TEST_SAY")) : 0;
        if (say > 0) {
            const int n = int(now / 4.0f);
            conversation.line = say + n % 63; conversation.end = now + 1.0f;
            conversation.resident = 100u + unsigned(n / 2 % 40) * 2u + unsigned(n & 1); conversation.view = -2 - (n & 1);
            conversation.woman = ((n / 2 + (n & 1) * (n / 4)) & 1) != 0;
            conversation.mouth = eng.player_.eye_position() + 2.0f * eng.player_.forward();
        }
        town_voice::update(eng.world_sound_.get(), conversation.line, conversation.mouth,
                           conversation.resident, conversation.view, conversation.woman);
        if (conversation.line) {
            const auto* line = town_voice::text(conversation.line);
            const float a = glm::clamp((conversation.end - now)*3.f, 0.f, 1.f);
            const float px = 21.f*s;
            const ImVec2 extent = size_of(fs, px, line);
            const ImVec2 p((W - extent.x)*.5f, H*.78f);
            dl->AddRectFilled(ImVec2(p.x-12*s,p.y-5*s), ImVec2(p.x+extent.x+12*s,p.y+extent.y+5*s),
                              hud::fade(IM_COL32(8,10,14,180),a), 5*s);
            text(fs, px, p, hud::fade(hud::kText,a), line);
        }
        static int shown = 0; static float up_t = -100.0f;
        if (stars > shown) up_t = now;
        shown = stars;
        if (stars > 0) {
            const float r = 11.0f * s, gap = 4.0f * s, x1 = W - 34.0f * s, cy = 28.0f * s + 30.0f * s + 26.0f * s;
            const float flash = searching ? 0.35f + 0.65f * (0.5f + 0.5f * std::cos(now * 6.5f)) : 1.0f;
            const float pop = glm::clamp(1.0f - (now - up_t) / 0.5f, 0.0f, 1.0f);      // (a new star: a moment larger)
            for (int i = 0; i < game::wanted::kMaxStars; ++i) {
                const bool on = i < stars;
                const float cx = x1 - r - float(game::wanted::kMaxStars - 1 - i) * (2.0f * r + gap);
                const float rr = r * (on && i == stars - 1 ? 1.0f + 0.35f * pop : 1.0f);
                ImVec2 p[10];
                for (int k = 0; k < 10; ++k) {
                    const float a = -1.5707963f + float(k) * 0.62831853f, q = (k & 1) ? rr * 0.45f : rr;
                    p[k] = ImVec2(cx + std::cos(a) * q, cy + std::sin(a) * q);
                }
                if (on) {
                    const ImU32 fill = hud::fade(IM_COL32(255, 214, 90, 255), flash), shadow = hud::fade(IM_COL32(0, 0, 0, 120), flash);
                    for (int k = 0; k < 10; ++k) dl->AddTriangleFilled(ImVec2(cx + 1.5f * s, cy + 1.5f * s), ImVec2(p[k].x + 1.5f * s, p[k].y + 1.5f * s), ImVec2(p[(k + 1) % 10].x + 1.5f * s, p[(k + 1) % 10].y + 1.5f * s), shadow);
                    for (int k = 0; k < 10; ++k) dl->AddTriangleFilled(ImVec2(cx, cy), p[k], p[(k + 1) % 10], fill);
                } else {
                    dl->AddPolyline(p, 10, hud::fade(IM_COL32(210, 216, 225, 150), 0.8f), ImDrawFlags_Closed, 1.3f * s);
                }
            }
        }
    }

    if (eng.tps_ && eng.state_ == State::Playing && hud_mode() == HudMode::OnFoot) {
        const auto& wing = eng.tps_->chute;
        if (globe::current().home && !eng.fly_mode_ && !wing.active && (!eng.net_ || eng.net_->role()!=net::Role::Client)) {
            auto& charter=eng.sys<CharterSys>();
            const auto& r=charter.seen();
            const bool stands=r.phase==npc::Regional::Stand;
            char caption[80]="";
            if (r.passenger && stands && r.t>=r.visit) std::snprintf(caption,sizeof caption,"LEAVE FLIGHT    /    AWAITING CLEARANCE");
            else if (r.passenger && stands) std::snprintf(caption,sizeof caption,"LEAVE FLIGHT    /    %s   %.0f s",r.field==npc::Regional::Home ? "TO NEO CITY" : "TO VIBE CITY",r.visit-r.t);
            // (in the air the prompts go once they have been read: the view is what one is there for)
            else if (charter.can_doze() && charter.prompts()) std::snprintf(caption,sizeof caption,"DOZE UNTIL THE DESCENT");
            else if (charter.can_jump() && charter.prompts()) std::snprintf(caption,sizeof caption,"JUMP FROM GH-08");
            else if (!r.passenger && eng.player_.on_ground && r.inside(eng.player_.position)) std::snprintf(caption,sizeof caption,"BOARD GH-08    /    %s",r.field==npc::Regional::Home ? "NEO CITY" : "VIBE CITY");
            if (caption[0]) hud::key_prompt(dl,fs,s,W*.5f,H*.67f,bind_label(Action::Use).c_str(),caption);
            if (r.passenger && !charter.dozing() && charter.prompts())
                hud::key_prompt(dl,fs,s,W*.5f,H*.73f,bind_label(Action::Crouch).c_str(),charter.seated() ? "STAND UP" : "WINDOW SEAT");
            if (const float shut=charter.dark_eyes(); shut>0) dl->AddRectFilled(ImVec2(0,0),ImVec2(W,H),IM_COL32(0,0,0,int(255*shut)));
        }
        if (eng.tps_->can_deploy)
            hud::key_prompt(dl,fs,s,W*.5f,H*.67f,bind_label(Action::Use).c_str(),"DEPLOY PARACHUTE");
        if (wing.active) {
            const float altitude = eng.tps_->chute_height;
            char instruments[128], keys[128];
            std::snprintf(instruments, sizeof instruments, "%s    %.0f m AGL     %.0f km/h AIR     %+.1f m/s",
                wing.fill < .98f ? "OPENING" : altitude < 6.f ? "FLARE" : "GLIDE", altitude, 3.6f*wing.airspeed, eng.player_.velocity.y);
            std::snprintf(keys, sizeof keys, "%s / %s  Steer       %s  Dive       %s  Brake / flare       %s  Release",
                bind_label(Action::Left).c_str(), bind_label(Action::Right).c_str(),
                bind_label(Action::Fwd).c_str(), bind_label(Action::Back).c_str(),bind_label(Action::Use).c_str());
            const float a = 17.f*s, b = 15.f*s, y = H - 80.f*s, x = W*.5f;
            const float w1 = size_of(fs,a,instruments).x, w2 = size_of(fs,b,keys).x;
            const float half = std::max(w1,w2)*.5f + 18.f*s;
            dl->AddRectFilled({x-half,y-10.f*s},{x+half,y+48.f*s},IM_COL32(6,15,23,186),7.f*s);
            text(fs,a,{x-w1*.5f,y},altitude < 6.f ? IM_COL32(255,195,94,255) : hud::kText,instruments);
            text(fs,b,{x-w2*.5f,y+23.f*s},hud::kSoft,keys);
        }
    }
    // ---------------- weapon bar (bottom centre) ----------------
    if (hs.weapon) {
        if (const int w = eng.sys<CustodySys>().weapon_pickup_focus().slot) {
            for (const auto& stand : police_station::stands) if (stand.slot == w) {
                char prompt[80];
                std::snprintf(prompt, sizeof(prompt), "PICK UP %s", stand.name);
                hud::key_prompt(dl,fs,s,W*.5f,H*.67f,bind_label(Action::Use).c_str(),prompt);
            }
        }
    }
    // Only the player's own slots, in wheel order, then the light.
    if (hs.weapon && !eng.inventory_.empty()) {
        const int sel = (eng.flashlight_on_ ? 100 : 0) + (eng.holstered_ ? 10 : 0) + eng.weapon_ + 128*int(eng.inventory_.slots());
        if (sel != m.sel) { m.sel = sel; m.sel_t = now; }
        static const bool keep = std::getenv("VIBE_TEST_HUD_BAR") != nullptr;      // VIBE_TEST_HUD_BAR=1: the weapon bar never fades (pictures)
        const float ba = keep ? 1.0f : glm::clamp(1.0f - (now - m.sel_t - kBarShow) / kBarFade, 0.0f, 1.0f);
        if (ba > 0.0f) {
            struct Slot { const char* key; const char* name; bool on; int cell; bool owned; };
            const bool held = !eng.flashlight_on_ && !eng.holstered_;
            const Slot slots[] = { { "2", "AIRSTRIKE", held && eng.weapon_ == 1, 1, eng.inventory_.has(1) },
                                   { "3", "RIFLE", held && eng.weapon_ == 2, 2, eng.inventory_.has(2) },
                                   { "4", "PISTOL", held && eng.weapon_ == 3, -1, eng.inventory_.has(3) },
                                   { "5", "ROOK", held && eng.weapon_ == 4, -2, eng.inventory_.has(4) },
                                   { "0", "HANDS", !eng.flashlight_on_ && eng.holstered_, 4, true },
                                   { "F", "LIGHT", eng.flashlight_on_, 3, eng.inventory_.starter } };
            const float tile = 56.0f * s, big = 64.0f * s, gap = 8.0f * s;
            float total = -gap;
            for (const Slot& sl : slots) if (sl.owned) total += (sl.on ? big : tile) + gap;
            float x = (W - total) * 0.5f;
            const float bottom = H - 30.0f * s;
            const ImTextureID tex = static_cast<ImTextureID>(eng.hud_icons_id_);
            for (const Slot& sl : slots) {
                if (!sl.owned) continue;
                const float sz = sl.on ? big : tile;
                const ImVec2 p0(x, bottom - sz), p1(x + sz, bottom);
                dl->AddRectFilled(p0, p1, hud::fade(sl.on ? IM_COL32(12, 14, 18, 175) : IM_COL32(12, 14, 18, 120), ba), 6.0f * s);
                dl->AddRect(p0, p1, hud::fade(sl.on ? IM_COL32(255, 255, 255, 210) : hud::kLine, ba), 6.0f * s, 0, (sl.on ? 1.5f : 1.0f) * s);
                const float pad = sz * 0.17f, drop = sz * 0.06f;      // (the icon a little low: the key stands in the corner above it)
                if (sl.cell < 0) {
                    const auto ink = hud::fade(sl.on ? hud::kText : IM_COL32(210,216,225,130),ba);
                    auto pt = [&](float x0,float y0) { return ImVec2(p0.x+sz*x0,p0.y+sz*y0); };
                    if (sl.cell == -2) {
                        dl->AddQuadFilled(pt(.09f,.53f),pt(.38f,.37f),pt(.48f,.47f),pt(.12f,.72f),ink);
                        dl->AddRectFilled(pt(.31f,.365f),pt(.65f,.52f),ink,2*s);
                        for (float y : {.37f,.434f}) dl->AddLine(pt(.42f,y),pt(.92f,y),ink,2.4f*s);
                        dl->AddCircle(pt(.45f,.534f),sz*.061f,ink,12,1.6f*s);
                    } else {
                    dl->AddRectFilled(pt(.19f,.32f),pt(.83f,.47f),ink,1.8f*s);
                    dl->AddQuadFilled(pt(.26f,.46f),pt(.46f,.46f),pt(.38f,.76f),pt(.20f,.76f),ink);
                    dl->AddRect(pt(.4f,.44f),pt(.59f,.59f),ink,2*s,0,1.5f*s);
                    }
                } else if (eng.hud_icons_id_) {
                    const float cells = 5.0f;   // (the atlas: one 256 px cell per slot, tools/hud/make_hands_icon.ps1)
                    const ImVec2 uv0(float(sl.cell) / cells, 0.0f), uv1(float(sl.cell + 1) / cells, 1.0f);
                    dl->AddImage(tex, ImVec2(p0.x + pad + 1.5f * s, p0.y + pad + drop + 1.5f * s), ImVec2(p1.x - pad + 1.5f * s, p1.y - pad + drop + 1.5f * s),
                                 uv0, uv1, hud::fade(IM_COL32(0, 0, 0, 110), ba));                                    // drop shadow
                    dl->AddImage(tex, ImVec2(p0.x + pad, p0.y + pad + drop), ImVec2(p1.x - pad, p1.y - pad + drop), uv0, uv1,
                                 hud::fade(sl.on ? hud::kText : IM_COL32(210, 216, 225, 130), ba));
                } else {
                    const ImVec2 ns = size_of(fs, 13.0f * s, sl.name);
                    hud::text(dl, fs, 13.0f * s, ImVec2(p0.x + (sz - ns.x) * 0.5f, p0.y + sz * 0.42f), sl.on ? hud::kText : hud::kMute, sl.name, ba);
                }
                // the key, small in the corner
                hud::text(dl, fs, 14.0f * s, ImVec2(p0.x + 5.0f * s, p0.y + 2.0f * s), sl.on ? hud::kText : hud::kMute, sl.key, ba);
                // the light's level on its tile
                if (sl.on && eng.flashlight_on_) {
                    char lv[8]; std::snprintf(lv, sizeof(lv), "%d/4", std::clamp(eng.flash_level_, 0, 3) + 1);
                    const ImVec2 ls = size_of(fs, 13.0f * s, lv);
                    hud::text(dl, fs, 13.0f * s, ImVec2(p1.x - ls.x - 5.0f * s, p1.y - ls.y - 2.0f * s), hud::kSoft, lv, ba);
                }
                // name of the weapon in the hand, above its tile
                if (sl.on) {
                    const float lw = hud::spaced_w(fs, 16.0f * s, sl.name);
                    hud::spaced(dl, fs, 16.0f * s, ImVec2(p0.x + (sz - lw) * 0.5f, p0.y - 24.0f * s), hud::kText, sl.name, ba);
                }
                x += sz + gap;
            }
        }
    }

    // ---------------- the magazine (bottom right; gunfire's look 2026-12-13, player/gun_fx.cpp): rounds left / its size ----------------
    if (hs.weapon && eng.inventory_.has(eng.weapon_) && eng.gun_in_hand() && gunfx_on()) {
        const gunfx::Ammo& am = gunfx_player_ammo(gunfx::player_slot(eng.weapon_));
        if (am.counted()) {
            const float x1 = W - hud::kHealthLeft * s, y1 = H - hud::kHealthBottom * s, y0 = y1 - hud::kHealthH * s, x0 = x1 - 190.0f * s;
            hud::panel(dl, ImVec2(x0, y0), ImVec2(x1, y1), s);
            const float cy = 0.5f * (y0 + y1);
            const bool low = am.left * 5 <= am.size;
            char num[16], cap[16];
            std::snprintf(num, sizeof(num), "%d", am.left);
            std::snprintf(cap, sizeof(cap), "/ %d", am.size);
            const ImVec2 ns = size_of(fb, 38.0f * s, num);
            text(fb, 38.0f * s, ImVec2(x0 + 22.0f * s, cy - 0.5f * ns.y), low ? hud::kBad : hud::kText, num);
            label(ImVec2(x0 + 30.0f * s + ns.x, cy - 2.0f * s), hud::kSoft, cap);
            const char* st = eng.body_reload_left_ > 0.0f ? "RELOADING" : am.empty() ? "PRESS R" : nullptr;
            if (st) { const float lw = hud::spaced_w(fs, 13.0f * s, st); hud::spaced(dl, fs, 13.0f * s, ImVec2(x1 - lw - 14.0f * s, y0 + 8.0f * s), am.empty() && eng.body_reload_left_ <= 0.0f ? hud::kBad : hud::kSoft, st); }
        }
    }

    // ---------------- the air strike's state, under the crosshair ----------------
    if (hs.weapon && eng.inventory_.has(1) && !eng.flashlight_on_) {
        const char* sub = nullptr; ImU32 sub_col = hud::kSoft;
        if (eng.tablet_in_hand()) {
            switch (eng.airstrike_.phase) {
            case 0:  sub = eng.airstrike_.aim_valid ? "CLICK TO MARK" : "AIM AT THE GROUND"; break;
            case 1:  sub = "STRIKE INBOUND"; sub_col = hud::kText; break;
            case 2:  sub = "BOMB AWAY"; sub_col = hud::kBad; break;
            default: sub = "STAND BY"; break;
            }
        } else if (eng.airstrike_.phase == 1) { sub = "STRIKE INBOUND"; sub_col = hud::kText; }
        else if (eng.airstrike_.phase == 2) { sub = "BOMB AWAY"; sub_col = hud::kBad; }
        if (sub) {
            const float lw = hud::spaced_w(fs, 15.0f * s, sub);
            hud::spaced(dl, fs, 15.0f * s, ImVec2(0.5f * (W - lw), 0.5f * H + 40.0f * s), sub_col, sub);
        }
    }

    if (eng.cars_x_ && eng.jeep_driving() && hud_mode()==HudMode::Driving &&
        eng.cars_x_->garage_visit.phase!=garage::Phase::Away) {
        const auto& visit=eng.cars_x_->garage_visit;
        const bool working=visit.phase==garage::Phase::Service;
        const bool done=visit.phase==garage::Phase::Complete;
        const float x=W*.5f-201*s, y=H*.125f, w=402*s;
        const ImU32 accent=working || done ? IM_COL32(95,236,202,255) : IM_COL32(255,195,65,255);
        dl->AddRectFilled({x,y},{x+w,y+88*s},IM_COL32(9,24,29,235),9*s);
        hud::spaced(dl,fs,15*s,{x+18*s,y+13*s},accent,"SOUTHSIDE AUTO REPAIR");
        text(fb,22*s,{x+18*s,y+37*s},hud::kText,visit.message());
        if (working || done) {
            const float length=w-36*s;
            dl->AddRectFilled({x+18*s,y+70*s},{x+w-18*s,y+75*s},IM_COL32(93,118,123,150),2*s);
            dl->AddRectFilled({x+18*s,y+70*s},{x+18*s+length*std::min(1.f,visit.elapsed/garage::Visit::seconds),y+75*s},accent,2*s);
        }
    }

    // ---------------- the notice (hud_notice), lower under the crosshair; fades out in its last half second ----------------
    if (const Notice& n = notice(); !n.text.empty() && now < n.until) {
        const float a = glm::clamp((n.until - now) / 0.5f, 0.0f, 1.0f);
        const float lw = hud::spaced_w(fs, 17.0f * s, n.text.c_str());
        hud::spaced(dl, fs, 17.0f * s, ImVec2(0.5f * (W - lw), 0.5f * H + 72.0f * s), hud::fade(hud::kText, a), n.text.c_str());
    }

    // ---------------- frame rate, clock, weather (top left) ----------------
    if (hs.status) {
        const float x0 = 34.0f * s, y0 = 26.0f * s;
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.0f", eng.ema_fps_);
        const ImU32 fc = eng.ema_fps_ >= 55.0f ? IM_COL32(170, 235, 90, 255) : (eng.ema_fps_ >= 30.0f ? IM_COL32(255, 200, 70, 255) : IM_COL32(255, 80, 60, 255));
        text(fb, 40.0f * s, ImVec2(x0, y0), fc, buf);
        const float nw = size_of(fb, 40.0f * s, buf).x;
        label(ImVec2(x0 + nw + 8.0f * s, y0 + 6.0f * s), kDim, "FPS");
        std::snprintf(buf, sizeof(buf), "%.1f MS", eng.last_frame_dt_ * 1000.0f);
        label(ImVec2(x0 + nw + 8.0f * s, y0 + 24.0f * s), IM_COL32(150, 156, 166, 210), buf);
        float y = y0 + 50.0f * s;
        const bool fsr_fg = eng.fsr3_->swapchain_active && eng.fsr3_->fg_context_valid && eng.rt_.fg_enabled && !eng.fg_runtime_disabled_;      // (FSR 3's: the measured ratio, fsr3.cpp fsr3_fg_ratio_tick)
        if (eng.dlss_fg_active() || fsr_fg) {
            const float ratio = fsr_fg ? eng.fg_present_ratio_ : eng.dlssg_present_ratio_;
            const float shown = fsr_fg ? eng.fsr3_->shown_fps : eng.dlss_->present_rate.fps;
            if (ratio > 0.0f)
                std::snprintf(buf, sizeof(buf), "%.0f SHOWN  (FRAME GEN %.1fX)", shown, ratio);
            else
                std::snprintf(buf, sizeof(buf), "MEASURING FRAME GEN");
            label(ImVec2(x0, y), IM_COL32(120, 200, 255, 230), buf);
            y += 22.0f * s;
        }
        if (eng.rt_.day_night_enabled || eng.rt_.weather_enabled) {
            char w[40] = "";
            if (eng.rt_.weather_enabled) { std::snprintf(w, sizeof(w), "%s", eng.weather_name()); for (char* c = w; *c; ++c) *c = char(std::toupper(static_cast<unsigned char>(*c))); }
            if (eng.rt_.day_night_enabled) {
                const int minute = eng.env_->local_minute;
                std::snprintf(buf, sizeof(buf), "%02d:%02d LOCAL   %s", minute / 60, minute % 60, w);
            } else std::snprintf(buf, sizeof(buf), "%s", w);
            label(ImVec2(x0, y), kDim, buf);
        }
    }
}

}  // namespace vibe
