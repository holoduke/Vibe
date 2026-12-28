// ui_hud.cpp - in-game HUD: stats boxes, crosshair, weapon bar, lightning bolt overlay
// (split out of vk_ui.cpp; see docs/ARCHITECTURE.md for the map.)
// VulkanEngine UI — ImGui setup, pause menu, HUD overlay, crosshair.
// Split out of vk_engine.cpp because UI is independent of render-state plumbing
// and grew large enough to crowd the main engine file.

#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/hud.h"
#include "engine/vk_engine/systems/rest.h"
#include "engine/vk_engine/systems/plants.h"
#include "engine/vk_engine/systems/story.h"
#include "engine/vk_engine/systems/talk.h"
#include "engine/vk_engine/systems/pilot.h"
#include "engine/vk_engine/systems/car_seats.h"
#include "engine/vk_engine/systems/tower.h"
#include "engine/vk_engine/systems/strongbox.h"
#include "engine/vk_engine/systems/rocket.h"
#include "engine/vk_engine/systems/power_station.h"
#include "engine/vk_engine/systems/party.h"
#include "engine/vk_engine/systems/doors.h"
#include "engine/vk_engine/systems/town_life.h"
#include "engine/vk_engine/systems/speedboats.h"
#include "npc/npc.h"
#include "npc/fishing.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_engine/state/aim_spread.h"
#include "engine/vk_engine/hud_mode.h"

#include "engine/log.h"
#include "engine/vk_engine/state/tps.h"
#include "engine/vk_initializers.h"   // vibe::vk_check
#include "engine/window.h"

#include <imgui.h>
#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_vulkan.h>

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>

