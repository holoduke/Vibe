// Per-frame render-graph orchestration: VulkanEngine::draw() walks the
// whole frame -- depth pre-pass, shadow bake, world color pass, deferred
// lighting, TAA/FSR, bloom, compose, screenshot readback, present.
// Split out of vk_engine.cpp (maintainability pass).

#include "engine/vk_engine/systems/live_screens.h"
#ifdef __APPLE__
#include "engine/upscale_inputs.h"
#endif
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/smoke.h"
#include "engine/vk_engine/systems/tunnels.h"
#include "engine/vk_engine/systems/far_sectors.h"
#include "engine/vk_engine/systems/sector_people.h"
#include "engine/vk_engine/systems/through_traffic.h"
#include "engine/vk_engine/systems/party.h"
#include "engine/vk_engine/systems/terrain_data.h"
#include "engine/vk_engine/systems/ground.h"
#include "engine/vk_engine/systems/multiplayer.h"
#include "engine/vk_engine/systems/rest.h"
#include "engine/vk_engine/systems/body.h"
#include "engine/vk_engine/systems/water.h"
#include "engine/vk_engine/systems/plants.h"
#include "engine/vk_engine/systems/npcs.h"
#include "engine/vk_engine/systems/sharks.h"
#include "engine/vk_engine/systems/injury.h"
#include "engine/vk_engine/systems/faces.h"
#include "engine/vk_engine/systems/drape.h"
#include "engine/vk_engine/systems/tower.h"
#include "engine/vk_engine/systems/voxel.h"
#include "engine/vk_engine/systems/outdoor.h"
#include "engine/vk_engine/systems/props.h"
#include "engine/vk_engine/systems/road_furniture.h"
#include "engine/vk_engine/systems/hud.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/state/height_maps.h"
#include "engine/river_table.h"
#include "engine/vk_engine/state/atmosphere.h"
#include "engine/vk_engine/state/fsr2.h"
#include "engine/vk_engine/state/fog.h"
#include "engine/vk_engine/state/svgf.h"
#include "engine/vk_engine/state/taau.h"
#include "engine/vk_engine/state/clouds.h"
#include "engine/render_graph.h"
#include "engine/vk_engine/state/terrain_raymarch.h"
#include "engine/terrain_keep.h"
#include "engine/vk_engine/state/compose.h"
#include "engine/vk_engine/state/lens_fx.h"
#include "engine/vk_engine/state/taa.h"
#include "engine/vk_engine/state/fsr3.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_engine/state/sun_shadow.h"
#include "engine/vk_engine/state/plants_first.h"
#include "engine/vk_engine/state/plants_first_gpu.h"
#include "engine/globe.h"
// Pulled in here (not in vk_engine.h) so the unique_ptr<voxel::VoxelWorld>
// member's destructor can be generated in this TU where the type is
// complete. Forward-declared in the header to keep its include surface tight.
// Must be at file scope (NOT inside namespace vibe) so voxel_world.h's
// `namespace vibe::voxel` resolves to the same fully-qualified name as
// the forward decl in vk_engine.h.
#include "engine/voxel/voxel_world.h"

#include "engine/audio.h"
#include "engine/video_rec.h"
#include "engine/world_sound.h"

#include "engine/frustum.h"
#include "engine/gltf_loader.h"
#include "engine/cpu_prof.h"
#include "engine/log.h"
#include "engine/texture.h"
#include "engine/window.h"
#include "engine/vk_initializers.h"
#include "engine/vk_pipelines.h"

#include <VkBootstrap.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <imgui.h>
#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_vulkan.h>

// stb_image declarations only — implementation owned by skybox.cpp's TU.
#include <stb_image.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <typeinfo>
#include "engine/vk_engine/prim_stats.h"     // (VIBE_LOG_PRIMS)

#ifndef VIBE_SHADER_DIR
#define VIBE_SHADER_DIR "shaders"
#endif

