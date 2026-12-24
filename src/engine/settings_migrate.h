#pragma once
// THE SETTINGS FILE'S VERSION (2026-12-05). Every copy of the game saves EVERY setting, so a value in an older file is
// most often the default of its day saved again, not a choice: when a default changes, an install that never touched
// the option kept the old one for good (the anti-aircraft fire, on since 2026-12-04, stayed off everywhere). The file
// carries `settings_version`; a key whose default changed in a later version than the file's is dropped on loading, so
// the new default holds. From the version on, a value in the file is kept (it was saved by this rule: a change in the
// menu, or the default of the same version). A file of before 2026-12-05 cannot tell a choice from a default: such a
// file takes the new default. ADD A ROW HERE when a default is changed on purpose.
// A row may name the OLD default (`was`, 2026-12-19): then the key is dropped only where the file still holds that
// number - a value set by hand in the menu (a slider) differs from it and is kept. Use it for sliders; a row without
// it drops the key whatever it says (switches, bindings: the old default and a choice cannot be told apart).
#include <cmath>
#include <cstdlib>
#include <string>
#include <unordered_map>

namespace vibe::settings_migrate {

constexpr int kVersion = 7;                       // (1: every file before this rule - no settings_version line)
struct Change { int version; const char* key; const char* was = nullptr; };
inline constexpr Change kChanges[] = {
    { 2, "aa_enabled" },                          // off -> on (81b34e60, 2026-12-04)
    { 3, "bind_pad_flashlight" },                 // the controller's layout on foot (game/pad_map.h kFootPad, 2026-12-05): R3 -> D-pad up
    { 3, "bind_pad_fly" },                        //   D-pad up -> D-pad left
    { 3, "bind_pad_brush_prev" },                 //   D-pad left -> none
    { 3, "bind_pad_third_person" },               //   none -> R3
    { 4, "third_person_strafe" },                 // on -> off (2026-12-12, "gait2"): the body turns to its travel unless aiming
    { 5, "auto_exposure_strength", "0" },         // off -> 0.5 (2026-12-19, "rpost": settings_types.h)
    { 5, "grade_vibrance", "0.931" },             //   0.931 -> 0.3
    { 5, "exposure_speed_up", "1.2" },            //   1.2 -> 0.7
    { 5, "exposure_speed_down", "3" },            //   3 -> 1.4
    { 5, "taa_jitter_strength", "0" },            //   0 -> 1: the switch taa_jitter_enabled alone is enough
    { 6, "taa_jitter_enabled" },                  // off -> on (2026-12-20, "raa"): the built-in TAA's sub-pixel offset (only read with the upscaler off)
    { 6, "gi_strength", "0.3" },                  // 0.3 -> 1 (2026-12-20, "rsky": one sky light - docs/systems/rendering.md)
    { 6, "terrain_ao_final_strength", "0.55" },   //   0.55 -> 0: the occlusion no longer darkens the sun's light
    { 6, "terrain_rm_contrast", "1.25" },         //   1.25 -> 1: no contrast curve for the ground alone
    { 6, "exposure_comp_ev", "0" },               //   0 -> 0.2: the picture's brightness kept where the curve and the doubled sky had it
    { 7, "ltm_strength", "0.5" },                 // 0.5 -> 0.2 (2026-12-24: the picture was washed out - film_contrast)
    { 7, "tree_impostor_px", "24" },              //   24 -> 56: sharper, cheaper trees from 60 m
};

// The file's version (taken out of `kv`, it is no setting), then every changed key of a later version dropped
// (a row with `was`: only where the file still holds the old default).
// Returns the file's version.
inline int apply(std::unordered_map<std::string, std::string>& kv) {
    int have = 1;
    if (auto it = kv.find("settings_version"); it != kv.end()) { have = std::atoi(it->second.c_str()); kv.erase(it); }
    for (const Change& c : kChanges) {
        if (c.version <= have) continue;
        auto it = kv.find(c.key);
        if (it == kv.end()) continue;
        // (as numbers: the file writes 3 for 3.0; a slider's step is far above the tolerance)
        if (c.was && std::abs(std::atof(it->second.c_str()) - std::atof(c.was)) > 1e-4) continue;
        kv.erase(it);
    }
    return have;
}

}  // namespace vibe::settings_migrate
