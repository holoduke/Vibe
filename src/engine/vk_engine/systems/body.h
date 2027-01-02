#pragma once
// player_body.cpp, player/animlab.cpp, player/tps.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe::bowler_grip { struct Grip; }      // people/bowler_grip.h
namespace vibe {

using BodySys = VulkanEngine::Sys<struct BodySysTag>;

template<> struct VulkanEngine::Sys<BodySysTag> : SysBase {
    using SysBase::SysBase;

    void held_pistol_def(anim::WeaponDef& w) const;      // the pistol in two hands, seen from outside (tps.cpp)
    // Animation (src/anim): one shared set (skeleton, clips, motion database) and one animator per
    // character. The animator turns controller state - or, for another player, the interpolated
    // network state - into joint matrices; pose_character sends them to the GPU, which skins (cube_skin.vert). See docs/animation.
    void prepare_body_animation();
    void pose_character(anim::CharacterAnimator& a, anim::CharacterAnimationInput& in, int* palette, std::vector<glm::vec4>* keep = nullptr, float scale = 1.0f);
    void pose_update_all(PoseJob* jobs, int count);
    // (world: what is around the body for the limb guard - people/limb_guard.cpp; nullptr: the body alone, at full weight)
    void pose_finish(anim::CharacterAnimator& a, const anim::CharacterAnimationInput& in, int* palette, std::vector<glm::vec4>* keep = nullptr, int build = 0,
                     const anim::limb::World* world = nullptr);
    struct PoseBuffers;      // (where a pose is written: the engine's own buffers, or on a job thread the person's - state/pose_job.h)
    static PoseBuffers pose_buffers(VulkanEngine& e);
    void pose_finish_all(std::span<const struct PoseFinish> who);      // several at a time on the job threads, each into buffers of its own; then, one by one:
    int  pose_take(struct PoseJobWork& w, std::vector<glm::vec4>* keep, int build);      // -> the palette; first row, or -1 when full
    float anim_ground_height(float x, float z, float feet_y, float box_top = 1e30f) const;      // what a foot at (x, z) stands on (box_top: a box higher than that is nothing to stand on - a seat, a table)
    void apply_anim_tuning(anim::AnimTuning& t) const;      // VIBE_ANIM_TUNE
    void anim_debug_overlay();      // VIBE_ANIM_DEBUG=1 / the menu: chosen clip, costs, contacts, IK targets
    // The animation lab (--animlab / VIBE_ANIMLAB; player/animlab.cpp, docs/animation/animlab.md): its floor, the script's
    // input and keys, the gait numbers after the pose, its cameras, its overlay. All do nothing outside the lab.
    void animlab_build_world();
    void animlab_input(InputFrame& in);
    void animlab_after_pose();
    bool animlab_view(glm::vec3 body, glm::vec3& eye, glm::mat4& view);
    void animlab_overlay();
    bool load_skin_mesh(const char* file, SkinMesh& out, bool with_bones, bool rt_part = false, std::vector<glm::vec3>* joints = nullptr, bool defer = false, bool rt_only = false);      // joints: the file's own (a build's), at the soldier's scale
    void init_people();
    void upload_skin(SkinMesh& out, const startup::SkinData& data);
    void append_rt_skin(const startup::SkinData& data);
    bool stream_people(startup::FrameBudget& budget);
    size_t hair_split(const SkinMesh* m) const;      // (a hair file's indices that are hair of the head: the beard comes after them)
    void coarse_step(startup::FrameBudget& budget);      // (levels of detail for the meshes loaded at start)
    void destroy_people();
    int  body_mesh_lod(glm::vec3 pos, int previous) const;      // by height on screen
    int  body_push_pose(std::vector<glm::vec4>* keep = nullptr, int build = 0, bool on_build = false);      // body_R_ / body_P_ -> palette (on a build's joints: people.h); first row, or -1 when full
    int  people_body_build(uint32_t person, uint8_t dress) const;      // which build somebody is drawn and posed on (0 when its meshes are missing)
    bool metahumans_available() const;      // the MetaHuman files are there (assets/people_mh: player_body.cpp init_people)
    int  player_mh_build(int choice) const;      // settings player_mh (0 soldier, 1 man, 2 woman) -> the build, 0 when its files are missing
    bool player_outfit_set(std::string_view name);
    int  player_outfit_now() const;      // which of his identity's outfits he wears now (0 the first)
    void grip_log();      // VIBE_LOG_GRIP: the held hands and the held weapon's bore against the crosshair (tps.cpp)
    glm::vec3 view_aim_point(glm::vec3 eye, glm::vec3 fwd) const;      // what a view ray from the eye meets first (the physics, then the ground; tps.cpp) - the first-person weapon's bore converges on it
    bool avatar_shape(const MpAvatar& a, bodyhit::Shape& shape) const;
    void avatar_wound(MpAvatar& a, glm::vec3 hit, glm::vec3 dir, bodyhit::Site site = {}, bool down = false, bool open = false);      // a bullet hole in somebody drawn (player_body.cpp): it stays on the body
    int  body_push_rows(const std::vector<glm::vec4>& rows);
    void init_player_body();
    void destroy_player_body();
    int  body_bone(const char* name) const;
    const bowler_grip::Grip& own_grip() const;      // the player's own fingers on a bowling ball
    void update_player_body(float dt);
    void draw_player_body(VkCommandBuffer cmd, const glm::mat4& vp, const glm::vec3& cam);
    bool open_racer(glm::vec3& paint, glm::vec3& band) const;      // the body being drawn sits in an open race car: that car's two colours
    bool tps_active() const;      // the setting is on and the player is on foot / swimming
    void tps_keys(InputFrame& in);      // (loop_handle_keys) T, the shoulder; VIBE_TEST_TPS, VIBE_TEST_TPS_WALK (presses keys)
    bool tps_camera(glm::mat4& view);      // (compute_frame_view) the camera behind the body; false: first person
    glm::vec3 tps_camera_pos() const;
    bool tps_faces_view() const;      // (third person) the body faces the aim this frame, not its travel
    void tps_head_look(body_drive::Aim& a) const;      // where the head looks: the crosshair (body_drive.h step)
    bool tps_body_frame(const body_drive::Drive& d, float& yaw, float& pitch, float& aim_yaw);      // (update_player_body) which way the hips face, the aim's pitch, the aim's yaw from the hips; false: first person
    bool tps_aim_target(glm::vec3& p) const;      // (update_player_body) the crosshair's point the rifle's line goes through, smoothed (world)
    void body_drive_local(body_drive::Drive& d);      // (tps.cpp) what the own body is driven by this frame: posed from it (update_player_body) and sent (mp_update)
    glm::vec3 held_sight(bool rifle) const;      // the gun's rear sight (its rearmost lens) in the weapon frame (tps.cpp)
    void tps_weapon_style(anim::WeaponDef& w, bool on) const;      // a player seen from outside: low ready, hip fire, recoil, eye relief (tps.cpp)
    void held_weapon_def(anim::WeaponDef& w, bool rifle, bool third_person) const;      // THE gun in the hands as drawn - fore-end, muzzle, sight, sight shift + the outside style: the player, other players, the NPCs (tps.cpp)
    void tps_after_pose(glm::vec3 eye, float yaw, float pitch);      // (update_player_body) what draws the body this frame
    void tps_destroy();
    bool tps_draw_body(VkCommandBuffer cmd, const glm::mat4& vp);      // (world_render) the body + what it holds; false: first person
    glm::vec3 shot_aim(glm::vec3& origin);      // where a shot leaves and its direction: the eye along the view, or (third person) toward what the crosshair is on
};

} // namespace vibe
