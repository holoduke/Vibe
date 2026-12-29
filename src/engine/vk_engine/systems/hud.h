#pragma once
// ui/ui_gamehud.cpp, ui/ui_hud.cpp, ui/ui_map.cpp, ui/ui_menu.cpp, ui/ui_pause.cpp, ui/ui_setup.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using HudSys = VulkanEngine::Sys<struct HudSysTag>;

template<> struct VulkanEngine::Sys<HudSysTag> : SysBase {
    using SysBase::SysBase;

    void init_imgui();
    void destroy_imgui();
    void ui_textures_upload(VkCommandBuffer cmd);      // ui_textures.cpp: new letters into the font atlas, in the frame's own commands; outside a render pass, before the UI is drawn
    void build_menu_ui();
    // The pause menu (ui/ui_pause.cpp; its logic: game/menu_nav.h, game/travel_spots.h) and the settings window on its Settings page (ui/ui_menu.cpp).
    bool settings_window_ui(const float rect[4], float font_scale);
    void menu_keys(InputFrame& in, bool menu_edge, float dt);
    void menu_close();
    void game_restart();
    void menu_travel_tick(float dt);
    void menu_travel_move(int spot);
    void menu_travel_set_down(int spot);
    bool menu_travel_to(int spot);      // (from the map: refused with a line on screen at an aircraft's controls or while travelling)
    // The map (ui/ui_map.cpp; its rules: game/world_map.h): the minimap in the HUD, the full map on M.
    void map_keys(InputFrame& in, bool& menu_edge, float dt);
    void map_set_open(bool on);
    bool map_is_open() const;
    void build_map_ui();
    void draw_minimap();
    void map_destroy();
    void build_hud_ui();
    // The name of what an action is bound to on the device in use ("E", "Y"): for prompts.
    std::string bind_label(Action a) const;
    void draw_game_hud();      // ui_gamehud.cpp
    HudMode hud_mode() const;      // ui_hud.cpp: on foot, driving, riding, rocket view... (hud_mode.h)
    HudSet  hud_set() const;      // what this frame's HUD shows: every HUD element asks it
};

} // namespace vibe
