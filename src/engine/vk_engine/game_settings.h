#pragma once
#include <cstdlib>
#include <string>
#include <glm/glm.hpp>

namespace vibe {
// Gameplay-tuning settings. Kept separate from RtSettings so the ImGui
// menu can place them in their own section instead of under graphics.
struct GameSettings {
        // Gravity in m/s² (downward). Default = 25 (~2.5 G, game-feel).
        // Slider in the menu goes up to 50× that for absurd-fall experiments.
        float gravity = 34.1f;
        // Continuous box spawner rate. Engine converts to seconds-per-spawn.
        int   cubes_per_minute = 37;
        // Bullet mass in kg. Higher = more impulse delivered to boxes on hit.
        // 10 kg @ 220 m/s = 2200 kg·m/s, ~17 m/s push on a 125 kg box.
        float bullet_mass = 200.0f;
        // Auto-fire rate while LMB is held, in rounds per second. 0 = single
        // shot per click (legacy hitscan behaviour).
        float fire_rate_rps = 11.9f;
        // Bullet exit velocity in m/s. Higher = more impulse delivered on
        // impact (since projectile mass × velocity = momentum), but Jolt's
        // LinearCast CCD has practical limits — anything above ~600 m/s with
        // 1cm-class targets starts to behave weirdly.
        float bullet_speed = 3000.0f;
        // Scales spark count + initial speed at spawn. 1.0 = default. Use
        // smaller values for subtle effects, larger for explosions.
        float spark_scale   = 1.63f;
        // What is going on in the world. Off = a quiet landscape.
        bool  aircraft_enabled = false;   // enemy jets fly sorties over the map, the airfield's aircraft take off (off by default since 2026-12-07: the owner)
        bool  aircraft_bombs   = false;    // ... and drop bombs (off: fly-overs only)
        int   air_traffic      = 2;        // how much flies with 'Aircraft' on: 1 low, 2 normal, 3 busy (game/air_traffic.h density; 2026-12-08)
        bool  aa_enabled       = false;    // (off by default since 2026-12-07: the owner) anti-aircraft guns and missile launchers fire (on since 2026-12-04: they fire at a players aircraft that attacks or flies into restricted air - air_combat.cpp)
        bool  player_body      = true;    // you see your own body, arms and legs
        bool  third_person     = false;   // T: the camera over the shoulder, behind the body (tps.cpp)
        bool  third_person_left = false;  // ... over the left shoulder (middle mouse swaps)
        bool  third_person_strafe = false; // ... the body always faces the view and points the weapon at the crosshair (off, the default since 2026-12-12 "gait2": it turns to the way it walks unless aiming or just after a shot - facing the view, plain walking was a strafe or a back-pedal on legs warped up to 83 degrees, the mouse's jitter in the hips)
        // THE DRAWN BODY'S HUMAN PACE (2026-12-12, "gait2"; anim/pace_sync.h): third person on foot, the body's request to the
        // animation follows the keys by a spring (the capsule itself is unchanged) and its root follows the capsule softly.
        // OFF by default: measured (vibe_animgait motion, docs/animation/lafan.md "Motion") it made strafes, aimed walks and
        // turns about slide and pop more on the LaFAN1 database, not less - kept to try again on a database with real starts
        bool  tps_pace         = false;
        float tps_pace_start   = 0.40f;   // s: standing -> the full pace
        float tps_pace_stop    = 0.35f;   // s: the pace -> standing
        float tps_pace_turn    = 7.0f;    // rad/s: a moving body's travel turns toward a new direction at most this fast
        // METAHUMANS (2026-12-08, stage 1; engine/mh_people.h - only when assets/people_mh is there, the cook's git-ignored folder)
        int   player_mh        = 1;       // the player's own body: 0 the soldier in kit and helmet, 1 the soldier out of uniform (the cast's "places player" identity; the default since 2026-12-09 - without the MetaHuman files: the soldier), 2 the MetaHuman woman (others see it: net PlayerState::body)
        // (2026-12-14, agent "outfit_floor") the outfit he wears, by its NAME in his identity's .outfits ("uniform": Ritler's field uniform,
        // kept after the intro - VulkanEngine::player_outfit_set). Empty: his first outfit. Read at start; written when it changes.
        std::string player_outfit;
        int   player_mbricks   = 1;       // the player's MetaHuman body on the MotionBricks model (2026-12-11, anim/mbricks_policy.h): 0 never, 1 selective - the vault, the landing, stairs and steep slopes, walking up to a seat and sitting (plain walking, running, strafing and turning stay motion matching: measured steadier), 2 every move on foot (as 2026-12-10). VIBE_NO_MBRICKS=1: 0
        int   people_mh        = 1;       // people who are MetaHumans: 0 nobody, 1 most (everybody at the beach and its bar - the bartender as her own identity, nadia -, half the civilians, office people, technicians), 2 all but uniforms
        bool  weapons_enabled  = true;    // the player can shoot / call airstrikes
        // The minimap (bottom left, over the health panel; ui/ui_map.cpp; M opens the full map whatever this says).
        bool  minimap          = true;
        // HOME IS THE APARTMENT IN THE TOWER (2026-12-13; levels/city/code/tower.cpp tower_home): "Reset" puts the player there
        // (anchor apartment_spawn) instead of at the castle's spawn. Off by default: the spawn does not change silently.
        bool  home_tower       = false;
        // THE WORLD EDITOR (terrain brush, item bar, the "Terrain Edit" tab) is hidden from players since 2026-12-07
        // (the owner: "hide the edit mode for now"). A developer switches it back on with `dev_editor = 1` in the
        // settings file or VIBE_EDITOR=1 in the environment (editor_allowed below). Not in the menu.
        bool  dev_editor       = false;

        bool operator==(const GameSettings&) const = default;
};

// Whether the world editor may be opened (E, the settings' "Terrain Edit" tab): see GameSettings::dev_editor.
// (VIBE_TEST_EDIT, the test hook that opens it, implies it.)
inline bool editor_allowed(const GameSettings& g) {
    static const bool env = std::getenv("VIBE_EDITOR") != nullptr || std::getenv("VIBE_TEST_EDIT") != nullptr;      // VIBE_EDITOR=1: the world editor (E, "Terrain Edit" tab) for a developer
    return g.dev_editor || env;
}

} // namespace vibe
