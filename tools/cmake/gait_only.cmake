include(FetchContent)
FetchContent_Declare(glm GIT_REPOSITORY https://github.com/g-truc/glm.git GIT_TAG 1.0.3 GIT_SHALLOW TRUE)
FetchContent_Declare(ozz GIT_REPOSITORY https://github.com/guillaumeblanc/ozz-animation.git GIT_TAG 0.17.0 GIT_SHALLOW TRUE)
foreach(feature tools fbx gltf data samples howtos tests simd_ref postfix)
    set(ozz_build_${feature} OFF CACHE BOOL "" FORCE)
endforeach()
# Match the MSVC runtime used by the report, importer and game.
set(ozz_build_msvc_rt_dll ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(glm ozz)
add_executable(vibe_gait_report tools/anim/gait_report.cpp ${VIBE_ANIM_SOURCES}
    src/anim/mbricks_table.cpp src/anim/mbricks_hook.cpp
    src/game/physics.cpp src/game/collision.cpp src/game/player.cpp)
target_include_directories(vibe_gait_report PRIVATE src)
target_compile_definitions(vibe_gait_report PRIVATE GLM_FORCE_RADIANS GLM_FORCE_DEPTH_ZERO_TO_ONE GLM_ENABLE_EXPERIMENTAL)
target_link_libraries(vibe_gait_report PRIVATE glm::glm ozz_animation ozz_base)

# Optional local motion capture import for machines without the Vulkan game.
option(VIBE_GAIT_COOK "Build the offline animation importer alongside the report" OFF)
if(VIBE_GAIT_COOK)
    enable_language(C)
    include("${CMAKE_CURRENT_LIST_DIR}/miniz.cmake")
    add_executable(vibe_animcook tools/anim/cook_main.cpp
        src/anim/asset.cpp src/anim/types.cpp src/anim/skeleton_def.cpp src/anim/ozz_runtime.cpp
        src/anim/motion_db.cpp src/anim/clip_audit.cpp src/anim/joint_limits.cpp
        src/anim/offline/bvh.cpp src/anim/offline/raw_clip.cpp src/anim/offline/retarget.cpp
        src/anim/offline/cook.cpp src/anim/offline/motion_build.cpp src/anim/offline/beat_loop.cpp
        src/anim/offline/lafan.cpp src/anim/offline/bandai.cpp src/anim/offline/strafe_set.cpp)
    target_include_directories(vibe_animcook PRIVATE src)
    target_compile_definitions(vibe_animcook PRIVATE GLM_FORCE_RADIANS GLM_FORCE_DEPTH_ZERO_TO_ONE GLM_ENABLE_EXPERIMENTAL)
    target_link_libraries(vibe_animcook PRIVATE miniz glm::glm ozz_animation_offline ozz_animation ozz_base)
endif()
