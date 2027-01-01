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
    src/game/physics.cpp src/game/collision.cpp src/game/climb.cpp src/game/player.cpp)
target_include_directories(vibe_gait_report PRIVATE src)
target_compile_definitions(vibe_gait_report PRIVATE GLM_FORCE_RADIANS GLM_FORCE_DEPTH_ZERO_TO_ONE GLM_ENABLE_EXPERIMENTAL)
target_link_libraries(vibe_gait_report PRIVATE glm::glm ozz_animation ozz_base)

# Optional: NVIDIA's MotionBricks model in the report (vibe_gait_report --mbricks; docs/animation/motionbricks.md), run on
# the CPU by motion-bricks.cpp as the game runs it. The same pins as the game's own build (CMakeLists.txt): keep in step.
# The weights are not in the repository: tools/anim/mbricks_weights.sh <this build folder> fetches them.
option(VIBE_GAIT_MBRICKS "Run the MotionBricks model in the CPU animation report" OFF)
if(VIBE_GAIT_MBRICKS)
    enable_language(C)
    FetchContent_Declare(mb_ggml GIT_REPOSITORY https://github.com/ggml-org/ggml.git GIT_TAG v1.3.0 GIT_SHALLOW TRUE
        SOURCE_SUBDIR do-not-add)      # (only its sources: motion-bricks.cpp adds it itself)
    FetchContent_MakeAvailable(mb_ggml)
    set(MOTIONBRICKS_GGML_SOURCE_DIR "${mb_ggml_SOURCE_DIR}" CACHE PATH "" FORCE)
    foreach(feature BUILD_TESTS ENABLE_VULKAN CPU_ALL_VARIANTS ENABLE_PHYSICS DOWNLOAD_MODELS)
        set(MOTIONBRICKS_${feature} OFF CACHE BOOL "" FORCE)
    endforeach()
    set(GGML_OPENMP OFF CACHE BOOL "" FORCE)
    set(GGML_METAL OFF CACHE BOOL "" FORCE)      # (CPU only, as in the game: mbricks_model.cpp asks for MB_DEVICE_CPU)
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|amd64|AMD64")
        foreach(feature AVX2 FMA F16C)
            set(GGML_${feature} ON CACHE BOOL "" FORCE)
        endforeach()
    endif()
    FetchContent_Declare(motionbricks_cpp GIT_REPOSITORY https://github.com/localai-org/motion-bricks.cpp.git
        GIT_TAG 5d84b64e756c5a5241ee419f0afec4c1ad32c541
        GIT_SUBMODULES ""              # (its ggml submodule points at a vanished commit: mb_ggml above instead)
        EXCLUDE_FROM_ALL)
    FetchContent_MakeAvailable(motionbricks_cpp)
    target_compile_definitions(motionbricks_static PRIVATE ggml_mul_mat_set_prec=ggml_prec_set_acc)
    if(MSVC)
        target_compile_options(motionbricks_static PRIVATE /FIspan /W0)
    else()
        target_compile_options(motionbricks_static PRIVATE -include span -w)
    endif()
    target_sources(vibe_gait_report PRIVATE src/anim/mbricks_planner.cpp src/anim/mbricks_model.cpp)
    target_compile_definitions(vibe_gait_report PRIVATE VIBE_GAIT_MBRICKS)
    target_link_libraries(vibe_gait_report PRIVATE motionbricks_static)
endif()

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