namespace vibe {

void fg_test_bring_to_front(void* hwnd);   // (dlss.cpp: VIBE_TEST_FOCUS_AT)
// Compose push constants (compose.frag + its -DSKY_FILL variant).
struct ComposePC {
    glm::vec4 viewport;
    glm::vec4 bloom_params;
    glm::vec4 sun_dir;
    glm::vec4 sun_color;
    glm::vec4 sky_color;
    glm::vec4 flare_params;   // strength, threshold, dispersal, halo_w
    glm::vec4 flare_params2;  // ghost_count, aberration, enabled, _
    glm::vec4 sun_screen;     // xy = sun screen-uv, z = visibility (0/1), w = spare
    glm::vec4 sharpen_params; // x = post-TAA unsharp strength, yzw spare
    // Brush indicator ring drawn on the terrain in compose.frag.
    // xy = brush world XZ, z = brush radius (m), w = enabled (0/1).
    // Reconstructs each pixel's world position from depth +
    // inv_view_proj so the ring projects onto whatever surface
    // is under the brush hit (no separate gizmo geometry).
    glm::vec4 brush_indicator;
    glm::mat4 inv_view_proj;
    // Physical sky: x = sky_mode (1 = atmosphere), y = intensity,
    // z = camera radius in planet space (km), w = AP max distance (km).
    glm::vec4 atmo;
    glm::vec4 tone;   // x = tonemap mode (0 ACES, 1 AgX, 2 PBR Neutral)
};

void VulkanEngine::draw(uint32_t img_index) {
    auto& frame = current_frame();
    { CPU_SCOPE("async-reap"); gpu_async_reap(device_, false); }     // (uploads and BLAS builds the GPU has finished: their staging freed, their BLAS traceable - mesh.h)
    auto dz_t = std::chrono::steady_clock::now();
    auto dz_mark = [&]() {
        auto n = std::chrono::steady_clock::now();
        float ms = std::chrono::duration<float, std::milli>(n - dz_t).count();
        dz_t = n;
        return ms;
    };

    // Snapshot every dynamic body's world matrix + AABB ONCE for this frame.
    // rebuild_tlas (below) and render_world (in the rendering pass) both read
    // from this cache, so we avoid repeating O(n) Jolt queries.
    { CPU_SCOPE("dyn-cache"); sys<PropsSys>().rebuild_dyn_render_cache(); }

    // Two frames in flight: no CPU wait for the previous frame here. Its
    // GPU work may still be running, so everything written below goes to
    // per-slot memory (upload ring, TLAS instance slot, face deltas,
    // CLOD / FX rings). Shared targets are ordered by flush_frame_uploads.
    dz_mark();
    // VIBE_SERIAL_FRAMES=1: old behaviour (CPU waits for the previous frame)
    // - A/B switch for the frames-in-flight path.
    static const bool serial_frames = std::getenv("VIBE_SERIAL_FRAMES") != nullptr;
    if (serial_frames) wait_gpu_frames_idle();
    { CPU_SCOPE("frame-prep");
    tr_->grid_ready = false;
    prepare_restir();
    begin_frame_uploads();
    post_fx_prepare();   // (post_fx.cpp: resize, enclosure rays - before anything binds its sets)
    prepare_svgf_filter();
    sys<WaterSys>().terrain_water_pass_prepare();   // (terrain_water_pass.cpp: the water hit picture's size)
    sys<WaterSys>().water_grid_prepare(); }   // (water_grid.cpp: the sea grid's depth picture size, this frame's on / off - before anything binds the scene set)
    hitch_draw_[0] = dz_mark();

    // The frame's camera and every soldier's pose: the TLAS build skins their ray-tracing copies.
    { CPU_SCOPE("poses"); pose_characters_for_frame(); }

    // Both queues must see the same streamed tree set this frame.
    if (veg_cull_pipeline_ && veg_count_) {
        CPU_SCOPE("veg-stream");
        sys<PlantsSys>().wv_update(current_frame_view_.eye_pos);
    }

    // ---------- Compute queue: per-frame TLAS rebuild ----------
    { CPU_SCOPE("tlas"); submit_tlas_build(frame); }
    hitch_draw_[1] = dz_mark();

    // ---------- Graphics command buffer ----------
    const uint32_t gpu_query_slot = frame_number_ % kFrameOverlap;
    enum : render::Mask { Camera=1, Depth=2, CloudShadow=4, Surface=8, Lit=16, BackBuffer=32,
                          CullLists=64, RayScene=128, PlantDepth=256, Wetness=512 };
    render::Graph<7> phases;
    phases.add({"rec-begin",0,Camera,0});
    phases.add({"rec-cull",Camera,CullLists,5});
    phases.add({"rec-rays",Camera|CullLists,RayScene|Wetness,6});
    phases.add({"rec-shadow",Camera|CullLists|RayScene,Depth|CloudShadow|PlantDepth,1});
    phases.add({"rec-world",Camera|Depth|PlantDepth|CloudShadow|Wetness|CullLists,Surface,2});
    phases.add({"rec-light",Surface|Depth|CloudShadow|RayScene,Lit,3});
    phases.add({"rec-compose",Lit|Depth,BackBuffer,4});
    phases.record_for(0,BackBuffer,[&](const render::Pass& pass) {
        switch (pass.mode) {
        case 0: { CPU_SCOPE("rec-begin"); begin_frame_commands(frame,gpu_query_slot); break; }
        case 5: { CPU_SCOPE("rec-cull"); record_camera_culls(frame); break; }
        case 6: { CPU_SCOPE("rec-rays"); record_ray_scene(frame); break; }
        case 1: { CPU_SCOPE("rec-shadow"); record_shadow_passes(frame); break; }
        case 2: { CPU_SCOPE("rec-world"); record_terrain_and_world(frame); break; }
        case 3: { CPU_SCOPE("rec-light"); record_lighting_and_upscale(frame); break; }
        case 4: {
            static const bool kNoHud = std::getenv("VIBE_SHOT_NO_HUD") != nullptr;
            hide_ui_this_frame_ = kNoHud || (!pending_screenshot_path_.empty() && !pending_shot_ui_);
            CPU_SCOPE("rec-compose");
            record_compose_and_ui(frame,img_index);
            break;
        }
        }
    });

    // Two screenshot triggers: the --screenshot CLI one-shot AND F12 in-game.
    std::string screenshot_path_this_frame;
    bool screenshot_is_oneshot = false;
    if (!pending_screenshot_path_.empty()) {
        screenshot_path_this_frame = pending_screenshot_path_;
        pending_screenshot_path_.clear();
        pending_shot_ui_ = false;
    } else if (!opts_.screenshot_path.empty() && !screenshot_taken_ &&
               static_cast<int>(frame_number_) >= opts_.screenshot_after_frames) {
        if (opts_.screenshot_burst <= 1) {
            screenshot_path_this_frame = opts_.screenshot_path;
            screenshot_is_oneshot = true;
        } else {
            // Burst: PATH.NN.ppm for N consecutive frames, exit after the
            // last one (screenshot_is_oneshot latches screenshot_taken_).
            int idx = static_cast<int>(frame_number_) -
                      opts_.screenshot_after_frames;
            char buf[512];
            std::snprintf(buf, sizeof(buf), "%s.%02d.ppm",
                          opts_.screenshot_path.c_str(), idx);
            const std::string& sp = opts_.screenshot_path;
            screenshot_path_this_frame = sp.size() > 4 && sp.compare(sp.size() - 4, 4, ".mp4") == 0 ? sp : std::string(buf);      // (one film: screenshot.cpp)
            screenshot_is_oneshot = (idx + 1 >= opts_.screenshot_burst);
        }
    }
    bool want_screenshot = !screenshot_path_this_frame.empty();
    if (want_screenshot) {
        capture_screenshot(frame.command_buffer, swapchain_images_[img_index],
                           swapchain_extent_, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    }

    vkinit::transition_image(frame.command_buffer, swapchain_images_[img_index],
                             VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                             VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    // history image was just sampled by compose; leave it in SHADER_READ_ONLY
    // for next frame's TAA-pass read of this slot.

    if (gpu_query_pool_) {
        const uint32_t base = gpu_query_slot *
                              static_cast<uint32_t>(kQueriesPerFrame);
        vkCmdWriteTimestamp(frame.command_buffer,
                            VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                            gpu_query_pool_,
                            base + static_cast<uint32_t>(kStageScene) * 2u + 1u);
        gpu_query_recorded_mask_ |= uint64_t{1} << gpu_query_slot;
    }
    { CPU_SCOPE("rec-end"); vk_check(vkEndCommandBuffer(frame.command_buffer), "vkEndCommandBuffer"); }

    // Snapshot for next frame's reprojection.
    prev_view_proj_ = last_view_proj_;
    prev_view_proj_valid_ = true;
    // Snapshot the jitter we used this frame so the next frame can
    // compute (cur_jitter − prev_jitter) and emit unjittered motion.
    prev_jitter_ = current_frame_view_.jitter;
    history_write_slot_ = 1 - history_write_slot_;

    // Only wait at the first consumers of submitted compute work. The
    // clone publishes its result to all subsequent ray-query stages.
    VkSemaphoreSubmitInfo waits[2] = {
        vkinit::semaphore_submit_info(VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, frame.swapchain_semaphore),
        vkinit::semaphore_submit_info(frame.compute_wait, frame.tlas_build_done),
    };
    VkSemaphoreSubmitInfo signals[2] = {
        vkinit::semaphore_submit_info(
            VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT, render_semaphores_[img_index]),
        VkSemaphoreSubmitInfo{
            .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
            .pNext = nullptr,
            .semaphore = gfx_timeline_,
            .value = gfx_timeline_value_ + 1,
            .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
            .deviceIndex = 0,
        },
    };
    auto cmd_info = vkinit::command_buffer_submit_info(frame.command_buffer);
    VkSubmitInfo2 submit{
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
        .pNext = nullptr, .flags = 0,
        .waitSemaphoreInfoCount = frame.compute_wait ? 2u : 1u,
        .pWaitSemaphoreInfos = waits,
        .commandBufferInfoCount = 1,
        .pCommandBufferInfos = &cmd_info,
        .signalSemaphoreInfoCount = 2,
        .pSignalSemaphoreInfos = signals,
    };

    sl_marker(2);   // PCL render submit start
    { CPU_SCOPE("submit");
    queue_thread::check("frame submit");
    vk_check(vkQueueSubmit2(graphics_queue_, 1, &submit, frame.render_fence),
             "vkQueueSubmit2"); }
    sl_marker(3);   // PCL render submit end
    ++gfx_timeline_value_;
    upload_ring_.in_frame = false;
    { CPU_SCOPE("video-rec"); video_rec::poll(device_, gfx_timeline_); }   // (the recorder's copies the GPU has finished -> its writer; never waits)

    if (want_screenshot) {
        CPU_SCOPE("screenshot");
        cpuprof::ignore_frame_time();
        vk_check(vkWaitForFences(device_, 1, &frame.render_fence, VK_TRUE, UINT64_MAX),
                 "screenshot vkWaitForFences");
        write_ppm(screenshot_path_this_frame, swapchain_extent_.width, swapchain_extent_.height,
                  opts_.max_frames < 0 && !screenshot_is_oneshot);      // (a player's photo: written on a worker; a test's: there when the frame ends)
        if (screenshot_is_oneshot) screenshot_taken_ = true;
        log::infof("[screenshot] saved %s", screenshot_path_this_frame.c_str());
    }

    // Session 5 — push the latest HUDLessColor into the FG context's
    // pacer state right before present. The SDK uses this for the next
    // pair of (real, generated) frames.
    { CPU_SCOPE("fg-config"); update_fsr3_fg_per_frame_config(); }

    // Route through FSR3 SwapChain proxy fn when active — that path
    // internally paces real + generated frames into the present chain.
    sl_marker(4);   // PCL present start
    anti_lag_mark(true);   // AMD Anti-Lag 2: present stage
    VkResult pres;
    { CPU_SCOPE("present"); pres = queue_present_image(img_index, render_semaphores_[img_index]); }
    sl_marker(5);   // PCL present end
    hitch_draw_[2] = dz_mark();
    if (pres == VK_ERROR_OUT_OF_DATE_KHR || pres == VK_SUBOPTIMAL_KHR) {
        resize_requested_ = true;
    } else if (swapchain_busy(pres, "present")) {
        // (the frame-generation proxy found no image of the real swapchain in time and skipped the present)
    } else if (pres != VK_SUCCESS) {
        vk_check(pres, "vkQueuePresentKHR");
    }
    fsr3_fg_ratio_tick();   // SDK presentation counts for the HUD and render budget
    {   // VIBE_TEST_FOCUS_AT=<frame>: the window brought to the front then (dlss.cpp fg_test_bring_to_front)
        static const long long focus_at = [] { const char* e = std::getenv("VIBE_TEST_FOCUS_AT"); return e ? std::atoll(e) : -1ll; }();
        if (focus_at >= 0 && frame_number_ == uint64_t(focus_at)) fg_test_bring_to_front(window_->native_handle());
    }
}

// ---------------------------------------------------------------------
// draw() stages. Each records one group of passes into frame.command_buffer
// (submit_tlas_build: the compute-queue TLAS rebuild) in frame order.
// ---------------------------------------------------------------------

// Capture per-frame camera state once for all render passes, and pose every soldier with it.
// Before the TLAS build: the nearest soldiers are in the ray-traced scene (body_rt.cpp), and
// their copies are skinned from this frame's poses.
void VulkanEngine::pose_characters_for_frame() {
    current_frame_view_ = compute_frame_view();
    HeightMaps::tick(*this, current_frame_view_.eye_pos);
    if (flashlight_on_) flash_pos_ = player_eye_drawn_ + flash_off_;   // ride on the interpolated eye (the camera's, except in third person: tps.cpp)
    { CPU_SCOPE("+pose-player"); sys<BodySys>().update_player_body(last_frame_dt_); }
    sys<RestSys>().seat_after_body();                 // (player/seat.cpp: first person low in a seat with no seated pose - no standing body round the eye)
    { CPU_SCOPE("+pose-mp"); sys<MultiplayerSys>().mp_pose_avatars(last_frame_dt_); }       // the other players (multiplayer)
    sys<ThroughTrafficSys>().tick(last_frame_dt_);
    sys<SectorPeopleSys>().tick(last_frame_dt_);      // (whose people: home's or a hosted place's - places/sector_people.cpp)
    { CPU_SCOPE("+pose-npc"); sys<NpcsSys>().npc_tick(last_frame_dt_); }            // the station's people and the traffic (npc_world.cpp)
    live_tick();
    { CPU_SCOPE("+pose-corpses"); sys<InjurySys>().corpses_update(last_frame_dt_); }        // the fallen (ragdoll.cpp)
    sys<SharksSys>().wildlife_tick(last_frame_dt_);          // deer, hares, crows (people/wildlife.cpp)
    { CPU_SCOPE("+pose-sharks"); sys<SharksSys>().sharks_tick(last_frame_dt_); }           // the sharks in the sea (sharks.cpp; after the people: they share the bone palette)
    { CPU_SCOPE("+pose-blood"); sys<InjurySys>().blood_update(last_frame_dt_); }          // drops, splats, pools, bleeding wounds (npc_hits.cpp; was in npc_tick, which can return early)
    { CPU_SCOPE("+pose-water-bodies"); sys<WaterSys>().water_bodies_tick(last_frame_dt_); }     // loose things in the water (water_fx.cpp)
}

void VulkanEngine::submit_tlas_build(FrameData& frame) {
    // The terrain BLAS was refitted in place by the last frame's GRAPHICS commands (a crater in the mesh
    // terrain: flush_pending_craters). The build below runs on the compute queue and waits for nothing
    // there: let those commands finish, then build the TLAS from nothing (it caches the BLAS's bounds).
    // One short wait per crater, in that terrain mode only.
    if (terrain_blas_refit_pending_) {
        terrain_blas_refit_pending_ = false;
        wait_gpu_frames_idle();
        prev_dyn_signature_ = 0;
        prev_tlas_n_ = UINT32_MAX;
    }
    // The slot owns its compute outputs until the graphics fence retires.
    // Wait at the first consumers of whichever outputs were generated.
    {
        auto begin_c = vkinit::command_buffer_begin_info(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);
        vk_check(vkBeginCommandBuffer(frame.compute_buffer, &begin_c),
                 "vkBeginCommandBuffer compute");
        compute_mark(frame.compute_buffer, kComputeStart);
        // Shape only the current fenced slot. No shared scene UBO,
        // render target or TLAS access is needed for this dispatch.
        frame.async_face_writes = face_morph_async_ && sys<FacesSys>().face_morph_dispatch(frame.compute_buffer);
        compute_mark(frame.compute_buffer, kComputeFace);
        if (veg_groups_async_) sys<PlantsSys>().prepare_veg_groups(frame.compute_buffer);
        compute_mark(frame.compute_buffer, kComputeGroups);
        rebuild_tlas(frame.compute_buffer);
        compute_mark(frame.compute_buffer, kComputeScene);
        vk_check(vkEndCommandBuffer(frame.compute_buffer),
                 "vkEndCommandBuffer compute");

        frame.compute_wait = tlas_publish_pending_ ? VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR : 0;
        if (frame.async_face_writes) frame.compute_wait |= VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT;
        if (veg_groups_async_ && veg_groups_ready_)
            frame.compute_wait |= VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        if (compute_prof_pool_) {
            auto& profile = compute_prof_[frame_number_ % kFrameOverlap];
            profile.valid = true;
            if (!frame.compute_wait) profile.count = 0;
        }
        // No driver submission or binary semaphore round-trip for a static scene.
        if (!frame.compute_wait) return;
        VkCommandBufferSubmitInfo cb_info{
            .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO,
            .pNext = nullptr,
            .commandBuffer = frame.compute_buffer,
            .deviceMask = 0,
        };
        VkSemaphoreSubmitInfo signal_info{
            .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
            .pNext = nullptr,
            .semaphore = frame.tlas_build_done,
            .value = 0,
            // Include the last optional bottom-of-pipe query in slot retirement.
            .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
            .deviceIndex = 0,
        };
        VkSubmitInfo2 csubmit{
            .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
            .pNext = nullptr, .flags = 0,
            // No wait: the build targets tlas_stage_[slot], which only frame
            // N-2 (fence already waited) touched - it overlaps frame N-1.
            .waitSemaphoreInfoCount = 0, .pWaitSemaphoreInfos = nullptr,
            .commandBufferInfoCount = 1, .pCommandBufferInfos = &cb_info,
            .signalSemaphoreInfoCount = 1, .pSignalSemaphoreInfos = &signal_info,
        };
        CPU_SCOPE("+tlas-submit");
        queue_thread::check("TLAS build submit");
        vk_check(vkQueueSubmit2(compute_queue_, 1, &csubmit, VK_NULL_HANDLE),
                 "vkQueueSubmit2 compute (TLAS build)");
    }
}

void VulkanEngine::begin_frame_commands(FrameData& frame, uint32_t gpu_query_slot) {
    auto begin = vkinit::command_buffer_begin_info(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);
    vk_check(vkBeginCommandBuffer(frame.command_buffer, &begin), "vkBeginCommandBuffer");
    // GPU watchdog: reset this slot's queries and write the BEGIN
    // timestamp at TOP_OF_PIPE. The matching END timestamp goes in
    // before vkEndCommandBuffer below, into kStageScene's slot — the
    // pair brackets the entire frame so total GPU time can be diff'd
    // out post-fence-wait. (Other GpuStage slots stay zero — wire
    // per-stage breakdown later if we need to localise costs.)
    if (gpu_query_pool_) {
        const uint32_t base = gpu_query_slot *
                              static_cast<uint32_t>(kQueriesPerFrame);
        vkCmdResetQueryPool(frame.command_buffer, gpu_query_pool_, base,
                            static_cast<uint32_t>(kQueriesPerFrame));
        vkCmdWriteTimestamp(frame.command_buffer,
                            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                            gpu_query_pool_,
                            base + static_cast<uint32_t>(kStageScene) * 2u);
    }

    // Capture per-frame camera state once for all three render passes
    // (terrain raymarch LR, depth pre-pass, color pass). Replaces three
    // identical aspect/lerp/view/proj/Halton-jitter rebuilds per frame.
    prof_begin_frame(frame.command_buffer, gpu_query_slot);
    { CPU_SCOPE("+screens"); sys<LiveScreensSys>().record(frame.command_buffer, last_frame_dt_); }      // (the films on the towers' screens: the frames that are due)
    // (the frame's camera and the soldiers' poses: pose_characters_for_frame, before the TLAS build)
    finish_terrain_raymarch_pipeline(0);   // (variants of the terrain shader still compiling on a first start)
    { CPU_SCOPE("+terrain-patches"); sys<GroundSys>().update_terrain_patches(); }   // (before the scene constants: terrain_patches.cpp)
    // Scene UBO + per-pass UBOs: staged after this frame's camera so
    // camera_pos / jitter are current, then copied in one batch before any
    // pass reads them (frames in flight - see frame_upload.cpp).
    // Ground clutter follows the active terrain surface (raymarch FBM is
    // finer than the CPU heightmap) - no-op unless the mode was toggled.
    if (scatter_.rm_surface != rt_.terrain_raymarch_enabled) {
        wait_gpu_frames_idle();   // rewrites the live (single-buffered) clutter instances
        scatter_set_raymarch_surface(scatter_, rt_.terrain_raymarch_enabled);
    }
    { CPU_SCOPE("+scene-ubo"); update_scene_ubo(); write_pass_ubos(); }
    sys<TerrainDataSys>().regions_stage_table();        // (regions.cpp: the region table, when the loaded set changed - staged like the scene block)
    {
        CPU_SCOPE("+frame-uploads");
        // Stage the indirect reset alongside instance updates. The frame
        // barrier orders both after last frame's draw reads and before
        // culling. Large command tables can exceed vkCmdUpdateBuffer's limit.
        if (veg_cull_pipeline_ && veg_count_)
            upload(veg_ind_buf_, 0, veg_cmd_template_.data(),
                   sizeof(VkDrawIndexedIndirectCommand) * veg_cmd_template_.size(), nullptr);
        flush_frame_uploads(frame.command_buffer);
    }
    record_sun_horizon_upload(frame.command_buffer, gpu_query_slot);
    sys<PlantsSys>().record_nf_upload(frame.command_buffer, gpu_query_slot);
    sys<TerrainDataSys>().land_map_upload(frame.command_buffer);
    sys<RoadFurnitureSys>().record_hw_upload(frame.command_buffer, gpu_query_slot);
    sys<TerrainDataSys>().record_region_uploads(frame.command_buffer, gpu_query_slot);     // (regions.cpp: a height tile -> its layer)
    sys<GroundSys>().record_ground_shapes_upload(frame.command_buffer, gpu_query_slot);     // (ground_shapes.cpp: the level's shapes by cell, when the camera left the windows' middle)
    if (prof_detail_) prof_mark(frame.command_buffer, "frame_uploads");
    if (!face_morph_async_) {
        sys<FacesSys>().face_morph_dispatch(frame.command_buffer);
        prof_mark(frame.command_buffer, "face_morph");
    }
    if (sys<DrapeSys>().record(frame.command_buffer)) prof_mark(frame.command_buffer, "drape");      // (people/drape_people.cpp: the nearest people's clothes)
    // Where the camera is on the planet's map, the water level and the snow: for the ground seen from high up (compose.frag planet_surface).
    if (exposure_buf_) {
        // (the nearest site: the one the view from high up can show - compose.frag planet_surface)
        const glm::vec3 site_planet = site_near_ > 0 && globe::site(site_near_).slope > 0.0f ? glm::vec3(globe::site(site_near_).G) : glm::vec3(0.0f);
        const float pl[24] = { current_frame_view_.eye_pos.x * 0.001f, current_frame_view_.eye_pos.z * 0.001f, rt_.water_level, env_->snow,
                               rt_.terrain_h_sand_grass_start, rt_.terrain_h_sand_grass_end, rt_.terrain_h_grass_dirt_start, rt_.terrain_h_grass_dirt_end,
                               rt_.terrain_h_dirt_rock_start, rt_.terrain_h_dirt_rock_end, rt_.terrain_h_rock_snow_start, rt_.terrain_h_rock_snow_end,
                               // the local cloud layer's top (m): above it the clouds are composited over the land too
                               (rt_.clouds_enabled && rt_.sky_mode == 1) ? glm::clamp(rt_.cloud_base_m, 400.0f, 8000.0f) + glm::clamp(rt_.cloud_tower_m, 300.0f, 12000.0f) : 1.0e9f,
                               // Width of one render pixel at a metre. Keep the sky and terrain fade
                               // in step when the last composition pass runs at output resolution.
                               2.f / std::max(1.f, float(render_extent_.height) * std::abs(current_frame_view_.proj[1][1])), 0.f, 0.f,
                               // the layer's base (m): from above it the clouds are in front of the land
                               (rt_.clouds_enabled && rt_.sky_mode == 1) ? glm::clamp(rt_.cloud_base_m, 400.0f, 8000.0f) : 1.0e9f, 
                               // the hour angle: how far the sky has turned (the stars, compose.frag star_sky_dir)
                               rt_.day_night_enabled ? (rt_.time_of_day - 12.0f) / 24.0f * 6.2831853f : 0.0f,
                               // the second site's place on the planet (x, y here; z in the last slot below)
                               site_planet.x, site_planet.y,
                               // the sunlight as the landscape gets it (scene.sun_color: golden-hour colour x intensity)
                               last_sun_rgb_.x * rt_.sun_intensity, last_sun_rgb_.y * rt_.sun_intensity, last_sun_rgb_.z * rt_.sun_intensity, site_planet.z };
        vkCmdUpdateBuffer(frame.command_buffer, exposure_buf_, 16, sizeof(pl), pl);
        // The globe: the frame at the camera's ground point and the FBM lattice there.
        {
            struct {
                float f[12];
                int32_t cells[globe::kOctaves][4];
                float fracs[globe::kOctaves][4];
                glm::vec4 solar, daylight, skylight;
                glm::vec4 grade, grade2, sky_prev[4];
            } gb{};
            // The grade, as numbers (compose.frag u_exposure.grade; they rode in the push constants'
            // viewport.xy six bits each while that block was full).
            gb.grade = glm::vec4(glm::clamp(rt_.grade_temperature, -1.0f, 1.0f), glm::clamp(rt_.grade_saturation, 0.0f, 2.0f),
                                 glm::clamp(rt_.grade_vibrance, 0.0f, 1.0f), float(frame_number_ % 64u));
            gb.grade2 = glm::vec4(glm::clamp(rt_.grade_split_tone, 0.0f, 1.0f), glm::clamp(rt_.film_grain, 0.0f, 1.0f),
                                  glm::clamp(rt_.vignette_strength, 0.0f, 1.0f), glm::clamp(rt_.film_contrast, 0.0f, 2.0f));
            // Sky motion: last frame's view-projection (columns 0..2: a direction has w = 0), with the
            // jitter difference folded in like every other motion vector (the sky fill reads it).
            if (prev_view_proj_valid_) {
                glm::mat4 T(1.0f);
                T[3][0] = -current_frame_view_.motion_jitter.x;
                T[3][1] = -current_frame_view_.motion_jitter.y;
                const glm::mat4 P = T * prev_view_proj_;
                gb.sky_prev[0] = P[0]; gb.sky_prev[1] = P[1]; gb.sky_prev[2] = P[2];
                gb.sky_prev[3] = glm::vec4(glm::dmat4(P) * glm::dvec4(glm::dvec3(current_frame_view_.eye_pos), 1.0));
            }
            const globe::Chart& gc = globe::current();
            const glm::dmat3 fc = globe::frame_at(gc, double(current_frame_view_.eye_pos.x), double(current_frame_view_.eye_pos.z));
            for (int c = 0; c < 3; ++c) { gb.f[c * 4 + 0] = float(fc[c].x); gb.f[c * 4 + 1] = float(fc[c].y); gb.f[c * 4 + 2] = float(fc[c].z); }
            globe::lattice(fc[1] * globe::kR, gb.cells, gb.fracs);
            // The camera can be over night while half the visible globe
            // is still in daylight. Send light before local attenuation.
            const auto& base = env_->base;
            const auto sun = env_->applied ? base.sun_color : rt_.sun_color;
            const auto sky = env_->applied ? base.sky_color : rt_.sky_color;
            const float intensity = env_->applied ? base.sun_intensity : rt_.sun_intensity;
            const float air = env_->applied ? base.atmosphere_intensity : rt_.atmosphere_intensity;
            const float yaw = env_->applied ? base.sun_yaw_deg : rt_.sun_yaw_deg;
            gb.solar = glm::vec4(glm::vec3(glm::transpose(fc) * env_->planet_sun),glm::radians(yaw));
            gb.daylight = glm::vec4(sun * intensity, air * rt_.sun_glare_strength * 3.14159265f);
            // (w 1: neither the sun nor the dusk it leaves lights the sky, but the moon or the stars: compose.frag planet_veil)
            gb.skylight = glm::vec4(sky, env_->applied && !env_->sky_real && !env_->light_is_sun ? 1.f : 0.f);
            static_assert(112 + sizeof(gb) == river_data::compose_offset);
            vkCmdUpdateBuffer(frame.command_buffer, exposure_buf_, 112, sizeof(gb), &gb);
        }
    }
}

void VulkanEngine::record_camera_culls(FrameData& frame) {
    // The depth pyramids the culls test against (shaders/hiz_test.glsl): last frame's depth, then
    // this frame's patch terrain - drawn here, before the culls (terrain_patches_early).
    { CPU_SCOPE("+occlusion"); sys<PlantsSys>().occlusion_begin(frame.command_buffer);
      prof_mark(frame.command_buffer, "occl_pyramids");
      sys<GroundSys>().terrain_patches_early(frame.command_buffer);
      prof_mark(frame.command_buffer, "patch_pyramid"); }
    { CPU_SCOPE("+veg-cull");      // (by step: +vc-*, 2026-12-05 - 11 - 15 ms frames in a low flight)
      { CPU_SCOPE("+vc-veg"); sys<PlantsSys>().cull_vegetation(frame.command_buffer); } prof_mark(frame.command_buffer, "cull_veg");
      { CPU_SCOPE("+vc-clusters"); cull_clusters(frame.command_buffer); } prof_mark(frame.command_buffer, "cull_clusters");
      { CPU_SCOPE("+vc-plants"); sys<PlantsSys>().cull_plants(frame.command_buffer); } prof_mark(frame.command_buffer, "cull_plants");
      { CPU_SCOPE("+vc-partimp"); part_imp_frame(frame.command_buffer); }
      { CPU_SCOPE("+vc-static"); cull_static_clusters(frame.command_buffer); }
      { CPU_SCOPE("+vc-parts"); cull_mesh_parts(frame.command_buffer); } prof_mark(frame.command_buffer, "cull_parts");
      { CPU_SCOPE("+vc-chars"); cull_characters(frame.command_buffer); }
      { CPU_SCOPE("+vc-sea"); sys<WaterSys>().water_grid_cull(frame.command_buffer); } }
    { CPU_SCOPE("+tex-stream"); tex_stream_tick(); }        // (texture levels by need: tex_stream_gpu.cpp)
    prof_mark(frame.command_buffer, "cull");
}

// Camera culling has no TLAS dependency. Publish immediately before
// the first users of ray queries, after the independent dispatches.
void VulkanEngine::record_ray_scene(FrameData& frame) {
    record_tlas_publish(frame.command_buffer);   // this frame's TLAS -> tlas_
    prof_mark(frame.command_buffer, "uploads_tlas");
    sys<OutdoorSys>().weather_shelter_dispatch(frame.command_buffer);   // what is over the ground round the player, for the rain (weather_shelter.cpp)
    prof_mark(frame.command_buffer, "weather_shelter");
    sys<PlantsSys>().record_tree_shadows(frame.command_buffer);

    // Quadtree CLOD terrain: select nodes + fill this frame's instance
    // ranges (camera list + light list). Must run after
    // compute_frame_view (camera frustum) and update_sun_shadow_light_vp
    // (light frustum), before any pass records terrain draws — depth,
    // colour and shadow all consume the same selection.
    { CPU_SCOPE("+clod"); sys<TerrainDataSys>().update_terrain_clod_instances(); }

}

// Both snapshots follow the same state transitions. Idle consumers only
// need the descriptor layout established once, never a copy of stale data.
static void depth_snapshot(VkCommandBuffer cmd, VkImage depth, VkImage target, bool& readable,
                           VkExtent2D extent, bool needed) {
    const auto action = render::snapshot(needed, readable);
    if (!target || action == render::Snapshot::Skip) return;
    constexpr auto aspect = VK_IMAGE_ASPECT_DEPTH_BIT;
    constexpr auto read = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    if (action == render::Snapshot::Initialize) {
        vkinit::transition_image_aspect(cmd, target, VK_IMAGE_LAYOUT_UNDEFINED, read, aspect);
    } else {
        const vkinit::ImageTransition before[] = {
            {depth, aspect, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL},
            {target, aspect, readable ? read : VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL}
        };
        vkinit::transition_images_batch(cmd, before, 2);
        VkImageCopy copy{};
        copy.srcSubresource = copy.dstSubresource = {aspect, 0, 0, 1};
        copy.extent = {extent.width, extent.height, 1};
        vkCmdCopyImage(cmd, depth, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, target,
                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
        const vkinit::ImageTransition after[] = {
            {depth, aspect, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL},
            {target, aspect, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, read}
        };
        vkinit::transition_images_batch(cmd, after, 2);
    }
    readable = true;
}

void VulkanEngine::record_shadow_passes(FrameData& frame) {
    // Sun shadow map pass — runs first so its depth target is in
    // SHADER_READ_ONLY_OPTIMAL by the time the scene color pass samples
    // it via grass.vert (binding 7). Skip the entire pass when no
    // consumer wants the result this frame: grass paths off + water-
    // surface shadows off / water itself off. Image stays in
    // SHADER_READ_ONLY from the previous pass (the init transition
    // covers the very first frame), so the descriptor read returns
    // stale-but-valid depth that nothing samples anyway.
    bool sun_shadow_needed =
        rt_.grass_enabled || rt_.grass_raymarch_enabled ||
        (rt_.water_enabled && rt_.water_shadows_enabled) ||
        scatter_.plant_buffer != VK_NULL_HANDLE;   // scatter.vert samples it every frame
    if (sun_shadow_needed && (frame_number_ & 1) == 0 && !sys<PartySys>().party_sealed()) {       // (every other frame: see update_sun_shadow_light_vp's call)
        prims::prim_switch(frame.command_buffer, prims::kSunMap);
        { CPU_SCOPE("+rec-sunmap"); render_sun_shadow_pass(frame.command_buffer); }
        prims::prim_stop(frame.command_buffer);
    }
    prof_mark(frame.command_buffer, "sun_shadow_map");
    // The trail and the wind field, BEFORE anything draws a plant: the depth pre-pass, the
    // plants' shadow maps and the colour pass must all move a leaf by the same wind (the colour
    // pass tests depth EQUAL - when these ran after the pre-pass, leaves near a moving car
    // dropped out in grey specks).
    { CPU_SCOPE("+rec-sims");
    { CPU_SCOPE("+sim-trail"); sys<GroundSys>().grass_trail_update(frame.command_buffer); }   // where people and cars have just been, for the plants (grass_trail.cpp)
    { CPU_SCOPE("+sim-wind"); sys<GroundSys>().wind_fluid_update(frame.command_buffer); }    // the air people and cars stir up, for the plants (wind_fluid.cpp)
    prof_mark(frame.command_buffer, "wind_field");
    { CPU_SCOPE("+sim-water"); sys<WaterSys>().water_sim_update(frame.command_buffer); }     // the wind sea's cascades, the ripple field (water_sim.cpp)
    prof_mark(frame.command_buffer, "water_sim");
    { CPU_SCOPE("+sim-solver"); sys<WaterSys>().water_solver_update(frame.command_buffer); }  // the local shallow-water solver round the camera (water_solver.cpp)
    prof_mark(frame.command_buffer, "water_solver");
    { CPU_SCOPE("+sim-grid"); sys<WaterSys>().render_water_grid(frame.command_buffer); }    // the open sea's projected grid, its depth picture - before any terrain pass reads it (water_grid.cpp)
    prof_mark(frame.command_buffer, "water_grid");
    { CPU_SCOPE("+sim-clutter"); render_clutter_shadow(frame.command_buffer); }
    }
    prof_mark(frame.command_buffer, "clutter_shadow");

    // Batch the world-pass attachment transitions into a single
    // vkCmdPipelineBarrier2 — was 3 separate barrier calls each
    // forcing a driver cache flush. (Perf P1.)
    {
        const vkinit::ImageTransition kWorldStart[] = {
            { world_color_image(), VK_IMAGE_ASPECT_COLOR_BIT,
              VK_IMAGE_LAYOUT_UNDEFINED,
              VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL },
            { motion_vec_image_, VK_IMAGE_ASPECT_COLOR_BIT,
              VK_IMAGE_LAYOUT_UNDEFINED,
              VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL },
            { gbuffer0_image_, VK_IMAGE_ASPECT_COLOR_BIT,
              VK_IMAGE_LAYOUT_UNDEFINED,
              VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL },
            { gbuffer1_image_, VK_IMAGE_ASPECT_COLOR_BIT,
              VK_IMAGE_LAYOUT_UNDEFINED,
              VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL },
            { depth_image_, VK_IMAGE_ASPECT_DEPTH_BIT,
              world_depth_readable_ ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
              VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL },
        };
        vkinit::transition_images_batch(frame.command_buffer,
                                         kWorldStart, 5);
    }

    VkClearValue clear_color{};
    clear_color.color = { { 0.55f, 0.72f, 0.95f, 1.0f } };  // sky color matches UBO
    VkClearValue clear_depth{};
    clear_depth.depthStencil.depth = vkpipe::kSceneDepthClear;

    // ---------- Pass 0: depth pre-pass (no color attachment) ----------
    // Populates depth_image_ with the front-most surface so the color pass's
    // depth_compare=LESS_OR_EQUAL early-rejects occluded pixels before the
    // expensive cube.frag (inline RT, sun-shadow PCSS, GI bounce) runs. The
    // color pass below uses depth loadOp=LOAD instead of CLEAR.
    {
        VkRenderingAttachmentInfo prepass_depth{
            .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
            .pNext = nullptr,
            .imageView = depth_view_,
            .imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
            .resolveMode = VK_RESOLVE_MODE_NONE,
            .resolveImageView = VK_NULL_HANDLE,
            .resolveImageLayout = VK_IMAGE_LAYOUT_UNDEFINED,
            .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
            .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
            .clearValue = clear_depth,
        };
        VkRenderingInfo prepass_ri{
            .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
            .pNext = nullptr, .flags = 0,
            // Depth pre-pass renders into depth_image_ at render_extent_;
            // the user's render_scale controls how many fragments it covers.
            .renderArea = { {0, 0}, render_extent_ },
            .layerCount = 1, .viewMask = 0,
            .colorAttachmentCount = 0, .pColorAttachments = nullptr,
            .pDepthAttachment = &prepass_depth, .pStencilAttachment = nullptr,
        };
        vkCmdBeginRendering(frame.command_buffer, &prepass_ri);
        { CPU_SCOPE("+rec-depth"); render_world_depth_pass(frame.command_buffer); }
        vkCmdEndRendering(frame.command_buffer);
    }
    prof_mark(frame.command_buffer, "depth_prepass");

    // The post-world Hi-Z no longer consumes this image. Only the ground,
    // water and blade marches need a separate sampled copy during rendering.
    const bool uses_prepass = rt_.terrain_raymarch_enabled || rt_.water_enabled ||
                              (rt_.grass_enabled && rt_.grass_raymarch_enabled && !sys<PlantsSys>().turf_on());
    depth_snapshot(frame.command_buffer, depth_image_, depth_copy_image_, depth_copy_layout_valid_,
                   render_extent_, uses_prepass);
    if (prof_detail_ && uses_prepass) prof_mark(frame.command_buffer, "prepass_copy");

    // If neither a copy nor a cloud read transitions depth, publish the
    // pre-pass stores before the next depth attachment load.
    if (!uses_prepass) {
        const vkinit::ImageTransition load{depth_image_, VK_IMAGE_ASPECT_DEPTH_BIT,
            VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL};
        vkinit::transition_images_batch(frame.command_buffer, &load, 1);
    }
    // Publish this frame's shadow before the first vegetation or terrain draw.
    // The shared cloud pipeline has a sampled depth descriptor even in its
    // depth-independent modes. Keep the declared layout valid throughout.
    if (rt_.sky_mode == 1 && rt_.clouds_enabled && atmo_->pipeline) {
        VkCommandBuffer cmd = frame.command_buffer;
        vkinit::transition_image_aspect(cmd, depth_image_, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_ASPECT_DEPTH_BIT);
        prof_mark(cmd, "pre_cloud");
        dispatch_clouds(cmd, true);
        vkinit::transition_image_aspect(cmd, depth_image_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                 VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_ASPECT_DEPTH_BIT);
    }

    // ---------- Pass 0.1: the small plants, before the ground is shaded (state/plants_first.h) ----------
    // Stones, flowers, ferns and the GPU-placed grass into the world pass's own targets, against the
    // pre-pass depth. Their depth then goes to the terrain's hit pass (the stop depth), so the ground
    // and the water are not shaded where a plant covers them - under a wood's floor of grass and ferns
    // that is most of the ground's pixels. The world pass below then LOADS the colour targets.
    // VIBE_PLANTS_FIRST=0/1: the small plants drawn after the ground as before (0) / before it (1), whatever the setting
    static const int kPlantsFirstHook = []{ const char* e = std::getenv("VIBE_PLANTS_FIRST"); return e ? std::atoi(e) : -1; }();
    const bool plants_first_on = plants_first::wanted(true, kPlantsFirstHook, rt_.terrain_raymarch_enabled, tr_use_lowres(),
                                                      sys<WaterSys>().terrain_water_pass_ready(false), scatter_.plant_buffer && scatter_plant_pipeline_) &&
                                 plants_first::stop_depth().image != VK_NULL_HANDLE;
    plants_first::g_drawn = plants_first_on;      // (the world pass, in record_terrain_and_world, goes by this)
    if (plants_first_on) {
        VkCommandBuffer c = frame.command_buffer;
        VkClearValue zero{};
        VkRenderingAttachmentInfo pf_color[4] = {
            vkinit::color_attachment_info(world_color_view(), &clear_color, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL),
            vkinit::color_attachment_info(motion_vec_view_, &zero, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL),
            vkinit::color_attachment_info(gbuffer0_view_, &zero, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL),
            vkinit::color_attachment_info(gbuffer1_view_, &zero, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL),
        };
        VkRenderingAttachmentInfo pf_depth{
            .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
            .pNext = nullptr,
            .imageView = depth_view_,
            .imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
            .resolveMode = VK_RESOLVE_MODE_NONE,
            .resolveImageView = VK_NULL_HANDLE,
            .resolveImageLayout = VK_IMAGE_LAYOUT_UNDEFINED,
            .loadOp = VK_ATTACHMENT_LOAD_OP_LOAD,
            .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
            .clearValue = clear_depth,
        };
        VkRenderingInfo pf_ri{
            .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
            .pNext = nullptr, .flags = 0,
            .renderArea = { {0, 0}, render_extent_ },
            .layerCount = 1, .viewMask = 0,
            .colorAttachmentCount = 4, .pColorAttachments = pf_color,
            .pDepthAttachment = &pf_depth, .pStencilAttachment = nullptr,
        };
        vkCmdBeginRendering(c, &pf_ri);
        plants_first::g_phase = plants_first::kPlantsOnly;
        { CPU_SCOPE("+rec-plants-first"); render_world(c); }
        plants_first::g_phase = plants_first::kAll;
        vkCmdEndRendering(c);
    }
    auto& sd = plants_first::stop_depth();
    depth_snapshot(frame.command_buffer, depth_image_, sd.image, sd.layout_valid, render_extent_, plants_first_on);
    if (plants_first_on) prof_mark(frame.command_buffer, "plants_first");

    // ---------- Pass 0.25: half-rate sun shadow producer ----------
    // Producer and consumer use the same per-frame decision.
    if (lighting_plan().shadow_lr) {
        vkinit::transition_image(frame.command_buffer, shadow_lr_image_,
                                 VK_IMAGE_LAYOUT_UNDEFINED,
                                 VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        VkClearValue lr_clear{};
        lr_clear.color = { { 0.0f, 0.0f, 0.0f, 0.0f } };
        VkRenderingAttachmentInfo sh_att = vkinit::color_attachment_info(
            shadow_lr_view_, &lr_clear,
            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        VkRenderingInfo sh_ri{
            .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
            .pNext = nullptr, .flags = 0,
            .renderArea = { {0, 0}, shadow_lr_extent_ },
            .layerCount = 1, .viewMask = 0,
            .colorAttachmentCount = 1, .pColorAttachments = &sh_att,
            .pDepthAttachment = nullptr, .pStencilAttachment = nullptr,
        };
        vkCmdBeginRendering(frame.command_buffer, &sh_ri);
        render_world_shadow_lr_pass(frame.command_buffer);
        vkCmdEndRendering(frame.command_buffer);
        vkinit::transition_image(frame.command_buffer, shadow_lr_image_,
                                 VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }

    prof_mark(frame.command_buffer, "shadow_lr");
}

bool VulkanEngine::terrain_detail_ready() {
    static const bool force_lite = std::getenv("VIBE_LITE_TERRAIN") != nullptr;
    return rt_.terrain_raymarch_enabled && !tr_use_lowres() &&
           (terrain_raymarch_pipeline_ || terrain_raymarch_summer_pipeline_ || (env_->snow * 255.0f < 1.0f && sys<WaterSys>().terrain_ground_read())) &&
           !force_lite && !simple_shading_ && sys<WaterSys>().terrain_split_ready();
}

void VulkanEngine::record_terrain_and_world(FrameData& frame) {
    VkClearValue clear_color{};
    clear_color.color = { { 0.55f, 0.72f, 0.95f, 1.0f } };  // sky color matches UBO
    VkClearValue clear_depth{};
    clear_depth.depthStencil.depth = vkpipe::kSceneDepthClear;
    wm_cache_bake(frame.command_buffer);        // the world's slow fields, when the camera has moved on (wm_cache.cpp)
    // (the trail and the wind field are brought up to date before the depth pre-pass: draw())
    // ---------- Pass 0.45: the terrain's low-resolution march ("march pre-pass") ----------
    // One ray per block of pixels finds how far it can go before the ground comes near;
    // the terrain pass - the full-resolution one in the world pass, or the low-resolution
    // terrain just below - starts its march there.
    if (tr_march_prepass_on()) {
        VkCommandBuffer c = frame.command_buffer;
        vkinit::transition_image(c, tr_->march_image, VK_IMAGE_LAYOUT_UNDEFINED,
                                 VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        vkinit::transition_image(c, tr_->shade_image, VK_IMAGE_LAYOUT_UNDEFINED,
                                 VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        VkClearValue mc{};
        mc.color = { { 0.0f, 0.0f, 0.0f, 0.0f } };          // 0 = nothing known: march from the eye
        VkRenderingAttachmentInfo m_att =
            vkinit::color_attachment_info(tr_->march_view, &mc, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        // (second attachment: the sun-shadow terms at the march's hits - cleared to "not valid")
        const VkRenderingAttachmentInfo m_atts[2] = {
            m_att, vkinit::color_attachment_info(tr_->shade_view, &mc, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL) };
        VkRenderingInfo m_ri{
            .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
            .pNext = nullptr, .flags = 0,
            .renderArea = { {0, 0}, tr_->march_extent },
            .layerCount = 1, .viewMask = 0,
            .colorAttachmentCount = 2, .pColorAttachments = m_atts,
            .pDepthAttachment = nullptr, .pStencilAttachment = nullptr,
        };
        vkCmdBeginRendering(c, &m_ri);
        render_terrain_march_prepass(c);
        vkCmdEndRendering(c);
        vkinit::transition_image(c, tr_->march_image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        vkinit::transition_image(c, tr_->shade_image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        prof_mark(c, "terrain_march_lo");
    }

    // ---------- Pass 0.5: low-res raymarch terrain (when scale < 1) ----------
    // Renders the FBM raymarch into tr_lr_* attachments at a fraction of
    // the main resolution. Compose pass at the start of the world color
    // pass below upscales it into scene_color/depth with depth-aware
    // composite so cube/castle/dyn-props (drawn afterwards) layer on top.
    if (tr_use_lowres() && (terrain_raymarch_pipeline_ || terrain_raymarch_summer_pipeline_ || terrain_raymarch_lite_lr_pipeline_)) {
        // The "temporal" strategy: this frame's picture goes into the first or the second
        // target in turn, offset by a quarter of its pixel one way or the other (so the two
        // together sample twice as many places: a checkerboard); the compose pass puts this
        // one together with last frame's, which is still in the other target.
        const bool tb = tr_->lrb_color_view != VK_NULL_HANDLE && tr_->lrb_depth_view != VK_NULL_HANDLE;
        const uint64_t fn = uint64_t(frame_number_);
        tr_->lr_hist_ok = tb && tr_->lr_frame + 1 == fn;
        tr_->lr_frame = fn;
        tr_->lr_cur_b = tb && (fn & 1) != 0;
        tr_->lr_jit_prev = tr_->lr_jit;
        // (the temporal upscaler: the low-resolution picture offset inside its own pixel to
        //  keep_n x keep_n places in turn - at half size, the sixteen kept pixels under each of
        //  its own. lr_cur_b: which of the two kept pictures is this frame's.)
        // The terrain's own picture is kept in the STILL picture's pixels: the
        // main upscaler (DLSS, FSR) moves the camera by part of a pixel every frame, and a
        // history that followed it was sampled between its pixels again every frame - blurred
        // a little more each time, so nothing was gained. So the low-resolution terrain takes
        // that offset out again (the projection's offset j shows, at uv, the scene at uv + j / 2)
        // and adds its own places: lr_phase. The compose pass reads the kept picture
        // where its (moved) pixel lies in the still one.
        tr_->lr_phase = tb ? terrain_keep_phase(tr_->keep_n, fn) / glm::vec2(float(tr_->lr_extent.width), float(tr_->lr_extent.height)) : glm::vec2(0.0f);
        tr_->lr_jit = tb ? tr_->lr_phase - 0.5f * current_frame_view_.jitter : glm::vec2(0.0f);
        {   // (the camera stands still: every number of the view as last frame's)
            const glm::mat4& v = current_frame_view_.view;
            float dmax = 0.0f;
            for (int c = 0; c < 4; ++c) for (int r = 0; r < 3; ++r)
                dmax = std::max(dmax, std::abs(v[c][r] - tr_->keep_prev_view[c][r]) * (c == 3 ? 0.01f : 1.0f));
            tr_->cam_still = tb && tr_->lr_hist_ok && dmax < 1e-6f;
            tr_->keep_prev_view = v;
        }
        // Under a temporal upscaler (DLSS, FSR, TAA) the camera's sub-pixel offset covers one
        // pixel of the main picture over its sequence - of this smaller picture that is only a
        // part of a pixel (a quarter of its area at 50 %), so the upscaler kept seeing the same
        // blocks and their flicker and could not average them away. The low-resolution picture
        // is offset further, by the same sequence stretched to its own pixel; the compose pass
        // samples it back in place, so every main pixel still shows the scene where the
        // upscaler expects it - through a grid of samples that now moves over the whole block.
        if (!tb && rt_.terrain_rm_lr_full_jitter && current_frame_view_.jitter != glm::vec2(0.0f)) {
            const glm::vec2 stretch(float(render_extent_.width) / float(std::max(1u, tr_->lr_extent.width)),
                                    float(render_extent_.height) / float(std::max(1u, tr_->lr_extent.height)));
            // (the projection's offset j shows, at uv, the scene at uv + j / 2)
            tr_->lr_jit = 0.5f * current_frame_view_.jitter * (stretch - 1.0f);
        }
        // (the terrain's hit pass at this size, before its pass: terrain_water_pass.cpp)
        sys<WaterSys>().render_terrain_hit(frame.command_buffer, true);
        const VkImage     lr_ci = tr_->lr_color_image;
        const VkImageView lr_cv = tr_->lr_color_view;
        const VkImage     lr_di = tr_->lr_depth_image;
        const VkImageView lr_dv = tr_->lr_depth_view;
        vkinit::transition_image(frame.command_buffer, lr_ci,
                                 VK_IMAGE_LAYOUT_UNDEFINED,
                                 VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        vkinit::transition_image(frame.command_buffer, tr_->lr_motion_image,
                                 VK_IMAGE_LAYOUT_UNDEFINED,
                                 VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        vkinit::transition_image_aspect(frame.command_buffer, lr_di,
                                        VK_IMAGE_LAYOUT_UNDEFINED,
                                        VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                                        VK_IMAGE_ASPECT_DEPTH_BIT);

        VkClearValue lr_clear_c{};
        lr_clear_c.color = { { 0.0f, 0.0f, 0.0f, 0.0f } };
        VkClearValue lr_clear_m{};
        lr_clear_m.color = { { 0.0f, 0.0f, 0.0f, 0.0f } };
        VkClearValue lr_clear_d{};
        lr_clear_d.depthStencil.depth = vkpipe::kSceneDepthClear;

        VkRenderingAttachmentInfo lr_color_att =
            vkinit::color_attachment_info(lr_cv, &lr_clear_c,
                                          VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        VkRenderingAttachmentInfo lr_motion_att =
            vkinit::color_attachment_info(tr_->lr_motion_view, &lr_clear_m,
                                          VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        VkRenderingAttachmentInfo lr_color_atts[2] = { lr_color_att, lr_motion_att };
        VkRenderingAttachmentInfo lr_depth_att{
            .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
            .pNext = nullptr,
            .imageView = lr_dv,
            .imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
            .resolveMode = VK_RESOLVE_MODE_NONE,
            .resolveImageView = VK_NULL_HANDLE,
            .resolveImageLayout = VK_IMAGE_LAYOUT_UNDEFINED,
            .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
            .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
            .clearValue = lr_clear_d,
        };
        VkRenderingInfo lr_ri{
            .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
            // No VRS here: the rate image maps full-res pixels, so on the
            // low-res target it put coarse shading in the wrong places.
            .pNext = nullptr,
            .flags = 0,
            .renderArea = { {0, 0}, tr_->lr_extent },
            .layerCount = 1, .viewMask = 0,
            .colorAttachmentCount = 2, .pColorAttachments = lr_color_atts,
            .pDepthAttachment = &lr_depth_att, .pStencilAttachment = nullptr,
        };
        vkCmdBeginRendering(frame.command_buffer, &lr_ri);

        VkViewport lr_vp{};
        lr_vp.x = 0.0f; lr_vp.y = 0.0f;
        lr_vp.width  = static_cast<float>(tr_->lr_extent.width);
        lr_vp.height = static_cast<float>(tr_->lr_extent.height);
        lr_vp.minDepth = 0.0f; lr_vp.maxDepth = 1.0f;
        vkCmdSetViewport(frame.command_buffer, 0, 1, &lr_vp);
        VkRect2D lr_sc{ {0, 0}, tr_->lr_extent };
        vkCmdSetScissor(frame.command_buffer, 0, 1, &lr_sc);

        render_terrain_raymarch_lr(frame.command_buffer);

        vkCmdEndRendering(frame.command_buffer);

        // Transition all three to SHADER_READ_ONLY for the compose pass.
        vkinit::transition_image(frame.command_buffer, lr_ci,
                                 VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        vkinit::transition_image(frame.command_buffer, tr_->lr_motion_image,
                                 VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        vkinit::transition_image_aspect(frame.command_buffer, lr_di,
                                        VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                                        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                        VK_IMAGE_ASPECT_DEPTH_BIT);
    }
    prof_mark(frame.command_buffer, "terrain_raymarch_lr");

    // ---------- Pass 0.52a: the baked ground texture - what is missing of it ----------
    sys<TerrainDataSys>().update_terrain_bake(frame.command_buffer);
    prof_mark(frame.command_buffer, "terrain_bake");
    // ---------- Pass 0.52: the patch terrain's depth picture ----------
    // (terrain_patches.cpp: the ground as instanced grid patches, depth only, into the depth
    //  target of the low-resolution terrain above - which does not run then. The terrain pass
    //  in the world pass reads it in place of marching.)
    if (sys<GroundSys>().terrain_patches_active()) {
        prims::prim_switch(frame.command_buffer, prims::kTerrainPatches);
        sys<GroundSys>().render_terrain_patch_depth(frame.command_buffer);
        prims::prim_stop(frame.command_buffer);
        prof_mark(frame.command_buffer, "terrain_patches");
    }
    update_ground_sun(frame.command_buffer);    // the still objects' sun shadow on far ground, kept (ground_sun.cpp)
    prof_mark(frame.command_buffer, "ground_sun");
    // ---------- Pass 0.54: the ground's object effects (ground_fx.cpp): the capture of placed objects, the decals, their block ----------
    sys<GroundSys>().ground_fx_frame(frame.command_buffer);
    prof_mark(frame.command_buffer, "ground_fx");

    // ---------- Pass 0.55: the terrain's temporal upscaler ----------
    // (terrain_rm_resolve.frag: this frame's low-resolution terrain and the kept
    //  terrain picture of the frame before, into this frame's - which the compose pass in the
    //  world pass then takes its colour from.)
    if (tr_use_lowres() && tr_->lrb_color_view && tr_->lrb_depth_view && tr_->resolve_pipeline &&
        (terrain_raymarch_pipeline_ || terrain_raymarch_summer_pipeline_ || terrain_raymarch_lite_lr_pipeline_)) {
        VkCommandBuffer c = frame.command_buffer;
        const VkImage     h_img  = tr_->lr_cur_b ? tr_->lrb_depth_image : tr_->lrb_color_image;
        const VkImageView h_view = tr_->lr_cur_b ? tr_->lrb_depth_view  : tr_->lrb_color_view;
        vkinit::transition_image(c, h_img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        VkClearValue zc{};
        VkRenderingAttachmentInfo h_att = vkinit::color_attachment_info(h_view, &zc, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        VkRenderingInfo h_ri{
            .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
            .pNext = nullptr, .flags = 0,
            .renderArea = { {0, 0}, tr_->keep_extent },
            .layerCount = 1, .viewMask = 0,
            .colorAttachmentCount = 1, .pColorAttachments = &h_att,
            .pDepthAttachment = nullptr, .pStencilAttachment = nullptr,
        };
        vkCmdBeginRendering(c, &h_ri);
        VkViewport hvp{};
        hvp.width = float(tr_->keep_extent.width); hvp.height = float(tr_->keep_extent.height);
        hvp.minDepth = 0.0f; hvp.maxDepth = 1.0f;
        vkCmdSetViewport(c, 0, 1, &hvp);
        VkRect2D hsc{ {0, 0}, tr_->keep_extent };
        vkCmdSetScissor(c, 0, 1, &hsc);
        render_terrain_raymarch_compose(c, true);
        vkCmdEndRendering(c);
        vkinit::transition_image(c, h_img, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        prof_mark(c, "terrain_resolve");
    }

    // Publish the current native surface classification before deriving
    // either a rate map or a reduced lighting grid. Until the asynchronous
    // builds complete the ordinary native shader remains the fallback.
    const bool native = rt_.terrain_raymarch_enabled && !tr_use_lowres();
    const bool detail = terrain_detail_ready();
    if (native) {
        sys<WaterSys>().render_terrain_hit(frame.command_buffer, false);
        prof_mark(frame.command_buffer, "terrain_hit");
    }
    if (detail && sys<GroundSys>().terrain_patches_active() && tr_->grid_extent.width && !tr_lowres_recreate_pending_) {
        terrain_rm_request_variant(3);
        tr_->grid_ready = tr_->grid_pipeline != VK_NULL_HANDLE;
    }
    const bool rate = detail &&
                      rt_.terrain_vrs > 0 && tr_vrs_near_m() > 0.5f &&
                      vrs_supported_ && vrs_view_ && tr_->vrs_pipeline &&
                      vrs_extent_.width * vrs_texel_size_.width >= render_extent_.width &&
                      vrs_extent_.height * vrs_texel_size_.height >= render_extent_.height;
    // Do not coarsen the resolve or the water when the grid is active.
    const bool world_vrs_on = rate && !tr_->grid_ready;
    if (rate) {
        VkCommandBuffer c = frame.command_buffer;
        vkinit::transition_image(c, vrs_image_, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        VkRenderingAttachmentInfo r_att = vkinit::color_attachment_info(vrs_view_, nullptr, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        r_att.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        VkRenderingInfo r_ri{
            .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
            .pNext = nullptr, .flags = 0,
            .renderArea = { {0, 0}, vrs_extent_ },
            .layerCount = 1, .viewMask = 0,
            .colorAttachmentCount = 1, .pColorAttachments = &r_att,
            .pDepthAttachment = nullptr, .pStencilAttachment = nullptr,
        };
        vkCmdBeginRendering(c, &r_ri);
        render_terrain_vrs_rate(c);
        vkCmdEndRendering(c);
        vkinit::transition_image(c, vrs_image_, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                 VK_IMAGE_LAYOUT_FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL_KHR);
        prof_mark(c, "terrain_rate");
    }

    if (tr_->grid_ready) {
        VkCommandBuffer c = frame.command_buffer;
        auto transition = [&](VkImageLayout old_layout, VkImageLayout layout) {
            const vkinit::ImageTransition targets[] = {
                {tr_->lr_color_image, VK_IMAGE_ASPECT_COLOR_BIT, old_layout, layout},
                {tr_->lr_motion_image, VK_IMAGE_ASPECT_COLOR_BIT, old_layout, layout},
            };
            vkinit::transition_images_batch(c, targets, 2);
        };
        transition(VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        VkClearValue zero{};
        VkRenderingAttachmentInfo grid_targets[] = {
            vkinit::color_attachment_info(tr_->lr_color_view, &zero, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL),
            vkinit::color_attachment_info(tr_->lr_motion_view, &zero, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL),
        };
        VkRenderingFragmentShadingRateAttachmentInfoKHR vrs{VK_STRUCTURE_TYPE_RENDERING_FRAGMENT_SHADING_RATE_ATTACHMENT_INFO_KHR};
        vrs.imageView = vrs_view_;
        vrs.imageLayout = VK_IMAGE_LAYOUT_FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL_KHR;
        vrs.shadingRateAttachmentTexelSize = vrs_texel_size_;
        VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
        ri.pNext = rate ? &vrs : nullptr;
        ri.renderArea.extent = tr_->grid_extent;
        ri.layerCount = 1;
        ri.colorAttachmentCount = 2;
        ri.pColorAttachments = grid_targets;
        vkCmdBeginRendering(c, &ri);
        VkViewport vp{0.f, 0.f, float(tr_->grid_extent.width), float(tr_->grid_extent.height), 0.f, 1.f};
        vkCmdSetViewport(c, 0, 1, &vp);
        vkCmdSetScissor(c, 0, 1, &ri.renderArea);
        vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, tr_->grid_pipeline);
        vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_layout_, 0, 1, &scene_desc_set_, 0, nullptr);
        terrain_rm_push(c, false, true);
        vkCmdDraw(c, 3, 1, 0, 0);
        vkCmdEndRendering(c);
        transition(VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        prof_mark(c, "terrain_grid");
    }
    auto color_att = vkinit::color_attachment_info(world_color_view(),
                                                   plants_first::g_drawn ? nullptr : &clear_color,
                                                   VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    // Motion-vector attachment: cleared to (0, 0). cube.frag writes its
    // location=1 output for every brush/dyn fragment that survives the
    // depth test. Sky pixels (no fragment runs) keep the cleared 0; TAA's
    // existing "outside [0,1]" guard handles the resulting prev_uv branch.
    VkClearValue clear_motion{};
    clear_motion.color = { { 0.0f, 0.0f, 0.0f, 0.0f } };
    auto motion_att = vkinit::color_attachment_info(motion_vec_view_,
                                                    plants_first::g_drawn ? nullptr : &clear_motion,
                                                    VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    // G-buffer attachments (Phase 2 of deferred migration). Cleared to
    // (0, 0, 0, 0). cube.frag dual-writes albedo+material to gbuffer0 and
    // octa-normal+roughness+metallic to gbuffer1; other pipelines drawing
    // in this scope (water, voxel, terrain, etc) don't write G-buffer
    // and the attachments keep cleared / previously-written values.
    VkClearValue clear_gbuf{};
    clear_gbuf.color = { { 0.0f, 0.0f, 0.0f, 0.0f } };
    auto gbuffer0_att = vkinit::color_attachment_info(gbuffer0_view_,
                                                     plants_first::g_drawn ? nullptr : &clear_gbuf,
                                                     VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    auto gbuffer1_att = vkinit::color_attachment_info(gbuffer1_view_,
                                                     plants_first::g_drawn ? nullptr : &clear_gbuf,
                                                     VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    VkRenderingAttachmentInfo color_atts[4] = { color_att, motion_att,
                                                gbuffer0_att, gbuffer1_att };

    VkRenderingAttachmentInfo depth_att{
        .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
        .pNext = nullptr,
        .imageView = depth_view_,
        .imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
        .resolveMode = VK_RESOLVE_MODE_NONE,
        .resolveImageView = VK_NULL_HANDLE,
        .resolveImageLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        // LOAD (not CLEAR): depth was just written by the prepass above. The
        // color pipeline uses LESS_OR_EQUAL, so brushes/dyn props will pass
        // exactly at the depth value the prepass wrote, while particles,
        // projectiles and the viewmodel (which skipped the prepass) still
        // depth-test against existing world depth correctly.
        .loadOp = VK_ATTACHMENT_LOAD_OP_LOAD,
        .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
        .clearValue = clear_depth,
    };
    // Shading rate of the raymarched ground (settings 'ground shading rate'): the rate image
    // is attached to the world pass; only the terrain pipeline listens to it (the others
    // have no shading-rate state: 1x1, attachment ignored).
    VkRenderingFragmentShadingRateAttachmentInfoKHR world_vrs{};
    if (world_vrs_on) {
        world_vrs.sType = VK_STRUCTURE_TYPE_RENDERING_FRAGMENT_SHADING_RATE_ATTACHMENT_INFO_KHR;
        world_vrs.imageView = vrs_view_;
        world_vrs.imageLayout = VK_IMAGE_LAYOUT_FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL_KHR;
        world_vrs.shadingRateAttachmentTexelSize = vrs_texel_size_;
    }
    VkRenderingInfo rendering{
        .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
        .pNext = world_vrs_on ? &world_vrs : nullptr, .flags = 0,
        // Pass 1 outputs scene_color + motion_vec at render_extent_.
        .renderArea = { {0, 0}, render_extent_ },
        .layerCount = 1, .viewMask = 0,
        .colorAttachmentCount = 4, .pColorAttachments = color_atts,
        .pDepthAttachment = &depth_att, .pStencilAttachment = nullptr,
    };

    // The plant colour attachments are loaded here. A depth copy only
    // publishes depth, not the four color attachment stores.
    if (plants_first::g_drawn) {
        vkinit::ImageTransition loads[4]{};
        const VkImage colors[] = {world_color_image(), motion_vec_image_, gbuffer0_image_, gbuffer1_image_};
        for (int i = 0; i < 4; ++i)
            loads[i] = {colors[i], VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        vkinit::transition_images_batch(frame.command_buffer, loads, 4);
    }
    // ---------- Pass 1: scene → world_color_image() + motion_vec_image_ ----------
    vkCmdBeginRendering(frame.command_buffer, &rendering);
    // When LR upscaling is active, run the compose first so the
    // upscaled raymarch terrain populates scene_color/motion/depth
    // before the rasterised geometry draws on top.
    if (tr_use_lowres() && tr_->compose_pipeline != VK_NULL_HANDLE) {
        VkViewport vp{};
        vp.x = 0.0f; vp.y = 0.0f;
        vp.width  = static_cast<float>(render_extent_.width);
        vp.height = static_cast<float>(render_extent_.height);
        vp.minDepth = 0.0f; vp.maxDepth = 1.0f;
        vkCmdSetViewport(frame.command_buffer, 0, 1, &vp);
        VkRect2D sc{ {0, 0}, render_extent_ };
        vkCmdSetScissor(frame.command_buffer, 0, 1, &sc);
        render_terrain_raymarch_compose(frame.command_buffer);
    }
    plants_first::g_phase = plants_first::g_drawn ? plants_first::kRest : plants_first::kAll;
    { CPU_SCOPE("+rec-colour"); render_world(frame.command_buffer); }
    plants_first::g_phase = plants_first::kAll;
    vkCmdEndRendering(frame.command_buffer);
    // Hi-Z reads the final depth in place before next frame's depth clear.
    prof_mark(frame.command_buffer, "world_tail");
}

// Do not sample an old cloud image when the pass was disabled or unavailable.
float VulkanEngine::compose_sky_mode() const {
    if (rt_.sky_mode != 1 || !atmo_->pipeline) return 0.0f;
    if (!rt_.clouds_enabled || !cloud_->pipeline || cloud_->last_frame != frame_number_) return 1.0f;
    return 2.0f + 0.4f * glm::clamp(rt_.cloud_coverage, 0.0f, 1.0f);
}

void VulkanEngine::record_lighting_and_upscale(FrameData& frame) {
    // Publish the world attachments to lighting, post effects and TAA.
    {
        const vkinit::ImageTransition kPostWorld[] = {
            { world_color_image(), VK_IMAGE_ASPECT_COLOR_BIT,
              VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { motion_vec_image_, VK_IMAGE_ASPECT_COLOR_BIT,
              VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { gbuffer0_image_, VK_IMAGE_ASPECT_COLOR_BIT,
              VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { gbuffer1_image_, VK_IMAGE_ASPECT_COLOR_BIT,
              VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { depth_image_, VK_IMAGE_ASPECT_DEPTH_BIT,
              VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        };
        vkinit::transition_images_batch(frame.command_buffer, kPostWorld, 5);
        world_depth_readable_ = true;
        // Publish world-pass storage writes to subsequent lighting passes.
        {
            VkMemoryBarrier2 mb{ VK_STRUCTURE_TYPE_MEMORY_BARRIER_2, nullptr,
                                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                                 VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                                 VK_ACCESS_2_SHADER_SAMPLED_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT };
            VkDependencyInfo di{}; di.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
            di.memoryBarrierCount = 1; di.pMemoryBarriers = &mb;
            vkCmdPipelineBarrier2(frame.command_buffer, &di);
        }
    }

    // Both passes use the final world depth and return the G-buffer to shader read.
    // Paint the road first so tyre rubber and impacts can cross lane markings.
    { CPU_SCOPE("+rec-paint"); paint_render(frame.command_buffer); }
    prof_mark(frame.command_buffer, "paint");
    { CPU_SCOPE("+rec-decals"); gpu_decals_render(frame.command_buffer); }
    prof_mark(frame.command_buffer, "gpu_decals");

    // Deferred reads the world colour and writes the final scene target.
    { CPU_SCOPE("+rec-deferred"); render_deferred_lighting(frame.command_buffer); }
    prof_mark(frame.command_buffer, "deferred_lighting");
    dispatch_radiance_cache(frame.command_buffer);
    prof_mark(frame.command_buffer, "rcache");
    if (deferred_pass_ready()) render_skin_blur(frame.command_buffer);
    prof_mark(frame.command_buffer, "skin_blur");
    // FX: explosions (volumetric), contrails, laser beams - blended into
    // the lit HDR scene before SVGF/TAA/bloom.
    // GPU particles: emitted, simulated against this frame's depth and sorted (gpu_particles_gpu.cpp); drawn in render_fx.
    { CPU_SCOPE("+gpu-particles"); sys<SmokeSys>().gpu_particles_update(frame.command_buffer); }
    blood_fluid_upload(frame.command_buffer);       // (the pools that changed, to their texture layers: blood_fluid_gpu.cpp; drawn in render_fx)
    sys<FarSectorsSys>().draw(frame.command_buffer);      // (the places far away: before the smoke that is nearer, and before the glass they are seen through)
    { CPU_SCOPE("+render-fx"); sys<SmokeSys>().render_fx(frame.command_buffer); }
    sys<SmokeSys>().smoke_volume_motion(frame.command_buffer);      // (the smoke volume's own motion vectors where it covers the picture: smoke_volume.cpp)
    prof_mark(frame.command_buffer, "fx");
    fsr3_mask_record(frame.command_buffer);         // (FSR 3's reactive / composition masks, before the sky goes in: fsr3.cpp; its own mark "fsr_mask")
    { CPU_SCOPE("+rec-svgf"); render_svgf(frame.command_buffer); }
    prof_mark(frame.command_buffer, "svgf");
    // ONE ORDER FOR EVERY RESOLVE (2026-12-19): sky fill -> cloud layer -> sun shafts -> the resolve
    // (the built-in TAA or an SDK upscaler) -> bloom from the resolved picture. Before, the built-in
    // TAA ran first, on a scene colour whose sky was still the placeholder, and compose rebuilt the
    // sky afterwards from this frame's depth: with the sub-pixel jitter on, that depth moves from
    // frame to frame while the resolved colour stands still - every outline against the sky would
    // flicker. `prefill` = the finished picture goes into the resolve: for an SDK upscaler always, for
    // the built-in TAA when this frame's projection carries the offset (taa_jitter_enabled). Without
    // the offset the TAA keeps its old order, and so does TAAU (its compose branch works with a
    // weighted transmittance of its own).
    const bool external = compose_->external();
    const bool prefill = external || (compose_->source == ComposeState::Source::Taa &&
                                      current_frame_view_.jitter != glm::vec2(0.0f));
    if (rt_.sky_mode == 1) dispatch_atmosphere(frame.command_buffer);
    const glm::mat4 sky_inverse = glm::mat4(glm::inverse(glm::dmat4(current_frame_view_.proj) *
                                                         glm::dmat4(glm::dmat3(current_frame_view_.view))));
    auto draw_cloud_layer = [&] {
        // ---- The cloud layer in front of the land ----
        // From inside or above the layer the clouds lie between the eye and the ground
        // (clouds.comp renders them over far geometry then). They go into the scene colour
        // here, before the upscaler - exactly as the sky's clouds do in the sky fill - so
        // they are the same clouds, as sharp and as steady. (Pasted in after the upscaler
        // they were the raw low-resolution buffer: blocks, or a blur to hide the blocks.)
        // (From below the layer as well: a mountain that stands above the cloud base has cloud in
        //  front of it. The pass discards every pixel clouds.comp left empty.)
        if (clouds_over_pipeline_ != VK_NULL_HANDLE && compose_sky_mode() > 1.5f &&
            rt_.cloud_coverage > 0.001f) {
            VkCommandBuffer cmd = frame.command_buffer;
            vkinit::transition_image(cmd, scene_color_image_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                     VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
            vkinit::transition_image(cmd, motion_vec_image_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                     VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
            const VkRenderingAttachmentInfo att[2] = {
                vkinit::color_attachment_info(scene_color_view_, nullptr, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL),
                vkinit::color_attachment_info(motion_vec_view_, nullptr, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL) };
            VkRenderingInfo ri{
                .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
                .pNext = nullptr, .flags = 0,
                .renderArea = { {0, 0}, render_extent_ },
                .layerCount = 1, .viewMask = 0,
                .colorAttachmentCount = 2, .pColorAttachments = att,
                .pDepthAttachment = nullptr, .pStencilAttachment = nullptr,
            };
            vkCmdBeginRendering(cmd, &ri);
            VkViewport vp{ 0.0f, 0.0f, float(render_extent_.width), float(render_extent_.height), 0.0f, 1.0f };
            vkCmdSetViewport(cmd, 0, 1, &vp);
            VkRect2D sc{ {0, 0}, render_extent_ };
            vkCmdSetScissor(cmd, 0, 1, &sc);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, clouds_over_pipeline_);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, compose_->pipeline_layout,
                                    0, 1, &compose_->desc_sets[history_write_slot_], 0, nullptr);
            ComposePC op{};
            const float rw = float(render_extent_.width), rh = float(render_extent_.height);
            op.viewport = glm::vec4(rw, rh, 1.0f / rw, 1.0f / rh);
            const float sun_p = glm::radians(rt_.sun_pitch_deg), sun_y = glm::radians(rt_.sun_yaw_deg);      // (for the rain's air before the clouds: fog_before)
            op.sun_dir = glm::vec4(std::cos(sun_p) * std::sin(sun_y), std::sin(sun_p), std::cos(sun_p) * std::cos(sun_y), 0.0f);
            op.sun_color = glm::vec4(rt_.sun_color, rt_.sun_intensity * rt_.sun_glare_strength);
            op.atmo = glm::vec4(1.0f, std::max(0.0f, rt_.atmosphere_intensity),
                                6360.0f + std::max(current_frame_view_.eye_pos.y, 1.0f) * 0.001f, std::max(0.5f, rt_.aerial_max_km));
            // (the pixel's height above the ground: the pass leaves land under the cloud base alone)
            op.inv_view_proj = sky_inverse;
            vkCmdPushConstants(cmd, compose_->pipeline_layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(op), &op);
            vkCmdDraw(cmd, 3, 1, 0, 0);
            vkCmdEndRendering(cmd);
            vkinit::transition_image(cmd, scene_color_image_, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            vkinit::transition_image(cmd, motion_vec_image_, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        }
        prof_mark(frame.command_buffer, "clouds_over");
    };
    if (!prefill) draw_cloud_layer();

    // The built-in TAA (also TAAU's input). External upscalers read the scene colour themselves and
    // bloom reads THEIR output (post.cpp rewrite_compose_image_bindings), so on those paths this pass is not run
    // at all (it used to run in full only to feed bloom - with the placeholder sky in it).
    auto run_taa = [&] {
    taa_->history_valid = !external;
    if (taa_->history_valid) {
        // Both history slots end the previous frame in SHADER_READ_ONLY (write slot
        // exited at frame end; read slot wasn't touched). Read slot needs no
        // transition; write slot moves into COLOR_ATTACHMENT.
        vkinit::transition_image(frame.command_buffer, history_image_[history_write_slot_],
                                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                 VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

        // (TAA UBO: staged in write_pass_ubos() before the frame upload flush.)

        // Render TAA pass to the chosen history slot.
        {
            auto taa_color = vkinit::color_attachment_info(
                history_view_[history_write_slot_], nullptr,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
            VkRenderingInfo ri{
                .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
                .pNext = nullptr, .flags = 0,
                // History images live at render_extent_, so TAA renders at that.
                .renderArea = { {0, 0}, render_extent_ },
                .layerCount = 1, .viewMask = 0,
                .colorAttachmentCount = 1, .pColorAttachments = &taa_color,
                .pDepthAttachment = nullptr, .pStencilAttachment = nullptr,
            };
            vkCmdBeginRendering(frame.command_buffer, &ri);

            VkViewport vp{};
            vp.width = static_cast<float>(render_extent_.width);
            vp.height = static_cast<float>(render_extent_.height);
            vp.minDepth = 0.0f; vp.maxDepth = 1.0f;
            vkCmdSetViewport(frame.command_buffer, 0, 1, &vp);
            VkRect2D sc{ {0,0}, render_extent_ };
            vkCmdSetScissor(frame.command_buffer, 0, 1, &sc);

            vkCmdBindPipeline(frame.command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, taa_->pipeline);
            vkCmdBindDescriptorSets(frame.command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                    taa_->pipeline_layout, 0, 1,
                                    &taa_->desc_sets[history_write_slot_], 0, nullptr);
            vkCmdDraw(frame.command_buffer, 3, 1, 0, 0);
            vkCmdEndRendering(frame.command_buffer);
        }

        vkinit::transition_image(frame.command_buffer, history_image_[history_write_slot_],
                                 VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    };
    if (!prefill) run_taa();
    prof_mark(frame.command_buffer, "taa");

    // ---------- Pass 2.15: sky fill (DLSS and FSR 3 paths) ----------
    // Put the real sky (atmosphere + clouds) into the render-res scene
    // colour BEFORE DLSS. Sky coverage lives in the colour's alpha, written
    // at the same jittered positions as the colour, so the blend
    // (colour += (sky - placeholder) * dst.alpha) is exact per pixel. DLSS
    // then upscales a finished image; compose no longer rebuilds the sky
    // at silhouettes from a mismatched depth / upscaled alpha (dark rims).
    // (FSR 3 too. Without it the sky was rebuilt after the upscaler from the jittered low-
    // resolution depth, which does not line up with FSR's anti-aliased edges: every object
    // against the sky kept a rim of the placeholder colour - bright bleeding, worst at night.)
    // (first: the block the sky fill and compose read - the moon, rain on the lens, heat shimmer)
    dispatch_lens_fx(frame.command_buffer);
    sky_filled_this_frame_ = false;
    if (prefill && deferred_lighting_active_ && sky_fill_pipeline_ != VK_NULL_HANDLE) {
        sky_filled_this_frame_ = true;
        VkCommandBuffer cmd = frame.command_buffer;
        vkinit::transition_image(cmd, scene_color_image_,
                                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                 VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        vkinit::transition_image(cmd, motion_vec_image_,
                                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                 VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        auto sc_att = vkinit::color_attachment_info(scene_color_view_, nullptr,
                                                    VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        const VkRenderingAttachmentInfo sky_atts[2] = {
            sc_att, vkinit::color_attachment_info(motion_vec_view_, nullptr, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL) };
        VkRenderingInfo ri{
            .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
            .pNext = nullptr, .flags = 0,
            .renderArea = { {0, 0}, render_extent_ },
            .layerCount = 1, .viewMask = 0,
            .colorAttachmentCount = 2, .pColorAttachments = sky_atts,
            .pDepthAttachment = nullptr, .pStencilAttachment = nullptr,
        };
        vkCmdBeginRendering(cmd, &ri);
        VkViewport vp{ 0.0f, 0.0f, float(render_extent_.width), float(render_extent_.height), 0.0f, 1.0f };
        vkCmdSetViewport(cmd, 0, 1, &vp);
        VkRect2D sc{ {0, 0}, render_extent_ };
        vkCmdSetScissor(cmd, 0, 1, &sc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, sky_fill_pipeline_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, compose_->pipeline_layout,
                                0, 1, &compose_->desc_sets[history_write_slot_], 0, nullptr);
        ComposePC sp{};
        const float rw = float(render_extent_.width), rh = float(render_extent_.height);
        sp.viewport = glm::vec4(rw, rh, 1.0f / rw, 1.0f / rh);
        {
            float pitch = glm::radians(rt_.sun_pitch_deg), yaw = glm::radians(rt_.sun_yaw_deg);
            glm::vec3 sun = glm::normalize(glm::vec3(std::cos(pitch) * std::sin(yaw), std::sin(pitch),
                                                     std::cos(pitch) * std::cos(yaw)));
            sp.sun_dir = glm::vec4(sun, rt_.sun_shaft_intensity);
        }
        sp.sun_color = glm::vec4(rt_.sun_color, rt_.sun_intensity * rt_.sun_glare_strength);
        sp.sky_color = glm::vec4(last_sky_rgb_, 1.0f);
        sp.flare_params2 = glm::vec4(0.0f, 0.0f, 0.0f, skybox_.hdr ? 1.0f : 0.0f);
        // High above the ground (flying out) the camera's position is so large that the
        // inverse view-projection loses the view DIRECTIONS in rounding (the horizon
        // tilted, the sky tore into bands). Directions do not need the position: use
        // the inverse of the projection times the rotation only. Below 2 km: as always.
        // (Always: the loss is there at any height, only smaller - from a few hundred metres up
        // the sky already showed horizontal bands. This pass only needs directions.)
        sp.inv_view_proj = sky_inverse;
        // (Sky motion: last frame's view-projection is in the per-frame block - begin_frame_commands,
        //  compose.frag u_exposure.sky_prev*.)
        sp.atmo = glm::vec4(compose_sky_mode(),
                            std::max(0.0f, rt_.atmosphere_intensity),
                            6360.0f + std::max(current_frame_view_.eye_pos.y, 1.0f) * 0.001f,
                            std::max(0.5f, rt_.aerial_max_km));
        vkCmdPushConstants(cmd, compose_->pipeline_layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                           sizeof(sp), &sp);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRendering(cmd);
        vkinit::transition_image(cmd, scene_color_image_,
                                 VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        vkinit::transition_image(cmd, motion_vec_image_,
                                 VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        prof_mark(cmd, "sky_fill");
    }
    // Sun shafts into the render-resolution scene colour, before the upscaler
    // (any temporal upscaler: DLSS or FSR). See compose.frag SUN_SHAFTS.
    if (prefill) draw_cloud_layer();
    sun_->shafts_prepass_ran = false;
    if (prefill && sun_->shafts_pipeline != VK_NULL_HANDLE && rt_.sun_shaft_intensity > 0.001f &&
        !std::getenv("VIBE_SHAFTS_LATE")) {
        const float pitch = glm::radians(rt_.sun_pitch_deg), yaw = glm::radians(rt_.sun_yaw_deg);
        const glm::vec3 sun = glm::normalize(glm::vec3(std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw)));
        const glm::vec4 sun_clip = current_frame_view_.vp * glm::vec4(sun, 0.0f);
        if (sun_clip.w > 0.0f) {
            VkCommandBuffer cmd = frame.command_buffer;
            vkinit::transition_image(cmd, scene_color_image_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                     VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
            auto att = vkinit::color_attachment_info(scene_color_view_, nullptr, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
            VkRenderingInfo ri{
                .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
                .pNext = nullptr, .flags = 0,
                .renderArea = { {0, 0}, render_extent_ },
                .layerCount = 1, .viewMask = 0,
                .colorAttachmentCount = 1, .pColorAttachments = &att,
                .pDepthAttachment = nullptr, .pStencilAttachment = nullptr,
            };
            vkCmdBeginRendering(cmd, &ri);
            VkViewport vp{ 0.0f, 0.0f, float(render_extent_.width), float(render_extent_.height), 0.0f, 1.0f };
            vkCmdSetViewport(cmd, 0, 1, &vp);
            VkRect2D sc{ {0, 0}, render_extent_ };
            vkCmdSetScissor(cmd, 0, 1, &sc);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, sun_->shafts_pipeline);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, compose_->pipeline_layout,
                                    0, 1, &compose_->desc_sets[history_write_slot_], 0, nullptr);
            ComposePC hp{};
            const float rw = float(render_extent_.width), rh = float(render_extent_.height);
            hp.viewport = glm::vec4(rw, rh, 1.0f / rw, 1.0f / rh);
            hp.inv_view_proj = sky_inverse;
            hp.atmo.x = compose_sky_mode();
            hp.tone.y = (rt_.fog_volumetric && fog_->pipeline) ? std::max(20.0f, rt_.fog_max_dist) : 0.0f;
            hp.sun_dir = glm::vec4(sun, rt_.sun_shaft_intensity * sun_horizon_visibility(current_frame_view_.eye_pos));
            hp.sun_color = glm::vec4(rt_.sun_color, rt_.sun_intensity * rt_.sun_glare_strength);
            hp.sun_screen = glm::vec4(sun_clip.x / sun_clip.w * 0.5f + 0.5f, sun_clip.y / sun_clip.w * 0.5f + 0.5f, 1.0f, 0.0f);
            hp.flare_params = glm::vec4(float(frame_number_ % 64), 0.0f, 0.0f, 0.0f);
            vkCmdPushConstants(cmd, compose_->pipeline_layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(hp), &hp);
            vkCmdDraw(cmd, 3, 1, 0, 0);
            vkCmdEndRendering(cmd);
            vkinit::transition_image(cmd, scene_color_image_, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            sun_->shafts_prepass_ran = true;
        }
    }

    if (prefill) sys<TunnelsSys>().light(frame.command_buffer, sky_inverse);      // (a tunnel is dark from outside, the day white from inside: places/tunnels.cpp)
    prof_mark(frame.command_buffer, "sun_shafts");
    if (prefill && !external) { run_taa(); prof_mark(frame.command_buffer, "taa_resolve"); }
    if (external) taa_->history_valid = false;     // (a later switch back starts from a fresh history)
    // ---------- Pass 2.2: FSR2 dispatch (optional, replaces TAAU) ----------
    // The same source drives dispatch, jitter and the compose descriptor.
    // (Bloom reads the upscaler's output: the built-in TAA does not run on these paths.)
    if (compose_->source == ComposeState::Source::Dlss) {
        dispatch_dlss(frame.command_buffer);
    } else if (compose_->source == ComposeState::Source::Fsr3) {
        dispatch_fsr3(frame.command_buffer);
        // (frame generation through the swapchain proxy: its prepare pass, every frame - fsr3.cpp
        //  dispatch_fsr3_fg_prepare; VIBE_FSR3_NO_PREPARE=1 leaves it out, as it was)
        static const bool no_prep = std::getenv("VIBE_FSR3_NO_PREPARE") != nullptr;
        if (!no_prep && fsr3_->swapchain_active && fsr3_->fg_context_valid) dispatch_fsr3_fg_prepare(frame.command_buffer);
        // THE LOW-FRAME-RATE SWITCH. What it is for: a frame generated between two rendered
        // frames far apart in time shows its errors (smeared edges, judder) and the input
        // waits a rendered frame longer - below about 35 rendered frames a second AMD's
        // generation does more harm than good. So: off when the scene's own cost stays over
        // 28.6 ms (35 fps) for 5 s, on again when it stays under 22 ms (45 fps) for 5 s.
        // Measured on the GPU's frame time (gpu_timers_.scene_ms), NOT the loop's dt: with
        // generation on, the loop is held to half the display's rate (the pacer and the
        // proxy's present), so at 60 Hz it reads 33 ms whatever the scene costs.
        // Before 2026-12-10 it used the loop's dt at 50 / 60 fps with 1 - 2 s windows and
        // 3 s between switches; on the AMD machine it went off 10 - 20 s into every start
        // (45 - 52 fps there), and each switch makes the SDK wait for every present and
        // stop or start its presenter thread. Nothing is decided in the first 20 s after
        // the first frame or until 10 s after the background shader builds end (that low
        // rate is the loading), and no two switches come within 30 s.
        // Switching changes ONLY the FG configure call (update_fsr3_fg_per_frame_config:
        // frameGenerationEnabled); the proxy swapchain stays, as the SDK intends.
        fg_dt_avg_ms_ = fg_dt_avg_ms_ * 0.95f + gpu_timers_.scene_ms * 0.05f;
        const float  kDisableMs   = 1000.0f / 35.0f;
        const float  kEnableMs    = 1000.0f / 45.0f;
        const double kSustainS    = 5.0;
        const double kMinFlipS    = 30.0;
        const double kStartHoldS  = 20.0;
        const double kAfterBuildS = 10.0;
        const double now_s = glfwGetTime();
        // VIBE_TEST_FG_AUTO_OFF="<off_frame>[:<on_frame>]": forced off at
        // off_frame and on at on_frame (the automatic rule is skipped).
        static const char* t_auto = std::getenv("VIBE_TEST_FG_AUTO_OFF");
        if (t_auto) {
            int f_off = -1, f_on = -1;
            std::sscanf(t_auto, "%d:%d", &f_off, &f_on);
            if (f_off >= 0 && uint64_t(f_off) == uint64_t(frame_number_) && !fg_runtime_disabled_) {
                fg_runtime_disabled_ = true;
                log::infof("[fsr3 fg] auto-disabled (test, frame %d) — proxy kept, generation off", f_off);
            }
            if (f_on >= 0 && uint64_t(f_on) == uint64_t(frame_number_) && fg_runtime_disabled_) {
                fg_runtime_disabled_ = false;
                log::infof("[fsr3 fg] auto-re-enabled (test, frame %d)", f_on);
            }
        } else {
            if (fsr3_->fg_auto_hold_until_s == 0.0) fsr3_->fg_auto_hold_until_s = now_s + kStartHoldS;
            if (vkpipe::compile_status().active)
                fsr3_->fg_auto_hold_until_s = std::max(fsr3_->fg_auto_hold_until_s, now_s + kAfterBuildS);
            const bool held = now_s < fsr3_->fg_auto_hold_until_s ||
                              now_s - fsr3_->fg_auto_last_flip_s < kMinFlipS;
            // (the condition for a switch, and since when it has held without a break)
            const bool want_flip = fg_runtime_disabled_ ? fg_dt_avg_ms_ < kEnableMs : fg_dt_avg_ms_ > kDisableMs;
            if (held || !want_flip) {
                fsr3_->fg_auto_cond_since_s = 0.0;
            } else if (fsr3_->fg_auto_cond_since_s == 0.0) {
                fsr3_->fg_auto_cond_since_s = now_s;
            } else if (now_s - fsr3_->fg_auto_cond_since_s >= kSustainS) {
                fg_runtime_disabled_ = !fg_runtime_disabled_;
                fsr3_->fg_auto_cond_since_s = 0.0;
                fsr3_->fg_auto_last_flip_s = now_s;
                log::infof(fg_runtime_disabled_
                           ? "[fsr3 fg] generation off - the scene costs %.1f ms on the GPU (< 35 fps rendered) for %.0f s; the proxy stays"
                           : "[fsr3 fg] generation on again - the scene costs %.1f ms on the GPU (> 45 fps rendered) for %.0f s",
                           double(fg_dt_avg_ms_), kSustainS);
            }
        }
        // FG is on iff user opted in AND we're not auto-disabled.
        const bool fg_active = rt_.fg_enabled && !fsr3_->fg_fatal &&
                               !fg_runtime_disabled_;
        if (fg_active) {
            if (!fsr3_->fg_context_valid) init_fsr3_fg();
            if (fsr3_->fg_context_valid) {
                // Lazy-init the SwapChain proxy so generated frames
                // actually reach the display via the SDK's pacer.
                // NOT here: replacing the swapchain mid-draw left this
                // frame recording into / presenting an image of the old
                // one. run() does it before the next acquire.
                if (!fsr3_->swapchain_active && !fsr3_->swapchain_fatal) {
                    fsr3_->swapchain_init_pending = true;
                }
            }
        }
        // (FG-off teardown handled by the universal gate above.)
    } else if (compose_->source == ComposeState::Source::Fsr2) {
        dispatch_fsr2(frame.command_buffer);
    }

    // The sights' lenses, into the upscaler's output at its resolution (glass.cpp; nothing when
    // there is no such output: then the FX pass drew them).
    glass_draw_lenses_hr(frame.command_buffer);

    // The selected output is prepared by rewrite_compose_image_bindings before recording.

    // ---------- Pass 2.25: TAAU temporal upsample (optional) ----------
    // Reads LR history (just written) + LR motion + LR depth + previous-
    // frame native upscaled. Outputs new native upscaled. Compose then
    // samples taau_->view instead of history_view_ (set by
    // rewrite_compose_image_bindings via the toggle handler).
    if (compose_->source == ComposeState::Source::Taau && taau_->pipeline != VK_NULL_HANDLE) {

        vkinit::transition_image(frame.command_buffer,
                                  taau_->image[history_write_slot_],
                                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                  VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        auto taau_color = vkinit::color_attachment_info(
            taau_->view[history_write_slot_], nullptr,
            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        VkRenderingInfo taau_ri{
            .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
            .pNext = nullptr, .flags = 0,
            // Output at NATIVE — this is the upscale step.
            .renderArea = { {0, 0}, swapchain_extent_ },
            .layerCount = 1, .viewMask = 0,
            .colorAttachmentCount = 1, .pColorAttachments = &taau_color,
            .pDepthAttachment = nullptr, .pStencilAttachment = nullptr,
        };
        vkCmdBeginRendering(frame.command_buffer, &taau_ri);
        VkViewport tvp{};
        tvp.width = static_cast<float>(swapchain_extent_.width);
        tvp.height = static_cast<float>(swapchain_extent_.height);
        tvp.minDepth = 0.0f; tvp.maxDepth = 1.0f;
        vkCmdSetViewport(frame.command_buffer, 0, 1, &tvp);
        VkRect2D tsc{ {0, 0}, swapchain_extent_ };
        vkCmdSetScissor(frame.command_buffer, 0, 1, &tsc);
        vkCmdBindPipeline(frame.command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                          taau_->pipeline);
        vkCmdBindDescriptorSets(frame.command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                taau_->pipeline_layout, 0, 1,
                                &taau_->desc_sets[history_write_slot_], 0, nullptr);
        vkCmdDraw(frame.command_buffer, 3, 1, 0, 0);
        vkCmdEndRendering(frame.command_buffer);

        vkinit::transition_image(frame.command_buffer,
                                  taau_->image[history_write_slot_],
                                  VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        taau_->history_valid = true;
    } else {
        // Mode flipped off — invalidate history so toggling back on
        // doesn't reproject stale frames.
        taau_->history_valid = false;
    }

    prof_mark(frame.command_buffer, "fsr_taau");
}

void VulkanEngine::record_compose_and_ui(FrameData& frame, uint32_t img_index) {
    // ---------- Copy denoised history → swapchain ----------
    // ---------- Pass 2.5: Compose history (HDR) into swapchain (LDR) with ACES tonemap ----------

    // Bloom mip chain reads the now-SHADER_READ history image (mip 0 input)
    // and writes mips 0..N down then back up additively. Final state leaves
    // mip 0 in SHADER_READ_ONLY which is what compose's binding 3 expects.
    { CPU_SCOPE("+cmp-post");       // (bloom, sky, fog, exposure, the post effects: recorded)
    run_bloom_chain(frame.command_buffer);
    prof_mark(frame.command_buffer, "bloom");
    // src stage = COLOR_ATTACHMENT_OUTPUT (NOT the default TOP_OF_PIPE
    // for UNDEFINED) so this layout write chains with the acquire
    // semaphore wait (also COLOR_ATTACHMENT_OUTPUT, see the submit's
    // waits[] below). Without this the presentation engine's read of
    // the swapchain image isn't ordered before this write —
    // sync-validation flagged it as a WRITE_AFTER_READ hazard and it
    // is a real intermittent device-lost risk under load.
    if (rt_.fog_volumetric && fog_->pipeline) dispatch_fog(frame.command_buffer);
    prof_mark(frame.command_buffer, "sky_clouds");
    post_fx_upload(frame.command_buffer);    // the post-effects parameter block exposure.comp writes into
    dispatch_exposure(frame.command_buffer);
    post_fx_run(frame.command_buffer);       // local tone mapping, depth of field, motion blur, glare (post_fx.cpp)
    }
    vkinit::transition_image_src_stage(
        frame.command_buffer, swapchain_images_[img_index],
        VK_IMAGE_LAYOUT_UNDEFINED,
        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT);
    {
        auto sw_color = vkinit::color_attachment_info(swapchain_views_[img_index], nullptr,
            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        VkRenderingInfo ri{
            .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
            .pNext = nullptr, .flags = 0,
            .renderArea = { {0, 0}, swapchain_extent_ },
            .layerCount = 1, .viewMask = 0,
            .colorAttachmentCount = 1, .pColorAttachments = &sw_color,
            .pDepthAttachment = nullptr, .pStencilAttachment = nullptr,
        };
        vkCmdBeginRendering(frame.command_buffer, &ri);
        VkViewport vp{};
        vp.width = static_cast<float>(swapchain_extent_.width);
        vp.height = static_cast<float>(swapchain_extent_.height);
        vp.minDepth = 0.0f; vp.maxDepth = 1.0f;
        vkCmdSetViewport(frame.command_buffer, 0, 1, &vp);
        VkRect2D sc{ {0,0}, swapchain_extent_ };
        vkCmdSetScissor(frame.command_buffer, 0, 1, &sc);
        // (post_fx.cpp: its copy of the set that reads the post colour, when an effect wrote it)
        const VkDescriptorSet compose_set = post_fx_compose_set(history_write_slot_);
        vkCmdBindDescriptorSets(frame.command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                compose_->pipeline_layout, 0, 1,
                                &compose_set, 0, nullptr);
        ComposePC pc_data{};
        float w = static_cast<float>(swapchain_extent_.width);
        float h = static_cast<float>(swapchain_extent_.height);
        // (the colour grade is in the per-frame block: compose.frag u_exposure.grade)
        pc_data.viewport = glm::vec4(w, h, 1.0f / w, 1.0f / h);
        pc_data.bloom_params = glm::vec4(rt_.bloom_strength,
                                         rt_.bloom_threshold,
                                         rt_.bloom_radius,
                                         bloom_active() ? 1.0f : 0.0f);
        float pitch = glm::radians(rt_.sun_pitch_deg);
        float yaw   = glm::radians(rt_.sun_yaw_deg);
        glm::vec3 sun(std::cos(pitch) * std::sin(yaw),
                      std::sin(pitch),
                      std::cos(pitch) * std::cos(yaw));
        sun = glm::normalize(sun);
        // .w carries sun_shaft_intensity for compose.frag's screen-space
        // crepuscular-ray accumulation. Free slot — the shader treats
        // sun_dir as a normalized direction (xyz) regardless.
        // Sun hidden behind a mountain (as seen from the eye): no screen-space
        // shafts and no lens flare from it.
        // ... or behind a cloud: glare, shafts and flare dim with it.
        // (compose.frag looks at the cloud layer in front of the sun itself)
        float sun_eye_vis_now = 1.0f;
        { CPU_SCOPE("+cmp-sunvis"); sun_eye_vis_now = sun_horizon_visibility(current_frame_view_.eye_pos); }
        const float sun_eye_vis = sun_eye_vis_now;
        // (0 when the shafts were already added before the upscaler)
        pc_data.sun_dir   = glm::vec4(sun, sun_->shafts_prepass_ran ? 0.0f : rt_.sun_shaft_intensity * sun_eye_vis);
        // .a scaled by sun_glare_strength so the user can dial down
        // every sun-derived compose-pass effect together: procedural
        // disc + halo, lens flare, AND sun shafts (compose.frag reads
        // pc.sun_color.a for the shaft tint too). Scene direct
        // lighting comes from scene.sun_color in the UBO and is
        // unaffected — the slider only changes the "look-at-the-sun"
        // brightness, not how much the sun illuminates the world.
        pc_data.sun_color = glm::vec4(rt_.sun_color,
                                      rt_.sun_intensity * rt_.sun_glare_strength);
        // Sky colour deferred wrote into clear sky pixels (w = 1 when the
        // deferred pass ran); compose subtracts it before adding the sky.
        // .w: 1 = deferred active, + the twinkle clock (64 s cycle) in the fraction (x 0.49)
        pc_data.sky_color = glm::vec4(last_sky_rgb_, (deferred_lighting_active_ ? 1.0f : 0.0f) +
                                          0.49f * glm::fract(anim_time_ / 64.0f));
        pc_data.flare_params = glm::vec4(rt_.lens_flare_strength * sun_eye_vis,
                                          rt_.lens_flare_threshold,
                                          rt_.lens_flare_dispersal,
                                          rt_.lens_flare_halo_width);
        pc_data.flare_params2 = glm::vec4(static_cast<float>(rt_.lens_flare_ghosts),
                                           rt_.lens_flare_aberration,
                                           rt_.lens_flare_enabled ? 1.0f : 0.0f,
                                           // .w: 1 = sky is HDR, + star strength in the fraction (x 0.45)
                                           (skybox_.hdr ? 1.0f : 0.0f) +
                                           glm::clamp(rt_.star_brightness * glm::mix(1.0f, 0.6f, env_->moon) * 0.45f, 0.0f, 0.99f));
        // Project the sun direction (treated as a directional light at infinity
        // — w = 0 in homogeneous coords) to NDC to find its screen-space UV.
        // The lens-flare shader uses this to gate ghost contributions to the
        // sun only — emissive lanterns and other bright pixels are rejected
        // by angular distance regardless of their HDR luminance. sun_screen.z
        // = 1 when sun is in front of camera (clip.w > 0), else 0.
        {
            glm::vec4 sun_clip = last_view_proj_ * glm::vec4(sun, 0.0f);
            if (sun_clip.w > 0.0f) {
                glm::vec2 sun_ndc(sun_clip.x / sun_clip.w, sun_clip.y / sun_clip.w);
                glm::vec2 sun_uv = sun_ndc * 0.5f + 0.5f;
                pc_data.sun_screen = glm::vec4(sun_uv.x, sun_uv.y, 1.0f,
                                                rt_.image_gamma);
            } else {
                pc_data.sun_screen = glm::vec4(0.0f, 0.0f, 0.0f,
                                                rt_.image_gamma);
            }
        }
        // Post-TAA unsharp strength. 0.55 is a reasonable default that
        // recovers most of the detail taa.frag's à-trous spatial filter
        // blurs away (default taa_spatial_strength can be 0.4–0.5). User
        // can override via `compose_sharpen_strength` in vibe_settings.cfg.
        // sharpen_params.y carries auto_exposure_strength so compose.frag
        // can scale pre-tonemap HDR by (target / scene_avg). 0 = off.
        pc_data.sharpen_params = glm::vec4(rt_.compose_sharpen_strength,
                                            rt_.auto_exposure_strength,
                                            rt_.image_contrast,
                                            rt_.image_brightness);
        // Brush ring: enabled whenever the user is in edit mode AND the
        // crosshair raycast hit the terrain this frame.
        if (terrain_edit_mode_ && terrain_brush_has_hit_) {
            pc_data.brush_indicator = glm::vec4(terrain_brush_world_pos_.x,
                                                 terrain_brush_world_pos_.z,
                                                 terrain_brush_radius_,
                                                 1.0f);
        } else {
            pc_data.brush_indicator = glm::vec4(0.0f);
            // Underwater view: the slot carries the eye depth below the
            // surface, the animation clock and the turbidity (w = -1).
            const glm::vec3 ueye = current_frame_view_.eye_pos;
            const float usurf = water_lens_y_;      // (the surface at the eye, the number the water's own passes got this frame: descriptors.cpp)
            static const bool no_motes = std::getenv("VIBE_NO_SEA_LIFE") != nullptr;      // (w -2: no suspended sediment - compose.frag)
            // (2026-12-25: also while the eye is less than the lens's radius over the surface - underwater.glsl kUwLens: the
            //  pixels below the line see the water from inside; x is negative then. The waves lean and ripple: 10 cm more)
            if (rt_.water_enabled && ueye.y < usurf + 0.34f && sys<WaterSys>().water_at(ueye.x, ueye.z))
                pc_data.brush_indicator = glm::vec4(usurf - ueye.y, anim_time_,
                                                     rt_.underwater_turbidity, no_motes ? -2.0f : -1.0f);
        }
        // (see the sky fill above. The full matrix only where compose needs world POSITIONS: the
        // terrain brush ring and the underwater view - both flagged in brush_indicator.w.)
        // The directions are those of the OUTPUT picture: without the sub-pixel jitter of this
        // frame's projection. Compose runs after the temporal resolve / upscaler, whose result
        // stands still; with the jittered matrix everything compose places by direction moved
        // with the jitter - the stars (one output pixel wide) hopped up to a render pixel from
        // frame to frame, two screen pixels at 50 % render scale. (The sky fill above keeps the
        // jitter: it draws into the jittered picture the upscaler resolves.)
        // VIBE_TEST_SKY_JITTER=1 puts the jitter back (to compare).
        static const bool kSkyJitter = std::getenv("VIBE_TEST_SKY_JITTER") && std::atoi(std::getenv("VIBE_TEST_SKY_JITTER")) != 0;
        glm::dmat4 out_proj(current_frame_view_.proj);
        if (!kSkyJitter) {
            out_proj[2][0] -= double(current_frame_view_.jitter.x);
            out_proj[2][1] -= double(current_frame_view_.jitter.y);
        }
        pc_data.inv_view_proj = (std::abs(pc_data.brush_indicator.w) > 0.5f && current_frame_view_.eye_pos.y <= 2000.0f)
            ? last_inv_view_proj_
            : glm::mat4(glm::inverse(out_proj * glm::dmat4(glm::dmat3(current_frame_view_.view))));
        // tone.x: tonemap mode, +32 = TAAU weighted transmittance, +8 = colour is DLSS output whose alpha
        // carries exact sky coverage (deferred writes geometry alpha 0).
        pc_data.tone = glm::vec4(float(rt_.tonemap_mode) +
#ifndef __APPLE__      // (there TAAU resolves the finished picture, like FSR)
                                     (compose_->source == ComposeState::Source::Taau ? 32.0f : 0.0f) +
#endif
                                     (sky_filled_this_frame_ ? (compose_->source == ComposeState::Source::Dlss ? 8.0f : 16.0f) : 0.0f),
                                 (rt_.fog_volumetric && fog_->pipeline) ? std::max(20.0f, rt_.fog_max_dist) : 0.0f,
                                 hdr_active_ ? std::max(80.0f, rt_.hdr_paper_nits) : 0.0f,
                                 std::max(rt_.hdr_peak_nits, rt_.hdr_paper_nits));
        pc_data.atmo = glm::vec4(compose_sky_mode(),
                                 std::max(0.0f, rt_.atmosphere_intensity),
                                 6360.0f + std::max(current_frame_view_.eye_pos.y, 1.0f) * 0.001f,
                                 std::max(0.5f, rt_.aerial_max_km));
        // The picture without what only a wet lens, a rainbow, the water line or the land from high up show: half the program, the same pixels.
        static const bool no_plain = std::getenv("VIBE_NO_PLAIN_COMPOSE") != nullptr;      // VIBE_NO_PLAIN_COMPOSE=1: the whole compose program for every frame (to compare)
        const bool plain = compose_->plain && !no_plain && lens_fx_->plain && pc_data.brush_indicator.w > -0.5f && current_frame_view_.eye_pos.y < 98.0f;
        vkCmdBindPipeline(frame.command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, plain ? compose_->plain : compose_->pipeline);
        vkCmdPushConstants(frame.command_buffer, compose_->pipeline_layout,
                           VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                           sizeof(pc_data), &pc_data);
        vkCmdDraw(frame.command_buffer, 3, 1, 0, 0);
        vkCmdEndRendering(frame.command_buffer);
    }

    // ---------- Session 5: snapshot hudless backbuffer for FG ----------
    // Captures the post-compose, pre-ImGui swapchain to a private image
    // the SDK uses for HUD extraction. No-op when FSR3 SwapChain proxy
    // isn't active.
    prof_mark(frame.command_buffer, "compose");
    capture_hudless_snapshot(frame.command_buffer, img_index);
    dlssg_capture_hudless(frame.command_buffer, img_index);
    // The movie recorder's picture (F6): here - tonemapped, upscaled, before the UI: no HUD, stats or menus (engine/video_rec.h)
    video_rec::record_copy(frame.command_buffer, swapchain_images_[img_index], swapchain_extent_, hdr_active_,
                           rt_.hdr_paper_nits, gfx_timeline_value_ + 1);

    // ---------- Pass 3: ImGui directly on swapchain (still in COLOR_ATTACHMENT) ----------

    if (imgui_initialized_) {
        if (!hide_ui_this_frame_) sys<HudSys>().ui_textures_upload(frame.command_buffer);
        auto sw_color = vkinit::color_attachment_info(swapchain_views_[img_index], nullptr,
            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        VkRenderingInfo ri{
            .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
            .pNext = nullptr, .flags = 0,
            .renderArea = { {0, 0}, swapchain_extent_ },
            .layerCount = 1, .viewMask = 0,
            .colorAttachmentCount = 1, .pColorAttachments = &sw_color,
            .pDepthAttachment = nullptr, .pStencilAttachment = nullptr,
        };
        vkCmdBeginRendering(frame.command_buffer, &ri);
        ImDrawData* dd = ImGui::GetDrawData();
        if (dd && hdr_active_) {
            // HDR10 swapchain: ImGui vertex colours are sRGB code values;
            // re-encode them as PQ at paper-white so the UI keeps its SDR
            // brightness instead of being read as up-to-10000-nit PQ.
            static uint8_t lut[256];
            static float lut_paper = -1.0f;
            const float paper = std::max(80.0f, rt_.hdr_paper_nits);
            if (lut_paper != paper) {
                lut_paper = paper;
                for (int i = 0; i < 256; ++i) {
                    float c = i / 255.0f;
                    float lin = c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
                    float lp = std::pow(lin * paper / 10000.0f, 0.1593017578125f);
                    float pq = std::pow((0.8359375f + 18.8515625f * lp) / (1.0f + 18.6875f * lp), 78.84375f);
                    lut[i] = static_cast<uint8_t>(std::clamp(pq * 255.0f + 0.5f, 0.0f, 255.0f));
                }
            }
            for (int l = 0; l < dd->CmdListsCount; ++l) {
                for (ImDrawVert& v : dd->CmdLists[l]->VtxBuffer) {
                    ImU32 c = v.col;
                    v.col = (c & 0xFF000000u) |
                            (ImU32(lut[(c >> 16) & 0xFF]) << 16) |
                            (ImU32(lut[(c >> 8) & 0xFF]) << 8) |
                             ImU32(lut[c & 0xFF]);
                }
            }
        }
        // (+cmp-imgui: 8 ms in ONE frame means the UI library's backend uploaded to its font atlas and waited for the queue:
        //  ui_textures_upload above did not take it)
        if (dd && !hide_ui_this_frame_) { CPU_SCOPE("+cmp-imgui"); ImGui_ImplVulkan_RenderDrawData(dd, frame.command_buffer); }
        vkCmdEndRendering(frame.command_buffer);
    }

    prof_mark(frame.command_buffer, "imgui");
}


// Per-pass UBOs (TAA, TAAU, voxel camera): their inputs are all known
// at frame start, so they are staged here, before flush_frame_uploads().
void VulkanEngine::write_pass_ubos() {
    if (!compose_->external()) {
        struct TaaUBO {
            glm::vec4 viewport;
            glm::vec4 params;
            glm::mat4 inv_vp;    // current frame
            glm::mat4 prev_vp;   // previous frame (sky reprojection)
            glm::vec4 eye;
        } u{};
        u.inv_vp  = current_frame_view_.inv_vp;
        u.prev_vp = prev_view_proj_valid_ ? prev_view_proj_ : current_frame_view_.vp;
        if (prev_view_proj_valid_) {
            // (the sky's reprojection without the difference of the two frames' sub-pixel offsets,
            //  like every other motion vector: a standing camera gives exactly zero)
            glm::mat4 T(1.0f);
            T[3][0] = -current_frame_view_.motion_jitter.x;
            T[3][1] = -current_frame_view_.motion_jitter.y;
            u.prev_vp = T * prev_view_proj_;
        }
        { static const bool no_wtaa = std::getenv("VIBE_NO_WATER_TAA") != nullptr;
        static const bool nan_show = std::getenv("VIBE_NAN_SHOW") != nullptr;      // (+2: VIBE_NAN_SHOW, bloom.cpp)
          // (+4: this frame's projection carries the sub-pixel offset - the sky is resolved too and a
          //  history inside the neighbourhood box weighs 0.9: taa.frag)
          const bool jittered = !compose_->external() && current_frame_view_.jitter != glm::vec2(0.0f);
          u.eye   = glm::vec4(current_frame_view_.eye_pos, (no_wtaa ? 0.0f : 1.0f) + (nan_show ? 2.0f : 0.0f) + (jittered ? 4.0f : 0.0f)); }      // (w: water keeps less history, taa.frag)
        // TAA reads + writes at render_extent_, so the viewport vec it uses
        // for `gl_FragCoord → uv` conversion must reflect that.
        float w = static_cast<float>(render_extent_.width);
        float h = static_cast<float>(render_extent_.height);
        u.viewport = glm::vec4(w, h, 1.0f / w, 1.0f / h);
        // When SVGF is on, its 3-pass a-trous already filtered the
        // scene_color we're about to TAA-blend; running TAA's own
        // single-pass a-trous on top of that is just double-blurring.
        // Zero out the spatial strength so TAA degrades to temporal-
        // only (history blend + variance clip). When SVGF is off,
        // taa_spatial_strength keeps its slider value -- the existing
        // single-pass a-trous covers the spatial reconstruction.
        const float spatial = (rt_.svgf_enabled && svgf_->initialized) ? 0.0f
                                               : rt_.taa_spatial_strength;
        u.params = glm::vec4(rt_.taa_history_blend,
                             0.05f,
                             (prev_view_proj_valid_ && taa_->history_valid) ? 1.0f : 0.0f,
                             spatial);
        VmaAllocationInfo ai{};
        vmaGetAllocationInfo(allocator_, taa_->ubo_alloc, &ai);
        upload(taa_->ubo_buffer, 0, &u, sizeof(u), ai.pMappedData);
    }
    if (compose_->source == ComposeState::Source::Taau && taau_->pipeline != VK_NULL_HANDLE) {
        // Update UBO each frame — LR + native viewport sizes, params.
        struct TaauUBO { glm::vec4 lr_vp; glm::vec4 full_vp; glm::vec4 params; };
        TaauUBO u{};
        u.lr_vp = glm::vec4(static_cast<float>(render_extent_.width),
                            static_cast<float>(render_extent_.height),
                            1.0f / render_extent_.width,
                            1.0f / render_extent_.height);
        u.full_vp = glm::vec4(static_cast<float>(swapchain_extent_.width),
                              static_cast<float>(swapchain_extent_.height),
                              1.0f / swapchain_extent_.width,
                              1.0f / swapchain_extent_.height);
        u.params = glm::vec4(rt_.taa_history_blend,
                             (prev_view_proj_valid_ && taau_->history_valid) ? 1.0f : 0.0f,
                             std::getenv("VIBE_NO_WATER_TAA") ? 0.0f : 1.0f, 0.0f);      // (z: water keeps less history, taau.frag)
#ifdef __APPLE__      // (taau_metal.glsl: the sub-pixel offset in render pixels; a camera cut starts the history again)
        static glm::vec3 last_eye(0.0f);
        const glm::vec3 e = current_frame_view_.eye_pos, de = e - last_eye;
        last_eye = e;
        const bool cut = upscale_inputs::camera_cut(prev_view_proj_valid_, de.x, de.y, de.z, last_frame_dt_, e.y);
        u.params = glm::vec4(0.5f * current_frame_view_.jitter.x * u.lr_vp.x, 0.5f * current_frame_view_.jitter.y * u.lr_vp.y,
                             taau_->history_valid && !cut ? 1.0f : 0.0f, 0.0f);
#endif
        VmaAllocationInfo ai{};
        vmaGetAllocationInfo(allocator_, taau_->ubo_alloc, &ai);
        upload(taau_->ubo_buffer, 0, &u, sizeof(u), ai.pMappedData);
    }
    sys<VoxelSys>().update_voxel_camera_ubo();
}
} // namespace vibe