namespace vibe {

// The one decision of what the HUD shows this frame (hud_mode.h). VIBE_TEST_HUD_MODE=<n> forces
// a mode (0 on foot, 1 driving, 2 riding, 3 rocket view, 4 full screen, 5 getting in or out) for a look at its set.
HudMode HudSys::hud_mode() const {
    static const char* forced = std::getenv("VIBE_TEST_HUD_MODE");
    if (forced) return HudMode(std::clamp(std::atoi(forced), 0, 6));
    if (map_is_open()) return HudMode::FullScreen;        // (the full map: ui_map.cpp)
    if (eng.sys<StorySys>().story_active()) return HudMode::Cutscene;         // (a story scene: levels/city/code/story.cpp)
    if (eng.sys<TalkSys>().talk_active()) return HudMode::Talk;              // (talking to somebody: people/talk.cpp)
    if (eng.rocket_.cam) return HudMode::RocketView;
    if (eng.sys<CarSeatsSys>().car_entry_busy()) return HudMode::Boarding;
    if (eng.jeep_driving() || eng.sys<PilotSys>().pilot_flying() || eng.sys<SpeedboatsSys>().boat_driving()) return HudMode::Driving;
    if (eng.jeep_ride_ >= 0) return HudMode::Riding;          // (a passenger may shoot: weapon HUD kept)
    return HudMode::OnFoot;
}

HudSet HudSys::hud_set() const {
    auto hud = hud_set_for(hud_mode());
    if (eng.tps_ && eng.tps_->chute.active) {
        hud.weapon = hud.crosshair = hud.vehicle = false;
    }
    return hud;
}

void HudSys::build_hud_ui() {
    // Lightning bolt: a jagged, forked line from the cloud base down to
    // where the strike lands, drawn for the length of the flash. Hidden
    // where a hill stands between the camera and the bolt.
    if (eng.env_->lightning > 0.03f && eng.state_ == State::Playing) {
        ImGuiIO& lio = ImGui::GetIO();
        ImDrawList* dl = ImGui::GetBackgroundDrawList();
        const glm::vec3 eye = eng.player_.eye_position();
        uint32_t rs = uint32_t(eng.lightning_seed_ * 65535.0f) * 2654435761u | 1u;
        auto rnd = [&rs]() { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return float(rs >> 8) / 16777216.0f - 0.5f; };
        const float dist = glm::distance(glm::vec2(eye.x, eye.z), glm::vec2(eng.lightning_pos_.x, eng.lightning_pos_.z));
        const float top = eng.lightning_pos_.y + 520.0f;
        auto project = [&](const glm::vec3& p, ImVec2& out) {
            const glm::vec4 c = eng.last_view_proj_ * glm::vec4(p, 1.0f);
            if (c.w < 1.0f) return false;
            out = ImVec2((c.x / c.w * 0.5f + 0.5f) * lio.DisplaySize.x, (c.y / c.w * 0.5f + 0.5f) * lio.DisplaySize.y);
            // Terrain between the eye and the point hides it.
            for (int k = 1; k < 10; ++k) {
                const glm::vec3 q = glm::mix(eye, p, float(k) / 10.0f);
                if (eng.sample_terrain_height(q.x, q.z) > q.y + 2.0f) return false;
            }
            return true;
        };
        const float a = std::min(eng.env_->lightning, 1.0f);
        const float w = glm::clamp(900.0f / std::max(dist, 150.0f), 1.2f, 4.5f);
        auto strand = [&](glm::vec3 from, glm::vec3 to, int segs, float wob, float width, int depth) {
            auto self = [&](auto& me, glm::vec3 f, glm::vec3 t, int n, float wb, float wd, int dp) -> void {
                glm::vec3 prev = f; ImVec2 sp, sq; bool pv = project(prev, sp);
                for (int i = 1; i <= n; ++i) {
                    glm::vec3 p = glm::mix(f, t, float(i) / float(n));
                    if (i < n) p += glm::vec3(rnd(), rnd() * 0.3f, rnd()) * wb;
                    const bool qv = project(p, sq);
                    if (pv && qv) {
                        dl->AddLine(sp, sq, IM_COL32(150, 170, 255, int(70 * a)), wd * 5.0f);
                        dl->AddLine(sp, sq, IM_COL32(200, 215, 255, int(150 * a)), wd * 2.2f);
                        dl->AddLine(sp, sq, IM_COL32(255, 255, 255, int(255 * a)), wd);
                    }
                    // Forks: shorter, thinner, heading outward and down.
                    if (dp > 0 && i > 1 && i < n - 1 && rnd() > 0.18f) {
                        const glm::vec3 d = glm::vec3(rnd() * 2.0f, -0.55f, rnd() * 2.0f) * (glm::distance(f, t) * 0.32f);
                        me(me, p, p + d, std::max(3, n / 2), wb * 0.6f, wd * 0.55f, dp - 1);
                    }
                    prev = p; sp = sq; pv = qv;
                }
            };
            self(self, from, to, segs, wob, width, depth);
        };
        const glm::vec3 foot = eng.lightning_pos_;
        const glm::vec3 head(foot.x + rnd() * 160.0f, top, foot.z + rnd() * 160.0f);
        strand(head, foot, 16, 34.0f, w, 2);
    }
    if (eng.state_ != State::Playing) return;

    // Push current frame samples into the rolling history (Three.js
    // stats-style ring buffer).
    {
        int& head = eng.stats_history_head_;
        eng.fps_history_[head] = eng.ema_fps_;
        eng.ms_history_[head]  = eng.last_frame_dt_ * 1000.0f;
        head = (head + 1) % kStatsHistory;
    }

    // Helper: render one Three.js-style stats panel — big number on
    // top, mini histogram below, accent colour bar. ImDrawList for
    // the custom panel + ImGui for text inside the panel rect.
    auto draw_panel = [&](ImVec2 origin, const char* label,
                          float current, float min_v, float max_v,
                          const float* history, int history_count, int head,
                          ImU32 accent) {
        const ImVec2 size(120.0f, 48.0f);
        const ImU32 bg = IM_COL32(0, 0, 16, 220);
        ImDrawList* dl = ImGui::GetForegroundDrawList();
        dl->AddRectFilled(origin, ImVec2(origin.x + size.x, origin.y + size.y), bg);
        // Top accent strip — colour identifies which stat panel.
        dl->AddRectFilled(origin, ImVec2(origin.x + size.x, origin.y + 2.0f), accent);
        // Big current value, top-left.
        char buf[48];
        snprintf(buf, sizeof(buf), "%.0f %s", current, label);
        dl->AddText(ImVec2(origin.x + 4.0f, origin.y + 4.0f), accent, buf);
        // Min/Max line below the big number.
        snprintf(buf, sizeof(buf), "(%.0f-%.0f)", min_v, max_v);
        dl->AddText(ImVec2(origin.x + 4.0f, origin.y + 18.0f),
                    IM_COL32(200, 200, 220, 180), buf);
        // Histogram strip at the bottom of the panel.
        const float graph_y      = origin.y + 32.0f;
        const float graph_h      = 14.0f;
        const float graph_x_left = origin.x + 4.0f;
        const float graph_w      = size.x - 8.0f;
        // Span = max-min, padded so a flat history shows a clear baseline.
        const float span = std::max(1.0f, max_v - min_v);
        const float bar_w = graph_w / float(history_count);
        for (int i = 0; i < history_count; ++i) {
            // Read chronologically: oldest at head, newest at head-1.
            int idx = (head + i) % history_count;
            float v = history[idx];
            float h = std::min(1.0f, std::max(0.0f, (v - min_v) / span)) * graph_h;
            float bx0 = graph_x_left + float(i) * bar_w;
            float bx1 = bx0 + bar_w + 0.5f;
            dl->AddRectFilled(ImVec2(bx0, graph_y + graph_h - h),
                              ImVec2(bx1, graph_y + graph_h),
                              accent);
        }
    };

    (void)draw_panel;
    const HudSet hs = hud_set();   // what this view shows (hud_mode.h); every element below asks it
    draw_game_hud();          // health, weapon, slots, frame rate (ui_gamehud.cpp; asks hud_set itself)
    if (hs.minimap) draw_minimap();     // the minimap (ui_map.cpp: asks the settings and the state itself)
    if (hs.rocket) eng.sys<RocketSys>().draw_rocket_hud();   // launch prompt, count, mission panel (rocket.cpp)
    eng.sys<TowerSys>().tower_hud();                        // a lift's button the eye looks at (levels/city/code/tower.cpp)
    eng.sys<DoorsSys>().wdoor_hud();                        // a door within reach: the key and what it does (doors.cpp)
    eng.sys<StrongboxSys>().strongbox_hud();                    // the metal box in the old cabin: the key and what it does (levels/city/code/strongbox.cpp)
    eng.sys<RestSys>().sleep_hud();                        // a bed within reach: the key; in bed: the dark, the night that passed (player/sleep.cpp)
    eng.sys<RestSys>().seat_hud();                         // a free seat within reach: the key; seated: get up (player/seat.cpp)
    eng.sys<PowerStationSys>().stdet_hud();                        // the jukebox: the key for the next record, what plays (station_detail.cpp)
    eng.sys<TownLifeSys>().spot_hud();                         // the spotters' caravan: the key to buy, what was bought (spotting.cpp)
    eng.sys<PartySys>().party_hud();                        // the party centre: the bowling lane's key, sheet and meter (levels/city/code/party_centre.cpp)

    // EDIT MODE banner — centered top, bright orange, impossible to
    // miss. Earlier issue: user pressed E by accident (next to D walk
    // key) and was in edit mode without realizing; left-click then
    // sculpted terrain instead of firing. With this banner the state
    // is always obvious.
    if (hs.edit) eng.sys<PlantsSys>().build_edit_ui();     // tool panel + zone overlay (veg_zones.cpp)

    // Last-target damage indicator — industry-standard FPS placement:
    // a single bar at TOP-CENTER showing the most-recently-hit plane's
    // remaining health. Fades out 3 s after the last hit. Bars float-
    // ing above each plane (the previous approach) cluttered the view
    // and overlapped the plane silhouette itself; a single fixed-
    // position bar at top of HUD is what Halo / Battlefield / Destiny
    // use for "you just damaged a target."
    if (hs.target_bar && eng.last_target_hud_ttl_ > 0.0f && eng.last_target_plane_hp_ >= 0) {
        ImGuiIO& io_pl = ImGui::GetIO();
        ImDrawList* dl_pl = ImGui::GetForegroundDrawList();
        const float W = io_pl.DisplaySize.x;
        const float fade = glm::clamp(eng.last_target_hud_ttl_ / 0.5f, 0.0f, 1.0f);
        const float bar_w = 220.0f;
        const float bar_h = 10.0f;
        const float pad   = 2.0f;
        const float cx = W * 0.5f;
        const float cy = 56.0f;       // below the EDIT MODE banner
        const float a0 = cx - bar_w * 0.5f;
        const float b0 = cx + bar_w * 0.5f;
        const float a1 = cy - bar_h * 0.5f;
        const float b1 = cy + bar_h * 0.5f;
        const int   alpha_bg = int(200.0f * fade);
        const int   alpha_fg = int(245.0f * fade);
        dl_pl->AddRectFilled(ImVec2(a0 - pad, a1 - pad),
                              ImVec2(b0 + pad, b1 + pad),
                              IM_COL32(0, 0, 0, alpha_bg), 2.0f);
        // Defensive max(1,...) on the denominator. last_target_plane_hp_max_
        // defaults to 3 and combat.cpp always rewrites it on every hit, but
        // a future caller (or a load-from-savefile path) that zeros the max
        // would otherwise divide-by-zero and produce NaN/inf alpha here.
        const int max_hp = std::max(1, eng.last_target_plane_hp_max_);
        const float frac = glm::clamp(float(eng.last_target_plane_hp_) /
                                       float(max_hp), 0.0f, 1.0f);
        ImU32 col;
        if (frac > 0.66f)      col = IM_COL32( 80, 220,  80, alpha_fg);
        else if (frac > 0.33f) col = IM_COL32(240, 200,  50, alpha_fg);
        else                   col = IM_COL32(230,  70,  60, alpha_fg);
        dl_pl->AddRectFilled(ImVec2(a0, a1),
                              ImVec2(a0 + bar_w * frac, b1),
                              col, 2.0f);
        // Label centred over the bar, "JET  hp/max".
        char tlbl[24];
        snprintf(tlbl, sizeof(tlbl), "JET   %d / %d",
                 eng.last_target_plane_hp_, eng.last_target_plane_hp_max_);
        ImVec2 ts = ImGui::CalcTextSize(tlbl);
        dl_pl->AddText(ImVec2(cx - ts.x * 0.5f, cy - bar_h * 0.5f - 16.0f),
                       IM_COL32(255, 255, 255, alpha_fg), tlbl);
        // Decay outside the per-frame stats push (frame dt isn't trivially
        // available here; do it from the engine tick in vk_engine.cpp).
    }

    // Kill-flash fullscreen overlay (white, fades over kKillFlashDuration).
    // Painted BEFORE the crosshair so the crosshair stays readable on the
    // brightest frame.
    if (hs.target_bar && eng.kill_flash_t_ > 0.0f) {
        ImGuiIO& io_kf = ImGui::GetIO();
        ImDrawList* dl_kf = ImGui::GetForegroundDrawList();
        const float f = glm::clamp(eng.kill_flash_t_ / kKillFlashDuration,
                                    0.0f, 1.0f);
        // Ease the alpha curve so the spike is sharp and the fade gentle.
        const float a = f * f;
        const int   ia = int(220.0f * a);
        dl_kf->AddRectFilled(ImVec2(0, 0),
                              ImVec2(io_kf.DisplaySize.x,
                                     io_kf.DisplaySize.y),
                              IM_COL32(255, 240, 220, ia));
    }

    // Crosshair: small dot + tick marks at screen center.
    if (!hs.crosshair) return;
    ImGuiIO& io = ImGui::GetIO();
    ImVec2 cen(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImU32 col = IM_COL32(255, 255, 255, 220);
    // Only the angler under the reticle, close enough to watch the lure.
    // Use the rendered view so this also works over the player's shoulder.
    if (hud_mode()==HudMode::OnFoot && hs.target_bar) {
        const npc::View* watching=nullptr;
        float best=1.f;
        for (const auto& v:eng.npc_views_) {
            if (v.hidden || v.kind!=npc::Kind::Person || !npc::sports::fishing(v.style) ||
                v.act!=npc::Act::None || v.pose!=npc::Pose::Stand || v.item ||
                npc::mood_of(v.mood)!=npc::Mood::Calm || glm::distance(v.pos,eng.player_.position)>8.f) continue;
            const auto c=eng.last_view_proj_*glm::vec4(v.pos+glm::vec3(0,1.15f,0),1);
            if (c.w<=.35f) continue;
            const float dx=c.x*io.DisplaySize.x/io.DisplaySize.y,dy=c.y;
            const float score=(dx*dx+dy*dy*.36f)/(.31f+.038f*c.w)/(.31f+.038f*c.w);
            if (score<best) { best=score; watching=&v; }
        }
        if (watching) {
            const char* method=watching->style==npc::sports::angling?"Float fishing":"Spin fishing";
            const char* action=npc::fishing::activity(watching->style,watching->act_t);
            const float h=ImGui::GetTextLineHeight();
            const auto a=ImGui::CalcTextSize(method),b=ImGui::CalcTextSize(action);
            const float w=std::max(a.x,b.x)*.5f+h;
            const float y=cen.y+io.DisplaySize.y*.14f;
            dl->AddRectFilled({cen.x-w,y},{cen.x+w,y+3*h},IM_COL32(10,26,32,214),.45f*h);
            dl->AddText({cen.x-a.x*.5f,y+.4f*h},IM_COL32(122,224,202,255),method);
            dl->AddText({cen.x-b.x*.5f,y+1.6f*h},IM_COL32(255,244,218,255),action);
        }
    }
    const ImU32 col_shadow = IM_COL32(0, 0, 0, 180);
    dl->AddCircleFilled(ImVec2(cen.x, cen.y), 2.5f, col_shadow);
    dl->AddCircleFilled(ImVec2(cen.x, cen.y), 1.5f, col);
    // The four arms stand apart by the weapon's spread (game/aim_spread.h): the angle of the
    // cone, as far from the middle as it is on the screen. Closed (4 px) when aiming at rest.
    const float g = std::max(4.0f, std::tan(glm::radians(eng.spread_->model.shown_deg)) /
                                   std::tan(glm::radians(eng.view_fov_deg_) * 0.5f) * io.DisplaySize.y * 0.5f);
    if (eng.weapon_ == 4 && eng.gun_in_hand() && g > 6.f) {
        // Each short arc sits on the projected outer edge of the pellet pattern.
        for (int i=0; i<4; ++i) {
            const float a = 1.57079633f*i;
            for (int outline : {1,0}) {
                dl->PathArcTo(cen,g,a-.255f,a+.255f,9);
                dl->PathStroke(outline ? col_shadow : col,ImDrawFlags_None,outline ? 3.f : 1.5f);
            }
        }
        return;
    }
    const float e = g + 5.0f;
    // ImDrawList::AddLine adds half a pixel to each coordinate. The dot
    // and the screen-space overlay already use continuous pixel coordinates.
    cen.x -= .5f;
    cen.y -= .5f;
    dl->AddLine(ImVec2(cen.x - e, cen.y), ImVec2(cen.x - g, cen.y), col, 1.5f);
    dl->AddLine(ImVec2(cen.x + g, cen.y), ImVec2(cen.x + e, cen.y), col, 1.5f);
    dl->AddLine(ImVec2(cen.x, cen.y - e), ImVec2(cen.x, cen.y - g), col, 1.5f);
    dl->AddLine(ImVec2(cen.x, cen.y + g), ImVec2(cen.x, cen.y + e), col, 1.5f);
}


} // namespace vibe
